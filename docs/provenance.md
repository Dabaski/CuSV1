# PV - function-by-function provenance table

Every port artifact in `src/l3_transforms`, `src/l4_intra`,
`src/l5_motion`, `src/l6_pipeline`, `src/l7_entropy`,
`src/l8_bitstream`, `src/l9_analysis` and `src/l10_filters` (plus the
l2 runtime and fixture classification below) traced to the pinned
vendored reference (`third_party/SVT-AV1/`, upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15; REFERENCE PINNING rule
in `AGENTS.md`). l0_core/l1_pixels are
infrastructure with no SVT symbol to trace (single policy row in the
classification section). The l9/l10 families' span-by-span anchors
(file:line per function) live in the A8/A11/A13/A14 rows of
`tools/coverage_areas.txt`; the tables below carry the family-level
record. The P4-8 boundary (`src/l20_api`, `tools/cli`), the P4-2 level
derivation (`src/l7_entropy/header_symbols`, `src/l8_bitstream/stream_writer`,
`Av1GpuCfg`/CLI level surface), the P4-3 keyframe SB-grid walk (`src/l6_pipeline/
pipeline`, `src/l7_entropy/entropy` clamp, `src/l20_api` geometry surface) and
the P4-11 verification tools (`tools/verify_stream.ps1`,
`tools/conformance_matrix.ps1`) are covered in the P4 section below. Status
vocabulary:

- **exact (mech)** - the SVT body was ported mechanically from the committed
  verbatim extract (`svt_gen.c`) with identifier/table renames only; the
  arithmetic text is byte-derived from the extract. Currently exactly two
  ports: `fdct64`/`fdct64B` and `idct64`.
- **exact (hand)** - hand-transcribed from the SVT source with the
  arithmetic text unchanged (mechanical renames, C++ `std::` spellings);
  bit-exactness is gate-proven by `tools/golden_gen`
  (expected_primitives.txt, 442 lines as of 2026-12-17; 421 before the
  M1 inter drives). All pre-extract-era ports (the
  C-series 4x4/8x8/16x16 kernels, the L-series 32x32 kernels, the helpers,
  and all of l4/l5) are this class.
- **adapted** - SVT structure is preserved but the port changes shape:
  thread mapping, buffer ownership, parameterization, or a documented
  specialization of a generic SVT function. The per-sample arithmetic is
  still 1:1 SVT; what changed is the wrapper around it.
- **policy** - project-defined decision logic that SVT does not prescribe
  at this scope. SVT primitives inside it are exact/adapted as listed.

Golden provenance: every expected value comes from `tools/golden_gen`
(committed generator; `extract.ps1` copies SVT bodies verbatim into
`svt_gen.c`), never from hand-traces. The generator's own provenance table
is in `tools/golden_gen/README.md`.

## l3_transforms (src/l3_transforms/transform.cpp)

| SVT symbol (file:line) | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| svt_av1_fdct4_new (transforms.c) | `fdct4` (transform.cpp:3469) | exact (hand) | hand transcription, gate fdct4 |
| svt_av1_fadst4_new | `fadst4` (:3495) | exact (hand) | gate fadst4 |
| svt_av1_fdct8_new | `fdct8` (:608) | exact (hand) | gate fdct8 |
| svt_av1_fadst8_new | `fadst8` (:678) | exact (hand) | gate fadst8 |
| svt_av1_fdct16_new | `fdct16` (:1059), cos_bit-parameterized | exact (hand) | gate fdct16 (col 13 / row 12) |
| svt_av1_fadst16_new | `fadst16` (:1063), cos_bit-parameterized | exact (hand) | gate fadst16 |
| svt_av1_fdct32_new | `fdct32` (:1069), cos_bit 12 fixed | exact (hand) | gate fdct32 |
| svt_av1_fadst32_new (static, transforms.c:1908) | `fadst32` (:2895) | exact (hand) | gate fadst32 |
| svt_av1_fdct64_new (transforms.c:762) | `fdct64`/`fdct64B` (:1347/:1351) | exact (mech) | DCT-only; mechanical port of the verbatim extract, SVT pointer-swap structure preserved (bf0/bf1 alternation); fdct64B takes cos_bit (col 13 / row 10) |
| svt_av1_idct4_new | `idct4` (:87) | exact (hand) | gate idct4 |
| svt_av1_iadst4_new | `iadst4` (:115) | exact (hand) | gate iadst4 |
| svt_av1_idct8_new | `idct8` (:161) | exact (hand) | clamps only where SVT consumes stage_range |
| svt_av1_iadst8_new | `iadst8` (:222) | exact (hand) | |
| svt_av1_idct16_new | `idct16` (:302) | exact (hand) | clamp stages 3-7 |
| svt_av1_iadst16_new | `iadst16` (:437) | exact (hand) | clamp stages 3/5/7; no all-zero early-out at 16 |
| svt_av1_idct32_new (inv_transforms.c:378) | `idct32` (:3077) | exact (hand) | clamps ONLY stages 3-9 (audited) |
| svt_av1_iadst32_new (static, inv_transforms.c:1132) | `iadst32` (:3328) | exact (hand) | clamps EVERY stage; no all-zero early-out at 32 |
| svt_av1_idct64_new (inv_transforms.c:1567) | `idct64` (:2112) | exact (mech) | mechanical extract port; clamp bit 16 every stage via stageRange shim (gen_inv_range_64x64_dct) |
| round_shift / half_btf (inv_transforms.h) | `roundShift` / `halfBtf` | exact (hand) | pure renames |
| clamp_value / clamp_buf (inv_transforms.c) | `clampValue` / `clampBufIv` | exact (hand) | |
| svt_aom_eb_av1_cospi/sinpi_arr_data (inv_transforms.c) | `kCospi13`/`kCospi12`/`kCospi10`/`kSinpi*` + `cospiRow` | adapted | table ROWS verbatim; the 7-row table flattened to the three used rows (13/12/10), cospiRow = cospi_arr(cos_bit) mirror |
| fwd_shift_4x4/8x8/16x16/32x32/64x64 (transforms.c) | shift constants in fwdTxfm2d* | exact (hand) | {2,0,0}/{2,-1,0}/{2,-2,0}/{2,-4,0}/{0,-2,-2} |
| inv_shift_4x4/8x8/16x16/32x32/64x64 (inv_transforms.c:21-22) | shift constants in invTxfm2dAdd* | exact (hand) | {0,-4}/{-1,-4}/{-2,-4}/{-2,-4}/{-2,-4} |
| fwd_cos_bit_col/row, inv_cos_bit_col/row (transforms.c:19-22, inv_transforms.h:32-41) | cos_bit constants (13/13, 13/13, 13/12, 12/12, 13/10; inv 12/12) | exact (hand) | read from the extracted tables, cited |
| av1_tranform_two_d_core_c (transforms.c:2398) | `fwdTxfm2d4x4..64x64` | adapted | generic core specialized per size: bd=8 fixed, no flips, fixed TxType column; col/row 1D calls + round_shift_array(-shift) structure preserved |
| inv_txfm2d_add_c / svt_av1_inv_txfm2d_add_64x64_c | `invTxfm2dAdd4x4..64x64` | adapted | same specialization; clamps only where SVT consumes stage_range; clip_pixel_highbd add |
| av1_txfm_type_ls (inv_transforms.h:196) | 64x64 DCT-only scope | exact (finding) | {DCT64, INVALID, INVALID, IDENTITY64} - no ADST signalable at TX_64X64; IDENTITY64 column parked, not ported |
| quantize_fp_helper_c (full_loop.c:222) | `quantizeFpN` (log_scale param), `quantizeFp4x4/8x8/16x16/32x32/64x64` | adapted | verbatim semantics with the helper's own log_scale parameter; escalated arithmetic cited (full_loop.c:228/:244/:246/:249) |
| svt_aom_quantize_b_c (full_loop.c:31) | `quantizeBN`, `quantizeB4x4/8x8/16x16/32x32/64x64` | adapted | escalated arithmetic cited (:36/:67/:69-70/:74) |
| svt_aom_init_iscan (coefficients.c:345-363) | `defaultScan4x4..64x64` | adapted | formula-based port at W=H=4..64 (the iscan loop instantiated per size) |
| dc_qlookup/ac_qlookup_QTX, svt_aom_dc/ac_quant_qtx, get_qzbin_factor, invert_quant (inv_transforms.c:3357-3516) | `buildQuantTables` | adapted | luma rows of svt_av1_build_quantizer, sharpness=0; the composition is ours, each table/step is verbatim SVT |
| svt_aom_eb_av1 dc/ac QTX lookup | GPU `quant_dequant_4x4..64x64` | adapted | fp helper arithmetic per-thread at log_scale 0/1/2; eob = max nonzero scan position + 1 (policy comment in kernel) |
| svt_aom_get_intra_uv_tx_type | `intraUvTxType` (transform.h:97) | exact (hand) | RT9 step 2: the intra-chroma tx type is DERIVED from the LUT (not the luma rule) - the c16 U/V divergence root cause |
| - | the l3 2D fwd/inv kernels gain PER-PASS 1D function selection | adapted | RT9 steps 1/3a: the 2D kernels selected ONE 1D function for both passes - wrong for asymmetric tx types; the 4x4/8x8 siblings joined 16x16 |
| inv_transforms.h + transforms.c + inv_transforms.c | TX1 the non-square 2D transform family: the generic cfg machinery (shift/type/cos_bit tables + two_d_core + dispatch switches) over 14 shapes, 76 admissible (shape, TxType) pairs (46 fwd / 62 inv), per-shape roundtrip classification (8x16 exact, 16x8 lossy-1 - the reference's own asymmetry, measured and pinned) | adapted | A1 charges 928 (the writer's 1,148 claim included 220 nb of highbd inv wrappers at inv_transforms.c:2901-:3137, NAMED-PARKED); host only, no GPU twins |
| definitions.h:1031-1047 + inv_transforms.h + transforms.c + inv_transforms.c | TX2 the remaining TxType surface: `setFlipCfg` (set_flip_cfg verbatim, inv_transforms.h:139-181), the vtx/htx tables all 16 rows, `fwdIdentity4..64`/`invIdentity4..64` (the reference's fidentity/iidentity renamed, named deviation), the fwd/inv core flip branches (transforms.c:2430-:2452, inv_transforms.c:2554-:2577 - the TX1 fixed-zero-flips deviation RESOLVED), IDTX at the 32-class shapes + the six one-axis types at TX_32X32 (the CONFIG=1 fallback branch, EbConfigMacros.h:246), `supported()` 165 fwd / 243 inv | exact (hand) | 204 nb measured span-by-span; the ten square facades route through the TX1 config+core path (the reference's own facade shape, svt_av1_transform_two_d_*_c / svt_av1_inv_txfm2d_add_*_c) with the landed DCT/ADST outputs unchanged; invTxfm2dAdd64x64 keeps the landed 4096 facade (no compaction - the port's callers expand, FS5d; the compacting form broke the FS3 emission walk and was reverted in-slice) |
| inv_transforms.c highbd pair + transforms.c highbd fwd (the bd-parameterized family) | TXH1: the highbd transform twin in src/l3_transforms/transform_hbd.{h,cpp} - the bd-parameterized inverse core (uint16 r/w split, the bd stage-range ladder, clip/check/wrap helpers), the 16-type facades, the lossless iwht pair, the recon/dispatch chain and the fwd chain (`genFwdStageRangeHb`/`highbdFwdTxfmHb`/`whtFwdTxfmHb`) | exact (hand) | 482 nb newly charged (the TX1 surface excluded); 52 hbd TEST_CASEs; derivation fixtures pin hbd@bd8 == the 8-bit twin where the reference defines it; the hbd warp twins parked named |
| inv_transforms.c highbd quant rows + full_loop.c quantizer (the bd-threaded family) | A1Q: the highbd quantizer twin in src/l3_transforms/transform_hbd.{h,cpp} - the bd-threaded buildQuantTables, quantizeBHb/quantizeFpHb (verbatim svt_aom_highbd_quantize_b_c / highbd_quantize_fp_helper_c incl. the NULL branch), the 10/12-bit QTX lookup rows and txScale (av1_get_tx_scale) | exact (hand) | 270 nb; 12 TEST_CASEs; the qm/iqm branches and the MacroblockPlane facade park named |
| full_loop.c/transforms.c/inv_transforms.c (the lossless WHT + energy + rect-tx helpers) | A1R: the A1 tails in src/l3_transforms - the lossless WHT fwd, the energy/handleTransform helpers, the qm/iqm quantize branches, the highbd quantize facades + QuantParamHb and isRectTx/isRectTxAllowedBsize | exact (hand) | 268 nb; 22 TEST_CASEs; coverage-only |

GPU twins (fwd_txfm_2d_*, inv_txfm_2d_add_*, quant_dequant_*): **adapted** -
the device 1D bodies (`d_fdct4..d_fdct64`, `d_idct4i..d_idct64i`,
`d_fadst4..d_fadst32`, `d_iadst4i..d_iadst32i`) carry the verbatim stage
arithmetic; what differs is the launch geometry (one thread per column/row,
shared-memory staging) and mechanical renames (half_btf -> d_half_btf,
clamp_value -> d_cv, cos_bit -> bit). Every twin is bit-exact vs its host
port (tests in test_transform.cpp).

## l4_intra (src/l4_intra/intra.cpp)

| SVT symbol (file:line) | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| build_intra_predictors (enc_intra_prediction.c:159) | `buildIntraPredictors` (:455) | exact (hand) | the ONE extract substitution: get_filt_type(xd, plane) -> svtd_filt_type generator shim, flagged inline in svt_gen.c; the host port mirrors that shim with intra::NeighborContext carrying the same two mode values |
| svt_av1_dr_prediction_z1/z2/z3_c (intra_prediction.c) | `drZ1`/`drZ2`/`drZ3` (:202/:236/:262) | exact (hand) | gate-verified per zone |
| svt_aom_dr_predictor + eb_dr_intra_derivative + get_dx/get_dy | `drPredictor` (:734) + `getDx`/`getDy` (:345/:355) + `drIntraDerivative` (:312, verbatim table) | exact (hand) | |
| dc/dc_left/dc_top/dc_128/v/h/paeth predictors (intra_prediction.c) | inline dispatch arms inside `buildIntraPredictors` (DC_PRED :631, V_PRED :660, H_PRED :666, PAETH_PRED :672 - paeth_predictor_single mirrored inline via std::abs) | exact (hand) | |
| smooth/smooth_v/smooth_h predictors (intra_prediction.c) + sm_weight_arrays (:25) | `smoothPredict`/`smoothVPredict`/`smoothHPredict` (:365/:389/:408) + `smWeightArrays` (:291, verbatim table) | exact (hand) | |
| svt_aom_intra_edge_filter_strength + svt_av1_filter_intra_edge_c + filter_intra_edge_corner | `edgeFilterStrength`/`filterIntraEdge` (:95) + corner-blend path | exact (hand) | |
| svt_aom_use_intra_edge_upsample + svt_av1_upsample_intra_edge_c | `useUpsample` + `upsampleIntraEdge` (:760) | exact (hand) | dead above 8x8 (blk_wh > 16), audited per size |
| eb_av1_filter_intra_taps + svt_av1_filter_intra_predictor_c (C_DEFAULT/filterintra_c.c) | `filterIntraPredictor` (:694) | exact (hand) | verbatim asserts bw<=32 retained - FI is NOT signalable at 64x64 |
| sm_weight_arrays (intra_prediction.c:25) | `sm_w` rows + `sm_w32`/`sm_w64` GPU constants | exact (hand) | bs=16/32/64 rows verbatim |
| mode_to_angle_map / extend_modes / av1_is_directional_mode | `kModeToAngle` (:451) / `kExtendModes` (:435) / `isDrMode` inline test | exact (hand) | |
| Corner-blend regime (enc_intra_prediction.c:600-604) | in builder + 16/32/64 GPU kernels | exact (hand) | txwpx+txhpx >= 24; live at 16/32/64, dead at 4/8 |
| - | GPU `predict_block_4x4/8x8/16x16/32x32/64x64` | adapted | per-sample arithmetic 1:1 with the host builder (which is exact); launch mapping ours (256 threads at 4/8/16; 1024 threads at 32/64 - 64x64 = FOUR pixels per thread p = t + 1024k, the stated thread-map design); edge-buffer ownership reworked for shared memory; filter-intra path absent at 64x64 (not signalable) |
| C_DEFAULT/cfl_c.c:46-59 + intra_prediction_c.c:15-37 + :64-92 | HB1 (l4 share): the hbd twins `cflPredictHbd`, `upsampleIntraEdgeHigh`, `hbdDrZ3` with the complete 54-config dy-surface enumeration | exact (hand) | 62 nb (14 + 21 + 27); the 8-bit-discipline parks RESOLVE for A14's completion; derivation-relationship fixtures (hbd == lbd widened at bd 8); CONVERT_TO_SHORTPTR staging -> plain uint16 params (the CS1/LR1 precedent) |
| intra_prediction.c (the CFL helpers) | A6P (l4 share): the CFL helpers landed in src/l6_pipeline/pd_helpers - `cflLumaSubsampling420Lbd/Hbd`, `subtractAverage`, `cflIdxToAlpha` | exact (hand) | 42 nb charged to A2; the l6 A6P row carries the rest of the slice |

## l5_motion (src/l5_motion/motion.cpp)

| SVT symbol (file:line) | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| compute8x8_sad_kernel_c (motion_estimation.c:71) | `sad8x8` (:5) | exact (hand) | dedicated 8x8 kernel mirrored; GPU 8x8 kernel adapted from it (accumulators per-thread, warp-reduce) |
| svt_nxm_sad_kernel_helper_c (compute_sad_c.c:21) | `sad4x4` (:95), `sad16x16` (:44), `sad32x32` (:61), `sad64x64` (:78) | exact (hand) | dim loops unrolled to the template dims |
| - | GPU sad 4x4/8x8 kernels | adapted | same sums; 16x16/32x32/64x64 score host-side by design |
| hash.c:28-:70 + hash_motion.c:20-:341 + global_motion.c:30-:212 | HM1: `hash_motion.{h,cpp}` (the crc32c pair, the hash-table machinery, the block-hash generation and the walk) + `global_motion.{h,cpp}` (the GM param surface incl. `refine_integerized_param` with the GmControls fields threaded as scalars) | exact (hand) | 473 nb judge-charge (41 + 269 + 163); 137 nb parked named (the two hbd twins + the correspondence/PCS walls); 21 TEST_CASEs, M1-M5 killed |
| C_DEFAULT/compute_sad_c.c:103-193 + C_DEFAULT/sad_av1.c:36-64 (+ the :21-:40 helper) | SW1: the SAD wrapper instances - `nxmSadKernelHelper` (the svt_nxm_sad_kernel_helper_c verbatim port) + the sadMxN macro + all 22 instances, the sadMxNx4D macro + all 22 instances, and the OBMCSADMxN macro + all 22 instances | exact (hand) | compute_sad_c.c and sad_av1.c land 100% of their portable surface, grep-verified 0 of 66 missing; the landed sad4x4..64x64 ARE the sadMxN instances at those five sizes; the PAIRED-METRIC CAVEAT STATED (instances are transcription of the reference's own dispatch surface; the algorithm cores were already landed) |
| adaptive_mv_pred.c | AMVP1: the adaptive-MV-prediction candidate machinery in src/l5_motion/amvp.{h,cpp} (namespace motion::amvp) - `getBlockMv`/`clampMvRef`, the scan row/col/blk family, `hasTopRight`, `getRelativeDist`, `addTplRefMv`/`sortMvpTable`/`scanRowColLight`/`setupRefMvList`, `gmGetMotionVectorEnc`, `computeInterModeCtxLight`/`generateAv1MvpTable`/`getAv1MvPredDrl`, `recordSamples`/`av1FindSamples`, the overlappable counters, `isDvValid`, `refMvFromStack`/`findBest` | exact (hand) | 1,523 nb across 23 measured spans; 91 cases / 783 assertions; the struct walls threaded as TileInfo/BlockModeInfo/MbModeInfo/MacroBlockD/Av1Common/WarpedMotionParams/OrderHintInfo/TplMvRef/MvRefSetup carriers (the RE8A precedent); RED = LNK2019 x42 at the first full-API link; parks named: init_xd (74, the mi-grid wall), the mi-map mutation quartet (118), init_wm_samples (23), warped_motion_parameters (47) |
| av1me.c + mcomp.c + motion_estimation.c (the pure search/cost/SAD surface) | A3M: the pure motion-search surface in src/l5_motion/motion_search.{h,cpp} (namespace motion; Mv/MvLimits/SearchSite/SearchInfo/SearchResults/SearchArea/MeCandidate carriers, SearchCtx/MeCtx/PcsCtx windows) - the cost/range/site family (`setMvSearchRange`, the mv_err_cost family, `init3smotionCompensation`, `isMvIn`, `getMvpredVar`, `exhaustiveMeshSearch`, `diamondSearchSad`, `setSubpelMvSearchRange`), the mcomp cost/subpel family, the motion_estimation SAD aggregation quintet and the carrier driver helpers | exact (hand) | 1,361 nb across 44 spans; 41 TEST_CASEs; the NEW_DIAMOND_SEARCH block (av1me.c:397-:416, 20 nb) is DEAD in the pinned tree (no define) and excluded; M5 is an EQUIVALENCE finding (a boundary-equal probe leaves every candidate in-range); parks named: init_fn_ptr (66, the rtcd vtable wall), search_step_table (16), full_pixel_diamond (58), the OBMC subpel tree driver (126), the open-loop/prehme/HME/integer-search drivers and the intrabc hash search; the mcomp.h svt_mv_cost + rd_cost.c get_mv_joint twins duplicated from l16 (l5 cannot link l16) |
| mcomp.c:112-770 + av1me.c:708-1054 (the subpel helper/tree/OBMC surface) | P2-2 `4d36ac7` + P2-3 `bbf1b00` + P2-4 `bd6bc12`: `subpel_tree.{h,cpp}` - the nine mcomp.c helpers (`upsampledPrefError`, `checkBetterFast`, `checkBetter`, `firstLevelCheck`, `secondLevelCheckV2`, `upsampledSetupCenterError`, `firstLevelCheckFast`, `secondLevelCheckFast`, `twoLevelChecksFast`), both trees (`findBestSubPixelTreePruned`, `findBestSubPixelTree`) over `SubpelTreeCtx`/`SubpelTreeParams`, and the av1me.c OBMC surface (`obmcSearchStepTable`, `upsampledObmcPrefError`, `upsampledSetupObmcCenterError`, `findBestObmcSubPixelTreeUp` + `ObmcSubpelTreeParams`; `setupObmcCenterError` reused from A3M) | exact (hand) | G4c/G4d oracle `golden_p2search` (665 rows / 60,034 B; P2-1 `4b15189`): l5 `test_p2search_golden.cpp` replays 240 helper rows + 219 tree rows + 190 g4d rows, l6 `test_md_subpel_tree.cpp` binds the real pruned tree. Named deviations: `xd`/`cm` dropped (upsampled predictor injected as `SubpelVarParams::upsampledPredFn`; `is_scaled` an explicit parameter; variance/upsampled callables caller-supplied per the A3M Ruling 4 precedent); OBMC drops `xd`/`cm`/`mi_row`/`mi_col`/`is_second` (`refBuf` pre-resolved by the caller - the S5 ruling), 8-bit only, and `single_motion_search`'s OBMC arm is not wired (P2-8); l5 `220/220` cases / `102,074` assertions at P2-5 |
| motion_estimation.c:2888-2963, :2636-2735 (+ me_context.h:471-472, definitions.h:2036-2037, coefficients.c:291-310) | P2-5 `57d1dd9`: `motionEstimationB64` + `performGmDetection` in `me_drivers.{h,cpp}`; `PcsCtx` gains `rcMeAllowGm`/`gmEnabled`, `MeCtx` gains `tfMeExitTh`/`tfUsePred64x64OnlyTh`; `motion_search.{h,cpp}` exports `mvxt`/`mvyt` + the two conversion tables (`meIdx85To16x16Conversion`, `meIdx16x16ToParent32x32Conversion`) | exact (hand) | transcription oracle (the design's acceptable fallback), not golden rows: 66 GM assertions over the 480p 64-PU / >480p 16-PU walk + 1,128 ME-entry assertions; 13 mutations killed; named equivalences: single-ref and general candidate paths output-identical for `numOfRef` [1,0], and GM thresholds 4 -> 5 / 32 -> 33 (compared quantities are multiples of 4); no new `golden_p2search` or GATE rows |

| global_motion.c:38-45 `convert_to_params`; global_me.c:137-303/:305-318/:320-450 (P2-14a `b19692f`, 2026-12-17) | `src/l5_motion/global_motion.cpp:23-29`: `convertToParams` uses `floor(x + 0.5)` for the translation and affine terms (was C++ truncation toward zero at the half); `src/l5_motion/tests/test_motion.cpp:830` pins negative translation/affine half values. The l6 `global_me.{h,cpp}` GM estimator consumes this and the landed HM1/P2-5 GM parameter surface (no other l5 source change) | exact (hand) | RED: "P2-14a convertToParams negative translation and affine floor at the half" (l5, 1 case): 4 of 6 assertions failed (`model[0]` -261120 == -262144; `model[1]` -31744 == -32768; `model[3]`/`model[4]` -64 == -66); GREEN l5 221/221 / 102,080 assertions (live re-run at this docs pass); no G2/GATE/artifact change from l5 |

| none (no l5 source change) (P2-14b `47a36bb`, 2026-12-17) | P2-14b corrected the l17 `gmGetParamsCost`/`upscaleWmParams` transcription and wired the ROTZOOM GM through l17/l19; l5 `global_motion.cpp` and the l6 `global_me` (reference `global_me.c`) are unchanged since P2-14a | none | l5_motion stays 221/221 / 102,080 assertions (untouched; P2-14a count); no G2/GATE/artifact change from l5 |

## l6_pipeline (src/l6_pipeline/pipeline.cpp)

| SVT symbol | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| av1_tranform_two_d_core_c / quantize / iscan via l3 | `encodeFrameRecon4x4..64x64`, `encodeFrameAuto4x4..64x64`, `encodeFrameAuto4x4Q` + `encodeFrameRecon8x8Q..64x64Q` + `encodeFrameAuto8x8Q..64x64Q` (pipeline.cpp:1206 for the 32x32Q block, :1567 for Auto64x64Q) | adapted | composition: plane window (l1) + buildIntraPredictors (l4) -> int16 residual -> fwdTxfm2d -> invTxfm2dAdd; M1 availability + FR-series REAL recon top-right gather follow SVT's raster decode order; note: there is no encodeFrameRecon4x4Q in the tree (the 4x4 quantized API is encodeFrameAuto4x4Q alone, pipeline.h:59) |
| - | `decideBlockMode4x4/8x8/16x16/32x32/64x64` (pipeline.cpp:183/:269/:717/:739/:761) | policy | the RD-lite policy is OURS (RE5): all 13 intra candidates scored by `rdliteDecide` - variance<<4 distortion + the l16 intraFastCost rate term through the RDCOST macro (strict < tie-break), the lambda = q == 0 ? 0 : q; RE6 adds the angle-delta enumeration {-3..+3} for directional candidates at bsize >= 8X8; chroma UV stays SAD-only (the rung boundary); SVT's full RD is not ported; the primitives inside are 1:1 SVT |
| - | fixed `defaultScan*` for every block in the Q frame loops | policy | SVT selects scan order per mode/tx-type via get_scan_order; ours is fixed default scan (named in each loop's comment) |
| - | `NeighborContext` (filt_type plumbing) | policy | carries the two neighbor modes the generator shim needs; value semantics match enc_intra_prediction.c:186 |
| kf luma symbol emission via l7 (BSF1) | in `encodeFrameAuto16x16`/`encodeFrameAuto16x16Q` | adapted | per block in raster order: getKfYModeCtx (entropy_coding.c:1004-1021) from the DECIDED neighbor modes + writeKfLumaMode (:1026-1040) + angle delta (directional, delta 0) + writeFilterIntra flag=0 where filterIntraAllowed (mode_decision.c:108-119); allow_update_cdf = 1 forced, ends with odEcStopEncode - see the BSF4-fix coupling invariant (deviations, item 6) |
| token emission via l7 (TS3) | in the 16x16 Q path (`entropy::writeBlockCoeffs`, pipeline.cpp:1072) | adapted | skip = 0 for all blocks (no skip decision), NA-driven contexts, intra_dir = the decided mode; the ecfrm_* gate lines pin modes AND eobs AND coeffs AND recon AND the byte stream equal to the generator drive |
| per-geometry Q emission (FS3/FS4) | in `encodeFrameAuto4x4Q`/`encodeFrameAuto8x8Q`/`encodeFrameAuto32x32Q`/`encodeFrameAuto64x64Q` (the optional w/fc/na emission params; the per-block walk [partition iff the frame reads one][skip][kf mode + the angle-delta symbol][FI iff the predicate][writeBlockCoeffs]) | adapted | the walk shape mirrors encode_partition_av1 + encode_skip_coeff_av1 + encode_intra_luma_mode_kf_av1 + av1_write_tx_type + the token chain, order per the aom decodeframe.c read order; bit-exact vs the fs2S_* gate lines per size (the 64x64 emission-domain = the TX_64X64 scan contract via quantizeFp64x64Token, n_coeffs=1024 over the compacted 32-wide quadrant, full_loop.c:1262); named deviation: the Auto64x64Q keeps the 4096-wide facade for the legacy/GPU callers, the emission case runs the compacted token domain (the FS5d dual-domain follow-up) |
| running partition contexts (FS5a) | in the 8x8Q/32x32Q/64x64Q emission blocks (updatePartitionContext after each coded block; the 4x4Q/16x16Q emit no partition symbol - named) | adapted | coding_loop.c:1700-1713 semantics via l7; for uniform PARTITION_NONE grids the running ctxs coincide with fresh INVALID cells (the lookup bit at the leaf's own bsl is 0 for every square size - the mutation check proved the fixture discriminates wrong ctxs) |
| chroma emission (CS4/CS5b + RT fixes) | `decideBlockModeUv` (pipeline.cpp:1742; the size-generic CH3 UV D2 policy: 13 folded candidates, UV_CFL_PRED excluded, the loop bound at :1748) + `decideBlockModeUv16x16` (pipeline.cpp:1720, loop bound :1726) + the chroma-emitting Q walk (lumaB 8/16/32/64 -> UV tx 4/8/16/32 per av1_get_max_uv_txsize common_utils.h:142-149) | adapted | per luma block: [luma kf mode][uv_mode - ONE per block, the V TU shares the U decision][uv delta where gated][luma chain][U chain][V chain - U BEFORE V, three per-plane NAs]; the partition+skip surfaces landed in the chroma walk (CS5b), the leaf emission follows decode_partition tree order (RT6), the chroma FI flag surface (RT7-b); the chroma-ownership rule is_chroma_reference (common_utils.h:315-320) + the 4x4-frame NO-chroma / (1,1)-owner asserts; the walk-order inversion + the CS2 fixture mismatch were both caught by the gate |
| pic_operators.c + C_DEFAULT/picture_operators_c.c | PO1: `pipeline::picops` in src/l6_pipeline/picops.{h,cpp} - the two residual kernels (NO clamp, the uint16 wrap-cast), the three full-distortion kernels + the 32-single dispatcher (shift-free int64 SQR), the yv12 copy trio, `generatePadding16Bit` (struct-free; AN10 had named it excluded) | exact (hand) | 199 nb; 172 nb parked named (the pack2d/unpack2d dispatches - callees are PU1's packunpack - and the five EbPictureBufferDesc-walled pic drivers); memset32bit grep-verified DEAD; CS1 later routed the C_DEFAULT sibling's hadamard family + pictureCopy + copyWxh into the same file |
| C_DEFAULT/picture_operators_c.c:176-:262 | HB1 (l6 share): the hbd hadamard surface in picops - the two hb_col8 first/second-pass column helpers + `highbdHadamard8x8` (the lbd `hadamard4x4..32x32` landed at CS1) | exact (hand) | 75 nb (26 + 26 + 23); brief non-reproductions named (the ~47 nb hadamard guess did not reproduce - measured 23 nb at :238-:262); the 8-bit-discipline park RESOLVES |
| src_ops_process.c | SRC1: the source-ops TPL/SSIM-rdmult surface in src/l6_pipeline/src_ops.{h,cpp} (namespace pipeline::srcops) - `getNeighborSamplesDc` (:364-:376), `roundFloor` (:1453-:1462), `getOverlapArea` (:1423-:1451), `deltaRateCost` (:1464-:1490), `perpixelVariance` (:2151-:2156, the AN8 offs-folded instances), `rateEstimator` (:263-:276), `tplModelUpdateB` (:1496-:1549) + `tplModelUpdate` (:1555-:1582, the non-reset-i scan quirk verbatim), `tplMcFlowSynthesizer` (:1589-:1602), `generateLambdaScalingFactor` (:188-:234), `generateR0beta` (:1604-:1697), `setMbSsimRdmultScaling` (:2158-:2236) | exact (hand) | 380 nb ported of the file's 2,014; 1,449 nb parked named (the pcs/scs/me/tpl walls: the dispenser :524-:1200, tpl_mc_flow :1810-:1992, the kernel pair :2243-:2298); 31 TEST_CASEs / 164 CHECK sites; deviations named (one flat TplStatsCell array, the mefn dispatch replaced by the offs-folded instances at the live sizes); RED = LNK2019 x16; BRIEF CORRECTION: the brief's plane copy/pad helpers do not exist in this file |
| product_coding_loop.c / coding_loop.c / md_process.c | A6C: the coding-loop pure helpers in src/l6_pipeline/coding_loop_helpers.{h,cpp} - the neighbour-array update/copy/reset family, `setNics`/`setMdStageCounts`/the stage sorts, the NSQ/subsize/uv-txsize surfaces, the MV/ME helpers, the lambda chain + `av1LambdaAssignMd`, `setupMds`/`setupPcTree` and `updateCoeffCdf` | exact (hand) | 2,420 nb; 40 TEST_CASEs; the context-generation wall parked named |
| pd_process.c + pic_operators.c + coding_loop.c (the A6P remainder) | A6P: `pd_helpers.{h,cpp}` - the pd_process ref-management/skip-mode/sframe pure helpers (skip-mode gating, GM resolutions, pic-skipped, the ref-management slot state machine, sframe QP/positions, ref-list counts, past-picture search, delayed intra, ref-pics modulation), the pic_operators pack2d dispatches + five pic drivers, and the coding_loop.c CFL trio/composition/recon-copy helpers | exact (hand) | 1,062 nb charged to A6 (+42 to A2); 48 TEST_CASEs; the allocation/driver walls parked named |
| pd_process.c + pred_structure.c (the drivers) | A6Q: `pd_driver.{h,cpp}` + `pd_pred_struct.{h,cpp}` - the pd_process RPS/mini-gop/sframe/HME/overlay drivers and the pred_structure surface | exact (hand) | 2,902 nb; 13 commits; the struct-walled remainder parked named |
| coding_loop.c / entropy_coding.c inter surface (M1-a4b/a4c, 2026-12-17) | `encodeFrameInterQ` in `pipeline.h`/`pipeline.cpp` (`lumaB` 64 = the single 64x64 leaf, `lumaB` 32 = the 2x2 grid) + the inter emission seam in `inter_emission.{h,cpp}`: `writeForcedInterLeafSymbols`, `writeForcedInterGridLeaf`, `verifyForcedInter2x2Tile`; a4c6 `791343c` collapsed both forced walks onto the shared `writeForcedInterLeafSymbolsFor` / `InterGridState` / `fillLeafCarriers` / `derivedModeCtx` | adapted | forced-decision walk: LAST, NEARESTMV, MV=(0,0), EIGHTTAP_REGULAR, skip=0, TX_MODE_LARGEST. The mode block goes through the LANDED l7 inter writers (`writePartition`/`writeSkip`/`writeIsInter`/`writeRefFrames`/`writeInterMode`) - no second inter symbol implementation. `inter_emission.cpp` is the ONLY l6 TU including l7 `inter_symbols.h`: l16 `rate_est.h` SWITCHABLE_FILTERS macros collide with l7's InterpFilter enum. a4b: luma TX_64X64 runs the compacted 1024-position emission domain, U/V TX_32X32. a4c: root PARTITION_SPLIT ctx 12, leaf PARTITION_NONE ctx 8, single-ref P1/P3/P4 ctx 1 at TL then 2 at TR/BL/BR, mode_ctx 0/51/51/85 from l5 `computeInterModeCtxLight` over the extent-filled mi grid, luma TX_32X32 with the inter tx-type symbol (emitted at TL/TR where eob>0, legally skipped at BL/BR where eob=0), U/V TX_16X16 DCT_DCT (chroma never signals a tx-type); the read-back helper re-decodes the tile through l7 readers on fresh CDF state and memcmps `EcFrameContext` (covering `inter_ext_tx_cdf`) and `InterFc`. Tests: l6 360/360 (550,151 assertions at 791343c); l5 202/202 (2x2 `computeInterModeCtxLight` characterization in `test_amvp.cpp`) |
| mcomp.c subpel trees (P2-3 `bbf1b00`, 2026-12-17) | `MdSubpelParams` gains `int bsize` (ctx->blk_geom->bsize, set in `mdSubpelSearch`), and `src/l6_pipeline/tests/test_md_subpel_tree.cpp` binds l5 `motion::findBestSubPixelTreePruned` as `MdSubpelSearchFn` (`mdSubpelTreeBinding`); `mdSubpelSearch` + `readRefineMeMvs` run through the REAL tree (no test-local tree twin; `md_core.{h,cpp}`) | adapted | the binding is test-side (P2-8 owns the driver); 16 `g4c_mdc` rows match through `mdSubpelSearch` (the tree is compiled SVT; the `md_subpel_search` derivation is transcribed in `main_p2search.c`); 4 `readRefineMeMvs` rows are the `g4c_mdc` subset with allow_hp == 0 and an unclipped fullpel ME mv (ref border 32); pipeline target 362/362 cases / 551,583 assertions at P2-3 and unchanged through P2-6 |
| pipeline.cpp (`initRdliteFrameCtx`, P2-6 `87ab7cf`, 2026-12-17) | `l16_rdo::estimateSyntaxRate(&ctx->me, true, ...)` (is_i_slice = true, the intra-frame path) then `estimateIntraInterRate` fills the intra/inter flag family (the reference's `!is_i_slice` block does the same fill for inter frames) | exact (hand) | 5-line call-site change; the old 4 golden rows replay byte-identical; pipeline 362/362 / 551,583 unchanged; the l16 inter rate fill and `initFrameRateTables` land in l16_rdo (row above) |
| product_coding_loop.c `md_encode_block` inter spine + `product_full_mode_decision` stage-0 chooser + rate_est/inter_cost/enc_prediction consumers (P2-10a `abda317`, P2-10b `b84c009`, 2026-12-17) | new `inter_rate_bridge.{h,cpp}` (`buildDefaultInterRateTables`: the default frame-1 primary_ref NONE CDFs from l7 `initDefaultEcFrameContext` + `initDefaultInterFrameContext` into the l16 `FcSyntaxCdfs` carriers, unused families uniform-filled, then `l16_rdo::initFrameRateTables` approx_inter_rate 0); new `inter_decision.{h,cpp}`: `decideInterBlock64` (ME `motionEstimationB64` b64 0 with `meStaticB64Th=0`, 16-px ME border -> `generateAv1MvpTable` (empty stack, 1 ref) -> `chooseBestAv1MvPred` -> `injectInterCandidates` (II/OBMC/WM off) -> `mdStage0`/`fastLoopCore` over the real l17 `interPuPredictionAv1` + l16 `svtAomInterFastCost` -> `readRefineMeMvs` through `findBestSubPixelTreePruned` -> strict-< chooser -> `ClBlk` + trace), `chooseBestInterCandidate`, `runInterDecisionTrace`; `md_core.h` `FlCtx.driverCtx`; `inter_emission.cpp` `writeSearchedInterLeafSymbols` (searched 64x64 leaf through the l7 inter writers; `encodeMv(mv - predmv, allow_high_precision_mv 1)`); `pipeline.{h,cpp}` `encodeFrameInterQ` optional `searchedDecision` last param (default nullptr = forced path unchanged) | adapted | P2 deviation: the chooser is a strict-< first-min argmin over the MDS0 fast costs (not the MDS3 full cost; full RD is P3); ME/MVP/inject/mdStage0/prediction are the real landed functions; the P2 cell is one top-left 64x64 leaf with an empty AMVP stack, single ref LAST, II/OBMC/WM off, IFS off. Searched emission: single 64x64 leaf only (assert; lumaB 32 forces the forced path), prediction wall at the decided MV (`blk.block_mi.mv[0]`), residual chains unchanged. Reference-border contract: the decider and searched walk read reference pixels through the l17 predictor, which clamps MVs only at the UMV border and assumes an extended buffer - reference planes must be edge-replicated into padding by at least the MV/subpel reach (`extendBorders8`; 8-px padding suffices for artifact A; larger-MV cells need a larger UMV-border layer). `decideInterBlock64` chain stack is near the 1 MB default (l19 scratch on heap); empty DRL (`drl_ctx = {-1,-1}`); artifact A exercises NEARESTMV + NEWMV only. `dtrace` 6 rows replayed by `test_p2_10_decision.cpp` (3 cases / 272 assertions; P2-10a) + `test_p2_10b_search_emission.cpp` (1 case); l6_pipeline 366/366 / 551,870 at P2-10b (365/365 / 551,855 at P2-10a; was 362/362 / 551,583); `expected_rdo` 651,517 -> 652,194 B / 6,491 -> 6,497 lines; main GATE untouched |
| md_process.c:731-:734 + EbSvtAv1Enc.h:181-190 (P2-10c `9e16193`, 2026-12-17) | `coding_loop_helpers.{h,cpp}`: the l6 lambda chain now uses the reference bit-depth convention 8/10/12 - `computeRdMultBasedOnQindex` switches on `l15_rc::kEbEightBit/kEbTenBit/kEbTwelveBit`, `updateLambda` indexes `rdFrameTypeFactor[bit_depth != kEbEightBit]`, `av1LambdaAssignMd` passes `kEbEightBit`/`kEbTenBit`; `SvtFrameUpdateType` enum aligned to the reference ordinals (KF 0, LF 1, GF 2, ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6; was KF 0, GF 1, ARF 2, INTNL_ARF 3, LF 4); `pd_helpers.h` `kOverlayUpdate=4`/`kIntnlOverlayUpdate=5`/`kIntnlArfUpdate=6` (was 4), `pd_driver.h` duplicate removed | exact (hand) | fixes the P2-10 flagged lambda defect (bit_depth 0/1 -> q=-1 -> rdmult floor 3) and a wrong-order-enum bug beyond it (LF frames were on the 3.25 arf multiplier, ARF frames on the 3.2 inter multiplier); RED trip 35b 8/8 assertions failed (`computeRdMultBasedOnQindex(8, KF/GF/ARF/INTNL_ARF/LF, 100)` got -1 want 29748/29315/29315/28883/28883; `computeRdMult(p,100,100,8)` got 4294967295 want 33847; `computeRdMult(...,10)` got 4294967295 want 1; `ctx.full_lambda_md[0]` got 3 want 33847); RED trip 35c: `cl::SVT_AV1_LF_UPDATE` 4 want 1, GF 1 want 2, ARF 2 want 3, INTNL_ARF 3 want 6; `computeRdMultBasedOnQindex(8,1,100)` 29315 want 28883, `(8,3,100)` 28883 want 29315; cross-check bad 512 of 1,792; `pd::kIntnlArfUpdate` 4 want 6; existing trip 35/36 lambda pins moved 0/1 -> 8/10; GREEN filtered lambda/ordinal tests 10/10 cases / 333 assertions; ctest 20/20 @ 377.26 s at `9e16193`; main GATE 442 / 920,805 B diff 0; expected_rdo 652,194 B / 6,497 lines unchanged (dtrace case-0 lambda 33,847 intact; reproduces rdmult 28,883); `expected_p2search` 60,034 B / 665 rows; 12 `.obu` + artifact A bytes unchanged |
| coding_loop.c / mode_decision.c inter-grid surface (P2-11a `efc5168`, P2-11b `36d760e`, 2026-12-17) | `inter_grid_ctx.{h,cpp}` (new): `gridAmvp` = `svt_aom_generate_av1_mvp_table` over the extent-filled l5 owner grid (single ref LAST: stack, ref_mv_count, inter_mode_ctx), `drlCtx` = `av1_drl_ctx` (rd_cost.h:85-89), `drlContexts` = `blk->drl_ctx`/`drl_ctx_near` (mode_decision.c:3779-3798); `inter_decision.{h,cpp}`: `LeafGeom` parameterization of the P2-10 driver, `decideInterGrid2x2`, `runInterGridTrace`, `InterGridDecision`/`InterGridLeafDecision`; `inter_emission.{h,cpp}` `writeSearchedInterGridLeaf` (inter_emission.cpp:435 at `36d760e`); `pipeline.{h,cpp}` `encodeFrameInterQ` optional `searchedGrid` + `searchedAllowHighPrecisionMv` (lumaB == 32; `searchedGrid == nullptr` = forced a4c walk byte-for-byte unchanged) | adapted | per leaf the AMVP stack/DRL and mode_ctx/ref contexts come from the already-decided Z-order neighbours (left/right/top/bottom are the true 1/8-pel mb edges of the leaf); the b64-0 ME runs once on the 64x64 frame (85 PUs) and each 32x32 leaf subpel-refines its own PU slot; extent-filled l5 MbModeInfo + l16 InterBlockMi neighbour grids updated after each leaf; `writeSearchedInterGridLeaf` emits the forced a4c leaf walk + the searched suffix (gridAmvp mode ctx, `writeDrlIdx`, `encodeMv(mv - predmv, allow_high_precision_mv)` for NEWMV); emitted single-ref contexts come from `writeRefFrames` -> `getPredCdfSingleRefP*` -> `xd->neighbors_ref_counts` (FINDING below); fixed two latent P2-10 gaps: fast-cost callback `drl_index` reads `s->injCand[candIdx].drlIndex` (was hardcoded 0; inter_decision.cpp:684 at `36d760e`), 64x64 leaf `ampXd.n8_w/n8_h` 8 -> 16 (`set_mi_row_col` uses `mi_size_wide[bsize]`; no behaviour change on the no-neighbour TL leaf, P2-10 dtrace 254/254, artifact A unchanged); artifacts B `structural_inter_search64_g32.obu` 236 B sha256 EFB41736...4F4046 + `inter_search64_g32_recon.raw` 6,144 B sha256 E5505760...F508FC; `dtrace2` 4 rows replayed by `test_p2_11_grid_decision.cpp`; l6 8/8 filtered cases / 13,347 assertions at P2-11b (P2-11a 2/2 / 538; P2-10+P2-11 6/6 / 825); ctest 20/20 @ 373.52 s at `efc5168` and 374.82 s at `36d760e` (commit-message times); main GATE untouched 920,805 B / 442 lines |

| coding_loop.c / mode_decision.c / entropy_coding.c inter multi-reference + compound surface (P2-12a `a288161`, P2-12b `6257c43`, 2026-12-17) | `inter_decision.{h,cpp}`: `kMaxRefTypeIdx` 8 -> 29 (`MODE_CTX_REF_FRAMES_MV`), `refListMode` 1 = {LAST, BWDREF, LAST+BWDREF} (reference_mode SELECT), `InterRefsTraceInput`/`Output` + `runInterRefsTrace`, `InterCompoundTraceInput`/`Output` + `runInterCompoundTrace`, `InterDecisionInput` ref1 planes + `multiRef`/`enableMaskedCompound`, second ME list (pcs.refPicPtrArray[1][0] BWDREF), masked-compound injection (compCtrls totCompTypes = MD_COMP_TYPES / noSymDist = 1 -> injCompModes adds DIFFWTD group-1 candidates), `prepareMaskedCompound` (p0/p1 prediction through the real dispatcher; residual1/diff10; l17 `pickInterinterMask` with quantizer `y_dequant_qtx[100][1]`, fullLambda 33,847, useRate=1; picked wedge/mask written back), compound fields through runStage0/trace/fillClBlk, `decideInterCompoundBlock64`; `inter_emission.{h,cpp}` `InterSearchedMultiRefPlan` + `writeSearchedInterMultiRefLeafSymbols` (SELECT-mode ref bits, compound mode, drl + mv suffix for single/compound modes, final `writeCompoundMode` masked on / jnt off); `inter_rate_bridge.{h,cpp}` real `compound_type_cdf`/`wedge_idx_cdf` copies (was uniform rows) + heap-allocated `EcFrameContext` (17,440 B) / `InterFc` (2,274 B) / `FcSyntaxCdfs` (12,350 B) in `buildDefaultInterRateTables`; `pipeline.{h,cpp}` `encodeFrameInterQ` `ref1Y/U/V` + `searchedMultiRef` plan; `tests/test_p2_12_compound.cpp` | adapted | the first multi-reference + compound decision/emission path; `decideInterCompoundBlock64` runs the same driver over ref list {LAST=r1 slot 1, BWDREF=f0 slot 0, LAST+BWDREF} with reference_mode SELECT, masked compound on (DIFFWTD at BLOCK_64X64), jnt off, order hints off; chosen candidate 2 = NEAREST_NEARESTMV compound AVERAGE LAST+BWDREF, MV (0,0)/(0,0), dist 0, cost 274,676; `cmp` 16 is hybrid (candidate list + lumaFastDist from the port driver; compiled-SVT costs reproduce the 7 candidates exactly); named deviations: `svt_aom_calc_pred_masked_compound` not a separate port (`prepareMaskedCompound` equivalent), `performMdReferencePruning` not wired/exercised, group-1 emission pinned by l7 writers + G2 rows + trace only (no decoded masked block; P2-12d), reference-border contract 8 px, both inter frames single 64x64 leaf (TX_64X64 luma + TX_32X32 chroma), 8-bit 4:2:0 only; l6 P2-12a filtered 2/2 cases / 372 assertions at `a288161`, 408 at `6257c43`; mutations P2-12a 4/4, P2-12b 5/5 + 2 decode-failing; ctest 20/20 @ 373.15 s at `a288161`, 373.08 s at `6257c43`; GATE/expected_p2search unchanged |

| cabac_context_model.c:453-457 `default_uni_comp_ref_cdf` + definitions.h:1396-1410 `UniDirCompRef` + inter_cost.cpp:195-202 uni-dir rate reads (P2-12c `440d4ce`, 2026-12-17) | `src/l16_rdo/rate_est.h`: `UNIDIR_COMP_REFS` 2 -> 4 (`:231` at `440d4ce`; was `:226` at `6257c43`), so `uniCompRefFacBits`/`uni_comp_ref_cdf` are `[3][3][2]`/`[3][3][3]` (`:445/:532` at `440d4ce`); `inter_cost.cpp:195-202`'s `[1]`/`[2]` reads now index the real 3-column tables instead of aliasing `compRefFacBits`. `tools/golden_gen/rdo_shims.h`: same constant at `:338` at `440d4ce` (`:357` at `c19fbc4`), `uni_comp_ref_fac_bits`/`uni_comp_ref_cdf` at `:843/:923` (`:870/:950` at `c19fbc4`). `extract_rdo.ps1` +7 lines (append-only `default_uni_comp_ref_cdf` `Emit-Block`); `svt_rdo_gen.c` +7 lines (`:4085-4090` at `440d4ce`; all 4,085 old lines unchanged, common byte prefix 192,789 of 192,790 B - the old trailing blank line is the separator); `main_rdo.c` Section 16 `emit_uni_comp_ref_defaults` `:2322` (call `:2397`) at `440d4ce`; new `src/l6_pipeline/tests/test_p2_12c_rate_bridge.cpp` (+121 lines, 1 case: l7 `initDefaultInterFrameContext` + `pipeline::buildDefaultInterRateTables` vs the G2 Section 16 CDF/rate rows); `test_rdo_golden.cpp` +101 lines (P2-12c constant case + Section 16 replay; 17 -> 19 cases) | exact (hand) + compiled-SVT oracle | Reference `definitions.h:1396-1410`: LAST_LAST2 0, LAST_LAST3 1, LAST_GOLDEN 2, BWDREF_ALTREF 3 -> `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4` (`:1409`; `TOTAL_UNIDIR_COMP_REFS = 9` at `:1406` is a different enumerator). RED: `test_rdo_golden.cpp:1790` `REQUIRE(2 == 4)` and `:1809` `REQUIRE(t.size() == 11)` values `0 == 11`; `test_p2_12c_rate_bridge.cpp:70` `REQUIRE(cdfRows.size() == 3)` values `0 == 3` (message cites :69). GREEN: l16 363/363 / 7,066,398; l6 374/374 / 552,980; ctest 20/20 @ 376.80 s; GATE 442 / 920,805 B diff 0; p2search 665 / 60,034 B diff 0; 14 `.obu` unchanged. `expected_rdo` 658,222 -> 659,338 B / 6,518 -> 6,550 lines (+1,116 B / +32 rows; 567 changed, first 1-based line 5,125 `sr_inter_swi` - the messages' 5,124 is the 0-based index, last 6,455): `icf_comprate` 300/320, `icf_cost` 99/99, `icf_reftype` 84/112 (rt 8..28), `sr_inter_*` 84 (21 tags x 4: cbr cgi ci cm cr ct drl ib icm ii ii_m mm mm1 mvn rmv sr swi ucr w wii zvm); appended Section 16 at 6,519-6,550; sha256 `5675722A...3A23BC` -> `A625104BDBB1DF9900FB1DC04841425B569EB2E40E32F04FB4A2D9118D2A6717` |

| inter_prediction.c masked-compound prediction + l7 `writeCompoundMode` group-1 symbols (P2-12d `fe87e45`, 2026-12-17) | `src/l19_encoder/forced_inter_driver.{h,cpp}`: shared `encodeSearchedInter3Frame` (`forced_inter_driver.cpp:423`) with `encodeSearchedInterCompoundFrame` (`:633`, artifact C) and new `encodeSearchedInterMaskedFrame` (`:641`; header `:139`) - artifact C2 = artifact C frames 0/1 + frame-2 source = DIFFWTD_38 masked blend of r1 (LAST) / f0 (BWDREF) built via l17 `buildCompoundDiffwtdMask` + `blendA64Mask`; `main_rdo.c` Section 17 `emit_inter_masked_compound` (`:2394`, call `:2430`; +33 lines) emits `cmp` 17 (178 tokens, 7 candidates, hybrid as `cmp` 16); `test_p2_12_compound.cpp` +12/-2 (6 `cmp` rows; row 17 argmin 3, row-17 checks add 139 assertions); `test_p2_12_compound_artifact.cpp` C2 case (+128/-2; 1 case / 6,519 assertions: TU == `.obu`, frame-2 trace == `cmp` 17, recon == raw); artifact C2 `structural_inter_search64_masked.obu` 219 B sha256 `7B137ACDEB810509BDE1C0C268E5BEC77081D913BB29D738CFD62652F0F39332` + `inter_search64_masked_recon.raw` 6,144 B sha256 `1F0D56A44A3276A0F83E413784C4AD84F6D03BED41A7D3F0DC4B679E571D846D`; `verify_decode4.ps1` +118/-1 (577 -> 694 lines; `-InterSearchM 64`) | exact (hand) + decoded artifact | Group-1 symbols exercised by a decoded block: `comp_group_idx = 1` + diffwtd mask literal at 64x64 (no compound_type/wedge symbol: `is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` is false). Chosen block: 64x64 single leaf, NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0), comp_group_idx 1, COMPOUND_DIFFWTD (type 3), mask_type 0, lumaDist 0, cost 379,919 (avg cand 2: dist 348,496, cost 44,882,164). RED: `test_p2_12_compound_artifact.cpp:375` `readFileBytes(masked.obu)` -> `false` (1 case, 0 passed, 1 failed; assertions 2 | 1 passed 1 failed). GREEN: l19 22/22 / 66,829 (+6,519); l6 374/374 (messages: 552,980; +139 derived from the row-17 checks -> 553,119); ctest 20/20 @ 373.76 s. Decode (ffmpeg 8.0.1-full_build on PATH): `-InterSearchM 64` exit 0, 18,432 B = 3 frames, 9/9 planes 1:1 (F0 vs `ecs432_recon_*`, F1 vs `inter_search64_recon.raw`, F2 vs masked raw; re-run live at this docs pass); libaom-av1 cross-decode 18,432 B / 0 differing (sha256 `94BE9F8E82CE820FE10E16161AFFF34256827B5F649D2839149667FD92080100`; re-run live). Decoded F2 Y == DIFFWTD_38 blend(r1,f0) + residual (diff 0; inverse-mask blend differs 1,997/4,096). Mask-symbol mutation (tile tail bytes 216..218 = 7c 93 80): byte 217 bit 4 (0x93 -> 0x83) -> libdav1d exit 0 / 18,432 B, F2 Y 1,677/4,096, U 504/1,024, V 162/1,024 (2,343/6,144), F0+F1 0/12,288; libaom rejects frame 2 (12,288 B); byte 218 bit 7 / byte 216 bit 0 -> both decoders drop frame 2 (12,288 B). `expected_rdo` 659,338 -> 659,841 B / 6,550 -> 6,551 lines (+503 B; `cmp` 17 at 6,551; 659,338-byte prefix identical), sha256 `EC503468...5C2591C`; GATE/p2search diff 0; 14 old `.obu` unchanged; 15 `.obu` + 4 raws |

| enc_inter_prediction.c:540-584 `pick_interinter_seg` + inter_prediction.c:71-169, :2468-2477 + definitions.h:716-718 + model_rd_with_curvfit (:316-361, P2-8) (P2-12c2 `c19fbc4`, 2026-12-17) | `svt_rdo_gen.c` +168 lines appended (pre-P2-12c2 lines unchanged; common byte prefix 193,199 of 193,200 B): `negative_to_zero` `:4092`, `diffwtd_mask` `:4097`, `diffwtd_mask_highbd` `:4109`, `svt_av1_build_compound_diffwtd_mask_highbd_c` `:4170`, `..._mask_c` `:4186`, `svt_av1_wedge_sse_from_residuals_c` `:4201`, `pick_interinter_seg` `:4213` at `c19fbc4`; `extract_rdo.ps1` +17 lines (7 `Emit-Block` calls); `rdo_shims.h` +27 lines (top-of-file `MAX_SB_SIZE` 128, `MAX_SB_SQUARE`, `AOM_BLEND_A64_ROUND_BITS` 6, `AOM_BLEND_A64_MAX_ALPHA` 64, `DIFF_FACTOR_LOG2` 4, `DIFF_FACTOR` 16, `WEDGE_WEIGHT_BITS` 6, `MAX_MASK_VALUE` 64, RTCD pointer -> C-body maps; `InterCompCtrls.use_rate` at `:827`); `main_rdo.c` +108 lines: Section 18 banner `:2413`, `piSegFixture` `:2447`, `emit_inter_mask_pick` `:2484` (call `:2538`) at `c19fbc4`; new `src/l17_inter/tests/test_p2_12c_mask_golden.cpp` (157 lines, 1 case) replaying `pi_seg` through `inter::pickInterinterMask` with COMPOUND_DIFFWTD; +CMake | exact (hand) + compiled-SVT oracle | `pi_seg` 10 rows (14 tokens: tag, case, bsize, bw, bh, useRate, quantizer, fullLambda, inv, sumP0, sumP1, sumRes1, sumDiff10, maskType) appended at `expected_rdo` 6,552-6,561 after `cmp` 17; rows 0,3,5,7,9 -> mask_type 0 (DIFFWTD_38), rows 1,2,4,6,8 -> 1 (DIFFWTD_38_INV); both arms win on their intended fixture under SSE-only (useRate 0) and RD (`model_rd_with_curvfit`, useRate 1); README carries the full 10-row table. RED: `test_p2_12c_mask_golden.cpp:156` `REQUIRE(rows == 10)` values `0 == 10`. `expected_rdo` 659,841 -> 660,376 B / 6,551 -> 6,561 lines (+535 B; 10 appended, 0 changed/removed; 659,841-byte prefix identical), sha256 `08E16982009544A980E8368408452C33331DF1B9DBF011578A220D34AA4DF8DD`; `golden_rdo` re-run byte-identical (re-run live at this docs pass). l17 source count 199 cases at `c19fbc4` (198 + 1); the message's `198/198 / 165,666` is the stale-exe count and omits the new case (new case = 152 assertions -> 199 / 165,818 derived; see the count corrections). WEDGE arm NOT extracted (named blocker: precomputed wedge-mask family inter_prediction.c:1525-2223 ~700 lines + init + shim surgery); wedge selection pinned by the l17 fixed-sign transcription test + l7 writer tests / G2 `cmp` 12-15. `cmp` 17's trace keeps the driver-produced mask_type 0; the selection is now compiled-SVT-oracled at 64x64/32x32/8x8/16x16/32x8, and decoded C2 proves the decoder read mask_type 0 + comp_group_idx 1 |

| coding_loop.c / mode_decision.c inter motion-mode surface (P2-13a `3c74270`, 2026-12-17) | `inter_decision.{h,cpp}`: `InterDecisionInput.enableObmc`/`enableWarped` (`inter_decision.h:82-90`), `applyMotionModeHeader` (:734-736), obmc_mode 1 controls (:1296-1313; trans_face_off 0 named), real P2-8 `makeInjNsDrivers` over `ObmcRefineCtx` (:1406-1463), `precomputeObmcData` luma (:1485), OBMC `interPuPredictionAv1` (:851), `countOverlappableNeighbors` (:968-969), trace `motionMode`/`numProjRef` (:1703-1704); `inter_emission.{h,cpp}` `derivedOverlappableNeighbors` (:225) + `writeMotionMode` post-MV (:539-548; BLOCK_32X32); `pipeline.{h,cpp}` `encodeFrameInterQ` `motionModeLevel` (`pipeline.h:338`; `pipeline.cpp:2544`, assert :2556, adapter grid :2897-2904, plan fields :2962-2965); `coding_loop_driver.h` motion-grid args; new `tests/test_p2_13_motion_mode.cpp` (2 cases: dtrace3 replay :204, OBMC toggle :295) | exact (hand) + compiled-SVT oracle | `dtrace3` replay over the four appended rows (2/2/4/4 candidates; compiled-SVT == port costs on all 12; strict-< chosen index); `interFastCostCb` single-ref `refFrame[1]` -1 preserved (reference motion-mode rate gate `rf[1] != INTRA_FRAME`, `entropy_coding.c:1160`/`:1177`; previously mapped to 0 -> SIMPLE and OBMC identical) = wiring defect 2, fixed here; `obmc_mode 1` trans_face_off 0 named (the mdStage0 heuristic does not run); RED/mutation evidence in the P2-13a paragraph; l6 376/376 / 553,351 (+2 cases / +232; live re-run at this docs pass with CUDA bin on PATH); ctest 20/20 @ 373.26 s; GATE unchanged 442 / 920,805 B; expected_rdo 660,376 -> 661,202 B / 6,561 -> 6,565 lines |

| mode_decision.c:1752-1774 init_wm_samples + :1911-2049 wm refinement + :2641-2759 inject (P2-13b `2fe6b64`, 2026-12-17) | `inter_decision.{h,cpp}`: `InterDecisionInput.enableWarped` (`inter_decision.h:92`), wm_level 1 controls (`inter_decision.cpp:1413-1427`; reference `enc_mode_config.c:4467-4483`), `motion::amvp::initWmSamples` over the decided-neighbour grid into `wmSampleInfoNum` (`:1475-1493`), `WmRefineCtx` (`:1494-1528`) bound through `l16_rdo::makeInjNsDrivers` (`:1641-1651`), `toL17Wm` (`:827`), `predictInjected` (`:846`), `interPredictCb` (`:890`), `ClBlk` wm + `numProjRef` carry (`:1918-1931`); `coding_loop_driver.h:287-288`; `inter_emission.cpp:539-548` 3-symbol `writeMotionMode` (`inter_symbols.cpp:378`/`:391`/`:394`); `pipeline.cpp:2903`/`:2965` `motionModeLevel` 2; `tests/test_p2_13_motion_mode.cpp` dtrace4 replay (`:466`) + warped toggle (`:575`) | exact (hand) + compiled-SVT oracle | `dtrace4` replay over the 4 appended rows (nc 2/6/6/6 = 20 candidates; compiled-SVT == port costs on all 20; strict-< chosen index); WARPED_CAUSAL candidates injected/refined, `num_proj_ref` 0/1/2/3, AFFINE wm model carried on `ClBlk`; RED `warpedOn=false`: `numCands` 4==6 (leaf 1), `numProjRef` 0==1, `motionMode` 1==2, `fastCost` 384369209==384368482 (2 cases / 98 failed asserts of 367); M1/M2/M3 in the P2-13b paragraph; l6 380/380 / 554,090 (P2-13 filter 4/4 / 764; live re-run at this docs pass with CUDA bin on PATH); ctest 20/20 @ 373.93 s; GATE unchanged 442 / 920,805 B; expected_rdo 661,202 -> 662,336 B / 6,565 -> 6,569 lines; no l17/l16/l8/l7 source change |

| global_me.c:137-303/:305-318/:320-450 + global_motion.c:239-337/:364 + md_config_process.c:37 + mode_decision.c:2641-2759 + entropy_coding.c:3064-3097 (P2-14a `b19692f`, 2026-12-17) | new `src/l6_pipeline/global_me.{h,cpp}` (110 + 345 lines): `GmControls`, `GmMeView`, `GmResult`, `setGmControlsLevel4` (`global_me.cpp:159`), `correspondenceFromMvs` (`:83`), `setGlobalMotionField` (`:175`), `estimateGlobalMotion` (`:205`); `inter_decision.{h,cpp}`: `enableGm`/`gmRefY`/`gmRefStrideY` (`inter_decision.h:93-103`), `mePcs.gmEnabled` (`:1229-1232`), GM once after b64 ME before leaves (`:2301-2338`), `InterGridDecision` gm fields (`inter_decision.h:219-225`), `gmMd[1]`/`gmWmtype[1]`/`icPcs.gm_wmtype[1]`/`nsCtrls.gmTypeRf0` (`:1464-1472`), `gmSkipIdentity` true (`:1570`), shear gate (`:879-884`), `fl.gm_type_rf0` (`:1816`); new `tests/test_p2_14a_gm.cpp` (2 cases: dtrace5 replay :201, GM toggle :313) | exact (hand) + compiled-SVT oracle | `dtrace5` replay over the 4 appended rows (nc 3/2/2/2 = 9 candidates; compiled-SVT == port costs on all 9); GM oracle: `gmApplied` 1, `gmWmtype` 1 TRANSLATION, `gmEstWmmat` (-262144,-131072,65536,0,0,65536), `gmWmmat` (-131072,-262144,65536,0,0,65536), 64 correspondences, refSad 153,960; TL chooses GLOBALMV (-32,-16) (393,728,703 vs NEWMV 394,030,021; equal luma 3,073,904), TR/BL/BR NEARESTMV (-32,-16); RED l5 convertToParams separate; M1 setGmControlsLevel4 enabled=0 (2 cases / 49 failed of 272), M2 swap removed (2 cases / 37 failed of 312); l6 380/380 / 554,090 (P2-14 filter 2/2 / 312; live re-run); ctest 20/20 @ 374.82 s; GATE unchanged 442 / 920,805 B; expected_rdo 662,336 -> 663,011 B / 6,569 -> 6,573 lines; no l7/l16/l17/l18 source change |

| none in l6 src; new `tests/test_p2_14b_gm_rot.cpp` (2 cases) (P2-14b `47a36bb`, 2026-12-17) | no l6 source change: the P2-14b ROTZOOM fix is in l17 (`gmGetParamsCost`/`upscaleWmParams`), the warp arm in l19 and the 19-byte V6 header/scrub in l8; l6 only gains `tests/test_p2_14b_gm_rot.cpp` (`:252` gmrot + dtrace6 replay against `decideInterGrid2x2`, independent shear-quad transcription at `:238`/`:359-374`, header quantization round-trip checks; `:381` enableGm toggle) | exact (hand) + compiled-SVT oracle | `gmrot` + 4 `dtrace6` rows replayed (12 candidates = 4 leaves x 3: NEARESTMV/NEWMV/GLOBALMV; compiled-SVT == port costs on all 12; strict-< chosen index 2 at every leaf); oracle: ROTZOOM model (-221184,228352,65418,6908,-6908,65418), 64 correspondences, refSad 91,890, all four leaves GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), shear-gate luma 1,675,360/2,576,560/1,799,056/1,339,520; `enableGm=0` -> TL NEWMV, nc 3 -> 2, no mode-15/23 candidates; M5/M6 source mutations in the P2-14b paragraph; l6 382/382 / 554,466 (P2-14b filter 2/2 / 376 assertions; live filter re-run at this docs pass: 2/2); ctest 20/20 @ 375.10 s; GATE unchanged 442 / 920,805 B; expected_rdo 663,011 -> 663,938 B / 6,573 -> 6,578 lines; no l7/l16/l18 source change |

| P2-15a IFS decision surface (entropy_coding.c:1614-1631 `write_mb_interp_filter`, :1530-1573 `svt_aom_get_pred_context_switchable_interp`, :3532-3537 switchable header field; md_config_process.c:126-135 `y_dequant_qtx`) | `inter_decision.{h,cpp}`: `InterDecisionInput.enableIfs` (`inter_decision.h:110`), `InterDecisionCand.interpFilters` (`:146`), `DecisionState.ifsLevel` (`:336`), `wirePrediction` (`inter_decision.cpp:676` `mdsDoIfs` / `:690` `interpolationFilter` / `:723` `switchableInterpFacBits`), `applyMotionModeHeader` (`:758-765`: header SWITCHABLE + `ifsLevel = 1`), `fillInterCostCtx` (`:784` `c.ifs_level`), `prepareDecisionState` 8-bit `y_dequant_qtx[256][8]` from `l15_rc::dcQuantQtx`/`acQuantQtx` (`:376`, `:811-813`; `predC.yDequantQtx` `:669`), `predictInjected` (`:872`, pack writeback `:917`), `interPredictCb` (`:932` `fastCand[ci].interp_filters`), `buildAmvp` (`:1121` `icXd.mi = &l16Grid[miRow*16+miCol]`), `runStage0` (`:1807`/`:1809`), `buildTrace` (`:1930`); `inter_emission.{h,cpp}`: `InterSearchedLeafPlan` fields (`inter_emission.h:112-115`), `fillSearchedLeafCarriers` (`:156`), `writeSearchedInterGridLeaf` `writeMbInterpFilter` (`:553`); `pipeline.{h,cpp}` `encodeFrameInterQ` `ifsLevel` (`pipeline.h:339`; `pipeline.cpp:2545`, assert `:2560`, plan fields `:2976-2980`); new `tests/test_p2_15_ifs.cpp` (2 cases `:192`/`:279`, 265 assertions) | exact (hand) + compiled-SVT oracle | `enableIfs = 1` runs the l17 `interpolation_filter_search` inside every candidate prediction and charges the switchable rate; the pack is carried through `blockMi.interpFilters` -> `inj.interpFilters` -> `fastCand[].interp_filters` -> trace/grid/ClBlk. Two missing surfaces surfaced by the first probe (SIGSEGV in `svt_aom_inter_fast_cost`): (a) 8-bit `y_dequant_qtx` rows (l17 `modelRdForSb` reads `[baseQIdx][1]`); (b) `InterCtxXd.mi` must be the current cell slot (`svt_aom_get_pred_context_switchable_interp` indexes `mi[-1]`/`mi[-miStride]`). dtrace7 replay: 4 rows / 7 candidates (nc 2/1/2/2), compiled-SVT == port costs, chosen 1/0/1/1; all chosen packs 65537 (EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH), candidates also hit 0 (REGULAR) and 131074 (SHARP). Toggle `enableIfs=0` keeps pack 0 / drops the switchable rate; M6 `ifs_level=0` kills 2/2 cases and 15/265 assertions; l6 384/384 / 554,731 (+2 cases / +265); ctest 20/20 @ 373.93 s; GATE unchanged 442 / 920,805 B; expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines; no l7/l16/l17/l18 source change |

| inter-intra decision surface (entropy_coding.c:5241-5269 `writeInterIntraBlock`; enc_intra_prediction.c:86-225 unavailable-edge defaults) (P2-15b `e75d75b`, 2026-12-17) | `inter_decision.{h,cpp}`: `InterDecisionInput.enableInterintra` (`inter_decision.h:121`), II fields on `InterDecisionCand`/`MdCand`/`BlockModeInfo` (`:160-163`), `applyMotionModeHeader` SPS bit (`inter_decision.cpp:843-845`), `fillIiIntraBuffers` (`:546`), TL-only `iiEnabled`/`interIntraCfg` + `InterIntraSearchCtx` + `inter::initIiMasks()` (`:1541-1560`), `makeInjNsDrivers` gate (`:1857`), `interFastCostCb` II fields (`:1105-1110`); `inter_rate_bridge.cpp:97-99` real II CDF copies; `inter_emission.{h,cpp}` II plan fields (`inter_emission.h:120-124`), `ref_frame[1] = INTRA_FRAME` (`:158`), `writeInterIntraBlock` (`:545`); `pipeline.{h,cpp}` `encodeFrameInterQ` `interintraLevel` (`pipeline.h:340`; `pipeline.cpp:2545`, assert `:2563`, plan `:2990`); new `tests/test_p2_15_ii.cpp` (2 cases `:178`/`:241`, 299 assertions) | exact (hand) + compiled-SVT oracle | TL 32x32 inter-intra: TL candidates are 2 ordinary + 2 II twins (NEARESTMV/NEWMV); the SPS `enable_interintra_compound` bit charges `interintra_cdf` on every allowed 32x32 candidate; non-wedge 32x32 II emits `wedge_interintra` 0; top-left intra predictors use the exact AV1 unavailable-edge defaults (DC 128 / V 127 / H 129 / SMOOTH 127-129) instead of the briefed constant 128; dtrace8 replay 4 rows / 10 candidates (compiled-SVT == port costs on all 10), chosen TL candidate 3 NEWMV (26,-4) DC II cost 2,527,390; `enableInterintra=0` toggle; M3 intrapred-128 mutation fails the replay (TL II luma 13,872 vs 13,808, cost 2,527,390 vs 2,519,198); l6 386/386 / 555,030 (+2 / +299); ctest 20/20 @ 373.69 s; GATE/`expected_p2search` unchanged; expected_rdo 664,574 -> 665,380 B / 6,582 -> 6,586 lines; no l5/l8/l16/l17/l18 source change |

| inter_rate_bridge.cpp CDF fill (P3-1 `6bbd2f3`, 2026-12-17) | `src/l6_pipeline/inter_rate_bridge.cpp`: `buildDefaultInterRateTables` loops `MAX_TX_CATS` (was 3) x `TX_SIZE_CONTEXTS` 3 (was 2) and `TXFM_PARTITION_CONTEXTS` (was 15) filling `tx_size_cdf` / `txfm_partition_cdf` with uniform placeholder rows; no other l6 source change in P3-1 | exact (hand) | the fast-cost path does not read the new rows; l7 owns no default tx-size / txfm-partition CDF tables yet, so the real defaults + `allowUpdateCdf` are the P3-7 follow-up (replaced by the P3-7a real defaults at `964107d`, row below); l6_pipeline stays 386/386 / 555,030 at `6bbd2f3`; no golden/artifact change |

| product_coding_loop.c:7980-8033 + C_DEFAULT/picture_operators_c.c:53-71 (P3-2 `8ffa80f`, 2026-12-17) | `src/l6_pipeline/rd_dist.{h,cpp}` (55 + 46 lines): `pipeline::calcScrToReconDistPerQuadrant` (`rd_dist.cpp:8`) over `QuadDistInput`; four quadrants `c + (r << 1)`; `quadrantSize = sqSize >> 1`; chroma added only when `hasUv && uvMode <= 1 && quadrantSize > 4`; over the landed `picops::spatialFullDistortion`; `tests/test_p3_2_rd_dist.cpp` (148 lines, 2 cases / 106 assertions); `av1_l6_pipeline_tests` CMakeLists adds `rd_dist.cpp` + the test; `tools/golden_gen` `extract_p3rd.ps1` +7 lines, `p3rd_shims.h` +52, `main_p3rd.c` +103 (Section 5 `rd_quad`), `svt_p3rd_gen.c` +77 (739 -> 816 lines / 31,435 -> 35,453 B LF-only), `expected_p3rd.txt` +12 rows (59 -> 71 rows / 9,981 -> 10,701 B sha256 `F54316AA...52488930`) | exact (hand) + compiled-SVT oracle | 50 nb; `rd_quad` 12 rows (sq_size 4/8/16/32/64 + rect 8x16, has_uv 0/1, uv_mode 0/1/2, offset origins; 96x96 luma / 48x48 chroma stride fixture); 16-bit kernel arm declared stub under the port's current 8-bit fold (`SVT_EFFECTIVE_HBD_MD 0`); that fold is a PORT choice, not a reference pin: the reference non-RTC default has `HIGH_BIT_DEPTH = 1` (`EbConfigMacros.h`; 10/12-bit qtx tables + HBD bodies live there), so HBD/lossless stay P4-9/P4-10; test pins quadrant order by single-pixel perturbations + chroma gates; RED `test_p3_2_rd_dist.cpp(19,10): error C1083: 'rd_dist.h'`; GREEN P3-2 2/2 / 106, l6_pipeline 388/388 / 555,136 (was 386/386 / 555,030), l16_rdo P3-1 7/7 / 8,339, ctest 20/20 @ 382.98 s; 10/10 mutations killed; GATE/expected_rdo/expected_p2search/21 `.obu` + 10 raws unchanged; internal `QuadDistInput` carrier until P3-10. HBD wording corrected in the P3-2b/P3-3 pass (was "pinned `CONFIG_ENABLE_HIGH_BIT_DEPTH 0`"; the P3-2 record at `8ffa80f` used the older wording) |

| rd_cost.c:84-474, :1206-1231, :1233-1328 + coefficients.c/h + encode_txb_ref_c.c + cabac_context_model.c/h + md_rate_estimation.c/h + entropy_coding.h (P3-2b `e65830b`, 2026-12-17) | `src/l16_rdo/rd_cost.{h,cpp}`: `TxbEstimateCtx` / `TxbCoeffBufs` / `TxbEstimateIn` / `TxbEstimateOut` (`src/l16_rdo/rd_cost.h:206-272`), `txbEstimateCoeffBitsPd0` (`rd_cost.cpp:420`; 23 nb, `svt_aom_txb_estimate_coeff_bits_pd0` `rd_cost.c:1206-1231`), `txbEstimateCoeffBits` (`rd_cost.cpp:439`; 85 nb, `svt_aom_txb_estimate_coeff_bits` `rd_cost.c:1233-1328`) over the landed `costCoeffsTxb`/`costSkipTxb` chain; 179 non-blank port lines in `rd_cost.{h,cpp}` + 20 in `rate_est.{h,cpp}`; `tests/test_p3_2b_txb.cpp` (505 lines at `1caa85a`, 6 cases / 875 assertions); row-count case bumps in `test_p3_1_full_cost.cpp` (5 -> 9 tags), `test_md_inject.cpp` (`fillAllTokenCdfs` 5 tables), `test_rate_est.cpp` (5-table loop + br-cdf clamp + `brRate[4+1]`); `av1_l6_pipeline_tests` CMakeLists adds the test; `tools/golden_gen`: `extract_p3rd.ps1` 147 -> 235 lines / 9,202 -> 17,008 B (`Emit-Block` 47 -> 104), `p3rd_shims.h` 379 -> 559 lines / 15,467 -> 24,186 B, `main_p3rd.c` 693 -> 1,136 lines / 32,466 -> 53,438 B, `svt_p3rd_gen.c` 816 -> 3,598 lines / 35,453 -> 230,488 B LF-only, `expected_p3rd.txt` +184 rows (71 -> 255 rows / 10,701 -> 21,819 B sha256 `86668997...1AF5D4844`) | exact (hand) + compiled-SVT oracle | 23 + 85 nb; golden_p3rd Sections 6-9: `txb` 95, `txb_pd0` 76, `txb_comp` 5, `txb_upd` 8; luma subres shift, chroma not, `eob == 0` -> `av1_cost_skip_txb`, component arms write only selected outputs, pd0 literal `reduced_transform_set_flag = 0`; two latent defects fixed (the two defect rows below): `FcTokenCdfs`/`coeffFacBits` to `L16_TX_SIZES`, `coeffBrCdf` `AOMMIN(tx_size, TX_32X32)`; RED C2065/C4430/C2146 then first-row `CHECK(out.y == r[22])` `0 == 12226`, cb `0 == 240`, cr `0 == 575`; GREEN P3-2b 6/6 / 875, l6_pipeline 394/394 / 556,011 (was 388/388 / 555,136), l16_rdo 370/370 / 7,076,629, ctest 20/20 @ 377.99 s; 16/16 mutations killed; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged; default rate tables (reference CDF-derived; replay from l7 defaults + port routines); G2 `cr_ctx` stays on its first-4-table LCG fixture; `TX_SIZES` stays 4 as G2 tag; `golden_p3rd` `setvbuf` unbuffered + `svt_aom_init_iscan`; HBD wording corrected; no HBD/lossless |

| entropy_coding.c:983-990, :1004-1021, :1097-1104, :1126-1143, :1883-1908 + common_utils.c:134-148 + rd_cost.c:1475-1494 + product_coding_loop.c:958-964 (P3-3 `ecbf2b6`, 2026-12-17) | `src/l16_rdo/rd_cost.{h,cpp}`: `CodingLoopContextIn` / `CodingLoopContextState` (`src/l16_rdo/rd_cost.h:288-314`), `codingLoopContextGeneration` (`rd_cost.cpp:476`; 19 nb); `src/l16_rdo/inter_ctx.{h,cpp}`: `getSkipContext` (`inter_ctx.cpp:387`; 7 nb), `getSkipModeContext` (`:396`; 7 nb), `getIntraInterContext` (`:405`; 15 nb), `getKfYModeCtx` (`:425`; 17 nb), `intraModeContext` (`:382`; 15 nb; l16 twin of l7's table), reusing the P2-7a `collectNeighborsRefCounts` (`:353`); `src/l6_pipeline/coding_loop_helpers.{h,cpp}`: `FastLoopInitState` (`coding_loop_helpers.h:863`), `productCodingLoopInitFastLoop` (`coding_loop_helpers.cpp:2235`; 6 nb; the parked note is retired); `src/l6_pipeline/md_core.cpp`: file-local `isInterSinglerefMode` copy removed (+2/-9 net -7), call sites `:1929` / `:2313` use `l16_rdo::isInterSinglerefMode`; 164 non-blank port lines across the seven non-test files; `tests/test_p3_3_ctxgen.cpp` (171 lines at `1caa85a`, 2 cases / 401 assertions); row-count bumps in `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` (10 tags); `av1_l6_pipeline_tests` CMakeLists adds the test; `tools/golden_gen`: `extract_p3rd.ps1` 235 -> 250 lines / 17,008 -> 18,292 B (`Emit-Block` 104 -> 113), `p3rd_shims.h` 559 -> 572 lines / 24,186 -> 25,080 B, `main_p3rd.c` 1,136 -> 1,333 lines / 53,438 -> 61,901 B, `svt_p3rd_gen.c` 3,598 -> 3,738 lines (3,463 non-blank) / 230,488 -> 236,535 B LF-only, `expected_p3rd.txt` +24 rows (255 -> 279 rows / 21,819 -> 24,183 B sha256 `B0B16575...A686A21175`) | exact (hand) + compiled-SVT oracle | golden_p3rd Section 10 `ctxgen` 24 rows (6 scenario classes x 4 availability, through reference `product_coding_loop_init_fast_loop`); pointer-null vs availability split (skip/skip_mode read `above_mbmi`/`left_mbmi` without flags; collect and intra/inter consult flags; kf-Y reads `xd->mi[-1]`/`xd->mi[-mi_stride]`); first fixture entangled availability with inter/intra so M17 survived -> reworked, 21/21 mutations die; RED C2182/C2065 `InterBlockMi` then first-row `CHECK(st.context.intraLumaTopCtx == r[28])` `81 == 0`, left `82 == 0`, isInter `83 == 0`, skipMode `84 == 0`, skipCoeff `85 == 0`; GREEN P3-3 2/2 / 401, l6_pipeline 396/396 / 556,413 (was 394/394 / 556,011), l16_rdo 370/370 / 7,076,630, ctest 20/20 @ 375.64 s; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged; transient l6 `svtPmeSadLoopKernel` `4067 == 4066` flagged, not reproduced; `tx_size_cdf`/`txfm_partition_cdf` placeholders still P3-7; HBD wording as corrected; no switch-over |

| product_coding_loop.c:695-752, :754-953, :5520-5845, :6772-6962, :6635-6665 + full_loop.c:1793, :2033-2497 + ac_bias.c:197 + transforms.c:50-90 + common_utils.c/h + coding_loop.c:69 + pic_operators.c/h + picture_operators_c.c + C_DEFAULT/picture_operators_c.c:53-71 (P3-4 `2ef76a3`, 2026-12-17) | `src/l6_pipeline/md_core.cpp` (746 nb): `av1GetMaxEob` `:3881`, `invTransformReconWrapper` `:3892`, `pictureCopyY/Cb/Cr` `:3927/:3937/:3948`, `av1PerformInverseTransformReconLuma` `:3982`, `av1PerformInverseTransformRecon` `:4031`, `getEffectiveAcBias` `:4220`, `skipChromaRateEst` `:4233`, `flRealEstimateTransform` `:4348`, `flRealQuantizeInvQuantize` `:4362`, `flRealInvTransformRecon` `:4377`, `bindRealFullLoopLeaves` `:4391`, `getStartEndTxDepth` `:4401`, `performDctDctTx` `:4423`, `svtAomFullLoopUv` `:4602`, `fullLoopCore` `:4837`; `src/l6_pipeline/md_core.h` (87 nb): `FullLoopLeaves` `:176`, `FlCtx::fullLoopLeaves` `:469`, `MdCandBf::blk_y_has_coeff` `uint16_t` `:331`, full-loop window fields; `src/l16_rdo/rd_cost.h` (+6/-6): drops the duplicate `kComponent*` constants, `#include "full_loop.h"` `:32` (the copy lives at `src/l16_rdo/full_loop.h:85-90` since `ea1300b`); `mdStage1/2/3` `(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)` `md_core.cpp:281/:316/:426`; `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (1,008 lines, 8 cases / 401 assertions; CMake adds it); row-count bumps `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` 10 -> 14 tags; `tools/golden_gen`: `extract_p3rd.ps1` 250 -> 288 lines / 18,292 -> 21,835 B (`Emit-Block` calls 112 -> 137, +25 calls + 1 `Emit-Lines-To`), `p3rd_shims.h` 572 -> 846 lines / 25,080 -> 40,923 B, `main_p3rd.c` 1,333 -> 1,970 lines / 61,901 -> 91,950 B (Section 11 `:1435`, `emit_fl_recon_luma` `:1661`, `emit_fl_recon` `:1712`, `emit_fl_tx` `:1789`, `emit_fl_loop` `:1839`, `emit_full_loop` `:2347`, `svt_aom_build_tx_org()` call `:2367`), `svt_p3rd_gen.c` 3,738 -> 5,426 lines / 236,535 -> 326,758 B LF-only, `expected_p3rd.txt` +30 rows (279 -> 309 rows / 24,183 -> 27,418 B sha256 `9D067E33...964ED32`) | exact (hand) + narrowed compiled-SVT oracle (fixture leaves, named) | 834 nb (746 + 87 + 1); reference-body nb 58 + 195 + 308 + 166 for recon_luma / recon / perform_dct_dct_tx / full_loop_core (plus full_loop_uv 2033-2497, get_start_end_tx_depth 6635-6665, skip_chroma_rate_est 1793, get_effective_ac_bias 197 and the leaf helpers); real leaves bound by `bindRealFullLoopLeaves(ctx, &quantCarrier)` (`transforms::estimateTransformN2` + `l16_rdo::quantizeInvQuantize` over a `QuantInvQuantCarrier` + `invTransformReconWrapper`); fixture leaves exact formulas in `main_p3rd.c:183/:197/:224` and `test_p3_4_full_loop.cpp:188/:198` (`coeff = residual*8`; q = 93 DC / 112 AC = `dc/ac_qlookup_QTX[100]`, `quant = trunc(coeff/q)`, `recon_coeff = quant*q`, eob = last nonzero scan + 1; `rec = clip(pred + recon_coeff/8)`); `golden_p3rd` Section 11 = `fl_recon_luma` 5 + `fl_recon` 5 + `fl_tx` 6 + `fl_loop` 14 (FNV-1a 64 over block planes, 0x5A sentinels); real-leaf bridge tests at `test_p3_4_full_loop.cpp:781` (eob/quant/recon + `full_dist == (SSD_Y+SSD_U+SSD_V)<<4` + `full_cost == RDCOST(33847,total_rate,full_dist)`), `:868` (zero-residual row: `full_cost 1190 / total_rate 18 / full_dist 0 / skip_mode 1` + 3 recon digests), `:915` (`mdStage3` null-fallback == direct `fullLoopCore`); drivers leave `fullLoopFn` null -> P2 decision path unchanged, 21 `.obu` + 10 raws byte-identical; bug fix `blk_y_has_coeff` `uint8_t` -> `uint16_t` (defect row below); init defect `svt_aom_build_tx_org`/`buildTxOrg` (defect row below); RED C2039/C3861 then 3/8 cases 28/401 assertions -> GREEN P3-4 8/401, l6 406/406 / 558,139, l16 370/370 / 7,076,636, ctest 20/20 @ 376.34 s; 11/11 mutations killed; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B unchanged |

| mode_decision.c:3882-4132 + definitions.h:1595-1612 (is_intra_mode / is_inter_mode / is_inter_compound_mode / is_inter_singleref_mode) + Source/Lib/Codec/inter_prediction.h:390 have_nearmv_in_inter_mode + Source/Lib/Codec/rd_cost.h:85 av1_drl_ctx + md_process.c:29 uni_psy_bias + mode_decision.c:3384-3393 `svt_av1_allow_palette` + mode_decision.c:3875 `derive_ssim_threshold_factor_for_full_md` (P3-5 `5d2778d`, 2026-12-17) | new `src/l6_pipeline/full_mode_decision.{h,cpp}` (79 + 237 lines; 213 nb = `.cpp` 174 + `.h` 31 + `md_core.h` 8): `FullMdBlk` `full_mode_decision.h:47`, `FullMdEnv` `:57`, `kFullMdRefTypes` 29 `:40`, `productFullModeDecision` `full_mode_decision.cpp:77` (`fillBlockModeInfo` `:37`, `copyWm` `:66`, `svtAv1AllowPalette` `:29`, strict-< loop `:90-104`, unipred bias `:95-98`, cost write `:109-114`, INTER commit `:121-173`, INTRA `:176-187`, TX/skip `:190-226`); `src/l6_pipeline/md_core.h`: `MdcWmParams` `:114`, `MdCand::drl_index` `:161`, `MdCand::wm_params[2]` `:163` (+12 lines); `tests/test_p3_5_full_md.cpp` (330 lines / 286 nb, 2 cases / 1,325 assertions; `kInputs` 78 / `kCols` 144 `:75-76`; `full_md_drl` `:83`, `full_md` `:98`); `av1_l6_pipeline_tests` CMake adds `full_mode_decision.cpp` + the test; row-count bumps `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` 14 -> 16 tags; `tools/golden_gen`: `extract_p3rd.ps1` 288 -> 304 lines / 21,835 -> 23,287 B (`Emit-Block` calls 137 -> 145, +8), `p3rd_shims.h` 846 -> 976 lines / 40,923 -> 47,088 B, `main_p3rd.c` 1,970 -> 2,382 lines / 91,950 -> 115,567 B (Section 12 `:1938`, `emit_full_md_drl` `:1955`, `emit_full_md` `:2006`, `emit_full_loop` `:2347`, `main` `:2362`; column comment `:1979-2005`; `av1_ref_frame_type` single-ref shim `p3rd_shims.h:971`; gates `:939`/`:956`/`:963`), `svt_p3rd_gen.c` 5,426 -> 5,708 lines / 326,758 -> 341,079 B LF-only, `expected_p3rd.txt` +31 rows (309 -> 340 rows / 27,418 -> 34,388 B sha256 `880F37EA...641C34F`) | exact (hand) + compiled-SVT oracle | 213 nb; `golden_p3rd` Section 12 = `full_md_drl` 12 (4 stacks `{700,700,500,100}`, `{500,500,700,100}`, `{640,640,639,640}`, `{640,639,640,639}` x refIdx 0..2; `REF_CAT_LEVEL` 640 boundary rows; 8 tokens) + `full_md` 19 (145 tokens = tag + 144 columns; 78 inputs `r[0..77]`, 66 outputs `r[78..143]`; 19 cases listed in the P3-5 narrative and the row table below); `generateMdStage0Cand` (`md_inject.cpp:1549`, P2 test `test_md_inject.cpp:4091`) and `av1DrlCtx` (`md_slices2.cpp:428`) were already landed in P2 (P3-5 adds compiled-SVT `full_md_drl` rows and pins `av1DrlCtx` through the winner's `drl_ctx`/`drl_ctx_near` commit); named gates in `full_mode_decision.cpp`/`p3rd_shims.h`: SSIM selector `:84`, palette copy `:180`, bypass_encdec coeff copy `:231`, compound winner at pd_pass 1 `:143`, compound `av1_ref_frame_type` `p3rd_shims.h:972`; RED: first-build pass (2 cases / 1,325 assertions) after intermediate C2039 compile failures -> 24/24 mutations killed; GREEN P3-5 2/1,325, l6 406/406 / 558,139, l16 370/370 / 7,076,636, ctest 20/20 @ 388.93 s; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B unchanged |

| coding_unit.h:179-181 `BlkStruct.y_has_coeff` `uint16_t` (P3-4 defect fix, `2ef76a3`, 2026-12-17) | `src/l6_pipeline/md_core.h:331`: `std::uint16_t blk_y_has_coeff` (was `std::uint8_t`; reference `BlkStruct.y_has_coeff` is `uint16_t`, `u_has_coeff`/`v_has_coeff` are `uint8_t`, `coding_unit.h:179-181`); the 32x32/depth 0..1 rows keep the low bits, the 64x64 tx-depth 2 rows carry 16 TUs (`tx_blocks_per_depth[BLOCK_64X64][2] = 16`), so a byte mask would silently drop TX 8..15; `tools/golden_gen/p3rd_shims.h:507` `uint16_t y_has_coeff`; `main_p3rd.c:1687` / `:1745` cast the 0xA5A5 / 0x0F masks into `uint16_t` | exact (hand) + compiled-SVT oracle | bug caught by the oracle: the `fl_recon_luma` mask rows 0/1 (0x0F/0x05) and the 64x64 depth-2 0xA5A5 rows forced the width fix; `av1PerformInverseTransformReconLuma` reads `cand_bf->y_has_coeff & (1 << txb_itr)` (`md_core.cpp:4003`; `MdCandBf::y_has_coeff` is `uint16_t`, `md_core.h:218`), while `av1PerformInverseTransformRecon` reads `ctx->blk_y_has_coeff` / `blk_u_has_coeff` / `blk_v_has_coeff` (`:4096` / `:4158` / `:4170`; `FlCtx::blk_y_has_coeff` at `md_core.h:331` is the fixed `uint16_t`); no 32x32/depth 0..1 behavior change; replay and oracle both serialize the full `uint16_t` mask (row tokens `yMask` 0x0F / 0x05 / 0xA5A5 / 0x01) |

| transforms.c:50-90 `Position tx_org` + `svt_aom_build_tx_org` (P3-4 oracle/replay init defect, `2ef76a3`, 2026-12-17) | `tools/golden_gen/main_p3rd.c:2367` calls `svt_aom_build_tx_org()` in `main()`; `src/l6_pipeline/tests/test_p3_4_full_loop.cpp:139` calls `pipeline::buildTxOrg()` (`src/l6_pipeline/coding_loop_helpers.cpp:575`; declared `coding_loop_helpers.h:276`) before the rows; `md_core.cpp` reads `txOrg[bsize][is_inter][tx_depth][txb_itr]` at `:3994-3995`/`:4039-4040`/`:4081-4083`/`:4437-4438`/`:4633-4635`; `extract_p3rd.ps1:261` `Emit-Lines-To` extracts `Position tx_org` + `svt_aom_build_tx_org` verbatim (`transforms.c:50-90`; `svt_aom_build_tx_org` at `:55`) | exact (hand) + compiled-SVT oracle | init defect caught before commit: neither the oracle `main()` nor the replay built the table, so every TU origin was (0,0) and the M2 mutation (`recon is_inter=false`) survived; after the init call was added, M2 is killed by the 64x64 depth-2 inter digest (quad vs raster order of the 16 TUs); also caught the P3-4 fixture's chroma residual stride bug (`eob_u 84 == 85`, `eob_v 113 == 73`, `full_dist 6,342,944 == 12,188,320`) before the replay went green |

| product_coding_loop.c:4059-4071, :4475-4503, :4534-5037, :5039-5146, :5148-5220, :5222-5371, :6635-6674, :6772-6962 + definitions.h:547 + coding_unit.h:179 (P3-6 `27fa48a`, 2026-12-17) | `src/l6_pipeline/md_core.cpp` (+497/-42; 552 nb = `.cpp` 497 + `.h` 55): `rightSignedShift` `:4216`, `getEndTxDepth` `:4407`, `searchDctDctOnly` `:4434`, `getStartEndTxDepth` `:4458`, `flFullCostCtx` `:4496`, `initTxCandBf` `:4534`, `updateTxCandBf` `:4563`, `txTypeSearchDctOnly` `:4591`, `performTxPartitioning` `:4789`, `fullLoopCore` `:5314` (TX dispatch `:5350-5371`); `src/l6_pipeline/md_core.h` (+55/-3): `FlCtx` TX-search fields `:482-495` (`txsPrevDepthCoeffExitTh`, `txsIntra/InterClassMaxDepthSq/Nsq`, `txsQuadrantThSf`, `cand_bf_tx_depth_1/2`, `tx_depth`, `txb_itr`, `txb_1d_offset`), declarations `:906`/`:921`/`:939`; `src/l6_pipeline/tests/test_p3_6_full_tx.cpp` (741 lines, 3 cases / 1,062 assertions; CMake +2/-1 adds it); `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` section 7 rewritten (70/-16); row-count bumps `test_p3_1_full_cost.cpp` (+9/-5) / `test_p3_2b_txb.cpp` (+5/-2) 16 -> 19 tags + tag counts (22/19/27); `tools/golden_gen`: `extract_p3rd.ps1` 304 -> 323 lines / 23,287 -> 24,967 B (`Emit-Block` 145 -> 158, +13 P3-6 bodies), `p3rd_shims.h` 976 -> 1,048 lines / 47,088 -> 50,250 B (+93/-21; `TxsControls`/`TxtControls` `:735-758`), `main_p3rd.c` 2,382 -> 2,974 lines / 115,567 -> 147,368 B (+531/-5; Section 13 banner `:2360`, `emit_tx_dct_only` `:2531`, `emit_tx_start_end` `:2604`, `emit_full_tx` `:2695`, `main` `:2950`), `svt_p3rd_gen.c` 5,708 -> 6,752 lines / 341,079 -> 399,046 B (+1,044 / +57,967 B LF-only; TX bodies `:4907-6237`), `expected_p3rd.txt` +68 rows (340 -> 408 rows / 34,388 -> 44,492 B sha256 `C6722D8A...AFCC70`; first 34,388 B byte-identical); `docs/p3_full_rd_design_2026-12-17.md` +126/-8 (P3-6 execution note + P3-4/P3-5 doc corrections) | compiled-SVT oracle (Section 13) + hand-pinned rows | DCT-only TX search (`only_dct_dct` arm): `getEndTxDepth`, `searchDctDctOnly`, all `getStartEndTxDepth` arms, `initTxCandBf`/`updateTxCandBf`, `txTypeSearchDctOnly` narrowed to DCT_DCT, `performTxPartitioning` (tx_depth loop, depth-1/2 buffers, prev-depth exit, per-TU coeff bits + distortion, tx-size-bits RD, quadrant_th exit, best-depth write-back), `fullLoopCore` dispatch; shared `flFullCostCtx`; `rightSignedShift`; RED LNK2019 `pipeline::mdc::searchDctDctOnly` (test_p3_6_full_tx.obj), GREEN P3-6 3/3 / 1,062, P3-4 8/8 / 417, l16_rdo 370/370 / 7,076,640, ctest 20/20 @ 376.92 s; 10/10 mutations killed; named gates: intra TXS + multi-type TXT (P3-6b assert), ac_bias/SSIM asserted out; `updateTxCandBf` 16-byte `quant_dc_y` copy (ref 64-byte over-copy); TX_64X64 TX-domain distortion stride/cap 32; FLAGGED P3-1 `xd->n8_w/n8_h` `>>3` vs ref `>>2` defect NOT fixed (fix + re-baseline at P3-10; `main_p3rd.c:388-389,471-472,624-625` at `964107d`; `full_tx` rows set `bsize>>3` at `:2766-2769`); no switch-over |

| md_rate_estimation.c:228-236 + cabac_context_model.c:750,786 + md_config_process.c:297-331 (reused `initFrameRateTables`) (P3-7a `964107d`, 2026-12-18) | `src/l6_pipeline/inter_rate_bridge.{h,cpp}` (+19/-12 `.cpp`, +14/-10 `.h`): `copyFamily(syn->tx_size_cdf, ifc->tx_size_cdf)` / `copyFamily(syn->txfm_partition_cdf, ifc->txfm_partition_cdf)` at `:123-124` replace the P3-1 uniform-row loops; two `static_assert`s on the l7/l16 byte-layout equality `:26-32`; `buildDefaultInterRateTables` `:50`; `l16_rdo::initFrameRateTables` call `:158` (defined `src/l16_rdo/md_inject.cpp:1795`); header scope comment `:19-31` (remaining uniform families y_mode / cfl_* / restore / intrabc); `src/l6_pipeline/tests/test_p3_7_tx_cdfs.cpp` (166 lines, 2 cases / 114 assertions; CMake +2/-1 adds it); row-count bumps `test_p3_1_full_cost.cpp` (+8/-6) / `test_p3_2b_txb.cpp` (+4/-2) 19 -> 20 tags + `tx_cdf` 4; `tools/golden_gen`: `main_p3rd.c` +66 (Section 14 banner `:2893`, `emit_tx_cdf` `:2913`, `#include "tx_cdfs_ref.inc"` `:249`, call `:2972`), `tx_cdfs_ref.inc` new 18 lines / 1,285 B, `expected_p3rd.txt` +4 rows (408 -> 412 rows / 44,492 -> 44,628 B sha256 `2B97AB04...3F53ECB`; 44,492-byte prefix byte-identical); `docs/p3_full_rd_design_2026-12-17.md` +78 | compiled-SVT oracle (Section 14) + hand-pinned rows | the bridge now derives the real `txSizeFacBits` / `txfmPartitionFacBits` through `svt_aom_get_syntax_rate_from_cdf` (`md_rate_estimation.c:228-236`) from the l7 real defaults; `tx_cdf` rows 0/1 hash the reference table bytes, rows 2/3 the derived fac bits (counts 36/42); RED first complete run 2 cases / 0 passed / 2 failed (28 assertions / 15 passed / 13 failed; stale l7/bridge objects, fixed by touch+rebuild), then bridge `SIGSEGV - Stack overflow` (`InterRateTables` on the stack, now heap); GREEN P3-7 2/2 / 114, l6 P3* 25/25 / 4,305, l7 103/103 / 97,676, l16 370/370 / 7,076,640, ctest 20/20 @ 376.93 s; 6/6 mutations killed; deviations: P3-7b not started, remaining uniform families, oracle + l7 copies are separate committed artifacts, no switch-over (drivers consume none of the real rates; 21 `.obu` unchanged) |

## l7_entropy (src/l7_entropy/entropy.cpp)

| SVT symbol (file:line) | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| svt_od_ec_enc_* encoder family (bitstream_unit.c:77-408) | `odEcEncReset`/`odEcEncodeBoolEqQ15`/`odEcEncodeBoolQ15`/`odEcEncodeCdfQ15`/`odEcEncDone`/`odEcEncTell`/`odEcEncTellFrac` | exact (hand) | verbatim semantics; named deviations: OD_MEASURE_EC_OVERHEAD #if blocks omitted (upstream 0), EB_UNLIKELY -> plain if, NOINLINE dropped, asserts dropped; two explicit static_cast<int16_t> where SVT's C narrows implicitly |
| OdEcEnc struct (bitstream_unit.h:101-120) | `OdEcEnc` + `OdEcWindow` | exact (hand) | verbatim member layout |
| od_ec_dec family (third_party/aom_dsp entdec.c:78-283) | `OdEcDec`, `odEcDecInit`, refill/normalize, `odEcDecodeBoolQ15`/`odEcDecodeCdfQ15`, `odEcDecTell` | exact (hand) | vendored aom_dsp subtree; explicit casts where SVT's C narrows; see deviation: od_ec_dec_bits_ |
| update_cdf (cabac_context_model.h:76-105) | `updateCdf` | exact (hand) | the one CDF adaptation primitive; rate = 4 + (count>>4) + (nsymbs>3), counter capped at 32 |
| aom_write_symbol (bitstream_unit.h:265-279), aom_stop_encode (:245-253) | `odEcWriteSymbol`/`odEcStopEncode` + `AomWriter` | adapted | nsymbs==2 -> bool(cdf[0]) routing + allow_update_cdf adaptation verbatim; buffer_parent/ownership glue dropped (caller assigns ec.buf) |
| aom_reader family (bitreader.c:14-22, bitreader.h:84-98) | `AomReader`/`odEcReaderInit`/`odEcReadCdf`/`odEcReadSymbol` + `odEcReadBit` (p=16384) | adapted | reader struct shape deviates from the vendored one (see deviations, item 7); ACCT_STR dropped |
| BlockSize enum (definitions.h:883-905), PredictionMode intra subset (:1169-1204), FilterIntraMode (:1295-1302), TxSize/TxType/TxSetType/TxClass/PartitionType/PlaneType | layer enums | exact (hand) | full SVT BlockSize mirrored because filter_intra_cdfs indexes by it; l0_core::BlockSize stays the project-minimal variant |
| svt_aom_get_kf_y_mode_ctx (entropy_coding.c:1004-1021) | `getKfYModeCtx` | exact (hand) | flattened: neighbor modes as explicit args (SVT reads from xd) |
| encode_intra_luma_mode_kf_av1 (:1026-1040) + angle-delta (:1032-1037) | `writeKfLumaMode`/`readKfLumaMode` | exact (hand) | ctx pair passed in; reader returns the decoded mode + raw delta symbol |
| filter-intra pair (:5047-5060) + predicate (mode_decision.c:108-119) | `writeFilterIntra`/`readFilterIntra`/`filterIntraAllowed`(+Bsize) | exact (hand) | CONFIG_ENABLE_FILTER_INTRA=1 resolved from the non-RTC defaults (EbConfigMacros.h:203) |
| default CDF tables (cabac_context_model.c:59, :87, :134-155, :157, :594-596, :614, :618, :801-1860) | `EcFrameContext` tables + `initDefaultEcFrameContext` (COPY_CDF of :740-767 slice; TD5b: the coefficient tables bucket-selected via the getQCtx mirror of :1907-1918) | exact (hand) | kf_y/angle_delta/filter_intra(_mode)/partition/skip tables + intra_ext_tx_cdf whole [3][4][13][17]; the 13 token families carried as the 4-bucket *_buckets.inc files mechanically split from the committed svt_gen.c extracts (no hand-transcribed values), bucket[idx] = get_q_ctx(base_q_idx) per the spec's init_coeff_cdfs |
| svt_aom_partition_cdf_length (entropy_coding.c:922-930), partition_plane_context (:945-960), encode_partition_av1 (:962-978), update_partition_context (coding_loop.c:1700-1713), gather cdfs (cabac_context_model.h:373-405) | `partitionCdfLength`/`partitionPlaneContext`/`writePartition`/`updatePartitionContext`/`partitionGather*` | exact (hand) | forced split writes NOTHING; gathered 2-symbol XOR branches with the temporary's adaptation discarded; INVALID 0xFF -> 0 |
| aom read_partition (decodeframe.c:1266-1293) | `readPartition` | adapted | aom decoder semantics, out-of-tree arbiter (no aom code extracted); gathered reads non-adapting |
| av1_get_skip_context (:983-989) + encode_skip_coeff_av1 (:995-1000) | `getSkipContext`/`writeSkip`/`readSkip` | exact (hand) | read twin = aom read_skip_txfm (decodemv semantics, arbiter); SEG_LVL_SKIP implicit-1 branch deferred with segmentation |
| LUMA DCT_DCT token chain (entropy_coding.c:355-544) | `writeTxbCoeffs`/`readTxbCoeffs` | exact (hand) | writer = svt write path, reader = aom decodetxb.c read_coeffs_txb symbol-for-symbol (incremental lower-level/br contexts, group-start derivation) |
| get_txb_ctx (entropy_coding.c:248-315) | `getTxbCtx` + `DcSignLevelCoeffNa` NA model | adapted | above[64]/left[64] flat uint8, packed (dc_sign << 6 | cul_level), sweep + OR-accumulate; txb_skip_ctx = 0 (whole-block TUs, :298-299); skip_contexts/chroma branches ported but dead for our luma case |
| eb_av1_nz_map_ctx_offset[19] (coefficients.c:24-303) + level helpers (coefficients.h:28-200) | `getNzMag`/`getNzMapCtxFromStats`/`getLowerLevelsCtx`(+Eob)/`getBrCtx`(+Eob)/`getPaddedIdx` + nz_map_ctx_offset.inc | exact (hand) | the full per-position pointer array (an initial hardcoded [TX_SIZES][26] guess was caught by the gate); nz-map is_eob position-only branch verbatim |
| svt_av1_txb_init_levels_c (rd_cost.c:93-105) | `txbInitLevels` | exact (hand) | abs/clamp level init, TX_PAD_2D state |
| svt_aom_get_nz_map_contexts_c (C_DEFAULT/encode_txb_ref_c.c:17-44) | `getNzMapContexts` | exact (hand) | |
| write_golomb (entropy_coding.c:236-243) + aom read_golomb twin | `writeGolomb`/`readGolomb` | exact (hand) | read twin from aom decodetxb.c; gate-enumerated byte-identical over [0,65535] (TD2) |
| tx-type surface (entropy_coding.c:317-353, common_utils.c:195-209, cabac_context_model.c:34-50) | `writeTxType`/`readTxType`/`getExtTxSetType`/`getExtTxSet`/`getExtTxTypes` + ExtTx tables | exact (hand) | reader mirror = aom decodetxb.c av1_read_tx_type; gated by getExtTxTypes > 1 AND base_q_idx > 0; DCT_DCT through eset 2 (DTT4_IDTX, 5 symbols, reduced_tx_set=1 intra) |
| default_inter_ext_tx_cdf (cabac_context_model.c:316-333), EXT_TX_SETS_INTER (definitions.h:1103) | A4C1 `da45cb1`: `inter_ext_tx_cdfs_default.inc` (mechanical extract via the extended tools/extract_palette_cdfs.ps1 span list; palette/seg .inc outputs byte-identical) + `inter_ext_tx_cdf[4][TX_SIZES][CDF_SIZE(TX_TYPES)]` in `EcFrameContext` + memcpy in `initDefaultEcFrameContext` + memcmp in `ecFrameCdfsEqual` | exact (hand) | a4c inter tx-type CDFs (no intra_dir dim); row 0 zero; [1] = 16-symbol rows, [2] = 12-symbol rows, [3] = `AOM_CDF2(16384/4167/1998/748)` for TX_4X4/8X8/16X16/32X32 (readers store AOM_ICDF; [3][TX_32X32][0] = 32020); TX_64X64 folds to the DCTONLY set (no symbol); [3][TX_32X32] = AOM_CDF2(748) carries the a4c luma DCT_DCT symbol 1 |
| writeTxType/readTxType inter branch + trailing `is_inter` through the coefficient chain | A4C2 `710267f`: `writeTxType`/`readTxType` trailing `int is_inter = 0` (inter selects `inter_ext_tx_cdf[eset][square_tx_size]`, no intra_dir; reader inverts through `av1ExtTxInv`); A4C3 `404e668`: trailing `int is_inter = 0` on `writeTxbCoeffs`/`readTxbCoeffs` and `writeBlockCoeffs`/`readBlockCoeffs` (both read overloads), threaded to the tx-type call inside the COMPONENT_LUMA branch only | exact (hand) | the default 0 reproduces every intra stream byte-for-byte; chroma is byte-identical for is_inter=0/1 (the tx-type symbol is luma-only, entropy_coding.c:374-376); reading an inter stream with is_inter=0 desyncs (inter row never adapted, CDFs unequal); l7 97/97 cases (95,182 assertions) at a4c2, 98/98 (97,521) at a4c3/791343c |
| odEcWriteLiteralBit(s) (bitstream_unit.h:255-263) | `odEcWriteLiteralBit`/`odEcWriteLiteralBits` | exact (hand) | |
| uv_mode surface (entropy_coding.c:1077-1095 write, decodemv.c:823-837 read) | `writeUvMode`/`readUvMode` + the ComponentType enum | exact (hand) | CS1b: ctx = [cfl_allowed][luma_mode] (the DECIDED luma mode); alphabet UV_INTRA_MODES - !cflAllowed = 14 at bsize <= 32x32 / 13 at 64x64; default_uv_mode_cdf (cabac_context_model.c:105) + uv_mode_cdfs_default.inc |
| uv angle delta (:1087-1092, decodemv.c:830-833) | `writeUvAngleDelta`/`readUvAngleDelta` | exact (hand) | bsize >= 8X8 AND the FOLDED mode directional; gate enumerated over the full 14-mode domain; GATED OFF in our emission (write emits nothing, read consumes nothing and returns -1) |
| component threading | ComponentType through writeTxbCoeffs/readTxbCoeffs/writeBlockCoeffs/readBlockCoeffs + the chroma txb_skip_ctx offset-7 branch live (get_txb_ctx :310-314, ctx {7,8,9} enumerated; the 10-branch dead - named) | adapted | six component-dim table families, the [PLANE_TYPES] rows selected by ComponentType; the tx-type symbol is LUMA-only in-chain (entropy_coding.c:374-376); write_cfl_alphas (:1060-1071) DEFERRED - dead in our emission |
| SYM1 the palette + segmentation symbol surface | six palette CDF families + the EcSegProbs struct (cabac_context_model.c:477-:586, the nine mechanical .inc extracts via tools/extract_palette_cdfs.ps1), `allowPalette` + `getPaletteBsizeCtx` (the pinned FINDING: the reference's bsize >= BLOCK_8X8 gate is ENUM order, not geometry - BLOCK_4X16/16X4 pass it), `deltaEncodePaletteColors`, `writeUniform`/`readUniform` + `readLiteralBits`, `writePaletteColorsY`/`readPaletteColorsY` + the local indexColorCache twin (DUPLICATED from l13 - l7 cannot link l13), `writePaletteModeInfo` (uv continuation PARKED - the pinned writer emits no uv palette, entropy_coding.c:4371), the fast-context family twin (palette.c:639-776, duplicated), `tokenizeColorMap` (palette.c:781-828) + `packMapTokens` + `getColorIndexContext` + `decodeColorMapTokens`, the wb trio duplicated into l7 + `rbRead*` + `writeSegFeatures`/`readSegFeatures`, `getSegmentId`/`updateSegmentationMap`/`getSpatialSegPrediction`/`negInterleave`/`negDeinterleave`/`writeSegmentId`/`readSegmentId` | exact (hand) | SVT-side 634 nb (481 new-to-the-port + 153 duplicated with l13) + 242 nb aom reader twins (out-of-tree, not in the denominator); THREE roundtrip-caught defects named (the SY8b cdf-row pointer indexed the ELEMENT dimension instead of the [ctx]-th ROW; the SY9 seg-enabled bit was a parameter where the reader must read it itself and FORCE update_map=1/temporal=0/update_data=1 at PRIMARY_REF_NONE; an out-of-range fixture map value was the fixture's bug); parks named: write_palette_colors_uv (does not exist in the pinned encoder), the uv palette families landed-but-unreachable (DCE'd upstream), the seg TEMPORAL path (the SVT writer SVT_ERRORs on it, entropy_coding.c:4895-4903) |
| entropy_coding.c (the inter symbol family) | A5E: the inter symbol + context surface in src/l7_entropy/inter_symbols.{h,cpp} - the comp-index/group, skip-mode, intra-inter, motion-mode, inter-mode/drl, mv-component/encode_mv, switchable-interp, ref-mode/comp-ref/uni-ref/bwdref/single-ref context family and `writeRefFrames`, with the 19 inter CDF default extracts | exact (hand) | 818 nb; 24 TEST_CASEs; the frame-header/tile writers stay parked named; coverage-only (the inter decisions are not wired into the intra-only emission) |
| entropy_coding.c (the frame-header/tile writers) | A5H: `header_symbols.{h,cpp}` - the frame-header/tile-info writer surface (restoration/segmentation/loopfilter/cdef/quantization, tile limits/cols/rows/info, render-size/superres/frame-size/profile/bitdepth, sequence header/color config/GM/film-grain/uncompressed header, the primitive bit writers) | exact (hand) | 1,831 nb; 33 TEST_CASEs; coverage-only (the emission's header walk stays the ratified v1/v2/v3 path) |

| entropy_coding.c:5277-5338, :1633-1638 + default_compound_type_cdf / default_wedge_idx_cdf (cabac_context_model.c:393-422) (P2-12a `a288161`, 2026-12-17) | P2-12a compound CDFs + writers in `inter_symbols.{h,cpp}`: `compound_type_cdf` / `wedge_idx_cdf` fields on `InterFc` with mechanical default extracts `inter_compound_type_cdfs_default.inc` / `inter_wedge_idx_cdfs_default.inc`; `InterMbMi` += `interinter_type`/`wedge_index`/`wedge_sign`/`mask_type`; `writeCompGroupIdx`, `writeCompoundIndex`, `writeCompoundType` (symbol = type - COMPOUND_WEDGE = 2), `writeWedgeIdx` (16), `writeWedgeSign` (literal bit), `writeDiffwtdMaskType` (1 literal bit), `writeCompoundMode` (is_any_masked_compound_used gating, jnt-off compound_idx==1 assertion, group-0 cmp_idx vs group-1 compound_type/wedge_idx/sign/mask) | exact (hand) | 3 new `test_inter_symbols` cases (compound/wedge default rows; `writeCompoundMode` walk vs oracle; no-second-ref no-op + wedge sign/mask bit widths); l7 101/101 cases / 97,587 assertions; the comp-index/group context getters were already landed (A5E/P2-7a); the writers mirror the reference aggregate, no second symbol source |
| entropy_coding.c:1614-1631 `write_mb_interp_filter` + :1530-1573 `svt_aom_get_pred_context_switchable_interp` (P2-15a `51e0ab7`, 2026-12-17) | no l7 source or test change in P2-15a: `writeMbInterpFilter` already landed in A5E (`inter_symbols.cpp:586`; declared `inter_symbols.h:364`) and is now emitted by l6 for artifact F1 (`inter_emission.cpp:553`) after the motion-mode / compound group; l7_entropy stays 101/101 cases / 97,587 assertions | exact (hand) | the switchable filter symbol is gated by the frame-header `interpolation_filter` (SWITCHABLE) and by `isInterpNeeded` (WARPED_CAUSAL / nontranslation GLOBALMV skipped); the l7 writer itself is unchanged - the P2-15a bitstream deltas are the l8 header/SPS bits + the l6 emission; the writer was already covered by the l7 `test_inter_symbols.cpp` case `writeMbInterpFilter gates + per-dir symbols` (`:883`) |

| cabac_context_model.c:375-391 `default_interintra_cdf` / `default_interintra_mode_cdf` / `default_wedge_interintra_cdf` + entropy_coding.c:5241-5269 `writeInterIntraBlock` (P2-15b `e75d75b`, 2026-12-17) | `inter_symbols.{h,cpp}`: 3 new mechanical extracts `inter_interintra_cdfs_default.inc` (4 lines / 290 B), `inter_interintra_mode_cdfs_default.inc` (7 / 378) and `inter_wedge_interintra_cdfs_default.inc` (7 / 649) -> `InterFc` families `interintra_cdf` / `interintra_mode_cdf` / `wedge_interintra_cdf` (`inter_symbols.h:267-269`) + `initDefaultInterFrameContext` memcpy (`inter_symbols.cpp:148-151`); `InterMbMi` += `is_interintra_used` / `interintra_mode` / `use_wedge_interintra` / `interintra_wedge_index` (`inter_symbols.h:237-240`); `writeInterIntraBlock` (`inter_symbols.cpp:1189`; declared `inter_symbols.h:498`) | exact (hand) | gate `enable_interintra_compound && is_interintra_allowed` (bsize 8x8..32x32, mode NEARESTMV..NEWMV, rf0 > INTRA, rf1 <= INTRA); writes `interintra_cdf[group]` (2), `interintra_mode_cdf[group]` (4) if used, `wedge_interintra_cdf[bsize]` (2) if wedge-used and `wedge_idx_cdf[bsize]` (16) if used; new `test_inter_symbols.cpp:1931` (default rows) + `:1968` (13-case gate/symbol-walk matrix vs independent oracle; no-symbol cases against an empty-writer flush baseline), +2 cases / +89 assertions; RED compile C3861 `'writeInterIntraBlock': identifier not found` + C2039 `'interintra_cdf'` / `'interintra_mode_cdf'` / `'wedge_interintra_cdf'` not members of `entropy::InterFc`; l7 103/103 / 97,676 (was 101 / 97,587) |

| cabac_context_model.c:587-592 `default_txfm_partition_cdf`, :666-671 `default_tx_size_cdf` + cabac_context_model.h:319,347 + definitions.h:407-408,1353 (P3-7a `964107d`, 2026-12-18) | `src/l7_entropy/inter_symbols.{h,cpp}`: `kMaxTxCats = 4`, `kTxSizeContexts = 3`, `kMaxTxDepth = 2`, `kTxFmPartitionContexts = 21` (`inter_symbols.h:249-252`), `InterFc::txfm_partition_cdf[21][CDF_SIZE(2)]` (`:287`) and `tx_size_cdf[4][3][CDF_SIZE(3)]` (`:288`), default arrays (`inter_symbols.cpp:117-122`) from `txfm_partition_cdfs_default.inc` (7 lines / 606 B) and `tx_size_cdfs_default.inc` (7 lines / 520 B), `initDefaultInterFrameContext` memcpys (`:166-170`); new `tools/extract_tx_cdfs.ps1` (95 lines / 4,608 B) copies the two reference tables verbatim (validates AOM_CDF-only rows + ASCII + LF) into the two l7 incs and the oracle's independent copy `tools/golden_gen/tx_cdfs_ref.inc` (18 lines / 1,285 B) | exact (mechanical extract) | reference `COPY_CDF(txfm_partition_cdf, ...)` / `COPY_CDF(tx_size_cdf, ...)` at `cabac_context_model.c:750,786`; the P3-1 uniform placeholders are gone from the l7 families; oracle + l7 tables are separate committed copies (same script); l7_entropy 103/103 / 97,676 at `964107d` (commit-message count; unchanged from `e75d75b` - no new l7 test case, the row is replayed in l6 `test_p3_7_tx_cdfs.cpp`); `expected_rdo` 665,380 B / 6,586 lines unchanged |
| entropy_coding.c:2687-2752 `write_color_config` + :2367-2392 `encode_quantization` + `HdrPcs.monochrome` (P4-1 `56afbc2`, 2026-12-18) | `src/l7_entropy/header_symbols.{h,cpp}`: `HdrSeqHeader.monochrome` (`header_symbols.h:112`); `writeColorConfig` (`header_symbols.cpp:709-736`) threads `sh->monochrome` (was hardcoded `const int is_monochrome = 0`; the pinned writer comments the mono branch out at `entropy_coding.c:2706-2710`): profile != HIGH writes the mono bit, mono writes the spec 5.5.2 4-bit color section (`color_range` then return, skipping subsampling / chroma_sample_position / separate_uv_delta_q); `encodeQuantization` (`:339-352`) writes the Y delta then, for `pcs->monochrome`, `using_qmatrix` (+ qm Y if set) and returns, skipping the U/V delta pair (the spec `num_planes` guard the pinned writer lacks at `entropy_coding.c:2385-2386`; the pinned D1 mono patch is now expressed on the generic writer) | exact (hand) + spec mono arm | added 26 non-blank / deleted 2 non-blank (numstat: cpp +22/-2, h +4); non-mono bytes identical; `test_header_symbols.cpp` new cases at `:1577` (`P4-1: writeColorConfig monochrome writes the 4-bit D1 color section`) and `:1612` (`P4-1: encodeQuantization monochrome skips the U/V delta_q pair`), +2 cases / +25 assertions; l7 105/105 / 97,701; the 21-artifact zero-invention oracle and the `svtd_p4` cells exercise the generic writer (see the P4 section below) |

## l8_bitstream (src/l8_bitstream/bitstream.cpp)

| SVT symbol (file:line) | Port artifact(s) | Status | Notes |
| --- | --- | --- | --- |
| AomWriteBitBuffer (entropy_coding.h:116-119) + wb family (entropy_coding.c:1343-1382) | `AomWriteBitBuffer`, `wbIsByteAligned`/`wbBytesWritten`/`wbWriteBit`/`wbWriteLiteral`/`wbWriteInvSignedLiteral` | exact (hand) | NOINLINE hint dropped (l7 precedent); bodies via the inlined statics :1351-1370 |
| svt_aom_uleb_size_in_bytes + svt_aom_uleb_encode (entropy_coding.c:1313-1341) | `ulebSizeInBytes`/`ulebEncode` | exact (hand) | k_maximum_leb_128 constants folded, verbatim values (16383 = ff 7f measured) |
| write_obu_header (entropy_coding.c:3639-3654) | `writeObuHeader` | adapted | deviation: static in SVT, public here (consumed by tests + BSF3) |
| write_uleb_obu_size (:3656-3666), svt_aom_encode_td_av1 (:3953-3960) | `writeUlebObuSize`/`encodeTdAv1` | exact (hand) | TD return flattened EbErrorType -> 0 (API/EbSvtAv1.h:123); TD = exactly 2 bytes (12 00) |
| ObuType (av1_structs.h:22-32), AomCodecErr (definitions.h:1493-1497) | layer enums | exact (hand) | OK/ERROR slice only (consumed by write_uleb_obu_size) |
| write_sequence_header_obu (:3699-3763) + add_trailing_bits (:3668-3675) | `writeSequenceHeaderObu` | adapted | ratified BSF0(g) field values (profile 0, still_picture=1, monochrome per D1, 32x32 = max dims, filter-intra 1, order_hint 0 per D3, ...); payload only (header + uleb in the packer) |
| write_uncompressed_header_obu (:3294-3637) | `writeFrameHeader`/`writeFrameHeaderV2` | adapted | v1 = the BSF4-fix 22-bit walk (disable_cdf_update = 0 -> might_bwd_adapt region LIVE, refresh_frame_context = DISABLED emitted; 22 bits + 2 pad); v2 = lossy walk (base_q_idx = 100, delta_q block live, encode_loopfilter zeros, tx_mode_select = TX_MODE_LARGEST = 40 bits, 5 bytes, NO padding) |
| write_frame_header_av1 (:3843-3920), encode_sps_av1 (:3925-3948) | `assembleStructuralKeyframeTU`/`assembleStructuralKeyframeTUv2` | adapted | phase-1 measure / phase-2 uleb rewrite (SPS); TG header 0 bytes + tile copy with no per-tile prefix at tile_cnt == 1; v1 dst zeroed first (spec byte_alignment zeros - named); SPS byte-identical between v1/v2 (gate-HALTed if it moves) |
| D1 mono patch spans (entropy_coding.c:2689, :2706-2710, :2385-2386) | generator-side only (composition.c) | policy | court-ratified monochrome still-picture writer: is_monochrome const 0 -> 1, commented spec mono branch live, U/V quantization delta writes skipped (the num_planes guard the pinned writer lacks) - see deviations, item 5. CS3 UN-PATCHED it for color (the mono producers stay pinned for the mono artifact set, gate lines diff-0) |
| the color header v3 (CS3) | the SPS v3 color config + frame-header v3 in the color packer path | adapted | the D1 un-patch as the spec-faithful non-mono walks: mono bit 0, no early return, csp UNKNOWN 2 bits, separate_uv_delta_q 0 (color section 4 -> 7 bits); frame header 40 -> 42 bits (the U/V delta_q 1 bit each at 0; NO diff_uv_delta bit - the vendored writer emits it only at 1, :2379-2381); gate lines sps_obu_v3/frame_obu_v3/tu_bytes_v3 |
| - | the committed artifact set `src/l8_bitstream/tests/goldens/structural_keyframe*.obu` (the grayscale five: d4 33B, d8 30B, d16 43B, d32 66B, d64 440B; the color four: color4 214B, color8 161B, color16 136B, color32 165B; the RE7 tx-type regen sizes) | policy | produced from the generator output (never hand-typed); three-way identity composed TU == file == gate bytes per artifact; the grayscale set decoder-accepted AND content-1:1 per geometry (FS5c, verify_decode4.ps1 -Geometry N); the color set full-plane content 1:1 4/4 (color16/color32 from CS5, color8 at CS7 `5ce0224`, color4 at RT21 `927e697` - the decode_conformance.md matrix); v1 bytes remain gated (tu_bytes) |
| a4a (2026-12-17, `fb556f1`): write_uncompressed_header_obu inter branch (:3294-3637, through the l7 `header_symbols.{h,cpp}` header-writer port) + write_frame_header_av1 (:3843-3920) | `writeSequenceHeaderObuV3(dst, maxDim, stillPicture = 1)` (0 = multi-frame SPS), `writeInterFrameHeaderV3` (88 bits = 11 bytes, byte-aligned; fills l7 HdrSeqHeader/HdrAv1Common/HdrPcs and calls `entropy::writeFrameHeaderObu` - no second header source), `assembleTwoFrameTUv3` (TD + SPS_multi + key OBU(v3) + TD + inter OBU), the v3 OBU packer factored as `bsf3FrameObuV3With` | adapted | forced-inter config: LAST only, MV=(0,0), EIGHTTAP_REGULAR, primary_ref NONE, refresh_frame_context DISABLED, refresh flags 0x01, ref_frame_idx all 0, TX_MODE_LARGEST, reduced_tx_set 1, segmentation/delta_q/loop-filter/CDEF/restoration off, q100, 64x64 4:2:0, one tile; header bytes 30 e0 20 00 00 03 64 00 00 00 80; multi SPS 11 B = 0a 09 00 00 00 02 af ff 98 30 21 (one bit apart from the key SPS: payload byte 0 0x10 -> 0x00); key OBU inside the two-frame TU stays byte-identical to tu_color32/tu_color16; l7 `header_symbols.{h,cpp}` untouched - the previously unexercised non-key header branches matched the independent generator walk byte-for-byte on first execution; l8 35/35 at a4a, 36/36 at a4b, 37/37 at a4c |
| - | the two committed inter artifacts `src/l8_bitstream/tests/goldens/structural_inter_64.obu` (198 B) and `structural_inter_64_g32.obu` (167 B) | policy | a4b `1a8579e` and a4c `e4e503d`: produced mechanically from the generator's `tu_inter64` / `tu_inter64_g32` gate lines (count token + hex bytes), never hand-typed; three-way identity generator == l6/l8/l19 == committed file (`test_bitstream.cpp`, `test_forced_inter_driver.cpp`); decoder gate `tools/verify_decode4.ps1 -Inter 64` / `-Inter2 64`: ffmpeg 8.1.2 decodes each to 12,288 B (2 x 6,144) and all six planes are content-1:1 (F0 vs ecs432/ecs416 recon, F1 vs inter64/inter2x2 recon); sha256 of the g32 artifact E56C8CFC1ED10A1409BE43125C840F5269719030B90368A1C506620A23B6F5F7 |
| a4a's `write_uncompressed_header_obu` inter branch (reused) + `write_frame_header_av1` (P2-10b `b84c009`, 2026-12-17) | `writeInterFrameHeaderV4` (`bitstream.cpp:590` at `b84c009`; 88 bits / 11 bytes, `allow_high_precision_mv = 1`; `writeInterFrameHeaderV3` refactored onto the shared `writeInterFrameHeaderCommon(dst, allow_high_precision_mv)`, v3 = 0 keeps the forced artifacts byte-identical) + `assembleTwoFrameTUv4` (`bitstream.cpp:677`; key v3 OBU + searched inter v4 OBU); committed artifact A `structural_inter_search64.obu` 194 B at `63f6f4f` (was 201 B at P2-10b / `68a919d`, sha256 e734ebfb5ac62a5f03ccbc958b41a799d2b81245a687c379dd953cd823c09b94) + `inter_search64_recon.raw` 6,144 B (was sha256 b3291e2a644bbabff05686dbfaf6cb829273a3f13710b0bbc72c70d7be706a28; now sha256 b310184900d2b37039d833e99727f369b04f299d9484245606a27b31b8a3d70e); re-baselined at P4-3b `63f6f4f` (194 B sha256 32fa4a99f3bf477e9118f213a34364ca07c57ce83d3ccb809552268baa15d7e8; old values kept as P2-10b history - ledger in the P4-3b slice 4 section); `tools/verify_decode4.ps1` `-InterSearch 64` | adapted | v4 is exactly v3 plus the one allow-high-precision bit (q100 < HIGH_PRECISION_MV_QTHRESH_0 128); the 11 old v3 artifacts (allow 0) stay byte-identical and 1:1; artifact A is a 2-frame 64x64 4:2:0 q100 stream (frame 0 = the ecs432 c32 keyframe walk, frame 1 = the single searched 64x64 leaf: injected NEARESTMV MV 0 + NEWMV MV (4,-32), chosen NEWMV); `-InterSearch 64` decodes to 12,288 B under ffmpeg 8.1.2: F0 vs ecs432 gate planes and F1 vs committed searched recon raw, 6/6 planes 0 differing; 12 `.obu` in the committed set; artifact A is not a generator GATE line (its decision is pinned by `dtrace` case 0 and the l19 driver identity test); l8 37/37 / 6,566 |
| - | artifact B `structural_inter_search64_g32.obu` (209 B at `03c417d`, was 236 B at P2-11b / `fbd3866`) + `inter_search64_g32_recon.raw` (6,144 B; sha256 changed at P4-3b) (P2-11b `36d760e`, 2026-12-17; re-baselined at P4-3b `03c417d`, 2026-12-18) | policy | searched 2x2-of-32x32 inter stream emitted through the landed v4 header (`assembleTwoFrameTUv4`) and l7 writers; the 12 old `.obu` (9 keyframes + `structural_inter_64.obu`, `structural_inter_64_g32.obu`, artifact A) stay byte-identical; three-way identity: l19 driver TU == committed file == direct walk, four leaf decisions == `dtrace2` chosen fields, F1 recon == committed raw (`test_forced_inter_driver.cpp`); decoder gate `tools/verify_decode4.ps1 -InterSearch2 64`: ffmpeg 8.0.1-full_build (the PATH build measured 2026-12-17 at `36d760e`; libdav1d default) decodes 12,288 B (2 x 6,144), F0 vs `ecs432_recon_*`, F1 vs committed raw, 6/6 planes 0 differing; libaom-av1 cross-decode 12,288 B, F1 0/6,144; 13 `.obu` in the committed set; sha256 artifact B at P2-11b EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046 / raw E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC; at P4-3b `03c417d` (first TX_MODE_SELECT + carried full-RD-state stream): artifact B 209 B sha256 54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26 + raw 6,144 B sha256 30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7; `-InterSearch2 64` re-run live at `03c417d`: ffmpeg 8.0.1 exit 0, F0/F1 6/6 planes CONTENT 1:1, libaom 12,288 B == libdav1d; old values kept as P2-11b history - ledger in the P4-3b slice 2 section |
| packetization_process.c + packetization_reorder_queue.c + bitstream_unit.c | A7P: `packet_helpers.{h,cpp}` - the packetizer OBU composition, TU aggregation/layout, the bitstream-unit carriers and the reorder-queue index math | exact (hand) | 421 nb; 22 TEST_CASEs; no new artifact: the SPS region is byte-identical to the committed artifact |

| a4a's `write_uncompressed_header_obu` inter branch + `write_frame_header_av1` + SPS (`:2802`) (P2-12a `a288161`; P2-12b `6257c43`, 2026-12-17) | P2-12a: `writeSequenceHeaderObuV3(..., enableMaskedCompound)` (SPS enable_masked_compound bit at :2802; default 0 keeps the earlier SPS byte-identical), `InterFrameHeaderParams` (refresh mask, ref_dpb_index[7], reference_mode, allow_high_precision_mv), `writeInterFrameHeaderV5` (V3/V4 delegate through the shared `writeInterFrameHeaderParams`), `bsf3FrameObuV3WithParams`, `bsf3FrameObuV5`, `assembleThreeFrameTUv5` (TD + multi SPS masked=1 + key OBU v3 + TD + inter1 OBU v5 + TD + inter2 OBU v5); P2-12b: artifact C committed (`structural_inter_search64_compound.obu` 211 B at `63f6f4f`; was 218 B at P2-12b / `68a919d`, sha256 5ea64eac6c82e41324243c27263eb6d8ec1dda6976dbf9d5d09625ee0867f1ef; now sha256 9c2ee299087a116ffe7144f3a67f825801d06a4c03d8d41a301fe6a93be7859e + `inter_search64_compound_recon.raw` 6,144 B; was f1b7e76bf64e1d54f9789347e3656543f762a509275769d372e9debe63a77771f, now b63a201d23c38a44590c7e0eff2bc24252bdf98fc38026fe1ee8c96a6d225766; re-baselined at P4-3b `63f6f4f`, old values kept as P2-12b history - ledger in the P4-3b slice 4 section) and `tools/verify_decode4.ps1 -InterSearchC 64` | adapted | v5 = the v4 field set + multi-ref/compound header fields; v3/v4 artifacts stay byte-identical. Artifact C = 3 frames: F0 CS4 c32 keyframe (refresh slot 0), F1 CS4 shifted down 4 luma / 2 chroma rows searched single-ref LAST NEWMV mv (4,-32) pred (0,0) drl 0, reference_mode SELECT, refresh 0x02 slot 1, ref_dpb all slot 0; F2 source = 50/50 rounded average of f0/r1 recons, ref list {LAST=r1 slot 1, BWDREF=f0 slot 0, LAST+BWDREF}, chosen candidate 2 NEAREST_NEARESTMV compound AVERAGE, header ref_dpb LAST=1 / BWDREF=0, refresh 0x04; SPS multi, enable_masked_compound=1, jnt off, order hints off. sha256 artifact C 5EA64EAC6C82E41324243C27263EB6D8EC1DDA6976DBF9D5D09625EE0867F1EF; recon 6,144 B F1B7E76BF64E1D54F9789347E3656543F762A509275769D372E9DEB63A77771F. ffmpeg 8.0.1-full_build on PATH: exit 0, 18,432 B = 3 frames, 9/9 planes 0 differing (F0 vs ecs432_recon_*, F1 vs committed inter_search64_recon.raw, F2 vs committed compound raw); libaom-av1 cross-decode 18,432 B, 0 differing; the other four gates re-run content-1:1; 14 `.obu` + 3 recon raws in the committed set; l8 40/40 cases / 6,924 assertions (+3 cases) |

| - | artifact C2 `structural_inter_search64_masked.obu` (212 B at `63f6f4f`; was 219 B at P2-12d / `68a919d`, sha256 `7B137ACD...F39332`) + `inter_search64_masked_recon.raw` (6,144 B; was sha256 `1F0D56A4...1D846D`) (P2-12d `fe87e45`, 2026-12-17; re-baselined at P4-3b `63f6f4f`: 212 B sha256 `9A80DB6A80FCBD1611DC67359AD24BF0858AD8399489338C11A7F5926FEC39C2` + raw sha256 `A663B7F4AB74DBB623257209D8AEB718392D8C58322C88916F07811DB1345AC8`; old values kept as P2-12d history - ledger in the P4-3b slice 4 section) | policy | decoded masked-compound 3-frame v5 stream: F0/F1 identical to artifact C; F2 decided on the DIFFWTD_38 masked blend of r1 (LAST) / f0 (BWDREF); chosen block 64x64 single leaf, NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0), comp_group_idx 1, COMPOUND_DIFFWTD (type 3), mask_type 0 (DIFFWTD_38), lumaDist 0; group-1 symbols `comp_group_idx` + diffwtd mask literal (no compound_type/wedge at 64x64: `is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` false); ffmpeg 8.0.1 `-InterSearchM 64` 18,432 B / 3 frames / 9/9 planes 1:1; libaom-av1 0 differing (sha256 `94BE9F8E...080100`); mask-symbol mutations at tile bytes 216..218 diverge or refuse F2 (see README) |

| a4a's `write_uncompressed_header_obu` inter branch + `write_frame_header_av1` + SPS (`:2804`) (P2-13a `3c74270`, 2026-12-17) | `bitstream.{h,cpp}`: `InterFrameHeaderParams` gains `isMotionModeSwitchable`/`allowWarpedMotion`/`enableWarpedMotion` (`bitstream.h:248`; fields `:260-262`); `writeSequenceHeaderObuV3` takes `enableWarpedMotion` (SPS `enable_warped_motion` `:2804`, `bitstream.cpp:176`; payload bit 55, SPS payload byte 6 0x98 -> 0x99); `writeInterFrameHeaderParams` fills the flags (`:562`/`:568`); `writeInterFrameHeaderV5` (`:605`) and `writeInterFrameHeaderV6` (`:612`) both pass them (V5 == V6 for the current params); `bsf3FrameObuV6` (`:694`); `assembleTwoFrameTUv6` (`:785`) routes V6 at `:801` (was V5; bytes unchanged); `test_bitstream.cpp:1270` pins byte 5 = 0x47 (bit 45), the allow=1 89-bit / 12-byte header, and SPS byte 6 = 0x99 (bit 55) | adapted | v6 = the v5 field set + `is_motion_mode_switchable` (bit 45 = byte 5 mask 0x04) and `allow_warped_motion` (inserted after `reference_mode` when SPS `enable_warped_motion` is set: 88 -> 89 bits, 11 -> 12 bytes); artifact D inter header bytes `30 e0 20 00 00 47 64 00 00 00 80` (vs `... 43 ...` in artifacts A/B; artifact D's inter OBU payload starts at file offset 169, header byte 5 at offset 174); SPS unchanged for artifact D (payload byte 6 0x98 = file offset 10); warped allow=1 path pinned by the l8 test only; `verify_decode4.ps1` grew `-InterSearchO 64` (694 -> 785 lines) |

| - | artifact D `structural_inter_search64_obmc.obu` (225 B at `68a919d`; was 272 B at P2-13a / `03c417d`, sha256 `16CAA0FA3DA856C3B2350A0DFBE6E6CF8C6CF3E054198CA06AC8C2B6CFE838F4`) + `inter_search64_obmc_recon.raw` (6,144 B; was sha256 `82354F1DCE19DAF4F5D50B96BF7CCF84F3F4C3D1839645A1F65365A8EEBA9B36`) (P2-13a `3c74270`, 2026-12-17; re-baselined at P4-3b `68a919d`: 225 B sha256 `477738F33523CB0FCAFB35D18FF8B6732F966F9D42CDA5F916E98135587CF74B` + raw sha256 `AC5561A2D388A8BC4A365B38BCB7767266FAFDA0429B6FDD06DC1A9CBAA74235`; old values kept as P2-13a history - ledger in the P4-3b slice 3 section) | policy | decoded OBMC motion-mode 2-frame v6 stream: F0 = CS4 S=32 keyframe walk (lumaB 64, q100; same F0 as artifacts A/B); F1 source = two-zone vertical shift (luma rows 0..35 down 4 / 36..63 down 8; chroma 0..17 down 2 / 18..31 down 4) searched with enableObmc=1; TL NEWMV (0,-36) SIMPLE; TR NEARESTMV (0,-36) SIMPLE; BL NEWMV (64,-64) OBMC_CAUSAL drl 0; BR NEWMV (72,-64) OBMC_CAUSAL drl 1; overlappable 0/1/1/2; header `30 e0 20 00 00 47 64 00 00 00 80`; the tile emits write_motion_mode for TR 0 / BL 1 / BR 1; ffmpeg 8.0.1 `-InterSearchO 64` 12,288 B / 2 frames / 6/6 planes 1:1; libaom-av1 12,288 B, F1 0/6,144; 16 `.obu` + 5 recon raws; full row tables in README/layers |

| `writeInterFrameHeaderV6` + SPS warped path reused (P2-13b `2fe6b64`, 2026-12-17) | no l8 source change in P2-13b: the 89-bit / 12-byte allow=1 header (`allow_warped_motion` after `reference_mode`, `bitstream.cpp:570`; SPS `enable_warped_motion` bit 55, `:176`) landed in P2-13a; artifact D2 `structural_inter_search64_warped.obu` 261 B at `68a919d` (was 301 B at P2-13b / `03c417d`, sha256 `118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF`) + recon 6,144 B (was sha256 `11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81`); re-baselined at P4-3b `68a919d`: 261 B sha256 `DE381FFAA44C65772EBC229B40288D9DF24B8A7435784820496F23A774AFE8BF` + raw sha256 `FCCACEE30DE0CD3DA6CF2F9A8A6978C97FC5607A587AD306905317F9FD41E0FE` (old values kept as P2-13b history; ledger in the P4-3b slice 3 section) | adapted | artifact D2: F0 = CS4 S=32 keyframe; F1 = CS4 rotated 6 degrees about (32,32) bilinearly resampled, searched with enableWarped=1; TL NEWMV (-14,10) SIMPLE; TR NEWMV (-14,-12) WARPED npr 1; BL NEARESTMV (-14,10) WARPED npr 2; BR NEWMV (-15,-21) OBMC drl 1 npr 3; overlappable 0/1/1/2; header bytes `30 E0 20 00 00 47 64 00 00 00 C0 00` at offset 170 (byte 175 = 0x47); SPS payload byte 6 at offset 10 = 0x99; tile motion_mode symbols TR 2 / BL 2 / BR 1; ffmpeg 8.0.1 `-InterSearchW 64` 12,288 B / 2 frames / 6/6 planes 1:1; libaom-av1 12,288 B, F1 0/6,144; 17 `.obu` + 6 recon raws; live re-run at this docs pass |

| a4a's `write_uncompressed_header_obu` inter branch + `write_frame_header_av1` (`write_global_motion`, entropy_coding.c:3064-3097) (P2-14a `b19692f`, 2026-12-17) | `bitstream.{h,cpp}`: `InterFrameHeaderParams` gains `gmWmtype[8]` / `gmWmmat[8][6]` (`bitstream.h:268-269`); `writeInterFrameHeaderParams` fills `pcs.global_motion[LAST..ALTREF]` (`bitstream.cpp:583-592`) and V5/V6 pass the arrays (`:617-629`); zero defaults keep the pre-P2-14 headers byte-identical and the header length unchanged | adapted | the `write_global_motion` path writes a non-identity LAST model only for artifact E (`TRANSLATION`, wmmat (-131072,-262144,65536,0,0,65536)); the other seven refs stay IDENTITY; artifact E's inter header bytes are 927..940: base `30 E0 20 00 00 43 64 00 00 00` then `DD FD F0 00`; SPS payload byte 6 at offset 10 = 0x98; no l8 test change (l8 41/41 / 7,123) |

| - | artifact E `structural_inter_search64_gm.obu` (962 B at `68a919d`; was 1,630 B at P2-14a / `03c417d`, sha256 `840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC`) + `inter_search64_gm_recon.raw` (12,288 B; was sha256 `0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304`) (P2-14a `b19692f`, 2026-12-17; re-baselined at P4-3b `68a919d`: 962 B sha256 `05F29FE3B95AEDD05B721DD49D304833151E0C09A1960093204986A1C5061129` + raw sha256 `6B672D565FE407529E6DCB9888D0371B4F3348536745F58FE5E70306ED3888C7`; old values kept as P2-14a history - ledger in the P4-3b slice 3 section) | policy | decoded GM + GLOBALMV 2-frame v6 stream: F0 = hash-block keyframe walk (key OBU payload 906 B; TU 1,630 B); F1 source = hash source shifted right 4 / down 2 luma px (2 / 1 chroma), edge-clamped; GM LAST TRANSLATION wmmat (-131072,-262144,65536,0,0,65536); TL GLOBALMV (-32,-16); TR/BL/BR NEARESTMV (-32,-16); new 2-frame raw shape (F0 hash keyframe + F1 inter Y/U/V; the keyframe is not an ecs4 gate fixture); ffmpeg 8.0.1 `-InterSearchG 64` 12,288 B / 2 frames / 6/6 planes 1:1; libaom-av1 12,288 B, 0/12,288; 18 `.obu` + 7 recon raws; live re-run at this docs pass |

| a4a's `write_uncompressed_header_obu` inter branch + `write_frame_header_av1` (`write_global_motion`, entropy_coding.c:3064-3097) (P2-14b `47a36bb`, 2026-12-17) | `bitstream.{h,cpp}`: `bsf3FrameObuV3WithParams` header-size probe scratch `uint8_t scrub[16]` -> `scrub[256]` (`bitstream.cpp:671`); a 19-byte ROTZOOM V6 header (152 bits: 88-bit V6 base + ROTZOOM 2-bit type code + alpha2/alpha3 subexpfin + two translation terms) overflowed the 16-byte stack buffer (the E2 driver crashed 0xC0000409; 256 bytes covers the maximal 8-ref GM header); new `tests/test_bitstream.cpp:1427` pins the 19-byte ROTZOOM V6 header bytes `30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80` and the 50-byte two-frame TU with the 19-byte header at the inter OBU (inter payload uleb 22 = 19 + 3-byte dummy tile) | adapted | `writeInterFrameHeaderV6` (unchanged; `write_global_motion` filled from `InterFrameHeaderParams.gmWmtype/gmWmmat`) emits the ROTZOOM model LAST (`gmWmtype[1] = 2`, `gmWmmat[1]` = field model); the E2 GM header is V6-only (v3/v4/v5 writers unchanged); SPS payload byte 6 at offset 10 = 0x98 (warped 0, motion-mode switchable 0); artifact E's 14-byte TRANSLATION header at 927..940 still reproduces; l8 42/42 / 7,169 (live P2-14b filter at this docs pass: 1/1 / 46) |

| - | artifact E2 `structural_inter_search64_gm_rot.obu` (1,165 B at `68a919d`; was 1,724 B at P2-14b / `03c417d`, sha256 `EC6C177EB6431191F0E2EAD82C1AFE8BF98067A5B9C919541F2067E613F4F27C`) + `inter_search64_gm_rot_recon.raw` (12,288 B; was sha256 `53435F4EEAD0D9EFB9BF818B18A70A2B56E8542EEA27BFD9EE787C37071D585F`) (P2-14b `47a36bb`, 2026-12-17; re-baselined at P4-3b `68a919d`: 1,165 B sha256 `93282BCB0464B55D551DFCA6D1175550DFF720B12201772C74C819C05F0D50B2` + raw sha256 `6CD67F52E75C224F021397BB3D9FA503633B24200503302C7DCBAA5C4D0183A6`; old values kept as P2-14b history - ledger in the P4-3b slice 3 section) | policy | decoded ROTZOOM GM + shear-quad GLOBALMV 2-frame V6 stream: F0 = hash-block keyframe walk (same as E; key OBU payload 906 B); F1 source = hash source rotated 6 degrees about (32,32) bilinearly resampled; GM LAST ROTZOOM wmmat (-221184,228352,65418,6908,-6908,65418) (est == field; the AV1 wmmat[0]/[1] swap is TRANSLATION-only); all four leaves mode 15 GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2, nc 3, motionMode 0, refs LAST/NONE; F1 Y/U/V = warp-predicted GLOBALMV leaves + residuals; 19-byte GM header at 927..945 = `30 E0 20 00 00 43 64 00 00 00 FE D7 FF AF CF D5 FF AF 80`; SPS payload byte 6 at offset 10 = 0x98; ffmpeg 8.0.1 `-InterSearchG2 64` 12,288 B / 2 frames / 6/6 planes 1:1; libaom-av1 12,288 B, 0/12,288; 19 `.obu` + 8 recon raws; live re-run at this docs pass |

| a4a's `write_uncompressed_header_obu` inter branch + `write_frame_header_av1` (`write_sequence_header` :2801/:2805, `write_mb_interp_filter` :1614-1631) (P2-15a `51e0ab7`, 2026-12-17) | `bitstream.{h,cpp}`: `bsf3SequenceHeader`/`writeSequenceHeaderObuV3` gain `enableInterintraCompound` + `enableDualFilter` (`bitstream.cpp:159-178`, `:399-412`; SPS payload byte 6 0x98 -> 0x9c, byte 7 0x30 -> 0xb0; defaults 0 keep every pre-P2-15 SPS byte-identical); `InterFrameHeaderParams` gains `interpolationFilter` / `enableInterintraCompound` / `enableDualFilter` (`bitstream.h:272-279`); `writeInterFrameHeaderParams` fills `pcs.frm_hdr.interpolation_filter` (`bitstream.cpp:569`) and the SPS flags (`:512`/`:515`); V5/V6 (`:623`/`:632`) and `bsf3EncodeSpsV3` (`:643`) forward them; `assembleTwoFrameTUv6` (`:816`) passes the two SPS bits; new `tests/test_bitstream.cpp:1479` pins the switchable V6 header 11 bytes `30 e0 20 00 00 6d 90 00 00 02 00`, the SPS payloads `00 00 00 02 af ff 98 30 21` -> `... 9c 30 21` (inter-intra) / `... 98 b0 21` (dual), and the 42-byte two-frame TU (switchable header at byte 28) | adapted | the `interpolation_filter` header field is coded as one is-switchable bit + a 2-bit literal when not switchable (entropy_coding.c:3532-3537), so SWITCHABLE is two bits shorter than the literal walk (base 88 bits + 7 identity GM bits = 11 bytes); `enable_dual_filter` is plumbed and pinned by the l8 test only (F1 keeps it 0); M7 (SPS interintra bit 0) 1 failed assertion, M8 (header filter forced regular) 8 failed assertions; l8 43/43 / 7,246 (+1 case / +77); no l7 change |

| - | artifact F1 `structural_inter_search64_ifs.obu` (209 B at `68a919d`; was 234 B at P2-15a / `03c417d`, sha256 `86FAF15F5C80982C8037C4BEC55CA07412CBA9B0183461C2DF44236A2BAA6460`) + `inter_search64_ifs_recon.raw` (12,288 B; was sha256 `BD54CF5BC6A2478F39388C02CC335C057303CE547170FC02FD35B9F14E1576F7`) (P2-15a `51e0ab7`, 2026-12-17; re-baselined at P4-3b `68a919d`: 209 B sha256 `4221EFCC41415744CF83A670D8F6B26EA213786757E0E01FB948B8D11E2A76CA` + raw sha256 `C561C2EDA7978DD0F3B01C3F5BFC5B352A5A5DAE9651B0A3388AE9555FB36306`; old values kept as P2-15a history - ledger in the P4-3b slice 3 section) | policy | decoded IFS 2-frame V6 stream: F0 = CS4 S=32 keyframe (same as artifacts A/B); F1 source = CS4 shifted down 4 luma / 2 chroma rows; F1 searched 2x2 with `enableIfs = 1`: TL NEWMV (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV (-26,-32) drl 1, all four chosen EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH pack 0x00010001 (65537), header `interpolation_filter = SWITCHABLE (4)`, `enable_dual_filter = 0`; TU = TD (2) + SPS (11: 0x0a 0x09 + payload `00 00 00 02 af ff 98 30 21`; payload byte 6 at offset 10 = 0x98, byte 7 at 11 = 0x30) + CS4 key OBU (152: 0x32 + uleb 149 + 149-byte payload) + TD (2) + inter OBU (67: 0x32, 0x41 = 65, 11-byte header at 169..179 `30 e0 20 00 00 6d 90 00 00 02 00`, 54-byte tile at 180..233); `tools/verify_decode4.ps1 -InterSearchF 64` (1,021 -> 1,094 lines, +74/-1): ffmpeg 8.0.1 12,288 B / 2 frames / 6/6 planes 1:1, libaom-av1 12,288 B 0/12,288; 20 `.obu` + 9 recon raws; live re-run at this docs pass |

| - | artifact F0 `structural_f0_4frame.obu` 658 B sha256 `AD6A430A6AC5497D3D126BDF7D2D17008EF7407E603C796B61718CFE25668915` + `f0_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha256 `E80E464293A7F5D149DEDC9A996CD7FE86EAB0B66A9476A41CF20E8C32EA3A39` (P4-6 F0 `8e85786`, 2026-12-18; TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143) | policy | new multi-frame all-intra artifact: 4 KEY_FRAME TUs, each TD + SPS + OBU_FRAME (SPS repeated per KEY_FRAME), `still_picture=0`, RPS refresh 0xFF, primary_ref NONE 7, fresh default CDFs per frame; F0 frames 0..3 = CS4 base, down, right, down+right; verify_decode4 -F0AllIntra 64 libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1, libaom null decode exit 0 + content 0 differing, ffprobe 4 frames; matrix A-22 + B-04/B-05; totals 30 `.obu` + 18 raws (29 prior `.obu` + 17 prior raws byte-identical); see the P4-6 F0 section below |
| - | artifact F2 `structural_inter_search64_interintra.obu` (307 B at `68a919d`; was 323 B at P3-10 `8a5fcc3` / `03c417d`, sha256 `5D47245B2F94385118DA8BF6B1DC4D7862A9EA92746480CC93BF862F36D013EE`; 333 B at P2-15b `e75d75b`, sha256 `18A08D8EB5466756EFA54012A2B6AEAC9A04507305AA995756A986EF7F520896`) + `inter_search64_interintra_recon.raw` (12,288 B; was sha256 `4B27786B4378F7814109786791C50DAC1E92177B23BFE16E2A6A55BD50120F3D` at P3-10, `E2DAA33711FFC93723102208EF298439AE35E2CED7CBA8FB851C0E1AD7DBE2AA` at P2-15b) (P2-15b `e75d75b`, 2026-12-17; re-baselined at P4-3b `68a919d`: 307 B sha256 `DCE379004DA68FC3A416D0B62D7E5AC0303DCE77726FB881F222B5AF462ECFFE` + raw sha256 `8AC78D684AD38AFE5988C4FEE24FA99DB23486C8CB38883ADBA4FF0DE12189A6`; old values kept as history - ledger in the P4-3b slice 3 section) | policy | no l8 source or test change in P2-15b: the P2-15a `enable_interintra_compound` SPS bit (payload byte 6 at offset 10 = 0x9c) and the V6 header writer are exercised by a decoded artifact for the first time. Decoded inter-intra 2-frame V6 stream: F0 = CS4 S=32 keyframe (same as artifacts A/B/F1); F1 source = `(CS4 shift + 128 + 1) >> 1`; F1 searched 2x2 with `enableInterintra = 1`: TL 32x32 inter-intra (NEWMV (26,-4), is_interintra_used 1, interintra_mode DC 0, non-wedge, refs LAST/INTRA), TR NEWMV (36,-6) pred (26,-4), BL/BR NEARESTMV (26,-4), header `interpolationFilter = 0` (EIGHTTAP_REGULAR), `enableInterintraCompound = 1`, `enableDualFilter = 0`, hp 1, motion-mode flags 0; TU = TD (2) + SPS (11: 0x0a 0x09 + payload `00 00 00 02 af ff 9c 30 21`) + CS4 key OBU (152: 0x32 + uleb 149 + 149-byte payload) + TD (2) + inter OBU (166: 0x32 + uleb `a3 01` = 163 + 163-byte payload; 11-byte header at 170..180 `30 e0 20 00 00 43 64 00 00 00 80`, 152-byte tile at 181..332); `tools/verify_decode4.ps1 -InterSearchII 64` (1,094 -> 1,170 lines, 54,154 -> 58,152 B): ffmpeg 8.0.1 12,288 B / 2 frames / 6/6 planes 1:1 (live re-run at this docs pass), libaom-av1 12,288 B 0/12,288; 21 `.obu` + 10 recon raws |
| `write_sequence_header_obu` / `write_uncompressed_header_obu` / `write_frame_header_av1` / `encode_sps_av1` / `packetization_process.c` structure (P4-1 `56afbc2`; consumed by P4-8 `58afb59`, 2026-12-18) | new `src/l8_bitstream/stream_writer.{h,cpp}` (132 + 332 nb; 7,492 B + 15,869 B): `StreamConfig` (`stream_writer.h:39`), `FrameConfig` (`:80`), `codedWidth`/`codedHeight` (`:101-102`), `buildSeqHeader` (`:106`), `buildFramePcs` (`:111`), `writeSequenceHeaderObu` (`:118`), `writeFrameHeaderObu` (`:124`), `assembleFrameObu` (`:133`), `assembleStream` (`:141`); implementations at `stream_writer.cpp:46` (`validateStream`), `:105-106`, `:108`, `:169`, `:264`, `:284`, `:294`, `:319` | adapted | generic writer maps configs onto the landed l7 `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs` carriers and calls the landed l7 writers (`writeSequenceHeaderObu`, `writeFrameHeaderObu`, `writeGlobalMotionParams`, `writeTileInfo`), so the SPS/frame-header walk has one source shared with the decoder; `codedWidth` uses the reference superres formula (`super_res.c:41-56`) on width only; phase-1 measure / phase-2 uleb rewrite; `buildSeqHeader` derives `frame_width_bits`/`frame_height_bits`; `assembleStream` = TD + SPS + OBU_FRAME(0), then TD + OBU_FRAME(i); `validateStream` refuses configs outside the 8-bit MAIN single-tile KEY/INTER surface; v1..v6 writers/assemblers untouched; zero-invention oracle 21/21 SPS + 21/21 full streams (`test_p4_1_header_config.cpp:758`; 1 case / 141 assertions; at `4d79008` the oracle is `:771` and the cell table is 13 rows with the 13th at `:506`); new cells `expected_p4hdr.txt` 12 rows / 1,155 B at `4ccbca6` -> 13 rows / 1,261 B at `4d79008` (`golden_p4hdr`); P4-8 `src/l20_api/av1_gpu_enc.cpp` emits the 64x64 keyframe through `assembleStream`; l8 49/49 / 7,723 (+6 cases / +477) at `4ccbca6` |
| `entropy_coding.c:101-109 does_level_match` + `:111-234 set_bitstream_level_tier` (P4-2 `b13fa88`, 2026-12-18) | `src/l7_entropy/header_symbols.{h,cpp}`: `HdrBitstreamLevel`/`HdrLevelScs` carrier (`header_symbols.h:571-589`; reference field names `static_config.level`, `seq_header.max_frame_width/height`, `operating_point[i].seq_tier`, `frame_rate`, `level[i]`; `HD_MAX_NUM_OPERATING_POINTS = 32`); verbatim port `doesLevelMatch` (`header_symbols.cpp:1358`; 9 nb) + `setBitstreamLevelTier` (`:1373`; explicit override `:1380-1382`, ordered 2.0..6.2 chain `:1383-1491`, `{9, 3}` fallback `:1379`, 32-point main-tier loop `:1492-1495`; 132 nb reference body with citation comments); `src/l8_bitstream/stream_writer.{h,cpp}`: `StreamConfig.frameRate`/`level` (`stream_writer.h:65-66`) replacing `levelMajor`/`levelMinor`, `validateStream` level/fps gates (`stream_writer.cpp:64-69`), `buildSeqHeader` calls the l7 port and fills `level_major`/`level_minor`/`seq_tier` (`:169-180`); `src/l20_api`: `Av1GpuCfg` tail fields `level`/`max_width`/`max_height` (`av1_gpu_enc.h:66-73`), create refusals (`av1_gpu_enc.cpp:334-367`), session `sc.level`/`maxWidth`/`maxHeight` plumbing (`:132-137`, `:180-185`, `:245-250`); `tools/cli/cli_main.cpp`: `--level`/`--sps-max` (`parseLevel` `:65`, `parseMaxDims` `:76`, options `:168-177`, cfg `:236-238`); `tools/golden_gen`: `p4lvl_shims.h`, `extract_p4lvl.ps1` -> `svt_p4lvl_gen.c` (verbatim extracts, provenance comments `:12`/`:23`), `main_p4lvl.c` (52-row table `:30-85`), `expected_p4lvl.txt` 52 rows; `composition.c`: `SvtdP4Cell.seq_level_idx`/`seq_tier` `:8400-8403`, 5-bit level + tier write `:8428-8431`, 13th cell `:8622-8625` | exact (hand) + compiled-SVT oracle (`golden_p4lvl`, separate; `golden_p4hdr` 13th cell) | 302 added non-blank non-test src (l7 181 = cpp 142/3 deleted + h 39/2 deleted; l8 31 = cpp 20/5 + h 11/6; l20 50 = cpp 42/4 + h 8; cli 40/1); `golden_p4lvl` 52 rows / 2,462 B sha256 `5C281624...63A75E15`; row = `id maxW maxH fps explicitLevel major minor tier op`; chain + luma-pel / dim-mult / display-rate boundaries + `{9, 3}` -> 31 + 12 explicit overrides; `golden_p4hdr` first 12 rows byte-identical + 13th `kf_sps720p_64x64_q100` 27 B; artifact `structural_keyframe_sps720p.obu` 169 B (SPS max 1280x720, seq_level_idx 8, tier 0, coded 64x64 fso=1); RED C2039 x3; M1 4.1 fps 60.0 -> 59.0 (l7 3 cases / 1 failed, 4 asserts), M2 `level_minor + 1` (l8 2/2 failed, 12 asserts); GREEN l7 108/108 / 98,240, l8 51/51 / 7,774, cli 9/9 / 2,283, ctest 21/21 @ 386.87 s; matrix 32; deviations: 64x64 frame only 1280x720 SPS, tier always 0, `{9,3}` oracle-only, `levelMajor/Minor` replaced, ABI tail additive source-compatible, ABI string 0.4.0 |
| P4-6 F0 RPS table (`pd_process.c:1933`, `:1482-1494`, `:1946-1953`; `resource_coordination_process.c:411`; `pic_manager_process.c:866/871`) + packetization SPS repeat (`packetization_process.c:779-785`) (P4-6 F0 `8e85786`, 2026-12-18) | `src/l6_pipeline/pd_driver.{h,cpp}` `RpsHeaderState`/`rpsHeaderState` (`pd_driver.h:459`/`:472`, `pd_driver.cpp:2733`); `src/l8_bitstream/stream_writer.{h,cpp}` `assembleFrameTu` (`stream_writer.h:160` / `stream_writer.cpp:373`); new pure-oracle `tools/golden_gen/main_p4rps.c` -> `expected_p4rps.txt` 6 rows / 233 B sha `d553e50c...7dff`; artifact `structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw` 24,576 B | pure-oracle RPS (named fallback: `static av1_generate_rps_info` not extracted as compiled SVT; renamed `golden_p4rps`, separate from the main GATE/G2/G4/P3RD/P4HDR/P4LVL); port adapted | all-intra KEY_FRAME RPS: refresh 0xFF, is_ref 0, ref lists 0, show_frame 1 / has_show_existing 0, primary_ref NONE 7, ref_dpb_index 0; keyframe header writes neither primary_ref nor refresh_mask; SPS repeated per KEY_FRAME; replay `test_p4_6_rps.cpp` (80 asserts), `test_p4_1_header_config.cpp:1013`/`:1058`, `test_forced_inter_driver.cpp:712`, `tools/cli/tests/test_cli.cpp:975`/`:1046`; RED/M1-M5 in the P4-6 F0 section below; l6 433/433 / 571,916, l8 53/53 / 7,823, l19 29/29 / 107,953, cli 12/12 / 307,431, ctest 21/21 @ 379.07 s, matrix 42 (A 22 / B 17 / C 3) |
| `entropy_coding.c:258-261 get_txb_ctx` clamp + `:596-603` NA update + keyframe `write_modes_b` arm (P4-3 `4d79008`, 2026-12-18) | `src/l6_pipeline/pipeline.{h,cpp}`: `encodeFrameKeyframeGridQ` (`pipeline.h:296`, `pipeline.cpp:2551-2721`; comment `:2524-2550`) - one tile, raster SB order, one all-NONE 64x64 leaf per SB: `[partition NONE at BLOCK_64X64, has_rows/has_cols from the SB origin] [skip=0 ctx 0] [kf luma DC at neighbour-derived ctx] [uv DC, cfl=0] [luma TX_64X64 chain (32x32 token domain)] [U then V TX_32X32 chains]`; reference edge counts `nTopPx = hasTop ? min(64, W-px) : 0`, `nLeftPx = min(64, H-py)`, chroma `min(32, cw-uvX)/(ch-uvY)`; residual outside the visible frame = 0 (source = prediction); mono = luma only; `src/l7_entropy/entropy.{h,cpp}`: trailing `plane_mi_cols`/`plane_mi_rows` on `writeBlockCoeffs` (`entropy.h:854-859`, `entropy.cpp:2533-2542`) + `readBlockCoeffs` (`entropy.h:862-867`, `entropy.cpp:2573-2580`), default 0 = unclamped; NA update keeps the full TU extent (`:2551-2562`, `:2589-2594`); `src/l20_api`: `genericGeometrySupported` (`av1_gpu_enc.cpp:71-98`: multiples of 8, max(W,H) <= 256, every SB root has_rows && has_cols), `runKeyframeGrid` (`:205-275`), create gate (`:296-305`), routing 64x64 pinned vs generic (`:421-429`), real recon dims (`:453-472`); `src/l20_api/include/cusv1/av1_gpu_enc.h`: surface comment `:9-27`; `tools/cli/cli_main.cpp`: usage/version `:91-92`, `:135-137`; artifacts 5 `.obu` + 5 raws; matrix B-09..B-13 | composed equivalent of `write_modes_b`'s keyframe arm over the landed l7 writers (verbatim `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/`set_mi_row_col` NOT landed; no compiled-SVT symbol oracle) + independent l7 read-back + CDF equality + decoder oracle | 412 added non-blank non-test src (l6 221 = cpp 198 + h 23; l7 32 = cpp 22/4 + h 10/2; l20 150 = cpp 135/11 + h 15/7; cli 9/4); 5 `.obu`: 128x64 2,153 B sha `8D79C8BE...B89C69D`, 128x128 4,269 B sha `1B81F225...5AD3A4`, 192x128 6,443 B sha `74D24583...C23A3A`, 176x168 9,594 B sha `A18F4FC3...C17B47`, 128x64 mono 785 B sha `351578D4...E63AA8`; raws 12,288 / 24,576 / 36,864 / 44,352 / 8,192 B; 27 `.obu` + 15 raws total; RED compile C2664/C2665, decode first all-NONE 176x144 (libaom 0 B; libdav1d diff=4198 first=22528; readPartition 1 == 0 on 3 bottom-row SBs; has_rows=0 -> 2-symbol `partition_gather_vert_alike` alias decodes symbol 0 as PARTITION_HORZ), M1c clamp +4 mi (176x168 diff=15103 first=11392; l6 7,821 failed of 66,777); GREEN l6 428/428 / 634,023, cli 10/10 / 35,195, l7 108/108 / 98,240, ctest 21/21 @ 385.02 s; matrix 37; deviations: all-NONE 64x64 leaves only, DC_PRED, 8-bit, TX_64X64/TX_32X32, single frame/tile, q 1..255; 176x144 and 1280x720 full frame refused (sub-32-px edges); 64x64 keeps pinned walk; .obu decode-gated only; ABI 0.4.0 |

| `svt_aom_write_modes_sb` (`entropy_coding.c:5423-5551`) + `encode_partition_av1` (`:932-981`) + `ec_update_neighbors` (`:4156-4179` / `neighbor_arrays.h:194-200`) + `svt_aom_filter_intra_allowed` (`:5047-5059`) (P4-3 tail `fbd3866`, 2026-12-18) | `src/l6_pipeline/pipeline.{h,cpp}`: forced recursive keyframe tree in `encodeFrameKeyframeGridQ` (`pipeline.h:284-319`, `pipeline.cpp:2953-3012`): `encodeKeyframeGridNode` (`:2914-2951`) - 64x64 `PARTITION_NONE` iff `has_rows && has_cols` (`(py+32)<H && (px+32)<W`, `:2918-2919`, reference `:941-943`), else `PARTITION_SPLIT` (one flag false -> gathered 2-symbol alias `partitionGatherVertAlike`/horz-alike, SPLIT = symbol 1; both false -> symbol-less forced SPLIT, `:962-965`); 32x32 SPLIT always; 16x16 NONE full 10-symbol CDF; child order TL/TR/BL/BR, out-of-frame children skipped (`:5497-5499`, `:2944-2949`); `encodeKeyframeGridLeaf64` `:2670-2790` (unchanged `[skip=0][kf DC][uv DC cfl=0][TX_64X64 luma][U/V TX_32X32]`), `encodeKeyframeGridLeaf16` `:2792-2912` (`[skip=0][kf DC][uv DC cfl=1 `:2837`][filter-intra flag 0 `:2842-2845`, allowed `:5047-5059`; never chosen][luma TX_16X16 `:2846-2849`][U then V TX_8X8, chroma 8x8 UV_DC_PRED, edge counts `min(8, cw-uvX)`/`min(8, ch-uvY)` `:2875-2906`]`; `is_chroma_reference` always true at 4:2:0 `common_utils.h:315-320`; `updatePartitionContextFull` at the leaf `:2936` (full-height `left[mi_row+i]`; `entropy.h:663-678`, `entropy.cpp:2096-2104`; old `updatePartitionContext` `&15` ring kept `entropy.cpp:2088-2094`; decoder `MAX_MIB_SIZE=32` mi ring `av1_common_int.h:1443-1453`/`:1541-1546` agrees for the forced tree); `keyframeGridGeometryValid` `:2564-2585` (multiples of 8 `:2565-2570`, max 4096 `:2571-2577`, every reached 16x16 leaf both flags `:2541-2550`), `keyframeGridLeafCount` `:2604-2612` (`:2587-2602`), per-leaf DFS coeff/eob indexing `:2987-2992`; `DcSignLevelCoeffNaT<N>` `entropy.h:818-830` (`DcSignLevelCoeffNa = <64>` stays 128 B; `DcSignLevelCoeffNaWide = <1024>`), `writeBlockCoeffs`/`readBlockCoeffs` templates `entropy.h:875-890`, `entropy.cpp:2535-2575`/`:2576-2582`, explicit instantiations `:2840-2867`; `src/l20_api/av1_gpu_enc.cpp`: `genericGeometrySupported` delegates `:65-67`, `runKeyframeGrid` `:172-244` (leafCount buffers `:178-194`, wide NA `:201`, walk `:206-209`, recon dims `:230-242`), create gate `!isPinned64` `:268-274`, pinned/generic routing `:390-399`, `recon` real dims `:422-440`; `tools/cli/cli_main.cpp` usage `:88-104`, version `:137-139` | composed equivalent over the landed l7 writers; no compiled-SVT `write_modes_sb` symbol oracle: recursive independent l7 read-back (`test_p4_3_keyframe_grid.cpp` 7 cases / 4,590 assertions) + `ecFrameCdfsEqual` + full-tile `odEcDecTell` + ffmpeg 8.0.1 libdav1d/libaom decode-and-recon equality | 587 added non-blank non-test src / 256 superseded (net +331): l6 494 = h 28/15 + cpp 466/183 (numstat +474/-183); l7 71 = h 28/5 + cpp 43/2 (+45/-2); l20 13/44; cli 9/7; test_p4_3 +251/-96 non-blank (217 -> 372 nb; 229 -> 392 lines); test_cli +42/-32; matrix +11/-8; matrix doc +9/-7; design +203 lines (+196 nb); cumulative P4 non-test src 2,833 nb; 2 additive `.obu` + 2 raws (176x144 7,315 B sha `193CE232...7145522C` + recon 38,016 B `7B8A7EAD...79FDD090`; 1280x720 241,216 B sha `50668072...9FCE6377` + recon 1,382,400 B `456EBF84...F8EC4A88`); totals 29 `.obu` + 17 raws; matrix B-14/B-15; see P4-3 tail section and item 45 |

FFMPEG VERSION CORRECTION (measured 2026-12-17 at `36d760e`): the ffmpeg
on PATH on this machine is 8.0.1-full_build-www.gyan.dev (libdav1d
default); the "ffmpeg 8.1.2" in the a4a/a4b/a4c/P2-10b rows above is the
ffmpeg on PATH at the time those cells were recorded. Under 8.0.1 all
four inter decode gates (`-Inter 64`, `-Inter2 64`, `-InterSearch 64`,
`-InterSearch2 64`) re-ran exit 0 / 6/6 planes content-1:1; artifact B
also cross-decodes with libaom-av1 (12,288 B, F1 0/6,144 vs the committed
raw). P2-13a (`3c74270`) re-ran the new `-InterSearchO 64` under the same
8.0.1 build: exit 0, 12,288 B = 2 frames, 6/6 planes content-1:1; libaom-av1
cross-decode 12,288 B, F1 0/6,144.

## l9_analysis (src/l9_analysis) - the AN-series

Host-only content analysis, 1:1 with the pinned analysis C; no GPU
twin (parked, named). Span-by-span anchors in the A11/A13/A14 rows of
`tools/coverage_areas.txt`; the family-level record:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| pic_analysis_process.c | mean/variance family: `mean8x8`, `meanSquare8x8`, `subMean8x8`, `subMeanSquareValues`, `intermVarFour8x8`, `b64Variance`, `variance16x16`/`variance8x8` | exact (hand) | svt_compute_mean_c :194-214, svt_compute_mean_squared_values_c :220-240, the sub-mean pair :242-284, svt_compute_interm_var_four8x8_c :286-313 (COMPOSES the pair - four side-by-side 8x8s along one row origin, not quadrants), compute_b64_variance :318-442 (every fold per array; the Full branch ported alongside the live Sub); the VAR macro instances from C_DEFAULT/variance.c |
| pic_analysis_process.c | sampling/stats: `calculateHistogram`, `downsample2d`, the pad family (`padInputPicture`, `padInputPicture16bit`, `padInputPictures`), `downsampleFilteringInputPicture` | exact (hand) | calculate_histogram :170-188 (file-local, no header twin), svt_aom_downsample_2d_c :134-164 (declaration twin motion_estimation.h:33-35, A3-charged), the pad spans :648-:866 + :1549-1615, the HME driver :1498-1547 |
| pic_analysis_process.c | detectors: `countColorsWithThreshold`, `isValidPaletteNbColors`, `findDominantValue`, `dilateBlock`, `getSbyPerpixelVariance16x16/8x8`, `scAaCollectCounts`, `isScreenContentAaAware`, `isScreenContent`, `isInputLumaDominant` | exact (hand) | the AN8 spans :911-1429 (the AA-aware form :1207-1350, the plain form :1354-1429) and AN9 :1440-1493 with its FRAME_LUMA_DOMINANT_* defines; the detectors consume NONE of the mean/variance primitives (checked against the reference's actual inputs) |
| fft_common.h + fft.c | `fft1d2..fft1d32` / `ifft1d2..ifft1d32` (the GEN_FFT/GEN_IFFT macro bodies, :113-414/:416-823) + the 2D drivers `fft2dN`/`ifft2dN` (fft.c:51/:108) | exact (hand) | float, the macros' own scalar instantiation (T_VEC = float); the fft.c entry-instantiation lines are not ported (our names are direct); the 2D inverse is the REAL/IMAG split-and-pack rearrangement, NOT a five-pass mirror; the fft->ifft roundtrip uses n * 1e-4 tolerance (test-header documented) |
| noise_util.c | the noise-tx family: `noisePsdGetDefaultValue`, `noiseTxMalloc`, `noiseTxForward`, `noiseTxFilterC`, `noiseTxInverse`, `noiseTxFree` + the OD_DIVU table | exact (hand) | :20-:111 (87 nb) - the spectral filter k_beta = 1.1f, the 1/n normalization lives in noise_tx_inverse (the composed forward->inverse is identity); the OD_DIVU table :113-:370 (258 nb) is transcription - the paired-metric caveat applies, stated; diff-verified + sentinel rows in test_noise_util.cpp |
| noise_model.c | the noise strength solver (:104-397), the flat-block finder (:399-634) + the model init/update (:636-1157): `noiseStrengthSolver*`, `flatBlockFinderInit/Free/ExtractBlock/Run`, `getBlockMean`/`getNoiseVar`, `noiseModelInit/Free/Update/SaveLatest`, `extractArRow`, `addBlockObservations(Internal)`, `addNoiseStdObservations`, `arEquationSystemSolve` | exact (hand) | AN16/AN17; named deviations: malloc-failure branches, the NOISE_MODEL_LOG_SCORE debug blocks and the use_highbd ternary parked (8-bit discipline); AomNoiseStatus -> enum class with the reference's own ordinals; the linsolve + fclamp dependencies counted under A13 |
| temporal_filtering.c | TF1: the planewise temporal filtering kernel family in src/l9_analysis/temporal_filter.{h,cpp} (namespace analysis::temporal) | exact (hand) | 534 nb measured span-by-span (judge exact): the log1p_tab_fp16 table :339-:565 (227, mechanically extracted, 0 hand-typed), noise_log1p :568-:586, the decay/shift factors :589-:619, the expf/sqrt tables :624-:677, the squared-error sum :697-:707 and both planewise kernel pairs (zz :738-:814, non-zz :930-:1087); the consumed MeContext fields threaded as parameters; the brief's "partial vs full split" phrasing did not reproduce (the half-open subblock/quadrant rule pinned via M3); parked named: the hbd twins, the subpel searches, block_plane_wise, apply_filtering_central |
| pack_unpack_c.c + blend_a64_mask_c.c + variance.c | PU1: `packunpack.{h,cpp}` - pack_unpack_c.c WHOLE (all 7 kernels), blend_a64_mask_c.c WHOLE (the vmask blend; its reference name carries "highbd" but the body is struct-free, judgment named), `varianceCore` + the 20 missing VAR instances | exact (hand) | 236 nb (183 + 31 + 22); the general two-buffer shape coexists with AN8's offs-folded shape; the FINDING pinned: at bStride 0 varianceCore still indexes b[0..w-1] - the offs array is REAL; parked named: SUBPIX/OBMC_VAR, the bilinear helpers, upsampled_pred, the highbd wrappers |
| variance.c (the SUBPIX/OBMC spans) | SUB1: the subpel variance family in src/l9_analysis/subpel.{h,cpp} - the bilinear 2-tap pair (`filterBlock2dBilFirstPass`/`filterBlock2dBilSecondPass`) + table, the SUBPIX_VAR macro + 22 instances, the obmc core + OBMC_VAR/OBMC_SUBPIX_VAR + 22 pairs | exact (hand) | 149 nb new-to-the-port; FOUR BRIEF CORRECTIONS by measurement: bilinear_filters_2t is [8][2] with row 0 = {128, 0}, the rounding is (sum + 64) >> 7, the counts are 22/22/22, the offset grid is 0..7 per axis (pinned over the FULL 64-offset grid); 15 TEST_CASEs, 7 mutations killed; upsampled_pred -> IP1 landed it (l12); the highbd wrappers -> HB1 |
| C_DEFAULT/variance.c:162-181 + :337-352 | HB1 (l9 share): `varianceHighbd` + `highbdMse16x16` in packunpack.{h,cpp} | exact (hand) | 31 nb; the 8-bit-discipline parks RESOLVE for A14's completion; derivation-relationship fixtures (hbd == lbd widened at bd 8) |
| pic_analysis_process.c (the vmaf spans) + temporal_filtering.c :3556-:3733 + firstpass.c | AM1+AN20: the vmaf activity-masking family - the nine vmaf calculators + box blur + unsharp + the preprocess driver (pa_ctx/pcs walls threaded), the preprocessing statistics (histogram bins + spatial statistics + gathering), the temporal_filtering.c helpers (`estimateNoiseFp16`, `avgMad`, gradient coherence, the unsharp+blur row kernels) and the firstpass pure accumulation pair | exact (hand) | 386 nb (238 + 89 + 135 + 13, judge re-measured exact); 25 TEST_CASEs, 11 mutations killed (M9 killed after a delta-plane strengthening); the gate_start +1 off-by-one UNOBSERVABLE under the committed float bands - recorded, not faked; the output_stats TWO_PASS wall stays parked; the INPUT side for the A4 RDO campaign, conformance-free |
| temporal_filtering.c | A11D: the temporal-filtering central path in src/l9_analysis/temporal_filter - `applyFilteringCentral` (8-bit + hbd), `getFinalFilteredPixels`, `tfUse64x64Pred`, `convert64x64InfoTo32x32Info`, `setHmeSearchParamsMctf` | exact (hand) | 197 nb charged to A11 (+40 nb of svt_psnr HIGHBD_VAR to A13); the T6 remainder was discarded (broken staging); the six verified commits (T1-T5) merged |
| temporal_filtering.c (the driver surface) | A11E: `temporal_driver.{h,cpp}` - the temporal-filtering drivers (block-plane-wise, subpel searches, inter-prediction drivers, produce-pic carriers, pad/decimate, save buffers) | exact (hand) | 2,209 nb charged to A11; 34 TEST_CASEs; coverage-only |

## l10_filters (src/l10_filters) - the DF/CDEF families

Host-only post-filter kernel families; coverage-only (nothing is
wired into an encode loop, the filter enable bits stay 0). Span
anchors in the A8 row of `tools/coverage_areas.txt`; the family-level
record:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| deblocking_common.c | the mask/flat/hev gates (`filterMask2/filterMask/filterMask3Chroma/flatMask3Chroma/flatMask4/hevMask`), `filter4/6/8`, the `lpfHorizontal/Vertical 4/6/8` entry points, `updateSharpness` | exact (hand) | DF1 (:152-:589); blimit/limit/thresh flattened from the SIMD_WIDTH element-[0] reads to scalars; hev_thr excluded (set by the loop_filter_frame_init wall); highbd_* parked |
| deblocking_common.c | the 14-tap family: `filter14`, `mbLpfHorizontalEdgeW`, `lpfHorizontal14`, `mbLpfVerticalEdgeW`, `lpfVertical14` | exact (hand) | DF2 (:786-:889); flat2 = the OUTER flatness vs p0/q0; the h/v count pins (count=1 step=4 / count=4) mutation-verified; the else chain stacks filter14 -> filter8 -> filter4 from the DF1 primitives |
| cdef.c + cdef_copy.h + enc_cdef.c | `cdefFindDir` (+ dual/list + the 8-bit twins), `cdefFilterBlock` (16-bit) / `cdefFilterBlock8bit` / `cdefFilterBlock8bitBounded`, `cdefPriStrength`/`cdefSecStrength`, the fb/lbd driver chain (`cdefFilterFb`, `cdefFilterFbLbdImpl`, the luma/chroma wrappers, `cdefFilterFbLbd`), the copy helpers (`cdefCopyRect8To16`, `cdefCopyRect8`, `cdefCopyRect16`, `cdefCopySb8To16`, `cdefFillRect`) | exact (hand) | CDEF1 (find_dir + filter kernel family, 367 nb) + CDEF2 (the fb/lbd drivers + copy helpers, 377 nb); the direction table is the padded +2-offset form; the 16-bit kernel is the SPEC, the 8-bit twins their own 1:1 bodies with the derivation pinned BY TESTS; the strength derivation factored out for testability (cdefSign precedent); corner_match/corner_detect orphaned |
| enc_cdef.c | the mse/search block: `cdefMse8xn/4xn16bit`, `cdefMse8xn/4xn8bit`, `cdefComputeDist16bit/8bit`, `cdefApplyFb` (the halo/copy walk, inside CDEF_8BITS_PATH), `cdefSearchOneDual`, `cdefJointStrengthSearchDual` | exact (hand) | CDEF3 (318 nb measured by the judge span-by-span; the mse kernels mse_8xn_16bit :24-:35 through mse_4xn_8bit :63-:76, the dist bodies :77-:151, cdef_apply_fb :200-:298, the dual searches :714-:818); PARKED (named): svt_sb_compute_cdef_list, svt_av1_cdef_frame, svt_pick_cdef_from_qp, propagate_cdef_strength, finish_cdef_search (the struct-walled driver chain) |
| restoration.c | the math core: `sgrParams` (:31-:49), `extendFrameLowbd` + the `extendFrame` entry, `copyTileLowbd` + the dispatcher, the `boxsum` family (:430-:594), `decodeXq` (:597-:608), the `xByXplus1`/`oneByX` tables | exact (hand) | LR1 (243 nb measured span-by-span); the boxsum edge handling is TRUNCATION (a 2D box sum clamped at the array bounds), pinned by an independent clamped-box oracle; the data tables carry 0-mismatch formula oracles over ALL entries; svt_decode_xq is the params-aware form (r[0]==0 -> xq[0]=0, xq[1]=(1<<7)-xqd[1]; else xq[1]=(1<<7)-xq[0]-xqd[1]), not the spec-style constants; file-local statics exported for testability (cdefSign precedent); highbd assert-parked (8-bit discipline) |
| restoration.c :632-:962 | the selfguided restoration family: `selfguidedRestorationFastInternal` (estimation rows stepped by 2, the *6/*5 kernels), `selfguidedRestorationInternal` (stride 1, the 3x3 *4/*3 kernel), `selfguidedRestoration` (dgd32 staging + the r[0]/r[1] skip pair), `applySelfguidedRestoration` | exact (hand) | LR2 (306 nb measured, 6 named-parked: the highbd staging loop and the CONVERT_TO_SHORTPTR write); the SGR constant set (SGRPROJ_* ) carried in restoration.h |
| restoration.c :216-:397 + :399-:477 + :1040-area walkers | LR3: the stripe/unit family - `wholeFrameRect`, `countUnitsInTile`, `getStripeBoundaryInfo`, the `setupProcessingStripe`/`restoreProcessingStripe` pair, `wienerFilterStripe`, `sgrprojFilterStripe`, `loopRestorationFilterUnit` | exact (hand) | 249 nb ported, 571 nb named-parked (the highbd stripes, the Av1Common-walled filter_frame pair, the tile walkers); the wiener stripe consumes convolve::wienerConvolveAddSrc (the l10 link line gained av1_convolve under a JUDGE COURT ORDER, one line); FINDINGS pinned: WienerInfo's alignas(16) is LOAD-BEARING (the convolve selects its tap row BY ADDRESS ALIGNMENT, measured offV=15) and the wiener stripe's w round-up rule differs from sgrproj's plain AOMMIN |
| grainSynthesis.c | GR1: the film grain synthesis core in src/l10_filters/grain.{h,cpp} (namespace l10_filters::grain) - `gaussianSequence` (:28-:181, 2,048 entries transcribed, caveat STATED, diff-verified), the rng pair (:306-:328), `initArrays` (:182-:266), the luma/chroma grain generators (:328-:466), scaling (:466-:506), `addNoiseToBlock` (:506-:607), `filmGrainParamsEqual` (:709-:793), the copy helpers + boundary overlaps (:793-:865) and the frame driver `addFilmGrainRun` (:865-:1140) | exact (hand) | 998 nb of 1,140; hbd :607-:709 (92) + dealloc :266-:287 (18) named-parked; the brief's noise_shape parameter does not exist in the reference (corrected); ~30 TEST_CASEs, 15 mutations killed |
| deblocking_common.c + deblocking_filter.c (hbd) | A8W1: the hbd deblocking family in src/l10_filters/deblock_hbd.{h,cpp} (`signedCharClampHigh`, the highbd mask/flat/hev gates, `highbdFilter4/6/8/14`, `lpfHorizontal/Vertical 4/6/8/14`, the mb-level edge walkers) and the DLF-search walls in deblock_driver.{h,cpp} (`disableDlfTh`, `svtCopyBuffer`, `pictureSseCalculations`, `tryFilterFrame`, `searchFilterLevel`, `meBasedDlfSkip`, `svtAv1PickFilterLevel`) | exact (hand) | 770 nb measured (347 hbd kernels + 423 walls); 315 cases / 35,207 assertions; the RE8A walk hbd dispatch resolves (filterBlockPlaneVert/Horz select 4/6/8/14 on the plane's bit depth); fourteen judge-adjudicated staged-fixture errata; parks named: the svt_aom_ac_quant_qtx call site, the dlf_process SSE persistence, the recon-pic selector, the EB_NEW temp-recon allocation; conformance-free |
| restoration_pick.c | A8R: the restoration_pick pure-math surface in src/l10_filters/restoration_pick.{h,cpp} - the proj-error/subspace family, the sgr search (encode/apply/search/count), the wiener normal equations/linsolve/decompose/score/finalize/count and both hbd twins | exact (hand) | 831 nb; 23 TEST_CASEs; the RestSearchCtxt driver wall parked named; the campaign's fixture repairs (the hc row stride) were test-side - the ports agreed with the reference |
| enc_cdef.c + cdef_process.c + rest_process.c + grainSynthesis.c + restoration.c (hbd) | A8D: `cdef_driver.{h,cpp}` and the hbd additions - cdef_frame/pick_from_qp/propagate/finish, the cdef_process compute_dist/cdef_seg_search/copy_recon/superres upscale, the rest_process kernel iter/recon/statistics, the grain hbd twins and the restoration hbd extend/copy/selfguided branches | exact (hand) | 1,583 nb; 52 TEST_CASEs; the struct-walled drivers parked named |

## l11_resize (src/l11_resize) - AN21

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| resize.c :147-:489 + :36-:137 + super_res.c :20-:47 | the resize 1D kernel family (`resize` namespace): the resampling algorithm generic over the filter phase + the four interpolation tables + the 1000-set | exact (hand) | 328 nb algorithm (judge re-measured) + 99 nb tables + 28 nb charged to A8; 21 TEST_CASEs, 8 mutations killed; one property-RED was a TEST BUG (the in_length==1 break) corrected with M3 proving the correction's discrimination; parked named: save_YUV :782-:791, pack/unpack_highbd :791-:881, the EbPictureBufferDesc resize_frame driver :881+ |
| resize.c :489-:779 | RS2: the hbd resize 1D family - the highbd interpolate cores, the symmetric even/odd downsamplers, the multistep resampler, the fill pair and the plane drivers | exact (hand) | 273 nb (judge re-measured exact), resolving the AN21 8-bit discipline park (the HB1 pattern); BRIEF CORRECTION measured: the hbd path does NOT scale filter coefficients by bd - the only bd dependence is clip_pixel_highbd (cited per call site); the hbd@bd8 == 8-bit-twin sweep over the enumerated length set + bd-10/12 clamp-firing absolutes; 35 TEST_CASEs / 921 assertions, 6 mutations killed (M3's boundary flip SURVIVED its first fixture - killed after an edge-contrast input); the stale-exe lesson re-learned: every mutation is now compile-checked before its kill is claimed |

## l12_convolve (src/l12_convolve) - CV1

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| convolve.c | the convolution kernel family (`convolve` namespace): scalar products + `getFilterOffset`/base, the add-src horiz/vert hip paths, the wiener add-src (`wienerConvolveAddSrc`, the uint16 staging contract: temp stride 128, h+6 rows, sentinel row), `convolveHoriz`/`convolveVert` + the convolve8 pair, `ConvolveParams` + `getConvParamsWiener` + the `sub_pel_filters_8` table (128 entries, diff-verified) | exact (hand) | 163 nb (judge band 161-163); highbd :155-:253 (93) parked; 14 TEST_CASEs, 6 mutations killed; LR3's wiener stripe depends on it |
| inter_prediction.c (the filter tables) + C_DEFAULT/variance.c:71-:137 | IP1: the interp filter-params machinery + `upsampledPred` in l12_convolve - the five filter tables (sub_pel_filters_4/8sharp/8smooth/bilinear/4smooth, 80 nb, mechanically transcribed + diff-verified), `extractInterpFilter`, `getConvolveFilterParams`, `getInterpFilterParamsWithBlockSize`, `makeInterpFilters` + the enums/struct | exact (hand) | +203 across A3 (+105 tables + params/getters), A13 (+34 enums/struct), A14 (+64 av1_get_filter + upsampled_pred - BRIEF CORRECTION: the brief misplaced upsampled_pred in inter_prediction.c, grep 0 hits there; the body (void)s every struct param and carries four paths); 33 TEST_CASEs / 1,941 assertions; 7 mutations (6 killed + M2 SURVIVES BY CONSTRUCTION - a dead staged row is output-invisible, sharpened to a killed M2b); M7 FINDING: composition tests are BLIND to shared-selection mutations - the enumeration tests discriminate |

## l13_palette (src/l13_palette) - PAL1 + SEG1

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| palette.c (+ pic_analysis_process.c :868-:909) + k_means_template.h | PAL1: the palette + k-means family (the palette builders/tokenizers + `countColors` + k-means bodies both dims, k = 2..8 enumerated) | exact (hand) | 389 nb of palette.c (+18 of pic_analysis_process.c charged to A11 - count_colors' body lives THERE); BRIEF CORRECTIONS pinned: dim-2 k-means has no portable-C caller (palette.c:526 is dim 1) - ported + tested anyway; 39 TEST_CASEs, 9 mutations killed (three sharpened after surviving their first form, disclosed) |
| segmentation.c + segmentation_params.{c,h} | SEG1: the struct-free segmentation surface (`getVarianceForCu` :23-:84, `calculateSegmentationData` :260-:271, `findSegmentQps` :273-:326 + the params tables) | exact (hand) | 116 nb ported, 165 parked (the roi_map/PCS walls); `temporally_update_qps` grep-verified DEAD (declared, defined nowhere); the QUIRKS preserved 1:1 and fixture-pinned: the ROUND identity (step_size can only ever be 1), the POW2 narrowing wraps, the descending bin-edge pairing, the transposed getVarianceForCu index pairings, log2f_safe = get_msb(x\|1); 17 TEST_CASEs, 6 mutations killed |
| palette.c (the remainder) + segmentation.c (the ROI map) | A12P: the palette remainder (`countColorsHighbd`, block dimensions, cache, `paletteRdY`, `searchPaletteLuma`, color-map params/cost/tokenize) + the segmentation ROI-map surface | exact (hand) | 549 nb; 19 TEST_CASEs; coverage-only |

## l14_utility (src/l14_utility) - U1

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| utility.c + common_utils.c (ssSizeLookup + getPlaneBlockSize) | U1: the utility surface (`l14_utility` namespace) - the block geometry builder `svt_aom_build_blk_geom` (:332-:413 = 82), the md-scan walk (:227-:289), the coded-unit + mini-GOP stats arrays, the ns/d1-depth-offset tables, `hvsizeToBsize` | exact (hand) | 347 + 31 = 378 nb to A13; the FULL builder enumeration over all 11 geoms + the GEOM_2 85-block cross-check against coded_unit_stats_array (two independent transcriptions agreeing through the algorithm); 26 TEST_CASEs / 647 assertions; 6 mutations killed - M6 by CRASH (the mutated gate overruns the 41-entry test array, fail-fast 0xC0000409, mechanism named); park named: the FIXED_POINT_ASSERT_TEST breakpoint (dead under NDEBUG) |
| mathutils.h + definitions.h/utility.h/common_utils.* + random.h + svt_psnr.c + svt_time.c/svt_malloc.c | A13U: the utility/math helpers - linsolve/least-squares/multiply_mat, the definitions/utility scalar helpers, the common_utils remnants, the random.h LCG, the svt_psnr SSE core and the svt_time/svt_malloc surfaces | exact (hand) | 312 nb ported (+28 A6P CFL macros, +40 A11D HIGHBD_VAR instances = 380 charged); 64 TEST_CASEs; the null-free test carries a real allocator/alignment assertion (the CHECK(true) replaced); +10 nb of A10S/A10Q carries (56.7% close) |

## l15_rc (src/l15_rc) - RC1 + RC2

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| (the rate-control qindex-mapping table source file) | RC1: `rc_tables.h` - 18 qindex-mapping tables x 256 | exact (mech) | 278 nb, mechanically extracted; the runtime diff-verify test parses the reference file itself; the PAIRED-METRIC CAVEAT STATED (transcription, not algorithm - the AN14 OD_DIVU precedent); RED included the STALE-EXE TRAP (a ctest 'pass' over a failed build - caught, re-run clean) |
| rc_vbr_cbr.c / rc_rtc_cbr.c / rc_crf_cqp.c / rc_aq.c / rc_process.c | RC2: the rate-control arithmetic + driver families in src/l15_rc/rc_arith.{h,cpp} - the R1-R3 active-quality/one-pass helpers, the D-series qindex/qdelta arithmetic, the AQ series, the one-pass alloc/dyn-resize family, the RTC primitives + the RTC-CBR driver family (incl. the Kalman rcf state), the recode helpers + `recodeLoopUpdateQ`, the VBR updater + postencode pair + regulated pair, the cyclic-refresh trio | exact (hand) | 2,447 nb across waves A-D, span-measured; the 8-bit dc/ac qlookup rows mechanically extracted (the 10/12-bit rows are the CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch, pinned); integer outputs exact, doubles at fabs 1e-9; the oracles parse the reference tables (five hand-trace errors caught); parks named: the TPL-lambda wall (85 nb), the mutex ops, the debug prints, the pick-q/rate-allocation shell |
| rc_process.c + initial_rc_process.c + pass2_strategy.c | A9R: the remaining rate-control arithmetic in src/l15_rc/rc_arith.{h,cpp} - the rc_process.c rd-multiplier/lambda family, the initial_rc_process.c tpl-level pair + `set1pvbrParam`, and the pass2_strategy.c two-pass stats/correction/GF arithmetic | exact (hand) | 470 nb; 10 commits; the queue/PCS/SCS drivers and the TPL-lambda wall parked named |
| rc_process.c + pass2_strategy.c + initial_rc_process.c | A9D: the remaining rate-control arithmetic in src/l15_rc/rc_arith.{h,cpp} - the rc_process reset/update-counts/init-frame-stats/rc_handle_superres/generate_sb_qindex/packetization feedback, the pass2_strategy GF allocation/interval/lap/kf/set-rc-param/postencode families and the initial_rc_process tpl-group/store_extended_group/process_lad_queue surface | exact (hand) | 1,691 nb; the queue/PCS/SCS drivers and the TPL-lambda wall parked named |
| pass2_strategy.c + rc_process.c + initial_rc_process.c (the drivers) | A9E: the rate-control driver remainder in rc_arith - the pass2 tails, LAD queue, rc_process percentage trio, TPL r0-boost/pick-q tables, VBR correction, interval-param, CBR active-best, q pickers, CRF/CQP family, qindex driver and rate-allocation composition | exact (hand) | 1,493 nb reported (1,000 charged to A9 + 72 to A4; the rest re-measured over the A9 capacity) |

## l16_rdo (src/l16_rdo) - the RE-series (A4 machinery) + EMC1/EMC2/MD1/A4M/A4C + P2-6/P2-7/P2-8

The A4 golden-regeneration campaign: RE1-RE4 are the machinery rungs
(CONFORMANCE-FREE), RE5-RE7 are the wiring rungs (the gated golden
events), and EMC1/EMC2/MD1/A4M/A4C are the later coverage-only surfaces.
Span-by-span anchors in the A4 row of `tools/coverage_areas.txt`; the
family-level record:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| md_rate_estimation.c :50-:640 (+ the header tables) | RE1: the rate-estimation core - `getSyntaxRateFromCdf`, the estimate_syntax_rate INTRA surface, the mv class + nmv cost tables (`getMvClass`/`mvClassBase`), the coefficient-rate estimator, the interintra-allowed helpers, av1_prob_cost + the ext-tx tables | exact (hand) | 485 nb JUDGE-CHARGED (the writer's 645 struck: the parked inter block 90 + the 69-nb struct carry per the AN17 precedent); 110,035 assertions, 10 mutations killed; M3's LESSON: an oracle reading the same fixture as the port cannot see a substitution bug (the fixture was made divergent); the cfl sign-cost quirk verbatim (the first draft's sign_fac_bits on both planes caught by the oracle); parks named: update_stats (BlkStruct-walled), update_part_stats (pcs-walled), the inter block |
| full_loop.c :613-:1236 + the verified carries | RE2: the optimize_b trellis - the cost helpers, the three trellis updaters + update_skip + update_coeff_eob_fast, `fastOptimizeB`, the driver with the pcs/ctx walls threaded as OptimizeBArgs; the GENERATED eb_av1_scan_orders (via svt_aom_init_iscan), the tx-size tables, get_eob_pos_token/get_txsize_entropy_ctx, cabac + rd_cost carries, and the court-ordered nz_map_ctx_offset.inc byte-copy (runtime twin-checked against both the l7 copy and third_party coefficients.c) | exact (hand) | 1,222 nb total charged (A1 +1,043, A4 +33, A5 +30, A13 +116; carries verified as function/table surface, not struct carries, per the AN17 precedent); 17 TEST_CASEs / 611,254 assertions incl. the RD-MONOTONICITY property over the full grid + the full test-side transcription oracle; 9 writer mutations + the judge's J3 survivor sharpened (the fast path's zbin-trim had no boundary fixture; the flip band absCoeff in [29,56] at shift 0); BRIEF CORRECTIONS: the span map drifted, "scan tables landed in l3" was WRONG, the tx-helper family lives in l7 (unlinkable) |
| rd_cost.c :107-:640 + the carries | RE3: the rd_cost.c symbol-cost surface - transform_type_rate_estimation, update_eob_context (the cdf state-comparing grid), cost_skip_txb, the one_eob + eob_loop + cost_coeffs_txb driver, the uv fast rate + intra fast cost; the mv trio subset, av1_ext_tx_ind + update_cdf + get_unsigned_bits/write_uniform_cost, the ext-tx getters, is_comp_ref_allowed | exact (hand) | 576 nb JUDGE-CHARGED (the writer's 583 minus THREE double-counts caught at merge: build_nmv = RE1's span, get_qc_dqc/get_coeff_dist = RE2's spans, the nz-map twin = the RE2 .inc re-listed); 24 TEST_CASEs incl. the 19-shape x 16-type tx-type grid; 8 writer mutations + THREE JUDGE PROBES all killed (the eobFlag cdf16 adaptation nsymbs corruption caught by BOTH the state assert and the state-comparing memcmp grid; the CFL high-nibble index corruption; the driver's not-skip base-cost swap); parked named: the inter surfaces (~1,074 nb) + the in-body palette tail |
| ac_bias.c + the candidate injectors (mode_decision.c) | RE4: ac_bias + the intra candidate-injection family - the psy-distortion family (the brief's 'ac_bias tables' do not exist - corrected; the hbd twin parked), the candidate-set CONSTRUCTION over the enumerated intra modes + the angle-delta counter walk (the search's definition), `isValidMvDiff` + the classified support carries | exact (hand) | 462 nb (117 + 201 + 14 + 144, judge-verified span-by-span; the InjectedCandidate carry uncharged per the AN17 precedent); 39 TEST_CASEs (114 total, 644,596 assertions); 9 mutations killed (M9 the psyFullDist llrint SURVIVED its first fixture - sharpened with a half-to-even discriminator, the RE2 J3 pattern); THE ERRATA (judge-adjudicated at 9e999ef): FILTER_INTRA_MODES 7 -> 5 with the definitions.h:1361 mis-citation fixed (the reference's count is 5 at definitions.h:1295-:1302) AND fimodeToIntradir's 5th entry DC_PRED -> PAETH_PRED (=12, the reference's fimode_to_intramode at definitions.h:1304) - a latent semantic bug, latent-safe because the FI costs are not wired; the test oracle mirrored both errors, fixed together; parked named: the palette injection, the sframe/me candidates (inter), the psy hbd twin; the decision loops LANDED at RE5/RE6 |
| (the l6 wiring - pipeline.cpp + composition.c) | RE5: the RD-lite D2 wiring rung (the first gated golden event) - `rdliteLambda` (the policy lambda, q == 0 ? 0 : q), `initRdliteFrameCtx` (the l7 EcFrameContext -> l16 MdRateEstimationContext bridge), the kf-y ctx bridge, `rdliteDecide` (variance<<4 distortion + intraFastCost + RDCOST, strict < tie-break) wired into decideBlockMode4x4..64x64 + the generator svtd_rdlite_decide twin; chroma UV stays SAD-only | policy (the composition is ours; every consumed primitive is 1:1 from RE1-RE4) | the new mode map EXPOSED two latent FI emission bugs the SAD map masked (d4: the FI symbol through a per-site local cdf re-initialized from default while the decoder reads the ADAPTING frame_context->filter_intra_cdfs[bsize]; d32: svtd_bsf3_tile_data_v2 had NO FI write at all) - both fixed before the regen; artifact matrix d4 30->31 / d16 44->43 / d32 47->49 / d64 441->440 / color4 183->199 / color8 137->147 / color16 133->136, ALL decode content-1:1; GATE 884,851 -> 884,651 B (-207, 96 lines); the paired conformance count re-verified 9 artifacts x decoders |
| (the l6 wiring - pipeline.cpp + composition.c) | RE6: the angle-delta wiring rung (the second gated golden event) - the emission delta=0 park (pipeline.h:156) RESOLVES: rdliteDecide enumerates angleDelta over {-3..+3} for directional candidates (bsize >= 8X8; at 4x4 no variants), the angular-pred-level policy = 1 (ours, named), ModeDecision gains the angleDelta field; 11 predictor sites + 7 writeKfLumaMode sites; UV delta stays 0 (the chroma rung boundary); the mirror gains the enumeration (17 call sites); new gate fixtures bsf1q_* + bsf3v2_deltas | policy (as RE5) | artifact matrix: d4/d8/d16/d64 byte-identical, d32 49->50, color4 199->209, color8 147->146, color16 136 moved; GATE 884,651 -> 884,897 B (+246, 427 lines); 6 mutations (4 killed + M3/M5 SURVIVED their first forms and were SHARPENED: the distortion-dominance blind spot -> the direct rate-consumption pin; the no-delta-3-fixture blind spot -> the written-symbol off-by-one kill); the judge probe (the emission delta-symbol arithmetic +1 off) killed by the l7 gate-byte fixture; the paired conformance count re-verified 9/9 |
| (the l6 wiring - pipeline.cpp + composition.c) | RE7: the tx-type rung (the third gated golden event) - the derived intra UV tx-type (`intraUvTxType`, transform.h:97) lands in the emission; the nine artifacts regenerate (d4 33 / d8 30 / d16 43 / d32 66 / d64 440 / color4 214 / color8 161 / color16 136 / color32 165 B, all content-1:1); GATE 884,897 -> 885,347 B (+450, 427 lines) | policy (as RE5/RE6) | the artifact sizes and the gate figure are the current committed values; the FI/uv_mode/delta surfaces are unchanged from RE5/RE6 |
| enc_mode_config.c | EMC1: the mode-config conveyor in src/l16_rdo/mode_config.{h,cpp} (slice 1 + batches A/B/C - the qp-th scaling, pf/angular, wn/sg/dlf levels, GM controls, HME/ME search params, the prune ctrl setters, the CDEF search/recon setters, the dlf/intrabc/palette setters, sig_deriv_multi_processes, inter-comp ctrls, level getters + enable wrappers, OBMC controls, the MD search/subpel/rdoq/shaving/txt/interpolation-search/cand-reduction setters) | exact (hand) | 4,050 nb measured; the CONFIG_ENABLE_GLOBAL_MOTION/_LOSSLESS/_INTER_INTRA forks threaded as runtime parameters (the pinned build is neither RTC_BUILD nor MINIMAL_BUILD); poison-and-oracle whole-struct discipline; the l16 target closes at 185 cases / 4,707,133 assertions; one oracle remap adjudicated (sig_deriv_me_tf writes me_safe_limit_zz_th, not me_static_b64_th) |
| enc_mode_config.c :4396-:9339 | EMC2: the remaining mode-config conveyor in src/l16_rdo/mode_config.{h,cpp} - the NIC/NSQ/intra/pd0/pd1/tx/cfl/rate-est/mds0/depth-refinement setters, the max-block-size and enc-dec derivation families, the disallow/nsq-geom getters and the light-pd1/default/rtc/allintra drivers | exact (hand) | 4,174 nb; 48 TEST_CASEs; the pic-level config coordinators parked named |
| enc_dec_process.c + mode_decision.c + picture_operators_c.c + ac_bias.c | MD1: the mode-decision pure-arithmetic surface in src/l16_rdo/md_slices.{h,cpp} - the similarity + cc1/cc2 family, the SSIM family (incl. the hbd twins and the block walkers/dispatch), the hbd hadamard trio, the hbd psy (unwired) and the MV/ME helpers | exact (hand) | 572 nb; 23 TEST_CASEs (137/137 cases, 644,997 assertions at the slice); three RED rounds incl. the LNK2019 x29 full-API link; the hbd psy resolves the RE4 park and stays unwired; coverage-only |
| mode_decision.c (the remainder) | A4M: `md_slices2` - the mode_decision remainder (inter-intra/FI gates, wedge pick, compound determine, MVP choice, bipred/DC gates, wm refinement, pred-block setup, ME luts, palette/ref-type gates, tuned lambda) | exact (hand) | 1,087 nb; coverage-only |
| product_coding_loop.c + md_process.c (the remainder) | A4C: `md_core` - the product_coding_loop fast-loop/stage/search/recon-chain remainder and the md_process tail | exact (hand) | 2,125 nb (judge re-measured; the writer's 2,999 was its own line count); 11 slice commits; coverage-only |
| product_coding_loop.c (the stage/pruning/move/recon remainder) + rd_cost.c partition cost | A4D: the product_coding_loop stage/pruning/move/recon remainder and the rd_cost partition cost, in src/l16_rdo | exact (hand) | 1,423 nb charged to A4 (+37 to A3); coverage-only |
| candidate injection + md_config derivations | A4E: the candidate-injection family + md_config derivations in src/l16_rdo | exact (hand) | 1,450 nb charged to A4 (+74 to A3); coverage-only |
| full_loop.c (the remainder) | A4F: the full_loop.c remainder in src/l16_rdo | exact (hand) | 765 nb; the pass2 remainder was reverted to A9E to avoid a double-count; coverage-only |
| md_rate_estimation.c:24-27, :270-363, :76-364 + md_config_process.c:297-331 (P2-6 `87ab7cf`, 2026-12-17) | P2-6 inter rate fill: `rate_est.{h,cpp}` gains the inter dimensions, the 20 inter fac-bit families on `MdRateEstimationContext` and the 20 inter CDF families on `FcSyntaxCdfs`; `estimateSyntaxRate` takes `bool is_i_slice` and the `!is_i_slice` block (:270-363) is ported verbatim (comp_inter/single_ref/comp_ref_type/uni_comp_ref/comp_ref/comp_bwdref/inter_compound_mode/compound_type/wedge_idx/interintra/interintra_mode/wedge_interintra/motion_mode/obmc/compound_index/comp_group_idx/newmv/zeromv/refmv/drl; wedge_idx gated by `getInterinterWedgeBits`); `initFrameRateTables` (`md_config_process.c:297-331`, derivation tail :318-330) lands in `md_inject.{h,cpp}` over `FrameRateTableIn` + `NmvRateCtx`; `estimateMvRate` / `estimateCoefficientsRate` reused | exact (hand) | G2 `expected_rdo.txt` 371,537 -> 579,777 B / 5,111 -> 5,311 lines (+200 sr_inter rows; first 371,537 bytes byte-identical); l16_rdo 338/338 cases / 6,922,191 assertions; golden sr_inter 4 cases / 200 assertions + exempt-cell pin + initFrameRateTables 27 assertions; 3 mutations killed. Named deviations: frame-context selection arm (:303-314) stays with the l6/l7 frame-context owner (FRAME_CONTEXT split across l7 `EcFrameContext` + `InterFc`; default probs are l7 twins), the landed function is the derivation tail over caller-selected cdf carries (33 nb); `NmvRateCtx` split (nmv/dv family lives in `md_inject.h`, not `MdRateEstimationContext`); `onePastGuard` (1 int) before `initialized` keeps the reference's motion_mode1 row-21 / inter_intra_mode row-3 one-past landings in bounds; `motion_mode`/`motion_mode1` declared at the end of the inter block; `estimateIntraInterRate` kept as its own entry for intra-frame callers; 4 exempt layout-UB cells pinned divergent (`sr_inter_swi[0]`, `sr_inter_mm[0]`, `sr_inter_fi[0]`, `sr_inter_ib[0]`); P2-7 (inter fast costs) did NOT land |
| entropy_coding.c:52-99, :1522-1573, :1701-2100 + supporting predicates (inter_prediction.h:250-287, :378-392; inter_prediction.c:37-39, :2026-2028, :2576-2592; block_structures.h:106-126; definitions.h:1603-1612; filter.h:60-62) (P2-7a `44f9823`, 2026-12-17) | P2-7a inter-reference pred-context family: `inter_ctx.{h,cpp}` (222+492 lines) - the entropy_coding.c context getters (`getCompIndexContextEnc`, `getCompGroupIdxContextEnc`, `getRefFilterType`, `getPredContextSwitchableInterp`, `getCompReferenceTypeContext`, `getPredContextUniCompRefP`/`P1`/`P2`, `getReferenceModeContext`, `collectNeighborsRefCounts`, the comp-ref/bwdref/single-ref P1..P6 family) + the predicates (`isBackwardRefFrame`, `hasSecondRef`, `hasUniCompRefs`, `isInterBlock`, `av1ExtractInterpFilter`, `isMaskedCompoundType`, `isInterinterCompoundUsed`, `isAnyMaskedCompoundUsed`, `isInterintraWedgeUsed`, `modeContextAnalyzer`, `haveNearmvInInterMode`, `getRelativeDistEnc`) over `InterBlockMi`/`InterCtxXd`/`InterSeqHeader` carriers | exact (hand) | G2 `expected_rdo.txt` 579,777 -> 605,734 B / 5,311 -> 5,684 lines (+373 rows: `ic_ctx` 361 x 29 values + `ic_cidx` 12 x 12 values; first 579,777 bytes byte-identical); l16_rdo 347/347 cases / 6,935,948 assertions (9 new cases = 1 golden `ic_ctx` case replaying BOTH row families + 8 `test_inter_ctx` cases); l7 twins (`entropy::getCompIndexContextEnc` etc.) cannot link into l16 so duplicated over l16 carriers (l7-l13 precedent); the l17 predicate twins (`isMaskedCompoundType`, `getRelativeDistEnc`, `isInterintraWedgeUsed`, `modeContextAnalyzer`) are duplicated likewise; `InterCtxXd.refMvCount` field added, populated only by the P2-7b cost path; `haveNearmvInInterMode` declared/defined here, oracle-tested by P2-7b |
| rd_cost.c:47-81, :643-1202 + product_coding_loop.c:7947-7978 + entropy_coding.c:1575-1596, :1159-1195 + inter_prediction.c:2576-2592 + rd_cost.h:71-89 (P2-7b `5b0cf6a`, 2026-12-17) | P2-7b inter fast-cost family: `inter_cost.{h,cpp}` (147+583 lines) - `estimateRefFrameTypeBits`, `getCompoundModeRate`, `getSwitchableRate`, `av1InterFastCostLight`, `svtAomInterFastCost`, `estimateRefFramesNumBits`, the mv cost pair (`mvBitCostLight` + the internal `mvBitCostMv` over the landed `rate_est` `mvBitCost`; `mv_cost` / `svt_av1_mv_bit_cost` arithmetic verbatim in the G2 extract) and the pcs-wall predicates `isNontransGlobalMotion`, `isInterpNeededMd`, `motionModeAllowed` over `InterCostCtx`/`InterCostPcs`/`InterCostCand`/`InterCostCandBuf` carriers; P2-7b exercises the P2-7a `haveNearmvInInterMode` predicate (25-mode oracle; no `inter_ctx` source change in `5b0cf6a`); landed twins reused (`isInterintraAllowed`, `haveNewmvInInterMode`, `av1RefFrameType`, `av1SetRefFrame`, `av1DrlCtx`, `mvBitCost`, `isCompRefAllowed`, `estimateSyntaxRate`/`estimateMvRate`, `ebSizeGroupLookup`) | exact (hand) | G2 `expected_rdo.txt` 605,734 -> 648,468 B / 5,684 -> 6,455 lines (+771 rows: `icf_cost` 99 = 33 profiles x approx 0/1/2 with full + light arms + refbits, `icf_reftype` 112 = 28 ref types x 4 neighbor pairs, `icf_swrate` 240, `icf_comprate` 320; first 605,734 bytes byte-identical); l16_rdo 354/354 cases / 7,066,098 assertions (4 golden cases + 3 independent transcription-oracle cases); 13/13 mutations killed on `inter_cost.cpp`; named deviations: skip-mode strict-< tie equivalence (chooser strict-< argmin + `MAX_MODE_COST` sentinel are P2-10), fixed lambda/dist inputs (real RC is P3), P2-6 layout-UB cells pinned on both sides (777 / 888 / 900000), extreme-MV clamp landing is reference layout UB (zero-init both sides) |
| mode_decision.c:343-511, :1911-2049, :2107-2218, :2221-2325 + :892-1004 (walls :916/:952/:956/:991) (P2-8b `35a6133`, 2026-12-17) | P2-8b inter refinement drivers: new `inter_search.{h,cpp}` (261+582 lines) - `interIntraSearch` (4-mode loop over the landed `combineInterintra` + l17 `modelRdForSbWithCurvfit`/`rdCost` for `use_rd_model=1` or `sse8` for 0, `inter_intra_mode_fac_bits[bsize_group]`, strict-< argmin, wedge gate, writes `interintraMode`/`useWedgeInterintra`/`interintraWedgeIndex` and zeroes `interpFilters`/`isInterintraUsed` before the prediction callback), `wmMotionRefinement` (9/5-point walk, iter-0 (0,0), `prev_mv` + `mv_record` dedup, `!local_warp_valid` continue, variance + light/full `mvErrCost` with `error_per_bit = fullLambda >> 6`, `chooseBestAv1MvPred`, corrupted-MV gate), `singleMotionSearch` (R2 OBMC_CAUSAL arm only; `refine_level` switch 0/1/3 full+frac vs 2/4 frac; mv_limits from `xd` edges + `mi_size_wide/high`; save/restore around `setMvSearchRange`; `obmcFullPixelSearch` + `findBestObmcSubPixelTreeUp` forcedStop 0 / itersPerStep 2 / USE_8_TAPS 2; rate_mv `mvBitCost` weight 108 / light), `obmcMotionRefinement` (strict `>` size gate, `calcTargetWeightedPred` when `obmc_weighted_pred_ready` clear, `setup_pred_block` luma origin, `singleMotionSearch`, chooseBest, corrupted gate), `wmParamsBridge` (l5 `warpedMotionParameters` + l17 select/find adapters) and `makeInjNsDrivers`; `md_inject.{h,cpp}`: `InjNsDrivers` + `InjNsWalls.drivers`, `injNonSimpleModes` invokes the four callbacks at :916/:952/:956/:991 (null falls back to the legacy scalar flags); `md_slices2.h` `InterInjectedCandidate` += `interpFilters`, `interintraWedgeIndex`; `av1_rdo` PUBLIC links `av1_core av1_transforms av1_motion av1_inter` | exact (hand) | no new G2 rows (consumes the P2-8a `mrc_curv` rows through `interIntraSearch`; `expected_rdo.txt` unchanged 650,057 B / 6,473 lines); l16_rdo 361/361 cases / 7,066,251 assertions (+7 cases / +153 assertions: `interIntraSearch` 3/65, wm + bridge 2/37, obmc+single 1/26, InjNs 1/25); 8/8 mutations killed (II wedge-mode-1 arm, rmode fold, wm dedup, `!local_warp_valid` continue, obmc gate `>` -> `>=`, refine_level 2/4 arm, :956 wmParams unbound, :916 II unbound); RED: compile C2039 `xd` + C2664 `mvErrCost`, then II/obmc SIGSEGV (fixture prerequisites `initIiMasks`/`initWedgeMasks`, padded ref 128x128 + 32 px margin) and wm/INJ fixture-expectation mismatches (all test-side); named deviations: 8-bit cells only (hbd arms P4; 10-bit OBMC neighbor unpack is injectable `unpack2d`; hbd psy not ported), prediction inside II/wm/obmc is an injectable callback (full `InterPredictionCarrier` wiring is P2-13), ref-pic/scaled-ref/`setup_pred_block` resolution caller-side (unscaled P2 cell), `sadPerBit` scalar, wm/obmc rates `fullLambdaMd8` only, `interIntraSearch` requires `inter::initIiMasks()` + `inter::initWedgeMasks()`, `InjNsWalls` keeps legacy scalar fields for pre-P2-8 fixtures |

| md_slices2.h compound carrier fields (P2-12b `6257c43`, 2026-12-17) | `InterInjectedCandidate` += `wedgeIndex`/`wedgeSign` (+ the compound fields carried on l6 `MdCand` / `BlockModeInfo`); no l16 function change | exact (hand) | 4 inserted lines; l16_rdo stays 361/361 cases / 7,066,251 assertions; P2-12a's `refs`/`cmp` rows consume the landed `estimateRefFrameTypeBits`/`estimateRefFramesNumBits`/`getCompoundModeRate`/`svtAomInterFastCost` (no new `extract_rdo` block, `expected_rdo.txt` 658,222 B / 6,518 lines) |

| `inter_search.cpp:407-413` OBMC subpel-tree tap count (P2-13a `3c74270`, 2026-12-17) | `src/l16_rdo/inter_search.cpp:411`: `singleMotionSearch`'s OBMC arm passes `3` (`USE_8_TAPS`, `definitions.h:838`) for `use_accurate_subpel_search` (was 2 = `USE_4_TAPS`; the comment already said USE_8_TAPS); the l6 `upsampledPredAdapter` supplies the l5 `UpsampledPredFn`; no other l16 change | exact (hand) | defect 1 of P2-13a: with 2 the upsample path called a null `upsampledPredFn` (SIGSEGV) and then the wrong filter path; fixed during artifact-D wiring; no l16 test change; l16_rdo 363/363 / 7,066,398 assertions (live re-run at this docs pass); `expected_rdo` 660,376 -> 661,202 B / 6,561 -> 6,565 lines (the 4 `dtrace3` rows are compiled-SVT costs, replayed by l6); ctest 20/20 @ 373.26 s; GATE unchanged 442 / 920,805 B |

| definitions.h:975/:407/:1353 + inv_transforms.h:364-384 (W25 TX-domain defect fix, P3-1 `6bbd2f3`, 2026-12-17) | `src/l16_rdo/rate_est.h`: `L16_TX_SIZES 5` (new), `MAX_TX_CATS` 3 -> 4, `TXFM_PARTITION_CONTEXTS` 15 -> 21, `MAX_VARTX_DEPTH 2` (new); `src/l16_rdo/rate_est.cpp`: `txfmPartitionContext` category `(19 - 1 - max_tx_size) * 2` -> `(L16_TX_SIZES - 1 - max_tx_size) * 2`; `txsizeToBsize[19]` identity `{0..18}` -> reference map `{0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}`; `src/l6_pipeline/inter_rate_bridge.cpp`: new `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` rows filled uniform (placeholder; real defaults + `allowUpdateCdf` are P3-7) | exact (hand) + reference constants | two latent W25 defects (P2 never called the helpers, so both were invisible to the fast-cost surface): (1) TX_SIZES was miscounted as 4 (`definitions.h:975` has TX_4X4..TX_64X64, TX_4X8=5 -> TX_SIZES 5; MAX_TX_CATS 4 at :407; TXFM_PARTITION_CONTEXTS (5-1)*6-3 = 21 at :1353); (2) `txsize_to_bsize` (`inv_transforms.h:364-384`) maps TxShape to BlockSize enum values, NOT the identity: identity made `txfmPartitionUpdate` write wrong `mi_size_wide/high` at every 8x8/16x16/non-square shape (caught by the `fc_txsz` context outputs). G2 world untouched (`rdo_shims.h` keeps the reduced 4/3/15 domain; `test_rdo_golden.cpp` keeps its legacy 3/15 fill and 27/30-value checkSpan; `test_rate_est.cpp` two `FcSyntaxCdfs fc;` -> `fc{}` value-init); new entries pinned by `expected_p3rd.txt`; RED/GREEN/mutations in the P3-1 row below and the P3 narrative |

| rd_cost.c:1330-1343, :1349-1470, :1591-1649, :1686-1720, :1722-1745, :1749-1778, :1782-1816 (P3-1 `6bbd2f3`, 2026-12-17) | `src/l16_rdo/rd_cost.{h,cpp}` (183 + 374 lines): `getTxSizeContext` (`rd_cost.cpp:83`), `costTxSizeVartx` (:108), `costSelectedTxSize` (:160), `txSizeBits` (:183), `getTxSizeBits` (:222), `fullCostPd0` (:254), `fullCost` (:264) over `FullCostCtx`/`FullCostCand`/`TxSizeBitsInput`/`FullCostOut`; `tests/test_p3_1_full_cost.cpp` (443 lines, 7 cases); `av1_rdo` CMakeLists adds `rd_cost.cpp` + the test; new independent oracle `tools/golden_gen/golden_p3rd` (`extract_p3rd.ps1` -> `svt_p3rd_gen.c` 739 lines / 31,435 B LF-only, `p3rd_shims.h` 327 lines, `main_p3rd.c` 590 lines) with `expected_p3rd.txt` 59 rows / 9,981 B sha256 `341C8623...258D9DE8`; `tools/golden_gen/CMakeLists.txt` adds the `golden_p3rd` target (`/GS-`, MSVC) | exact (hand) + compiled-SVT oracle | 278 nb across the 7 functions (31+47+21+29+31+12+107); `fc_txsz` 20, `fc_txsz_wrap` 12, `fc_full` 21 (81 columns; block_has_coeff, skip win/lose/TIE, skip_mode_allowed win/lose/TIE, tx_mode SELECT/LARGEST, shut_fast_rate, blk_skip_decision, tune_ssim off/on, skip-adoption txDepth 1 -> 0), `fc_full_pd0` 6; test enumerates the full `txfmPartitionContext` range (18 non-4x4 tx shapes x 21 non-4x4 bsizes x above/left {0,1}) and pins cat-3/8x8-ctx-20/inter-neighbour override; RED `test_p3_1_full_cost.cpp(22,10): error C1083: 'rd_cost.h'`; GREEN P3-1 7/7 / 8,338 (8,339 at `8ffa80f`), l16_rdo 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11 mutations killed; G2 world untouched; lossless gates fold false (`CONFIG_ENABLE_LOSSLESS 0`); internal carrier structs until P3-10; `svt_p3rd_gen.c` LF-only |

| definitions.h:975 + cabac_context_model.h:261-291 (P3-2b token-domain defect fix, `e65830b`, 2026-12-17) | `src/l16_rdo/rate_est.h`: `L16_TX_SIZES 5` (new; `:144`), `FcTokenCdfs` token families and `MdRateEstimationContext::coeffFacBits` dimensioned with `L16_TX_SIZES` (`:181-194`; `TX_SIZES` stays 4 as the G2 replay tag at `:143`; reference domain constants at `:223-234`); `src/l16_rdo/rate_est.cpp`: `estimateCoefficientsRate` loops `L16_TX_SIZES` (`:913`); `src/l6_pipeline/pipeline.cpp` token copy (`:375-391` at `1caa85a`) now carries the 5th table because the `sizeof(token.txbSkipCdf)` copy grew with the struct (the old 4-table copy truncated it; no `pipeline.cpp` edit in `e65830b`); `test_rate_est.cpp` `kTxSizes` 4 -> 5 (`:333`) + `fillFcTokenCdfs` loop; `test_md_inject.cpp` `fillAllTokenCdfs` loop -> `L16_TX_SIZES`; new `test_p3_2b_txb.cpp` pins `L16_TX_SIZES == 5`, `txs_ctx 4` for the 64-participating shapes and `coeffFacBits[4]` vs `[3]` | exact (hand) + reference constants | latent defect 1 found by the oracle: `FcTokenCdfs` / `coeffFacBits` were sized with the G2 legacy `TX_SIZES = 4`, but the reference domain is `TX_SIZES = 5` and `TX_64X64` / `TX_32X64` / `TX_64X32` have `txs_ctx` 4; the pipeline token copy had silently truncated the 5th table. `TX_SIZES` stays 4 as the G2 tag so `expected_rdo` stays byte-identical (`rdo_shims.h` unchanged); `expected_p3rd` 71 -> 255 rows / 21,819 B sha256 `86668997...1AF5D4844`; RED/GREEN/mutations in the P3-2b narrative |

| md_rate_estimation.c:553-558 `AOMMIN(tx_size, TX_32X32)` clamp (P3-2b defect fix, `e65830b`, 2026-12-17) | `src/l16_rdo/rate_est.cpp:950-954`: `getSyntaxRateFromCdf(br_rate, &fc->coeffBrCdf[(tx_size < TX_32X32) ? tx_size : TX_32X32][plane][ctx][0], nullptr)` (was `fc->coeffBrCdf[tx_size]`; the reference expression is at `md_rate_estimation.c:558`, inside the `LEVEL_CONTEXTS` loop at :553-554); `src/l16_rdo/tests/test_rate_est.cpp`: the reference-trained oracle clamps the same way (`:428-432`: `brRate[4 + 1]` (was `[4]`, one-past write) and `coeffBrCdf[tx_size < TX_32X32 ? tx_size : TX_32X32]`, `:373` fill), loop 5 tables (`:404`), `:474` compare loop | exact (hand) + compiled-SVT oracle | latent defect 2: the unclamped read surfaced only with the 5th table; byte-diffing the full reference vs port coeff/eob tables showed only `lps_cost` for `txs_ctx` 4 differed (1,077 ints), byte 31800 -> `lps_cost[4][0]`; test oracle fixed the same way and its loop extended to 5 (l16 370/370 / 7,076,629, +1,943); mutation M15 (br-cdf clamp removed) 3/6, 4536 == 4730 |

| no l16 source change; tests only (P3-6 `27fa48a` and P3-7a `964107d`, 2026-12-17/18) | `src/l16_rdo/tests/test_p3_1_full_cost.cpp`: row-count case updated 16 -> 19 tags + tag counts 22/19/27 at `27fa48a` (+9/-5) and 19 -> 20 tags + `tx_cdf` 4 at `964107d` (+8/-6); no l16 source edit in either commit. P3-6's TX search (`md_core.cpp`) consumes the landed l16 cost helpers (`fullCost`, `txSizeBits`, `getTxSizeBits`); P3-7a's real tx CDF tables are l7 `InterFc` + the l6 bridge, and the fac-bits derivation reuses the existing `l16_rdo::initFrameRateTables` (`src/l16_rdo/md_inject.cpp:1795`) over the copied `FcSyntaxCdfs` | exact (hand) | l16_rdo 370/370 / 7,076,640 at `964107d` (commit-message count; 7,076,636 at `5d2778d` + 4 = 3 P3-6 tag checks + 1 P3-7 tag check); G2 world untouched (`rdo_shims.h` reduced TX domain; `expected_rdo` 665,380 B / 6,586 lines) |

## l17_inter (src/l17_inter) - MC1 + A3W + P2-8a + P2-9a/P2-9b

The inter-prediction compound/dist-weighted/scaled surface, the
sub-pel-reference convolve family, and the warped-motion + RANSAC
surface; host-only, coverage-only (nothing is wired into the emission).
Span records in `tests/spans.txt`; the family-level record:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| inter_prediction.c :26-:330 (T1a/T1b/T2) | MC1 slice 1: `packBlock`, `divMult`, `isMaskedCompoundType`, the diffwtd mask family (`diffwtdMask`/`diffwtdMaskHighbd` + the two builds), `scaledX`/`scaledY`, `unscaledValue`, `getFixedPointScaleFactor`, `fixedPointScaleToCoarsePointScale`, `setupScaleFactorsForFrame`, `hasScale`, `revertScaleExtraBits`, `getRelativeDistEnc` + the dist-wtd weight assign | exact (hand) | 168 nb; 23 TEST_CASEs / 374 assertions; parks named: pack2d_src (the PO1 dispatch, threaded as Pack2dFn), the wedge mask synthesis + `getContiguousSoftMask`; the subtract pair and the sub-pel tables are carried by l6 picops / l12 CV1; deviations named (order-hint threaded as two parameters, file-local clamps) |
| inter_prediction.c :332-:527 + :1200-:1453 (T3) | MC1 slice 2: `convolve2dSr`, `convolveYSr`, `convolveXSr`, `convolve2dCopySr`, `convolve2dScale`, `convolve2dForIntrabc`, `interPredictor` | exact (hand) | 240 nb; the aom convolve fn-table dispatches as direct calls; the jnt compound slots park per the reference's CONFIG_ENABLE_INTER_COMPOUND strip note; the highbd convolve family + svt_highbd_inter_predictor park named; the intrabc 0/0 route documented unreachable |
| inter_prediction.c :375-:422 + :600-:627 + :1883-:1981 (T4) | MC1 slice 2: `wedgeComputeDeltaSquares`, `wedgeSignFromResiduals`, `sse`, `highbdSse`, `modelRdNorm`, `modelRdFromVarLapndz`, `modelRdFromSse` + the mechanically extracted rate/dist/xsq_iq tables (gen_t4.ps1) | exact (hand) | 116 nb; 13 TEST_CASEs (36 total / 747 assertions across MC1); the model_rd_norm top-xq read runs one past the 104-entry tables (reference quirk pinned by comment); deviations named (sseHighbd aliases the uint16 planes through the uint8 params, SQR keeps the int32 product widened at the int64 accumulator) |
| warped_motion.c + ransac.c | A3W: the warped-motion + RANSAC surface in src/l17_inter/warped_motion.{h,cpp} + ransac.{h,cpp} - the div lut, the projection/affine/shear family, the warp, the shear params, `selectSamples`; ransac.c scoring/fitting/`ransacInternal` | exact (hand) | 1,019 nb; 48 TEST_CASEs; 10 mutations killed; the hbd warp twins and the dead limited-precision branch parked named |
| inter_prediction.c + enc_inter_prediction.c (the remainder) | A3E: the inter-prediction remainder in src/l17_inter/inter_prediction.{h,cpp} - the highbd/jnt convolve families + intrabc, the pd0/light-pd1/highbd inter predictors, the wedge mask/soft mask, `scaleChromaBsize`, `clampMvToUmvBorderSb`, the curvfit RD model, the pick-wedge family and the OBMC walkers | exact (hand) | 1,380 nb; coverage-only |
| enc_inter_prediction.c + the global-motion cost/warp helpers | A3G: the enc_inter_prediction driver surface in src/l17_inter/inter_prediction.{h,cpp} - the masked-compound/OBMC/pd0/light-pd1/inter-intra/dispatcher drivers + the global-motion cost/warp helpers | exact (hand) | 2,790 nb charged to A3 (+314 blend_a64_mask.c to A12); 7 commits; coverage-only |
| inter_prediction.c:37-39, :276-285, :2026-2028, :2576-2592 + inter_prediction.h:250-287, :390-392 (P2-7a/P2-7b `44f9823`/`5b0cf6a`, 2026-12-17) | P2-7 predicate twins: the l16_rdo context/fast-cost port duplicates `isMaskedCompoundType`, `getRelativeDistEnc`, `isInterintraWedgeUsed`, `modeContextAnalyzer` (l17 has them at inter_prediction.cpp:49/:66/:415/:1251 over the int32 rf carrier) and adds `haveNearmvInInterMode`; no l17_inter source changed | exact (hand) | l16 cannot link l17, so the predicate arithmetic is duplicated over l16 `InterBlockMi`/`InterCtxXd` carriers (l7-l13 precedent); oracle is the G2 `ic_ctx`/`icf_*` rows (l16 tests), not l17 tests; l17 tests unchanged |
| enc_inter_prediction.c:1755-1819 + mode_decision.c:314-341 + enc_inter_prediction.c:629-679 + inter_prediction.h RDCOST (P2-8a `05d4f99`, 2026-12-17) | P2-8a refinement helpers: `calcTargetWeightedPred` in `enc_prediction.{h,cpp}` (over the landed `foreachOverlappableNbAbove`/`Left` walkers + `calcTargetWeightedPredAbove`/`Left` visitors; `TargetWeightedPredCtx` + `ObmcXd` carriers), `pickInterintraWedge` (fixed sign 0 -> landed `pickWedgeFixedSign`; `subtractBlockLocal`/`highbdSubtractBlockLocal` l17 twins; wedge index cost row threaded), `modelRdForSbWithCurvfit` (per-plane `getPlaneBlockSize`, `sse8`/`sseHighbd`, `ROUND_POWER_OF_TWO(sse, 0)`, landed `modelRdWithCurvfit`; `CurvfitSbCtx`; `hbdMd` selects the 10-bit lambda/SSE arm); `rdCost` moved from the `inter_prediction.cpp` file-local inline to `inter_prediction.h` (no behavior change) | exact (hand) | G2 `mrc_curv` 18 rows replayed by `src/l17_inter/tests/test_p2_8_helpers.cpp` (18 rows / 38 assertions), plus transcription/mutation fixtures for `calcTargetWeightedPred` (4 grid fixtures / 6 assertions) and `pickInterintraWedge` (7 fixtures / 7 assertions); l17_inter 180/180 cases / 164,619 assertions (was 177; counts re-verified live at HEAD); mutations: lambda `*2` killed (`mrc_curv` case 5 rate 0 want 24,706), lambda `+1` survived (RD tie-insensitivity, recorded), `calcTargetWeightedPred` srcScale 64*63 killed, `pickInterintraWedge` sign 0 -> 1 killed (7/7, idx 13 want 6), `pickWedgeFixedSign` strict-< -> <= killed (tie fixtures); named deviations: quantizer (`dequants->y_dequant_qtx[base_q_idx][1]`) caller-side, 8-bit golden cells only (`CONFIG_ENABLE_HIGH_BIT_DEPTH` folded 0 in `rdo_shims.h`; hbd rows P4); the validators `is_valid_mv_diff`/`check_mv_validity`/`mv_check_bounds` were already landed (rate_est.cpp:2670, md_slices.cpp:453, md_slices2.cpp:13) and not re-ported |
| enc_inter_prediction.c:1883-2045 + ac_bias.c:22-99, :147-162, :197-211 + common_dsp_rtcd.c:48-55 + C_DEFAULT/picture_operators_c.c:53-71, :73-115, :119-174 + Codec/pic_operators.c:100-123 + rd_cost.c:849-866 + rd_cost.h:71-83 + entropy_coding.c:1575-1596 (P2-9a `826738b`, 2026-12-17) | P2-9a `model_rd_for_sb` + psy/full-dist chain + switchable rate/interp-needed: `enc_prediction.{h,cpp}` adds `modelRdForSb` (`ModelRdSbCtx`: effective_ac_bias from ac_bias + I_SLICE + temporal_layer_index; per-plane spatial full dist at `blk_org >> ss` on the input plane stride; psy addition when effective_ac_bias - luma uses effective, chroma the raw ac_bias; `y_dequant_qtx[base_q_idx][1]` via caller-side `yDequantQtx`/`baseQIdx`; `modelRdFromSse(bsize/bsize_uv, quantizer, bd, ROUND_POWER_OF_TWO(sse, 2*(bd-8)))`), `getEffectiveAcBias` (l16 `rate_est.cpp` twin duplicated; l17 cannot link l16), `getSvtPsyFullDist` + 8-bit `psyDistortion`, `satd`, `hadamard4x4`/`hadamard8x8`, `spatialFullDistortionKernel`, `fullDistortionKernel16Bits`, `isNontransGlobalMotion` (uses reference 23 for GLOBAL_GLOBALMV) + `isInterpNeededMd` over `BlockMiCarrier`, and `getSwitchableRate` over `BlockMiCarrier`/`InterPdCtxCarrier` with the `ObmcXd` neighbor grid; carrier additions: `inter_prediction.h` `ObmcNbMi.refFrame1` (compound ref-filter context), `enc_prediction.h` `InterPdCtxCarrier.interpolationFilter`/`switchableInterpFacBits`/`bsizeUv` | exact (hand) | G2 `expected_rdo.txt` 650,057 -> 651,517 B / 6,473 -> 6,491 lines (+18 `mrd_sb` rows, 28 tokens each: 26 echoed ints + int64 distSum; luma-only/luma+chroma/chroma-only, all squares + 8x16/16x8 NSQ, psy off/on ac_bias 0/1.0/1.5/2.0 across I_SLICE/B_SLICE, temporal layers 0..3, base_q_idx 0/1, quantizers 1..512, one pred==src row, strides 96/80/72; 650,057-byte prefix byte-identical; sha256 48AA4FBD... -> CF0DA41A...); l17_inter 186/186 cases / 164,728 assertions (was 180/180 / 164,619; +6 cases / +109 assertions: `mrd_sb` 1 case / 74 asserts, psy chain 3, `getSwitchableRate` 1, `isInterpNeededMd` 1; live split re-verified at `7f1d768`: 74 + 35); RED: compile C2039 `ModelRdSbCtx` at `test_p2_9_model_rd.cpp(134)` + C2039 `interpolationFilter` / `getSwitchableRate`; behavioral `REQUIRE(rows == 18)` got 0; first row run after the golden landed matched compiled SVT C exactly; named deviations: 8-bit cells only (hbd rows P4; `getSvtPsyFullDist` hbd branch returns 0 under pinned CONFIG=0), dequant table pointer + baseQIdx caller-side, `fullDistortionKernel16Bits` ported + unit-tested without a golden row |
| enc_inter_prediction.c:2064-2205 + :3816-3880 (P2-9b `7f1d768`, 2026-12-17) | P2-9b IFS + dispatcher: `enc_prediction.{h,cpp}` adds `interpolationFilterSearch` (nine (y,x) filter sets; dual-filter off skips mismatched pairs; isFp = every used MV %8==0 + `isNotScaled`; `getSwitchableRate`; `interPrediction` with use_precomputed_obmc=true / use_precomputed_ii=!need_hbd_comp_mds3 / LUMA mask / hbd ? 10 : 8; `modelRdForSb` on ready `cand.pred` or `scratchPredictionPtr` when valid_luma_pred && same filter && md_stage>0 && 8-bit; RDCOST; ifs_smooth_bias when vqIfs && isNoiseLevel; strict-< best; invalidates valid_luma_pred when !isFp && filter changed; skip_mode_allowed=false on a nonzero chosen filter; fast_luma_rate += switchableRate) and `interPuPredictionAv1` (`getRefPicBuffer` ref0/ref1; use_intrabc -> `getReconPic` + ref1 null; IFS gate mdsDoIfs && frame filter SWITCHABLE && !intrabc && isInterpNeededMd; chroma-skip rule at md_stage>=1 && valid_luma_pred, DIFFWTD keeps luma, need_hbd_comp_mds3 disables the skip; `interPrediction` with ref origins blk_org_x/y and pred origins (0,0)); carriers: `InterpCand` (blockMi, validLumaPred, skipModeAllowed, fastLumaRate, pred, wmParams0/1) and the `InterPredictionCarrier` IFS/dispatcher read surface; `InterPdCtxCarrier.shape` | exact (hand) | no G2 rows / no generator edits (`expected_rdo.txt` unchanged 651,517 B / 6,491 lines); IFS selection loop pinned by a test-side transcription oracle over the golden-tested primitives; `tests/test_p2_9_dispatcher.cpp` (967 lines) 11 cases / 911 assertions (live re-verified): IFS fullpel (rate-only), fractional (prediction arm; a nonzero chosen filter disables skip_mode), is_not_scaled=0, mds>0 ready-pred reuse, ifs_smooth_bias, strict-< tie, compound is_fp; dispatcher IFS gate (7 cases), component mask (8 cases), use_intrabc, six-stage routing (PD0/LPD1 predict directly; MDS0..MDS3 route through IFS and keep the fullpel block); l17_inter 197/197 cases / 165,639 assertions (was 186/186 / 164,728; +11 cases / +911 assertions; live re-verified); RED: compile C2039 `InterpCand` / `acBias` etc.; first fractional/tie fixture run CHECK(1 == 0) fixed test-side (a zero vertical subpel makes the y filter prediction-free, so the rate-cheapest pair with the regular x filter is (y=1,x=0) = makeInterpFilters(EIGHTTAP_SMOOTH, EIGHTTAP_REGULAR), not (0,0); the mds>0 fixture seeds cand.pred with the original filter's prediction); NAMED parked path: `svt_aom_upsampled_pred` has 0 hits in `src/l17_inter`; the bridge is `SubpelVarParams::upsampledPredFn` in l5 `subpel_tree.h`; `av1_inter` links only `av1_core` + `av1_convolve` (not `av1_motion`), routes use `convolve2d`/`convolve2dScale` |
| none (no l17_inter source change) (P2-11a `efc5168`, P2-11b `36d760e`, 2026-12-17) | P2-11 consumed the landed l17 `interPuPredictionAv1` dispatcher/IFS/model_rd helpers through the l6 bridge; no l17 source changed | none | l17_inter stays 198/198 cases / 165,666 assertions; no new G2 rows pin l17 directly for P2-11 (the `dtrace2` rows are the l6 driver + l16 fast-cost oracle); the 2x2 searched cell reuses the P2-10 prediction path per leaf |

| enc_inter_prediction.c:540-584 `pick_interinter_seg` (P2-12b `6257c43`, 2026-12-17) | `pickInterinterSeg` 64x64 DIFFWTD fix: `tempMask[2*32*32]` -> `tempMask[2*64*64]` (`inter_prediction.cpp:1098` at `6257c43`; reference `temp_mask[2 * MAX_SB_SQUARE]`); no other l17 source change | exact (hand) | `is_interinter_compound_used` admits DIFFWTD at 64x64 (only WEDGE stops at 32x32), so the 4,096 B 64x64 mask overflowed the 2,048 B stack buffer; RED l19 artifact-C calibration exit -1073740791 / 0xC0000409 (trace reached `inject candTotal=7` then crashed in `prepareMaskedCompound`); with the fix DIFFWTD candidates 3/5 pick mask type 0; l17_inter stays 198/198 cases / 165,666 assertions (no l17 test-count change); no G2 row pins l17 directly for P2-12 (the DIFFWTD mask pick is port-produced, pending the P2-12c `pick_interinter_mask` row) |

| enc_inter_prediction.c:540-584 `pick_interinter_seg`, inter_prediction.c:71-169 mask builders, :2468-2477 `wedge_sse_from_residuals_c`, definitions.h:716-718 `negative_to_zero` (P2-12c2 `c19fbc4`, 2026-12-17) | no l17 source change: `inter::pickInterinterMask` (`inter_prediction.cpp`, DIFFWTD arm -> `pickInterinterSeg`) is the tested port body; new `src/l17_inter/tests/test_p2_12c_mask_golden.cpp` (157 lines, 1 `TEST_CASE`) reconstructs the closed-form `pi_seg` fixture (identical to `main_rdo.c` `piSegFixture`) and replays all 10 rows through the dispatcher, checking the 4 echoed checksums + mask_type per row | exact (hand) + compiled-SVT oracle | RED `test_p2_12c_mask_golden.cpp:156` `REQUIRE(rows == 10)` values `0 == 10`; the new case contributes 152 assertions (15 per row x 10 + 2 `REQUIRE`s) when all pass; WEDGE arm (`pick_interinter_wedge`/`pick_wedge`) still has no compiled-SVT row (named blocker: precomputed wedge-mask family inter_prediction.c:1525-2223); l17 source count 198 -> 199 cases at `c19fbc4`; the message's l17 `198/198 / 165,666` is the stale-exe count and omits the new case (199 / 165,818 derived; see count corrections) |

| none (no l17_inter source change) (P2-13a `3c74270`, 2026-12-17) | P2-13a consumed the landed l17 OBMC prediction/precompute surface through the l6 decision and the l19 adapter (`interPrediction` OBMC arm, `precomputeObmcData`, `ObmcNbMi`/`ObmcXd` carriers); no l17 source or test change | none | l17_inter 199/199 cases / 165,818 assertions (live re-run at this docs pass; audit follow-up closed - see item 17; P2-12c2's 199 / 165,818 derived count is now measured); next: P2-13b warped |

| none (no l17_inter source change) (P2-13b `2fe6b64`, P2-14a `b19692f`, 2026-12-17) | P2-13b consumed the landed l17 warped-motion refinement/prediction surface (`getShearParams`, the warp predictor through `interPrediction` isWm, `wmParamsBridge` adapters) through the l6 decision and the l19 adapter; P2-14a consumed `svtAomRansac`, `warpError`, `gmGetParamsCost`, `getShearParams` through the new l6 `global_me`; no l17 source or test change | none | l17_inter stays 199/199 cases / 165,818 assertions (live re-run at this docs pass); no new G2 rows pin l17 directly for P2-13b/P2-14a (the `dtrace4`/`dtrace5` rows are the l6 driver + l16 fast-cost oracle) |

| global_me_cost.c:24-69 `svt_aom_gm_get_params_cost` + entropy_coding.c:2841-2994 (recenter_nonneg/recenter_finite_nonneg/count_primitive_quniform/count_primitive_subexpfin/count_primitive_refsubexpfin) + global_me_cost.c:17 `count_signed_primitive_refsubexpfin` + global_me.c:305-318 `upscale_wm_params` (P2-14b `47a36bb`, 2026-12-17) | `src/l17_inter/l17_inter_cost.cpp`: `getMsb` (`:35`), `recenterNonneg` (`:45`), `recenterFiniteNonneg` (`:56`), `countPrimitiveQuniform` (`:65`), `countPrimitiveSubexpfin` (`:73`), `countPrimitiveRefsubexpfin` (`:98`), `upscaleWmParams` (`:104`; clamp factor `1 << kGmTransPrecDiff = 1 << 10`, was 16), `countSignedPrimitiveRefsubexpfin` (`:125`), `gmGetParamsCost` (`:133`; alpha precision 15, non-translation translation terms at `GM_TRANS_PREC_BITS = 6` -> prec diff 10, TRANSLATION `GM_TRANS_ONLY_PREC_DIFF + !allowHp`, `n = GM_ALPHA_MAX + 1 = 4097`; reference `global_me_cost.c:24-69`); new `src/l17_inter/tests/test_p2_14b_gm_cost.cpp` (2 cases: `:47` ROTZOOM/AFFINE/TRANSLATION/IDENTITY bit counts, `:60` upscale clamp) | exact (hand) + reference constants | ROOT CAUSE FIX: the earlier "simplified" local `countPrimitiveRefsubexpfin` used a fake entropy formula and the wrong alpha/translation shift model with n=4096, over-costing ROTZOOM 4x (124,928 vs 31,232); global_me's skip-identity gate then rejected ROTZOOM (ratio 0.4485 < 0.65 but ratio*paramsCost < 20000 failed) and the 6-degree fixture fell back to translation. RED `test_p2_14b_gm_cost.cpp:54-57`: ROTZOOM 124928 == 31232; AFFINE 187392 == 40960; TRANSLATION 47104 == 8192 (2 cases | 1 passed | 1 failed); GREEN ROTZOOM 31,232 / AFFINE 40,960 / TRANSLATION 8,192 / IDENTITY 0; upscale clamp bounds +-4096 * 1024; l17 201/201 / 165,833 (+2 cases / +15 assertions; live P2-14b filter at this docs pass: 2/2 / 15); ctest 20/20 @ 375.10 s; GATE unchanged 442 / 920,805 B; no l8/l16/l18 source change |

## l18_picmgmt (src/l18_picmgmt) - A10P + A10Q/A10R/A10S

The picture-management campaign (A10P, then A10Q/A10R/A10S);
host-only, coverage-only (nothing is wired into an encode loop). Span anchors in the A10 row of
`tools/coverage_areas.txt`; the family-level record:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| pic_buffer_desc.c + reference_object.c + sequence_control_set.c + svt_threads.c + pcs.c | A10P: `l18_picmgmt` (namespace l18_picmgmt, ctest target l18_picmgmt) - the pic_buffer_desc layout calc/assign + ctor/update, the reference_object ring/param updates, the sequence_control_set resolution/copy, the svt_threads synchronization primitives and the pcs.c geometry/alloc-size helpers | exact (hand) | 913 nb; 37 TEST_CASEs; the allocation/ctor/dctor walls and the resource-coordination/PCS driver surfaces parked named |
| enc_dec_process.c + enc_dec_segments.c + enc_dec_tasks.c + enc_dec_results.c + cdf_average.c | A10Q: `encdec.{h,cpp}` + `cdfavg.{h,cpp}` - the enc_dec process/segments/tasks/results surface, the MD-scan family, the PD0/light-PD1 detectors, the SSIM/SSE quality arithmetic and the avg_cdf_symbol family | exact (hand) | 1,504 nb charged to A10 (+15 A3, +82 A4, +6 A13); coverage-only |
| resource_coordination_process.c + sys_resource_manager.c + pic_manager_process.c | A10R: the resource-coordination/sys-resource/pic-manager surface | exact (hand) | 1,397 nb charged to A10; the driver walls parked named |
| pcs.c + sequence_control_set.c + encode_context.c | A10S: the pcs/SCS/encode-context updates | exact (hand) | 251 nb charged to A10 (+32 A4, +7 A11, +4 A13); coverage-only |

| cdf_average.c + cabac_context_model.c:453 `default_uni_comp_ref_cdf` (P2-12c defect flag `440d4ce`; P2-12e fix `092d933`, 2026-12-17) | P2-12e: `src/l18_picmgmt/cdfavg.h:62` `UNIDIR_COMP_REFS` 9 -> 4 (`:63` comment notes 9 is `TOTAL_UNIDIR_COMP_REFS`, `definitions.h:1406`), so `uni_comp_ref_cdf` at `:166` is `[3][3][3]` (144 B -> 54 B, 72 -> 27 elements); `cdfavg.cpp`'s `AVERAGE_CDF(uni_comp_ref_cdf, ..., 2)` is the reference `enc_dec_process.c:2620` line verbatim and needs no edit; all other cdfavg.h family dimensions enumerated against the reference and match (TX_SIZES 5, INTER_COMPOUND_MODES 8, SINGLE_REFS 7, COMP_REF_TYPE_CONTEXTS 5, UNI_COMP_REF_CONTEXTS 3, FWD_REFS 4, BWD_REFS 3, TXFM_PARTITION_CONTEXTS 21); no consumer outside l18 includes cdfavg.h; `test_encdec.cpp` new dimension-pin `TEST_CASE` + `avgCdfSymbols` fixture update (8,129 -> 8,084 touched, 10,451 -> 10,406 elements; -45 = 3 x 5 x 3) | exact (hand) | Reference `definitions.h:1396-1410`: `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4`, `cabac_context_model.h:327` `[3][3][3]`; 9 is `TOTAL_UNIDIR_COMP_REFS` (`:1406`, all uni pairs, signaled or implied). At `556f43b` (pre-fix) `cdfavg.h:62` was 9 and `uni_comp_ref_cdf` at `:165` was `[3][8][3]`, so `avg_cdf_symbols` averaged 8 columns of which 5 were never CDF-filled. RED: `CHECK(UNIDIR_COMP_REFS == 4)` values `9 == 4`, `CHECK(UNIDIR_COMP_REFS == BWD_REFS + 1)` values `9 == 4`, `CHECK(sizeof(...uni_comp_ref_cdf) == 3*3*3*sizeof(AomCdfProb))` values `144 == 54` (l18 150/151 passed, 3 failed); after the header fix `CHECK(touchedCount == 8129)` values `8084 == 8129`. GREEN: l18 151/151 cases / 1,411,203 assertions; ctest 20/20 @ 376.90 s; GATE 442 / 920,805 B diff 0; `expected_rdo` 660,376 B / 6,561 lines, `expected_p2search` 60,034 B / 665 rows and 15 `.obu` unchanged. l18-only: no golden/artifact change |

## l19_encoder (src/l19_encoder) - the M1 forced-inter drivers

The M1 encoder seam (ctest target #20, added by the M1 seam commit
`0be4bd0` and its a2/a3 siblings; M1-a5 closed 2026-12-17). Host-only; the
drivers are called only from tests and are not wired into a production
encode path. The adapters (`inter_predict_adapter`, `transform_adapter`,
`quantize_adapter`) keep their a1/a2/a3 provenance; the M1-a4b/a4c
additions are the forced-inter two-frame drivers:

| SVT source | Port family | Status | Notes |
| --- | --- | --- | --- |
| M1-a4b/a4c forced-decision inter streams (design docs/m1_a4_design_2026-12-17.md, docs/m1_a4c_design_2026-12-17.md) | `forced_inter_driver.{h,cpp}`: `encodeForcedInterFrame` (a4b `1a8579e`) and `encodeForcedInter2x2Frame` (a4c5 `e4e503d`) - frame 0 = `pipeline::encodeFrameChromaQ` (c32/ecs432 or lumaB 32/ecs416 walk), frame 1 = `pipeline::encodeFrameInterQ` with the REAL a1 `l19_encoder::interPredictAdapter` and frame 0's internally reconstructed planes as the reference, TU = `bitstream::assembleTwoFrameTUv3`; artifacts `structural_inter_64.obu` 198 B and `structural_inter_64_g32.obu` 167 B | adapted | no PicBufferDesc/RefObject/l18 allocator in this scope; a4b: LAST/NEARESTMV/MV=0/skip=0, luma TX_64X64 + U/V TX_32X32; a4c: 2x2 32x32 leaves, root SPLIT + four NONEs, luma TX_32X32 + inter tx-type + U/V TX_16X16; the driver returns 0 on null dst / wrong fixture geometry / insufficient capacity; l19 tests 17/17 at a4b, 18/18 (40,536 assertions) at a4c5/a4c6; ffmpeg 8.1.2 6/6 planes content-1:1 on both artifacts; forced decisions only - no searched ME, no full RD, no C ABI/CLI/y4m/IVF |
| P2-10b searched-decision two-frame stream (P2-10a `abda317` decision driver + P2-10b `b84c009` emission) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterFrame` (`forced_inter_driver.cpp:165` at `b84c009`) - frame 0 = `pipeline::encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 1 source = CS4 shifted DOWN 4 luma / 2 chroma rows; reference planes `extendBorders8`; frame-1 decision = `pipeline::decideInterBlock64` (oracle: chosen index 1, NEWMV, MV (4,-32), predmv (0,0), drl 0, LAST; returns 0 on any mismatch, else the TU size); frame 1 = `pipeline::encodeFrameInterQ` with the searched carrier + the real a1 `interPredictAdapter`; TU = `bitstream::assembleTwoFrameTUv4`; artifact A `structural_inter_search64.obu` 201 B + `inter_search64_recon.raw` 6,144 B | adapted | the first searched-decision stream (P2/M2): the driver trace equals the G2 `dtrace` case-0 row tokens; the driver TU, a direct searched walk and the committed artifact agree byte-for-byte; frame-1 recon equals the committed raw; `tools/verify_decode4.ps1 -InterSearch 64` 6/6 planes content-1:1 (12,288 B, ffmpeg 8.1.2). Reference-border contract: `extendBorders8` edge-replicates the reference planes into their 8-px padding (the l17 predictor clamps MVs only at the UMV border; without it rows 0-3 diverged and the first 395-B artifact failed the decode gate). The ~50 KB driver/test scratch sits on heap vectors after the SIGSEGV (the decider chain is near the 1 MB stack default). Searched single 64x64 leaf only (empty AMVP stack -> NEARESTMV + NEWMV only, no DRL symbols); forced-decisions-only scope is superseded for this one leaf; no C ABI/CLI/y4m/IVF yet; l19 19/19 cases / 47,123 assertions at P2-10b (re-verified live); ctest 20/20 @ 373.15 s at `b84c009` |
| P2-11b searched 2x2 grid stream (P2-10a `abda317` decision driver + P2-11a `efc5168` grid driver + P2-11b `36d760e` emission) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterGrid2x2Frame` (`forced_inter_driver.cpp:275` at `36d760e`) - frame 0 = `pipeline::encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 1 source = CS4 shifted DOWN 4 luma / 2 chroma rows; frame 0 recon border-extended (`extendBorders8`); frame-1 decision = `pipeline::decideInterGrid2x2` (oracle: four leaves vs the G2 `dtrace2` rows - TL NEWMV mv (0,-36); TR NEARESTMV mv (0,-36); BL NEWMV mv (-18,-32) predmv (0,-36); BR NEWMV mv (-26,-32) predmv (-18,-32) drl 1; returns 0 on any mismatch, else the TU size); frame 1 = `pipeline::encodeFrameInterQ` lumaB 32 over the four ClBlks with `searchedGrid` + `searchedAllowHighPrecisionMv = 1`; TU = `bitstream::assembleTwoFrameTUv4` (v4 headers, allow-high-precision bit 1); artifact B `structural_inter_search64_g32.obu` 236 B + `inter_search64_g32_recon.raw` 6,144 B | adapted | the first searched multi-leaf grid stream: driver TU == committed artifact == direct walk; four leaf decisions == `dtrace2` chosen fields; frame-1 recon == committed raw (`tests/test_forced_inter_driver.cpp`, artifact-B three-way case); `tools/verify_decode4.ps1 -InterSearch2 64` 6/6 planes content-1:1 (12,288 B; ffmpeg 8.0.1 on PATH at `36d760e`; libaom-av1 cross-decode 12,288 B, F1 0/6,144); searched single-ref LAST 4:2:0 only, TR NEARESTMV MV neighbour-derived (no MV syntax), TX_32X32 luma inter tx-type + TX_16X16 chroma unchanged; still no C ABI/CLI/y4m/IVF and no full RD; l19 20/20 cases / 53,791 assertions at P2-11b (commit-message count; this docs pass re-ran the four decode gates live, not the full suite); ctest 20/20 @ 374.82 s at `36d760e`; artifact B re-baselined at P4-3b `03c417d` to 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7` (old 236 B / `EFB41736...` / `E5505760...` are P2-11b history; ledger in the P4-3b slice 2 section) |

| P2-12b multi-reference + compound 3-frame stream (P2-12a `a288161` + P2-12b `6257c43`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterCompoundFrame` (`forced_inter_driver.cpp:415`; `fillMultiRefPlan` :391; anchors at `6257c43`) - frame 0 = `pipeline::encodeFrameChromaQ` (CS4 c32, lumaB 64, q100; refresh slot 0); frame 1 source = CS4 shifted DOWN 4 luma / 2 chroma rows, searched single-ref LAST decision (artifact-A cell: NEWMV mv (4,-32), pred (0,0), drl 0; reference_mode SELECT, refresh 0x02 slot 1), `encodeFrameInterQ` with `searchedMultiRef` + real `interPredictAdapter`; frame 2 source = 50/50 rounded average of f0/r1 recons, `pipeline::decideInterCompoundBlock64` over {LAST=r1 slot 1, BWDREF=f0 slot 0, LAST+BWDREF} (oracle: chosen candidate 2 = NEAREST_NEARESTMV compound AVERAGE, LAST+BWDREF, MV (0,0)/(0,0), dist 0, cost 274,676; header ref_dpb LAST=1 / BWDREF=0, refresh 0x04), `encodeFrameInterQ` with `searchedMultiRef` + ref1 planes + the real adapter compound arm; TU = `bitstream::assembleThreeFrameTUv5`; artifact C `structural_inter_search64_compound.obu` 218 B + `inter_search64_compound_recon.raw` 6,144 B | adapted | the first multi-reference + compound stream: driver TU == committed artifact == direct walk; frame-2 trace == G2 `cmp` 16 row (all 7 candidates' fields, lumaFastDist, fastCost, luma/chroma rates, chosen index 2 / cost 274,676); frame-2 recon == committed raw (`test_p2_12_compound_artifact.cpp`, 1 case / 6,519 assertions); `tools/verify_decode4.ps1 -InterSearchC 64` 18,432 B / 3 frames / 9/9 planes content-1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 18,432 B 0 differing; the four earlier gates re-run content-1:1; decoded block is COMPOUND_AVERAGE (group 0), DIFFWTD candidates lose on the average-of-recons source; l19 21/21 cases / 60,310 assertions (+1 case; 20/20 / 53,791 at P2-11b); ctest 20/20 @ 373.08 s at `6257c43` |

| P2-12d decoded masked-compound artifact C2 (P2-12d `fe87e45`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: shared `encodeSearchedInter3Frame` (`forced_inter_driver.cpp:423`) + `encodeSearchedInterMaskedFrame` (`:641`; header `:139`) - frames 0/1 as artifact C; frame 2 source = DIFFWTD_38 masked blend of r1 (LAST) and f0 (BWDREF) via `l17 buildCompoundDiffwtdMask` + `blendA64Mask`; the masked multi-ref/compound decision picks candidate 3 (NEAREST_NEARESTMV LAST+BWDREF, MV (0,0)/(0,0), comp_group_idx 1, COMPOUND_DIFFWTD (type 3), mask_type 0, lumaDist 0, cost 379,919); TU = `assembleThreeFrameTUv5` (same headers/SPS as artifact C); tests `test_p2_12_compound_artifact.cpp` C2 case (1 case / 6,519 assertions: TU == committed `.obu`, frame-2 trace == `cmp` 17, recon == committed raw) | exact (hand) + decoded artifact | artifact C2 219 B sha256 `7B137ACD...F39332` + `inter_search64_masked_recon.raw` 6,144 B sha256 `1F0D56A4...1D846D`; `verify_decode4.ps1 -InterSearchM 64` 18,432 B / 3 frames / 9/9 planes 1:1; libaom-av1 0 differing; artifact C unchanged (its l19 case still 1 case / 6,519 assertions); l19 22/22 / 66,829 (+6,519; live filtered `P2-12*` run at this docs pass: 2 cases / 13,038 assertions) |

| P2-13a decoded OBMC motion-mode artifact D (P2-13a `3c74270`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterObmcFrame` (`forced_inter_driver.cpp:417`) - frame 0 = `encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 0 recon `extendBorders16` (`:49`; 16-px edge replication - the 8-px artifacts-A/B pad is insufficient for BR MV x=72); frame 1 source = two-zone vertical shift (`:454-473`); `decideInterGrid2x2` with `enableObmc = 1` (`:489`), oracle TL NEWMV (0,-36) SIMPLE / TR NEARESTMV (0,-36) SIMPLE / BL NEWMV (64,-64) OBMC drl 0 / BR NEWMV (72,-64) OBMC drl 1 (`:495-510`); `encodeFrameInterQ` lumaB 32, motionModeLevel 1 (`:522-524`); TU = `assembleTwoFrameTUv6` (`:539`; v6 88-bit header, is_motion_mode_switchable 1, hp 1, SPS warped 0); `inter_prediction_adapter.cpp`: OBMC arm (`:59-218`; decided-leaf grid -> `inter::ObmcNbMi`, `interPrediction` with `motionMode = 1`, `l17Mask` translation `:207-214`, defect 3); new `tests/test_p2_13_obmc_artifact.cpp` (1 case, `:62`: TU == committed `.obu`; 4 leaf decisions + trace + OBMC-vs-SIMPLE costs; recon == committed raw); `tools/verify_decode4.ps1 -InterSearchO 64` (694 -> 785 lines) | exact (hand) + decoded artifact | artifact D `structural_inter_search64_obmc.obu` 272 B sha256 `16CAA0FA...E838F4` + `inter_search64_obmc_recon.raw` 6,144 B sha256 `82354F1D...BA9B36`; `-InterSearchO 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B F1 0/6,144; RED/mutation evidence (M1 envelope, M2 emitted motion_mode, M3 switchable bit) in the P2-13a paragraph above; l19 23/23 cases / 73,290 assertions (+1 case / +6,461; live re-run at this docs pass); ctest 20/20 @ 373.26 s; GATE/expected_p2search unchanged; expected_rdo 661,202 B / 6,565 lines |

| P2-13b decoded WARPED motion-mode artifact D2 (P2-13b `2fe6b64`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterWarpedFrame` (`forced_inter_driver.cpp:567`) + `rotSample` (`:552`) - frame 0 = `encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 0 recon `extendBorders16`; frame 1 source = CS4 rotated 6 degrees about (32,32) (chroma (16,16)) bilinearly resampled; `decideInterGrid2x2` with `enableWarped = 1` (`:638`), oracle TL NEWMV (-14,10) SIMPLE / TR NEWMV (-14,-12) WARPED npr 1 / BL NEARESTMV (-14,10) WARPED npr 2 / BR NEWMV (-15,-21) OBMC drl 1 npr 3 (`:645-662`); `encodeFrameInterQ` lumaB 32, motionModeLevel 2; TU = `assembleTwoFrameTUv6` (v6 89-bit header, allow_warped_motion 1, SPS warped 1; `:683-693`); `inter_prediction_adapter.cpp:59-170` WARPED_CAUSAL arm (`blk->wm[0]`, `getShearParams`, l17 `interPrediction` motionMode 2); new `tests/test_p2_13b_warped_artifact.cpp` (1 case, `:62`: TU == committed `.obu`, 4 leaf decisions + npr + wm model checks + WARPED/SIMPLE cost comparison, recon == committed raw); `verify_decode4.ps1 -InterSearchW 64` (785 -> 877 lines) | exact (hand) + decoded artifact | artifact D2 `structural_inter_search64_warped.obu` 301 B sha256 `118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF` + `inter_search64_warped_recon.raw` 6,144 B sha256 `11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81`; `-InterSearchW 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B F1 0/6,144; M1/M2/M3 in the P2-13b paragraph above; l19 P2-13 filter 2/2 / 12,954 assertions (artifact D + D2; live re-run at this docs pass); full l19 25/25 / 81,509; ctest 20/20 @ 373.93 s; GATE/expected_p2search unchanged; expected_rdo 662,336 B / 6,569 lines |

| P2-14a decoded GM + GLOBALMV artifact E (P2-14a `b19692f`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterGmFrame` (`forced_inter_driver.cpp:724`) + `fillHashBlocks` (`:705`) - frame 0 = `encodeFrameChromaQ` (CS4-style, lumaB 64, q100) over the deterministic 8x8-block hash texture; frame 0 recon `extendBorders16`; frame 1 source = hash source shifted right 4 / down 2 luma px (2 / 1 chroma), edge-clamped (`:757-773`); `decideInterGrid2x2` with `enableGm = 1` (`:790`), `gmRefY` = frame 0 source (`:791-792`); oracle `gmApplied` 1 / TRANSLATION, `gmEstWmmat` (-262144,-131072,65536,0,0,65536), `gmWmmat` (-131072,-262144,65536,0,0,65536), TL GLOBALMV (-32,-16) chosen index 2, TR/BL/BR NEARESTMV (-32,-16) chosen index 0 (`:796-820`); `encodeFrameInterQ` lumaB 32, motionModeLevel 0; header `hp.gmWmtype[1]`/`gmWmmat[1]` (`:847-848`); TU = `assembleTwoFrameTUv6`; new `tests/test_p2_14a_gm_artifact.cpp` (1 case, `:91`: TU == committed `.obu`, GM model + 64 correspondences + 153,960 refSad + per-leaf mode/MV/chosen/nc checks, recon == committed 12,288 B raw); `verify_decode4.ps1 -InterSearchG 64` (877 -> 947 lines) | exact (hand) + decoded artifact | artifact E `structural_inter_search64_gm.obu` 1,630 B sha256 `840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC` + `inter_search64_gm_recon.raw` 12,288 B sha256 `0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304`; `-InterSearchG 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B 0/12,288; GM-header byte mutations (table in the P2-14a paragraph above) reproduced live at this docs pass; l19 P2-14 filter 1/1 / 1,726 assertions (live); full l19 25/25 / 81,509; ctest 20/20 @ 374.82 s; GATE/expected_p2search unchanged; expected_rdo 663,011 B / 6,573 lines |

| P2-14b decoded ROTZOOM GM + shear-quad GLOBALMV artifact E2 (P2-14b `47a36bb`, 2026-12-17) | `inter_prediction_adapter.cpp:59-83`: warp arm covers WARPED_CAUSAL (mode 2) OR (wmtype > TRANSLATION and mode 15 GLOBALMV); `motionMode` from `block_mi.motion_mode` (`:72`, `:166`); `ClBlk.wm[0]` = injected GLOBALMV candidate's GM model; `getShearParams` for nontranslational models (`:83`); l17 `interPrediction` warp path. `forced_inter_driver.{h,cpp}`: `encodeSearchedInterGmRotFrame` (`forced_inter_driver.cpp:873`; declared `forced_inter_driver.h:232`) - frame 0 = hash-block keyframe walk (same as E; `fillHashBlocks` `:880`); frame 1 source = hash source rotated 6 degrees about (32,32) bilinearly resampled; `decideInterGrid2x2` with `enableGm = 1` (`:942`), `gmRefY` = frame 0 source (`:943`); oracle `gmApplied` 1 / ROTZOOM, `gmEstWmmat` == `gmWmmat` (-221184,228352,65418,6908,-6908,65418), all four leaves GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2, nc 3 (`:948-975`); `encodeFrameInterQ` lumaB 32, `motionModeLevel = 0` (`:990-992`); header `hp.gmWmtype[1] = 2`, `hp.gmWmmat[1]` = field model (`:1005-1006`); TU = `assembleTwoFrameTUv6` (`:1009`); new `tests/test_p2_14b_gm_rot_artifact.cpp` (1 case, `:82`: TU == committed `.obu`, ROTZOOM model + 64 correspondences + 91,890 refSad + per-leaf mode/MV/chosen/nc, recon == committed 12,288 B raw); `verify_decode4.ps1 -InterSearchG2 64` (947 -> 1,021 lines) | exact (hand) + decoded artifact | artifact E2 `structural_inter_search64_gm_rot.obu` 1,724 B sha256 `EC6C177EB6431191F0E2EAD82C1AFE8BF98067A5B9C919541F2067E613F4F27C` + `inter_search64_gm_rot_recon.raw` 12,288 B sha256 `53435F4EEAD0D9EFB9BF818B18A70A2B56E8542EEA27BFD9EE787C37071D585F`; `-InterSearchG2 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B 0/12,288; RED decode gate + E2 byte mutations + M5/M6 in the P2-14b paragraph; l19 P2-14b filter 1/1 / 1,813 assertions (live at this docs pass); full l19 26/26 / 83,322; ctest 20/20 @ 375.10 s; GATE/expected_p2search unchanged; expected_rdo 663,938 B / 6,578 lines |

| P2-15a decoded IFS artifact F1 (P2-15a `51e0ab7`, 2026-12-17) | `forced_inter_driver.{h,cpp}`: `encodeSearchedInterIfsFrame` (`forced_inter_driver.cpp:1026`; declared `forced_inter_driver.h:261`) - frame 0 = CS4 S=32 keyframe walk (lumaB 64, q100; same F0 as artifacts A/B); frame 0 recon `extendBorders8`; frame 1 source = CS4 shifted down 4 luma / 2 chroma rows; `decideInterGrid2x2` with `enableIfs = 1` (`:1095`), oracle TL NEWMV (0,-36) / TR NEARESTMV (0,-36) / BL NEWMV (-18,-32) / BR NEWMV (-26,-32) drl 1, chosen 1/0/1/1, all packs 65537, candidate packs 0/65537, 65537, 0/65537, 131074/65537 (`:1104-1129`); `encodeFrameInterQ(..., 1 ifsLevel)` (`:1141-1145`); header `interpolationFilter = 4`, `enableDualFilter = 0`, V6 identity GM bits (`:1158-1160`); TU = `assembleTwoFrameTUv6` (`:1162-1163`); new `tests/test_p2_15_ifs_artifact.cpp` (1 case, `:97`: TU == committed `.obu`, decision oracle, recon == committed 12,288 B raw); `verify_decode4.ps1 -InterSearchF 64` (1,021 -> 1,094 lines) | exact (hand) + decoded artifact | artifact F1 `structural_inter_search64_ifs.obu` 234 B sha256 `86FAF15F5C80982C8037C4BEC55CA07412CBA9B0183461C2DF44236A2BAA6460` + `inter_search64_ifs_recon.raw` 12,288 B sha256 `BD54CF5BC6A2478F39388C02CC335C057303CE547170FC02FD35B9F14E1576F7`; `-InterSearchF 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B 0/12,288; RED: test-first compile C2039/C3861 + the l6 first-probe SIGSEGV; M1-M4 in the P2-15a paragraph below; l19 P2-15 filter 1/1 / 292 assertions (live at this docs pass); full l19 27/27 / 83,614; ctest 20/20 @ 373.93 s; GATE/expected_p2search unchanged; expected_rdo 664,574 B / 6,582 lines; 20 `.obu` + 9 recon raws |

| P2-15b decoded inter-intra artifact F2 (P2-15b `e75d75b`, 2026-12-17) | `inter_prediction_adapter.cpp:627-653`: inter-intra arm - the plain single-ref prediction writes the inter part, then `inter::combineInterintra` (the l17 mode mask, not a hand blend) combines it with the top-left `intra::buildIntraPredictors` unavailable-edge predictor per component mask (32x32 luma + 16x16 chroma; `inter_prediction.c:2479-2509`); only mode DC is emitted by this cell. `forced_inter_driver.{h,cpp}`: `encodeSearchedInterIiFrame` (`forced_inter_driver.cpp:1180`; declared `forced_inter_driver.h:295`) - frame 0 = CS4 S=32 keyframe; frame 1 source = `(CS4 shift + 128 + 1) >> 1`; `decideInterGrid2x2` with `enableInterintra = 1` (`:1252`); oracle TL chosen 3 NEWMV (26,-4) pred (0,0) drl 0 is_interintra_used 1 mode DC 0 non-wedge refs LAST/INTRA, TR chosen 1 NEWMV (36,-6) pred (26,-4), BL/BR chosen 0 NEARESTMV (26,-4) (`kAim` `:1265-1269`); `encodeFrameInterQ(..., 0 motionModeLevel, 0 ifsLevel, 1 interintraLevel)` (`:1301`); header `enableInterintraCompound = 1`, `interpolationFilter = 0` (`:1314-1315`); TU = `assembleTwoFrameTUv6`; new `tests/test_p2_15b_ii_artifact.cpp` (1 case / 413 assertions, `:94`: TU == committed `.obu`, SPS/header byte pins, decision oracle, recon == committed raw; `:126`/`:187` readbacks) | exact (hand) + decoded artifact | artifact F2 `structural_inter_search64_interintra.obu` 333 B sha256 `18A08D8EB5466756EFA54012A2B6AEAC9A04507305AA995756A986EF7F520896` + `inter_search64_interintra_recon.raw` 12,288 B sha256 `E2DAA33711FFC93723102208EF298439AE35E2CED7CBA8FB851C0E1AD7DBE2AA`; SPS payload `00 00 00 02 af ff 9c 30 21` (byte 6 at offset 10 = 0x9c); 11-byte V6 header at 170..180 `30 e0 20 00 00 43 64 00 00 00 80`; `-InterSearchII 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH; live re-run at this docs pass), libaom-av1 12,288 B 0/12,288; RED: l19 artifact-missing `REQUIRE(readFileBytes(...obu...))` false before generation; M1/M2/M4 source mutations in the P2-15b paragraph below; l19 P2-15b filter 1/1 / 413 assertions (live at this docs pass); full l19 28/28 / 84,027 (live: 28/28 / 84,027; was 27/27 / 83,614); ctest 20/20 @ 373.69 s; GATE/`expected_p2search` unchanged; expected_rdo 665,380 B / 6,586 lines; 21 `.obu` + 10 recon raws |

## M1 inter stream provenance (a4a/a4b/a4c, 2026-12-17)

The M1 forced-inter spine (a4a header + two-frame TU `fb556f1`; a4b first
decoder-verified inter stream `98773b6`/`8306e01`/`1a8579e`; a4c 2x2 grid
+ inter tx-type `da45cb1`/`710267f`/`404e668`/`b1f3bf7`/`e4e503d`/`791343c`)
closed M1-a5 on 2026-12-17. One row per slice, generator -> port ->
artifact/gate lines -> decoder oracle:

| Slice / commit(s) | Generator (tools/golden_gen) | Port | Artifact / gate lines | Decoder oracle |
| --- | --- | --- | --- | --- |
| a4a `fb556f1` | `svtd_bsf3_frame_header_inter` (independent bit walk from aom decodeframe.c:4569-5230, 88 bits), `svtd_bsf3_sps_payload_v3` still_picture, `svtd_bsf3_encode_sps_v3_multi`, `svtd_bsf3_frame_obu_v3_inter`, `svtd_a4a_drive`; gate +3 lines 427 -> 430 | l8 `writeSequenceHeaderObuV3(..., stillPicture)`, `writeInterFrameHeaderV3` (via l7 `writeFrameHeaderObu`), `assembleTwoFrameTUv3`, `bsf3FrameObuV3With`; l7 untouched | a4a's inter lines were PLACEHOLDERS (the CS4 c32 tile for both frames: `frame_obu_v3_inter` 157 B, `tu_inter64` 324 B); retired by a4b | none yet (decoding is a4b) |
| a4b `98773b6` / `8306e01` / `1a8579e` | five inter default CDF extracts appended to the svt_gen.c tail (provenance in extract.ps1, G2: `default_newmv_cdf` :348-350, `default_zeromv_cdf` :352-354, `default_refmv_cdf` :356-358, `default_intra_inter_cdf` :441-443, `default_single_ref_cdf` :459-463 + enum/macros definitions.h:1319-1329, :1346, :1348, :1357-1386); `svtd_inter_drive` (hand-rolled decoder-order walk + read twin); `svtd_a4a_drive` packs the real tile; gate +5 lines (2 rewritten) 430 -> 435 (903,164 B) | l6 `encodeFrameInterQ` (`lumaB=64`) + `inter_emission.{h,cpp}`; l19 `encodeForcedInterFrame` + the real a1 adapter; l8/l19 tests | `inter64_tile` 18 B, `inter64_eobs` 467 1 1, `inter64_recon_y/u/v`; `frame_obu_v3_inter` 157 -> 31 B, `tu_inter64` 324 -> 198 B; `structural_inter_64.obu` 198 B | ffmpeg 8.1.2 (libdav1d): 12,288 B, 6/6 planes content-1:1 (F0 vs `ecs432_recon_*`, F1 vs `inter64_recon_*`); `tools/verify_decode4.ps1 -Inter 64` |
| a4c1/a4c2/a4c3 `da45cb1` / `710267f` / `404e668` | l7 side first: no generator change yet. (a4c4 later adds `default_inter_ext_tx_cdf` to the svt_gen.c tail from cabac_context_model.c:316-333 and `EXT_TX_SETS_INTER` = 4 from definitions.h:1103; `Ts1FrameContext.inter_ext_tx_cdf` + `ts1_init` memcpy; `svtd_write/read_coeffs_txb_ex(..., is_inter)` wrappers - the 12-arg write / 11-arg read wrappers stay intra) | l7 `EcFrameContext.inter_ext_tx_cdf` + init/equality; `writeTxType`/`readTxType` inter branch (DCT_IDTX eset 3); `is_inter` threaded through write/readTxbCoeffs + write/readBlockCoeffs (LUMA only) | l7 tests 97 -> 98 cases; no gate/artifact change yet | none (unit-level; exercised by a4c4) |
| a4c4/a4c5/a4c6 `b1f3bf7` / `e4e503d` / `791343c` | `svtd_inter2x2_drive` (2x2 32x32 walk; hand-rolled mode-ctx/single-ref derivation asserted against 0/51/51/85 and 1 at TL / 2 at TR/BL/BR; read twin with per-plane NA); `svtd_a4c_drive` g32 TU over the ecs416 key tile; gate +7 lines 435 -> 442 (920,805 B) | l6 `encodeFrameInterQ` `lumaB=32` grid walk + `writeForcedInterGridLeaf`/`verifyForcedInter2x2Tile`; l5 `computeInterModeCtxLight` 2x2 characterization; l19 `encodeForcedInter2x2Frame` | `inter2x2_tile` 16 B, `inter2x2_eobs` (12 values: 36 104 107 16 11 0 0 1 0 0 0 0), `inter2x2_recon_y/u/v`, `frame_obu_v3_inter_g32` 29 B, `tu_inter64_g32` 167 B; `structural_inter_64_g32.obu` 167 B | ffmpeg 8.1.2: 12,288 B, 6/6 planes content-1:1 (F0 vs `ecs416_recon_*`, F1 vs `inter2x2_recon_*`); `tools/verify_decode4.ps1 -Inter2 64` |

a4c6 (`791343c`) refactored the two forced walks onto one leaf walk
(`writeForcedInterLeafSymbolsFor` over one `InterGridState`; no byte or
behavior change: GATE 920,805 B / 442 lines diff 0, both inter artifacts
and the nine keyframe artifacts byte-identical, both decode gates 6/6) and
ran the mutation sweep. Two EQUIVALENCE findings in that sweep (not
kills): M3a hardcoding luma `dc_sign_ctx` 0 in the generator writer and
M3b hardcoding chroma `dc_sign_ctx` 0 both left the gate unchanged, because
the a4c fixture codes no luma DC-sign symbol at a nonzero DC (luma eobs
(36,16,0,0), DC coefficients 0) and no chroma DC-sign symbol at all (BR U
derives ctx 1 from BL U's DC -1 but has eob 0). The derivations remain
covered at the l7 unit level (a4c3); the a4c fixture does not discriminate
them (design R13's "desyncs at leaf 2" did not reproduce: leaf 2 = BL has
luma eob 0). M3c (chroma `txb_skip_ctx` hardcoded 7) DID fail (read-twin
desync at leaf 1, NA-derived ctx 8), confirming the NA-derived chroma skip
context is exercised (7,8,8,9 for U; 7,8,8,7 for V). Full sweep: M1, M2,
M3c, M4, M5, M6, M7 killed; M3a/M3b equivalence.

## P2 searched-ME provenance (P2-1..P2-16, 2026-12-17)

NOTE (current state at `8e85786`): the P2-10b/P2-12b/P2-12d and
P2-13a/P2-13b/P2-14a/P2-14b/P2-15a/P2-15b narratives below quote artifact
sizes/shas as landed at their own commits (plus the P3-10 F2 re-baseline).
Artifacts B, D, D2, E, E2, F1, F2 were re-baselined at P4-3b slice 2
(`03c417d`) and slice 3 (`68a919d`), and A, C, C2 at slice 4 (`63f6f4f`);
all 29 `.obu` + 17 raws are unchanged at P4-3c `6f7fde0` and P4-6 F0
`8e85786`, which adds `structural_f0_4frame.obu` 658 B +
`f0_4frame_recon.raw` 24,576 B (totals 30 `.obu` + 18 raws).
`expected_rdo.txt` was re-baselined at slice 4 to 672,983 B / 6,615 lines
(cmp 16/17, rows 6518/6551) and again at P4-3c to sha
`a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` (same
6,615 lines / 672,983 B; 21 dtrace9 rows, including the old case-0 values
96,060,958 / 722,080 / `33a7bc95...`); `golden_p4rps` is new at P4-6 F0
(6 rows / 233 B sha `d553e50c...`). Current sizes/shas and the full
old->new ledgers are in the P4-3b slice 2/3/4, P4-3c and P4-6 F0 sections
and the reference-table rows above; the values in the P2 narratives stay
as history.

P2-1..P2-6 landed the searched-ME oracle + the mcomp/av1me subpel surface
and the first inter-rate fill (code at `87ab7cf`; `5c50c65` is the docs
commit and touches no code). The P2-1..P2-4 oracle is `golden_p2search`
(G4c/G4d), separate from the main GATE; P2-6 extended `golden_rdo` (G2);
P2-7a/P2-7b (`44f9823`/`5b0cf6a`, code at `5b0cf6a`) landed the
inter-reference pred-context family and the inter fast-cost family + pcs
predicates (library-only; no l6 caller yet). `e5760ca` is the P2-7 docs
commit and touches no code. P2-8a/P2-8b (`05d4f99`/`35a6133`, code at
`35a6133`; `3688981` is the P2-8 docs commit and touches no code) landed
the l17 refinement helpers (`calcTargetWeightedPred`, `pickInterintraWedge`,
`modelRdForSbWithCurvfit`, which extended `golden_rdo` with the 18
`mrc_curv` rows) and the l16 refinement drivers (`interIntraSearch`,
`wmMotionRefinement`, `singleMotionSearch`, `obmcMotionRefinement`) with
the real `InjNsDrivers` callback set (library-only; no l6 caller yet;
P2-8b touched no `tools/golden_gen` file). At `35a6133` P2-9 (dispatcher +
`model_rd` + IFS) had NOT started; the dependency map was in
`docs/todo.md`. P2-9a/P2-9b (`826738b`/`7f1d768`, code at `7f1d768`;
`fd6c24c` is the P2-9 code-state docs commit for `AGENTS.md` /
`docs/todo.md` / `docs/project_status.md` and touches no code or these
three docs) landed the l17 `model_rd_for_sb` + psy/full-dist chain +
switchable-rate/isInterpNeededMd (P2-9a, which extended `golden_rdo` with
the 18 `mrd_sb` rows) and `interpolationFilterSearch` +
`interPuPredictionAv1` (P2-9b, no generator change); library-only, no l6
caller yet. P2-9c (the flagged `kPredGlobalGlobalMv` defect fix) and
P2-10 (decision driver + artifact A) are next.

P2-9c (`4e82b00`, code at `4e82b00`) fixed the flagged
`kPredGlobalGlobalMv` constant (24 -> 23; `isGlobalMvBlock` exported and
pinned by `src/l17_inter/tests/test_p2_9c_global_mv.cpp`; recorded below).
P2-10a/P2-10b (`abda317`/`b84c009`, code at `b84c009`; `bececd1` is the
P2-10 code-state docs commit for `AGENTS.md` / `README.md` /
`docs/decode_conformance.md` / `docs/todo.md` / `docs/project_status.md` /
`docs/gap_itemization_2026-12-17.md` /
`docs/p2_m2_searched_me_design_2026-12-17.md` /
`docs/production_program_2026-12-17.md` and touches no code or these three
docs) landed the searched single-ref inter decision driver in
`src/l6_pipeline` (`inter_rate_bridge.{h,cpp}`, `inter_decision.{h,cpp}`;
P2-10a, which extended `golden_rdo` with the 6 `dtrace` rows) and the
searched emission (`inter_emission.{h,cpp}` `writeSearchedInterLeafSymbols`,
`encodeFrameInterQ` optional `searchedDecision`,
`bitstream::writeInterFrameHeaderV4` / `assembleTwoFrameTUv4`,
`l19_encoder::encodeSearchedInterFrame`; P2-10b, which added artifact A
`structural_inter_search64.obu` 201 B + `inter_search64_recon.raw`
6,144 B and the `-InterSearch 64` decode gate, and re-measured the
`dtrace` case-0 row over border-extended reference planes). Next: P2-10c
(the flagged lambda bit-depth defect fix) then P2-11 artifact B (2x2
32x32 searched + neighbor contexts + inter tx-type), P2-12..P2-15
artifacts C-F, P2-16 close (dependency map in `docs/todo.md`).

P2-10c (`9e16193`, code at `9e16193`), P2-11a (`efc5168`) and P2-11b
(`36d760e`) landed the lambda-chain correction and the searched
2x2-of-32x32 grid (artifact B). P2-10c switched the l6 lambda chain to the
reference bit-depth convention 8/10/12 and aligned the
`SvtAv1FrameUpdateType` ordinals to the reference (row and deviations
below). P2-11a extended `golden_rdo` with the 4 `dtrace2` rows and landed
the per-leaf searched grid driver + neighbour contexts
(`inter_grid_ctx.{h,cpp}`, `decideInterGrid2x2`/`runInterGridTrace`,
`tests/test_p2_11_grid_decision.cpp`). P2-11b landed the searched 2x2
emission (`writeSearchedInterGridLeaf`, `encodeFrameInterQ` `searchedGrid`),
the l19 `encodeSearchedInterGrid2x2Frame` driver, artifact B
(`structural_inter_search64_g32.obu` 236 B + `inter_search64_g32_recon.raw`
6,144 B at P2-11b; re-baselined at P4-3b `03c417d` to 209 B sha
`54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`; old values are P2-11b
history - see the P4-3b slice 2 section) and the `-InterSearch2 64` decode
gate. `b3d52a9` is the P2-11
code-state docs commit for the eight other docs and touches no code,
generator or these three docs. Next: P2-12 artifact C (multi-reference +
compound: 3-frame stream, ref_frame_idx / refresh_frame_flags /
reference_mode, the l7 compound writers/CDFs, multi-ref injection +
reference pruning, compound average + masked wedge/diffwtd;
enable_jnt_comp off first, compound_idx == 1 asserted, order hints off),
P2-13..P2-15 artifacts D-F, P2-16 close.

P2-12a (`a288161`, code at `a288161`) and P2-12b (`6257c43`, code at
`6257c43`) landed the multi-reference + compound surface and artifact C.
P2-12a added the l7 compound CDF defaults + writers (`writeCompGroupIdx`,
`writeCompoundIndex`, `writeCompoundType`, `writeWedgeIdx`,
`writeWedgeSign`, `writeDiffwtdMaskType`, `writeCompoundMode`; `InterMbMi`
compound fields), the l8 masked SPS bit + `writeInterFrameHeaderV5` +
`bsf3FrameObuV5` + `assembleThreeFrameTUv5`, the l6 ref-list mode 1
({LAST, BWDREF, LAST+BWDREF}; `kMaxRefTypeIdx` 29), the real
compound/wedge CDF copies in `inter_rate_bridge`, `runInterRefsTrace` /
`runInterCompoundTrace`, and the G2 `refs` (12) + `cmp` (4) rows. P2-12b
added the multi-reference + compound decision/emission (ref1 planes,
second ME list, masked compound `prepareMaskedCompound`, DIFFWTD
injection, `decideInterCompoundBlock64`,
`writeSearchedInterMultiRefLeafSymbols`, `encodeFrameInterQ` `ref1Y/U/V` +
`searchedMultiRef`), the l19 `encodeSearchedInterCompoundFrame` driver,
artifact C (`structural_inter_search64_compound.obu` 218 B +
`inter_search64_compound_recon.raw` 6,144 B), G2 `cmp` case 16, the l17
64x64 DIFFWTD `tempMask` overflow fix and the heap-allocated CDF aggregates
in `buildDefaultInterRateTables`. `db51c9e` is the P2-12 code-state docs
commit for the eight other docs and touches no code, generator or these
three docs.

P2-12 DEFECT FLAGGED, NOT FIXED (scheduled P2-12c, lead sign-off given):
`UNIDIR_COMP_REFS` is 2 at `6257c43` in `src/l16_rdo/rate_est.h:226` and
`tools/golden_gen/rdo_shims.h:334` (both comments cite `definitions.h:1409
(BWDREF_ALTREF_FRAMES + 1)`), but the pinned reference enum sets
`BWDREF_ALTREF_FRAMES = 3` (`third_party/SVT-AV1/Source/Lib/Codec/
definitions.h:1400`: LAST_LAST2 0, LAST_LAST3 1, LAST_GOLDEN 2,
BWDREF_ALTREF 3), so `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4`
(`:1409`). The port's `[UNIDIR_COMP_REFS - 1]` dimensions are therefore
`[][1]` vs the reference `[][3]` (`uni_comp_ref_cdf` / `uniCompRefFacBits`
at `rate_est.h:440/:527` and `rdo_shims.h:839/:919`, line anchors at
`6257c43`; reference
`cabac_context_model.h:315` / `md_rate_estimation.h:79`), so `uni[1][1]`
aliases `comp_ref[0][0]` etc. Fixing the constant to 4 was measured (in the
`a288161` message) to move ~567 existing G2 rows: the prefix breaks and the
first change is at line 5124 `sr_inter_swi` because the LCG fixture stream
shifts. It is NOT changed in P2-12a/P2-12b. Artifact C uses the BIDIR pair
{LAST, BWDREF} (comp type 8) to stay on the correctly-shaped
`comp_ref`/`comp_bwdref`/`comp_ref_type` tables; no artifact uses the
unidirectional pair, so no artifact is affected. P2-12c: fix
`UNIDIR_COMP_REFS = 4`, re-baseline those ~567 rows and add a compiled-SVT
G2 row for `pick_interinter_mask`. P2-12d: a decoded masked-compound
artifact (32x32 leaf or 8x8 cell; wedge is not signalable above 32x32).
P2-13..P2-15 artifacts D-F and P2-16 close follow.

P2-12c (`440d4ce`, code at `440d4ce`), P2-12d (`fe87e45`, code at `fe87e45`)
and P2-12c2 (`c19fbc4`, code at `c19fbc4`) landed the UNIDIR fix + G2
re-baseline, the decoded masked-compound artifact C2, and the compiled-SVT
DIFFWTD `mask_type` oracle. P2-12c corrected `UNIDIR_COMP_REFS` 2 -> 4 in
`src/l16_rdo/rate_est.h` (`:226` at `6257c43` -> `:231` at `440d4ce`) and
`tools/golden_gen/rdo_shims.h` (`:334` -> `:338`, `:357` at `c19fbc4`),
appended the verbatim `default_uni_comp_ref_cdf` extract
(`cabac_context_model.c:453-457`; `svt_rdo_gen.c:4085-4090` at `440d4ce`),
added `main_rdo.c` Section 16 (`emit_uni_comp_ref_defaults`, 32 rows:
`uni_dflt_cdf` 3, `uni_crt_dflt` 5, `uni_dflt_rate` 3, `uni_crt_rate` 5,
`uni_refbits` 16), re-baselined `expected_rdo.txt` (567 rows changed, 32
appended; 658,222 -> 659,338 B / 6,518 -> 6,550 lines), added the l16
`test_rdo_golden.cpp` cases and the l6 `test_p2_12c_rate_bridge.cpp`. P2-12d
added the l19 `encodeSearchedInterMaskedFrame` driver (shared
`encodeSearchedInter3Frame` body), artifact C2
(`structural_inter_search64_masked.obu` 219 B +
`inter_search64_masked_recon.raw` 6,144 B), the G2 `cmp` 17 row from
`main_rdo.c` Section 17 (`emit_inter_masked_compound`), the l6 row-17 replay
in `test_p2_12_compound.cpp`, the l19 C2 artifact test, and the
`-InterSearchM 64` decode gate (`verify_decode4.ps1` 577 -> 694 lines).
P2-12c2 appended the compiled-SVT DIFFWTD `mask_type` oracle: seven
reference extracts in `svt_rdo_gen.c` (`negative_to_zero`, `diffwtd_mask`,
`diffwtd_mask_highbd`, both `svt_av1_build_compound_diffwtd_mask*_c`,
`svt_av1_wedge_sse_from_residuals_c`, `pick_interinter_seg`; +168 lines),
the `rdo_shims.h` constants / RTCD maps / `InterCompCtrls.use_rate`,
`main_rdo.c` Section 18 (`emit_inter_mask_pick`, 10 `pi_seg` rows), and the
new l17 `test_p2_12c_mask_golden.cpp` replay; the WEDGE arm stays
unextracted (named blocker below). `556f43b` is the P2-12c/12d code-state
docs commit for the eight other docs and touches no code, generator or
these three docs. The l18 `cdfavg.h` UNIDIR defect was flagged in `440d4ce`
and was NOT fixed at `556f43b`; P2-12e (`092d933`, code at `092d933`,
following `556f43b`) fixed it: `cdfavg.h:62` `UNIDIR_COMP_REFS` 9 -> 4 and
`uni_comp_ref_cdf` `[3][8][3]` -> `[3][3][3]` (144 -> 54 B), with the
`test_encdec.cpp` dimension pin; l18-only, no golden/artifact change.
Next: P2-13 artifact D (OBMC + warped motion), P2-14 artifact E
(GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16 close.

P2-13a (`3c74270`, code at `3c74270`) landed the OBMC half of P2-13 and
artifact D. l8 (`bitstream.{h,cpp}`): `InterFrameHeaderParams` gained
`isMotionModeSwitchable` / `allowWarpedMotion` / `enableWarpedMotion`
(`bitstream.h:248`/`:260-262` at `3c74270`), `writeSequenceHeaderObuV3`
gained the `enableWarpedMotion` parameter (SPS `enable_warped_motion`,
`bitstream.cpp:176`, payload bit 55, byte 6 0x98 -> 0x99),
`writeInterFrameHeaderParams` fills the two frame-header flags
(`:562`/`:568`), `writeInterFrameHeaderV5` and `writeInterFrameHeaderV6`
(`:605`/`:612`) both pass them, `bsf3FrameObuV6` (`:694`) and
`assembleTwoFrameTUv6` (`:785`) route V6 (`:801`; it had called
`bsf3FrameObuV5`; V5 and V6 emit identical bytes for the current params so
artifact D bytes are unchanged). l6 (`inter_decision.{h,cpp}`,
`inter_emission.{h,cpp}`, `pipeline.{h,cpp}`, `coding_loop_driver.h`):
`InterDecisionInput` gained `enableObmc` / `enableWarped`
(`inter_decision.h:82-90`); `applyMotionModeHeader` (`:734-736`) sets
`is_motion_mode_switchable` for either and `allow_warped_motion` for
`enableWarped`; the reference `obmc_mode 1` control set (enabled,
max_blk_size 128, refine_level 0, trans_face_off 0, fpel range 16 / diag 1)
is set when `enableObmc || enableWarped` (`inter_decision.cpp:1301-1313`;
`trans_face_off 0` is named: the `mdStage0` heuristic does not run, OBMC is
chosen only as an injected `OBMC_CAUSAL` candidate); the real P2-8
`makeInjNsDrivers` set over `ObmcRefineCtx` (`:1406-1463`), the
pre-injection `precomputeObmcData` luma precompute (`:1485`), OBMC
prediction through `interPuPredictionAv1` (`:851`), the
overlappable-neighbour count (`:968-969`, `countOverlappableNeighbors`)
and the trace `motionMode` / `numProjRef` fields (`:1703-1704`) are wired;
`inter_emission` gained `derivedOverlappableNeighbors`
(`inter_emission.cpp:225`) and calls `entropy::writeMotionMode` at the
post-MV position (`:539-548`; `BLOCK_32X32` for the artifact-D leaves);
`pipeline::encodeFrameInterQ` grew the `motionModeLevel` parameter
(`pipeline.h:338`, `pipeline.cpp:2544`, assert `:2556`), threads the
decided leaf grid to the adapter (`:2897-2904`) and the motion-mode plan
fields (`:2962-2965`). Tests:
`src/l6_pipeline/tests/test_p2_13_motion_mode.cpp` (dtrace3 replay :204 +
OBMC-toggle discriminator :295) and
`src/l19_encoder/tests/test_p2_13_obmc_artifact.cpp` (artifact D three-way
identity + trace + recon, :62); l8 `test_bitstream.cpp:1270` pins the v6
header/SPS bits. `tools/golden_gen/main_rdo.c` 134,015 -> 140,355 B /
2,540 -> 2,669 lines (+129) appends the `dtrace3` emitter at :1973-2099
(no Section 19 banner; placed after the P2-11 grid rows and before the
Section 15 banner; called LAST in `main()` at :2667). Artifact D:
`structural_inter_search64_obmc.obu` 272 B sha256
16CAA0FA3DA856C3B2350A0DFBE6E6CF8C6CF3E054198CA06AC8C2B6CFE838F4 +
`inter_search64_obmc_recon.raw` 6,144 B sha256
82354F1DCE19DAF4F5D50B96BF7CCF84F3F4C3D1839645A1F65365A8EEBA9B36.
`tools/verify_decode4.ps1` grew `-InterSearchO 64` (694 -> 785 lines,
+92/-1). Artifact D row below; `dtrace3` table below.

WIRING DEFECTS FIXED IN P2-13a (five; all in `3c74270`):
(1) `src/l16_rdo/inter_search.cpp:411` passed 2 for the OBMC subpel tree's
`use_accurate_subpel_search` with comment "USE_8_TAPS", but the reference
enum is `USE_8_TAPS = 3` (`definitions.h:838`; 2 is `USE_4_TAPS`), so the
upsampled path called a null `upsampledPredFn` (SIGSEGV) and then the
wrong-filter path; fixed to 3 and `convolve::upsampledPred` supplied as
the l5 `UpsampledPredFn` callable in l6 (:407-413).
(2) l6 `interFastCostCb` mapped a single-ref candidate's `ref_frame[1]`
NONE_FRAME (-1) to 0 (INTRA_FRAME); the reference gates the motion-mode
rate on `rf[1] != INTRA_FRAME` (`entropy_coding.c:1160`
`is_motion_variation_allowed_compound`, `:1177`), so SIMPLE and OBMC
candidates had identical fast cost; -1 is now preserved
(`inter_decision.cpp:869-874`) and no existing `expected_rdo` row moved.
(3) l6's component mask (luma 1 | chroma 2 = 3) was passed into l17's OBMC
precompute/ready gates, which compare against `kPicBufDescFullMask` 7 /
`kPicBufDescChromaMask` 6; chroma neighbour precompute was skipped and
chroma blended uninitialized zeros. The l19 adapter translates the luma
and chroma bits (`inter_prediction_adapter.cpp:207-214`).
(4) the 8-px reference padding used by artifacts A/B is insufficient for
this cell: BR MV x = 72 reaches 9 px and the 8-tap filter 13 px; with 8-px
padding the driver read out of bounds and produced different (72 -> 62) BR
decisions and luma diffs at x=62..63. Artifact D and the l6 fixture
edge-replicate 16 px (`forced_inter_driver.cpp:49` `extendBorders16`; the
decoder carries the full UMV border).
(5) `assembleTwoFrameTUv6` called `bsf3FrameObuV5`; it now calls
`bsf3FrameObuV6` (`bitstream.cpp:801`). V5 and V6 write identical bytes
for the current params; artifact D bytes are unchanged.

RED / MUTATIONS: the l8 P2-13a case was written first and failed to
compile (C2039 `isMotionModeSwitchable` / `allowWarpedMotion` /
`enableWarpedMotion` / `writeInterFrameHeaderV6`; C2660
`writeSequenceHeaderObuV3` 5 arguments); after the writer compiled, the
first byte assertions failed (wrong initial expected byte 0x63 vs measured
0x47; corrected to the measured EIGHTTAP_REGULAR bits) and now pin byte 5
= 0x47 (bit 45), the allow=1 WARPED header 89 bits / 12 bytes, and SPS
byte 6 = 0x99 (bit 55). The l6 dtrace3 replay and l19 artifact tests came
after the implementation and are proven discriminating by mutation probes
(all reverted): M1 `nsCtrls.obmcEnabled = 0` -> l6 replay fails 12+ CHECKs
(`t.numCands`, `ac.mode`/`mv0`/`predMv`/`motionMode`/`lumaFastDist`/
`fastCost`, `t.chosenIndex`) and l19 `REQUIRE(tuSize > 0)` 0 > 0; M2
emitted `motion_mode` forced 0 -> l19 TU mismatch
(`CHECK((unsigned)tu[i] == (unsigned)artifact[i])`); M3
`is_motion_mode_switchable` cleared -> l8 `CHECK(bitAt(v6,45) == 1)`
0 == 1, `CHECK(v6[i] == 0x47)` 67 == 71 (3 failed) and l19 TU mismatch.

GREEN at `3c74270`: l8 41/41 / 7,123; l6 376/376 / 553,351; l16 363/363 /
7,066,398; l17 199/199 / 165,818; l18 151/151 / 1,411,203; l19 23/23 /
73,290; full ctest 20/20 @ 373.26 s (commit-message time). GATE 920,805 B /
442 lines, diff 0, sha256
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B.
`expected_rdo` 660,376 -> 661,202 B / 6,561 -> 6,565 lines (+4 `dtrace3`
rows at 6,562-6,565; first 660,376 bytes byte-identical; sha256
297C3CF9CE306E2C83708B8C0F7BBD53C9CA3BBABAE542C672FCEBB4CFBA01D4);
`expected_p2search` unchanged 665 / 60,034 B.

AUDIT FOLLOW-UP CLOSED AT `3c74270`: the P2-12c2 count discrepancy (item 17
below) is closed by the reconfigured build - l17 reports 199/199 / 165,818
(the new `golden pi_seg` case included) and l6 reports 376/376 / 553,351
(P2-13a adds 2 cases / +232 assertions to the derived 553,119). Both were
re-run live at this docs pass (l17 199/199 / 165,818; l6 376/376 / 553,351
with the CUDA v12.2 `bin` on PATH); no separate fix commit was needed and
l17 source is untouched by P2-13a.

Deviations: OBMC only - single-reference LAST, 8-bit 4:2:0,
EIGHTTAP_REGULAR, non-compound; the OBMC fast-cost prediction is the luma
precompute path (`mdsDoChroma 0`) while emission uses the full mask; the
reference-border contract for this cell is 16 px (8 px would read OOB).
WARPED (P2-13b) NOT landed: the l8 header/SPS primitives are in and pinned
(SPS `enable_warped_motion` bit 55; 89-bit / 12-byte allow=1 header), and
`InterDecisionInput.enableWarped` only sets the frame-header
`allow_warped_motion` flag (`inter_decision.cpp:736`); the warped candidate
injection (`wmEnabled` 0, `wmUseForMvp` 0, `allowWarpedMotion` false,
`initWmSamples` / `wmParamsBridge` / `wmMotionRefinement` not called),
3-way `motion_mode_cdf` emission, warped prediction and a warped
artifact/decode gate are NOT wired; with `enableWarped = 1` the decision
still chooses SIMPLE/OBMC only. Next: P2-13b warped, P2-14 artifact E
(GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16 close.

P2-13b (`2fe6b64`, code at `2fe6b64`) closed the warped gap and landed
artifact D2. l6 (`inter_decision.{h,cpp}`, `inter_emission.{h,cpp}`,
`pipeline.{h,cpp}`, `coding_loop_driver.h`): `InterDecisionInput.enableWarped`
(`inter_decision.h:92`) now runs the reference `wm_level 1` controls
(`enc_mode_config.c:4467-4483`; `inter_decision.cpp:1413-1427`: wmEnabled 1,
wmUseForMvp 1, refineIters 16, refineLevel 0, allowWarpedMotion true,
isMotionModeSwitchable true), computes `motion::amvp::initWmSamples`
(`adaptive_mv_pred.c:1752`; `inter_decision.cpp:1475-1493`) over the
decided-neighbour grid into `wmSampleInfoNum` (the injectors' `num_proj_ref`
source), builds `WmRefineCtx` (`:1494-1528`; P2-8 `wmMotionRefinement` +
`wmParamsBridge` drivers bound through `l16_rdo::makeInjNsDrivers`,
`:1641-1651`), predicts each injected candidate with its motion mode and
recovered AFFINE model (`predictInjected` `:846`, `interPredictCb` `:890`;
the WARPED_CAUSAL and nontranslational-GLOBALMV shear quad is re-derived by
`toL17Wm` `:827` through `getShearParams`), and carries the chosen wm model
+ `numProjRef` on `ClBlk` (`:1918-1931`; `coding_loop_driver.h:287-288`).
`inter_emission.cpp:539-548` calls the landed l7 `writeMotionMode`
(`inter_symbols.cpp:378`, OBMC 2-way `:391`, 3-symbol `motion_mode_cdf`
`:394`) when `plan.isMotionModeSwitchable`; `pipeline::encodeFrameInterQ`
`motionModeLevel` 2 sets `allowWarpedMotion` (`pipeline.cpp:2903`, `:2965`).
No l8 source change in P2-13b: the 89-bit / 12-byte allow=1 header, the
`allow_warped_motion` bit after `reference_mode` (`bitstream.cpp:570`) and
the SPS `enable_warped_motion` bit 55 (`:176`) landed in P2-13a. l19
`inter_prediction_adapter.cpp:59-170` adds the WARPED_CAUSAL arm (`wm0` from
`blk->wm[0]`, `getShearParams` when `wmtype > Translation`, l17
`interPrediction` with `motionMode = 2`); `forced_inter_driver.cpp:567`
`encodeSearchedInterWarpedFrame` + `rotSample` `:552` build artifact D2.
`src/l19_encoder/tests/test_p2_13b_warped_artifact.cpp` (new, 1 case, :62);
`test_p2_13_motion_mode.cpp` gains the dtrace4 replay (:466) and the
warped-toggle discriminator (:575). `tools/golden_gen/main_rdo.c`
140,355 -> 147,103 B / 2,669 -> 2,800 lines appends `dt4_emit` :2112 and
`emit_inter_grid_warped_decision` :2173 at :2101-2229 (after the P2-13a
`dtrace3` block; before the Section 15 banner :2349) and calls it :2915.
Artifact D2 row and `dtrace4` table below.

P2-14a (`b19692f`, code at `b19692f`) landed frame-level global motion
estimation + GLOBALMV emission and artifact E. l5
`src/l5_motion/global_motion.cpp:23-29`: `convertToParams` now uses
`floor(x + 0.5)` for the translation and affine terms (reference
`global_motion.c:38-45`); negative half-values floor like the reference.
l6 `src/l6_pipeline/global_me.{h,cpp}` (new; 110 + 345 lines): `GmControls`,
`GmMeView`, `GmResult`, `setGmControlsLevel4` (`global_me.cpp:159`; enabled,
TRANSLATION..ROTZOOM, skip_identity 1, bypass_based_on_me 1, 5 refinement
steps, GM_FULL, chess_rfn 1, rfn_early_exit 1, MV_8x8), `estimateGlobalMotion`
(`:205`; frame-average ME SAD level from `totalMeSad / (width*height)` with
thresholds 1/5/10, `bypass_based_on_me` over `performGmDetection`'s
`rc_me_allow_gm`, MV_8x8 `correspondenceFromMvs` `:83`, l17
`svtAomRansac` / `convertToParams` / `upscaleWmParams` / `gmGetParamsCost` /
`warpError` + `refineIntegerizedParam` / `getShearParams` /
`isEnoughErroradvantage`) and `setGlobalMotionField` (`:175`; TRANSLATION
`convert_to_trans_prec * 8192` + the AV1 spec wmmat[0]/[1] swap,
`md_config_process.c:37`). Named module deviation: the estimator lives in
l6 (not l5) because it consumes l17 ransac/warpError/gmGetParamsCost
(`global_me.h:10-16`); CORNERS correspondence and the non-MV_8x8 levels are
not wired (CORNERS needs the unported fast9 detector,
`third_party/SVT-AV1/third_party/fastfeat/fast_9.c`).
`inter_decision.{h,cpp}`: new input
`enableGm` / `gmRefY` / `gmRefStrideY` (`inter_decision.h:93-103`; gmRefY is
the reference source frame, distinct from refY = frame 0 recon used for
prediction), `runMeB64` sets `mePcs.gmEnabled` (`:1229-1232`),
`decideInterGrid2x2` runs `estimateGlobalMotion` once after the b64 ME and
before the leaves (`:2301-2338`); `InterGridDecision` returns
gmApplied/gmWmtype/gmWmmat/gmEstWmtype/gmEstWmmat/gmCorrespondences/gmRefSad
(`inter_decision.h:219-225`); `runInjection` fills `gmMd[1]` (LAST),
`gmWmtype[1]`, `icPcs.gm_wmtype[1]` and `nsCtrls.gmTypeRf0` (`:1464-1472`);
`gmSkipIdentity` stays true (`:1570`; gm_level 4 skip_identity 1);
`predictInjected` applies the shear quad for nontranslational GLOBALMV as
well as WARPED_CAUSAL (`:879-884`); `fl.gm_type_rf0` is set for the fast cost
(`:1816`). l8 `bitstream.{h,cpp}`: `InterFrameHeaderParams` gains
`gmWmtype[8]` / `gmWmmat[8][6]` (`bitstream.h:268-269`);
`writeInterFrameHeaderParams` fills `pcs.global_motion[LAST..ALTREF]`
(`bitstream.cpp:583-592`, `entropy_coding.c:3064-3097`), and V5/V6 pass the
arrays (`:617-629`); zero defaults keep every pre-P2-14 header
byte-identical (no header length change). l19 `forced_inter_driver.{h,cpp}`:
`fillHashBlocks` (`:705`), `encodeSearchedInterGmFrame` (`:724`) - frame 0 =
keyframe walk over the 8x8-block hash texture; frame 1 source = the hash
source shifted right 4 / down 2 luma px (2 / 1 chroma), edge-clamped;
`enableGm = 1` and `gmRefY` = frame 0 source; oracle plus header GM LAST
TRANSLATION in `InterFrameHeaderParams` (`:847-848`); `assembleTwoFrameTUv6`.
New tests: `src/l5_motion/tests/test_motion.cpp:830` (convertToParams
negative floor), `src/l6_pipeline/tests/test_p2_14a_gm.cpp` (2 cases: dtrace5
replay :201, GM toggle :313), `src/l19_encoder/tests/test_p2_14a_gm_artifact.cpp`
(1 case, :91). `tools/golden_gen/main_rdo.c` 147,103 -> 153,075 B / 2,800 ->
2,918 lines appends `dt5_emit` :2242 and `emit_inter_grid_gm_decision` :2299
at :2231-2347 (after the P2-13b rows; before Section 15 banner :2349) and
calls it :2916. Artifact E row, `dtrace5` table and GM-header mutation table
below.

P2-14b (`47a36bb`, code at `47a36bb`) landed ROTZOOM global motion +
shear-quad GLOBALMV on the searched 2x2 grid (artifact E2). The P2-14a
record flagged the shear gate in `predictInjected` as wired but unexercised;
the root cause was upstream in the ported l17 `gmGetParamsCost`
(`src/l17_inter/l17_inter_cost.cpp:133`; reference `global_me_cost.c:24-69`):
the earlier "simplified" transcription's local `countPrimitiveRefsubexpfin`
used a fake entropy formula and the wrong alpha/translation shift model with
n = 4096, over-costing ROTZOOM 4x (124,928 vs 31,232). `global_me`'s
skip-identity gate therefore rejected ROTZOOM (ratio 0.4485 < 0.65 but
ratio * paramsCost < 20000 failed), and the 6-degree rotated hash fixture
fell back to a translation model. The fix is a verbatim transcription of
`recenter_nonneg`, `recenter_finite_nonneg`, `count_primitive_quniform`,
`count_primitive_subexpfin` and `count_primitive_refsubexpfin`
(`entropy_coding.c:2841-2994`; `l17_inter_cost.cpp:45/:56/:65/:73/:98`) plus
`count_signed_primitive_refsubexpfin` (`:125`) with the reference constants
(alpha precision 15; non-translation GM translation terms at
`GM_TRANS_PREC_BITS = 6` -> prec diff 10; TRANSLATION
`GM_TRANS_ONLY_PREC_DIFF + !allowHp`; `n = GM_ALPHA_MAX + 1 = 4097`);
`upscaleWmParams` (`:104-122`) now uses clamp factor
`1 << kGmTransPrecDiff = 1 << 10` (`GM_TRANS_DECODE_FACTOR`, was 16).
`test_p2_14b_gm_cost.cpp:47` pins ROTZOOM 31,232 / AFFINE 40,960 /
TRANSLATION 8,192 / IDENTITY 0 and `:60` pins the upscale clamp (RED 124928
== 31232 / 187392 == 40960 / 47104 == 8192; 2 cases | 1 passed | 1 failed;
GREEN l17 201/201 / 165,833). The l8 packer defect fixed alongside:
`bsf3FrameObuV3WithParams` probed the header length into a 16-byte stack
`scrub` buffer; the 19-byte ROTZOOM V6 header (152 bits: 88-bit V6 base +
ROTZOOM 2-bit type code + alpha2/alpha3 subexpfin + the two translation
terms) overflowed it (the E2 driver crashed 0xC0000409), so `scrub` is now
256 bytes (`bitstream.cpp:671`, covering the maximal 8-ref GM header) and
`test_bitstream.cpp:1427` pins the 19-byte header bytes `30 e0 20 00 00 43
64 00 00 00 fe d7 ff af cf d5 ff af 80` and the 50-byte two-frame TU.
l19 `inter_prediction_adapter.cpp:59-83` extends the warp arm to
`WARPED_CAUSAL (2) OR (wmtype > TRANSLATION and mode 15 GLOBALMV)` and
carries `motionMode` from `block_mi.motion_mode` (`:72`, `:166`); the frame's
header GM model rides on `ClBlk.wm[0]` and the shear quad is re-derived by
`getShearParams` (`:83`). l19 `forced_inter_driver.{h,cpp}` adds
`encodeSearchedInterGmRotFrame` (`forced_inter_driver.cpp:873`; declared
`forced_inter_driver.h:232`; hash keyframe F0 + F1 source rotated 6 degrees
about (32,32) bilinear + `enableGm = 1` + oracle + `assembleTwoFrameTUv6`).
`tools/golden_gen/main_rdo.c` 153,075 -> 159,894 B / 2,918 -> 3,049 lines
(+131) appends `dt6_emit` :2363 and `emit_inter_grid_gm_rot_decision` :2420
at :2349-2477 (after the P2-14a `dtrace5` block; before the Section 15 banner
now at :2478-2479) and calls it :3047. Artifact E2 row, `gmrot`/`dtrace6`
tables and mutation tables below. Named deviation: AFFINE and the
gm_level 5 / CORNERS / fast9 correspondence modes remain unwired; ROTZOOM is
the only non-translation model exercised end to end.

P2-15a (`51e0ab7`, code at `51e0ab7`) landed the interpolation filter search
(MDS0 IFS) and artifact F1. l8 `bitstream.{h,cpp}`: `bsf3SequenceHeader` /
`writeSequenceHeaderObuV3` gain `enableInterintraCompound` +
`enableDualFilter` (`bitstream.cpp:159-178`, `:399-412`; SPS payload byte 6
0x98 -> 0x9c, byte 7 0x30 -> 0xb0; defaults 0 keep every pre-P2-15 SPS
byte-identical); `InterFrameHeaderParams` gains `interpolationFilter` /
`enableInterintraCompound` / `enableDualFilter` (`bitstream.h:272-279`);
`writeInterFrameHeaderParams` fills `pcs.frm_hdr.interpolation_filter`
(`bitstream.cpp:569`) and the SPS flags (`:512`/`:515`); V5/V6
(`:623`/`:632`), `bsf3EncodeSpsV3` (`:643`) and `assembleTwoFrameTUv6`
(`:816`) forward them. New `test_bitstream.cpp:1479` pins the switchable V6
header 11 bytes `30 e0 20 00 00 6d 90 00 00 02 00` (the is-switchable bit
replaces the 2-bit literal, so the literal walk is 2 bits shorter; base 88
bits + 7 identity GM bits), the SPS payloads `00 00 00 02 af ff 98 30 21`
-> `... 9c 30 21` (inter-intra) / `... 98 b0 21` (dual), and the 42-byte
two-frame TU with the switchable header at byte 28; l8 43/43 / 7,246.
l6 `inter_decision.{h,cpp}`: `InterDecisionInput.enableIfs`
(`inter_decision.h:110`), `InterDecisionCand.interpFilters` (`:146`);
`enableIfs = 1` sets the header SWITCHABLE + `IFS_MDS0`
(`applyMotionModeHeader` `:758-765`; `wirePrediction` `:676`/`:690`/`:723`),
the l17 `interpolation_filter_search` runs inside `interPuPredictionAv1`,
and the selected pack is written back `blockMi.interpFilters` ->
`inj.interpFilters` (`predictInjected` `:917`) -> `fastCand[ci].interp_filters`
(`:932`) -> trace/grid/ClBlk (`buildTrace` `:1930`); `fillInterCostCtx`
charges the switchable rate (`c.ifs_level = s.ifsLevel`, `:784`). Two
missing surfaces the first probe surfaced (SIGSEGV in
`svt_aom_inter_fast_cost`) and landed here: 8-bit `y_dequant_qtx` rows
(`prepareDecisionState` `:376`/`:811-813`, `predC.yDequantQtx` `:669`; l17
`modelRdForSb` reads `[baseQIdx][1]`), and `icXd.mi` = the current cell slot
`&l16Grid[miRow*16+miCol]` (`:1121`) because
`svt_aom_get_pred_context_switchable_interp` indexes `mi[-1]` /
`mi[-miStride]`. New `tests/test_p2_15_ifs.cpp` (2 cases / 265 assertions:
`:192` dtrace7 replay, `:279` toggle); l6 384/384 / 554,731. l6 emission
`inter_emission.{h,cpp}` + `pipeline.{h,cpp}`: `InterSearchedLeafPlan` fields
(`inter_emission.h:112-115`), `fillSearchedLeafCarriers` (`:156`),
`writeSearchedInterGridLeaf` `writeMbInterpFilter` after the motion-mode /
compound group (`:553`), `encodeFrameInterQ` trailing `int ifsLevel = 0`
(`pipeline.h:339`; `pipeline.cpp:2545`, assert `:2560`, plan fields
`:2976-2980`). l19 `forced_inter_driver.{h,cpp}`:
`encodeSearchedInterIfsFrame` (`forced_inter_driver.cpp:1026`; declared
`forced_inter_driver.h:261`), new `tests/test_p2_15_ifs_artifact.cpp` (1 case
/ 292 assertions), l19 27/27 / 83,614. G2 `tools/golden_gen/main_rdo.c`
159,894 -> 169,183 B / 3,049 -> 3,234 lines (+185) appends `dt7_emit` :2543
and `emit_inter_grid_ifs_decision` :2607 at :2487-2661 (after the P2-14b
`dtrace6` rows; before the Section 15 banner now at :2663; called :3232) and
captures the real `switchable_interp_fac_bits` table before the 777 sentinel
(`:368`, `:1721`) and restores it around the rows (`:2612-2613`), then
re-poisons `[0][0] = 777` (`:2659-2660`). Artifact F1, the `dtrace7` table
and the mutation rows are below. Named deviations: IFS only for the
single-ref LAST 2x2-of-32x32 8-bit 4:2:0 cell; `enable_dual_filter = 0` (one
filter symbol per leaf, single-direction sets only); header filter only 0 or
4; F1 keeps `enable_interintra_compound = 0`. P2-15b (inter-intra) NOT
landed: the investigation corrected the earlier brief - inter-intra is not
signalable on a 64x64 leaf (reference `svt_aom_is_interintra_allowed` at
`entropy_coding.c:4923-4928` requires `svt_aom_is_interintra_allowed_bsize`
= `bsize >= BLOCK_8X8 && bsize <= BLOCK_32X32`, `mode_decision.h:142-147`;
ported twin `isInterIntraAllowedBsize` at
`src/l16_rdo/rate_est.cpp:1033-1035`; `getIiMask(BLOCK_64X64, 0) == nullptr`
pinned at `src/l17_inter/tests/test_enc_prediction.cpp:1189`; `intrapred_buf`
is 32*32 per mode, `md_process.c:366`). F2 must be a top-left 32x32 leaf;
`is_interintra_wedge_used(BLOCK_32X32)` is true
(`wedge_params_lookup[BLOCK_32X32].bits = 4`, `inter_prediction.c:2011`), so
a non-wedge 32x32 inter-intra block still emits the `wedge_interintra` flag
(value 0); the wedge mask/index path is the only avoidable part, and the
wedge-arm G2 row + wedge mask family remain named gaps. Blueprint: l7 3
default CDFs + `writeInterIntraBlock`; l6 ii
injection/prediction/`intrapredBuf` 128/emission/`iiEnabled` top-left-only;
l19 adapter `combineInterintra`; `dtrace8`; artifact
`structural_inter_search64_interintra.obu`; `-InterSearchII 64`.

P2-15b (`e75d75b`, code at `e75d75b`) landed inter-intra on the top-left
32x32 leaf and artifact F2. l7 `inter_symbols.{h,cpp}`: 3 mechanical extracts
of `cabac_context_model.c:375-391` -> `inter_interintra_cdfs_default.inc`
(4 lines / 290 B), `inter_interintra_mode_cdfs_default.inc` (7 / 378) and
`inter_wedge_interintra_cdfs_default.inc` (7 / 649); the `InterFc` families
`interintra_cdf` / `interintra_mode_cdf` / `wedge_interintra_cdf`
(`inter_symbols.h:267-269`; copied in `initDefaultInterFrameContext` at
`inter_symbols.cpp:148-151`); the `InterMbMi` II fields (`inter_symbols.h:237-240`);
and `writeInterIntraBlock` (`inter_symbols.cpp:1189`; declared
`inter_symbols.h:498`) mirroring `entropy_coding.c:5241-5269` (gate bsize
8x8..32x32, mode NEARESTMV..NEWMV, rf0 > INTRA, rf1 <= INTRA; flag 2, mode 4,
wedge flag 2, wedge index 16); l7 103/103 / 97,676. l6
`inter_decision.{h,cpp}`: `InterDecisionInput.enableInterintra`
(`inter_decision.h:121`) sets the SPS `enable_interintra_compound` bit
(`inter_decision.cpp:843-845`); the TL leaf gets `iiEnabled` / `interIntraCfg`
+ `InterIntraSearchCtx` + `inter::initIiMasks()` (`:1541-1560`);
`fillIiIntraBuffers` (`:546`) builds the four luma predictors with
`intra::buildIntraPredictors` at the origin, where every neighbour is
unavailable: DC 128, V 127, H 129, SMOOTH from above 127 / left 129 / corner
128 (`enc_intra_prediction.c:86-225`, AV1 spec 7.11.2.2) - a deliberate
deviation from the briefed constant 128 (constant 128 is exact only for DC;
the real unavailable-edge defaults keep the l6 search and the l19/decoder
prediction exact for all four INTERINTRA_MODES; the chroma `predictIntra`
callback does the same for 16x16 planes). `makeInjNsDrivers` now runs when
`iiOn || (obmcOn && ov != 0) || warpedOn` (`:1857`), because the TL leaf has
`ov = 0` and the old `(obmcOn && ov != 0)` gate never bound the II callback;
the builder binds only non-null carriers, so pre-P2-15b cells keep their
exact driver set. `interFastCostCb` projects the II fields (`:1105-1110`);
`inter_rate_bridge.cpp:97-99` copies the real II CDFs. l6 emission:
`InterSearchedLeafPlan` II fields (`inter_emission.h:120-124`),
`mb.ref_frame[1] = INTRA_FRAME` (`:158`), `writeInterIntraBlock` after the MV
suffix and before the motion-mode block (`:545`), `encodeFrameInterQ` trailing
`int interintraLevel = 0` (`pipeline.h:340`; `pipeline.cpp:2545`, assert
`:2563`, plan `:2990`). New `tests/test_p2_15_ii.cpp` (2 cases / 299
assertions: `:178` dtrace8 replay on the blended-CS4 fixture
`s1'(x,y) = (shifted + 128 + 1) >> 1`, `:241` enableInterintra=0 toggle);
l6 386/386 / 555,030. l19 `inter_prediction_adapter.cpp:627-653`: the II arm
runs after the plain single-ref prediction and combines with the top-left
intra predictor per component mask through `inter::combineInterintra`
(`inter_prediction.c:2479-2509`), not a hand blend; only mode DC is emitted.
`encodeSearchedInterIiFrame` (`forced_inter_driver.cpp:1180`; declared
`forced_inter_driver.h:295`); new `tests/test_p2_15b_ii_artifact.cpp` (1 case
/ 413 assertions); l19 28/28 / 84,027. The P2-15a blueprint's `intrapredBuf`
128 shorthand is superseded by the real unavailable-edge defaults above. G2
`tools/golden_gen/main_rdo.c` 169,183 -> 176,433 B / 3,234 -> 3,374 lines
(+140) appends `dt8_emit` :2683 and `emit_inter_grid_ii_decision` :2745 at
:2663-2800 (after the P2-15a `dtrace7` rows; before the Section 15 banner now
at :2801-2802; called :3372; anchors at `e75d75b`). Artifact F2, the
`dtrace8` table and the mutation rows are below. Named deviations:
inter-intra is wired for the top-left 32x32 leaf only (TR/BL/BR have no II
candidates and still emit session flag 0 - they need current-frame
reconstructed neighbour arrays the l6 decision state does not carry);
non-wedge only (`wedgeModeSq/Nsq = 0`, `use_wedge_interintra = 0`; the wedge
mask family + wedge-arm G2 row remain gaps); single-ref LAST, 8-bit 4:2:0,
EIGHTTAP_REGULAR, 64x64 one tile, no hbd/IFS+II combination.

RED / MUTATIONS / GM-HEADER MUTATIONS (P2-13b, P2-14a, P2-14b, P2-15a and
P2-15b; all probes applied then reverted, final tree green):

| probe | mutation | measured effect |
| --- | --- | --- |
| P2-13b RED | `warpedOn = false` (captured before restoring the wiring) | l6 dtrace4 `CHECK(t.numCands == r.numCands)` 4 == 6 (leaf 1); `CHECK(ac.numProjRef == ec.npr)` 0 == 1; `CHECK(ac.motionMode == ec.mm)` 1 == 2; `CHECK(ac.fastCost == r.costs[c])` 384369209 == 384368482; 2 failed cases / 98 failed assertions (367 total); l19 artifact D2 `REQUIRE(tuSize > 0)` 0 > 0 |
| P2-13b M1 | emitted motion_mode WARPED -> OBMC (`plan.motionMode` 2 -> 1) | TU differs 70 bytes (first at byte 231); ffmpeg decodes 12,288 B; F1 1,298/6,144 differ (first Y offset 35) vs committed recon |
| P2-13b M2 | wm-params mutation (`fillClBlk` `wm[0].wmmat[0] += 4096` for WARPED) | TU differs 72 bytes; mutated recon 512/6,144 differ (first at 32); decoded F1 448/6,144 differ (first at 32) |
| P2-13b M3 | header `allow_warped_motion = 0` (SPS warped bit kept) | libdav1d "Invalid data found when processing input"; only frame 0 decoded (6,144 B); frame 1 dropped |
| P2-14a RED | l5 `convertToParams` negative floor | 4 of 6 assertions failed: `model[0]` -261120 == -262144; `model[1]` -31744 == -32768; `model[3]`/`model[4]` -64 == -66; GREEN l5 221/221 / 102,080 |
| P2-14a M1 | `setGmControlsLevel4` `enabled = 0` | l6 P2-14a 2 cases failed / 49 failed assertions of 272 (`gmApplied` 0 == 1; `gmWmmat` 0 == -131072; luma and MV divergences); l19 artifact E `REQUIRE(tuSize > 0)` 0 > 0 |
| P2-14a M2 | wmmat[0]/[1] swap removed in `setGlobalMotionField` | l6 2 cases failed / 37 failed assertions of 312 (`gmWmmat` -262144 == -131072 and -131072 == -262144; GLOBALMV mv -2031632 == -983072; luma 32854320 == 3073904); l19 `REQUIRE(tuSize > 0)` 0 > 0 |
| P2-14b RED | l17 `gmGetParamsCost` / `upscaleWmParams` before the verbatim transcription | `test_p2_14b_gm_cost.cpp:54-57`: ROTZOOM `124928 == 31232`; AFFINE `187392 == 40960`; TRANSLATION `47104 == 8192`; 2 cases | 1 passed | 1 failed; GREEN ROTZOOM 31,232 / AFFINE 40,960 / TRANSLATION 8,192 / IDENTITY 0; l17 201/201 / 165,833 |
| P2-14b M5 | source: `set_global_motion_field` applies the TRANSLATION swap to ROTZOOM too | l6 fails: field `wmmat[0]` 229,376 == -221,184; GLOBALMV MV -2,621,400 == 1,048,561; luma 105,458,896 == 1,675,360; cost 13,499,007,679 == 214,715,071 |
| P2-14b M6 | source: the decision shear gate drops its `wmtype > TRANSLATION` arm (only `motionMode == 2` applies the shear quad) | l6 P2-14b 12 assertions fail; TL GLOBALMV luma 2,253,936 == 1,675,360; cost 288,772,799 == 214,715,071 |
| P2-15a RED (l6) | first probe of the IFS path | SIGSEGV inside `svt_aom_inter_fast_cost`, root-caused to the two missing surfaces (`y_dequant_qtx` rows + `icXd.mi` current-cell slot); after both landed the dtrace7 replay passed on first build (proven discriminating by M6) |
| P2-15a RED (l19) | test-first compile before `encodeSearchedInterIfsFrame` existed | C2039 (`'encodeSearchedInterIfsFrame': is not a member of 'l19_encoder'`) / C3861 (identifier not found); the artifact/recon assertions pass on first build after generation and are proven discriminating by M1-M4 |
| P2-15a M1 | source: emission omits `entropy::writeMbInterpFilter` (`inter_emission.cpp:553`) | l19 `REQUIRE` 233 != 234; both decoders drop frame 1 (output 6,144 B = F0 only; F0 0/6,144 differing) |
| P2-15a M2 | source: header `interpolationFilter` forced 0/EIGHTTAP_REGULAR while the tile carries switchable symbols | l19 4 byte assertions fail; both decoders drop frame 1 (output 6,144 B = F0 only) |
| P2-15a M3 | source: emission forces the filter symbol to 0/EIGHTTAP_REGULAR while the encoder predicts the decided SMOOTH pack | l19 52 byte assertions fail (TU differs; driver recon still equals the committed raw); ffmpeg decodes the mutated stream to 12,288 B with F1 1,297/6,144 bytes differing from the committed raw (F0 0/6,144) |
| P2-15a M4 | source: driver `in.enableIfs = 0` (decision IFS off, header still SWITCHABLE) | oracle rejects (no 65537 pack) -> l19 `REQUIRE(tuSize > 0)` fails |
| P2-15a M6 | source: `fillInterCostCtx` `ifs_level = 0` (switchable rate dropped) | l6 2/2 cases fail, 15/265 assertions (e.g. 15,154,838 == 15,162,044; 1,479,942 == 1,578,508) |
| P2-15a M7 | source: SPS `enable_interintra_compound` forced 0 | l8 1 failed assertion |
| P2-15a M8 | source: frame-header `interpolation_filter` forced regular | l8 8 failed assertions |
| P2-15b RED (l7) | test-first compile before `writeInterIntraBlock` / the II CDF families existed | C3861 `'writeInterIntraBlock': identifier not found` + C2039 `'interintra_cdf'` / `'interintra_mode_cdf'` / `'wedge_interintra_cdf'` are not members of `entropy::InterFc` |
| P2-15b RED (l19) | test-first artifact read before `encodeSearchedInterIiFrame` / F2 existed | `REQUIRE(readFileBytes("src/l8_bitstream/tests/goldens/structural_inter_search64_interintra.obu"))` false |
| P2-15b M1 | source: `writeInterIntraBlock` forces `is_interintra_used` 0 | l19 `REQUIRE(tuSize == artifact.size())` fails; mutated stream 332 B (vs 333); ffmpeg decodes 12,288 B, F1 1,536/12,288 differ (first at 6,144 = F1.Y start) |
| P2-15b M2 | source: driver SPS `enable_interintra_compound` forced 0 | l19 TU byte compare fails; mutated stream 333 B; libdav1d "Invalid data found when processing input", output 6,144 B = F0 only |
| P2-15b M3 | source: `fillIiIntraBuffers` intrapred 128 -> value change (`iiIntraBuf[j][0] ^= 1`) | l6 dtrace8 replay fails; TL II candidate luma 13,872 vs 13,808 and fast cost 2,527,390 vs 2,519,198 (also the chosen-cost check) |
| P2-15b M4 | source: l19 adapter II blend arm disabled | l19 `REQUIRE(tuSize == artifact.size())` fails; mutated stream 350 B; ffmpeg 12,288 B, F1 1,536/12,288 differ (first at 6,144) |

Artifact E GM-header byte mutations (temp copies, libdav1d; F0 0 differing in
all; live re-run at this docs pass; first positions are in the 12,288 B raw,
i.e. 6144 + F1 offset; GM header bytes are 927..940: base
`30 E0 20 00 00 43 64 00 00 00` then `DD FD F0 00`):

| byte ^ mask | result |
| --- | --- |
| 938 ^ 0x40 | F1 3,536/6,144 differ, first at 6,272 (F1 offset 128); libaom agrees (3,536, first 6,272) |
| 938 ^ 0x20 | F1 5,792/6,144 differ, first at 6,144 |
| 939 ^ 0x10 | F1 5,984/6,144 differ, first at 6,144 |
| 939 ^ 0x40 | F1 4,156/6,144 differ, first at 6,148 |
| 937 ^ 0x10 (translation wmtype bit) | frame 1 dropped: dav1d 6,144 B; libaom "zero_bit out of range: 1" (6,144 B) |
| 937 ^ 0x04 | F1 6,096/6,144 differ, first at 6,144 |

Artifact E2 GM-header byte mutations (temp copies, libdav1d; first positions
are in the 12,288 B raw, i.e. 6144 + F1 offset; E2 GM header bytes are
927..945: base `30 E0 20 00 00 43 64 00 00 00` then `FE D7 FF AF CF D5 FF AF
80`):

| byte ^ mask | result |
| --- | --- |
| 937 ^ 0x40 (ROTZOOM wmtype bit read as TRANSLATION) | ffmpeg decodes only frame 0 (6,144 B; frame 1 dropped); libaom rejects frame 1 (`zero_bit out of range` / failed to read unit 0 type 6) |
| 939 ^ 0x04 (alpha byte) | ffmpeg 6,144 B, frame 1 dropped |
| 943 ^ 0x10 (ROTZOOM translation byte) | ffmpeg 6,144 B, frame 1 dropped |
| 940 ^ 0x20 (alpha byte) | both decoders 12,288 B; F1 4,881/6,144 differ from the committed recon under ffmpeg and under libaom |

Deviations: P2-13b warped cell single-ref LAST, 8-bit 4:2:0,
EIGHTTAP_REGULAR, non-compound; fast-cost warp prediction goes through
`interPuPredictionAv1` (luma); TR (1 sample) and BL/BR (2/3 samples) carry
the reference np=1 `find_affine_int` regularization; wm projection
parameters are the decided ones carried on `ClBlk` (the decoder re-derives
the same model from decoded neighbour MVs: verified 1:1); the 64x64
single-leaf cell (`decideInterBlock64`) has no neighbours -> WARPED not
injected there (ov 0). P2-14a gm_level 4 / MV_8x8 correspondence only
(CORNERS/fast9 and the other MV_* levels not wired); single 64x64 cell,
single-ref LAST, 8-bit 4:2:0, non-compound, motion-mode header flags off;
GLOBALMV chosen at TL only (TR/BL/BR NEARESTMV at the same global MV
dominates GLOBALMV on the zeromv symbol); GLOBALMV with a nontranslational
(ROTZOOM/AFFINE) model goes through the new shear gate in `predictInjected`
but is not exercised by artifact E (translation fixture; ROTZOOM/AFFINE
GLOBALMV decode remains P2-14b); the 12,288 B raw is the first 2-frame recon
raw rather than the 6,144 B frame-1-only shape; the hash keyframe tile is
large (key OBU payload 906 B; TU 1,630 B); the GM estimator lives in l6 (not
l5) because it consumes l17 ransac/warpError/gmGetParamsCost. Combined
warped + non-identity GM is not exercised: the emitter hardcodes
`writeMotionMode`'s `gm_type_rf0` to identity (`inter_emission.cpp:547`),
while the decision fast cost reads the real `fl.gm_type_rf0`
(`inter_decision.cpp:1816`); D2 has GM identity and E has motion-mode flags
off. Next: P2-14b (ROTZOOM/AFFINE GLOBALMV prediction + decode;
GLOBAL_GLOBALMV/compound), P2-15 artifact F (inter-intra + IFS; may carry
wedge-mask extraction/G2 row), P2-16 close.

P2-14b deviations: ROTZOOM is the only non-translation model exercised end
to end; AFFINE and the gm_level 5 / CORNERS / fast9 correspondence modes are
not wired (the no-swap conversion of est == field is pinned by the gmrot row
and the M5 mutation for ROTZOOM). GLOBALMV + ROTZOOM only; GLOBAL_GLOBALMV /
compound / inter-intra stay for later slices. Single-ref LAST, 8-bit 4:2:0,
EIGHTTAP_REGULAR (IFS off), 64x64 q100, one tile; frame 1 source is the
6-degree bilinear rotation of the hash fixture. The P2-14a named limitation
stands: `writeMotionMode` still passes `gm_type_rf0 = IDENTITY`, and E2 has
motion-mode switchable 0 so the symbol is never written; combined
warped/GLOBALMV + motion-mode cells remain unexercised. The E2 global-motion
header is isolated to the V6 writer through
`InterFrameHeaderParams.gmWmtype`/`gmWmmat`; the v3/v4/v5 writers are
unchanged. `bitstream.cpp:669`'s comment says "the E2 ROTZOOM header is
22 bytes -> 176 bits"; the measured header (l8 test and artifact) is 19
bytes / 152 bits (recorded discrepancy in item 22). Next: P2-15 artifact F
(inter-intra + IFS; may carry wedge-mask extraction/G2 row), P2-16 close.

P2-15a deviations: IFS is wired for the single-reference LAST 2x2-of-32x32
8-bit 4:2:0 cell; `enable_dual_filter = 0` (one filter symbol per leaf, dir
0; the single-direction filter sets {0,0},{1,1},{2,2} of
`interpolation_filter_search`; the 9-set dual-filter arm is implemented in
l17 but not exercised by any artifact and the G2 rows keep dual off); the
frame-header `interpolationFilter` is plumbed as a value and only 0 and 4
SWITCHABLE are emitted; the dtrace7 IFS rate relies on the real
`switchable_interp_fac_bits` table (the pre-IFS sentinel 777 for `[0][0]` is
retained for the other emitters); F1 keeps `enable_interintra_compound = 0`.
The F1 fixture's BL/BR NEARESTMV candidates read the flat CS4 region, so they
select REGULAR/SHARP; all four chosen leaves select SMOOTH in both
directions. The inter-intra SPS/header bits are landed and pinned by the l8
test only. P2-15b inter-intra is NOT landed, and the earlier brief's
assumption that inter-intra could be signalled on a 64x64 leaf is corrected:
reference `svt_aom_is_interintra_allowed` (`entropy_coding.c:4923-4928`)
requires `svt_aom_is_interintra_allowed_bsize` (`bsize >= BLOCK_8X8 &&
bsize <= BLOCK_32X32`, `mode_decision.h:142-147`; ported twin
`isInterIntraAllowedBsize`, `src/l16_rdo/rate_est.cpp:1033-1035`);
`getIiMask(BLOCK_64X64, 0) == nullptr`
(`src/l17_inter/tests/test_enc_prediction.cpp:1189`); `intrapred_buf` is
32*32 per mode (`md_process.c:366`). F2 must be a top-left 32x32 leaf;
`is_interintra_wedge_used(BLOCK_32X32)` is true
(`wedge_params_lookup[BLOCK_32X32].bits = 4`, `inter_prediction.c:2011`), so
a non-wedge 32x32 inter-intra block still emits the `wedge_interintra` flag
(value 0); the wedge mask/index path is avoidable and the wedge-arm G2 row +
wedge mask family remain named gaps. Next: P2-15b (top-left 32x32 leaf;
blueprint: l7 3 default CDFs + `writeInterIntraBlock`; l6 ii
injection/prediction/`intrapredBuf` 128/emission/`iiEnabled` top-left-only;
l19 adapter `combineInterintra`; `dtrace8`; artifact
`structural_inter_search64_interintra.obu`; `-InterSearchII 64`), P2-16
close.

- P2-15b deviations and named gaps: inter-intra is wired for the top-left
  32x32 leaf only (artifact-F2 cell); TR/BL/BR inter-intra needs
  current-frame reconstructed neighbour arrays the l6 decision state does
  not carry, so those leaves have no II candidates and still emit session
  flag 0. Non-wedge only (`wedgeModeSq/Nsq = 0`, `use_wedge_interintra = 0`);
  the wedge mask family (`inter_prediction.c` wedge masks, ~700 lines) and
  the wedge-arm G2 row remain the named P2-15b gaps; F2 emits the
  `wedge_interintra` flag 0 and the `wedge_idx` writer path is covered by
  l7 tests only. The l6/l19 top-left intra predictors use the exact AV1
  unavailable-edge
  defaults (DC 128 / V 127 / H 129 / SMOOTH 127-129) instead of the briefed
  constant 128; the emitted cell selects DC, where both agree, and non-DC
  modes are exact at the origin only (any future off-origin II block needs
  real neighbour arrays). II injection runs for the two simple-translation
  candidates of the TL leaf (NEARESTMV and NEWMV); the fixture's blended
  source makes the NEWMV II twin win; the wedge/NEWMV-pred variants and an
  IFS+II combined header are not exercised. Single-ref LAST, 8-bit 4:2:0,
  EIGHTTAP_REGULAR, 64x64 one tile; the II candidate's inter part uses the
  plain single-ref prediction; no hbd arm. TR's chosen NEWMV predicts from
  the TL MV (26,-4); BL/BR choose the inherited NEARESTMV (26,-4); the
  BL/BR NEWMV candidates (16,-28) lose. The P2-15a blueprint's `intrapredBuf`
  128 shorthand is superseded by the exact unavailable-edge defaults above.
  P2 close: see items 25-26 below.

One row per slice, oracle -> port -> rows -> counts:

| Slice / commit(s) | Generator (tools/golden_gen) | Port | Oracle rows / gate lines | Counts / mutations |
| --- | --- | --- | --- | --- |
| P2-1 `4b15189` | new G4c/G4d `golden_p2search` target: `extract_p2search.ps1` (38 verbatim blocks: mcomp.c 18 + mcomp.h 2 + av1me.c 11 + 5 macros + `svt_av1_get_mv_joint` + `MvJointType` enum), `p2search_shims.h` (verbatim-field carriers + four reference LUTs + `svt_aom_upsampled_pred` bridge), `main_p2search.c` (`svtd_vf`/`svtd_svf`/`svtd_ovf`/`svtd_osvf` deterministic variance shims), `svt_p2search_gen.c`, `expected_p2search.txt`; 16 row families, 615 rows / 53,775 B ASCII+LF (raw stdout 54,390 B) | l5 `src/l5_motion/tests/test_p2search_golden.cpp` skeleton (golden load + LF/row guard; the ports are P2-2/P2-3/P2-4) | golden_p2search initial: 240 helper rows + 169 tree rows (treep 88 / tree 81) + 16 g4c_mdc + 190 g4d | l5 203/203 cases, 69,054 assertions measured GREEN (commit message's 67,043 is the RED-run count; corrected in `bd6bc12`); ctest 20/20 @ 382.59 s; main GATE 442 / 920,805 B diff 0 |
| P2-2 `4d36ac7` | unchanged (the helper rows were already emitted by P2-1) | `src/l5_motion/subpel_tree.{h,cpp}`: the nine mcomp.c helpers; `motion_search.h` `SubpelVarParams` += `vf`/`svf`/`ovf`/`osvf`, `subpelSearchType`, `w`/`h`, `biasFp`, injected `upsampledPredFn`; `SubpelMvLimits`, `UpsampledPredFn`/`ObmcSubpixVarianceFn`, `MvCostParam::earlyExitTh` | 240 helper rows replayed exactly (g4c_uppred 42, g4c_upsetup 60, g4c_cbf 32, g4c_cb 24, g4c_flc 17, g4c_slc2 16, g4c_flcf 18, g4c_slcf 20, g4c_tlcf 11) | l5 212/212 cases, 88,352 assertions measured (commit message's 192/203 cases and 11 new cases corrected by `bd6bc12` to 9 new replay cases); helper replay 19,298 assertions; M1-M3 killed; ctest 20/20 @ 397.01 s; main GATE diff 0 |
| P2-3 `bbf1b00` | P2-1 files: 256-wide `svtd_src_big` fixture fix (BLOCK_64X128/128X64/128X128) + skip_diag 0..4 sweep; rows 615 -> 665 (treep 88 -> 113, tree 81 -> 106); raw stdout 60,699 B; `expected_p2search.txt` 60,034 B / 665 rows; 16 `g4c_mdc` rows | both trees in `subpel_tree.{h,cpp}` (`SubpelTreeCtx`/`SubpelTreeParams`); l6 `MdSubpelParams.bsize`, `mdSubpelSearch`/`readRefineMeMvs` through `MdSubpelSearchFn`; `src/l6_pipeline/tests/test_md_subpel_tree.cpp` (`mdSubpelTreeBinding`) | all 219 tree rows + all 16 `g4c_mdc` rows through `mdSubpelSearch` + 4 `readRefineMeMvs` rows (the allow_hp == 0, unclipped fullpel-MV subset of the 16; no separate golden rows) | l5 213/213 cases / 91,884 assertions; pipeline 362/362 / 551,583; ctest 20/20 @ 406.67 s; main GATE diff 0; S1 (skip_diag) and F (forced_stop) killed; S2 survivor named |
| P2-4 `bd6bc12` | unchanged: `expected_p2search.txt` 665 rows / 60,034 B (two runs byte-identical, verified at P2-3) | `subpel_tree.{h,cpp}` av1me.c OBMC surface: `obmcSearchStepTable`, `upsampledObmcPrefError`, `upsampledSetupObmcCenterError`, `findBestObmcSubPixelTreeUp` + `ObmcSubpelTreeParams` (`setupObmcCenterError` reused from A3M; `block_size_wide/high` local tables) | 190 g4d rows replayed on first build: g4d_step 12, g4d_obmcpref 36, g4d_obmcsetup 48, g4d_obmc 94 | l5 217/217 cases / 100,800 assertions; pipeline 362/362 / 551,583; ctest 20/20 @ 398.00 s; main GATE diff 0; S/L/C killed; `single_motion_search` OBMC arm not wired (P2-8) |
| P2-5 `57d1dd9` | no new golden rows (GM surface is a transcription oracle; `golden_p2search` unchanged 665 / 60,034 B) | `src/l5_motion/me_drivers.{h,cpp}`: `motionEstimationB64` + `performGmDetection`; `PcsCtx` += `rcMeAllowGm`/`gmEnabled`; `MeCtx` += `tfMeExitTh`/`tfUsePred64x64OnlyTh`; `motion_search.{h,cpp}` exports `mvxt`/`mvyt` + `coefficients.c:291-310` conversion tables | transcription oracle: 66 GM assertions over the 480p 64-PU (8x8 -> 16x16 -> 32x32) and >480p 16-PU (16x16 -> 32x32) walks + 1,128 ME-entry assertions | l5 220/220 cases / 102,074 assertions; ctest 20/20 @ 390.39 s; main GATE diff 0; 13 mutations killed; equivalences named |
| P2-6 `87ab7cf` | G2 `golden_rdo`: four inter CONFIG forks in `rdo_shims.h` (`CONFIG_ENABLE_OBMC`/`_INTER_COMPOUND`/`_INTER_INTRA`/`_WARP`) 0 -> 1; `extract_rdo.ps1` adds `get_interinter_wedge_bits` (+6 `svt_rdo_gen.c` lines); 20 inter CDF families in the shim FRAME_CONTEXT (appended LCG draws at the END of `fill_fc_lcg`); `emit_estimate_syntax_rate_inter` in `main_rdo.c` (4 is_i_slice=false cases; init + 29 shared + 20 inter spans = 50 rows/case); `expected_rdo.txt` 371,537 -> 579,777 B / 5,111 -> 5,311 (+200 = 4 x 50; prefix byte-identical) | `src/l16_rdo/rate_est.{h,cpp}` (inter dimensions, 20 inter fac-bit families on `MdRateEstimationContext`, 20 inter CDF families on `FcSyntaxCdfs`, `estimateSyntaxRate(is_i_slice)`, `!is_i_slice` block md_rate_estimation.c:270-363, `getInterinterWedgeBits`); `md_inject.{h,cpp}` `initFrameRateTables` + `FrameRateTableIn` + `NmvRateCtx`; `pipeline.cpp` `initRdliteFrameCtx` call site (5 lines) | golden sr_inter 4 cases / 200 assertions; exempt-cell pin; `initFrameRateTables` 27 assertions; 4 exempt cells pinned divergent (`sr_inter_swi[0]`, `sr_inter_mm[0]`, `sr_inter_fi[0]`, `sr_inter_ib[0]`) | l16_rdo 338/338 cases / 6,922,191 assertions; l5 220/220 / 102,074; pipeline 362/362 / 551,583; ctest 20/20 @ 388.65 s; main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B; 3 mutations killed; P2-7 not landed |
| P2-7a `44f9823` | G2 `golden_rdo`: 8 new source-file map entries in `extract_rdo.ps1` + 52 verbatim blocks (26 `entropy_coding.c` context getters + 26 supporting predicate/plumbing blocks) appended to `svt_rdo_gen.c` (+1,435 lines; pre-P2-7 prefix byte-identical); `rdo_shims.h` P2-7 reference-named carrier shims (BlockModeInfo/MbModeInfo/MacroBlockD, BlockGeom/BlkStruct, ModeDecisionContext, ModeDecisionCandidate/Buffer, SeqHeader/OrderHintInfo/FrameHeader, Mv union/CandidateMv, RefList, RDCOST/MV_COST_WEIGHT, IfsLevel); `main_rdo.c` Section 10 `emit_inter_ctx`: `ic_ctx` 361 rows (18-state above/left cross x 29 context/count values) + `ic_cidx` 12 rows (12 context/count values); `expected_rdo.txt` 579,777 -> 605,734 B / 5,311 -> 5,684 (+373; prefix byte-identical). NOTE: the commit also carries the P2-7b EXTRACTION scaffolding in rdo_shims.h / extract_rdo.ps1 / svt_rdo_gen.c (18 rd_cost.c/product_coding_loop.c/etc. blocks; NO P2-7b rows, NO P2-7b port, no Section 11 in main_rdo.c). | `src/l16_rdo/inter_ctx.{h,cpp}` (222+492 lines): the pred-context family over `InterBlockMi`/`InterCtxXd`/`InterSeqHeader` carriers + the predicates; l7 twins cannot link into l16 (l7-l13 duplication precedent); `InterCtxXd::refMvCount` field added, populated only by P2-7b | golden `ic_ctx` 1 case covering BOTH `ic_ctx` (361 x 29 values) and `ic_cidx` (12 x 12 values); 8 `test_inter_ctx` cases (masked-compound/wedge bsize x type domain, ref-frame predicates, interp extract, relative dist, mode_context_analyzer, comp_index, switchable interp, single-edge/no-edge defaults) | l16_rdo 347/347 cases / 6,935,948 assertions (9 new cases = 1 golden `ic_ctx` + 8 `test_inter_ctx`); RED: pre-port C1083 `inter_ctx.cpp` absent; behavioral `REQUIRE(t.size() == 31)` got 0; first port build C2065 x5 (NEWMV_CTX_MASK/REFMV_OFFSET/REFMV_CTX_MASK); ctest 20/20 @ 372.03 s clean re-run (message quotes 372.86 s in-flight); main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B |
| P2-7b `5b0cf6a` | G2 `golden_rdo` (extract/shim scaffolding from P2-7a; no new extract edits): `main_rdo.c` Section 11 `emit_inter_cost` emits `icf_cost` 99 (33 profiles x approx 0/1/2; full + light + refbits), `icf_reftype` 112 (28 ref types x 4 neighbor pairs), `icf_swrate` 240, `icf_comprate` 320 (5 ref pairs x 8 variants x jnt x hint x state pair); tables `fill_fc_lcg("RDO6")` -> `estimate_syntax_rate(is_i_slice=false)` -> `estimate_mv_rate`; P2-6 layout-UB cells pinned on BOTH sides (777 / 888 / 900000); `expected_rdo.txt` 605,734 -> 648,468 B / 5,684 -> 6,455 (+771; 605,734 prefix byte-identical and hence 579,777 too) | `src/l16_rdo/inter_cost.{h,cpp}` (147+583 lines; `av1_rdo` CMakeLists adds `inter_cost.cpp`): the six cost functions + pcs predicates over `InterCostCtx`/`InterCostPcs`/`InterCostCand`/`InterCostCandBuf`; no `inter_ctx` source change in `5b0cf6a` (`haveNearmvInInterMode` and `InterCtxXd::refMvCount` landed in P2-7a's header; P2-7b adds the 25-mode oracle test and is the only writer of `refMvCount`); landed twins reused (`isInterintraAllowed`, `haveNewmvInInterMode`, `av1RefFrameType`, `av1SetRefFrame`, `av1DrlCtx`, `mvBitCost`, `isCompRefAllowed`, `estimateSyntaxRate`/`estimateMvRate`, `ebSizeGroupLookup`) | golden `icf_cost`/`icf_reftype`/`icf_swrate`/`icf_comprate` 4 cases + 3 independent transcription oracles (`haveNearmvInInterMode` over 25 modes; `is_nontrans_global_motion` + `is_interp_needed_md` over 4 bsize x 25 modes x 7x9 refs x 3 gm x 3 motion modes; `motion_mode_allowed` over 5 bsize x 5 modes x 4 rf1 x switchable x force_integer x allow_warped x 3 numProjRef x overlappable x 3 gm types) | l16_rdo 354/354 cases / 7,066,098 assertions (7 new cases: 4 golden + 3 oracle); RED: C1083 `inter_cost.cpp` absent; behavioral 4/4 icf cases missing (0==99/112/240/320); first fixture red `icf_cost` case 6 out[0] 638280305569 want 5278625 = fixture-only (port `NmvRateCtx` not zero-init; reference mv_cost clamp indexes one past the row onto adjacent `nmv_costs_hp[0][0]`; fixed by zeroing mv in the fixture; profile 3 exercises the boundary); 13/13 mutations killed (MV_COST_WEIGHT 108->109, NEWMV drl bound, refMvCount gate, switchable table +1, inter_compound_mode offset, dual-filter max_dir, comp group idx index, approx<2 gate, MIN/MAX swap, skip_mode_allowed short-circuit, inter-intra CONFIG gate, motion-mode table index, single-ref p4 bit3); ctest 20/20 @ 373.21 s; main GATE diff 0; golden_p2search unchanged |
| P2-8a `05d4f99` | G2 `golden_rdo`: `extract_rdo.ps1` appends 10 verbatim blocks (112 -> 122 `Emit-Block` calls; `svt_rdo_gen.c` 3,167 -> 3,418 lines / 145,360 -> 158,668 B, +13,308 B; pre-P2-8 prefix byte-identical) after the P2-7 blocks: `svt_aom_ss_size_lookup`, `get_plane_block_size`, `bsize_curvfit_model_cat_lookup`, `sse_norm_curvfit_model_cat_lookup`, `interp_rgrid_curv`, `interp_dgrid_curv`, `av1_model_rd_curvfit`, `model_rd_with_curvfit`, `svt_aom_sse_c`, `model_rd_for_sb_with_curvfit`; `rdo_shims.h` (42,502 -> 45,236 B) folds `CONFIG_ENABLE_HIGH_BIT_DEPTH` to 0 + `SVT_EFFECTIVE_*` macros, maps rtcd `svt_aom_sse` -> `svt_aom_sse_c`, adds `QuantizationParams`/`FrameHeader.quantization_params`, `Dequants`/`EncodeContext`, `ModeDecisionContext.hbd_md` + `full_lambda_md[2]`; `main_rdo.c` Section 12 `emit_model_rd_curvfit` (78,233 -> 82,337 B) emits 18 `mrc_curv` rows (23 tokens each; 5 square + 7 NSQ shapes, 4 plane-range rows, quantizer 1, zero-SSE row); `expected_rdo.txt` 648,468 -> 650,057 B / 6,455 -> 6,473 (+1,589 B / +18 rows; 648,468-byte prefix byte-identical; live `golden_rdo` at HEAD byte-identical to the committed file) | `src/l17_inter/enc_prediction.{h,cpp}`: `calcTargetWeightedPred` (+ `TargetWeightedPredCtx`, `calcTargetWeightedPredAbove`/`Left` visitors), `modelRdForSbWithCurvfit` (+ `CurvfitSbCtx`), `pickInterintraWedge`; `inter_prediction.{h,cpp}`: `subtractBlockLocal`/`highbdSubtractBlockLocal` + `rdCost` moved to `inter_prediction.h`; `tests/test_p2_8_helpers.cpp` (572 lines); `av1_inter` CMakeLists adds the test; `av1_rdo` public link graph unchanged at P2-8a | `mrc_curv` 18 rows / 38 assertions; transcription fixtures: `calcTargetWeightedPred` 4 grid fixtures / 6 assertions (above+left 16x16, above-only 8x8, left-only 8x8, size gate), `pickInterintraWedge` 7 fixtures / 7 assertions; fixture arrays zero-init (reference writes only planes in `[planeFrom, planeTo]`) | l17_inter 180/180 cases / 164,619 assertions (was 177; re-verified live at HEAD); RED: compile C2039 `CurvfitSbCtx` + C2065, then `mrc_curv case 16: first mismatch at [3] got -1 want 0` (fixture arrays -1 vs generator zero-init, fixed test-side); 4/4 discriminating mutations killed (lambda `*2` -> case 5 rate 0 want 24,706; `calcTargetWeightedPred` srcScale 64*63; `pickInterintraWedge` sign 0 -> 1; `pickWedgeFixedSign` strict-< -> <=) with lambda `+1` recorded as RD tie-insensitive survivor; ctest 20/20 @ 374.40 s (commit-message time); main GATE 442 / 920,805 B diff 0 |
| P2-8b `35a6133` | unchanged: no `tools/golden_gen` file touched; `expected_rdo.txt` 650,057 B / 6,473 lines; `expected_p2search.txt` 665 rows / 60,034 B | `src/l16_rdo/inter_search.{h,cpp}` (261+582 lines) + `tests/test_inter_search.cpp` (1,456 lines): `interIntraSearch`, `wmMotionRefinement`, `singleMotionSearch`, `obmcMotionRefinement`, `wmParamsBridge`, `InjNsDriverCtxt`/`makeInjNsDrivers`; `md_inject.{h,cpp}`: `InjNsDrivers` + `InjNsWalls.drivers`, callbacks at :916/:952/:956/:991 with legacy scalar fallback; `md_slices2.h` `InterInjectedCandidate` += `interpFilters`, `interintraWedgeIndex`; `av1_rdo` links `av1_core av1_transforms av1_motion av1_inter` PUBLIC; `av1_rdo` CMakeLists adds `inter_search.cpp` + `test_inter_search.cpp` | no new golden rows: `interIntraSearch` consumes the P2-8a `mrc_curv` rows; G4c/G4d rows unchanged; transcription oracles: II mode/wedge matrix (12 salts) + SSE/NSQ arm + wedge-mode-1/rmode discriminator, wm loop + bridge, obmc/single_motion_search, InjNs real driver set + legacy fallback | l16_rdo 361/361 cases / 7,066,251 assertions (was 354/354 / 7,066,098; +7 cases / +153 assertions: II 3/65, wm+bridge 2/37, obmc+single 1/26, InjNs 1/25; re-verified live at HEAD); RED: compile C2039 `xd` + C2664 `mvErrCost`, then II/obmc SIGSEGV and wm/INJ fixture-expectation mismatches (all test-side); 8/8 mutations killed (II wedge-mode-1 arm, rmode fold, wm dedup, `!local_warp_valid` continue, obmc gate `>` -> `>=`, refine_level 2/4 arm, :956 wmParams unbound, :916 II unbound); ctest 20/20 @ 374.30 s at `35a6133` (commit-message time); main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B |
| P2-9a `826738b` | G2 `golden_rdo`: `extract_rdo.ps1` adds 4 source-file map entries (`ac_bias.c`, `C_DEFAULT/picture_operators_c.c`, `pic_operators.c`, `common_dsp_rtcd.c`) + 15 verbatim `Emit-Block` calls (121 -> 136 invocations; 122 -> 137 with the helper definition) after the P2-8 blocks: `get_effective_ac_bias`, `svt_aom_satd_c`, `hadamard_col4`/`hadamard_col8` + `svt_aom_hadamard_4x4_c`/`_8x8_c`, `svt_psy_distortion`, `get_svt_psy_full_dist`, `svt_spatial_full_distortion_kernel_c`, `svt_full_distortion_kernel16_bits_c`, `eb_num_pels_log2_lookup`, `model_rd_norm`, `svt_av1_model_rd_from_var_lapndz`, `model_rd_from_sse`, `model_rd_for_sb`; `svt_rdo_gen.c` 3,418 -> 3,862 lines / 158,668 -> 179,061 B (+20,393 B; pre-P2-9 prefix byte-identical); `rdo_shims.h` 45,236 -> 47,170 B (+44 lines: rtcd `_c` maps, `MAX_PLANES`/`TranLow`, `BlockGeom` uv fields, `SliceType`, `EbPictureBufferDesc`, `EbSpatialFullDistType`, `ppcs->enhanced_pic`, pcs slice/temporal fields, `ModeDecisionContext.blk_org_x/y`); `main_rdo.c` Section 13 `emit_model_rd_sb` (82,337 -> 87,938 B) emits 18 `mrd_sb` rows (28 tokens each); `expected_rdo.txt` 650,057 -> 651,517 B / 6,473 -> 6,491 (+1,460 B / +18 rows; 650,057-byte prefix byte-identical; sha256 48AA... -> CF0D...) | `src/l17_inter/enc_prediction.{h,cpp}`: `modelRdForSb` (+ `ModelRdSbCtx`), `getEffectiveAcBias`, `getSvtPsyFullDist` + 8-bit `psyDistortion`, `satd`, `hadamard4x4`/`8x8`, `spatialFullDistortionKernel`, `fullDistortionKernel16Bits`, `isNontransGlobalMotion`, `isInterpNeededMd`, `getSwitchableRate`; `inter_prediction.h`: `ObmcNbMi.refFrame1`; `tests/test_p2_9_model_rd.cpp` (419 lines); `av1_inter` CMakeLists adds the test | `mrd_sb` 18 rows / 74 assertions; psy chain 3 cases, `getSwitchableRate` 1, `isInterpNeededMd` 1 (35 assertions shared); fixture buffers closed-form and identical to `main_rdo.c`; RED: compile C2039 at `test_p2_9_model_rd.cpp(134)` then `REQUIRE(rows == 18)` got 0 | l17_inter 186/186 cases / 164,728 assertions; ctest 20/20 @ 373.19 s at `826738b` (commit-message time); main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B |
| P2-9b `7f1d768` | unchanged: no `tools/golden_gen` file touched; `expected_rdo.txt` 651,517 B / 6,491 lines; `expected_p2search.txt` 665 rows / 60,034 B; IFS selection loop not G2-extracted | `src/l17_inter/enc_prediction.{h,cpp}`: `interpolationFilterSearch`, `interPuPredictionAv1`, `InterpCand`, the `InterPredictionCarrier` IFS/dispatcher read surface, `InterPdCtxCarrier.shape`; `tests/test_p2_9_dispatcher.cpp` (967 lines); `av1_inter` CMakeLists adds the test | no new golden rows: IFS selection pinned by a test-side transcription oracle over `interPrediction`/`modelRdForSb`/`getSwitchableRate`; 11 cases / 911 assertions | l17_inter 197/197 cases / 165,639 assertions (was 186/186 / 164,728; +11 cases / +911 assertions; live re-verified); RED: compile C2039 `InterpCand`/`acBias`; first fractional/tie fixture CHECK(1 == 0) corrected test-side; ctest 20/20 @ 373.74 s at `7f1d768` (commit-message time); main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B |
| P2-10a `abda317` | G2 `golden_rdo`: no new source-file map entry (`cabac_context_model.c` already mapped by the G2 oracle `63e2bf3`); `extract_rdo.ps1` appends 24 verbatim `Emit-Block` calls (136 -> 160 invocations; 161 with the helper definition) after the P2-9 blocks: the default (primary_ref NONE) inter FRAME_CONTEXT tables `default_newmv_cdf`, `default_zeromv_cdf`, `default_refmv_cdf`, `default_drl_cdf`, `default_inter_compound_mode_cdf`, `default_interintra_cdf`, `default_interintra_mode_cdf`, `default_wedge_interintra_cdf`, `default_compound_type_cdf`, `default_wedge_idx_cdf`, `default_motion_mode_cdf`, `default_obmc_cdf`, `default_intra_inter_cdf`, `default_comp_inter_cdf`, `default_comp_ref_type_cdf`, `default_single_ref_cdf`, `default_comp_ref_cdf`, `default_comp_bwdref_cdf`, `default_skip_cdfs`, `default_skip_mode_cdfs`, `default_compound_idx_cdfs`, `default_comp_group_idx_cdfs`, `default_switchable_interp_cdf` + `default_nmv_context`; `svt_rdo_gen.c` 3,862 -> 4,085 lines / 179,061 -> 192,790 B (+223 lines / +13,729 B; pre-P2-10 prefix byte-identical); `rdo_shims.h` 47,170 -> 48,506 B (+18 lines: `AOM_EXPAND_LIST` + `AOM_CDF2`..`AOM_CDF16` initializer macros, `SKIP_MODE_CONTEXTS` 3); `main_rdo.c` Section 14 `emit_inter_decision` (87,938 -> 98,684 B; 1,652 -> 1,876 lines; called last in `main()`): 6 rows tag `dtrace`; oracle `svt_aom_inter_fast_cost` (rd_cost.c:1005-1202) over the default inter tables (`dt_init_default_tables`: default CDFs copied into `g_fc`, `svt_aom_estimate_syntax_rate` + `svt_aom_estimate_mv_rate`, layout-UB cells pinned 777/888/900000) + strict-< first-min chooser; rows: case 0 the artifact-A cell (2 candidates, lambda 33,847, ME triple -2,097,148 / -2,097,152 / 42,629), cases 1-5 explicit fixtures (exact tie; GLOBAL/NEW/NEAREST mix; single candidate; tied NEAREST + lower-dist NEWMV; three NEWMV MVs/predmv/DRL); `expected_rdo.txt` 651,517 -> 652,196 B / 6,491 -> 6,497 lines (+6 rows; 651,517-byte prefix byte-identical) | `src/l6_pipeline/inter_rate_bridge.{h,cpp}`: `buildDefaultInterRateTables` - the default frame-1 (primary_ref NONE) CDFs from l7 `initDefaultEcFrameContext` + `initDefaultInterFrameContext` into the l16 `FcSyntaxCdfs` carriers (newmv/zeromv/refmv/drl/inter_compound_mode/motion_mode/obmc/comp_inter/single_ref/comp_ref_type/comp_ref/comp_bwdref/intra_inter/switchable_interp/skip_mode/skip/compound_index/comp_group_idx + nmvc/ndvc), the l7-owned key/intra/palette/tx families copied from the ec default, the families the l7 split omits uniform-filled, token cdfs zeroed, then `l16_rdo::initFrameRateTables` (approx_inter_rate 0); `src/l6_pipeline/inter_decision.{h,cpp}` (1,368-line `.cpp`): `decideInterBlock64` (ME `motionEstimationB64` b64 0 with `meStaticB64Th=0`, 16-px padded 128-stride ref -> `generateAv1MvpTable` (empty neighbor stack, 1 ref) -> `chooseBestAv1MvPred` -> `injectInterCandidates` (MVP/NEW/global identity skip; II/OBMC/WM off) -> `mdStage0` class 1 then class 2 over the real l17 `interPuPredictionAv1` + l16 `svtAomInterFastCost` through the bridge -> `readRefineMeMvs` via `findBestSubPixelTreePruned` -> strict-< chooser -> `ClBlk` + trace), `chooseBestInterCandidate`, `runInterDecisionTrace`; `md_core.h` `FlCtx.driverCtx`; `tests/test_p2_10_decision.cpp` (3 cases / 272 assertions) | `dtrace` 6 rows (case 0 hybrid: ME triple/descriptors/luma distortions are fixture inputs measured on the port driver, costs + chosen index compiled-SVT; cases 1-5 pure-SVT rows over explicit descriptors); `expected_rdo.txt` 651,517 -> 652,196 B / 6,491 -> 6,497; main GATE 442 / 920,805 B diff 0; `expected_p2search.txt` 665 / 60,034 B unchanged | l6_pipeline 365/365 cases / 551,855 assertions (+3 cases / +272); RED: sentinel `CHECK(h.fastCostCalls == 0)` got 1, `CHECK(*h.bf.fast_cost == kMaxModeCost)` got 42 vs 110035267545600, `REQUIRE(rows.size() >= 6)` got 0; M1-M4 killed (chooser < -> <=; dist_to_cost_th gate; per-class pruning gate; subpel enabled 1 -> 0); ctest 20/20 @ 374.45 s at `abda317` (commit-message time); 11 committed artifacts untouched |
| P2-10b `b84c009` | G2 `golden_rdo`: no extract/shim edits; `main_rdo.c` case-0 fixture + `expected_rdo.txt` row re-measured over the border-extended reference planes (NEWMV lumaFastDist 7,171,872 -> 687,200; fastCost 918,502,627 -> 884,646,111; NEARESTMV unchanged 15,593,824 / 1,996,164,758; chosen still NEWMV); `expected_rdo.txt` 652,196 -> 652,194 B (6,497 lines; 6,491 pre-Section-14 lines + dtrace cases 1-5 unchanged; 651,517-byte prefix byte-identical; sha256 6a040acf...a4be68; two runs identical); artifact A is not a GATE line | `src/l6_pipeline/inter_emission.{h,cpp}`: `writeSearchedInterLeafSymbols` (searched single 64x64 leaf through the landed l7 inter writers: PARTITION_NONE, skip 0 ctx 0, is_inter 1 ctx 0, single ref LAST via neighbor-derived contexts mode 0 / single-ref 1/1/1, `writeInterMode`, drl block for NEWMV/near modes via drl_ctx {-1,-1} = empty stack, `encodeMv(mv - predmv, allow_high_precision_mv 1)`); `pipeline.{h,cpp}` `encodeFrameInterQ` optional `searchedDecision` last param (default nullptr = forced path byte-for-byte unchanged; non-null: ClBlk from the decision, prediction wall at the decided MV from `blk.block_mi.mv[0]`, searched symbols, residual TX_64X64 luma + TX_32X32 U/V); `inter_decision.h` reference-border contract; `tests/test_p2_10_decision.cpp` border-extended fixture + new `test_p2_10b_search_emission.cpp` (1 case: forced-equivalent searched decision == forced tile + coeffs/recon; NEWMV mv 8 writes the MV symbols: same recon/coeffs, symbol block diverges within the first 8 bytes); `src/l8_bitstream/bitstream.{h,cpp}`: `writeInterFrameHeaderV4` (88 bits / 11 bytes, allow_high_precision_mv 1; shared `writeInterFrameHeaderCommon`, v3 = 0 forces byte-identical forced artifacts) + `assembleTwoFrameTUv4`; `src/l19_encoder/forced_inter_driver.{h,cpp}`: `encodeSearchedInterFrame` (frame 0 = CS4 S=32 keyframe walk, lumaB 64, q100; frame 1 source = CS4 shifted DOWN 4 luma / 2 chroma rows; reference planes `extendBorders8`; frame-1 decision `decideInterBlock64` oracle chosen NEWMV mv (4,-32), predmv (0,0), drl 0, LAST; frame 1 `encodeFrameInterQ` with the searched carrier + real `interPredictAdapter`; TU = v4) + `extendBorders8`; `tests/test_forced_inter_driver.cpp` new case (driver TU == committed artifact; driver trace == dtrace case-0 row tokens; direct searched walk TU == driver TU; frame-1 recon == committed raw); `tools/verify_decode4.ps1` `-InterSearch 64` mode | artifact A `structural_inter_search64.obu` 201 B sha256 e734ebfb5ac62a5f03ccbc958b41a799d2b81245a687c379dd953cd823c09b94 + `inter_search64_recon.raw` 6,144 B sha256 b3291e2a644bbabff05686dbfaf6cb829273a3f13710b0bbc72c70d7be706a28; decode gate ffmpeg 8.1.2 yuv420p 2 frames 12,288 B, F0 vs ecs432_recon_*, F1 vs committed searched recon raw, 6/6 planes 0 differing; 12 committed `.obu` (11 old byte-identical); `dtrace` case-0 row `dtrace 0 33847 2 -2097148 -2097152 42629 13 1 -1 0 0 0 15593824 16 1 -1 -2097148 0 0 687200 1 1996164758 88464611` | l6_pipeline 366/366 / 551,870 (+1 case / +15); l19 19/19 / 47,123 (+1 case); l8 37/37 / 6,566 (unchanged); ctest 20/20 @ 373.15 s at `b84c009`; main GATE 442 / 920,805 B diff 0; RED: emission `CHECK(searchedNew.size != forced.size)` 97 != 97; l19 SIGSEGV stack overflow; first 395-B artifact decode F1.Y 395/4096, F1.U 130/1024, F1.V 170/1024; after border-extension fixture before generator row update `CHECK(ac.lumaFastDist == ec.lumaDist)` 687200 == 7171872, `CHECK(ac.fastCost == r.costs[c])` 88464611 == 918502627; M5 (searched symbol branch -> forced writer) and M6 (v4 allow_hp 1 -> 0) killed |
| P2-10c `9e16193` | unchanged: no `tools/golden_gen` file touched; `expected_rdo.txt` 652,194 B / 6,497 lines; `expected_p2search.txt` 665 rows / 60,034 B | `src/l6_pipeline/coding_loop_helpers.{h,cpp}`: l6 lambda chain reference bit-depth convention 8/10/12 (`computeRdMultBasedOnQindex` switches on `l15_rc::kEbEightBit/kEbTenBit/kEbTwelveBit`, `updateLambda` indexes `rdFrameTypeFactor[bit_depth != kEbEightBit]`, `av1LambdaAssignMd` passes `kEbEightBit`/`kEbTenBit`) + `SvtFrameUpdateType` ordinals aligned to the reference (`EbSvtAv1Enc.h:181-190`: KF 0, LF 1, GF 2, ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6; was KF 0, GF 1, ARF 2, INTNL_ARF 3, LF 4); `pd_helpers.h` kOverlayUpdate=4 / kIntnlOverlayUpdate=5 / kIntnlArfUpdate=6 (was 4), `pd_driver.h` duplicate removed; `tests/test_coding_loop_helpers.cpp` trip 35b/35c, `tests/test_pd_helpers.cpp` ordinal pins | no new golden rows: the reference-derived lambda 33,847 / rdmult 28,883 reproduce the P2-10 fixture; `dtrace` case-0 lambda unchanged | l6 filtered lambda/ordinal tests 10/10 cases / 333 assertions; RED trip 35b 8/8 failed (`computeRdMultBasedOnQindex(8, KF/GF/ARF/INTNL_ARF/LF, 100)` got -1 want 29748/29315/29315/28883/28883; `computeRdMult(p,100,100,8)` got 4294967295 want 33847; `computeRdMult(...,10)` got 4294967295 want 1; `ctx.full_lambda_md[0]` got 3 want 33847); trip 35c LF 4 want 1, GF 1 want 2, ARF 2 want 3, INTNL_ARF 3 want 6; cross-check bad 512/1,792; `pd::kIntnlArfUpdate` 4 want 6; ctest 20/20 @ 377.26 s at `9e16193`; main GATE 442 / 920,805 B diff 0; expected_rdo 652,194 B / 6,497 lines diff 0; 12 `.obu` (incl. artifact A) unchanged |
| P2-11a `efc5168` | G2 `golden_rdo`: no `extract_rdo.ps1`/`rdo_shims.h`/`svt_rdo_gen.c` edit; `main_rdo.c` 98,684 -> 104,386 B / 1,876 -> 1,990 lines (+114 lines / +5,702 B) adds Section 15 `emit_inter_grid_decision` (anchors at `efc5168`: `dt2_emit` :1869, `emit_inter_grid_decision` :1923, call :1988): 4 rows tag `dtrace2` appended after the 6 `dtrace` rows; row layout: tag + leaf + lambda + nc + ME triple (meMv, meFpMv, meSad) + modeCtx + refMvCount + w0..w3 + nrc0..nrc7 + per-candidate tuple (mode rf0 rf1 mv0 pred0 drl lumaDist)*nc + chosen + costs*nc (38 tokens for nc=2, 30 for leaf 1's nc=1); costs/chosen are compiled-SVT `svt_aom_inter_fast_cost` over the echoed context (same `dt_init_default_tables` oracle as P2-10); cases: TL leaf 0 (modeCtx 0, refMvCount 0, 2 cands, chosen NEWMV mv (0,-36) pred (0,0) drl 0, costs 15154838 / 2516230), TR leaf 1 left=TL (modeCtx 50, refMvCount 1, weight 688, nrc[LAST]=1, 1 cand, chosen NEARESTMV mv (0,-36), cost 3067144), BL leaf 2 above=TL (modeCtx 50, refMvCount 1, weight 692, nrc[LAST]=1, 2 cands, chosen NEWMV mv (-18,-32) pred (0,-36) drl 0, costs 38616328 / 24031802), BR leaf 3 above=TR left=BL (modeCtx 84, refMvCount 2, weights 692/688, nrc[LAST]=2, 2 cands, chosen NEWMV mv (-26,-32) pred (-18,-32) drl 1, costs 105597429 / 62173838); `expected_rdo.txt` 652,194 -> 652,752 B / 6,497 -> 6,501 lines (+4 rows, 652,194-byte prefix byte-identical, sha256 6a040acf... -> c15caa70...) | `src/l6_pipeline/inter_grid_ctx.{h,cpp}` (new: `gridAmvp` = `svt_aom_generate_av1_mvp_table` over the extent-filled l5 owner grid, single ref LAST; `drlCtx` = `av1_drl_ctx`; `drlContexts` = `blk->drl_ctx`/`drl_ctx_near`); `inter_decision.{h,cpp}`: `LeafGeom` parameterization, `decideInterGrid2x2`, `runInterGridTrace`, `InterGridDecision`/`InterGridLeafDecision` (b64-0 ME once on the 64x64 frame, all 85 PUs; each leaf refines its own PU slot with the leaf AMVP stack; extent-filled l5 MbModeInfo + l16 InterBlockMi grids updated per Z-order leaf; per-leaf fast-cost xd above/left mbmi + `collect_neighbors_ref_counts` + refMvCount + `estimate_ref_frames_num_bits`); fixed latent P2-10 gaps: fast-cost callback `drl_index` reads `s->injCand[candIdx].drlIndex` (was 0), 64x64 leaf `ampXd.n8_w/n_h` 8 -> 16 (`set_mi_row_col` `mi_size_wide[bsize]`); `tests/test_p2_11_grid_decision.cpp` (new, 2 cases / 538 assertions) | `dtrace2` 4 rows; prefix byte-identical; main GATE 442 / 920,805 B diff 0; `expected_p2search` 665 / 60,034 B unchanged; 12 `.obu` (incl. artifact A) unchanged | l6 2/2 cases / 538 assertions (P2-10+P2-11 6/6 / 825); RED (mutation capture: fast-cost callback `drl_index` forced to 0) `test_p2_11_grid_decision.cpp:252` at `efc5168` CHECK(ac.fastCost == r.costs[c]) values CHECK(62193737 == 62173838) at leaf 3 cand 1; `:257` chosenCost 62193737 == 62173838; 2 cases | 1 passed | 1 failed; 538 assertions | 536 passed | 2 failed; ctest 20/20 @ 373.52 s at `efc5168`; l6 8/8 filtered / 13,347 at P2-11b |
| P2-11b `36d760e` | unchanged: no `tools/golden_gen` file touched; `expected_rdo.txt` 652,752 B / 6,501 lines (regenerated diff 0); `expected_p2search.txt` 665 rows / 60,034 B | `src/l6_pipeline/inter_emission.{h,cpp}` `writeSearchedInterGridLeaf` (forced a4c leaf walk + searched suffix: gridAmvp mode ctx, `writeDrlIdx` (NEWMV/NEA* only, -1 slots skipped), `encodeMv(mv - predmv, allow_high_precision_mv)` for NEWMV; single-ref contexts derived inside `writeRefFrames` from the l7 xd `neighbors_ref_counts`); `pipeline.{h,cpp}` `encodeFrameInterQ` grows optional `searchedGrid` + `searchedAllowHighPrecisionMv` (`lumaB == 32`; per leaf the wall runs at the decided MV and the searched walk emits the mode block; `searchedGrid == nullptr` = forced a4c byte-for-byte unchanged); `src/l19_encoder/forced_inter_driver.{h,cpp}` `encodeSearchedInterGrid2x2Frame` (`forced_inter_driver.cpp:275` at `36d760e`; frame 0 = ecs432 c32 keyframe walk; frame 1 source = CS4 shifted down 4 luma / 2 chroma; border-extended frame 0 recon; `decideInterGrid2x2` oracle vs `dtrace2`; `encodeFrameInterQ` lumaB 32; TU = `assembleTwoFrameTUv4`); `tests/test_p2_11_grid_decision.cpp` adds the searched-vs-forced emission equivalence case (27 assertions: forced-equivalent plan emits identical tile/coeffs/eobs to the forced a4c walk; NEWMV and the artifact-B DRL-1 plan differ); `tests/test_forced_inter_driver.cpp` artifact-B three-way case (driver TU == committed .obu, 4 leaf decisions == `dtrace2` chosen fields, direct walk recon == committed raw); `tools/verify_decode4.ps1` `-InterSearch2 64` | artifact B `structural_inter_search64_g32.obu` 236 B sha256 EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046 + `inter_search64_g32_recon.raw` 6,144 B sha256 E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC; 13 committed `.obu` (12 old byte-identical); decode gate ffmpeg 8.0.1 (PATH build; yuv420p 2 frames 12,288 B), F0 vs ecs432_recon_*, F1 vs committed raw, 6/6 planes 0 differing; libaom-av1 cross-decode 12,288 B F1 0/6,144; `-InterSearch 64` and `-Inter2 64` still 6/6 | l6 P2-10/P2-11/inter2x2 filtered 8/8 cases / 13,347 assertions (l6 new emission case 27 assertions); l19 20/20 / 53,791 (+1 case); l8 37/37 / 6,566 (no change; 2 goldens added); ctest 20/20 @ 374.82 s at `36d760e`; main GATE 442 / 920,805 B diff 0; mutations M1-M4 killed; M2/M2c FINDING below; artifact B re-baselined at P4-3b `03c417d` 236 -> 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`, ledger in the P4-3b slice 2 section |

| P2-12a `a288161` | G2 `golden_rdo`: no new source-file map entry and no new `Emit-Block` call (`extract_rdo.ps1` 361 lines / 28,684 B, `rdo_shims.h` 986 lines / 48,506 B, `svt_rdo_gen.c` 4,085 lines / 192,790 B unchanged); `main_rdo.c` 104,386 -> 121,135 B / 1,990 -> 2,297 lines (+16,749 B / +307 lines; `git diff --numstat` +307) adds the Section 15 banner (anchors at `a288161`: banner :1974, `refs_emit` :2115, `cmp_emit` :2148, `emit_inter_refs_compound` :2226, call :2295; at `6257c43` the call is :2315; NOTE: the P2-11a row above calls `emit_inter_grid_decision` Section 15, but measured at `0f7e725` the file has no Section 15 banner there - the P2-11a function is appended after Section 14 and the P2-12a banner is the first Section 15): 12 `refs` rows (cases 0-11 = 4 above/left neighbour-state pairs x 3 nrc fixtures; `estimate_ref_frame_type_bits` for LAST, BWDREF and the BIDIR compound type 8 + `estimate_ref_frames_num_bits` over the 3-entry list; 29 tokens each) + 4 `cmp` rows (cases 12-15, 15 candidates each, 330 tokens each: `svt_aom_inter_fast_cost` + `get_compound_mode_rate`; case 12 state 0 no neighbour, case 13 state 3 compound neighbours, case 14 masked compound off, case 15 BLOCK_8X8); `expected_rdo.txt` 652,752 -> 657,717 B / 6,501 -> 6,517 lines (+4,965 B / +16 rows; first 652,752 bytes byte-identical; sha256 c15caa70... -> BBC1BEA9D2A7239DDCEEB5073546D58CA9AB87B5281C85082354D5BA64D61816); `golden_rdo` rebuilt diff 0 | `src/l7_entropy/inter_symbols.{h,cpp}`: `compound_type_cdf`/`wedge_idx_cdf` on `InterFc` + the mechanical default extracts `inter_compound_type_cdfs_default.inc`/`inter_wedge_idx_cdfs_default.inc`; `InterMbMi` += `interinter_type`/`wedge_index`/`wedge_sign`/`mask_type`; `writeCompGroupIdx`, `writeCompoundIndex`, `writeCompoundType` (symbol = type - COMPOUND_WEDGE = 2), `writeWedgeIdx` (16), `writeWedgeSign` (literal bit), `writeDiffwtdMaskType` (1 literal bit), `writeCompoundMode` (entropy_coding.c:5277-5338 mirror; is_any_masked_compound_used gating; jnt-off compound_idx==1 assertion; group-0 cmp_idx vs group-1 compound_type/wedge_idx/sign/mask). `src/l8_bitstream/bitstream.{h,cpp}`: `writeSequenceHeaderObuV3` takes `enableMaskedCompound` (SPS bit :2802); `InterFrameHeaderParams` (refresh mask, ref_dpb_index[7], reference_mode, allow_high_precision_mv); `writeInterFrameHeaderV5` (V3/V4 delegate through shared `writeInterFrameHeaderParams`); `bsf3FrameObuV3WithParams` / `bsf3FrameObuV5`; `assembleThreeFrameTUv5`. `src/l6_pipeline`: `inter_rate_bridge` copies the real compound_type/wedge_idx defaults; `inter_decision` `kMaxRefTypeIdx` 8 -> 29, `refListMode` 1 = {LAST, BWDREF, LAST+BWDREF}, `runInterRefsTrace` (3-ref list bits) + `runInterCompoundTrace` (fast cost + compound mode rate); `tests/test_p2_12_compound.cpp` | `refs` 12 rows + `cmp` 4 rows; `cmp` 12-15 = 15-candidate matrix across state 0 / state 3 / masked-off / BLOCK_8X8; l7 3 new `test_inter_symbols` cases; l8 3 new `test_bitstream` cases | l7_entropy 101/101 cases / 97,587 assertions (+3); l8_bitstream 40/40 / 6,924 (+3); l16_rdo 361/361 / 7,066,251; l6 P2-12a 2/2 / 372 assertions; 4/4 mutations killed (M1 compound ref bits as single -> 12 failed; M2 zeroed neighbour ref counts -> 78 failed; M3 masked compound forced off -> 99 failed; M4 wedge_idx_cdf uniform in bridge -> 24 failed); ctest 20/20 @ 373.15 s at `a288161`; main GATE 442 / 920,805 B diff 0; golden_p2search unchanged 665 / 60,034 B; no `.obu` changed |
| P2-12b `6257c43` | G2 `golden_rdo`: no extract/shim edits; `main_rdo.c` 121,135 -> 122,713 B / 2,297 -> 2,317 lines (+1,578 B / +20 lines; `git diff --numstat` +20) adds the artifact-C frame-2 cell after the P2-12a `cmp` rows: `candsC[7]` (7 candidates: 2 single-ref, 4 compound-average/DIFFWTD, 1 single-ref NEWMV) + `cmp` case 16 (BLOCK_64X64, 7 candidates, 178 tokens; line 6,518); `expected_rdo.txt` 657,717 -> 658,222 B / 6,518 lines (+505 B / +1 row; 657,717-byte prefix byte-identical; sha256 BBC1BEA9... -> 5675722A4420BD882F8DC4CE9D106FB91FDFC645D736D53281CEE868263A23BC); `golden_rdo` at `6257c43` re-verified diff 0 by the lead (`db51c9e` message) | `src/l6_pipeline`: `md_core.h` `MdCand` compound fields; `md_slices2.h` `InterInjectedCandidate` += `wedgeIndex`/`wedgeSign`; `coding_loop_driver` `BlockModeInfo` compound fields + `InterPredictionArgs`/carrier chroma-L1 planes; `inter_decision.{h,cpp}` ref1 planes + `multiRef`/`enableMaskedCompound` input (pcs.refPicPtrArray[1][0] BWDREF), second ME list, ref list {LAST, BWDREF, LAST+BWDREF} with reference_mode SELECT, masked compound (compCtrls totCompTypes = MD_COMP_TYPES / noSymDist = 1 -> injCompModes adds DIFFWTD group-1 candidates), `prepareMaskedCompound` (p0/p1 prediction through the real dispatcher, residual1/diff10, l17 `pickInterinterMask` with quantizer `y_dequant_qtx[100][1]` and fullLambda 33,847, useRate=1, picked wedge/mask written back), compound fields through runStage0/trace/fillClBlk, `decideInterCompoundBlock64`; `inter_emission.{h,cpp}` `InterSearchedMultiRefPlan` + `writeSearchedInterMultiRefLeafSymbols` (SELECT-mode ref bits, compound mode, drl + mv suffix for single/compound modes, final `writeCompoundMode` masked on / jnt off); `pipeline.{h,cpp}` `encodeFrameInterQ` `ref1Y/U/V` + `searchedMultiRef`; `src/l19_encoder/inter_prediction_adapter.cpp` compound arm (8-bit 4:2:0 `interPrediction` with ref0/ref1 descs and blockMi compound fields), `forced_inter_driver.{h,cpp}` `encodeSearchedInterCompoundFrame` (`forced_inter_driver.cpp:415`, `fillMultiRefPlan` :391; anchors at `6257c43`); `src/l17_inter/inter_prediction.cpp:1098` at `6257c43` `tempMask[2*64*64]` (was `[2*32*32]`; reference `2 * MAX_SB_SQUARE`); `inter_rate_bridge.cpp:45-55` at `6257c43` heap-allocates EcFrameContext (17,440 B) + InterFc (2,274 B) + FcSyntaxCdfs (12,350 B); `tools/verify_decode4.ps1` `-InterSearchC 64` (+114/-1 lines) | `cmp` 16 (hybrid artifact-C frame-2 cell; 7 candidates: compiled-SVT costs reproduce the port driver's 7 candidates exactly: 475265399 / 476441568 / 274676 / 44987407 / 41516009 / 68710148 / 387593630; DIFFWTD cands 3/5 compoundRate 1745; average cands 2/4 compoundRate 153); artifact C `structural_inter_search64_compound.obu` 218 B + `inter_search64_compound_recon.raw` 6,144 B (l8/l19 goldens, not GATE lines); `-InterSearchC 64` decode gate | 5/5 mutations killed (M1 plan referenceMode 0 -> 23 failed; M2 masked pick dropped (maskType 55) -> 6 failed; M3 h2 ref_dpb LAST -> slot 0 -> 1 failed byte; M4 adapter drops ref1 -> REQUIRE TU size, 1 failed; M5 compound mode symbol replaced by inter-mode symbol -> 2 failed) + decode-failing mutations (compound mode symbol as NEAREST_NEWMV -> libdav1d "Decoding error: Invalid data found when processing input", only 12,288 B; mode_ctx 0->1 -> same decode error); l6 P2-12a filtered 2/2 / 408; l19 21/21 / 60,310 (+1 case / +6,519 assertions); l7 101/97,587, l8 40/6,924, l17 198/198/165,666, l16 361/361/7,066,251; ctest 20/20 @ 373.08 s at `6257c43`; main GATE 442 / 920,805 B diff 0; expected_p2search 665 / 60,034 B unchanged; 14 `.obu` + 3 recon raws |

| P2-13a `3c74270` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 134,015 -> 140,355 B / 2,540 -> 2,669 lines (+129) appends `Dt3Cand` :1986, `dt3_emit` :1991 and `emit_inter_grid_obmc_decision` :2050 at :1973-2099 (measured: no Section 19 banner; placed after the P2-11 grid rows and before the Section 15 banner, whose separator is :2101 and comment :2102; called LAST at :2667); 4 `dtrace3` rows at `expected_rdo` 6,562-6,565: 10-token row header `dtrace3 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov` + w0..w3 + nrc0..nrc7 + 9-token candidates `mode rf0 rf1 mv0 pred0 drl mm npr lumaDist` x nc + `chosen` + costs x nc (43 tokens nc=2, 63 nc=4); descriptors/lumaDist/ME/contexts measured on the port driver, costs + strict-< chosen index compiled-SVT `svt_aom_inter_fast_cost` with `is_motion_mode_switchable = 1` (allow_warped 0); 12/12 candidates match; `expected_rdo` 660,376 -> 661,202 B / 6,561 -> 6,565 lines (+4 rows, 660,376-byte prefix byte-identical, sha256 `297C3CF9...BA01D4`; `golden_rdo` re-run live byte-identical at this docs pass); `expected_p2search` 60,034 B / 665 unchanged | `src/l6_pipeline/inter_decision.{h,cpp}`: `InterDecisionInput.enableObmc`/`enableWarped` (`inter_decision.h:82-90`), `applyMotionModeHeader` (:734-736), obmc_mode 1 controls (:1296-1313; trans_face_off 0 named), real P2-8 `makeInjNsDrivers` over `ObmcRefineCtx` (:1406-1463), `precomputeObmcData` luma (:1485), OBMC `interPuPredictionAv1` (:851), overlappable counts (:968-969), trace `motionMode`/`numProjRef` (:1703-1704); `inter_emission.{h,cpp}`: `derivedOverlappableNeighbors` (:225) + `writeMotionMode` post-MV (:539-548; BLOCK_32X32); `pipeline.{h,cpp}` `motionModeLevel` (`pipeline.h:338`, `pipeline.cpp:2544/:2897/:2962`); `coding_loop_driver.h` motion-grid args; `src/l19_encoder/forced_inter_driver.{h,cpp}` `encodeSearchedInterObmcFrame` (:417) + `extendBorders16` (:49); `inter_prediction_adapter.cpp` OBMC arm (:59-218; l6 mask to l17 6/7 translation :207-214); `bitstream.{h,cpp}` v6 header/SPS + `assembleTwoFrameTUv6` (:785, V6 route :801), `test_bitstream.cpp` P2-13a case (:1270); `src/l16_rdo/inter_search.cpp:407-413` USE_8_TAPS 2 -> 3; `test_p2_13_motion_mode.cpp` + `test_p2_13_obmc_artifact.cpp`; `verify_decode4.ps1 -InterSearchO 64` | exact (hand) + compiled-SVT/decoded-artifact oracle | 4 `dtrace3` rows: TL nc 2 chosen NEWMV (0,-36) 2,516,230 vs NEAREST 15,154,838; TR nc 2 chosen NEARESTMV SIMPLE 3,078,713 vs OBMC 3,142,903; BL nc 4 chosen OBMC NEWMV (64,-64) 25,855,081 (lumaDist 196,352; plain NEWMV (-18,-44) 295,148,964); BR nc 4 chosen OBMC NEWMV (72,-64) drl 1 85,308,029 (lumaDist 663,568; plain NEWMV (-26,-44) 810,519,483); artifact D `structural_inter_search64_obmc.obu` 272 B sha256 `16CAA0FA...E838F4` + `inter_search64_obmc_recon.raw` 6,144 B sha256 `82354F1D...BA9B36`; l8 41/41 / 7,123 (+1 case / +199), l6 376/376 / 553,351 (+2 cases / +232), l19 23/23 / 73,290 (+1 case / +6,461), l16 363/363 / 7,066,398, l17 199/199 / 165,818, l18 151/151 / 1,411,203 (all live re-run at this docs pass); ctest 20/20 @ 373.26 s; GATE 442 / 920,805 B diff 0; 16 `.obu` + 5 raws |

| P2-13b `2fe6b64` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 140,355 -> 147,103 B / 2,669 -> 2,800 lines (+131) appends `dt4_emit` :2112 and `emit_inter_grid_warped_decision` :2173 at :2101-2229 (after the P2-13a `dtrace3` block; before the Section 15 banner :2349; called :2915; anchors at `b19692f`); 4 `dtrace4` rows at `expected_rdo` 6,566-6,569 (layout identical to `dtrace3`: 10-token header `dtrace4 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov` + w0..w3 + nrc0..nrc7 + 9-token candidates `mode rf0 rf1 mv0 pred0 drl mm npr lumaDist` x nc + `chosen` + costs x nc; 43/83/83/83 tokens; nc 2/6/6/6 = 20 candidates MEASURED - COUNT NOTE: the commit message's "26 candidates" matches neither the rows nor its own cost lists, which cover 2 + 6 + 6 + 6 = 20); descriptors/lumaDist/ME/contexts measured on the port driver, costs + strict-< chosen index compiled-SVT `svt_aom_inter_fast_cost` with `is_motion_mode_switchable = 1`, `allow_warped_motion = 1`; 20/20 candidates match; `expected_rdo` 661,202 -> 662,336 B / 6,565 -> 6,569 lines (+4 rows, 661,202-byte prefix byte-identical, sha256 `E0EA4640A0ABBFAD9343CEF7F44EA48FB705E07415A1504DCE36EA8EE89A5820`; live re-run at this docs pass: the 662,336 B snapshot at `2fe6b64` is an exact prefix of the current 663,011 B file); `expected_p2search` 60,034 B / 665 unchanged | `src/l6_pipeline/inter_decision.{h,cpp}`: `InterDecisionInput.enableWarped` (`inter_decision.h:92`), wm_level 1 controls (`inter_decision.cpp:1413-1427`: wmEnabled 1, wmUseForMvp 1, wmRefineIters 16, wmRefineLevel 0, allowWarpedMotion true), `motion::amvp::initWmSamples` over the decided-neighbour grid (`:1475-1493`), `WmRefineCtx` + real P2-8 `makeInjNsDrivers` (`:1494-1528`, `:1641-1651`), `toL17Wm` (`:827`), `predictInjected` (`:846`), `interPredictCb` (`:890`), `ClBlk` wm + `numProjRef` carry (`:1918-1931`; `coding_loop_driver.h:287-288`); `inter_emission.cpp:539-548` 3-symbol `writeMotionMode` (`inter_symbols.cpp:378`/`:391`/`:394`); `pipeline.cpp:2903`/`:2965` `motionModeLevel` 2; `src/l19_encoder/forced_inter_driver.{h,cpp}` `encodeSearchedInterWarpedFrame` (`forced_inter_driver.cpp:567`) + `rotSample` (`:552`); `inter_prediction_adapter.cpp:59-170` WARPED_CAUSAL arm (`blk->wm[0]`, `getShearParams`, l17 `interPrediction` motionMode 2); new `src/l19_encoder/tests/test_p2_13b_warped_artifact.cpp` (1 case, `:62`); `test_p2_13_motion_mode.cpp` dtrace4 replay (`:466`) + warped toggle (`:575`); no l8/l16/l17/l7 source change; `verify_decode4.ps1` 785 -> 877 lines (`-InterSearchW 64`) | 4 `dtrace4` rows: TL nc 2 chosen 1 NEWMV (-14,10) SIMPLE 52,790,078 (vs NEARESTMV 121,120,406); TR nc 6 chosen 4 NEWMV (-14,-12) WARPED npr 1 2,956,310 (plain NEWMV (-12,-12) 15,148,776; OBMC twin 14,439,208); BL nc 6 chosen 1 NEARESTMV (-14,10) WARPED npr 2 1,161,186 (beats its SIMPLE twin 2,619,234); BR nc 6 chosen 5 NEWMV (-15,-21) OBMC drl 1 npr 3 82,696,052 (plain NEWMV 134,945,086; WARPED twin 131,010,606); artifact D2 `structural_inter_search64_warped.obu` 301 B sha256 `118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF` + recon 6,144 B sha256 `11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81`; header v6 89-bit/12-byte (`30 E0 20 00 00 47 64 00 00 00 C0 00` at file offset 170; SPS byte 6 = 0x99 at offset 10) | RED `warpedOn=false`: l6 CHECK numCands 4==6 (leaf 1), numProjRef 0==1, motionMode 1==2, fastCost 384369209==384368482, 2 failed cases / 98 failed assertions of 367; l19 REQUIRE 0>0; M1 WARPED->OBMC (TU 70 B differ, first 231; F1 1,298/6,144), M2 wmmat+4096 (TU 72 B; F1 448/6,144), M3 allow_warped_motion=0 (libdav1d invalid data, frame 1 dropped); l8 41/41, l6 P2-13 4/4 / 764, l17 199/199 / 165,818, l19 P2-13 2/2 / 12,954; ctest 20/20 @ 373.93 s; GATE 442 / 920,805 B diff 0; 17 `.obu` + 6 raws |

| P2-14a `b19692f` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 147,103 -> 153,075 B / 2,800 -> 2,918 lines (+118) appends `dt5_emit` :2242 and `emit_inter_grid_gm_decision` :2299 at :2231-2347 (after the P2-13b rows; before Section 15 banner :2349; called :2916; anchors at `b19692f`); 4 `dtrace5` rows at `expected_rdo` 6,570-6,573 (layout identical to `dtrace3`/`dtrace4`; 53/43/43/43 tokens; nc 3/2/2/2 = 9 candidates MEASURED - COUNT NOTE: the commit message's "11 candidates" matches neither the rows nor its own lists, which cover 3 + 2 + 2 + 2 = 9); descriptors/lumaDist/ME/contexts measured on the port driver, costs + strict-< chosen index compiled-SVT `svt_aom_inter_fast_cost` with `is_motion_mode_switchable = 0`, `allow_warped_motion = 0`; 9/9 candidates match; `expected_rdo` 662,336 -> 663,011 B / 6,569 -> 6,573 lines (+4 rows, 662,336-byte prefix byte-identical, sha256 `7A71446C4FD2BB3F11C7480E7EB5D927A9D236F85C93F53E5C2960E22F5F1C16`; live re-run at this docs pass: 663,011 B / same sha256 / diff 0); `expected_p2search` 60,034 B / 665 unchanged | `src/l6_pipeline/global_me.{h,cpp}` (new: 110 + 345 lines): `GmControls`, `setGmControlsLevel4` (`global_me.cpp:159`), `setGlobalMotionField` (`:175`; TRANSLATION `convert_to_trans_prec * 8192` + wmmat[0]/[1] swap), `estimateGlobalMotion` (`:205`; thresholds 1/5/10, `bypass_based_on_me` over `rc_me_allow_gm`, MV_8x8 `correspondenceFromMvs` `:83`, l17 ransac/convertToParams/upscaleWmParams/gmGetParamsCost/warpError/refineIntegerizedParam/getShearParams/isEnoughErroradvantage); `inter_decision.{h,cpp}` `enableGm`/`gmRefY`/`gmRefStrideY` (`inter_decision.h:93-103`), `mePcs.gmEnabled` (`:1229-1232`), GM once after b64 ME before leaves (`:2301-2338`), result fields (`inter_decision.h:219-225`), `gmMd[1]`/`gmWmtype[1]`/`icPcs.gm_wmtype[1]`/`nsCtrls.gmTypeRf0` (`:1464-1472`), `gmSkipIdentity` true (`:1570`), shear gate for nontranslational GLOBALMV (`:879-884`), `fl.gm_type_rf0` (`:1816`); `src/l5_motion/global_motion.cpp:23-29` convertToParams floor(x+0.5); `src/l8_bitstream/bitstream.{h,cpp}` `gmWmtype[8]`/`gmWmmat[8][6]` (`bitstream.h:268-269`), `pcs.global_motion` fill (`bitstream.cpp:583-592`), V5/V6 pass (`:617-629`); `src/l19_encoder/forced_inter_driver.{h,cpp}` `fillHashBlocks` (`:705`), `encodeSearchedInterGmFrame` (`:724`), `hp.gmWmtype[1]`/`gmWmmat[1]` (`:847-848`); new `tests/test_p2_14a_gm.cpp` (2 cases: dtrace5 replay :201, toggle :313), `tests/test_p2_14a_gm_artifact.cpp` (1 case, :91); `test_motion.cpp:830`; `verify_decode4.ps1` 877 -> 947 lines (`-InterSearchG 64`); no l7/l16/l17/l18 source change | 4 `dtrace5` rows: TL nc 3 chosen 2 GLOBALMV (-32,-16) 393,728,703 (beats NEWMV 394,030,021 at same MV/dist; NEARESTMV 6,044,343,958); TR/BL/BR nc 2 chosen 0 NEARESTMV (-32,-16) 646,405,439 / 480,755,007 / 338,867,989 (vs GLOBALMV 646,527,936 / 480,877,504 / 338,972,835); GM estimate TRANSLATION wmmat (-262144,-131072) -> field/header (-131072,-262144,65536,0,0,65536); GLOBALMV MV (-32,-16) packed -983072; 64 correspondences; refSad 153,960; artifact E `structural_inter_search64_gm.obu` 1,630 B sha256 `840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC` + recon 12,288 B sha256 `0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304`; header bytes 927..940 base `30 E0 20 00 00 43 64 00 00 00` + `DD FD F0 00`; SPS byte 6 0x98 at offset 10 | RED l5 convertToParams 4/6 failed (-261120==-262144, -31744==-32768, -64==-66 x2); GREEN l5 221/221 / 102,080; M1 setGmControlsLevel4 enabled=0 (l6 2 cases / 49 failed of 272, l19 0>0); M2 swap removed (l6 2 cases / 37 failed of 312, l19 0>0); GM-header byte mutations 938^0x40 -> F1 3,536/6,144, 938^0x20 -> 5,792, 939^0x10 -> 5,984, 939^0x40 -> 4,156, 937^0x10 -> frame 1 dropped, 937^0x04 -> 6,096; l5 221/221 / 102,080, l8 41/41 / 7,123, l6 380/380 / 554,090, l19 25/25 / 81,509, l16 363/363 / 7,066,398, l17 199/199 / 165,818, l18 151/151 / 1,411,203; ctest 20/20 @ 374.82 s; GATE 442 / 920,805 B diff 0; 18 `.obu` + 7 raws |

| P2-14b `47a36bb` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 153,075 -> 159,894 B / 2,918 -> 3,049 lines (+131) appends `dt6_emit` :2363 and `emit_inter_grid_gm_rot_decision` :2420 at :2349-2477 (after the P2-14a `dtrace5` block; before the Section 15 banner, now `:2478-2479`; called `:3047`; anchors at `47a36bb`); 1 `gmrot` row at `expected_rdo` 6,574 (18 tokens: `gmrot applied wmtype estWmtype correspondences refSad` + 6 est wmmat + 6 field wmmat) + 4 `dtrace6` rows at 6,575-6,578 (layout identical to `dtrace3`/`dtrace4`/`dtrace5`: 10-token header `dtrace6 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov` + w0..w3 + nrc0..nrc7 + 9-token candidates `mode rf0 rf1 mv0 pred0 drl mm npr lumaDist` x nc + `chosen` + costs x nc; 53/53/53/53 tokens; nc 3/3/3/3 = 12 candidates MEASURED (4 leaves x 3: NEARESTMV, NEWMV, GLOBALMV; the message's "12 measured candidates" matches the rows; per-leaf matrix below)); descriptors/lumaDist/ME/contexts measured on the port driver, costs + strict-< chosen index compiled-SVT `svt_aom_inter_fast_cost` with `is_motion_mode_switchable = 0`, `allow_warped_motion = 0`; 12/12 candidates match; `expected_rdo` 663,011 -> 663,938 B / 6,573 -> 6,578 lines (+5 rows, the 663,011-byte prefix is byte-identical, sha256 `5DE2B78C4F49BAB2DFFF4CB7C90DDB8B81A756B840B6376ABD8DD12EA13CCD33`; live re-run at this docs pass: 663,938 B / same sha256 / diff 0); `expected_p2search` 60,034 B / 665 unchanged | `src/l17_inter/l17_inter_cost.cpp`: `gmGetParamsCost` (`:133`) + `upscaleWmParams` (`:104`; clamp factor 16 -> `1 << 10`) fixed to the verbatim reference `global_me_cost.c:24-69` / `global_me.c:305-318` transcription (`recenterNonneg` :45, `recenterFiniteNonneg` :56, `countPrimitiveQuniform` :65, `countPrimitiveSubexpfin` :73, `countPrimitiveRefsubexpfin` :98, `countSignedPrimitiveRefsubexpfin` :125); new `tests/test_p2_14b_gm_cost.cpp` (2 cases `:47`/`:60`; l17 199 -> 201 cases / 165,818 -> 165,833 assertions); `src/l19_encoder/inter_prediction_adapter.cpp:59-83` (warp arm also covers `wmtype > TRANSLATION` + mode 15 GLOBALMV; `motionMode` from `block_mi.motion_mode` :72/:166; `getShearParams` :83); `src/l19_encoder/forced_inter_driver.{h,cpp}` `encodeSearchedInterGmRotFrame` (`:873`; oracle :948-975; header :1005-1006; TU :1009); new `tests/test_p2_14b_gm_rot_artifact.cpp` (1 case `:82`; l19 25 -> 26 cases / 81,509 -> 83,322 assertions); `src/l8_bitstream/bitstream.cpp:671` `scrub[16]` -> `scrub[256]`; `tests/test_bitstream.cpp:1427` 19-byte ROTZOOM V6 header + 50-byte TU pin (l8 41 -> 42 cases / 7,123 -> 7,169 assertions); `src/l6_pipeline/tests/test_p2_14b_gm_rot.cpp` (2 cases `:252`/`:381`; l6 380 -> 382 cases / 554,090 -> 554,466 assertions); no l6/l7/l16/l18 src change | `gmrot`: applied 1, wmtype 2 ROTZOOM, estWmtype 2, 64 correspondences, refSad 91,890, est == field wmmat (-221184, 228352, 65418, 6908, -6908, 65418); `dtrace6`: 12 candidates, all compiled-SVT == port costs, chosen index 2 (GLOBALMV) at every leaf; per-leaf ME triple / MV / chosen / nc: TL GLOBALMV (-15,15), TR (-15,-12), BL (12,15), BR (12,-12) (full table below); E2 header byte mutations 937^0x40 / 939^0x04 / 943^0x10 (frame 1 dropped; libaom `zero_bit out of range` for 937^0x40), 940^0x20 -> F1 4,881/6,144; RED decode gate (adapter arm disabled) F1 5,926/6,144; M5 swap-on-ROTZOOM (field wmmat[0] 229,376 == -221,184, GLOBALMV MV -2,621,400 == 1,048,561, luma 105,458,896 == 1,675,360, cost 13,499,007,679 == 214,715,071); M6 shear-gate arm dropped (l6 12 asserts fail, TL GLOBALMV luma 2,253,936 == 1,675,360, cost 288,772,799 == 214,715,071); l17 201/201 / 165,833; l8 42/42 / 7,169; l6 382/382 / 554,466; l19 26/26 / 83,322; l5 221/221 / 102,080; l16 363/363 / 7,066,398; l18 151/151 / 1,411,203; ctest 20/20 @ 375.10 s; GATE 442 / 920,805 B diff 0; expected_p2search 60,034 B / 665 diff 0; 19 `.obu` + 8 raws |

| P2-15a `51e0ab7` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 159,894 -> 169,183 B / 3,049 -> 3,234 lines (+185) appends `dt7_emit` :2543 and `emit_inter_grid_ifs_decision` :2607 at :2487-2661 (after the `dtrace6` rows; before the Section 15 banner now at :2663; called :3232; anchors at `51e0ab7`); 4 `dtrace7` rows at 6,579-6,582 (nc 2/1/2/2 = 7 candidates); `expected_rdo` 663,938 -> 664,574 B / 6,578 -> 6,582 lines; `expected_p2search` unchanged | full P2-15a rows above (l8 SPS/header; l6 IFS decision surface; l19 artifact F1) | `dtrace7` 4 rows / 7 candidates (compiled-SVT == port on all 7); `-InterSearchF 64` 6/6 planes; l6 384/384 / 554,731; l8 43/43 / 7,246; l19 27/27 / 83,614 | l6/l8/l19 counts in the P2-15a paragraph; M1-M4/M6-M8 killed; `expected_rdo` 664,574 B / 6,582 lines; GATE/p2search unchanged; 20 `.obu` + 9 raws |

| P2-15b `e75d75b` | G2 `golden_rdo`: no extract/shim/`svt_rdo_gen.c` edit; `main_rdo.c` 169,183 -> 176,433 B / 3,234 -> 3,374 lines (+140) appends `dt8_emit` :2683 and `emit_inter_grid_ii_decision` :2745 at :2663-2800 (after the `dtrace7` rows; before the Section 15 banner now at :2801-2802; called :3372; anchors at `e75d75b`); 4 `dtrace8` rows at 6,583-6,586 (83/53/53/53 tokens; nc 4/2/2/2 = 10 candidates); `expected_rdo` 664,574 -> 665,380 B / 6,582 -> 6,586 lines (+806 B / +4 rows; the 664,574-byte prefix byte-identical; sha256 `848C7B3B...941B1F`); `expected_p2search` unchanged | l7 `inter_symbols.{h,cpp}` + 3 `.inc` extracts + `writeInterIntraBlock`; l6 `enableInterintra` + TL 32x32 II injection/prediction/emission + real II CDF copies + `interintraLevel`; l19 adapter II arm + `encodeSearchedInterIiFrame`; new `test_p2_15_ii.cpp` + `test_p2_15b_ii_artifact.cpp` | 4 `dtrace8` rows / 10 candidates (compiled-SVT == port on all 10); `-InterSearchII 64` 6/6 planes (ffmpeg 8.0.1) + libaom 0/12,288; artifact F2 333 B + raw 12,288 B; GATE 442 / 920,805 B and `expected_p2search` 665 / 60,034 B unchanged; l7 103/103 / 97,676; l6 386/386 / 555,030; l19 28/28 / 84,027 | M1-M4 killed; ctest 20/20 @ 373.69 s; expected_rdo 665,380 B / 6,586 lines; 21 `.obu` + 10 raws |

`dtrace2` rows (P2-11a; q100, lambda 33,847; artifact-B cell; lines
6,498-6,501; the row's ME triple is meMv/meFpMv/meSad):

| leaf | neighbour(s) | modeCtx | refMvCount | weights | nrc[LAST] | cands | chosen | costs |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 2 | NEWMV mv (0,-36) pred (0,0) drl 0 | 15154838 / 2516230 |
| 1 TR | left = TL | 50 | 1 | 688 | 1 | 1 | NEARESTMV mv (0,-36) | 3067144 |
| 2 BL | above = TL | 50 | 1 | 692 | 1 | 2 | NEWMV mv (-18,-32) pred (0,-36) drl 0 | 38616328 / 24031802 |
| 3 BR | above = TR, left = BL | 84 | 2 | 692/688 | 2 | 2 | NEWMV mv (-26,-32) pred (-18,-32) drl 1 | 105597429 / 62173838 |

`dtrace3` rows (P2-13a; q100, lambda 33,847; artifact-D cell; lines
6,562-6,565; the row's ME triple is meMv/meFpMv/meSad; all four leaves
`rf0` LAST and `rf1` -1; `mm` 0 SIMPLE / 1 OBMC_CAUSAL; `npr` 0 on every
candidate; ME triples are (0,-36)/(0,-32)/838, (0,-36)/(0,-32)/954,
(-18,-44)/(-24,-32)/138,012 and (-26,-44)/(-32,-32)/379,024):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 2 | NEWMV mv (0,-36) pred (0,0) drl 0 SIMPLE | 2,516,230 |
| 1 TR | left = TL | 50 | 1 | 688 | 1 | 1 | 2 | NEARESTMV mv (0,-36) SIMPLE | 3,078,713 |
| 2 BL | above = TL | 50 | 1 | 692 | 1 | 1 | 4 | NEWMV mv (64,-64) pred (0,-36) drl 0 OBMC | 25,855,081 |
| 3 BR | above = TR, left = BL | 84 | 2 | 692/688 | 2 | 2 | 4 | NEWMV mv (72,-64) pred (64,-64) drl 1 OBMC | 85,308,029 |

Candidate matrix (mode 13 = NEARESTMV, 16 = NEWMV; mv/pred are (x,y)
decoded from the row's packed 16.16 form; `lumaDist -> fastCost`):

| leaf | cand | mode | MV | pred | drl | mm | npr | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | (0,0) | (0,0) | 0 | 0 SIMPLE | 0 | 117,184 | 15,154,838 |
| 0 TL | 1 | NEWMV | (0,-36) | (0,0) | 0 | 0 SIMPLE | 0 | 16,112 | 2,516,230 |
| 1 TR | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 0 SIMPLE | 0 | 23,568 | 3,078,713 |
| 1 TR | 1 | NEARESTMV | (0,-36) | (0,0) | 0 | 1 OBMC | 0 | 23,568 | 3,142,903 |
| 2 BL | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 0 SIMPLE | 0 | 3,137,616 | 401,676,857 |
| 2 BL | 1 | NEARESTMV | (0,-36) | (0,0) | 0 | 1 OBMC | 0 | 3,137,616 | 401,741,047 |
| 2 BL | 2 | NEWMV | (-18,-44) | (0,-36) | 0 | 0 SIMPLE | 0 | 2,301,984 | 295,148,964 |
| 2 BL | 3 | NEWMV | (64,-64) | (0,-36) | 0 | 1 OBMC | 0 | 196,352 | 25,855,081 |
| 3 BR | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 0 SIMPLE | 0 | 8,741,424 | 1,118,973,734 |
| 3 BR | 1 | NEARESTMV | (0,-36) | (0,0) | 0 | 1 OBMC | 0 | 7,853,760 | 1,005,416,932 |
| 3 BR | 2 | NEWMV | (-26,-44) | (0,-36) | 0 | 0 SIMPLE | 0 | 6,327,840 | 810,519,483 |
| 3 BR | 3 | NEWMV | (72,-64) | (64,-64) | 1 | 1 OBMC | 0 | 663,568 | 85,308,029 |

`dtrace4` rows (P2-13b; q100, lambda 33,847; artifact-D2 cell; lines
6,566-6,569; the row's ME triple is meMv/meFpMv/meSad; all four leaves
`rf0` LAST and `rf1` -1; `mm` 0 SIMPLE / 1 OBMC_CAUSAL / 2 WARPED_CAUSAL;
ME triples are (720882, 1114096, 23860), (-720908, -983056, 5756),
(1310734, 1048584, 1342) and (-852000, -983064, 62633)):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 2 | NEWMV (-14,10) SIMPLE npr 0 | 52,790,078 |
| 1 TR | left = TL | 50 | 1 | 688/0/0/0 | 1 | 1 | 6 | NEWMV (-14,-12) pred (-14,10) WARPED drl 0 | 2,956,310 |
| 2 BL | above = TL, top-right = TR | 50 | 2 | 688/644/0/0 | 1 | 1 | 6 | NEARESTMV (-14,10) WARPED npr 2 | 1,161,186 |
| 3 BR | above = TR, left = BL | 84 | 2 | 692/688/0/0 | 2 | 2 | 6 | NEWMV (-15,-21) pred (-14,-12) OBMC drl 1 | 82,696,052 |

Candidate matrix (mode 13 = NEARESTMV, 16 = NEWMV; mv/pred are (x,y)
decoded from the row's packed 16.16 form; `lumaDist -> fastCost`; 20 rows,
nc 2/6/6/6; the `2fe6b64` message's "26 candidates" does not match this
table):

| leaf | cand | mode | MV | pred | drl | mm | npr | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | (0,0) | (0,0) | 0 | 0 SIMPLE | 0 | 945,040 | 121,120,406 |
| 0 TL | 1 | NEWMV | (-14,10) | (0,0) | 0 | 0 SIMPLE | 0 | 408,000 | 52,790,078 |
| 1 TR | 0 | NEARESTMV | (-14,10) | (0,0) | 0 | 0 SIMPLE | 1 | 3,002,400 | 384,368,482 |
| 1 TR | 1 | NEARESTMV | (-14,10) | (0,0) | 0 | 2 WARPED | 1 | 3,026,624 | 387,565,538 |
| 1 TR | 2 | NEARESTMV | (-14,10) | (0,0) | 0 | 1 OBMC | 1 | 3,002,400 | 384,476,633 |
| 1 TR | 3 | NEWMV | (-12,-12) | (-14,10) | 0 | 0 SIMPLE | 1 | 114,560 | 15,148,776 |
| 1 TR | 4 | NEWMV | (-14,-12) | (-14,10) | 0 | 2 WARPED | 1 | 19,248 | 2,956,310 |
| 1 TR | 5 | NEWMV | (-22,-12) | (-14,10) | 0 | 1 OBMC | 1 | 107,856 | 14,439,208 |
| 2 BL | 0 | NEARESTMV | (-14,10) | (0,0) | 0 | 0 SIMPLE | 2 | 19,984 | 2,619,234 |
| 2 BL | 1 | NEARESTMV | (-14,10) | (0,0) | 0 | 2 WARPED | 2 | 7,840 | 1,161,186 |
| 2 BL | 2 | NEARESTMV | (-14,10) | (0,0) | 0 | 1 OBMC | 2 | 19,984 | 2,727,385 |
| 2 BL | 3 | NEWMV | (14,20) | (-14,10) | 0 | 0 SIMPLE | 2 | 17,232 | 2,785,921 |
| 2 BL | 4 | NEWMV | (10,17) | (-14,10) | 0 | 2 WARPED | 1 | 19,136 | 3,049,663 |
| 2 BL | 5 | NEWMV | (14,18) | (-14,10) | 0 | 1 OBMC | 2 | 16,800 | 2,797,856 |
| 3 BR | 0 | NEARESTMV | (-14,10) | (0,0) | 0 | 0 SIMPLE | 3 | 4,617,824 | 591,152,207 |
| 3 BR | 1 | NEARESTMV | (-14,10) | (0,0) | 0 | 2 WARPED | 3 | 3,979,696 | 509,568,208 |
| 3 BR | 2 | NEARESTMV | (-14,10) | (0,0) | 0 | 1 OBMC | 3 | 2,225,920 | 285,096,647 |
| 3 BR | 3 | NEWMV | (-32,-14) | (-14,-12) | 1 | 0 SIMPLE | 3 | 1,050,432 | 134,945,086 |
| 3 BR | 4 | NEWMV | (-35,-17) | (-14,-12) | 1 | 2 WARPED | 1 | 1,018,192 | 131,010,606 |
| 3 BR | 5 | NEWMV | (-15,-21) | (-14,-12) | 1 | 1 OBMC | 3 | 642,176 | 82,696,052 |

`dtrace5` rows (P2-14a; q100, lambda 33,847; artifact-E cell; lines
6,570-6,573; same header fields; all four leaves `rf0` LAST, `rf1` -1,
SIMPLE, npr 0; ME triple of every leaf is (-983072, -983072, meSad) with
meSad 192398 / 315661 / 234777 / 165491):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 3 | GLOBALMV (-32,-16) | 393,728,703 |
| 1 TR | left = TL | 51 | 1 | 688/0/0/0 | 1 | 1 | 2 | NEARESTMV (-32,-16) | 646,405,439 |
| 2 BL | above = TL | 51 | 1 | 692/0/0/0 | 1 | 1 | 2 | NEARESTMV (-32,-16) | 480,755,007 |
| 3 BR | above = TR, left = BL | 85 | 1 | 740/0/0/0 | 2 | 2 | 2 | NEARESTMV (-32,-16) | 338,867,989 |

Candidate matrix (mode 13 = NEARESTMV, 15 = GLOBALMV, 16 = NEWMV; 9 rows,
nc 3/2/2/2; the `b19692f` message's "11 candidates" does not match this
table):

| leaf | cand | mode | MV | pred | drl | mm | npr | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | (0,0) | (0,0) | 0 | 0 SIMPLE | 0 | 47,220,224 | 6,044,343,958 |
| 0 TL | 1 | NEWMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 3,073,904 | 394,030,021 |
| 0 TL | 2 | GLOBALMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 3,073,904 | 393,728,703 |
| 1 TR | 0 | NEARESTMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 5,049,776 | 646,405,439 |
| 1 TR | 1 | GLOBALMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 5,049,776 | 646,527,936 |
| 2 BL | 0 | NEARESTMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 3,755,632 | 480,755,007 |
| 2 BL | 1 | GLOBALMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 3,755,632 | 480,877,504 |
| 3 BR | 0 | NEARESTMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 2,647,056 | 338,867,989 |
| 3 BR | 1 | GLOBALMV | (-32,-16) | (0,0) | 0 | 0 SIMPLE | 0 | 2,647,056 | 338,972,835 |

`gmrot` row (P2-14b; 18 tokens; line 6,574): `gmrot applied wmtype estWmtype
correspondences refSad estWmmat[0..5] fieldWmmat[0..5]`:

| applied | wmtype | estWmtype | correspondences | refSad | est wmmat | field wmmat |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 2 ROTZOOM | 2 | 64 | 91,890 | (-221184, 228352, 65418, 6908, -6908, 65418) | (-221184, 228352, 65418, 6908, -6908, 65418) |

est == field (the AV1 spec wmmat[0]/[1] swap is TRANSLATION-only, so a
non-translation model is unchanged by `set_global_motion_field`).

`dtrace6` rows (P2-14b; q100, lambda 33,847; artifact-E2 cell; lines
6,575-6,578; same header fields as `dtrace5`; all four leaves `rf0` LAST,
`rf1` -1, SIMPLE, npr 0; ME triple of every leaf is (meMv, meFpMv, meSad):
TL (983028, 1114104, 692158), TR (-720910, -983056, 863291), BL (786444,
524304, 647630), BR (-917490, -1048560, 454579)):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 3 | GLOBALMV (-15,15) | 214,715,071 |
| 1 TR | left = TL | 51 | 1 | 688/0/0/0 | 1 | 1 | 3 | GLOBALMV (-15,-12) | 329,956,288 |
| 2 BL | above = TL | 51 | 2 | 688/644/0/0 | 1 | 1 | 3 | GLOBALMV (12,15) | 230,435,776 |
| 3 BR | above = TR, left = BL | 85 | 3 | 688/688/4/0 | 2 | 2 | 3 | GLOBALMV (12,-12) | 171,608,227 |

Candidate matrix (mode 13 = NEARESTMV, 15 = GLOBALMV, 16 = NEWMV; 12 rows,
nc 3/3/3/3; the `47a36bb` message's "12 measured candidates" matches this
table). The GLOBALMV MVs are the shear-quad values at the leaf centres
(independent transcription in `test_p2_14b_gm_rot.cpp:238`, `:359-374`):

| leaf | cand | mode | MV | pred | drl | mm | npr | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | (0,0) | (0,0) | 0 | 0 SIMPLE | 0 | 27,323,072 | 3,497,508,502 |
| 0 TL | 1 | NEWMV | (-12,14) | (0,0) | 0 | 0 SIMPLE | 0 | 12,079,904 | 1,546,806,813 |
| 0 TL | 2 | GLOBALMV | (-15,15) | (0,0) | 0 | 0 SIMPLE | 0 | 1,675,360 | 214,715,071 |
| 1 TR | 0 | NEARESTMV | (-15,15) | (0,0) | 0 | 0 SIMPLE | 0 | 51,268,512 | 6,562,403,647 |
| 1 TR | 1 | NEWMV | (-14,-12) | (-15,15) | 0 | 0 SIMPLE | 0 | 14,991,712 | 1,919,391,046 |
| 1 TR | 2 | GLOBALMV | (-15,-12) | (0,0) | 0 | 0 SIMPLE | 0 | 2,576,560 | 329,956,288 |
| 2 BL | 0 | NEARESTMV | (-15,15) | (0,0) | 0 | 0 SIMPLE | 0 | 38,273,536 | 4,899,046,719 |
| 2 BL | 1 | NEWMV | (12,12) | (-15,15) | 0 | 0 SIMPLE | 0 | 11,387,984 | 1,458,187,109 |
| 2 BL | 2 | GLOBALMV | (12,15) | (0,0) | 0 | 0 SIMPLE | 0 | 1,799,056 | 230,435,776 |
| 3 BR | 0 | NEARESTMV | (-15,-12) | (0,0) | 0 | 0 SIMPLE | 0 | 27,439,520 | 3,512,303,381 |
| 3 BR | 1 | NEWMV | (14,-14) | (12,15) | 1 | 0 SIMPLE | 0 | 7,873,520 | 1,008,386,951 |
| 3 BR | 2 | GLOBALMV | (12,-12) | (0,0) | 0 | 0 SIMPLE | 0 | 1,339,520 | 171,608,227 |

`dtrace7` rows (P2-15a; q100, lambda 33,847; artifact-F1 cell; lines
6,579-6,582; layout: `dtrace7 leaf lambda nc meMv meFpMv meSad modeCtx
refMvCount ov ifsc` + w0..w3 + nrc0..nrc7 + 10-token candidates `mode rf0 rf1
mv0 pred0 drl mm npr filt lumaDist` x nc + `chosen` + costs x nc; 46/35/46/46
tokens; nc 2/1/2/2 = 7 candidates; all four leaves `rf0` LAST, `rf1` -1,
SIMPLE, npr 0; ME triples TL (-2359296, -2097152, 838), TR (-2359296,
-2097152, 954), BL (-2031634, -2031640, 11750), BR (-2031642, -2031648,
30341); `filt` is the IFS-selected filter pack; `ifsc` 3/1/1/1 is the
switchable-interp context dir 0):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | ifsc | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 3 | 2 | NEWMV (0,-36) | 1,578,508 |
| 1 TR | left = TL | 50 | 1 | 688/0/0/0 | 1 | 1 | 1 | 1 | NEARESTMV (0,-36) | 1,448,173 |
| 2 BL | above = TL | 50 | 1 | 692/0/0/0 | 1 | 1 | 1 | 2 | NEWMV (-18,-32) pred (0,-36) | 24,077,855 |
| 3 BR | above = TR, left = BL | 84 | 2 | 692/688/0/0 | 2 | 2 | 1 | 2 | NEWMV (-26,-32) pred (-18,-32) drl 1 | 62,121,587 |

Candidate matrix (mode 13 = NEARESTMV, 16 = NEWMV; mv/pred are (x,y)
decoded from the row's packed 16.16 form; `filt` = filter pack, dir 0 in
the low 16 bits; `lumaDist -> fastCost`; 7 rows, nc 2/1/2/2; the `51e0ab7`
message's "7 candidates" matches this table):

| leaf | cand | mode | MV | pred | drl | filt | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | (0,0) | (0,0) | 0 | 0 (EIGHTTAP_REGULAR) | 117,184 | 15,162,044 |
| 0 TL | 1 | NEWMV | (0,-36) | (0,0) | 0 | 65537 (SMOOTH/SMOOTH) | 8,016 | 1,578,508 |
| 1 TR | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 65537 (SMOOTH/SMOOTH) | 10,848 | 1,448,173 |
| 2 BL | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 0 (EIGHTTAP_REGULAR) | 301,296 | 38,702,863 |
| 2 BL | 1 | NEWMV | (-18,-32) | (0,-36) | 0 | 65537 (SMOOTH/SMOOTH) | 184,352 | 24,077,855 |
| 3 BR | 0 | NEARESTMV | (0,-36) | (0,0) | 0 | 131074 (SHARP/SHARP) | 818,608 | 105,159,363 |
| 3 BR | 1 | NEWMV | (-26,-32) | (-18,-32) | 1 | 65537 (SMOOTH/SMOOTH) | 482,944 | 62,121,587 |

All four chosen leaves pick pack 0x00010001 (EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH,
65537); the non-chosen candidates exercise EIGHTTAP_REGULAR (0) and
MULTITAP_SHARP (0x00020002 = 131074). Compiled-SVT and port costs match on
all 7 candidates.

`dtrace8` rows (P2-15b; q100, lambda 33,847; artifact-F2 cell; lines
6,583-6,586; layout: `dtrace8 leaf lambda nc meMv meFpMv meSad modeCtx
refMvCount ov` + w0..w3 + nrc0..nrc7 + 14-token candidates `mode rf0 rf1 mv0
pred0 drl mm npr filt iiUsed iiMode useWedge iiWedge luma` x nc + `chosen` +
costs x nc; 83/53/53/53 tokens; nc 4/2/2/2 = 10 candidates; all leaves
`rf0` LAST, `filt` 0, `mm` 0 SIMPLE, `npr` 0; `rf1` -1 for ordinary
candidates and 0 = INTRA_FRAME for the two TL inter-intra twins; `iiUsed` 1,
`iiMode` 0 (DC), `useWedge` 0 and `iiWedge` 0 on the twins only; ME triples
TL (-262118, 24, 47780), TR (-393180, 24, 44924), BL (-1834992, -2097128,
56116), BR (-1834992, -2097128, 146532); `ov` 0/1/1/2; modeCtx 0/50/50/84;
refMvCount 0/1/2/2; weights 0/0/0/0, 688, 688/644, 692/688; nrc[LAST]
0/1/1/2):

| leaf | neighbours | modeCtx | refMvCount | weights | nrc[LAST] | ov | nc | chosen | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | none | 0 | 0 | 0/0/0/0 | 0 | 0 | 4 | NEWMV (26,-4) inter-intra DC (cand 3) | 2,527,390 |
| 1 TR | left = TL | 50 | 1 | 688/0/0/0 | 1 | 1 | 2 | NEWMV (36,-6) pred (26,-4) | 101,195,302 |
| 2 BL | above = TL | 50 | 2 | 688/644/0/0 | 1 | 1 | 2 | NEARESTMV (26,-4) | 93,273,222 |
| 3 BR | above = TR, left = BL | 84 | 2 | 692/688/0/0 | 2 | 2 | 2 | NEARESTMV (26,-4) | 254,376,308 |

Candidate matrix (mode 13 = NEARESTMV, 16 = NEWMV; mv/pred are (x,y) decoded
from the row's packed 16.16 form (high 16 = y/row, low 16 = x/col); TL c0/c1
are the ordinary NEARESTMV and its inter-intra twin, c2/c3 the ordinary
NEWMV and its twin; `refs` is rf0/rf1; 10 rows, nc 4/2/2/2; the `e75d75b`
message's "all 10 candidates" matches this table):

| leaf | cand | mode | refs | MV | pred | drl | ii | lumaDist | fastCost |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 TL | 0 | NEARESTMV | LAST | (0,0) | (0,0) | 0 | - | 776,928 | 99,606,037 |
| 0 TL | 1 | NEARESTMV | LAST+INTRA | (0,0) | (0,0) | 0 | used, DC | 31,632 | 4,438,930 |
| 0 TL | 2 | NEWMV | LAST | (26,-4) | (0,0) | 0 | - | 789,184 | 101,536,545 |
| 0 TL | 3 | NEWMV | LAST+INTRA | (26,-4) | (0,0) | 0 | used, DC | 13,872 | 2,527,390 |
| 1 TR | 0 | NEARESTMV | LAST | (26,-4) | (0,0) | 0 | - | 798,368 | 102,245,510 |
| 1 TR | 1 | NEWMV | LAST | (36,-6) | (26,-4) | 0 | - | 787,552 | 101,195,302 |
| 2 BL | 0 | NEARESTMV | LAST | (26,-4) | (0,0) | 0 | - | 728,272 | 93,273,222 |
| 2 BL | 1 | NEWMV | LAST | (16,-28) | (26,-4) | 0 | - | 959,312 | 123,350,874 |
| 3 BR | 0 | NEARESTMV | LAST | (26,-4) | (0,0) | 0 | - | 1,986,816 | 254,376,308 |
| 3 BR | 1 | NEWMV | LAST | (16,-28) | (26,-4) | 0 | - | 2,530,496 | 324,473,532 |

Chosen 3/1/0/0. The TL II twins are the only `iiUsed` 1 candidates; the
chosen TL block is the 32x32 inter-intra DC block (cost 2,527,390 vs the
ordinary NEWMV 101,536,545 and NEARESTMV 99,606,037). Compiled-SVT and port
costs match on all 10 candidates. The `dtrace8` fixture is the blended-CS4
source `s1'(x,y) = (shifted + 128 + 1) >> 1`, so the DC blend of the inter
prediction and 128 reproduces the source; TR's chosen NEWMV predicts from
the TL MV (26,-4), and BL/BR choose the inherited NEARESTMV (26,-4).

`refs` rows (P2-12a; lines 6,502-6,513; q100; `compType` 8 = the BIDIR
compound LAST+BWDREF; neighbour state 0 = none, 1 = single ALTREF, 2 =
compound group 0 idx 0, 3 = compound group 1 idx 1; the row echoes the
above/left states, compType and 8 nrc counts (index 1 = LAST_FRAME), then
bLast / bBwd / bComp = `estimate_ref_frame_type_bits` and efn[LAST] /
efn[BWDREF] / efn[comp] = `estimate_ref_frames_num_bits`; the three nrc
fixtures are all-zero, nrc[1]=1 and nrc[1]=2):

| case | above | left | nrc fixture | bLast | bBwd | bComp | efn LAST | efn BWDREF | efn comp |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | none | 1 (ALTREF) | all 0 | 1069 | 1605 | 1943 | 1297 | 1833 | 2922 |
| 1 | none | 1 (ALTREF) | nrc[1]=1 | 128 | 2827 | 1377 | 356 | 3055 | 2356 |
| 2 | none | 1 (ALTREF) | nrc[1]=2 | 128 | 2827 | 1377 | 356 | 3055 | 2356 |
| 3 | 1 (ALTREF) | 2 (compound g0 i0) | all 0 | 1069 | 1605 | 1893 | 1901 | 2437 | 2182 |
| 4 | 1 (ALTREF) | 2 (compound g0 i0) | nrc[1]=1 | 128 | 2827 | 1327 | 960 | 3659 | 1616 |
| 5 | 1 (ALTREF) | 2 (compound g0 i0) | nrc[1]=2 | 128 | 2827 | 1327 | 960 | 3659 | 1616 |
| 6 | 2 (compound g0 i0) | 3 (compound g1 i1) | all 0 | 1069 | 1605 | 2554 | 2861 | 3397 | 2624 |
| 7 | 2 (compound g0 i0) | 3 (compound g1 i1) | nrc[1]=1 | 128 | 2827 | 1988 | 1920 | 4619 | 2058 |
| 8 | 2 (compound g0 i0) | 3 (compound g1 i1) | nrc[1]=2 | 128 | 2827 | 1988 | 1920 | 4619 | 2058 |
| 9 | 3 (compound g1 i1) | none | all 0 | 1069 | 1605 | 2554 | 1901 | 2437 | 2843 |
| 10 | 3 (compound g1 i1) | none | nrc[1]=1 | 128 | 2827 | 1988 | 960 | 3659 | 2277 |
| 11 | 3 (compound g1 i1) | none | nrc[1]=2 | 128 | 2827 | 1988 | 960 | 3659 | 2277 |

`cmp` rows (P2-12a + P2-12b; lines 6,514-6,518; q100, lambda 33,847).
The row echoes the above/left states, 8 nrc counts, enableMasked /
enableJnt / bsize, modeCtx x3, refMvCount x3, weights x3x4, nc, then the
per-candidate 15-token tuple (mode rf0 rf1 mv0 mv1 pred0 pred1 drl cgi ci
ctype wedgeIdx maskType wedgeSign lumaDist) and per-candidate 4-token
(fastCost lumaRate chromaRate compoundRate). It does NOT echo a chosen
index: the strict-< first-min argmin is computed by the replay; cases 12-15
select index 6 among 15 candidates (costs below are the argmin cost):

| case | bsize | masked | neighbours | weights (above/left) | nc | argmin | min fastCost | round | note |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 12 | 32x32 | 1 | none / none | 0 / 0 | 15 | 6 | 7,822,712 | 15-cand | state 0 |
| 13 | 32x32 | 1 | state 3 / state 3 | 692/688/300, 688 / 692/688/300 | 15 | 6 | 7,816,432 | 15-cand | compound neighbours |
| 14 | 32x32 | 0 | none / none | 0 / 0 | 15 | 6 | 7,812,597 | 15-cand | masked off |
| 15 | 8x8 | 1 | none / none | 0 / 0 | 15 | 6 | 7,822,712 | 15-cand | BLOCK_8X8 |
| 16 | 64x64 | 1 | none / none | 0 / 0 | 7 | 2 | 274,676 | 7-cand | hybrid artifact-C cell |

artifact-C frame-2 cell, `cmp` 16 (P2-12b; hybrid row as `dtrace` case 0:
candidate list + lumaFastDist measured on the port driver; costs/rates
compiled-SVT; chosen index 2 = NEAREST_NEARESTMV compound AVERAGE on
LAST+BWDREF at MV (0,0)/(0,0)):

| cand | mode / refs / compound | MV | lumaFastDist | fastCost | lumaRate | compoundRate |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | NEARESTMV LAST | (0,0) | 3,711,680 | 475,265,399 | 2,577 | 0 |
| 1 | NEARESTMV BWDREF | (0,0) | 3,720,592 | 476,441,568 | 3,113 | 0 |
| 2 | NEAREST_NEARESTMV LAST+BWDREF AVERAGE (group 0) | (0,0)/(0,0) | 0 | 274,676 | 4,155 | 153 |
| 3 | NEAREST_NEARESTMV LAST+BWDREF DIFFWTD (group 1, mask type 0) | (0,0)/(0,0) | 348,496 | 44,987,407 | 5,747 | 1,745 |
| 4 | NEW_NEARESTMV LAST+BWDREF AVERAGE (group 0) | (8,6)/(0,0) | 318,656 | 41,516,009 | 11,013 | 153 |
| 5 | NEW_NEARESTMV LAST+BWDREF DIFFWTD (group 1, mask type 0) | (8,6)/(0,0) | 530,288 | 68,710,148 | 12,605 | 1,745 |
| 6 | NEWMV LAST | (8,6) | 3,024,288 | 387,593,630 | 7,333 | 0 |

DIFFWTD candidates 3/5 carry compoundRate 1,745 (group 1: comp_group_idx +
1 mask literal; no compound_type symbol at 64x64 because wedge is not
signalable); average candidates 2/4 carry 153. The l19 artifact test pins
chosen index 2 / cost 274,676 from the driver trace, and the l6 replay pins
the argmin over the 7 candidates.

Named deviations and findings (P2-1..P2-15b):

- P2-15a deviations and the P2-15b bsize correction: IFS is wired for the
  single-reference LAST 2x2-of-32x32 8-bit 4:2:0 cell; `enable_dual_filter
  = 0` (one filter symbol per leaf, dir 0; the single-direction filter sets
  {0,0},{1,1},{2,2}; the 9-set dual-filter arm is implemented in l17 but not
  exercised by any artifact and the G2 rows keep dual off); the frame-header
  `interpolationFilter` is plumbed as a value and only 0 and 4 SWITCHABLE are
  emitted; dtrace7's IFS rate relies on the real `switchable_interp_fac_bits`
  table (the pre-IFS sentinel 777 for `[0][0]` stays for the other emitters);
  F1 keeps `enable_interintra_compound = 0`; BL/BR NEARESTMV candidates read
  the flat CS4 region so they pick REGULAR/SHARP while all four chosen
  leaves pick SMOOTH/SMOOTH. P2-15b inter-intra is NOT landed. The earlier
  brief assumed a 64x64 inter-intra leaf; that is wrong: reference
  `svt_aom_is_interintra_allowed` (`entropy_coding.c:4923-4928`) requires
  `svt_aom_is_interintra_allowed_bsize` = `bsize >= BLOCK_8X8 && bsize <=
  BLOCK_32X32` (`mode_decision.h:142-147`; ported twin
  `isInterIntraAllowedBsize` at `src/l16_rdo/rate_est.cpp:1033-1035`);
  `getIiMask(BLOCK_64X64, 0) == nullptr` is pinned at
  `src/l17_inter/tests/test_enc_prediction.cpp:1189`; `intrapred_buf` is
  32*32 per mode (`md_process.c:366`). F2 must therefore be a top-left 32x32
  leaf. `is_interintra_wedge_used(BLOCK_32X32)` is true
  (`wedge_params_lookup[BLOCK_32X32].bits = 4`, `inter_prediction.c:2011`),
  so a non-wedge 32x32 inter-intra block still emits the `wedge_interintra`
  flag (value 0); only the wedge mask/index path is avoidable, and the
  wedge-arm G2 row + the wedge mask family remain named gaps (the
  `svt_aom_is_interintra_wedge_used` predicate itself is already extracted;
  the ~700-line wedge-mask family is not).

- P2-15b deviations and named gaps: inter-intra is wired for the top-left
  32x32 leaf only (artifact-F2 cell); TR/BL/BR inter-intra needs
  current-frame reconstructed neighbour arrays the l6 decision state does
  not carry, so those leaves have no II candidates and still emit session
  flag 0. Non-wedge only (`wedgeModeSq/Nsq = 0`, `use_wedge_interintra = 0`);
  the wedge mask family (`inter_prediction.c` wedge masks, ~700 lines) and
  the wedge-arm G2 row remain the named P2-15b gaps; F2 emits the
  `wedge_interintra` flag 0 and the `wedge_idx` writer path is covered by
  l7 tests only. The l6/l19 top-left intra predictors use the exact AV1
  unavailable-edge
  defaults (DC 128 / V 127 / H 129 / SMOOTH 127-129) instead of the briefed
  constant 128; the emitted cell selects DC, where both agree, and non-DC
  modes are exact at the origin only (any future off-origin II block needs
  real neighbour arrays). II injection runs for the two simple-translation
  candidates of the TL leaf (NEARESTMV and NEWMV); the fixture's blended
  source makes the NEWMV II twin win; the wedge/NEWMV-pred variants and an
  IFS+II combined header are not exercised. Single-ref LAST, 8-bit 4:2:0,
  EIGHTTAP_REGULAR, 64x64 one tile; the II candidate's inter part uses the
  plain single-ref prediction; no hbd arm. TR's chosen NEWMV predicts from
  the TL MV (26,-4); BL/BR choose the inherited NEARESTMV (26,-4); the
  BL/BR NEWMV candidates (16,-28) lose. The l6 dtrace8 replay and the l19
  artifact test pass on first build after generation and are proven
  discriminating by M3 and M1/M2/M4; the TDD RED evidence for the slice is
  the l7 compile RED and the l19 artifact-missing RED.

- subpel_tree carriers: the reference's `MacroBlockD xd` / `AV1Common cm`
  are dropped from the mcomp helpers and both trees; their only consumer
  was the upsampled predictor, which arrives as the injected
  `SubpelVarParams::upsampledPredFn` (l12 owns the real predictor), and
  `is_scaled` stays an explicit helper parameter as in mcomp.c. The
  variance/upsampled callables are caller-supplied dispatch (the A3M
  Ruling 4 precedent).
- OBMC tree: `xd`/`cm`/`mi_row`/`mi_col`/`is_second` are dropped (the
  reference plane for the active is_second slot is pre-resolved by the
  caller into `refBuf` - the S5 ruling); 8-bit only
  (`CONFIG_AV1_HIGHBITDEPTH` is not defined in the pinned tree, so the
  reference's `#else` arm is its compiled path); `single_motion_search`'s
  OBMC arm is NOT wired here (`single_motion_search` is P2-8 and absent
  from src; grep-verified), the l5 callable `findBestObmcSubPixelTreeUp`
  is exported and tested for that arm. RESOLVED in P2-8b `35a6133`:
  `singleMotionSearch` in `src/l16_rdo/inter_search.cpp` wires the OBMC
  arm to `findBestObmcSubPixelTreeUp` (forcedStop 0, itersPerStep 2,
  USE_8_TAPS 2); the sentence above is the dated P2-4 state.
- `md_subpel_search` derivation: its parameter derivation is transcribed
  in `main_p2search.c` (the tree itself is compiled SVT); the l6 binding is
  test-side (`test_md_subpel_tree.cpp`; P2-8 owns the driver); the
  `readRefineMeMvs` golden uses only the 4 `g4c_mdc` rows with allow_hp ==
  0 and an unclipped fullpel ME mv (ref border 32).
- S2 survivor (P2-3): dropping the `skipDiagRefinement &&` guard on the
  post-round org_error MIN update survived on the current fixtures; the
  threshold and org_error init are pinned by S1, the MIN guard alone is
  not independently discriminated.
- P2-5 GM surface: no golden rows appended - the GM surface is a
  transcription oracle (the design's acceptable fallback); named
  equivalences: the single-ref and general candidate paths are
  output-identical for `numOfRef` [1,0], and GM thresholds 4 -> 5 and
  32 -> 33 are equivalent because the compared quantities are multiples
  of 4.
- P2-6 4 exempt cells: `sr_inter_swi[0]` (ref: drl row-2 terminator; port:
  own cost), `sr_inter_mm[0]` (ref: switchable_interp row-11 terminator;
  port: inter_intra_mode row-3 terminator), `sr_inter_fi[0]` (ref:
  intra_inter row-3 terminator; port: own/uv terminator), `sr_inter_ib[0]`
  (ref: inter_intra_mode row-3 terminator; port: own/sgrproj terminator),
  each a reference layout-UB landing vs the port's struct order, exempted
  and pinned divergent by a dedicated test; everything else strict
  (`sr_inter_ii_m[0][0]` and `sr_inter_cm[0][0]` match strictly).
- P2-6 `initFrameRateTables` split (33 nb): the reference's frame-context
  selection arm (md_config_process.c:303-314: primary-ref copy, else
  `svt_av1_default_coef_probs` + `svt_aom_init_mode_probs`) is NOT ported
  here; it stays with the l6/l7 frame-context owner because the port's
  FRAME_CONTEXT is split across l7 `EcFrameContext` + `InterFc` (and the
  compound/wedge/inter-intra default CDF tables are P2-12/P2-15 extracts),
  and the default-probs pair are l7 landed twins. The landed function is
  the derivation tail (:318-330) over caller-selected cdf carries, with
  the `NmvRateCtx` split (the nmv/dv family lives in `md_inject.h`, not in
  `MdRateEstimationContext`).
- P2-6 struct layout: `MdRateEstimationContext` gains `onePastGuard` (1
  int) before `initialized` - the reference's motion_mode1 row-21
  terminator lands on `nmv_vec_cost[0]` and inter_intra_mode row-3 on
  `intrabc[0]`; the port's nmv fields are elsewhere and its intrabc sits
  earlier, so the guard keeps the port-side one-past writes in bounds and
  `initialized == 1`. `motion_mode`/`motion_mode1` are declared at the end
  of the inter block (the reference declares them early and fills them
  late) so the other cross-family landings match.
- P2-6 `estimateIntraInterRate` is kept as its own entry for the
  intra-frame callers (pipeline's `initRdliteFrameCtx` calls
  `estimateSyntaxRate(is_i_slice = true)` then `estimateIntraInterRate`;
  the reference has no separate entry and its I-slice path leaves
  intra_inter unwritten). `estimateSyntaxRate`'s is_i_slice=true branch is
  unchanged (the old 4 golden rows replay byte-identical).
- P2-6 shim FRAME_CONTEXT: inter CDF families added; no default CDF tables
  in the generator - the sr_inter rows drive all inter cdfs from the
  deterministic LCG fixture like the intra rows. The wedge-bits shim is
  the `wedge_params_lookup` bits column only (no codebook/masks web).
- P2-7 (inter fast costs) did NOT land this round (`87ab7cf` item 8): the
  surface needs the pred-context family (entropy_coding.c:1701+ and
  entropy_coding.h:144-190), `ModeDecisionCandidate`/pcs/xd carriers and a
  generator extraction; scoped in `5c50c65` (~950+ nb, ERRATA 3).
- P2-7a/P2-7b module boundary: l16_rdo cannot link l7 (`av1_entropy`) or
  l17 (`av1_inter`), so the pred-context family (the l7 twins
  `entropy::getCompIndexContextEnc` etc.) and the inter_prediction.{h,c}
  predicate twins (`isMaskedCompoundType`, `getRelativeDistEnc`,
  `isInterintraWedgeUsed`, `modeContextAnalyzer`, `haveNearmvInInterMode`)
  are duplicated over the l16 carriers `InterBlockMi`/`InterCtxXd`/
  `InterSeqHeader`/`InterCostCtx`; the arithmetic is verbatim and the
  compiled-SVT G2 rows are the oracle (l7-l13 duplication precedent).
- P2-7a commit carries the P2-7b extraction scaffolding in `rdo_shims.h` /
  `extract_rdo.ps1` / `svt_rdo_gen.c` (no P2-7b rows, no P2-7b port) so the
  shared generator files stayed append-only; the 52 P2-7a blocks are the
  pred-context family + supporting predicates, the 18 P2-7b blocks are the
  rd_cost.c / product_coding_loop.c / predicate extracts plus
  `eb_size_group_lookup`, `have_newmv_in_inter_mode`, `is_interintra_allowed`
  (the landed l16 twins are reused in the port, not duplicated).
- P2-7 skip-mode strict-< tie boundary: `skip_mode_rate < luma_rate` is
  observationally identical to `<=` on the tie (both return RDCOST over the
  same rate/distortion); the chooser's strict-< first-min argmin and the
  `MAX_MODE_COST` sentinel (product_coding_loop.c:1262/:1271) are NOT in the
  P2-7b cost surface and remain P2-10 decision-driver targets (landed in
  P2-10a `abda317`; see the P2-10 records above).
- P2-7b cost rows use fixed q100-style lambda/luma-distortion inputs per row
  (`lambda = 100000 + (ci*977)%50000`, `dist = 20000 + (ci*131)%70000`);
  the P2 cell's real lambda from RC is P3.
- P2-7 fixture pins: the two P2-6 layout-UB cells the fast cost reads
  (`switchable_interp_fac_bitss[0][0] = 777`, `motion_mode_fac_bits[0][0] =
  888`) and `skip_mode_fac_bits[2][1] = 900000` are pinned on BOTH sides so
  the `skip_mode_rate >= luma_rate` arm is exercised. Extreme-MV clamp
  landing: the reference's `mv_cost` CLIP3(MV_LOW = -16384, MV_UPP = 16384)
  indexes one past the [-MV_MAX = -16383 .. MV_MAX] row at extreme diffs
  (adjacent `nmv_costs_hp[0][0]`); that is reference layout UB, both sides
  zero-init, and `icf_cost` profile 3 exercises the boundary with the end
  state pinned (the fixture-only RED was a non-zero-init port `NmvRateCtx`;
  fixed by zeroing mv in the test fixture).
- P2-7 `InterCtxXd.refMvCount` was gained in P2-7a's header but is populated
  only by the P2-7b cost path (P2-7a tests leave it zero).
- P2-7 `haveNearmvInInterMode` was declared + defined in P2-7a's
  `inter_ctx.{h,cpp}` (with the `inter_prediction.h:390-392` extract);
  P2-7a has no test for it; the 25-mode oracle test landed in P2-7b.
  `5b0cf6a`'s message attributes `haveNearmvInInterMode` + `refMvCount` to
  `inter_ctx.{h,cpp}` as P2-7b work, but 5b0cf6a touches no `inter_ctx`
  file (measured from the diff) - see the count-corrections list.
- P2-7 ctest times: the P2-7a commit message quotes 372.86 s (an in-flight
  run); the clean commit-state re-run measured 20/20 @ 372.03 s. P2-7b
  measured 20/20 @ 373.21 s at `5b0cf6a` (l16_rdo 1.00 s).
- P2-8a/P2-8b 8-bit cells: the G2 cells are built with
  `CONFIG_ENABLE_HIGH_BIT_DEPTH` folded to 0 in `rdo_shims.h` (the
  reference's non-RTC default is 1; the 8-bit runtime arms are identical
  and the hbd rows are P4), mirrored by the extract comment; the l17
  `CurvfitSbCtx.hbdMd` / `WedgePickCtx.hbdMd` fields select the 10-bit
  lambda/SSE arm but the golden'd rows are 8-bit only; the 10-bit OBMC
  neighbor unpack is the injectable `unpack2d` callback; hbd psy is not
  ported.
- P2-8b prediction and wall threads: the reference's
  `svt_aom_inter_prediction` call inside `inter_intra_search` /
  `svt_aom_wm_motion_refinement` / `svt_aom_obmc_motion_refinement` is an
  injectable `predict` callback (the full `InterPredictionCarrier`
  construction is the P2-13 wiring); ref-pic / scaled-ref /
  `setup_pred_block` resolution is caller-side (unscaled P2 cell);
  `svt_aom_get_sad_per_bit` arrives as the `sadPerBit` scalar; wm/obmc
  rates are the 8-bit `fullLambdaMd8` only; `interIntraSearch` requires
  the encoder-start tables `inter::initIiMasks()` + `inter::initWedgeMasks()`
  (the first RED run SIGSEGV'd because the fixture had not called them);
  `InjNsWalls` keeps the legacy scalar fields so pre-P2-8 injection
  fixtures stay valid with null drivers.
- P2-8a `modelRdForSbWithCurvfit`: the quantizer
  (`dequants->y_dequant_qtx[base_q_idx][1]`) arrives caller-side (the
  landed `modelRdWithCurvfit` precedent); the plane out arrays are written
  only for planes in `[planeFrom, planeTo]`, so the zero-init fixture pins
  the unwritten cells at 0 on both sides (the behavioral RED was a test
  fixture that initialized them to -1; fixed test-side).
- P2-8b `singleMotionSearch`: only the R2 `OBMC_CAUSAL` arm is ported (the
  reference asserts for non-OBMC motion modes; ordinary NEWMV MVs come
  from ME `read_refine_me_mvs`). The `refine_level` switch is 0/1/3
  full+frac, 2/4 frac, other none; the OBMC subpel tree is the landed l5
  `findBestObmcSubPixelTreeUp` with forcedStop 0, itersPerStep 2,
  USE_8_TAPS 2.
- P2-8b `wmMotionRefinement` fixture: the first fixture's zero surface is
  the line 5x+3y=0 and the walk lands on (3,-5), not (0,0) (14 warp probes,
  dedup live); the expectation was corrected, no driver arithmetic changed.
- P2-8b `InjNsDrivers` wall lines: the four callbacks fire at reference
  `mode_decision.c` :916 (`inter_intra_search`), :952
  (`svt_aom_wm_motion_refinement`), :956 (`svt_aom_warped_motion_parameters`)
  and :991 (`svt_aom_obmc_motion_refinement`); the P2-8b commit message's
  ":911 II unbound" is a line-number typo (:911 is the
  `svt_is_interintra_allowed` argument line).
- P2-8 ctest times: 20/20 @ 374.40 s at `05d4f99` and 20/20 @ 374.30 s at
  `35a6133` are commit-message times; this docs pass re-ran `golden_rdo`
  and the l17/l16 test targets live (not the full suite), measuring
  `golden_rdo` 650,057 B / 6,473 lines byte-identical, l17_inter 180/180
  / 164,619, l16_rdo 361/361 / 7,066,251.
- P2-9 status: NOT started at `35a6133`. The dependency map is in
  `docs/todo.md`: already reusable from l17 - `modelRdFromVarLapndz` /
  `modelRdFromSse`, `interPrediction` + `interPuPredictionAv1Pd0` /
  `LightPd1` / `Obmc`, `getRefPicBuffer`/`getReconPic`,
  `convolve::makeInterpFilters`, `pickInterintraWedge`,
  `modelRdForSbWithCurvfit`, `rdCost`; still needed in l17 (cannot link
  l16: cycle) - the psy/full-dist chain duplicates (`getEffectiveAcBias`,
  `getSvtPsyFullDist`, 8-bit `svt_psy_distortion`, hadamard4x4/8x8 + satd,
  `svt_spatial_full_distortion_kernel_c` + the hbd full-distortion twin),
  and `getSwitchableRate`/`isInterpNeededMd` carriers; G2 `modelRdForSb`
  8-bit psy off/on rows; `interpolationFilterSearch`; `interPuPredictionAv1`;
  an IFS fixture; the six-stage routing.
- P2-9a/P2-9b 8-bit cells: same `CONFIG_ENABLE_HIGH_BIT_DEPTH` 0 fold as
  P2-8; the hbd psy branch returns 0 under the pinned CONFIG=0 and hbd rows
  are P4. `fullDistortionKernel16Bits` is ported and unit-tested without a
  golden row. `modelRdForSb`'s dequant table pointer + `baseQIdx` are
  caller-side (`ModelRdSbCtx::yDequantQtx[baseQIdx][1]`; the P2-8a
  `CurvfitSbCtx` precedent), so `y_dequant_qtx[base_q_idx][1]` is pinned
  without an EncodeContext.
- P2-9a `getSwitchableRate` carrier split: the frame filter arrives as
  `ctx.interpolationFilter` and the rate row as
  `ctx.switchableInterpFacBits` (the reference reads `frm_hdr` and
  `ctx->md_rate_est_ctx`); `interpolationFilterSearch` syncs
  `ctx.interpolationFilter` from `c.interpolationFilter` before calling.
  `getEffectiveAcBias` duplicates the l16 `rate_est.cpp` twin because l17
  cannot link l16.
- P2-9b carrier reshaping: the reference walls are PCS/ctx/BlockMi; the
  IFS/dispatcher ctx fields live on `InterPredictionCarrier` and the
  blk_geom/org/xd/switchable-rate fields on `InterPdCtxCarrier`; the frame
  filter and dual-filter enable arrive as explicit carrier fields
  (`c.interpolationFilter`, `c.enableDualFilter`); `interPuPredictionAv1`
  syncs `c.isNotScaled` from `ppcs->isNotScaled`; `is_pred_buffer_ready`
  uses `(bit_depth == 8)` rather than the reference's
  `SVT_EFFECTIVE_BIT_DEPTH(encoder_bit_depth) == EB_EIGHT_BIT` (equivalent
  for the 8-bit cells).
- P2-9b IFS fixture correction (RED, test-side): the first fractional/tie
  run showed `CHECK(1 == 0)`; the oracle was right - a zero vertical subpel
  makes the y filter prediction-free, so the rate-cheapest pair with the
  regular x filter is `(y=1,x=0)` = `makeInterpFilters(EIGHTTAP_SMOOTH,
  EIGHTTAP_REGULAR)`, not `(0,0)`; the expectations were corrected. The
  mds>0 fixture now seeds `cand.pred` with the original filter's prediction
  (the ready-pred handoff IFS is meant to reuse).
- P2-9b parked upsampled path: `svt_aom_upsampled_pred` has 0 hits in
  `src/l17_inter` (grep-verified); the parked bridge is
  `SubpelVarParams::upsampledPredFn` in `src/l5_motion/subpel_tree.h`;
  `av1_inter` links only `av1_core` + `av1_convolve` (not `av1_motion`), so
  the subpel-tree callback is unreachable from this library; the P2-9b
  routes use `convolve2d`/`convolve2dScale`.
- P2-9 FLAGGED PRE-EXISTING DEFECT (not changed in P2-9):
  `enc_prediction.h` `kPredGlobalGlobalMv = 24` at `7f1d768` is line 538
  (line 537 at `826738b`; the P2-9a/P2-9b messages' `:530` is stale/wrong).
  The reference `PredictionMode` enum has GLOBALMV = 15 and
  GLOBAL_GLOBALMV = 23 (definitions.h:1183/:1192), 24 = NEW_NEWMV. The
  reference `is_global_mv_block` (inter_prediction.h:382-388) compares
  `GLOBALMV || GLOBAL_GLOBALMV`; the port `isGlobalMvBlock`
  (`enc_prediction.cpp`, line 1571 at `7f1d768`, with calls at lines 1876
  and 1955) compares `kPredGlobalMv || kPredGlobalGlobalMv` = 15 || 24, so
  NEW_NEWMV is treated as global and GLOBAL_GLOBALMV is not.
  `isNontransGlobalMotion` already uses the reference value 23. No current
  P2 cell uses mode 23/24; P2-12/P2-14 need the fix. P2-9c is the scheduled
  fix (RED/GREEN test pinning `isGlobalMvBlock` at 15/23/24 with wmtype
  TRANSLATION vs non-translation, then the constant); it is not part of
  P2-9a/P2-9b.
- P2-9c `4e82b00` RESOLVED the defect (anchors at `4e82b00`):
  `kPredGlobalGlobalMv` 24 -> 23 (one constant; the only consumers are the
  two `isGlobalMvBlock` call sites); `isGlobalMvBlock` moved out of the
  anonymous namespace and declared in `enc_prediction.h` (file-local static
  in the reference; exported for testability, DF1 precedent) so the l17
  test can pin it; new `src/l17_inter/tests/test_p2_9c_global_mv.cpp`
  pins modes 15/23/24 x wmtype IDENTITY/TRANSLATION/ROTZOOM/AFFINE, the
  is_motion_variation_allowed_bsize gate (4x4/4x8/8x4/4x16/16x4 rejected;
  8x8/16x16/64x64 admitted), ordinary modes 13/14/16 rejected, and the two
  constants 15/23. Anchors at `4e82b00`: `enc_prediction.h:538`
  (`kPredGlobalGlobalMv = 23`), declaration `enc_prediction.h:543`,
  definition `enc_prediction.cpp:1581`, calls `:1876` and `:1955`.
  RED 1 compile `C2039 'isGlobalMvBlock' is not a member of 'inter'`;
  RED 2 (export added, constant still 24): `CHECK(inter::kPredGlobalGlobalMv
  == 23)` got 24, `isGlobalMvBlock(23, b16x16, kRotzoom)` got 0, 7 failing
  assertions. No existing test depended on 24 (grep-verified).
  GREEN: l17_inter 198/198 cases / 165,666 assertions (+1 case/+27
  assertions); ctest 20/20 @ 377.10 s at `4e82b00`; GATE 920,805 B / 442
  lines diff 0; expected_rdo 651,517 B / 6,491 lines and expected_p2search
  60,034 B / 665 rows untouched; 11 artifacts untouched.
- P2-9 ctest times: 20/20 @ 373.19 s at `826738b` and 20/20 @ 373.74 s at
  `7f1d768` are commit-message times; this docs pass re-ran the l17_inter
  (197/197 cases / 165,639 assertions) and l16_rdo (361/361 / 7,066,251)
  targets live, not the full suite, and verified the `expected_rdo.txt`
  650,057-byte prefix and sha256 from the git blobs. The existing
  `golden_rdo.exe` on disk predates P2-9a (built 11:54, P2-9a committed
  12:01), so it was not run; the P2-9a commit records two byte-identical
  runs.
- P2-10a hybrid `dtrace` case-0 row: the generator has no extracted SVT
  ME, MVP-table/injection or inter-prediction walk, so case 0's ME triple
  (meMv -2,097,148 / meFpMv -2,097,152 / meSad 42,629), the candidate
  descriptors and the luma fast distortions are fixture inputs measured on
  the port's driver over the artifact-A cell, while the fast costs
  (1,996,164,758 and 884,646,111 at `b84c009`) and the chosen index come
  from the compiled-SVT `svt_aom_inter_fast_cost` oracle; cases 1-5 are
  pure-SVT rows over explicit descriptors. A fully SVT-derived
  artifact-cell walk (SVT ME + inject + prediction) is a named follow-up.
- P2-10a rate bridge: the bridge copies the l7-owned key/intra/palette/tx
  families from `initDefaultEcFrameContext(qindex)` and the l7-owned inter
  families from `initDefaultInterFrameContext` into the l16 `FcSyntaxCdfs`
  carriers (newmv/zeromv/refmv/drl/inter_compound_mode/motion_mode/obmc/
  comp_inter/single_ref/comp_ref_type/comp_ref/comp_bwdref/intra_inter/
  switchable_interp/skip_mode/skip/compound_index/comp_group_idx + nmvc/
  ndvc); it uniform-fills only the families the l7 split does not carry
  (`y_mode`, `cfl_*`, `tx_size`, `txfm_partition`, restoration, `intrabc`,
  `compound_type`, `wedge_idx`, `wedge_interintra`, `interintra`,
  `interintra_mode`; the token cdfs are zeroed). The generator's
  `dt_init_default_tables` instead LCG-fills every family and then copies
  all 24 default tables. The fast cost reads only families that are real
  defaults on both sides for this single-ref non-II cell, so the rows
  agree. The layout-UB cells `switchable_interp_fac_bitss[0][0] = 777`,
  `motion_mode_fac_bits[0][0] = 888`, `skip_mode_fac_bits[2][1] = 900000`
  are pinned generator-side in `dt_init_default_tables` (P2-7b pinned the
  same three on both sides because the icf cost test read them directly;
  P2-10's port tables are filled through `initFrameRateTables`, and the
  dtrace cell never reads those cells). The P2-10a commit message says "the
  4 layout-terminator UB cells are pinned"; measured: Section 14 pins THREE
  cells (the same three as P2-7b); the "4" is the count of the `sr_inter`
  exempt cells, not Section 14 pins (see the count corrections).
- P2-10a ME/subpel fixture: `meStaticB64Th = 0` (forces the real search;
  P2-5's bypass fixture value 1,000,000 would skip it), border 16,
  128-stride padded ref, single ref LAST; `md_me_dist` is the real MD
  distortion. Subpel controls are the real level-4 values (enabled,
  4-taps, eighth-pel, pruned tree, iters 2, mvp_th 18, hp_mv_th 32);
  `readRefineMeMvs` dispatches through `subpelTreeBinding` to
  `motion::findBestSubPixelTreePruned`, not `mdSubpelSearch`.
- P2-10a chooser: strict-< first-min argmin over the MDS0 fast costs only
  (an earlier candidate wins a tie; `kMaxModeCost` never wins), matching
  `product_full_mode_decision`'s stage-0 loop; the full RD decision is P3.
- P2-10a FLAGGED PRE-EXISTING DEFECT (not changed in P2-10; P2-6
  lineage): `pipeline::computeRdMult` / `av1LambdaAssignMd` pass bit_depth
  0/1 (`coding_loop_helpers.cpp:1766` and `:1768` at `b84c009`;
  `computeFastLambda` at `:1767`/`:1769` does the same) while
  `l15_rc::dcQuantQtx` expects `kEbEightBit = 8` (`rc_arith.h:338`;
  `rc_arith.cpp:160-168` returns -1 for any other bit depth; the reference
  `EB_EIGHT_BIT = 8` at `Source/API/EbSvtAv1Formats.h:102`), so
  `computeRdMultBasedOnQindex` sees q = -1 and returns the floor 3 for
  every qindex (the `rc_arith.cpp` comment at :349-352 names the
  CONFIG_ENABLE_HIGH_BIT_DEPTH=0 park). The existing
  `test_coding_loop_helpers.cpp:1201-1211` at `b84c009` pins the buggy
  behaviour: it calls `computeRdMultBasedOnQindex(0, ...)` against
  `dcQuantQtx(0/50, 0, 0)` (the q = -1 floor). P2-10 threads the
  reference-derived lambda as a fixture input (33,847 = the
  `av1_lambda_assign_md` q100 value:
  `dc_qlookup_QTX[100] = 93`; inter LF_UPDATE base rdmult =
  `(int64)((3.2 + 0.0015 * 93) * 93 * 93) = 28,883`; temporal layer 1 /
  hierarchical 3 -> INTNL_ARF factor 150 -> `(28883 * 150) >> 7 = 33847`;
  test comment `test_p2_10_decision.cpp:51-65`) rather than baking the
  wrong floor value into the golden. Fix scheduled as P2-10c. (The live
  working tree was being edited by the P2-10c agent at the time of this
  docs pass; anchors here are at `b84c009`.)
- P2-10c `9e16193` RESOLVED the lambda defect: `coding_loop_helpers.{h,cpp}`
  now switches on `l15_rc::kEbEightBit/kEbTenBit/kEbTwelveBit` (8/10/12),
  `updateLambda` indexes `rdFrameTypeFactor[bit_depth != kEbEightBit]`,
  `av1LambdaAssignMd` passes `kEbEightBit`/`kEbTenBit`; the same chain also
  carried wrong `SvtAv1FrameUpdateType` ordinals (port: KF 0, GF 1, ARF 2,
  INTNL_ARF 3, LF 4; reference `EbSvtAv1Enc.h:181-190`: KF 0, LF 1, GF 2,
  ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6), so LF frames used the
  3.25 arf multiplier and ARF frames the 3.2 inter multiplier; `pd_helpers.h`
  gained `kOverlayUpdate=4`, `kIntnlOverlayUpdate=5`, `kIntnlArfUpdate=6`
  (was 4) and `pd_driver.h`'s duplicate was removed. RED trip 35b: 8/8
  assertions failed - `computeRdMultBasedOnQindex(8, KF/GF/ARF/INTNL_ARF/LF,
  100)` got -1 want 29748/29315/29315/28883/28883; `computeRdMult(p,100,100,
  8)` got 4294967295 want 33847; `computeRdMult(...,10)` got 4294967295 want
  1; `ctx.full_lambda_md[0]` got 3 want 33847. RED trip 35c: `cl::
  SVT_AV1_LF_UPDATE` got 4 want 1, GF 1 want 2, ARF 2 want 3, INTNL_ARF 3
  want 6; `computeRdMultBasedOnQindex(8,1,100)` got 29315 want 28883;
  `(8,3,100)` got 28883 want 29315; cross-check bad 512 of 1,792;
  `pd::kIntnlArfUpdate` got 4 want 6. Existing trip 35/36 lambda pins moved
  from bit_depth 0/1 to 8/10. GREEN: filtered lambda/ordinal tests 10/10
  cases / 333 assertions; full ctest 20/20 @ 377.26 s at `9e16193`; main
  GATE 920,805 B / 442 lines diff 0; expected_rdo 652,194 B / 6,497 lines
  unchanged (dtrace case-0 lambda 33,847 intact); expected_p2search 60,034 B
  / 665 rows; 12 committed `.obu` + artifact A bytes unchanged. Next: P2-11
  artifact B.
- P2-10b reference-border contract: the decider and the searched inter
  walk read reference pixels through the l17 predictor, which clamps MVs
  only at the UMV border and assumes an extended reference buffer; the
  `pixels::Plane` padding here is 8 px and the artifact-A MV reaches 4
  luma rows / 2 chroma rows, so 8-px edge replication suffices
  (`extendBorders8` in the l6 fixture, the l19 driver and the l19 test).
  Without it the encoder read zero padding where the decoder clamps to
  the frame edge (rows 0-3 diverged; the first 395-B artifact failed the
  decode gate F1.Y/U/V). Cells with larger MVs need a larger UMV-border
  layer (named follow-up for the texture/non-zero-MV searched artifacts of
  P2-11+).
- P2-10b stack: the `decideInterBlock64` call chain (ME + MVP + inject +
  mdStage0 + inter prediction) is near the 1 MB default under a caller
  with ~50 KB of locals; the l19 driver/test scratch moved to heap
  vectors after the observed SIGSEGV stack overflow. Reducing the decider
  chain stack footprint is a named follow-up.
- P2-10b searched emission scope: single 64x64 leaf only (assert;
  `searchedDecision == nullptr` for lumaB 32). Multi-leaf searched
  partition emission belongs to the P2 artifact slices B+.
- P2-10b DRL / modes: the P2 cell's AMVP stack is empty
  (`ref_mv_count[LAST] = 0`), so `drl_ctx = {-1,-1}` and `writeDrlIdx`
  emits nothing; the call order is kept. Artifact A exercises NEARESTMV +
  NEWMV only (injected NEARESTMV MV 0 and NEWMV subpel-refined MV (4,-32),
  chosen NEWMV, predmv (0,0), drl 0, LAST); NEARMV/ZEROMV/GLOBALMV and
  non-empty DRL symbols need a multi-block fixture (artifacts B+).
- P2-10b v4 header and artifact A: `allow_high_precision_mv = 1` is the
  only v4 header change; the 11 old v3 artifacts (allow 0) are untouched
  and still 1:1. Artifact A is a 2-frame 64x64 4:2:0 q100 stream (frame 0
  = the ecs432 c32 keyframe walk, frame 1 = the searched top-left 64x64
  leaf); its frame-1 residual is coarse (the frame-1 source is a 4-row
  shifted CS4 ramp/zero boundary), hence 201 B against the forced v3
  artifact's 198 B.
- P2-10 ctest times: 20/20 @ 374.45 s at `abda317` and 20/20 @ 373.15 s
  at `b84c009` are commit-message times. This docs pass re-ran l19_encoder
  (19/19 cases / 47,123 assertions) and l8_bitstream (37/37 / 6,566) live
  and verified artifact A + recon hashes/sizes, the `expected_rdo.txt`
  sha256 and first-651,517-byte prefix from the git blobs, and the live
  `expected_rdo.txt` == `b84c009` blob; it did not re-run the full suite
  or l6_pipeline (its live test exe was being rebuilt by the concurrent
  P2-10c agent).
- FFMPEG VERSION CORRECTION (measured 2026-12-17 at `36d760e`): the ffmpeg
  on PATH on this machine is 8.0.1-full_build-www.gyan.dev (libdav1d
  default), NOT the 8.1.2 named in the P2-10 rows and the a4 rows above;
  the "ffmpeg 8.1.2" there is the ffmpeg on PATH at the time those cells
  were recorded. All four inter decode gates (`-Inter 64`, `-Inter2 64`,
  `-InterSearch 64`, `-InterSearch2 64`) re-ran exit 0 / 6/6 planes
  content-1:1 under 8.0.1 for this docs pass; artifact B also cross-decodes
  with libaom-av1 (12,288 B, F1 0/6,144 vs the committed raw).
- P2-11a FINDING (single-ref context source): the emitted single-ref
  `getPredCdfSingleRefP*` bits come from `writeRefFrames` reading the l7
  `xd->neighbors_ref_counts`, NOT from the local `p1/p3/p4` plan arrays in
  the leaf walks. Mutation M2 (forcing the local `p1/p3/p4` computations to
  1) SURVIVED (identical artifact), and clearing `xdL7.above_mi`/`left_mi`
  also survived; M2c zeroing `xdL7.neighbors_ref_counts` is killed:
  artifact 237 B vs 236 B (`REQUIRE 237 == 236`), ffmpeg decodes
  (syntactically valid) but F1 3,071/6,144 bytes differ, first at 50. The
  local `p1/p3/p4` in both leaf walks are readback bookkeeping only (named,
  not silently).
- P2-11b mutations M1-M4: M1 `mode_ctx` hardcoded 0 in
  `writeSearchedInterGridLeaf` -> TU mismatch (`tu[i]: 229 != 187, 208 !=
  48, 166 != 225, 78 != 207`), libdav1d "Decoding error: Invalid data
  found when processing input", only F0 decoded, F1 6144/6144 differ; M2
  (above) survived; M2c killed; M3 DRL contexts all -1 (no DRL symbol at
  BR) -> TU mismatch (`139 != 166, 53 != 67, 196 != 86`), libdav1d error,
  F1 6144/6144 differ; M4 `encodeMv` allowHp 0 while the v4 header signals
  1 -> TU mismatch (`55 != 63, 12 != 87`), libdav1d error, F1 6144/6144
  differ. All four mutations reverted; tree rebuilt and re-verified before
  the `36d760e` commit.
- P2-11 deviations/limits: the searched 2x2 cell covers single-ref LAST
  4:2:0 only; the TR NEARESTMV MV is the neighbour-derived stack[0] (no MV
  syntax); BL/BR subsampled chroma MV rounding goes through the existing
  wall; luma TX_32X32 inter tx-type + U/V TX_16X16 unchanged; the P2-10
  reference-border contract is unchanged (`extendBorders8`, 8-px
  caller-side edge extension); the chooser is still argmin over MDS0 fast
  costs only (full RD is P3); 8-bit cells only; still no C ABI/CLI/y4m/IVF.
- P2-12 DEFECT (FLAGGED, NOT FIXED; P2-12c next): `UNIDIR_COMP_REFS` is 2
  at `6257c43` in `src/l16_rdo/rate_est.h:226` and
  `tools/golden_gen/rdo_shims.h:334`
  (comment `definitions.h:1409 (BWDREF_ALTREF_FRAMES + 1)`), while the
  pinned reference sets `BWDREF_ALTREF_FRAMES = 3`
  (`third_party/SVT-AV1/Source/Lib/Codec/definitions.h:1400`), so
  `UNIDIR_COMP_REFS = 4` (`:1409`). The `[UNIDIR_COMP_REFS - 1]` dimensions
  are `[][1]` vs the reference `[][3]` (`uni_comp_ref_cdf` /
  `uniCompRefFacBits` at `rate_est.h:440/:527`, `rdo_shims.h:839/:919`;
  reference `cabac_context_model.h:315` / `md_rate_estimation.h:79`).
  Measured in `a288161`: fixing the constant to 4 moves ~567 existing G2
  rows, prefix broken, first change at line 5124 `sr_inter_swi` (the LCG
  fixture stream shifts). Not fixed in P2-12a/b; artifact C's compound pair
  is the BIDIR pair {LAST, BWDREF} (comp type 8), so no artifact is
  affected. P2-12c: fix the constant + re-baseline the ~567 rows + a
  compiled-SVT G2 row for `pick_interinter_mask` (lead sign-off given).
- P2-12a design decision (named): the compound pair is the BIDIR pair
  {LAST, BWDREF} (comp type 8: list0 ref0 -> refreshed inter1 slot 1,
  list1 ref0 -> key slot 0), NOT the unidirectional {LAST, LAST2}. The BIDIR
  pair keeps the artifact-C ref-rate path on the correctly-shaped
  `comp_ref_type` / `comp_ref` / `comp_bwdref` tables; the unidirectional
  path would alias the `uni_comp_ref` columns under the defect above.
  `default_uni_comp_ref_cdf` is not carried by `svt_rdo_gen.c` (unchanged).
- P2-12a mutations (4/4 killed on the G2 replay): M1 compound ref bits as
  single -> 12 failed assertions; M2 zeroed neighbour ref counts -> 78
  failed; M3 masked compound forced off -> 99 failed; M4 `wedge_idx_cdf`
  uniform in the bridge -> 24 failed.
- P2-12b RED findings (measured before the fixes; the artifact test was
  authored with the driver): (1) l19 artifact-C calibration run exited
  -1073740791 (0xC0000409), trace reaching `inject candTotal=7` then
  crashing inside `prepareMaskedCompound`; root cause `l17 pickInterinterSeg`
  `tempMask[2*32*32]` overflowed the stack on the 64x64 COMPOUND_DIFFWTD
  mask (4,096 B; reference `2 * MAX_SB_SQUARE`); fixed to `tempMask[2*64*64]`,
  after which DIFFWTD candidates 3/5 pick mask type 0 at 64x64. (2) with
  `InterDecisionTrace` temporarily enlarged (`kMaxCands` 64), the l19 full
  suite hit artifact B `FATAL ERROR: test case CRASHED: SIGSEGV - Stack
  overflow` (4 cases: 3 passed, 1 failed, 0 assertions in the crashed
  case): `buildDefaultInterRateTables` held `EcFrameContext` (17,440 B) +
  `InterFc` (2,274 B) + `FcSyntaxCdfs` (12,350 B) = 32 KB of CDF aggregates
  on the stack behind the ~24 KB `InterGridDecision` local; fixed by
  heap-allocating the three aggregates (values unchanged: GATE /
  `golden_rdo` byte-identical) and keeping `kInterDecisionMaxCands = 24`
  (the compound cell injects 7 candidates; the earlier /GS trip was the l17
  stack overflow, not the candidate array).
- P2-12b mutations (5/5 killed): M1 plan referenceMode 0 instead of SELECT
  -> 23 failed assertions; M2 masked pick result dropped (`maskType` 55)
  -> 6 failed; M3 h2 `ref_dpb` LAST -> slot 0 -> 1 failed byte; M4 adapter
  drops ref1 -> `REQUIRE(TU size)`, 1 failed; M5 compound mode symbol
  replaced by the inter-mode symbol -> 2 failed. Decode-failing mutations:
  compound mode symbol written as NEAREST_NEWMV -> libdav1d "Decoding
  error: Invalid data found when processing input", only 12,288 B decoded;
  `mode_ctx` 0 -> 1 -> same decode error.
- P2-12 deviations/limits: artifact C's decoded block is COMPOUND_AVERAGE
  (group 0); the DIFFWTD candidates are injected, searched by the l17
  `pickInterinterMask` and fast-costed in the decision trace (candidates
  3/5, dist 348,496 / 530,288, cost 44,987,407 / 68,710,148) but do not win
  on the average-of-recons fixture (dist 0). Group-1 emission
  (comp_group_idx = 1, compound_type, diffwtd mask literal/sign) and the
  masked-compound prediction path are pinned by the l7 writer tests + G2
  `cmp` rows + the decision trace, not by a decoded artifact block; wedge
  is not signalable above 32x32, so a decoded masked block needs a 32x32
  leaf or 8x8 cell (P2-12d). `pick_interinter_mask` (l17
  `pickInterinterWedge`/`Seg`) has no compiled-SVT G2 row yet: the DIFFWTD
  candidates' mask_type 0 in `cmp` 16 is port-produced, pinned by the l19
  trace check and the compiled-SVT costs derived from it (P2-12c).
  `cmp` 16 is hybrid (candidate list + lumaFastDist from the port driver;
  costs/rates compiled-SVT). `performMdReferencePruning` is not
  wired/exercised (ref list is 3 types / 2 refs).
  `svt_aom_calc_pred_masked_compound` is not a separate port -
  `prepareMaskedCompound` does the equivalent (p0/p1 prediction,
  residual1/diff10, `pickInterinterMask` with `y_dequant_qtx[100][1]`,
  fullLambda 33,847, useRate=1, writes wedge/mask back). Reference-border
  contract unchanged (caller extends the reference planes by at least the
  MV/subpel reach; 8 px suffices here, verified by the decode gate). Both
  inter frames keep the single 64x64 leaf layout (TX_64X64 luma + TX_32X32
  chroma, no luma inter tx-type symbol in non-switchable frames); the
  compound cell reuses that residual chain. 8-bit 4:2:0 only; still no
  C ABI/CLI/y4m/IVF and no full RD.
- P2-12c RESOLVED the UNIDIR_COMP_REFS defect: `UNIDIR_COMP_REFS` 2 -> 4
  in `rate_est.h` (`:226` -> `:231`) and `rdo_shims.h` (`:334` -> `:338`),
  so the `[UNIDIR_COMP_REFS - 1]` tables become the reference `[][3]`
  (`uni_comp_ref_cdf` / `uniCompRefFacBits`, `rate_est.h:445/:532`,
  `rdo_shims.h:843/:923` at `440d4ce`). RED: l16 `test_rdo_golden.cpp:1790`
  `REQUIRE(2 == 4)`, `:1809` `REQUIRE(t.size() == 11)` values `0 == 11`
  (2 cases, 0 passed, 2 failed); l6 `test_p2_12c_rate_bridge.cpp:70`
  `REQUIRE(cdfRows.size() == 3)` values `0 == 3` (message cites :69).
  GREEN: l16 363/363 / 7,066,398; l6 374/374 / 552,980; ctest 20/20 @
  376.80 s; GATE/p2search diff 0; 14 `.obu` unchanged. The `expected_rdo`
  re-baseline (prefix-identical rule waived for this commit only, lead
  sign-off) changed 567 rows and appended 32 (658,222 -> 659,338 B / 6,518
  -> 6,550 lines): first changed 1-based line 5,125 (`sr_inter_swi`; the
  messages' 5,124 is the 0-based index), last 6,455; `icf_comprate`
  300/320, `icf_cost` 99/99, `icf_reftype` 84/112 (rt 8..28), `sr_inter_*`
  84 (21 tags x 4); the +12 LCG draws from the corrected 3-column x
  3-context loop shift the fixture stream (root cause), and the 9
  unidirectional ref types 20..28 now read the real tables. The shim's
  `TOTAL_UNIDIR_COMP_REFS` comment still cites `definitions.h:1367`; the
  reference enumerator is at `:1406` (`:1367` is `REF_FRAMES`). A
  `svt_rdo_gen.c` append-only edit keeps all 4,085 old lines but the strict
  common byte prefix is 192,789 of 192,790 B (old trailing blank line
  becomes the separator); the same holds at P2-12c2 (193,199 of 193,200 B).
- P2-12d RED/decode/mutations: RED `test_p2_12_compound_artifact.cpp:375`
  `readFileBytes(".../structural_inter_search64_masked.obu", &artifact)`
  -> `false` (1 case, 0 passed, 1 failed; assertions 2 | 1 passed 1
  failed; the driver had already returned a TU and passed the group-1
  chosen-block guard). GREEN: l19 22/22 cases / 66,829 assertions (+6,519);
  l6 374/374 (messages say 552,980; the row-17 replay adds 139 assertions
  -> 553,119 derived; l6 exe does not start here, 0xC0000135); ctest 20/20
  @ 373.76 s. `-InterSearchM 64` (ffmpeg 8.0.1-full_build): exit 0, yuv420p
  18,432 B = 3 frames, 9/9 planes 1:1; libaom-av1 cross-decode 18,432 B,
  0 differing (sha256 `94BE9F8E...080100`). Decoded F2 Y == 8-bit
  DIFFWTD_38 blend(r1,f0) + encoded residual (diff 0; inverse-mask blend
  1,997/4,096 differ) -> the decoder read mask_type 0 and comp_group_idx 1.
  Mask-symbol mutation (tile bytes 216..218; live tail 7c 93 80): byte 217
  bit 4 (0x93 -> 0x83) -> libdav1d exit 0 / 18,432 B but F2 Y 1,677/4,096,
  U 504/1,024, V 162/1,024 (2,343/6,144), F0+F1 0/12,288; libaom rejects
  frame 2 (12,288 B); byte 218 bit 7 / byte 216 bit 0 -> both decoders drop
  frame 2. Named limits: C2 exercises group-1 symbols `comp_group_idx` +
  diffwtd mask literal at 64x64 only (no compound_type/wedge symbol; wedge
  is not signalable at 64x64); `cmp` 17 is hybrid (candidate list +
  lumaFastDist from the port driver; costs/rates compiled-SVT); the
  driver's `encodeSearchedInterMaskedFrame` takes optional
  `pipeline::InterDecisionTrace* out`; the shared body is
  `encodeSearchedInter3Frame`.
- P2-12c2 RED/replay/WEDGE blocker: RED
  `test_p2_12c_mask_golden.cpp:156` `REQUIRE(rows == 10)` values `0 == 10`.
  The new l17 case reconstructs the closed-form fixture (identical to
  `main_rdo.c` `piSegFixture`), checks 4 echoed checksums + mask_type per
  row, and calls `inter::pickInterinterMask` with a COMPOUND_DIFFWTD
  compound (DIFFWTD arm -> `pickInterinterSeg`). `pi_seg` 10 rows at
  `expected_rdo` 6,552-6,561; rows 0,3,5,7,9 -> DIFFWTD_38, rows
  1,2,4,6,8 -> DIFFWTD_38_INV; both arms win under SSE-only (useRate 0) and
  RD (`model_rd_with_curvfit`, useRate 1). WEDGE arm NOT extracted: needs
  the precomputed wedge-mask family `inter_prediction.c:1525-2223` (~700
  lines: `wedge_signflip_lookup` 398 lines, the three `wedge_codebook_16_*`
  tables, `WedgeParamsType` lookup with mask pointers, init_wedge_* +
  `svt_av1_init_wedge_masks`), `svt_aom_subtract_block_c` /
  `svt_aom_sum_squares_i16` / wedge delta-squares / sign helpers, shim
  surgery (real `wedge_params_lookup`; `svt_aom_is_interintra_wedge_used`
  already extracted reads it) and an init call before the rows. Wedge
  selection remains pinned by the l17 fixed-sign transcription test and the
  l7 writer tests / G2 `cmp` rows 12-15 (32x32/8x8). `cmp` 17's trace still
  carries the driver-produced mask_type 0; the SELECTION is now
  compiled-SVT-oracled, and decoded C2 proves the decoder read mask_type 0
  + comp_group_idx 1. COUNT DISCREPANCY (measured): l17 source has 199
  `TEST_CASE`s at `c19fbc4` (198 + the new case); the message's
  `198/198 / 165,666` reproduces only the live exe, which lists 198 cases
  and does not list `golden pi_seg`; the generated
  `av1_l17_inter_tests.vcxproj` does not mention the new file (the `.obj`
  exists at 16:25:49, so CMake was not re-run before the reported
  GREEN/ctest). The new case contributes 152 assertions (15/row x 10 + 2
  `REQUIRE`s) if all pass -> 199 / 165,818 derived, not measured.
- P2-12 l18 cdfavg DEFECT (FLAGGED at `440d4ce`, NOT FIXED at `556f43b`;
  RESOLVED in P2-12e `092d933`): at `556f43b`, `src/l18_picmgmt/cdfavg.h:62`
  defined `UNIDIR_COMP_REFS = 9` (comment `BWDREF_ALTREF_FRAMES + 1`), so
  `uni_comp_ref_cdf` at `:165` was `[3][8][3]` vs reference `[3][3][3]`;
  l18 `avg_cdf_symbols` averaged 8 columns of which 5 were never CDF-filled.
  `TOTAL_UNIDIR_COMP_REFS = 9` (`definitions.h:1406`) was conflated with
  `UNIDIR_COMP_REFS = 4` (`:1409`). l7 `InterFc` (`inter_symbols.h:122`)
  already had 4. l18 is coverage-only (no encode-loop caller), so no
  artifact or golden row was affected. P2-12e set `cdfavg.h:62` 9 -> 4
  (`:166` now `[3][3][3]`; 144 -> 54 B) and added the `test_encdec.cpp`
  dimension pin (l18 table row: RED 9 == 4 / 9 == 4 / 144 == 54 and
  `touchedCount` 8084 == 8129; GREEN l18 151/151 / 1,411,203; ctest 20/20 @
  376.90 s).
- P2-12c/P2-12d/P2-12c2 ctest times and live checks: 20/20 @ 376.80 s at
  `440d4ce`, 373.76 s at `fe87e45`, 373.60 s at `c19fbc4` are
  commit-message times (not re-run at this docs pass). This docs pass
  re-ran `tools/verify_decode4.ps1 -InterSearchM 64` live under ffmpeg
  8.0.1-full_build on PATH (exit 0; 219 B artifact; 18,432 B / 3 frames;
  9/9 planes content-1:1: F0 vs `ecs432_recon_*`, F1 vs
  `inter_search64_recon.raw`, F2 vs `inter_search64_masked_recon.raw`),
  cross-decoded artifact C2 with libaom-av1 (18,432 B, 0 differing, sha256
  `94BE9F8E...080100`), rebuilt nothing; `golden_rdo` re-run live against
  the committed `expected_rdo.txt` (660,376 B, 6,561 lines, sha256
  `08E16982...4DF8DD`, diff 0); ran the live l19 exe filtered `P2-12*` (2
  cases / 13,038 assertions, clean) and the live l17 exe full (198/198 /
  165,666, clean but WITHOUT the new `pi_seg` case; see count discrepancy
  above; the l16 exe predates P2-12c and was not run; the l6 exe fails to
  start, 0xC0000135). Re-measured from the blobs/live tree: artifact C2 and
  masked recon sizes/hashes, the 15 `.obu` + 4 raw inventory, the
  `expected_rdo` 6,518 -> 6,550 -> 6,551 -> 6,561 line chain and sha256
  chain (`5675722A...` -> `A625104B...` -> `EC503468...` ->
  `08E16982...`), the exact byte-prefix chain `440d4ce` -> `fe87e45` ->
  `c19fbc4`, the changed-row tag counts, the appended row line ranges and
  token counts, the generator file sizes/line counts and section anchors,
  and the P2-12c/d/c2 source symbols. P2-12e (`092d933`) landed during this
  docs pass; its own ctest run is 20/20 @ 376.90 s (see the l18 table row),
  not re-run here. The full ctest suite was not re-run at this docs pass.
- P2-12a/P2-12b ctest times and live checks: 20/20 @ 373.15 s at `a288161`
  and 373.08 s at `6257c43` are commit-message times; the lead re-ran the
  filtered `pipeline|l19_encoder|l8_bitstream|l7_entropy|l17_inter|l16_rdo`
  targets at `6257c43` 6/6 in 70.91 s (`db51c9e` message). This docs pass
  re-ran `tools/verify_decode4.ps1 -InterSearchC 64` live under ffmpeg
  8.0.1-full_build on PATH (exit 0; 218 B artifact; 18,432 B / 3 frames;
  9/9 planes content-1:1: F0 vs ecs432_recon_*, F1 vs
  inter_search64_recon.raw, F2 vs inter_search64_compound_recon.raw), and
  re-measured from the blobs/live tree: artifact C and compound recon
  hashes/sizes, `expected_rdo.txt` 658,222 B / 6,518 lines with both the
  652,752-byte and 657,717-byte prefixes byte-identical, the 12 `refs` and
  5 `cmp` rows at lines 6,502-6,518, the sha256 chain
  c15caa70... -> BBC1BEA9... -> 5675722A..., the 14 `.obu` + 3 raw in the
  goldens directory, and the P2-12 source symbols/counts. It also re-ran the
  l7 (101/101 / 97,587), l8 (40/40 / 6,924), l17 (198/198 / 165,666) and
  l19 (21/21 / 60,310) test exes clean; the l16 exe re-run hit the
  concurrent uncommitted P2-12c RED tests (2 failed in
  `test_rdo_golden.cpp`), so l16's 361/361 / 7,066,251 is the commit-message
  count; the l6 exe did not start during the concurrent rebuild
  (0xC0000135), so the l6 counts (2/2 / 408 at `6257c43`, 2/2 / 372 at
  `a288161`) are commit-message counts (the 2 `TEST_CASE`s verified from
  source).
- P2-10c/P2-11 ctest times: 20/20 @ 377.26 s at `9e16193`, 373.52 s at
  `efc5168`, 374.82 s at `36d760e` are commit-message times. This docs pass
  re-ran the four decode gates live under ffmpeg 8.0.1 on PATH (each exit
  0, 6/6 planes content-1:1), cross-decoded artifact B with libaom-av1
  (12,288 B, F1 0/6,144), and verified live: artifact B/raw and artifact A
  hashes and sizes, `expected_rdo.txt` 652,752 B / 6,501 lines with the
  first 652,194 bytes byte-identical to the `b84c009` blob and live sha256
  c15caa70f252665da4a5bab6835bfacee8e20c1ca3492a10a5daa3f8441b4c45, the
  `dtrace2` rows at lines 6,498-6,501, 13 `.obu` + 2 recon raws in the
  goldens directory, and the P2-10c/P2-11 source symbols. It did not
  rebuild or re-run the test suite: the l6/l19/l8 counts are from the
  slice commit messages, and the live test exes predate `36d760e`.

Commit-message count corrections (measured values; P2-1..P2-6 from `bd6bc12`, P2-7 from the P2-7 docs pass, P2-8 from the P2-8 docs pass, P2-9 from the P2-9 docs pass, P2-10 from the P2-10 docs pass, P2-11 from the P2-11 docs pass, P2-12c/d/c2 from the P2-12c2 docs pass):

- P2-1's message says l5 203/203 cases / 67,043 assertions: measured P2-1
  GREEN = 203 cases / 69,054 assertions (67,041 in the 202 pre-existing
  cases + 2,013 in the new skeleton; 67,042 was the RED-run total).
- P2-2's message says "192 test cases passed (203 total incl. skeleton + 11
  new replay cases)": measured P2-2 state = 212 cases / 88,352 assertions
  (9 new replay cases; helper replay 19,298 assertions). The P2-2
  message's "180 P2-2 golden rows" is also a miscount: the nine helper
  family counts it lists sum to 240 rows (42+60+32+24+17+16+18+20+11).
- Chain check: 88,352 (P2-2) + 3,532 (P2-3 tree test) = 91,884 (P2-3);
  + 8,916 (P2-4 OBMC tests) = 100,800 (P2-4); + 1,274 (P2-5) = 102,074
  (P2-5/P2-6); 202 pre-existing cases = 100,800 - 33,759 = 67,041. Two
  consecutive runs gave identical 100,800.
- P2-7a's message says "9 new cases = golden ic_ctx + ic_cidx + 7
  test_inter_ctx cases". Measured: 347 - 338 = 9 new cases = ONE golden
  `ic_ctx` test case (it replays BOTH `ic_ctx` and `ic_cidx` row families)
  + EIGHT `test_inter_ctx` cases (`git show 44f9823:src/l16_rdo/tests/
  test_inter_ctx.cpp` has 8 `TEST_CASE`s; the current file has 11, the
  other 3 are P2-7b's). `e5760ca`'s docs/todo.md repeats "test_inter_ctx 7
  cases" - the three P2-7 docs record the measured 8 + 1 split.
- P2-7a's message gives ctest 372.86 s (in-flight); the clean commit-state
  re-run measured 20/20 @ 372.03 s. P2-7b measured 20/20 @ 373.21 s at
  `5b0cf6a` (l16_rdo 1.00 s).
- `5b0cf6a`'s message says "Ported into ... inter_ctx.{h,cpp}
  (haveNearmvInInterMode + InterCtxXd::refMvCount)"; measured: 5b0cf6a
  touches NO `inter_ctx` file; both landed in `44f9823` (P2-7a) and P2-7b
  adds only the oracle test + the cost-path writes of `refMvCount`
  (`e5760ca`'s message lists `have_nearmv` under P2-7b as well).
- P2-8a's message says the 18 `mrc_curv` rows cover "4x4..64x64 + 6 NSQ
  shapes". Measured from `main_rdo.c` / `expected_rdo.txt`: the rows hold
  5 square shapes + **7** NSQ shapes (4x8, 8x16, 16x8, 4x16, 16x4, 8x32,
  32x8), plus 4 plane-range rows, the quantizer-1 row and the zero-SSE
  row (12 + 4 + 1 + 1 = 18). `3688981` and `docs/todo.md` repeat the
  "6 NSQ" figure; the three P2-8 docs record 7.
- P2-8a's message says the behavioral RED was "`mrc_curv case 16: first
  mismatch at [3] got -1 want 0` (16/18 rows)". The case/index are
  reproduced by `test_p2_8_helpers.cpp`'s mismatch message; the "16/18
  rows" parenthetical is not a measured pass/fail split (the live test
  replays all 18 rows; the fix was zero-initializing the plane arrays,
  which the reference leaves unwritten for planes outside
  `[planeFrom, planeTo]`).
- P2-8b's message (and `3688981`) lists the last killed mutation as
  "`:911` II unbound". Measured against the live sources and reference
  `mode_decision.c`: the inter-intra driver wall is at :916 (`md_inject.cpp`
  comments `:916 the real driver`; `InjNsDrivers.interIntraSearch` is
  tagged `:916`); :911 is the `svt_is_interintra_allowed` argument line
  inside the `is_ii_allowed` expression. The port and the docs use :916.
- P2-8a/P2-8b live counts re-verified for this docs pass: `golden_rdo`
  650,057 B / 6,473 lines byte-identical to `expected_rdo.txt`; l17_inter
  180/180 cases / 164,619 assertions; l16_rdo 361/361 cases / 7,066,251
  assertions. The full ctest 20/20 times (374.40 s / 374.30 s) are from the
  slice commit messages, not re-run here.
- P2-8a's message/README say `extract_rdo.ps1` appends "112 -> 122
  `Emit-Block` calls"; measured from the committed script blobs: 111 -> 121
  `Emit-Block` invocations (the 112/122 figures include the
  `function Emit-Block` definition on the helper line). P2-9a adds 15
  calls: 121 -> 136 (137 including the definition). The P2-8 history text is
  left as written; the P2-9 docs record the measured count.
- P2-9a/P2-9b messages cite the flagged `kPredGlobalGlobalMv` constant at
  line 530 of `enc_prediction.h`; measured: line 537 at `826738b`
  (`kPredGlobalMv` at 536) and line 538 at `7f1d768` (`kPredGlobalMv` at
  537) - the P2-9b header additions shifted both by one. At `7f1d768`
  `isGlobalMvBlock` is at line 1571 of `enc_prediction.cpp`, with calls at
  lines 1876 and 1955, matching the task brief. The three P2-9 docs use
  line 538 at `7f1d768` and line 537 at `826738b`.
- P2-9a's message says its golden guard sha256s are 48AA4FBD... and
  CF0DA41A...; measured from the git blobs: old 650,057 B =
  48AA4FBDD8CA5537CF7861399B4EC015BF8404964C64C256A33BB46BB59EB9AF, new
  651,517 B =
  CF0DA41A5185878ECD6B5C7971E09BAF133FA2F6B2DFC39D2723FB2C4DA8A378 (live
  file matches the new hash).
- P2-9a's message shape summary "4x4..64x64 + 8x16/16x8 NSQ" is accurate
  for coverage (4x4 case 14, 8x8 cases 0-5, 16x16 cases 6-9/15-16, 32x32
  cases 10/17, 64x64 case 13, 8x16 case 11, 16x8 case 12); the first six
  rows are 8x8, not 4x4. Also measured: each `mrd_sb` row has 28 tokens
  (tag + 27 values: 26 echoed ints + int64 distSum).
- P2-9a's message says "l17_inter 186/186 cases / 164,728 assertions ...
  +6 cases/+109 assertions"; measured live from the landed tests: 6 new
  cases / 109 assertions (mrd_sb 1 case / 74, psy chain 3,
  `getSwitchableRate` 1, `isInterpNeededMd` 1; the 5 non-mrd cases hold 35
  assertions). P2-9b's "11 new cases / +911 assertions" measured live: 11
  cases / 911 assertions (l17_inter 197/197 cases / 165,639 assertions).
- P2-9b's message says `test_p2_9_dispatcher.cpp` 967 lines and lists 11
  cases; measured: 967 lines, 11 `TEST_CASE`s matching the listed feature
  set (IFS 7, dispatcher IFS gate 1, component mask 1, use_intrabc 1,
  six-stage routing 1).
- P2-10a's message says "The 4 layout-terminator UB cells are pinned with
  the icf sentinels"; measured from `main_rdo.c` at `b84c009`:
  `dt_init_default_tables` pins THREE cells
  (`switchable_interp_fac_bitss[0][0] = 777`,
  `motion_mode_fac_bits[0][0] = 888`, `skip_mode_fac_bits[2][1] = 900000`),
  the same three P2-7b pins. The four are the `sr_inter` exempt cells
  (`sr_inter_swi[0]`, `sr_inter_mm[0]`, `sr_inter_fi[0]`,
  `sr_inter_ib[0]`).
- P2-10 live counts verified for this docs pass: `expected_rdo.txt`
  652,194 B / 6,497 lines, sha256
  6a040acf0566e3eda0db5658753302ed3b11ab1f8628929fb2fcf3ab38a4be68, ==
  the `b84c009` blob; first 651,517 bytes == the `a2337d8` blob; 6
  `dtrace` rows at lines 6,492-6,497; l19_encoder 19/19 / 47,123 and
  l8_bitstream 37/37 / 6,566 re-run live; 12 `.obu` + 1 recon raw in the
  goldens directory. The l6_pipeline counts (P2-10a 365/365 / 551,855;
  P2-10b 366/366 / 551,870) are from the slice commit messages, not
  re-run here.
- P2-10 generator sizes measured from the blobs (`a2337d8` -> `b84c009`):
  `extract_rdo.ps1` 25,175 -> 28,684 B / 324 -> 361 lines and `Emit-Block`
  invocations 136 -> 160 (161 with the helper definition);
  `svt_rdo_gen.c` 179,061 -> 192,790 B / 3,862 -> 4,085 lines (+13,729 B,
  +223 lines, matching the P2-10a message's +223); `rdo_shims.h` 47,170
  -> 48,506 B / 968 -> 986 lines; `main_rdo.c` 87,938 -> 98,684 B /
  1,652 -> 1,876 lines (+10,746 B, +224 lines); `expected_rdo.txt`
  651,517 -> 652,194 B / 6,491 -> 6,497 lines (+677 B, +6 rows).
  `git diff --numstat` reports `main_rdo.c` +224 and `svt_rdo_gen.c` +223,
  matching the blob line counts.
- P2-11a's message cites `test_p2_11_grid_decision.cpp:253`
  (`CHECK(ac.fastCost == r.costs[c])`) and `:257` (chosen cost) as the RED
  sites. Measured: at `efc5168` the checks are at :252 and :257; at
  `36d760e` (and HEAD `b3d52a9`) P2-11b's added emission case shifts them
  to :253 and :258. The provenance/P2-11 rows use the `efc5168` :252 and
  :257 anchors (the P2-11b `:253`/`:258` are the HEAD lines).
- P2-11 generator sizes/counts measured from the blobs (`b84c009` ->
  `efc5168`, unchanged by `36d760e`): `main_rdo.c` 98,684 -> 104,386 B /
  1,876 -> 1,990 lines (+5,702 B, +114 lines; `git diff --numstat` reports
  +114); `extract_rdo.ps1` 361 lines / 28,684 B, `svt_rdo_gen.c` 4,085
  lines / 192,790 B and `rdo_shims.h` 986 lines / 48,506 B are unchanged;
  `expected_rdo.txt` 652,194 -> 652,752 B / 6,497 -> 6,501 lines (+558 B,
  +4 rows); the `dtrace2` token counts are 38 for the three nc=2 rows and
  30 for leaf 1's nc=1 row; the P2-11a test file has 2 `TEST_CASE`s at
  `efc5168` and 3 at `36d760e` (the emission-equivalence case added by
  P2-11b).
- P2-11a's message says "l6 8/8 filtered / 13,347 assertions" only under
  `36d760e`; at `efc5168` the P2-11a commit message reports 2/2 cases / 538
  assertions for its new file and 6/6 / 825 for P2-10+P2-11. Both are
  commit-message counts; this docs pass did not rebuild the test exes
  (they predate `36d760e`), so they are recorded as reported, not
  re-measured. The artifact/expected_rdo/prefix/hash facts above were
  re-measured live.
- P2-12a's message says "G2 generator (`tools/golden_gen/main_rdo.c`,
  append-only Section 15)" and the P2-11a README/provenance rows call
  `emit_inter_grid_decision` Section 15. Measured at `0f7e725` (and
  `a288161`): `main_rdo.c` has NO Section 15 banner at `0f7e725` -
  `emit_inter_grid_decision` is appended after Section 14, and the
  `Section 15 (P2-12a)` banner at `main_rdo.c:1974` is the first Section
  15. The P2-11a rows above are left as written (history); the P2-12a and
  layer-gate rows record the measured numbering.
- P2-12 generator sizes/counts measured from the blobs (`0f7e725` ->
  `a288161` -> `6257c43`): `main_rdo.c` 104,386 -> 121,135 -> 122,713 B /
  1,990 -> 2,297 -> 2,317 lines (+16,749 B / +307 and +1,578 B / +20;
  `git diff --numstat` +307 and +20); `extract_rdo.ps1` 361 lines /
  28,684 B, `svt_rdo_gen.c` 4,085 lines / 192,790 B and `rdo_shims.h` 986
  lines / 48,506 B are unchanged at all three commits; `expected_rdo.txt`
  652,752 -> 657,717 -> 658,222 B / 6,501 -> 6,517 -> 6,518 lines (+4,965 B
  / +16 rows and +505 B / +1 row); row line numbers at `6257c43`: `refs`
  0-11 at 6,502-6,513, `cmp` 12-16 at 6,514-6,518 (cmp 16 is 6,518); token
  counts: `refs` 29 each, `cmp` 12-15 330 each, `cmp` 16 178; sha256
  0f7e725 C15CAA70...1B4C45 -> a288161
  BBC1BEA9D2A7239DDCEEB5073546D58CA9AB87B5281C85082354D5BA64D61816 ->
  6257c43 5675722A4420BD882F8DC4CE9D106FB91FDFC645D736D53281CEE868263A23BC
  (the `6257c43` blob; live at the docs pass); `verify_decode4.ps1` 464 -> 577 lines (+114 / -1,
  `git diff --numstat`).
- P2-12a's message says "l6_pipeline P2-12a 2/2 cases, 372/372 assertions";
  P2-12b's says "l6 P2-12a: 2 cases / 408 assertions". Both are
  commit-state counts: the new test file had 2 cases / 372 assertions at
  `a288161` and 408 at `6257c43` (the P2-12b commit changed the file by
  +14/-2 lines, `git diff --numstat`). P2-12b's "l19 21 cases / 60,310
  assertions" is consistent with
  the P2-11b 53,791: 53,791 + 6,519 = 60,310 (the artifact-C case reports
  6,519 assertions). Liveness of the slice counts at the docs pass: l7
  101/101 / 97,587, l8 40/40 / 6,924 and l17 198/198 / 165,666 were
  re-run clean; the l16 exe re-run hit the concurrent P2-12c RED (2 failed
  cases in `test_rdo_golden.cpp`: `UNIDIR_COMP_REFS` still 2 at `6257c43`),
  so l16's 361/361 / 7,066,251 is the commit-message count. The l6 exe
  did not start during the concurrent rebuild (0xC0000135); l6 counts are
  commit-message counts.
- l7 count discrepancy in the P2-11b summary (measured): the `36d760e`
  summary paragraph above says "l7 101/101 / 97,587"; at the committed
  `36d760e`/`0f7e725` tree `test_inter_symbols.cpp` has 24 `TEST_CASE`s
  (l7 total 98, not 101), and the 3 new compound cases land at `a288161`
  where l7 reports 101/101 / 97,587 (exe re-run at the docs pass matches). The
  `0f7e725` message itself warns that concurrent P2-12 WIP was in
  `src/l7_entropy` and the live exes predated `36d760e`; the P2-11 docs
  pass's l7 figure therefore reflects the WIP test state, not the
  `36d760e` commit. Recorded here; the old summary line is left as
  history.

- P2-12c's message cites the l6 RED at `test_p2_12c_rate_bridge.cpp:69`;
  measured at `440d4ce`: `:69` is
  `const auto crtRateRows = loadSection16("uni_crt_rate ");` and the
  `REQUIRE( cdfRows.size() == 3 )` is at `:70`. The P2-12c/12d messages'
  "first change at line 5124 `sr_inter_swi`" (and the P2-12b forecast) is
  the 0-based row index; the measured first changed 1-based line at
  `440d4ce` is 5,125 (`sr_inter_swi`), last changed 6,455.
- P2-12c's "pre-P2-12c prefix byte-identical" for `svt_rdo_gen.c`: all 4,085
  pre-P2-12c lines are unchanged, but the old file ends `};\n\n\n` and the
  new one `};\n\n// ====`, so the strict common byte prefix is 192,789 of
  192,790 B. The same holds for P2-12c2 (`193,199` of `193,200` B). The
  P2-12a/b claim of exact prefix identity in earlier rows was a line-level
  statement, not a byte-level one.
- P2-12c message line/count figures measured consistent: +7 lines to
  `svt_rdo_gen.c` and `extract_rdo.ps1`; `rdo_shims.h` +5/-1; `main_rdo.c`
  +86/-4 (+82 net); `expected_rdo` +32 rows / 567 changed / 0 removed;
  `icf_comprate` 300/320, `icf_cost` 99/99, `icf_reftype` 84/112, `sr_inter_*`
  84; `uni_dflt_cdf` 3, `uni_crt_dflt` 5, `uni_dflt_rate` 3, `uni_crt_rate`
  5, `uni_refbits` 16. SHA-256 `A625104B...A6717` verified from the blob.
- P2-12d's message lists only candidates 3/2/5 of the `cmp` 17 row; the
  committed row carries all 7 candidates (full table in
  `tools/golden_gen/README.md`). `cmp` 17's 178 tokens, `+503 B` / one row,
  sha256 `EC503468...2591C`, the 219 B / 6,144 B artifact pair and its
  hashes, and the 2,343/6,144 (Y 1,677/4,096 + U 504/1,024 + V 162/1,024)
  mask-mutation divergence are verified against the blobs/tree. The
  message's l6 `374/374 / 552,980` repeats the P2-12c total although the
  row-17 replay adds 139 assertions -> 553,119 derived (l6 exe cannot start
  here, 0xC0000135). Its "Section 17" and "emitted after Section 16" are
  correct; the l19 test comment's "expected_rdo.txt Section 15" refers to
  the shared `cmp` row-family emitter (`emit_inter_refs_compound`), while
  row 17 itself is emitted by Section 17 `emit_inter_masked_compound`
  through the same `cmp_emit` helper.
- P2-12c2's message reports `l17 198/198 / 165,666`; measured source count
  at `c19fbc4` is 199 `TEST_CASE`s (the new `test_p2_12c_mask_golden.cpp`
  case is the 199th), and the live exe reproduces 198/198 / 165,666 only
  because it was linked without the new file (its `--list-test-cases` has
  no `golden pi_seg`; `build/src/l17_inter/av1_l17_inter_tests.vcxproj`
  does not mention the file). The new case adds 152 assertions -> 199 /
  165,818 derived; not measured. The message's `svt_rdo_gen.c` +168,
  `rdo_shims.h` +27, `main_rdo.c` +108, `pi_seg` 10 rows / +535 B / sha256
  `08E16982...4DF8DD`, and the mask_type split (0,3,5,7,9 -> 0;
  1,2,4,6,8 -> 1) are verified from the blobs. The `TOTAL_UNIDIR_COMP_REFS`
  comment in `rdo_shims.h:441` cites `definitions.h:1367`; the reference
  enumerator is at `:1406` (`:1367` is `REF_FRAMES`).

- P2-12e (`092d933`) is l18-only and touched no golden: `cdfavg.h` 144 -> 54 B
  (72 -> 27 elements); l18 151/151 cases / 1,411,203 assertions (the RED
  state was 150/151 passed, 3 failed); full ctest 20/20 @ 376.90 s;
  `expected_rdo` 660,376 B / 6,561 lines, `expected_p2search` 60,034 B / 665
  rows and 15 `.obu` unchanged. The message's counts are consistent with the
  source (`test_encdec.cpp` gains one `TEST_CASE`; `avgCdfSymbols` fixture
  8,084 touched / 10,406 elements, was 8,129 / 10,451). The P2-12e commit
  landed after `556f43b` while the P2-12c/12d docs pass was in progress; the
  docs record both states (defect at `556f43b`; fix at `092d933`).

- P2-13a (`3c74270`) live measurements at this docs pass: artifact D and
  OBMC recon sizes/hashes (`272 B` / `16CAA0FA...E838F4`, `6,144 B` /
  `82354F1D...BA9B36`), the 16 `.obu` + 5 recon raws inventory,
  `expected_rdo.txt` 661,202 B / 6,565 lines / sha256 `297C3CF9...BA01D4`
  with the 660,376-byte prefix byte-identical and the 4 `dtrace3` rows at
  6,562-6,565 (43/43/63/63 tokens; candidate tuples and costs decoded as in
  the table above), `main_rdo.c` 140,355 B / 2,669 lines, the inter OBU of
  artifact D (payload starts at file offset 169; header byte 5 at offset 174
  is 0x47 vs artifact B's 0x43; SPS bytes unchanged), the new
  `test_p2_13_motion_mode.cpp` (2 cases) and `test_p2_13_obmc_artifact.cpp`
  (1 case), and `verify_decode4.ps1` 785 lines. Live re-runs at this docs
  pass: `golden_rdo` 661,202 B / same sha256 / diff 0; `golden_primitives`
  920,805 B / sha256 `8F022E82...AB7C2B` / diff 0; `golden_p2search` 60,034
  B / sha256 `1873FD26...025959` / diff 0; l17 199/199 / 165,818, l6 376/376
  / 553,351 (with the CUDA v12.2 `bin` on PATH), l16 363/363 / 7,066,398,
  l18 151/151 / 1,411,203, l19 23/23 / 73,290, l8 41/41 / 7,123;
  `verify_decode4.ps1 -InterSearchO 64` exit 0 / 6/6 planes; libaom-av1
  cross-decode 12,288 B, F1 0/6,144 (raw sha256 `4E29458E...FF48459`). Full
  ctest and the other 15 decode gates were not re-run at this docs pass (the
  commit message's ctest 20/20 @ 373.26 s is the recorded time; the other 15
  gates were verified under ffmpeg 8.0.1 at their landing commits).
- P2-13a naming/anchors (measured): "Section 19" is not a banner in
  `main_rdo.c`; the `dtrace3` emitter block sits at :1973-2099 between the
  P2-11 grid rows and the Section 15 banner, and the call is last in
  `main()` at :2667. Artifact D's `is_motion_mode_switchable` bit is "bit
  45" in the l8 test's MSB-first `bitAt` convention (byte 5 mask 0x04);
  the WARPED SPS bit is "bit 55" (byte 6 mask 0x01). `provenance.md` /
  `README.md` / `layers.md` use those names, with the byte offsets given
  where measured.

- P2-13b/P2-14a live measurements at this docs pass (code at `b19692f`):
  artifacts D2 (`301 B` / `118EB42B...6263AF`, `6,144 B` /
  `11229C2F...BF4A81`) and E (`1,630 B` / `840E1244...551AC`, `12,288 B` /
  `0062BD88...0D1304`), the 18 `.obu` + 7 recon raws inventory,
  `expected_rdo.txt` 663,011 B / 6,573 lines / sha256 `7A71446C...F5F1C16`
  with the 662,336-byte (`2fe6b64`) and 661,202-byte (`3c74270`) snapshots
  exact prefixes and the 4 `dtrace4` rows at 6,566-6,569 (43/83/83/83
  tokens, 20 candidates) + 4 `dtrace5` rows at 6,570-6,573 (53/43/43/43
  tokens, 9 candidates), `main_rdo.c` 153,075 B / 2,918 lines, and
  `verify_decode4.ps1` 947 lines. Live re-runs: `golden_rdo` 663,011 B /
  sha256 `7A71446C...F5F1C16` / diff 0; `golden_primitives` 920,805 B /
  sha256 `8F022E82...AB7C2B` / diff 0; `golden_p2search` 60,034 B / sha256
  `1873FD26...025959` / diff 0; l5 221/221 / 102,080, l6 380/380 / 554,090
  (P2-13 filter 4/4 / 764; P2-14 filter 2/2 / 312), l8 41/41 / 7,123, l16
  363/363 / 7,066,398, l17 199/199 / 165,818, l18 151/151 / 1,411,203, l7
  101/101 / 97,587, l19 25/25 / 81,509 (P2-13 filter 2/2 / 12,954; P2-14
  filter 1/1 / 1,726), all with the CUDA v12.2 `bin` on PATH. All nine inter
  decode gates re-ran exit 0 (`-Inter 64`, `-Inter2 64`, `-InterSearch 64`,
  `-InterSearch2 64`, `-InterSearchC 64`, `-InterSearchM 64`, `-InterSearchO
  64`, `-InterSearchW 64`, `-InterSearchG 64`); D2 and E each re-ran 12,288
  B / 6/6 planes content-1:1 under ffmpeg 8.0.1 on PATH; libaom-av1
  cross-decode 12,288 B with D2 F1 0/6,144 and E 0/12,288. The six artifact E
  GM-header byte mutations were reproduced live (938^0x40 -> 3,536/6,144
  first raw 6,272; 938^0x20 -> 5,792 first 6,144; 939^0x10 -> 5,984 first
  6,144; 939^0x40 -> 4,156 first 6,148; 937^0x10 -> frame 1 dropped;
  937^0x04 -> 6,096 first 6,144; F0 0 differing in all). Full ctest was not
  re-run at this docs pass (commit-message times 20/20 @ 373.93 s at
  `2fe6b64` and 20/20 @ 374.82 s at `b19692f`).
- P2-13b/P2-14a naming/anchors and count notes (measured at `b19692f`): the
  `dtrace4`/`dtrace5` emitters sit at `main_rdo.c:2101-2229` / `:2231-2347`
  after the P2-13a `dtrace3` block and before the Section 15 banner
  (`:2349`); calls are `:2915` / `:2916`. The `2fe6b64` message's "26
  candidates" and the `b19692f` message's "11 candidates" do not match the
  rows (measured 20 = 2+6+6+6 and 9 = 3+2+2+2) or their own cost lists (20
  and 9 values). `main_rdo.c:2238-2240`'s comment says `(-32,-32)` for the
  artifact-E GLOBALMV/NEARESTMV MVs; the rows and the driver oracle are
  `(-32,-16)` (packed -983072). Artifact D2's inter OBU payload starts at
  file offset 170 (byte 175 = 0x47), SPS payload byte 6 at offset 10 = 0x99;
  artifact E's inter OBU payload starts at offset 927, GM header bytes
  927..940 are `30 E0 20 00 00 43 64 00 00 00` + `DD FD F0 00`, SPS payload
  byte 6 at offset 10 = 0x98.

- P2-14b live measurements at this docs pass (code at `47a36bb`): artifacts
  E2 (`1,724 B` / `EC6C177E...F4F27C`, `12,288 B` / `53435F4E...1D585F`),
  the 19 `.obu` + 8 recon raws inventory, `expected_rdo.txt` 663,938 B /
  6,578 lines / sha256 `5DE2B78C...3CCD33` with the 663,011-byte (`b19692f`)
  prefix byte-identical and the `gmrot` row at 6,574 (18 tokens) + 4
  `dtrace6` rows at 6,575-6,578 (53 tokens each; 12 candidates), `main_rdo.c`
  159,894 B / 3,049 lines, `verify_decode4.ps1` 1,021 lines, the 19-byte E2
  GM header at 927..945 and SPS payload byte 6 at offset 10 = 0x98. Live
  re-runs: `golden_rdo` 663,938 B / sha256 `5DE2B78C...3CCD33` / diff 0;
  `verify_decode4.ps1 -InterSearchG2 64` exit 0 / 12,288 B / 6/6 planes
  content-1:1 under ffmpeg 8.0.1 on PATH; P2-14b test filters: l17 2/2
  cases / 15 assertions, l6 2/2 / 376, l8 1/1 / 46, l19 1/1 / 1,813. Full
  ctest was not re-run at this docs pass (commit-message time 20/20 @
  375.10 s).
- P2-14b naming/anchors and count notes (measured at `47a36bb`): the
  `dtrace6` emitter sits at `main_rdo.c:2349-2477` (after the P2-14a
  `dtrace5` block; before the Section 15 banner at `:2478-2479`), call
  `:3047`; `gmrot` print at `:2427`. The message's "12 measured candidates"
  matches the rows (nc 3/3/3/3); the per-leaf ME triples are (983028,
  1114104, 692158), (-720910, -983056, 863291), (786444, 524304, 647630),
  (-917490, -1048560, 454579) and the DRL stack weights are
  0/688/688,644/688,688,4. `bitstream.cpp:669`'s comment says "the E2
  ROTZOOM header is 22 bytes -> 176 bits", but the measured header (l8 test
  and E2 artifact bytes 927..945) is 19 bytes / 152 bits; the 256-byte
  `scrub` covers the worst-case 8-ref GM header (~127 bytes per the same
  comment). The l17 `test_p2_14b_gm_cost.cpp` ROTZOOM fixture is
  (-192512,197632,65478,6968,-6968,65478), distinct from E2's field model
  (-221184,228352,65418,6908,-6908,65418).

- P2-15a live measurements at this docs pass (code at `51e0ab7`): artifact F1
  (`234 B` / `86FAF15F...AA6460`, `12,288 B` / `BD54CF5B...E1576F7`), the
  20 `.obu` + 9 recon raws inventory (only the two F1 files are new vs
  `47a36bb`; the 19 earlier `.obu` and 8 earlier raws are byte-identical),
  `expected_rdo.txt` 664,574 B / 6,582 lines / sha256
  `D60A23D9...1F73F1` with the 663,938-byte (`47a36bb`) prefix byte-identical
  and 4 `dtrace7` rows at 6,579-6,582 (46/35/46/46 tokens; nc 2/1/2/2 = 7
  candidates), `main_rdo.c` 169,183 B / 3,234 lines, `verify_decode4.ps1`
  1,094 lines, F1's SPS payload byte 6 at offset 10 = 0x98 and byte 7 at 11
  = 0x30, the 11-byte inter header at 169..179 = `30 e0 20 00 00 6d 90 00 00
  02 00`. Live re-runs: `golden_primitives` 920,805 B / sha256
  `8F022E82...AB7C2B` / diff 0; `golden_p2search` 60,034 B / sha256
  `1873FD26...025959` / diff 0; `golden_rdo` 664,574 B / sha256
  `D60A23D9...1F73F1` / diff 0; `verify_decode4.ps1 -InterSearchF 64` exit 0
  / 12,288 B / 6/6 planes content-1:1 under ffmpeg 8.0.1 on PATH; P2-15
  test filters: l6 2/2 cases / 265 assertions, l8 1/1 / 77, l19 1/1 / 292.
  Full ctest was not re-run at this docs pass (commit-message time 20/20 @
  373.93 s).
- P2-15a naming/anchors and count notes (measured at `51e0ab7`): the
  `dtrace7` emitter sits at `main_rdo.c:2487-2661` (`dt7_emit` :2543,
  `emit_inter_grid_ifs_decision` :2607; after the P2-14b `dtrace6` rows,
  before the Section 15 banner now at :2663), call :3232; the
  `switchable_interp_fac_bits` capture is at `:368`/`:1721`, the restore at
  `:2612-2613`, and the sentinel re-poison at `:2659-2660`. Artifact F1's
  TU layout is TD 2 B (0..1) + SPS 11 B (2..12) + CS4 key OBU 152 B
  (13..164; 0x32 + uleb 149 + 149-byte payload) + TD 2 B (165..166) + inter
  OBU 67 B (167..233; 0x32, 0x41 = 65, 11-byte header at 169..179, 54-byte
  tile at 180..233). The commit message's mutation list is M1-M4 and
  M6-M8; there is no M5 in the `51e0ab7` message (a gap in the numbering,
  not a dropped result). The l8 test has no separate compile-RED (the API
  and the measured-bytes test were written together); the RED evidence is
  the l6 first-probe SIGSEGV + the l19 test-first compile C2039/C3861. The
  `51e0ab7` message's "7 candidates" matches the rows; the
  `-InterSearchF 64` gate is the 11th inter gate (20 total: 9
  geometry/color + 11 inter).

- P2-15b live measurements at this docs pass (code at `e75d75b`): artifact
  F2 (`333 B` / `18A08D8E...F520896`, `12,288 B` / `E2DAA337...DBE2AA`), the
  21 `.obu` + 10 recon raws inventory (only the two F2 files are new vs
  `51e0ab7`; the 20 earlier `.obu` and 9 earlier raws are byte-identical),
  `expected_rdo.txt` 665,380 B / 6,586 lines / sha256 `848C7B3B...941B1F`
  with the 664,574-byte (`51e0ab7`) prefix byte-identical and 4 `dtrace8`
  rows at 6,583-6,586 (83/53/53/53 tokens; nc 4/2/2/2 = 10 candidates),
  `main_rdo.c` 176,433 B / 3,374 lines, `verify_decode4.ps1` 1,170 lines /
  58,152 B, F2's SPS payload byte 6 at offset 10 = 0x9c and byte 7 at 11 =
  0x30, the 11-byte inter header at 170..180 = `30 e0 20 00 00 43 64 00 00 00
  80`. Live re-runs at this docs pass: `golden_primitives` 920,805 B / sha256
  `8F022E82...AB7C2B` / diff 0; `golden_p2search` 60,034 B / sha256
  `1873FD26...025959` / diff 0; `golden_rdo` 665,380 B / sha256
  `848C7B3B...941B1F` / diff 0; `verify_decode4.ps1 -InterSearchII 64` exit
  0 / 12,288 B / 2 frames / 6/6 planes content-1:1 under ffmpeg 8.0.1 on
  PATH; P2-15b test filters: l7 2/2 cases / 89 assertions, l6 2/2 / 299, l19
  1/1 / 413; full exes re-run live: l6 386/386 / 555,030 (71.2 s), l7 103/103
  / 97,676, l8 43/43 / 7,246, l17 201/201 / 165,833, l19 28/28 / 84,027.
  Full ctest was not re-run at this docs pass (commit-message time 20/20 @
  373.69 s).
- P2-15b naming/anchors and count notes (measured at `e75d75b`): the
  `dtrace8` emitter sits at `main_rdo.c:2663-2800` (`dt8_emit` :2683,
  `emit_inter_grid_ii_decision` :2745; after the P2-15a `dtrace7` rows,
  before the Section 15 banner now at :2801-2802), call :3372; the
  compiled-SVT `svt_aom_inter_fast_cost` oracle runs with
  `g_scs.seq_header.enable_interintra_compound = 1`, regular filter and the
  real default II CDF tables. Artifact F2's TU layout is TD 2 B (0..1) + SPS
  11 B (2..12) + CS4 key OBU 152 B (13..164; 0x32 + uleb 149 + 149-byte
  payload) + TD 2 B (165..166) + inter OBU 166 B (167..332; 0x32, uleb
  `a3 01` = 163, 11-byte header at 170..180, 152-byte tile at 181..332). The
  message's "all 10 candidates" matches the rows (nc 4/2/2/2) and its cost
  list covers 10 values. The l6 dtrace8 replay and the l19 artifact test pass
  on first build after generation, proven discriminating by M3 and M1/M2/M4;
  the slice RED is the l7 compile RED + the l19 artifact-missing RED. The
  `-InterSearchII 64` gate is the 12th inter gate (21 total: 9 geometry/color
  + 12 inter). P2 close measurements (P2 series `cd0e086` .. `e75d75b`): 56
  commits; `src/` +26,227 / -228 across 119 files; non-test `src/` +12,370 /
  -199 across 61 files (l6_pipeline 4,601, l16_rdo 2,620, l19_encoder 2,214,
  l5_motion 1,239, l17_inter 1,096, l8_bitstream 304, l7_entropy 294,
  l18_picmgmt 2); tests `src/` +13,857 / -29 across 58 files; `expected_rdo`
  371,537 -> 665,380 B / 5,111 -> 6,586 lines; 21 `.obu` + 10 raws; 21
  decode gates; ctest 20/20 @ 373.69 s. The P2-16 close is the Lead's close
  record + roadmap update (`docs/p2_close_2026-12-17.md`), not a code commit;
  next is P3 full RD.

## P3 full-RD provenance (P3-1..P3-10 incl. P3-9b, 2026-12-17/18)

P3 replaces the fast-cost/SAD decision policy with SVT's full-RD decision
loop (`docs/p3_full_rd_design_2026-12-17.md`). Design `8d7a217` (docs-only,
380 lines at that commit; 419 lines / 37,700 B at `8ffa80f`) recorded the
measured unported-A4 inventory at `e75d75b` (8,097 nb P3/P4 portable
remainder; 1,432 nb landed by P2; 90 nb inter rate block -> 9,619 nb total
measured A4 surface; rd_cost.c live unported 405 nb, the gap's 766 omitting
135 nb of bodies), the six corrections to the brief (the five libaom-style
rd-cost primitives do not exist in the pinned SVT tree;
`calc_scr_to_recon_dist` is `calc_scr_to_recon_dist_per_quadrant`; the TX
domain was one short and `txsize_to_bsize` was the identity; the gap's
rd_cost.c 766 nb omits 135 nb; P2's chooser is a driver-equivalent, not a
verbatim `svt_aom_product_full_mode_decision`; the full-cost path is
threaded in l6 `FlCtx::fullLoopFn`/`fullLoopPd0Fn`/`fullLoopLightPd1Fn`
(`md_core.h:367-376`) but unwired), the reference RD data flow mapped onto
the ported pieces, the ordered P3-1..P3-10 slice plan, and the P3-10
switch-over + deliberate re-baseline plan (expected_rdo P2 rows,
expected_p2search, GATE, the 21 `.obu` + 10 raws + 21 decode gates;
`dtrace..dtrace8` 30 rows and `cmp` 16/17 hybrid rows to revisit; Sections
1-13, 16 + `pi_seg` expected stable). No source edited by `8d7a217`.

P3-1 (`6bbd2f3`, code at `6bbd2f3`) landed the full-RD cost surface in
`src/l16_rdo/rd_cost.{h,cpp}` (7 `rd_cost.c` functions verbatim, 278 nb)
and fixed two latent W25 TX-domain defects in `rate_est.{h,cpp}` (TX_SIZES
4 -> 5 / MAX_TX_CATS 3 -> 4 / TXFM_PARTITION_CONTEXTS 15 -> 21 /
`txfmPartitionContext` formula; `txsizeToBsize` identity -> reference
`txsize_to_bsize` map) with the `inter_rate_bridge.cpp` placeholder fill
for the new CDF rows. The oracle is the new independent `golden_p3rd` tool
(separate from G2 because `rdo_shims.h` keeps the reduced 4/3/15 domain
baked into the committed P2-6 rows): `p3rd_shims.h` + `extract_p3rd.ps1`
-> `svt_p3rd_gen.c` + `main_p3rd.c`; `expected_p3rd.txt` 59 rows / 9,981 B
sha256 `341C8623...258D9DE8`. RED C1083 `'rd_cost.h'`; GREEN P3-1 7/7 /
8,338, l16_rdo 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11
mutations killed. P3-2 (`8ffa80f`, code at `8ffa80f`) landed
`calc_scr_to_recon_dist_per_quadrant` (50 nb) in
`src/l6_pipeline/rd_dist.{h,cpp}` over `picops::spatialFullDistortion`
with `golden_p3rd` Section 5 `rd_quad` 12 rows; `expected_p3rd.txt` 71
rows / 10,701 B sha256 `F54316AA...52488930`; `svt_p3rd_gen.c` 739 -> 816
lines / 31,435 -> 35,453 B; RED C1083 `'rd_dist.h'`; GREEN P3-2 2/2 / 106,
l6_pipeline 388/388 / 555,136, l16_rdo P3-1 7/7 / 8,339, ctest 20/20 @
382.98 s; 10/10 mutations killed. `88ecc19` is the Lead's P3 docs/state
commit (AGENTS.md, README.md, docs/todo.md, docs/project_status.md,
docs/production_program_2026-12-17.md, docs/gap_itemization_2026-12-17.md;
it touches no code, generator, golden or these three docs). No switch-over
or re-baseline started; no new `.obu`; 21 `.obu` + 10 raws unchanged.

P3-2b (`e65830b`, code at `e65830b`) landed the two coefficient-cost
wrappers in `src/l16_rdo/rd_cost.{h,cpp}` - `txbEstimateCoeffBitsPd0`
(`svt_aom_txb_estimate_coeff_bits_pd0`, `rd_cost.c:1206-1231`, 23 nb) and
`txbEstimateCoeffBits` (`svt_aom_txb_estimate_coeff_bits`,
`rd_cost.c:1233-1328`, 85 nb) - over the landed `costCoeffsTxb`/`costSkipTxb`
chain (179 non-blank port lines in `rd_cost.{h,cpp}` + 20 in
`rate_est.{h,cpp}`), and extended `golden_p3rd` with Sections 6-9: `txb`
95, `txb_pd0` 76, `txb_comp` 5, `txb_upd` 8 (184 rows), moving
`expected_p3rd.txt` 71 -> 255 rows / 10,701 -> 21,819 B (first 10,701 bytes
byte-identical; sha256 `86668997...1AF5D4844`); `extract_p3rd.ps1` 147 -> 235
lines / 9,202 -> 17,008 B (`Emit-Block` calls 46 -> 103); `svt_p3rd_gen.c` 816 ->
3,598 lines / 35,453 -> 230,488 B LF-only; `p3rd_shims.h` 379 -> 559 lines;
`main_p3rd.c` 693 -> 1,136 lines. The oracle rate tables are the reference's
default CDF-derived tables (`svt_av1_default_coef_probs(qindex)` +
`default_intra/inter_ext_tx_cdf` -> `svt_aom_estimate_coefficients_rate` +
`svt_aom_get_syntax_rate_from_cdf`); the replay builds the port tables from
l7 `entropy::initDefaultEcFrameContext` + the same port routines. Two latent
defects found by the oracle and fixed: (1) `FcTokenCdfs` / `coeffFacBits`
were sized with the G2 legacy `TX_SIZES = 4`; the reference domain is 5
(`TX_64X64` / `TX_32X64` / `TX_64X32` have `txs_ctx` 4), so the port
token/coeff tables moved to `L16_TX_SIZES`, `estimateCoefficientsRate` loops
5, and the existing `pipeline.cpp` token copy now carries the 5th table
(the old 4-table `memcpy` truncated it); `TX_SIZES` stays 4 as the G2 tag.
(2) `estimateCoefficientsRate` indexed `coeffBrCdf[tx_size]` without the
reference `AOMMIN(tx_size, TX_32X32)` clamp (`md_rate_estimation.c:558`), so
`lps_cost` differed only for `txs_ctx` 4 (1,077 ints; byte 31800 ->
`lps_cost[4][0]`); the reference-trained `test_rate_est.cpp` oracle was
fixed the same way and its loop extended to 5 (also fixing its 4-entry
`brRate` one-past local). RED C2065/C4430/C2146 then first-row
`CHECK(out.y == r[22])` `0 == 12226`, cb `0 == 240`, cr `0 == 575`; GREEN
P3-2b 6/6 / 875, l6_pipeline 394/394 / 556,011, l16_rdo 370/370 / 7,076,629,
ctest 20/20 @ 377.99 s; 16/16 mutations killed.

P3-3 (`ecbf2b6`, code at `ecbf2b6`) landed the coding-loop context
generation: `codingLoopContextGeneration`
(`svt_aom_coding_loop_context_generation`, `rd_cost.c:1475-1494`, 19 nb) in
`src/l16_rdo/rd_cost.{h,cpp}`; the four mode-context getters in
`src/l16_rdo/inter_ctx.{h,cpp}` - `getSkipContext` (`entropy_coding.c:983-990`,
7 nb), `getKfYModeCtx` (`:1004-1021`, 17 nb), `getSkipModeContext`
(`:1097-1104`, 7 nb), `getIntraInterContext` (`:1126-1143`, 15 nb) - plus
the l16 twin of `intra_mode_context` (`common_utils.c:134-148`, 15 nb) and
the reuse of P2-7a `collectNeighborsRefCounts` (`entropy_coding.c:1883-1908`);
and `productCodingLoopInitFastLoop` (`product_coding_loop.c:958-964`, 6 nb)
in `src/l6_pipeline/coding_loop_helpers.{h,cpp}`. 164 non-blank port lines
across seven non-test files; `md_core.cpp` dropped its file-local
`isInterSinglerefMode` copy (the new `inter_ctx.h` include made the
`l16_rdo` function visible via ADL) and calls `l16_rdo::isInterSinglerefMode`
at `:1929` / `:2313` (range-identical 13..16). `golden_p3rd` Section 10
`ctxgen` 24 rows (6 scenario classes x 4 availability patterns, run
through the reference `product_coding_loop_init_fast_loop`) moved
`expected_p3rd.txt` 255 -> 279 rows / 21,819 -> 24,183 B (first 21,819 bytes
byte-identical; sha256 `B0B16575...A686A21175`); `extract_p3rd.ps1` 235 ->
250 lines / 17,008 -> 18,292 B (`Emit-Block` calls 103 -> 112); `svt_p3rd_gen.c`
3,598 -> 3,738 lines (3,463 non-blank) / 230,488 -> 236,535 B LF-only;
`p3rd_shims.h` 559 -> 572 lines; `main_p3rd.c` 1,136 -> 1,333 lines. The
first fixture draft entangled availability with inter/intra, leaving
compound-ref counting unexercised (mutation M17 survived); the fixture was
reworked and all 21/21 mutations die. RED C2182/C2065 `InterBlockMi` then
first-row `CHECK(st.context.intraLumaTopCtx == r[28])` `81 == 0`, left
`82 == 0`, isInter `83 == 0`, skipMode `84 == 0`, skipCoeff `85 == 0`; GREEN
P3-3 2/2 / 401, l6_pipeline 396/396 / 556,413, l16_rdo 370/370 / 7,076,630,
ctest 20/20 @ 375.64 s. One standalone l6 run logged a transient
`svtPmeSadLoopKernel` `4067 == 4066` (not reproduced; 12/12 in isolation and
the next two full runs); flagged as a possible pre-existing order/uninit
flake, not touched by P3-3. `1caa85a` is the docs-only P3-4 state/plan
commit (+32 lines in `docs/p3_full_rd_design_2026-12-17.md`, 583 lines /
48,964 B at `1caa85a`): measured spans `av1_perform_inverse_transform_recon_luma`
(`product_coding_loop.c:695-752`, 58 nb), `av1_perform_inverse_transform_recon`
(`:754-953`, 195 nb), `perform_dct_dct_tx` (`:5520-5845`, 308 nb),
`full_loop_core` (`:6772-6962`, 166 nb); reusable surfaces and the four-part
plan (oracle rows; recon + `perform_dct_dct_tx` port; `full_loop_core` +
`FlCtx::fullLoopFn` binding; RED/mutation sweep). No switch-over or
re-baseline started; no new `.obu`; 21 `.obu` + 10 raws unchanged.

P3-4 (`2ef76a3`, code at `2ef76a3`) landed the `full_loop_core` single-DCT
path as 834 nb in `src/l6_pipeline/md_core.cpp` (746 nb; `+851/-37` lines)
+ `src/l6_pipeline/md_core.h` (87 nb; `+144/-1`) + `src/l16_rdo/rd_cost.h`
(1 nb; `+6/-6`: the duplicate `kComponent*` constants are dropped and the
existing `l16_rdo/full_loop.h` copy is included at `rd_cost.h:32`; the
constants have lived in `src/l16_rdo/full_loop.h:85-90` since `ea1300b`). The ported
reference bodies are `av1PerformInverseTransformReconLuma` (`md_core.cpp:3982`;
`product_coding_loop.c:695-752`, 58 nb), `av1PerformInverseTransformRecon`
(`:4031`; `:754-953`, 195 nb), `getEffectiveAcBias` (`:4220`; `ac_bias.c:197`),
`skipChromaRateEst` (`:4233`; `full_loop.c:1793`), `getStartEndTxDepth`
(`:4401`; `product_coding_loop.c:6635-6665`, txs-off fold), `performDctDctTx`
(`:4423`; `:5520-5845`, 308 nb), `svtAomFullLoopUv` (`:4602`;
`full_loop.c:2033-2497`) and `fullLoopCore` (`:4837`; `:6772-6962`, 166 nb),
plus the leaf helpers `av1GetMaxEob` (`:3881`), `invTransformReconWrapper`
(`:3892`), `pictureCopyY/Cb/Cr` (`:3927/:3937/:3948`), the `txOrg` lookup,
residual kernels, 32-bit full distortion and `av1GetMaxUvTxsize`. `FlCtx`/
`MdCand`/`MdCandBf` gained the consumed full-loop window (`md_core.h`;
`FullLoopLeaves` `:176`, `FlCtx::fullLoopLeaves` `:469`, `MdCandBf::
blk_y_has_coeff` `uint16_t` `:331`). `mdStage1`/`mdStage2`/`mdStage3` call
`(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)` (`md_core.cpp:281` /
`:316` / `:426`); the drivers leave `fullLoopFn` null, so the P2 forced/search
decision path is unchanged and all 21 `.obu` + 10 raws stay byte-identical
(switch-over is P3-10). Real leaves bind through `bindRealFullLoopLeaves(ctx,
&quantCarrier)` (`:4391`): `transforms::estimateTransformN2`
(`flRealEstimateTransform` `:4348`), `l16_rdo::quantizeInvQuantize` through a
`QuantInvQuantCarrier` (`flRealQuantizeInvQuantize` `:4362`) and
`mdc::invTransformReconWrapper` (`flRealInvTransformRecon` `:4377`); fixture
leaves are injectable through `FlCtx::fullLoopLeaves`.

The oracle is NARROWED AND NAMED: `golden_p3rd` Section 11 emits 30 rows
over the 64x64 4:2:0 q100 2x2-cell fixture - `fl_recon_luma` x5 (2x2 32x32
depth 1 masks 0x0F/0x05; 64x64 depth 2 intra and inter 0xA5A5; 64x64 depth
0), `fl_recon` x5 (luma+chroma, has_uv 0/1, uv_mode 0/1), `fl_tx` x6
(inter/intra, 4 leaves, tx-skip, spatial-SSE and TX-domain distortion),
`fl_loop` x14 (cases 0-3 the 2x2 inter grid with skip contexts 0/2/1/2; 4-7
the 2x2 intra grid; 8 MDS1-style luma-only TX-domain row with no prediction
callback; 9 skip+skip_mode adoption on zero residual (`skipModeOut` 1,
`cost 793`); 10 skip adoption only (`skipModeOut` 0, `cost 13221`); 11
skip_mode allowed on a nonzero residual (`skipModeOut` 0); 12 skip_mode on a
zero residual (`skipModeOut` 1, `cost 1190 / rate 18`); 13 block-skip
decision on a nonzero residual). Digests are FNV-1a 64 over the block planes;
buffers are 0x5A-sentineled so untouched bytes are pinned. This is NOT a
compiled-SVT `full_loop_core` transcript: the reference body pulls ~15 function
bodies plus `svt_aom_estimate_transform` / `svt_aom_quantize_inv_quantize` /
`svt_aom_inv_transform_recon_wrapper`, whose oracles belong to the transform
campaign. The three leaves are exact fixture formulas in both `main_p3rd.c`
(`:183` estimate, `:197` quantize, `:224` inv recon) and the replay
(`test_p3_4_full_loop.cpp:188` / `:198` / `:221` `fixtureInvRecon`): estimate
`coeff = residual * 8`; quantize `q = 93 (DC) / 112 (AC)` = `dc/ac_qlookup_QTX
[100]`, `quant = trunc(coeff/q)`, `recon_coeff = quant*q`, eob = last nonzero
scan index + 1; inverse recon `rec = clip(pred + recon_coeff/8)`. Everything
else is reference code verbatim; the TXS/TXT/CFL/chroma-detector/WM-refinement
arms, the ac_bias/SSIM distortion arms, `update_skip_ctx_dc_sign_ctx` and
`bypass_encdec` are gated off by shims that assert if reached (`p3rd_shims.h`
`:902-963`; named P3-6/P3-7/P3-8/P3-10). The replay closes the gap with three
real-leaf tests: (a) a nonzero 32x32 inter leaf composed independently from
`estimateTransformN2` + `quantizeInvQuantize` (reference q100 quant rows built
from `dcQuantQtx`/`acQuantQtx` + the reference `invert_quant` formula) +
`invTransformReconWrapper` pins eob/quant/recon bytes,
`full_dist == (SSD_Y+SSD_U+SSD_V) << 4` and `full_cost == RDCOST(33847,
total_rate, full_dist)` (`:781`); (b) the oracle zero-residual skip-mode row
(real leaves collapse to the fixture leaves when eob == 0) reproduces
`full_cost 1190 / total_rate 18 / full_dist 0 / skip_mode 1` and the three
recon digests (`:868`); (c) `mdStage3` with `fullLoopFn == nullptr` equals a
direct `fullLoopCore` call (`:915`).

Bugs caught. (1) `FlCtx::blk_y_has_coeff` was `uint8_t` while the reference
`BlkStruct.y_has_coeff` is `uint16_t` (`coding_unit.h:179`) and 64x64
tx-depth 2 has 16 TUs; the 0xA5A5 rows forced the width fix (`md_core.h:331`).
(2) Before commit, neither oracle `main()` (`main_p3rd.c:2367`) nor the
replay (`test_p3_4_full_loop.cpp:139`) called the init-time
`svt_aom_build_tx_org()` / `pipeline::buildTxOrg()` (`transforms.c:55`;
`coding_loop_helpers.cpp:575`), so every TU origin was (0,0); the M2 mutation
(`recon is_inter=false`) survived until the table was built, then is killed by
the 64x64 depth-2 inter digest (quad vs raster order). RED: first build of
`test_p3_4_full_loop.cpp` against the pre-port tree failed with `C2039
'bindRealFullLoopLeaves': is not a member of 'pipeline::mdc'`, `C3861
'fullLoopCore': identifier not found`, `C2039 'fullLoopCore': is not a member
of 'pipeline::mdc'`; after the port was in place the replay failed 3 of 8
cases / 28 of 401 assertions on the first run (missing `coeffRateEstLvl = 1`
in the replay fixture: oracle 1,439,241 == port 444,428 on `fl_loop`
total_rate; chroma residual stride bug in the test's independent composition:
`eob_u 84 == 85`, `eob_v 113 == 73`, `full_dist 6,342,944 == 12,188,320`),
all fixed in the test fixture. GREEN: P3-4 8 cases / 401 assertions;
l6_pipeline 406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @
376.34 s; 11/11 mutations killed (table below). Guards at `2ef76a3`: GATE
920,805 B / 442 lines diff 0; `expected_rdo` 665,380 B / 6,586 lines diff 0;
`expected_p2search` 60,034 B / 665 rows diff 0; `expected_p3rd` 24,183 ->
27,418 B / 279 -> 309 rows (first 279 rows byte-identical, 30 appended)
sha256 `9D067E338DC6997856FA7F12CE12FF9857B65D1170F450FCBB8C1B6C7964ED32`;
21 `.obu` + 10 raws byte-identical. Shared oracle row-count cases in
`test_p3_1_full_cost.cpp` (l16) and `test_p3_2b_txb.cpp` (l6) moved
`byTag.size()` 10 -> 14. Named deviations: (1) the 2x2 grid of 32x32 leaves
fills the 64x64 fixture exactly, so the aligned_width/height distortion
cropping fold is ported but unexercised; (2) fixture leaves are not the real
transform/quantizer math - the real-leaf bridge covers one nonzero 32x32 leaf
+ chroma and the zero-residual row, while 64x64 depth-2 real-leaf recon stays
oracle-only via fixture leaves; (3) `bypass_encdec` recon-pointer branch
ported but gated off; (4) TXS-enabled `getStartEndTxDepth` arms and
`txShortcutBypassTxTh` shortcut gated off (P3-6); (5) chroma detector/CFL
arms gated off (P3-8).

P3-5 (`5d2778d`, code at `5d2778d`) landed `svt_aom_product_full_mode_decision`
(`mode_decision.c:3882-4132`) as `src/l6_pipeline/full_mode_decision.{h,cpp}`
(79 + 237 lines; 213 nb = `.cpp` 174 + `.h` 31 + `md_core.h` 8; CMake adds
`full_mode_decision.cpp` and `tests/test_p3_5_full_md.cpp`) and extended
`md_core.h` (+12 lines / 8 nb: `MdcWmParams` `:114-122`, `MdCand::drl_index`
`:161`, `MdCand::wm_params[2]` `:163`). `pipeline::productFullModeDecision`
(`full_mode_decision.cpp:77`) takes `FullMdBlk` (`full_mode_decision.h:47`:
`cl::ClBlk` + `cost` + `full_dist`) and `FullMdEnv` (`.h:57`: `stage3TotalCount`,
`sharpnessUnipredBias`, `isNoiseLevel`, `pictureQp`, `mdPaletteLevel`,
`interpolationFilter`, `fullSbLambdaMd[2]`, `refMvStack[29]`, `refMvCount`,
`interModeCtx`; `kFullMdRefTypes` 29 `.h:40`). Behavior mirrored: strict-`<`
first-min over `full_cost` gated by `stage3TotalCount > 1`; unipred bias
`cost * uni_psy_bias[picture_qp] / 100` for single-ref INTER when
`sharpnessUnipredBias && isNoiseLevel` (`md_process.c:29`); cost =
`RDCOST(full_sb_lambda_md[0], total_rate, full_dist)` written unless
`pd_pass == PD_PASS_1 && fixed_partition`; `fillBlockModeInfo` (`:37`)
projection; INTER: `drl_index`, compound-average assert, `palette_size` 0,
`predmv[0]`/`predmv[1]` (`hasSecondRef`), wm copy for WARPED_CAUSAL / GLOBALMV
/ GLOBAL_GLOBALMV (`copyWm` `:66`), pd_pass 1 `inter_mode_ctx` + `av1DrlCtx`
`drl_ctx[0..1]` (NEWMV, `ref_mv_count > idx+1`) and `drl_ctx_near[0..1]`
(`haveNearmvInInterMode`, near stack offset 1..2); INTRA: palette no-copy +
`skip_mode_allowed = 0` (non-intrabc); TX: `block_has_coeff`/`cnt_nz_coeff`,
`skip_mode |= !block_has_coeff` with candidate y/u/v clear,
`skip = !block_has_coeff`, tx_type/tx_type_uv, eob/quant_dc copies.
`generateMdStage0Cand` (`md_inject.cpp:1549`, pinned by
`test_md_inject.cpp:4091`) and `av1DrlCtx` (`md_slices2.cpp:428`) were already
landed in P2; P3-5 adds compiled-SVT rows for `av1_drl_ctx` and pins it
through the winner's `drl_ctx`/`drl_ctx_near` commit. Oracle Section 12 = 31
rows: `full_md_drl` x12 and `full_md` x19 (case list in the row table below;
each `full_md` row is 145 tokens = tag + 78 inputs + 66 outputs; the row
fixture and every output are pinned in `test_p3_5_full_md.cpp`). RED: the
port and oracle were written together and the replay passed its first complete
build (2 cases / 1,325 assertions) after intermediate port compile failures
(`C2039 'isInterSinglerefMode' is not a member of 'pipeline::l16_rdo'` - a
forward declaration inside `namespace pipeline` shadowed `::l16_rdo`; `C2039
cost/full_dist not members of cl::ClBlk`; `C2039 drl_index not a member of
MdCand`); per the first-build-pass rule the slice is proven discriminating by
24/24 mutations killed. GREEN: P3-5 2 cases / 1,325 assertions; l6_pipeline
406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 388.93 s.
Guards at `5d2778d`: GATE 920,805 B / 442 lines diff 0; `expected_rdo`
665,380 B / 6,586 lines diff 0; `expected_p2search` 60,034 B / 665 rows diff
0; `expected_p3rd` 27,418 -> 34,388 B / 309 -> 340 rows (first 309 rows
byte-identical, 31 appended) sha256
`880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F`;
21 `.obu` + 10 raws byte-identical. Row-count cases moved 14 -> 16. Named
deviations: (1) SSIM two-pass selector gated (`tune_ssim_level > 0`); only the
SSD->RD arm ported; (2) palette pmi/color_idx_map copy gated (P4) - only the
palette_info non-null + palette_level 0 no-copy row is pinned; (3)
bypass_encdec coeff_tmp copy gated (P4); (4) compound winner at pd_pass 1
gated (`av1_ref_frame_type` is a single-ref shim, `p3rd_shims.h:971`); the
compound row runs at pd_pass 0 where `av1_ref_frame_type` is not read; (5)
generate_md_stage_0_cand already landed in P2 and not re-oracled; (6) 32x32
rows only, 64x64 palette rows unexercised; (7) inter-intra fields
projection-only; (8) wm alpha/beta/gamma/delta copied, not oracled;
`interp_filters` copied (case 6 carries 1 and outputs 1) but the
SWITCHABLE+skip_mode IMPLIES assert is vacuous in every row (env
`interpolation_filter` is 0; case 6's candidate carries 1 = EIGHTTAP_SMOOTH).

P3-6 (`27fa48a`, code at `27fa48a`) landed the DCT-only TX search in
`src/l6_pipeline/md_core.{h,cpp}` (+497/-42 `.cpp`, +55/-3 `.h`; 552 added
non-test src lines, net +507; `src/l6_pipeline/CMakeLists.txt` +2/-1 adds
`tests/test_p3_6_full_tx.cpp`). Ported bodies (`pipeline::mdc::`):
`getEndTxDepth` (`md_core.cpp:4407`; `product_coding_loop.c:4059-4071`),
`searchDctDctOnly` (`:4434`; `:4475-4503`), all arms of `getStartEndTxDepth`
(`:4458`; `:6635-6674`; the P3-4 TXS gate is removed), `flFullCostCtx`
(`:4496`; shared full-cost projection feeding `fullCost` + the tx-size-bits
calls, above/left txfm-context pointers via `naTopPtr`/`naLeftPtr`),
`initTxCandBf` (`:4534`; `:5039-5146`), `updateTxCandBf` (`:4563`;
`:5148-5220`), `txTypeSearchDctOnly` (`:4591`; `:4534-5037` narrowed to the
only_dct_dct arm; asserts `only_dct_dct`), `performTxPartitioning` (`:4789`;
`:5222-5371`: tx_depth loop, depth-1/2 candidate buffer hand-off, prev-depth
coeff exit threshold, per-TU coefficient bits + distortion, tx-size-bits RD
cost for TX_MODE_SELECT, quadrant threshold early exit, best-depth
write-back), `fullLoopCore` (`:5314`) dispatch at `:5350-5371` mirroring
`:6838-6857`, and `rightSignedShift` (`:4216`; `definitions.h:547`), which
also fixes a latent P3-4 `performDctDctTx` negative-shift UB for TX_64X64
spatial=0. New `FlCtx` fields (`md_core.h:482-495`):
`txsPrevDepthCoeffExitTh`, `txsIntra/InterClassMaxDepthSq/Nsq`,
`txsQuadrantThSf`, `cand_bf_tx_depth_1/2`, `tx_depth`, `txb_itr`,
`txb_1d_offset`.

The oracle (`golden_p3rd` Section 13, 68 appended rows) covers: `tx_dct_only`
22 (bsize 8x8..64x64, inter/intra class, reduced set, mds_do_txt, mdStage,
use_tx_shortcuts_mds3, bypass/perform_mds1, block_has_coeff, luma_fast_dist
gate, qp 100/0), `tx_start_end` 19 (every `get_start_end_tx_depth` arm, incl.
in-picture x/y bounds, intra/inter sq+nsq class maxima, 8x8/4x4
mimic_only_tx_4x4, bypass below/at threshold, mdStage 2, 128x128) and
`full_tx` 27 (30 inputs + 37 outputs: eobs, fullCost/totalRate/fullDist,
skip/coeff flags, tx_depth, tx type Y/UV, quant_dc_y0, recon/quant/recon-coeff
digests, above/left txfm contexts; 32x32 2x2 leaves + 64x64; depths 0..2;
TX_MODE_LARGEST/SELECT; TXS on; TXT on/off; class max sq/nsq; prev_depth_exit
255; quadrant_th 10/1; bypass hit/miss; apply_pf; use_tx_shortcuts_mds3;
mimic 8x8; spatial vs TX-domain; coeff rate lvl 0/1; srcMode 0/1/3; skip ctx
0/1; skip decision; skip_mode_allowed; layout comment `main_p3rd.c:2360`).
`extract_p3rd.ps1` 304 -> 323 lines / 23,287 -> 24,967 B (`Emit-Block` 145 ->
158; `svt_p3rd_gen.c` 5,708 -> 6,752 lines / 341,079 -> 399,046 B);
`p3rd_shims.h` 976 -> 1,048 lines / 47,088 -> 50,250 B (+93/-21);
`main_p3rd.c` 2,382 -> 2,974 lines / 115,567 -> 147,368 B (+531/-5);
`expected_p3rd.txt` 340 -> 408 rows / 34,388 -> 44,492 B, first 34,388 bytes
byte-identical, sha256 `C6722D8A...AFCC70`.

RED -> GREEN. RED: build of `av1_l6_pipeline_tests` failed at link with
`LNK2019` unresolved external symbol `pipeline::mdc::searchDctDctOnly`
(referenced from `test_p3_6_full_tx.obj`) + `LNK1120`; also captured during
the port: full_tx case 3 failed 9 assertions (per-TU distortion set-to-zero
contract + [0][1]/[0][0] DIST_CALC slot mix-up), the 64x64 rows (negative
shift), and the `initTxCandBf` residual copy (int16 stride used as bytes):
120 -> 41 -> 9 -> 0 failed over the debugging passes. GREEN: P3-6 3/3 / 1,062
(tx_dct_only 23, tx_start_end 39, full_tx 1,000); P3-4 8/8 / 417 (section 7
rewritten; was 401); l16_rdo 370/370 / 7,076,640; ctest 20/20 @ 376.92 s
(first run 19/20, l16_rdo 369/370 stale `byTag.size() == 16`); 10/10
mutations killed (`-tc=*P3-6*,*P3-4*`, 11 cases / 1,479 assertions; table
below). Guards: GATE 920,805 B / 442 lines, `expected_rdo` 665,380 B / 6,586
lines, `expected_p2search` 60,034 B / 665 rows, 21 `.obu` + 10 raws
unchanged.

Named deviations: (1) intra TXS and multi-type TXT are P3-6b assert gates
(rows INTER + `update_skip_ctx_dc_sign_ctx == 0`; `tx_initialize_neighbor_arrays`
/ `tx_update_neighbor_arrays` / `av1_intra_luma_prediction` /
`svt_aom_get_qp_based_th_scaling_factors` / `svt_aom_satd` assert-gated shims;
`txTypeSearchDctOnly` asserts `only_dct_dct`); (2) ac_bias/psy and tune_ssim
distortion asserted out; (3) `updateTxCandBf` copies the 16 luma `quant_dc_y`
bytes only (the reference 64-byte over-copy reaches u/v/eob.y, overwritten
before read); (4) TX_64X64 TX-domain distortion uses the reference stride/cap
32 (top-left 32x32 coefficient window only); (5) flagged pre-existing P3-1
defect, NOT fixed (append-only prefix): reference `svt_aom_init_xd`
(`adaptive_mv_pred.c:1061-1062`) / `set_mi_row_col`
(`entropy_coding.c:4704-4705`) set `xd->n8_w/n8_h = bwidth>>2 / bheight>>2`,
while the P3-1 fixture (`main_p3rd.c:388-389,471-472,624-625` at `964107d`)
and `rd_cost.cpp:188-189` use `>>3`; `n8_w/n8_h` only drive `set_txfm_ctxs`
AFTER the tx-size bits are computed, so TX costs are identical, and only the
TX_MODE_SELECT write-back fills 4 of 8 entries; `full_tx` rows set `bsize>>3`
(`main_p3rd.c:2766-2769`) to stay P3-1 consistent (rows 4,5 are the only
SELECT rows). Note: the commit message and design note cite
`main_p3rd.c:381-382,464-465,617-618`, which are the `5d2778d` line numbers
before the P3-6 header comment grew. Fix forward at the P3-10 re-baseline
(>>2 + re-baseline `fc_txsz`/`fc_txsz_wrap`/`full_tx` rows 4,5); (6) no
driver switch-over (P3-10): drivers leave `txsEnabled` 0; the 21 artifacts
unchanged.

P3-5 correction paragraph (applied in `27fa48a`, no oracle row bytes changed):
the design doc (+126/-8) and `main_p3rd.c` comments were corrected; the
README/provenance P3-5 descriptions already matched the committed rows:
`full_md` case 0 winner at idx1 is NEWMV (mode 16, cost 3000) over idx0
NEARMV (mode 14, cost 5000); case 7 measures `skip` 1, `skip_mode` 0,
`block_has_coeff` 0, bf 0/0/0 (non-intrabc INTRA clears `skip_mode_allowed`;
the `skip_mode` 1 + bf-clear arm is INTER case 10); "18 full_md cases" -> 19;
`kComponent*` already at `src/l16_rdo/full_loop.h:85-90` since `ea1300b`;
generator growth recorded: P3-4 +1,688/+90,223 B, P3-5 +282/+14,321 B,
P3-6 +1,044/+57,967 B.

P3-7a (`964107d`, code at `964107d`, 2026-12-18 00:04 -0500) replaced the
P3-1 uniform-row placeholders with the reference default `tx_size_cdf` /
`txfm_partition_cdf` (mechanical extract, l7 `InterFc` + l6 bridge).
Non-test src: 78 added / 22 deleted lines (net +56): `inter_symbols.h` +16,
`inter_symbols.cpp` +15, two new `.inc` 7 each, `inter_rate_bridge.cpp`
+19/-12, `.h` +14/-10; `src/l6_pipeline/CMakeLists.txt` +2/-1; tests
+178/-8 (`tests/test_p3_7_tx_cdfs.cpp` new 166, `test_p3_1_full_cost.cpp`
+8/-6, `test_p3_2b_txb.cpp` +4/-2); tools +95 (`extract_tx_cdfs.ps1`) + 18
(`tx_cdfs_ref.inc`); `main_p3rd.c` +66; `expected_p3rd.txt` +4; design doc
+78; 15 files, +519/-31 total.

Extraction: new `tools/extract_tx_cdfs.ps1` (95 lines / 4,608 B) copies
`default_txfm_partition_cdf` (`cabac_context_model.c:587-592`, 21 rows) and
`default_tx_size_cdf` (`:666-671`, 4x3 rows) verbatim (no hand-transcribed
values), validates AOM_CDF-only row lines + ASCII + LF, and writes
`src/l7_entropy/txfm_partition_cdfs_default.inc` (7 lines / 606 B),
`src/l7_entropy/tx_size_cdfs_default.inc` (7 lines / 520 B) and the oracle's
independent copy `tools/golden_gen/tx_cdfs_ref.inc` (18 lines / 1,285 B).
l7: `InterFc` gains `txfm_partition_cdf[21][CDF_SIZE(2)]` and
`tx_size_cdf[4][3][CDF_SIZE(3)]` (`inter_symbols.h:287-288`), sized by
`entropy::kMaxTxCats = 4`, `kTxSizeContexts = 3`, `kMaxTxDepth = 2`,
`kTxFmPartitionContexts = 21` (`:249-252`; k-named because
`l16_rdo/rate_est.h` defines the reference names as macros and the bridge TU
includes both headers); `inter_symbols.cpp` adds the default arrays
(`:117-122`) and the two `initDefaultInterFrameContext` memcpys (`:166-170`;
reference `COPY_CDF(txfm_partition_cdf, ...)` / `COPY_CDF(tx_size_cdf, ...)`
at `cabac_context_model.c:750,786`).

Bridge: `inter_rate_bridge.cpp:123-124` replaces the P3-1 uniform loops with
`copyFamily(syn->tx_size_cdf, ifc->tx_size_cdf)` /
`copyFamily(syn->txfm_partition_cdf, ifc->txfm_partition_cdf)`; two
`static_assert`s (`:26-32`) pin the l7/l16 byte-layout equality;
`initFrameRateTables` (`src/l16_rdo/md_inject.cpp:1795`, called at
`inter_rate_bridge.cpp:158`) derives the real `txSizeFacBits` /
`txfmPartitionFacBits` through `svt_aom_get_syntax_rate_from_cdf`
(`md_rate_estimation.c:228-236`); the header scope comment (`:19-31`) names
the remaining uniform families (y_mode / cfl_* / restore / intrabc).

Oracle: `golden_p3rd` Section 14 = 4 `tx_cdf` rows (`tx_cdf <case> <tableId>
<count> <hash>`): row 0 = `0 0 21 3052252290203792866` (reference
`default_txfm_partition_cdf` bytes); row 1 = `1 1 12 3039682267266677382`
(reference `default_tx_size_cdf` bytes); row 2 = `2 2 36 2332715083853330627`
(derived `tx_size_fac_bits[4][3][3]`; cat 0 depth 2 = 0 because its rows are
AOM_CDF2 two-symbol rows); row 3 = `3 3 42 2336482101281119171` (derived
`txfm_partition_fac_bits[21][2]`); hash = FNV-1a 64 over little-endian bytes
masked to 62 bits (`tx_cdf_fnv1a64` in both `main_p3rd.c` and the replay).
`expected_p3rd.txt` 408 -> 412 rows / 44,492 -> 44,628 B, first 44,492 bytes
byte-identical, sha256 `2B97AB04...3F53ECB`.

RED -> GREEN. Replay test `tests/test_p3_7_tx_cdfs.cpp` (166 lines, 2 cases):
first complete run 2 cases / 0 passed / 2 failed, 28 assertions / 15 passed /
13 failed - the `InterFc` hash + readable pins read garbage because the
restored l7/bridge objects kept pre-split mtimes and MSBuild skipped
rebuilding them against the new `InterFc` layout (fixed by touching +
rebuild); the bridge case then crashed with `SIGSEGV - Stack overflow`
(`InterRateTables` on the stack; now heap-allocated). GREEN: P3-7 2/2 / 114;
l6 P3* 25/25 / 4,305; l7 103/103 / 97,676; l16 370/370 / 7,076,640; ctest
20/20 @ 376.93 s; 6/6 mutations killed (`-tc=*P3-7*`, 2 cases / 114
assertions; table below). Guards: GATE 920,805 B / 442 lines, `expected_rdo`
665,380 B / 6,586 lines, `expected_p2search` 60,034 B / 665 rows, 21 `.obu` +
10 raws unchanged. Named deviations: P3-7b (config/stats) not started;
families outside the l7 split stay uniform rows in the bridge (y_mode /
cfl_* / restore / intrabc); oracle + l7 tables are separate committed copies
from the same script; no driver switch-over (P3-10) - the bridge derives
real rates but the forced-decision drivers consume none; 21 artifacts
unchanged.

P3-7b (`fae3c5d`, code at `fae3c5d`, 2026-12-18 00:45:59 -0500) added the OQ
default mode-decision-config composition and the coeff-level derivations it
consumes. 12 files, +3,887/-9. `src/l16_rdo/mode_config.{h,cpp}` (pre-existing
EMC2 translation unit: 8,768 LF / 343,686 B + 2,290 LF / 101,420 B at
`dbc34b2`; 9,368 LF / 367,110 B + 2,448 LF / 108,639 B at `7fc81f1`) gains
`MdCfgPcs` (42 reference inputs), `MdCfgOut` (61 outputs),
`deriveMdCfgDefault`, `deriveIntraCoeffLevel` and `deriveInterCoeffLevel`
(+600 / +158 added src lines; at `7fc81f1` the new functions are at
`src/l16_rdo/mode_config.cpp:8800` `deriveIntraCoeffLevel`, `:8817`
`deriveInterCoeffLevel`, `:8834` `deriveMdCfgDefault`; carriers and
declarations at `src/l16_rdo/mode_config.h:2334` `struct MdCfgPcs`, `:2382`
`struct MdCfgOut`, `:2437` `deriveMdCfgDefault`, `:2442` / `:2444` the
coeff-level declarations). `deriveMdCfgDefault` reproduces
`svt_aom_sig_deriv_mode_decision_config_default` (`enc_mode_config.c:8981-9557`)
over the P3-10-used field set and reuses the landed EMC helpers
(`getFilterIntraLevelDefault`, `getIntraModeLevelsDefault`,
`getInterCompoundLevel`, `getChromaLevelDefault`, `getInterIntraLevel`,
`getObmcLevel`, `getNicLevelDefault`, `getDisallow4x4Default`,
`getBypassEncdecDefault`, `getNsqGeomLevelDefault`, `getNsqSearchLevelDefault`,
`getUpdateCdfLevelDefault`, `setCdfCtrls`, `mfmvCtrls`, `setPicPd0LvlDefault`,
`getDlfLevelDefault`, `setDlfCtrls`); `deriveIntraCoeffLevel` /
`deriveInterCoeffLevel` port `derive_intra_coeff_level` /
`derive_inter_coeff_level` (`md_config_process.c:623-683`).

Extraction/Oracle: `extract_p3rd.ps1` adds `enc_mode_config.c` and
`md_config_process.c` to the file table (`:50-51` at `7fc81f1`) and 22
`Emit-Block` bodies (`:329-350`): the level getters, `mfmv_controls`,
`set_cdf_controls`, `rtime_alloc_ec_ctx_array`, `set_pic_pd0_lvl_default`, the
DLF trio, `svt_aom_sig_deriv_mode_decision_config_default`,
`derive_intra_coeff_level`, `derive_inter_coeff_level`. The generated
`svt_p3rd_gen.c` grows 399,046 -> 453,993 B (LF 6,752 -> 8,080; non-blank
6,260 -> 7,497; the commit message's "7,497 lines" is the non-blank count);
`p3rd_shims.h` 1,048 -> 1,262 lines / 50,250 -> 59,411 B (+214: config
enums/constants, +42 pcs/ppcs/scs/frm_hdr fields, `DlfCtrls`, `CdfControls`,
`EbReferenceObject`/`EbObjectWrapper`, `EB_MALLOC_ARRAY`); `main_p3rd.c`
2,974 -> 3,830 lines / 147,368 -> 174,496 B (+856). `golden_p3rd` Section 15
= 154 rows appended: `mode_cfg` 118 (lines 413-530; 105 tokens = tag + case +
42 inputs + 61 outputs) and `coeff_lvl` 36 (lines 531-566; 9 tokens = tag +
case, isIntra, normMeDist, picAvgVariance, qp, inputResolution, coeffLvl,
want). `expected_p3rd.txt` 412 -> 566 rows / 44,628 -> 72,782 B, first 44,628
bytes byte-identical, sha256 `992BEB09...4882223`. Section 15 banner
`main_p3rd.c:2984`, `emit_mode_cfg` `:3300`, `emit_coeff_lvl` `:3798`, calls
`:4252-4253`; `mcBase` `:3081`, `mc_emit` `:3128` (anchors at `7fc81f1`).

RED -> GREEN. Replay test `src/l16_rdo/tests/test_p3_7b_mode_cfg.cpp` (425
lines / 19,526 B at `7fc81f1`; 4 cases / 7,656 assertions) was written against
the new API; compiling it with `mode_config.{h,cpp}` at the pre-slice tree
fails C2039 `'deriveIntraCoeffLevel': is not a member of
'l16_rdo::mode_config'`, C2039 `'MdCfgPcs'`, C3861 `'deriveInterCoeffLevel'`,
C2737 `'got': const object must be initialized`, `LNK2019` unresolved
`deriveMdCfgDefault` / `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` +
`LNK1120: 3 unresolved externals`. First complete build with the port failed
only the 4 hand-written readable-pin assertions (coeff_lvl row arity and
three guesses about the M3 cdf / M9 dlf rows); 118 x 61 mode_cfg and 36
coeff_lvl rows replayed green. GREEN: P3-7b 4/4 / 7,656; l16 374/374 /
7,084,298; l6 411/411 / 559,337 (P3-2b filter 6/6 / 882); ctest 20/20 @
375.93 s; 16/16 mutations killed (`-tc=*P3-7b*`; table below). Guards: GATE
920,805 B / 442 lines, `expected_rdo` 665,380 B / 6,586 lines,
`expected_p2search` 60,034 B / 665 rows diff 0; 21 `.obu` + 10 raws
byte-identical. Named deviations: the stats half (`svt_aom_update_stats` /
`svt_aom_update_part_stats`) is NOT landed (now P3-7c); rtc / allintra
dispatchers not ported (P4); `scs->input_resolution` and
`ppcs->input_resolution` are separate carrier inputs and the fixture sets
both from one column; `hbd_md` is the pinned 0 fold in the lpd1 gate (P4-10).

P3-8a (`7fc81f1`, code at `7fc81f1`, 2026-12-18 01:28:14 -0500) added the CFL
kernels + cost/alpha. Scope finding: in `full_loop_core` the CFL arm is gated
by `!is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled &&
max(bh,bw) <= 32` (`product_coding_loop.c:6880-6896`); every P3-10 inter-grid
candidate is an inter mode (or inter-intra), so CFL is NOT on the P3-10 64x64
inter-grid critical path; it becomes reachable at intra-MDS3 (P4 keyframe
path) or if the candidate set admits intra candidates. Driver wiring
(`cfl_prediction` / `check_best_indepedant_cfl`) is P3-8b. 15 files,
+2,427/-19. New `src/l6_pipeline/md_cfl.{h,cpp}` (75 lines / 3,901 B + 310
lines / 15,780 B; +385 added src lines, 347 non-blank added) + `md_core.h`
+10: `MdCand` `cfl_alpha_idx` / `cfl_alpha_signs` (`md_core.h:163-164`) and
`FlCtx` `predBufQ3` / `scratchPrediction` / `cflItrTh` /
`allowScreenContentTools` / `allowIntrabcFrame` (`:334-338`) at `7fc81f1`.
Ported functions (anchors at `7fc81f1`): `cflIdxToAlpha`
(`src/l6_pipeline/md_cfl.cpp:52`; `intra_prediction.h:134-142`),
`cflPredictLbd` (`:64`; `cfl_c.c:26-41` over `get_scaled_luma_q0` `:16-20` +
`clip_pixel_highbd`), `cflLumaSubsampling420Lbd` (`:79`;
`intra_prediction.c:421-443`), `subtractAverage` (`:91`; `:451-477`),
`computeCflAcComponents` (`:110`; `product_coding_loop.c:3633-3676`; luma
recon via the landed `av1PerformInverseTransformReconLuma`), `av1CostCalcCfl`
(`:136`; `:3327-3488`; CB/CR arms through the landed `svtAomFullLoopUv`) and
`mdCflRdPickAlpha` (`:203`; `:3500-3631`). `svt_aom_get_intra_uv_fast_rate`
(`rd_cost.c:476-530`) was already ported as `l16_rdo::getIntraUvFastRate`
(`src/l16_rdo/rate_est.cpp:1819`); the `cfl_uvrate` rows replay against that
landed function (no new code).

Extraction/Oracle: `extract_p3rd.ps1` adds `cfl_c.c`, `intra_prediction.c`,
`intra_prediction.h` to the file table (`:52-54` at `7fc81f1`) and 16
`Emit-Block` bodies (`:362-377`); `svt_p3rd_gen.c` 453,993 -> 480,948 B (LF
8,080 -> 8,606; non-blank 7,497 -> 7,977); `p3rd_shims.h` 1,262 -> 1,352
lines / 59,411 -> 64,076 B (+96/-6: CFL constants/enums, rtcd shims + hbd
stubs, `INTRA_INVALID`, `g_uv2y`/`get_uv_mode`/`is_chroma_reference`/
`av1_is_directional_mode`/`cfl_idx_to_alpha`/`clip_pixel_highbd`/
`svt_aom_allow_palette`/`svt_aom_allow_intrabc`, the
`MdRateEstimationContext` CFL/uv fac families,
`FrameHeader.allow_screen_content_tools`, `Ppcs.slice_type`, `MdCtx`
`pred_buf_q3` / `scratch_prediction_ptr`); `main_p3rd.c` 3,830 -> 4,262 lines
/ 174,496 -> 194,117 B (+432). `golden_p3rd` Section 16 = 455 rows appended
to `expected_p3rd.txt` (566 -> 1,021 rows / 72,782 -> 91,495 B, first 72,782
bytes byte-identical, sha256 `4656DB8B...282449C9`): `cfl_alpha` 256 (lines
567-822), `cfl_predict` 126 (823-948), `cfl_ac` 7 (949-955), `cfl_ac_comp` 7
(956-962), `cfl_cost` 33 (963-995), `cfl_pick` 6 (996-1001), `cfl_uvrate` 20
(1002-1021). Section 16 comment `main_p3rd.c:3018-3061`, `emit_cfl_alpha`
`:3899`, `emit_cfl_predict` `:3915`, `emit_cfl_ac` `:3952`,
`emit_cfl_ac_comp` `:4022`, `fl_cfl_cost_setup` `:4059`, `emit_cfl_cost`
`:4085`, `emit_cfl_pick` `:4125`, `emit_cfl_uvrate` `:4157`, calls
`:4254-4260`; `fill_cfl_rate_families` `:270` (called `:308` and `:4062`)
(anchors at `7fc81f1`).

RED -> GREEN. The new replay references `md_cfl.h` and the `md_cfl` symbols;
with `md_cfl.cpp` absent the pipeline build fails `error C1083: Cannot open
source file: ...\md_cfl.cpp`; with `md_cfl.h` absent, `md_cfl.cpp(2,10):
error C1083: Cannot open include file: 'md_cfl.h': No such file or
directory`. First complete build: cfl_alpha / cfl_predict / cfl_ac /
cfl_uvrate green; the first cfl_ac_comp run exposed an oracle fixture bug
(`emit_cfl_ac_comp` read `fl.geom` before `fl_prep_luma_tx` rebuilt it, so
case 4 - the first 64x64 row - hashed case 3's 32x32 UV dims: got CflTemp
hash -2103029996871094193 vs expected 4600079969360507637, q3 hash
-5417558148756555035 vs 4895362276147709641; moving the bw/bh/cw/ch reads
after the fixture setup fixed the oracle). cfl_cost / cfl_pick then exposed a
port defect: the CB/Cr distortion zero loops used `c < 3` on `[2][2]` arrays
(stack-cookie fail-fast 0xC0000409 at `av1CostCalcCfl` return; fixed to
`c < 2` at `src/l6_pipeline/md_cfl.cpp:155` / `:180`). All 8 cases green
after those two fixes. GREEN: P3-8 8/8 / 1,982; l6 419/419 / 561,326; l16
374/374 / 7,084,312; l6 P3-2b filter 6/6 / 889; ctest 20/20 @ 375.71 s;
16/16 mutations killed (table below); GATE 920,805 B / 442 lines,
`expected_rdo` 665,380 B / 6,586 lines, `expected_p2search` 60,034 B / 665
rows diff 0; expected_p3rd 72,782-byte prefix byte-identical; 21 `.obu` + 10
raws unchanged. Named fixture deviations: (1) the four CFL/uv rate families
are deterministic fixture fillers (`fill_cfl_rate_families`: `1000 + im*17 +
uv*5` (+113 allowed), `500 + js*31 + pl*23 + k*7`, `300 + d*11 + a*13`,
`700 + y*29 + u*17`), not default-CDF-derived (the real tables are the l16
bridge's, P3-7a); `g_flMe` otherwise carries Section 13's q100 defaults +
`tx_size`/`txfm_partition` overrides; (2) `cfl_uvrate` palette modelling maps
`palette_info != NULL && palette_size > 0` onto
`IntraFastCandidate.paletteSize[0/1]` (-1 = no palette_info); (3) hbd twins
gate off (`SVT_EFFECTIVE_HBD_MD == 0`; fail-closed stubs); (4) `cfl_prediction`
/ `check_best_indepedant_cfl` remain gated; `search_best_independent_uv_mode`
not started. Intrinsic test-fixture fix in the same commit:
`src/l6_pipeline/tests/test_coding_loop_driver.cpp`'s `encodeB` convert-recon
sub-block sized `recon16` at 8,192 B and `recon8` at 4,096 B while writing
4:2:0 u/v planes at byte offsets 8,192/12,288 and 4,096/5,120 - a heap OOB
read/write producing the flaky SIGSEGV in "l6 cl encodeB: the intra/inter
dispatch, the palette scaling and the convert gate" (~1/6 runs; the same
34-cases/1,506-assertions failure was seen at P3-7b HEAD before any P3-8
edit). Fixed at `:2395-2398` / `:2409` (at `7fc81f1`): `recon16` 12,288 B
  (y 8,192 + u 2,048 + v 2,048), `recon8` 6,144 B (y 4,096 + u 1,024 +
  v 1,024), `recon16_v` offset 8,192 + 2,048 = 10,240; assertions unchanged;
  25/25 stress runs of `l6 cl encodeB*` pass.

P3-9a (`66765be`, code at `66765be`, 2026-12-18 02:01:13 -0500) landed the
partition-search foundations and their oracle. New
`src/l6_pipeline/md_partition.{h,cpp}` (149 lines / 7,047 B + 204 lines /
9,930 B; +353 added non-test src lines, 307 non-blank = 134 + 173) +
`src/l6_pipeline/tests/test_p3_9_partition.cpp` (405 lines / 18,613 B; 388
non-blank; 4 cases / 958 assertions); 14 files, +2,238/-10. No `md_core`
change; no driver switch-over (P3-10); 21 `.obu` + 10 raws unchanged.
Ported functions (anchors at `66765be`):
- `pipeline::mdp::updatePartNeighs` (`src/l6_pipeline/md_partition.cpp:40`;
  `product_coding_loop.c:10638-10650`): the ctx `leaf_partition_na` left/top
  byte at the square block origin (`blk_org_x/y = mi_col/mi_row << 2` via the
  landed `cl::naLeftPtrPu` / `cl::naTopPtrPu` = `neighbor_arrays.h:194-200`,
  4-px PU granularity); `INVALID_NEIGHBOR_DATA` (`0xFF`,
  `md_partition.h:24`) -> 0.
- `pipeline::mdp::testDepth` (`md_partition.cpp:56`;
  `product_coding_loop.c:10788-10933`): the shape-set loop over `PartScan`
  (`MdScan`: tot_shapes/shapes[PART_S]/mds_idx/bsize/is_child/split_flag),
  the shape validity/boundary gates and the `shape_block_cnt` decrement
  (H4/V4 `mi_row|mi_col + 3*quarter_step >= mi_rows|mi_cols`),
  `nsBlkOffsetMd`/`nsBlkOffset128Md` block indexing, `partitionRateCost` per
  shape, `partitionMiOffset` per-nsi origin, `rdCost(full_lambda, part_rate,
  0)` + the per-block cost sum, the parent-rdc early exit (`part_cost >=
  rdc`, `tested_blk` set before the break), the mid-shape break, the
  strict-< `valid_part` update, the `copy_neigh_arrays` flag (`tot_shapes > 2
  || split_flag || (tot_shapes > 1 && shapes[0] != PART_N)`), the save (MD ->
  NSQ, `kMdNeighborArrayIndex -> kNsqNeighborArrayIndex`) and restore (NSQ ->
  MD) copies through `copied_neigh_arrays`, `updateAllNeighbourArrays` on
  `nsi + 1 < shape_block_cnt`, the `params_status == 1` reset arm select
  (`allintra ? 1 : rtc ? 2 : 0`), the 8-bit vs 10-bit-at-MDS3 lambda fold
  (`encoder_bit_depth > 8 && bypass_encdec && pd_pass == 1 && do_md_recon`;
  `SVT_EFFECTIVE_HBD_MD` is the pinned 0 fold), the `slice_type != I_SLICE`
  faster-settings gate (`kSliceISlice = 1`, reference ordinal B 0 / I 1), and
  the `redundant_blk` / `updateRedundant` encode gate.
- Carriers (`md_partition.h`): `PartGeom` `:35`, `PartBlk` `:44`, `PartTree`
  `:52`, `PartScan` `:66`, `PartCallbacks` `:78`, `PartCtx` `:108`. Walls
  travel on `PartCallbacks` (P3-4 `fullLoopFn` pattern): `resetParams` `:81`,
  `initBlock` `:85` (`init_block_data`'s partition-observable subset:
  blk_org_x/y, shape, blk_ptr->mds_idx), `skipProcessingNsq` `:88`,
  `fasterMdSettingsNsq` `:91`, `updateRedundant` `:94`, `encodeBlock` `:97`
  (`md_encode_block`), `updateAllNeighbourArrays` `:100`,
  `copyNeighbourArrays` `:103`.

Extraction/Oracle: `extract_p3rd.ps1` +22 lines (384 -> 406; `Emit-Block`
calls 196 -> 208, `Emit-Lines-To` 4 unchanged; P3-9a comment `:378-387`, the
12 verbatim bodies `:388-399` at `66765be`: `common_utils.c`
`svt_aom_subsize_lookup`, `num_ns_per_shape`, `ns_blk_offset_md`,
`ns_blk_offset_128_md`, `from_shape_to_part`; `common_utils.h`
`get_sqr_bsize_idx`, `get_partition_subsize`, `partition_mi_offset`;
`rd_cost.c` `svt_aom_partition_rate_cost`; `full_loop.c`
`svt_aom_do_md_recon`; `product_coding_loop.c` `update_part_neighs`,
`test_depth`); `svt_p3rd_gen.c` 480,948 -> 499,790 B (LF 8,606 -> 9,003;
non-blank 7,977 -> 8,334; +397 lines); `p3rd_shims.h` 1,352 -> 1,527 lines /
64,076 -> 72,809 B (+176/-1: PC_TREE/MdScan/`PartitionContextType`, the four
neighbour-derived partition rate families in the rate-table shim,
ModeDecisionContext/BlkStruct/ppcs/scs/ctx fields, `SVT_ALLINTRA`/
`SVT_RTC_TUNE`, the record-only wall shims + fixture hooks); `main_p3rd.c`
4,262 -> 4,838 lines / 194,117 -> 220,402 B (+576: rate families
`:300-308`, `PartDepthCase` `:4505`, fixture state `:4291`, hooks
`p3rd_part_reset_params` `:4315` / `p3rd_part_init_block` `:4320` /
`p3rd_part_skip_nsq` `:4325` / `p3rd_part_faster_nsq` `:4330` /
`p3rd_part_update_redundant` `:4334` / `p3rd_part_encode_block` `:4339` /
`p3rd_part_update_neigh` `:4353` / `p3rd_part_copy_neigh` `:4357`,
`emit_part_ctx` `:4363`, `emit_part_rate` `:4404`, `emit_part_depth` `:4521`,
calls `:4834-4836`; Section 17 comment `:4239-4280`, whose banner at `:4255`
says "part_depth x20" while 34 rows are emitted). `golden_p3rd` Section 17 =
91 rows appended to `expected_p3rd.txt` (1,021 -> 1,112 rows / 91,495 ->
100,566 B, first 91,495 bytes byte-identical, sha256
`001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A`):
`part_ctx` 10 (1022-1031), `part_rate` 47 (1032-1078), `part_depth` 34
(1079-1112); row table below.

RED -> GREEN. `test_p3_9_partition.cpp` (4 cases / 958 assertions) was added
to `av1_l6_pipeline_tests` before `md_partition.cpp`; the build failed at
link:
`test_p3_9_partition.obj : error LNK2019: unresolved external symbol "void
__cdecl pipeline::mdp::updatePartNeighs(...)" referenced in function
DOCTEST_ANON_FUNC_2`, `... unresolved external symbol "bool __cdecl
pipeline::mdp::testDepth(...)" referenced in function DOCTEST_ANON_FUNC_12`,
`av1_l6_pipeline_tests.exe : fatal error LNK1120: 2 unresolved externals`.
First complete build: part_ctx, part_depth and the discriminators passed; two
hand-written part_rate pins in the test were wrong (the 128x128 vert_alike
table used for a 64x64 bottom row, and ctx 12 instead of 15 for the 64x64
in-bounds row; measured 746 = 300 + 15*29 + 11 and 665 = 200 + 15*31); pins
corrected, 4/4 green. GREEN: P3-9a 4/4 / 958; l6 423/423 / 562,290 (was
419/419 / 561,326; +4 cases / 958 + 6 row-count assertions in l6); l16 P3
filter 11/11 / 16,032 (P3-1 7/7 + P3-7b 4/4; full l16 count not reported in
the commit message); full ctest 20/20 @ 375.19 s (l6 pipeline 70.31 s,
l16_rdo 1.10 s). 26/26 mutations killed (table below); GATE 920,805 B / 442
lines, `expected_rdo` 665,380 B / 6,586 lines, `expected_p2search` 60,034 B
/ 665 rows diff 0; 21 `.obu` + 10 raws unchanged. Named fixture deviations:
(1) partition rate tables and child costs are deterministic fixtures, not
default-CDF-derived (real default-CDF-derived partition rate family pinned
by the l16 `rate_est` tests + P3-7a and wired by P3-10); (2) the NSQ skip
family, `update_redundant`, the neighbour-array updates and the sig_deriv
config trio are record-only callbacks in Section 17 (skip family pinned by
the A4D S2 tests, config by P3-7b; real wiring is P3-9b); (3) the 64-entry
`blk_geom_mds` table is folded to the row's one `BlockGeom` and
`init_block_data` is stubbed to its partition-observable subset
(blk_org_x/y, shape, blk_ptr->mds_idx); (4) `svt_aom_do_md_recon` is extracted
verbatim and re-derived in replay through the landed `l16_rdo::doMdRecon`;
`hbd_md` is the pinned 0 `SVT_EFFECTIVE_HBD_MD` fold (P4-10); (5)
`PartCtx::slice_type` uses the reference SliceType ordinal (B 0 / I 1); (6)
8x8 boundary rows are not exercised (the reference asserts `bsize !=
BLOCK_8X8` in the two boundary arms); (7) tie semantics: flipping only the
early-exit `>=` -> `>` or only the update `<` -> `<=` survives because the
other branch keeps the parent on equality; the tie is pinned jointly and
the combined flip (M15) is killed by row 30. P3-9b (test_split_partition /
pick_partition / from_part_to_shape / md_update_all_neighbour_arrays_multiple
/ real NSQ-neighbour callbacks) is not started; state + plan in the design
doc (`docs/p3_full_rd_design_2026-12-17.md:1452-1474` at `66765be`); P3-10
stays the next switch-over slice and is not started (design `:1475`).

P3-10 (`8a5fcc3`, code at `8a5fcc3`, 2026-12-18 03:14:41 -0500) is the full-RD
inter switch-over + the n8 `>> 2` fix + the deliberate re-baseline: the first
P3 slice to change a committed artifact. 25 files, +1,516/-110 (numstat).
`src/l6_pipeline/inter_decision.{h,cpp}` (+746/-10 `.cpp`, 3,453 lines /
155,391 B; +52/-7 `.h`, 386 lines / 18,930 B): `runStage0` (`:2508`) keeps
the P2 MDS0 fast pass and then runs the real full-RD chain over the same
candidate buffers. `configureFullRd` (`:2091`) composes the P3-7b ENC_MR base
inter cell: TXS on with `TX_MODE_SELECT` and `setTxShortcutCtrls(0)` (txsLevel
2), `setSpatialSseFullLoopLevel(1)` (SSSE_MDS1), `setRateEstCtrls(1)`,
`av1LambdaAssignMd` (`:2170`) with the P2-10c bit-depth convention (rtc 0,
stats 0, tl 2, hier 3, `lambda_weight` from the cell; ENC_MR gives 0 -> full
lambda 33,847 at q100). `buildFullRdQuant` (`:1994`) builds the q100 8-bit
`dc/ac_quant_qtx` rows from `l15_rc` + invert; `bindRealFullLoopLeaves`
(`:2269`) binds the real l3/l16 leaves; `resetTxfmContext` (`:2066`, 0xFF
invalid fill) + `updateTxfmContextLeaf` (`:2082`) run per leaf.
`runFullRdStages` (`:2413`) runs `mdStage1` per class (`:2462`) -> `mdStage2`
(`:2470`) -> `mdStage3` (`:2475`) -> `productFullModeDecision` (`:2494`),
with `pd_pass` 0 for the multi-ref compound cells and 1 otherwise. TXT stays
off (`mds_do_txt = 0`, `txtEnabled = 0`), the update-stats flags stay at
their P3 folds (`updateSkipCtxDcSignCtx = 0`, `blkSkipDecision = 1`),
lossless stays false. `buildTxOrg()` is called on first use in
`runFullRdStages` (`:2421`): the reference calls `svt_aom_build_tx_org` once
at init and the l19 artifact drivers never run the l6 test-harness init, so
depth-1/2 TXS origins and TX_64X64 origins collapsed to (0,0).
`InterDecisionInput` gains `srcU/srcStrideU/srcV/srcStrideV`
(`inter_decision.h:64-67`); `InterDecisionCand` gains
`fullCost/fullDist/totalRate` (`:160-162`); `InterDecisionTrace` gains
`fullRdValid` (`:201`), `txDepth` (`:202`), `totalRate` (`:203`), `fullDist`
(`:204`), `skip` (`:205`), `blockHasCoeff` (`:206`), `cntNzCoeff` (`:207`),
`txTypeY/txTypeUv` (`:208-209`), `eobY/U/V` (`:210-212`), `quantDcY/U/V`
(`:213-215`) and `reconHashY/U/V` (`:216-218`). `buildTrace` (`:2707`)
overlays the full-RD winner/cost (`:2742-2747`); `fillClBlk` (`:2789`)
overlays the full-RD `tx_depth/skip/skip_mode/uv_mode/tx types/eob/
quant_dc/block_has_coeff/cnt_nz/y/u/v_has_coeff`, `inter_mode_ctx` and
`drl_ctx` (`:2843-2849`); `runInterDecisionTrace` (`:2964`) and
`runInterGridTrace` (`:3171`) stay fast-only, and `chooseBestInterCandidate`
(`:2951`) still serves them and the fast trace.
`inter_rate_bridge.cpp` (+19/-1) fills the real default coefficient token
CDFs from l7 `EcFrameContext` (`eobFlagCdf16..1024`, `txbSkipCdf`,
`coeffBaseEobCdf`, `coeffBaseCdf`, `eobExtraCdf`, `dcSignCdf`, `coeffBrCdf`
at `:153-165`) and sets `in.estimateCoefficients = true` (`:175`).
`rd_cost.cpp` (+6/-2) fixes the P3-1 n8 defect at `:192-193` (`>> 2` MI
units; the section 17 banner comment at `main_p3rd.c:4262` now reads
`part_depth x34`, and four `main_p3rd.c` fixture sites were moved from
`>> 3` to `>> 2`: `:423-424`, `:506-507`, `:659-660`, `:2817-2818`).
`forced_inter_driver.cpp` (+49/-8) adds `srcU/srcV` at all ten
`InterDecisionInput` sites and updates the F2 aim table (`:1289-1313`:
TL 3 / TR 1 / BL 1 / BR 1, BL/BR NEWMV `(16,-28)` drl 0/1).
`main_rdo.c` (+63/-6) re-pins the `dtrace8` leaf-3 fixture (`:2789-2801`)
and adds Section 19 `emit_p3_10_dtrace9` (`:3351-3398`, call `:3429`).
Tests: new `src/l6_pipeline/tests/p3_10_dtrace9.h` (197 lines / 184
non-blank / 11,503 B) used by the l6 P2-10/11/13/14a/14b/15_ifs/15_ii tests
and the five l19 artifact tests (srcU/srcV + full-cost/chosen updates);
`docs/p3_full_rd_design_2026-12-17.md` +185 (P3-10 execution note).

Re-baseline: `expected_p3rd.txt` 100,566 -> 100,578 B (+12 B), 1,112 rows
unchanged, 21 rows changed (`fc_txsz` 0, 13, 14; `fc_txsz_wrap` 1, 2, 4, 5,
6, 7, 8, 9; `fc_full` 7..13, 20; `full_tx` 4, 5), sha256
`001F1E0D...41B42A` -> `93F41E0E...1530CA8`; every changed token is a
txfm-context output column (row table in "Section 19 and the P3-10
re-baseline" below). `expected_rdo.txt` 665,380 -> 672,981 B (+7,601 B),
6,586 -> 6,615 lines: the first 6,585 rows byte-identical, 1 existing row
changed (`dtrace8` row 3 at line 6,586), 29 `dtrace9` rows appended at
6,587-6,615 (Section 19), sha256 `848C7B3B...941B1F` ->
`53897685...803FDF0F`. The `dtrace8` row-3 move is a consequence of the
full-RD BL winner NEWMV `(16,-28)` feeding BR's AMVP stack: NEARESTMV
becomes TR's chosen NEWMV `(36,-6)` = -393,180, the NEWMV pred becomes
-1,834,992 and drl 1; context echo meSad 146,532 -> 146,314, refMvCount
2 -> 3, weights `{692,688,0,0}` -> `{688,688,4,0}`; fast costs 254,376,308
/ 324,473,532 -> 254,095,732 / 324,089,713; fast argmin 0, full-RD winner 1.
Only F2's decision changed: `structural_inter_search64_interintra.obu`
333 -> 323 B sha256 `18a08d8e...7f520896` -> `5d47245b...f36d013ee`;
`inter_search64_interintra_recon.raw` 12,288 B sha256 `e2daa337...d7dbe2aa`
-> `4b27786b...d50120f3d`; the other 20 artifacts are unchanged. 21/21
decode gates exit 0 content 1:1 under ffmpeg 8.0.1 (re-run live at the
docs pass); F2 libaom-av1 cross-decode 12,288 B decoded, 0 / 12,288
differing (commit-message measured; not re-run at the docs pass).

RED -> GREEN (RED quotes from the commit message; red-tree test line
numbers): `test_forced_inter_driver.cpp:322 CHECK(chosenCost == 88464611)`
got 96060958; `test_p2_12_compound_artifact.cpp:318` 440606 vs 274676,
`:400` 545849 vs 379919; `test_p2_14a_gm_artifact.cpp:180` 399226140 vs
393728703, `:189` 655998313 vs 646405439 / 492854633 vs 480755007 /
353333054 vs 338867989; `test_p2_14b_gm_rot_artifact.cpp:154` 224202690 vs
214715071 / 362496398 vs 329956288 / 234494541 vs 230435776 / 191234175 vs
171608227; `test_p2_13_motion_mode.cpp:337` off BL/BR mode 13 == 16;
`test_p2_15_ii.cpp:239` 254159525 == 254095732, `:308` -262118 == 0; l19 F2
`encodeSearchedInterIiFrame` returned 0 (tuSize 0) after the BL/BR full-RD
move; bring-up trace l6 leaf1 full cost 20,241,195 vs l19 16,076,735 with
identical prediction/residual hashes exposed the missing tx-org init; with
`buildTxOrg()` the l19 F2 leaves match dtrace9 cases 25..28. GREEN: l6
423/423 / 564,447 (was 562,290; +2,157; live re-run at docs pass: 423/423 /
564,447 in 71.1 s); l19 28/28 / 84,029 (+2; live re-run 28/28 / 84,029);
l16 `-tc=*P3-1*` 8/8 / 8,432 (live; P3-1 proper 7/7 / 8,366, P3-7b 4/4 /
7,666, l16 P3 filter 11/11 / 16,032 unchanged); full ctest 20/20 @
376.43 s (commit-message; also 375.70 s pre-cleanup; not re-run at the
docs pass). 7/7 mutations killed (M1..M7 table below; M7 call-removal
survivor recorded). GATE 920,805 B / 442 lines diff 0; `expected_p2search`
60,034 B / 665 rows diff 0; `golden_p3rd` and `golden_rdo` reproduce the
committed files byte-for-byte (all four golden binaries re-run live at the
docs pass). Non-test src added: 854 non-blank lines (numstat +872;
`inter_decision.cpp` 728, `.h` 52, `forced_inter_driver.cpp` 49,
`inter_rate_bridge.cpp` 19, `rd_cost.cpp` 6); tests/header 314 (numstat
+327); generator tools 131 (numstat +132) incl. 51 golden data lines.
P3 cumulative 3,644 + 854 = 4,498; remainder >= 5,121 nb of 9,619.

P3-9b (`016b5d7`, code at `016b5d7`, 2026-12-18 03:59:14 -0500) is the
recursive partition tree + Section 18 `part_tree` oracle: the last P3
slice, closing the P3 partition-search arm. 15 files, +2,497/-36 (numstat);
non-test src +304 non-blank added (12 deleted); tests/CMake +535 non-blank
added; generator tools 1,262 non-blank (extract 17, shims 84, main_p3rd
655, svt_p3rd_gen 506) plus 42 `expected_p3rd` golden data lines; design
doc +212 non-blank / +223 lines. `src/l6_pipeline/md_partition.{h,cpp}`
`.h` 149 -> 207 lines / 7,047 -> 10,657 B, `.cpp` 204 -> 469 lines / 9,930
-> 22,069 B. Ported:
- `pipeline::mdp::testSplitPartition` (`md_partition.cpp:332`;
  `product_coding_loop.c:10699-10786`): out-of-bounds guard
  (`mi_row >= mi_rows || mi_col >= mi_cols`), the `used_10bit_at_mds3`
  lambda fold (`encoder_bit_depth > 8 && bypass_encdec != 0 && pd_pass ==
  1 && do_md_recon != 0`; `full_sb_lambda_md[1]` else `[0]`, with
  `SVT_EFFECTIVE_HBD_MD` pinned false), `partitionRateCost(...,
  PARTITION_SPLIT)` over `left_part_ctx`/`above_part_ctx`, the
  `!use_accurate_part_ctx` `above_split_rate *= 2` bias, `split_cost =
  rdCost(full_lambda, above_split_rate, 0)`, the `kSubPartitionsSplit`
  loop with `mi_step = miSizeWide[bsize] / 2` and `last_quad_valid`, the
  early-exit thresholds (`depth_split_cost_th` at `i == 0`,
  `depth_early_exit_th` at `i > 0`; 0 -> 1000) and `parent_cost_bias`
  comparison (`rdc_rd_cost * th * parent_cost_bias <= split_cost * 1000 *
  1000`; `assert(!pred_depth_only)`), the recursive `pickPartition` call
  (`mds->split[i]`, `pc_tree->split[i]`), `split_cost +=
  pc_tree->split[i]->rdc_rd_cost`, the parent-cost retention
  (`parent_cost_bias * rdc_rd_cost <= split_cost * 1000`), the
  `PARTITION_SPLIT` assignment, `array_update_part = last_quad_valid ?
  pc_tree->split[3] : nullptr`, and the
  `array_update_part->partition != PARTITION_SPLIT` gate before
  `mdUpdateAllNeighbourArraysMultiple`.
- `pipeline::mdp::pickPartition` (`:421`; `product_coding_loop.c
  :10944-10991`): `mi_row`/`mi_col`/`rdc_valid = 0` reset, `updatePartNeighs`
  from `ctx->leaf_partition_na`, `testDepth` when `mds->tot_shapes`, the
  `skip_sub_depth` gate (`enabled && geom.sq_size <= max_size && split_flag
  && tested_blk[PART_N][0] && evalSubDepthSkipCond1`) clearing
  `mds->split_flag`, the `copied_neigh_arrays && mds->split_flag` restore
  copy (`kNsqNeighborArrayIndex -> kMdNeighborArrayIndex`),
  `copied_neigh_arrays = 0`, `testSplitPartition`, the `!valid_part &&
  rdc_valid` multiple update and the `rdc_valid && mds->index < 3` multiple
  update; returns `rdc_valid`.
- `pipeline::mdp::mdUpdateAllNeighbourArraysMultiple` (`:294`;
  `:676-689`): `fromPartToShape`, `numNsPerShape`, the `tested_blk` gate
  and the single-block `PartCallbacks::updateAllNeighbourArrays` wall.
- `pipeline::mdp::getSkipProcessingNsqBlock` (`:315`; `:10279-10295`) and
  `evalSubDepthSkipCond1` (`:325`; `:10297-10325`): bridges from
  `PartCtx`/`PartTree` to the landed `mdc::NsqSkipCtx`/`mdc::NsqTree`/
  `mdc::NsqCtrls`/`mdc::NsqPsqTxsCtrls`/`mdc::SkipSubDepthCtrls` carriers
  (`makeNsqSkipCtx` `:47`, `makeNsqSqBlk` `:65`, `makeNsqTree` `:78`;
  reference `product_coding_loop.c:9632-:10025`, landed `md_core.cpp:124-1254`
  with `getSkipProcessingNsqBlock` `:1754` / `md_core.h:1325` and
  `evalSubDepthSkipCond1` `md_core.cpp:1224`). The four skip arms and
  `eval_sub_depth_skip_cond1` were already ported and pinned by A4D S2;
  P3-9b wires them into the tree.
- Carriers (`md_partition.h` at `016b5d7`): `PartBlk` `:45` gains `mode`
  (`block_mi.mode`), `total_rate`, `full_dist`; `PartTree` `:57` gains
  `split[4]` `:68`, `index` `:69`, `parent` `:70`; `PartScan` `:74` gains
  `split[4]` `:81`, `index` `:82`; `PartCtx` `:120` gains
  `use_accurate_part_ctx` `:136`, `pred_depth_only`, `parent_cost_bias`,
  `depth_split_cost_th`, `depth_early_exit_th`, `leaf_partition_na`,
  `full_lambda_md[2]`, `rec_dist_per_quadrant[4]`, `min_nz_h/v`, `nsq`,
  `nsq_psq_txs`, `skip_sub_depth`. `PartCallbacks::skipProcessingNsq`
  (`:99`) gains `const PartScan* mds`; the P3-9a replay callback signature
  is updated and its Section 17 rows stay byte-identical. `testDepth`
  (`:141`) syncs `ctx->geom` from `pc_tree->bsize` when the node bsize
  differs (`syncGeomForNode` `md_partition.cpp:109`; per-node square
  geometry, pixel `sq_size`), leaving Section 17's single-bsize fixture
  geometry and rows untouched.
- New `src/l6_pipeline/tests/test_p3_9b_partition_tree.cpp` (532 lines /
  25,770 B / 515 non-blank; 2 cases / 2,797 assertions; replay `:300`,
  discriminators `:431`; `CMakeLists.txt` +3/-2 adds the source and the
  test); row-count cases move 32 -> 33 tags and pin `part_tree` 42 in
  `test_p3_1_full_cost.cpp` (+4/-2), `test_p3_7b_mode_cfg.cpp` (+3/-2),
  `test_p3_2b_txb.cpp` (+3/-2) and `test_p3_4_full_loop.cpp` (+4/-1).

Oracle: `extract_p3rd.ps1` +18 lines (406 -> 424 / 32,061 -> 33,589 B;
`Emit-Block` calls 208 -> 217; P3-9b comment `:401-408`, nine bodies
`:409-417`) adds nine verbatim extracts: `common_utils.c` `from_part_to_shape`
(`:282-283`); `product_coding_loop.c` `update_skip_nsq_based_on_split_rate`
(`:9632`), `update_skip_nsq_based_on_sq_recon_dist` (`:9771`),
`update_skip_nsq_shapes` (`:9909`), `update_skip_nsq_based_on_sq_txs`
(`:9988`), `eval_sub_depth_skip_cond1` (`:10297-10325`),
`md_update_all_neighbour_arrays_multiple` (`:676-689`),
`test_split_partition` (`:10699-10786`), `svt_aom_pick_partition`
(`:10944-10991`). `svt_p3rd_gen.c` 499,790 -> 529,490 B (9,003 -> 9,581
LF lines; 8,334 -> 8,840 non-blank; banner `:9004`, nine bodies
`:9005-9580`). `p3rd_shims.h` 72,809 -> 76,929 B (+87/-6; 1,527 -> 1,608
LF lines; 1,460 -> 1,538 non-blank): `CONSERVATIVE_OFFSET_0` /
`AGGRESSIVE_OFFSET_1` `:102-104`, `NsqPsqTxsCtrls` / `NsqSearchCtrls` /
`DepthEarlyExitCtrls` / `SkipSubDepthCtrls` `:1152-1183`, the
`ModeDecisionContext` partition windows `:1197-1206`, extracted
declarations `:1517-1530`, per-node geoms in `get_blk_geom_mds`
`:1532-1541`, the `get_skip_processing_nsq_block` shim (records call tag 3
and runs the four extracted arms) `:1563-1577`, and the `md_encode_block`
`node_mds_idx` argument `:1587-1596`. `main_p3rd.c` 220,856 -> 254,381 B
(+662/-7; 4,845 -> 5,500 lines): Section 18 comment `:4820-4856`,
`PT_NODES`/`PT_STRIDE`/`PT_BLKS` `:4857-4859`, `PartTreeFx` `:4861-4867`,
`PartTreeCase` `:4869-4892`, `pt_defaults` `:4894`, `pt_build` `:4918`,
`pt_emit` `:4994`, `emit_part_tree` `:5177`, cases `:5180-5460`, call
`:5498`; `p3rd_part_node_geom[21]` `:4308`, signed `g_partDepthBias`
`:4300`, and the depth-bias plus deterministic `total_rate`/`full_dist`/
`mode`/`block_has_coeff`/`cnt_nz_coeff` fills in `p3rd_part_encode_block`
`:4348-4368`. `expected_p3rd.txt` 100,578 -> 118,071 B, 1,112 -> 1,154
rows, first 1,112 rows byte-identical (prefix diff 0), sha256
`E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
Section 18 = `part_tree` x42 at lines 1113-1154.

RED: `test_p3_9b_partition_tree.cpp` was added to `av1_l6_pipeline_tests`
before the Section 18 rows existed; the build succeeded and the tests
failed at `test_p3_9b_partition_tree.cpp(303): FATAL ERROR: REQUIRE(
rows.size() == 39 ) is NOT correct! values: REQUIRE( 0 == 39 )` and
`test_p3_9b_partition_tree.cpp(434): FATAL ERROR: REQUIRE( rows.size() ==
39 ) is NOT correct! values: REQUIRE( 0 == 39 )`. The row count was later
extended to 42 (rows 39-41 for the `tested_blk` gate, the out-of-bounds
guard and the neighbour-context wiring); the replay then passed on the
first complete run except two hand-written discriminator pins (row 19
`lower_depth` arm gated on `mds->split_flag`; row 22 H0+H1 both run),
which were corrected. GREEN: P3-9b 2/2 / 2,797; l6 425/425 / 567,246 (was
423/564,447; +2,799); l16 374/374 / 7,084,320 (+2); ctest 20/20 @ 376.53 s
(l6 pipeline 70.86 s, l16_rdo 1.18 s). Live re-runs at this docs pass:
P3-9b 2/2 / 2,797; P3-9a 4/4 / 958; l6 425/425 / 567,246; l16 374/374 /
7,084,320; l16 `-tc=*P3-1*` 8/8 / 8,433 (P3-1 proper 7/7 / 8,367; P3-7b
4/4 / 7,667; l16 P3 filter 11/11 / 16,034); the live runs were on the
`016b5d7` tree before P4-1 `56afbc2` and P4-8 `58afb59` landed mid-pass,
and neither commit touches a P3-9b file. 20/20 mutations killed + 3
equivalent survivors (M6/M7/M8; tables below). Guards: GATE 920,805 B /
442 lines diff 0; `expected_rdo` 672,981 B / 6,615 lines diff 0;
`expected_p2search` 60,034 B / 665 diff 0; `expected_p3rd` 118,071 B /
1,154 diff 0; 21 `.obu` + 10 raws byte-identical; all four golden binaries
re-run live and byte-identical; 21/21 decode gates re-run live, exit 0
content 1:1 under ffmpeg 8.0.1-full_build. Cumulative P3 non-test src
added = 4,498 + 304 = 4,802 non-blank; remainder >= 4,817 nb of 9,619.

Files touched (measured from `git show --stat`): P3-1 16 files (+2,963 /
-40): `tools/golden_gen/{CMakeLists.txt,extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l16_rdo/{CMakeLists.txt,rate_est.h,rate_est.cpp,rd_cost.h,rd_cost.cpp,tests/test_p3_1_full_cost.cpp,tests/test_rate_est.cpp,tests/test_rdo_golden.cpp}`,
`src/l6_pipeline/inter_rate_bridge.cpp`, `docs/p3_full_rd_design_2026-12-17.md`;
P3-2 11 files (+530 / -11): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,rd_dist.h,rd_dist.cpp,tests/test_p3_2_rd_dist.cpp}`,
`src/l16_rdo/tests/test_p3_1_full_cost.cpp`, `docs/p3_full_rd_design_2026-12-17.md`;
P3-2b 15 files (+4,496 / -36): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l16_rdo/{rate_est.h,rate_est.cpp,rd_cost.h,rd_cost.cpp,tests/test_md_inject.cpp,tests/test_p3_1_full_cost.cpp,tests/test_rate_est.cpp}`,
`src/l6_pipeline/{CMakeLists.txt,tests/test_p3_2b_txb.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-3 17 files (+826 / -25):
`tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l16_rdo/{inter_ctx.h,inter_ctx.cpp,rd_cost.h,rd_cost.cpp,tests/test_p3_1_full_cost.cpp}`,
`src/l6_pipeline/{CMakeLists.txt,coding_loop_helpers.h,coding_loop_helpers.cpp,md_core.cpp,tests/test_p3_2b_txb.cpp,tests/test_p3_3_ctxgen.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`; `1caa85a` 1 file (+32 / -0):
`docs/p3_full_rd_design_2026-12-17.md`; P3-4 `2ef76a3` 13 files (+4,800 /
-53): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,md_core.h,md_core.cpp,tests/test_p3_4_full_loop.cpp,tests/test_p3_2b_txb.cpp}`,
`src/l16_rdo/{rd_cost.h,tests/test_p3_1_full_cost.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-5 `5d2778d` 13 files (+1,697 /
-22): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,full_mode_decision.h,full_mode_decision.cpp,md_core.h,tests/test_p3_5_full_md.cpp,tests/test_p3_2b_txb.cpp}`,
`src/l16_rdo/tests/test_p3_1_full_cost.cpp`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-6 `27fa48a` 13 files (+3,260 /
-103): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,md_core.cpp,md_core.h,tests/test_p3_4_full_loop.cpp,tests/test_p3_6_full_tx.cpp,tests/test_p3_2b_txb.cpp}`,
`src/l16_rdo/tests/test_p3_1_full_cost.cpp`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-7a `964107d` 15 files (+519 /
-31): `tools/{extract_tx_cdfs.ps1,golden_gen/tx_cdfs_ref.inc,golden_gen/main_p3rd.c,golden_gen/expected_p3rd.txt}`,
`src/l7_entropy/{inter_symbols.h,inter_symbols.cpp,tx_size_cdfs_default.inc,txfm_partition_cdfs_default.inc}`,
`src/l6_pipeline/{CMakeLists.txt,inter_rate_bridge.cpp,inter_rate_bridge.h,tests/test_p3_7_tx_cdfs.cpp,tests/test_p3_2b_txb.cpp}`,
`src/l16_rdo/tests/test_p3_1_full_cost.cpp`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-7b `fae3c5d` 12 files (+3,887 /
-9): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l16_rdo/{CMakeLists.txt,mode_config.cpp,mode_config.h,tests/test_p3_7b_mode_cfg.cpp,tests/test_p3_1_full_cost.cpp}`,
`src/l6_pipeline/tests/test_p3_2b_txb.cpp`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-8a `7fc81f1` 15 files (+2,427 /
-19): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,md_cfl.cpp,md_cfl.h,md_core.h,tests/test_p3_4_full_loop.cpp,tests/test_coding_loop_driver.cpp,tests/test_p3_2b_txb.cpp}`,
`src/l16_rdo/tests/{test_p3_1_full_cost.cpp,test_p3_7b_mode_cfg.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-9a `66765be` 14 files (+2,238 /
-10): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,md_partition.h,md_partition.cpp,tests/test_p3_9_partition.cpp,tests/test_p3_2b_txb.cpp,tests/test_p3_4_full_loop.cpp}`,
`src/l16_rdo/tests/{test_p3_1_full_cost.cpp,test_p3_7b_mode_cfg.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`; P3-10 `8a5fcc3` 25 files (+1,516 /
-110): `tools/golden_gen/{main_p3rd.c,main_rdo.c,expected_p3rd.txt,expected_rdo.txt}`,
`src/l6_pipeline/{inter_decision.h,inter_decision.cpp,inter_rate_bridge.cpp,tests/p3_10_dtrace9.h,tests/test_p2_10_decision.cpp,tests/test_p2_11_grid_decision.cpp,tests/test_p2_13_motion_mode.cpp,tests/test_p2_14a_gm.cpp,tests/test_p2_14b_gm_rot.cpp,tests/test_p2_15_ifs.cpp,tests/test_p2_15_ii.cpp}`,
`src/l16_rdo/rd_cost.cpp`,
`src/l19_encoder/{forced_inter_driver.cpp,tests/test_forced_inter_driver.cpp,tests/test_p2_12_compound_artifact.cpp,tests/test_p2_14a_gm_artifact.cpp,tests/test_p2_14b_gm_rot_artifact.cpp,tests/test_p2_15b_ii_artifact.cpp}`,
`src/l8_bitstream/tests/goldens/{structural_inter_search64_interintra.obu,inter_search64_interintra_recon.raw}`,
`docs/p3_full_rd_design_2026-12-17.md` (the two golden binaries account for
2 of the 25 files, the design doc for 185 of the 1,516 added lines).
P3-9b `016b5d7` 15 files (+2,497 / -36): `tools/golden_gen/{extract_p3rd.ps1,p3rd_shims.h,svt_p3rd_gen.c,main_p3rd.c,expected_p3rd.txt}`,
`src/l6_pipeline/{CMakeLists.txt,md_partition.h,md_partition.cpp,tests/test_p3_9b_partition_tree.cpp,tests/test_p3_9_partition.cpp,tests/test_p3_2b_txb.cpp,tests/test_p3_4_full_loop.cpp}`,
`src/l16_rdo/tests/{test_p3_1_full_cost.cpp,test_p3_7b_mode_cfg.cpp}`,
`docs/p3_full_rd_design_2026-12-17.md`.
P3-1..P3-6 added no `.inc` extract and no XML/vcxproj edit: the CMakeLists
additions regenerate the vcxproj on reconfigure. P3-7a adds the three `.inc`
extracts written by `tools/extract_tx_cdfs.ps1` (two l7 tables + the oracle
copy `tx_cdfs_ref.inc`); P3-7b/P3-8a/P3-9a/P3-9b/P3-10 add no `.inc`
extract; still no XML/vcxproj edit.

One row per slice, oracle -> port -> rows -> counts:

| Slice / commit(s) | Generator (tools/golden_gen) | Port | Oracle rows / gate lines | Counts / mutations |
| --- | --- | --- | --- | --- |
| P3-1 `6bbd2f3` | new G-P3RD `golden_p3rd` target (separate from G2 and the main GATE): `extract_p3rd.ps1` (147 lines; 46 verbatim blocks: 16 `common_utils.c` tables, `inv_transforms.h` `txsize_to_bsize`, 10 pure helpers, 17 `rd_cost.c` blocks, 2 P3-2 blocks), `p3rd_shims.h` (327 lines at `6bbd2f3`; 379 at `8ffa80f`), `main_p3rd.c` (590 lines at `6bbd2f3`; 693 at `8ffa80f`), `svt_p3rd_gen.c` (739 lines / 31,435 B LF-only at `6bbd2f3`; 816 / 35,453 at `8ffa80f`), `expected_p3rd.txt` (59 rows / 9,981 B sha256 `341C8623...258D9DE8` at `6bbd2f3`; 71 / 10,701 sha256 `F54316AA...52488930` at `8ffa80f`); `tools/golden_gen/CMakeLists.txt` adds the `golden_p3rd` target (`/GS-`, MSVC); `extract_p3rd.ps1` writes LF-only | `src/l16_rdo/rd_cost.{h,cpp}` (183 + 374 lines; 7 functions, 278 nb); `src/l16_rdo/rate_est.{h,cpp}` W25 fixes; `src/l6_pipeline/inter_rate_bridge.cpp` placeholder fill; `src/l16_rdo/tests/test_p3_1_full_cost.cpp` (443 lines, 7 cases); `src/l16_rdo/CMakeLists.txt` adds `rd_cost.cpp` + the test; `test_rate_est.cpp` two `FcSyntaxCdfs` value-inits; `test_rdo_golden.cpp` legacy 3/15 fill/checkSpan preserved | `fc_txsz` 20, `fc_txsz_wrap` 12, `fc_full` 21 (81 columns), `fc_full_pd0` 6; `rd_quad` 12 appended by P3-2; row-count case pins 5 tags; full `txfmPartitionContext` range 0..20 enumerated | P3-1 7/7 / 8,338 (8,339 at `8ffa80f`); l16_rdo 370/370 / 7,074,686; ctest 20/20 @ 380.17 s; 11/11 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |
| P3-2 `8ffa80f` | `golden_p3rd` Section 5: `extract_p3rd.ps1` +7 lines (2 verbatim blocks: `svt_spatial_full_distortion_kernel_c` `C_DEFAULT/picture_operators_c.c:53-71` + `calc_scr_to_recon_dist_per_quadrant` `product_coding_loop.c:7980-8033`), `p3rd_shims.h` +52 (EbPictureBufferDesc/UvCtrls/ChromaLevel windows, `BlockGeom.sq_size`, `ModeDecisionCandidateBuffer.recon`, P3-2 `ModeDecisionContext` fields, `EbSpatialFullDistType`), `main_p3rd.c` +103 (`init_quad_planes`, `kRdQuad[12]`, `emit_rd_quad`), `svt_p3rd_gen.c` +77 (739 -> 816 lines / 31,435 -> 35,453 B LF-only, CR count 0), `expected_p3rd.txt` +12 (`rd_quad` at 60-71; 59 -> 71 rows / 9,981 -> 10,701 B sha256 `F54316AA...52488930`) | `src/l6_pipeline/rd_dist.{h,cpp}` (55 + 46 lines; 50 nb); `src/l6_pipeline/tests/test_p3_2_rd_dist.cpp` (148 lines, 2 cases / 106 assertions); `src/l6_pipeline/CMakeLists.txt` adds `rd_dist.cpp` + the test; `src/l16_rdo/tests/test_p3_1_full_cost.cpp` row-count case 4 -> 5 tags | `rd_quad` 12 rows (sq_size 4/8/16/32/64 + rect 8x16, has_uv 0/1, uv_mode 0/1/2, offset origins; 96x96 luma / 48x48 chroma stride fixture; d0..d3); quadrant-order perturbation + chroma-gate pins | P3-2 2/2 / 106; l6_pipeline 388/388 / 555,136 (was 386/386 / 555,030); l16_rdo P3-1 7/7 / 8,339; ctest 20/20 @ 382.98 s; 10/10 mutations killed; GATE/expected_rdo/expected_p2search/21 `.obu` + 10 raws unchanged |

| P3-2b `e65830b` | `golden_p3rd` Sections 6-9: `extract_p3rd.ps1` +88 lines (147 -> 235; `Emit-Block` calls 46 -> 103) - verbatim `rd_cost.c` chain :84-474 + :1206-1328, `coefficients.c/h` scan + nz-map tables, `encode_txb_ref_c.c` nz contexts, `cabac_context_model.c/h` default token CDF tables + `update_cdf`, `md_rate_estimation.c/h` `av1_cost_symbol` + `svt_aom_get_syntax_rate_from_cdf` + `svt_aom_estimate_coefficients_rate`, `entropy_coding.h` eob/tx-size helpers; `p3rd_shims.h` +180 lines (379 -> 559); `main_p3rd.c` +443 lines (693 -> 1,136: `init_default_rate_tables` at :792, `fill_txb_coeff` :820, `txb_prepare` :838, `txb_eob_grid` :869, `emit_txb` :879, `emit_txb_pd0` :948, `emit_txb_comp` :1000, `hash_txb_cdfs` :1058, `emit_txb_upd` :1093; anchors at `1caa85a`); `svt_p3rd_gen.c` +2,782 lines (816 -> 3,598 lines / 35,453 -> 230,488 B LF-only); `expected_p3rd.txt` +184 (`txb` 95 at 72-166, `txb_pd0` 76 at 167-242, `txb_comp` 5 at 243-247, `txb_upd` 8 at 248-255; 71 -> 255 rows / 10,701 -> 21,819 B sha256 `86668997...1AF5D4844`; first 10,701 bytes byte-identical) | `src/l16_rdo/rd_cost.{h,cpp}` (179 non-blank lines; `txbEstimateCoeffBitsPd0` 23 nb, `txbEstimateCoeffBits` 85 nb over `costCoeffsTxb`/`costSkipTxb`; carriers `TxbEstimateCtx`/`TxbCoeffBufs`/`TxbEstimateIn`/`TxbEstimateOut`); `src/l16_rdo/rate_est.{h,cpp}` (20 non-blank lines: `L16_TX_SIZES` token/coeff domain, 5-table loop, `AOMMIN` br-cdf clamp); `src/l6_pipeline/pipeline.cpp` token copy picks up the 5th table through the grown struct (no edit); `src/l6_pipeline/tests/test_p3_2b_txb.cpp` (505 lines at `1caa85a`, 6 cases / 875 assertions; CMakeLists adds it); `test_p3_1_full_cost.cpp` 5 -> 9 tags; `test_rate_est.cpp`, `test_md_inject.cpp` | `txb` 95, `txb_pd0` 76, `txb_comp` 5, `txb_upd` 8; token rows 26/12/27/28 tokens; LCG coefficient buffers at each row's origin index, last scanned coeff forced non-zero when eob > 0; default rate tables (reference CDF-derived; replay from l7 defaults + port routines) | P3-2b 6/6 / 875; l6_pipeline 394/394 / 556,011 (was 388/388 / 555,136); l16_rdo 370/370 / 7,076,629; ctest 20/20 @ 377.99 s; 16/16 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |
| P3-3 `ecbf2b6` | `golden_p3rd` Section 10: `extract_p3rd.ps1` +15 lines (235 -> 250; `Emit-Block` calls 103 -> 112: `intra_mode_context`, `has_second_ref` 6 nb, five `entropy_coding.c` helpers incl. `svt_aom_collect_neighbors_ref_counts_new` 22 nb, `svt_aom_coding_loop_context_generation`, `product_coding_loop_init_fast_loop`); `p3rd_shims.h` +13 lines (559 -> 572: `CONFIG_ENABLE_INTER_COMPOUND=1` / `CONFIG_ENABLE_INTRA_BC=1`, `I_SLICE`/`B_SLICE`, `av1_zero`, `REF_FRAMES`, `BlockModeInfo.skip`, `BlkStruct.block_mi`, `MacroBlockD.neighbors_ref_counts`, `ModeDecisionContext.tx_depth`); `main_p3rd.c` +197 lines (1,136 -> 1,333: `emit_ctxgen` at :1182, 41-value rows printed at :1313); `svt_p3rd_gen.c` +140 lines (3,598 -> 3,738 lines (3,463 non-blank) / 230,488 -> 236,535 B LF-only); `expected_p3rd.txt` +24 (`ctxgen` at 256-279; 255 -> 279 rows / 21,819 -> 24,183 B sha256 `B0B16575...A686A21175`; first 21,819 bytes byte-identical) | `src/l16_rdo/rd_cost.{h,cpp}` (68 non-blank lines: `CodingLoopContextIn`/`CodingLoopContextState`, `codingLoopContextGeneration` 19 nb); `src/l16_rdo/inter_ctx.{h,cpp}` (+78 non-blank: `getSkipContext` 7 nb, `getKfYModeCtx` 17 nb, `getSkipModeContext` 7 nb, `getIntraInterContext` 15 nb, `intraModeContext` 15 nb, reuse of `collectNeighborsRefCounts`); `src/l6_pipeline/coding_loop_helpers.{h,cpp}` (+40 non-blank: `FastLoopInitState`, `productCodingLoopInitFastLoop` 6 nb; parked note retired); `src/l6_pipeline/md_core.cpp` (+2/-9: file-local `isInterSinglerefMode` removed, `l16_rdo::isInterSinglerefMode` at :1929/:2313); `src/l6_pipeline/tests/test_p3_3_ctxgen.cpp` (171 lines at `1caa85a`, 2 cases / 401 assertions; CMakeLists adds it); row counts `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` (10 tags) | `ctxgen` 24 rows (6 scenario classes x 4 availability; 41-value rows); priors tx_depth 2/2, contexts 0x51..0x55, neighbors_ref_counts 0x50+i; B_SLICE compound refs rows 17/18; I_SLICE intrabc rows 9/11; runs through reference `product_coding_loop_init_fast_loop` | P3-3 2/2 / 401; l6_pipeline 396/396 / 556,413 (was 394/394 / 556,011); l16_rdo 370/370 / 7,076,630; ctest 20/20 @ 375.64 s; 21/21 mutations killed (first fixture let M17 survive; reworked); GATE/rdo/p2search/21 `.obu` + 10 raws unchanged; transient l6 flake flagged |

| P3-4 `2ef76a3` | `golden_p3rd` Section 11: `extract_p3rd.ps1` +38 lines (250 -> 288; `Emit-Block` calls 112 -> 137, +25 calls + 1 `Emit-Lines-To` at `:261`): `common_utils.c` `svt_aom_ss_size_lookup` + `get_plane_block_size`, `transforms.c` `tx_blocks_per_depth` + `Position tx_org` / `svt_aom_build_tx_org` (`Emit-Lines-To`), `full_loop.c` `av1_get_tx_scale_tab` + `skip_chroma_rate_est` + `svt_aom_full_loop_uv`, `inv_transforms.h` `av1_get_max_eob`, `common_utils.h` `av1_get_max_uv_txsize` + `av1_get_tx_size`, `coding_loop.c` `svt_aom_residual_kernel`, `pic_operators.c/h` `svt_residual_kernel8/16bit_c` + `svt_av1_picture_copy_y/cb/cr` + `svt_full_distortion_kernel32_bits_c` + `svt_full_distortion_kernel_cbf_zero32_bits_c` + `svt_aom_picture_full_distortion32_bits_single`, `C_DEFAULT/picture_operators_c.c` `svt_av1_copy_wxh_8/16bit_c`, `ac_bias.c` `get_effective_ac_bias`, and the four `product_coding_loop.c` bodies `av1_perform_inverse_transform_recon_luma` / `av1_perform_inverse_transform_recon` / `perform_dct_dct_tx` / `full_loop_core`; `p3rd_shims.h` +276/-2 lines (572 -> 846: full-loop carriers, `tx_org` extern, `search_dct_dct_only` true shim, gated `perform_tx_partitioning` / chroma detector / CFL / `update_skip_ctx_dc_sign_ctx` / bypass_encdec / `svt_aom_get_txb_ctx` / SSIM / psy asserts); `main_p3rd.c` +637 lines (1,333 -> 1,970: Section 11 banner `:1435`, fixture leaves `:183/:197/:224`, `emit_fl_recon_luma` `:1661`, `emit_fl_recon` `:1712`, `emit_fl_tx` `:1789`, `emit_fl_loop` `:1839`, `emit_full_loop` `:2347`, `svt_aom_build_tx_org()` `:2367`); `svt_p3rd_gen.c` +1,688 lines / +90,223 B (3,738 -> 5,426 lines / 236,535 -> 326,758 B LF-only); `expected_p3rd.txt` +30 (`fl_recon_luma` 5 at 280-284, `fl_recon` 5 at 285-289, `fl_tx` 6 at 290-295, `fl_loop` 14 at 296-309; 279 -> 309 rows / 24,183 -> 27,418 B sha256 `9D067E33...964ED32`; first 24,183 bytes byte-identical) | `src/l6_pipeline/md_core.{h,cpp}` (746 + 87 nb; full-loop bodies + helpers + `FullLoopLeaves`); `src/l16_rdo/rd_cost.h` (+6/-6 include `full_loop.h`, drop duplicate `kComponent*`); `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (1,008 lines / 897 nb, 8 cases / 401 assertions; CMakeLists adds it); row counts `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` (10 -> 14 tags) | `fl_recon_luma` 5 (7 tokens), `fl_recon` 5 (13), `fl_tx` 6 (16), `fl_loop` 14 (32); FNV-1a 64 over block planes; 0x5A-sentineled buffers; real-leaf bridge tests `:781`/`:868`/`:915`; bug fix `blk_y_has_coeff` uint16; init `tx_org` table; narrowed oracle (fixture leaves) | P3-4 8/401; l6_pipeline 406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 376.34 s; 11/11 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |
| P3-5 `5d2778d` | `golden_p3rd` Section 12: `extract_p3rd.ps1` +16 lines (288 -> 304; `Emit-Block` calls 137 -> 145, +8): `definitions.h` `is_inter_compound_mode` / `is_inter_singleref_mode`, `inter_prediction.h` `have_nearmv_in_inter_mode`, `rd_cost.h` `av1_drl_ctx`, `mode_decision.c` `svt_av1_allow_palette` + `derive_ssim_threshold_factor_for_full_md` + `svt_aom_product_full_mode_decision`, `md_process.c` `uni_psy_bias`; `p3rd_shims.h` +142/-12 lines (846 -> 976: P3-5 window + `ref_mv_count`, `palette_info`, `wm_params_l0/l1`, `is_noise_level`, `picture_qp`, `enc_dec_ptr`, `tune_ssim_level`; single-ref `av1_ref_frame_type` shim `:971`); `main_p3rd.c` +412 lines (1,970 -> 2,382: Section 12 banner `:1938`, `emit_full_md_drl` `:1955`, column comment `:1979-2005`, `emit_full_md` `:2006`, `emit_full_loop` `:2347`, `main` `:2362`); `svt_p3rd_gen.c` +282 lines / +14,321 B (5,426 -> 5,708 lines / 326,758 -> 341,079 B LF-only); `expected_p3rd.txt` +31 (`full_md_drl` 12 at 310-321, `full_md` 19 at 322-340; 309 -> 340 rows / 27,418 -> 34,388 B sha256 `880F37EA...641C34F`; first 309 rows byte-identical) | `src/l6_pipeline/full_mode_decision.{h,cpp}` (79 + 237 lines; 213 nb = `.cpp` 174 + `.h` 31 + `md_core.h` 8); `src/l6_pipeline/md_core.h` (+12 lines: `MdcWmParams`, `drl_index`, `wm_params[2]`); `src/l6_pipeline/tests/test_p3_5_full_md.cpp` (330 lines / 286 nb, 2 cases / 1,325 assertions; CMakeLists adds `full_mode_decision.cpp` + the test); row counts `test_p3_1_full_cost.cpp` / `test_p3_2b_txb.cpp` (14 -> 16 tags) | `full_md_drl` 12 (8 tokens; 4 stacks x refIdx 0..2) + `full_md` 19 (145 tokens = tag + 78 inputs + 66 outputs); case list in the row table below; SSIM / palette copy / bypass coeff / compound-pd_pass1 gates assert | P3-5 2/1,325; l6_pipeline 406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 388.93 s; 24/24 mutations killed (first-build pass); GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |

| P3-6 `27fa48a` | `golden_p3rd` Section 13: `extract_p3rd.ps1` +19 lines (304 -> 323; `Emit-Block` calls 145 -> 158; +13 bodies: `av1_ext_tx_used`, `tx_type_group`, `get_end_tx_depth`, `copy_txt_data`, `get_tx_type_group`, `search_dct_dct_only`, `av1_txt_rate_est`, `derive_ssim_threshold_factor_for_tx_type_search`, `tx_type_search`, `init_tx_cand_bf`, `update_tx_cand_bf`, `perform_tx_partitioning`, `get_start_end_tx_depth`); `p3rd_shims.h` +93/-21 (976 -> 1,048 lines / 47,088 -> 50,250 B: `TxsControls`/`TxtControls` `:735-758`, `ModeDecisionContext` + sequence/picture fields, gated no-op shims); `main_p3rd.c` +531/-5 (2,382 -> 2,974 lines / 115,567 -> 147,368 B: Section 13 banner `:2360`, `emit_tx_dct_only` `:2531`, `emit_tx_start_end` `:2604`, `emit_full_tx` `:2695`, `n8_w/n8_h` fixture reset `:2766-2769`, `main` `:2950`); `svt_p3rd_gen.c` +1,044 lines / +57,967 B (5,708 -> 6,752 lines / 341,079 -> 399,046 B LF-only; TX bodies `:4907-6237`); `expected_p3rd.txt` +68 (`tx_dct_only` 22 at 341-362, `tx_start_end` 19 at 363-381, `full_tx` 27 at 382-408; 340 -> 408 rows / 34,388 -> 44,492 B sha256 `C6722D8A...AFCC70`; first 34,388 bytes byte-identical) | `src/l6_pipeline/md_core.{h,cpp}` (+497/-42 `.cpp`, +55/-3 `.h`; 552 added non-test src lines): `rightSignedShift` `:4216`, `getEndTxDepth` `:4407`, `searchDctDctOnly` `:4434`, `getStartEndTxDepth` `:4458`, `flFullCostCtx` `:4496`, `initTxCandBf` `:4534`, `updateTxCandBf` `:4563`, `txTypeSearchDctOnly` `:4591`, `performTxPartitioning` `:4789`, `fullLoopCore` `:5314` dispatch `:5350-5371`; `FlCtx` fields `md_core.h:482-495`; `tests/test_p3_6_full_tx.cpp` (741 lines, 3 cases / 1,062 assertions; CMake +2/-1 adds it); `test_p3_4_full_loop.cpp` section 7 rewritten (70/-16); row-count bumps `test_p3_1_full_cost.cpp` (+9/-5) / `test_p3_2b_txb.cpp` (+5/-2) 16 -> 19 tags + 22/19/27 | `tx_dct_only` 22 (16 fields; 17 tokens incl. tag), `tx_start_end` 19 (26 fields; 27 tokens), `full_tx` 27 (68 tokens = tag + 30 inputs + 37 outputs); layouts in the table below | P3-6 3/3 / 1,062; P3-4 8/8 / 417; l16_rdo 370/370 / 7,076,640; ctest 20/20 @ 376.92 s; 10/10 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |
| P3-7a `964107d` | `golden_p3rd` Section 14: new `tools/extract_tx_cdfs.ps1` (95 lines / 4,608 B; copies `cabac_context_model.c:587-592,666-671` verbatim; validates AOM_CDF-only rows + ASCII + LF; writes the two l7 `.inc` + the oracle copy), new `tx_cdfs_ref.inc` (18 lines / 1,285 B; included `main_p3rd.c:249`), `main_p3rd.c` +66 (Section 14 banner `:2893`, `emit_tx_cdf` `:2913`, call `:2972`), `expected_p3rd.txt` +4 (`tx_cdf` at 409-412: `0 0 21 3052252290203792866`, `1 1 12 3039682267266677382`, `2 2 36 2332715083853330627`, `3 3 42 2336482101281119171`; 408 -> 412 rows / 44,492 -> 44,628 B sha256 `2B97AB04...3F53ECB`; 44,492-byte prefix byte-identical) | `src/l7_entropy/inter_symbols.{h,cpp}` (+16/+15: `kMaxTxCats`/`kTxSizeContexts`/`kMaxTxDepth`/`kTxFmPartitionContexts` `:249-252`, `txfm_partition_cdf`/`tx_size_cdf` `:287-288`, default arrays `:117-122`, memcpys `:166-170`) + new `txfm_partition_cdfs_default.inc` (7 lines / 606 B) and `tx_size_cdfs_default.inc` (7 / 520 B); `src/l6_pipeline/inter_rate_bridge.cpp` (+19/-12: `copyFamily` `:123-124`, static_asserts `:26-32`, `initFrameRateTables` call `:158`) + `.h` (+14/-10: scope comment `:19-31`); `tests/test_p3_7_tx_cdfs.cpp` (166 lines, 2 cases / 114 assertions; CMake +2/-1 adds it); row-count bumps `test_p3_1_full_cost.cpp` (+8/-6) / `test_p3_2b_txb.cpp` (+4/-2) 19 -> 20 tags + `tx_cdf` 4 | `tx_cdf` 4 rows (4 tokens: case, tableId, count, hash); rows 0/1 reference table bytes, rows 2/3 derived fac bits via `svt_aom_get_syntax_rate_from_cdf` (`md_rate_estimation.c:228-236`) | P3-7 2/2 / 114; l6 P3* 25/25 / 4,305; l7 103/103 / 97,676; l16_rdo 370/370 / 7,076,640; ctest 20/20 @ 376.93 s; 6/6 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |

| P3-7b `fae3c5d` | `golden_p3rd` Section 15: `extract_p3rd.ps1` +31 lines (323 -> 354; `Emit-Block` calls 158 -> 180; +22 bodies: 20 `enc_mode_config.c` + 2 `md_config_process.c`; file table adds `enc_mode_config.c` `:50` / `md_config_process.c` `:51`, bodies `:329-350`); `p3rd_shims.h` +214 (1,048 -> 1,262 lines / 50,250 -> 59,411 B: config enums/constants, +42 pcs/ppcs/scs/frm_hdr fields, `DlfCtrls`, `CdfControls`, ref objects, `EB_MALLOC_ARRAY`); `main_p3rd.c` +856 (2,974 -> 3,830 lines / 147,368 -> 174,496 B: Section 15 banner `:2984`, `mcBase` `:3081`, `mc_emit` `:3128`, `emit_mode_cfg` `:3300`, `emit_coeff_lvl` `:3798`, calls `:4252-4253`); `svt_p3rd_gen.c` +1,328 LF lines / +54,947 B (6,752 -> 8,080 LF lines / 6,260 -> 7,497 non-blank / 399,046 -> 453,993 B LF-only); `expected_p3rd.txt` +154 (`mode_cfg` 118 at 413-530, `coeff_lvl` 36 at 531-566; 412 -> 566 rows / 44,628 -> 72,782 B sha256 `992BEB09...4882223`; 44,628-byte prefix byte-identical) | `src/l16_rdo/mode_config.{h,cpp}` (+600 / +158 added non-test src lines; pre-existing EMC2 files: `MdCfgPcs` 42 inputs, `MdCfgOut` 61 outputs, `deriveMdCfgDefault`, `deriveIntraCoeffLevel`, `deriveInterCoeffLevel` at `mode_config.cpp:8800` / `:8817` / `:8834`, carriers/declarations `mode_config.h:2334` / `:2382` / `:2437` / `:2442` / `:2444` at `7fc81f1`); new `tests/test_p3_7b_mode_cfg.cpp` (425 lines / 19,526 B at `7fc81f1`; 4 cases / 7,656 assertions; CMake +1/-1 adds it and appends `mode_config.cpp`); row-count bumps `test_p3_1_full_cost.cpp` (+8/-5) / `test_p3_2b_txb.cpp` (+4/-2) 20 -> 22 tags + `mode_cfg` 118 / `coeff_lvl` 36 | `mode_cfg` 118 rows (105 tokens = tag + case + 42 inputs + 61 outputs) + `coeff_lvl` 36 rows (9 tokens); layouts in the table below | P3-7b 4/4 / 7,656; l16_rdo 374/374 / 7,084,298; l6 411/411 / 559,337 (P3-2b filter 6/6 / 882); ctest 20/20 @ 375.93 s; 16/16 mutations killed; GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |

| P3-8a `7fc81f1` | `golden_p3rd` Section 16: `extract_p3rd.ps1` +30 lines (354 -> 384; `Emit-Block` calls 180 -> 196; +16 bodies: `g_uv2y`, `get_uv_mode`, `is_chroma_reference`, `av1_is_directional_mode`, `cfl_idx_to_alpha`, `clip_pixel_highbd`, `svt_aom_allow_palette`, `svt_aom_allow_intrabc`, `get_scaled_luma_q0`, `svt_cfl_predict_lbd_c`, `svt_cfl_luma_subsampling_420_lbd_c`, `svt_subtract_average_c`, `compute_cfl_ac_components`, `av1_cost_calc_cfl`, `md_cfl_rd_pick_alpha`, `svt_aom_get_intra_uv_fast_rate`; file table adds `cfl_c.c` `:52`, `intra_prediction.c` `:53`, `intra_prediction.h` `:54`, bodies `:362-377`); `p3rd_shims.h` +96/-6 (1,262 -> 1,352 lines / 59,411 -> 64,076 B: CFL constants/enums, rtcd + hbd stubs, `INTRA_INVALID`, uv-mode helpers, `MdRateEstimationContext` CFL/uv fac families, `allow_screen_content_tools`, `slice_type`, `pred_buf_q3` / `scratch_prediction_ptr`); `main_p3rd.c` +432 (3,830 -> 4,262 lines / 174,496 -> 194,117 B: Section 16 comment `:3018-3061`, `fill_cfl_rate_families` `:270`, `emit_cfl_alpha` `:3899`, `emit_cfl_predict` `:3915`, `emit_cfl_ac` `:3952`, `emit_cfl_ac_comp` `:4022`, `fl_cfl_cost_setup` `:4059`, `emit_cfl_cost` `:4085`, `emit_cfl_pick` `:4125`, `emit_cfl_uvrate` `:4157`, calls `:4254-4260`); `svt_p3rd_gen.c` +526 LF lines / +26,955 B (8,080 -> 8,606 LF lines / 7,497 -> 7,977 non-blank / 453,993 -> 480,948 B LF-only); `expected_p3rd.txt` +455 (`cfl_alpha` 256 at 567-822, `cfl_predict` 126 at 823-948, `cfl_ac` 7 at 949-955, `cfl_ac_comp` 7 at 956-962, `cfl_cost` 33 at 963-995, `cfl_pick` 6 at 996-1001, `cfl_uvrate` 20 at 1002-1021; 566 -> 1,021 rows / 72,782 -> 91,495 B sha256 `4656DB8B...282449C9`; 72,782-byte prefix byte-identical) | new `src/l6_pipeline/md_cfl.{h,cpp}` (75 lines / 3,901 B + 310 lines / 15,780 B; 385 added non-test src lines) + `md_core.h` +10 (`MdCand::cfl_alpha_idx`/`cfl_alpha_signs` `:163-164`; `FlCtx` `predBufQ3`/`scratchPrediction`/`cflItrTh`/`allowScreenContentTools`/`allowIntrabcFrame` `:334-338` at `7fc81f1`): `cflIdxToAlpha` `md_cfl.cpp:52`, `cflPredictLbd` `:64`, `cflLumaSubsampling420Lbd` `:79`, `subtractAverage` `:91`, `computeCflAcComponents` `:110`, `av1CostCalcCfl` `:136`, `mdCflRdPickAlpha` `:203`; `tests/test_p3_4_full_loop.cpp` +316/-1 (1,377 lines at `7fc81f1`; P3-8 section `:1107`; 8 cases / 1,982 assertions under the P3-8 filter); `test_coding_loop_driver.cpp` encodeB OOB fix +6/-4 (`:2395-2398` / `:2409`); row-count bumps `test_p3_1_full_cost.cpp` (+10/-2), `test_p3_2b_txb.cpp` (+10/-2), `test_p3_7b_mode_cfg.cpp` (+11/-3) 22 -> 29 tags + 7 `cfl_*` counts | `cfl_alpha` 256 (6 tokens), `cfl_predict` 126 (11), `cfl_ac` 7 (10), `cfl_ac_comp` 7 (10), `cfl_cost` 33 (14), `cfl_pick` 6 (12), `cfl_uvrate` 20 (12); layouts in the table below | P3-8 8/8 / 1,982; l6 419/419 / 561,326; l16 374/374 / 7,084,312; l6 P3-2b filter 6/6 / 889; ctest 20/20 @ 375.71 s; 16/16 mutations killed (M12/M12b survivors, M15 equivalent, reported); GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |

| P3-9a `66765be` | `golden_p3rd` Section 17: `extract_p3rd.ps1` +22 lines (384 -> 406; `Emit-Block` calls 196 -> 208, `Emit-Lines-To` 4 unchanged; comment `:378-387`, 12 bodies `:388-399`: `common_utils.c` `svt_aom_subsize_lookup` / `num_ns_per_shape` / `ns_blk_offset_md` / `ns_blk_offset_128_md` / `from_shape_to_part`, `common_utils.h` `get_sqr_bsize_idx` / `get_partition_subsize` / `partition_mi_offset`, `rd_cost.c` `svt_aom_partition_rate_cost`, `full_loop.c` `svt_aom_do_md_recon`, `product_coding_loop.c` `update_part_neighs` / `test_depth`); `p3rd_shims.h` +176/-1 (1,352 -> 1,527 lines / 64,076 -> 72,809 B: PC_TREE/MdScan/`PartitionContextType`, the four neighbour-derived partition rate families, ModeDecisionContext/BlkStruct/ppcs/scs/ctx fields, `SVT_ALLINTRA`/`SVT_RTC_TUNE`, record-only wall shims + fixture hooks); `main_p3rd.c` +576 (4,262 -> 4,838 lines / 194,117 -> 220,402 B: Section 17 comment `:4239-4280`, rate families `:300-308`, fixture state `:4291`, hooks `:4315-4361`, `emit_part_ctx` `:4363`, `emit_part_rate` `:4404`, `emit_part_depth` `:4521`, calls `:4834-4836`); `svt_p3rd_gen.c` +397 LF lines / +18,842 B (8,606 -> 9,003 LF lines / 7,977 -> 8,334 non-blank / 480,948 -> 499,790 B LF-only); `expected_p3rd.txt` +91 (`part_ctx` 10 at 1022-1031, `part_rate` 47 at 1032-1078, `part_depth` 34 at 1079-1112; 1,021 -> 1,112 rows / 91,495 -> 100,566 B sha256 `001F1E0D...41B42A`; 91,495-byte prefix byte-identical) | new `src/l6_pipeline/md_partition.{h,cpp}` (149 lines / 7,047 B + 204 lines / 9,930 B; 353 added non-test src lines, 307 non-blank = 134 + 173): `updatePartNeighs` `md_partition.cpp:40` (`product_coding_loop.c:10638-10650`), `testDepth` `:56` (`:10788-10933`), carriers `PartGeom` `md_partition.h:35`, `PartBlk` `:44`, `PartTree` `:52`, `PartScan` `:66`, `PartCallbacks` `:78`, `PartCtx` `:108`, walls `:81-103`; new `tests/test_p3_9_partition.cpp` (405 lines / 18,613 B; 388 non-blank; 4 cases / 958 assertions; CMake +3/-2 adds `md_partition.cpp` + the test); row-count bumps `test_p3_1_full_cost.cpp` (+6/-2) / `test_p3_2b_txb.cpp` (+6/-2) / `test_p3_7b_mode_cfg.cpp` (+6/-2) / `test_p3_4_full_loop.cpp` (+4/-1) 29 -> 32 tags + `part_ctx` 10 / `part_rate` 47 / `part_depth` 34 | `part_ctx` 10 (7 tokens = tag + case, miRow, miCol, leftByte, topByte, leftOut, aboveOut), `part_rate` 47 (10 tokens = tag + case, bsize, miRow, miCol, miRows, miCols, leftCtx, aboveCtx, p, rate), `part_depth` 34 (60 values = tag + 40 inputs + 20 outputs); layouts in the row table below | P3-9a 4/4 / 958; l6 423/423 / 562,290; l16 P3 filter 11/11 / 16,032; ctest 20/20 @ 375.19 s; 26/26 mutations killed (M15 tie + equivalents reported); GATE 442 / 920,805 B, expected_rdo 6,586 / 665,380 B, expected_p2search 665 / 60,034 B, 21 `.obu` + 10 raws unchanged |
| P3-10 `8a5fcc3` | `golden_p3rd` re-baseline only: `main_p3rd.c` +18/-11 (four n8 `>> 2` fixture sites `:423-424`, `:506-507`, `:659-660`, `:2817-2818`; Section 17 banner `part_depth x20` -> `x34` `:4262`); `extract_p3rd.ps1` / `p3rd_shims.h` / `svt_p3rd_gen.c` unchanged; `expected_p3rd.txt` 100,566 -> 100,578 B, 1,112 rows unchanged, 21 changed (`fc_txsz` 0, 13, 14; `fc_txsz_wrap` 1, 2, 4, 5, 6, 7, 8, 9; `fc_full` 7..13, 20; `full_tx` 4, 5), 0 added/removed, sha256 `93F41E0E...1530CA8`. `golden_rdo` Section 19: `main_rdo.c` +63/-6 (`dtrace8` leaf-3 fixture re-pinned `:2789-2801`; Section 19 comment `:3351-3367`, `emit_p3_10_dtrace9` `:3368`, rows `:3370-3398`, call `:3429`); `extract_rdo.ps1` / `rdo_shims.h` / `svt_rdo_gen.c` unchanged; `expected_rdo.txt` +30/-1 = 665,380 -> 672,981 B / 6,586 -> 6,615 lines (first 6,585 rows byte-identical; 1 changed = `dtrace8` row 3 at 6,586; +29 `dtrace9` rows at 6,587-6,615, 70/72/74/76/80 tokens for nc 1/2/3/4/6, measured port pins), sha256 `53897685...803FDF0F` | `src/l6_pipeline/inter_decision.{h,cpp}` (+746/-10 `.cpp` 3,453 lines / 155,391 B; +52/-7 `.h` 386 lines / 18,930 B; `runStage0` `:2508` keeps MDS0 + `configureFullRd` `:2091` -> MDS1..MDS3 `:2462/:2470/:2475` -> `productFullModeDecision` `:2494`; `buildFullRdQuant` `:1994`; `runFullRdStages` `:2413`; `buildTxOrg` `:2421`; `resetTxfmContext` `:2066`; `updateTxfmContextLeaf` `:2082`; `bindRealFullLoopLeaves` `:2269`; `av1LambdaAssignMd` `:2170`; `srcU/srcV` `inter_decision.h:64-67`; Cand/Trace full surface `:160-162`/`:201-218`; `buildTrace` `:2707`; `fillClBlk` `:2789`; trace-only `:2964`/`:3171`); `src/l6_pipeline/inter_rate_bridge.cpp` +19/-1 (real coefficient token CDFs `:153-165`, `estimateCoefficients = true` `:175`); `src/l16_rdo/rd_cost.cpp` +6/-2 (n8 `>> 2` `:192-193`); `src/l19_encoder/forced_inter_driver.cpp` +49/-8 (srcU/srcV x10; F2 aim `:1289-1313`); new `src/l6_pipeline/tests/p3_10_dtrace9.h` (197 lines / 184 non-blank / 11,503 B); 7 l6 test files + 5 l19 test files; design doc +185 | `expected_p3rd` 21 re-baselined rows (txfm-context outputs only; ledger below); `expected_rdo`: `dtrace8` row 3 old -> new + 29 `dtrace9` rows Section 19 (cases 0 A; 1-4 B; 5-8 D; 9-12 D2; 13-16 E; 17-20 E2; 21-24 F1; 25-28 F2; measured port pins replayed by `p3_10_dtrace9.h` `DT9_CHECK`) | l6 423/423 / 564,447; l19 28/28 / 84,029; l16 `-tc=*P3-1*` 8/8 / 8,432 (P3-1 proper 7/7 / 8,366, P3-7b 4/4 / 7,666, P3 filter 11/11 / 16,032 unchanged); ctest 20/20 @ 376.43 s; 7/7 mutations killed + M7 survivor note; GATE 442 / 920,805 B, expected_p2search 665 / 60,034 B unchanged; only F2 artifact changed (323 B sha `5d47245b...36d013ee`; raw 12,288 B sha `4b27786b...50120f3d`); 21/21 decode gates exit 0 under ffmpeg 8.0.1, F2 libaom 0/12,288 |
| P3-9b `016b5d7` | `golden_p3rd` Section 18: `extract_p3rd.ps1` +18 lines (406 -> 424; `Emit-Block` calls 208 -> 217; comment `:401-408`, nine bodies `:409-417`: `from_part_to_shape`, `update_skip_nsq_based_on_split_rate` / `_sq_recon_dist` / `update_skip_nsq_shapes` / `_sq_txs`, `eval_sub_depth_skip_cond1`, `md_update_all_neighbour_arrays_multiple`, `test_split_partition`, `svt_aom_pick_partition`); `p3rd_shims.h` +87/-6 (1,527 -> 1,608 lines / 72,809 -> 76,929 B: `CONSERVATIVE_OFFSET_0` / `AGGRESSIVE_OFFSET_1`, four NSQ/skip control structs, `ModeDecisionContext` partition windows, extracted declarations, per-node geoms in `get_blk_geom_mds`, four-arm `get_skip_processing_nsq_block` shim, `md_encode_block` `node_mds_idx`); `main_p3rd.c` +662/-7 (4,845 -> 5,500 lines / 220,856 -> 254,381 B: Section 18 comment `:4820-4856`, `PartTreeFx`/`PartTreeCase`/`pt_defaults`/`pt_build`/`pt_emit`/`emit_part_tree` `:4861-5460`, calls `:5498`, `p3rd_part_node_geom[21]` `:4308`, `g_partDepthBias` `:4300`, encode-hook fills `:4348-4368`); `svt_p3rd_gen.c` +578 LF lines / +29,700 B (9,003 -> 9,581 LF lines / 8,334 -> 8,840 non-blank; P3-9b bodies `:9005-9580`, banner `:9004`); `expected_p3rd.txt` +42 (`part_tree` at 1113-1154; 1,112 -> 1,154 rows / 100,578 -> 118,071 B sha256 `E8D2572B...BC510DA`; first 1,112 rows byte-identical) | `src/l6_pipeline/md_partition.{h,cpp}` (`.h` 149 -> 207 lines / 7,047 -> 10,657 B; `.cpp` 204 -> 469 lines / 9,930 -> 22,069 B; +304 non-blank added = `.h` 58 + `.cpp` 246, 12 non-blank deleted): `testSplitPartition` `md_partition.cpp:332` (`product_coding_loop.c:10699-10786`), `pickPartition` `:421` (`:10944-10991`), `mdUpdateAllNeighbourArraysMultiple` `:294` (`:676-689`), `getSkipProcessingNsqBlock` `:315` (`:10279-10295`), `evalSubDepthSkipCond1` `:325` (`:10297-10325`), `makeNsqSkipCtx` `:47` / `makeNsqSqBlk` `:65` / `makeNsqTree` `:78` bridges, `syncGeomForNode` `:109`; new carriers `PartTree` `md_partition.h:57` (`split[4]` `:68`, `index` `:69`, `parent` `:70`), `PartScan` `:74` (`split[4]` `:81`, `index` `:82`), `PartBlk` `:45` (`mode`, `total_rate`, `full_dist`), `PartCtx` `:120` partition windows, `PartCallbacks::skipProcessingNsq` `:99` + `const PartScan* mds`; new `tests/test_p3_9b_partition_tree.cpp` (532 lines / 25,770 B / 515 non-blank; 2 cases / 2,797 assertions; replay `:300`, discriminators `:431`; CMake +3/-2); `test_p3_9_partition.cpp` callback signature only (+3/-2; Section 17 rows byte-identical); row-count bumps `test_p3_1_full_cost.cpp` +4/-2, `test_p3_7b_mode_cfg.cpp` +3/-2, `test_p3_2b_txb.cpp` +3/-2, `test_p3_4_full_loop.cpp` +4/-1 (32 -> 33 tags, `part_tree` 42) | `part_tree` 42 (143 tokens = tag + 79 inputs + 63 outputs; 21-node flat 3-level tree; layout and 42-row table below) | P3-9b 2/2 / 2,797; l6 425/425 / 567,246; l16 374/374 / 7,084,320; ctest 20/20 @ 376.53 s; 20/20 mutations killed + M6/M7/M8 equivalent survivors; GATE 442 / 920,805 B, expected_rdo 6,615 / 672,981 B, expected_p2search 665 / 60,034 B unchanged; 21 `.obu` + 10 raws byte-identical |

`expected_p3rd.txt` row table at `8ffa80f` (71 rows / 10,701 B):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `fc_txsz` | 20 | 1-20 | `svt_aom_tx_size_bits` (rd_cost.c:1749-1778): case, bsize, txMode, txSize, txDepth, skip, isInter, upAvail, leftAvail, aboveInter, leftInter, aboveIn, leftIn, mbR, mbB, bits, aboveOut[16], leftOut[16] (48 tokens) |
| `fc_txsz_wrap` | 12 | 21-32 | `svt_aom_get_tx_size_bits` (rd_cost.c:1782-1816): case, bsize, txMode, txDepth, isInter, upAvail, leftAvail, aboveInter, leftInter, blkOrgX, blkOrgY, blockHasCoeff, bits, aboveOut[16], leftOut[16] (45 tokens) |
| `fc_full` | 21 | 33-53 | `svt_aom_full_cost` (rd_cost.c:1349-1470): 81 columns incl. fullCost, totalRate, fullDist, blockHasCoeffOut, y/u/vHasCoeff, cntNzCoeff, txDepthOut, txType0/1/Uv, quantDcY0, eobY0, skipModeOut, fullCostSsim, aboveOut[16], leftOut[16] |
| `fc_full_pd0` | 6 | 54-59 | `svt_aom_full_cost_pd0` (rd_cost.c:1330-1343): case, lambda, yCoeffBits, yDist, fullCost |
| `rd_quad` | 12 | 60-71 | `calc_scr_to_recon_dist_per_quadrant` (product_coding_loop.c:7980-8033): case, sqSize, bsize, hasUv, uvMode, x, y, cx, cy, d0..d3 (13 tokens) |

The rate-table fixture (identical formula in `test_p3_1_full_cost.cpp`):
`skip_fac_bits[c][0] = 100 + c*17`, `[c][1] = 130 + c*19`;
`skip_mode_fac_bits[c][0] = 150 + c*23`, `[c][1] = 180 + c*29`;
`partition_fac_bits[ctx][p] = 200 + ctx*31 + p*7`;
`tx_size_fac_bits[cat][c][d] = 300 + cat*41 + c*13 + d*5`;
`txfm_partition_fac_bits[ctx][0] = 400 + ctx*11`, `[ctx][1] = 450 + ctx*13`.
The tables are inputs to the cost composition (the rate tables themselves
are G2's pinned surface); formula values keep the oracle independent of
the CDF-fill world while exercising every lookup index.

Sections 6-10 at `1caa85a` (`expected_p3rd.txt` 279 rows / 24,183 B;
P3-2b appended 184 rows at `e65830b`, P3-3 appended 24 rows at `ecbf2b6`;
the first 21,819 bytes are the P3-2b file):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `txb` | 95 | 72-166 | `svt_aom_txb_estimate_coeff_bits` (rd_cost.c:1233-1328): case, qindex, txSize, txType, txSizeUv, txTypeUv, mode, filterIntraMode, reducedTxSet, subresStep, fastCoeffEstLevel, txbSkipY/Cb/Cr, dcSignY/Cb/Cr, yOrigin, cbOrigin, yEob/Cb/Cr, yBits/Cb/Cr (26 tokens); 19 shapes x 5 eob grid points; LCG coefficient buffers at the row origin; default rate tables |
| `txb_pd0` | 76 | 167-242 | `svt_aom_txb_estimate_coeff_bits_pd0` (rd_cost.c:1206-1231): case, qindex, txSize, mode, filterIntraMode, reducedTxSet, subresStep, fastCoeffEstLevel, yOrigin, yEob, yBits (12 tokens); 19 shapes x eob {0, 1, n/2, n}; luma-only; literal `reduced_transform_set_flag = 0` |
| `txb_comp` | 5 | 243-247 | component-arm dispatch {LUMA, CHROMA, CHROMA_CB, CHROMA_CR, ALL} over qindex 0/40/61/100/130 (all four `TOKEN_CDF_Q_CTXS` buckets): 27 tokens incl. component; unselected outputs pinned at sentinel `0x5A5A5A5AA5A5A5A5` |
| `txb_upd` | 8 | 248-255 | `allow_update_cdf = 1`: 28 tokens = tag + 23 row inputs + component + yBits/cbBits/crBits + cdfHash; FNV-1a 64 hash over token + ext-tx CDF families in the fixed `hash_txb_cdfs()` order |
| `ctxgen` | 24 | 256-279 | `svt_aom_coding_loop_context_generation` (rd_cost.c:1475-1494) through `product_coding_loop_init_fast_loop` (product_coding_loop.c:958-964): 42 tokens = case, sliceType, shutFastRate, allowIntrabc, approxInterRate, updateSkipCoeffCtx, upAvail, leftAvail, aboveMode/Ref0/Ref1/Skip/SkipMode/Intrabc, left* (same six), curMode/Ref0/Ref1/Intrabc/Skip/SkipMode, outTxDepth, outBlkTxDepth, intraLumaTop, intraLumaLeft, isInterCtx, skipModeCtx, skipCoeffCtx, refCount0..7; 6 scenario classes x 4 availability patterns |

Sections 11-12 at `5d2778d` (`expected_p3rd.txt` 340 rows / 34,388 B;
P3-4 appended 30 rows at `2ef76a3`, P3-5 appended 31 rows at `5d2778d`;
the 24,183-byte P3-3 prefix is byte-identical at both):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `fl_recon_luma` | 5 | 280-284 | `av1_perform_inverse_transform_recon_luma` (product_coding_loop.c:695-752): case, bsize, mode, txDepth, yMask, digestY (7 tokens); 2x2 32x32 depth 1 masks 0x0F/0x05; 64x64 depth 2 intra and inter 0xA5A5; 64x64 depth 0 (mode NEARESTMV) |
| `fl_recon` | 5 | 285-289 | `av1_perform_inverse_transform_recon` (product_coding_loop.c:754-953): case, bsize, mode, txDepth, yMask, uMask, vMask, hasUv, uvMode, digestY, digestU, digestV (13 tokens); luma+chroma, has_uv 0/1, uv_mode 0/1, zero/nonzero Y masks |
| `fl_tx` | 6 | 290-295 | `perform_dct_dct_tx` (product_coding_loop.c:5520-5845): case, bsize, mode, blkOrgX, blkOrgY, txSkip, doSpatialSse, yEob, yCoeffBits, ySsdRes, ySsdPred, txTypeY, txTypeUv, yHasCoeff, digestReconY (16 tokens); inter/intra, 4 leaves of the 2x2 grid, tx-skip leaf 2 (row 4, spatial on), spatial-SSE off / TX-domain distortion (row 5) |
| `fl_loop` | 14 | 296-309 | `full_loop_core` (product_coding_loop.c:6772-6962) + `svt_aom_full_loop_uv` (full_loop.c:2033-2497): case, leaf, mode, isInter, mdsDoChroma, doSpatialSse, skipCtx, blkSkipDecision, skipModeAllowed, zeroResidual, yEob, uEob, vEob, fullCost, totalRate, fullDist, skipModeOut, blockHasCoeff, yHasCoeff, uHasCoeff, vHasCoeff, cntNzCoeff, txDepthOut, txTypeY, txTypeUv, quantDcY0/U0/V0, digestReconY/U/V (32 tokens); cases 0-3 2x2 inter grid, 4-7 2x2 intra grid, 8 MDS1-style luma-only TX-domain row, 9 skip+skip_mode zero-residual (`skipModeOut` 1, cost 793), 10 skip adoption only (`skipModeOut` 0, cost 13221), 11 skip_mode allowed nonzero residual (`skipModeOut` 0), 12 skip_mode zero-residual leaf 1 (`skipModeOut` 1, cost 1190 / rate 18, the real-leaf replay row), 13 block_skip_decision nonzero residual |
| `full_md_drl` | 12 | 310-321 | `av1_drl_ctx` (Source/Lib/Codec/rd_cost.h:85-89) over the reference `product_full_mode_decision` lines that call it: case, w0..w3, refIdx, result (8 tokens); stacks `{700,700,500,100}`, `{500,500,700,100}`, `{640,640,639,640}`, `{640,639,640,639}` x refIdx 0..2; results 0/1/2, 2/0/1, 0/1/0, 1/0/1; the 640 stacks pin `>= REF_CAT_LEVEL` / `< REF_CAT_LEVEL` (definitions.h:1344) both ways |
| `full_md` | 19 | 322-340 | `svt_aom_product_full_mode_decision` (mode_decision.c:3882-4132): 145 tokens = tag + 78 inputs (case, cand_mode[3], cand_rf0[3], cand_rf1[3], uv_mode, mv0, mv1, pred0, pred1, interp_filters, motion_mode, angle0, angle1, filter_intra, tx_depth, is_interintra, use_wedge, wedge_index, wedge_sign, comp_group, comp_idx, interinter_type, mask_type, skip_mode_allowed, cand_skip_mode, has_coeff, y/u/v_has, drl_index, tx_type0, tx_type_uv, eob_y0, quant_dc_y0, cnt_nz, wm_type0, wm_type1, wm_mat0[6], wm_mat1[6], n_cands, cost[3], rate[3], dist[3], pd_pass, fixed_part, is_noise, pic_qp, unipred_bias, pal_level, palette_info, stage3_total, ref_mv_count, stack_w[4]) + 66 outputs (chosen, total_rate, cost, full_dist, mode..mask_type, skip, skip_mode, use_intrabc, block_has_coeff, y/u/v_has, bf y/u/v_has, drl_index, drl_ctx[2], drl_ctx_near[2], inter_mode_ctx, pal[2], tx_type0, tx_type_uv, eob_y0, quant_dc_y0, cnt_nz, wm_type_l0, wm_mat0_l0[6], wm_type_l1, wm_mat0_l1[6], skip_mode_allowed_after); cases 0-18: 0 3-cand sort (5000/3000/7000; NEWMV mode 16 at idx1 wins); 1 NEWMV pd_pass 1 drl_ctx 0/1, imc 77; 2 NEARMV pd_pass 1 near 1/2; 3 NEWMV count 2 -> drl_ctx 0/-1; 4 NEWMV stack {500,500,700,0} -> drl_ctx 2/0; 5 GLOBALMV wm copies (wm0 ROTZOOM 11..16, wm1 TRANSLATION 21..26); 6 NEARESTMV WARPED_CAUSAL wm copies (wm0 AFFINE 31..36, wm1 ROTZOOM 41..46) + non-zero projection fields; 7 INTRA skip_mode_allowed 1, has_coeff 0 -> skip 1, skip_mode 0, allowed cleared; 8 INTRA skip_mode_allowed 1, has_coeff 1 -> skip 0, bf 1/1/0; 9 INTRA palette_info non-null, palette_level 0 -> pal sizes 0, skip 1; 10 INTER skip_mode_allowed 1, has_coeff 0, y/u/v 1/1/1 -> skip_mode 1, bf cleared 0/0/0; 11 INTER skip_mode_allowed 1, has_coeff 1 -> skip_mode 0, bf 1/0/0; 12 unipred qp 20 (95): 1000 -> 950, idx0; 13 noise off: idx1; 14 qp 48 (100): idx1; 15 tie 4000/4000: idx0; 16 single candidate: idx0; 17 fixed_partition+pd_pass 1: cost/full_dist 0, imc 77; 18 compound NEW_NEWMV pd_pass 0: rf 1/5, predmv[0..1] 851970/917509, interinter_type 1 |

Sections 13-14 at `964107d` (`expected_p3rd.txt` 412 rows / 44,628 B; P3-6
appended 68 rows at 341-408, P3-7a appended 4 rows at 409-412; the
24,183-byte P3-3 prefix, 34,388-byte P3-5 prefix and 44,492-byte P3-6 prefix
are byte-identical at `964107d`; sha256 chain: 340 rows `880F37EA...641C34F`
-> P3-6 `C6722D8A3782A55108213F83568AC05412E2284EB098957E457FE42F16AFCC70`
-> P3-7a `2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB`):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `tx_dct_only` | 22 | 341-362 | `search_dct_dct_only` (`product_coding_loop.c:4475-4503`): 17 tokens = tag + 16 fields (case, bsize, txDepth, isInter, reducedTxSet, mdsDoTxt, mdStage, useTxShortcutsMds3, performMds1, bypassTxTh, blockHasCoeff, lumaFastDist, bwidth, bheight, qpIndex, result); cases 0-21: bsize 32x32/64x64/16x16/8x8/4x4, inter/intra, reduced 0/1, mds_do_txt 0/1, mdStage 1/2/3, use_tx_shortcuts_mds3 0/1, perform_mds1 0/1, bypass 0/10/10240/20000, block_has_coeff 0/1, luma_fast_dist 0/100/10240/20000, qp 100/0 |
| `tx_start_end` | 19 | 363-381 | `get_start_end_tx_depth` (`product_coding_loop.c:6635-6674`): 27 tokens = tag + 26 fields (case, bsize, blkOrgX, blkOrgY, alignedW, alignedH, shape, isIntra, mdsDoTxs, txsEnabled, candTxDepth, performMds1, mdStage, bypass, blockHasCoeff, lumaFastDist, bwidth, bheight, qpIndex, mimicOnlyTx4x4, intraSq, intraNsq, interSq, interNsq, start, end); all arms: TXS off, cand fold + class clamp (PART_N vs NSQ), in-picture x/y bounds blkOrg (40,0)/(0,40), 8x8/4x4 mimic_only_tx_4x4, bypass at/below threshold 10240/20000, mdStage 2, 32x16 PART_H, 64x64, 128x128 |
| `full_tx` | 27 | 382-408 | `full_loop_core` TX path over `perform_tx_partitioning` + `tx_type_search` (DCT-only) + `update_tx_cand_bf`: 68 tokens = tag + 30 inputs (case, leaf, bsize, mode, mdsDoChroma, mdsDoTxt, txMode, txsEnabled, mdsDoTxs, interSq, interNsq, shape, performMds1, mdStage, bypassTxTh, blockHasCoeffIn, lumaFastDist, prevDepthCoeffExitTh, quadrantThSf, useTxShortcutsMds3, applyPfOnCoeffs, mimicOnlyTx4x4, doSpatialSse, skipCtx, blkSkipDecision, skipModeAllowed, srcMode, coeffRateEstLvl, fullLambda, qpIndex) + 37 outputs (yEob0/U0/V0, fullCost, totalRate, fullDist, skipModeOut, blockHasCoeff, y/u/vHasCoeff, cntNzCoeff, txDepthOut, txTypeY0, txTypeUv, quantDcY0, digestReconY/U/V, digestQuantY, digestRecCoeffY, aboveTxfm[8], leftTxfm[8]); cases 0-26: 32x32 2x2 leaves 0..3 and 64x64 leaves 0/2/3; depths 0..2; TX_MODE_LARGEST/SELECT (rows 4,5); TXS on; TXT on/off; class max sq/nsq; prev_depth_exit 255 (row 9); quadrant_th 10 (row 11); bypass 10 + luma_fast_dist 100 (row 14); apply_pf; use_tx_shortcuts_mds3; mimic 8x8 (row 26); spatial vs TX-domain; coeff rate lvl 0/1; srcMode 0/1/3; skip ctx 0/1; blk_skip_decision 1 (rows 16,23); skip_mode_allowed 1 (row 16) |
| `tx_cdf` | 4 | 409-412 | reference/derived hashes (`emit_tx_cdf`): 5 tokens = tag + case, tableId, count, hash (FNV-1a 64 over little-endian bytes, masked to 62 bits, `tx_cdf_fnv1a64`); row 0 = `0 0 21 3052252290203792866` reference `default_txfm_partition_cdf` bytes; row 1 = `1 1 12 3039682267266677382` reference `default_tx_size_cdf` bytes; row 2 = `2 2 36 2332715083853330627` derived `tx_size_fac_bits[4][3][3]` int32 (cat 0 depth 2 = 0: AOM_CDF2 rows); row 3 = `3 3 42 2336482101281119171` derived `txfm_partition_fac_bits[21][2]` int32 |

Sections 15-16 at `7fc81f1` (`expected_p3rd.txt` 1,021 rows / 91,495 B;
P3-7b appended 154 rows at 413-566, P3-8a appended 455 rows at 567-1021; the
24,183-byte P3-3 prefix, 34,388-byte P3-5 prefix, 44,492-byte P3-6 prefix,
44,628-byte P3-7a prefix and 72,782-byte P3-7b prefix are byte-identical at
`7fc81f1`; sha256 chain: 412 rows `2B97AB04...3F53ECB` -> P3-7b
`992BEB09BF98C941F58E01ABBBA66464E2F9C5B8273AA17991C1BA6324882223` -> P3-8a
`4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9`):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `mode_cfg` | 118 | 413-530 | `svt_aom_sig_deriv_mode_decision_config_default` (`enc_mode_config.c:8981-9557`) + helpers: 105 tokens = tag + case + 42 inputs (encMode, sliceType, temporalLayerIndex, inputResolution, pictureQp, scClass5, hierarchicalLevels, transitionPresent, isHighestLayer, isRef, frameType, errorResilientMode, baseQIdx, refHpPercentage, refIntraPercentage, refSkipPercentage, coeffLvl, fastDecode, staticQp, encoderBitDepth, resizeMode, tune, extendedCrfQindexOffset, enableDlfFlag, mfmvEnabled, rcStatGenPassMode, seqQpMod, superBlockSize, tpl, enableInterintraCompound, refList0CountTry, refList1CountTry, r0Gen, r0Bp, frameSuperresEnabled, frameResizeEnabled, pictureSbWidth, pictureSbHeight, refL0Mfmv, refL1Mfmv, segmentationEnabled, allowIntrabc) + 61 outputs (rdoqLevel .. useAccuratePartCtx; layout comment `main_p3rd.c:2984-3014`); cases: 0-14 enc modes MR(-1)/M0..M13 at the base inter cell; 15-16 tl 0/1; 17 I-slice (KEY_FRAME, refHp 0, refIntra/Skip 100); 18 transition; 19-20 sc_class5 (20 also I/KF tl0); 21 highest layer; 22 non-ref (refIntra 40); 23 error-resilient; 24-29 inputResolution 0/1/3/4/5/6; 30-36 picture_qp 10/15/16/55/56/61/62; 37 I-slice qp 62; 38-40 extended-CRF 1/2/4 at qp 63; 41-43 tunes 3/3/2; 44-46 coeff_lvl 0/1/3; 47-48 fast_decode 1/2; 49-50 M9/M12 fast_decode 2; 51-59 seq_qp_mod bands (qp 40/44/46/47/57/61/61/61/62); 60 mfmv off; 61-63 r0 boundary (`r0Bp` 5; 40 at tl2; 8 at tl0); 64-66 ref-L0/L1 mfmv arms; 67 I-slice r0; 68 superres; 69 resize; 70-72 HP-MV thresholds (baseQIdx/refHp 150/60, 200/40, 128/50); 73-77 WM/hier; 78-83 depth-removal; 84-88 block-based depth refinement; 89-97 LPD1 (incl. sb128 and I-slice); 98-102 sc_class5 axes; 103-109 DLF axes (`enableDlfFlag` 2 at M12, 0, 1 with refSkip 30/80/10, fast_decode 2, highest layer); 110 ref-list pruning; 111 inter-intra/iic off; 112 intrabc (I-slice); 113-114 segmentation (M0/M5); 115-117 base M9/M10/M11 |
| `coeff_lvl` | 36 | 531-566 | `derive_intra_coeff_level` / `derive_inter_coeff_level` (`md_config_process.c:623-683`): 9 tokens = tag + case, isIntra, normMeDist, picAvgVariance, qp, inputResolution, coeffLvl, want; `want` is the enumerated bucket from the reference thresholds (`definitions.h:254-260` scaled 1.7/1.3/1.2 by resolution); all 36 rows satisfy refLvl == want; inter rows (21) normMeDist 100..18,000 at res 0/2/3/6 (two qp 0 rows, MAX(1,qp)=1), intra rows (15) picAvgVariance 700..6,000 at res 0..6 (three qp 20 rows at res 0) |
| `cfl_alpha` | 256 | 567-822 | `cfl_idx_to_alpha` (`intra_prediction.h:134-142`): 6 tokens = tag + case, jointSign, plane, alphaIdx, alphaQ3; all 8 joint signs x 2 planes x 16 alphabet indices; plane 0 (U) indices are `k << 4`, plane 1 (V) indices are `k`; the 33 distinct alpha values -16..16 incl 0 |
| `cfl_predict` | 126 | 823-948 | `svt_cfl_predict_lbd_c` (`cfl_c.c:26-41`): 11 tokens = tag + case, w, h, alphaQ3, inPlace, d00, d0w, dh0, dhw, dstHash; 9 chroma sizes (4x4, 8x8, 16x16, 8x4, 4x8, 16x8, 8x16, 16x4, 4x16) x 7 alphas {-16,-9,-1,0,1,5,16} x out-of-place/in-place; `pred_buf_q3` 32x32 pattern `((r*7 + c*13 + 5) % 31 - 15) * 48`; pred 16x16 stride 16 `90 + (r*5 + c*9 + 3) % 60`; dst prefilled 0xA5; 4 edge samples + FNV digest |
| `cfl_ac` | 7 | 949-955 | `svt_cfl_luma_subsampling_420_lbd_c` + `svt_subtract_average_c` (`intra_prediction.c:421-443`, `:451-477`): 10 tokens = tag + case, w, h, hashBefore, sumBefore, hashAfter, sumAfter, firstAfter, lastAfter; shapes 8x8, 16x8, 8x16, 16x16, 32x32, 32x16, 16x32; luma 32x32 stride 32 `96 + (r*11 + c*17 + 5) % 64`; FNV/sum over the `(w/2 x h/2)` chroma region at stride 32 |
| `cfl_ac_comp` | 7 | 956-962 | `compute_cfl_ac_components` (`product_coding_loop.c:3633-3676`): 10 tokens = tag + case, bsize, txDepth, yMask, hashCflTemp, hashQ3, sumQ3, firstQ3, lastQ3; Section 11 recon fixture; 32x32 d1 masks 0xF/0x5/0x0 (cases 0-2), 32x32 d0 0x1 (3), 64x64 d2 0x1/0x5 (4-5), 64x64 d0 0x1 (6) |
| `cfl_cost` | 33 | 963-995 | `av1_cost_calc_cfl` (`product_coding_loop.c:3327-3488`): 14 tokens = tag + case, bsize, leaf, alphaIdx, signs, checkDc, coeffBits, fullSsdRes, fullSsdPred, hashScratchU, hashScratchV, firstScratchU, lastScratchV; COMPONENT_CHROMA over the 32x32 DC fixture; all 8 joint signs at idx 0x00 (cases 0-7), 15 alpha magnitudes 0x11..0xFF with signs 7 (8-22), mixed pairs 0x53/0x4C/0x07/0x80/0xF1 (23-27), `check_dc=1` pair (28-29), leaves 1/2/3 (30-32) |
| `cfl_pick` | 6 | 996-1001 | `md_cfl_rd_pick_alpha` (`product_coding_loop.c:3500-3631`): 12 tokens = tag + case, bsize, leaf, itrTh, alphaIdx, signs, bestRd, nonCflBits, nonCflDist, hashScratchU, hashScratchV; leaves 0..3 at itr_th 1 and leaves 0/1 at itr_th 2; picks (alphaIdx 17, signs 3), (33, 6), (0, 6), (2, 6); itr_th 1 and 2 pick the same on leaves 0/1; `nonCflBits`/`nonCflDist` are the `check_dc=1` pair |
| `cfl_uvrate` | 20 | 1002-1021 | `svt_aom_get_intra_uv_fast_rate` (`rd_cost.c:476-530`, replayed by `l16_rdo::getIntraUvFastRate`): 12 tokens = tag + case, bsize, mode, uvMode, angleDelta, alphaIdx, signs, useAccurate, allowScreen, paletteKind, rate; bsize 32x32 (cases 0-15), 64x64 (16), 4x4 (17), 8x8 (18), 16x16 (19); directional/smooth/CFL uv modes; angle deltas -3..2; accurate-CFL 0/1; palette off (0) / y-only (1) / y+uv (2); `allow_screen_content_tools` 0/1 |

Sections 15-17 at `66765be` (`expected_p3rd.txt` 1,112 rows / 100,566 B;
P3-7b appended 154 rows at 413-566, P3-8a appended 455 rows at 567-1021,
P3-9a appended 91 rows at 1022-1112; the 91,495-byte P3-8a prefix is
byte-identical at `66765be`; sha256 chain: 1,021 rows `4656DB8B...282449C9`
-> P3-9a `001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A`):

| tag | rows | lines | content |
| --- | ---: | --- | --- |
| `part_ctx` | 10 | 1022-1031 | `update_part_neighs` (`product_coding_loop.c:10638-10650`): 8 tokens = tag + case, miRow, miCol, leftByte, topByte, leftOut, aboveOut; fixture ring `left[i] = i & 0x3F`, `top[i] = (i*3+1) & 0x3F` with the selected entry replaced, pre-state 0x55; cases (3,5,3,1), (0,0,0,0), (7,9,0xFF,2), (6,4,4,0xFF), (8,11,0xFF,0xFF), (1,2,1,4), (15,31,4,4), (2,14,5,5), (12,6,0,3), (10,20,2,0); valid contexts 0..5 and INVALID left / top / both |
| `part_rate` | 47 | 1032-1078 | `svt_aom_partition_rate_cost` (`rd_cost.c:1822-1867`): 11 tokens = tag + case, bsize, miRow, miCol, miRows, miCols, leftCtx, aboveCtx, p, rate; deterministic families `partition_fac_bits 200+ctx*31+p*7`, vert_alike `300+ctx*29+p*11`, horz_alike `400+ctx*37+p*13`, 128x128 vert_alike `500+ctx*41+p*17`, 128x128 horz_alike `600+ctx*43+p*19`; cases 0-19 in-bounds (bsize 8x8..128x128 x 4 (left,above) bit pairs with p = (bsl*4+lb*2+ab)%10), 20-43 bottom/right/both-out arms for 16..128 (p NONE/SPLIT), 44-46 <8x8 zero arm (4x4, 4x8, 8x4) |
| `part_depth` | 34 | 1079-1112 | `test_depth` (`product_coding_loop.c:10788-10933`): 61 tokens = tag + 40 inputs (case, bsize, mi_row, mi_col, mi_rows, mi_cols, mds_idx, tot_shapes, shapes[8], is_child, split_flag, lam8, lam10, hbd_md, bit_depth, bypass, pd_pass, params_status, allintra, rtc, slice_type, parent_valid, parent_cost, parent_part, left_ctx, above_ctx, redundant_blk, copied_neigh, seed, enc_base, enc_step, redundant_ret, mdrecon_flags) + 20 outputs (do_md_recon, return, partition, rdc valid/cost, params_status, copied_neigh_arrays, sig arm, sig count, FNV-1a 64 call / encode / 48-block cost digests, tested mask, 7 counters at row[53..59]); child cost `enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11 + seed*13) % 11)`; covers shape accumulation, parent early exit, row 30 tie (parent 2,117 == SQ RD cost 1,117+1,000; HORZ kept), row 31 mid-shape break (tested 0x30, nsi 0 only updated), bottom/right/corner bounds, H4/V4 quarter_step, 128x128 offsets, reset arms, I_SLICE gate, is_child, redundant gate, save/restore copies, 8/10-bit lambda fold, hbd_md 0 fold, rows 32/33 lambda-threshold pair |

Section 18 at `016b5d7` (`expected_p3rd.txt` 1,154 rows / 118,071 B; P3-9b
appended 42 `part_tree` rows at 1113-1154; the 100,578-byte `8a5fcc3` file
is a byte-identical prefix; sha256 chain: 1,112 rows / 100,578 B
`93F41E0E...1530CA8` -> P3-9b
`E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`):

`part_tree` layout: 142 values + tag = 143 tokens. Inputs 0..78: case,
root_bsize, root_mi_row, root_mi_col, mi_rows, mi_cols, root_tot,
root_shapes[8], child_tot, child_shapes[8], leaf_tot, leaf_shapes[8],
root_split, child_split, lam8, lam10, hbd_md, bit_depth, bypass, pd_pass,
allintra, rtc, slice_type, use_accurate_part_ctx, parent_cost_bias,
split_cost_th, early_exit_th, skip_sub_enabled, skip_sub_max_size,
skip_sub_quad_dev_th, skip_sub_coeff_perc, rec_dist[4], nsq_split_cost_th,
rate_th_offset_lte16, H_vs_V_split_rate_th, non_HV_split_rate_th,
lower_depth_split_cost_th, component_multiple_th, max_part0_to_part1_dev,
sq_weight, hv_weight, sub_depth_block_lvl, nsq_psq_txs_enabled, hv_to_sq_th,
h_to_v_th, min_nz_h, min_nz_v, copied_neigh_init, redundant_blk,
redundant_ret, seed, enc_base, enc_step, depth_bias, mdrecon_flags.
Outputs 79..141: do_md_recon, ret, root_partition, root_rdc_valid,
root_rdc_cost, node_part[21] (84-104), node_cost[21] (105-125),
node_valid_mask (bit i = node i valid), tested_digest, cost_digest,
call_digest, encode_digest (FNV-1a 64), copied_neigh_arrays, params_status,
sig_arm, counters[8] (init, encode, skip, faster, redundant, update, copy,
sig). Fixture (mirrored in `test_p3_9b_partition_tree.cpp`): the flat tree
is root node 0 at `(root_mi_row, root_mi_col)`; children nodes 1..4 at
`root + ((i>>1)*step0, (i&1)*step0)`; grandchildren nodes 5..20 under child
`1+i` at `+((j>>1)*step1, (j&1)*step1)`, where `step0 = mi_size_wide[root]/
2`, `step1 = mi_size_wide[child]/2`; `mds_idx = node * 32`; per-node
`block_data`/`tested_blk`. Child cost `enc_base + enc_step *
((blk_idx*3 + shape*5 + mi_row*7 + mi_col*11 + seed*13) % 11) + depth_bias
* depth`, clamped at 0 (`depth` 0 root / 1 children / 2 grandchildren);
the encode hook also fills `total_rate = (blk_idx*7 + shape*3 + seed*5) %
1000`, `full_dist = (blk_idx*11 + shape*5 + seed*3) % 5000`, `mode =
(blk_idx + shape + seed) % 13`, `block_has_coeff = (blk_idx + shape) & 1`,
`cnt_nz_coeff = (blk_idx*5 + shape*7 + 13) & 0xFF`. `leaf_partition_na`
ring `left[i] = i & 0x3F`, `top[i] = (i*3+1) & 0x3F`. Partition rate
tables are the `main_p3rd.c:300-308` fixtures. `pt_defaults`: root
64x64, `mi_rows = mi_cols = 64`, `tot_shapes = 1` (`PART_N`) at all three
levels, `lam8 = 1000`, `lam10 = 2000`, 8-bit, `use_accurate_part_ctx = 1`,
`parent_cost_bias = 1000`, `skip_sub_max_size = 64`, `sq_weight =
0xFFFFFFFF`, `min_nz_h/v = 0xFFFF`, `enc_base = 5000`, `enc_step = 10`,
`depth_bias = 0`. Root partition values: 0 = `PARTITION_NONE`, 1 =
`PARTITION_HORZ`, 3 = `PARTITION_SPLIT`.

| case | rows | config | measured outputs (root partition / cost; counters) |
| ---: | ---: | --- | --- |
| 0 | 1113 | parent vs split, children cost more | parent N 6,117; enc 8, skip 4, faster 4, upd 4, copy 2 |
| 1 | 1114 | `depth_bias -5000`, split wins; `array_update_part = split[3]` | split 4,802; enc 20, upd 10, copy 6 |
| 2 | 1115 | `child_split = 1` (grandchildren); `split[3]` itself SPLIT | split 4,802; enc 21, upd 12, copy 9 |
| 3 | 1116 | mi 8x8: only quadrant 0 in bounds (`last_quad_valid` false) | split 955; enc 5, upd 3, copy 2 |
| 4 | 1117 | mi 8x64: quadrants 0,1 in bounds | split 3,151; enc 10, upd 6, copy 4 |
| 5 | 1118 | mi 64x8: quadrants 0,2 in bounds | split 3,534; enc 11, upd 6, copy 4 |
| 6 | 1119 | `parent_cost_bias 900`, near-tie (`depth_bias -4700`) | parent N 6,117 (900*6117 <= 6058*1000) |
| 7 | 1120 | `parent_cost_bias 1100`, same near-tie | split 6,018 (1100*6117 > 6058*1000) |
| 8 | 1121 | `use_accurate_part_ctx 0`, split rate `*= 2` | parent N 6,117; enc 21 |
| 9 | 1122 | `use_accurate_part_ctx 1` | split 5,218; enc 21 |
| 10 | 1123 | `split_cost_th 150`: early exit at `i == 0` | parent N 6,117; enc 3, upd 1 |
| 11 | 1124 | `early_exit_th 150`: quadrant 0 runs, exit at `i == 1` | parent N 6,117; enc 8, upd 4 |
| 12 | 1125 | `skip_sub` enabled, flat `rec_dist`, low coeff: `eval_sub_depth_skip_cond1` true -> split_flag cleared | parent N 6,117; enc 3, upd 1 |
| 13 | 1126 | same but high quadrant deviation (0/1000/0/1000) | split 4,802; enc 20 |
| 14 | 1127 | `skip_sub_max_size 32` < root 64: gate off | split 4,802; enc 20 |
| 15 | 1128 | `nsq_split_cost_th 200` skips H and V | parent N 6,117; enc 1 (only N) |
| 16 | 1129 | `H_vs_V_split_rate_th 100` skips V | parent N 6,117; enc 2 (H tested) |
| 17 | 1130 | `H_vs_V_split_rate_th 102` skips H and V | parent N 6,117; enc 1 |
| 18 | 1131 | `non_HV_split_rate_th 100` skips HA | parent N 6,117; enc 1 |
| 19 | 1132 | `lower_depth_split_cost_th 2500` with root `split_flag = 1` skips H; invalid children make `testSplitPartition` false -> multiple on root | parent N 6,117; enc 1, upd 1 |
| 20 | 1133 | `component_multiple_th 10`, seed 7 | parent N 6,117; enc 1 |
| 21 | 1134 | `max_part0_to_part1_dev 100`, flat rec_dist | parent N 6,147; enc 1 |
| 22 | 1135 | same, asymmetric rec_dist (0/1000/0/0) | parent N 6,147; enc 3 (H0+H1), upd 2 |
| 23 | 1136 | `{V,H,N,HA}` order, `sq_weight 50` | parent N 6,117; enc 5, upd 3, copy 3 (HA skipped) |
| 24 | 1137 | `{V,H,N,HA}`, `sq_weight 100000`, `hv_weight 90` | parent N 6,117; enc 5, upd 3, copy 3 |
| 25 | 1138 | `nsq_psq_txs` on, `min_nz 1/1`, `h_to_v_th 10` | parent N 6,117; enc 1 (H skipped) |
| 26 | 1139 | `h_to_v_th 50` | parent N 6,117; enc 2 (H tested) |
| 27 | 1140 | `min_nz 10/10`, `hv_to_sq_th 50` | parent N 6,117; enc 1 (H skipped) |
| 28 | 1141 | `{H,V,N}` order, `split_flag = 1`, `depth_bias -5000`: save at H nsi=0, V restore, pick_partition restore | split 4,802; enc 22, upd 12, copy 10 |
| 29 | 1142 | `copied_neigh_init = 1`, `split_flag = 0`: three test_depth restores, no pick_partition restore | parent N 6,117; enc 3, copy 3 |
| 30 | 1143 | 10-bit-at-MDS3 (`bypass 1`, bit_depth 10, pd_pass 1, `mdrecon_flags 3`): `full_lambda = lam10` | do_md_recon 1; split 9,473; enc 18, upd 8, copy 6 |
| 31 | 1144 | same, bit_depth 8: `full_lambda = lam8` | do_md_recon 1; split 4,802; enc 20, upd 10, copy 6 |
| 32 | 1145 | root `tot_shapes = 0` (root rdc invalid), split wins, `array_update_part = split[3]` | split 4,802; enc 17, upd 10 |
| 33 | 1146 | child `tot_shapes = 0`: `testSplitPartition` false at i=0, root rdc valid -> multiple on root | parent N 6,117; enc 3, upd 1 |
| 34 | 1147 | root `split_flag = 0`, index 0 < 3 -> multiple on root | parent N 6,117; enc 3, upd 1 |
| 35 | 1148 | `redundant_blk 1`, `redundant_ret 1`: encode skipped for every block | parent N 1,117 (N0 block cost 0 + 1,117 rate cost); enc 0, red 2, upd 1 |
| 36 | 1149 | `redundant_blk 1`, `redundant_ret 0`: encode runs | parent N 6,117; enc 2, red 2, upd 1 |
| 37 | 1150 | `{V,H,N,HA}`, `sq_weight 300`, `hv_weight 100000`: HA tested | parent N 6,117; enc 6, upd 3, copy 4 |
| 38 | 1151 | `{V,H,N,H4}`, `sq_weight 50`: H4 conservative offset (+5) and skip | parent N 6,117; enc 5, upd 3, copy 3 |
| 39 | 1152 | bottom-boundary H-only: `shape_block_cnt` 2 -> 1, only H0 tested | PARTITION_HORZ 6,346; enc 1, upd 1 (not 2) |
| 40 | 1153 | root origin (64,0) `mi_row == mi_rows`: boundary arm tests H only, out-of-bounds guard returns false | PARTITION_HORZ 6,316; enc 1, upd 1 |
| 41 | 1154 | root origin (8,8): `updatePartNeighs` reads `left[8]=8`, `top[8]=25` -> 64x64 bsl 3, ctx 15 | parent N 6,309 (block 5,010 + rate cost 1,299 at ctx 15 / rate 665; without the read ctx 12 -> 6,127); enc 3 |

Section 19 and the P3-10 re-baseline at `8a5fcc3` (`expected_rdo.txt` 6,615
lines / 672,981 B; `expected_p3rd.txt` 1,112 rows / 100,578 B). Section 19
is a `main_rdo.c` generator section with no in-band marker; its rows are the
29 `dtrace9` rows at lines 6,587-6,615. They are MEASURED PORT PINS: the
compiled-SVT G2 extract has no `full_loop_core` / `product_full_mode_decision`,
so the port driver's full-RD outcomes are recorded here and replayed by
`src/l6_pipeline/tests/p3_10_dtrace9.h` (`DT9_CHECK`) inside the l6
P2-10/11/13/14a/14b/15_ifs/15_ii tests. `P3_DTRACE9_DUMP=1` re-dumps the rows
from the live driver.

`dtrace9` layout: `dtrace9 case tag leaf nc lambda chosen fastChosen fullCost
totalRate fullDist skip txDepth txTypeY txTypeUv hasCoeff cntNz reconY
reconU reconV eobY[16] eobU[4] eobV[4] qdcY[16] qdcU[4] qdcV[4]
candFullCost[nc] candFastCost[nc]`; 68 fixed tokens + 2*nc = 70 / 72 / 74 /
76 / 80 tokens for nc 1 / 2 / 3 / 4 / 6 (72 for nc 2). `reconY/U/V` are
16-hex 62-bit FNV-1a digests. `lambda` is 33,847 on every row; all `txTypeY`
and `txTypeUv` are 0 (DCT_DCT); `txDepth` is 0 or 1; `skip` 1 marks the 11
zero-residual rows (cases 1, 2, 5, 6, 10, 11, 14, 15, 16, 21, 22).
`chosen` differs from `fastChosen` only on cases 27 and 28 (F2 BL/BR: full-RD
chosen 1 NEWMV vs fast argmin 0 NEARESTMV); case 25 (F2 TL) is 3 / 3; case 0
(A) is 1 / 1. Cases: 0 A; 1-4 B; 5-8 D; 9-12 D2; 13-16 E; 17-20 E2; 21-24 F1;
25-28 F2.

| case | tag | leaf | nc | chosen (fast) | fullCost | totalRate | fullDist | skip | txDepth | hasCoeff | cntNz |
| ---: | --- | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | A | 0 | 2 | 1 (1) | 96060958 | 54982 | 722080 | 0 | 0 | 0 | 1 |
| 1 | B | 0 | 2 | 1 (1) | 3853615 | 9376 | 25264 | 1 | 0 | 0 | 0 |
| 2 | B | 1 | 1 | 0 (0) | 4633906 | 3273 | 34512 | 1 | 0 | 0 | 0 |
| 3 | B | 2 | 2 | 1 (1) | 26112312 | 47311 | 179568 | 0 | 0 | 0 | 1 |
| 4 | B | 3 | 2 | 1 (1) | 59185840 | 49919 | 436608 | 0 | 1 | 0 | 1 |
| 5 | D | 0 | 2 | 1 (1) | 3853615 | 9376 | 25264 | 1 | 0 | 0 | 0 |
| 6 | D | 1 | 2 | 0 (0) | 4645474 | 3448 | 34512 | 1 | 0 | 0 | 0 |
| 7 | D | 2 | 4 | 3 (3) | 26405214 | 55893 | 177424 | 0 | 1 | 0 | 1 |
| 8 | D | 3 | 4 | 3 (3) | 69198586 | 105529 | 486112 | 0 | 1 | 0 | 1 |
| 9 | D2 | 0 | 2 | 1 (1) | 25461702 | 142615 | 125264 | 0 | 1 | 0 | 1 |
| 10 | D2 | 1 | 6 | 4 (4) | 6038592 | 9961 | 42032 | 1 | 0 | 0 | 0 |
| 11 | D2 | 2 | 6 | 1 (1) | 1622028 | 4895 | 10144 | 1 | 0 | 0 | 0 |
| 12 | D2 | 3 | 6 | 5 (5) | 28000829 | 165782 | 133136 | 0 | 1 | 0 | 1 |
| 13 | E | 0 | 3 | 2 (2) | 399226140 | 73597 | 3080944 | 0 | 1 | 0 | 1 |
| 14 | E | 1 | 2 | 0 (0) | 655998313 | 3026 | 5123424 | 1 | 0 | 0 | 0 |
| 15 | E | 2 | 2 | 0 (0) | 492854633 | 3026 | 3848864 | 1 | 0 | 0 | 0 |
| 16 | E | 3 | 2 | 0 (0) | 353333054 | 3188 | 2758768 | 1 | 0 | 0 | 0 |
| 17 | E2 | 0 | 3 | 2 (2) | 224202690 | 215650 | 1640208 | 0 | 1 | 0 | 1 |
| 18 | E2 | 1 | 3 | 2 (2) | 362496398 | 238706 | 2708720 | 0 | 1 | 0 | 1 |
| 19 | E2 | 2 | 3 | 2 (2) | 234494541 | 241621 | 1707200 | 0 | 1 | 0 | 1 |
| 20 | E2 | 3 | 3 | 2 (2) | 191234175 | 206204 | 1387520 | 0 | 1 | 0 | 1 |
| 21 | F1 | 0 | 2 | 1 (1) | 2637365 | 10867 | 14992 | 1 | 0 | 0 | 0 |
| 22 | F1 | 1 | 1 | 0 (0) | 2750743 | 3412 | 19728 | 1 | 0 | 0 | 0 |
| 23 | F1 | 2 | 2 | 1 (1) | 26154269 | 47450 | 179824 | 0 | 0 | 0 | 1 |
| 24 | F1 | 3 | 2 | 1 (1) | 58922645 | 50058 | 434480 | 0 | 1 | 0 | 1 |
| 25 | F2 | 0 | 4 | 3 (3) | 4711286 | 26811 | 22960 | 0 | 0 | 0 | 1 |
| 26 | F2 | 1 | 2 | 1 (1) | 20241195 | 146702 | 82368 | 0 | 1 | 0 | 1 |
| 27 | F2 | 2 | 2 | 1 (0) | 27067778 | 157585 | 130080 | 0 | 0 | 0 | 1 |
| 28 | F2 | 3 | 2 | 1 (0) | 44880122 | 201373 | 246624 | 0 | 1 | 0 | 1 |

NOTE: this table is the P3-10 state at `8a5fcc3`; at P4-3c `6f7fde0` the
recon-parity fix re-baselined 21 of the 29 Section-19 rows (row 0 A and 20
recon-hash rows; net 0 lines). Row 0 A: Y `33a7bc95...` -> `0e64a5af...`,
`fullDist` 722,080 -> 680,224, `fullCost` 96,060,958 -> 90,703,390,
candidate fullCosts 396,358,941 -> 366,837,406 and 96,060,958 -> 90,703,390;
unchanged chosen/rate/skip/txDepth/eob/cntNz fields. B leaf1 (case 2, row
6,589): Y `1e385727...` -> `32ac8378...`, U `009f2ae6...` -> `375ab3d8...`;
B leaf3 (case 4, row 6,591): Y `3ea422a9...` -> `14055692...`; D 6-8; D2
9/10/12; E 13-16; E2 17-20; F1 22/24; F2 26/28. The old values in the table
above stay as P3-10 history; full ledger in the P4-3c section below and the
`6f7fde0` count notes.

`dtrace8` row 3 at line 6,586 (artifact F2 BR), old and new rows in full:

```
old: dtrace8 3 33847 2 -1834992 -2097128 146532 84 2 2 692 688 0 0 0 2 0 0 0 0 0 0 13 1 -1 -262118 0 0 0 0 0 0 0 0 0 1986816 16 1 -1 -1834992 -262118 0 0 0 0 0 0 0 0 2530496 0 254376308 324473532
new: dtrace8 3 33847 2 -1834992 -2097128 146314 84 3 2 688 688 4 0 0 2 0 0 0 0 0 0 13 1 -1 -393180 0 0 0 0 0 0 0 0 0 1984624 16 1 -1 -1834992 -1834992 1 0 0 0 0 0 0 0 2530496 0 254095732 324089713
```

Changed fields (row layout in `main_rdo.c:2673-2678`): meSad 146,532 ->
146,314; refMvCount 2 -> 3; weights `{692,688,0,0}` -> `{688,688,4,0}`;
cand 0 (NEARESTMV) mv0 -262,118 -> -393,180 (`(26,-4)` -> `(36,-6)`, TR's
chosen NEWMV now feeding BR's AMVP stack) and lumaDist 1,986,816 -> 1,984,624;
cand 1 (NEWMV) pred0 -262,118 -> -1,834,992 (`(16,-28)`), drl 0 -> 1;
fast costs 254,376,308 / 324,473,532 -> 254,095,732 / 324,089,713; fast
argmin stays 0 while the full-RD leaf winner is 1 (dtrace9 case 28). The
other three `dtrace8` rows (0..2) are byte-identical. The `main_rdo.c`
fixture comments and `dt8_emit` call at `:2801` were updated accordingly.

`expected_p3rd.txt` P3-10 re-baseline ledger (rows 1-based; changed token
indices 1-based and inclusive of the tag; `above`/`left` are the row's
txfm-context output columns):

| row | tag case | changed tokens | old -> new |
| ---: | --- | --- | --- |
| 1 | `fc_txsz` 0 | 19, 35 | 0 -> 4 (`above[2]`, `left[2]`) |
| 14 | `fc_txsz` 13 | 18, 19, 34, 35 | 4 -> 8 |
| 15 | `fc_txsz` 14 | 36, 37 | 0 -> 16 (`left[3..4]`) |
| 22 | `fc_txsz_wrap` 1 | 23-30, 39-46 | -> 64 (16 tokens) |
| 23 | `fc_txsz_wrap` 2 | 23-28, 30, 39-46 | -> 32 (15 tokens) |
| 25 | `fc_txsz_wrap` 4 | 19-22, 35-38 | -> 32 (`above[4..7]`, `left[4..7]`) |
| 26 | `fc_txsz_wrap` 5 | 16, 32 | 52 -> 8, 4 -> 8 |
| 27 | `fc_txsz_wrap` 6 | 15, 16, 31, 32 | -> 8 (`above[0..1]`, `left[0..1]`) |
| 28 | `fc_txsz_wrap` 7 | 17, 18, 33, 34 | -> 16 (`above[2..3]`, `left[2..3]`) |
| 29 | `fc_txsz_wrap` 8 | 17, 18, 33, 34 | -> 8 (`above[2..3]`, `left[2..3]`) |
| 30 | `fc_txsz_wrap` 9 | 23-30, 39-46 | -> 64 (16 tokens) |
| 40 | `fc_full` 7 | 51-82 | -> 64 (`aboveOut[16]`, `leftOut[16]`; 32 tokens) |
| 41 | `fc_full` 8 | 51-58, 67-74 | -> 32 (16 tokens) |
| 42 | `fc_full` 9 | 51-58, 67-74 | -> 32 (16 tokens) |
| 43 | `fc_full` 10 | 51-82 | -> 64 (32 tokens) |
| 44 | `fc_full` 11 | 55-58, 71-74 | -> 32 (`aboveOut[4..7]`, `leftOut[4..7]`) |
| 45 | `fc_full` 12 | 55-58, 71-74 | -> 16 (`aboveOut[4..7]`, `leftOut[4..7]`) |
| 46 | `fc_full` 13 | 59-66, 75-82 | -> 64 (`aboveOut[8..15]`, `leftOut[8..15]`) |
| 53 | `fc_full` 20 | 51-58, 67-74 | -> 32 (16 tokens) |
| 386 | `full_tx` 4 | 53-60, 61-68 | -> 32 (`aboveTxfm[8]`, `leftTxfm[8]`) |
| 387 | `full_tx` 5 | 53-60, 61-68 | -> 32 (`aboveTxfm[8]`, `leftTxfm[8]`) |

Every changed token is a txfm-context output entry; `bits`, `fullCost`,
`totalRate`, `fullDist`, eob, quant and tx-depth columns are unchanged in all
21 rows, which is the expected footprint of the n8 `>> 2` MI-width fix
(`n8_w/n8_h` double from `bwidth/bheight >> 3` to `>> 2`, so `set_txfm_ctxs`
writes the larger MI-extent context entries). The P3-9a plan predicted
`fc_txsz` / `fc_txsz_wrap` / `full_tx` rows 4, 5 to move; measured, `full_tx`
4, 5 moved, while `fc_txsz` rows 1, 14, 15 and `fc_txsz_wrap` rows 22, 23,
25-30 moved and `fc_txsz` / `fc_txsz_wrap` rows 4, 5 did not. `expected_p3rd.txt`
byte size +12 B; sha256
`93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8`
(old `001F1E0D...41B42A`). `golden_p3rd` re-run live at the docs pass:
100,578 B / same sha256 / diff 0.

P3-1 RED / GREEN / mutations (`6bbd2f3`):

| item | evidence |
| --- | --- |
| RED | `test_p3_1_full_cost.cpp(22,10): error C1083: Cannot open include file: 'rd_cost.h': No such file or directory [av1_l16_rdo_tests.vcxproj]` (test added to `src/l16_rdo/CMakeLists.txt` with `rd_cost.{h,cpp}` absent) |
| GREEN | P3-1 7/7 cases / 8,338 assertions; l16_rdo 370/370 / 7,074,686; ctest 20/20 @ 380.17 s |
| M1 | txsizeToBsize identity -> 4 passed / 3 failed; first `above[i]` (:117) |
| M2 | txfmPartitionContext `19-1-max` -> 2/5; first `bits` (:114) |
| M3 | skip tie `<` -> `<=` -> 6/1; `totalRate` (:266) |
| M4 | skip_mode tie `<=` -> `<` -> 6/1; `transformType[0]` (:274) |
| M5 | non-skip tx bits with skip=1 -> 6/1; `fullCost` (:265) |
| M6 | costSelectedTxSize depth=0 -> 3/4; first `bits` (:114) |
| M7 | write_txfm_partition always 1 -> 5/2; first `bits` (:114) |
| M8 | RDCOST drops +256 -> 5/2; `fullCost` (:265) |
| M9 | fullCostPd0 partition [0][1] -> 6/1; pd0 `fullCost` (:302) |
| M10 | skip adoption keeps txDepth -> 6/1; `txDepth` (:273) |
| M11 | set_txfm_ctxs skip flag 0 -> 5/2; `aboveCtx` (:172) |

P3-2 RED / GREEN / mutations (`8ffa80f`):

| item | evidence |
| --- | --- |
| RED | `test_p3_2_rd_dist.cpp(19,10): error C1083: Cannot open include file: 'rd_dist.h': No such file or directory [av1_l6_pipeline_tests.vcxproj]` |
| GREEN | P3-2 2/2 cases / 106 assertions; l6_pipeline 388/388 / 555,136; l16_rdo P3-1 7/7 / 8,339; ctest 20/20 @ 382.98 s |
| M1 | quadrantSize `>>1` -> `>>2` -> 2 failed / 51 failed asserts; `d[q]` (:104) |
| M2 | quadrant index transposed -> 2/28; `d[q]` |
| M3 | uvMode `<=1` -> `<=2` -> 2/8; `d[q]` |
| M4 | quadrantSize `>4` -> `>=4` -> 2/8; `d[q]` |
| M5 | luma src stride +1 -> 2/27; `d[q]` |
| M6 | chroma c offset `*quadrantSize` -> 1/8; `d[q]` |
| M7 | hasUv gate removed -> 2/16; `d[q]` |
| M8 | chroma area `*quadrantSize` -> 1/28; `d[q]` |
| M9 | luma height `quadrantSize>>1` -> 1/48; `d[q]` |
| M10 | V plane reads srcU -> 1/28; `d[q]` |

P3-2b RED / GREEN / mutations (`e65830b`):

| item | evidence |
| --- | --- |
| RED (compile) | port API absent: `test_p3_2b_txb.cpp(179,14): error C2065: 'kMaxTxSquare': undeclared identifier`; `(187,1): error C4430: missing type specifier - int assumed`; `(187,16): error C2146: syntax error: missing ';' before identifier 'makeCtx'` |
| RED (stub) | stub bodies zeroing the outputs: first row `P3-2b txbEstimateCoeffBits replays the compiled-SVT txb rows`; `test_p3_2b_txb.cpp(276): ERROR: CHECK( out.y == (std::uint64_t)r[22] )` `0 == 12226`; `(277)` `0 == 240`; `(278)` `0 == 575` |
| GREEN | P3-2b 6/6 cases / 875 assertions; l6_pipeline 394/394 / 556,011; l16_rdo 370/370 / 7,076,629; ctest 20/20 @ 377.99 s |
| M1 | pd0 drop subres shift -> 5/6; `7750 == 15500` |
| M2 | pd0 reduced flag from ctx -> 5/6; `114036 == 117898` |
| M3 | full drop luma shift -> 5/6; `11800 == 23600` |
| M4 | cb uses yOrigin -> 3/6; `5488 == 10128` |
| M5 | cr uses uBuffer -> 3/6; `13741 == 12717` |
| M6 | CHROMA_CB also writes Cr -> 5/6; `38509 == 6510615556690126245` |
| M7 | CHROMA also writes luma -> 5/6; `6567836 == 6510615556690126245` |
| M8 | luma tx type forced DCT_DCT -> 3/6; `25024 == 23600` |
| M9 | allowUpdateCdf forced 0 -> 5/6; `11859 == 0` (`txb_upd` hash) |
| M10 | full reduced flag false -> 4/6; `14060 == 12226` |
| M11 | cb skip ctx +1 -> 3/6; `371 == 240` |
| M12 | dcSign ctx forced 0 -> 3/6; `19368 == 19504` |
| M13 | cr uses cb skip ctx -> 3/6; `240 == 575` |
| M14 | rate loop back to 4 tables -> 2/6; `1821 == 4730` |
| M15 | br-cdf clamp removed -> 3/6; `4536 == 4730` |
| M16 | one-eob arm gated eob>2 -> 4/6; `25544 == 23600` |

P3-3 RED / GREEN / mutations (`ecbf2b6`):

| item | evidence |
| --- | --- |
| RED (compile) | port API absent: `test_p3_3_ctxgen.cpp(54,6): error C2182: 'fillBlock': this use of 'void' is not valid`; `(54,16): error C2065: 'InterBlockMi': undeclared identifier`; `(78,9): error C2065: 'InterBlockMi': undeclared identifier` |
| RED (stub) | stub body: first row `P3-3 ctxgen rows replay product_coding_loop_init_fast_loop`; `test_p3_3_ctxgen.cpp(125): ERROR: CHECK( st.context.intraLumaTopCtx == static_cast<std::uint8_t>(r[28]) )` `81 == 0`; `intraLumaLeftCtx` `82 == 0`; `isInterCtx` `83 == 0`; `skipModeCtx` `84 == 0`; `skipCoeffCtx` `85 == 0` |
| GREEN | P3-3 2/2 cases / 401 assertions; l6_pipeline 396/396 / 556,413; l16_rdo 370/370 / 7,076,630; ctest 20/20 @ 375.64 s |
| M1 | wrapper keeps blkTxDepth -> 1/2; `2 == 0` |
| M2 | wrapper keeps txDepth -> 1/2; `2 == 0` |
| M3 | kf-Y gate dropped -> 1/2; `0 == 81` |
| M4 | kf-Y outputs swapped -> 1/2; `0 == 4` |
| M5 | shut_fast_rate gate dropped -> 1/2; `0 == 83` |
| M6 | skipModeCtx not written -> 1/2; `84 == 0` |
| M7 | isInterCtx not written -> 1/2; `83 == 0` |
| M8 | skipCoeff uses skipMode ctx -> 1/2; `0 == 1` |
| M9 | allowIntrabc gate dropped -> 1/2; `80 == 0` |
| M10 | approx gate < 3 -> 1/2; `0 == 80` |
| M11 | collect slice gate inverted -> 1/2; `0 == 80` |
| M12 | update=0 yields skipCoeff 1 -> 1/2; `1 == 0` |
| M13 | skip ctx reads skipMode -> 1/2; `0 == 1` |
| M14 | skipMode ctx reads skip -> 1/2; `1 == 0` |
| M15 | both-intra ctx 2 not 3 -> 1/2; `2 == 3` |
| M16 | one-edge factor 1 not 2 -> 1/2; `1 == 2` |
| M17 | collect drops above second ref -> 1/2; `0 == 1` |
| M18 | intra_mode_context[3] 2 not 3 -> 1/2; `2 == 3` |
| M19 | kf-Y ignores left availability -> 1/2; `0 == 4` |
| M20 | kf-Y top reads mi[-1] -> 1/2; `4 == 1` |
| M21 | collect drops left second ref -> 1/2; `0 == 1` |

P3-4 RED / GREEN / mutations (`2ef76a3`):

| item | evidence |
| --- | --- |
| RED (compile) | first build of `test_p3_4_full_loop.cpp` against the pre-port tree: `error C2039: 'bindRealFullLoopLeaves': is not a member of 'pipeline::mdc'`; `error C3861: 'fullLoopCore': identifier not found`; `error C2039: 'fullLoopCore': is not a member of 'pipeline::mdc'` |
| RED (first run after the port) | 3 of 8 cases / 28 of 401 assertions failed: missing `coeffRateEstLvl = 1` in the replay fixture (oracle 1439241 == port 444428 on `fl_loop` total_rate); chroma residual stride bug in the test's independent composition (`eob_u 84 == 85`, `eob_v 113 == 73`, `full_dist 6342944 == 12188320`), all fixed in the test fixture |
| GREEN | P3-4 8 cases / 401 assertions; l6_pipeline 406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 376.34 s |
| M1 | recon_luma rec origin +1 -> 5 failed (digest) |
| M2 | recon `is_inter=false` -> 1 failed (64x64 depth-2 digest; survived until the `tx_org` init fix) |
| M3 | perform tx-skip branch negated -> 3 cases / 111 failed |
| M4 | `fullLoopCore` inter residual negated -> 3 cases / 57 failed |
| M5 | chroma gate off -> 3 cases / 105 failed |
| M6 | `v_has_coeff` inverted -> 2 cases / 11 failed |
| M7 | `full_lambda + 1` -> 2 cases / 13 failed |
| M8 | `tx_type` DCT_ADST -> 3 cases / 52 failed |
| M9 | spatial shift 4 -> 3 -> 3 cases / 31 failed |
| M10 | `skipModeCtx = 0` -> 2 cases / 4 failed |
| M11 | `skipCoeffCtx = (ctx+1)%3` -> 1 case / 24 failed |

P3-5 RED / GREEN / mutations (`5d2778d`):

| item | evidence |
| --- | --- |
| RED (intermediate builds) | the port and oracle were written together; intermediate port compile errors: `C2039 'isInterSinglerefMode': is not a member of 'pipeline::l16_rdo'` (a forward declaration inside `namespace pipeline` shadowed `::l16_rdo`); `C2039 'cost'/'full_dist': is not a member of 'cl::ClBlk'`; `C2039 'drl_index': is not a member of 'MdCand'`; `C2065 'INTRA_MODES': undeclared identifier` |
| RED (first complete build) | none separately: the replay passed its first complete build (2 cases / 1,325 assertions) -> per the first-build-pass rule the slice is proven discriminating by the 24/24 mutation sweep below |
| GREEN | P3-5 2 cases / 1,325 assertions; l6_pipeline 406/406 / 558,139; l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 388.93 s |
| M1 | tie strict `<` -> `<=` -> 6 failed |
| M2 | `lowestCost` init 0 -> 20 |
| M3 | unipred bias neutralized -> 7 |
| M4 | `isNoiseLevel` gate dropped -> 7 |
| M5 | `stage3TotalCount > 100` -> 20 |
| M6 | fixed_partition cost gate removed -> 2 |
| M7 | `fullSbLambdaMd[0] + 1` -> 3 |
| M8 | drl `ref_mv_count >` -> `>=` -> 1 |
| M9 | drl_near loop `idx<3` -> `idx<2` -> 1 |
| M10 | `have_nearmv` always true -> 7 |
| M11 | NEWMV drl_ctx gate off -> 3 |
| M12 | `inter_mode_ctx` zeroed -> 5 |
| M13 | wm GLOBALMV arm dropped -> 14 |
| M14 | wm copy crosses lists -> 14 |
| M15 | second-ref predmv dropped -> 1 |
| M16 | `predmv[0]` from pred1 -> 7 |
| M17 | intra `skip_mode_allowed` clear removed -> 5 |
| M18 | skip_mode bf_y clear removed -> 4 |
| M19 | `skip = !block_has_coeff` -> 0 -> 4 |
| M20 | `tx_type_uv` from `tx_type[0]` -> 4 |
| M21 | `interp_filters` zeroed -> 1 |
| M22 | `skip_mode |=` inverted -> 12 |
| M23 | `av1DrlCtx >=` -> `>` -> 3 |
| M24 | `av1DrlCtx <` -> `<=` -> 2 |

P3-6 RED / GREEN / mutations (`27fa48a`):

| item | evidence |
| --- | --- |
| RED (link) | `cmake --build build --config Release --target av1_l6_pipeline_tests` failed at link: `error LNK2019: unresolved external symbol` for `pipeline::mdc::searchDctDctOnly` referenced from `test_p3_6_full_tx.obj`; `fatal error LNK1120: 1 unresolved externals` |
| port debug (captured, not the committed RED run) | full_tx case 3 failed 9 assertions (TX-domain per-TU distortion overwritten by `pictureFullDistortion32Single`'s set-to-zero contract + [0][1]/[0][0] DIST_CALC slot mix-up); then the 64x64 rows failed (negative `RIGHT_SIGNED_SHIFT` shift for TX_64X64); then the `initTxCandBf` residual plane copy used the element stride as bytes; 120 -> 41 -> 9 -> 0 failed assertions over the debugging passes |
| GREEN | P3-6 3 cases / 1,062 assertions (tx_dct_only 23, tx_start_end 39, full_tx 1,000); P3-4 8/8 / 417 (was 8/8 / 401 before the section-7 rewrite); l16_rdo 370/370 / 7,076,640; ctest 20/20 @ 376.92 s (first run 19/20: l16_rdo 369/370, stale `byTag.size() == 16` fixed 16 -> 19) |
| M1 | `getEndTxDepth` 8x8 -> 2 -> 1 failed; tx_start_end row 9 end |
| M2 | in-bounds check -> true -> 2 cases / 3 |
| M3 | inter sq/nsq class max swapped -> 2 / 8 |
| M4 | prev-depth `<` -> `>` -> 1 case / 222 failed, 24 rows |
| M5 | spatial per-TU `<< 4` applied to the accumulator -> 18 failed; rows 17,19 |
| M6 | `rightSignedShift` -> plain `>>` -> 9; row 18 |
| M7 | `updateTxCandBf` zeroes `eob_y` -> 26; 12 rows |
| M8 | quadrant `>` -> `<` -> 9; row 26 |
| M9 | lvl-0 coeff-bits base 3000 -> 4000 -> 4; rows 15,20 |
| M10 | mimic sq_size 8 -> 16 -> 5 |

P3-7a RED / GREEN / mutations (`964107d`):

| item | evidence |
| --- | --- |
| RED (first complete run) | the replay was written against the extracted oracle rows after wiring the extract + l7 defaults + bridge; 2 cases / 0 passed / 2 failed, 28 assertions / 15 passed / 13 failed - the `InterFc` hash and readable pins read garbage because the restored l7/bridge objects kept pre-split mtimes and MSBuild did not rebuild them against the new `InterFc` layout (fixed by touching those sources and rebuilding) |
| RED (bridge case crash) | `FATAL ERROR: test case CRASHED: SIGSEGV - Stack overflow` - the multi-MB `InterRateTables` (`MdRateEstimationContext`) on the stack; now heap-allocated |
| GREEN | P3-7 2 cases / 114 assertions; l6 P3* 25/25 / 4,305; l7 103/103 / 97,676; l16_rdo 370/370 / 7,076,640; ctest 20/20 @ 376.93 s |
| M1 | `initDefaultInterFrameContext` drops the tx_size memcpy -> 2 cases / 29 failed |
| M2 | txfm_partition memcpy half size -> 2 / 13 |
| M3 | bridge tx_size_cdf back to uniform rows -> 1 / 4 |
| M4 | bridge txfm_partition_cdf back to uniform rows -> 1 / 1 |
| M5 | one txfm default value off by 1 -> 1 / 2 |
| M6 | one tx_size default value off by 1 -> 1 / 2 |

P3-7b RED / GREEN / mutations (`fae3c5d`):

| item | evidence |
| --- | --- |
| RED (compile) | the replay `src/l16_rdo/tests/test_p3_7b_mode_cfg.cpp` was written against the new API; with `mode_config.{h,cpp}` at the pre-slice tree it fails `C2039: 'deriveIntraCoeffLevel': is not a member of 'l16_rdo::mode_config'`, `C2039: 'MdCfgPcs': is not a member`, `C3861: 'deriveInterCoeffLevel': identifier not found`, `C2737: 'got': const object must be initialized`, `LNK2019: unresolved external symbol` for `deriveMdCfgDefault` / `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` + `LNK1120: 3 unresolved externals` |
| RED (first complete build) | only the hand-written readable pins failed (4 assertions: coeff_lvl row arity and three guesses about the M3 cdf / M9 dlf rows); all 118 x 61 mode_cfg and 36 coeff_lvl rows replayed green |
| GREEN | P3-7b 4 cases / 7,656 assertions; l16_rdo 374/374 / 7,084,298; l6 411/411 / 559,337 (P3-2b filter 6/6 / 882); ctest 20/20 @ 375.93 s |
| M1 | rdoq ledger M10 -> M9 -> 7 failed |
| M2 | cdf update level base -> 1 -> 52 |
| M3 | hp-mv `<` -> `<=` -> 1 |
| M4 | wm hier<=3 base 1 -> 2 -> 1 |
| M5 | switchable drops the OBMC arm -> 28 |
| M6 | txt ladder M10 -> M9 -> 7 |
| M7 | lambda qp>=16 -> >=17 -> 1 |
| M8 | nsq_search qp -> 0 -> 9 |
| M9 | depth-removal M1 -> M0 -> 49 |
| M10 | IQ lambda +128 -> +127 -> 2 |
| M11 | inter coeff HIGH `>` -> `>=` -> 1 |
| M12 | pme_subpel always 1 -> 116 |
| M13 | dlf enable_dlf_flag=2 shift -3 -> -2 -> 1 |
| M14 | r0-modulation `<` -> `<=` -> 2 |
| M15 | mfmv drops the ref-L0 arm -> 1 |
| M16 | mfmv drops the ref-L1 arm -> 1 |

A first M5 variant (drop `!error_resilient_mode` from allow_warped_motion)
survived as an equivalent mutant (the wm block already zeroes wm_level on
error_resilient_mode) and was replaced by the switchable-OBMC mutation. Two
fixture adjustments were driven by the sweep: the r0 == r0_th boundary
(`r0=0.40` at tl2, case 62) and `enable_dlf_flag=2` at ENC_M12 (case 103;
-3 -> M9 vs -2 -> M10 crosses the DLF ladder).

P3-8a RED / GREEN / mutations (`7fc81f1`):

| item | evidence |
| --- | --- |
| RED (compile, md_cfl.cpp absent) | `error C1083: Cannot open source file: ...\md_cfl.cpp` |
| RED (compile, md_cfl.h absent) | `md_cfl.cpp(2,10): error C1083: Cannot open include file: 'md_cfl.h': No such file or directory` |
| RED (oracle cfl_ac_comp) | first complete build had cfl_alpha / cfl_predict / cfl_ac / cfl_uvrate green; `emit_cfl_ac_comp` read `fl.geom` before `fl_prep_luma_tx` rebuilt it, so case 4 (first 64x64 row) hashed case 3's 32x32 UV dims: got CflTemp hash `-2103029996871094193` vs expected `4600079969360507637`, q3 hash `-5417558148756555035` vs `4895362276147709641`; bw/bh/cw/ch reads moved after the setup |
| RED (port cfl_cost/cfl_pick) | CB/Cr distortion zero loops used `c < 3` on `[2][2]` arrays -> stack-cookie fail-fast `0xC0000409` at `av1CostCalcCfl` return; fixed to `c < 2` (`src/l6_pipeline/md_cfl.cpp:155` / `:180`) |
| GREEN | P3-8 8 cases / 1,982 assertions; l6 419/419 / 561,326; l16_rdo 374/374 / 7,084,312; l6 P3-2b filter 6/6 / 889; ctest 20/20 @ 375.71 s |
| M1 | cflIdxToAlpha pos +1 dropped -> 247 failed |
| M2 | alpha V index low nibble -> high nibble -> 115 |
| M3 | signed-round negative branch drops +32 -> 328 |
| M4 | clip 255 -> 254 -> 48 |
| M5 | subsample `<<1` -> `<<2` -> 271 |
| M6b | subtract round_offset doubled -> 56 (plain drop-round_offset variant fails compile C4100, replaced) |
| M7 | subtract half avg -> 276 |
| M8 | ac round_offset `>>2` -> 6 |
| M9 | CB check_dc ignored -> 10 |
| M10 | Cr alpha uses the U plane -> 82 |
| M11 | mode_rd cfl_allowed 1 -> 0 -> 6 |
| M13 | alpha idx U/V swapped -> 3 |
| M14 | alpha_rate joint_sign -> 0 -> 6 |
| M15b | CB prediction distortion subtracted -> 33 |
| M16 | progress flag 0 -> 4 |
| M17 | progress += 1 -> 2 |
| M12 / M12b | survivors, reported: `itr_th` guard `>` vs `>=` (and `+1`) survive because in all 6 pick rows c=0 improves, so progress >= 1 at c=1; the `itr_th` semantics are pinned by M16/M17 |
| M15 | equivalent: CB call with COMPONENT_CHROMA; `av1_cost_calc_cfl` discards the Cr half of the CB call |

P3-9a RED / GREEN / mutations (`66765be`):

| item | evidence |
| --- | --- |
| RED (link) | replay added before `md_partition.cpp`: `test_p3_9_partition.obj : error LNK2019: unresolved external symbol "void __cdecl pipeline::mdp::updatePartNeighs(...)" referenced in function DOCTEST_ANON_FUNC_2`; `... unresolved external symbol "bool __cdecl pipeline::mdp::testDepth(...)" referenced in function DOCTEST_ANON_FUNC_12`; `av1_l6_pipeline_tests.exe : fatal error LNK1120: 2 unresolved externals` |
| RED (pins) | first complete build: part_ctx, part_depth and the discriminators green; two hand-written part_rate pins wrong (128x128 vert_alike table for a 64x64 bottom row; ctx 12 for the 64x64 in-bounds row); measured 746 = 300 + 15*29 + 11 and 665 = 200 + 15*31; pins corrected at `test_p3_9_partition.cpp:255-265` |
| GREEN | P3-9a 4 cases / 958 assertions; l6 423/423 / 562,290; l16 P3 filter 11/11 / 16,032; full ctest 20/20 @ 375.19 s |
| M1 | above INVALID fallback dropped -> 2 failed |
| M2 | left ctx uses the above byte -> 5 |
| M3 | left/top ring arrays swapped -> 18 (first x/y-swap variant was a C4100 warning-as-error build failure, replaced) |
| M4 | params_status gate inverted -> 105 |
| M5 | allintra/rtc arm swap -> 4 |
| M6 | copy_neigh_arrays `tot_shapes > 2` -> `> 3` -> 12 |
| M7 | hbs `>> 1` -> `>> 2` -> 40 |
| M8 | right-boundary shape exemption swapped -> 5 |
| M9 | boundary shape_block_cnt decrement dropped -> 48 |
| M10 | H4 quarter_step 3 -> 2 -> 9 |
| M11 | 10-bit lambda `pd_pass == 1` -> 0 -> 3 |
| M12 | lambda select swapped -> 3 |
| M13 | block-cost accumulation dropped -> 153 |
| M14 | early-exit gate disabled -> 125 |
| M15 | early-exit `>=` -> `>` AND strict-< update -> `<=` -> 1 failed (row 30 partition) |
| M16 | tested_blk set after the early-exit -> 25 |
| M17 | redundant_blk gate inverted -> 73 |
| M18 | neighbour-update nsi gate `<` -> `<=` -> 76 |
| M19 | copied_neigh_arrays save gate dropped -> 18 |
| M20 | 128x128 offset table -> normal table -> 3 |
| M21 | I_SLICE faster_md_settings gate dropped -> 2 |
| M22 | NSQ shape gate dropped -> 70 |
| M23 | restore-copy nsi gate 0 -> 1 -> 20 |
| M24 | partition ctx left/above swapped -> 20 (`md_core.cpp`) |
| M25 | partition boundary arm swapped -> 23 (`md_core.cpp`) |
| M26 | 128 vert arm -> normal table -> 4 (`md_core.cpp`) |
| equivalent | flipping only the early-exit `>=` -> `>` or only the update `<` -> `<=` survives because the other keeps the parent on equality; the tie is pinned jointly and the combined flip (M15) is killed by row 30; M3's first x/y-swap variant was a C4100 warning-as-error build failure and was replaced |
| M24-M26 | target the landed `md_core.cpp` partition rate surface, not new P3-9a code, and are counted in the 26 |

P3-10 RED / GREEN / mutations (`8a5fcc3`):

| item | evidence |
| --- | --- |
| RED (driver costs) | `test_forced_inter_driver.cpp:322` `CHECK(chosenCost == 88464611)` got 96060958; `test_p2_12_compound_artifact.cpp:318` 440606 vs 274676, `:400` 545849 vs 379919; `test_p2_14a_gm_artifact.cpp:180` 399226140 vs 393728703, `:189` 655998313 vs 646405439 / 492854633 vs 480755007 / 353333054 vs 338867989; `test_p2_14b_gm_rot_artifact.cpp:154` 224202690 vs 214715071 / 362496398 vs 329956288 / 234494541 vs 230435776 / 191234175 vs 171608227 |
| RED (decision shapes) | `test_p2_13_motion_mode.cpp:337` off BL/BR mode 13 == 16; `test_p2_15_ii.cpp:239` 254159525 == 254095732, `:308` -262118 == 0 |
| RED (l19 F2) | `encodeSearchedInterIiFrame` returned 0 (tuSize 0) after the BL/BR full-RD move; bring-up trace: l6 leaf1 full cost 20,241,195 vs l19 16,076,735 with identical prediction/residual hashes -> missing tx-org init; with `buildTxOrg()` in `runFullRdStages` the l19 F2 leaves match dtrace9 cases 25..28 |
| RED (n8 re-baseline) | M1 after the fix: l16 `-tc=*P3-1*` 8 cases / 3 failed / 221 assertions (e.g. `test_p3_1_full_cost.cpp:117` above 0 == 4) |
| GREEN | l6 423/423 / 564,447 (+2,157; live re-run 71.1 s); l19 28/28 / 84,029 (+2; live re-run); l16 `-tc=*P3-1*` 8/8 / 8,432 (live; P3-1 proper 7/7 / 8,366; P3-7b 4/4 / 7,666; l16 P3 filter 11/11 / 16,032 unchanged); full ctest 20/20 @ 376.43 s (also 375.70 s pre-cleanup; not re-run at the docs pass) |
| M1 | `rd_cost.cpp` `>> 2` -> `>> 3`: l16 `-tc=*P3-1*` 8 cases / 3 failed / 221 assertions (test_p3_1_full_cost.cpp:117 above 0 == 4) |
| M2 | full lambda 33,847 -> 28,883: l6 P2-10 4 cases / 1 failed / 8 assertions (chosenCost 96,060,958 == 95,527,891) |
| M3 | fast-cost chooser in `buildTrace`: l6 P2-10 chosenCost 88,464,611 == 96,060,958 (3 assertions) |
| M4 | TXS off (`txsEnabled = 0`, `txMode = 0`): l6 P2-11 2 cases / 1 failed / 14 assertions (B leaf3 full cost 40,300,699 == 28,968,883) |
| M5 | tx-org init removed: l19 F2 `REQUIRE(tuSize > 0)` 0 > 0 (the driver's BL/BR AMVP stack diverges, so the aim check rejects the frame) |
| M6 | SSSE off (`spatialSseLevel = 3`): l6 P2-10 4 cases / 1 failed / 7 assertions (cost 10,047,390 == 96,060,958, dist 50,099 == 722,080, recon digests differ) |
| M7 | txfm-context invalid fill 0xFF -> 0x00: l6 P2-11 1 failed (leaf1 full cost 12,982,181 == 12,956,003; totalRate 47,715 == 47,311) |
| survivors | a first M7 attempt that only removed `updateTxfmContextLeaf` survived on the 2x2 grid: the 32x32 TL leaf's context is 32/max and `getTxSizeBits` treats anything >= max as the same branch; the invalid-fill mutation is the discriminating one and is recorded as such |
| guards | GATE 920,805 B / 442 lines diff 0; `expected_p2search` 60,034 B / 665 rows diff 0; `golden_p3rd` 100,578 B and `golden_rdo` 672,981 B reproduce the committed files byte-for-byte (all four golden binaries re-run live at the docs pass); 21/21 decode gates exit 0 content 1:1 under ffmpeg 8.0.1 (re-run live); F2 libaom-av1 cross-decode 12,288 B decoded, 0 / 12,288 differing (commit-message measured, not re-run) |

P3-9b RED / GREEN / mutations (`016b5d7`):

| item | evidence |
| --- | --- |
| RED (rows) | replay added before the Section 18 rows existed; build succeeded, tests failed at `test_p3_9b_partition_tree.cpp(303): FATAL ERROR: REQUIRE( rows.size() == 39 ) is NOT correct! values: REQUIRE( 0 == 39 )` and `test_p3_9b_partition_tree.cpp(434): FATAL ERROR: REQUIRE( rows.size() == 39 ) is NOT correct! values: REQUIRE( 0 == 39 )` |
| RED (pins) | row count later extended to 42 (rows 39-41: `tested_blk` gate, out-of-bounds guard, neighbour-context wiring); replay then passed on the first complete run except two hand-written discriminator pins (row 19 `lower_depth` arm gated on `mds->split_flag`; row 22 H0+H1 both run), corrected |
| GREEN | P3-9b 2 cases / 2,797 assertions; l6 425/425 / 567,246 (was 423/564,447; +2 cases / +2,799); l16 374/374 / 7,084,320 (+2); full ctest 20/20 @ 376.53 s (l6 pipeline 70.86 s, l16_rdo 1.18 s) |
| M1 | accurate bias `*=2` -> `*=1` -> 4 failed |
| M2 | `*=2` -> `*=4` -> 13 |
| M3 | parent retention `<=` -> `>=` -> 56 |
| M4 | early-exit `<=` -> `>=` -> 280 |
| M5 | threshold select `i==0` -> `i!=0` -> 24 |
| M8b | `array_update_part != PARTITION_SPLIT` gate inverted -> 24 |
| M9 | `mds->index < 3` -> `<= 3` -> 22 |
| M10 | `!valid_part` gate inverted -> 18 |
| M11 | `eval_sub_depth` `split_flag` clear dropped -> 20 |
| M12 | `pick_partition` restore copy dropped -> 4 |
| M13 | `copied_neigh_arrays` reset dropped -> 50 |
| M14 | `split_cost` accumulation dropped -> 64 |
| M15 | early-exit `rdc.valid` gate dropped -> 75 |
| M16 | out-of-bounds guard dropped -> 6 |
| M17 | `tested_blk` gate dropped -> 4 |
| M18 | multiple shape `fromPartToShape` -> `PART_N` -> 22 |
| M19 | `skip_sub` `max_size <=` -> `>=` -> 20 |
| M20 | `updatePartNeighs` call dropped -> 2 |
| M21 | skip callback dropped -> 139 (a constant-false variant is a C4127 warning-as-error build failure; the mutation uses `(ctx->mi_rows < 0)`) |
| M22 | `updateAll` callback dropped -> 84 |
| equivalent | M6 `last_quad_valid = false -> true` and M7 `array_update_part = split[3]` always: when `last_quad_valid` is false, quadrant 3 is out of bounds and never visited, so `split[3]` is untested and `md_update_all_neighbour_arrays_multiple`'s `tested_blk` gate makes the call a no-op (the reference has the same property); M8 dropping the `partition != PARTITION_SPLIT` gate: `from_part_to_shape[PARTITION_SPLIT]` is `PART_S` (9), so `numNsPerShape[9]` reads one byte past the 9-entry table (0 in this build) and the loop is empty; the gate is a UB guard and the inverted-gate M8b is killed |
| guards | GATE 920,805 B / 442 lines diff 0 (sha `8F022E82...AB7C2B`); `expected_rdo` 672,981 B / 6,615 lines diff 0 (sha `53897685...803FDF0F`); `expected_p2search` 60,034 B / 665 diff 0 (sha `1873FD26...025959`); `golden_p3rd` 118,071 B / 1,154 rows diff 0 (sha `E8D2572B...BC510DA`); all four golden binaries re-run live at the docs pass and byte-identical; 21/21 decode gates re-run live, exit 0 content 1:1 under ffmpeg 8.0.1-full_build; 21 `.obu` + 10 raws byte-identical vs `8a5fcc3` (F2 323 B sha `5D47245B...36D013EE`); F2 libaom cross-decode not re-run (`libaom-av1` not on PATH here) |

P3 deviations and named follow-ups:
- G2 world untouched: `tools/golden_gen/rdo_shims.h` keeps the reduced TX
  domain (TX_SIZES 4, MAX_TX_CATS 3, TXFM_PARTITION_CONTEXTS 15);
  `test_rdo_golden.cpp` keeps its legacy 3/15 fill and 27/30-value
  checkSpan (Fixtures value-initialised so the new 4th-cat / contexts
  15..20 inputs stay deterministic); the new entries are pinned by
  `expected_p3rd.txt`, not `expected_rdo.txt`.
- `inter_rate_bridge.cpp` fills the new `tx_size_cdf[3]` /
  `txfm_partition_cdf[15..20]` rows with uniform placeholders: l7 owns no
  default tx-size / txfm-partition CDF tables yet. The fast-cost path does
  not read them; the real default fill plus `allowUpdateCdf` is the P3-7
  follow-up.
- Lossless gates fold to false in the pinned build (`CONFIG_ENABLE_LOSSLESS
  0`, `EbConfigMacros.h:89`; `svt_av1_is_lossless_segment` shim verified
  false); the full-cost wrapper passes `allow_update_cdf = 0` as the
  reference does.
- The port APIs use internal carrier structs (`FullCostCtx`/`FullCostCand`/
  `TxSizeBitsInput`/`FullCostOut`, `QuadDistInput`) instead of l6/l16
  driver structs; the l6 switch-over (P3-10) maps its types onto them.
- `svt_p3rd_gen.c` is generated LF-only (the extract script writes explicit
  LF; `AppendLine`/`Set-Content` would have committed CRLF).
- P3-2: chroma gate written as `uvMode <= 1` with the `CHROMA_MODE_1`
  comment (the reference enum value; CHROMA_MODE_2 = 2); `hbd_md` is not
  carried; the 16-bit kernel arm is a declared stub under the port's current
  8-bit fold (`SVT_EFFECTIVE_HBD_MD 0`). HBD wording corrected in the
  P3-2b/P3-3 pass: that fold is a PORT choice, not a reference pin - the
  reference non-RTC default has `HIGH_BIT_DEPTH = 1` (`EbConfigMacros.h`)
  and the 10/12-bit qtx tables + HBD bodies are live there; HBD/lossless
  stay P4-9/P4-10, and P3-2b..P3-4 stay on the 8-bit path. 4x4 blocks
  (quadrant_size 2) are exercised by row 7 although the reference comment
  only states the 4x4-quadrant limitation (both take the luma-only path).
- The originally planned P3-2 coeff-bits slice is renamed P3-2b in the
  design doc; P3-3 keeps `coding_loop_context_generation` +
  `init_fast_loop`.
- P3-2b: the oracle rate tables are the reference's default CDF-derived
  tables (`svt_av1_default_coef_probs(qindex)` +
  `default_intra/inter_ext_tx_cdf` -> `svt_aom_estimate_coefficients_rate` +
  `svt_aom_get_syntax_rate_from_cdf`); the replay builds the port tables
  from l7 `entropy::initDefaultEcFrameContext` + the same port routines (a
  default-CDF divergence would also fail rows; none did). G2's `cr_ctx`
  rows stay on their LCG fixture over the first 4 tables; `TX_SIZES` stays 4
  as the G2 replay tag while the token/coeff tables use `L16_TX_SIZES` 5.
  `golden_p3rd` now emits unbuffered (`setvbuf`) and calls
  `svt_aom_init_iscan` before the `txb` rows; the scan pools are computed,
  not transcribed. `txb_upd`'s hash is over the token + ext-tx families in
  a fixed order (inter_ext_tx, intra_ext_tx, eob_flag16..1024, txb_skip,
  coeff_base_eob, coeff_base, eob_extra, dc_sign, coeff_br) and therefore
  also pins the default CDFs those families carry. No HBD/lossless
  expansion.
- P3-3: the `inter_rate_bridge` uniform placeholders for `tx_size_cdf[3]` /
  `txfm_partition_cdf[15..20]` are NOT read by ctxgen (nor by `full_cost`);
  they stay P3-7 (P3-6's TX search does not read them either). The oracle's
  `ctxgen` rows run the reference `product_coding_loop_init_fast_loop`
  (not `svt_aom_coding_loop_context_generation` directly), so the tx_depth
  zeroing and the generation are pinned by the same rows. The first fixture
  draft entangled availability with inter/intra (B_SLICE inter neighbours
  only ever unavailable), leaving compound-ref counting unexercised so
  mutation M17 survived; the fixture was reworked so all 21/21 mutations
  die. Observed transient, not reproduced and not touched by P3-3: one
  standalone full l6 run logged `svtPmeSadLoopKernel` `CHECK(best_cost ==
  want_cost)` `4067 == 4066` in `test_coding_loop_helpers.cpp`; the case
  passed in isolation 12/12 and in the next two full runs; flagged as a
  possible pre-existing order/uninitialized-data flake. No HBD/lossless
  expansion; no switch-over.
- `1caa85a` is docs-only (P3-4 state/plan in
  `docs/p3_full_rd_design_2026-12-17.md`, 583 lines / 48,964 B at
  `1caa85a`): measured spans
  `av1_perform_inverse_transform_recon_luma` (`product_coding_loop.c:695-752`,
  58 nb), `av1_perform_inverse_transform_recon` (`:754-953`, 195 nb),
  `perform_dct_dct_tx` (`:5520-5845`, 308 nb), `full_loop_core`
  (`:6772-6962`, 166 nb); reusable surfaces (`pipeline::residualKernel`,
  the P3-1/P3-2/P3-2b/P3-3 primitives, l3 transforms +
  `transforms::invTransformRecon8bit`/`invTransformReconHb`, `FlCtx` /
  `MdCandBf` with `fullLoopFn` called at `md_core.cpp:273/:308/:418` with
  recording stubs today); planned split (a) oracle `full_loop` rows, (b)
  recon + `perform_dct_dct_tx` port, (c) `full_loop_core` +
  `FlCtx::fullLoopFn` binding, (d) RED/mutation sweep. No switch-over or
  re-baseline started; no new `.obu`; 21 `.obu` + 10 raws unchanged. Next:
  P3-4 full_loop_core single-DCT (state/plan at `1caa85a`) -> P3-5
  product_full_mode_decision -> P3-6 TX search -> P3-7 config/stats (real
  tx CDF defaults + allowUpdateCdf) -> P3-8 CFL -> P3-9 partition search ->
  P3-10 switch-over + deliberate re-baseline.
- P3-4: (1) the 2x2 grid of 32x32 leaves fills the 64x64 fixture exactly,
  so the `aligned_width`/`height` distortion cropping fold is ported but
  unexercised; the `min(tx_width, aligned - (blk_org+tx_org))` expressions
  stay unexercised and are flagged for a wider-frame P3-9/P4 fixture. (2)
  The fixture leaf formulas are not the real transform/quantizer math; the
  real-leaf bridge covers the orchestration on one nonzero 32x32 leaf +
  chroma and the zero-residual row; 64x64 depth-2 real-leaf recon remains
  oracle-only through fixture leaves (the real leaf path is pinned by
  l3/l16 oracles). (3) The `bypass_encdec` recon-pointer branch is ported
  but gated off (assert) and untested. (4) `get_start_end_tx_depth`
  txs-enabled arms are gated off (P3-6); its `txShortcutBypassTxTh`
  shortcut is ported but no row sets the threshold nonzero (P3-6/P3-7).
  (5) `svt_aom_full_loop_uv` chroma detector / `chroma_complexity_check_pred`
  and CFL arms are gated off (P3-8). (6) The commit message's "the
  `kComponent*` constants move to `l16_rdo/full_loop.h`" is imprecise: the
  constants already lived in `src/l16_rdo/full_loop.h:85-90` since `ea1300b`; the P3-4
  edit removes the duplicate `rd_cost.h` copy (added in P3-2b) and adds
  `#include "full_loop.h"` (`rd_cost.h:32`; the whole `rd_cost.h` change is
  +6/-6). (7) The commit message's oracle-generator line counts (+951 =
  `main_p3rd.c` +637, `p3rd_shims.h` +276, `extract_p3rd.ps1` +38) omit
  the `svt_p3rd_gen.c` growth: the 25 new `Emit-Block` calls and one
  `Emit-Lines-To` grow the generated file by 1,688 lines / 90,223 B (3,738
  -> 5,426 lines / 236,535 -> 326,758 B LF-only).
- P3-5: (1) The SSIM two-pass selector (`tune_ssim_level > 0`) is gated
  (assert); only the SSD->RD fallback arm is ported. (2) The palette
  `pmi`/`color_idx_map` copy is gated (assert when `palette_info` non-null
  AND palette allowed; P4 palette landscape); the `palette_info` non-null +
  `palette_level` 0 row pins the no-copy branch only. (3) The
  `bypass_encdec && pd_pass == 1` `coeff_tmp` copy is gated (P4). (4) A
  compound winner at `pd_pass == 1` is gated: `av1_ref_frame_type` is a
  single-ref shim (`p3rd_shims.h:971`); the compound row runs at
  `pd_pass == 0` where the reference does not read it. (5)
  `generate_md_stage_0_cand` was already landed in P2 and is not re-oracled
  here; its P2 tests stand. (6) Only 32x32 rows are oracled; the
  `svt_av1_allow_palette` bsize range and 64x64 palette rows are
  unexercised. (7) `is_interintra_used`/wedge fields are projection-only
  here (the II prediction/rate chain is P2-15b/P3-7). (8) `interp_filters`
  is copied (case 6 carries candidate `interp_filters` 1 = EIGHTTAP_SMOOTH
  and outputs 1) but the SWITCHABLE+skip_mode IMPLIES assert is vacuous in
  every row because env `interpolation_filter` is 0; the commit-message
  shorthand "rows use EIGHTAP_REGULAR" is also a typo and not literally
  true for case 6. (9) The commit message's oracle-generator line counts
  (+570 = `main_p3rd.c` +412, `p3rd_shims.h` +142/-12, `extract_p3rd.ps1`
  +16) omit the `svt_p3rd_gen.c` growth: +282 lines / +14,321 B (5,426 ->
  5,708 lines / 326,758 -> 341,079 B LF-only; 8 new `Emit-Block` calls).
  (10) The commit message's "CMake 2" is two added entries
  (`full_mode_decision.cpp` in `av1_pipeline`, `test_p3_5_full_md.cpp` in
  `av1_l6_pipeline_tests`; numstat +3/-2 because two existing list lines
  changed). (11) Row-description corrections measured from the committed
  rows: `full_md` case 0's winner at idx1 is mode 16 NEWMV (candidate 1,
  cost 3000); candidate 0 is NEARMV (cost 5000). In INTRA case 7 the
  non-intrabc arm clears `cand->skip_mode_allowed` before the skip_mode
  gate, so the row outputs `skip` 1 and `skip_mode` 0 (not `skip_mode` 1);
  the `skip_mode` 1 + bf y/u/v clear behavior is pinned by INTER case 10
  (input y/u/v 1/1/1 -> 0/0/0). The oracle's own comments at
  `main_p3rd.c:2029` ("NEARMV cost 3000 wins") and `:2066` ("skip_mode 1")
  repeat the same two inaccuracies; the committed rows and the replay are
  authoritative. The comments at `main_p3rd.c:1979` ("The 18 full_md
  cases") and `:2008` ("Input rows: 18 cases") also undercount by one:
  19 rows (case 0..18) are emitted, as `test_p3_5_full_md.cpp` asserts
  (`rows.size() == 19`). (12) The commit message's "first 309 rows byte-identical"
  is measured as the 27,418-byte prefix; the 24,183-byte P3-3 prefix is
  also byte-identical.
- P3-6: (1) intra TXS and multi-type TXT are named P3-6b assert gates: the
  rows are INTER + `update_skip_ctx_dc_sign_ctx == 0`,
  `tx_initialize_neighbor_arrays` / `tx_update_neighbor_arrays` /
  `av1_intra_luma_prediction` / `svt_aom_get_qp_based_th_scaling_factors` /
  `svt_aom_satd` are assert-gated shims, and `txTypeSearchDctOnly` asserts
  `only_dct_dct` (the non-DCT_DCT tx-type candidate loop is not exercised).
  (2) ac_bias/psy and `tune_ssim_level` full distortion are asserted out (0).
  (3) `updateTxCandBf` copies the 16 luma `quant_dc_y` bytes only; the
  reference's 64-byte `memcpy` over-copies into u/v/eob.y, overwritten before
  any read (named). (4) TX_64X64 TX-domain distortion uses the reference
  stride/cap 32 (top-left 32x32 coefficient window only). (5) `RIGHT_SIGNED_SHIFT`
  (`definitions.h:547`) is ported as `rightSignedShift`; it also fixes a
  latent P3-4 `performDctDctTx` negative-shift UB for TX_64X64 spatial=0; the
  per-TU spatial `<< 4` shift is applied to the TU's local values, not the
  accumulator. (6) FLAGGED pre-existing P3-1 defect, NOT fixed (append-only
  prefix): reference `svt_aom_init_xd` (`adaptive_mv_pred.c:1061-1062`) /
  `set_mi_row_col` (`entropy_coding.c:4704-4705`) set `xd->n8_w/n8_h =
  bwidth>>2 / bheight>>2`, while the P3-1 fixture uses `>> 3`: at `964107d`
  the fixture lines are `main_p3rd.c:388-389`, `:471-472`, `:624-625` and
  `rd_cost.cpp:188-189`; the P3-6 commit message and design note cite
  `main_p3rd.c:381-382,464-465,617-618`, which are the `5d2778d` line numbers
  before the P3-6 header comment grew by 7 lines. `n8_w/n8_h` are read only
  by `set_txfm_ctxs` after the tx-size bits are computed, so TX costs are
  identical; what differs is that the TX_MODE_SELECT write-back fills 4 of
  the block's 8 txfm-context entries per row. `emit_full_tx` sets
  `g_xd.n8_w/n8_h = block_size_wide/high[bsize] >> 3` before every `full_tx`
  row (`main_p3rd.c:2766-2769`), staying P3-1-consistent; rows 4,5 are the
  only TX_MODE_SELECT rows, so the commit message's "rows 4,5 set ..." names
  where the write-back is observable, not the full extent of the fixture
  reset. Fix forward at the P3-10 re-baseline (`>> 2` + re-baseline
  `fc_txsz`/`fc_txsz_wrap`/`full_tx` rows 4,5). (7) No driver switch-over
  (P3-10): drivers leave `txsEnabled` 0; no `.obu` changes. P3-5 correction
  paragraph: the docs-p3c corrections were applied in `27fa48a` to the design
  doc (+126/-8) and the `main_p3rd.c` comments; no oracle row bytes changed.
  At `964107d` the corrected comments read "The 19 full_md cases" at
  `main_p3rd.c:1986` and "Input rows: 19 cases" at `:2015` (the `5d2778d`
  anchors `:1979`/`:2008` shifted by P3-6), and the case-0 comment at `:2036`
  names the measured winner idx1 NEWMV (mode 16); the README/provenance P3-5
  descriptions already matched the committed rows.
- P3-7a: (1) P3-7b (config/stats) not started. (2) Families outside the l7
  split stay uniform rows in the bridge (y_mode / cfl_* / restore / intrabc);
  unchanged from P2. (3) The oracle and the l7 tables come from the same
  extraction script but are separate committed copies
  (`src/l7_entropy/*.inc` vs `tools/golden_gen/tx_cdfs_ref.inc`); the
  reference hash rows are over the reference-extract bytes, the replay rows
  over the l7/bridge bytes. (4) No driver switch-over (P3-10): the bridge
  derives real tx-size / txfm-partition rates, but the forced-decision
  drivers consume none; the 21 artifacts are unchanged. (5) Count notes:
  non-test src = 78 added / 22 deleted (net +56), not 68 net; the cumulative
  P3 added non-test src total 2,138 uses the 78 added lines. l6 P3*
  25/25 / 4,305 (commit message) vs the per-slice sum 4,304 (106 + 879 + 401
  + 417 + 1,325 + 1,062 + 114) - one assertion unresolved. The `964107d`
  commit timestamp is 2026-12-18 00:04:57 -0500; the P3 arc spans 2026-12-17
  into 2026-12-18.
- P3-7b: (1) the stats half (`svt_aom_update_stats` /
  `svt_aom_update_part_stats`) is NOT landed and is now P3-7c; measured P3-10
  need: the P3-10 switch-over decides per block inside one 64x64 SB, the
  reference calls `svt_aom_update_stats` only from `update_b`'s `update_se`
  tail after the encode step (`coding_loop.c:1729-1734`) and
  `svt_aom_update_part_stats` only from `svt_aom_encode_sb`
  (`coding_loop.c:1849`), and the CDF rows they write are consumed at the next
  SB/frame boundary (`enc_dec_process.c:2806-2905`); P3-10 consumes the config
  composition + `sigDerivEncDec*` + `av1LambdaAssignMd` (now fed
  `lambda_weight`), not `update_stats`; P3-7c binds the real functions, adds
  the missing `y_mode` / `cfl_*` / `intrabc` CDF families and
  `UpdatePartStatsFn`, and is required for multi-SB / multi-frame CDF parity
  (P4-3/P4-6). (2) rtc / allintra dispatchers not ported (P4). (3)
  `scs->input_resolution` and `ppcs->input_resolution` are separate carrier
  inputs; the oracle fixture sets both from one column. (4) `hbd_md` is the
  pinned 0 fold in the lpd1 gate (P4-10 hbd). (5) Count notes: the commit
  message lists `src/l16_rdo/mode_config.{h,cpp}` under "Files" with "+758
  nb: mode_config.cpp +600, mode_config.h +158"; measured, both files
  pre-existed from the EMC2 series (8,768 LF / 343,686 B + 2,290 LF / 101,420
  B at `dbc34b2`) and P3-7b appends the new functions at the end (9,368 LF /
  367,110 B + 2,448 LF / 108,639 B at `7fc81f1`). The "+758 nb" is the
  numstat addition count; the non-blank added lines are 718 (565 + 153), and
  the cumulative P3 total 3,291 uses the 758 numstat additions. The message's
  `svt_p3rd_gen.c` "6,752 -> 7,497 lines" mixes the starting LF count with
  the ending non-blank count; measured: LF 6,752 -> 8,080 (+1,328), non-blank
  6,260 -> 7,497, bytes 399,046 -> 453,993. `extract_p3rd.ps1` +31 lines
  (323 -> 354; 22 new `Emit-Block` calls 158 -> 180); `p3rd_shims.h` +214
  (1,048 -> 1,262); `main_p3rd.c` +856 (2,974 -> 3,830); `expected_p3rd.txt`
  412 -> 566 rows / 44,628 -> 72,782 B, 44,628-byte prefix byte-identical,
  sha256 `992BEB09...4882223`; 12 files, +3,887/-9. P3-7b supersedes the
  P3-7a "(1) P3-7b (config/stats) not started" note in part: the composition
  + coeff-level derivation landed, the stats half moved to P3-7c.
- P3-8a: (1) scope finding: CFL arm gated `!is_inter && md_stage ==
  MD_STAGE_3 && cfl_ctrls.enabled && max(bh,bw) <= 32`
  (`product_coding_loop.c:6880-6896`); every P3-10 inter-grid candidate is an
  inter mode or inter-intra, so CFL is NOT on the P3-10 64x64 inter-grid
  critical path; P3-8b (`cfl_prediction` + `check_best_indepedant_cfl`
  ind_uv_avail=0/1 arms + `svt_aom_get_intra_uv_tx_type` + fullLoopCore CFL
  gates + Section 16 driver rows + `search_best_independent_uv_mode`) is
  needed for intra-MDS3 parity (P4 keyframe path) or a P3-10 candidate set
  admitting intra candidates, not for the P3-10 inter-grid switch-over. (2)
  The four CFL/uv rate families are deterministic fixture fillers
  (`fill_cfl_rate_families`), not default-CDF-derived (real tables = l16
  bridge, P3-7a); `g_flMe` otherwise carries Section 13's q100 defaults +
  `tx_size`/`txfm_partition` overrides. (3) `cfl_uvrate` palette modelling
  maps `palette_info != NULL && palette_size > 0` onto
  `IntraFastCandidate.paletteSize[0/1]` (-1 = no palette_info). (4) hbd twins
  gate off (`SVT_EFFECTIVE_HBD_MD == 0`; fail-closed stubs). (5)
  `cfl_prediction` / `check_best_indepedant_cfl` remain gated;
  `search_best_independent_uv_mode` not started. (6) Mutations: M12/M12b
  (`itr_th` guard `>` vs `>=` and `+1`) survive because in all 6 pick rows
  c=0 improves; the `itr_th` semantics are pinned by M16/M17; M15 (CB call
  with COMPONENT_CHROMA) is equivalent because `av1_cost_calc_cfl` discards
  the Cr half of the CB call. (7) The pre-existing `encodeB` heap OOB in
  `test_coding_loop_driver.cpp` (recon16 8,192 B / recon8 4,096 B while
  writing 4:2:0 u/v at offsets 8,192/12,288 and 4,096/5,120) was fixed in the
  same commit (recon16 12,288 B, recon8 6,144 B, recon16_v offset 10,240;
  assertions unchanged; 25/25 stress runs pass). (8) Count notes: the
  "+385 nb: h 75, cpp 310" is the numstat addition count (`md_cfl.cpp` 310 LF
  / 285 non-blank, `md_cfl.h` 75 LF / 62 non-blank; non-blank added 347),
  plus `md_core.h` +10 = 395 added src lines (357 non-blank added). The
  message's `svt_p3rd_gen.c` "7,497 -> 7,977 lines" is the non-blank count;
  measured LF 8,080 -> 8,606 (+526), non-blank 7,497 -> 7,977, bytes
  453,993 -> 480,948. `extract_p3rd.ps1` +30 lines (354 -> 384; 16 new
  `Emit-Block` calls 180 -> 196); `p3rd_shims.h` +96/-6 (1,262 -> 1,352
  lines / 59,411 -> 64,076 B); `main_p3rd.c` +432 (3,830 -> 4,262);
  `expected_p3rd.txt` +455 rows (566 -> 1,021 rows / 72,782 -> 91,495 B;
  72,782-byte prefix byte-identical; sha256 `4656DB8B...282449C9`); 15 files,
  +2,427/-19. P3-8a touched no l7 or l19 source/test; 21 `.obu` + 10 raws
  unchanged. Commit timestamps: P3-7b 2026-12-18 00:45:59 -0500, P3-8a
  2026-12-18 01:28:14 -0500.
- P3-9a: (1) deterministic fixture partition rate tables + child costs (the
  real default-CDF-derived rate family is pinned by the l16 `rate_est` tests
  and wired P3-10); (2) the NSQ skip family / `update_redundant` /
  neighbour-array updates / sig_deriv trio are record-only callbacks in
  Section 17 (skip family pinned by A4D S2, config by P3-7b; wired P3-9b);
  (3) the 64-entry `blk_geom_mds` table is folded to the row's one
  `BlockGeom` and `init_block_data` is stubbed to its partition-observable
  subset; (4) `svt_aom_do_md_recon` is extracted verbatim and re-derived in
  replay through `l16_rdo::doMdRecon`; `hbd_md` is the pinned 0
  `SVT_EFFECTIVE_HBD_MD` fold (P4-10); (5) `PartCtx::slice_type` uses the
  reference SliceType ordinal (B 0 / I 1), older l6 carriers use other folds;
  (6) 8x8 boundary rows are not exercised (the reference asserts `bsize !=
  BLOCK_8X8` there); (7) tie semantics: only the joint flip (M15) is killed;
  M24-M26 target `md_core.cpp`, not new P3-9a code. P3-9b
  (`test_split_partition` / `svt_aom_pick_partition` / `from_part_to_shape` /
  `md_update_all_neighbour_arrays_multiple` / `eval_sub_depth_skip_cond1` +
  real NSQ/neighbour callbacks; PD0/LPD1 arms to P4) is not started, and
  P3-10 is not started. Count notes: "+353 nb" is the numstat addition count
  (`md_partition.h` 149 + `md_partition.cpp` 204; non-blank added 307 = 134 +
  173); `svt_p3rd_gen.c` LF 8,606 -> 9,003 (+397; non-blank 7,977 -> 8,334);
  `p3rd_shims.h` +176/-1 = 1,352 -> 1,527 LF; `main_p3rd.c` +576 = 4,262 ->
  4,838; `extract_p3rd.ps1` +22 = 384 -> 406 with +12 `Emit-Block` calls
  (196 -> 208) and `Emit-Lines-To` unchanged at 4; `expected_p3rd.txt` +91
  rows = 1,021 -> 1,112 rows / 91,495 -> 100,566 B, 91,495-byte prefix
  byte-identical, sha256 `001F1E0D...41B42A`. The P3-9a message's
  `l16 P3 filter 11/11 / 16,032` is the only l16 count quoted (P3-1 7/7 +
  P3-7b 4/4); the full l16 total was not reported. The Section 17 banner
  comment at `main_p3rd.c:4255` says "part_depth x20" while the emitter
  prints 34 rows and `expected_p3rd.txt` carries 34 (rows win; recorded, not
  edited). Commit timestamp: 2026-12-18 02:01:13 -0500; the P3 arc spans
  2026-12-17 into 2026-12-18. `docs/p3_full_rd_design_2026-12-17.md` is
  1,475 lines / 106,694 B at `66765be` (1,282 / 94,039 at `7fc81f1`; P3-9a
  +193). `l6 423/423 / 562,290` at `66765be`; P3-9a touched no l7 or l19
  source/test; 21 `.obu` + 10 raws unchanged.
- P3-10: (1) full-RD costs/decisions are carried in `InterDecisionTrace`,
  `ClBlk` and `dtrace9`, but the P2/M1 emitter still writes its fixed
  `skip=0` / `DCT_DCT` / `TX_64X64-or-TX_32X32` coefficient chain; wiring
  skip, TX types, EOB and quantized coefficients into emitted streams is
  P4-3. The current artifacts remain decodable because their chosen blocks'
  syntax is unchanged or representable by the fixed emitter (F2 BL/BR are
  SIMPLE NEWMV on the same path). (2) TXT stays off (P3-6b fold);
  update-stats flags stay at their P3 folds (`updateSkipCtxDcSignCtx = 0`,
  `blkSkipDecision = 1`); lossless false; IFS runs at MDS0 only when the
  cell enables it (`mds_do_ifs` at MDS3 is 0 for non-IFS cells; F1's chosen
  packs are unchanged). (3) C/C2 compound cells are not in `dtrace9`: their
  chosen indexes are unchanged (C chosen 2 full cost 440,606, fast 274,676;
  C2 chosen 3 full cost 545,849, fast 379,919) and their full-RD costs are
  pinned in the l19 tests while `cmp` 16/17 keep the compiled-SVT fast rows.
  (4) txfm-context invalid fill 0xFF (P3-4 carrier fill) vs decoder 64:
  both are >= the 32x32 max txfm size in this fixture world and
  `getTxSizeBits` maps them identically; the M7 invalid-fill mutation is
  discriminating, the call-removal-only variant survives (2x2 grid).
  (5) `dtrace9` rows are measured port pins, not compiled-SVT
  recomputation; the compiled-SVT oracle remains the fast-cost rows
  (`dtrace`..`dtrace8`) and the `cmp` / `pi_seg` rows. (6) Plan predictions
  vs measured: the P3-9a plan expected `expected_rdo` Sections 14-15 30
  rows + `cmp` 16/17 + `pi_seg` to need re-baselining; measured only
  `dtrace8` row 3 moved (plus 29 appended `dtrace9` rows), and `cmp` 16/17,
  `pi_seg` and all pure-SVT rows are byte-identical. The plan expected all
  21 `.obu` gates re-baselined; only F2 changed. The plan expected
  `fc_txsz` / `fc_txsz_wrap` / `full_tx` rows 4,5; measured, `full_tx` 4,5
  moved but the `fc_txsz` / `fc_txsz_wrap` rows that moved are `fc_txsz`
  0,13,14 and `fc_txsz_wrap` 1,2,4-9 (rows 4,5 of those two families did
  not move); every changed token is a txfm-context output. (7) Count
  conventions: "+854 nb" is the non-blank added non-test src line count
  (`inter_decision.cpp` 728, `.h` 52, `forced_inter_driver.cpp` 49,
  `inter_rate_bridge.cpp` 19, `rd_cost.cpp` 6); the numstat addition count
  is +872. Cumulative P3 = 3,644 + 854 = 4,498 under the message/design
  non-blank convention (4,516 under the numstat convention); remaining
  measured A4 surface >= 5,121 nb (9,619 - 4,498). "tests/header 314"
  (numstat +327) includes `p3_10_dtrace9.h` (197 lines / 184 non-blank);
  "generator tools 131" (numstat +132) = `main_p3rd.c` 18 + `main_rdo.c` 62
  non-blank (63 added) + 51 golden data lines (`expected_p3rd` +21,
  `expected_rdo` +30). The design doc is +185 lines / 168 non-blank.
  `l16 P3-1 8/8 / 8,432` is the `-tc=*P3-1*` filter, which also matches
  the P3-7b case "P3-7b mode_cfg readable pins: the P3-10 inter full-RD
  cell levels" (+1 case / 66 assertions); P3-1 proper is 7/7 / 8,366 and
  l16 totals are unchanged from `66765be` (P3-7b 4/4 / 7,666; P3 filter
  11/11 / 16,032); l16's full total is not quoted by the P3-10 message.
  (8) The n8 fix is two `rd_cost.cpp` lines (`:192-193`, `:188-190` was
  the 66765be line pair) plus four `main_p3rd.c` fixture sites
  (`:423-424`, `:506-507`, `:659-660`, `:2817-2818`; 66765be lines were
  `:419-420`, `:502-503`, `:655-656`, `:2808-2810`); the Section 17 banner
  comment at `main_p3rd.c:4262` now reads "part_depth x34" (66765be `:4255`
  said x20; the emitter has always printed 34 rows). Commit timestamp
  `8a5fcc3`: 2026-12-18 03:14:41 -0500. P3-10 touched no l7 source/test
  (the bridge reads existing l7 `EcFrameContext` coefficient CDFs);
  P3-9b is the next P3 slice; P4-3 consumes the carried skip/TX/EOB/coeff
  surface.
- P3-9b: (1) deterministic fixture partition rate tables and child costs
  (as P3-9a; the real default-CDF-derived rate family is pinned by l16
  `rate_est` and wired by P3-10); (2) `faster_md_settings_nsq`,
  `update_redundant`, the single-block `md_update_all_neighbour_arrays` and
  `svt_aom_copy_neighbour_arrays` stay record-only walls in Section 18; the
  `update_redundant` stub returns the row's `redundant_ret` for every shape
  including SQ, so rows 35/36 pin the encode gate, not the real
  redundant-block match (the real `update_redundant` is ported at
  `md_core.cpp:1142` and pinned by A4D S2); (3) `get_skip_processing_nsq_block`
  is the shim wrapper that records the call and runs the four extracted
  arms (the reference body is the same four ifs); the arms themselves are
  verbatim extracts; (4) `svt_aom_do_md_recon` is called by the oracle; the
  port's `testSplitPartition` and the bridge read `ctx->do_md_recon` (the
  replay computes it through `l16_rdo::doMdRecon` and pins the emitted
  value); (5) the 64-entry `blk_geom_mds` table is folded to the current
  node's square geometry (pixel `sq_size`); `get_blk_geom_mds` in the oracle
  returns the per-node geom for the flat tree (Section 17 keeps the row's
  single geom); (6) `PartCtx::geom` is synced from `pc_tree->bsize` in
  `testDepth` only when the bsize differs, so Section 17's fixture geometry
  is untouched; (7) the `last_quad_valid` guard is redundant under the
  `tested_blk` gate for square quadrants (equivalent mutants M6/M7) and is
  kept verbatim; (8) PD0 / LPD1 arms (`test_split_partition_pd0` 78 nb,
  `svt_aom_pick_partition_pd0` 46, `_lpd1` 91+16, `svt_aom_init_sb_data`
  44) remain unported and are deferred to P4 as a named arm (their encode
  walls are `md_encode_block_pd0` / `md_encode_block_light_pd1`); (9) the
  recursive tree is exercised over a 3-level 64x64 fixture; 128x128 nodes
  and `ns_blk_offset_128_md` are pinned by Section 17 `part_depth` rows, not
  `part_tree`. Count/consistency notes: `1,262` generator-tool non-blank is
  `extract_p3rd.ps1` 17 + `p3rd_shims.h` 84 + `main_p3rd.c` 655 +
  `svt_p3rd_gen.c` 506 and EXCLUDES the 42 `expected_p3rd` golden data
  rows; including them gives 1,304 non-blank added across
  `tools/golden_gen`. The P3-9b commit message and design doc attach
  "(incl. 42 golden data lines)" to 1,262, which is off by those 42 (and
  the design doc's "svt_p3rd_gen 506, including 42 golden data lines" is
  off for the same reason: svt_p3rd_gen's 506 is pure generated code).
  "test 515" is the new test file alone; tests/CMake non-blank added is 535
  (515 + 3 callback-signature lines in `test_p3_9_partition.cpp` + 14
  row-count lines across four tests + 3 CMake lines; numstat +552/-11).
  `l16 +2` assertions is P3-1 proper 7/7 / 8,367 (was 8,366) + P3-7b 4/4 /
  7,667 (was 7,666); `-tc=*P3-1*` at `016b5d7` is 8/8 / 8,433, the l16 P3
  filter 11/11 / 16,034. `svt_p3rd_gen.c` +578 is LF lines (non-blank
  8,334 -> 8,840, +506); `p3rd_shims.h` +87/-6 LF (non-blank 1,460 ->
  1,538); `main_p3rd.c` +662/-7 LF (non-blank 4,742 -> 5,390); design doc
  +223 lines / +212 non-blank (1,660 -> 1,883 lines / 118,020 -> 132,547
  B). The new test's header comment at `test_p3_9b_partition_tree.cpp:7`
  still says "Section 18 tag part_tree (39 rows" and the Section 18 banner
  at `main_p3rd.c:4822` says "Tag: part_tree xN" while the test requires 42
  (`:303`, `:434`) and the emitter prints 42; rows win, recorded not
  edited. Commit timestamp `016b5d7`: 2026-12-18 03:59:14 -0500. P3-9b
  touched no l7/l8/l17/l19 source or test and no artifact. P3 close:
  P3-9b is the last P3 slice; the P3 partition-search arm is closed;
  cumulative P3 non-test src added 4,802 nb; remainder >= 4,817 nb;
  P3-7c (stats) and P3-8b (CFL driver) remain open follow-ups. Next:
  P4-1/P4-8 (P4-1/P4-2 need no P3-9b change; P4-3 consumes the P3-10
  full-RD block surface + the P3-9b tree; P4-8 binds the `PartCallbacks`
  walls to real l6/l19 implementations).

## P4 assembly, parameterization, C ABI/CLI, level derivation, keyframe SB-grid/tree, carried-state inter emission and verification provenance (P4-1, P4-2, P4-3, P4-3 tail, P4-3b, P4-8, P4-11, 2026-12-18)

P4 is the assembly + parameterization + verification arm. The design is
`docs/p4_p5_p6_design_2026-12-17.md` (805 lines / 84,413 B at `332032b`; its
section 8 holds the P4 execution notes; 1,216 lines / 1,101 non-blank /
109,468 B at `4ccbca6`: P4-1 +147 lines, P4-8 +161, P4-11 +103; 1,334 lines
/ 1,212 non-blank / 116,766 B at `b13fa88` (+118 / +111 for P4-2); 1,511
lines / 1,381 non-blank / 128,079 B at `4d79008` (+177 / +169 for P4-3);
1,714 lines / 1,577 non-blank / 141,649 B at `fbd3866` (+203 lines / +196
non-blank for P4-3 tail); 1,931 lines / 1,778 non-blank / 155,136 B at
`03c417d` (+217 / +201 for P4-3b: slice 1 +83 lines / +76 nb, slice 2 +134
lines / +125 nb); 2,018 lines / 1,856 non-blank / 160,439 B at `68a919d`
(slice 3 +87 lines / +78 nb; 2,154 lines / 1,981 non-blank / 168,484 B at
`63f6f4f`, slice 4 +136 lines / +125 nb; 2,298 lines / 2,114 non-blank /
177,722 B at `6f7fde0`, P4-3c +144 lines / +133 nb; P4-3b total +440 lines /
+404 nb; P4 total design additions +584 lines / +537 nb; 2,506 lines / 2,309
non-blank / 190,606 B at `8e85786`, P4-6 F0 +208 lines / +195 nb; P4 total
design additions +792 lines / +732 nb)).
Three slices landed before the first P4 docs pass: P4-1 `56afbc2` (header
parameterization), P4-8 `58afb59` (Av1GpuEnc C ABI + av1_gpu_cli) and P4-11
`4ccbca6` (decode conformance matrix harness). None moves the main GATE,
`expected_rdo`, `expected_p2search`, `expected_p3rd` or any of the 21
committed `.obu` + 10 recon raws. P4-1 adds a fifth separate oracle,
`golden_p4hdr`; P4-8 lands the first end-to-end encode path (y4m -> `.obu` /
`.ivf`), still 64x64 single-frame keyframe only; P4-11 adds the generic
decode/conformance harness and the generated matrix.

Two more slices landed after that pass and are recorded below with their
own blobs: P4-2 `b13fa88` (2026-12-18 05:11:30 -0500; level derivation,
the sixth separate oracle `golden_p4lvl` 52 rows, `golden_p4hdr` 13th row,
1280x720 SPS / level-4.0 64x64-frame artifact, B-07/B-08) and P4-3 `4d79008` (2026-12-18 05:31:13
-0500; generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/
`plane_mi_rows` clamp, CLI/ABI geometry surface, five additive `.obu` + five
recon raws, B-09..B-13). At `4d79008` the committed set is 27 `.obu` + 15
recon raws; the main GATE and the other three P3/P2 oracles are unchanged.
The P4-1/P4-8/P4-11 material below stays anchored at `4ccbca6`; the P4-2 and
P4-3 material is anchored at `4d79008` (P4-2's own files at `b13fa88` where
noted).

One more slice landed after the P4-2/P4-3 docs pass: P4-3 tail `fbd3866`
(2026-12-18 06:15:07 -0500; forced recursive keyframe partition tree,
full-frame partition context, wide `DcSignLevelCoeffNaT<1024>` NA, 16x16
partial-edge leaves, two additive artifacts `176x144` 7,315 B + `1280x720`
241,216 B with recons, B-14/B-15). At `fbd3866` the committed set is 29
`.obu` + 17 raws; the six golden oracles, GATE and the 27 old `.obu` + 15 old
raws are unchanged. The P4-3 tail material and the `fbd3866` slice table /
count notes are anchored at `fbd3866`.

Two more slices landed after the P4-3 tail docs pass and are recorded below
with their own blobs: P4-3b slice 1 `c1d6ca4` (2026-12-18 06:29:29 -0500;
l7 tx-size / txfm-partition writers + independent oracle, additive, no
artifact/CLI/golden change) and slice 2 `03c417d` (2026-12-18 06:57:22
-0500; TX_MODE_SELECT header + full-RD carried-state emission for artifact B,
B re-baseline 236 -> 209 B sha `54E66FE7...A9ACB26`, raw `30ABD04D...561DD7`,
MD-predictor finding recorded). At `03c417d` the committed set is still 29
`.obu` + 17 raws (28 other `.obu` + 16 other raws and the 9 keyframes +
forced `structural_inter_64*` unchanged; six golden oracles diff 0). The
P4-3b material and the `03c417d` slice table / count notes are anchored at
`03c417d`.

One more slice landed after the P4-3b slice 1+2 docs pass: P4-3b slice 3
`68a919d` (2026-12-18 07:11:08 -0500; carried-state emission for the
remaining 2x2-grid artifacts D, D2, E, E2, F1, F2 with a named re-baseline;
no new emission code; the six fresh streams decode 12,288 B on libdav1d and
libaom, identical, 0 differing vs the rebuilt raw; md-predictor finding
still open). At `68a919d` the committed set is 29 `.obu` + 17 raws (D..F2
re-baselined in place; 23 other `.obu` + 11 other raws, 9 keyframes and
forced `structural_inter_64*` unchanged; six golden oracles diff 0; dtrace2..9
unmoved). The slice 3 material and the `68a919d` slice table / count notes
are anchored at `68a919d`; the docs-only commit between slices 2 and 3 is
`014da79` (07:01:30 -0500).

One more slice landed after the slice 3 docs pass: P4-3b slice 4 `63f6f4f`
(2026-12-18 07:27:00 -0500; carried-state emission for the single-leaf
artifacts A, C, C2 + G2 cmp 16/17 re-baseline; all ten searched artifacts
(A, B, C, C2, D, D2, E, E2, F1, F2) are now carried-state TX_MODE_SELECT
streams; key correction: the full-loop TX_64X64 quant is already in the
compacted 32x32 token domain, so no emission-domain fix was needed; A/C F1
new raw differs old in 1,999/6,144 bytes; expected_rdo 672,981 -> 672,983 B
sha `CC0AE101...FB57E6`, rows 6518/6551). At `63f6f4f` the committed set is
29 `.obu` + 17 raws (A/C/C2 re-baselined in place; 26 other `.obu` + 14
other raws, 9 keyframes and forced `structural_inter_64*` unchanged; six
golden oracles diff 0 after the rdo re-baseline; dtrace2..9 unmoved). The
slice 4 material and the `63f6f4f` slice table / count notes are anchored at
`63f6f4f`; the docs-only commit between slices 3 and 4 is `5e4fab3`
(07:26:58 -0500); the slice 4 docs commit is `9d4a288` (07:40:55 -0500).

One more slice landed after the slice 4 docs pass: P4-3c `6f7fde0`
(2026-12-18, full-RD recon parity with the decode-side recon; task-69). The
P3/P4 parity gap is CLOSED for all ten searched artifacts: all 29 `dtrace9`
recon digests now independently equal the committed decode-side raw region
hashes; the 29 `.obu` + 17 raws, all decisions, and `cmp 16/17` are
byte-identical to `63f6f4f`; `dtrace9` Section 19 re-baselines 21 rows net 0
lines and `expected_rdo.txt` gets a new sha. Full material in the P4-3c
section below and the `6f7fde0` slice table / count notes (anchored at
`6f7fde0`); the docs-only commits between slice 4 and P4-3c are `5817486`
(Lead) and `9d4a288` (slice 4 provenance); the P4-3c docs commit is
`ab1a1b9` (08:15:51 -0500).

One more slice landed after the P4-3c docs pass: P4-6 F0 `8e85786`
(2026-12-18, first multi-frame milestone: 4-frame all-intra stream through
the real session loop, RPS table, per-frame header state and CLI; task-72).
New `golden_p4rps` 6 rows / 233 B sha `d553e50c...7dff`; new artifact
`structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` +
`f0_4frame_recon.raw` 24,576 B sha `e80e4642...ea3a39`; all 29 prior `.obu`
+ 17 prior raws byte-identical (totals 30 `.obu` + 18 raws);
`expected_primitives.txt` untouched; rdo and the other five goldens
unchanged; matrix 42 (A 22 / B 17 / C 3; doc regenerated +18/-14 lines);
`-F0AllIntra 64` 12/12 planes CONTENT 1:1; l6/l8/l19/cli all grew. Full
material in the P4-6 F0 section below and the `8e85786` slice table / count
notes (anchored at `8e85786`); the docs-only commit between P4-3c and P4-6
F0 is `ab1a1b9`.

### P4-1 `56afbc2` (2026-12-18 04:22:55 -0500): header parameterization

Scope: `StreamConfig`/`FrameConfig` -> `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs`;
the generic SPS / frame-header / OBU / stream writers; the monochrome arms in
`writeColorConfig` and `encodeQuantization`; the zero-invention oracle over
all 21 committed artifacts; the independent `svtd_p4` walk for 12 new header
cells. Additive: the v1..v6 writers/assemblers and all 21 `.obu` + 10 `.raw`
are byte-identical. Commit stats: 12 files, +2,046/-5 lines; non-test src
added 490 non-blank (l7 26 added / 2 deleted + l8 464); test/tools added
1,333 non-blank (l8 test 962, l7 test 94, composition 243, `main_p4hdr` 22,
expected 12).

Files (LF lines / non-blank / bytes at `4ccbca6`):

| file | LF lines | non-blank | bytes | P4-1 change | role |
| --- | --- | --- | --- | --- | --- |
| `src/l7_entropy/header_symbols.h` | 557 | 517 | 27,271 | +4 lines (+4 nb) | `HdrSeqHeader.monochrome` at `:112` (was hardcoded 0 in the writer) |
| `src/l7_entropy/header_symbols.cpp` | 1,419 | 1,338 | 62,032 | +22/-2 lines (+22 added nb / -2 deleted nb) | `encodeQuantization` mono U/V-delta skip `:339-352`; `writeColorConfig` mono bit + spec 5.5.2 4-bit section `:709-736` |
| `src/l7_entropy/tests/test_header_symbols.cpp` | 1,661 | 1,608 | 70,193 | +95/-1 lines (94 added nb) | new P4-1 cases `:1577` and `:1612` (+2 cases / +25 assertions) |
| `src/l8_bitstream/stream_writer.h` | 145 | 132 | 7,492 | new | `StreamConfig` `:39`, `FrameConfig` `:80`, writer declarations `:101-141`, scope/refusal comment |
| `src/l8_bitstream/stream_writer.cpp` | 351 | 332 | 15,869 | new | `validateStream` `:46`, `codedWidth`/`codedHeight` `:105-106`, `buildSeqHeader` `:108`, `buildFramePcs` `:169`, `writeSequenceHeaderObu` `:264`, `writeFrameHeaderObu` `:284`, `assembleFrameObu` `:294`, `assembleStream` `:319` |
| `src/l8_bitstream/CMakeLists.txt` | 10 | 9 | 721 | +3/-2 lines | adds `stream_writer.cpp` + `test_p4_1_header_config.cpp` |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 987 | 962 | 41,144 | new | independent bit reader + parser `:32-498`; config mapping cases `:503`/`:614`/`:721`; zero-invention oracle `:758`; new-cell replay `:886`; refusals `:958`; 6 cases / 477 assertions |
| `tools/golden_gen/composition.c` | 8,635 | 8,259 | 451,390 | +249 lines (+243 nb) | `SvtdP4Cell` `:8389-8400`, P4-1 comment `:8402-8415`, `svtd_p4_sps_payload` `:8416`, `svtd_p4_frame_header` `:8463`, `svtd_p4_write_sps` `:8543`, `svtd_p4_frame_obu` `:8555`, `svtd_p4_drive` `:8575`, 12 cells `:8589-8614` |
| `tools/golden_gen/main_p4hdr.c` | 23 | 22 | 1,121 | new | G-P4HDR TU: `#include "composition.c"`; `main` calls `svtd_p4_drive` |
| `tools/golden_gen/expected_p4hdr.txt` | 12 | 12 | 1,155 | new | 12 rows; sha256 `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392` |
| `tools/golden_gen/CMakeLists.txt` | 128 | 115 | 6,778 | +8 lines | `golden_p4hdr` target (MSVC `/W3 /WX-` from the parent block) |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,216 | 1,101 | 109,468 | +147 lines | section 8 P4-1 execution notes |

`svtd_p4` walk (the independent side of oracle B): writes the AV1 spec bit
order directly, no l7/l8 call. `svtd_p4_sps_payload` (`composition.c:8416`):
profile MAIN, `still_picture`, `reduced_still_picture_header=0`,
timing/initial-display-delay 0, operating point 0 level 2.0,
`frame_width_bits`/`frame_height_bits` derived from the max dims (ceiling
log2, min 1), max dims, feature bits (filter intra 1, intra edge 1, inter
features 0, superres per cell, cdef 0, restoration 0), the spec 5.5.2 color
section (high_bitdepth 0, mono bit, color_description 0, color_range 1, and
for non-mono chroma_sample_position 0 + separate_uv_delta_q 0), film grain 0,
trailing bits. `svtd_p4_frame_header` (`:8463`): shown KEY_FRAME,
`disable_cdf_update=0`, `allow_screen_content_tools=0`,
`frame_size_override_flag` = (frame dims != max dims or resize),
`render_and_frame_size_different`, superres (`use_superres` 0 for denom 8,
else 1 + 3-bit `coded_denom-9`), refresh_frame_context DISABLED bit, tile
info (uniform flag + terminator 0 when `max_log2_cols/rows > 0`,
`sb_cols > 1` / `sb_rows > 1`), quantization (base_q_idx 8 bits, Y delta 0,
U/V deltas only for non-mono, qmatrix 0, segmentation 0), non-lossless
loopfilter zeros + `delta_q_present` 0 + `tx_mode_select` 0, and
`reduced_tx_set` 1. `svtd_p4_write_sps` (`:8543`) and `svtd_p4_frame_obu`
(`:8555`) use the already-listed `write_obu_header`/uleb/TD extracts for the
packetizer shells; `svtd_p4_drive` (`:8575`) emits each cell as TD + SPS +
OBU_FRAME (plus TD + OBU_FRAME for the 2-frame cell).

Oracle A - zero-invention oracle (`test_p4_1_header_config.cpp:758`; 1 case
/ 141 assertions). No per-artifact config table: an independent bit reader
parses the committed bytes (OBU shell, SPS, keyframe v1/v2/v3 22/40/42-bit
walks, inter v3..v6 88/89-bit walks incl. refresh mask, 7 ref indices, HP MV,
interp filter, motion-mode switch, hybrid-pred bit, warped flag, 7-ref
global motion wmtype + TRANSLATION/ROTZOOM primitive decode, reduced_tx_set)
into `StreamConfig`/`FrameConfig`; any unsupported pattern fails the parse
loudly. `writeSequenceHeaderObu` / `writeFrameHeaderObu` / `assembleStream`
re-encode it:

| # | artifact | bytes | frames | SPS OBU | parse walk | SPS re-encode | full stream re-encode |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | `structural_keyframe.obu` | 66 | 1 | 11 | keyframe v2 (32x32 mono) | byte-identical | byte-identical |
| 2 | `structural_keyframe_d4.obu` | 33 | 1 | 10 | keyframe v2 (grayscale) | byte-identical | byte-identical |
| 3 | `structural_keyframe_d8.obu` | 30 | 1 | 10 | keyframe v2 (grayscale) | byte-identical | byte-identical |
| 4 | `structural_keyframe_d16.obu` | 43 | 1 | 11 | keyframe v2 (grayscale) | byte-identical | byte-identical |
| 5 | `structural_keyframe_d64.obu` | 440 | 1 | 11 | keyframe v2 (grayscale) | byte-identical | byte-identical |
| 6 | `structural_keyframe_color4.obu` | 214 | 1 | 11 | keyframe v3 (42-bit, color) | byte-identical | byte-identical |
| 7 | `structural_keyframe_color8.obu` | 161 | 1 | 11 | keyframe v3 (42-bit, color) | byte-identical | byte-identical |
| 8 | `structural_keyframe_color16.obu` | 136 | 1 | 11 | keyframe v3 (42-bit, color) | byte-identical | byte-identical |
| 9 | `structural_keyframe_color32.obu` | 165 | 1 | 11 | keyframe v3 (42-bit, color) | byte-identical | byte-identical |
| 10 | `structural_inter_64.obu` | 198 | 2 | 11 | inter v3 (88-bit) | byte-identical | byte-identical |
| 11 | `structural_inter_64_g32.obu` | 167 | 2 | 11 | inter v3 (88-bit) | byte-identical | byte-identical |
| 12 | `structural_inter_search64.obu` | 194 | 2 | 11 | inter v4 (allow HP, tx_mode_select 1) | byte-identical | byte-identical |
| 13 | `structural_inter_search64_g32.obu` | 209 | 2 | 11 | inter v4 (allow HP, tx_mode_select 1) | byte-identical | byte-identical |
| 14 | `structural_inter_search64_compound.obu` | 211 | 3 | 11 | inter v5 (multi-ref/compound, tx_mode_select 1) | byte-identical | byte-identical |
| 15 | `structural_inter_search64_masked.obu` | 212 | 3 | 11 | inter v5 (masked compound, tx_mode_select 1) | byte-identical | byte-identical |
| 16 | `structural_inter_search64_obmc.obu` | 225 | 2 | 11 | inter v6 (88-bit, motion-mode switchable, tx_mode_select 1) | byte-identical | byte-identical |
| 17 | `structural_inter_search64_warped.obu` | 261 | 2 | 11 | inter v6 (89-bit, allow_warped, tx_mode_select 1) | byte-identical | byte-identical |
| 18 | `structural_inter_search64_gm.obu` | 962 | 2 | 11 | inter v6 + GM TRANSLATION, tx_mode_select 1 | byte-identical | byte-identical |
| 19 | `structural_inter_search64_gm_rot.obu` | 1,165 | 2 | 11 | inter v6 + GM ROTZOOM (19-byte header), tx_mode_select 1 | byte-identical | byte-identical |
| 20 | `structural_inter_search64_ifs.obu` | 209 | 2 | 11 | inter v6 + SWITCHABLE interp filter, tx_mode_select 1 | byte-identical | byte-identical |
| 21 | `structural_inter_search64_interintra.obu` | 307 | 2 | 11 | inter v6 + inter-intra SPS bit, tx_mode_select 1 | byte-identical | byte-identical |

Totals: 21/21 SPS OBUs and 21/21 full streams byte-identical; the parser
checks the SPS shell (TD 2 B + SPS OBU) and each frame's header bytes, then
`assembleStream` rebuilds TD + SPS + OBU_FRAME(s) (including tiles) over the
parsed config. The oracle reads the committed files only; no artifact is
modified. At P4-3b `03c417d` row 13 is the re-baselined B: 209 B,
`tx_mode_select = 1`, which the parser now reads into
`FrameConfig.txModeSelect` (`test_p4_1_header_config.cpp:366-367`) and
re-encodes byte-identically (21/21 still holds; l8 51/51 / 7,774, unchanged;
the P4-1 diff adds no CHECK/REQUIRE). Row 13 was 236 B / inter v4 (allow HP)
at `4ccbca6` - kept as the P4-1 history; ledger in the P4-3b slice 2
section. At P4-3b slice 3 `68a919d` rows 16-21 are the re-baselined
D/D2/E/E2/F1/F2: 225 / 261 / 962 / 1,165 / 209 / 307 B, each carrying
`tx_mode_select = 1` in its V6 header, and all 21/21 SPS + full-stream
re-encodes still hold (l8 51/51 / 7,774 unchanged; the slice-3 commit
changes no l8 source/test and the P4-1 oracle reads the new headers
byte-identically). Rows 16-21 were 272 / 301 / 1,630 / 1,724 / 234 / 323 B
at `4ccbca6` and `03c417d` - kept as history; ledger in the P4-3b slice 3
section. At P4-3b slice 4 `63f6f4f` rows 12/14/15 are the re-baselined
A/C/C2: 194 / 211 / 212 B with `tx_mode_select = 1` (A v4; C/C2 v5); all
21/21 SPS + full-stream re-encodes still hold (l8 51/51 / 7,774 unchanged;
slice 4 changes no l8 source/test; the P4-1 oracle reads the new headers
byte-identically). Rows 12/14/15 were 201 / 218 / 219 B at `4ccbca6`,
`03c417d` and `68a919d` - kept as history; ledger in the P4-3b slice 4
section. The P4-1 oracle's expected_rdo cross-reference is the 672,983 B /
6,615-line `expected_rdo.txt` at `6f7fde0` (sha
`a1d5f09b...acd94885`; at `63f6f4f` it was sha `CC0AE101...FB57E6` - see
the slice 4 and P4-3c sections).

Oracle B - `golden_p4hdr` 12-row table (`expected_p4hdr.txt` 12 rows /
1,155 B / sha256 `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`
at `4ccbca6`; cell order and values from `svtd_p4_drive`
`composition.c:8589-8614`; tile bytes are fixed patterns in
`composition.c:8576-8588`, not pictures - the cells pin headers, not encode
content):

| row | cell | max/frame | render | superres | mono | qidx | frames | SPS OBU | stream bytes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | `kf_128x64_q100` | 128x64 / 128x64 | same | off | 0 | 100 | 1 | 12 | 25 |
| 2 | `kf_192x128_q100` | 192x128 / 192x128 | same | off | 0 | 100 | 1 | 12 | 24 |
| 3 | `kf_176x144_q100` | 176x144 / 176x144 | same | off | 0 | 100 | 1 | 12 | 26 |
| 4 | `kf_128x64_render96x48_q100` | 128x64 / 128x64 | 96x48 | off | 0 | 100 | 1 | 12 | 28 |
| 5 | `kf_128x64_sr9_q100` | 128x64 / 128x64 | same | denom 9 | 0 | 100 | 1 | 12 | 24 |
| 6 | `kf_128x64_sr12_q100` | 128x64 / 128x64 | same | denom 12 | 0 | 100 | 1 | 12 | 23 |
| 7 | `kf_128x64_sr16_q100` | 128x64 / 128x64 | same | denom 16 | 0 | 100 | 1 | 12 | 23 |
| 8 | `kf_128x64_sr8_on_q100` | 128x64 / 128x64 | same | enable, denom 8 (`use_superres=0`) | 0 | 100 | 1 | 12 | 23 |
| 9 | `kf_128x64_mono_q100` | 128x64 / 128x64 | same | off | 1 | 100 | 1 | 11 | 23 |
| 10 | `kf_64x64_420_q0` | 64x64 / 64x64 | same | off | 0 | 0 | 1 | 11 | 20 |
| 11 | `kf2_128x64_q100` | 128x64 / 128x64 | same | off | 0 | 100 | 2 | 12 | 35 |
| 12 | `kf_176x144_mono_q100` | 176x144 / 176x144 | same | off | 1 | 100 | 1 | 12 | 23 |

(The `kf_192x128_q100` / `kf_176x144_q100` cells write the 2-bit tile-info
terminator pair; `kf_128x64_*` 1 bit; `kf_64x64_420_q0` none. Mono cells
write the 4-bit color section and skip the U/V delta pair; the q0 cell
writes the coded_lossless header with no loopfilter/tx_mode block. SPS OBU
column = 1-byte OBU header + 1-byte uleb + payload, parsed from the
committed rows: 128/192/176 color cells payload 10 -> 12 B; 64x64 and
128x64 mono payload 9 -> 11 B; 176x144 mono payload 10 -> 12 B.)

RED / GREEN / mutation (details and exact failure lines in the README P4-1
bullet): RED 1 C2039 `'monochrome': is not a member of
'entropy::HdrSeqHeader'` (`test_header_symbols.cpp:1590`); RED 2 C1083
`Cannot open include file: 'stream_writer.h'` (`test_p4_1_header_config.cpp:27`);
RED 3 new-cell replay `REQUIRE( in.good() )` false at
`test_p4_1_header_config.cpp(869)` before `expected_p4hdr.txt` existed (the
check is `:888` in the final file); RED 4 mutation `base_q_idx ^ 1` in
`buildFramePcs` -> oracle `frame 0 header byte 2 mismatch` + `stream
mismatch`, 2 cases / 2 failed (24 assertions, 22 passed), reverted. Two
defects the oracle/golden caught: `buildSeqHeader` must derive
`frame_width_bits`/`frame_height_bits` (the fso=1 walk reads them via
`write_frame_size`, `entropy_coding.c:2660`; the render cell emitted a
10-byte header with frame 128 written as 65); the `svtd_p4` walk's tile-info
terminator bits for `sb_cols`/`sb_rows` > 1 (the l7 `writeTileInfo` bytes
were right; the walk was corrected to the reference `get_tile_limits` /
`write_tile_info_max_tile` rule). GREEN: P4-1 6 cases / 477 assertions; l8
49/49 / 7,723 (was 43/7,246); l7 105/105 / 97,701 (was 103/97,676); ctest
20/20 @ 377.67 s (l4_intra 265.73 s). Guards at `56afbc2`: GATE 920,805 B /
442 lines diff 0; `expected_p4hdr` 12 rows diff 0; 21 `.obu` + 10 `.raw`
sha256 identical (F2 323 B sha `5D47245B...D013EE`); `expected_rdo` /
`expected_p2search` / `expected_p3rd` untouched.

P4-1 deviations / limits (as designed in `stream_writer.h` and section 8):
8-bit MAIN, single tile, shown KEY/INTER only; no segmentation / delta-q /
qmatrix / CDEF / restoration / film grain; loop filter zeros;
`TX_MODE_LARGEST`; `reduced_tx_set = 1`; primary_ref_frame NONE;
refresh_frame_context DISABLED; error_resilient 0; order hints off; level
carried as given (2.0 in every cell; derivation P4-2; > 3.3 adds the tier
bit via l7); mono subsampling 0/0 carrier convention; render resize sets
fso=1; superres width-only with min(16,w) clamp; `validateStream` refuses
configs outside the surface; `gmWmmat` consumed for non-identity wmtype
only; `tileColsLog2`/`tileRowsLog2` reserved/refused; v1..v6 untouched. Next
slices: P4-2 level fields (already wired in `buildSeqHeader`), P4-3 tile
bytes into `assembleFrameObu`/`assembleStream`, P4-4 tile plumbing, P4-6
N-frame layout, P4-8 emits through `assembleStream`.

### P4-8 `58afb59` (2026-12-18 04:36:43 -0500): Av1GpuEnc C ABI + av1_gpu_cli

Scope: `src/l20_api` (the C ABI + session over the existing 64x64 keyframe
walk) and `tools/cli` (y4m reader port, IVF writer port, `av1_gpu_cli`, new
ctest target `cli` = #21). Existing 21 artifacts, goldens and targets
untouched; root `CMakeLists.txt` +2 lines (`add_subdirectory(src/l20_api)` /
`add_subdirectory(tools/cli)` at `:42-43`). Commit stats: 15 files, +1,995
lines. Non-test src added 1,042 nb (l20 395 + cli 647); tests 654 nb.
Cumulative P4 non-test src added: 490 + 1,042 = 1,532 nb.

Files (LF lines / non-blank / bytes at `4ccbca6`):

| file | LF lines | non-blank | bytes | role |
| --- | --- | --- | --- | --- |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 116 | 98 | 5,001 | C ABI: `Av1GpuCfg` `:48`, `Av1GpuEnc` `:60`, `Av1GpuPacket` `:62`, `create` `:72`, `send_frame` `:81`, `receive_packet` `:89`, `recon` `:96`, `destroy` `:100`, `version` `:103`, `last_error` `:107`, `last_create_error` `:110`; version 0.4.0 `:30-33`; rc codes `:36-42`; chroma `:45-46`; additive `chroma`/`bit_depth` tail fields |
| `src/l20_api/av1_gpu_enc.cpp` | 311 | 289 | 11,978 | `runKeyframe420` `:58` (encodeFrameChromaQ lumaB=64 -> assembleStream), `runKeyframeMono` `:118` (encodeFrameAuto64x64Q -> D1 mono SPS + generic writer -> assembleStream), `create` `:170` (refusals `:172-207`), `send_frame` `:224`, `receive_packet` `:277`, `recon` `:288`, `destroy` `:309` |
| `src/l20_api/CMakeLists.txt` | 8 | 8 | 524 | `av1_api` static library + include dir |
| `CMakeLists.txt` (root) | 52 | 47 | 1,660 | +2 lines: subdirectories `src/l20_api`, `tools/cli` `:42-43` |
| `tools/cli/y4m_reader.h` | 72 | 61 | 2,201 | `Y4mInfo` `:21`, `Y4mError` `:31`, `parseY4mHeader` `:52`, `readY4mFile` `:67`, `parseY4mBytes` `:70`; named deviations `:9-18` |
| `tools/cli/y4m_reader.cpp` | 206 | 193 | 9,019 | port of `Source/App/app_input_y4m.c` (255 nb + .h 19 nb): W/H/F/I/A/C/X parse, 8-bit 420 variants + mono, FRAME markers, multi-frame |
| `tools/cli/ivf_writer.h` | 34 | 27 | 1,597 | `ivfStreamHeader` / `ivfFrameHeader` / `writeIvfFile` |
| `tools/cli/ivf_writer.cpp` | 82 | 72 | 3,489 | port of `Source/App/app_output_ivf.c` (50 nb + .h 17 nb): `ivfStreamHeader` `:31` (32-byte DKIF/AV01, fourcc `0x31305641` `:9`/`:40`, le16 dims, le32 rate/scale/count), `ivfFrameHeader` `:49` (12 bytes: le32 byte count + le64 `ivf_count`), `writeIvfFile` `:56` (count patched at close) |
| `tools/cli/cli_main.cpp` | 290 | 272 | 10,675 | `cliMain` `:93`: `-i/-o/--qp/--recon/--bench/--version`; container by extension; exit codes `:35-39`; recon append `:248-254`; bench `:280-286`; version `:101-105` |
| `tools/cli/cli.h` | 8 | 7 | 263 | `cli::cliMain` declaration |
| `tools/cli/main.cpp` | 3 | 2 | 87 | one-line `main` wrapper |
| `tools/cli/CMakeLists.txt` | 15 | 13 | 826 | `av1_cli` static lib, `av1_gpu_cli` exe, `av1_cli_tests` + ctest `cli` (#21) |
| `tools/cli/tests/test_cli.cpp` | 681 | 649 | 30,028 | 8 cases / 1,916 assertions; case anchors `:140`, `:209`, `:290`, `:361`, `:519`, `:582`, `:605` |
| `tools/cli/tests/test_harness.cpp` | 6 | 5 | 121 | doctest main + runner-boot case (the 8th case) |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,216 | 1,101 | 109,468 | +161 lines P4-8 execution notes |

C ABI contract (P4-8 surface: single-frame keyframe over the existing
64x64 walk):

| symbol / behavior | contract |
| --- | --- |
| `av1_gpu_enc_create(Av1GpuCfg)` | single-frame keyframe session; NULL + `last_create_error()` reason on invalid/unsupported config: 64x64 only (`av1_gpu_enc.cpp:176-179`), 8-bit only (`:180-183`), chroma 420/mono (`:184-187`), qp 1..255 with qp 0 (lossless) refused (`:188-195`), bitrate/crf refused (`:196-199`), preset refused (`:200-203`), gop_size 0/1 (`:204-207`), fps 0/0 -> 30/1 (`:214-215`); `chroma`/`bit_depth` are additive cfg tail fields |
| `av1_gpu_enc_send_frame` | queues/encodes one host frame (y; u/v for 4:2:0, NULL for mono; strides NULL or {y,u,v} >= plane widths; pts returned with packet); a second send on one session returns `ERR_STATE`; returns OK or negative error + `last_error()`; `runKeyframe420`/`runKeyframeMono` encode synchronously and keep the tapped recon |
| `av1_gpu_enc_receive_packet` | OK + buf/size/pts once; `AGAIN` when no frame sent; `EOF` after the packet was returned; buffer owned by encoder until next send/receive/destroy |
| `av1_gpu_enc_recon` | P4-8 additive: after a successful send, returns the reconstructed planes (`*u`/`*v` NULL for mono) + width/height for `--recon`; `ERR_STATE` before any frame |
| `av1_gpu_enc_version` / `_last_error` / `_last_create_error` | additive accessors: `CUSV1_VERSION_STRING` `"0.4.0"`; last error strings never NULL |
| `av1_gpu_enc_destroy` | NULL is a no-op |

CLI: `av1_gpu_cli -i in.y4m -o out.obu|out.ivf [--qp N] [--recon out.raw]
[--bench] [--version]`; default qp 100; container by output extension
(`.ivf` = DKIF/AV01 container, `.obu` = raw OBU temporal unit(s), reference
`app_config.c:422-423`); `--recon` writes raw video (Y U V for 4:2:0, Y for
mono); `--bench` prints one measured wall-clock line (no perf claim);
`--version` prints `av1_gpu_cli 0.4.0` + ABI line. Exit codes 0 ok / 2 usage
/ 3 input parse / 4 encode / 5 write (`tools/cli/cli_main.cpp:35-39`).

Tests: `cli` 8 cases / 1,916 assertions (7 `test_cli.cpp` cases + the
runner-boot case): `y4m header parse grid` `:140` (9 good + 23 bad),
`y4m frame reader: frames, mono, truncation, garbage` `:209`, `IVF header
bytes (32+12, le fields, DKIF/AV01)` `:290`, `Av1GpuEnc C ABI
create/send/receive/recon/destroy` `:361`, `CLI 64x64 4:2:0 q100 keyframe ==
structural_keyframe_color32.obu` `:519`, `CLI 64x64 mono q100 keyframe ==
structural_keyframe_d64.obu` `:582`, `CLI bad-input error codes` `:605`.

RED / failures observed while landing:

1. First `av1_api` compile: C2143/C2059 syntax errors at
   `src/l7_entropy/inter_symbols.h:48-49` (`SWITCHABLE = SWITCHABLE_FILTERS
   + 1`): `pipeline.h` pulls `l16_rdo/rate_est.h` and its
   `SWITCHABLE_FILTERS` macro before `inter_symbols.h`. Fixed by including
   `stream_writer.h` (`header_symbols.h` -> `inter_symbols.h`) before
   `pipeline.h` in the production TU (the `inter_rate_bridge.h:13-16`
   precedent) - the production TU owns the order, not the test.
2. Discriminating mutations (captured before the commit, then reverted and
   rebuilt green): (a) `ivf_writer.cpp` fourcc `0x31305641` -> `0x31305642`:
   `IVF header bytes` fails `CHECK_EQ((int)hdr[i], (int)wantHdr[i])` at the
   fourcc bytes + the file-bytes check (2 failures of 115 assertions in the
   filtered pair); (b) `runKeyframeMono` `StreamConfig.monochrome` 1 -> 0:
   `CLI 64x64 mono q100 keyframe == structural_keyframe_d64.obu` fails
   `REQUIRE(got.size() == artifact.size())` (mono header then sizes differ).
3. First green run exposed one test-side bug (not product): the IVF file
   test compared all 32 header bytes against the 7-frame header while
   `writeIvfFile` correctly patches the count to 2; fixed to compare bytes
   0..23 + 28..31 and pin 24..27 = 2.

Gates (measured):

| gate | measured result |
| --- | --- |
| CLI 420 `.obu` | 165 B == `structural_keyframe_color32.obu`; C ABI with non-tight strides (68/36/36) yields the same packet (pts 7 pass-through, second send = `ERR_STATE`, second receive = `EOF`) |
| `--recon` 420 | 6,144 B == first 6,144 B of committed `inter_search64_ifs_recon.raw` (diff 0/6,144) |
| CLI mono `.obu` | 440 B == `structural_keyframe_d64.obu`; mono `--recon` 4,096 B (Y only) |
| `.ivf` | 209 B = 32-byte DKIF/AV01 (64x64, rate 30, scale 1, count 1) + 12-byte frame header (165 le32 + ts 0) + 165-byte TU; unit test pins every le field, the 12-byte timestamp split (le64) and the count patch |
| ffmpeg 8.0.1-full_build (libdav1d default + `-c:v libaom-av1`) | `-i cs4_420.obu -f null -`, `-i cs4_420.ivf -f null -`, `-i d64_mono.obu -f null -` exit 0; raw decodes: both decoders 420 6,144 B diff 0/6,144 vs `--recon`; mono gray 4,096 B diff 0/4,096; `ffprobe -count_frames` `nb_read_frames=1` for `.obu`, `.ivf`, mono `.obu`; `ivf stream: width=64 height=64 pix_fmt=yuv420p`; `aomdec` absent -> SKIP |
| `--bench` / `--version` | `bench: frames=1 bytes=165 encode_ms=0.995 fps=1004.6` (one run, no perf claim); `--version` prints `av1_gpu_cli 0.4.0` + ABI line |
| bad-input exit codes | 2 usage (no args, missing -i/-o, unknown flag, bad output extension, missing/invalid `--qp`); 3 input (missing file, non-y4m header, truncated frame, 10-bit y4m, header-only); 4 encode (`--qp 0`, 128x128, 2-frame y4m); 5 write (missing output directory) |
| Lead independent smoke (2026-12-18, `build/cli_smoke`) | custom 64x64 4:2:0 y4m -> `out.obu` 327 B, `out.ivf` 371 B (= 32 + 12 + 327), `rec.raw` 6,144 B; ffmpeg 8.0.1 (default libdav1d) and `-c:v libaom-av1` both exit 0, 6,144 B, decoded == recon 0 differing; re-hashed at this docs pass: `dec.obu.yuv` / `dec.ivf.yuv` / `dec.libaom.yuv` are 6,144 B each and byte-equal to `rec.raw`; `out.ivf[44..370] == out.obu` |

ffmpeg routes (paths and evidence):

| input | decoder | result |
| --- | --- | --- |
| `cs4_420.obu` (165 B) | libdav1d (default) | exit 0; raw 6,144 B; F0.Y/U/V 0 differing vs `--recon` |
| `cs4_420.obu` (165 B) | `-c:v libaom-av1` | exit 0; raw 6,144 B; F0.Y/U/V 0 differing |
| `cs4_420.ivf` (209 B) | libdav1d / libaom-av1 | exit 0; raw 6,144 B; F0.Y/U/V 0 differing; `ivf stream: width=64 height=64 pix_fmt=yuv420p` |
| `d64_mono.obu` (440 B) | libdav1d / libaom-av1 | exit 0; gray raw 4,096 B; F0.Y 0 differing |
| Lead smoke `out.obu` (327 B), `out.ivf` (371 B) | libdav1d / libaom-av1 | exit 0; 6,144 B each; decoded == recon 0 differing |

Guards at `58afb59`: GATE 920,805 B / 442 lines diff 0; `expected_p4hdr` 12
rows diff 0; 21 `.obu` + 10 `.raw` sha256 identical; `expected_rdo` /
`expected_p2search` / `expected_p3rd` untouched; full ctest 21/21, 0 failed,
379.94 s (l4_intra 267.76 s, l5_motion 22.61 s, pipeline ~73 s, `cli` 0.05 s
= 8 cases / 1,916 assertions). P4-8 touched no l5/l6/l7/l8/l9/l10/l11..l19
source; `src/l20_api` + `tools/cli` are new; root `CMakeLists.txt` only
adds the two subdirectories.

P4-8 deviations / limits: 64x64 only (existing keyframe walks: 4:2:0
`encodeFrameChromaQ` lumaB=64; mono `encodeFrameAuto64x64Q`); other
geometries -> encode error 4 (P4-3), multi-frame -> 4 (P4-6); single-frame
all-intra path only (no inter, no tiles, no RC, no filters). The brief's
"64x64 q100 keyframe equals `structural_keyframe.obu`" cannot hold as
written: `structural_keyframe.obu` is the 32x32 mono D1 artifact (66 B; SPS
max_frame 32x32, parsed by the P4-1 oracle); the committed 64x64 q100
artifacts `structural_keyframe_color32.obu` (4:2:0, 165 B) and
`structural_keyframe_d64.obu` (mono, 440 B) are the gate (byte-identical).
qindex 1..255 accepted; only q100 decode-gated this round; qp 0 refused
(P4-9); bitrate/crf/preset/gop>1 refused (P4-12 / P4-6); bit_depth must be 8
(P4-10); chroma 420 or mono only. C ABI additive extensions named above;
host planes only (no CUDA/hwcontext yet); one frame per session; send_frame
encodes synchronously. `.obu` is the raw concatenation of emitted temporal
units; `.ivf` frames carry the complete TU; IVF timestamps are the frame
index (`ivf_count`), not the pts. y4m reader deviations are listed in
`tools/cli/y4m_reader.h:9-18`. Test scratch under `build/cli_test_tmp` because on this
host a sandboxed test process was denied writes under `%TEMP%`
(`create_directories` ec=5); an environment fact, not product behavior.
Handoff: P4-2 adds a level field/hook to `Av1GpuCfg`; P4-3 swaps the keyframe
walks behind the session; P4-6 adds the frame loop/slot table/RPS; P4-11
drives the CLI + `--recon`; P4-12 wires crf/bitrate.

### P4-11 `4ccbca6` (2026-12-18 04:48:18 -0500): decode conformance matrix harness

Scope: two new tools + the generated matrix; no `src/`, test, CMake, golden
or artifact change. Commit stats: 4 files, +690 lines (tools/docs only).

Files (LF lines / non-blank / bytes / sha256 at `4ccbca6`):

| file | LF lines | non-blank | bytes | sha256 | role |
| --- | --- | --- | --- | --- | --- |
| `tools/verify_stream.ps1` | 196 | 190 | 9,222 | `1554F0A9883296F6...` | generic decode + per-frame/per-plane content verification |
| `tools/conformance_matrix.ps1` | 332 | 319 | 19,678 | `43FB07075417C4DF...` | matrix generator (A/B/C + summary) |
| `docs/conformance_matrix_2026-12-18.md` | 59 | 49 | 9,607 | `2FA91435920B127D4B8D5E56B2D4F5C81BFA1FE4B28D5D1D01F0CD963355ECDE` | generated evidence (LF, ASCII); do not hand-edit |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,216 | 1,101 | 109,468 | - | +103 lines P4-11 execution notes |

`tools/verify_stream.ps1` (generalizes `tools/verify_decode4.ps1`, which
hardcodes the 21 artifact paths/modes): parameters `:18-32` (`-Stream
-Width -Height -Frames -BitDepth -Chroma 420|mono -ReconRaw
-ExpectLosslessSource -Grain -Decoders libdav1d,libaom -Cell -RowOut
-ScratchDir`); raw layouts 4:2:0 = Y U V, mono = Y, 8-bit and 10/12-bit LE
(`yuv420p10le`/`gray10le` etc., `:48-65`); per-decoder loop `:122-196`
(`libdav1d` default; `libaom`/`libaom-av1` -> `-c:v libaom-av1`; `av1` ->
`-c:v av1`; unknown -> exit 1 with `FAIL: unknown decoder`); ffmpeg exit
nonzero -> `FAIL: ... decode exit N`, overall 3; raw size != frames x
frameBytes -> overall 5; per-frame/per-plane diff vs recon raw or lossless
source frames (`:155-182`; `diffs=[F0.Y:.. F0.U:.. F0.V:..]`); content diff
-> overall 6; PASS prints `PASS: <cell> <dec> decoded=<n> ref=<label>
diffs=[...]`; row output `-RowOut`; exit 0/1/2/3/5/6 (`:16-17`, `:42-45`,
`:127-196`). Comma splitting at `:35-37` accepts both `-Decoders
libdav1d,libaom` (the `pwsh -File` literal) and separate elements.

`tools/conformance_matrix.ps1`: header/params `:1-27` (`-OutFile`,
`-ScratchDir`, `-NoWrite`; default output
`docs\conformance_matrix_2026-12-18.md`, scratch
`build\verify_tmp\matrix`); ffmpeg/CLI discovery `:37-44`; Section A loop
`:82-136`: for each of the 21 committed artifacts in order A-01..A-21
(`structural_keyframe.obu`, d4, d8, d16, d64, color4, color8, color16,
color32, inter_64, inter_64_g32, inter_search64, inter_search64_g32,
compound, masked, obmc, warped, gm, gm_rot, ifs, interintra):
`verify_decode4.ps1` (exit 0 + `CONTENT 1:1` count), libaom-av1 null decode
`-c:v libaom-av1 -f null -` exit 0, `aomdec --summary` when on PATH else
`aomdec: SKIP (absent)` in the checks; row verdict FAIL if any of the three
checks fails. Section B `:138-249`: builds the CS4 64x64 4:2:0 and FS5b
64x64 mono y4m fixtures in scratch (`:143-176`), runs `av1_gpu_cli` for
B-01 `.obu` 420 / B-02 `.ivf` 420 (with `--recon`), B-03 mono `.obu` (with
`--recon`), artifact-identity comparisons vs the committed goldens, B-04 a
synthetic IVF wrapper (32 + 12 + color32 `.obu`, built at `:235-242`), B-05
F1 IFS (234 B, 2 frames) and B-06 F2 inter-intra (323 B, 2 frames) against
the committed recon raws; each through `verify_stream.ps1` with
`-Decoders libdav1d,libaom` (`Cli-Check` `:59-77`). Section C `:251-286`:
ST-01 truncated stream (`bad_trunc.obu`, first 100 B of `cs4_420.obu`) must
be nonzero (`verify_stream` exit 3); ST-02 wrong recon raw (`bad_recon.raw`,
byte 0 flipped) must be exactly exit 6; ST-03 non-AV1 input (`cs4_420.y4m`
as `-Stream`) must be nonzero (exit 6). Matrix writer `:288-327` emits header
+ Sections A/B/C + Summary; `-NoWrite` suppresses the file; exit 0 only
when every row PASS and the CLI exists, 1 on any FAIL or missing CLI; 2 if
ffmpeg is missing; 3 if the CLI exe is missing (Section B SKIP rows, Section
A still runs; header records `(NOT BUILT -> Section B SKIP)`).

Measured matrix at `4ccbca6` (commit-message and Lead-verified; not re-run
at this docs pass): `matrix: PASS 30 FAIL 0 SKIP 0` (Section A 21, Section B
6, Section C 3), exit 0. Section A: 21/21 `verify_decode4` exit 0 (mono
keyframes 1 `CONTENT 1:1` line each, color keyframes 4, inter 6 or 9),
21/21 libaom-av1 null decode exit 0, aomdec absent -> SKIP on all 21 rows
and in the header. Section B: B-01 165 B artifact-identical to
`structural_keyframe_color32.obu`; B-02 `.ivf` 209 B = 32+12+TU; B-03 mono
440 B artifact-identical to `structural_keyframe_d64.obu`; B-04 synthetic
IVF 209 B; B-05 F1 234 B / B-06 F2 323 B (2 frames each): libdav1d +
libaom decoded per frame/plane diffs 0 (6,144 B 420 / 4,096 B mono /
12,288 B 2-frame). Section C: ST-01 exit 3; ST-02 exit 6; ST-03 exit 6.

| section | rows | content | verdict |
| --- | --- | --- | --- |
| A - committed artifacts | A-01..A-21 | 21 artifacts (9 keyframes + 12 inter): `verify_decode4` content-1:1 + libaom null decode + aomdec optional | 21 PASS, 0 FAIL |
| B - CLI + synthetic IVF + committed F1/F2 | B-01..B-06 | CLI 420 `.obu`/`.ivf`, mono `.obu`, synthetic IVF, F1 IFS, F2 inter-intra via `verify_stream` (libdav1d + libaom) | 6 PASS, 0 FAIL |
| C - known-bad self-tests | ST-01..ST-03 | truncated stream, wrong recon raw, non-AV1 input must be rejected | 3 PASS, 0 FAIL |
| summary | 30 | `rows: PASS 30, FAIL 0, SKIP 0` | exit 0 |

`docs/conformance_matrix_2026-12-18.md` rows: 59 lines / 9,607 B / sha256
`2FA91435920B127D4B8D5E56B2D4F5C81BFA1FE4B28D5D1D01F0CD963355ECDE`; header
records ffmpeg 8.0.1-full_build (libdav1d default; `-c:v libaom-av1`
cross-decode), `aomdec: absent on PATH -> every aomdec check is SKIP
(recorded, not silently skipped)`, the built CLI path, and the 21 + CLI +
self-test targets; Section A 21 rows, Section B 6 rows, Section C 3 rows,
Summary 2 bullets; the Section B notes repeat the artifact identities and
the `--recon` == first 6,144 B of `inter_search64_ifs_recon.raw` pin.

RED / harness defects caught before landing:

1. First matrix run: `matrix: PASS 23 FAIL 7` (exit 1). Six Section B rows
   printed `FAIL: unknown decoder libdav1d,libaom`: `pwsh -File` passes
   `-Decoders libdav1d,libaom` as ONE literal string; `verify_stream` now
   splits comma lists.
2. The first ST-03 was "IVF frame byte count +7" and `verify_stream`
   returned exit 0: ffmpeg ignored the over-declared count and decoded the
   payload correctly, so that known-bad was not discriminating. Replaced by
   a non-AV1 input (deterministic nonzero); ST-01 (truncation, exit 3) /
   ST-02 (wrong recon, exit 6) pin decode-failure and content-mismatch
   discrimination.
3. `verify_stream` smoke before the matrix: F1 artifact (2 frames) vs
   committed IFS raw -> libdav1d and libaom both `decoded=12288
   ref=recon-raw diffs=[F0.Y:0 F0.U:0 F0.V:0 F1.Y:0 F1.U:0 F1.V:0]`.
After fixes: `PASS 30 FAIL 0 SKIP 0`, exit 0.

Guards at `4ccbca6`: no build-input change; GATE 920,805 B / 442 lines diff
0; 21 `.obu` + 10 `.raw` sha256 identical; `expected_p4hdr` 12 rows diff 0;
`expected_rdo` / `expected_p2search` / `expected_p3rd` untouched; full ctest
21/21, 0 failed, 379.86 s (l4_intra 268.26 s, l5_motion 22.63 s, `cli` 0.05
s) on the unchanged build.

P4-11 deviations / limits: libdav1d content-1:1 for the 21 committed
artifacts is delegated to `tools/verify_decode4.ps1` (authoritative
per-mode expected content); `verify_stream` does the byte-level
per-frame/per-plane diffs for streams with committed/`--recon` raws
(Section B). `-Grain` accepted for future film-grain cells but unused (no
grain artifact yet); `-ExpectLosslessSource` implemented (y4m header +
frame parse, decoded == source per frame), first exercised by P4-9; no
lossless stream at P4-11. The matrix is a self-test/evidence generator, not
a ctest target (needs ffmpeg + a built CLI, ~30 s); ctest list stays 21. The
per-row `aomdec: SKIP (absent)` cells are machine-generated from PATH; a row
whose only aomdec check SKIPs is still PASS and the summary's SKIP counter
counts row verdicts (0 with aomdec absent). Source-comment note: the
Section C comments at `tools/conformance_matrix.ps1:255`, `:267`, `:278` label the
cells `C-01`/`C-02`/`C-03` while the emitted rows are `ST-01`/`ST-02`/`ST-03`
(`:265`, `:276`, `:285`); the emitted `ST-*` names are authoritative.
`tools/verify_stream.ps1:188` prints a `PASS: ...` line before the `FAIL: ...
content mismatch` line on a content-mismatch run; the verdict is the exit
code (6), pinned by ST-02. Handoff: extend the matrix for P4-3/P4-4/P4-6/
P4-9/P4-10/P4-12 cells (`--recon` raw, `-Frames`, `-Chroma mono`,
`-BitDepth 10|12`, `-ExpectLosslessSource`); Section A rows stay the
artifact regression matrix.

### P4 measurement / count notes (anchored at `4ccbca6`)

- `expected_p4hdr.txt` is 1,155 B / 12 rows at `56afbc2` and at `4ccbca6`
  (sha256 `1D2A0A78...0EC392`); the P4-1 commit message and design note say
  1,143 B. Measured blob and live `golden_p4hdr` (1,155 B, diff 0) win.
- `tools/conformance_matrix.ps1` is 332 lines / 319 non-blank / 19,678 B at
  `4ccbca6`; the P4-11 commit message, design note and `AGENTS.md` say 318
  non-blank / 19,590 B. No commit after `4ccbca6` touches the file; measured
  blob wins.
- `tools/verify_stream.ps1` is 196 lines / 190 non-blank / 9,222 B (matches
  the message). `docs/conformance_matrix_2026-12-18.md` is 59 lines /
  9,607 B / sha256 `2FA91435...55ECDE` (matches).
- P4-1 "+26/-2 nb" is added/deleted non-blank (l7 h +4, cpp +22 added / -2
  deleted; net +24; numstat +26/-2). P4-1 test/tools 1,333 nb (l8 test 962 +
  l7 test 94 + composition 243 + main_p4hdr 22 + expected 12; the l8
  `CMakeLists.txt` +3/-2 and `tools/golden_gen/CMakeLists.txt` +8 are not
  in that sum, as in the design note). Non-test P4-1 = 490 nb (26 + 464), so
  "non-test src added 490" counts added non-blank only; net non-test src
  added is 488.
- P4-8 non-test src = 1,042 nb (l20 395 = 98 + 289 + 8; cli 647 = 61 + 193 +
  27 + 72 + 272 + 7 + 2 + 13); tests 654 nb (649 + 5); root CMakeLists +2
  lines (47 nb after; not in the 1,042). P4-11 tools are 190 + 319 = 509
  non-blank (not src; not in the cumulative 1,532 nb).
- The 21-artifact zero-invention oracle spans 21 distinct files under
  `src/l8_bitstream/tests/goldens/`; the table's SPS OBU and byte counts are
  measured from the committed blobs (the P4-1 message's "21/21" and "1 case
  / 141 assertions" match the live `l8_bitstream` filter).

### P4-2 `b13fa88` (2026-12-18 05:11:30 -0500): level derivation

Scope: the verbatim SVT port of `does_level_match` (`entropy_coding.c:101-109`,
9 nb) + `set_bitstream_level_tier` (`:111-234`, 123 nb; 132 nb reference body
with citation comments) in `src/l7_entropy/header_symbols.{h,cpp}`; the
`StreamConfig.frameRate` + `level` inputs replacing `levelMajor`/`levelMinor`
and `buildSeqHeader` deriving `HdrSeqHeader.level_major`/`level_minor`/
`seq_tier`; `Av1GpuCfg` tail fields `level`/`max_width`/`max_height` + CLI
`--level`/`--sps-max WxH`; the compiled-SVT oracle `golden_p4lvl` (52 rows);
the 13th `expected_p4hdr` row (`kf_sps720p_64x64_q100`); the additive
SPS-max-1280x720 / level-4.0 64x64-frame keyframe artifact; matrix B-07/B-08.
Existing 21 `.obu` + 10 raws stay byte-identical. Commit stats: 25 files,
+1,348/-33 lines; non-test src added 302 non-blank (l7 181 = cpp 142 added /
3 deleted + h 39 added / 2 deleted; l8 31 = cpp 20/5 + h 11/6; l20 50 = cpp
42/4 + h 8; cli 40/1).

Files (LF lines / non-blank / bytes at `4d79008`, unless the anchor says
otherwise):

| file | LF lines | non-blank | bytes | P4-2 change | role |
| --- | --- | --- | --- | --- | --- |
| `src/l7_entropy/header_symbols.h` | 595 | 554 | 28,901 | +40/-2 lines (+39 nb / -2 nb) | `HdrBitstreamLevel` `:572`, `HdrLevelScs` `:576`, `HD_MAX_NUM_OPERATING_POINTS 32` `:571`, `doesLevelMatch` `:591`, `setBitstreamLevelTier` `:594`; `HdrSeqHeader.level_major`/`level_minor`/`seq_tier` `:151-155` already present |
| `src/l7_entropy/header_symbols.cpp` | 1,561 | 1,477 | 68,077 | +145/-3 lines (+142 nb / -3 nb) | `doesLevelMatch` `:1358` (`entropy_coding.c:101-109`); `setBitstreamLevelTier` `:1373` (`:111-234`; `{9, 3}` fallback `:1379`, explicit override `:1380-1382`, chain `:1383-1491`, 32-point loop `:1492-1495`); level/tier emit by the P4-1 writer `:1512`, `:1521-1523` |
| `src/l7_entropy/CMakeLists.txt` | 9 | 9 | 679 | +3/-1 lines | adds `test_p4_2_level.cpp` |
| `src/l7_entropy/tests/test_p4_2_level.cpp` | 141 | 132 | 5,589 | new | 3 cases / 539 assertions: oracle replay `:52` (REQUIRE 52 rows `:54`; `HdrLevelScs` `:61`), `doesLevelMatch` boundary grid `:94` (incl. 16384/16385 `:111-112` and `{9,3}` -> 31 `:82-84`), explicit override `:115` |
| `src/l8_bitstream/stream_writer.h` | 150 | 137 | 7,882 | +11/-6 lines (+11 nb / -6 nb) | `StreamConfig` `:40`; `frameRate` `:65`, `level` `:66` (encoding comment `:59-64`); `buildSeqHeader` `:111`; `stream_writer.h` keeps the 8-bit MAIN single-tile refusal comment `:20-37` |
| `src/l8_bitstream/stream_writer.cpp` | 366 | 347 | 16,697 | +20/-5 lines (+20 nb / -5 nb) | `validateStream` level gate `:62-68`, fps gate `:69`; `buildSeqHeader` fills the `HdrLevelScs` carrier and calls `entropy::setBitstreamLevelTier` `:169-180` |
| `src/l8_bitstream/CMakeLists.txt` | 11 | 10 | 762 | +2/-1 lines | adds `test_p4_2_level.cpp` |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,000 | 975 | 41,905 | +18/-5 lines (+18 nb / -5 nb) | 13th cell `kf_sps720p_64x64_q100` `:506`; parsed level re-fed explicitly `:171`; zero-invention oracle `:771` (was `:758` at `4ccbca6`); replay case `:899` (was `:886`), `REQUIRE(in.good())` `:901`; refusals `:971` |
| `src/l8_bitstream/tests/test_p4_2_level.cpp` | 176 | 167 | 5,415 | new | 2 cases / 47 assertions (live; the P4-2 message's "2 cases / 51 assertions" is the net l8 delta, which includes the 13th P4-1 cell's +4): `buildSeqHeader` derivation `:43` (auto 1280x720@30 -> 3.1, @60 -> 4.0; auto @60 == explicit 40 bytes; 64x64 -> 2.0; 1920x1080@30 -> 4.0; 4096x2176@30/60/120 -> 5.0/5.1/5.2; explicit 20/40/62/63), refusals `:136` (level 10/24/70, fps 0/-30/NaN; default 64x64 still 2.0) |
| `src/l8_bitstream/tests/goldens/structural_keyframe_sps720p.obu` | 1 | - | 169 | new binary | sha256 `B8B6FA94E3E97E383044BDC21B8D03BDC30CDB3123E8FB4EEF5A4FD5B44946F8` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 132 | 114 | 6,092 | +15/-7 lines (+15 nb / -7 nb) | P4-2 additive tail `level` `:72`, `max_width, max_height` `:73` (comment `:66-71`); ABI version `0.4.0` `:38-41` unchanged |
| `src/l20_api/av1_gpu_enc.cpp` | 476 | 451 | 20,281 | +138/-11 lines (+135 nb / -11 nb) | level validation `:334-345`, max-dims validation `:346-367` (>= width/height, <= 4096, <= 2304 SBs), `sc.level`/`maxWidth`/`maxHeight` in both pinned paths `:132-137`, `:180-185` (and `:245-250` in the P4-3 grid path) |
| `tools/cli/cli_main.cpp` | 336 | 316 | 12,747 | +42/-1 lines (+40 nb / -1 nb) | `parseLevel` `:65-72`, `parseMaxDims` `:76-85`, usage `:90-98`, options `:168-177`, `cfg.level`/`max_width`/`max_height` `:236-238` |
| `tools/cli/tests/test_cli.cpp` | 908 | 869 | 40,921 | +86/-0 lines (+81 nb) | P4-2 case `:649-711` (CLI `--sps-max 1280x720 --level 40 --recon` == artifact byte-for-byte, recon 6,144 B, auto 3.1 differs, ABI same); bad-input refusals `:816-832` (malformed `--level`/`--sps-max` -> 2; `--level 99`, `--sps-max 32x32` -> 4) |
| `tools/golden_gen/p4lvl_shims.h` | 49 | 42 | 1,734 | new | minimal carriers: `MAX_NUM_TEMPORAL_LAYERS 8` / `MAX_NUM_SPATIAL_LAYERS 4` / `MAX_NUM_OPERATING_POINTS 32` `:20-22`; `BitstreamLevel` `:25-28`; `SvtdP4LvlSeqHeader` `:31-37`; `SequenceControlSet` `:40-47`; verbatim field names; no arithmetic |
| `tools/golden_gen/extract_p4lvl.ps1` | 77 | 67 | 3,479 | new | extracts VERBATIM `does_level_match` (`entropy_coding.c:101-109`) and `set_bitstream_level_tier` (`:111-234`) into `svt_p4lvl_gen.c`; fails loudly if a symbol is missing; LF-only write |
| `tools/golden_gen/svt_p4lvl_gen.c` | 148 | 144 | 6,706 | new (generated, committed) | provenance comments `:12` (`does_level_match`, reference :101) and `:23` (`set_bitstream_level_tier`, reference :111); no textual substitution |
| `tools/golden_gen/main_p4lvl.c` | 116 | 112 | 5,323 | new | only TU (`#include "svt_p4lvl_gen.c"` `:20`); 52-row table `:30-85`; row emit `:87-115`; `op` homogeneity count `:101-111` |
| `tools/golden_gen/expected_p4lvl.txt` | 52 | 52 | 2,462 | new | 52 rows; sha256 `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`; LF, ASCII |
| `tools/golden_gen/expected_p4hdr.txt` | 13 | 13 | 1,261 | +1 row (+106 B) | 13th row `kf_sps720p_64x64_q100 27 12 00 0a 0b 10 00 00 42 a6 7f d9 e6 0c 08 40 32 0a 12 0f c3 f6 c8 00 00 02 ab cd`; first 12 rows byte-identical; sha256 `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A` |
| `tools/golden_gen/composition.c` | 8,647 | 8,271 | 452,053 | +13/-1 lines (+13 nb / -1 nb) | at `4d79008`: `SvtdP4Cell.seq_level_idx`/`seq_tier` `:8400-8403`; `svtd_p4_sps_payload` `:8420` writes `c->seq_level_idx` 5 bits `:8428` and the tier bit when `((seq_level_idx >> 2) + 2) > 3` `:8429-8431` (`:8432` tier value); `svtd_p4_drive` `:8582`; 13 cells `:8597-8626`, 13th `:8622-8625`; walk `:8389-8648` |
| `tools/golden_gen/CMakeLists.txt` | 135 | 121 | 7,186 | +7 lines (+6 nb) | `golden_p4lvl` target `:33-38` (`main_p4lvl.c`; include dir current source) |
| `tools/conformance_matrix.ps1` | 379 | 362 | 22,965 | +30/-3 lines (+28 nb / -3 nb) | `Cli-Check` generalized to `Cli-CheckWH` `:62`/`:65`; B-07/B-08 cells `:258-282` (CLI 1280x720-SPS level-4.0 stream; committed artifact vs CS4 F0 recon); note: this row's blob is the `4d79008` total; the script also carries P4-3's +25/-5 |
| `docs/conformance_matrix_2026-12-18.md` | 61 / 51 / 10,558 at `b13fa88` | - | - | +3/-1 lines (+3 nb / -1 nb) | P4-2 matrix 32 rows (A 21, B 8, C 3); sha256 `EC6C3A13E34446CF7AB4D394F00EF72144F5C75CED8E2D0EEA330C3BBD8CF8B7`; final `4d79008` blob is 66 lines / 56 nb / 12,955 B |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,334 | 1,212 | 116,766 at `b13fa88` | +118 lines (+111 nb) | P4-2 execution notes |

Commit stats and counts: `+1,348/-33` lines over 25 files; test/tools added
non-blank: l7 test 132, l8 test 167, `test_p4_1` +18, `test_cli` +81, matrix
+28, generator 417 (main_p4lvl 112, p4lvl_shims 42, extract 67, svt_p4lvl_gen
144, expected_p4lvl 52), composition +13, expected_p4hdr +1, CMake +6;
non-test src added 302 (l7 181, l8 31, l20 50, cli 40).

Oracle: `golden_p4lvl` row layout `<id> <maxW> <maxH> <fps>
<explicitLevel> <major> <minor> <tier> <op>`. `explicitLevel` is the
reference `static_config.level` encoding (0 = derive, 20..63 =
major*10+minor); `tier` is `seq_header.operating_point[0].seq_tier`; `op`
is the number of the 32 operating points that received the identical
`{level, tier}` (32; a negative count means the 32 disagree). Whole 52-row
table at `4d79008`:

| # | id | maxW | maxH | fps | explicitLevel | major | minor | tier | op |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | `auto_64x64_30` | 64 | 64 | 30 | 0 | 2 | 0 | 0 | 32 |
| 2 | `auto_512x288_30_edge_2_0` | 512 | 288 | 30 | 0 | 2 | 0 | 0 | 32 |
| 3 | `auto_512x288_30p001_over_fps_2_1` | 512 | 288 | 30.001 | 0 | 2 | 1 | 0 | 32 |
| 4 | `auto_512x289_30_over_pels_2_1` | 512 | 289 | 30 | 0 | 2 | 1 | 0 | 32 |
| 5 | `auto_513x288_30_over_pels_2_1` | 513 | 288 | 30 | 0 | 2 | 1 | 0 | 32 |
| 6 | `auto_704x396_30_2_1` | 704 | 396 | 30 | 0 | 2 | 1 | 0 | 32 |
| 7 | `auto_704x397_30_3_0` | 704 | 397 | 30 | 0 | 3 | 0 | 0 | 32 |
| 8 | `auto_1088x612_30_3_0` | 1088 | 612 | 30 | 0 | 3 | 0 | 0 | 32 |
| 9 | `auto_1088x613_30_3_1` | 1088 | 613 | 30 | 0 | 3 | 1 | 0 | 32 |
| 10 | `auto_1376x774_30_3_1` | 1376 | 774 | 30 | 0 | 3 | 1 | 0 | 32 |
| 11 | `auto_1377x774_30_4_0` | 1377 | 774 | 30 | 0 | 4 | 0 | 0 | 32 |
| 12 | `auto_1280x720_30_3_1` | 1280 | 720 | 30 | 0 | 3 | 1 | 0 | 32 |
| 13 | `auto_1280x720_60_4_0` | 1280 | 720 | 60 | 0 | 4 | 0 | 0 | 32 |
| 14 | `auto_1280x720_153_4_0` | 1280 | 720 | 153 | 0 | 4 | 1 | 0 | 32 |
| 15 | `auto_1280x720_154_5_0` | 1280 | 720 | 154 | 0 | 5 | 0 | 0 | 32 |
| 16 | `auto_1920x1080_30_4_0` | 1920 | 1080 | 30 | 0 | 4 | 0 | 0 | 32 |
| 17 | `auto_1920x1080_60_4_1` | 1920 | 1080 | 60 | 0 | 4 | 1 | 0 | 32 |
| 18 | `auto_1920x1080_68_4_1` | 1920 | 1080 | 68 | 0 | 4 | 1 | 0 | 32 |
| 19 | `auto_1920x1080_69_5_0` | 1920 | 1080 | 69 | 0 | 5 | 0 | 0 | 32 |
| 20 | `auto_2048x1152_30_4_0` | 2048 | 1152 | 30 | 0 | 4 | 0 | 0 | 32 |
| 21 | `auto_2049x1152_30_5_0` | 2049 | 1152 | 30 | 0 | 5 | 0 | 0 | 32 |
| 22 | `auto_2048x1153_30_5_0` | 2048 | 1153 | 30 | 0 | 5 | 0 | 0 | 32 |
| 23 | `auto_3072x768_30_4_0` | 3072 | 768 | 30 | 0 | 4 | 0 | 0 | 32 |
| 24 | `auto_6144x384_30_4_0_dim_mult_edge` | 6144 | 384 | 30 | 0 | 4 | 0 | 0 | 32 |
| 25 | `auto_6145x300_30_5_0_over_dim_mult` | 6145 | 300 | 30 | 0 | 5 | 0 | 0 | 32 |
| 26 | `auto_4096x2176_30_5_0` | 4096 | 2176 | 30 | 0 | 5 | 0 | 0 | 32 |
| 27 | `auto_4096x2176_60_5_1` | 4096 | 2176 | 60 | 0 | 5 | 1 | 0 | 32 |
| 28 | `auto_4096x2176_120_5_2` | 4096 | 2176 | 120 | 0 | 5 | 2 | 0 | 32 |
| 29 | `auto_4096x2177_30_6_0` | 4096 | 2177 | 30 | 0 | 6 | 0 | 0 | 32 |
| 30 | `auto_8192x1088_30_5_0_dim_mult_edge` | 8192 | 1088 | 30 | 0 | 5 | 0 | 0 | 32 |
| 31 | `auto_8193x1087_30_6_0_over_dim_mult` | 8193 | 1087 | 30 | 0 | 6 | 0 | 0 | 32 |
| 32 | `auto_8192x4352_30_6_0` | 8192 | 4352 | 30 | 0 | 6 | 0 | 0 | 32 |
| 33 | `auto_8192x4352_60_6_1` | 8192 | 4352 | 60 | 0 | 6 | 1 | 0 | 32 |
| 34 | `auto_8192x4352_120_6_2` | 8192 | 4352 | 120 | 0 | 6 | 2 | 0 | 32 |
| 35 | `auto_8192x4352_121_default_9_3` | 8192 | 4352 | 121 | 0 | 9 | 3 | 0 | 32 |
| 36 | `auto_64x64_1080_2_0` | 64 | 64 | 1080 | 0 | 2 | 0 | 0 | 32 |
| 37 | `auto_64x64_1081_2_1` | 64 | 64 | 1081 | 0 | 2 | 1 | 0 | 32 |
| 38 | `auto_6144x3456_30_6_0` | 6144 | 3456 | 30 | 0 | 6 | 0 | 0 | 32 |
| 39 | `auto_6150x3456_30_6_0` | 6150 | 3456 | 30 | 0 | 6 | 0 | 0 | 32 |
| 40 | `explicit_64x64_lvl20` | 64 | 64 | 30 | 20 | 2 | 0 | 0 | 32 |
| 41 | `explicit_1280x720_lvl20` | 1280 | 720 | 30 | 20 | 2 | 0 | 0 | 32 |
| 42 | `explicit_1280x720_lvl23` | 1280 | 720 | 30 | 23 | 2 | 3 | 0 | 32 |
| 43 | `explicit_1280x720_lvl30` | 1280 | 720 | 30 | 30 | 3 | 0 | 0 | 32 |
| 44 | `explicit_1280x720_lvl33` | 1280 | 720 | 30 | 33 | 3 | 3 | 0 | 32 |
| 45 | `explicit_1280x720_lvl40` | 1280 | 720 | 30 | 40 | 4 | 0 | 0 | 32 |
| 46 | `explicit_1280x720_lvl41` | 1280 | 720 | 30 | 41 | 4 | 1 | 0 | 32 |
| 47 | `explicit_1280x720_lvl43` | 1280 | 720 | 30 | 43 | 4 | 3 | 0 | 32 |
| 48 | `explicit_1280x720_lvl50` | 1280 | 720 | 30 | 50 | 5 | 0 | 0 | 32 |
| 49 | `explicit_1280x720_lvl53` | 1280 | 720 | 30 | 53 | 5 | 3 | 0 | 32 |
| 50 | `explicit_1280x720_lvl60` | 1280 | 720 | 30 | 60 | 6 | 0 | 0 | 32 |
| 51 | `explicit_1280x720_lvl62` | 1280 | 720 | 30 | 62 | 6 | 2 | 0 | 32 |
| 52 | `explicit_1280x720_lvl63` | 1280 | 720 | 30 | 63 | 6 | 3 | 0 | 32 |

Level boundary rows (enumerated; the reference `does_level_match` is
`luma_pels <= lvl_luma_pels && display_sample_rate <= lvl_display_sample_rate
&& width <= lvl_width * lvl_dim_mult && height <= lvl_height * lvl_dim_mult`
with the chain 512x288@30 dim4, 704x396@30 dim4, 1088x612@30 dim4,
1376x774@30 dim4, 2048x1152@30/60 dim3, 4096x2176@30/60/120 dim2,
8192x4352@30/60/120 dim2):

| boundary | rows (row #) | measured |
| --- | --- | --- |
| chain entries | 2, 6, 8, 10, 20, 26-28, 32-34 | 2.0, 2.1, 3.0, 3.1, 4.0, 5.0/5.1/5.2, 6.0/6.1/6.2 |
| luma-pel edge | 2 vs 4/5; 6 vs 7; 8 vs 9; 10 vs 11; 20 vs 21/22; 26 vs 29 | 512x288 -> 2.0 while 512x289 and 513x288 -> 2.1; 704x396 -> 2.1 while 704x397 -> 3.0; 1088x612 -> 3.0 while 1088x613 -> 3.1; 1376x774 -> 3.1 while 1377x774 -> 4.0; 2048x1152 -> 4.0 while 2049x1152 and 2048x1153 -> 5.0; 4096x2176 -> 5.0 while 4096x2177 -> 6.0 |
| display-rate edge (fps only) | 2 vs 3; 36 vs 37; 12-14; 16-19 | 512x288 @30 -> 2.0, @30.001 -> 2.1; 64x64 @1080 -> 2.0, @1081 -> 2.1; 1280x720 @30 -> 3.1, @60 -> 4.0, @153 -> 4.1, @154 -> 5.0; 1920x1080 @30 -> 4.0, @60 -> 4.1, @68 -> 4.1, @69 -> 5.0 |
| dim-multiplier edge | 24 vs 25; 30 vs 31 | 6144x384@30 -> 4.0 (luma 2,359,296 = 2048*1152, rate 70,778,880 = 2048*1152*30, width 6144 = 2048*3, height 384 <= 3456); 6145x300@30 -> 5.0 (luma 1,843,500 and rate 55,305,000 are below 4.0's limits, height 300 <= 1152; only width 6145 > 2048*3 = 6144 fails the 4.0 dim-mult; the next entry 4096x2176@30 dim2 covers width 6145 <= 8192 and height 300 <= 4352); 8192x1088@30 -> 5.0 (luma 8,912,896 = 4096*2176 exactly, rate 267,386,880 = 4096*2176*30 exactly, width 8192 <= 4096*2, height 1088 <= 4352); 8193x1087@30 -> 6.0 (luma 8,905,791 and rate 267,173,730 pass 5.0, height 1087 <= 4352, only width 8193 > 4096*2 = 8192 fails the 5.0 dim-mult; the 6.0 entry 8192x4352@30 dim2 covers width 8193 <= 16384 and height 1087 <= 8704) |
| 6.0 width/height coverage | 38, 39 | 6144x3456@30 and 6150x3456@30 -> 6.0: the 5.x entries have luma 8,912,896, so luma 21,233,664 / 21,254,400 fails every 5.x entry; 8192x4352@30 dim2 covers both (width 6144/6150 <= 16384, height 3456 <= 8704, luma <= 35,651,584, rate 637,009,920 / 637,632,000 <= 1,069,547,520) |
| `{9, 3}` default | 35 | 8192x4352@121 matches no chain entry (120 is the last 6.2 entry) -> `{9, 3}` (seq_level_idx 31, tier 0) |
| explicit overrides | 40-52 | 20/23/30/33/40/41/43/50/53/60/62/63 -> 2.0/2.3/3.0/3.3/4.0/4.1/4.3/5.0/5.3/6.0/6.2/6.3; `static_config.level` wins over dims/fps (e.g. rows 40-41: 64x64 and 1280x720 at level 20 -> 2.0) |

The l7 direct matcher grid (`test_p4_2_level.cpp:94-113`) additionally
enumerates width-only / height-only dim-mult edges (`2048x1`/`2049x1` at
2.0 dim4; `1x1152`/`1x1153` at 2.0 dim4; `16384x1`/`16385x1` at 6.2 dim2;
`8192x4352@120.001` fails the rate), and the explicit override arm pins
`(40, 64x64)` -> 4.0 tier 0, `(20, 1280x720, 60)` -> 2.0, `(63, 64x64)` ->
6.3 tier 0. `seq_tier` is always 0 (the reference loop hardcodes
`operating_point[i].seq_tier = 0`); `{9, 3}` -> seq_level_idx 31 is pinned
at `:82-84`.

`golden_p4hdr` 13th cell: `expected_p4hdr.txt` 12 -> 13 rows / 1,155 ->
1,261 B, sha256 `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA905
0C677A`; first 12 rows byte-identical (`git diff 4ccbca6 4d79008 -- ...
expected_p4hdr.txt` = one appended line). Cell `kf_sps720p_64x64_q100`:
SPS max 1280x720, `seq_level_idx` 8 = level 4.0, `seq_tier` 0, coded frame
64x64 with `frame_size_override_flag = 1`; SPS OBU 12 B (payload 10 B),
stream 27 B (TD 2 + SPS 12 + OBU_FRAME 13). The independent `svtd_p4` walk
writes the 5-bit level and the tier bit from the cell's `seq_level_idx`/
`seq_tier` (`composition.c:8428-8431`); it does not call the l7 derivation
- the l8 side derives the same bits from `level = 40` (or from 1280x720@60).
Replay by `test_p4_1_header_config.cpp:899` (6 cases / 481 assertions: was
477 at P4-1; +4 assertions for the 13th cell; live re-run at this docs pass:
6/6 / 481).

Artifact table (old/new; the zero-invention oracle parses the 21 old
artifacts; the new `structural_keyframe_sps720p.obu` is not in the P4-1
parser's 21):

| set | count | content | evidence |
| --- | --- | --- | --- |
| old (at `4ccbca6`; unchanged at `b13fa88` and `4d79008`) | 21 `.obu` + 10 raws | 9 keyframes (66, 33, 30, 43, 440, 214, 161, 136, 165 B) + 12 inter `.obu`; F2 323 B sha `5D47245B...36D013EE` | byte-identical (`git diff` adds only new files); `verify_decode4` 21/21 and the P4-1 zero-invention oracle re-encode 21/21 |
| new at `b13fa88` (P4-2) | 1 `.obu`, 0 raws | `structural_keyframe_sps720p.obu` 169 B sha256 `B8B6FA94E3E97E383044BDC21B8D03BDC30CDB3123E8FB4EEF5A4FD5B44946F8`; SPS max 1280x720, seq_level_idx 8 (4.0), tier 0; coded 64x64 fso=1; tile = CS4 64x64 q100 keyframe | `ffprobe`: `level=8`, `width=64`, `height=64`; ffmpeg 8.0.1 libdav1d + `-c:v libaom-av1` decoded 6,144 B, F0.Y/U/V 0 differing vs CS4 F0 recon (first 6,144 B of `inter_search64_ifs_recon.raw`); CLI `--sps-max 1280x720 --level 40 --recon` reproduces the artifact byte-for-byte; matrix B-07/B-08 |
| new at `4d79008` (P4-3) | 5 `.obu` + 5 raws | see the P4-3 section below | `git diff 4ccbca6 4d79008 -- src/l8_bitstream/tests/goldens` = 11 added binaries only (1 P4-2 + 10 P4-3) |
| total at `4d79008` | 27 `.obu` + 15 raws | 21 + 1 + 5; raws 10 + 5 | all 42 bins hashed live at this docs pass |

Matrix at P4-2: B-07 (CLI 1280x720-SPS / level-4.0 stream `sps720p.obu`,
artifact-identical, `ffprobe level=8`, coded frame 64x64, libdav1d + libaom
0 differing) and B-08 (committed artifact vs committed CS4 recon) ->
`PASS 32 FAIL 0 SKIP 0` (A 21, B 8 = B-01..B-08, C 3). The generated
`docs/conformance_matrix_2026-12-18.md` at `b13fa88` is 61 lines / 51
non-blank / 10,558 B, sha256
`EC6C3A13E34446CF7AB4D394F00EF72144F5C75CED8E2D0EEA330C3BBD8CF8B7`.

RED (measured before the slice landed; implementation diff stashed, tests
built against the pre-slice headers):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | l7 `test_p4_2_level.cpp(61): error C2039: 'HdrLevelScs': is not a member of 'entropy'` (+ C2065 `'HdrLevelScs'` undeclared identifier, C2146 syntax error) | `HdrBitstreamLevel`/`HdrLevelScs` + the verbatim port land in `header_symbols.{h,cpp}` |
| 2 | l8 `test_p4_1_header_config.cpp(173): error C2039: 'level': is not a member of 'bitstream::StreamConfig'`; `test_p4_2_level.cpp(36): error C2039: 'frameRate': is not a member of 'bitstream::StreamConfig'` | `StreamConfig.frameRate`/`level` land; `buildSeqHeader` wires the derivation |

Mutations (reverted after measuring):

| # | mutation | measured | verdict |
| --- | --- | --- | --- |
| M1 | `header_symbols.cpp` 4.1-entry fps `60.0` -> `59.0` | l7 P4-2 filter 3 cases, 2 passed, 1 failed; 539 assertions, 535 passed, 4 failed (`auto_1280x720_153_4_0`: major 5 == 4, minor 0 == 1; `auto_1920x1080_68_4_1`: major 5 == 4) | killed |
| M2 | `stream_writer.cpp` `level_minor = lscs.level[0].minor + 1` | l8 P4-2 filter 2 cases, 0 passed, 2 failed; 47 assertions, 35 passed, 12 failed (`explicit 63`: minor 4 == 3; default 64x64: minor 1 == 0) | killed |

GREEN (measured): l7_entropy 108/108 cases / 98,240 assertions (was 105 /
97,701; +3 cases / +539; live re-run at this docs pass: 108/108 / 98,240,
P4-2 filter 3/3 / 539); l8_bitstream 51/51 / 7,774 (was 49 / 7,723; +2 /
+51; live re-run at this docs pass: 51/51 / 7,774, P4-2 filter 2/2 / 47,
P4-1 filter 6/6 / 481); cli 9/9 / 2,283 (was 8 / 1,916; +1 / +367); full ctest 21/21 passed,
0 failed, 386.87 s (l4_intra 272.27 s, l5_motion 22.79 s). Guards: GATE
920,805 B / 442 lines diff 0; `golden_p4hdr` 13 rows diff 0 (first 12
byte-identical); `golden_p4lvl` 52 rows regenerated twice identical (this
docs pass re-ran `golden_p4lvl` live -> 2,462 B / 52 rows / same sha256 /
diff 0; `golden_p4hdr` live -> 1,261 B / 13 rows / same sha256 / diff 0);
`golden_rdo` / `golden_p2search` / `golden_p3rd` untouched; existing 21
`.obu` + 10 raws byte-identical.

Deviations / limits (P4-2): the 1280x720 artifact is an SPS-max 1280x720
stream with a 64x64 coded frame (`frame_size_override_flag = 1`); a full
1280x720 frame needs the generic frame walk (P4-3) and its < 32-px edge
tail. Auto level for 1280x720 @30 fps is 3.1 (1376x774@30 covers it); the
level-4.0 artifact uses explicit `--level 40` (`static_config.level = 40`).
`seq_tier` is always 0 (reference hardcodes main tier); the `{9, 3}` default
(seq_level_idx 31) is reachable only through the pure derivation function /
`golden_p4lvl` (the single-tile SPS surface refuses frames above 4096 px;
8192x4352 exceeds it). `StreamConfig.levelMajor`/`levelMinor` replaced by
`frameRate` + `level`; the P4-1 zero-invention oracle feeds the parsed level
back as explicit `major*10+minor` (all 21 artifacts still byte-identical;
the oracle still rejects a tier bit since no committed artifact has major >
3). `Av1GpuCfg.level`/`max_width`/`max_height` are additive tail fields (ABI
version string stays `0.4.0`; source-compatible, not binary-compatible with
a pre-P4-2 caller); `max_width`/`max_height` above 4096 or outside the
single-tile area are refused at create, as is `max_width`/`max_height`
below width/height. P4-4 tile config still refused; P4-6 multi-frame/RPS
and P4-12 rate control untouched; `level` is per session, not per frame;
P4-10: level derivation is bit-depth independent. Handoff: P4-3 reuses
`--sps-max`/`--level` and `StreamConfig.frameRate` (wired through
`Av1GpuCfg.fps_*`; CLI takes the y4m `F` field), so `--level` is optional.

### P4-3 `4d79008` (2026-12-18 05:31:13 -0500): generic keyframe SB-grid walk

Scope (coherent keyframe/multi-SB slice; the verbatim 671-nb
`write_modes_b`/`write_modes_sb` port is the named P4-3 tail): a generic
keyframe SB-grid walk in `src/l6_pipeline` over all-NONE 64x64 leaves on the
landed l7 writers (composed keyframe arm), the trailing
`plane_mi_cols`/`plane_mi_rows` coefficient-context clamp in l7, the
`--recon`/ABI/CLI geometry surface, five additive multi-SB keyframe artifacts
with committed recon raws, and decoder verification on ffmpeg 8.0.1
libdav1d + libaom-av1. Existing 21 `.obu` + 10 raws stay byte-identical;
P4-2's artifact and both golden files stay unchanged. Commit stats: 23
files, +1,001/-39 lines; non-test src added 412 non-blank (l6 221 = cpp 198
+ h 23; l7 32 = cpp 22 added / 4 deleted + h 10 added / 2 deleted; l20 150
= cpp 135/11 + h 15/7; cli 9/4).

Files (LF lines / non-blank / bytes at `4d79008`):

| file | LF lines | non-blank | bytes | P4-3 change | role |
| --- | --- | --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.h` | 434 | 388 | 27,991 | +24 lines (+23 nb) | `encodeFrameKeyframeGridQ` declaration `:296` |
| `src/l6_pipeline/pipeline.cpp` | 3,492 | 3,264 | 185,682 | +199 lines (+198 nb) | walk design comment `:2524-2550`; `encodeFrameKeyframeGridQ` `:2551-2721`: setup/quant tables `:2562-2582`, raster SB loop `:2583-2719`, partition NONE + `updatePartitionContext` + skip `:2590-2601`, DC prediction with reference edge counts `:2602-2625`, luma TX_64X64 + residual `:2626-2662`, recon `:2653-2662`, mono early-out `:2663-2667`, chroma U then V `:2668-2717`, `odEcStopEncode` `:2720` |
| `src/l6_pipeline/CMakeLists.txt` | 39 | 38 | 2,650 | +2/-1 lines | adds `test_p4_3_keyframe_grid.cpp` |
| `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` | 229 | 217 | 9,917 | new | 3 cases / 66,777 assertions: `runWalk` `:42-95`; independent `readBack` `:98-186` (`readPartition` `:129`, `updatePartitionContext` `:132`, `readSkip` `:133`, `getKfYModeCtx`/`readKfLumaMode` `:135-140`, `readUvMode` `:142`, luma `readBlockCoeffs` `:146-149`, chroma U/V `:160-163`, `ecFrameCdfsEqual` `:172`, residual energy `:174-180`, `odEcDecTell` bounds `:183-185`); cases `:190` (128x64, 128x128), `:202` (176x168/192x128, recon coverage), `:224` (128x64 mono) |
| `src/l7_entropy/entropy.h` | 1,009 | 902 | 52,223 | +10/-2 lines (+10 nb / -2 nb) | trailing `plane_mi_cols`/`plane_mi_rows` on `writeBlockCoeffs` `:854-859` and `readBlockCoeffs` `:862-867`; reference-clamp comment `:847-853` |
| `src/l7_entropy/entropy.cpp` | 2,826 | 2,602 | 126,159 | +22/-4 lines (+22 nb / -4 nb) | write clamp `:2533-2542` (sweep limited to in-frame units; `getTxbCtx` `:2544-2546`); read clamp `:2573-2580` (`getTxbCtx` `:2582-2584`); NA update full extent `:2551-2562` and `:2589-2594` (`entropy_coding.c:596-603`; reference clamp `:258-261`) |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 132 | 114 | 6,092 | +15/-7 lines (+15 nb / -7 nb) | header surface comment `:9-27`: 64x64 keeps the pinned decision walks; P4-3 generic all-NONE walk for other geometries (multiples of 8, max <= 256, >= 32-px partial edges; 176x168); qp 1..255; one frame per session; reserved fields. Note: `:57` still says "P4-8 keyframe walk: 64x64 only" (stale; recorded) |
| `src/l20_api/av1_gpu_enc.cpp` | 476 | 451 | 20,281 | +138/-11 lines (+135 nb / -11 nb) | `genericGeometrySupported` `:71-98`; `runKeyframeGrid` `:205-275`; create geometry gate `:296-305`; send routing (pinned vs grid, 4:2:0/mono) `:421-429`; recon dims `:453-472` |
| `tools/cli/cli_main.cpp` | 336 | 316 | 12,747 | +9/-4 lines (+9 nb / -4 nb) | usage geometry note `:91-92`; `--version` ABI line `:135-137`; `--level`/`--sps-max` compose with the grid walk |
| `tools/cli/tests/test_cli.cpp` | 908 | 869 | 40,921 | +144/-3 lines (+142 nb / -3 nb) | P4-3 case `:713-795` (five geometries CLI + ABI artifact/recon byte-identical; ABI 176x168 reports recon dims 176x168); geometry refusals `:861-885` (130x128 not multiple of 8, 1280x720 over max dim, 176x144 bottom row 16 px -> exit 4); `--sps-max 32x32` / `--level 99` -> exit 4 `:816-832` |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_128x64.obu` | 1 | - | 2,153 | new binary | sha256 `8D79C8BE8A4FAB74E63B27E8C5D780D07994E0356E3C100A3F71D3867B89C69D`; 2 SBs |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_128x128.obu` | 1 | - | 4,269 | new binary | sha256 `1B81F225D0A258EB45F843E99D03DF3DDBFF29237DBF8439B92922E59D5AD3A4`; 2x2 = 4 SBs |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_192x128.obu` | 1 | - | 6,443 | new binary | sha256 `74D2458304A314148500FFBCCBE4EC40737DF98F24CD9A65A74A34430AC23A3A`; 3x2 = 6 SBs |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_176x168.obu` | 1 | - | 9,594 | new binary | sha256 `A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47`; 3x3 = 9 SBs, partial right 48-px / bottom 40-px edge SBs |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_128x64_mono.obu` | 1 | - | 785 | new binary | sha256 `351578D4E621AB9E02A19FE27D0944422E482D2481FD92450018968E9FE63AA8`; 2 SBs, mono |
| `src/l8_bitstream/tests/goldens/keyframe_grid_128x64_recon.raw` | - | - | 12,288 | new binary | sha256 `3BC641068CBE4ECDBB88DA798AA5FC375D79C31A9B9D4D584BCA711F20F43D70` |
| `src/l8_bitstream/tests/goldens/keyframe_grid_128x128_recon.raw` | - | - | 24,576 | new binary | sha256 `C2837AB816F2272D3635051918D5B479685E63F09CF261B94D96F89FD48F2F91` |
| `src/l8_bitstream/tests/goldens/keyframe_grid_192x128_recon.raw` | - | - | 36,864 | new binary | sha256 `A6D187BBBE0AE3EB45DC388EA1F88756EB6712607F18EF403FBFE9F2B16ED4FB` |
| `src/l8_bitstream/tests/goldens/keyframe_grid_176x168_recon.raw` | - | - | 44,352 | new binary | sha256 `40101DC5A85A3E09D71005CE2800A9F413F549A7237B4D54D4E2B0F9BF7B63D3` |
| `src/l8_bitstream/tests/goldens/keyframe_grid_128x64_mono_recon.raw` | - | - | 8,192 | new binary | sha256 `6EFD3CB83A99886C65419640925AE0AA4B0ABF1FBC1A367364C0441CF3E2C433` |
| `tools/conformance_matrix.ps1` | 379 | 362 | 22,965 | +25/-5 lines (+23 nb / -5 nb) | B-09..B-13 cells `:284-296` (grid artifact list `:286-292`, `Cli-CheckWH` call `:295`); B-07/B-08 are P4-2's; final blob sha256 `C0B71657...0FEECB` |
| `docs/conformance_matrix_2026-12-18.md` | 66 | 56 | 12,955 | +7/-2 lines (+7 nb / -2 nb) | regenerated to 37 rows (A 21, B 13, C 3); sha256 `A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,511 | 1,381 | 128,079 at `4d79008` | +177 lines (+169 nb) | P4-3 execution notes |

Commit stats and counts: `+1,001/-39` lines over 23 files; test/tools added
non-blank: l6 test 217, `test_cli` +142 added / -3 deleted (numstat
+144/-3 lines; the message's "test_cli +144 nb" is the added-line count),
matrix +23/-5; non-test src added 412 (l6 221, l7 32, l20 150, cli 9).

Artifact table (5 additive `.obu` + 5 raws; all 8-bit q100, single frame,
one tile, all-NONE forced tree, DC_PRED luma+UV, skip=0 real qindex
residual, TX_64X64 luma + TX_32X32 chroma):

| artifact | bytes | sha256 | grid / edge | recon raw | raw bytes | raw sha256 |
| --- | --- | --- | --- | --- | --- | --- |
| `structural_keyframe_grid_128x64.obu` | 2,153 | `8D79C8BE8A4FAB74E63B27E8C5D780D07994E0356E3C100A3F71D3867B89C69D` | 2x1 = 2 SBs | `keyframe_grid_128x64_recon.raw` | 12,288 | `3BC641068CBE4ECDBB88DA798AA5FC375D79C31A9B9D4D584BCA711F20F43D70` |
| `structural_keyframe_grid_128x128.obu` | 4,269 | `1B81F225D0A258EB45F843E99D03DF3DDBFF29237DBF8439B92922E59D5AD3A4` | 2x2 = 4 SBs | `keyframe_grid_128x128_recon.raw` | 24,576 | `C2837AB816F2272D3635051918D5B479685E63F09CF261B94D96F89FD48F2F91` |
| `structural_keyframe_grid_192x128.obu` | 6,443 | `74D2458304A314148500FFBCCBE4EC40737DF98F24CD9A65A74A34430AC23A3A` | 3x2 = 6 SBs | `keyframe_grid_192x128_recon.raw` | 36,864 | `A6D187BBBE0AE3EB45DC388EA1F88756EB6712607F18EF403FBFE9F2B16ED4FB` |
| `structural_keyframe_grid_176x168.obu` | 9,594 | `A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47` | 3x3 = 9 SBs; partial right 48 px / bottom 40 px | `keyframe_grid_176x168_recon.raw` | 44,352 | `40101DC5A85A3E09D71005CE2800A9F413F549A7237B4D54D4E2B0F9BF7B63D3` |
| `structural_keyframe_grid_128x64_mono.obu` | 785 | `351578D4E621AB9E02A19FE27D0944422E482D2481FD92450018968E9FE63AA8` | 2x1 = 2 SBs, mono | `keyframe_grid_128x64_mono_recon.raw` | 8,192 | `6EFD3CB83A99886C65419640925AE0AA4B0ABF1FBC1A367364C0441CF3E2C433` |

Total set at `4d79008`: 27 `.obu` + 15 recon raws (old 21 + 10; P4-2 +1
`.obu`; P4-3 +5 `.obu` + 5 raws). `git diff 4ccbca6 4d79008 -- ...
src/l8_bitstream/tests/goldens` is 11 added binaries, 0 modified/deleted:
the old 21 `.obu` + 10 raws are byte-identical.

Oracle (the alternative allowed by the P4-3 row; no compiled-SVT
`write_modes_sb` symbol-stream oracle exists): an independent `AomReader`
read-back of the emitted tile through the landed l7 read twins in the same
SB order, compared against the encoder's decisions/eob/quantized
coefficients, plus `ecFrameCdfsEqual(writerFc, readerFc)`, full-tile
consumption (`odEcDecTell` inside the tile size and its flush padding: the
message reports 3..39 flush bits measured against a 64-bit bound), non-zero
residual eobs and visible recon coverage. 176x168 is the edge oracle:
`hasRows = (py + 32) < H` and `hasCols = (px + 32) < W` at the SB origin
(`pipeline.cpp:2593-2594`); partial right SBs have 48 px visible, partial
bottom SBs 40 px; the prediction counts clamp to the visible extent
(`:2603-2604`, chroma `:2671-2672`) and the residual outside the visible
frame is 0 (`source = prediction`, `:2619-2625`); the coefficient context
sweep clamps to the plane mi dims (`entropy.cpp:2537-2542`), while the NA
update still writes the full TU extent (`:2561-2562`). 128x128 / 192x128
pin context carrying over 4/6 SBs; 128x64 mono pins the luma-only path.
Decoder proof: matrix B-09..B-13 decode each `.obu` against its committed
raw under ffmpeg 8.0.1 libdav1d AND libaom-av1: decoded size == recon size,
every plane 0 differing (12,288 / 24,576 / 36,864 / 44,352 / 8,192 B);
matrix `PASS 37 FAIL 0 SKIP 0` (A 21, B 13, C 3).

RED (measured before the slice landed; all reverted to GREEN):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | compile (new tests first): `pipeline.cpp(2645)`/`(2706): error C2664: entropy::writeBlockCoeffs ... cannot convert argument 14 from 'transforms::TxType' to 'entropy::TxType'`; `test_p4_3_keyframe_grid.cpp(147)`/`(162): error C2665: 'entropy::readBlockCoeffs': no overloaded function could convert all the argument types` | `writeBlockCoeffs`/`readBlockCoeffs` take `entropy::TxType`; the walk passes the entropy-domain enum |
| 2 | decode RED on the first all-NONE attempt at 176x144: libaom-av1 `Failed to decode frame: Corrupt frame detected` / `Failed to decode tile data` (exit 0, 0 output bytes); libdav1d decoded 38,016 B with `diff=4198 first=22528` (22,528 = 176*128, luma row 128 = the bottom SB row); read-back `CHECK(1 == 0)` at `readPartition` for the 3 bottom-row SBs (decoded PARTITION_HORZ, not NONE). Root cause: the bottom-row 64x64 SB has `has_rows = 0`; the reference partition write collapses to the 2-symbol `partition_gather_vert_alike` alias where symbol 0 decodes as PARTITION_HORZ, so a 64x64 NONE leaf is not signalable; 176x144 has only 16 px in its bottom SB row | all-NONE requires `has_rows && has_cols` on every SB root; >= 32-px partial edges stay all-NONE (176x168); sub-32-px edges are refused (176x144, 1280x720 frame) and handed to the recursive-partition tail. 21 existing artifacts + 64x64 CLI gates unaffected |
| 3 | mutation M1c: `entropy.cpp` write-side clamp loosened by +4 mi units; 176x168 decode `diff=15103 first=11392` (11,392 = 176*64 + 128; luma row 64, col 128 = partial right-edge SB in SB row 1; row 0 shielded by INVALID above); mutated `.obu` differs from the committed artifact; l6 P4-3 filter 3 cases, 2 passed, 1 failed; 66,777 assertions, 58,956 passed, 7,821 failed (only the 176x168 edge cell dies) | killed |

Two earlier mutation attempts (unused locals / constant-condition
warning-as-error C2220) did not compile and were discarded, not counted.

GREEN (measured): l6 P4-3 filter 3/3 cases / 66,777 assertions; l6 pipeline
full 428/428 cases / 634,023 assertions (was 425 cases; +3 P4-3 cases); cli
10/10 / 35,195 assertions (was 9 / 2,283; +1 case / +32,912); l7_entropy
108/108 / 98,240 (unchanged count; clamp defaults keep it green); full
ctest 21/21 passed, 0 failed, 385.02 s (l4_intra 270.55 s, l5_motion
22.79 s). Guards: GATE 920,805 B / 442 lines diff 0; `golden_p4hdr` 13 rows
/ 1,261 B and `golden_p4lvl` 52 rows / 2,462 B unchanged; `golden_rdo` /
`golden_p2search` / `golden_p3rd` untouched; existing 21 `.obu` + 10 raws
byte-identical (only additive golden files).

Deviations / limits (P4-3):

- The verbatim port of `write_modes_b` (449 nb) + `svt_aom_write_modes_sb`
  (125) + `ec_update_neighbors` (58) + `set_mi_row_col` (39) did NOT land.
  The landed walk is the composed equivalent of `write_modes_b`'s keyframe
  arm over the landed l7 writers; `ec_update_neighbors`/`set_mi_row_col`
  state is carried as the minimal context needed by the all-NONE tree
  (partition / skip / luma-mode / coefficient NA). No compiled-SVT
  `write_modes_sb` symbol-stream oracle; the oracle is the independent l7
  read-back + CDF-state equality + per-artifact ffmpeg/libaom decode+recon
  equality (the alternative allowed by the P4-3 row).
- Forced tree is all-NONE 64x64 leaves only: no split, no other partition
  types, no vartx/tx-size symbols, no filter-intra, no CDEF/restoration
  symbols beyond zero-bit paths. DC_PRED luma and UV only. 8-bit 4:2:0 or
  mono; TX_64X64 luma + TX_32X32 chroma; qindex 1..255 (artifacts q100);
  single frame, one tile.
- 176x144 refused (bottom SB row 16 px < 32 needs a split; recursive tree
  down to 16x16 leaves is the P4-3 tail). 1280x720 full frames refused for
  the same reason and because `DcSignLevelCoeffNa` above/left are 64 mi
  units (need growing to 1024 for 4096-px rows). The 1280x720 level-4.0 SPS
  stays covered by the P4-2 64x64-frame artifact only.
- 64x64 frames keep the pinned decision walk (`encodeFrameChromaQ` /
  `encodeFrameAuto64x64Q`) so the committed 64x64 artifacts/CLI gates stay
  byte-identical; the generic walk is not used for 64x64 through the
  session (exercised at 64x64-scale leaves inside grid cells).
- Supported geometry surface: W/H multiples of 8, max(W,H) <= 256, every SB
  root with has_rows && has_cols. Only `.obu` is decode-gated for the new
  geometries; `.ivf` carries the same TU (`ivf_writer` uses the y4m dims)
  but no new-geometry IVF row is in the matrix. ABI version string stays
  `0.4.0`. `--sps-max` below the frame dims is refused at create.

Handoff: P4-3 tail (next): recursive partition tree for edge SBs (SPLIT at
has_rows/has_cols false until 16x16 leaves; gathered 2-symbol partition
aliases; filter-intra flag for <= 32x32 leaves; TX_16X16 luma / TX_8X8
chroma chains; chroma 8x8 prediction at 4:2:0; edge-NA clamp for the smaller
TUs) -> unlocks 176x144 and 1280x720 frames; then the verbatim
`write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/`set_mi_row_col`
port and a compiled-SVT symbol oracle if desired. P4-3b (not reached):
full-RD carried-state emission (emit skip/TX/txType/EOB/coeff from
`ClBlk`/trace on the inter path, replacing fixed skip=0/DCT_DCT/TX_64X64-
32x32); F2 stays decodable; 9 keyframes + forced `structural_inter_64*`
unchanged. P4-4 tiles, P4-6 multi-frame/RPS/slot table, P4-9 lossless,
P4-10 10-bit, P4-12 rate control not started.

### P4-3 tail `fbd3866` (2026-12-18 06:15:07 -0500): recursive keyframe partition tree + 176x144 / 1280x720

Scope: the forced recursive keyframe partition tree for partial-edge
superblocks in `encodeFrameKeyframeGridQ` (reference `svt_aom_write_modes_sb`
`entropy_coding.c:5423-5551` + `encode_partition_av1` `:932-981`), the
full-frame partition-context arrays, the wide coefficient NAs, the
walk/geometry/CLI/ABI surface, and two additive artifacts (`176x144` and
`1280x720`) decoded 0 differing on every plane under ffmpeg 8.0.1 libdav1d
and `-c:v libaom-av1`. 15 files, +1,121/-399 lines; non-test src +587 added /
-256 superseded (net +331); cumulative P4 non-test src added 2,833 nb (P4-1
490 + P4-8 1,042 + P4-2 302 + P4-3 412 + P4-3 tail 587; P4-11 tools/docs
only). No generator change, no new golden rows; the six goldens and the 27
old `.obu` + 15 old raws stay byte-identical; the committed set becomes 29
`.obu` + 17 raws.

Files at `fbd3866` (LF / non-blank / bytes; non-blank +/- measured against
`7065862`):

| file | blob | change | role |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.h` | 447 / 401 / 28,881 | +28/-15 | recursive keyframe tree/geometry comment `:284-306`; `keyframeGridGeometryValid` `:307`, `keyframeGridLeafCount` `:308`, `encodeFrameKeyframeGridQ` signature `:309-319` (`DcSignLevelCoeffNaWide` NAs; per-leaf DFS coeff/eob indexing) |
| `src/l6_pipeline/pipeline.cpp` | 3,783 / 3,547 / 197,505 | +474/-183 (+466/-183 nb) | `keyframeGridValidNode` `:2535-2562`; `keyframeGridGeometryValid` `:2564-2585`; `keyframeGridCountNode` `:2587-2602`; `keyframeGridLeafCount` `:2604-2612`; `KeyframeGridCtx` `:2637-2668` (`pAbove`/`pLeft` 1024; DFS leafIdx `:2987`); `encodeKeyframeGridLeaf64` `:2670-2790`; `encodeKeyframeGridLeaf16` `:2792-2912`; `encodeKeyframeGridNode` `:2914-2951`; `encodeFrameKeyframeGridQ` `:2953-3012` (SB loop `:3009-3010`, `odEcStopEncode` `:3011`) |
| `src/l7_entropy/entropy.h` | 1,032 / 925 / 53,730 | +28/-5 | `updatePartitionContextFull` `:677-678` (comment `:663-676`), old `updatePartitionContext` kept `:679-680`; `DcSignLevelCoeffNaT<N>` `:818-822`; `DcSignLevelCoeffNa = <64>` `:829`; `DcSignLevelCoeffNaWide = <1024>` `:830`; `writeBlockCoeffs` `:875-881` / `readBlockCoeffs` `:884-890` templates over N (legacy overload `:891-895` kept) |
| `src/l7_entropy/entropy.cpp` | 2,869 / 2,643 / 129,260 | +45/-2 (+43/-2 nb) | `updatePartitionContext` `:2088-2094`; `updatePartitionContextFull` `:2096-2104`; `writeBlockCoeffs` template `:2535-2575`; `readBlockCoeffs` template `:2576-2582` (body follows); explicit `<64>`/`<1024>` instantiations `:2840-2867` |
| `src/l20_api/av1_gpu_enc.cpp` | 445 / 420 / 18,742 | +13/-44 | `genericGeometrySupported` delegates `:65-67`; `runKeyframeGrid` `:172-244` (leafCount `:178`, buffers `:191-194`, wide NA `:201`, walk `:206-209`, recon dims `:230-242`); create gate `!isPinned64` `:268-274`; pinned/generic routing `:390-399`; `recon` real dims `:422-440` |
| `tools/cli/cli_main.cpp` | 338 / 318 / 12,865 | +9/-7 | usage `:88-104`; version `:137-139`; `--qp`, `--level`, `--sps-max` unchanged |
| `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` | 392 / 372 / 17,031 | +259/-96 (+251/-96 nb) | recursive read-back oracle; 7 cases / 4,590 assertions (was 3 / 66,777; per-block aggregated coeff mismatch) |
| `tools/cli/tests/test_cli.cpp` | 918 / 879 / 41,672 | +42/-32 | P4-3 CLI case now 7 artifacts `:715-811` (176x144 `:735`, 1280x720 `:736`; ABI 176x144 `:772-810`); ABI geometry refusals `:493-503` (72x64 `:500`, 64x72 `:502`); CLI 130x128 `:880-886`, 72x64 `:887-895`; 10 cases / 281,462 assertions |
| `tools/conformance_matrix.ps1` | 382 / 365 / 24,050 | +11/-8 | B-14/B-15 rows in `$gridArtifacts` `:287-299` (176x144 `:293` 17 leaves; 1280x720 `:294` 300 leaves); PASS 39 rows |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 | +9/-7 | B-14 `artifact_grid_176x144`, B-15 `artifact_grid_1280x720`; summary PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3) |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,714 / 1,577 / 141,649 | +203 lines (+196 nb) | P4-3 tail execution notes + P4-3b/P4-4/P4-6 handoff `:1513-1714` (1,511 / 1,381 / 128,079 at `4d79008`) |
| 4 golden binaries | 7,315 / 38,016 / 241,216 / 1,382,400 B | +4 binary | 176x144 `.obu` + recon; 1280x720 `.obu` + recon (table below) |

Forced tree (`encodeKeyframeGridNode` `pipeline.cpp:2914-2951`; raster SB
order; DFS child order TL/TR/BL/BR; child with `x >= W || y >= H` skipped):

- 64x64: `PARTITION_NONE` iff `has_rows && has_cols` (`(py+32) < H && (px+32)
  < W`, reference `:941-943`), else `PARTITION_SPLIT`; one flag false ->
  gathered 2-symbol alias (`!has_rows && has_cols` -> `partitionGatherVertAlike`,
  `has_rows && !has_cols` -> horz-alike; SPLIT = symbol 1); both false ->
  symbol-less forced SPLIT (`:962-965`).
- 32x32: `PARTITION_SPLIT` always (full 10-symbol CDF when both flags, alias
  otherwise; only reached inside a partial SB).
- 16x16: `PARTITION_NONE` through the full 10-symbol CDF; the geometry rule
  guarantees both flags, so NONE is signalable.
- 64x64 leaf unchanged from P4-3 (`encodeKeyframeGridLeaf64` `:2670-2790`:
  TX_64X64 luma + TX_32X32 chroma, cfl=0, no filter-intra flag).
- 16x16 leaf (`encodeKeyframeGridLeaf16` `:2792-2912`): `[skip=0][kf DC
  luma][uv DC cfl=1 `:2837`][filter-intra flag 0 `:2842-2845`, allowed per
  `svt_aom_filter_intra_allowed` `:5047-5059` (SPS `filter_intra_level=1`,
  DC_PRED, bsize <= 32x32), never chosen][luma TX_16X16 DCT_DCT `:2846-2849`]
  [U then V TX_8X8 DCT_DCT, chroma 8x8 UV_DC_PRED, edge counts `min(8,
  cw-uvX)`/`min(8, ch-uvY)` `:2875-2906`]`; `cfl_allowed=1`
  (`entropy_coding.c:5032`); `is_chroma_reference` always true at 4:2:0
  (`common_utils.h:315-320`).

Partition context + wide NA findings:

- Full-frame partition context: the reference `partition_context_na` is
  per-mi over the frame (top `top_array + (org_x>>2)`, left `left_array +
  (org_y>>2)`, `neighbor_arrays.h:194-200`; writes in `ec_update_neighbors`
  `:4156-4179` at the leaf). New `updatePartitionContextFull`
  (`entropy.cpp:2096-2104`; `entropy.h:677-678`, comment `:663-676`) writes
  the full-height `left[mi_row+i]`; old `updatePartitionContext`
  (`entropy.cpp:2088-2094`, `&15` ring) stays for pinned callers. The
  decoder keeps a `MAX_MIB_SIZE = 32` mi ring (`aom av1_common_int.h:1443-1453`
  / `:1541-1546`): in-row entries are identical and at a row start the stale
  ring entry is the full-64 lookup 16 -> 0 in every live bsl bit, so both
  agree for the forced tree. Real bug fixed: a 64x64 SPLIT below a split row
  must read the left byte from the preceding 16x16 leaf (e.g. 176x144 SB
  (64,128) and 1280x720 (32,704)); with `&15` the 32x32 at (32,64) read
  `left[16] = INVALID` -> ctx 8 instead of `left[32] = 28` -> ctx 10, and the
  decoder read ctx 10 and decoded HORZ instead of SPLIT. Red decoders:
  176x144 libdav1d `diff=3439 first=22560` (row 128, x=32), libaom
  "Corrupt frame detected / Failed to decode tile data" 0 B; 1280x720
  libdav1d `diff=29798 first=901152` (row 704, x=32), libaom 0 B.
- Wide NA: `DcSignLevelCoeffNaT<N>` (`entropy.h:818-830`);
  `DcSignLevelCoeffNa = <64>` stays 128 B (existing callers/l19 stack frames
  unchanged); `DcSignLevelCoeffNaWide = <1024>` covers 4096-px frames
  (1280x720 = 320 mi cols / 180 mi rows; the reference NA is allocated at
  picture dims + 2*64 px). `writeBlockCoeffs`/`readBlockCoeffs` are templates
  over N (`entropy.h:875-890`; `entropy.cpp:2535-2582`) with explicit
  `<64>`/`<1024>` instantiations (`:2840-2867`). Growing the single struct to
  1024 B fields had overflowed the l19 stack (`test_forced_inter_driver.cpp:410`
  SIGSEGV - Stack overflow); the template split fixes it.
- Coeffs/eobs are indexed per leaf in DFS order (slots of 1024 luma + 1024
  chroma entries; 16x16 leaves use the low 256 / 64); `reconY`/`reconU`/
  `reconV` hold the visible frame.

Geometry admission (`keyframeGridGeometryValid` `pipeline.cpp:2564-2585`,
`keyframeGridLeafCount` `:2604-2612`; multiples of 8, max 4096, every
reached 16x16 leaf both flags; CLI/ABI use the same predicate via
`genericGeometrySupported` `av1_gpu_enc.cpp:65-67`):

| geometry | admitted | forced tree / leaves | evidence |
| --- | --- | --- | --- |
| 32x32 | yes | one SB; 64 both flags false -> symbol-less SPLIT; 32 SPLIT full CDF; four 16x16 leaves | l6 read-back `:369-375` (4 leaves) |
| 48x48 | yes | one SB; root both flags (`32 < 48`) -> one 64x64 NONE leaf | predicate/CLI probe only; NOT in read-back tests (discrepancy) |
| 64x80 / 80x64 | yes / yes | full 64 leaf + partial SB (16-px edge): 64 alias SPLIT, 32 alias SPLIT -> 16x16 leaves (5 leaves); 64x80 mirrors 80x64 | 80x64 l6 read-back `:353-359`; 64x80 NOT in read-back tests |
| 64x96 | yes | two SBs; bottom 32-px SB: 64 alias SPLIT, 32 full CDF, each 32 SPLIT -> eight 16x16 leaves (9 leaves) | l6 read-back `:361-367` |
| 176x144 | yes | 3x3 SBs; bottom 16-px row: 64 alias SPLIT -> 32 alias SPLIT -> 16x16 NONE; 3+3 + 4+4+3 = 17 leaves | l6 read-back `:322-337`; artifact 7,315 B; ffmpeg 0 differing |
| 1280x720 | yes | 20x12 SBs = 220 64x64 leaves (rows 0..10) + 80 16x16 edge leaves (bottom 16-px row, 4 per SB) = 300 leaves | l6 read-back `:343-350`; artifact 241,216 B; ffmpeg 0 differing |
| 72x64 / 64x72 | no | 64 SPLIT -> 32 SPLIT -> 16x16 at (64,0)/(0,64) has `has_cols`/`has_rows` false (needs 8x8/4x4 leaves) | named refusal `pipeline.cpp:2541-2550`; CLI/ABI exit 4 |

Recursive read-back oracle (`test_p4_3_keyframe_grid.cpp` 392 / 372 /
17,031 B; 7 cases / 4,590 assertions vs the old 3 cases / 66,777 - the
per-leaf coefficient compare is aggregated into one mismatch CHECK per block
(`:180-184`, `:203-206`); coverage same): `ReadCtx::node` `:210-246`
(`readPartition` `:233`), `ReadCtx::leaf` `:130-208` (`updatePartitionContextFull`
`:141`, `readSkip` `:142`, `readKfLumaMode` `:149`, `readUvMode` `:153`
/ `:163`, 16x16 `filterIntraAllowed` + filter-intra symbol 0 `:157-161`, luma
`readBlockCoeffs` `:169`/`:173` (`TX_64X64`/`TX_16X16`), chroma U/V `:197`
(`TX_32X32`/`TX_8X8`)), leaf-count `CHECK` `:271`, `ecFrameCdfsEqual` `:274`,
residual energy `:276-277`, full-tile `odEcDecTell` `:280-282`; cases `:287`
(128x64, 128x128), `:299` (176x168, 192x128), `:322` (176x144), `:343`
(1280x720), `:353` (80x64, 64x96, 32x32), `:379` (128x64 mono), `:386`
(80x64 mono). No compiled-SVT `write_modes_sb` symbol oracle (composed
equivalent over l7 writers).

Artifacts (old/new; P4-3 tail adds 2 `.obu` + 2 raws; old 27 `.obu` + 15
raws byte-identical; `git diff 4d79008 fbd3866 -- src/l8_bitstream/tests/goldens`
= 4 added binaries; total 29 `.obu` + 17 raws):

| file | size | sha256 | notes |
| --- | --- | --- | --- |
| `src/l8_bitstream/tests/goldens/structural_keyframe_176x144.obu` | 7,315 B | `193CE2320ED71250D5CBB599ACD2357FFF7FD660F8C89F72E6693B477145522C` | 17-leaf recursive tree; ffmpeg libdav1d + libaom decode 38,016 B, 0 differing |
| `src/l8_bitstream/tests/goldens/keyframe_176x144_recon.raw` | 38,016 B | `7B8A7EAD1A59FF8E9AF6B925AE024B3403791A7874160C82DFDD3DB279FDD090` | 176*144*3/2 |
| `src/l8_bitstream/tests/goldens/structural_keyframe_1280x720.obu` | 241,216 B | `506680727F5BC8CD305904396089AEA7B6A6C187E33CB31742364DB79FCE6377` | 300-leaf recursive tree (220 64x64 + 80 16x16); ffmpeg libdav1d + libaom decode 1,382,400 B, 0 differing |
| `src/l8_bitstream/tests/goldens/keyframe_1280x720_recon.raw` | 1,382,400 B | `456EBF845835E5A2AA8837984B6B83B43AD8B66D3E014CA9DACF79C1F8EC4A88` | 1280*720*3/2 |

The new artifacts drop the `structural_keyframe_grid_` prefix
(`structural_keyframe_176x144.obu`, `structural_keyframe_1280x720.obu`);
matrix B-14/B-15 use explicit filenames; CLI regenerates both byte-for-byte
(`test_cli.cpp:715-811`, ABI 176x144 `:772-810`); matrix script 382 / 365 /
24,050 B sha256
`6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`; matrix
doc 68 / 58 / 13,961 B sha256
`DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`; matrix
PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3).

RED (measured, in order):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | compile `test_p4_3_keyframe_grid.cpp(62/63)`: C2039 `keyframeGridGeometryValid` / `keyframeGridLeafCount` is not a member of `pipeline` (C3861 too) | predicate + leaf count land |
| 2 | semantic: updated recursive reader vs old all-NONE encoder on 176x144 read NONE, expected SPLIT, got alias symbol 0 -> HORZ; 1280x720 crashed the old `pAbove[64]` walk (SIGSEGV) | recursive encoder + 1024-mi arrays |
| 3 | real decoders (first recursive run, `&15` partition-context write): 176x144 libdav1d `diff=3439 first=22560` (row 128, x=32), libaom 0 B; 1280x720 libdav1d `diff=29798 first=901152` (row 704, x=32), libaom 0 B; root cause 32x32 at (32,64) read `left[16] = INVALID` -> ctx 8 vs `left[32] = 28` -> ctx 10 (first seen on 64x80 at row 64 x=32) | `updatePartitionContextFull` |
| 4 | CLI/artifact gate: `REQUIRE(readFile(... structural_keyframe_176x144.obu, &artifact))` 32,298 -> 32,299 assertions with the artifacts absent | add 2 `.obu` + 2 raws |

Mutations (restored clean and rebuilt each; measured): M1 alias
(`!has_rows && has_cols` writes symbol 0) -> l6 P4-3 7 cases / 4 passed / 3
failed, 4,521/4,590 assertions (69 failed); CLI P4-3 29,709/30,625 (916
failed); 176x144 obu 7,315 B, dav1d `diff=4210 first=22528`; killed. M2
split (64 partial never splits) -> l6 3 passed / 4 failed, 3,729/4,590 (861
failed); CLI P4-3 23,299/23,300 (1 failed); obu 9,007 B, dav1d `diff=4206
first=22528`; killed. M3 context clamp (`&15` on the full-frame left write)
-> l6 P4-3 stays green (writer and reader both use the helper); CLI P4-3
23,299/23,300 (1 failed, artifact 7,316 B vs 7,315); dav1d `diff=3439
first=22560`; killed. M4 prediction edge clamp (64x64 `nTopPx`/`nLeftPx` =
64) -> l6 stays green (the read-back does not re-check prediction); CLI P4-3
12,900/12,901 (1 failed, 176x168 artifact mismatch first); 176x144 obu
7,316 B, dav1d `diff=3734 first=11392`; killed.

GREEN (measured at `fbd3866`; live re-runs this pass match): l6 pipeline
432/432 cases / 571,836 assertions (P4-3 subset 7/4,590; was 428 / 634,023
at `4d79008`; +4 cases and -62,187 assertions = old 66,777-assertion flat
read-back replaced by 4,590 recursive assertions); l7 108/108 / 98,240; l8
51/51 / 7,774; cli 10/10 / 281,462 (was 10/10 / 35,195; +246,267 assertions);
l19 28/28 / 84,029; full ctest 21/21 passed, 0 failed, 377.44 s
(commit-message; Lead ran `ctest -R cli|l7_entropy|l8_bitstream` 3/3). GATE
920,805 B / 442 lines diff 0; `golden_rdo` 672,981 / 6,615; `golden_p2search`
60,034 / 665; `golden_p3rd` 118,071 / 1,154; `golden_p4hdr` 1,261 / 13;
`golden_p4lvl` 2,462 / 52 - all diff 0; 27 old `.obu` + 15 old raws
unchanged.

Deviations / limits (P4-3 tail):

- Forced tree only: 64x64 full-SB / 16x16 partial-edge leaves, DC_PRED
  luma + UV, skip=0, DCT_DCT, cfl=1 for 16x16 (cfl=0 for 64x64), filter-intra
  never chosen, 8-bit, 4:2:0/mono, single frame, single tile, q 1..255.
- 32x32 / 48x48 / 64x80 / 80x64 / 64x96 accepted by the walk/ABI (live CLI
  probe: 48x48 and 64x80 exit 0; 72x64 / 64x72 exit 4 with the named
  16x16-leaf refusal), but only 176x144 + 1280x720 have committed
  artifacts/decode rows; the read-back tests cover 80x64, 64x96, 32x32,
  176x144, 1280x720 and mono cells; 48x48 and 64x80 are NOT in the
  read-back matrix (the commit message's "32x32/48x48/64x80/80x64/64x96
  ... read-back-tested" grouping overstates it; recorded).
- The verbatim `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/
  `set_mi_row_col` port and a compiled-SVT symbol oracle are still not
  landed (composed equivalent over l7 writers).
- No new-geometry `.ivf` row; ABI version stays `0.4.0`; no generator change
  (`expected_p4hdr.txt`/`expected_p4lvl.txt` and the four P2/P3/P4 goldens
  untouched); `tools/verify_stream.ps1` unchanged (196 / 190 / 9,222 B).
- `src/l20_api/include/cusv1/av1_gpu_enc.h:57` still says "coded
  dimensions; P4-8 keyframe walk: 64x64 only" (stale; header `:9-27`,
  `create`/`send_frame`/`recon` implement the P4-3/P4-3 tail surface;
  recorded, not edited).

Handoff: P4-3b full-RD carried-state emission NOT started. Needs
`txfm_partition_context` + `write_tx_size_vartx`/`txfm_partition_update`
(`entropy_coding.c:4486-4555`) and the tx-size symbol chain
(`write_selected_tx_size`, `av1_code_tx_size`, `code_tx_size`,
`get_tx_size_context`, `:4585-4750`); inter headers must switch
`tx_mode_select` to 1 (`TX_MODE_SELECT`, carried by P4-1 `writeFrameHeaderObu`)
and `write_modes_b` emits tx-size symbols only then (`:5369-5379`); carried
state already in `ClBlk`/`inter_decision` (P3-10): `block_mi.skip`,
`block_mi.tx_depth`, `tx_type[]`/`tx_type_uv`, `eob.y/u/v`, `*_has_coeff`,
`cnt_nz_coeff`, `coeff_tmp_*`, `recon_tmp_*`. dtrace9 facts: every chosen
leaf of A..F2 has skip=0; txDepth=1 on B leaf 3, D leaves 2/3, D2 leaves 0/3,
E leaves 0..3, E2 leaves 0..3, F1 leaf 3, F2 leaves 1/3 (A, C stay txDepth
0) -> emitting carried TX state moves B/D/D2/E/E2/F1/F2 + recons (named
re-baseline like P3-10), updates dtrace9/l19/CLI/matrix; 9 keyframes + the
two frozen forced streams (`structural_inter_64.obu`,
`structural_inter_64_g32.obu`) stay unchanged unless their forced path is
wired. P4-4 multi-tile and P4-6 F0 4-frame all-intra not reached; plans in
the design doc P4-3 tail handoff (`:1677-1714`).

### P4-3b slice 1 `c1d6ca4` (2026-12-18 06:29:29 -0500): l7 tx-size / txfm-partition symbol writers + independent oracle

Additive: no existing artifact, CLI, ABI or golden change. `src/l7_entropy/
inter_symbols.{h,cpp}` gains the P4-3b reference writer surface and
`src/l7_entropy/tests/test_inter_symbols.cpp` an independent test-side oracle
+ l7-reader roundtrip. The running CDF carrier is the existing `InterFc`
(`txfm_partition_cdf[21][2]` and `tx_size_cdf[4][3][3]` defaults came from
P3-7; no CDF data added). Commit 4 files +961 lines / 0 deletions; non-test
src +293 added nb (h 74 + cpp 219; numstat +83/+237 lines); tests +540 added
nb (+558 lines); design doc +83 lines (+76 nb); cumulative P4 non-test src
added 3,126 nb.

| file | lines / non-blank / bytes | delta | anchors |
| --- | --- | --- | --- |
| `src/l7_entropy/inter_symbols.h` | 608 / 538 / 31,818 | +83 lines (+74 nb) | P4-3b block `:517-598`: `TxfmCtx` `:542-547` (`above`/`left` origin pointers + `mb_to_right_edge`/`mb_to_bottom_edge` 1/8-pel fields); `maxBlockWide`/`maxBlockHigh` `:550-551`; `txfmPartitionUpdate` `:556-557`; `txfmPartitionContext` `:561-562`; `writeTxSizeVartx` `:569-570`; `setTxfmCtxs` `:574-575`; `getTxSizeContext` `:581-583`; `writeSelectedTxSize` `:589-590`; `codeTxSizeInter` `:597-598` |
| `src/l7_entropy/inter_symbols.cpp` | 1,461 / 1,306 / 60,772 | +237 lines (+219 nb) | `kEbSubTxSizeMap` `:1234-1240` (common_utils.c:73-88), `kBlockSizeToTxSize` `:1241-1264` (common_utils.c:214-237); `bsizeToTxSizeCat` `:1267`, `bsizeToMaxDepth` `:1278` (inter_prediction.h:289-310), `getSqrTxSize` `:1289` (`entropy_coding.c:4466-4484`), `txSizeToDepth` `:1306`; writers `maxBlockWide` `:1318`, `maxBlockHigh` `:1326` (4427-4447), `txfmPartitionUpdate` `:1333` (4449-4464), `txfmPartitionContext` `:1344` (4486-4508), `writeTxSizeVartx` `:1362` (4510-4553), `setTxfmCtxs` `:1394` (4555-4573), `getTxSizeContext` `:1406` (4585-4618), `writeSelectedTxSize` `:1430` (4620-4640), `codeTxSizeInter` `:1439` (4663-4722); file ends `:1461` |
| `src/l7_entropy/tests/test_inter_symbols.cpp` | 2,633 / 2,560 / 128,945 | +558 lines (+540 nb) | new cases `:2151` ("P4-3b: txfm_partition context/update + writeTxSizeVartx roundtrip") and `:2374` ("P4-3b: setTxfmCtxs + getTxSizeContext + selected/intra TX size + codeTxSizeInter"); hand-derived table `:2168-2193`; oracle walk `:2211-2263`; writer `:2274-2288`; read-back `:2290-2355`; exhaustive context sweep `:2357-2373`; `codeTxSizeInter` arms `:2510-2620`; 2 cases / 10,010 assertions; l7 110/110 / 108,250 |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,797 / 1,653 / 146,751 | +83 lines (+76 nb) | "P4-3b slice 1" `:1716-1797`; handoff `:1783-1797` |

Ported (verbatim folds; reference citations in the header):
- `maxBlockWide`/`maxBlockHigh` (`entropy_coding.c:4427-4447`): block extent
  in mi units with the reference `mb_to_right_edge`/`mb_to_bottom_edge` clamp
  (`>> (3 + !!plane)`).
- `txfmPartitionUpdate` (`:4449-4464`): writes `tx_size_wide/high` over the
  `txsize_to_bsize[txb_size]` mi extent into above/left.
- `getSqrTxSize` (`:4466-4484`; TX_64X64 for 128/64, TX_32X32 for 32, TX_16X16
  for 16, TX_8X8 for 8, else TX_4X4) and `txfmPartitionContext` (`:4486-4508`):
  `category * 3 + above + left` with `txsize_sqr_up_map`, `get_sqr_tx_size`
  and `TX_SIZES - 1 - max_tx_size`; `TX_4X4` returns the dummy 0.
- `writeTxSizeVartx` (`:4510-4553`): `depth`/`sub_txs` recursion via
  `eb_sub_tx_size_map`/`eb_tx_size_wide_unit`/`eb_tx_size_high_unit`; symbol 0
  at `tx_size == tx_depth_to_tx_size[txDepth][bsize]`, 1 at a split;
  `MAX_VARTX_DEPTH` and `sub_txs == TX_4X4` arms only update contexts
  (`:4541-4544`).
- `setTxfmCtxs` (`:4555-4573`), `getTxSizeContext` (`:4585-4618`),
  `writeSelectedTxSize` (`:4620-4640`; `bsize_to_tx_size_cat` =
  `bsizeToTxSizeCat`, `bsize_to_max_depth` = `bsizeToMaxDepth`,
  `tx_size_to_depth` = `txSizeToDepth`), `codeTxSizeInter` (`:4663-4722`; the
  inter arm of `av1_code_tx_size`; `txModeSelect` = frame-header
  `TX_MODE_SELECT` gate, `bsize > BLOCK_4X4` = `block_signals_txsize`,
  inter+skip emits no tx-size symbol and only `setTxfmCtxs` with the skip
  extent).
- The two missing tables (`eb_sub_tx_size_map` common_utils.c:73-88,
  `blocksize_to_txsize` :214-237) copied verbatim; l7 cannot link l6/l16
  duplicates.

Deviations: lossless segments (`svt_av1_is_lossless_segment`) not wired
(P4-9); non-lossless gate assumed; intra arm split into `getTxSizeContext` +
`writeSelectedTxSize` + `setTxfmCtxs` (caller threads the context) instead of
one `code_tx_size` entry. No mutation table recorded: RED = compile failure
plus a first run with 21 failed assertions from three corrected hand-derived
expectations.

Tests (2 new cases / 10,010 assertions; l7 110/110 / 108,250, was 108 /
98,240): independent oracle transcription of `get_sqr_tx_size`/
`txfm_partition_context`/`txfm_partition_update`/the recursive walk;
hand-derived context/symbol sequences - 64x64 d0 `{0}`, d1 `{0,3,3,3,3}`;
32x32 d0 `{6}`, d1 `{6,9,9,9,9}`, d2 `{6,9,10,10,11}` (depth-2 TX_8X8
grandchildren update the left 0..3 / above 0..7 context bytes before the next
sibling reads them; contexts 8 over 8x8 mi); 16x16 d1 `{12,15,15,15,15}`;
8x8 d0 `{18}`; 8x8 d1 ONE symbol at ctx 18 with contexts 4 over 2x2 mi (the
`sub_txs == TX_4X4` stop). Each symbol read back through `odEcReadSymbol`
with the copied pre-write FC; whole-family CDF adaptation lockstep.
Exhaustive `txfmPartitionContext`: bsize 8x8..64x64 x all 19 tx sizes x 16
above/left byte pairs (ctx always 0..20); `setTxfmCtxs` skip/no-skip;
`getTxSizeContext` availability x inter/intra x neighbour bsize;
`writeSelectedTxSize` at bsize 16x16/32x32/64x64 for every depth (cat 1/2/3,
alphabet 3) + bsize 4x4 gate (0 symbols); `codeTxSizeInter` for txModeSelect
0, skip 1, bsize 4x4 (0 symbols + context extent), and txModeSelect 1 /
txDepth 1 32x32 5-symbol readback.

RED: compile against the pre-slice `inter_symbols.{h,cpp}`:
`test_inter_symbols.cpp(2270,18): error C2039: 'TxfmCtx': is not a member of
'entropy'` (also C2065/C2146 on `xd`) and `(2271,18): error C3861:
'writeTxSizeVartx': identifier not found`. After restoring the
implementation the first test run failed 21 assertions of the new cases:
three hand-derived expectations were wrong (a bogus
`txsize_sqr_up_map`-vs-block-width check; 32x32 d2 sibling contexts, which
the reference walk moves to 10/10/11 via the depth-2 TX_8X8 context updates;
8x8 d1, where `sub_txs == TX_4X4` stops after one symbol). Test-side reference
transcription kept as oracle; hand expectations corrected; all 108 older
cases green throughout. GREEN: l7 110/110 / 108,250; ctest 21/21 @ 381.04 s;
six goldens diff 0 (GATE 442 / 920,805 B sha `8F022E82...`); 29 `.obu` + 17
raws unchanged; matrix not re-run (no artifact/CLI change).

### P4-3b slice 2 `03c417d` (2026-12-18 06:57:22 -0500): full-RD carried-state end-to-end emission for artifact B + MD-predictor finding

First end-to-end carried-state `TX_MODE_SELECT` stream: artifact B (2x2
searched grid) emits the full-RD winner's skip / tx-depth / tx-type / EOB /
quantized coefficients, its V4 header carries `tx_mode_select = 1`, and both
decoders reproduce the committed frame-1 recon byte-exactly. Other searched
artifacts (A, C, C2, D, D2, E, E2, F1, F2) not yet wired. Commit 17 files
+493/-45 lines; non-test src +317 added / -41 deleted nb (net +276); tests +36
added / -3 deleted nb; design doc +134 lines (+125 nb); matrix doc +1/-1
line; cumulative P4 non-test src added 3,443 nb.

| file | lines / non-blank / bytes | delta (added/deleted nb) | anchors at `03c417d` |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.cpp` | 3,900 / 3,663 / 204,774 | +136/-19 lines (+135/-19 nb) | `carriedState` `:3354-3361`; `plan.skip` `:3483-3486`; `writeSearchedInterGridLeaf` + tx-size calls `:3510-3521`; carried skip/coefficient chains `:3522-3556`; luma per-TU loop `:3536-3545`; chroma U/V `:3546-3555`; recon rebuild `:3574-3614`; `odEcStopEncode` `:3628`; a +1 line at `:5` shifts every pre-slice anchor by one at `03c417d` (P4-3 tail anchors stay `fbd3866` values) |
| `src/l6_pipeline/inter_decision.h` | 422 / 399 / 20,975 | +39/-3 lines (+38/-3 nb) | `InterCarriedState` `:258-273` (`reconY/U/V`, `quantY/U/V`, `dqY/U/V`); `decideInterBlock64` carrier arg `:282-284`; `decideInterGrid2x2` carrier array `:332-337`; `kInterGridLeaves` `:302` |
| `src/l6_pipeline/inter_decision.cpp` | 3,485 / 3,319 / 157,388 | +37/-5 lines (+37/-5 nb) | `fillClBlk` `:2789-2910`; carrier copy `:2880-2908` (memcpy recon/quant/dq `:2885-2895`, `ClBlk` pointers `:2896-2907`); `decideInterBlock64` `:3145-3146`; `decideInterGrid2x2` `:3241-3242` |
| `src/l6_pipeline/inter_emission.h` | 193 / 184 / 12,020 | +16 (+16/-0 nb) | `writeSearchedInterLeafTxSize` `:49-55`; `writeSearchedInterGridLeafTxSize` `:56-60`; `InterSearchedLeafPlan.skip` `:107-110` |
| `src/l6_pipeline/inter_emission.cpp` | 884 / 825 / 43,008 | +38/-2 lines (+36/-2 nb) | txfm-context arrays `:55-58`; reset to 0xFF `:63-104`; `fillSearchedLeafCarriers` skip `:148-180` (`:177-179`); tx-size writers `:462-478`; skip context from neighbour grid `:511-516` (`av1_get_skip_context`; B leaf0 ctx 0, leaves 1/2/3 ctx 1) |
| `src/l6_pipeline/coding_loop_driver.h` | 1,048 / 972 / 45,589 | +6 (+6/-0 nb) | `ClBlk.dq_tmp_y/u/v` `:312-317` |
| `src/l8_bitstream/bitstream.h` | 326 / 291 / 18,714 | +11/-1 lines (+11/-1 nb) | `assembleTwoFrameTUv4` trailing `txModeSelect` decl `:232-239`; `InterFrameHeaderParams.txModeSelect` `:285-289` |
| `src/l8_bitstream/bitstream.cpp` | 855 / 797 / 47,330 | +24/-7 lines (+23/-7 nb) | `writeInterFrameHeaderParams` trailing arg `:468-479`; tx_mode map `:579-582`; V3/V4 `:617-625`; `writeInterFrameHeaderV4Tx` `:629-633`; V5/V6 pass `p.txModeSelect` `:635-650`; `assembleTwoFrameTUv4` `:783-804` |
| `src/l8_bitstream/stream_writer.h` | 154 / 141 / 8,096 | +4 (+4/-0 nb) | `FrameConfig.txModeSelect` `:97-100` |
| `src/l8_bitstream/stream_writer.cpp` | 368 / 349 / 16,882 | +3/-1 lines (+3/-1 nb) | `buildFramePcs` tx_mode `:246-248` |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,635 / 1,532 / 82,508 | +8/-3 lines (+8/-3 nb) | `encodeSearchedInterGrid2x2Frame` `:308`; heap carrier `std::vector<InterCarriedState> gridCarried(4)` `:379-383`; `encodeFrameInterQ` `:413-415`; `assembleTwoFrameTUv4(..., 64, 1)` `:421-423` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 598 / 566 / 27,244 | +34/-2 nb | artifact-B case `:410`; heap carrier `:511-514`; direct walk `:556-558`; independent TU assembly `:561-563`; `P4B_DUMP_B_RAW` `:575-587`; artifact pin `REQUIRE(tuSize == artifact.size())` `:589-597` |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,001 / 976 / 41,964 | +2/-1 lines (+2/-1 nb) | parser reads `tx_mode_select` into `FrameConfig.txModeSelect` `:365-368`; zero-invention oracle `:772` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,931 / 1,778 / 155,136 | +134 lines (+125 nb) | slice 2 `:1799-1931`; FINDING `:1850-1865`; ledger `:1867-1879`; RED `:1881-1893`; tests/gates `:1895-1900`; handoff `:1908-1931` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 | +1/-1 line | A-13 `:26` 236 -> 209 only; sha `DE086373...85CBE7` -> `80BEAAD5...66B75D` (same byte size) |

What landed (device references in the table): TX_MODE_SELECT header
(`InterFrameHeaderParams.txModeSelect`; private trailing arg; V4
`writeInterFrameHeaderV4Tx`; `assembleTwoFrameTUv4(..., txModeSelect)`;
`FrameConfig.txModeSelect` -> `HD_TX_MODE_SELECT`; P4-1 oracle parses it into
`FrameConfig`); `InterCarriedState` winner recon/quant/dq + `ClBlk.dq_tmp_*`;
optionally carried `decideInterBlock64`/`decideInterGrid2x2` (l19 allocates
4 x ~55 KB on the heap; a stack array SIGSEGV'd the l19 test);
`InterSearchedLeafPlan.skip` honored only on the carried path (pre-P4-3b
fixed drivers keep skip = 0); skip context from the neighbour grid;
`writeSearchedInterLeafTxSize`/`writeSearchedInterGridLeafTxSize` emit
`codeTxSizeInter` with per-tile txfm contexts reset to 0xFF; carried per-TU
luma chains in `tx_org[BLOCK_32X32][1][txDepth][ti]` order (depth 1: TL, TR,
BL, BR) with carried eob/tx_type and flat quant/dq offsets (B leaf3 eob
22/36/0/0), then U then V TX_16X16 (eob 4/4), skip leaves none; recon rebuilt
from the emitted syntax = decoder-conformant prediction (l19 adapter) +
inverse transforms of carried dq (TX_32X32 depth 0; 4 x TX_16X16 at tx_org
origins depth 1; chroma 16x16; skipped TUs not transformed; skip leaves =
prediction). B tx-size: leaf0/1 skip -> context only; leaf2 txDepth 0 -> one
symbol 0; leaf3 txDepth 1 -> 1 then four child 0 symbols over 8x8 mi.

FINDING (recorded, NOT fixed): full-RD `cb.recon` (the dtrace9 recon
digests) is NOT the decode-side recon on fractional-MV right-column leaves.
Decoded frame 1 vs the full-RD carried recon differed by 1,259/6,144 bytes:
leaf0 0, leaf1 Y 512/1,024 + U 192/1,024, leaf2 0, leaf3 Y 555/1,024 (all
+/-1; carried leaf hashes match the dtrace9 digests). Leaf1 is skip=1 (recon
= prediction), so the full-RD MD prediction path (l17
`interPuPredictionAv1` -> `interPrediction` with `blk_org` origins) disagrees
with the decoder/l19-adapter predictor for a 32x32 block at x=32 at half-pel
MV (0,-36); the same MV at x=0 matches exactly. Latent since P3-10 (dtrace9
recon pins were measured on `cb.recon`, never decoder-verified). Fixing the
MD predictor moves full-RD recon/costs/decisions and the dtrace9/dtrace2..8/
artifact baselines -> own slice. Committed B raw is the decode-side recon
(libdav1d and libaom identical); carried skip/txDepth/txType/EOB/quant are
the full-RD winner's; leaf2's recon still matches `cb.recon`.

Named re-baseline ledger:

| item | at `fbd3866` | at `03c417d` | note |
| --- | --- | --- | --- |
| `structural_inter_search64_g32.obu` | 236 B sha256 `EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046` | 209 B sha256 `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26` | first diffs: byte 168 0x43 -> 0x28; byte 178 0x00 -> 0x02 (`tx_mode_select`); payload rewritten from byte 180; 27 B smaller because carried skip leaves drop coefficient chains |
| `inter_search64_g32_recon.raw` | 6,144 B sha256 `E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC` | 6,144 B sha256 `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7` | decode-side recon, both decoders identical |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 B sha `DE086373...85CBE7` | 68 / 58 / 13,961 B sha `80BEAAD5...66B75D` | A-13 `:26` only, 236 -> 209 |
| 28 other `.obu` + 16 other raws; 9 keyframes; forced `structural_inter_64*` | byte-identical | byte-identical | `git diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = the 2 B binaries only |
| six goldens; dtrace2..9; l19 decision oracles | unchanged | diff 0 / unmoved | GATE 442 / 920,805 B sha `8F022E82...`; rdo 6,615 / 672,981 B; p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B |

RED: with the carrier wired but the emitter still on old fixed chains, the
l19 artifact-B test failed its pin `REQUIRE( tuSize == (std::uint32_t)
artifact.size() )` values `REQUIRE( 209 == 236 )` (208 before the tx-size/
skip arm split). First fresh streams did not decode: libdav1d "Decoding
error: Invalid data found when processing input"; libaom "Failed to decode
frame: Corrupt frame detected / Additional information: Failed to decode tile
data" (skip leaves still emitted coefficient chains; then a swapped
`writeSkip(ctx, skip)` argument order). After the syntax decoded, decoded F1
vs the full-RD carried recon was 1,259/6,144 apart (FINDING); rebuilding recon
from carried dq + emitter prediction gave 0/6,144 on both decoders.
Isolation: a syntax-only intermediate (old chains + tx-size symbols +
tx_select bit) decoded 12,288 B and matched the old recon 0 diffs, pinning
the failure to carried chains/recon. No mutation table recorded for either
slice.

GREEN: l19 28/28 / 83,975 (was 28 / 84,029; -54 = shorter B byte/raw compare
loops); l8 51/51 / 7,774 (unchanged; +0 assertions - the P4-1 oracle change
replaces a `fail()` with an assignment); l6 432/432 / 571,836; l7 110/110 /
108,250; cli 10/10 / 281,462; ctest 21/21 @ 376.93 s; `verify_decode4
-InterSearch2 64`: F0/F1 6/6 planes CONTENT 1:1 (committed ecs432 F0 + new
g32 recon), libaom 12,288 B == libdav1d; `-InterSearch 64` (A) unchanged;
matrix PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3). Guards: six goldens diff 0;
28 other `.obu` + 16 other raws unchanged; dtrace2..8/9 rows do not move.

Handoff (design `:1908-1931`): D/D2/E/E2/F1/F2 (2x2 grids, V6) - heap
`InterCarriedState[4]` into `decideInterGrid2x2`, `txModeSelect = 1`,
`assembleTwoFrameTUv6(..., hp)`; D/D2 OBMC/WARPED, E/E2 all four leaves
txDepth 1, F2 mixes 0/1; each own re-baseline + decode gate. C/C2 (3-frame
V5) - thread carrier into compound decision + `txModeSelect`, add carried
skip/tx-size/per-TU chains to the multi-ref leaf writer. A (single 64x64) -
blocked on TX_64X64 full-loop layout (P3-10 a3c6): quantizer reads its 32x32
scan from a natural 64-stride buffer while dq is natural 64x64; needs the
emission-domain fix first. Depth-2 TX chains (16 TUs), rect TX, lossless gate
not exercised by B; MD-predictor deviation needs its own slice.

### P4-3b slice 3 `68a919d` (2026-12-18 07:11:08 -0500): carried-state emission for D, D2, E, E2, F1, F2 + named re-baseline

All six remaining 2x2-grid searched artifacts now emit the full-RD winner's
carried TX state under a `TX_MODE_SELECT` header and decode byte-exactly to
the committed recon on libdav1d and libaom. No new emission code: the
slice-2 carried path (skip grid, per-tile txfm ctx, per-TU chains in tx_org
order, carried-dq recon rebuild, decoder-conformant prediction incl. the
OBMC / WARPED / GM / IFS / inter-intra arms) is generic over the grid
drivers. Commit 19 files +203/-42 lines (12 goldens, 4 l19 test files,
`forced_inter_driver.cpp`, design doc, matrix doc); non-test src +35 added /
-6 deleted nb (net +29); tests +64 added / -20 deleted nb (4 files); design
doc +92/-5 lines (+83/-5 nb); matrix doc +8/-8 lines (+8/-8 nb); cumulative
P4 non-test src added 3,478 nb.

| file | lines / non-blank / bytes | delta (added/deleted nb) | anchors at `68a919d` |
| --- | --- | --- | --- |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,664 / 1,561 / 84,254 | +35/-6 lines (+35/-6 nb) | D `:431`/carrier `:511-512`/`hp :559`/assemble `:562`; D2 `:589`/`:667-668`/`:720`/`:723`; E `:754`/`:830-831`/`:885`/`:890`; E2 `:912`/`:991-992`/`:1052`/`:1057`; F1 `:1074`/`:1151-1152`/`:1217`/`:1220`; F2 `:1237`/`:1317-1318`/`:1383`/`:1386`; B driver unchanged `:308`/`:381-382`/`:422` |
| `src/l19_encoder/tests/test_p2_13_obmc_artifact.cpp` | 158 / 147 / 7,038 | +31/-8 lines (+30/-8 nb) | test `:79`; `dumpIfEnv("P2_DUMP_OBMC"...)` `:98`; raw vector `:101-109` (`P2_DUMP_OBMC_RAW` `:109`); artifact read/pin `:113-115`; byte compare `:116` (M1 `CHECK(0 == 2)`); raw compare loop |
| `src/l19_encoder/tests/test_p2_13b_warped_artifact.cpp` | 168 / 157 / 7,318 | +30/-9 lines (+29/-8 nb) | test `:78`; `P2_DUMP_WARPED` `:96`; raw vector `:99-107` (`P2_DUMP_WARPED_RAW` `:107`); artifact pin `:111-113` |
| `src/l19_encoder/tests/test_p2_15_ifs_artifact.cpp` | 198 / 184 / 9,259 | +3/-2 lines (+3/-2 nb) | header pin `kHdr[11]` `:137-139` (`...6d 90 00 00 0a 00`); artifact pin `:128-130`; raw compare `:176-197` |
| `src/l19_encoder/tests/test_p2_15b_ii_artifact.cpp` | 209 / 195 / 9,999 | +2/-2 lines (+2/-2 nb) | header pin (new 11-byte V6 bytes `...43 64 00 00 02 80`); artifact pin `:126-128`; raw compare |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,018 / 1,856 / 160,439 | +92/-5 lines (+83/-5 nb) | slice 3 `:1908-2018`; RED `:1941-1948`; M1 `:1950-1956`; ledger `:1958-1984`; tests/gates `:1986-1993`; NB `:1995-1998`; handoff `:2000-2018` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,960 | +8/-8 lines (+8/-8 nb) | A-16..A-21 `:29-34` (225/261/962/1165/209/307); B-05/B-06 `:44-45`; sha `80BEAAD5...66B75D` -> `412BD12C...D9F274` (-1 B) |
| 12 goldens | binaries | 6 `.obu` + 6 raws replaced | ledger below |

Per-driver wiring (all six: heap `std::vector<pipeline::InterCarriedState>
gridCarried(4)` passed to `decideInterGrid2x2(in, &gd, gridCarried.data())`,
`hp.txModeSelect = 1`, existing `assembleTwoFrameTUv6(tu, keyTile, w0.pos,
interTile, w1.pos, hp, 64)`): D `encodeSearchedInterObmcFrame` `:431` carrier
`:511-512` `hp :559` assemble `:562`; D2 `encodeSearchedInterWarpedFrame`
`:589` `:667-668` `:720` `:723`; E `encodeSearchedInterGmFrame` `:754`
`:830-831` `:885` `:890`; E2 `encodeSearchedInterGmRotFrame` `:912`
`:991-992` `:1052` `:1057`; F1 `encodeSearchedInterIfsFrame` `:1074`
`:1151-1152` `:1217` `:1220`; F2 `encodeSearchedInterIiFrame` `:1237`
`:1317-1318` `:1383` `:1386`.

Carried state exercised: D OBMC leaves 2/3 txDepth 1, leaves 0/1 skip=1; D2
WARPED leaves 0/3 txDepth 1 + OBMC leaf3, leaves 1/2 skip=1; E all four
leaves txDepth 1 (TL GLOBALMV TRANSLATION + 3 NEARESTMV); E2 all four
GLOBALMV ROTZOOM (warp predictor from the carried `blk.wm[0]` model), all
txDepth 1; F1 switchable IFS leaf3 txDepth 1, leaf2 txDepth 0, leaves 0/1
skip=1; F2 inter-intra leaf0 txDepth 0, leaf1 skip=1 txDepth 1, leaf2
txDepth 0, leaf3 txDepth 1. Rebuild recon = emitter prediction over the
carried leaf grid + inverse transforms of the carried dq; decoded F1 ==
emitted raw 0 differing on libdav1d and libaom (byte-identical to each other,
12,288 B).

Tests: D/D2 artifact tests gain `dumpIfEnv` helpers (`P2_DUMP_OBMC` /
`P2_DUMP_OBMC_RAW`, `P2_DUMP_WARPED` / `P2_DUMP_WARPED_RAW`) and compare a
built 6,144 B raw vector instead of three inline loops (assertion count
unchanged; dump before the artifact pin); E/E2/F1/F2 already had write-golden
dump hooks (`P2_DUMP_GM`/`GMR`/`IFS`/`II`), used to regenerate their goldens.
F1/F2 pin the new 11-byte V6 header bytes (header length unchanged;
`tx_mode_select` bit added): F1 `...6d 90 00 00 02 00` -> `...6d 90 00 00 0a
00` (`test_p2_15_ifs_artifact.cpp:137-139`); F2 `...43 64 00 00 00 80` ->
`...43 64 00 00 02 80`.

RED: fresh carried TUs vs old fixed-chain artifacts - E `REQUIRE( tuSize ==
(std::uint32_t)artifact.size() )` values `REQUIRE( 962 == 1630 )`; E2
`REQUIRE( 1165 == 1724 )`; F1 `REQUIRE( 209 == 234 )`; F2 `REQUIRE( 307 ==
323 )`; D and D2 failed the same artifact-size pin (1 failed of 3 assertions
each; fresh TU 225 B vs old golden 272 B, 261 B vs old golden 301 B). All six
fresh streams decoded 12,288 B immediately with libdav1d and libaom identical
and 0 differing vs the rebuilt raw; the only follow-up was the F1/F2 pinned
header-byte arrays. MUTATION M1 (D driver): forcing `hp.txModeSelect = 0`
keeps the 225 B TU length, flips header byte 178 0x02 -> 0x00; the D artifact
test fails `CHECK( (unsigned)tu[i] == (unsigned)artifact[i] )` at
`test_p2_13_obmc_artifact.cpp:116` with `values: CHECK( 0 == 2 )` (1 failed /
6,414 assertions; oracle assertions all pass); the mutated stream still
decodes (libdav1d exit 0, 12,288 B) but F1 differs 2,422/6,144 vs the
committed OBMC raw. Reverted; l19 back to 28/28 / 82,620.

Named re-baseline ledger (only these 12 golden files; old values are the
`03c417d`/P2 state and stay as history):

| artifact / raw | at `03c417d` | at `68a919d` |
| --- | --- | --- |
| `structural_inter_search64_obmc.obu` | 272 B sha `16CAA0FA3DA856C3B2350A0DFBE6E6CF8C6CF3E054198CA06AC8C2B6CFE838F4` | 225 B sha `477738F33523CB0FCAFB35D18FF8B6732F966F9D42CDA5F916E98135587CF74B` |
| `structural_inter_search64_warped.obu` | 301 B sha `118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF` | 261 B sha `DE381FFAA44C65772EBC229B40288D9DF24B8A7435784820496F23A774AFE8BF` |
| `structural_inter_search64_gm.obu` | 1,630 B sha `840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC` | 962 B sha `05F29FE3B95AEDD05B721DD49D304833151E0C09A1960093204986A1C5061129` |
| `structural_inter_search64_gm_rot.obu` | 1,724 B sha `EC6C177EB6431191F0E2EAD82C1AFE8BF98067A5B9C919541F2067E613F4F27C` | 1,165 B sha `93282BCB0464B55D551DFCA6D1175550DFF720B12201772C74C819C05F0D50B2` |
| `structural_inter_search64_ifs.obu` | 234 B sha `86FAF15F5C80982C8037C4BEC55CA07412CBA9B0183461C2DF44236A2BAA6460` | 209 B sha `4221EFCC41415744CF83A670D8F6B26EA213786757E0E01FB948B8D11E2A76CA` |
| `structural_inter_search64_interintra.obu` | 323 B sha `5D47245B2F94385118DA8BF6B1DC4D7862A9EA92746480CC93BF862F36D013EE` (P3-10; 333 B `18A08D8E...` at P2-15b) | 307 B sha `DCE379004DA68FC3A416D0B62D7E5AC0303DCE77726FB881F222B5AF462ECFFE` |
| `inter_search64_obmc_recon.raw` | 6,144 B sha `82354F1DCE19DAF4F5D50B96BF7CCF84F3F4C3D1839645A1F65365A8EEBA9B36` | 6,144 B sha `AC5561A2D388A8BC4A365B38BCB7767266FAFDA0429B6FDD06DC1A9CBAA74235` |
| `inter_search64_warped_recon.raw` | 6,144 B sha `11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81` | 6,144 B sha `FCCACEE30DE0CD3DA6CF2F9A8A6978C97FC5607A587AD306905317F9FD41E0FE` |
| `inter_search64_gm_recon.raw` | 12,288 B sha `0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304` | 12,288 B sha `6B672D565FE407529E6DCB9888D0371B4F3348536745F58FE5E70306ED3888C7` |
| `inter_search64_gm_rot_recon.raw` | 12,288 B sha `53435F4EEAD0D9EFB9BF818B18A70A2B56E8542EEA27BFD9EE787C37071D585F` | 12,288 B sha `6CD67F52E75C224F021397BB3D9FA503633B24200503302C7DCBAA5C4D0183A6` |
| `inter_search64_ifs_recon.raw` | 12,288 B sha `BD54CF5BC6A2478F39388C02CC335C057303CE547170FC02FD35B9F14E1576F7` | 12,288 B sha `C561C2EDA7978DD0F3B01C3F5BFC5B352A5A5DAE9651B0A3388AE9555FB36306` |
| `inter_search64_interintra_recon.raw` | 12,288 B sha `4B27786B4378F7814109786791C50DAC1E92177B23BFE16E2A6A55BD50120F3D` | 12,288 B sha `8AC78D684AD38AFE5988C4FEE24FA99DB23486C8CB38883ADBA4FF0DE12189A6` |

F0 of E/E2 unchanged (12,288 B raw = F0 + F1); the reseeded raws are the
decode-side carried recon. Unchanged: 23 other `.obu` + 11 other raws (9
keyframes, forced `structural_inter_64*`, A, B, C, C2, sps720p, grid
artifacts); six goldens diff 0; dtrace2..9 unmoved (E oracle pins fullCost
399,226,140 and 655,998,313 / 492,854,633 / 353,333,054 still pass).

GREEN: l19 28/28 / 82,620 (was 28 / 83,975 at `03c417d`; -1,355 = shorter TU
byte loops for the six shrunken artifacts: D -47, D2 -40, E -668, E2 -559,
F1 -25, F2 -16; D/D2 test edits alone moved 83,975 -> 83,888, then
E/E2/F1/F2 -1,268; same 28 cases, no new case); l6/l7/l8/cli unchanged; full
ctest 21/21 @ 379.31 s; `verify_decode4 -InterSearchO/W/G/G2/F/II 64` each
exit 0 CONTENT 1:1 (F0/F1 planes; libaom 12,288 B == libdav1d; 0 differing vs
committed raw); matrix PASS 39 FAIL 0 SKIP 0; GATE expected 920,805 B ==
out.txt, 0 diff lines. Matrix doc rows A-16..A-21 sizes 272->225, 301->261,
1630->962, 1724->1165, 234->209, 323->307 and B-05/B-06 234->209 / 323->307;
doc 13,961 -> 13,960 B sha `412BD12C...D9F274`.

Handoff: C/C2 (3-frame V5: carrier into compound decision, `txModeSelect`
through `InterFrameHeaderParams`, carried skip/tx-size/per-TU chains in the
multi-ref leaf writer); A (single 64x64 leaf, blocked on the TX_64X64
full-loop emission-domain layout a3c6); depth-2 TX chains (16 TUs), rect TX,
lossless gate not exercised; MD-predictor finding stays a separate slice.
Next carried slice (in flight): A + C/C2 together - A and C frame 1 share
the single 64x64 leaf (NEWMV (4,-32), shared `inter_search64_recon.raw`);
C/C2 frame 2 is a single 64x64 compound leaf; TX_64X64 carried quant lives in
the compact 32x32 token domain (`fwdTxfm2d64x64N2` + `handleTransform64x64N2N4`
repack, `scan32x32`, dq 32x32 raster -> expand dq 32x32 to 64-stride +
`invTxfm2dAdd64x64`, emit quant via `scan32x32` +
`writeBlockCoeffs(TX_64X64)`). Design anchors: slice 3 `:1908-2018`, RED
`:1941-1948`, M1 `:1950-1956`, ledger `:1958-1984`, tests/gates
`:1986-1993`, handoff `:2000-2018`.

### P4-3b slice 4 `63f6f4f` (2026-12-18 07:27:00 -0500): carried-state emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline

All remaining searched artifacts now emit the full-RD winner's carried TX
state; all ten searched artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are
carried-state TX_MODE_SELECT streams. The single 64x64 leaf path (A, C
frame 1, C/C2 frame 2) was the old fixed residual recomputation. KEY
CORRECTION to the P3-10 handoff note: the full-loop TX_64X64 quant is
ALREADY in the compacted 32x32 token domain (`estimateTransformN2` ->
`handleTransform64x64N2N4` repacks rows 1..31 into the first 32x32 indices;
`defaultScan32x32` reads the 1024 token positions; quant and dq are 32x32
rasters), so NO emission-domain fix was needed: expand the carried 32x32 dq
into a 64-stride buffer for `invTxfm2dAdd64x64` and emit the carried 32x32
quant with `scan32x32` / `writeBlockCoeffs(TX_64X64)`. Commit 18 files
+431/-93 lines (6 goldens, 2 l19 test files, 6 l6 files,
`forced_inter_driver.cpp`, `main_rdo.c`, `expected_rdo.txt`, design doc,
matrix doc); non-test src +187 added / -51 deleted nb (net +136); tests +67
added / -3 deleted nb; `main_rdo.c` 15 changed lines (net 0); design
+155/-19 lines (+144/-19 nb); matrix doc +3/-3 lines/nb; cumulative P4
non-test src added 3,665 nb.

| file | lines / non-blank / bytes | delta (added/deleted nb) | anchors at `63f6f4f` |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.cpp` | 3,996 / 3,759 / 209,731 | +131/-35 nb | single-leaf carried detection `:3157-3193` (assert `carryTxDepth == 0` at `:3193`, guarded by `!carriedState`); TX_64X64 compact chain `:3259-3288`; chroma chains `:3290-3320`; symbol block with `carrySkip` `:3322-3345`; tx-size `:3346`; carried chains `:3342-3360`; recon `:3377-3395`; grid path `:3454`/`:3579` (unchanged) |
| `src/l6_pipeline/inter_decision.h` | 424 / 401 / 21,126 | +3/-1 nb | `InterCarriedState` `:258-273`; `decideInterBlock64` `:282-284`; `decideInterCompoundBlock64` `:290-293`; `decideInterGrid2x2` `:338-339` |
| `src/l6_pipeline/inter_decision.cpp` | 3,485 / 3,319 / 157,425 | +2/-2 nb | `fillClBlk` carried `:2790`/`:2882-2908`; `decideInterBlock64` `:3145`; `decideInterCompoundBlock64` `:3195-3199` (forwards carried to `:3145`) |
| `src/l6_pipeline/inter_emission.h` | 209 / 200 / 12,827 | +18/-2 nb | `writeSearchedInterLeafSymbols` trailing `int skip = 0` `:45-48` (comment `:49-50`); `writeSearchedInterLeafTxSize` `:56-57`; `InterSearchedMultiRefPlan` carried fields `:178-191`; `writeSearchedInterMultiRefLeafSymbols` trailing `int skip = 0` `:193-194` |
| `src/l6_pipeline/inter_emission.cpp` | 884 / 825 / 43,115 | +6/-6 nb | `writeSearchedInterLeafSymbols` `:396-415` (`writeSkip` `:415`); `writeSearchedInterLeafTxSize` `:462-467`; `writeSearchedInterMultiRefLeafSymbols` `:620` (`mb.skip` `:655`, `writeSkip` `:661`) |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,686 / 1,583 / 85,415 | +27/-5 nb | A `encodeSearchedInterFrame` `:194`, `gridCarried(1)` `:270-271`, `assembleTwoFrameTUv4(..., 64, 1)` `:298`; `fillMultiRefPlan` `:1403`, carried copy `:1425-1438`; C/C2 shared `encodeSearchedInter3Frame` `:1444`, `gridCarried(2)` `:1516`, frame 1 `decideInterBlock64` `:1518`, plan1 `:1534`, frame 2 `decideInterCompoundBlock64` `:1609`, plan2 `:1625`, `h1.txModeSelect = 1` `:1646`, `h2.txModeSelect = 1` `:1654`, `assembleThreeFrameTUv5` `:1658`; `encodeSearchedInterCompoundFrame` `:1668`, `encodeSearchedInterMaskedFrame` `:1676` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 628 / 596 / 28,279 | +32/-2 nb | `P4B_DUMP_A` `:255`; `gridCarried(1)` `:313-314`; artifact byte compare `:268` (M1 `CHECK(0 == 2)`); `P4B_DUMP_A_RAW` `:409`; direct re-assembly compare `:395` (M1 `CHECK(2 == 0)`) |
| `src/l19_encoder/tests/test_p2_12_compound_artifact.cpp` | 498 / 474 / 23,706 | +35/-1 nb | `P2_DUMP_C`/`P2_DUMP_C_RAW` `:143-144`; C artifact pin `:148-150`; direct frame-1 carrier `:233-234`; C2 `P2_DUMP_C2`/`P2_DUMP_C2_RAW` `:416-417`; C2 artifact pin `:421-423` |
| `tools/golden_gen/main_rdo.c` | 3,431 / 3,335 / 186,092 | +15/-15 nb (net 0) | cmp 16 `candsC[7]` `:3117-3126`; cmp 17 `candsC2[7]` `:3230-3240`; `emit_inter_masked_compound` `:3225` |
| `tools/golden_gen/expected_rdo.txt` | 6,615 / 6,615 / 672,983 | +2/-2 lines | rows 6518 (cmp 16), 6551 (cmp 17); sha `CC0AE101...FB57E6` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,154 / 1,981 / 168,484 | +155/-19 lines (+144/-19 nb) | slice 4 `:2000-2154`; finding `:2056-2062`; G2 `:2064-2078`; ledger `:2080-2095`; RED `:2097-2109`; M1 `:2111-2119`; tests `:2121-2127`; NB `:2129-2133`; handoff `:2135-2154` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,960 | +3/-3 lines/nb | A-12 `:25` 194, A-14 `:27` 211, A-15 `:28` 212; sha `412BD12C...D9F274` -> `377D4ED3...DBDE4` |
| 6 goldens | binaries | 3 `.obu` + 3 raws replaced | ledger below |

What landed: `decideInterCompoundBlock64` gains optional trailing
`InterCarriedState* carried` (`inter_decision.h:291-293`, forwarded at
`inter_decision.cpp:3195-3199`); A/C frame 1 pass heap
`std::vector<InterCarriedState>(1)` to `decideInterBlock64`
(`forced_inter_driver.cpp:270-271`; C/C2 shared body `:1516-1518`); C/C2
pass `gridCarried(2)` (frame 1 through `decideInterBlock64`, frame 2
through `decideInterCompoundBlock64`); `fillMultiRefPlan` (`:1403`) copies
the decided blk's carried quant/dq pointers, eob y/u/v, skip and txDepth
into `InterSearchedMultiRefPlan` (`:1425-1438`) because C/C2 emit through
the multi-ref plan whose ClBlk is rebuilt from the plan. Single-leaf
emission in `encodeFrameInterQ` (lumaB==64): carried state switches the
branch from residual recomputation to symbol block with `carrySkip`
(`pipeline.cpp:3322-3345`), then
`writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0, carrySkip, 16, 16)`
(`:3346`; one txfm_partition symbol 0 for d0/skip=0; context-only for
skip=1), then carried chains unless skip=1 (`:3342-3360`): luma TX_64X64
from `coeff_tmp_y`/`eob.y[0]`, chroma U then V TX_32X32 from
`coeff_tmp_u/v`/`eob.u/v[0]`; outputs coeffsY/U/V and eobsY/U/V from the
carried arrays (zeros for a skip leaf). Recon = prediction from the existing
l19 wall call; carried skip leaf leaves recon = prediction; else luma
`dq64[r*64+c] = dqTok[r*32+c]` + `invTxfm2dAdd64x64`, chroma
`invTxfm2dAdd32x32` only when its eob > 0 (`pipeline.cpp:3377-3395`).
Headers: A `assembleTwoFrameTUv4(..., 64, 1)`; C/C2
`h1.txModeSelect = h2.txModeSelect = 1`. Non-carried path untouched.

Carried state: A and C frame 1 are the same single 64x64 leaf (NEWMV
mv(4,-32), pred (0,0), drl 0, LAST; shared `inter_search64_recon.raw`):
skip=0, txDepth=0, eob y/u/v 466/56/1, cntNz 466. C frame 2: skip=1,
txDepth=0, eob 0/0/0 (50/50 average prediction exact; chosen candidate 2,
full cost 440,606). C2 frame 2: skip=1, txDepth=0, eob 0/0/0 (DIFFWTD_38
masked-blend prediction exact; chosen candidate 3, comp_group_idx 1,
COMPOUND_DIFFWTD, mask_type 0, full cost 545,849, fast cost 379,919
unchanged). FINDING (confirmed, not fixed): the old fixed-chain raw was NOT
the full-RD winner's recon. A/C frame 1 new raw (decode-side recon) differs
from the old raw in 1,999/6,144 bytes; the fresh stream decodes 12,288 B on
libdav1d and libaom (identical), decoded F1 == new raw 0/6,144; C/C2 F1
decoded == A F1 0 diffs; x=0 prediction parity holds; the slice-2
right-column +/-1 MD-predictor finding stands separately (task-69 / P4-3c).

G2 cmp 16/17 re-baseline (C2 frame-2 source = DIFFWTD_38 blend of carried
F1 recon; C frame-2 source = average of carried F1 recon;
`tools/golden_gen/main_rdo.c` 15 changed lines, net 0): C lumaFastDist
3,711,680 / 3,720,592 / 348,496 / 318,656 / 530,288 / 3,024,288 ->
3,679,088 / 3,708,368 / 344,528 / 310,144 / 511,664 / 2,982,720; C2
lumaFastDist 1,834,576 / 6,279,360 / 348,496 / 654,976 / 249,680 / 1,532,800
-> 1,823,280 / 6,243,184 / 344,528 / 655,696 / 258,288 / 1,559,856 and ME
candidate mv 0x00040000 (0,4) -> 0x00040008 (8,4) for candidates 4..6
(NEW_NEARESTMV/NEWMV; C's candidates 4..6 stay 0x00060008 (8,6)).
`golden_rdo` regenerated `expected_rdo.txt`: 6,615 lines, 672,981 -> 672,983
B, sha `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`
-> `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`,
exactly rows 6518 (cmp 16: 6 lumaFastDist + 6 fastCost tokens) and 6551
(cmp 17: 6 lumaFastDist + 3 mv + 6 fastCost + 3 fastLumaRate tokens:
8,193 -> 10,149, 9,785 -> 11,741, 4,513 -> 6,469; cand 3 fast cost 379,919
and chosen cost 545,849 unchanged); golden_rdo reproduces the committed
file byte-identically; all other goldens diff 0; dtrace2..9 unchanged; 26
other `.obu` + 14 other raws unchanged.

RED: fresh TUs vs old goldens - A `REQUIRE( tuSize == (std::uint32_t)
artifact.size() )` values `REQUIRE( 194 == 201 )`; C `REQUIRE( 211 == 218 )`;
C2 `REQUIRE( 212 == 219 )`. First re-baseline run: C test 12 failed
assertions (6 lumaFastDist + 6 fastCost; candidate fields/chosen/rates
unchanged), C2 test 18 failed (6 lumaFastDist + 3 mv [262144 vs 262152] + 6
fastCost + 3 fastLumaRate [8193->10149, 9785->11741, 4513->6469]); root
cause = frame-2 source built from carried F1 recon while cmp 16/17 hybrid
constants were frozen on the old recon. All three fresh streams decoded
immediately: A/C F1 12,288 B, C/C2 18,432 B, libdav1d == libaom, 0 differing
vs rebuilt raw. MUTATION M1 (A driver `assembleTwoFrameTUv4(..., 64, 0)`):
keeps the 194 B TU length; A test fails `CHECK( (unsigned)tu[i] ==
(unsigned)artifact[i] )` at `test_forced_inter_driver.cpp:268` with `values:
CHECK( 0 == 2 )` (artifact byte 178) and direct-walk re-assembly `CHECK(
(unsigned)tu2[i] == (unsigned)tu[i] )` at `:395` with `values: CHECK( 2 ==
0 )` (2 failed / 6,574 assertions); mutated stream decodes (libdav1d exit 0,
12,288 B) with F1 differing 4,446/6,144 vs committed raw; reverted.

Named re-baseline ledger (slice 4; 6 goldens + expected_rdo + matrix doc;
old values are the `68a919d`/P2/P3 state and stay as history):

| artifact / raw | at `68a919d` | at `63f6f4f` |
| --- | --- | --- |
| `structural_inter_search64.obu` (A) | 201 B sha `E734EBFB5AC62A5F03CCBC958B41A799D2B81245A687C379DD953CD823C09B94` | 194 B sha `32FA4A99F3BF477E9118F213A34364CA07C57CE83D3CCB809552268BAA15D7E8` |
| `structural_inter_search64_compound.obu` (C) | 218 B sha `5EA64EAC6C82E41324243C27263EB6D8EC1DDA6976DBF9D5D09625EE0867F1EF` | 211 B sha `9C2EE299087A116FFE7144F3A67F825801D06A4C03D8D41A301FE6A93BE7859E` |
| `structural_inter_search64_masked.obu` (C2) | 219 B sha `7B137ACDEB810509BDE1C0C268E5BEC77081D913BB29D738CFD62652F0F39332` | 212 B sha `9A80DB6A80FCBD1611DC67359AD24BF0858AD8399489338C11A7F5926FEC39C2` |
| `inter_search64_recon.raw` (A and C F1) | 6,144 B sha `B3291E2A644BBABFF05686DBFAF6CB829273A3F13710B0BBC72C70D7BE706A28` | 6,144 B sha `B310184900D2B37039D833E99727F369B04F299D9484245606A27B31B8A3D70E` |
| `inter_search64_compound_recon.raw` (C F2) | 6,144 B sha `F1B7E76BF64E1D54F9789347E3656543F762A509275769D372E9DEB63A77771F` | 6,144 B sha `B63A201D23C38A44590C7E0EFF2BC24252BDF98FC38026FE1EE8C96A6D225766` |
| `inter_search64_masked_recon.raw` (C2 F2) | 6,144 B sha `1F0D56A44A3276A0F83E413784C4AD84F6D03BED41A7D3F0DC4B679E571D846D` | 6,144 B sha `A663B7F4AB74DBB623257209D8AEB718392D8C58322C88916F07811DB1345AC8` |
| `expected_rdo.txt` | 6,615 lines / 672,981 B sha `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F` | 6,615 lines / 672,983 B sha `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` |
| matrix doc | 68 / 58 / 13,960 B sha `412BD12C...D9F274` | 68 / 58 / 13,960 B sha `377D4ED3...DBDE4` (A-12 194, A-14 211, A-15 212) |

F0/F1/F2 frames: F0 is the ecs432 keyframe; F1 of A/C/C2 is the shared
carried single-leaf inter recon (A and C F1 raw identical; C2 F1 decoded ==
A F1 0 diffs); C F2 = compound average, C2 F2 = DIFFWTD masked blend; the
three reseeded raws are the decode-side carried recon; 26 other `.obu` + 14
other raws (9 keyframes, forced `structural_inter_64*`, B, D, D2, E, E2,
F1, F2, sps720p, grid artifacts) unchanged.

GREEN: l19 28/28 / 82,592 (was 28 / 82,620 at `68a919d`: -28 = A -14 [the
artifact and re-assembly TU loops 201->194 twice], C -7, C2 -7; same 28
cases); l6/l7/l8/cli unchanged; full ctest 21/21 @ 382.52 s;
`verify_decode4 -InterSearch 64` / `-InterSearchC 64` / `-InterSearchM 64`
/ `-InterSearch2 64` all exit 0 CONTENT 1:1 (F0/F1 or F0/F1/F2 planes;
libaom-av1 null decode exit 0 on every matrix row); matrix PASS 39 FAIL 0
SKIP 0; GATE expected 920,805 B == out.txt, 0 diff lines; golden_rdo ==
expected_rdo sha equal. Matrix doc rows A-12 201->194, A-14 218->211,
A-15 219->212; doc stays 13,960 B, sha `412BD12C...D9F274` ->
`377D4ED3...DBDE4`.

Handoff: P4-3b remaining = MD-predictor parity slice (task-69 / P4-3c in
flight; full-RD cb.recon vs decoder recon on fractional-MV right-column
leaves; moves dtrace9/dtrace2..8 + likely decisions/costs/artifacts),
txDepth-2 chains (`txDepth 2`, 16 children; the single-leaf carried path
asserts txDepth 0), rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/P4-10/
P4-12 -> P5 -> P6 -> P7. Design anchors: slice 4 `:2000-2154`, finding
`:2056-2062`, G2 `:2064-2078`, ledger `:2080-2095`, RED `:2097-2109`, M1
`:2111-2119`, tests `:2121-2127`, NB `:2129-2133`, handoff `:2135-2154`.

### P4-3c `6f7fde0` (2026-12-18): full-RD recon parity with the decode-side recon (task-69)

The P3/P4 parity gap recorded in the P4-3b slice 2 and slice 4 sections is
CLOSED for all ten searched artifacts: every full-RD `cb.recon` is now the
decoder-conformant recon, and all 29 `dtrace9` recon digests (Y/U/V)
independently equal the committed decode-side raw region hashes (A, B, D,
D2, E, E2, F1, F2; C/C2 frame-1 share A's TX_64X64 leaf; C/C2 frame-2 skip
leaves are prediction).

ROOT CAUSE - the prediction path was ALREADY decoder-conformant (MDS3
prediction == emitted/committed prediction 0/1024 for B leaf1/leaf3; mdpred
== committed raw for the skip leaf). Three defects in what `cb.recon`
carried after the full loop, all in `src/l6_pipeline/md_core.cpp`:
1. `updateTxCandBf` (reference `product_coding_loop.c:5148-5220`) never
   copies recon from the depth-1/2 scratch; the port reads `cb.recon` as
   decode-side recon (`dtrace9` digests + carried `InterCarriedState`), so a
   txDepth1/2 winner kept the depth-0 trial recon. B leaf3 (BR NEWMV
   (-26,-32), txDepth1, non-skip): depth-0 residual in all four 16x16
   quadrants vs decode raw top two only; Y 555/1024 apart.
2. `full_cost` skip/skip_mode adoption (reference `rd_cost.c:1349-1470`)
   zeroes coeff/eob state but leaves recon at the non-skip reconstruction,
   while the decoder recon of that syntax is the prediction. B leaf1 (TR
   NEARESTMV (0,-36), skip=1, zero eob): depth-1 trial had 3 coeffs in TU3
   (`eob_y[0]=0`, cnt=3, `y_has_coeff=8`), full_cost adopted skip; Y
   512/1024, U 192/1024 apart.
3. The TX_64X64 full-loop inverse did not expand the compacted 32x32 dq:
   the landed `invTxfm2dAdd64x64` is the 4096 full-raster form (FS5d gap);
   the reference facade `inv_transforms.c:2615-2628` compacts.
   `invTransformReconWrapper` passed the compacted dq straight in (the same
   compact token domain as P4-3b slice 4, now on the inverse side), so the
   single 64x64 leaf (A and the shared A/C/C2 frame-1) reconstructed Y wrong
   while U/V TX_32X32 matched; `ENC_MR spatialSseLevel=SSSE_MDS1` reads recon
   for spatial-SSE distortion, so A `fullDist`/`fullCost` were wrong too.

FIX (`src/l6_pipeline/md_core.cpp` +49/-1 nb; file 5,112 -> 5,160 nb,
5,510 -> 5,558 lines, 300,618 -> 303,460 B, sha
`921CBE1C...` -> `F1162CC8B7DDB994BE69AE49497A4F53333131338F693786205F335E654A9D02`):
- `invTransformReconWrapper:3919` (def `:3892`): for 8-bit TX_64X64 expand
  the compacted 32x32 dq into a zeroed 64x64 raster (`r*64+c <- r*32+c`)
  before `invTxfmAddStagingHb` (`:3935`).
- `updateTxCandBf:4597` (def `:4579`): after the existing pred copy, copy
  the chosen depth's luma recon rows into `cand_bf->recon` (named deviation:
  the reference leaves it stale; the port's recon contract is decode-side).
- `fullLoopCore:5448` (def `:5339`): after `flWriteBackCostCand`, when an
  inter block has `block_has_coeff == 0` (natural zero, skip adoption or
  skip_mode adoption), reset recon Y (and U/V when `mds_do_chroma`) to pred.

| file | lines / non-blank / bytes at `6f7fde0` | delta (added/deleted nb) | anchors at `6f7fde0` |
| --- | --- | --- | --- |
| `src/l6_pipeline/md_core.cpp` | 5,558 / 5,160 / 303,460 | +49/-1 nb (net +48) | `invTransformReconWrapper:3892`, expansion `:3919-3934`, `invTxfmAddStagingHb:3935`; `updateTxCandBf:4579`, recon copy `:4597-4605`; `fullLoopCore:5339`, skip-adoption reset `:5448-5470` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 695 / 661 / 31,271 | +67/-2 nb | A chosenCost pin `:340` (90,703,390); A oracle `:426-449` (3 checks); B oracle `:662-692` (12 checks) |
| `tools/golden_gen/main_rdo.c` | 3,431 / 3,335 / 186,093 | +21/-21 lines/nb (net 0) | Section 19 `emit_p3_10_dtrace9:3368`; row0 `:3370`; rows `:3370-3398` |
| `tools/golden_gen/expected_rdo.txt` | 6,615 / 6,615 / 672,983 | +21/-21 lines/nb | rows 6,587-6,615 (21 changed); sha `CC0AE101...FB57E6` -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,298 / 2,114 / 177,722 | +144/-0 lines (+133/-0 nb) | P4-3c `:2156-2298`; root causes `:2169-2209`; fix `:2210-2219`; oracle `:2221-2229`; mutations `:2231-2239`; re-baseline `:2240-2268`; verification `:2270-2283`; deviations `:2284-2294`; NB `:2295-2298` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,960 | 0 (byte-identical) | `377D4ED3...DBDE4`; no row moved |
| 29 `.obu` + 17 raws | binary | 0 (byte-identical to `63f6f4f`) | `git diff 63f6f4f 6f7fde0 -- src/l8_bitstream/tests/goldens` empty |

RED: B oracle (`test_forced_inter_driver.cpp:662-692`, +12 checks; each
leaf `gridCarried[li].reconY/U/V == direct-walk decode-side raw`, byte-exact
with the emitted TU): 6,626 assertions / 3 failed - leaf1 lumaDiff 512,
uDiff 192; leaf3 lumaDiff 555; x=0 control leaves 0; GREEN 0/0. A oracle
(`:426-449`, +3 checks, single 64x64 TX_64X64 leaf): RED before the
expansion chosenCost `CHECK(96060958 == 90703390)` plus lumaDiff 1,610;
GREEN 0; A pinned chosenCost refreshed to 90,703,390.
MUTATIONS (all killed, reverted): M1 drop depth-winner recon copy -> B
oracle lumaDiff `CHECK(555 == 0)` li3; M2 drop skip-adoption recon reset ->
B lumaDiff `CHECK(192 == 0)`, uDiff `CHECK(192 == 0)` li1; M3 drop TX_64X64
compacted-dq expansion -> A lumaDiff `CHECK(1610 == 0)`, chosenCost
`CHECK(96060958 == 90703390)`.

Named re-baseline ledger (P4-3c; only dtrace9 Section 19 + expected_rdo;
old values are the `63f6f4f` state and stay as history):

| item | at `63f6f4f` | at `6f7fde0` |
| --- | --- | --- |
| `dtrace9` row 6,587 (case 0 A) | Y `33a7bc95f4c90cea`, fullDist 722,080, fullCost 96,060,958, cand fullCosts 396,358,941 / 96,060,958 | Y `0e64a5afac14d6e4`, fullDist 680,224, fullCost 90,703,390, cand fullCosts 366,837,406 / 90,703,390 (totalRate 54,982, chosen 1 (1), skip 0, txDepth 0, eob 466, quant 466/56/1 unchanged) |
| B leaf1 (row 6,589, case 2) | Y `1e385727ccd4c9e0`, U `009f2ae6f7d221d7` | Y `32ac837881aba386`, U `375ab3d87402dc9d` (V `0d115c83ed4bc395` unchanged) |
| B leaf3 (row 6,591, case 4) | Y `3ea422a942abf22d` | Y `140556920983ae3c` |
| D cases 6-8 (rows 6,593-6,595) | recon hashes old | recon hashes new (all three leaves; no cost/rate/decision change) |
| D2 cases 9/10/12 (rows 6,596/6,597/6,599) | recon hashes old | recon hashes new (leaf0/1/3; leaf2 case 11 unchanged) |
| E cases 13-16 (rows 6,600-6,603) | recon hashes old | recon hashes new (leaf2 also U) |
| E2 cases 17-20 (rows 6,604-6,607) | recon hashes old | recon hashes new |
| F1 cases 22/24 (rows 6,609/6,611) | recon hashes old | recon hashes new (leaf1 also U, V) |
| F2 cases 26/28 (rows 6,613/6,615) | recon hashes old | recon hashes new |
| unchanged dtrace9 rows | 1 B leaf0, 3 B leaf2, 5 D leaf0, 11 D2 leaf2, 21/23 F1 leaf0/leaf2, 25/27 F2 leaf0/leaf2 (rows 6,588/6,590/6,592/6,598/6,608/6,610/6,612/6,614) | same |
| `expected_rdo.txt` | 6,615 lines / 672,983 B sha `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` | 6,615 lines / 672,983 B sha `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` |
| `main_rdo.c` | 186,092 B / 3,431 lines / 3,335 nb sha `3A3E8EEA...` | 186,093 B / 3,431 / 3,335 sha `2A59AF1C...` (+21/-21 lines, 21 rows, net 0 lines) |
| all 29 `.obu` + 17 raws | 63f6f4f state | byte-identical (C/C2 frame-2 sources unchanged; 9 keyframes + forced `structural_inter_64*` untouched) |
| dtrace2..8, cmp 16/17 | 63f6f4f state | unchanged |

Unchanged goldens: `golden_primitives` 920,805 B / 442 lines sha `8F022E82...`
diff 0; p2search 60,034 / 665; p3rd 118,071 / 1,154; p4hdr 1,261 / 13; p4lvl
2,462 / 52; a11/a3m/a3w/a6min/a8/rc identical. `golden_rdo` reproduces the
committed expected_rdo byte-identically.

GREEN: l19 28/28 / 82,607 (+15 oracle asserts = +12 B + 3 A; was 82,592;
same 28 cases); l6 pipeline 432/432 / 571,836 (counts unchanged); l7
110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 / 281,462 unchanged; full
ctest 21/21 @ 378.57 s; all ten decode gates `-InterSearch/-InterSearchC/
-InterSearchM/-InterSearch2/-InterSearchO/-InterSearchW/-InterSearchG/
-InterSearchG2/-InterSearchF/-InterSearchII 64` exit 0 CONTENT 1:1; matrix
PASS 39 FAIL 0 SKIP 0 (doc byte-identical). NB: non-test src +49 added / -1
deleted (md_core.cpp; net +48); tests +67 added / -2 deleted
(test_forced_inter_driver.cpp); `main_rdo.c` 21 changed lines net 0;
`expected_rdo.txt` 21 changed lines; cumulative P4 non-test src added
3,665 + 49 = 3,714 nb.

DEVIATIONS / limitations: the 64x64 compacted-dq expansion is added in the
l6 full-loop 8-bit wrapper only (HBD TX_64X64 unchanged, 10-bit unwired);
port `cb.recon` for skip-adopted blocks is the decode-side prediction
(differs intentionally from the reference's internal non-skip recon it
never reads as decoded output); the spatial-SSE cost change is confined to
the TX_64X64 leaf and no decision/rate/artifact byte moved.

Pre-existing ungated observation (not gated, unchanged, for the generator
owner): the standalone `golden_mdcore` stdout (binary from 2026-11-15,
deterministic) differs from `tools/golden_gen/expected_mdcore.txt` in 20
"una" pool-index rows (e.g. 39,543,540 vs 441,492,212); the replay test
(`test_md_core_golden.cpp`) checks only the `prc`/`nic0`/`mbd`/`essc`
families and passes 432/432. Recorded as an observation only - not changed
in `6f7fde0`.

Handoff: next = P4-6 F0 (4-frame all-intra session loop + slot table + RPS
header + multi-frame stream/CLI, in flight; task-72) -> F1 low-delay P ->
P4-4 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5
-> P6 -> P7. Design anchors: P4-3c `:2156-2298`, root causes `:2169-2209`,
fix `:2210-2219`, oracle `:2221-2229`, mutations `:2231-2239`, re-baseline
`:2240-2268`, verification `:2270-2283`, deviations `:2284-2294`, NB
`:2295-2298`.

### P4-6 F0 `8e85786` (2026-12-18): 4-frame all-intra multi-frame session + `golden_p4rps` + F0 artifact/CLI

First multi-frame milestone: a 4-frame all-intra stream through the real
session loop, RPS table, per-frame header state and CLI. Commit 23 files
+1,441/-160 lines. All 29 prior `.obu` + 17 prior raws are byte-identical;
new `structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw` 24,576 B = 4 x
6,144 B (totals 30 `.obu` + 18 raws); `expected_primitives.txt` untouched.
Seven goldens diff 0: new `golden_p4rps` 6 rows / 233 B sha
`d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`, plus
GATE 920,805/442 sha `8F022E82...`, rdo 672,983/6,615 sha `a1d5f09b...`, and
p2search/p3rd/p4hdr/p4lvl unchanged.

| file | lines / non-blank / bytes at `8e85786` | delta (added/deleted nb) | anchors at `8e85786` |
| --- | --- | --- | --- |
| `src/l6_pipeline/pd_driver.h` | 705 / 615 / 30,791 | +20/-0 nb | `RpsHeaderState` `:459`; `rpsHeaderState` `:472` |
| `src/l6_pipeline/pd_driver.cpp` | 3,102 / 2,810 / 146,632 | +25/-1 nb | `rpsHeaderState` def `:2733`, all-intra projection `:2735` (refresh 0xFF, is_ref 0, ref lists 0, show_frame 1 / has_show_existing 0, primary_ref NONE 7, ref_dpb_index 0) |
| `src/l8_bitstream/stream_writer.h` | 163 / 149 / 8,738 | +8/-0 nb | `assembleFrameTu` `:160` |
| `src/l8_bitstream/stream_writer.cpp` | 392 / 372 / 18,086 | +23/-0 nb | `assembleFrameTu` `:373` = TD + [SPS when KEY_FRAME] + OBU_FRAME; `assembleStream` untouched |
| `src/l19_encoder/forced_inter_driver.h` | 376 / 358 / 25,173 | +19/-0 nb | `f0FourFrameSources` `:371`; `encodeF0FourFrame` `:373` |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,806 / 1,699 / 90,970 | +116/-0 nb | `f0FourFrameSources` `:1692`; `encodeF0FourFrame` `:1723` |
| `src/l20_api/av1_gpu_enc.cpp` | 530 / 502 / 22,592 | +162/-80 nb | session state `:51-54`; `emitAllIntraFrame` `:104`; legacy single-frame `:263`; `gop_size > 1` refused `:334-335`; `send_frame` `:388`; all-intra multi `:391`; `receive_packet` `:477` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 150 / 132 / 7,369 | +34/-16 nb | session contract `:21-36`; `gop_size` `:76` (1 = legacy still_picture=1; 0 = multi-frame all-intra; >1 refused F1) |
| `tools/cli/cli_main.cpp` | 367 / 347 / 14,992 | +69/-40 nb | semantics `:18-26`; multi-frame path `:227-265` (`gop_size = multiFrame ? 0 : 1` `:241`) |
| `tools/golden_gen/main_p4rps.c` | 64 / 63 / 3,185 | +63/-0 nb | pure-oracle comments `:9-27`; F0 StreamConfig `:31-38`; `svtd_p4_write_sps` `:43`; fhdr probe `:51` |
| `tools/golden_gen/expected_p4rps.txt` | 6 / 6 / 233 | new (6 rows) | sha `d553e50c...7dff`; rows below |
| `src/l6_pipeline/tests/test_p4_6_rps.cpp` | 91 / 81 / 3,365 | +81/-0 nb (new) | `generateRpsInfo` `:63`; `rpsHeaderState` `:65`; 80 asserts |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,099 / 1,072 / 46,730 | +96/-0 nb | F0 SPS/keyframe header `:1013`; `assembleFrameTu` composition `:1058` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 822 / 783 / 36,867 | +122/-0 nb | P4-6 F0 test `:700-782`; `encodeF0FourFrame` `:736`; artifact compare `:769` (25,346 asserts) |
| `tools/cli/tests/test_cli.cpp` | 1,099 / 1,051 / 49,949 | +174/-2 nb | C ABI multi-frame session `:975`; CLI 4-frame `:1046` |
| `tools/verify_decode4.ps1` | 1,238 / 1,189 / 61,490 | +66/-1 nb | `-F0AllIntra 64` `:161`/`:173`; "F0 CONTENT 1:1" `:226` |
| `tools/conformance_matrix.ps1` | 460 / 440 / 28,598 | +80/-5 nb | A-22 `:113`; B-04 `:294`; B-05 `:308` |
| `docs/conformance_matrix_2026-12-18.md` | 72 / 62 / 15,845 | +18/-14 nb | A-22 `:35`; B-04 `:44`; B-05 `:45`; sha `377D4ED3...` -> `0D8EFDFC...` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,506 / 2,309 / 190,606 | +208/-0 lines (+195/-0 nb) | P4-6 F0 `:2300-2506`; port `:2337-2382`; replay `:2383-2394`; artifact `:2395-2402`; RED `:2403-2430`; GREEN `:2431-2436`; decode gates `:2437-2453`; goldens `:2454-2461`; deviations `:2463-2491`; NB `:2492-2500`; handoff `:2501-2506` |
| new binaries | binary | 2 new | `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915`; `f0_4frame_recon.raw` 24,576 B sha `e80e4642...ea3a39` |

PORT:
- l6 `RpsHeaderState` + `rpsHeaderState` (`pd_driver.h:459`/`:472`, impl
  `pd_driver.cpp:2733`) projects the RPS output onto the frame-header state
  (`frame_type`, `refresh_frame_mask`, `primary_ref_frame`, `is_ref`, show
  flags, ref-list counts, `ref_dpb_index[7]`). All-intra KEY_FRAME RPS:
  refresh mask 0xFF (`pd_process.c:1933`), is_ref 0 (`:1924-1926`), ref lists
  0, show_frame 1 / has_show_existing 0 (`:1482-1494`), ref_dpb_index all 0
  (`:1946-1953` early return), primary_ref PRIMARY_REF_NONE 7
  (`resource_coordination_process.c:411`; `pic_manager_process.c:866/871`).
  A keyframe header writes neither primary_ref nor refresh_mask
  (`entropy_coding.c:3394`/`:3399-3402`).
- l8 `bitstream::assembleFrameTu` (`stream_writer.h:160`, impl
  `stream_writer.cpp:373`): one TU per frame = TD + [SPS when KEY_FRAME] +
  OBU_FRAME; the SPS is repeated on every KEY_FRAME like the reference
  packetizer (`packetization_process.c:779-785`). `assembleStream` untouched
  (P4-1 cells + legacy single-frame byte-identical).
- l19 `f0FourFrameSources` + `encodeF0FourFrame`
  (`forced_inter_driver.h:371`/`:373`; impl `:1692`/`:1723`): 4 deterministic
  CS4-derived 64x64 4:2:0 frames (frame 0 = CS4 base; f1 down 4 luma / 2
  chroma rows; f2 right 4 luma / 2 chroma cols; f3 down+right), pinned 64x64
  keyframe walk per frame, fresh default `EcFrameContext` per KEY_FRAME,
  per-frame `generateRpsInfo` -> `rpsHeaderState` -> `FrameConfig{KEY_FRAME,
  baseQIdx 100, refresh 0xFF}` -> `assembleFrameTu`.
- Session/ABI (`av1_gpu_enc.cpp` + header): `gop_size == 1` = legacy
  single-frame `still_picture=1` (unchanged bytes/EOF/state refusal);
  `gop_size == 0` = multi-frame all-intra. `send_frame` encodes into its own
  TU (`emitAllIntraFrame:104`) and queues it; `receive_packet` returns one TU
  per frame with pts, then AGAIN until flush `send_frame(NULL,NULL,NULL,
  NULL,0)`, then EOF; send after flush = state error; recon = most recently
  sent frame. Version stays `0.4.0` (additive; interface shape unchanged);
  `gop_size > 1` refused until F1.
- CLI (`tools/cli/cli_main.cpp:227-265`): N>1 y4m frames -> `gop_size=0`
  all-intra multi-frame (previously exit 4); single-frame keeps `gop_size=1`
  (byte-identical committed outputs). `.obu` = concatenated TUs; `.ivf` = one
  IVF frame per TU, `frameCount = N` (738 B = 32 + 4x12 + 658); `--recon` =
  per-frame recons concatenated.

ORACLE `golden_p4rps` (`main_p4rps.c` -> `expected_p4rps.txt`, 6 rows / 233
B, sha `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`):
`sps 11 0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6 10 d9 00 00 00 40`; 4
rows `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0` (f = 0..3). The sps/fhdr
rows come from the independent generic header walk `svtd_p4_write_sps` +
the `wb` bits probe on the F0 config (64x64 4:2:0 q100 30fps, level derived
2.0, `still_picture=0`, keyframe header with no primary_ref/refresh_mask
bits). The 4 rps rows are a PURE ORACLE from the pinned reference RPS table:
`static av1_generate_rps_info` is not extracted as compiled SVT in this
slice (named fallback; the reference's all-intra result is refresh mask
0xFF, primary_ref NONE 7, ref lists 0, show_frame 1). Replayed by
`test_p4_6_rps.cpp` (80 asserts), l8 P4-6 SPS/header (22 asserts) +
`assembleFrameTu` composition (12 00 + sps(11) + 32 08 + fhdr(6) + de ad =
23 B), l19 F0 (25,346 asserts: TU == artifact; 4 per-frame recons == raw; 4
TUs structurally parsed against the sps/fhdr rows) and CLI (C ABI session +
4-frame y4m obu/ivf/recon).

ARTIFACT: `structural_f0_4frame.obu` 658 B sha
`ad6a430a6ac5497d3d126bdf7d2d17008ef7407e603c796b61718cfe25668915`; TU sizes
f0 165 (tile 143), f1 171 (149), f2 157 (135), f3 165 (143). Per-frame recon
`f0_4frame_recon.raw` 24,576 B = 4 x 6,144 B, sha
`e80e464293a7f5d149dedc9a996cd7fe86eab0b66a9476a41cf20e8c32ea3a39`.
`git diff 6f7fde0 8e85786 -- src/l8_bitstream/tests/goldens` = those two new
binaries only; 30 `.obu` + 18 raws total; `expected_primitives.txt`
untouched.

RED: compile RED C2039 `RpsHeaderState` not a member of `pipeline::pd` +
C3861 `rpsHeaderState`; C2039 `assembleFrameTu` + C3861; l19 runtime RED
`REQUIRE( readFileBytes(".../structural_f0_4frame.obu", &artifact) )` is NOT
correct (values `REQUIRE( false )`; 5 asserts: 4 passed / 1 failed) after the
driver produced the 658 B dump; existing-tree multi-frame behavior RED: CLI
two-frame y4m asserted exit 4 ("multi-frame is P4-6") and the C ABI refused
a second `send_frame`.
MUTATIONS (all reverted): M1 `pd_driver.cpp` refresh mask 0xFF -> 0x01: l6
P4-6 `CHECK( 1 == 255 )` x4 frames at 2 sites (8 failed / 80); M2
`stream_writer.cpp` SPS still_picture forced 1: l8 P4-6 `CHECK( 16 == 0 )` at
`sps[2]` (1 failed / 22); M3 `assembleFrameTu` omits SPS on KEY_FRAME: l8
`REQUIRE( 12 == 23 )` (1 failed); M4 gop_size 0 refused at create: cli
`REQUIRE( enc != nullptr )` false + `CHECK_EQ( 4, 0 )` + missing output (2
cases failed / 9 asserts); M5 CLI forces `gop_size=0` for single-frame too:
existing CLI 64x64 gate `CHECK_EQ( 0, 16 )` at obu byte 2 + IVF byte 44+i (2
failed / 386 asserts; proves the single-frame byte-identity guard
discriminates).

GREEN: l6 pipeline 433/433 / 571,916 (was 432 / 571,836; +80); l8 53/53 /
7,823 (was 51 / 7,774; +2 cases/+49); l19 29/29 / 107,953 (was 28 / 82,607;
+1 case/+25,346); cli 12/12 / 307,431 (was 10 / 281,462; +2/+25,969); l7
110/110 / 108,250 unchanged; full ctest 21/21 @ 379.07 s. Decode gates:
`verify_decode4 -F0AllIntra 64` (renamed from `-F0`: PowerShell variables
are case-insensitive and `$f0` holds frame-0 plane arrays in the inter
blocks) -> ffmpeg libdav1d decodes 4 frames = 24,576 B, 12/12 planes
CONTENT 1:1 vs `f0_4frame_recon.raw`, `"F0 CONTENT 1:1: frames 0, 1, 2 and 3
(Y, U, V) all byte-exact"`, exit 0; libaom-av1 null decode exit 0 (matrix
A-22) and content decode 24,576 B 0 differing; ffprobe `codec_name=av1`
64x64 `nb_read_frames=4`. Matrix: `PASS 42 FAIL 0 SKIP 0` (A 22, B 17, C
3); doc regenerated +18/-14 lines (68 -> 72 lines; 13,960 -> 15,845 B; sha
`377D4ED3...DBDE4` -> `0D8EFDFC...`): Section A +A-22 (`:35`; 658 B, 4
frames); Section B +B-04 `cli_f0_4frame_obu` (`:44`; 658 B, 4 frames,
artifact-identical) and +B-05 `cli_f0_4frame_ivf` (`:45`; 738 B, 4 frames),
inserted after B-03 so old B-04..B-15 are renumbered B-06..B-17. Script
460 / 440 / 28,598 B; `verify_decode4.ps1` 1,238 / 1,189 / 61,490 B.
`golden_p4rps` reproduces expected_p4rps byte-identically (T); all prior
goldens diff 0.

DEVIATIONS / limitations: RPS rows are a pure oracle from the pinned
reference table (named fallback; no compiled-SVT `av1_generate_rps_info`
symbol oracle); only 64x64 4:2:0 F0 sequence is committed/gated (session+CLI
multi-frame runs the same per-frame walk for any supported geometry but
uncommitted); all-intra only - every frame KEY_FRAME (`idr_flag` per
reference allintra), no INTRA_ONLY_FRAME multi mode, no inter/P; `gop_size >
1` refused until F1; F0 slot table is trivial (each keyframe refreshes all 8
slots and resets ref-mgmt, so no cross-frame DPB reuse is exercised);
`rpsHeaderState` sets primary_ref_frame = 7 for intra-only, inter primary-ref
selection belongs to P4-5/F1; RPS is recomputed per frame with a fresh
default `PdCtx` (equivalent per-picture call; no carried slot table yet);
CLI bad-input two-frame expectation moved exit 4 -> exit 0; `gop_size 4`
stays refused. Pre-existing ungated observation: standalone `golden_mdcore`
stdout still differs from `expected_mdcore.txt` in 20 "una" rows; unchanged
from P4-3c, not gated.

NB: non-test src +407 added nb (pd_driver.h 20, pd_driver.cpp 25,
stream_writer.h 8, stream_writer.cpp 23, forced_inter_driver.h 19,
forced_inter_driver.cpp 116, av1_gpu_enc.cpp 162, av1_gpu_enc.h 34; deleted
-80/-16 on the API files); tools/cli +69 nb; tests +473 added nb (4 files);
generator +63 nb + 6 rows; tools +146 nb (verify_decode4 66,
conformance_matrix 80); CMake +4; matrix doc +18/-14; design +208 lines /
+195 nb. Cumulative P4 non-test src added 3,714 + 407 = 4,121 nb (CLI tool
+69 more).

Handoff: F1 low-delay P (inter RPS/slot table, primary-ref selection from
frame context, per-frame CDF slots; in flight; task-74) builds on
RpsHeaderState + assembleFrameTu -> P4-4 multi-tile -> P4-7 RA -> P4-9
lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7. Design anchors: P4-6
F0 `:2300-2506`, port `:2337-2382`, replay `:2383-2394`, artifact
`:2395-2402`, RED `:2403-2430`, GREEN `:2431-2436`, decode gates
`:2437-2453`, goldens `:2454-2461`, deviations `:2463-2491`, NB `:2492-2500`,
handoff `:2501-2506`.

### P4 slice table at `4d79008`

| slice | commit | generator / oracle | port / artifact | non-test nb | gates |
| --- | --- | --- | --- | --- | --- |
| P4-1 `56afbc2` | header parameterization | `svtd_p4` walk -> `golden_p4hdr` 12 rows | `stream_writer.{h,cpp}`; mono arms; zero-invention 21/21 | 490 (l7 26 + l8 464) | ctest 20/20 @ 377.67 s; +877 nb tools/tests |
| P4-8 `58afb59` | C ABI + CLI | no generator | `Av1GpuEnc` + `av1_gpu_cli` + y4m/IVF; ctest `cli` #21 | 1,042 (l20 395 + cli 647) | CLI 64x64 `.obu`/`.ivf`/recon == committed; ffmpeg 0 differing; ctest 21/21 @ 379.94 s |
| P4-11 `4ccbca6` | decode conformance harness | no generator | `verify_stream.ps1` (190 nb) + `conformance_matrix.ps1` (319 nb) + doc | tools/docs only | matrix 30 rows |
| P4-2 `b13fa88` | level derivation | `golden_p4lvl` 52 rows / 2,462 B (new); `golden_p4hdr` +1 row; `composition.c` 13th cell | `doesLevelMatch`/`setBitstreamLevelTier`; `frameRate`/`level`; `--level`/`--sps-max`; `structural_keyframe_sps720p.obu` 169 B | 302 (l7 181 + l8 31 + l20 50 + cli 40) | ctest 21/21 @ 386.87 s; matrix 32; l7 108/108, l8 51/51, cli 9/9 |
| P4-3 `4d79008` | generic keyframe SB-grid walk | no golden rows (independent l7 read-back) | `encodeFrameKeyframeGridQ`; `plane_mi_cols`/`rows` clamp; geometry surface; 5 `.obu` + 5 raws | 412 (l6 221 + l7 32 + l20 150 + cli 9) | ctest 21/21 @ 385.02 s; matrix 37; l6 428/428, cli 10/10, l7 108/108 |

Cumulative P4 non-test src added at `4d79008`: 2,246 nb = 490 (P4-1) +
1,042 (P4-8) + 302 (P4-2) + 412 (P4-3); P4-11 tools/docs only.
Commit timestamps: P4-1 2026-12-18 04:22:55 -0500; P4-8 04:36:43 -0500;
P4-11 04:48:18 -0500; P4-2 05:11:30 -0500; P4-3 05:31:13 -0500.

### P4 measurement / count notes (anchored at `4d79008`)

- `expected_p4lvl.txt` is 2,462 B / 52 rows, sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`
  (matches the P4-2 message and design note; live `golden_p4lvl` re-run at
  this docs pass -> 2,462 B / 52 rows / same sha / diff 0).
- `expected_p4hdr.txt` is 1,261 B / 13 rows at `b13fa88` and `4d79008`,
  sha256 `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`
  (first 12 rows byte-identical to the `4ccbca6` 1,155 B blob; live
  `golden_p4hdr` re-run -> 1,261 B / 13 rows / same sha / diff 0). The P4-1
  message/design's 1,143 B is history (`4ccbca6`: 1,155 B, now 1,261 B).
- `tools/conformance_matrix.ps1` is 379 lines / 362 non-blank / 22,965 B at
  `4d79008`, sha256
  `C0B716578BCE23D836447571286E68CE71B935FEBAF54DC0627812770F0FEECB`
  (P4-2 +30/-3 lines, P4-3 +25/-5; was 332 / 319 / 19,678 at `4ccbca6`; the
  P4-11 message/design 318 nb / 19,590 B was already recorded as wrong for
  `4ccbca6` and is further superseded). `docs/conformance_matrix_2026-12-18.md`
  is 66 lines / 56 non-blank / 12,955 B, sha256
  `A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547`
  (`b13fa88`: 61 / 51 / 10,558 / `EC6C3A13...BBD8CF8B7`; `4ccbca6`: 59 /
  49 / 9,607 / `2FA91435...55ECDE`). `tools/verify_stream.ps1` is unchanged
  at 196 lines / 190 non-blank / 9,222 B / sha `1554F0A9...DBBE55`.
- `docs/p4_p5_p6_design_2026-12-17.md`: 1,216 / 1,101 / 109,468 at
  `4ccbca6`; 1,334 / 1,212 / 116,766 at `b13fa88` (+118 lines / +111 nb);
  1,511 / 1,381 / 128,079 at `4d79008` (+177 lines / +169 nb). NOTE: the
  working tree at this docs pass had this file dirty from concurrent
  P4-3-tail/P4-3b work; all anchors here are the `4d79008` blobs
  (`git show 4d79008:<file>`), not the working tree.
- P4-2 commit stats: 25 files, +1,348/-33 lines; non-test src added 302 nb
  (l7 181, l8 31, l20 50, cli 40); test/tools added non-blank: l7 test 132,
  l8 test 167, `test_p4_1` +18, `test_cli` +81, matrix +28, generator 417
  (main_p4lvl 112 + p4lvl_shims 42 + extract 67 + svt_p4lvl_gen 144 +
  expected_p4lvl 52), composition +13, expected_p4hdr +1, CMake +6. The
  message's "+142 nb source (132 port body + citations) + 39 nb header
  carrier" matches the measured added non-blank (with -3 cpp and -2 h
  deleted; numstat cpp +145/-3, h +40/-2).
- P4-3 commit stats: 23 files, +1,001/-39 lines; non-test src added 412 nb
  (l6 221, l7 32, l20 150, cli 9); test/tools added non-blank: l6 test 217,
  `test_cli` +142 added / -3 deleted (the message says "test_cli +144 nb";
  numstat is +144/-3 lines; added non-blank is 142), matrix +23/-5; design
  doc +177 lines / +169 nb. The message's "l6 pipeline 428/428 / 634,023
  (was 425 cases)" and "cli 10/10 / 35,195 (was 9 / 2,283)" match the
  cited deltas (+3 cases, +1 case / +32,912 assertions).
- Artifact counts: 27 `.obu` + 15 raws at `4d79008`; P4-2 adds 1 `.obu`
  (169 B); P4-3 adds 5 `.obu` + 5 raws; `git diff 4ccbca6 4d79008 -- ...
  src/l8_bitstream/tests/goldens` = 11 added binaries, 0 changes.
- README counts at `4d79008` (the golden_gen README): P4-2 section: table
  + 52 rows; P4-3 section: 5-artifact table; P4 summary at `4d79008`:
  GATE 442 / 920,805 B; rdo 6,615 / 672,981 B; p2search 665 / 60,034 B;
  p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B; ctest
  21/21 @ 385.02 s; matrix 37; cumulative P4 2,246 nb.
- Discrepancies recorded (measured blob wins): (1) `av1_gpu_enc.h:57` still
  says "coded dimensions; P4-8 keyframe walk: 64x64 only" while the header
  comment `:9-27` and `create`/`send_frame` implement the P4-3 generic
  geometry surface; recorded, not edited (src is outside this docs pass's
  write scope). (2) the P4-3 message's "test_cli +144 nb" is the added-line
  count (added non-blank +142, deleted non-blank -3, numstat +144/-3).
  (3) P4-1 anchors shift at `4d79008` (`test_p4_1_header_config.cpp`:
  zero-invention `:758` -> `:771`; replay `:886` -> `:899`, REQUIRE
  `:901`; cell table gains `:506`; `composition.c` walk `:8389-8636` / 12
  cells -> `:8389-8648` / 13 cells): the P4-1 section above is anchored at
  `4ccbca6` and stays history; this section records the `4d79008` anchors.
  (4) rows 38-39 of `expected_p4lvl.txt` (`auto_6144x3456_30_6_0`,
  `auto_6150x3456_30_6_0`) are not named in the P4-2 message/design but are
  present in the 52-row blob. (5) The P4-2 message says "golden_p4lvl 52
  rows re-generated twice identical"; the live binary reproduces the blob
  byte-for-byte. (6) The P4-2 message's "l8 test_p4_2_level.cpp (2 cases /
  51 assertions)" is the net l8 delta: live `-tc=*P4-2*` is 2 cases / 47
  assertions and `-tc=*P4-1*` is 6 cases / 481 assertions (+4 for the 13th
  cell); 7,246 (the other 45 cases) + 47 + 481 = 7,774 = the full l8 count,
  so the new file's own count is 47. (7) The full ctest `385.02 s`, the `l6_pipeline`
  `428/428 / 634,023`, the `cli` `10/10 / 35,195`, the five P4-3 decode
  gates and the 37-row matrix are commit-message/Lead measured at
  `4d79008`; this docs pass re-ran `golden_p4hdr` / `golden_p4lvl` live and
  re-hashed the committed blobs, and did not re-run full ctest, the full
  l6 exe, or the matrix (a matrix run without `-NoWrite` would rewrite the
  generated doc, which is outside this pass's write scope).

### P4 slice table at `fbd3866`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |

Cumulative P4 non-test src added at `fbd3866`: 2,833 nb = 490 + 1,042 + 302
+ 412 + 587 (P4-11 tools/docs only). Design doc: 1,216 / 1,101 / 109,468 B at
`4ccbca6`; 1,334 / 1,212 / 116,766 B at `b13fa88`; 1,511 / 1,381 / 128,079 B
at `4d79008`; 1,714 / 1,577 / 141,649 B at `fbd3866` (P4-3 tail +203 lines /
+196 non-blank; commit numstat +203/-0).

### P4 measurement / count notes (anchored at `fbd3866`)

- Commit stats at `fbd3866`: 15 files, +1,121/-399 lines. Non-test src +587
  added / -256 superseded non-blank (net +331; numstat lines +587/-256 for
  the five src files): `pipeline.{h,cpp}` +494/-198 (h 28 added/15 deleted;
  cpp 466/183; numstat +474/-183 lines), `entropy.{h,cpp}` +71/-7 (h 28/5;
  cpp 43/2; +45/-2 lines), `av1_gpu_enc.cpp` +13/-44, `cli_main.cpp` +9/-7.
  Tests/tools/docs: `test_p4_3_keyframe_grid.cpp` +251/-96 non-blank (+259/-96
  lines; file 217 -> 372 nb, 229 -> 392 lines, 17,031 B); `test_cli.cpp`
  +42/-32 (+42/-32 lines; 869 -> 879 nb, 908 -> 918 lines, 41,672 B);
  `tools/conformance_matrix.ps1` +11/-8 (+11/-8; 362 -> 365 nb, 379 -> 382
  lines, 24,050 B); `docs/conformance_matrix_2026-12-18.md` +9/-7 (+9/-7;
  56 -> 58 nb, 66 -> 68 lines, 13,961 B); design doc +203 lines (+196 nb).
- Measured file sizes at `fbd3866`: `pipeline.h` 447 / 401 / 28,881 B;
  `pipeline.cpp` 3,783 / 3,547 / 197,505 B; `entropy.h` 1,032 / 925 /
  53,730 B; `entropy.cpp` 2,869 / 2,643 / 129,260 B; `av1_gpu_enc.cpp` 445 /
  420 / 18,742 B; `av1_gpu_enc.h` 132 / 114 / 6,092 B (unchanged);
  `cli_main.cpp` 338 / 318 / 12,865 B; `test_p4_3_keyframe_grid.cpp` 392 /
  372 / 17,031 B; `test_cli.cpp` 918 / 879 / 41,672 B; matrix script 382 /
  365 / 24,050 B sha256
  `6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`; matrix
  doc 68 / 58 / 13,961 B sha256
  `DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`.
- Artifacts at `fbd3866`: 29 `.obu` + 17 raws (27/15 at `4d79008`; 22/10
  after P4-2; 21/10 at `4ccbca6`). New: `structural_keyframe_176x144.obu`
  7,315 B sha256 `193CE2320ED71250D5CBB599ACD2357FFF7FD660F8C89F72E6693B477145522C`
  + `keyframe_176x144_recon.raw` 38,016 B sha256
  `7B8A7EAD1A59FF8E9AF6B925AE024B3403791A7874160C82DFDD3DB279FDD090`;
  `structural_keyframe_1280x720.obu` 241,216 B sha256
  `506680727F5BC8CD305904396089AEA7B6A6C187E33CB31742364DB79FCE6377` +
  `keyframe_1280x720_recon.raw` 1,382,400 B sha256
  `456EBF845835E5A2AA8837984B6B83B43AD8B66D3E014CA9DACF79C1F8EC4A88`.
  `git diff 4d79008 fbd3866 -- src/l8_bitstream/tests/goldens` = 4 added
  binaries; the 27 old `.obu` + 15 old raws are byte-identical.
- Goldens at `fbd3866`: six oracles unchanged and diff 0 - GATE 442 / 920,805
  B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,981 B sha `53897685...803FDF0F`;
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B sha
  `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl 52
  / 2,462 B sha `5C281624...63A75E15`. No generator file changed in `fbd3866`
  (`git diff 4d79008 fbd3866 -- tools/golden_gen` = README only; at the
  P4-3 tail commit only docs/tools/src changed).
- Tests at `fbd3866`: l6 pipeline 432/432 / 571,836 (P4-3 subset 7/4,590;
  was 428/634,023 at `4d79008`; +4 cases = P4-3 file 3 -> 7; -62,187
  assertions = old 66,777-assertion flat read-back replaced by the
  4,590-assertion recursive oracle); l7 108/108 / 98,240 (unchanged); l8
  51/51 / 7,774 (unchanged); cli 10/10 / 281,462 (was 10/10 / 35,195; same
  10 cases; +246,267 assertions from the 7-artifact byte loops; P4-3 filter
  1/1 / 279,168); l19 28/28 / 84,029 (unchanged); ctest 21/21 @ 377.44 s
  (commit-message; 385.02 s at `4d79008`).
- Matrix at `fbd3866`: `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; new B-14
  `artifact_grid_176x144`, B-15 `artifact_grid_1280x720`; B-15 note "20x12
  SBs = 220 64x64 + 80 16x16 edge leaves (300 leaves)"; B-14 note "3x3 SBs,
  bottom 16-px row split 64 -> 32 -> 16x16 leaves (17 leaves)").
- Reading/geometry facts verified live: CLI zero-content probe 48x48 exit 0
  (3,456 B recon), 64x80 exit 0 (7,680 B recon), 80x64 exit 0, 32x32 exit 0;
  72x64 and 64x72 exit 4 with the named `full-has_rows/has_cols 16x16 leaf`
  refusal. 176x144 = 17 leaves (3+3 full 64 leaves in rows 0/1; row 2: 4+4+3
  = 11 16x16 leaves); 1280x720 = 300 leaves (220 64 + 80 16).
- Docs-pass verification: committed blobs hashed at `fbd3866`; live re-runs
  of the build-tree exes (timestamped 06:06-06:07): l6 full 432/432 / 571,836
  and P4-3 filter 7/7 / 4,590; l7 108/108 / 98,240; l8 51/51 / 7,774; cli
  10/10 / 281,462 and P4-3 filter 1/1 / 279,168; l19 28/28 / 84,029 - all
  matching the commit message. Not re-run at this docs pass: full ctest
  (commit-message 21/21 @ 377.44 s; Lead ran `ctest -R
  cli|l7_entropy|l8_bitstream` 3/3), the 28 decode gates, the matrix (Lead
  ran PASS 39), the six golden binaries. The working tree turned dirty in
  `src/l7_entropy/inter_symbols.{cpp,h}` during this pass (concurrent P4-3b
  work); anchors are `git show fbd3866:<file>` blobs.
- Discrepancies recorded: (1) task brief quoted the `4d79008` matrix
  script/doc sizes (379 / 362 / 22,965 B sha `C0B71657...`; 66 / 56 /
  12,955 B sha `A3A5B4FE...`); at `fbd3866` they are 382 / 365 / 24,050 B
  sha `6F0832B6...` and 68 / 58 / 13,961 B sha `DE086373...` (`fbd3866`
  touches both, +11/-8 and +9/-7). (2) The P4-3 tail message says
  "32x32/48x48/64x80/80x64/64x96 accepted ... and read-back-tested"; the
  read-back tests cover 80x64, 64x96, 32x32 (+176x144, 1280x720; plus
  128x64/128x128/176x168/192x128 and mono cells); 48x48 and 64x80 are
  admitted (predicate + CLI probe) but NOT read-back-tested. (3) The
  message's `test_p4_3_keyframe_grid.cpp +251/-96 (451 nb, 7 cases / 4,590
  assertions)` has no 451 match in the blob: measured added non-blank 251 /
  deleted 96 (net +155; 217 -> 372 nb, 229 -> 392 lines); 7 cases / 4,590
  assertions live-confirmed. (4) The message's "+3 P4-3 cases / +66,777"
  line belongs to `4d79008`; at `fbd3866` the P4-3 file adds +4 cases
  (3 -> 7), full l6 goes 428 -> 432, assertions drop 634,023 -> 571,836
  because the aggregated per-block coefficient compare replaces the flat
  66,777-assertion read-back. (5) `src/l20_api/include/cusv1/av1_gpu_enc.h:57`
  still says "coded dimensions; P4-8 keyframe walk: 64x64 only" (stale;
  header `:9-27` and `create`/`send_frame`/`recon` implement the P4-3/P4-3
  tail surface; recorded, not edited). (6) The new artifacts drop the
  `structural_keyframe_grid_` prefix (`structural_keyframe_176x144.obu`,
  `structural_keyframe_1280x720.obu`); matrix B-14/B-15 use explicit
  filenames. (7) `tools/verify_stream.ps1` unchanged (196 / 190 / 9,222 B).
  (8) The commit message's `l19 28/28 / 84,029` is unchanged from `4d79008`
  (live-confirmed); `l7 108/108 / 98,240` and `l8 51/51 / 7,774` unchanged.

### P4 slice table at `03c417d`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |
| P4-3b slice 1 | `c1d6ca4` | 2026-12-18 06:29:29 -0500 | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 (l7 h 74 + cpp 219) | no golden/artifact/CLI change; l7 108/108 / 98,240 -> 110/110 / 108,250 (+2 / +10,010 assertions) |
| P4-3b slice 2 | `03c417d` | 2026-12-18 06:57:22 -0500 | TX_MODE_SELECT header + full-RD carried-state emission for B (carrier recon/quant/dq, skip, per-leaf tx-size, per-TU chains, recon rebuild); MD-predictor finding | 317 added / -41 deleted (net +276) | six goldens diff 0; B 236 -> 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`; matrix 39 rows; dtrace2..9 unmoved |

Cumulative P4 non-test src added at `03c417d`: 3,443 nb = 490 + 1,042 + 302
+ 412 + 587 + 293 + 317 (P4-11 tools/docs only). Design doc: 1,931 lines /
1,778 non-blank / 155,136 B at `03c417d` (from 1,714 / 1,577 / 141,649 B at
`fbd3866`; P4-3b +217 lines / +201 nb = slice 1 +83 / +76 nb, slice 2 +134 /
+125 nb).

### P4 measurement / count notes (anchored at `03c417d`)

- Commit stats: slice 1 `c1d6ca4` 4 files +961/-0 lines (no deletions);
  slice 2 `03c417d` 17 files +493/-45 lines. Non-test src added 293 nb in
  slice 1 (inter_symbols.h 74 + inter_symbols.cpp 219; numstat +83/+237) and
  +317 added / -41 deleted nb in slice 2 (net +276; per-file added:
  pipeline.cpp 135, inter_decision.h 38, inter_decision.cpp 37,
  inter_emission.cpp 36, inter_emission.h 16, bitstream.cpp 23, bitstream.h
  11, coding_loop_driver.h 6, stream_writer.h 4, stream_writer.cpp 3,
  forced_inter_driver.cpp 8; deleted: pipeline.cpp 19, bitstream.cpp 7,
  inter_decision.cpp 5, inter_decision.h 3, forced_inter_driver.cpp 3,
  inter_emission.cpp 2, bitstream.h 1, stream_writer.cpp 1). Tests added:
  slice 1 +540 nb (+558 lines); slice 2 +36 added / -3 deleted nb
  (`test_forced_inter_driver.cpp` +34/-2, `test_p4_1_header_config.cpp`
  +2/-1). Docs: slice 1 design +83 lines (+76 nb); slice 2 design +134
  lines (+125 nb) and matrix doc +1/-1 line.
- Measured file sizes at `03c417d`: `inter_symbols.h` 608 / 538 / 31,818 B;
  `inter_symbols.cpp` 1,461 / 1,306 / 60,772 B; `test_inter_symbols.cpp`
  2,633 / 2,560 / 128,945 B; `pipeline.h` 447 / 401 / 28,881 B (unchanged);
  `pipeline.cpp` 3,900 / 3,663 / 204,774 B; `inter_decision.h` 422 / 399 /
  20,975 B; `inter_decision.cpp` 3,485 / 3,319 / 157,388 B;
  `inter_emission.h` 193 / 184 / 12,020 B; `inter_emission.cpp` 884 / 825 /
  43,008 B; `coding_loop_driver.h` 1,048 / 972 / 45,589 B; `bitstream.h`
  326 / 291 / 18,714 B; `bitstream.cpp` 855 / 797 / 47,330 B;
  `stream_writer.h` 154 / 141 / 8,096 B; `stream_writer.cpp` 368 / 349 /
  16,882 B; `test_p4_1_header_config.cpp` 1,001 / 976 / 41,964 B;
  `forced_inter_driver.cpp` 1,635 / 1,532 / 82,508 B;
  `test_forced_inter_driver.cpp` 598 / 566 / 27,244 B; `test_cli.cpp`
  918 / 879 / 41,672 B (unchanged); `cli_main.cpp` unchanged; design doc
  1,931 / 1,778 / 155,136 B; matrix script 382 / 365 / 24,050 B sha256
  `6F0832B6...874F2C` (unchanged); matrix doc 68 / 58 / 13,961 B sha256
  `80BEAAD5EC4A204264F8E36964EC4B892DDB6CC7AF6CA6E16729ACD5FE66B75D` (was
  `DE086373...85CBE7`).
- Artifacts at `03c417d`: 29 `.obu` + 17 raws (same counts as `fbd3866`;
  B re-baselined in place, no new files). `structural_inter_search64_g32.obu`
  236 B sha256
  `EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046` ->
  209 B sha256
  `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26`;
  `inter_search64_g32_recon.raw` 6,144 B sha256
  `E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC` ->
  `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7`.
  `git diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = those 2
  modified binaries only; 28 other `.obu` + 16 other raws, 9 keyframes and
  forced `structural_inter_64*` are byte-identical.
- Goldens at `03c417d`: six oracles unchanged and diff 0 - GATE 442 / 920,805
  B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,981 B sha `53897685...803FDF0F`;
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B sha
  `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl 52
  / 2,462 B sha `5C281624...63A75E15`. No generator code or expected file
  changed in `c1d6ca4`/`03c417d` (`git diff fbd3866 03c417d -- tools/golden_gen`
  = README only, from the docs commits); the six golden binaries were not
  run at this docs pass (re-hashed; unchanged).
- Tests at `03c417d`: l6 pipeline 432/432 / 571,836 (unchanged; live full
  exe); cli 10/10 / 281,462 (unchanged; live); l7 110/110 / 108,250 (was
  108/108 / 98,240 at `fbd3866`; +2 cases / +10,010 assertions; live); l8
  51/51 / 7,774 (unchanged; live); l19 28/28 / 83,975 (was 28/84,029; -54 =
  shorter B byte/raw compare loops; commit-message/Lead/AGENTS - the
  worktree l19 exe was rebuilt at 07:00:29 from concurrent D/D2 WIP and
  reports 28/28 / 83,888, not a `03c417d` oracle); ctest 21/21 @ 376.93 s
  (commit-message; 381.04 s at `c1d6ca4`; Lead ran `ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder` 4/4 at `03c417d`).
- Matrix at `03c417d`: `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; A-13 209;
  Lead re-ran PASS 39; not re-run at this docs pass). Script unchanged; doc
  size unchanged 13,961 B, sha changed (A-13 236 -> 209, same digit count).
- B byte diff (old -> new, common prefix): byte 168 0x43 -> 0x28; byte 178
  0x00 -> 0x02 (`tx_mode_select`); bytes 180-208 rewritten (the 27-byte
  shrink comes from carried skip leaves dropping their coefficient chains).
- Docs-pass verification: committed blobs at `03c417d` hashed/measured
  (six goldens, B old/new, matrix script/doc, design doc, file sizes/LF/nb,
  commit numstat + non-blank deltas). Live re-runs: l6 432/432 / 571,836;
  l7 110/110 / 108,250; l8 51/51 / 7,774; cli 10/10 / 281,462;
  `verify_decode4 -InterSearch2 64` (209-byte B; ffmpeg 8.0.1 exit 0; F0/F1
  6/6 planes CONTENT 1:1; libaom 12,288 B == libdav1d). Not re-run: the l19
  full exe at `03c417d` (see above), full ctest (commit-message 21/21 @
  376.93 s), matrix (Lead PASS 39), other decode gates, six golden binaries.
  Working tree at pass start was clean at `03c417d` and turned dirty during
  the pass with concurrent D/D2 edits (`src/l19_encoder/forced_inter_driver.cpp`,
  two l19 D/D2 tests, four D/D2 goldens) and Lead docs; all anchors are
  `git show 03c417d:<file>` blobs.
- Discrepancies recorded: (1) the slice 2 message says l8 51/51 / 7,774
  "(+2 P4-1 oracle)", but the assertion total is 7,774 at both `fbd3866` and
  `03c417d` (live-confirmed): the P4-1 diff (`test_p4_1_header_config.cpp:
  365-368`) replaces `if (r.bit() != 0) fail(...)` with `fc.txModeSelect =
  r.bit()` and adds no CHECK/REQUIRE (+2/-1 nb = added/deleted lines, net +1
  line); slice 1 left l8 untouched. (2) l19 83,975 is not live-confirmable
  from this tree (worktree exe 28/28 / 83,888 after D/D2 WIP touched l19 and
  its tests/goldens); -54 = 84,029 -> 83,975 matches the B compare-loop
  reduction. (3) "non-test src +317" is added non-blank; deleted is -41
  (net +276; per-file added matches exactly); tests +36 added / -3 deleted;
  cumulative added 3,443 nb. (4) Neither commit has a mutation table:
  slice 1 RED = compile C2039/C3861 + first run 21 failed assertions (three
  corrected hand-derived expectations); slice 2 RED = artifact pin 209==236,
  two decoder-failure experiments, and the isolation ladder (syntax-only
  intermediate 12,288 B old recon 0 diffs; rebuilt from carried dq + emitter
  prediction 0/6,144; decoded F1 vs full-RD carried recon 1,259/6,144).
  (5) Matrix doc size unchanged (13,961 B) but sha `DE086373...85CBE7` ->
  `80BEAAD5...66B75D` because A-13 236 -> 209 has the same digit count.
  (6) B's first diff is byte 168 0x43 -> 0x28; byte 178 0x00 -> 0x02 is
  `tx_mode_select`; payload from 180 rewritten. (7) `pipeline.h:388-393`
  still says "residual chains (luma TX_32X32 + U/V TX_16X16) are unchanged"
  without the carried-path caveat; true only on the non-carried path;
  recorded, not edited. (8) stale `av1_gpu_enc.h:57` "P4-8 keyframe walk:
  64x64 only" remains (recorded earlier, still not edited).

### P4 slice table at `68a919d`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |
| P4-3b slice 1 | `c1d6ca4` | 2026-12-18 06:29:29 -0500 | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 (l7 h 74 + cpp 219) | no golden/artifact/CLI change; l7 108/108 / 98,240 -> 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | 2026-12-18 06:57:22 -0500 | TX_MODE_SELECT header + full-RD carried-state emission for B (carrier, skip, tx-size, chains, recon rebuild); MD-predictor finding | 317 added / -41 deleted (net +276) | six goldens diff 0; B 236 -> 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | 2026-12-18 07:11:08 -0500 | carried-state emission for D, D2, E, E2, F1, F2 (per-driver heap carrier, `txModeSelect=1`, `assembleTwoFrameTUv6`; no new emission code) | 35 added / -6 deleted (net +29) | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); 23 other `.obu` + 11 other raws unchanged; matrix 39 (13,960 B sha `412BD12C...`); dtrace2..9 unmoved |

Cumulative P4 non-test src added at `68a919d`: 3,478 nb = 490 + 1,042 + 302 +
412 + 587 + 293 + 317 + 35 (P4-11 tools/docs only; slice 2 deletes 41 nb and
slice 3 deletes 6 nb, counted as added). Design doc: 2,018 lines / 1,856
non-blank / 160,439 B at `68a919d` (+87 lines / +78 nb over `03c417d`; P4-3b
+304 lines / +279 nb over `fbd3866`). Docs-only commit `014da79` sits between
slices 2 and 3 (2026-12-18 07:01:30 -0500; Lead docs, no build input).

### P4 measurement / count notes (anchored at `68a919d`)

- Commit stats: slice 3 `68a919d` 19 files +203/-42 lines (12 golden
  binaries; 4 l19 test files; `forced_inter_driver.cpp`; design doc; matrix
  doc). Non-test src +35 added / -6 deleted nb (net +29; all
  `forced_inter_driver.cpp`; numstat +35/-6). Tests +64 added / -20 deleted
  nb (`test_p2_13_obmc_artifact.cpp` +30/-8, `test_p2_13b_warped_artifact.cpp`
  +29/-8, `test_p2_15_ifs_artifact.cpp` +3/-2, `test_p2_15b_ii_artifact.cpp`
  +2/-2; numstat +31/-8, +30/-9, +3/-2, +2/-2). Docs: design +92/-5 lines
  (+83/-5 nb); matrix doc +8/-8 lines (+8/-8 nb). The two 1-line text
  diffs (`inter_search64_gm_recon.raw`, `inter_search64_gm_rot_recon.raw`)
  account for the 203/42 vs 201/40 numstat sum; the other 4 raw and 6 obu
  binaries are `- -`.
- Measured file sizes at `68a919d`: `forced_inter_driver.cpp` 1,664 / 1,561 /
  84,254 B; `test_p2_13_obmc_artifact.cpp` 158 / 147 / 7,038 B;
  `test_p2_13b_warped_artifact.cpp` 168 / 157 / 7,318 B;
  `test_p2_15_ifs_artifact.cpp` 198 / 184 / 9,259 B;
  `test_p2_15b_ii_artifact.cpp` 209 / 195 / 9,999 B; design doc 2,018 / 1,856
  / 160,439 B sha256 `CECA243F...12AFC67`; matrix doc 68 / 58 / 13,960 B
  sha256 `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274`;
  matrix script 382 / 365 / 24,050 B sha256 `6F0832B6...874F2C` (unchanged);
  `p3_full_rd_design_2026-12-17.md` 1,883 / 1,759 / 132,629 B (unchanged by
  slice 3).
- Artifacts at `68a919d`: 29 `.obu` + 17 raws (same counts; D..F2 re-baselined
  in place):
  `structural_inter_search64_obmc.obu` 272 -> 225 B sha `477738F3...87CF74B`;
  `..._warped.obu` 301 -> 261 B sha `DE381FFA...AFE8BF`; `..._gm.obu` 1,630
  -> 962 B sha `05F29FE3...061129`; `..._gm_rot.obu` 1,724 -> 1,165 B sha
  `93282BCB...0D50B2`; `..._ifs.obu` 234 -> 209 B sha `4221EFCC...A76CA`;
  `..._interintra.obu` 323 -> 307 B sha `DCE37900...2ECFFE`; recon raws
  (same lengths): obmc `82354F1D...` -> `AC5561A2...`; warped `11229C2F...` ->
  `FCCACEE3...`; gm `0062BD88...` -> `6B672D56...`; gm_rot `53435F4E...` ->
  `6CD67F52...`; ifs `BD54CF5B...` -> `C561C2ED...`; interintra
  `4B27786B...` -> `8AC78D68...` (full shas in the slice 3 section). `git
  diff 03c417d 68a919d -- src/l8_bitstream/tests/goldens` = those 12 binaries
  only; 23 other `.obu` + 11 other raws, 9 keyframes, forced
  `structural_inter_64*` and A/B/C/C2/grid artifacts unchanged. B stays 209 B
  sha `54E66FE7...A9ACB26` + raw 30ABD04D...; A/C/C2 old values unchanged
  (201/218/219 B).
- Goldens at `68a919d`: six oracles unchanged and diff 0 - GATE 442 /
  920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,981 B sha
  `53897685...803FDF0F`; p2search 665 / 60,034 B sha `1873FD26...025959`;
  p3rd 1,154 / 118,071 B sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha
  `1AC9FC80...0C677A`; p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. No
  generator code or expected file changed in `68a919d`; re-hashed, not run at
  this docs pass.
- Tests at `68a919d`: l19 28/28 / 82,620 (was 28 / 83,975 at `03c417d`;
  -1,355 = shorter TU byte loops for the six shrunken artifacts: D -47, D2
  -40, E -668, E2 -559, F1 -25, F2 -16; D/D2 test edits alone moved 83,975 ->
  83,888, then E/E2/F1/F2 -1,268; same 28 cases, no new case; commit-message
  measured - the worktree l19 exe was rebuilt for the in-flight A + C/C2 WIP
  and is not a `68a919d` oracle); l6 432/432 / 571,836, l7 110/110 / 108,250,
  l8 51/51 / 7,774, cli 10/10 / 281,462 all unchanged (T; l7/l8/cli live
  re-run this pass; l6 unchanged from `03c417d` where its full exe ran live);
  ctest 21/21 @ 379.31 s (T; 376.93 s at `03c417d`; 381.04 s at `c1d6ca4`;
  Lead ran `ctest -R cli|l7_entropy|l8_bitstream|l19_encoder` 4/4).
- Matrix at `68a919d`: `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; A-16..A-21
  225/261/962/1165/209/307; Lead re-ran PASS 39; not re-run at this docs
  pass); script unchanged 382 / 365 / 24,050 B sha `6F0832B6...874F2C`;
  matrix doc 68 / 58 / 13,960 B sha `412BD12C...D9F274` (was 13,961 B /
  `80BEAAD5...66B75D`; rows A-16..A-21 `:29-34` and B-05/B-06 `:44-45` only;
  1 byte smaller because the A-18 row's "1630" becomes "962").
- M1 (D driver `hp.txModeSelect = 0`): keeps the 225 B TU, flips header byte
  178 0x02 -> 0x00; `test_p2_13_obmc_artifact.cpp:116` `CHECK( 0 == 2 )`
  (1 failed / 6,414 assertions; oracle assertions pass); mutated stream
  decodes (libdav1d exit 0, 12,288 B) but F1 differs 2,422/6,144 vs the
  committed OBMC raw; reverted.
- Docs-pass verification and discrepancies: committed blobs at `68a919d`
  hashed/measured (12 goldens old/new, 6 new artifacts, matrix doc/script,
  design doc, file sizes/LF/nb, numstat + non-blank deltas; old `03c417d`
  blobs for the ledger). Live re-runs this pass: six
  `-InterSearchO/W/G/G2/F/II 64` decode gates (all exit 0 CONTENT 1:1;
  libaom == libdav1d; 225/261/962/1165/209/307-byte artifacts), l7 110/110 /
  108,250, l8 51/51 / 7,774, cli 10/10 / 281,462. Not re-run: l19/full l6
  exes from a `68a919d` build (worktree l6/l19 exes being rebuilt for the
  in-flight A + C/C2 slice), full ctest (T 21/21 @ 379.31 s), matrix (Lead
  PASS 39), six golden binaries (re-hashed), other decode gates. Working
  tree at pass start was dirty with concurrent A + C/C2 WIP
  (`src/l6_pipeline/inter_decision.{cpp,h}`, `inter_emission.{cpp,h}`,
  `src/l19_encoder/forced_inter_driver.cpp`) and Lead docs; anchors are the
  `git show 68a919d:<file>` (slices 1+2: `03c417d`) blobs.
  Discrepancies: (1) `AGENTS.md` says l19 was "83,888 before the +732 from
  added F1/F2 checks -> 82,620"; the commit message and blobs show 28 cases
  unchanged, no new case, no +732: 83,975 -> 82,620 = -1,355 = D -47, D2 -40,
  E -668, E2 -559, F1 -25, F2 -16 (D/D2 test edits alone -87 -> 83,888, then
  E/E2/F1/F2 -1,268); the Lead's "(+2 oracle? verify)" is answered NO (same
  28 cases; test additions were dump helpers/raw-vector compare/header pins).
  (2) tests "+64" is added nb (+64 added / -20 deleted; 4 files; net +44).
  (3) the provenance reference F2 row was still at P2-15b 333 B /
  `18A08D8E...`; updated here to 307 B / `DCE37900...` with 323 B /
  `5D47245B...` (P3-10) and 333 B (P2-15b) as history. (4) matrix doc
  13,961 -> 13,960 B (-1 B from "1630" -> "962"); sha `80BEAAD5...` ->
  `412BD12C...`. (5) commit stat 19 files +203/-42 includes the two 1-line
  text diffs of `gm_recon.raw` and `gm_rot_recon.raw`; the other 4 raws and
  6 obu are `- -`. (6) the slice-2 handoff list D/D2/E/E2/F1/F2 is history
  completed by slice 3; remaining P4-3b work is A + C/C2.

### P4 slice table at `63f6f4f`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 | `golden_p4lvl` 52 rows / 2,462 B; `golden_p4hdr` 13 rows; +1 `.obu`; matrix 32 |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 | no golden rows; +5 `.obu` + 5 raws; matrix 37 |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 | no golden rows; +2 `.obu` + 2 raws; matrix 39 |
| P4-3b slice 1 | `c1d6ca4` | 2026-12-18 06:29:29 -0500 | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 | no golden/artifact/CLI change; l7 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | 2026-12-18 06:57:22 -0500 | TX_MODE_SELECT header + full-RD carried-state emission for B; MD-predictor finding | 317 added / -41 deleted | six goldens diff 0; B 236 -> 209 B; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | 2026-12-18 07:11:08 -0500 | carried-state emission for D, D2, E, E2, F1, F2 (per-driver heap carrier, `txModeSelect=1`, `assembleTwoFrameTUv6`) | 35 added / -6 deleted | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); matrix 39; dtrace2..9 unmoved |
| P4-3b slice 4 | `63f6f4f` | 2026-12-18 07:27:00 -0500 | carried-state emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline (all 10 searched artifacts TX_MODE_SELECT) | 187 added / -51 deleted (net +136) | rdo 672,981 -> 672,983 B (rows 6518/6551); six goldens diff 0; A/C/C2 re-baselined (194/211/212 B; 3 raws); 26 other `.obu` + 14 other raws unchanged; matrix 39; dtrace2..9 unmoved |

Cumulative P4 non-test src added at `63f6f4f`: 3,665 nb = 3,478 + 187
(slice 4 deletes 51 nb -> net +136; P4-11 tools/docs only). Design doc:
2,154 lines / 1,981 non-blank / 168,484 B at `63f6f4f` (+136 lines / +125 nb
over `68a919d`; P4-3b total +440 lines / +404 nb). Docs-only commits
`014da79` (2026-12-18 07:01:30 -0500) and `5e4fab3` (07:26:58 -0500) sit
between slices and are not build inputs.

### P4 measurement / count notes (anchored at `63f6f4f`)

- Commit stats: slice 4 `63f6f4f` 18 files +431/-93 lines (6 golden binaries;
  2 l19 test files; 6 l6 files; `forced_inter_driver.cpp`; `main_rdo.c`;
  `expected_rdo.txt`; design doc; matrix doc). Non-test src +187 added /
  -51 deleted nb (net +136; added: pipeline.cpp 131, forced_inter_driver.cpp
  27, inter_emission.h 18, inter_emission.cpp 6, inter_decision.h 3,
  inter_decision.cpp 2; deleted: pipeline.cpp 35, forced_inter_driver.cpp 5,
  inter_emission.cpp 6, inter_emission.h 2, inter_decision.cpp 2,
  inter_decision.h 1; numstat +131/-35, +27/-5, +18/-2, +6/-6, +3/-1,
  +2/-2). Tests +67 added / -3 deleted nb (`test_forced_inter_driver.cpp`
  +32/-2, `test_p2_12_compound_artifact.cpp` +35/-1; numstat +32/-2,
  +37/-1). `main_rdo.c` 15 changed lines (numstat +15/-15; net 0 lines/nb);
  `expected_rdo.txt` +2/-2 lines/nb; design +155/-19 lines (+144/-19 =
  +125 nb); matrix doc +3/-3 lines/nb. The 6 golden binaries are `- -` in
  numstat.
- Measured file sizes at `63f6f4f`: `pipeline.cpp` 3,996 / 3,759 / 209,731 B
  sha256 `276D743F...2750537`; `inter_decision.h` 424 / 401 / 21,126 B;
  `inter_decision.cpp` 3,485 / 3,319 / 157,425 B; `inter_emission.h` 209 /
  200 / 12,827 B; `inter_emission.cpp` 884 / 825 / 43,115 B;
  `forced_inter_driver.cpp` 1,686 / 1,583 / 85,415 B;
  `test_forced_inter_driver.cpp` 628 / 596 / 28,279 B;
  `test_p2_12_compound_artifact.cpp` 498 / 474 / 23,706 B;
  `main_rdo.c` 3,431 / 3,335 / 186,092 B; `expected_rdo.txt` 6,615 / 6,615
  / 672,983 B sha256
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`;
  design doc 2,154 / 1,981 / 168,484 B sha256 `D0591FCE...163832`; matrix
  doc 68 / 58 / 13,960 B sha256
  `377D4ED32E3542F0EF02A148FE563334966D6B6846FF98F5D812C5A96BDDBDE4`;
  matrix script 382 / 365 / 24,050 B sha256 `6F0832B6...874F2C` (unchanged);
  `p3_full_rd_design_2026-12-17.md` 1,883 / 1,759 / 132,629 B (unchanged).
- Artifacts at `63f6f4f`: 29 `.obu` + 17 raws (same counts; A/C/C2
  re-baselined in place):
  `structural_inter_search64.obu` 201 -> 194 B sha `32FA4A99...A15D7E8`;
  `structural_inter_search64_compound.obu` 218 -> 211 B sha
  `9C2EE299...BE7859E`; `structural_inter_search64_masked.obu` 219 -> 212 B
  sha `9A80DB6A...6FEC39C2`; raws: `inter_search64_recon.raw` (A and C F1)
  `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`;
  `inter_search64_compound_recon.raw` (C F2) `F1B7E76B...F64E1D54` ->
  `B63A201D...6D225766`; `inter_search64_masked_recon.raw` (C2 F2)
  `1F0D56A4...4A3276A0` -> `A663B7F4...34D5AC8` (full 64-hex in the slice 4
  section). `git diff 68a919d 63f6f4f -- src/l8_bitstream/tests/goldens` =
  those 6 binaries only; 26 other `.obu` + 14 other raws, 9 keyframes,
  forced `structural_inter_64*`, B, D, D2, E, E2, F1, F2, sps720p and grid
  artifacts unchanged. The other nine searched artifacts keep their
  `68a919d`/`03c417d` values: B 209 B `54E66FE7...A9ACB26` + raw
  `30ABD04D...561DD7`; D 225 B `477738F3...87CF74B`; D2 261 B
  `DE381FFA...AFE8BF`; E 962 B `05F29FE3...061129`; E2 1,165 B
  `93282BCB...0D50B2`; F1 209 B `4221EFCC...A76CA`; F2 307 B
  `DCE37900...2ECFFE`; D..F2 raws `AC5561A2...`, `FCCACEE3...`,
  `6B672D56...`, `6CD67F52...`, `C561C2ED...`, `8AC78D68...`.
- Goldens at `63f6f4f`: six oracles diff 0 - GATE 442 / 920,805 B sha
  `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` (was
  672,981 B sha `53897685...3FDF0F`; 2 rows changed: 6518, 6551);
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B
  sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`;
  p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. `golden_rdo` reproduces
  expected_rdo byte-identically (T; not re-run at this docs pass).
- Tests at `63f6f4f`: l19 28/28 / 82,592 (was 28 / 82,620 at `68a919d`;
  -28 = A -14 [artifact and re-assembly TU loops 201->194 twice], C -7, C2
  -7; same 28 cases; T - worktree l19 exe rebuilt for in-flight P4-3c is
  not a `63f6f4f` oracle); l6 432/432 / 571,836, l7 110/110 / 108,250, l8
  51/51 / 7,774, cli 10/10 / 281,462 unchanged; full ctest 21/21 @ 382.52 s
  (T; 379.31 s at `68a919d`; Lead ran filtered 4/4).
- Matrix at `63f6f4f`: `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; A-12 194,
  A-14 211, A-15 212; Lead re-ran PASS 39; not re-run at this docs pass);
  script unchanged 382 / 365 / 24,050 B sha `6F0832B6...874F2C`; matrix doc
  68 / 58 / 13,960 B sha `377D4ED3...DBDE4` (was `412BD12C...D9F274`; rows
  A-12 `:25`, A-14 `:27`, A-15 `:28` only; same digit widths so size stays
  13,960 B).
- M1 (A driver `assembleTwoFrameTUv4(..., 64, 0)`): keeps the 194 B TU,
  flips header byte 178 0x02 -> 0x00; `test_forced_inter_driver.cpp:268`
  `CHECK( 0 == 2 )` and `:395` `CHECK( 2 == 0 )` (2 failed / 6,574
  assertions); mutated stream decodes (libdav1d exit 0, 12,288 B) with F1
  differing 4,446/6,144 vs committed raw; reverted.
- Docs-pass verification and discrepancies: committed blobs at `63f6f4f`
  hashed/measured (6 old/new goldens, 3 old/new raws, expected_rdo
  old/new, matrix doc/script, design doc, file sizes/LF/nb, numstat +
  non-blank deltas; old `68a919d` blobs for the ledger). Live re-runs this
  pass: `-InterSearch 64`, `-InterSearchC 64`, `-InterSearchM 64`,
  `-InterSearch2 64` decode gates all exit 0 CONTENT 1:1 (194/211/212/209-byte
  artifacts; libaom == libdav1d). Not re-run: l19/full l6 from a `63f6f4f`
  build (worktree exes being rebuilt for P4-3c), full ctest (T 21/21 @
  382.52 s), matrix (Lead PASS 39), golden_rdo (T byte-identical), the
  other decode gates. Working tree at pass start was clean on tracked files
  at `63f6f4f`; P4-3c WIP expected later; anchors are the `git show
  63f6f4f:<file>` (slices 1-3: `03c417d`/`68a919d`) blobs.
  Discrepancies: (1) the task brief's CONTEXT listed
  `test_p2_13_obmc_artifact.cpp` as changed in slice 4; commit stat and
  `git diff` show the two l19 test files are `test_forced_inter_driver.cpp`
  (+32/-2 nb) and `test_p2_12_compound_artifact.cpp` (+35/-1 nb); no
  `test_p2_13` change in `63f6f4f`. (2) "+187 non-test src" is added nb;
  deleted is -51 (net +136; per-file added matches exactly); tests +67
  added / -3 deleted; cumulative added 3,665 nb. (3) expected_rdo grows +2
  bytes (672,981 -> 672,983 B) with the same 6,615 lines: 2 rows changed,
  digit widths change (3711680 -> 3679088, 3024288 -> 2982720, mv
  0x00040000 -> 0x00040008); the brief's old-sha prefix `53897685...4BAA`
  is wrong - full old sha is
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`
  (suffix 3FDF0F). (4) Design doc slice 4 delta measured +136 lines / +125
  nb (numstat +155/-19; non-blank +144/-19); overall 2,154 / 1,981 /
  168,484 B. (5) `63f6f4f` stat 18 files +431/-93; 6 golden binaries are
  `- -` in numstat while expected_rdo is 2/2. (6) The slice-2/3 handoff
  note "TX_64X64 blocked on emission-domain fix a3c6" was WRONG and is
  corrected by this slice; old handoff statements stay as history.

### P4 slice table at `6f7fde0`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 | `golden_p4lvl` 52 rows / 2,462 B; `golden_p4hdr` 13 rows; +1 `.obu`; matrix 32 |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 | no golden rows; +5 `.obu` + 5 raws; matrix 37 |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 | no golden rows; +2 `.obu` + 2 raws; matrix 39 |
| P4-3b slice 1 | `c1d6ca4` | 2026-12-18 06:29:29 -0500 | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 | no golden/artifact/CLI change; l7 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | 2026-12-18 06:57:22 -0500 | TX_MODE_SELECT header + full-RD carried-state emission for B; MD-predictor finding | 317 added / -41 deleted | six goldens diff 0; B 236 -> 209 B; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | 2026-12-18 07:11:08 -0500 | carried-state emission for D, D2, E, E2, F1, F2 | 35 added / -6 deleted | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); matrix 39; dtrace2..9 unmoved |
| P4-3b slice 4 | `63f6f4f` | 2026-12-18 07:27:00 -0500 | carried-state emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline (all 10 searched artifacts TX_MODE_SELECT) | 187 added / -51 deleted (net +136) | rdo 672,981 -> 672,983 B (rows 6518/6551); six goldens diff 0; A/C/C2 re-baselined (194/211/212 B; 3 raws); 26 other `.obu` + 14 other raws unchanged; matrix 39; dtrace2..9 unmoved |
| P4-3c | `6f7fde0` | 2026-12-18 | full-RD recon parity with the decode-side recon (three md_core.cpp defects: depth-winner recon copy, skip/skip_mode adoption pred reset, TX_64X64 compacted 32x32 dq expansion in the 8-bit wrapper); two oracle additions | 49 added / -1 deleted (net +48) | artifacts unchanged: 29 `.obu` + 17 raws byte-identical to `63f6f4f`; dtrace9 21 rows changed net 0 lines; rdo 672,983 B / 6,615 sha `CC0AE101...FB57E6` -> `a1d5f09b...acd94885`; GATE + other 4 goldens diff 0; dtrace2..8 and cmp 16/17 unchanged; matrix doc byte-identical; matrix 39 |

Cumulative P4 non-test src added at `6f7fde0`: 3,714 nb = 3,665 + 49
(P4-3c +49 added / -1 deleted -> net +48; P4-11 tools/docs only). Design
doc: 2,298 lines / 2,114 non-blank / 177,722 B at `6f7fde0` (+144 lines /
+133 nb over `63f6f4f`; P4 total design additions +584 lines / +537 nb).
Docs-only commits `014da79` (07:01:30), `5e4fab3` (07:26:58), `5817486`
(Lead) and `9d4a288` (slice 4 provenance, 07:40:55) sit between code slices
and are not build inputs.

### P4 measurement / count notes (anchored at `6f7fde0`)

- Commit stats `6f7fde0`: 5 files +304/-45 lines - `docs/p4_p5_p6_design_2026-12-17.md`
  +144/-0, `src/l19_encoder/tests/test_forced_inter_driver.cpp` +69/-2,
  `src/l6_pipeline/md_core.cpp` +49/-1, `tools/golden_gen/expected_rdo.txt`
  +21/-21, `tools/golden_gen/main_rdo.c` +21/-21. Measured non-blank deltas:
  md_core.cpp +49/-1 (5,112 -> 5,160 nb; 5,510 -> 5,558 lines; 300,618 ->
  303,460 B; sha `921CBE1C...` -> `F1162CC8...`); test file +67/-2 (596 ->
  661 nb; 628 -> 695 lines; 28,279 -> 31,271 B; sha `0615FB68...` ->
  `753E7122...`); main_rdo.c +21/-21 (3,431 / 3,335 unchanged; 186,092 ->
  186,093 B; sha `3A3E8EEA...` -> `2A59AF1C...`); expected_rdo +21/-21
  (6,615 / 6,615 unchanged; 672,983 B; sha `CC0AE101...` ->
  `A1D5F09B6B8D8F2A6481C938BAB2BF76BBF76DF27E859EDD08DF0D19ACD94885`);
  design +144/-0 lines (+133/-0 nb; 2,154 -> 2,298 lines; 1,981 -> 2,114
  nb; 168,484 -> 177,722 B; sha `D0591FCE...` -> `BD8D2945...`).
- Goldens at `6f7fde0`: six oracles diff 0 - GATE 442 / 920,805 B sha
  `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`;
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B
  sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`;
  p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. `golden_rdo` reproduces
  the committed expected_rdo byte-identically (T; not re-run at this docs
  pass).
- Artifacts at `6f7fde0`: 29 `.obu` + 17 raws, byte-identical to `63f6f4f`
  (A 194 B `32FA4A99...`; B 209 B `54E66FE7...`; C 211 B `9C2EE299...`;
  C2 212 B `9A80DB6A...`; D 225 B `477738F3...`; D2 261 B `DE381FFA...`;
  E 962 B `05F29FE3...`; E2 1,165 B `93282BCB...`; F1 209 B
  `4221EFCC...`; F2 307 B `DCE37900...`; raws `B3101849...`, `30ABD04D...`,
  `B63A201D...`, `A663B7F4...`, `AC5561A2...`, `FCCACEE3...`,
  `6B672D56...`, `6CD67F52...`, `C561C2ED...`, `8AC78D68...`; full
  64-hex in the slice 2/3/4 ledger tables). `git diff 63f6f4f 6f7fde0 --
  src/l8_bitstream/tests/goldens` is empty; nine keyframes + forced
  `structural_inter_64*` untouched; C/C2 frame-2 sources unchanged.
- Re-baseline at `6f7fde0` (only dtrace9 + expected_rdo): 21 rows changed,
  net 0 lines. Row 6,587 (case 0 A): Y `33a7bc95f4c90cea` ->
  `0e64a5afac14d6e4`; fullDist 722,080 -> 680,224; fullCost 96,060,958 ->
  90,703,390; candidate fullCosts 396,358,941 -> 366,837,406 and
  96,060,958 -> 90,703,390 (chosen 1 (1), totalRate 54,982, skip 0,
  txDepth 0, eob 466, quant 466/56/1 unchanged). 20 recon-hash rows: B
  leaf1 (row 6,589, case 2) Y `1e385727ccd4c9e0` -> `32ac837881aba386`, U
  `009f2ae6f7d221d7` -> `375ab3d87402dc9d`; B leaf3 (row 6,591, case 4) Y
  `3ea422a942abf22d` -> `140556920983ae3c`; D 6-8 (rows 6,593-6,595); D2
  9/10/12 (rows 6,596/6,597/6,599); E 13-16 (rows 6,600-6,603; leaf2 also
  U); E2 17-20 (rows 6,604-6,607); F1 22/24 (rows 6,609/6,611; leaf1 also
  U, V); F2 26/28 (rows 6,613/6,615). Unchanged dtrace9 rows (6,588/6,590/
  6,592/6,598/6,608/6,610/6,612/6,614): 1 B leaf0, 3 B leaf2, 5 D leaf0, 11
  D2 leaf2, 21/23 F1 leaf0/leaf2, 25/27 F2 leaf0/leaf2. All 29 dtrace9
  recon digests (Y/U/V) independently equal the committed decode-side raw
  region hashes (A, B, D, D2, E, E2, F1, F2; C/C2 frame-1 = A's TX_64X64
  leaf; C/C2 F2 skip leaves pred). `dtrace2..8` unchanged.
- Tests at `6f7fde0`: l19 28/28 / 82,607 (+15 oracle asserts = +12 B + 3 A;
  was 28 / 82,592; same 28 cases); l6 432/432 / 571,836 (counts unchanged);
  l7 110/110 / 108,250; l8 51/51 / 7,774; cli 10/10 / 281,462; full ctest
  21/21 @ 378.57 s (T; 382.52 s at `63f6f4f`). RED: B oracle 6,626 asserts /
  3 failed (leaf1 lumaDiff 512, uDiff 192; leaf3 lumaDiff 555); A oracle
  chosenCost `CHECK(96060958 == 90703390)` + lumaDiff 1,610. M1/M2/M3 kills
  as listed in the P4-3c section. Ten decode gates all exit 0 CONTENT 1:1
  (T); matrix PASS 39 FAIL 0 SKIP 0 (T; doc byte-identical); GATE diff 0.
- Docs-pass verification and discrepancies: committed blobs at `6f7fde0`
  and `9d4a288` hashed/measured (5 changed files old/new, expected_rdo
  old/new and 21 changed rows, artifacts/raws diff vs `63f6f4f`, matrix
  doc, design doc, file sizes/LF/nb, numstat + non-blank deltas, anchors
  against `git show 6f7fde0:<file>`). Live re-runs this pass: four decode
  gates `-InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64`
  (194/211/212/209-byte artifacts) all exit 0 CONTENT 1:1, libaom ==
  libdav1d. Not re-run: golden_rdo, full ctest, matrix, l19/full l6 from a
  `6f7fde0` build (worktree exes may be rebuilt for P4-6 F0 WIP; T =
  commit-message/Lead measured), other decode gates. Working tree at pass
  start was clean on tracked files at `6f7fde0` (only pre-existing untracked
  scratch); p3-m3k was concurrently starting P4-6 F0 in src/l20_api +
  tools/cli + src/l6_pipeline + src/l19_encoder - anchors are `git show
  6f7fde0:<file>` blobs. Discrepancies: (1) task brief "+49/-1 nb" and
  cumulative "+49": measured non-blank added 49 / deleted 1 (net +48; file
  5,112 -> 5,160 nb); cumulative added 3,714 counts added lines. (2) test
  file numstat +69/-2 lines; measured non-blank +67/-2 (596 -> 661 nb; 628
  -> 695 lines). (3) main_rdo.c 186,092 -> 186,093 B (+1 byte; 21/21 lines
  changed; LF/nb unchanged). (4) expected_rdo stays 672,983 B / 6,615 lines
  (21/21 lines changed; sha `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`
  -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`);
  brief's short sha `a1d5f09b...` matches. (5) design P4-3c +144 lines /
  +133 nb (numstat +144/-0; 168,484 -> 177,722 B; 2,154 -> 2,298 lines;
  1,981 -> 2,114 nb). (6) `6f7fde0` stat 5 files +304/-45; the 6 golden
  binaries are `- -` in numstat. (7) old dtrace9 case-0 values (96,060,958
  / 722,080 / `33a7bc95...`) in the P2-10b/P3-10 histories are superseded;
  old values stay as history. (8) the pre-existing ungated golden_mdcore
  observation (20 "una" rows 39,543,540 vs 441,492,212; replay checks only
  prc/nic0/mbd/essc and passes 432/432) is recorded as observation only. Lead's full ctest run at `6f7fde0` under the concurrent P4-6 build measured 383.69 s (author's clean run 378.57 s).

### P4 slice table at `8e85786`

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | 2026-12-18 04:22:55 -0500 | header parameterization + generic writers + mono arms | 490 | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | 2026-12-18 04:36:43 -0500 | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | 2026-12-18 04:48:18 -0500 | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | 2026-12-18 05:11:30 -0500 | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 | `golden_p4lvl` 52 rows / 2,462 B; `golden_p4hdr` 13 rows; +1 `.obu`; matrix 32 |
| P4-3 | `4d79008` | 2026-12-18 05:31:13 -0500 | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 | no golden rows; +5 `.obu` + 5 raws; matrix 37 |
| P4-3 tail | `fbd3866` | 2026-12-18 06:15:07 -0500 | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 | no golden rows; +2 `.obu` + 2 raws; matrix 39 |
| P4-3b slice 1 | `c1d6ca4` | 2026-12-18 06:29:29 -0500 | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 | no golden/artifact/CLI change; l7 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | 2026-12-18 06:57:22 -0500 | TX_MODE_SELECT header + full-RD carried-state emission for B; MD-predictor finding | 317 added / -41 deleted | six goldens diff 0; B 236 -> 209 B; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | 2026-12-18 07:11:08 -0500 | carried-state emission for D, D2, E, E2, F1, F2 | 35 added / -6 deleted | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); matrix 39; dtrace2..9 unmoved |
| P4-3b slice 4 | `63f6f4f` | 2026-12-18 07:27:00 -0500 | carried-state emission for A, C, C2 + G2 cmp 16/17 re-baseline (all 10 searched artifacts TX_MODE_SELECT) | 187 added / -51 deleted (net +136) | rdo 672,981 -> 672,983 B (rows 6518/6551); six goldens diff 0; A/C/C2 re-baselined (194/211/212 B; 3 raws); matrix 39; dtrace2..9 unmoved |
| P4-3c | `6f7fde0` | 2026-12-18 | full-RD recon parity with the decode-side recon (three md_core.cpp defects) + two oracle additions | 49 added / -1 deleted (net +48) | artifacts unchanged (29+17); dtrace9 21 rows; rdo sha `CC0AE101...` -> `a1d5f09b...`; matrix 39 |
| P4-6 F0 | `8e85786` | 2026-12-18 | 4-frame all-intra multi-frame session: l6 `RpsHeaderState`/`rpsHeaderState`; l8 `assembleFrameTu`; l19 `encodeF0FourFrame`; session `gop_size` 0/1 + flush/EOF; CLI N>1 multi-frame; `golden_p4rps` | 407 added (API files -80/-16 deleted; net +310); CLI tool +69 | new `golden_p4rps` 6 rows / 233 B sha `d553e50c...`; new F0 artifact 658 B + raw 24,576 B; 30 `.obu` + 18 raws (29+17 prior byte-identical); other six goldens diff 0; matrix 42 (A 22 / B 17 / C 3; A-22 + B-04 + B-05; doc 15,845 B); `-F0AllIntra 64` 12/12 CONTENT 1:1 |

Cumulative P4 non-test src added at `8e85786`: 4,121 nb = 3,714 + 407
(P4-6 F0 +407 added, API files -80/-16 deleted; CLI tool +69 more; tests
+473; generator +63 + 6 rows; tools +146; CMake +4). Design doc: 2,506
lines / 2,309 non-blank / 190,606 B at `8e85786` (+208 lines / +195 nb over
`6f7fde0`; P4 total design additions +792 lines / +732 nb). Docs-only
commits `014da79` (07:01:30), `5e4fab3` (07:26:58), `5817486` (Lead),
`9d4a288` (07:40:55), `75e6b4e` (P4-3c docs), `ab1a1b9` (08:15:51) sit
between code slices and are not build inputs.

### P4 measurement / count notes (anchored at `8e85786`)

- Commit stats `8e85786`: 23 files +1,441/-160 lines - design +208/-0,
  matrix doc +18/-14, new `expected_p4rps.txt` 6/0, `main_p4rps.c` 64/0,
  pd_driver.h 22/0, pd_driver.cpp 26/1, stream_writer.h 9/0,
  stream_writer.cpp 24/0, forced_inter_driver.h 20/0, forced_inter_driver.cpp
  120/0, av1_gpu_enc.cpp 165/80, av1_gpu_enc.h 34/16, cli_main.cpp 69/40,
  test_p4_6_rps.cpp 91/0, test_p4_1_header_config.cpp 98/0,
  test_forced_inter_driver.cpp 127/0, test_cli.cpp 183/2,
  verify_decode4.ps1 69/1, conformance_matrix.ps1 83/5,
  src/l6_pipeline/CMakeLists.txt 2/1, tools/golden_gen/CMakeLists.txt 3/0,
  and the two new golden binaries (`- -`).
- Non-test src +407 ADDED nb (pd_driver.h 20, pd_driver.cpp 25,
  stream_writer.h 8, stream_writer.cpp 23, forced_inter_driver.h 19,
  forced_inter_driver.cpp 116, av1_gpu_enc.cpp 162, av1_gpu_enc.h 34; net
  +310 after 80 + 16 deleted). Tools/cli +69 added nb (net +29 after -40).
  Tests +473 added nb (test_p4_6_rps 81, test_p4_1 96, test_forced 122,
  test_cli 174; test_cli -2 deleted). Generator +63 nb; tools +146 added nb
  (verify_decode4 66/-1, conformance_matrix 80/-5); CMake +4 added nb
  (2+2; -1 deleted). Measured file sizes: pd_driver.h 705/615/30,791 B;
  pd_driver.cpp 3,102/2,810/146,632 B; stream_writer.h 163/149/8,738 B;
  stream_writer.cpp 392/372/18,086 B; forced_inter_driver.h 376/358/25,173
  B; forced_inter_driver.cpp 1,806/1,699/90,970 B; av1_gpu_enc.cpp
  530/502/22,592 B; av1_gpu_enc.h 150/132/7,369 B; cli_main.cpp 367/347/
  14,992 B; test_p4_6_rps.cpp 91/81/3,365 B; test_p4_1_header_config.cpp
  1,099/1,072/46,730 B; test_forced_inter_driver.cpp 822/783/36,867 B;
  test_cli.cpp 1,099/1,051/49,949 B; verify_decode4.ps1 1,238/1,189/61,490
  B; conformance_matrix.ps1 460/440/28,598 B; main_p4rps.c 64/63/3,185 B;
  expected_p4rps.txt 6/6/233 B sha
  `D553E50C105D90AEDFD2CC54F08843F07630E6004EBD5549CE6F710903437DDF`.
- Goldens at `8e85786`: seven oracles diff 0 - GATE 442 / 920,805 B sha
  `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha `a1d5f09b...acd94885`;
  p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B;
  p4lvl 52 / 2,462 B; new p4rps 6 / 233 B sha `d553e50c...7dff`. New oracle
  rows: `sps 11 0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6 10 d9 00 00 00
  40`; 4 rows `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0` (f 0..3).
  `golden_p4rps` reproduces expected_p4rps byte-identically (T; not re-run
  at this docs pass).
- Artifacts at `8e85786`: 30 `.obu` + 18 raws. NEW `structural_f0_4frame.obu`
  658 B sha `ad6a430a6ac5497d3d126bdf7d2d17008ef7407e603c796b61718cfe25668915`
  (TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143) +
  `f0_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
  `e80e464293a7f5d149dedc9a996cd7fe86eab0b66a9476a41cf20e8c32ea3a39`.
  `git diff 6f7fde0 8e85786 -- src/l8_bitstream/tests/goldens` = those two
  binaries only; all 29 prior `.obu` + 17 prior raws byte-identical
  (A 194 B, B 209 B, C 211 B, C2 212 B, D 225 B, D2 261 B, E 962 B, E2 1,165
  B, F1 209 B, F2 307 B; 9 keyframes, forced `structural_inter_64*`,
  sps720p, grid artifacts, 176x144/1280x720); `expected_primitives.txt`
  untouched.
- Matrix at `8e85786`: `PASS 42 FAIL 0 SKIP 0` (A 22, B 17, C 3; Lead
  re-ran PASS 42 and doc not dirty after re-run; not re-run at this docs
  pass). Matrix doc 68 -> 72 lines (+4), 58 -> 62 nb (+4), 13,960 ->
  15,845 B (+1,885 B), sha `377D4ED3...DBDE4` -> `0D8EFDFC...` (+18/-14
  lines): A +A-22 `:35` (658 B, 4 frames); B +B-04 `:44` (658 B, 4 frames,
  artifact-identical) and +B-05 `:45` (738 B, 4 frames, IVF frameCount 4),
  inserted after B-03 so old B-04..B-15 -> B-06..B-17. Script 460 / 440 /
  28,598 B; verify_decode4 1,238 / 1,189 / 61,490 B.
- Decode at `8e85786`: `-F0AllIntra 64` libdav1d 4 frames = 24,576 B, 12/12
  planes CONTENT 1:1 ("F0 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all
  byte-exact"); libaom-av1 null decode exit 0 (A-22) and content decode
  24,576 B 0 differing; ffprobe `codec_name=av1` 64x64
  `nb_read_frames=4`; matrix B-04/B-05 libdav1d + libaom 24,576 B 0
  differing. `-F0` was renamed `-F0AllIntra` (PowerShell `$f0` case-
  insensitive collision).
- Tests at `8e85786` (T): l6 433/433 / 571,916 (+80); l8 53/53 / 7,823 (+2
  cases/+49); l19 29/29 / 107,953 (+1 case/+25,346); cli 12/12 / 307,431
  (+2/+25,969); l7 110/110 / 108,250 unchanged; full ctest 21/21 @ 379.07 s
  (T; author's clean run; Lead full run 382.22 s). RED: compile C2039/C3861 x2; l19
  `REQUIRE( readFileBytes(...) )` false (values REQUIRE( false ); 5 asserts
  4 passed / 1 failed); prior tree two-frame y4m exit 4 + C ABI second
  send). M1-M5 as listed in the P4-6 F0 section.
- Docs-pass verification and discrepancies: committed blobs at `8e85786`
  and `ab1a1b9` hashed/measured (23 changed files, design/matrix doc
  old/new, expected_p4rps rows, F0 artifact/raw hashes, prior-artifact diff
  vs `6f7fde0`, file sizes/LF/nb, numstat + non-blank deltas, anchors
  against `git show 8e85786:<file>`). Live re-runs this pass:
  `verify_decode4 -F0AllIntra 64` (exit 0 CONTENT 1:1, libaom == libdav1d),
  `cite_check`, table audit. Not re-run: full ctest (T 21/21 @ 379.07 s),
  matrix (T PASS 42), l6/l8/l19/cli/l7 exes from an `8e85786` build
  (T/Lead measured; p3-m3k concurrently starting F1 low-delay P), golden
  generators (T; new p4rps byte-identical), other decode gates. Working tree
  at pass start was clean on tracked files at `8e85786` (only pre-existing
  untracked scratch); later dirty from Lead docs + F1 WIP is not ours.
  Discrepancies: (1) commit stat 23 files +1,441/-160; non-test src +407 is
  ADDED nb, with net +310 (API files delete 80 + 16 non-blank); cumulative
  4,121 counts added lines (3,714 + 407); CLI tool +69 more. (2) tests +473
  added nb across 4 files (test_p4_6_rps 81, test_p4_1 96,
  test_forced_inter_driver 122, test_cli 174/-2; numstat 91, 98, 127,
  183/-2); test_cli.cpp is 1,099 / 1,051 / 49,949 B. (3) design P4-6 F0
  delta +208 lines / +195 nb (numstat +208/-0; 2,298 -> 2,506 lines;
  2,114 -> 2,309 nb; 177,722 -> 190,606 B; brief says "207 lines" -
  measured 208 LF added, 13 of them blank). (4) matrix doc +18/-14 lines,
  68 -> 72 LF, 13,960 -> 15,845 B, sha `377D4ED3...` -> `0D8EFDFC...`; old
  B-04..B-15 renumber B-06..B-17. (5) `verify_decode4.ps1` +66 nb (numstat
  +69/-1) and `conformance_matrix.ps1` +80 nb (numstat +83/-5); tools +146.
  (6) CMake +4 added nb (src/l6_pipeline CMakeLists 2/1; tools/golden_gen
  CMakeLists 3 lines/2 nb). (7) `expected_p4rps.txt` 6 lines / 233 B (1
  `sps`, 1 `fhdr`, 4 `rps` rows; ASCII+LF). (8) `-F0AllIntra 64` is the
  current parameter name (`-F0` collides with `$f0` in PowerShell). (9) old
  `golden_mdcore` 20 "una" rows observation remains pre-existing, ungated,
  unchanged. (10) HEAD at pass end may advance or the tree may turn dirty
  from F1 (task-74) + Lead docs edits; anchors are `git show 8e85786:<file>`
  blobs.

## GPU runtime (l2_gpurt), infrastructure, and fixtures

- l2_gpurt (NVRTC JIT + driver API): **policy** (our infrastructure; no SVT
  counterpart).
- l0_core (Sample, BlockSize) and l1_pixels (pixels::Plane strided buffer):
  **policy** - infrastructure with no SVT symbol to trace (they exist so the
  layers above can hold SVT-shaped data; the data layout they carry is
  defined by the SVT calls listed above).
- Test/golden fixtures (ramp frames, (11+7i)%251-style edge arrays, corner
  fill 7/127/128 regimes): **policy** - fixtures are ours; the code under
  test is SVT's.
- `svtd_gather_above` / frame drivers in tools/golden_gen/composition.c:
  **adapted** - documented specializations of the SVT composition with the
  get_filt_type shim; the D2 decision inside them mirrors the host policy.

## Known deviations (named, per the standing rule)

1. ADST at TX_64X64: not ported and not signalable - av1_txfm_type_ls[4] =
   {DCT64, INVALID, INVALID, IDENTITY64} (inv_transforms.h:196). The
   IDENTITY64 column is parked. No fadst64/iadst64 exist in this tree.
2. get_filt_type: shimmed (generator-controlled global) - flagged inline in
   svt_gen.c and mirrored by NeighborContext in the port.
3. GPU kernels are thread-mapped re-expressions of the exact host
   arithmetic (adapted), not verbatim C - their bit-exactness is enforced
   by tests against the host paths, and the host paths are gate-enforced
   against the verbatim generator.
4. The composite bench/GPU frame loops run host decisions + per-block
   launches (structure ours); this is a measurement-harness shape, not a
   port of SVT's schedule.
5. D1 monochrome patch (BSF3): the pinned SVT OBU writer is
   hardcoded non-mono; the generator applies three court-ratified spans
   (entropy_coding.c:2689 const 0 -> 1; :2706-2710 the commented spec
   mono branch live; :2385-2386 the U/V quantization delta writes
   skipped - the spec's num_planes guard the pinned writer lacks,
   decodeframe.c:5121-5122). Decoder-confirmed: libdav1d/ffprobe read
   the stream back as gray.
6. THE COUPLING (BSF4-fix): SVT sets ec_writer.allow_update_cdf =
   !disable_cdf_update (ec_process.c:101). Both l6 emission sites hardcode
   allow_update_cdf = 1, correct ONLY because the ratified config
   carries disable_cdf_update = 0 (SVT keyframe default,
   resource_coordination_process.c:360); any future disable_cdf_update
   = 1 config must flip the emission with it, or the stream is
   unspecifiable (the writer adapts CDFs a conformant decoder will not
   replay). Found by the decoder (libdav1d AVERROR_INVALIDDATA), fixed
   as an invariant.
7. l7 `AomReader` struct shape: {ec, allow_update_cdf} (aom-upstream
   shape) vs the vendored bitreader.h aom_reader = {buffer, buffer_end,
   ec, allow_update_cdf} - the buffer-ownership glue is unported
   (harmless in l7's self-consistent use). Found by the TD2 gate harness
   (casting one onto the other crashed 0xC0000005); the harness now
   exchanges bytes/values only (l7_ctx_shim.cpp extern-C shims).
8. `od_ec_dec_bits_` (entdec.h:64) is DECLARED in the pinned tree with
   NO definition anywhere in it (grep-verified) - raw-bits decode is
   unported, not needed by the intra symbol subset.
9. TS1 token-tables deviation - RESOLVED 2026-09-21 (TD5b): the writer
   emitted the default (idx-0) coefficient CDF bucket for every frame
   regardless of base_q_idx. The spec's init_coeff_cdfs
   (07.bitstream.semantics.md:1800-1820; the verbatim get_q_ctx,
   cabac_context_model.c:1907-1918) mandates the bucket by base_q_idx
   (q100 -> idx 2). Named the q100 tile-divergence root cause by the
   TD4 spec arm + the real-dav1d row exhibit (aom token_cdfs.h:861),
   ratified by the court, fixed in TD5a (generator) and TD5b (the l7
   mirror); the TD0 ladder flipped to 7/7 byte-exact and the 47-byte
   artifact decodes content-1:1 (byte-diffs 0/1024).
10. FS-series generator-drive self-consistency traps - both caught by
    the l6 bit-exactness tests, both fixed:
    (a) FS3 (11a0e7e): svtd_fs2_drive omitted the angle-delta symbol
    after a directional kf mode at bsize >= 8x8; its read twin omitted
    it too, so the drive's rt=1 was self-consistent with its own
    omission - the l6 emission (writeKfLumaMode emits the delta,
    entropy_coding.c:1030-1037) diverged on the fs28/fs232/fs264 bytes
    and the regenerated gate exposed it.
    (b) FS5b (a853ac9): the new S==16 drive branch fell through the
    fwd/quant/recon switches into the 4x4 machinery (svtd_fwd2d4x4 etc.
    on a 256-entry block); the fs216 lines were self-consistent (rt 15 1)
    but wrong - the l6 hand-rolled walk diverged at the token chain
    (24 bytes vs 6) and the bit-exactness test caught it.
11. FS5c 4x4-frame structure (687625f): the decoders align frame dims
    to 8 pixels (aligned_width = ALIGN_POWER_OF_TWO(w, 3)), so a 4x4
    frame has a 2x2 mi grid and the 8x8 node READS a 4-symbol partition
    symbol (partition_plane_context bsl=0, the fresh ctx-0 row
    {19132, 25510, 30392}; dav1d 1.5.4 trace-verified). A 4x4 TU exists
    only as a partition leaf; the d4 artifact codes the 8x8 frame as
    [part@8 SPLIT][4x 4x4-TU leaf walks]. A single-4x4-TU tile desyncs
    the real decoder at its first symbol.
12. FS5d (OPEN, named follow-up): the Auto64x64Q carries two domains -
    the legacy (non-emission) callers keep the 4096-wide facade (the
    GPU twin quant_dequant_64x64 is a 4096-position kernel), the
    emission case runs the vendored compacted 1024-position token
    domain. Unification = a 1024-position GPU kernel + bench work;
    for the fs264 fixture the two domains' recons coincide (the
    outer-ring coefficients quantize to 0 at q100).
13. a4c6 mutation equivalence (M3a/M3b, `791343c`): in the 2x2 a4c
    fixture the generator-side probes that hardcode luma `dc_sign_ctx`
    0 (M3a) or chroma `dc_sign_ctx` 0 (M3b) are observationally
    equivalent to the derived contexts (gate diff 0) - no nonzero-eob
    luma TU has a nonzero DC, and no chroma DC-sign symbol is coded
    (the only leaf with a nonzero derived chroma cell, BR U ctx 1 from
    BL U's DC -1, has eob 0). M3c (chroma `txb_skip_ctx` hardcoded 7)
    fails as expected (NA-derived ctx 8 at leaf 1). The derivations
    stay covered at the l7 unit level (a4c3); the a4c fixture does not
    discriminate the DC-sign rows. This is a fixture-coverage limit,
    not a known arithmetic divergence.
14. P2-12 multi-reference/compound scope (CLOSED for the P2-12c/d/c2
    follow-ups; named residuals stay open): artifact C's decoded block is
    still COMPOUND_AVERAGE (group 0); artifact C2 (P2-12d `fe87e45`) is the
    decoded masked-compound block - group-1 symbols `comp_group_idx = 1` +
    diffwtd mask literal at 64x64, no compound_type/wedge symbol
    (`is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` false).
    `pick_interinter_mask`'s DIFFWTD arm now has a compiled-SVT G2 row
    (`pi_seg` 10 rows, P2-12c2 `c19fbc4`); the WEDGE arm
    (`pick_interinter_wedge` -> `pick_wedge`) still has none (named blocker:
    precomputed wedge-mask family inter_prediction.c:1525-2223 ~700 lines +
    init + shim surgery) and is pinned by the l17 fixed-sign transcription
    test + l7 writer tests / G2 `cmp` rows 12-15 (32x32/8x8). `cmp` 16 and
    `cmp` 17 are both hybrid (candidate list + lumaFastDist from the port
    driver; costs/rates compiled-SVT). `performMdReferencePruning` is not
    wired/exercised; `svt_aom_calc_pred_masked_compound` is not a separate
    port (`prepareMaskedCompound` does the equivalent). Reference-border
    contract unchanged (8 px); both inter frames single 64x64 leaves;
    8-bit 4:2:0 only; no C ABI/CLI/y4m/IVF and no full RD.
15. UNIDIR_COMP_REFS defect (RESOLVED in P2-12c `440d4ce`): at `6257c43`,
    `src/l16_rdo/rate_est.h:226` and `tools/golden_gen/rdo_shims.h:334`
    defined `UNIDIR_COMP_REFS` as 2 while the pinned reference
    `definitions.h:1400/:1409` sets `BWDREF_ALTREF_FRAMES = 3`, so
    `UNIDIR_COMP_REFS = 4`; the `[UNIDIR_COMP_REFS - 1]` dimensions of
    `uni_comp_ref_cdf` / `uni_comp_ref_fac_bits` were `[][1]` vs `[][3]`,
    aliasing `comp_ref` columns. `440d4ce` set both constants to 4 and
    re-baselined 567 existing G2 rows (first changed 1-based line 5,125
    `sr_inter_swi`) + appended 32 Section 16 rows. Artifact C/C2 use only
    the BIDIR pair {LAST, BWDREF} (comp type 8); no artifact moved.
16. l18 `cdfavg.h` UNIDIR defect (FLAGGED at `440d4ce`, NOT FIXED at
    `556f43b`; RESOLVED in P2-12e `092d933`): at `556f43b`,
    `src/l18_picmgmt/cdfavg.h:62` defined `UNIDIR_COMP_REFS = 9` and
    `uni_comp_ref_cdf` at `:165` was `[3][8][3]` vs reference `[3][3][3]`;
    l18 `avg_cdf_symbols` averaged 8 columns of which 5 were never
    CDF-filled. `TOTAL_UNIDIR_COMP_REFS = 9` was conflated with
    `UNIDIR_COMP_REFS = 4`. l7 `inter_symbols.h:122` already had 4; l18 is
    coverage-only (no encode-loop caller) so no artifact or golden row was
    affected. P2-12e (`092d933`, following `556f43b`) set `cdfavg.h:62`
    9 -> 4 (`:166` `[3][3][3]`; 144 -> 54 B, 72 -> 27 elements) and added
    the `test_encdec.cpp` dimension pin (RED 9 == 4 / 9 == 4 / 144 == 54;
    `touchedCount` 8084 == 8129; GREEN l18 151/151 cases / 1,411,203
    assertions; full ctest 20/20 @ 376.90 s; GATE/`expected_rdo`/
    `expected_p2search`/15 `.obu` unchanged).
17. P2-12c2 count discrepancy (measured, OPEN at `c19fbc4`; CLOSED at
    `3c74270`): l17 source has 199 `TEST_CASE`s at `c19fbc4` (198 +
    `test_p2_12c_mask_golden.cpp`'s one case; the new case holds 152
    assertions), but the `c19fbc4` message reports `198/198 / 165,666` and
    the live `build/src/l17_inter/Release/av1_l17_inter_tests.exe` at that
    time reproduces that only because it was linked without the new file
    (its generated vcxproj omits it; the `.obj` exists at 16:25:49). Derived
    expected GREEN: 199 / 165,818. CLOSED at `3c74270` (P2-13a, after
    reconfigure): l17 reports 199/199 / 165,818 and l6 reports 376/376 /
    553,351, both re-run live at this docs pass; no separate fix commit was
    needed.
18. P2-13a OBMC-only scope and the P2-13b warped gap (P2-13a state, kept as
    history; warped gap CLOSED by P2-13b `2fe6b64`): the
    decoded artifact D exercises OBMC only - single-reference LAST, 8-bit
    4:2:0, EIGHTTAP_REGULAR, non-compound; the OBMC fast-cost prediction is
    the luma precompute path (`mdsDoChroma 0`) while emission uses the full
    mask; the reference border for this cell is 16 px (8 px insufficient:
    BR MV x = 72 reaches 9 px, 8-tap reaches 13 px). WARPED was NOT landed
    at `3c74270`: l8 header/SPS primitives are in and pinned (SPS
    enable_warped_motion bit 55; 89-bit / 12-byte allow=1 header), and
    `InterDecisionInput.enableWarped` only sets the frame-header
    `allow_warped_motion` flag; `wmEnabled`/`wmUseForMvp`/`allowWarpedMotion`
    stayed off, `initWmSamples`/`wmParamsBridge`/`wmMotionRefinement` were not
    called, the 3-way `motion_mode_cdf` emission, warped prediction and a
    warped artifact/decode gate were unwired; with `enableWarped = 1` the
    decision still chose SIMPLE/OBMC only. CLOSED at `2fe6b64` (P2-13b):
    `wm_level 1` controls, `initWmSamples`, real P2-8 wm refinement/bridge,
    WARPED candidate injection/refinement, the 3-symbol `motion_mode_cdf`
    emission (TR WARPED, BL WARPED, BR OBMC in artifact D2), WARPED
    prediction in the l19 adapter and artifact D2 + `-InterSearchW 64` are
    landed; `l8` was already ready (the allow=1 89-bit / 12-byte header is
    unchanged from P2-13a).
19. P2-13b/P2-14a scope and named limitations: P2-13b warped cell is
    single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound; TR (1
    sample) and BL/BR (2/3 samples) carry the reference np=1
    `find_affine_int` regularization; wm projection parameters are the
    decided ones carried on `ClBlk` (decoder re-derives the same model from
    decoded neighbour MVs: verified 1:1); the 64x64 single-leaf cell has no
    neighbours -> WARPED not injected there (ov 0). P2-14a implements
    gm_level 4 / MV_8x8 correspondence only (CORNERS needs the unported fast9
    detector `third_party/SVT-AV1/third_party/fastfeat/fast_9.c`; other MV_*
    levels not wired);
    single 64x64 cell, single-ref LAST, 8-bit 4:2:0, non-compound,
    motion-mode header flags off; GLOBALMV is chosen at TL only (TR/BL/BR
    NEARESTMV at the same global MV dominates GLOBALMV on the zeromv
    symbol); GLOBALMV with a nontranslational (ROTZOOM/AFFINE) model goes
    through the new shear gate in `predictInjected` (`inter_decision.cpp:879-884`)
    but is not exercised by artifact E (translation fixture; ROTZOOM/AFFINE
    GLOBALMV decode remains P2-14b); the 12,288 B raw is the first 2-frame
    recon raw rather than the 6,144 B frame-1-only shape; the hash keyframe
    tile is large (key OBU payload 906 B; TU 1,630 B); the GM estimator lives
    in l6 (not l5) because it consumes l17 ransac/warpError/gmGetParamsCost.
    Combined warped + non-identity GM is not exercised: the emitter hardcodes
    `writeMotionMode`'s `gm_type_rf0` to identity (`inter_emission.cpp:547`)
    while the decision fast cost reads the real `fl.gm_type_rf0`
    (`inter_decision.cpp:1816`); D2 has GM identity and E has motion-mode
    flags off. Still no C ABI/CLI/y4m/IVF and no full RD; the committed set
    is 18 `.obu` + 7 recon raws (18 decode gates).
20. P2-13b/P2-14a count and comment discrepancies (recorded; the docs use
    the measured rows): the `2fe6b64` message says "Compiled-SVT and port
    costs match for all 26 candidates" and the `b19692f` message says "all 11
    candidates"; the `dtrace4` rows carry nc 2/6/6/6 = 20 candidates and the
    `dtrace5` rows nc 3/2/2/2 = 9 candidates, and both messages' own cost
    lists cover 20 and 9 values respectively (20 = 2+6+6+6; 9 = 3+2+2+2).
    `main_rdo.c:2238-2240`'s comment says `(-32,-32)` for the artifact-E
    GLOBALMV/NEARESTMV MVs; the rows and the l19 oracle are `(-32,-16)`
    (packed -983072). Artifact D2's inter OBU payload starts at file offset
    170 (header byte 5 at 175 = 0x47; SPS payload byte 6 at offset 10 =
    0x99); artifact E's inter OBU payload starts at offset 927 (GM header
    bytes 927..940 are base `30 E0 20 00 00 43 64 00 00 00` + `DD FD F0 00`;
    SPS payload byte 6 at offset 10 = 0x98). Next: P2-14b
    (ROTZOOM/AFFINE GLOBALMV prediction + decode; GLOBAL_GLOBALMV/compound),
    P2-15 artifact F (inter-intra + IFS; may carry wedge-mask extraction/G2
    row), P2-16 close.
21. P2-14b scope, root cause and named limitations: the P2-14a unexercised
    shear gate was caused by the ported l17 `gmGetParamsCost`
    (`l17_inter_cost.cpp:133`) using a fake entropy formula and wrong
    alpha/translation shift model (n=4096); it over-costed ROTZOOM 4x
    (124,928 vs 31,232), so `global_me`'s skip-identity gate rejected
    ROTZOOM and the 6-degree rotated hash fixture fell back to translation.
    The P2-14b fix is a verbatim reference transcription
    (`entropy_coding.c:2841-2994`, `global_me_cost.c:24-69`,
    `global_me.c:305-318`; `upscaleWmParams` clamp factor 16 -> 1<<10); RED
    `test_p2_14b_gm_cost.cpp:54-57` ROTZOOM 124928 == 31232 / AFFINE 187392
    == 40960 / TRANSLATION 47104 == 8192 (2 cases | 1 passed | 1 failed);
    GREEN 31,232 / 40,960 / 8,192 / 0 (l17 201/201 / 165,833). The l8
    `bsf3FrameObuV3WithParams` header-probe `scrub` was 16 bytes and the
    19-byte ROTZOOM V6 header overflowed it (E2 driver crashed 0xC0000409);
    it is now 256 bytes (`bitstream.cpp:671`) and `test_bitstream.cpp:1427`
    pins the 19-byte header + 50-byte TU (l8 42/42 / 7,169). l19
    `inter_prediction_adapter.cpp:74-83` predicts nontranslational GLOBALMV
    through the l17 warp path; `encodeSearchedInterGmRotFrame` builds E2;
    `-InterSearchG2 64` decodes 12,288 B / 2 frames / 6/6 planes 1:1 under
    ffmpeg 8.0.1 (libaom 0/12,288). Deviations: ROTZOOM only non-translation
    model exercised end to end; AFFINE and the gm_level 5 / CORNERS / fast9
    correspondence modes not wired; GLOBALMV + ROTZOOM only,
    GLOBAL_GLOBALMV / compound / inter-intra later; single-ref LAST, 8-bit
    4:2:0, EIGHTTAP_REGULAR (IFS off), 64x64 q100, one tile; the P2-14a
    `gm_type_rf0 = IDENTITY` limitation stands (E2 motion-mode switchable 0,
    so the symbol is never written); the E2 GM header is V6-only. Still no
    C ABI/CLI/y4m/IVF and no full RD; the committed set is 19 `.obu` +
    8 recon raws (19 decode gates). Next: P2-15 artifact F (inter-intra +
    IFS; may carry wedge-mask extraction/G2 row), P2-16 close.
22. P2-14b measured discrepancies/notes: `bitstream.cpp:669`'s comment
    says "the E2 ROTZOOM header is 22 bytes -> 176 bits"; the measured
    header (l8 test `test_bitstream.cpp:1439-1440` and E2 artifact bytes
    927..945) is 19 bytes / 152 bits (88-bit V6 base + ROTZOOM type +
    alpha2/alpha3 subexpfin + two translation terms). The 256-byte `scrub`
    still covers the worst-case 8-ref GM header per the same comment
    (~127 bytes). `main_rdo.c` at `47a36bb` is 159,894 B / 3,049 lines
    (2,918 -> 3,049, +131; measured), and the E2 decoder first-difference
    offsets in the commit message are raw offsets (6,144 = start of F1).
    The l17 `test_p2_14b_gm_cost.cpp` ROTZOOM fixture
    (-192512,197632,65478,6968,-6968,65478) differs from E2's field model
    (-221184,228352,65418,6908,-6908,65418); both are named in the tables.
23. P2-15a scope, evidence and named limitations (`51e0ab7`): IFS is landed
    for the single-reference LAST 2x2-of-32x32 8-bit 4:2:0 cell with
    `enable_dual_filter = 0`; one filter symbol per leaf (dir 0) and the
    single-direction filter sets {0,0},{1,1},{2,2} of
    `interpolation_filter_search`; the 9-set dual-filter arm is implemented
    in l17 but not exercised by any artifact and the dtrace7 rows keep dual
    off. The frame-header `interpolationFilter` is plumbed as a value; only
    0 (all pre-P2-15 cells) and 4 SWITCHABLE (F1) are emitted. The dtrace7
    IFS rate uses the REAL `switchable_interp_fac_bits` table (captured
    before `dt_init_default_tables`' sentinel 777 and restored for these
    rows, then re-poisoned). F1 keeps `enable_interintra_compound = 0`; the
    inter-intra SPS/header bits are landed and pinned by the l8 test only.
    The F1 fixture's BL/BR NEARESTMV candidates read the flat CS4 region and
    select REGULAR/SHARP; all four chosen leaves select SMOOTH/SMOOTH
    (65537). Two missing surfaces were found by the first probe (SIGSEGV in
    `svt_aom_inter_fast_cost`) and landed in the same commit: the 8-bit
    `y_dequant_qtx` rows (`prepareDecisionState` from
    `l15_rc::dcQuantQtx`/`acQuantQtx`; l17 `modelRdForSb` reads
    `[baseQIdx][1]`) and `InterCtxXd.mi` = the current cell slot
    `&l16Grid[miRow*16+miCol]` (`svt_aom_get_pred_context_switchable_interp`
    indexes `mi[-1]`/`mi[-miStride]`). The l8 test has no separate compile
    RED (API + measured-bytes test written together); the RED evidence is
    the l6 first-probe SIGSEGV and the l19 test-first compile
    C2039/C3861. Mutation numbering in the commit message skips M5 (M1-M4,
    M6-M8 are named and all killed). Still no C ABI/CLI/y4m/IVF and no full
    RD; the committed set after F1 is 20 `.obu` + 9 recon raws (20 decode
    gates: 9 geometry/color + 11 inter).
24. P2-15b inter-intra bsize correction and blueprint (NOT landed at
    `51e0ab7`): the earlier brief assumed inter-intra could be signalled on
    a 64x64 leaf. That is wrong. Reference
    `svt_aom_is_interintra_allowed` (`entropy_coding.c:4923-4928`) requires
    `svt_aom_is_interintra_allowed_bsize` = `bsize >= BLOCK_8X8 && bsize <=
    BLOCK_32X32` (`mode_decision.h:142-147`; ported twin
    `isInterIntraAllowedBsize` at `src/l16_rdo/rate_est.cpp:1033-1035`);
    `getIiMask(BLOCK_64X64, 0) == nullptr` is pinned at
    `src/l17_inter/tests/test_enc_prediction.cpp:1189`; `intrapred_buf` is
    `INTERINTRA_MODES x 32*32` per mode (`md_process.c:366`). F2 must
    therefore be a top-left 32x32 leaf. `is_interintra_wedge_used(
    BLOCK_32X32)` is true (`wedge_params_lookup[BLOCK_32X32].bits = 4`,
    `inter_prediction.c:2011`), so a non-wedge 32x32 inter-intra block
    still emits the `wedge_interintra` flag (value 0); only the wedge
    mask/index path is avoidable. Named remaining gaps: the wedge-arm G2
    row and the wedge mask family (the `svt_aom_is_interintra_wedge_used`
    predicate is already extracted, the ~700-line mask family is not). The
    blueprint for the next push: l7 3 default CDFs (`default_interintra_cdf`,
    `default_interintra_mode_cdf`, `default_wedge_interintra_cdf`; already
    in `svt_rdo_gen.c:3894-3915` and copied into `g_fc` at
    `main_rdo.c:1669-1671`) + `writeInterIntraBlock` mirroring
    `entropy_coding.c:5241-5269`, inserted after the MV suffix and before
    the motion-mode block; l6 `InterDecisionInput.enableInterintra`, ii
    injection/prediction (`initIiMasks()`, `intrapredBuf` 128,
    `combineInterintra` from l17, not a hand blend), top-left-only
    `iiEnabled`, emission; l19 adapter `combineInterintra`; `dtrace8` rows;
    artifact `structural_inter_search64_interintra.obu` +
    `inter_search64_interintra_recon.raw`; `-InterSearchII 64`. The SPS
    `enable_interintra_compound` and frame-header plumbing already landed in
    P2-15a.
25. P2-15b scope, evidence and named limitations (`e75d75b`): inter-intra is
    wired for the top-left 32x32 leaf of the 2x2 grid only (artifact-F2
    cell); TR/BL/BR inter-intra needs current-frame reconstructed neighbour
    arrays the l6 decision state does not carry, so those leaves have no II
    candidates and emit session flag 0. Non-wedge only (`wedgeModeSq/Nsq =
    0`, `use_wedge_interintra = 0`); the wedge mask family
    (`inter_prediction.c` wedge masks, ~700 lines) and the wedge-arm G2 row
    remain the named P2-15b gaps (F2 emits the `wedge_interintra` flag 0 and
    the `wedge_idx` writer path is covered by l7 tests only). The l6/l19
    top-left intra predictors deliberately deviate from the briefed constant
    128: `fillIiIntraBuffers` / `fillTopLeftIntra` use the exact AV1
    unavailable-edge defaults (DC 128 / V 127 / H 129 / SMOOTH from above 127
    / left 129 / corner 128; `enc_intra_prediction.c:86-225`, AV1 spec
    7.11.2.2) because constant 128 is exact only for DC; the emitted cell
    selects DC, where both agree, and non-DC modes are exact at the origin
    only (any future off-origin II block needs real neighbour arrays). II
    injection runs for the two simple-translation candidates of the TL leaf
    (NEARESTMV and NEWMV); the blended fixture source makes the NEWMV II twin
    win; the wedge/NEWMV-pred variants and an IFS+II combined header are not
    exercised. Single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, 64x64 one
    tile; the II candidate's inter part uses the plain single-ref prediction;
    no hbd arm. TR's chosen NEWMV (36,-6) predicts from the TL MV (26,-4);
    BL/BR choose the inherited NEARESTMV (26,-4); the BL/BR NEWMV candidates
    (16,-28) lose. Evidence: l7 compile RED (C3861/C2039) + l19 artifact-missing
    RED (`REQUIRE(readFileBytes(...))` false before generation); the l6
    dtrace8 replay and the l19 artifact test pass on first build after
    generation and are proven discriminating by M3 and M1/M2/M4. Counts:
    l7 103/103 / 97,676; l6 386/386 / 555,030; l8 43/43 / 7,246; l17 201/201 /
    165,833; l19 28/28 / 84,027; ctest 20/20 @ 373.69 s; artifact F2 333 B +
    raw 12,288 B; 4 `dtrace8` rows / 10 candidates; `expected_rdo` 665,380 B
    / 6,586 lines; GATE 442 / 920,805 B and `expected_p2search` 665 / 60,034
    B unchanged; 21 `.obu` + 10 raws.
26. P2 close measurements and handoff (`cd0e086` .. `e75d75b`, 56 commits;
    2026-12-17): `src/` +26,227 / -228 lines across 119 files; non-test
    `src/` +12,370 / -199 lines across 61 files by layer: l6_pipeline 4,601,
    l16_rdo 2,620, l19_encoder 2,214, l5_motion 1,239, l17_inter 1,096,
    l8_bitstream 304, l7_entropy 294, l18_picmgmt 2; tests `src/` +13,857 /
    -29 lines across 58 files; `expected_rdo.txt` 371,537 -> 665,380 B /
    5,111 -> 6,586 lines; `expected_p2search.txt` 60,034 B / 665 rows
    unchanged through P2; 21 `.obu` + 10 recon raws; 21 decode gates (9
    keyframe/geometry-color + 12 inter); ctest 20/20 passed, 0 failed, 373.69 s
    at `e75d75b`. The P2 reference-port design estimate was a floor of about
    4,100 nb (band 4,000-4,400; itemization estimate for reference bodies);
    the measured non-test `src/` addition is 12,370 lines and includes
    wiring, adapters, headers, comments and test fixtures, so the two
    numbers measure different things: not a coverage-rubric nb count, and no
    ledger move is claimed. P2-16 close is the Lead's close record + roadmap
    update (`docs/p2_close_2026-12-17.md`, not a code commit); P2-15b is the
    last code slice. Remaining gaps handed forward: wedge mask family +
    WEDGE-arm G2 row; AFFINE GLOBALMV; gm_level 5 / CORNERS / fast9;
    dual-filter IFS 9-set; hbd (10/12-bit); inter-intra at TR/BL/BR;
    multi-tile; lossless cells; MVs beyond the 16-px edge extension;
    `performMdReferencePruning`; combined WARPED + non-identity GM
    (`gm_type_rf0 = IDENTITY` hardcoded in emission, D2/E unaffected). Still
    no C ABI/CLI/y4m/IVF and no full RD. Next: P3 full RD (full-RD decision
    loop + rate-control integration; see `docs/p2_close_2026-12-17.md`
    section 6 and `docs/production_program_2026-12-17.md`); then P4/P5
    stream/filters and CLI/C ABI.
27. P3 design + P3-1 scope, evidence and named limitations (`8d7a217` +
    `6bbd2f3`, 2026-12-17): `docs/p3_full_rd_design_2026-12-17.md` (380
    lines at `8d7a217`; 419 lines / 37,700 B at `8ffa80f`) recorded the
    measured unported-A4 inventory at `e75d75b`: 8,097 nb P3/P4 portable
    remainder (with 1,432 nb P2-landed and the 90 nb inter rate block =
    9,619 nb total measured A4 surface), rd_cost.c live unported 405 nb
    (the gap's 766 omitted 135 nb of bodies: `svt_aom_txb_estimate_coeff_bits`
    85, `cost_selected_tx_size` 21, `svt_aom_tx_size_bits` 29), six
    corrections to the brief, the P3-1..P3-10 plan and the P3-10
    switch-over/re-baseline plan. P3-1 (`6bbd2f3`) landed
    `src/l16_rdo/rd_cost.{h,cpp}` (7 functions, 278 nb) and fixed the two
    latent W25 TX-domain defects: (1) `rate_est.h` carried MAX_TX_CATS 3 /
    TXFM_PARTITION_CONTEXTS 15 (TX_SIZES miscounted as 4; reference
    `definitions.h:975/:407/:1353` has TX_SIZES 5, MAX_TX_CATS 4,
    TXFM_PARTITION_CONTEXTS 21) and `txfmPartitionContext` used
    `(19 - 1 - max) * 2` instead of `(L16_TX_SIZES - 1 - max) * 2`;
    (2) `txsizeToBsize` was the identity `{0..18}` instead of the reference
    `txsize_to_bsize` map `{0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}`
    (`inv_transforms.h:364-384`), so `txfmPartitionUpdate` wrote wrong
    `mi_size_wide/high` at every 8x8/16x16/non-square shape. P2 never
    called these helpers, so both defects were latent. The oracle is the
    separate `golden_p3rd` tool (`expected_p3rd.txt` 59 rows / 9,981 B
    sha256 `341C8623...258D9DE8` at `6bbd2f3`); G2's `rdo_shims.h` keeps the
    reduced 4/3/15 domain and `test_rdo_golden.cpp` its legacy 3/15 fill /
    27/30-value checkSpan, so `expected_rdo` stays 665,380 B / 6,586 lines.
    `inter_rate_bridge.cpp` fills the new `tx_size_cdf[3]` /
    `txfm_partition_cdf[15..20]` rows with uniform placeholders (l7 owns
    no default tx-size / txfm-partition CDF tables yet; real defaults +
    `allowUpdateCdf` are the P3-7 follow-up); lossless gates fold false
    (`CONFIG_ENABLE_LOSSLESS 0`); internal carrier structs until the P3-10
    switch-over; `svt_p3rd_gen.c` LF-only. Evidence: RED
    `test_p3_1_full_cost.cpp(22,10): error C1083: 'rd_cost.h'`; GREEN P3-1
    7/7 / 8,338 (8,339 at `8ffa80f` after the P3-2 row-count bump),
    l16_rdo 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11 mutations
    killed; GATE 442 / 920,805 B, `expected_p2search` 665 / 60,034 B and
    21 `.obu` + 10 raws unchanged.
28. P3-2 scope, evidence and named limitations (`8ffa80f`, 2026-12-17):
    `src/l6_pipeline/rd_dist.{h,cpp}` ports
    `calc_scr_to_recon_dist_per_quadrant` (`product_coding_loop.c:7980-8033`,
    50 nb) over the landed `picops::spatialFullDistortion`:
    `pipeline::calcScrToReconDistPerQuadrant` over `QuadDistInput`; four
    quadrants in `c + (r << 1)` order; `quadrant_size = sq_size >> 1`;
    chroma added only when `has_uv && uv_mode <= CHROMA_MODE_1 &&
    quadrant_size > 4`. Oracle: `golden_p3rd` Section 5 `rd_quad` 12 rows
    (fixed 96x96/48x48 stride fixture; sq 4/8/16/32/64 + rect 8x16, has_uv
    0/1, uv_mode 0/1/2, offset origins); `svt_p3rd_gen.c` 739 -> 816 lines
    / 31,435 -> 35,453 B LF-only; `expected_p3rd.txt` 59 -> 71 rows /
    9,981 -> 10,701 B sha256 `F54316AA...52488930`; the 16-bit kernel arm
    is a declared stub under the port's current 8-bit fold. HBD wording
    corrected in the P3-2b/P3-3 pass: the fold is a PORT choice, not a
    reference pin - the reference non-RTC default has `HIGH_BIT_DEPTH = 1`
    (`EbConfigMacros.h`) and the 10/12-bit qtx tables + HBD bodies are live
    there; HBD/lossless stay P4-9/P4-10 (the P3-2 record at `8ffa80f` used
    the earlier "pinned `CONFIG_ENABLE_HIGH_BIT_DEPTH 0`" wording).
    Evidence: RED `test_p3_2_rd_dist.cpp(19,10): error C1083: 'rd_dist.h'`;
    GREEN P3-2 2/2 / 106, l6_pipeline 388/388 / 555,136 (was 386/386 /
    555,030), l16_rdo P3-1 7/7 / 8,339, ctest 20/20 @ 382.98 s; 10/10
    mutations killed; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380
    B, `expected_p2search` 665 / 60,034 B, `expected_p3rd` 71 / 10,701 B
    and 21 `.obu` + 10 raws all diff 0 (re-run live at this docs pass).
    Named deviations: internal `QuadDistInput` carrier (P3-10 maps the l6
    types); chroma gate written `uvMode <= 1` with the `CHROMA_MODE_1`
    comment; `hbd_md` not carried; 4x4 blocks (quadrant_size 2) exercised
    by row 7 although the reference comment only states the 4x4-quadrant
    limitation (both take the luma-only path); the planned P3-2 coeff-bits
    slice is renamed P3-2b and P3-3 keeps context generation +
    init_fast_loop. No switch-over or re-baseline started; no new `.obu`;
    21 `.obu` + 10 raws unchanged. Next: P3-2b
    `svt_aom_txb_estimate_coeff_bits_pd0` + `svt_aom_txb_estimate_coeff_bits`
    (108 nb) -> P3-3 context generation + init_fast_loop (25 nb) -> P3-4
    full_loop_core -> P3-5 product_full_mode_decision -> P3-6 TX search ->
    P3-7 config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10
    switch-over + deliberate re-baseline.
29. P3-2b scope, evidence and named limitations (`e65830b`, 2026-12-17):
    the coefficient-cost chain. `src/l16_rdo/rd_cost.{h,cpp}` ports
    `svt_aom_txb_estimate_coeff_bits_pd0` (`rd_cost.c:1206-1231`, 23 nb) and
    `svt_aom_txb_estimate_coeff_bits` (`rd_cost.c:1233-1328`, 85 nb) over
    the landed `costCoeffsTxb`/`costSkipTxb` chain (179 non-blank port
    lines in `rd_cost.{h,cpp}` + 20 in `rate_est.{h,cpp}`). Oracle:
    `golden_p3rd` Sections 6-9 - `txb` 95, `txb_pd0` 76, `txb_comp` 5,
    `txb_upd` 8 (184 rows) -> `expected_p3rd.txt` 71 -> 255 rows / 10,701 ->
    21,819 B sha256 `86668997...1AF5D4844` (first 10,701 bytes
    byte-identical); `svt_p3rd_gen.c` 816 -> 3,598 lines / 35,453 -> 230,488
    B; `p3rd_shims.h` 379 -> 559; `main_p3rd.c` 693 -> 1,136;
    `extract_p3rd.ps1` 147 -> 235. Two latent TX-domain defects fixed:
    (1) `FcTokenCdfs`/`coeffFacBits` sized with the G2 legacy `TX_SIZES = 4`
    -> `L16_TX_SIZES` 5, `estimateCoefficientsRate` loops 5, and the existing
    `pipeline.cpp` token copy now carries the 5th table (`TX_SIZES` stays 4
    as the G2 tag so `expected_rdo` is unchanged); (2) `estimateCoefficientsRate`
    indexes `coeffBrCdf` with the reference `AOMMIN(tx_size, TX_32X32)`
    clamp (`md_rate_estimation.c:558`); found by byte-diffing reference vs
    port coeff/eob tables (only `lps_cost` for `txs_ctx` 4 differed, 1,077
    ints; byte 31800 -> `lps_cost[4][0]`), `test_rate_est.cpp` oracle fixed
    the same way with its 5-table loop and `brRate[4+1]`. Evidence: RED
    C2065/C4430/C2146 then first-row `CHECK(out.y == r[22])` `0 == 12226`,
    cb `0 == 240`, cr `0 == 575`; GREEN P3-2b 6/6 / 875, l6_pipeline 394/394
    / 556,011, l16_rdo 370/370 / 7,076,629, ctest 20/20 @ 377.99 s; 16/16
    mutations killed; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380
    B, `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged.
    Named deviations: the oracle rate tables are the reference's default
    CDF-derived tables (replay from l7 `initDefaultEcFrameContext` + the
    same port routines); G2's `cr_ctx` rows stay on the first-4-table LCG
    fixture; `golden_p3rd` emits unbuffered (`setvbuf`) and calls
    `svt_aom_init_iscan` before the `txb` rows; `txb_upd` hash order fixed
    (inter_ext_tx, intra_ext_tx, eob_flag16..1024, txb_skip, coeff_base_eob,
    coeff_base, eob_extra, dc_sign, coeff_br); HBD wording corrected (port's
    current 8-bit fold; reference non-RTC `HIGH_BIT_DEPTH = 1`); no
    HBD/lossless expansion. Next: P3-3.
30. P3-3 scope, evidence and named limitations (`ecbf2b6`, 2026-12-17):
    coding-loop context generation. `src/l16_rdo/rd_cost.{h,cpp}` ports
    `svt_aom_coding_loop_context_generation` (`rd_cost.c:1475-1494`, 19 nb);
    `src/l16_rdo/inter_ctx.{h,cpp}` adds `getSkipContext` (7 nb),
    `getKfYModeCtx` (17 nb), `getSkipModeContext` (7 nb),
    `getIntraInterContext` (15 nb), `intraModeContext` (15 nb; l16 twin) and
    reuses the P2-7a `collectNeighborsRefCounts`; `src/l6_pipeline/coding_loop_helpers.{h,cpp}`
    adds `productCodingLoopInitFastLoop` (`product_coding_loop.c:958-964`,
    6 nb; sets `tx_depth` 0 on ctx and `blk_ptr->block_mi` then calls the
    l16 function; parked note retired); `md_core.cpp` drops its file-local
    `isInterSinglerefMode` copy (+2/-9) now that `inter_ctx.h` makes the
    `l16_rdo` function visible via ADL (call sites `:1929` / `:2313`,
    range-identical 13..16). 164 non-blank port lines across seven non-test
    files. Oracle: `golden_p3rd` Section 10 `ctxgen` 24 rows (6 scenario
    classes x 4 availability, run through the reference
    `product_coding_loop_init_fast_loop`); priors tx_depth 2/2, contexts
    0x51..0x55, `neighbors_ref_counts` 0x50+i; B_SLICE compound refs rows
    17/18; I_SLICE intrabc rows 9/11. `expected_p3rd.txt` 255 -> 279 rows /
    21,819 -> 24,183 B sha256 `B0B16575...A686A21175` (first 21,819 bytes
    byte-identical); `svt_p3rd_gen.c` 3,598 -> 3,738 lines (3,463 non-blank)
    / 230,488 -> 236,535 B; `p3rd_shims.h` 559 -> 572; `main_p3rd.c` 1,136
    -> 1,333; `extract_p3rd.ps1` 235 -> 250. Evidence: RED C2182/C2065
    `InterBlockMi` then first-row `CHECK(st.context.intraLumaTopCtx == r[28])`
    `81 == 0`, left `82 == 0`, isInter `83 == 0`, skipMode `84 == 0`,
    skipCoeff `85 == 0`; GREEN P3-3 2/2 / 401, l6_pipeline 396/396 / 556,413,
    l16_rdo 370/370 / 7,076,630, ctest 20/20 @ 375.64 s; 21/21 mutations
    killed after the fixture rework (first draft let M17 survive); GATE 442
    / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 /
    60,034 B, 21 `.obu` + 10 raws unchanged. Named deviations: the skip /
    skip_mode contexts read `above_mbmi`/`left_mbmi` when non-null without
    the availability flags (reference pointer-null vs availability split);
    the `inter_rate_bridge` placeholders for `tx_size_cdf[3]` /
    `txfm_partition_cdf[15..20]` are not read by ctxgen or `full_cost` and
    stay P3-7; transient standalone l6 `svtPmeSadLoopKernel` `4067 == 4066`
    not reproduced (12/12 in isolation and the next two full runs), flagged
    as possible pre-existing order/uninit flake; no HBD/lossless expansion;
    no switch-over. `1caa85a` docs-only P3-4 state/plan: measured spans 58 +
    195 + 308 + 166 nb; next P3-4 full_loop_core single-DCT -> P3-5
    product_full_mode_decision -> P3-6 TX search -> P3-7 config/stats ->
    P3-8 CFL -> P3-9 partition search -> P3-10 switch-over + deliberate
    re-baseline.
31. P3-4 scope, evidence and named limitations (`2ef76a3`, 2026-12-17):
    `full_loop_core` single-DCT path. `src/l6_pipeline/md_core.cpp` (746 nb)
    + `md_core.h` (87 nb) + `rd_cost.h` (1 nb) = 834 nb production ports
    `av1_perform_inverse_transform_recon_luma` (`product_coding_loop.c:695-752`,
    58 nb), `av1_perform_inverse_transform_recon` (`:754-953`, 195 nb),
    `perform_dct_dct_tx` (`:5520-5845`, 308 nb), `full_loop_core`
    (`:6772-6962`, 166 nb), `svt_aom_full_loop_uv` (`full_loop.c:2033-2497`),
    `get_start_end_tx_depth` (`:6635-6665`, txs-off fold),
    `skip_chroma_rate_est` (`full_loop.c:1793`), `get_effective_ac_bias`
    (`ac_bias.c:197`) and the leaf helpers (tx_org builder, residual
    kernels, picture copies, 32-bit full distortion, max eob/uv txsize) as
    `pipeline::mdc::` functions. `FlCtx`/`MdCand`/`MdCandBf` gain the
    consumed full-loop window; `rd_cost.h` drops the duplicate `kComponent*`
    constants and includes `l16_rdo/full_loop.h` (the copy lives at
    `src/l16_rdo/full_loop.h:85-90`, `+6/-6`); `mdStage1/2/3` call
    `(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)`; drivers leave
    `fullLoopFn` null so the P2 decision path is unchanged and 21 `.obu` +
    10 raws stay byte-identical. Real leaves bind by
    `bindRealFullLoopLeaves(ctx, &quantCarrier)` (`transforms::estimateTransformN2`
    + `l16_rdo::quantizeInvQuantize` through a `QuantInvQuantCarrier` +
    `mdc::invTransformReconWrapper`); fixture leaves are injectable through
    `FlCtx::fullLoopLeaves`. Oracle (narrowed, named): `golden_p3rd`
    Section 11 = 30 rows - `fl_recon_luma` 5, `fl_recon` 5, `fl_tx` 6,
    `fl_loop` 14 - over the 64x64 4:2:0 q100 2x2-cell fixture; FNV-1a 64
    digests over block planes, 0x5A-sentineled buffers; fixture leaves
    `coeff = residual*8`, q = 93/112 = `dc/ac_qlookup_QTX[100]`,
    `recon_coeff = quant*q`, eob = last nonzero scan+1,
    `rec = clip(pred + recon_coeff/8)`; everything else reference verbatim;
    TXS/TXT/CFL/chroma-detector/WM-refinement/ac_bias/SSIM/
    `update_skip_ctx_dc_sign_ctx`/`bypass_encdec` assert-gated (P3-6/P3-7/
    P3-8/P3-10). Three real-leaf bridge tests: nonzero 32x32 inter leaf
    (`test_p3_4_full_loop.cpp:781`), zero-residual skip-mode row (`:868`),
    `mdStage3` null fallback (`:915`). Bugs caught: `blk_y_has_coeff`
    `uint8_t` -> `uint16_t` (`md_core.h:331`; `coding_unit.h:179`; 16 TUs at
    64x64 depth 2); missing init `svt_aom_build_tx_org()`/`buildTxOrg()`
    (`main_p3rd.c:2367`; `test_p3_4_full_loop.cpp:139`). Evidence: RED
    C2039/C3861 then 3/8 cases / 28/401 assertions -> GREEN P3-4 8/401,
    l6_pipeline 406/406 / 558,139, l16_rdo 370/370 / 7,076,636, ctest 20/20
    @ 376.34 s; 11/11 mutations killed; `expected_p3rd.txt` 279 -> 309 rows
    / 24,183 -> 27,418 B sha256 `9D067E33...964ED32` (first 24,183 bytes
    byte-identical); `svt_p3rd_gen.c` 3,738 -> 5,426 lines / 236,535 ->
    326,758 B LF-only; `p3rd_shims.h` 572 -> 846; `main_p3rd.c` 1,333 ->
    1,970; `extract_p3rd.ps1` 250 -> 288 (`Emit-Block` calls 112 -> 137).
    Guards: GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B,
    `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged.
    Named deviations: cropping unexercised (2x2 grid fills 64x64); fixture
    leaves vs real-leaf bridge; `bypass_encdec` gated; TXS arms and
    `txShortcutBypassTxTh` gated (P3-6); chroma detector/CFL gated (P3-8).
    Next: P3-5.
32. P3-5 scope, evidence and named limitations (`5d2778d`, 2026-12-17):
    `product_full_mode_decision` + block-signal commit. New
    `src/l6_pipeline/full_mode_decision.{h,cpp}` (79 + 237 lines; 213 nb =
    `.cpp` 174 + `.h` 31 + `md_core.h` 8) ports
    `svt_aom_product_full_mode_decision` (`mode_decision.c:3882-4132`) as
    `pipeline::productFullModeDecision`; `FullMdBlk` (`.h:47`),
    `FullMdEnv` (`.h:57`), `MdCand::drl_index`/`wm_params[2]` (`md_core.h`
    `+12` lines). Behavior: strict-`<` first-min over `full_cost` gated
    `stage3TotalCount > 1`; unipred bias `cost*uni_psy_bias[picture_qp]/100`
    for single-ref INTER when `sharpnessUnipredBias && isNoiseLevel`;
    `RDCOST(full_sb_lambda_md[0], total_rate, full_dist)` written unless
    `pd_pass == PD_PASS_1 && fixed_partition`; `cl::BlockModeInfo`
    projection; INTER `drl_index`/compound-average assert/`palette_size` 0/
    `predmv[0..1]`/wm copy/pd_pass 1 `inter_mode_ctx` + `av1DrlCtx`
    `drl_ctx`/`drl_ctx_near`; INTRA palette no-copy +
    `skip_mode_allowed = 0`; TX `skip_mode |= !block_has_coeff` with bf
    y/u/v clear, `skip = !block_has_coeff`, tx_type/eob/quant_dc copies.
    `generateMdStage0Cand` and `av1DrlCtx` were already landed in P2; P3-5
    adds compiled-SVT `full_md_drl` rows and pins `av1DrlCtx` through the
    winner commit. Oracle `golden_p3rd` Section 12 = 31 rows: `full_md_drl`
    12 (4 stacks x refIdx 0..2; `REF_CAT_LEVEL` 640 both ways), `full_md`
    19 (145 tokens = tag + 78 inputs + 66 outputs; cases 0-18). Evidence:
    RED intermediate C2039s; first complete build passed (2 cases / 1,325
    assertions) -> 24/24 mutations killed; GREEN P3-5 2/1,325, l6_pipeline
    406/406 / 558,139, l16_rdo 370/370 / 7,076,636, ctest 20/20 @ 388.93 s;
    `expected_p3rd.txt` 309 -> 340 rows / 27,418 -> 34,388 B sha256
    `880F37EA...641C34F` (first 27,418 bytes byte-identical);
    `svt_p3rd_gen.c` 5,426 -> 5,708 lines (5,291 non-blank) / 326,758 ->
    341,079 B LF-only; `p3rd_shims.h` 846 -> 976; `main_p3rd.c` 1,970 ->
    2,382; `extract_p3rd.ps1` 288 -> 304 (`Emit-Block` calls 137 -> 145).
    Guards: GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B,
    `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged.
    Named deviations: SSIM selector gated; palette pmi/color_idx_map copy
    gated (P4); bypass_encdec coeff copy gated; compound pd_pass 1 gated;
    generate_md_stage_0_cand not re-oracled; 32x32 rows only; wm
    alpha/beta/gamma/delta copied not oracled; `interp_filters` copied but
    SWITCHABLE+skip_mode assert vacuous. Row-description corrections:
    `full_md` case 0 winner at idx1 is mode 16 NEWMV (not NEARMV); INTRA
    case 7 outputs `skip` 1 / `skip_mode` 0 because the non-intrabc arm
    clears `skip_mode_allowed` (the `skip_mode` 1 + bf-clear arm is INTER
    case 10); the oracle comments at `main_p3rd.c:1979`/`:2008` say 18
    cases for 19 rows and `:2029`/`:2066` repeat the two inaccuracies.
    Next: P3-6 TX search (`perform_tx_partitioning` + `search_dct_dct_only`
    + txs-enabled `getStartEndTxDepth` arms + shortcuts; `golden_p3rd`
    Section 13 `full_tx` rows; ~600-900 nb; main risk the
    `perform_tx_partitioning` call graph) -> P3-7 config/stats -> P3-8 CFL
    -> P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.
33. P3-6 scope, evidence and named limitations (`27fa48a`, 2026-12-17):
    DCT-only TX search. `src/l6_pipeline/md_core.{h,cpp}` (+497/-42 `.cpp`,
    +55/-3 `.h`; 552 added non-test src lines) ports `get_end_tx_depth`
    (`product_coding_loop.c:4059-4071`), `search_dct_dct_only` (`:4475-4503`),
    all arms of `get_start_end_tx_depth` (`:6635-6674`), `init_tx_cand_bf`
    (`:5039-5146`), `update_tx_cand_bf` (`:5148-5220`), the DCT-only arm of
    `tx_type_search` (`:4534-5037`), `perform_tx_partitioning` (`:5222-5371`)
    and the `full_loop_core` dispatch (`:6817-6890` -> `:5350-5371`), plus
    `rightSignedShift` (`definitions.h:547`). `FlCtx` gains the TX-search
    window (`md_core.h:482-495`); `flFullCostCtx` (`md_core.cpp:4496`) feeds
    `fullCost` + tx-size bits with the txfm-context NA pointers. Oracle:
    `golden_p3rd` Section 13 = 68 rows (`tx_dct_only` 22, `tx_start_end` 19,
    `full_tx` 27; 30 inputs + 37 outputs per `full_tx` row); `expected_p3rd`
    340 -> 408 rows / 34,388 -> 44,492 B sha256 `C6722D8A...AFCC70`;
    `svt_p3rd_gen.c` 5,708 -> 6,752 lines / 341,079 -> 399,046 B;
    `p3rd_shims.h` 976 -> 1,048; `main_p3rd.c` 2,382 -> 2,974; `extract_p3rd.ps1`
    304 -> 323 (`Emit-Block` 145 -> 158). Evidence: RED LNK2019
    `pipeline::mdc::searchDctDctOnly` from `test_p3_6_full_tx.obj` + LNK1120;
    port debug 120 -> 41 -> 9 -> 0 failed; GREEN P3-6 3/3 / 1,062, P3-4
    8/8 / 417, l16 370/370 / 7,076,640, l6 P3* 25/25 / 4,305, ctest 20/20 @
    376.92 s; 10/10 mutations killed; GATE 442 / 920,805 B, `expected_rdo`
    6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10
    raws unchanged. Named limitations: intra TXS + multi-type TXT are P3-6b
    assert gates; ac_bias/SSIM asserted out; 16-byte `quant_dc_y` copy;
    TX_64X64 TX-domain distortion stride/cap 32; flagged P3-1 `xd->n8_w/n8_h`
    `>>3` vs ref `>>2` defect NOT fixed (fix at P3-10; `main_p3rd.c` line
    anchors `388-389,471-472,624-625` at `964107d` vs the commit message's
    `381-382,464-465,617-618` at `5d2778d`; the fixture reset at `:2766-2769`
    covers every `full_tx` row, not only 4,5); no switch-over. P3-5
    correction paragraph applied in `27fa48a` to the design doc and
    `main_p3rd.c` comments (no row bytes changed): case 0 winner idx1 NEWMV
    mode 16 cost 3000 / idx0 NEARMV mode 14 cost 5000; case 7 skip 1 /
    skip_mode 0 / block_has_coeff 0 / bf 0/0/0; skip_mode 1 + bf clear is
    INTER case 10; 18 -> 19 cases; `kComponent*` at
    `src/l16_rdo/full_loop.h:85-90`; the
    corrected comments sit at `main_p3rd.c:1986,2015,2036` at `964107d`.
34. P3-7a scope, evidence and named limitations (`964107d`, 2026-12-18
    00:04 -0500): real default `tx_size_cdf` / `txfm_partition_cdf` in l7
    `InterFc` + l6 bridge. `tools/extract_tx_cdfs.ps1` (95 lines / 4,608 B)
    copies `cabac_context_model.c:587-592` and `:666-671` verbatim into
    `src/l7_entropy/{txfm_partition,tx_size}_cdfs_default.inc` (7 lines /
    606 B and 7 / 520 B) and the oracle's independent copy
    `tools/golden_gen/tx_cdfs_ref.inc` (18 / 1,285 B), validating AOM_CDF-only
    rows + ASCII + LF. `InterFc` gains `txfm_partition_cdf[21][CDF_SIZE(2)]`
    and `tx_size_cdf[4][3][CDF_SIZE(3)]` (`inter_symbols.h:287-288`) with
    `entropy::kMaxTxCats=4`/`kTxSizeContexts=3`/`kMaxTxDepth=2`/
    `kTxFmPartitionContexts=21` (`:249-252`) and the two memcpys in
    `initDefaultInterFrameContext` (`inter_symbols.cpp:166-170`).
    `inter_rate_bridge.cpp:123-124` copies both families and `:158`
    `initFrameRateTables` derives the real `txSizeFacBits` /
    `txfmPartitionFacBits`; two `static_assert`s (`:26-32`) pin the l7/l16
    layout. Oracle: `golden_p3rd` Section 14 = 4 `tx_cdf` rows (reference
    table bytes hashes 3052252290203792866 / 3039682267266677382; derived
    fac-bits hashes 2332715083853330627 / 2336482101281119171);
    `expected_p3rd` 408 -> 412 rows / 44,492 -> 44,628 B sha256
    `2B97AB04...3F53ECB` (first 44,492 bytes byte-identical). Evidence: RED
    first complete run 2 cases / 0 passed / 2 failed, 28 assertions / 15
    passed / 13 failed (stale l7/bridge objects; fixed by touch + rebuild),
    then bridge `SIGSEGV - Stack overflow` (`InterRateTables` on the stack,
    now heap); GREEN P3-7 2/2 / 114, l6 P3* 25/25 / 4,305, l7 103/103 /
    97,676, l16 370/370 / 7,076,640, ctest 20/20 @ 376.93 s; 6/6 mutations
    killed; GATE 442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B,
    `expected_p2search` 665 / 60,034 B, 21 `.obu` + 10 raws unchanged.
    Count note: non-test src = 78 added / 22 deleted (net +56), not 68 net;
    cumulative P3 2,138 added non-test src lines = 278 + 50 + 108 + 25 + 834
    + 213 + 552 + 78. Named limitations: P3-7b not started; families outside
    the l7 split stay uniform (y_mode / cfl_* / restore / intrabc); oracle
    and l7 tables are separate committed copies from the same script; no
    driver switch-over. Next: P3-7b config/stats -> P3-8 CFL -> P3-9
    partition search -> P3-10 switch-over + deliberate re-baseline (flagged
    P3-1 `n8_w/n8_h` `>>3` -> `>>2` fix + re-baseline `fc_txsz` /
    `fc_txsz_wrap` / `full_tx` rows 4,5; `expected_rdo` / GATE / p2search /
    21 `.obu` + 21 decode gates; `dtrace..dtrace8` 30 rows + `cmp` 16/17
    hybrid rows to revisit; Sections 1-13, 16 + `pi_seg` expected stable).
35. P3-7b scope, evidence and named limitations (`fae3c5d`, 2026-12-18
    00:45:59 -0500): OQ default mode-decision-config composition +
    coeff-level derivation. `src/l16_rdo/mode_config.{h,cpp}` (+600 / +158
    added src lines to the pre-existing EMC2 files) gains `MdCfgPcs` (42
    inputs), `MdCfgOut` (61 outputs), `deriveMdCfgDefault` reproducing
    `svt_aom_sig_deriv_mode_decision_config_default`
    (`enc_mode_config.c:8981-9557`) over the P3-10-used field set, and
    `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` porting
    `derive_intra_coeff_level` / `derive_inter_coeff_level`
    (`md_config_process.c:623-683`); at `7fc81f1` the new functions are at
    `src/l16_rdo/mode_config.cpp:8800` / `:8817` / `:8834` and the carriers /
    declarations at `src/l16_rdo/mode_config.h:2334` / `:2382` / `:2437` /
    `:2442` / `:2444`. Oracle: `golden_p3rd` Section 15 = 154 rows
    (`mode_cfg` 118 = 105 tokens, tag + case + 42 inputs + 61 outputs;
    `coeff_lvl` 36 = 9 tokens; `expected_p3rd` 412 -> 566 rows / 44,628 ->
    72,782 B sha256 `992BEB09...4882223`, 44,628-byte prefix byte-identical);
    `extract_p3rd.ps1` 323 -> 354 lines (`Emit-Block` 158 -> 180; +22
    bodies from `enc_mode_config.c` / `md_config_process.c`);
    `p3rd_shims.h` 1,048 -> 1,262; `main_p3rd.c` 2,974 -> 3,830;
    `svt_p3rd_gen.c` 6,752 -> 8,080 LF lines (6,260 -> 7,497 non-blank) /
    399,046 -> 453,993 B. Evidence: RED C2039 x2 / C3861 / C2737 / LNK2019 x3
    + LNK1120; first complete build only the 4 readable pins failed; GREEN
    P3-7b 4/4 / 7,656, l16 374/374 / 7,084,298, l6 411/411 / 559,337 (P3-2b
    filter 6/6 / 882), ctest 20/20 @ 375.93 s; 16/16 mutations killed; GATE
    442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search`
    665 / 60,034 B, 21 `.obu` + 10 raws unchanged. Count note: "+758 nb" is
    the numstat addition count (non-blank added 718); the message's "7,497
    lines" is the `svt_p3rd_gen.c` non-blank count. Named limitations: stats
    half (`svt_aom_update_stats` / `_part_stats`) NOT landed -> P3-7c
    (required for multi-SB / multi-frame CDF parity P4-3/P4-6, not for
    P3-10); rtc / allintra dispatchers P4; `scs`/`ppcs` input_resolution set
    from one fixture column; `hbd_md` pinned 0; no switch-over. Next: P3-8
    CFL -> P3-7c stats (P3-7 remainder) -> P3-9 partition search -> P3-10
    switch-over + deliberate re-baseline.
36. P3-8a scope, evidence and named limitations (`7fc81f1`, 2026-12-18
    01:28:14 -0500): CFL kernels + cost/alpha. New
    `src/l6_pipeline/md_cfl.{h,cpp}` (75 + 310 lines; 385 added src lines) +
    `md_core.h` +10 (395 added, 357 non-blank added). Ported at `7fc81f1`:
    `cflIdxToAlpha` `src/l6_pipeline/md_cfl.cpp:52`, `cflPredictLbd` `:64`,
    `cflLumaSubsampling420Lbd` `:79`, `subtractAverage` `:91`,
    `computeCflAcComponents` `:110`, `av1CostCalcCfl` `:136`,
    `mdCflRdPickAlpha` `:203`; `svt_aom_get_intra_uv_fast_rate` was already
    `l16_rdo::getIntraUvFastRate` (`src/l16_rdo/rate_est.cpp:1819`);
    `md_core.h` carriers `MdCand::cfl_alpha_idx`/`cfl_alpha_signs`
    (`:163-164`) and `FlCtx` `predBufQ3`/`scratchPrediction`/`cflItrTh`/
    `allowScreenContentTools`/`allowIntrabcFrame` (`:334-338`). Scope
    finding: CFL arm gated `!is_inter && md_stage == MD_STAGE_3 &&
    cfl_ctrls.enabled && max(bh,bw) <= 32`
    (`product_coding_loop.c:6880-6896`), so CFL is NOT on the P3-10 64x64
    inter-grid critical path; driver wiring is P3-8b. Oracle: `golden_p3rd`
    Section 16 = 455 rows (`cfl_alpha` 256, `cfl_predict` 126, `cfl_ac` 7,
    `cfl_ac_comp` 7, `cfl_cost` 33, `cfl_pick` 6, `cfl_uvrate` 20;
    `expected_p3rd` 566 -> 1,021 rows / 72,782 -> 91,495 B sha256
    `4656DB8B...282449C9`, 72,782-byte prefix byte-identical);
    `extract_p3rd.ps1` 354 -> 384 lines (`Emit-Block` 180 -> 196; +16
    bodies); `p3rd_shims.h` 1,262 -> 1,352 lines / 59,411 -> 64,076 B;
    `main_p3rd.c` 3,830 -> 4,262; `svt_p3rd_gen.c` 8,080 -> 8,606 LF lines
    (7,497 -> 7,977 non-blank) / 453,993 -> 480,948 B. Evidence: RED C1083
    for `md_cfl.cpp` / `md_cfl.h`; first complete build green on
    cfl_alpha/cfl_predict/cfl_ac/cfl_uvrate, then the `cfl_ac_comp` oracle
    geom-ordering bug (CflTemp hash `-2103029996871094193` vs
    `4600079969360507637`, q3 hash `-5417558148756555035` vs
    `4895362276147709641`) and the `cfl_cost`/`cfl_pick` port defect (CB/Cr
    zero loops `c < 3` on `[2][2]`; stack-cookie `0xC0000409`; fixed
    `c < 2`); GREEN P3-8 8/8 / 1,982, l6 419/419 / 561,326, l16 374/374 /
    7,084,312, l6 P3-2b filter 6/6 / 889, ctest 20/20 @ 375.71 s; 16
    mutations killed, M12/M12b survivors and M15 equivalent reported; GATE
    442 / 920,805 B, `expected_rdo` 6,586 / 665,380 B, `expected_p2search`
    665 / 60,034 B, 21 `.obu` + 10 raws unchanged. The same commit fixed a
    pre-existing `encodeB` heap OOB in `test_coding_loop_driver.cpp`
    (recon16 12,288 B, recon8 6,144 B, recon16_v offset 10,240; assertions
    unchanged; 25/25 stress runs). Count note: "+385 nb" is the numstat
    addition count (non-blank added 347); the message's "7,497 -> 7,977
    lines" is the `svt_p3rd_gen.c` non-blank count. Named limitations: four
    CFL/uv rate families are fixture fillers; `cfl_uvrate` palette mapping;
    hbd twins gated; `cfl_prediction` / `check_best_indepedant_cfl` gated;
    `search_best_independent_uv_mode` not started; no switch-over; P3-8a
    touched no l7/l19 source/test. Next: P3-9 partition search -> P3-10
    switch-over + deliberate re-baseline (plan unchanged from item 34 with
    the `7fc81f1` anchors: `inter_decision.cpp:1874` `runStage0`, `:2384`
    `decideInterBlock64`, `:2478` `decideInterGrid2x2`, `:2220`/`:2294`
    `chooseBestInterCandidate`, hardcodes `:1948-1955`, `main_p3rd.c:410-411`,
    `:493-494`, `:646-647`, `:2799-2802`, `rd_cost.cpp:188-189`).
37. P3-9a scope, evidence and named limitations (`66765be`, 2026-12-18
    02:01:13 -0500): partition search foundations. New
    `src/l6_pipeline/md_partition.{h,cpp}` (149 + 204 lines; 353 added
    non-test src lines, 307 non-blank = 134 + 173) + `md_core` unchanged; new
    `tests/test_p3_9_partition.cpp` (405 lines / 388 non-blank; 4 cases /
    958 assertions). Ported at `66765be`: `updatePartNeighs`
    `src/l6_pipeline/md_partition.cpp:40` (`product_coding_loop.c:10638-10650`),
    `testDepth` `:56` (`:10788-10933`); carriers `md_partition.h`: `PartGeom`
    `:35`, `PartBlk` `:44`, `PartTree` `:52`, `PartScan` `:66`,
    `PartCallbacks` `:78`, `PartCtx` `:108`; walls `:81-103`. Oracle:
    `golden_p3rd` Section 17 = 91 rows (`part_ctx` 10, `part_rate` 47,
    `part_depth` 34; `expected_p3rd` 1,021 -> 1,112 rows / 91,495 -> 100,566 B
    sha256 `001F1E0D...41B42A`, 91,495-byte prefix byte-identical);
    `extract_p3rd.ps1` 384 -> 406 lines (`Emit-Block` 196 -> 208; +12
    bodies); `p3rd_shims.h` 1,352 -> 1,527 lines / 64,076 -> 72,809 B;
    `main_p3rd.c` 4,262 -> 4,838; `svt_p3rd_gen.c` 8,606 -> 9,003 LF lines
    (7,977 -> 8,334 non-blank) / 480,948 -> 499,790 B. Evidence: RED LNK2019
    x2 (`updatePartNeighs` / `testDepth`) + LNK1120: 2; first complete build
    had two wrong hand-written `part_rate` pins (746 = 300 + 15*29 + 11,
    665 = 200 + 15*31) fixed in the test; GREEN P3-9a 4/4 / 958, l6 423/423
    / 562,290, l16 P3 filter 11/11 / 16,032, ctest 20/20 @ 375.19 s; 26/26
    mutations killed (M15 tie jointly pinned; only single-flip equivalents
    survive; M24-M26 target `md_core.cpp`); GATE 442 / 920,805 B,
    `expected_rdo` 6,586 / 665,380 B, `expected_p2search` 665 / 60,034 B,
    21 `.obu` + 10 raws unchanged. Named limitations: deterministic partition
    rate / child-cost fixtures; NSQ skip / update_redundant / neighbour-array
    / sig_deriv record-only callbacks in Section 17; folded `blk_geom_mds`
    and `init_block_data` subset; `svt_aom_do_md_recon` re-derived through
    `l16_rdo::doMdRecon`; `hbd_md` pinned 0; reference SliceType ordinal;
    8x8 boundary rows unexercised; tie semantics. P3-9b is not started
    (`test_split_partition` / `pick_partition` / `from_part_to_shape` /
    `md_update_all_neighbour_arrays_multiple` / `eval_sub_depth_skip_cond1`
    + real NSQ/neighbour callbacks; PD0/LPD1 arms to P4; ~350-450 nb);
    P3-10 is not started. Next: P3-9b -> P3-10 switch-over + deliberate
    re-baseline (anchors at `66765be`: `inter_decision.cpp:1874`
    `runStage0`, `:2384` `decideInterBlock64`, `:2478` `decideInterGrid2x2`,
    `:2220`/`:2294` `chooseBestInterCandidate`, hardcodes `:1948-1955`;
    `n8_w`/`n8_h` fix at `main_p3rd.c:419`, `:502`, `:655`, convention
    `:2808-2810`, `rd_cost.cpp:188-189`; re-baseline `fc_txsz`/`fc_txsz_wrap`/
    `full_tx` rows 4,5, `expected_rdo` Sections 14-15 30 rows + hybrid `cmp`
    16/17 + `pi_seg`; new `dtrace9`; 21 `.obu` + 21 decode gates; Sections
    1-13, 16-17 otherwise expected stable; `expected_p2search` expected
    unchanged). Count note: "+353 nb" is the numstat addition count;
    `l16 P3 filter 11/11 / 16,032` is the only l16 count quoted; the Section
    17 banner comment at `main_p3rd.c:4255` says "part_depth x20" while 34
    rows are emitted.
38. P3-10 scope, evidence and named limitations (`8a5fcc3`, 2026-12-18
    03:14:41 -0500): full-RD inter switch-over + n8 `>> 2` fix + deliberate
    re-baseline. 25 files, +1,516/-110; the first P3 slice to change a
    committed artifact (F2 only). Source at `8a5fcc3`:
    `src/l6_pipeline/inter_decision.{h,cpp}` (+746/-10 `.cpp` = 3,453
    lines / 155,391 B; +52/-7 `.h` = 386 lines / 18,930 B): `runStage0`
    `:2508` keeps the P2 MDS0 fast pass then `configureFullRd` `:2091`
    (ENC_MR base inter cell: TXS on / `TX_MODE_SELECT` /
    `setTxShortcutCtrls(0)`; SSSE_MDS1; `setRateEstCtrls(1)`;
    `av1LambdaAssignMd` `:2170` -> lambda 33,847 at q100) ->
    `buildFullRdQuant` `:1994` -> `bindRealFullLoopLeaves` `:2269` ->
    `resetTxfmContext` `:2066` / `updateTxfmContextLeaf` `:2082` ->
    `runFullRdStages` `:2413` (`mdStage1` `:2462` per class -> `mdStage2`
    `:2470` -> `mdStage3` `:2475` -> `productFullModeDecision` `:2494`;
    `buildTxOrg()` on first use `:2421`; `pd_pass` 0 multi-ref compound /
    1 otherwise; TXT off; update-stats folds; lossless false).
    `InterDecisionInput` srcU/srcStrideU/srcV/srcStrideV
    (`inter_decision.h:64-67`); `InterDecisionCand` fullCost/fullDist/
    totalRate (`:160-162`); `InterDecisionTrace` fullRdValid `:201`,
    txDepth `:202`, totalRate `:203`, fullDist `:204`, skip `:205`,
    blockHasCoeff `:206`, cntNzCoeff `:207`, txTypeY/txTypeUv `:208-209`,
    eobY/U/V `:210-212`, quantDcY/U/V `:213-215`, reconHashY/U/V `:216-218`;
    `buildTrace` `:2707` overlays the full-RD winner/cost `:2742-2747`;
    `fillClBlk` `:2789` overlays the full-RD block state `:2843-2849`;
    `runInterDecisionTrace` `:2964` / `runInterGridTrace` `:3171` stay
    fast-only; `chooseBestInterCandidate` `:2951` serves them and the fast
    trace. `inter_rate_bridge.cpp` +19/-1: real default coefficient token
    CDFs copied from l7 `EcFrameContext` (`eobFlagCdf16..1024`, `txbSkipCdf`,
    `coeffBaseEobCdf`, `coeffBaseCdf`, `eobExtraCdf`, `dcSignCdf`,
    `coeffBrCdf` at `:153-165`) + `in.estimateCoefficients = true` `:175`;
    the bridge reads existing l7 fields, so l7 source/test are untouched.
    `rd_cost.cpp` +6/-2: the P3-1 n8 defect fixed forward (`:192-193`
    `blockSizeWide/High >> 2`, MI units; old `:188-189` were `>> 3`; comment
    `:188-191`). `main_p3rd.c` +18/-11: four fixture sites `:423-424`,
    `:506-507`, `:659-660`, `:2817-2818` + Section 17 banner `:4262`
    ("part_depth x34"; 66765be `:4255` said x20). `forced_inter_driver.cpp`
    +49/-8: `srcU/srcV` at all ten `InterDecisionInput` sites (`:250-255`,
    `:361-366`, `:485-490`, `:637-642`, `:793-798`, `:949-954`,
    `:1106-1111`, `:1267-1272`, `:1446-1451`, `:1528-1533`); F2 aim table
    `:1289-1313` (TL 3 / TR 1 / BL 1 / BR 1; BL/BR NEWMV `(16,-28)` pred
    `(26,-4)`/`(16,-28)` drl 0/1). Tests: new
    `src/l6_pipeline/tests/p3_10_dtrace9.h` (197 lines / 184 non-blank /
    11,503 B; `Dtrace9Row` `:39`, `loadDtrace9Rows` `:84`, `dumpDtrace9`
    `:122`, `DT9_CHECK` `:148`; used by the l6 P2-10/11/13/14a/14b/15_ifs/
    15_ii tests at `test_p2_10_decision.cpp:445`,
    `test_p2_11_grid_decision.cpp:264`, `test_p2_13_motion_mode.cpp:275` /
    `:542`, `test_p2_14a_gm.cpp:274`, `test_p2_14b_gm_rot.cpp:343`,
    `test_p2_15_ifs.cpp:262`, `test_p2_15_ii.cpp:231`); 7 l6 test files
    +80/-26 numstat and 5 l19 artifact tests +50/-17 numstat (both groups
    gain srcU/srcV and full-cost/chosen updates; with the new header the
    tests/header total is +327/-43 numstat).
    Oracle: `golden_p3rd` re-baseline only (`expected_p3rd` 100,566 ->
    100,578 B, 1,112 rows unchanged, 21 changed rows: `fc_txsz` 0, 13, 14;
    `fc_txsz_wrap` 1, 2, 4, 5, 6, 7, 8, 9; `fc_full` 7..13, 20; `full_tx`
    4, 5; sha256 `93F41E0E...1530CA8`; every changed token a txfm-context
    output, no cost/rate/dist/eob/quant/tx-depth field moved; ledger table
    in "Section 19 and the P3-10 re-baseline" above);
    `golden_rdo` Section 19 (`expected_rdo` 665,380 -> 672,981 B / 6,586 ->
    6,615 lines; first 6,585 rows byte-identical; `dtrace8` row 3 changed;
    29 `dtrace9` rows appended, 70/72/74/76/80 tokens for nc 1/2/3/4/6;
    measured port pins replayed by `DT9_CHECK`; sha256
    `53897685...803FDF0F`); `main_rdo.c` +63/-6 (Section 19 comment
    `:3351-3367`, `emit_p3_10_dtrace9` `:3368`, rows `:3370-3398`, call
    `:3429`; `dtrace8` leaf-3 fixture `:2789-2801`). Artifacts: only F2
    changed (`structural_inter_search64_interintra.obu` 333 -> 323 B sha256
    `5d47245b...36d013ee`; `inter_search64_interintra_recon.raw` 12,288 B
    sha256 `4b27786b...50120f3d`); F2 frame-1 BL/BR NEWMV `(16,-28)` drl 0/1,
    TL/TR unchanged; other 20 artifacts unchanged; 21/21 decode gates exit 0
    content 1:1 under ffmpeg 8.0.1 (live re-run at the docs pass); F2
    libaom-av1 cross-decode 12,288 B decoded, 0 / 12,288 differing
    (commit-message measured; not re-run). Evidence: RED
    `test_forced_inter_driver.cpp:322` 96060958 vs 88464611;
    `test_p2_12_compound_artifact.cpp:318` 440606 vs 274676, `:400`
    545849 vs 379919; `test_p2_14a_gm_artifact.cpp:180` 399226140 vs
    393728703, `:189` 655998313/492854633/353333054 vs
    646405439/480755007/338867989;
    `test_p2_14b_gm_rot_artifact.cpp:154`
    224202690/362496398/234494541/191234175 vs
    214715071/329956288/230435776/171608227;
    `test_p2_13_motion_mode.cpp:337` off BL/BR mode 13 == 16;
    `test_p2_15_ii.cpp:239` 254159525 == 254095732, `:308` -262118 == 0;
    l19 F2 `tuSize` 0 > 0.
    GREEN: l6 423/423 / 564,447 (live 71.1 s); l19 28/28 / 84,029 (live);
    l16 `-tc=*P3-1*` 8/8 / 8,432 (live; P3-1 proper 7/7 / 8,366; P3-7b
    4/4 / 7,666; P3 filter 11/11 / 16,032 unchanged); ctest 20/20 @
    376.43 s (commit-message; not re-run). 7/7 mutations killed; the M7
    call-removal survivor is recorded (invalid-fill mutation is the
    discriminating one). Guards: GATE 442 / 920,805 B, `expected_p2search`
    665 / 60,034 B, `golden_p3rd` 100,578 B and `golden_rdo` 672,981 B all
    diff 0 (all four golden binaries re-run live at the docs pass).
    Named limitations/deviations: fixed emitter syntax (P4-3); TXT/stats/
    lossless folds; IFS MDS0-only; C/C2 not in dtrace9 (full-RD costs pinned
    in l19: C 440,606 / C2 545,849; `cmp` 16/17 keep compiled-SVT fast rows);
    txfm 0xFF vs decoder 64 equivalent in this fixture world; dtrace9 are
    measured port pins. Plan-vs-measured: only 1 existing `expected_rdo` row
    moved (`dtrace8` row 3), `cmp` 16/17 and `pi_seg` stable, only F2
    artifact changed, and `fc_txsz`/`fc_txsz_wrap` rows 4,5 did not move
    (the ledger lists the rows that did). Count notes: +854 nb is non-blank
    added non-test src lines (numstat +872); cumulative P3 = 3,644 + 854 =
    4,498 under that convention (4,516 numstat); remaining measured A4
    surface >= 5,121 nb (9,619 - 4,498); tests/header 314 non-blank
    (numstat +327); generator tools 131 non-blank (numstat +132; 51 golden
    data lines); design doc +185 / 168 non-blank (1,660 lines / 118,020 B).
    Next: P3-9b recursive partition tree; P4-3 consumes the carried
    skip/TX/EOB/coeff surface; P3-7c (stats) and P3-8b (CFL driver) remain
    open.
39. P3-9b scope, evidence and named limitations (`016b5d7`, 2026-12-18
    03:59:14 -0500): recursive partition tree + Section 18 `part_tree`
    oracle; the last P3 slice, closing the P3 partition-search arm. 15
    files, +2,497/-36; non-test src +304 non-blank added (12 non-blank
    deleted): `src/l6_pipeline/md_partition.{h,cpp}` (`.h` 149 -> 207
    lines / 7,047 -> 10,657 B; `.cpp` 204 -> 469 lines / 9,930 -> 22,069
    B). Ported: `testSplitPartition` `md_partition.cpp:332`
    (`product_coding_loop.c:10699-10786`), `pickPartition` `:421`
    (`:10944-10991`), `mdUpdateAllNeighbourArraysMultiple` `:294`
    (`:676-689`), `getSkipProcessingNsqBlock` `:315` (`:10279-10295`),
    `evalSubDepthSkipCond1` `:325` (`:10297-10325`), `makeNsqSkipCtx`
    `:47` / `makeNsqSqBlk` `:65` / `makeNsqTree` `:78` bridges,
    `syncGeomForNode` `:109`. New carriers `PartTree` `md_partition.h:57`
    (`split[4]` `:68`, `index` `:69`, `parent` `:70`), `PartScan` `:74`
    (`split[4]` `:81`, `index` `:82`), `PartBlk` `:45` (`mode`,
    `total_rate`, `full_dist`), `PartCtx` `:120` partition windows,
    `PartCallbacks::skipProcessingNsq` `:99` + `const PartScan* mds`; new
    `tests/test_p3_9b_partition_tree.cpp` (532 lines / 25,770 B / 515
    non-blank; 2 cases / 2,797 assertions; replay `:300`, discriminators
    `:431`; CMake +3/-2); `test_p3_9_partition.cpp` callback signature only
    (+3/-2; Section 17 rows byte-identical); row-count bumps 32 -> 33 tags
    + `part_tree` 42 in `test_p3_1_full_cost.cpp` (+4/-2),
    `test_p3_7b_mode_cfg.cpp` (+3/-2), `test_p3_2b_txb.cpp` (+3/-2) and
    `test_p3_4_full_loop.cpp` (+4/-1). Oracle: `golden_p3rd` Section 18 =
    `part_tree` x42 (`expected_p3rd` 1,112 -> 1,154 rows / 100,578 ->
    118,071 B, first 1,112 rows byte-identical, sha256
    `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`);
    `extract_p3rd.ps1` 406 -> 424 lines (`Emit-Block` 208 -> 217; +9
    bodies); `p3rd_shims.h` 1,527 -> 1,608 lines / 72,809 -> 76,929 B;
    `main_p3rd.c` 4,845 -> 5,500 lines / 220,856 -> 254,381 B;
    `svt_p3rd_gen.c` 9,003 -> 9,581 LF lines (8,334 -> 8,840 non-blank) /
    499,790 -> 529,490 B. Evidence: RED
    `test_p3_9b_partition_tree.cpp(303)` and `(434)` `REQUIRE( rows.size()
    == 39 )` 0 == 39; row count extended to 42 (rows 39-41) and two
    hand-written discriminator pins corrected (row 19 `lower_depth` gated
    on `mds->split_flag`; row 22 H0+H1 both run); GREEN P3-9b 2/2 / 2,797,
    l6 425/425 / 567,246, l16 374/374 / 7,084,320, ctest 20/20 @ 376.53 s;
    20/20 mutations killed + 3 equivalent survivors (M6/M7/M8); GATE 442 /
    920,805 B, `expected_rdo` 6,615 / 672,981 B, `expected_p2search` 665 /
    60,034 B, `expected_p3rd` 1,154 / 118,071 B all diff 0; 21 `.obu` + 10
    raws byte-identical (no artifact change). Named limitations: deterministic
    partition rate / child-cost fixtures; `faster_md_settings_nsq` /
    `update_redundant` / single-block `md_update_all_neighbour_arrays` /
    `svt_aom_copy_neighbour_arrays` record-only walls (the
    `update_redundant` stub returns the row's `redundant_ret` for every
    shape incl. SQ); `get_skip_processing_nsq_block` shim wrapper records
    the call and runs the four verbatim arms; `svt_aom_do_md_recon`
    re-derived through `l16_rdo::doMdRecon`; folded 64-entry
    `blk_geom_mds` to per-node square geometry; `PartCtx::geom` synced only
    when the bsize differs; redundant `last_quad_valid` guard kept; PD0/LPD1
    arms to P4; 128x128 nodes pinned by Section 17, not `part_tree`.
    Count/consistency notes: generator tools 1,262 non-blank (extract 17,
    shims 84, main_p3rd 655, svt_p3rd_gen 506) excludes the 42
    `expected_p3rd` golden data rows (1,304 including them); "test 515" is
    the new test file alone (tests/CMake 535 non-blank added; numstat
    +552/-11); `l16 +2` = P3-1 proper 7/7 / 8,367 + P3-7b 4/4 / 7,667
    (`-tc=*P3-1*` 8/8 / 8,433; l16 P3 filter 11/11 / 16,034); new test
    header comment at `:7` says "(39 rows" and the Section 18 banner says
    "part_tree xN" while 42 are emitted (rows win; recorded not edited);
    design doc +223 lines / +212 non-blank (1,660 -> 1,883 lines / 118,020
    -> 132,547 B); `svt_p3rd_gen.c` +578 / `p3rd_shims.h` +87/-6 /
    `main_p3rd.c` +662/-7 are LF counts; `p3rd_shims.h` / `main_p3rd.c`
    non-blank 1,460 -> 1,538 and 4,742 -> 5,390. P3 close / P4 handoff:
    P3-9b is the last P3 slice; cumulative P3 non-test src added = 4,498 +
    304 = 4,802 nb; remainder >= 4,817 nb; P4-1/P4-2 need no P3-9b change;
    P4-3 consumes the P3-10 full-RD block surface + the P3-9b
    `PartTree`/`PartScan`/`PartBlk` tree (build the flat tree per SB, call
    `pickPartition` per SB, extend `PartBlk` or read `ClBlk` for the
    full-RD coeff/EOB/recon payload); P4-8 needs the l6/l19 driver chain
    behind a C ABI with `PartCallbacks` (`encodeBlock`, `initBlock`,
    `updateAllNeighbourArrays`, `copyNeighbourArrays`) bound to real
    implementations; PD0/LPD1 partition arms remain a P4 named arm; P3-7c
(stats) and P3-8b (CFL driver) remain open follow-ups. Next: P4-1/P4-8.
    Note: P4-1 `56afbc2` and P4-8 `58afb59` landed mid-pass after the live
    runs; anchors stay at `016b5d7` and neither commit touches the files
    cited here.
40. P4-1 header-parameterization scope, evidence and named limitations
    (`56afbc2`, 2026-12-18 04:22:55 -0500): the parameterized stream surface
    (`StreamConfig`/`FrameConfig` -> `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs`),
    the generic SPS/frame-header/OBU/stream writers, the l7 monochrome arms
    (`HdrSeqHeader.monochrome`, `writeColorConfig` spec 5.5.2 4-bit section,
    `encodeQuantization` U/V-delta skip), the zero-invention oracle over all
    21 committed artifacts, and the independent `svtd_p4` walk ->
    `golden_p4hdr` 12 rows. Additive: the v1..v6 writers/assemblers and all
    21 `.obu` + 10 `.raw` are byte-identical; the main GATE,
    `expected_rdo`/`expected_p2search`/`expected_p3rd` are untouched.
    Files and anchors are in the P4-1 provenance section above. RED: C2039
    `'monochrome': is not a member of 'entropy::HdrSeqHeader'`
    (`test_header_symbols.cpp:1590`); C1083 `Cannot open include file:
    'stream_writer.h'` (`test_p4_1_header_config.cpp:27`); new-cell replay
    `REQUIRE( in.good() )` false at `test_p4_1_header_config.cpp(869)`
    before `expected_p4hdr.txt` existed (final check `:888`); mutation
    `base_q_idx ^ 1` in `buildFramePcs` -> oracle `frame 0 header byte 2
    mismatch` + `stream mismatch`, 2 cases / 2 failed (24 assertions, 22
    passed). Two defects caught while landing: `buildSeqHeader` must derive
    `frame_width_bits`/`frame_height_bits` (fso=1 walk; render cell emitted
    a 10-byte header with frame 128 written as 65), and the `svtd_p4`
    tile-info terminator bits for `sb_cols`/`sb_rows` > 1 (l7
    `writeTileInfo` was right; the walk was corrected to the reference
    `get_tile_limits` / `write_tile_info_max_tile` rule). GREEN: P4-1 6/477,
    l8 49/49 / 7,723 (was 43/7,246), l7 105/105 / 97,701 (was 103/97,676),
    ctest 20/20 @ 377.67 s; GATE 442 / 920,805 B diff 0; `expected_p4hdr`
    12 rows diff 0; 21 `.obu` + 10 raws sha256 identical (F2 323 B sha
    `5D47245B...D013EE`). Named deviations: 8-bit MAIN, single tile, shown
    KEY/INTER only; no segmentation/delta-q/qmatrix/CDEF/restoration/film
    grain; loop filter zeros; TX_MODE_LARGEST; reduced_tx_set 1;
    primary_ref_frame NONE; refresh_frame_context DISABLED; error_resilient
    0; order hints off; level carried 2.0 (P4-2); mono subsampling 0/0
    carrier convention; render resize sets fso=1; superres width-only
    min(16,w) clamp; `validateStream` refuses configs outside the surface;
    `gmWmmat` consumed for non-identity wmtype only; `tileColsLog2`/
    `tileRowsLog2` reserved/refused; v1..v6 untouched. Measurement notes:
    `expected_p4hdr.txt` is 1,155 B at `56afbc2` and `4ccbca6`, while the
    commit message and design note say 1,143 B (measured blob + live
    `golden_p4hdr` win); "+26/-2 nb" is added/deleted non-blank (h +4, cpp
    +22 added / -2 deleted; net +24; numstat +26/-2); composition.c +249
    lines / +243 non-blank; test/tools 1,333 nb excludes the CMake
    changes; non-test 490 nb counts added non-blank only (net 488). Next:
    P4-2 level derivation, P4-3 generic SB walk + A5 emitters.
41. P4-8 Av1GpuEnc C ABI + av1_gpu_cli scope, evidence and named
    limitations (`58afb59`, 2026-12-18 04:36:43 -0500): `src/l20_api` (C ABI
    + single-frame 64x64 keyframe session) and `tools/cli` (y4m reader, IVF
    writer, `av1_gpu_cli`, ctest target `cli` #21). Existing 21 artifacts,
    goldens and targets untouched; root `CMakeLists.txt` +2 lines
    (`:42-43`). Non-test src 1,042 nb (l20 395 = 98 + 289 + 8; cli 647 =
    61 + 193 + 27 + 72 + 272 + 7 + 2 + 13); tests 654 nb (649 + 5); root
    CMake +2 lines is not in the 1,042; cumulative P4 non-test src 1,532 nb.
    The session encodes 4:2:0 through `pipeline::encodeFrameChromaQ` (lumaB
    64, any qindex 1..255) and mono through `pipeline::encodeFrameAuto64x64Q`;
    both emit through `bitstream::assembleStream` (P4-1 generic writer).
    RED: C2143/C2059 at `inter_symbols.h:48-49` (include order; fixed in the
    production TU by including `stream_writer.h` before `pipeline.h`,
    `inter_rate_bridge.h:13-16` precedent); mutations fourcc `0x31305641`
    -> `0x31305642` (2 failures in the filtered pair + file-bytes check)
    and mono `StreamConfig.monochrome` 1 -> 0 (`REQUIRE(got.size() ==
    artifact.size())`); test-side IVF count-patch bug fixed (compare bytes
    0..23 + 28..31, pin 24..27 = 2). Gates: CLI 420 `.obu` 165 B ==
    `structural_keyframe_color32.obu`; mono 440 B ==
    `structural_keyframe_d64.obu`; `--recon` 6,144 B == first 6,144 B of
    `inter_search64_ifs_recon.raw`; `.ivf` 209 B = 32+12+165; ffmpeg 8.0.1
    libdav1d + libaom-av1 routes exit 0, decoded == recon 0 differing;
    `ffprobe nb_read_frames=1`; `aomdec` absent -> SKIP; exit codes 2/3/4/5
    verified; Lead smoke `out.obu` 327 B / `out.ivf` 371 B / `rec.raw`
    6,144 B with both ffmpeg routes exit 0 and decoded == recon. GREEN:
    `cli` 8/1,916, ctest 21/21 @ 379.94 s. Named deviations: 64x64 only
    (other geometries -> error 4, P4-3); multi-frame -> error 4 (P4-6);
    single-frame all-intra only; `structural_keyframe.obu` is the 32x32
    mono artifact (66 B), so the 64x64 q100 gate is color32 (165 B) / d64
    (440 B) - the brief's "equals structural_keyframe.obu" is corrected;
    q100 decode-gated only; qp 0 refused (P4-9); 10-bit refused (P4-10);
    bitrate/crf/preset/gop>1 refused (P4-12/P4-6); C ABI additive
    recon/version/error accessors + chroma/bit_depth tail fields over the
    FFmpeg sketch; host planes only, one frame per session, synchronous
    send; `.obu` raw TU concatenation, `.ivf` frames carry the complete TU,
    IVF timestamps = frame index; y4m deviations in `tools/cli/y4m_reader.h:9-18`;
    test scratch `build/cli_test_tmp` because a sandboxed test process was
    denied `%TEMP%` writes (`create_directories` ec=5) - an environment
    fact. P4-8 touched no l5..l19 source (l7/l8 have P4-1 changes only;
    P4-8 only consumes `stream_writer`). Handoff: P4-2 level hook in
    `Av1GpuCfg`; P4-3 swaps walks behind the session; P4-6 frame loop/slot
    table/RPS; P4-11 drives the CLI + `--recon`; P4-12 crf/bitrate.
42. P4-11 decode conformance matrix harness scope, evidence and named
    limitations (`4ccbca6`, 2026-12-18 04:48:18 -0500): tools/docs only (4
    files +690 lines: `tools/verify_stream.ps1` +196, `tools/conformance_
    matrix.ps1` +332, `docs/conformance_matrix_2026-12-18.md` +59, design
    doc +103); no `src/`, test, CMake, golden or artifact change. Measured:
    `matrix: PASS 30 FAIL 0 SKIP 0` (A 21, B 6, C 3), exit 0; A: 21/21
    `verify_decode4` content-1:1 + 21/21 libaom-av1 null decode exit 0,
    aomdec absent -> SKIP in every row/header; B: CLI 420 `.obu`/`.ivf` and
    mono `.obu` artifact/recon gates, synthetic IVF 209 B, F1 234 B / F2
    323 B two-frame diffs 0 under libdav1d + libaom; C: ST-01 exit 3, ST-02
    exit 6, ST-03 exit 6. RED/harness defects: first run PASS 23 FAIL 7 -
    six rows `FAIL: unknown decoder libdav1d,libaom` (`pwsh -File` passes the
    comma list as one literal; splitter added), and the first ST-03 (IVF
    frame byte count +7) was accepted by ffmpeg -> replaced with a non-AV1
    input; after fixes 30/30. Guards: no build-input change; GATE 442 /
    920,805 B diff 0; 21 `.obu` + 10 raws sha256 identical; `expected_p4hdr`
    12 rows diff 0; `expected_rdo`/`expected_p2search`/`expected_p3rd`
    untouched; ctest 21/21 @ 379.86 s. Named deviations/limits: libdav1d
    content-1:1 for the 21 artifacts is delegated to `verify_decode4.ps1`
    (authoritative per-mode contents); `verify_stream` does byte-level
    per-frame/per-plane diffs for streams with committed/`--recon` raws;
    `-Grain` unused (no grain artifact); `-ExpectLosslessSource` implemented
    and first exercised by P4-9; the matrix is not a ctest target (needs
    ffmpeg + built CLI, ~30 s); ctest list stays 21; aomdec SKIPs are
    recorded in the checks column, row verdict PASS, summary SKIP counts
    row verdicts (0). Count/discrepancy notes: `tools/conformance_matrix.ps1`
    is 332 lines / 319 non-blank / 19,678 B at `4ccbca6`, while the P4-11
    commit message, design note and `AGENTS.md` say 318 non-blank / 19,590 B
    (measured blob wins; no later commit touches it); `verify_stream.ps1`
    196 / 190 / 9,222 B and the matrix doc 59 / 9,607 B / sha256
    `2FA91435...55ECDE` match; the Section C source comments say
    `C-01`/`C-02`/`C-03` (`:255`, `:267`, `:278`) while the emitted rows are
    `ST-01`/`ST-02`/`ST-03` (`:265`, `:276`, `:285`); `tools/verify_stream.ps1:188`
    prints a `PASS: ...` line before the `FAIL: ... content mismatch` line
    on a content mismatch (verdict is the exit code 6, pinned by ST-02).
    P4 close at `4ccbca6`: cumulative P4 non-test src added 1,532 nb (P4-1
    490 + P4-8 1,042; P4-11 tools/docs only); P4-1/P4-8/P4-11 landed; next
    P4-2 level derivation -> P4-3 generic SB walk + A5 emitters -> P4-3b
    full-RD carried-state emission -> P4-4 -> P4-6 -> P4-9/P4-10/P4-12 ->
    P5 -> P6 -> P7. (P4-2/P4-3 work may be in flight on the working tree;
    anchors here are the `4ccbca6` blobs.)
43. P4-2 level derivation scope, evidence and named limitations
    (`b13fa88`, 2026-12-18 05:11:30 -0500): `src/l7_entropy/header_symbols.
    {h,cpp}` (`HdrBitstreamLevel`/`HdrLevelScs` `header_symbols.h:571-589`;
    verbatim `doesLevelMatch` `:1358` and `setBitstreamLevelTier` `:1373`,
    reference body 132 nb = 9 + 123 + citations; explicit
    `static_config.level` override, ordered 2.0..6.2 chain, `{9, 3}`
    fallback, 32-operating-point main-tier write); `src/l8_bitstream/
    stream_writer.{h,cpp}` (`frameRate`/`level` replace `levelMajor`/
    `levelMinor`; `validateStream` level/fps gates; `buildSeqHeader` clears
    `level_major`/`level_minor`/`seq_tier` from the port); `src/l20_api`
    (`Av1GpuCfg` additive tail `level`, `max_width`, `max_height`; create
    refusals) + `tools/cli` (`--level`, `--sps-max WxH`); compiled-SVT
    oracle `golden_p4lvl` (target + `main_p4lvl.c` 52-row table +
    `p4lvl_shims.h` + `extract_p4lvl.ps1` -> `svt_p4lvl_gen.c` verbatim
    extracts; `expected_p4lvl.txt` 52 rows / 2,462 B / sha
    `5C281624...63A75E15`); `expected_p4hdr.txt` +13th cell (12 -> 13 rows,
    1,155 -> 1,261 B / sha `1AC9FC80...0C677A`, first 12 byte-identical);
    `composition.c` 13th `svtd_p4` cell (walk `:8389-8648`, cells
    `:8597-8626` at `4d79008`). Artifact: `structural_keyframe_sps720p.obu`
    169 B sha `B8B6FA94...B44946F8` (SPS max 1280x720, seq_level_idx 8 =
    level 4.0, tier 0, coded 64x64 fso=1; ffprobe level=8 width=64 height=64;
    ffmpeg 8.0.1 libdav1d + libaom 6,144 B, F0.Y/U/V 0 differing vs CS4
    recon; CLI `--sps-max 1280x720 --level 40 --recon` byte-identical).
    Matrix B-07/B-08 -> PASS 32 (A 21, B 8, C 3); matrix doc at `b13fa88`
    61 / 51 / 10,558 B sha `EC6C3A13...BBD8CF8B7`. RED: C2039 `HdrLevelScs`
    (l7 P4-2 `:61`) + C2065/C2146; C2039 `level` (`test_p4_1_header_config.
    cpp:173`), C2039 `frameRate` (l8 P4-2 `:36`). Mutations: M1 4.1 fps
    bound 60.0 -> 59.0 (l7 3 cases / 2 passed / 1 failed; 539 asserts / 535
    passed / 4 failed: `auto_1280x720_153_4_0` major 5 == 4 / minor 0 == 1,
    `auto_1920x1080_68_4_1` major 5 == 4); M2 `level_minor + 1` (l8 2
    cases / 0 passed / 2 failed; 47 asserts / 35 passed / 12 failed:
    explicit 63 minor 4 == 3, default 64x64 minor 1 == 0). GREEN: l7
    108/108 / 98,240 (+3 / +539; live re-run at this docs pass: 108/108 /
    98,240, P4-2 filter 3/3 / 539); l8 51/51 / 7,774 (was 49 / 7,723; +2 /
    +51 including the 13th cell's +4; live re-run: 51/51 / 7,774, P4-2
    filter 2/2 / 47, P4-1 filter 6/6 / 481); cli 9/9 / 2,283 (+1 / +367);
    full ctest 21/21 @ 386.87 s; GATE 920,805 B / 442 lines diff 0;
    `golden_p4hdr` 13 rows diff 0; `golden_p4lvl` regenerated twice
    identical (live at this docs pass: 2,462 B / 52 rows / same sha / diff
    0); `golden_rdo` / `golden_p2search` / `golden_p3rd` untouched; 21
    `.obu` + 10 raws byte-identical. Named deviations: 1280x720 artifact is
    an SPS-max 1280x720 stream with a 64x64 coded frame; 1280x720 @30 auto
    is 3.1, explicit 40 gives 4.0; seq_tier always 0; `{9, 3}` -> 31 only
    through the pure oracle; `StreamConfig.levelMajor/Minor` replaced by
    `frameRate` + `level`; `Av1GpuCfg` tail additive source-compatible, not
    binary-compatible with a pre-P4-2 caller, ABI string `0.4.0`; max dims
    > 4096 or outside the single-tile area and max dims below width/height
    refused at create; tile config P4-4; multi-frame P4-6; rate control
    P4-12; level derivation bit-depth independent (P4-10). README counts:
    generator files row for `golden_p4lvl`; `golden_p4hdr` 13 rows / 1,261
    B; P4-2 bullet; P4-2 subsection with the 52-row table; P4 summary at
    `4d79008` with GATE 442/920,805, rdo 6,615/672,981, p2search
    665/60,034, p3rd 1,154/118,071, p4hdr 13/1,261, p4lvl 52/2,462, ctest
    21/21 @ 385.02 s, matrix 37, cumulative P4 2,246 nb. Handoff: P4-3
    reuses `--sps-max`/`--level`; P4-4 tiles; P4-6 frame loop; P4-12 RC.
44. P4-3 generic keyframe SB-grid walk scope, evidence and named
    limitations (`4d79008`, 2026-12-18 05:31:13 -0500): `src/l6_pipeline/
    pipeline.{h,cpp}` `encodeFrameKeyframeGridQ` (`pipeline.h:296`,
    `pipeline.cpp:2551-2721`) - one tile, raster SB order, one all-NONE
    64x64 leaf per SB (DC_PRED luma+UV, skip=0 real qindex residual,
    TX_64X64 luma + TX_32X32 chroma, reference edge counts and visible-only
    residual, mono); `src/l7_entropy/entropy.{h,cpp}` trailing
    `plane_mi_cols`/`plane_mi_rows` clamp on `writeBlockCoeffs` /
    `readBlockCoeffs` (`entropy.h:847-867`, `entropy.cpp:2533-2542`,
    `:2573-2580`; reference `get_txb_ctx` `:258-261`; NA update full extent
    `:596-603`; default 0 = pre-P4-3); `src/l20_api/av1_gpu_enc.{h,cpp}`
    (`genericGeometrySupported` `:71`; `runKeyframeGrid` `:205`; 64x64
    pinned walks `:421-429`; real recon dims `:453-472`); `tools/cli/
    cli_main.cpp` usage/version; five additive `.obu` + five recon raws
    (table above; 128x64 2,153 B, 128x128 4,269 B, 192x128 6,443 B,
    176x168 9,594 B, 128x64 mono 785 B; raws 12,288 / 24,576 / 36,864 /
    44,352 / 8,192 B); total 27 `.obu` + 15 raws; old 21 `.obu` + 10 raws
    byte-identical (`git diff 4ccbca6 4d79008` = 11 added binaries).
    Oracle: independent l7 read-back in SB order (readPartition / readSkip
    / readKfLumaMode / readUvMode / readBlockCoeffs vs encoder decisions,
    eob, coefficients) + `ecFrameCdfsEqual` + full-tile `odEcDecTell` +
    residual energy + visible recon coverage (`test_p4_3_keyframe_grid.cpp`
    3 cases / 66,777 assertions); no compiled-SVT `write_modes_sb` symbol
    oracle. Decoder: B-09..B-13 (ffmpeg 8.0.1 libdav1d + libaom-av1, 0
    differing bytes on every plane/frame); matrix PASS 37 FAIL 0 SKIP 0 (A
    21, B 13, C 3); matrix doc 66 / 56 / 12,955 B sha `A3A5B4FE...F547`.
    RED: compile C2664 `writeBlockCoeffs` `transforms::TxType` ->
    `entropy::TxType` (`pipeline.cpp:2645`/`:2706`) + C2665 `readBlockCoeffs`
    (`test_p4_3_keyframe_grid.cpp:147`/`:162`); decode RED on the first
    all-NONE 176x144 attempt (libaom `Corrupt frame detected` / `Failed to
    decode tile data`, 0 bytes; libdav1d 38,016 B `diff=4198 first=22528`,
    bottom SB row; `CHECK(1 == 0)` at `readPartition` for the 3 bottom-row
    SBs) -> root cause bottom SB row `has_rows = 0`, reference 2-symbol
    `partition_gather_vert_alike` alias decodes symbol 0 as PARTITION_HORZ,
    64x64 NONE not signalable at a 16-px row -> resolution all-NONE
    requires `has_rows && has_cols`; >= 32-px partial edges stay all-NONE
    (176x168); < 32-px edges refused (176x144, 1280x720 frame). M1c
    write-side clamp +4 mi units: 176x168 decode `diff=15103 first=11392`;
    l6 P4-3 filter 3 cases / 2 passed / 1 failed, 66,777 asserts / 58,956
    passed / 7,821 failed; killed (two earlier mutation attempts failed to
    compile C2220 and were discarded). GREEN: l6 P4-3 filter 3/3 / 66,777;
    l6 pipeline full 428/428 / 634,023 (was 425 cases); cli 10/10 / 35,195
    (was 9 / 2,283); l7 108/108 / 98,240; ctest 21/21 @ 385.02 s; GATE
    920,805 / 442 diff 0; goldens unchanged; 21 `.obu` + 10 raws
    byte-identical. Named deviations: verbatim `write_modes_b` (449) +
    `svt_aom_write_modes_sb` (125) + `ec_update_neighbors` (58) +
    `set_mi_row_col` (39) NOT landed (composed equivalent; minimal carried
    context; no compiled-SVT symbol oracle); all-NONE 64x64 leaves only,
    DC_PRED luma+UV, 8-bit, TX_64X64/TX_32X32, single frame, one tile,
    qindex 1..255 (artifacts q100); 176x144 and 1280x720 full frames NOT
    landed (1280x720 level 4.0 covered by the P4-2 64x64-frame artifact
    only; `DcSignLevelCoeffNa` above/left 64 mi units need growth to 1024
    for 4096-px rows); 64x64 keeps the pinned decision walks through the
    session; new geometries `.obu` decode-gated only (no new-geometry IVF
    matrix row); ABI string `0.4.0`; `--sps-max` below frame dims refused.
    Stale `av1_gpu_enc.h:57` comment recorded. README counts: P4-3 bullet;
    P4-3 subsection with 5-artifact table and read-back oracle; P4 summary
    at `4d79008`. Handoff: P4-3 tail recursive partition tree for sub-32-px
    edges (SPLIT at has_rows/has_cols false to 16x16 leaves; gathered
    2-symbol aliases; filter-intra flag <= 32x32; TX_16X16 luma / TX_8X8
    chroma; chroma 8x8 prediction at 4:2:0; edge-NA clamp) -> 176x144 and
    1280x720 frames; then verbatim `write_modes_b`/`write_modes_sb`/
    `ec_update_neighbors`/`set_mi_row_col` if required. P4-3b full-RD
    carried-state emission (emit skip/TX/txType/EOB/coeff from
    `ClBlk`/trace; F2 stays decodable; 9 keyframes + forced
    `structural_inter_64*` unchanged) not reached. P4-4 tiles, P4-6
    multi-frame/RPS/slot table, P4-9 lossless (qp 0 refused), P4-10 10-bit
    (refused), P4-12 rate control (not started). Cumulative P4 non-test src
    added 2,246 nb = 490 + 1,042 + 302 + 412; P4-11 tools/docs only.
    Docs-pass verification: committed blobs hashed at `4d79008`; live
    `golden_p4hdr` (1,261 B / 13 rows / same sha / diff 0) and
    `golden_p4lvl` (2,462 B / 52 rows / same sha / diff 0); live l7 full
    108/108 / 98,240 and l8 full 51/51 / 7,774 with P4 filters (l7 P4-2
    3/3 / 539; l8 P4-2 2/2 / 47, P4-1 6/6 / 481); full ctest, full
    `l6_pipeline`, `cli`, matrix and the decode gates not re-run at this
    pass (commit-message/Lead measured: ctest 21/21 @ 385.02 s, l6 428/428
    / 634,023, cli 10/10 / 35,195, matrix 37/37, Lead filtered ctest
    `cli|l7_entropy|l8_bitstream` 3/3). The `l6_pipeline` exe in the build
    tree at this pass was rebuilt at 05:41 from a concurrent P4-3-tail WIP
    tree (source dirty across `src/l6_pipeline`, `src/l7_entropy`,
    `src/l20_api`, `tools/cli` and `tools/conformance_matrix.ps1`, plus
    untracked 176x144/1280x720 golden binaries and the design doc), so it
    was not used as a `4d79008` oracle; all anchors here are the `git show
    4d79008:<file>` blobs, and 27 `.obu` + 15 raws is the `4d79008` committed
    set, not the working tree's extra untracked files.
45. P4-3 tail recursive keyframe partition tree + 176x144 / 1280x720 scope,
    evidence and named limitations (`fbd3866`, 2026-12-18 06:15:07 -0500):
    `src/l6_pipeline/pipeline.{h,cpp}` forced recursive tree in
    `encodeFrameKeyframeGridQ` (`pipeline.h:284-319`, `pipeline.cpp:2535-3012`):
    `encodeKeyframeGridNode` `:2914-2951` (64x64 NONE iff `has_rows && has_cols`
    else SPLIT; one-false gathered 2-symbol alias, both-false symbol-less
    SPLIT; 32x32 SPLIT; 16x16 NONE full 10-symbol CDF; children TL/TR/BL/BR,
    out-of-frame skipped); `encodeKeyframeGridLeaf64` `:2670-2790` (unchanged:
    TX_64X64 luma + TX_32X32 chroma, cfl=0, no filter-intra flag);
    `encodeKeyframeGridLeaf16` `:2792-2912` (`[skip=0][kf DC][uv DC cfl=1
    :2837][filter-intra flag 0 :2842-2845, allowed :5047-5059][TX_16X16 luma
    :2846-2849][U then V TX_8X8 DCT_DCT, UV_DC_PRED, edge counts
    :2875-2906]`; reference `entropy_coding.c:5423-5551` +
    `encode_partition_av1 :932-981`, `cfl_allowed :5032`,
    `common_utils.h:315-320`); `updatePartitionContextFull` at the leaf
    `:2936` (`entropy.h:663-678`, `entropy.cpp:2096-2104`; full-height
    `left[mi_row+i]`; old `updatePartitionContext` `&15` ring kept
    `entropy.cpp:2088-2094`; decoder `MAX_MIB_SIZE=32` ring
    `aom av1_common_int.h:1443-1453`/`:1541-1546`); `keyframeGridGeometryValid`
    `:2564-2585`, `keyframeGridLeafCount` `:2604-2612`; per-leaf DFS coeff/eob
    `:2987-2992`; `DcSignLevelCoeffNaT<N>` `entropy.h:818-830` (`<64>` 128 B
    unchanged; `<1024>` wide), `writeBlockCoeffs`/`readBlockCoeffs` templates
    `entropy.h:875-890`, `entropy.cpp:2535-2582`, explicit instantiations
    `:2840-2867`; `src/l20_api/av1_gpu_enc.cpp`: `genericGeometrySupported`
    delegates `:65-67`, `runKeyframeGrid` `:172-244`, create gate `:268-274`,
    routing `:390-399`, real recon dims `:422-440`; `tools/cli/cli_main.cpp`
    usage `:88-104`, version `:137-139`. Oracle: recursive independent l7
    read-back (`test_p4_3_keyframe_grid.cpp` 392 / 372 / 17,031 B; 7 cases /
    4,590 assertions; 128x64, 128x128, 176x168, 192x128, 176x144 17 leaves,
    1280x720 300 leaves, 80x64 5, 64x96 9, 32x32 4, 128x64 mono, 80x64 mono;
    per-leaf coeff/eob mismatch CHECK aggregated per block, `ecFrameCdfsEqual`
    `:274`, full-tile `odEcDecTell` `:280-282`) + ffmpeg 8.0.1 libdav1d AND
    libaom-av1 decode-and-recon equality; no compiled-SVT `write_modes_sb`
    symbol oracle. Artifacts: `structural_keyframe_176x144.obu` 7,315 B sha
    `193CE232...7145522C` + `keyframe_176x144_recon.raw` 38,016 B sha
    `7B8A7EAD...79FDD090`; `structural_keyframe_1280x720.obu` 241,216 B sha
    `50668072...9FCE6377` + `keyframe_1280x720_recon.raw` 1,382,400 B sha
    `456EBF84...F8EC4A88`; 2 additive `.obu` + 2 raws, totals 29 `.obu` + 17
    raws; old 27 `.obu` + 15 raws byte-identical; six goldens unchanged.
    Matrix PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3; new B-14/B-15); script 382
    / 365 / 24,050 B sha `6F0832B6...`; doc 68 / 58 / 13,961 B sha
    `DE086373...`. Geometry: `keyframeGridGeometryValid` admits 32x32, 48x48,
    64x80, 80x64, 64x96, 176x144, 1280x720 and refuses 72x64 / 64x72 (16x16
    leaf with one flag false); only 176x144 + 1280x720 have committed
    artifacts/decode rows; 48x48 and 64x80 are NOT in the read-back tests
    (message grouped them as read-back-tested; recorded). RED: compile C2039
    `keyframeGridGeometryValid`/`keyframeGridLeafCount`
    (`test_p4_3_keyframe_grid.cpp:62/63`, C3861 too); semantic 176x144 read NONE expected SPLIT
    got alias 0 -> HORZ + 1280x720 old `pAbove[64]` SIGSEGV; real decoders
    with `&15` context write: 176x144 libdav1d `diff=3439 first=22560` (row
    128,x=32), libaom 0 B; 1280x720 libdav1d `diff=29798 first=901152` (row
    704,x=32), libaom 0 B (root cause 32x32 at (32,64) read `left[16] =
    INVALID` -> ctx 8 vs `left[32] = 28` -> ctx 10; first seen on 64x80 row 64
    x=32); CLI gate 32,298 -> 32,299 assertions with artifacts absent.
    Mutations: M1 alias->0 (l6 7 cases / 4 passed / 3 failed, 4,521/4,590
    assertions (69 failed); CLI P4-3 29,709/30,625 (916 failed); dav1d
    `diff=4210 first=22528`); M2 no edge split (l6 861 failed, obu 9,007 B,
    `diff=4206 first=22528`); M3 `&15` clamp (l6 green, CLI 23,299/23,300,
    `diff=3439 first=22560`); M4 64-edge pred clamp (l6 green, CLI
    12,900/12,901, `diff=3734 first=11392`). GREEN: l6 pipeline 432/432 /
    571,836 (P4-3 7/4,590; was 428/634,023; +4 cases, -62,187 assertions =
    old flat 66,777 read-back replaced by 4,590 recursive assertions); cli
    10/10 / 281,462 (was 10/10 / 35,195; +246,267); l7 108/108 / 98,240;
    l8 51/51 / 7,774; l19 28/28 / 84,029; ctest 21/21 @ 377.44 s. Named
    deviations: forced tree only; 32x32/48x48/64x80/80x64/64x96 accepted but
    only 176x144/1280x720 have artifacts/decode rows; verbatim
    `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/`set_mi_row_col`
    not landed (composed equivalent); no new-geometry `.ivf` row; ABI `0.4.0`;
    stale `av1_gpu_enc.h:57` "64x64 only" comment recorded. README counts:
    P4-3 tail subsection (files, forced tree, leaf coding, geometry table,
    artifacts, RED/M1-M4, GREEN, deviations, handoff); P4 summary at
    `fbd3866` (six goldens, 29 `.obu` + 17 raws, matrix 39, ctest 21/21 @
    377.44 s, cumulative 2,833 nb). Handoff: P4-3b full-RD carried-state
    emission not started (txfm_partition/tx-size writers
    `entropy_coding.c:4486-4750`, `TX_MODE_SELECT` inter header bit, per-TU
    token chains + carried skip/tx_depth/txType/eob/coeff/recon; dtrace9:
    every chosen leaf skip=0; txDepth=1 on B leaf3, D leaves 2/3, D2 0/3,
    E 0..3, E2 0..3, F1 leaf3, F2 leaves 1/3 -> B/D/D2/E/E2/F1/F2 + recons
    move in the named re-baseline; A/C stay txDepth 0; 9 keyframes + forced
    `structural_inter_64*` unchanged unless the forced path is wired).
    P4-4 multi-tile and P4-6 F0 4-frame all-intra not reached; plans in the
    design doc P4-3 tail handoff `:1677-1714`.
46. P4-3b slices 1+2: l7 tx-size / txfm-partition writers + independent
    oracle (`c1d6ca4`, 2026-12-18 06:29:29 -0500) and TX_MODE_SELECT
    carried-state end-to-end emission for artifact B + MD-predictor finding
    (`03c417d`, 2026-12-18 06:57:22 -0500): slice 1 `src/l7_entropy/
    inter_symbols.{h,cpp}` `TxfmCtx` `inter_symbols.h:542-547`, `maxBlockWide`/
    `maxBlockHigh` `inter_symbols.cpp:1318`/`:1326` (entropy_coding.c:4427-
    4447), `txfmPartitionUpdate` `:1333` (:4449-4464), `getSqrTxSize` `:1289`
    (:4466-4484), `txfmPartitionContext` `:1344` (:4486-4508),
    `writeTxSizeVartx` `:1362` (:4510-4553), `setTxfmCtxs` `:1394`
    (:4555-4573), `getTxSizeContext` `:1406` (:4585-4618),
    `writeSelectedTxSize` `:1430` (:4620-4640), `codeTxSizeInter` `:1439`
    (:4663-4722; inter arm of av1_code_tx_size), tables `kEbSubTxSizeMap`
    `:1234-1240` (common_utils.c:73-88) / `kBlockSizeToTxSize` `:1241-1264`
    (:214-237), helpers `bsizeToTxSizeCat` `:1267` / `bsizeToMaxDepth` `:1278`
    / `txSizeToDepth` `:1306`; oracle `test_inter_symbols.cpp:2151`/`:2374`
    (2 cases / 10,010 assertions; hand sequences `:2168-2193`, read-back
    `:2290-2355`, exhaustive ctx `:2357-2373`, `codeTxSizeInter` arms
    `:2510-2620`); +293 nb; l7 110/110 / 108,250; ctest 21/21 @ 381.04 s; no
    artifact/golden/CLI change. Slice 2: header `InterFrameHeaderParams.
    txModeSelect` `bitstream.h:285-289`, trailing `txModeSelect`
    `bitstream.cpp:468-479`, `writeInterFrameHeaderV4Tx` `:629-633`,
    `assembleTwoFrameTUv4` `:783-804`, `FrameConfig.txModeSelect` ->
    `HD_TX_MODE_SELECT` `stream_writer.h:97-100`/`stream_writer.cpp:246-248`,
    P4-1 parser `test_p4_1_header_config.cpp:365-368`; carrier
    `InterCarriedState` `inter_decision.h:258-273`, `ClBlk.dq_tmp_*`
    `coding_loop_driver.h:312-317`, `fillClBlk` copy `inter_decision.cpp:
    2880-2908`, `decideInterBlock64` `:3145`/`decideInterGrid2x2` `:3241`
    optional carrier, l19 heap carrier `forced_inter_driver.cpp:381`;
    `InterSearchedLeafPlan.skip` `inter_emission.h:107-110`,
    `fillSearchedLeafCarriers` `inter_emission.cpp:148-180`, skip context
    `:511-516` (B leaf0 ctx 0, leaves 1/2/3 ctx 1), tx-size writers
    `writeSearchedInterLeafTxSize` `:49-55`/`:462-478`, txfm contexts reset
    0xFF `:55-58`/`:103-104`; `pipeline.cpp` carried path `carriedState`
    `:3354-3361`, `plan.skip` `:3483-3486`, chains `:3522-3556`, recon
    rebuild `:3574-3614`; B ledger: obu 236 B sha `EFB41736...4F4046` ->
    209 B sha `54E66FE7...A9ACB26` (byte 168 0x43 -> 0x28, byte 178 0x00 ->
    0x02 tx_mode_select, payload from 180), raw sha `E5505760...F508FC` ->
    `30ABD04D...561DD7`; matrix doc A-13 236 -> 209 (same 13,961 B, sha
    `DE086373...` -> `80BEAAD5...`); 28 other `.obu` + 16 other raws + 9
    keyframes + forced `structural_inter_64*` unchanged; six goldens diff 0;
    dtrace2..9 unmoved. RED: slice 1 compile C2039 `TxfmCtx`/C3861
    `writeTxSizeVartx` (`test_inter_symbols.cpp:2270`/`:2271`) + first run
    21 failed assertions; slice 2 artifact pin `REQUIRE(209 == 236)` (208
    before the arm split), libdav1d "Invalid data found" / libaom "Corrupt
    frame detected" (skip chains, swapped `writeSkip(ctx, skip)`), decoded F1
    vs carried recon 1,259/6,144, rebuild from carried dq + prediction
    0/6,144, syntax-only intermediate 12,288 B old recon 0 diffs. No mutation
    table in either commit. GREEN: l19 28/28 / 83,975 (-54), l8 51/51 / 7,774,
    l6 432/432 / 571,836, l7 110/110 / 108,250, cli 10/10 / 281,462; ctest
    21/21 @ 376.93 s; verify_decode4 -InterSearch2 64 F0/F1 6/6 planes
    CONTENT 1:1 (live re-run); matrix PASS 39. FINDING (recorded, NOT fixed):
    full-RD `cb.recon` (dtrace9 recon digests) != decode-side recon on
    fractional-MV right-column leaves; decoded F1 vs carried recon 1,259/6,144
    (leaf0 0; leaf1 Y 512/1,024 + U 192/1,024; leaf2 0; leaf3 Y 555/1,024;
    all +/-1); leaf1 skip=1 so l17 MD prediction (blk_org origins) disagrees
    with decoder/l19 predictor for 32x32 at x=32, half-pel MV (0,-36); same
    MV at x=0 matches; latent since P3-10 (dtrace9 recon pins never
    decoder-verified); fix moves recon/costs/decisions + all dtrace/artifact
    baselines -> own slice; committed B raw is the decode-side recon, carried
    skip/txDepth/txType/EOB/quant are the full-RD winner's; leaf2 recon still
    matches `cb.recon`. Handoff: D/D2/E/E2/F1/F2 (V6, heap carrier,
    txModeSelect=1, assembleTwoFrameTUv6(..., hp); each re-baseline + decode
    gate); C/C2 (compound carrier + multi-ref leaf tx-size chains); A blocked
    on TX_64X64 full-loop layout (P3-10 a3c6); depth-2 TX / rect TX / lossless
    not exercised; MD predictor own slice. Design anchors `:1716-1797` /
    `:1799-1931` (FINDING `:1850-1865`, ledger `:1867-1879`, handoff
    `:1908-1931`). README counts: P4-3b subsections + P4 summary at `03c417d`
    (six goldens, 29 `.obu` + 17 raws with B 209 B + raw `30ABD04D...`, ctest
    21/21 @ 376.93 s, matrix 39, l7 110/110 / 108,250, l19 28/28 / 83,975,
    cumulative P4 3,443 nb).
47. P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500): carried-state
    emission for the remaining 2x2-grid artifacts D (OBMC), D2 (WARPED), E
    (GM), E2 (GM ROTZOOM), F1 (IFS), F2 (inter-intra) with a named
    re-baseline; no new emission code - the slice-2 carried path is generic
    over the six grid drivers: per-driver heap `std::vector<pipeline::
    InterCarriedState> gridCarried(4)` -> `decideInterGrid2x2`, `hp.
    txModeSelect = 1`, existing `assembleTwoFrameTUv6(..., hp)` at
    `forced_inter_driver.cpp` D `:431`/`:511-512`/`:559`/`:562`, D2
    `:589`/`:667-668`/`:720`/`:723`, E `:754`/`:830-831`/`:885`/`:890`, E2
    `:912`/`:991-992`/`:1052`/`:1057`, F1 `:1074`/`:1151-1152`/`:1217`/`:1220`,
    F2 `:1237`/`:1317-1318`/`:1383`/`:1386` (anchors at `68a919d`; B driver
    unchanged `:308`/`:381-382`/`:422`). Tests (+64 added/-20 deleted nb, 4
    files): D/D2 gain `dumpIfEnv` (`P2_DUMP_OBMC`/`_RAW`,
    `P2_DUMP_WARPED`/`_RAW`; `test_p2_13_obmc_artifact.cpp:98`/`:109`,
    `test_p2_13b_warped_artifact.cpp:96`/`:107`) and compare a built 6,144 B
    raw vector (assertion count unchanged); F1/F2 pin the new 11-byte V6
    header bytes (F1 `...6d 90 00 00 02 00` -> `...6d 90 00 00 0a 00` at
    `test_p2_15_ifs_artifact.cpp:137-139`; F2 `...43 64 00 00 00 80` ->
    `...43 64 00 00 02 80`). Carried state: D leaves 2/3 txDepth1, 0/1
    skip=1; D2 0/3 txDepth1 + OBMC leaf3, 1/2 skip=1; E all four txDepth1
    (TL GLOBALMV TRANSLATION + 3 NEARESTMV); E2 all four GLOBALMV ROTZOOM
    (warp predictor from carried `blk.wm[0]`), all txDepth1; F1 leaf3
    txDepth1/leaf2 depth0/leaves0,1 skip=1; F2 leaf0 depth0, leaf1 skip=1
    depth1, leaf2 depth0, leaf3 depth1. Rebuild recon = emitter prediction
    over the carried leaf grid + inverse transforms of the carried dq;
    decoded F1 == emitted raw 0 differing on libdav1d and libaom
    (byte-identical, 12,288 B). RED: E `REQUIRE( 962 == 1630 )`; E2
    `REQUIRE( 1165 == 1724 )`; F1 `REQUIRE( 209 == 234 )`; F2 `REQUIRE( 307
    == 323 )`; D/D2 same-size pin (1 failed of 3 each; fresh 225 vs 272,
    261 vs 301). M1 (D `hp.txModeSelect = 0`): header byte 178 0x02 -> 0x00;
    D test `CHECK( (unsigned)tu[i] == (unsigned)artifact[i] )` at
    `test_p2_13_obmc_artifact.cpp:116` `values: CHECK( 0 == 2 )` (1 failed /
    6,414; oracle assertions pass); mutated stream decodes (libdav1d exit 0,
    12,288 B) but F1 differs 2,422/6,144 vs committed OBMC raw; reverted.
    Ledger (12 goldens): obmc 272 B `16CAA0FA...E838F4` -> 225 B
    `477738F3...87CF74B`; warped 301 B `118EB42B...6263AF` -> 261 B
    `DE381FFA...AFE8BF`; gm 1,630 B `840E1244...551AC` -> 962 B
    `05F29FE3...061129`; gm_rot 1,724 B `EC6C177E...FD50B2` -> 1,165 B
    `93282BCB...0D50B2`; ifs 234 B `86FAF15F...A76CA` -> 209 B
    `4221EFCC...A76CA`; interintra 323 B `5D47245B...2ECFFE` -> 307 B
    `DCE37900...2ECFFE`; raws: obmc `82354F1D...` -> `AC5561A2...`; warped
    `11229C2F...` -> `FCCACEE3...`; gm `0062BD88...` -> `6B672D56...`;
    gm_rot `53435F4E...` -> `6CD67F52...`; ifs `BD54CF5B...` -> `C561C2ED...`;
    interintra `4B27786B...` -> `8AC78D68...` (full 64-hex in the slice 3
    section). 23 other `.obu` + 11 other raws + 9 keyframes + forced
    `structural_inter_64*` + A/B/C/C2 unchanged; six goldens diff 0; dtrace2..9
    unmoved (E oracle pins fullCost 399,226,140 and 655,998,313 / 492,854,633
    / 353,333,054 pass); matrix doc 68/58/13,960 B sha `412BD12C...D9F274`
    (A-16..A-21 `:29-34`, B-05/B-06 `:44-45`; script unchanged 382/365/24,050
    B `6F0832B6...`); matrix PASS 39. GREEN: l19 28/28 / 82,620 (was 28 /
    83,975 at `03c417d`; -1,355 = D -47, D2 -40, E -668, E2 -559, F1 -25,
    F2 -16; D/D2 edits alone -87 -> 83,888, then E/E2/F1/F2 -1,268; same 28
    cases - Lead's "+2 oracle?" is NO); l6/l7/l8/cli unchanged; ctest 21/21 @
    379.31 s; verify_decode4 -InterSearchO/W/G/G2/F/II 64 exit 0 CONTENT 1:1
    (live re-run at this docs pass); +35 non-test src nb (forced_inter_driver
    .cpp; -6 deleted), cumulative P4 3,478 nb. Design slice 3 `:1908-2018`
    (RED `:1941-1948`, M1 `:1950-1956`, ledger `:1958-1984`, tests/gates
    `:1986-1993`, NB `:1995-1998`, handoff `:2000-2018`); design doc 2,018 /
    1,856 / 160,439 B. Handoff: C/C2 (V5 compound carrier + multi-ref leaf
    chains), A (TX_64X64 full-loop layout a3c6), depth-2/rect/lossless not
    exercised, MD-predictor own slice. Next slice (in flight): A + C/C2
    together - A and C frame 1 share the single 64x64 leaf (NEWMV (4,-32),
    shared `inter_search64_recon.raw`); C/C2 frame 2 single 64x64 compound
    leaf; TX_64X64 carried quant in the compact 32x32 token domain
    (`fwdTxfm2d64x64N2` + `handleTransform64x64N2N4` repack, `scan32x32`, dq
    32x32 raster -> expand dq 32x32 to 64-stride + `invTxfm2dAdd64x64`, emit
    quant via `scan32x32` + `writeBlockCoeffs(TX_64X64)`); working tree dirty
    with that WIP during this pass; anchors are `git show 68a919d:<file>`
    blobs. AGENTS.md's "+732 from added F1/F2 checks" is not supported by the
    commit message/blobs (see the `68a919d` count notes). README counts: P4-3b
    slice 3 subsection + P4 summary at `68a919d` (six goldens, 29 `.obu` + 17
    raws with D..F2 new sizes/shas, ctest 21/21 @ 379.31 s, matrix 39, l19
    28/28 / 82,620, cumulative P4 3,478 nb, next A + C/C2).
48. P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500): carried-state
    emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17
    re-baseline; all ten searched artifacts (A, B, C, C2, D, D2, E, E2, F1,
    F2) are now carried-state TX_MODE_SELECT streams. KEY CORRECTION: the
    full-loop TX_64X64 quant is ALREADY in the compacted 32x32 token domain
    (`estimateTransformN2` -> `handleTransform64x64N2N4` repacks rows 1..31;
    `defaultScan32x32` reads 1024 token positions; quant/dq are 32x32
    rasters), so no emission-domain fix was needed: expand the carried 32x32
    dq into a 64-stride buffer for `invTxfm2dAdd64x64` and emit the carried
    32x32 quant with `scan32x32` / `writeBlockCoeffs(TX_64X64)`. Landed:
    `decideInterCompoundBlock64` optional trailing `InterCarriedState*
    carried` (`inter_decision.h:291-293`, forwarded at `inter_decision.cpp:
    3195-3199`); A `encodeSearchedInterFrame` `forced_inter_driver.cpp:194`
    heap `gridCarried(1)` `:270-271` + `assembleTwoFrameTUv4(..., 64, 1)`
    `:298`; C/C2 shared `encodeSearchedInter3Frame` `:1444` with
    `gridCarried(2)` `:1516`, frame 1 `decideInterBlock64` `:1518`,
    `fillMultiRefPlan` `:1403`/carried copy `:1425-1438`, frame 2
    `decideInterCompoundBlock64` `:1609`, `h1.txModeSelect = 1` `:1646`,
    `h2.txModeSelect = 1` `:1654`, `assembleThreeFrameTUv5` `:1658`;
    `InterSearchedMultiRefPlan` carried fields `inter_emission.h:178-191`;
    trailing `int skip = 0` on `writeSearchedInterLeafSymbols`
    `inter_emission.h:45-48` (`:396-415`, `writeSkip :415`) and
    `writeSearchedInterMultiRefLeafSymbols` `:193-194` (`:620`, `m.skip`/
    `writeSkip :655`/`:661`); `pipeline.cpp` single-leaf branch lumaB==64:
    carried detection `:3157-3193` (`assert(!carriedState || carryTxDepth ==
    0)` `:3193`), TX_64X64 compact chain `:3259-3288`, chroma `:3290-3320`,
    symbol block with `carrySkip` `:3322-3345`, `writeSearchedInterLeafTxSize
    (w, BLOCK_64X64, 0, carrySkip, 16, 16)` `:3346`, carried chains
    `:3342-3360`, recon `:3377-3395`. Carried state: A/C frame 1 NEWMV
    mv(4,-32) pred (0,0) drl 0 LAST, skip=0 txDepth=0 eob y/u/v 466/56/1
    cntNz 466; C frame 2 skip=1 txDepth=0 eob 0/0/0 (cand 2 average, full
    cost 440,606); C2 frame 2 skip=1 txDepth=0 eob 0/0/0 (cand 3
    comp_group_idx 1 COMPOUND_DIFFWTD mask_type 0, full 545,849 / fast
    379,919 unchanged). FINDING: old fixed-chain raw != full-RD winner's
    recon; new A/C F1 raw (decode-side recon) differs old in 1,999/6,144
    bytes; fresh streams decode A/C F1 12,288 B, C/C2 18,432 B on libdav1d
    and libaom identical, 0 differing vs rebuilt raw; C/C2 F1 == A F1 0
    diffs; x=0 prediction parity holds; slice-2 right-column +/-1
    MD-predictor finding stands separately (task-69 / P4-3c). G2 cmp 16/17
    re-baseline (`main_rdo.c:3117-3126`, `:3230-3240`): C lumaFastDist
    3711680/3720592/348496/318656/530288/3024288 ->
    3679088/3708368/344528/310144/511664/2982720; C2
    1834576/6279360/348496/654976/249680/1532800 ->
    1823280/6243184/344528/655696/258288/1559856 and cands 4..6 mv
    0x00040000 -> 0x00040008 (C cands 4..6 stay 0x00060008); expected_rdo
    6,615 lines, 672,981 -> 672,983 B, sha `53897685...3FDF0F` ->
    `CC0AE101...FB57E6`, exactly rows 6518/6551; golden_rdo reproduces the
    file byte-identically; other five goldens diff 0; dtrace2..9 unmoved.
    Ledger: A 201 B `E734EBFB...5AC62A5F` -> 194 B `32FA4A99...A15D7E8`; C
    218 B `5EA64EAC...6C82E413` -> 211 B `9C2EE299...BE7859E`; C2 219 B
    `7B137ACD...EB810509` -> 212 B `9A80DB6A...6FEC39C2`; raws A/C
    `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`, C `F1B7E76B...F64E1D54`
    -> `B63A201D...6D225766`, C2 `1F0D56A4...4A3276A0` -> `A663B7F4...34D5AC8`;
    matrix doc rows A-12 201->194, A-14 218->211, A-15 219->212, sha
    `412BD12C...D9F274` -> `377D4ED3...DBDE4` (size stays 13,960 B); 26
    other `.obu` + 14 other raws unchanged. RED: A `REQUIRE( 194 == 201 )`,
    C `REQUIRE( 211 == 218 )`, C2 `REQUIRE( 212 == 219 )`; first rebaseline
    C 12 failed (6 lumaFastDist + 6 fastCost), C2 18 failed (6 lumaFastDist
    + 3 mv 262144 vs 262152 + 6 fastCost + 3 fastLumaRate 8193->10149,
    9785->11741, 4513->6469); all three fresh streams decoded immediately.
    M1 (A `assembleTwoFrameTUv4(..., 64, 0)`): keeps 194 B, flips header
    byte 178 0x02 -> 0x00, `test_forced_inter_driver.cpp:268`
    `CHECK( 0 == 2 )` and `:395` `CHECK( 2 == 0 )` (2 failed / 6,574);
    mutated stream decodes (libdav1d exit 0, 12,288 B) but F1 differs
    4,446/6,144; reverted. GREEN: l19 28/28 / 82,592 (was 82,620; -28 = A
    -14 [artifact and re-assembly TU loops 201->194 twice], C -7, C2 -7;
    same 28 cases); l6/l7/l8/cli unchanged; ctest 21/21 @ 382.52 s;
    verify_decode4 -InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64
    exit 0 CONTENT 1:1; libaom null decode exit 0 every row; matrix PASS 39;
    GATE 920,805 B diff 0; golden_rdo == expected_rdo sha equal. NB:
    non-test src +187 added / -51 deleted (net +136); tests +67 added / -3
    deleted (2 files: test_forced_inter_driver.cpp, test_p2_12_compound_
    artifact.cpp; no test_p2_13 change); main_rdo.c 15 changed lines (net
    0); cumulative P4 3,478 + 187 = 3,665 nb. Design slice 4 `:2000-2154`
    (finding `:2056-2062`, G2 `:2064-2078`, ledger `:2080-2095`, RED
    `:2097-2109`, M1 `:2111-2119`, tests `:2121-2127`, NB `:2129-2133`,
    handoff `:2135-2154`); design doc 2,154 / 1,981 / 168,484 B. Handoff:
    P4-3b remaining = MD-predictor parity slice (task-69 / P4-3c in flight),
    txDepth-2 chains, rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/
    P4-10/P4-12 -> P5 -> P6 -> P7. README counts: P4-3b slice 4 subsection
    + P4 summary at `63f6f4f` (six goldens incl. rdo 672,983/6,615 sha
    `CC0AE101...FB57E6`, 29 `.obu` + 17 raws, ctest 21/21 @ 382.52 s,
    matrix 39, l19 28/28 / 82,592, cumulative P4 3,665 nb). Doc-pair
    handoff note "A/C/C2 + expected_rdo at 63f6f4f" supersedes the slice-2/3
    "A blocked on TX_64X64 layout" statements (kept as history).
49. P4-3c (`6f7fde0`, 2026-12-18): full-RD recon parity with the decode-side
    recon (task-69); P3/P4 parity gap CLOSED for all ten searched artifacts.
    ROOT CAUSE: prediction already decoder-conformant (MDS3 pred ==
    emitted/committed pred 0/1024 for B leaf1/leaf3; mdpred == committed raw
    for skip leaf); three defects in `src/l6_pipeline/md_core.cpp`: (1)
    `updateTxCandBf` (ref `product_coding_loop.c:5148-5220`) never copied
    recon from the depth-1/2 scratch, so txDepth1/2 winners kept depth-0
    trial recon (B leaf3 Y 555/1024 apart); (2) `full_cost` skip/skip_mode
    adoption (ref `rd_cost.c:1349-1470`) left recon at the non-skip
    reconstruction while decoded recon is pred (B leaf1 Y 512/1024, U 192/1024
    apart); (3) TX_64X64 full-loop inverse did not expand compacted 32x32 dq
    (landed `invTxfm2dAdd64x64` is the 4096 full-raster form; ref facade
    `inv_transforms.c:2615-2628` compacts), so A / shared A/C/C2 frame-1
    leaf reconstructed Y wrong and spatial-SSE cost moved (row0 A Y
    `33a7bc95...` vs raw `0e64a5af...`; fullDist 722,080 -> 680,224; fullCost
    96,060,958 -> 90,703,390; cand fullCosts 396,358,941 -> 366,837,406 and
    96,060,958 -> 90,703,390). FIX (`md_core.cpp` +49/-1 nb):
    `invTransformReconWrapper:3919` expands the compacted 32x32 dq into a
    zeroed 64x64 raster before `invTxfmAddStagingHb:3935`; `updateTxCandBf:4597`
    copies the chosen depth's luma recon into `cand_bf->recon` (named
    deviation vs reference); `fullLoopCore:5448` after `flWriteBackCostCand`
    resets inter recon Y/U/V to pred when `block_has_coeff == 0` (chroma only
    when `mds_do_chroma`). RED: B oracle
    (`test_forced_inter_driver.cpp:662-692`, +12 checks) 6,626 asserts / 3
    failed (leaf1 lumaDiff 512, uDiff 192; leaf3 lumaDiff 555); A oracle
    (`:426-449`, +3 checks) chosenCost `CHECK(96060958 == 90703390)` +
    lumaDiff 1,610; A chosenCost pin `:340` -> 90,703,390. MUTATIONS killed:
    M1 drop depth recon copy -> B lumaDiff `CHECK(555 == 0)` li3; M2 drop
    skip reset -> B lumaDiff `CHECK(192 == 0)`, uDiff `CHECK(192 == 0)` li1;
    M3 drop 64x64 expansion -> A lumaDiff `CHECK(1610 == 0)`, chosenCost
    `CHECK(96060958 == 90703390)`. RE-BASELINE: dtrace9 Section 19 21 rows
    changed net 0 lines (row 6,587 A + 20 recon-hash rows 6,589/6,591/
    6,593-6,597/6,599-6,607/6,609/6,611/6,613/6,615); expected_rdo 6,615
    lines / 672,983 B sha `CC0AE101...FB57E6` -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`;
    golden_rdo reproduces byte-identically. All 29 `.obu` + 17 raws
    byte-identical to `63f6f4f`; dtrace2..8, cmp 16/17 unchanged; GATE
    920,805/442 sha `8F022E82...` and other 4 goldens diff 0; matrix doc
    byte-identical; matrix PASS 39. All 29 dtrace9 recon digests (Y/U/V)
    independently equal the committed decode-side raw region hashes. GREEN:
    l19 28/28 / 82,607 (+15; was 82,592); l6 432/432 / 571,836; ctest 21/21 @
    378.57 s; ten decode gates all exit 0 CONTENT 1:1. NB: non-test src +49
    added / -1 deleted (net +48); tests +67/-2; main_rdo.c 21 changed lines
    net 0; expected_rdo 21 changed lines; cumulative P4 non-test src added
    3,665 + 49 = 3,714 nb. Design P4-3c `:2156-2298`; design 2,298 / 2,114 /
    177,722 B (+144 lines / +133 nb). DEVIATIONS: 64x64 expansion is in the
    l6 8-bit wrapper only (HBD TX_64X64 unchanged, 10-bit unwired); port
    `cb.recon` for skip-adopted blocks is the decode-side pred; spatial-SSE
    cost move confined to TX_64X64 leaf, no decision/rate/artifact byte
    moved. Pre-existing ungated observation (not gated, unchanged, for
    generator owner): standalone `golden_mdcore` stdout (binary from
    2026-11-15, deterministic) differs from `expected_mdcore.txt` in 20
    "una" pool-index rows (e.g. 39,543,540 vs 441,492,212); replay test
    checks only prc/nic0/mbd/essc and passes 432/432. HANDOFF: P4-6 F0
    (4-frame all-intra session loop + slot table + RPS header + multi-frame
    stream/CLI, in flight; task-72) -> F1 low-delay P -> P4-4 multi-tile ->
    P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
    README counts: P4-3c subsection + P4 summary at `6f7fde0` (six goldens
    incl. rdo 672,983/6,615 sha `a1d5f09b...acd94885`, 29 `.obu` + 17 raws
    unchanged, ctest 21/21 @ 378.57 s, matrix 39, l19 28/28 / 82,607,
    cumulative P4 3,714 nb). Old dtrace9 case-0 values (96,060,958 /
    722,080 / `33a7bc95...`) and old expected_rdo sha `CC0AE101...FB57E6`
    in the P2/P3/P4-3b histories stay as history; this item is the current
    state at `6f7fde0`.
50. P4-6 F0 (`8e85786`, 2026-12-18): 4-frame all-intra multi-frame session
    (task-72), first multi-frame milestone. Commit 23 files +1,441/-160;
    new `golden_p4rps` 6 rows / 233 B sha
    `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`
    (`sps 11 0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6 10 d9 00 00 00 40`;
    4 rows `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0`, f 0..3; pure oracle
    RPS from the pinned reference table - `static av1_generate_rps_info` is
    not extracted as compiled SVT, named fallback; sps/fhdr from
    `svtd_p4_write_sps` + `wb` bits probe); new artifact
    `structural_f0_4frame.obu` 658 B sha
    `ad6a430a6ac5497d3d126bdf7d2d17008ef7407e603c796b61718cfe25668915` (TU
    sizes f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143) +
    `f0_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
    `e80e464293a7f5d149dedc9a996cd7fe86eab0b66a9476a41cf20e8c32ea3a39`;
    all 29 prior `.obu` + 17 prior raws byte-identical -> 30 `.obu` + 18
    raws; `expected_primitives.txt` untouched; other six goldens diff 0.
    PORT: l6 `RpsHeaderState` + `rpsHeaderState` (`pd_driver.h:459`/`:472`,
    impl `pd_driver.cpp:2733`, all-intra projection `:2735`: refresh 0xFF,
    is_ref 0, ref lists 0, show_frame 1 / has_show_existing 0, primary_ref
    NONE 7, ref_dpb_index 0; refs `pd_process.c:1933`/:1924-1926/:1482-1494/
    :1946-1953, `resource_coordination_process.c:411`,
    `pic_manager_process.c:866/871`, `entropy_coding.c:3394`/:3399-3402);
    l8 `assembleFrameTu` (`stream_writer.h:160`, impl `stream_writer.cpp:373`)
    = TD + [SPS when KEY_FRAME] + OBU_FRAME, SPS repeated per KEY_FRAME
    (`packetization_process.c:779-785`), `assembleStream` untouched; l19
    `f0FourFrameSources` + `encodeF0FourFrame` (`forced_inter_driver.h:371`/
    `:373`, impl `:1692`/`:1723`) = 4 CS4-derived 64x64 4:2:0 frames (base,
    down, right, down+right), pinned keyframe walk, fresh default CDFs per
    KEY_FRAME, per-frame RPS -> FrameConfig -> assembleFrameTu; session/ABI
    (`av1_gpu_enc.cpp` + header): `gop_size == 1` legacy single-frame
    `still_picture=1` unchanged, `gop_size == 0` multi-frame all-intra
    (`emitAllIntraFrame:104`; send `:388`, receive `:477`: one TU/frame with
    pts, then AGAIN until flush `send_frame(NULL,NULL,NULL,NULL,0)`, then EOF;
    send after flush = state error; recon = last sent frame; version stays
    0.4.0; `gop_size > 1` refused until F1); CLI (`tools/cli/cli_main.cpp:227-265`):
    N>1 y4m -> `gop_size=0` multi-frame (was exit 4), single-frame
    byte-identical; `.obu` TU concat, `.ivf` one IVF frame/TU frameCount N
    (738 B = 32 + 4x12 + 658), `--recon` per-frame concat.
    RED: compile C2039 `RpsHeaderState` + C3861 `rpsHeaderState`; C2039
    `assembleFrameTu`; l19 `REQUIRE( readFileBytes(...) )` false (5 asserts:
    4 passed / 1 failed); prior tree two-frame y4m exit 4 + C ABI second
    send refused. MUTATIONS killed: M1 refresh mask 0xFF->0x01 (l6
    `CHECK(1 == 255)` x4 frames x2 sites, 8 failed/80); M2 SPS
    still_picture forced 1 (l8 `CHECK(16 == 0)`); M3 no SPS on KEY_FRAME (l8
    `REQUIRE(12 == 23)`); M4 gop_size 0 refused (cli 2 cases fail); M5 CLI
    forces gop_size 0 for single-frame (CLI 64x64 gate `CHECK_EQ(0,16)` obu
    byte 2 + IVF byte 44+i, 2/386). GREEN: l6 433/433 / 571,916 (+80); l8
    53/53 / 7,823 (+2/+49); l19 29/29 / 107,953 (+1/+25,346); cli 12/12 /
    307,431 (+2/+25,969); l7 110/110 / 108,250 unchanged; ctest 21/21 @
    379.07 s. DECODE: `-F0AllIntra 64` (renamed from `-F0`; PowerShell $f0
    collision) libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1 ("F0
    CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"); libaom-av1
    null decode exit 0 + content 0 differing; ffprobe 4 frames; matrix PASS
    42 FAIL 0 SKIP 0 (A 22 / B 17 / C 3; A-22 `:35`, new B-04 `:44`, B-05
    `:45`, old B-04..B-15 -> B-06..B-17; doc 68 -> 72 lines, 13,960 ->
    15,845 B, sha `377D4ED3...` -> `0D8EFDFC...`, +18/-14; script 460/440/
    28,598 B; verify_decode4 1,238/1,189/61,490 B); golden_p4rps reproduces
    byte-identically. NB: non-test src +407 added nb (deleted -80/-16 on API
    files; net +310); tools/cli +69; tests +473; generator +63 + 6 rows;
    tools +146; CMake +4; matrix doc +18/-14; design +208 lines/+195 nb;
    cumulative P4 non-test src 3,714 + 407 = 4,121 nb (CLI +69 more).
    DEVIATIONS: pure-oracle RPS (named fallback); only 64x64 4:2:0 F0
    committed/gated (session/CLI works for any supported geometry,
    uncommitted); all-intra KEY_FRAME only (no INTRA_ONLY multi mode, no
    inter/P); gop_size > 1 refused until F1; trivial F0 slot table (each
    keyframe refreshes all 8 slots/resets ref-mgmt - no DPB reuse);
    primary_ref 7 intra-only, inter primary-ref selection is P4-5/F1; RPS
    recomputed per frame with fresh default PdCtx; CLI bad-input two-frame
    expectation 4 -> 0; gop_size 4 refused. Pre-existing ungated observation:
    standalone `golden_mdcore` stdout still differs from
    `expected_mdcore.txt` in 20 "una" rows; unchanged, not gated.
    HANDOFF: F1 low-delay P (task-74, in flight) -> P4-4 multi-tile -> P4-7
    RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7. Design
    P4-6 F0 `:2300-2506`; design 2,506 / 2,309 / 190,606 B. README counts:
    P4-6 F0 subsection + P4 summary at `8e85786` (seven goldens incl. p4rps
    6/233 B sha `d553e50c...`, 30 `.obu` + 18 raws, matrix 42, ctest 21/21
    @ 379.07 s, l6 433/433 / 571,916, l8 53/53 / 7,823, l19 29/29 / 107,953,
    cli 12/12 / 307,431, cumulative P4 4,121 nb). This item supersedes the
    "P4-6 F0 in flight / 29 `.obu` + 17 raws" notes in the P4-3b/P4-3c
    histories (kept as history); `golden_p4rps` and the F0 artifact also
    added to the reference/oracle tables above (forward-fix).
