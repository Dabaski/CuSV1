# The layer stack - how everything works

Orientation doc for CuSV1, the port. Symbol-by-symbol provenance lives in
`docs/provenance.md`; the golden generator's own inventory in
`tools/golden_gen/README.md`; the bitstream path in `docs/bitstream.md`;
decoder-acceptance status in `docs/decode_conformance.md`. Standing rules
(TDD, citation rule, REFERENCE PINNING, bench-before/after) live in
`AGENTS.md`.

## The stack at a glance

```
l0_core    shared minimal types
l1_pixels  strided pixel buffers
l2_gpurt   NVRTC JIT + CUDA driver-API runtime
l3_transforms   transforms + quantizer     (host + GPU twins)
l4_intra        intra prediction          (host + GPU twins)
l5_motion       SAD + searched ME         (host; GPU at 4x4/8x8)
l6_pipeline     composition + decision    (host + GPU frame paths)
l7_entropy      entropy coder + symbols   (host, gate-exact)
l8_bitstream    raw-bit writer + OBU      (host, gate-exact)
l9_analysis     content analysis + temporal filter
                                       (host; AN/TF/PU/SUB + hbd twins)
l10_filters     deblock/CDEF/restoration/grain
                                          (host; DF/CDEF/LR/GR, not wired)
l11_resize      resize 1D kernels         (host; AN21)
l12_convolve    convolution + interp filters (host; CV1/IP1)
l13_palette     palette + k-means + segmentation (host; PAL1/SEG1)
l14_utility     block geometry + utilities (host; U1)
l15_rc          rate-control tables + arithmetic (host; RC1/RC2)
l16_rdo         rate-estimation + trellis + symbol costs + mode config
                                       (host; RE1-RE7 + P2-6 inter rate fill
                                       + P2-7 pred-context/fast-cost + P2-8
                                       refinement drivers/InjNsDrivers; P2-6
                                       wired into l6; P2-9/P2-10/P2-11 add
                                       no l16 code, P2-12b adds md_slices2.h
                                       wedge carrier fields; P2-12c fixes
                                        UNIDIR_COMP_REFS 2 -> 4; P2-13a fixes
                                        the OBMC subpel USE_8_TAPS arg 2 -> 3;
                                        P2-13b/P2-14a/P2-14b touch no l16
                                        source; P2-15a/P2-15b touch no l16
                                        source; P3-1 adds rd_cost + the W25
                                        TX-domain fix; P3-2 touches no l16
                                        source; P3-2b/P3-3 extend
                                        rd_cost/rate_est/inter_ctx; P3-4
                                        touches only rd_cost.h (full_loop.h
                                        include + duplicate kComponent*
                                        drop); P3-5 touches no l16 source;
                                        P3-6 touches no l16 source (TX
                                        search lives in l6 md_core; l16 cost
                                        helpers reused); P3-7a touches no
                                        l16 source (l7 InterFc + l6 bridge;
                                        initFrameRateTables reused; tests
                                        only))
l17_inter       inter-prediction compound/distwtd/scale + sr convolve
                                       (host; MC1 + P2-8a refinement helpers
                                       + P2-9a model_rd/psy/switchable-rate
                                       + P2-9b IFS/dispatcher; P2-10a/P2-11
                                       consume them from l6; P2-12b fixes the
                                       64x64 DIFFWTD tempMask; P2-12c2 adds
                                       the DIFFWTD mask_type oracle replay;
                                        P2-13a closes the l17 199/165,818
                                        audit; P2-13b/P2-14a touch no l17
                                        source; P2-14b fixes
                                        gmGetParamsCost/upscaleWmParams in
                                        l17_inter_cost.cpp + adds the gm cost
                                        tests; P2-15a/P2-15b touch no l17 source)
l18_picmgmt     picture management + threading
                                        (host; A10P/A10Q/A10R/A10S; P2-12c
                                        flags cdfavg UNIDIR_COMP_REFS = 9;
                                        P2-12e fixes it 9 -> 4; P2-13b/P2-14a/
                                        P2-14b/P2-15a/P2-15b touch no l18 source)
l19_encoder     M1 seam: forced-inter + P2-10b/P2-11b/P2-12b/P2-12d/P2-13a
                                       + P2-13b/P2-14a/P2-14b/P2-15a/P2-15b drivers
                                       (host; M1-a4b/a4c + P2-10b/P2-11b/
                                       P2-12b/P2-12d/P2-13a/P2-13b/P2-14a/
                                       P2-14b/P2-15a/P2-15b; P3 touches no
                                       l19 source (P3-1..P3-7a); tests only)
l20_api         P4-8 Av1GpuEnc C ABI session + P4-2 level + P4-3 generic
                                       all-NONE keyframe SB-grid geometry
                                       surface + P4-3 tail recursive
                                       keyframe partition tree (host;
                                       single-frame keyframe, 64x64 pinned
                                       decision walks + generic tree for other
                                       supported geometries incl. 176x144/
                                       1280x720, 4:2:0 + mono, version 0.4.0;
                                       P4-8; P4-2/P4-3 at 4d79008; P4-3 tail
                                       at fbd3866; P4-3b touches no l20_api;
                                       P4-3c touches no l20_api; P4-6 F0 at
                                       8e85786 adds the gop_size 0/1 multi-frame
                                       session + flush/EOF; P4-6 F1 at 4c8d63b
                                       adds the gop_size > 1 low-delay P session
                                       (64x64 4:2:0 q100 30fps level 0 only;
                                       same queue/flush/EOF; ABI stays 0.4.0; P4-4
                                       5649b5a adds multi-tile keyframes
                                       (tile_cols_log2/tile_rows_log2 tail fields;
                                       single-frame gop_size==1 full-SB uniform
                                       tiles only; F0/F1 with tiles refused)); P4-9
                                       7f88cd6 adds keyframe lossless (qp 0 /
                                       --lossless; coded_lossless q0 header, no
                                       l20 field changes, ABI stays 0.4.0;
                                       lossless low-delay P / multi-tile /
                                       non-multiple-of-64 refused))
tools/cli       P4-8 av1_gpu_cli (y4m in -> .obu/.ivf out; --qp/--recon/
                                       --bench/--version; P4-2 --level N,
                                       --sps-max WxH; exit codes 0/2/3/4/5;
                                       ctest target cli = #21; P4-3 generic
                                       keyframe geometries; P4-3 tail
                                       recursive tree + 176x144/1280x720;
                                       P4-3b/P4-3c touch no cli source; P4-6 F0
                                       8e85786 N>1 y4m -> gop_size=0 all-intra
                                       multi-frame, .obu concat TUs, .ivf one
                                       frame/TU, --recon per-frame concat; P4-6
                                       F1 4c8d63b --gop N (2..255) low-delay P,
                                       without --gop multi-frame stays F0; P4-4
                                       5649b5a --tiles CxR (power-of-two counts;
                                       1x1 == single-tile path; multi-frame y4m /
                                       --gop with --tiles refused exit 4); P4-9
                                       7f88cd6 --lossless == --qp 0 (64x64 CS4 /
                                       128x128 grid / F0 2-frame; --lossless +
                                       non-zero --qp usage exit 2; lossless
                                       --gop / --tiles / non-mult-64 refused
                                       create exit 4))
                          |
             tools/golden_gen (the gate; golden_p4hdr since P4-1;
                                       golden_p4lvl since P4-2; golden_p4rps
                                       new at P4-6 F0 8e85786 (6 rows / 233 B
                                       sha d553e50c...); golden_p4rps_f1 new at
                                       P4-6 F1 4c8d63b (11 rows / 435 B sha
                                       624b924b...); golden_p4tile new at P4-4
                                       5649b5a (8 rows / 9,934 B sha 387accfb...);
                                       NINE goldens diff 0; 33 .obu + 21 raws at
                                       5649b5a (31 prior .obu + 19 prior raws
                                       byte-identical to 4c8d63b;
                                       expected_primitives untouched); new
                                       structural_keyframe_128x128_tiles2.obu
                                       4,278 B + keyframe_128x128_tiles2_recon.raw
                                       24,576 B, structural_keyframe_256x128_tiles4.obu
                                       8,643 B + keyframe_256x128_tiles4_recon.raw
                                       49,152 B; all ten searched artifacts
                                       TX_MODE_SELECT; rdo 672,983 B / 6,615 sha
                                       a1d5f09b... from P4-3c; P4-3b/P4-3c/P4-6
                                       F0/F1/P4-4 add no main-GATE rows; P4-9
                                       7f88cd6: golden_p4lossless new (14 rows /
                                       2,428 B sha 9338ef8d...; fixup e0c4edc
                                       makes the WHT eob deterministic, expected
                                       file unchanged); TEN goldens diff 0; 36
                                       .obu + 24 raws at e0c4edc (33 prior .obu +
                                       21 prior raws byte-identical to 5649b5a;
                                       expected_primitives untouched); new
                                       structural_keyframe_lossless_64.obu 601 B
                                       + keyframe_lossless_64_recon.raw 6,144 B,
                                       structural_keyframe_lossless_128.obu
                                       9,884 B + keyframe_lossless_128_recon.raw
                                       24,576 B, structural_f0_lossless_2frame.obu
                                       3,134 B + f0_lossless_2frame_recon.raw
                                       12,288 B; all ten searched artifacts
                                       TX_MODE_SELECT; rdo 672,983 B / 6,615 sha
                                       a1d5f09b... from P4-3c; P4-3b/P4-3c/P4-6
                                       F0/F1/P4-4/P4-9 add no main-GATE rows)
             tools/verify_stream.ps1 + conformance_matrix.ps1 (P4-11 matrix;
                                       P4-3 tail matrix 39 rows at fbd3866;
                                       P4-3b re-baselines A-13 236 -> 209 at
                                       03c417d, A-16..A-21 + B-05/B-06 at
                                       68a919d and A-12/A-14/A-15 at 63f6f4f;
                                       P4-3c 6f7fde0 leaves all 29 .obu + 17
                                       raws and the matrix doc byte-identical;
                                       P4-6 F0 8e85786: matrix PASS 42 (A 22 /
                                       B 17 / C 3; A-22 + new B-04/B-05, old
                                       B-04..B-15 -> B-06..B-17), matrix doc 72
                                       lines / 15,845 B sha 0D8EFDFC...; script
                                       460 / 440 / 28,598 B; verify_decode4
                                       gains -F0AllIntra 64 (renamed from -F0);
                                       12/12 planes CONTENT 1:1; 30-artifact
                                       gate; P4-6 F1 4c8d63b: matrix PASS 45
                                       (A 23 / B 19 / C 3; A-23 + new B-06/B-07,
                                       old B-06..B-17 -> B-08..B-19), matrix doc
                                       76 lines / 18,054 B sha BEE90BDB...;
                                       script 497 / 475 / 31,685 B; verify_decode4
                                       gains -F1LowDelay 64; 13 CONTENT 1:1
                                       checks; 31-artifact gate; P4-4 5649b5a:
                                       matrix PASS 52 (A 25 / B 24 / ST 3; A-24/
                                       A-25 + appended B-20..B-24, B-01..B-19
                                       unchanged), matrix doc 84 lines / 22,058 B
                                       sha 356F6563...; script 590 / 562 /
                                       38,662 B; verify_decode4 gains -Tiles2 64 /
                                       -Tiles4 64; 3 CONTENT 1:1 checks each;
                                       33-artifact gate; P4-9 7f88cd6/e0c4edc: matrix PASS 61
                                       (A 28 / B 30 / ST 3; A-26..A-28 + appended
                                       B-25..B-30, B-01..B-24 unchanged), matrix
                                       doc 94 lines / 26,993 B sha DB6C42E4...;
                                       script 675 / 645 / 46,438 B; verify_decode4
                                       gains -Lossless64 64 / -Lossless128 128 /
                                       -LosslessF0 64; 4 / 4 / 7 CONTENT 1:1
                                       checks; 36-artifact gate)
             tools/bench (perf)
             tools/decode_handoff.ps1 + td0_ladder.ps1 (decoders)
```

Host reference paths are taken 1:1 from the pinned vendored SVT-AV1
snapshot and re-expressed as CUDA C++ kernels JIT-compiled at runtime
via NVRTC. Every layer is developed under incremental TDD; GPU twins
are held to bit-exact agreement with the SVT host C.

## l0_core / l1_pixels - infrastructure

`Sample` (uint8) and `BlockSize` (the project-minimal square variant)
are shared types; `pixels::Plane` is a strided buffer with left/right
padding sized for the intra edge gather. They carry SVT-shaped data so
the layers above can hold it; they have no SVT counterpart.

## l2_gpurt - GPU runtime

- NVRTC JIT: `compileToPtx` compiles CUDA C++ source strings for
  `compute_61` at runtime - no offline nvcc kernel build. Kernel
  sources are chunked raw strings (MSVC C2026 fires on raw string
  literals above ~16.8 KB; all `CuSource` functions are built from
  <= ~13.5 KB chunks).
- Driver-API runtime: `GpuContext` (owns the `CUcontext`),
  `DeviceBuffer`, `Kernel` launch, `ptxEntryNames` maps source-declared
  kernels to PTX entry names.
- `ptxas -v` register/spill review is done manually during REFACTOR on
  kernels that land (AGENTS.md checklist).

## l3_transforms - transforms + quantizer

 A1R (2026-11-14) added the lossless WHT fwd, the energy/handleTransform helpers, the qm/iqm quantize branches, the highbd quantize facades + QuantParamHb and isRectTx/isRectTxAllowedBsize (268 nb).

A1Q (2026-11-14) added the highbd quantizer family in transform_hbd.cpp: the bd-threaded buildQuantTables, quantizeBHb/quantizeFpHb, the 10/12-bit QTX rows and txScale (270 nb). The qm/iqm branches stay parked.

TXH1 (2026-11-13) added the highbd twin in `transform_hbd.{h,cpp}`: the bd-parameterized inverse core over uint16 r/w buffers, the bd stage-range ladder, the 16-type facades, the lossless iwht pair, the recon/dispatch chain and the fwd chain. 482 nb newly charged; the TX1 surface is not re-counted.

Fixed-point transforms at every size 4x4..64x64, verbatim SVT
arithmetic:

- 1D kernels: forward fdct/fadst and inverse idct/iadst at 4/8/16/32;
  64x64 is DCT-ONLY (no ADST is signalable at TX_64X64 in this tree -
  `av1_txfm_type_ls[4]` = DCT64/INVALID/INVALID/IDENTITY64). Inverse
  clamps only where SVT consumes stage_range (idct16 stages 3-7,
  iadst16 stages 3/5/7, idct32 stages 3-9, iadst32 every stage,
  idct64 clamped at 16-bit range).
- 2D wrappers `fwdTxfm2d*` / `invTxfm2dAdd*` carry SVT's per-size
  cos_bit/shift config: fwd shifts {2,0,0}/{2,-1,0}/{2,-2,0}/{2,-4,0}/
  {0,-2,-2}, inv {0,-4}/{-1,-4}/{-2,-4}/{-2,-4}/{-2,-4}; fwd cos_bit
  13/13, 13/13, 13/12, 12/12, 13/10 (64x64 col/row 10 is the only pass
  below 12), inv 12/12 everywhere.
- Quantizer: `buildQuantTables` (luma rows of `svt_av1_build_quantizer`,
  sharpness = 0), default scans 4x4..64x64, `quantizeFp*`/`quantizeB*`
  at log_scale 0/0/0/1/2 per `av1_get_tx_scale_tab`. dc/ac is unified
  via the dequant table index (`quant_ptr[rc != 0]`) - this SVT tree
  has no `av1_quantize_dc`.
- GPU twins at every size: `fwd_txfm_2d_*`, `inv_txfm_2d_add_*`,
  `quant_dequant_*` (quantize + dequant in one launch). Device 1D
  bodies carry the verbatim stage arithmetic; the launch geometry
  (one thread per column/row, shared-memory staging) is ours. Every
  twin is bit-exact vs its host port.
- Non-square shapes + the full TxType surface (TX1/TX2): the generic
  cfg machinery (shift/type/cos_bit tables + `two_d_core` + dispatch
  switches) over 14 shapes, 76 admissible (shape, TxType) pairs
  (roundtrip exactness classified per shape - 8x16 exact, 16x8
  lossy-1, the reference's own asymmetry), then the full 16-type list
  the lowbd tables admit: `setFlipCfg` verbatim, the vtx/htx tables,
  `fwdIdentity*`/`invIdentity*`, the fwd/inv core flip branches, IDTX
  at the 32-class shapes and the six one-axis types at TX_32X32;
  `supported()` enumerates 165 fwd / 243 inv pairs, and the ten square
  facades route through the same config+core path the reference's own
  facades use (the landed DCT/ADST outputs unchanged; the 64x64
  inverse keeps the 4096-wide facade the port's callers expand - the
  FS5d named follow-up). The highbd inv wrappers stay parked.

## l4_intra - intra prediction

`buildIntraPredictors` is 1:1 with SVT's `build_intra_predictors`,
size-generic over 4/8/16/32/64: DC availability variants and
missing-neighbor fills, directional prediction via the z1/z2/z3 zone
kernels + `drPredictor`, edge filter/upsample, smooth family, paeth,
filter-intra. The one extract substitution in the whole port is here:
`get_filt_type(xd, plane)` is a generator-controlled shim, mirrored in
the port by `NeighborContext`.

Regime facts (audited per size): the corner blend is live at
16x16/32x32/64x64 (txwpx+txhpx >= 24), dead at 4x4/8x8; edge upsample
never fires above 8x8 (blk_wh > 16); filter-intra is not signalable at
64x64 (bsize > 32), so the 64x64 GPU kernel has no FI path.

GPU twins `predict_block_4x4/8x8/16x16/32x32/64x64`: 256 threads at
4/8/16, 1024 threads (the CUDA block maximum) at 32x32/64x64 under
`__launch_bounds__(1024)`; 64x64 runs four pixels per thread
(p = t + 1024k). Edge buffers live in shared memory. GPU == host is
verified for all 8 dr modes x angle deltas at every size.

Chroma (CH-series): `UvPredictionMode` verbatim enum, the `uv2y` fold
(= `get_uv_mode`/`g_uv2y`; UV_CFL_PRED folds to DC_PRED - the
cfl_alpha AC-from-luma combine is out of scope) and
`buildIntraPredictorsUv` = fold + the size-generic builder with
FILTER_INTRA_MODES (chroma never uses filter-intra). The predictors
are plane-agnostic, so the wrapper IS the chroma dispatch - exactly
SVT's call-site fold.

HB1 added the hbd twins: `cflPredictHbd`, `upsampleIntraEdgeHigh`
and `hbdDrZ3` with the complete 54-config dy-surface enumeration -
derivation-relationship fixtures throughout (hbd == lbd widened at
bd 8).

## l5_motion - SAD

 P2-2/P2-3/P2-4 (2026-12-17) added `subpel_tree.{h,cpp}`: the nine
 mcomp.c subpel helpers (P2-2 `4d36ac7`: `upsampledPrefError`,
 `checkBetterFast`, `checkBetter`, `firstLevelCheck`, `secondLevelCheckV2`,
 `upsampledSetupCenterError`, `firstLevelCheckFast`, `secondLevelCheckFast`,
 `twoLevelChecksFast`), both mcomp subpel trees (P2-3 `bbf1b00`:
 `findBestSubPixelTreePruned`, `findBestSubPixelTree` over
 `SubpelTreeCtx`/`SubpelTreeParams`), and the av1me.c OBMC subpel surface
 (P2-4 `bd6bc12`: `obmcSearchStepTable`, `upsampledObmcPrefError`,
 `upsampledSetupObmcCenterError`, `findBestObmcSubPixelTreeUp`, with
 `setupObmcCenterError` reused from A3M). The oracle is the G4c/G4d
 `golden_p2search` target (665 rows / 60,034 B; l5
 `test_p2search_golden.cpp` replays 240 helper + 219 tree + 190 OBMC rows;
 l6 `test_md_subpel_tree.cpp` binds the real pruned tree). `SubpelVarParams`
 gains `vf`/`svf`/`ovf`/`osvf`, `subpelSearchType`, `w`/`h`, `biasFp` and
 the injected `upsampledPredFn`; `xd`/`cm` are dropped (the upsampled
 predictor is the injected callable, `is_scaled` an explicit parameter),
 and the OBMC carrier pre-resolves the reference plane into `refBuf`.
 P2-5 `57d1dd9` added `motionEstimationB64` (motion_estimation.c:2888-2963)
 and `performGmDetection` (:2636-2735) to `me_drivers.{h,cpp}`, with
 `PcsCtx` gaining `rcMeAllowGm`/`gmEnabled` and `MeCtx` gaining
 `tfMeExitTh`/`tfUsePred64x64OnlyTh`; the GM surface is oracle-checked by
 an independent transcription (no golden rows; 13 mutations killed).
 l5_motion: 220/220 cases / 102,074 assertions at P2-5. P2-8b `35a6133`
 wired the landed OBMC subpel tree (`findBestObmcSubPixelTreeUp`,
 forcedStop 0 / itersPerStep 2 / USE_8_TAPS 2) into the l16
 `singleMotionSearch` driver; no l5 source or count changed through P2-8b
 (the l5 target stayed 220/220 / 102,074).

 P2-13a (`3c74270`, 2026-12-17) touched no l5 source; the landed
 `findBestObmcSubPixelTreeUp` surface is now reached with
 `use_accurate_subpel_search` 3 (`USE_8_TAPS`) from the l16 OBMC arm (the
 P2-8b driver passed 2 / `USE_4_TAPS`; defect 1 of P2-13a). l5_motion stays
 220/220 cases / 102,074 assertions.

 P2-14a (`b19692f`, 2026-12-17) changed one l5 source (`global_motion.cpp`)
 and one l5 test file: `convertToParams` now uses `floor(x + 0.5)` for the
 translation and affine terms (`global_motion.cpp:23-29`; reference
 `global_motion.c:38-45`), fixing negative half-value truncation toward zero;
 `test_motion.cpp:830` pins negative translation/affine half values (RED 4 of
 6 assertions: `model[0]` -261120 == -262144, `model[1]` -31744 == -32768,
 `model[3]`/`model[4]` -64 == -66). l5_motion 221/221 cases / 102,080
 assertions (live re-run at this docs pass). The frame-level GM estimator
 (`global_me.{h,cpp}`) lives in l6 because it consumes l17
 ransac/warpError/gmGetParamsCost; l5 provides the landed GM
 parameter/refinement helpers (HM1/P2-5) and `convertToParams`. P2-13b
 touched no l5 source; l5 stayed 220/220 / 102,074 at `2fe6b64`. P2-14b
 (`47a36bb`, 2026-12-17) touched no l5 source either: the ROTZOOM fix landed
 in l17 (`gmGetParamsCost`/`upscaleWmParams`); l5 stays 221/221 / 102,080
 (P2-14a count; not re-run at this docs pass). P2-15a (`51e0ab7`,
 2026-12-17) touched no l5 source either (the IFS search and its rate live
 in l17/l16/l6); l5 stays 221/221 / 102,080 (not re-run at this docs pass).
 P2-15b (`e75d75b`, 2026-12-17) touched no l5 source either (the inter-intra
 search/prediction/combine live in l16/l17/l6/l19); l5 stays 221/221 /
 102,080 (not re-run at this docs pass).

 A3F (2026-11-14) added me_drivers.{h,cpp} (1,425 nb): the motion_estimation.c open-loop/HME/prehme/integer-search drivers (the open-loop search-point walkers, hme_level_0/1/2, hme_level0/1/2_b64, prehme_core/b64, integer_search_b64, set_final_search_centre_sb, init_zz_sad, hme_b64) + me_sad_calculation.c initialize_buffer_32bits.

A3M (2026-11-13) added `motion_search.{h,cpp}` (1,361 nb): the av1me.c cost/range/site family, the mcomp.c cost/subpel family, the motion_estimation.c SAD aggregation quintet and the MeCtx/PcsCtx-carried driver helpers. The full search drivers and the rtcd vtable stay parked.

`sad4x4`..`sad64x64` over strided uint8: 8x8 mirrors SVT's dedicated
8x8 kernel, the rest mirror `svt_nxm_sad_kernel_helper_c` at their
dims. GPU kernels exist for 4x4/8x8; the 16x16/32x32/64x64 D2 policies
score host-side by design.

HM1 added the motion-hash + global-motion surface
(`hash_motion.{h,cpp}`: the crc32c pair, the hash-table machinery, the
block-hash generation and walk; `global_motion.{h,cpp}`: the GM param
surface including `refine_integerized_param` with the GmControls
fields threaded as scalars) - the first inter-prediction-adjacent
analysis primitives in the port; the hbd twins and the
correspondence/PCS walls stay parked.

SW1 landed the SAD wrapper surface: the `nxmSadKernelHelper` generic +
all 66 macro instances (`sadMxN`, `sadMxNx4D`, `OBMCSADMxN`) in the
reference's own dispatch shape - `compute_sad_c.c` and `sad_av1.c`
land 100% of their portable surface. The paired-metric caveat is
stated: the instances are transcription of the reference's own
dispatch surface (the algorithm cores were already landed).

AMVP1 landed the adaptive-MV-prediction candidate machinery
(`amvp.{h,cpp}`, namespace `motion::amvp`, 1,523 nb across 23 measured
spans): the block/row/col/blk scan family, `has_top_right`,
`get_relative_dist`, the TPL-ref and MVP-table builders
(`add_tpl_ref_mv`, `sort_mvp_table`, `scan_row_col_light`,
`setup_ref_mv_list`), `gm_get_motion_vector_enc`, the light-context
inter-mode derivation, `generate_av1_mvp_table`/`get_av1_mv_pred_drl`,
the sample recording/finding pair, the overlappable counters,
`is_dv_valid` and `ref_mv_from_stack`/`find_best`. The struct walls are
threaded as carriers (the RE8A precedent); the mi-grid/mi-map mutation
quartet, `init_wm_samples` and `warped_motion_parameters` stay parked
named. 91 cases / 783 assertions.

## l6_pipeline - composition + decision

 P2-3/P2-6 (2026-12-17): `mdSubpelSearch` and `readRefineMeMvs` now run
 through the real l5 subpel tree - `MdSubpelParams` gains `int bsize`
 (`ctx->blk_geom->bsize`) and
 `src/l6_pipeline/tests/test_md_subpel_tree.cpp` binds
 `findBestSubPixelTreePruned` as `MdSubpelSearchFn` (the binding is
 test-side; P2-8 owns the driver). The 16 `g4c_mdc` golden rows match
 through `mdSubpelSearch`, and the 4 `readRefineMeMvs` rows are the
 allow_hp == 0, unclipped-fullpel-MV subset of those same rows. P2-6
 (`87ab7cf`) changed 5 lines in `pipeline.cpp`: `initRdliteFrameCtx` now
 passes `is_i_slice = true` to `l16_rdo::estimateSyntaxRate` and still
 fills the intra/inter flag family through `estimateIntraInterRate`. The
 `pipeline` target stays at 362/362 cases / 551,583 assertions at P2-3
 through P2-6 (unchanged by P2-4/P2-5/P2-6).

 P2-7a/P2-7b (2026-12-17, `44f9823`/`5b0cf6a`) added NO l6 code: the
 inter pred-context and fast-cost ports are library-only until the P2-9
 dispatcher + model_rd + IFS and the P2-10 decision driver consume them
 (the l6 `pipeline` target measured 362/362 cases / 551,583 assertions at
 `5b0cf6a`, unchanged); the P2-6 `initRdliteFrameCtx` call site
 (`is_i_slice = true`) is unchanged.

 P2-8a/P2-8b (2026-12-17, `05d4f99`/`35a6133`) added NO l6 code: the l17
 refinement helpers (`calcTargetWeightedPred`, `pickInterintraWedge`,
 `modelRdForSbWithCurvfit`) and the l16 refinement drivers +
 `InjNsDrivers` (`interIntraSearch`, `wmMotionRefinement`,
 `singleMotionSearch`, `obmcMotionRefinement`) are library-only until the
 P2-9 dispatcher + model_rd + IFS and the P2-10 decision driver consume
 them. The l6 `pipeline` target measured 362/362 cases / 551,583
 assertions at `35a6133` (unchanged); the P2-6 `initRdliteFrameCtx` call
 site is unchanged. `singleMotionSearch`'s OBMC arm now reaches the landed
 l5 `findBestObmcSubPixelTreeUp`, inside the l16 driver only.

 P2-9a/P2-9b (2026-12-17, `826738b`/`7f1d768`) added NO l6 code: the l17
 `modelRdForSb` + psy/full-dist chain, `getSwitchableRate` /
 `isInterpNeededMd` (P2-9a) and `interpolationFilterSearch` /
 `interPuPredictionAv1` (P2-9b) are library-only until the P2-10 decision
 driver consumes them. The l6 `pipeline` target stays 362/362 cases /
 551,583 assertions (P2-9 touches no l6 source; not re-run by this docs
 pass). The P2-6 `initRdliteFrameCtx` call site is unchanged.

 P2-10a/P2-10b (2026-12-17, `abda317`/`b84c009`): the searched single-leaf
 inter decision driver and its searched emission landed in l6. P2-10a adds
 `inter_rate_bridge.{h,cpp}` (`buildDefaultInterRateTables`: the default
 frame-1 primary_ref NONE CDFs from l7 `initDefaultEcFrameContext` +
 `initDefaultInterFrameContext` into the l16 `FcSyntaxCdfs` carriers; the
 families the l7 split omits are uniform-filled, the token cdfs zeroed;
 then `l16_rdo::initFrameRateTables`) and
 `inter_decision.{h,cpp}` (`decideInterBlock64`: ME `motionEstimationB64`
 b64 0 with `meStaticB64Th=0` and a 16-px ME border -> `generateAv1MvpTable`
 (empty stack) -> `chooseBestAv1MvPred` -> `injectInterCandidates` ->
 `mdStage0`/`fastLoopCore` over the real l17 `interPuPredictionAv1` + l16
 `svtAomInterFastCost` -> `readRefineMeMvs` via `findBestSubPixelTreePruned`
 -> strict-< first-min chooser -> `ClBlk` + trace; plus
 `chooseBestInterCandidate` and `runInterDecisionTrace`), `md_core.h`
 `FlCtx.driverCtx`, and `tests/test_p2_10_decision.cpp` (3 cases: chooser
 strict-</sentinel, `fastLoopCore` `MAX_MODE_COST` sentinel arms, driver vs
 the 6 G2 `dtrace` rows; l6_pipeline 365/365 cases / 551,855 assertions).
 P2-10b adds `writeSearchedInterLeafSymbols` in `inter_emission.{h,cpp}`
 (searched 64x64 leaf through the landed l7 inter writers, `encodeMv(mv -
 predmv, allow_high_precision_mv 1)`), the optional `searchedDecision` last
 param on `pipeline::encodeFrameInterQ` (default nullptr = forced path
 byte-for-byte unchanged; non-null: ClBlk from the decision, prediction
 wall at the decided MV, searched symbols, residual chains unchanged),
 `tests/test_p2_10b_search_emission.cpp` (forced-equivalent searched
 decision == forced tile; NEWMV mv 8 writes the MV symbols), and the
 reference-border contract in `inter_decision.h` (reference planes must be
 edge-replicated into padding by at least the MV/subpel reach; 8-px padding
 suffices for artifact A, whose MV reaches 4 luma / 2 chroma rows).
 l6_pipeline 366/366 cases / 551,870 assertions at P2-10b; ctest 20/20 @
 373.15 s at `b84c009` (374.45 s at `abda317`; commit-message times). P2-10a
 flags the pre-existing lambda bit-depth defect: `computeRdMult` /
 `av1LambdaAssignMd` in `coding_loop_helpers.cpp:1766/:1768` at `b84c009`
 pass bit_depth 0/1 while `dcQuantQtx` expects `kEbEightBit = 8`
 (`rc_arith.h:338`; reference `EbSvtAv1Formats.h:102`), so the rdmult is
 the floor 3 for every qindex; the driver threads the reference-derived
 fixture lambda 33,847 instead of baking it in, and the fix is P2-10c
 (live tree edits at this docs pass). Named deviations: the `dtrace` case-0
 row is hybrid (case-0 ME triple/descriptors/luma distortions are fixture
 inputs measured on the port driver; costs + chosen index are compiled-SVT);
 the chooser is over MDS0 fast costs only (full RD is P3); searched emission
 is the single 64x64 leaf only; the AMVP stack is empty (`drl_ctx =
 {-1,-1}`), so artifact A exercises NEARESTMV + NEWMV only;
 `decideInterBlock64`'s chain stack is near the 1 MB default (l19 scratch on
 heap). P2-10c (2026-12-17, `9e16193`) RESOLVED the lambda defect: the l6
 chain uses the reference bit-depth convention 8/10/12, `updateLambda` keys
 `rdFrameTypeFactor` on `bit_depth != kEbEightBit`, `av1LambdaAssignMd`
 passes `kEbEightBit`/`kEbTenBit`, and the `SvtAv1FrameUpdateType` ordinals
 are aligned to the reference (KF 0, LF 1, GF 2, ARF 3, OVERLAY 4,
 INTNL_OVERLAY 5, INTNL_ARF 6; `pd_helpers.h` gained kOverlayUpdate/
 kIntnlOverlayUpdate and kIntnlArfUpdate 4 -> 6); RED trip 35b 8/8 failed at
 -1/3, trip 35c 512/1,792 cross-check bad; GREEN 10/10 cases / 333
 assertions, ctest 20/20 @ 377.26 s; GATE/expected_rdo/expected_p2search/
 artifact A unchanged. Next: P2-11 artifact B (2x2 32x32 searched + neighbor
 contexts + inter tx-type).

 P2-11a (`efc5168`, 2026-12-17) and P2-11b (`36d760e`) landed the searched
 2x2 grid over the four 32x32 leaves (artifact-B cell). New
 `inter_grid_ctx.{h,cpp}`: `gridAmvp` (svt_aom_generate_av1_mvp_table over
 the extent-filled l5 owner grid, single ref LAST: stack, ref_mv_count,
 inter_mode_ctx), `drlCtx` (`av1_drl_ctx`, rd_cost.h:85-89), `drlContexts`
 (`blk->drl_ctx`/`drl_ctx_near`, mode_decision.c:3779-3798); left/right/
 top/bottom edges are the true 1/8-pel mb edges of the leaf at (px,py) on
 the 64x64 cell. `inter_decision` gains the `LeafGeom` parameterization,
 `decideInterGrid2x2`, `runInterGridTrace`, `InterGridDecision`/
 `InterGridLeafDecision`: the b64-0 ME runs once on the 64x64 frame (85
 PUs); each 32x32 leaf subpel-refines its own PU slot (me_idx_85 1..4 ->
 me_block_offset 1/2/3/4, me_cand_offset = offset*4) with the leaf's AMVP
 stack; extent-filled l5 MbModeInfo + l16 InterBlockMi neighbour grids are
 updated after each Z-order leaf; the l16 fast-cost xd gets above/left mbmi
 + `collect_neighbors_ref_counts` + refMvCount, and
 `estimate_ref_frames_num_bits` is recomputed per leaf. Two latent P2-10
 gaps fixed: the fast-cost callback `costCand.drl_index` hardcoded 0 now
 reads `s->injCand[candIdx].drlIndex` (`inter_decision.cpp:684` at
 `36d760e`; the P2-10 cells are all drl 0, so artifact A and dtrace case 0
 are unchanged), and the 64x64 leaf's `ampXd.n8_w/n8_h` were 8; reference
 `set_mi_row_col` uses `n8 = mi_size_wide[bsize] = 16` (no behaviour change
 on the no-neighbour TL leaf; P2-10 dtrace 254/254). P2-11b adds
 `writeSearchedInterGridLeaf` (`inter_emission.cpp:435` at `36d760e`): the
 forced a4c leaf walk + the searched suffix (gridAmvp mode ctx, `writeDrlIdx`
 for NEWMV/NEA* only with -1 slots skipped, `encodeMv(mv - predmv,
 allow_high_precision_mv)` for NEWMV); `encodeFrameInterQ` takes optional
 `searchedGrid` + `searchedAllowHighPrecisionMv` (lumaB == 32;
 `searchedGrid == nullptr` = forced a4c walk byte-for-byte unchanged). The
 emitted single-ref contexts come from `writeRefFrames` ->
 `getPredCdfSingleRefP*` -> `xd->neighbors_ref_counts`; the local p1/p3/p4
 in both leaf walks are readback bookkeeping only (FINDING in
 `docs/provenance.md`). l6 8/8 filtered cases / 13,347 assertions at
 P2-11b (P2-11a 2/2 cases / 538 assertions; P2-10+P2-11 6/6 / 825); ctest
 20/20 @ 373.52 s at `efc5168` and 374.82 s at `36d760e` (commit-message
 times); GATE 442/920,805 B diff 0; expected_rdo 652,194 -> 652,752 B /
 6,497 -> 6,501 lines (+4 `dtrace2` rows, 652,194-byte prefix
 byte-identical); expected_p2search unchanged 665 / 60,034 B. Next: P2-12
 artifact C (multi-reference + compound: 3-frame stream, ref_frame_idx /
 refresh_frame_flags / reference_mode, the l7 compound writers/CDFs,
 multi-ref injection + reference pruning, compound average + masked
 wedge/diffwtd; enable_jnt_comp off first, compound_idx == 1 asserted,
 order hints off).

 P2-12a (`a288161`, 2026-12-17) and P2-12b (`6257c43`) landed the
 multi-reference + compound surface (artifact C, 3-frame v5 stream).
 P2-12a: `inter_rate_bridge` copies the real `compound_type_cdf` /
 `wedge_idx_cdf` defaults (was uniform rows); `inter_decision` grows
 `kMaxRefTypeIdx` 8 -> 29, `refListMode` 1 = {LAST, BWDREF, LAST+BWDREF}
 (reference_mode SELECT), `InterRefsTraceInput`/`Output` +
 `runInterRefsTrace` (3-entry list bits: `estimate_ref_frame_type_bits`
 LAST/BWDREF/compound type 8 + `estimate_ref_frames_num_bits`) and
 `InterCompoundTraceInput`/`Output` + `runInterCompoundTrace`
 (`svt_aom_inter_fast_cost` + `get_compound_mode_rate` over the
 artifact-C candidate matrix); `tests/test_p2_12_compound.cpp` replays the
 12 `refs` + 4 `cmp` G2 rows. P2-12b: `inter_decision` gains ref1 planes
 (`pcs.refPicPtrArray[1][0]` BWDREF) + `multiRef`/`enableMaskedCompound`
 input, a second ME list, masked-compound injection (injCompModes adds
 DIFFWTD group-1 candidates), `prepareMaskedCompound` (p0/p1 prediction
 through the real dispatcher, residual1/diff10, l17 `pickInterinterMask`
 with quantizer `y_dequant_qtx[100][1]` and fullLambda 33,847, useRate=1,
 picked wedge/mask written back), compound fields through
 runStage0/trace/fillClBlk and `decideInterCompoundBlock64`;
 `inter_emission` gains `InterSearchedMultiRefPlan` +
 `writeSearchedInterMultiRefLeafSymbols` (SELECT-mode ref bits, compound
 mode, drl + mv suffix for single/compound modes, final
 `writeCompoundMode` masked on / jnt off); `pipeline::encodeFrameInterQ`
 takes `ref1Y/U/V` + `searchedMultiRef`; `inter_rate_bridge`
 heap-allocates `EcFrameContext` (17,440 B) + `InterFc` (2,274 B) +
 `FcSyntaxCdfs` (12,350 B) in `buildDefaultInterRateTables` (the ~32 KB
 stack aggregates behind the ~24 KB `InterGridDecision` caused the l19
 artifact-B stack-overflow SIGSEGV while `InterDecisionTrace` was enlarged;
 values unchanged: GATE/`golden_rdo` byte-identical; `kInterDecisionMaxCands`
 kept 24); `md_slices2.h` `InterInjectedCandidate` +=
 `wedgeIndex`/`wedgeSign`; `md_core.h` `MdCand` and
 `coding_loop_driver` `BlockModeInfo` carry the compound fields + chroma-L1
 ref planes through `InterPredictionArgs`/carrier. l6 P2-12a filtered
 2/2 cases / 408 assertions at `6257c43` (372 at `a288161`; the test file
 grew by 14 lines (+14/-2) in P2-12b); cmp rows 5 (case 16 nc=7), strict-< argmin
 over the fast costs == 2 (cost 274,676, compoundRate 153). Artifact C
 `structural_inter_search64_compound.obu` 218 B + committed
 `inter_search64_compound_recon.raw` 6,144 B are l8/l19 goldens (the
 driver is in the l19 section below; decode gate `-InterSearchC 64`).
 `expected_rdo.txt` 652,752 -> 657,717 -> 658,222 B / 6,501 -> 6,517 ->
 6,518 lines (+12 `refs` + 5 `cmp`; first 652,752 bytes byte-identical;
 sha256 5675722A...3A23BC). l16_rdo 361/361 / 7,066,251; ctest 20/20
 @ 373.15 s at `a288161` and 373.08 s at `6257c43` (commit-message times;
 lead re-ran the six filtered targets pipeline, l19_encoder, l8_bitstream,
 l7_entropy, l17_inter and l16_rdo 6/6 in 70.91 s at `6257c43`); GATE 442 /
 920,805 B diff 0; expected_p2search 665 / 60,034 B unchanged. Named
 deviations: artifact C's decoded block is COMPOUND_AVERAGE (group 0) -
 the DIFFWTD candidates are injected, mask-picked (mask type 0) and
 fast-costed but lose on the average-of-recons source (dist 0); group-1
 emission/masked prediction are pinned by l7 writers + G2 `cmp` rows +
 the l19 trace only (wedge not signalable above 32x32; P2-12d);
 `pick_interinter_mask` has no compiled-SVT G2 row yet (P2-12c); `cmp` 16
 is hybrid; reference-border contract unchanged (8 px); both inter frames
 single 64x64 leaves (TX_64X64 luma + TX_32X32 chroma); 8-bit 4:2:0 only;
 no C ABI/CLI/y4m/IVF and no full RD. FLAGGED pre-existing defect, NOT
 fixed (P2-12c next, lead sign-off given): `UNIDIR_COMP_REFS` is 2 at
 `6257c43` in `src/l16_rdo/rate_est.h:226` and
 `tools/golden_gen/rdo_shims.h:334` vs the reference 4
 (`definitions.h:1400/:1409`: BWDREF_ALTREF_FRAMES = 3, + 1 = 4), so the
 [UNIDIR_COMP_REFS - 1] tables are [][1] vs [][3] and `uni[1][1]` aliases
 `comp_ref[0][0]`; fixing it moves ~567 G2 rows (first change line 5124
 `sr_inter_swi`), not done in P2-12; artifact C uses only the BIDIR pair
 {LAST, BWDREF} (comp type 8), so no artifact is affected. Next: P2-12c
 (fix + re-baseline + `pick_interinter_mask` G2 row), P2-12d (decoded
 masked-compound artifact), P2-13 artifact D (OBMC + warped motion),
 P2-14 artifact E (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS),
 P2-16 close.

 P2-12c/P2-12d/P2-12c2 (2026-12-17, `440d4ce`/`fe87e45`/`c19fbc4`)
 extended the sequence. P2-12c: `UNIDIR_COMP_REFS` 2 -> 4 in
 `src/l16_rdo/rate_est.h` (`:226` -> `:231`) and
 `tools/golden_gen/rdo_shims.h` (`:334` -> `:338`), removing the `[][1]`
 aliasing of the uni-dir tables; `main_rdo.c` Section 16
 (`emit_uni_comp_ref_defaults`; 3 `uni_dflt_cdf`, 5 `uni_crt_dflt`, 3
 `uni_dflt_rate`, 5 `uni_crt_rate`, 16 `uni_refbits` rows); new l6
 `tests/test_p2_12c_rate_bridge.cpp` (1 case: l7
 `initDefaultInterFrameContext` + `pipeline::buildDefaultInterRateTables` vs
 the compiled-SVT default rows). `expected_rdo.txt` re-baselined 658,222 ->
 659,338 B / 6,518 -> 6,550 lines (567 rows changed, 32 appended; first
 changed 1-based line 5,125 `sr_inter_swi`; the messages' 5,124 is the
 0-based row index). P2-12d: l6 `test_p2_12_compound.cpp` extended to 6
 `cmp` rows (row 17: best index 3, group-1 compoundRate 1,745, all
 candidates vs compiled SVT; +12/-2; row 17 adds 139 assertions -> l6
 553,119 derived, the messages quote the stale 552,980); artifact C2 and
 the l19 driver are in the l19 section. P2-12c2: no l6 change (`pi_seg`
 replay lives in l17). l6 counts: 374/374 cases (source count); ctest 20/20
 @ 376.80 s at `440d4ce`, 373.76 s at `fe87e45`, 373.60 s at `c19fbc4`
 (commit-message times; the l6 exe does not start in this build tree,
 0xC0000135). `cmp` 16 and `cmp` 17 are hybrid rows; `cmp` 17's trace keeps
 the driver-produced mask_type 0. FLAGGED pre-existing defect, NOT fixed at
 `556f43b`: `src/l18_picmgmt/cdfavg.h:62` `UNIDIR_COMP_REFS = 9`, `:165`
 `[3][8][3]` vs reference `[3][3][3]`; l18 is coverage-only, no artifact/row
 affected. RESOLVED in P2-12e `092d933` (following `556f43b`): `cdfavg.h:62`
 9 -> 4, `:166` `[3][3][3]` (144 -> 54 B), plus the `test_encdec.cpp`
 dimension pin (l18 151/151 / 1,411,203 assertions; ctest 20/20 @ 376.90 s;
 GATE/`expected_rdo`/`expected_p2search`/15 `.obu` unchanged). Next: P2-13
 artifact D (OBMC + warped motion), P2-14 artifact E (GM + GLOBALMV),
 P2-15 artifact F (inter-intra + IFS), P2-16 close.

 P2-13a (`3c74270`, 2026-12-17) landed the OBMC motion mode (artifact D).
 `inter_decision.{h,cpp}`: `InterDecisionInput.enableObmc` / `enableWarped`
 (`inter_decision.h:82-90`), `applyMotionModeHeader` (`:734-736`:
 `is_motion_mode_switchable` for either, `allow_warped_motion` for
 `enableWarped`), the reference `obmc_mode 1` controls (enabled,
 max_blk_size 128, refine_level 0, trans_face_off 0, fpel range 16 / diag
 1; `:1296-1313`), the real P2-8 `makeInjNsDrivers` over `ObmcRefineCtx`
 (`:1406-1463`), the pre-injection `precomputeObmcData` luma pass
 (`:1485`), OBMC prediction through `interPuPredictionAv1` (`:851`),
 `countOverlappableNeighbors` (`:968-969`) and the trace
 `motionMode`/`numProjRef` fields (`:1703-1704`). `trans_face_off 0` is
 named: the `mdStage0` heuristic does not run and OBMC is chosen only as an
 injected `OBMC_CAUSAL` candidate. `inter_emission` adds
 `derivedOverlappableNeighbors` (`:225`) and calls
 `entropy::writeMotionMode` after the MV suffix (`:539-548`, `BLOCK_32X32`);
 `pipeline::encodeFrameInterQ` grows `motionModeLevel`
 (`pipeline.h:338`, `pipeline.cpp:2544`; 0 off, 1 OBMC, 2 header allow),
 threads the decided leaf grid to the adapter (`:2897-2904`) and fills the
 motion-mode plan fields (`:2962-2965`). Wiring defect fixed here:
 `interFastCostCb` preserves a single-ref candidate's `ref_frame[1]` -1
 (NONE_FRAME); the reference motion-mode rate gate reads
 `rf[1] != INTRA_FRAME` (`entropy_coding.c:1160` / `:1177`), so mapping
 -1 -> 0 had made SIMPLE and OBMC fast costs identical (no existing
 `expected_rdo` row moved; `inter_decision.cpp:869-874`). New
 `tests/test_p2_13_motion_mode.cpp` (2 cases: dtrace3 replay :204 +
 OBMC-toggle discriminator :295). `expected_rdo.txt` 660,376 -> 661,202 B /
 6,561 -> 6,565 lines (+4 `dtrace3` rows at 6,562-6,565; 660,376-byte
 prefix byte-identical; sha256 297C3CF9...BA01D4). `dtrace3` replay: 12
 candidates over the four leaves, compiled-SVT == port costs, chosen TL
 NEWMV (0,-36), TR NEARESTMV SIMPLE, BL OBMC NEWMV (64,-64), BR OBMC NEWMV
 (72,-64) drl 1; full candidate table in `docs/provenance.md`. l6 376/376
 cases / 553,351 assertions (+2 cases / +232; live re-run at this docs pass
 with the CUDA v12.2 `bin` on PATH); ctest 20/20 @ 373.26 s
 (commit-message time); GATE 442 / 920,805 B diff 0; `expected_p2search`
 unchanged. Next: P2-13b warped motion.

 P2-13b (`2fe6b64`, 2026-12-17) landed the warped half of P2-13 (artifact
 D2). `inter_decision.{h,cpp}`: `InterDecisionInput.enableWarped`
 (`inter_decision.h:92`) runs the reference `wm_level 1` controls
 (`inter_decision.cpp:1413-1427`: wmEnabled 1, wmUseForMvp 1, refineIters 16,
 refineLevel 0, allowWarpedMotion true; reference `enc_mode_config.c:4467-4483`),
 computes `motion::amvp::initWmSamples` (reference `adaptive_mv_pred.c:1752`,
 call `:1489`) over the decided-neighbour grid into `wmSampleInfoNum`
 (`:1475-1493`), builds `WmRefineCtx` (`:1494-1528`) and binds the real P2-8
 `wmMotionRefinement` + `wmParamsBridge` drivers through
 `l16_rdo::makeInjNsDrivers` (`:1641-1651`), predicts each injected candidate
 with its motion mode and recovered AFFINE model (`predictInjected` `:846`,
 `interPredictCb` `:890`; `toL17Wm` `:827` re-derives the shear quad through
 `getShearParams` for WARPED_CAUSAL and nontranslational GLOBALMV), and
 carries the chosen wm model + `numProjRef` on `ClBlk` (`:1918-1931`;
 `coding_loop_driver.h:287-288`). `inter_emission.cpp:539-548` emits the
 3-symbol `motion_mode_cdf` through the landed l7 `writeMotionMode`
 (`inter_symbols.cpp:378`, OBMC 2-way `:391`, 3-way `:394`);
 `pipeline::encodeFrameInterQ` `motionModeLevel` 2 sets `allowWarpedMotion`
 (`pipeline.cpp:2903`, `pipeline.cpp:2965`). New
 `tests/test_p2_13_motion_mode.cpp` cases: dtrace4 replay (:466) and the
 warped-toggle discriminator (:575); `expected_rdo.txt` 661,202 -> 662,336 B /
 6,565 -> 6,569 lines (+4 `dtrace4` rows at 6,566-6,569; 661,202-byte prefix
 byte-identical; sha256 E0EA4640...A5820); 20 candidates (nc 2/6/6/6),
 compiled-SVT == port costs; l6 380/380 cases / 554,090 assertions (P2-13
 filter 4/4 / 764; live re-run at this docs pass); ctest 20/20 @ 373.93 s;
 GATE/expected_p2search unchanged. No l8/l17/l16/l7 source change.

 P2-14a (`b19692f`, 2026-12-17) landed GM estimation + GLOBALMV (artifact E).
 New `global_me.{h,cpp}` (110 + 345 lines): `setGmControlsLevel4`
 (`global_me.cpp:159`), `estimateGlobalMotion` (`:205`: frame-average ME SAD
 level thresholds 1/5/10, `bypass_based_on_me` over `performGmDetection`'s
 `rc_me_allow_gm`, MV_8x8 `correspondenceFromMvs` `:83`, l17
 `svtAomRansac`/`convertToParams`/`upscaleWmParams`/`gmGetParamsCost`/
 `warpError`+`refineIntegerizedParam`/`getShearParams`/
 `isEnoughErroradvantage`) and `setGlobalMotionField` (`:175`: TRANSLATION
 `convert_to_trans_prec * 8192` + wmmat[0]/[1] swap). `inter_decision.{h,cpp}`:
 `enableGm`/`gmRefY`/`gmRefStrideY` (`inter_decision.h:93-103`), `mePcs.gmEnabled`
 (`:1229-1232`), GM once after the b64 ME and before the leaves
 (`:2301-2338`), result fields (`inter_decision.h:219-225`), `gmMd[1]`/
 `gmWmtype[1]`/`icPcs.gm_wmtype[1]`/`nsCtrls.gmTypeRf0` (`:1464-1472`),
 `gmSkipIdentity` true (`:1570`), shear gate for nontranslational GLOBALMV
 (`:879-884`), `fl.gm_type_rf0` (`:1816`). New
 `tests/test_p2_14a_gm.cpp` (2 cases: dtrace5 replay :201, GM toggle :313);
 `expected_rdo.txt` 662,336 -> 663,011 B / 6,569 -> 6,573 lines (+4 `dtrace5`
 rows at 6,570-6,573; 662,336-byte prefix byte-identical; sha256
 7A71446C...F1C16); 9 candidates (nc 3/2/2/2), compiled-SVT == port costs; l6
 380/380 cases / 554,090 assertions (P2-14 filter 2/2 / 312; live re-run);
 ctest 20/20 @ 374.82 s; GATE/expected_p2search unchanged. No l7/l16/l17/l18
 source change.

 P2-14b (`47a36bb`, 2026-12-17) touched no l6 source: the ROTZOOM fix is in
 l17 (`gmGetParamsCost`/`upscaleWmParams`), the nontrans-GLOBALMV warp arm
 in the l19 adapter, the l8 scrub; l6 gains only
 `tests/test_p2_14b_gm_rot.cpp` (2 cases: `:252` replays the `gmrot` + 4
 `dtrace6` rows against `decideInterGrid2x2` with an independent shear-quad
 transcription `:238`/`:359-374` and header quantization round-trip checks;
 `:381` `enableGm=0` drops ROTZOOM/GLOBALMV and TL chooses NEWMV, nc 3 -> 2).
 12 candidates (4 leaves x 3: NEARESTMV/NEWMV/GLOBALMV), compiled-SVT ==
 port costs on all 12, chosen index 2 at every leaf; `expected_rdo.txt`
 663,011 -> 663,938 B / 6,573 -> 6,578 lines (+1 `gmrot` at 6,574 + 4
 `dtrace6` at 6,575-6,578; 663,011-byte prefix byte-identical; sha256
 5DE2B78C...3CCD33); l6 382/382 cases / 554,466 assertions (P2-14b filter
 2/2 / 376; live filter re-run at this docs pass); ctest 20/20 @ 375.10 s;
 GATE/expected_p2search unchanged. No l7/l16/l17/l18 source change.

 P2-15a (`51e0ab7`, 2026-12-17) landed the MDS0 interpolation filter search
 (IFS) in l6 and artifact F1. `inter_decision.{h,cpp}`:
 `InterDecisionInput.enableIfs` (`inter_decision.h:110`),
 `InterDecisionCand.interpFilters` (`:146`), `DecisionState.ifsLevel`
 (`:336`); `enableIfs = 1` sets frame-header `interpolation_filter =
 SWITCHABLE (4)` and `IFS_MDS0` (`applyMotionModeHeader` `:758-765`;
 `wirePrediction` `:676`/`:690`/`:723`), the landed l17
 `interpolation_filter_search` runs inside `interPuPredictionAv1`, and the
 selected pack is written back `blockMi.interpFilters` ->
 `inj.interpFilters` (`predictInjected` `:917`) ->
 `fastCand[ci].interp_filters` (`:932`) -> trace/grid/ClBlk (`buildTrace`
 `:1930`). `fillInterCostCtx` sets `c.ifs_level = s.ifsLevel` (`:784`) so
 `svt_aom_inter_fast_cost` charges the switchable rate. Two missing surfaces
 the first probe surfaced (SIGSEGV in `svt_aom_inter_fast_cost`) and landed
 in the same slice: 8-bit `y_dequant_qtx[256][8]` filled in
 `prepareDecisionState` from `l15_rc::dcQuantQtx`/`acQuantQtx`
 (`:376`/`:811-813`; `predC.yDequantQtx` `:669`; l17 `modelRdForSb` reads
 `[baseQIdx][1]`), and `icXd.mi = &l16Grid[miRow*16+miCol]` (`:1121`) - the
 CURRENT cell slot, not the array base, because
 `svt_aom_get_pred_context_switchable_interp` indexes `mi[-1]` /
 `mi[-miStride]`. `inter_emission.{h,cpp}`: `InterSearchedLeafPlan` gains
 `interpFilters`/`interpolationFilter`/`enableDualFilter`/`gmWmtype[8]`
 (`inter_emission.h:112-115`), `fillSearchedLeafCarriers` sets
 `mbmi.interp_filters` (`:156`), and `writeSearchedInterGridLeaf` calls the
 landed `entropy::writeMbInterpFilter` after the motion-mode / compound
 group (`:553`); `pipeline.{h,cpp}` `encodeFrameInterQ` gains a trailing
 `int ifsLevel = 0` (`pipeline.h:339`; `pipeline.cpp:2545`, assert `:2560`,
 plan fields `:2976-2980`). New `tests/test_p2_15_ifs.cpp` (2 cases / 265
 assertions: `:192` dtrace7 replay, `:279` enableIfs=0 toggle);
 `expected_rdo.txt` 663,938 -> 664,574 B / 6,578 -> 6,582 lines (+4
 `dtrace7` rows at 6,579-6,582; 663,938-byte prefix byte-identical; sha256
 D60A23D9...1F73F1); 7 candidates (nc 2/1/2/2), compiled-SVT == port costs,
 chosen 1/0/1/1, all chosen packs 65537 (SMOOTH/SMOOTH). l6 384/384 cases /
 554,731 assertions (P2-15 filter 2/2; live filter at this docs pass: 2/2
 cases / 265 assertions); ctest 20/20 @ 373.93 s; GATE 442 / 920,805 B diff
 0 and `expected_p2search` 665 / 60,034 B diff 0 (both re-run live at this
 docs pass); no l5/l7/l16/l17/l18 source change.

 P2-15b (`e75d75b`, 2026-12-17) landed inter-intra on the top-left 32x32 leaf
 (artifact F2). `inter_decision.{h,cpp}`: `InterDecisionInput.enableInterintra`
 (`inter_decision.h:121`), II fields on `InterDecisionCand` / `MdCand` /
 `BlockModeInfo` (`:160-163`); `enableInterintra = 1` sets
 `seqHdr.enableInterintraCompound = 1` (`applyMotionModeHeader` `:843-845`);
 `fillIiIntraBuffers` (`:546`) builds the four luma predictors with
 `intra::buildIntraPredictors` at the origin where every neighbour is
 unavailable: DC 128, V 127, H 129, SMOOTH from above 127 / left 129 / corner
 128 (`enc_intra_prediction.c:86-225`) - a deliberate deviation from the
 briefed constant 128; the chroma callback does the same for 16x16 planes.
 `runInjection` gives the TL leaf (`px == 0 && py == 0`) `iiEnabled = 1`,
 `interIntraCfg = 1`, `wedgeModeSq/Nsq = 0`, fills `InterIntraSearchCtx`
 (bsize BLOCK_32X32, source origin, `interIntraModeFacBits`,
 `wedgeIdxFacBits[bsize]`, `useRdModel = 0` SSE arm, lambda 33,847,
 quantizer) and `nsDriverCtxt.ii`, and calls `inter::initIiMasks()`
 (`:1541-1560`); `makeInjNsDrivers` now runs when `iiOn || (obmcOn && ov != 0)
 || warpedOn` (`:1857`) - the TL leaf has `ov = 0`, so the old gate never
 bound the II callback; the builder binds only non-null carriers, so
 pre-P2-15b cells keep their exact driver set. `interFastCostCb` projects
 `c.interintra_mode` / `c.use_wedge` / `c.interintra_wedge_index`
 (`:1105-1110`); `predictInjected` / `interPredictCb` / `buildTrace` /
 `fillClBlk` / `putGridLeaf` carry the II fields. `inter_rate_bridge.cpp:97-99`
 copies the real l7 II default CDFs (was uniform placeholders).
 `inter_emission.{h,cpp}`: `InterSearchedLeafPlan` II fields
 (`inter_emission.h:120-124`), `mb.ref_frame[1] = INTRA_FRAME` (`:158`),
 `writeInterIntraBlock` after the MV suffix and before the motion-mode block
 (`:545`); `pipeline.{h,cpp}` `encodeFrameInterQ` trailing
 `int interintraLevel = 0` (`pipeline.h:340`; `pipeline.cpp:2545`, assert
 `:2563`, plan field `:2990`). New `tests/test_p2_15_ii.cpp` (2 cases / 299
 assertions: `:178` dtrace8 replay, `:241` enableInterintra=0 toggle; fixture
 `s1'(x,y) = (shifted + 128 + 1) >> 1`; chosen TL candidate 3 NEWMV (26,-4)
 packed -262118, pred (0,0), drl 0, II DC non-wedge, refs LAST/INTRA, cost
 2,527,390; TR NEWMV (36,-6) pred (26,-4); BL/BR NEARESTMV (26,-4));
 `expected_rdo.txt` 664,574 -> 665,380 B / 6,582 -> 6,586 lines (+4
 `dtrace8` rows at 6,583-6,586; 83/53/53/53 tokens; nc 4/2/2/2 = 10
 candidates; 664,574-byte prefix byte-identical; sha256 848C7B3B...941B1F);
 10/10 compiled-SVT == port costs, chosen 3/1/0/0; M3 `fillIiIntraBuffers`
 intrapred-128 mutation fails the replay (TL II luma 13,872 vs 13,808, cost
 2,527,390 vs 2,519,198); l6 386/386 cases / 555,030 assertions (P2-15b
 filter 2/2; live filter and full exe re-run at this docs pass: 2/2 cases /
 299 assertions, 386/386 / 555,030 in 71.2 s); ctest 20/20 @ 373.69 s; GATE
 442 / 920,805 B diff 0 and `expected_p2search` 665 / 60,034 B diff 0 (both
 re-run live at this docs pass); no l5/l8/l16/l17/l18 source change.

 P3-2 (`8ffa80f`, 2026-12-17) added the per-quadrant source-to-recon
 distortion in `src/l6_pipeline/rd_dist.{h,cpp}` (55 + 46 lines;
 `pipeline::calcScrToReconDistPerQuadrant` at `rd_dist.cpp:8` over
 `QuadDistInput`, 50 nb from `product_coding_loop.c:7980-8033`) over the
 landed `picops::spatialFullDistortion`: four quadrants in `c + (r << 1)`
 order, `quadrantSize = sqSize >> 1`, chroma added only when `hasUv &&
 uvMode <= 1 && quadrantSize > 4`. Oracle: `golden_p3rd` Section 5
 `rd_quad` 12 rows (fixed 96x96/48x48 stride fixture; sq 4/8/16/32/64 +
 rect 8x16, has_uv 0/1, uv_mode 0/1/2, offset origins);
 `expected_p3rd.txt` 59 -> 71 rows / 9,981 -> 10,701 B sha256
 `F54316AA...52488930`; `svt_p3rd_gen.c` 739 -> 816 lines / 31,435 ->
 35,453 B LF-only. New `tests/test_p3_2_rd_dist.cpp` (148 lines, 2 cases
 / 106 assertions: 12-row replay + quadrant-order perturbation + chroma
 gates); `av1_l6_pipeline_tests` CMakeLists adds `rd_dist.cpp` + the
 test. RED C1083 `'rd_dist.h'`; GREEN P3-2 2/2 / 106, l6_pipeline 388/388
 / 555,136 (was 386/386 / 555,030), ctest 20/20 @ 382.98 s; 10/10
 mutations killed. P3-1 (`6bbd2f3`, 2026-12-17) touched only
 `inter_rate_bridge.cpp` in l6: `buildDefaultInterRateTables` loops
 `MAX_TX_CATS` x `TX_SIZE_CONTEXTS` 3 and `TXFM_PARTITION_CONTEXTS`
 filling the new `tx_size_cdf` / `txfm_partition_cdf` rows with uniform
 placeholders (fast-cost path does not read them; real defaults +
 `allowUpdateCdf` are P3-7); l6_pipeline stayed 386/386 / 555,030 at
 `6bbd2f3`. Guards at `8ffa80f` (live re-run at this docs pass): GATE
 920,805 B / 442 lines diff 0; `expected_rdo` 665,380 B / 6,586 lines
 diff 0; `expected_p2search` 60,034 B / 665 rows diff 0; `expected_p3rd`
 10,701 B / 71 rows diff 0; 21 `.obu` + 10 raws untouched. Next: P3-2b
 coeff bits -> P3-3 context generation + init_fast_loop -> P3-4
 full_loop_core -> P3-5 chooser -> P3-6 TX search -> P3-7 config/stats ->
 P3-8 CFL -> P3-9 partition search -> P3-10 switch-over + deliberate
 re-baseline.

 P3-2b/P3-3 (`e65830b`/`ecbf2b6`, 2026-12-17) touched no l6 pipeline
 composition path: the new `tests/test_p3_2b_txb.cpp` (505 lines at
 `1caa85a`, 6 cases / 875 assertions) and `tests/test_p3_3_ctxgen.cpp`
 (171 lines, 2 cases / 401 assertions) live in `av1_l6_pipeline_tests`
 because only that target links `av1_entropy` + `av1_rdo`; the only l6
 source edits are `coding_loop_helpers.{h,cpp}` (`FastLoopInitState` at
 `coding_loop_helpers.h:863`; `productCodingLoopInitFastLoop` at
 `coding_loop_helpers.cpp:2235`; 6 nb: zeroes `ctx->tx_depth` and
 `ctx->blk_ptr->block_mi.tx_depth` then calls
 `l16_rdo::codingLoopContextGeneration`; the parked note is retired) and
 `md_core.cpp` (+2/-9 net -7: its file-local `isInterSinglerefMode` copy is
 removed now that the new `inter_ctx.h` include makes
 `l16_rdo::isInterSinglerefMode` visible via ADL; the call sites at
 `md_core.cpp:1929` / `:2313` use the shared l16 helper; range-identical
 NEARESTMV..NEAREST_NEARESTMV = 13..16). `pipeline.cpp`'s l7 token copy
 (`:375-391` at `1caa85a`) carries the 5th token table after P3-2b grew
 `FcTokenCdfs` to `L16_TX_SIZES` (no `pipeline.cpp` edit: the
 `sizeof(token.txbSkipCdf)` copy grew with the struct; the old 4-table copy
 truncated it). Oracle: `golden_p3rd` Sections 6-10 - `txb` 95, `txb_pd0`
 76, `txb_comp` 5, `txb_upd` 8, `ctxgen` 24 -> `expected_p3rd.txt` 71 -> 255
 -> 279 rows / 10,701 -> 21,819 -> 24,183 B sha256
 `B0B16575774F61EB85A03AC1FC340C398F37E37B8CE2C7AA8C0C1DD686A21175`.
 GREEN: P3-2b 6/6 / 875, P3-3 2/2 / 401; l6_pipeline 394/394 / 556,011 then
 396/396 / 556,413; ctest 20/20 @ 377.99 s then 375.64 s. Guards at
 `1caa85a`: GATE 920,805 B / 442 lines diff 0; `expected_rdo` 665,380 B /
 6,586 lines diff 0; `expected_p2search` 60,034 B / 665 rows diff 0;
 `expected_p3rd` 24,183 B / 279 rows diff 0; 21 `.obu` + 10 raws untouched.
 Deviations: `inter_rate_bridge` uniform placeholders for `tx_size_cdf[3]`
 / `txfm_partition_cdf[15..20]` are not read by ctxgen or `full_cost` and
 stay P3-7; one transient standalone l6 `svtPmeSadLoopKernel` `4067 == 4066`
 was flagged as a possible pre-existing order/uninit flake (not reproduced;
 12/12 in isolation and the next two full runs). P3 scope at `1caa85a`:
 additive cost/coeff/context surfaces only; no switch-over, no driver
 wiring, no new artifact, no re-baseline; `1caa85a` is docs-only (P3-4
 state/plan: measured spans 58 + 195 + 308 + 166 nb). Next: P3-4
 full_loop_core single-DCT -> P3-5 product_full_mode_decision -> P3-6 TX
 search -> P3-7 config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10
 switch-over + deliberate re-baseline.

 P3-4 (`2ef76a3`, 2026-12-17) added the `full_loop_core` single-DCT path in
 l6: `md_core.cpp` +851/-37 lines (746 nb) + `md_core.h` +144/-1 (87 nb) +
 `rd_cost.h` +6/-6 (1 nb) = 834 nb production. Ported bodies:
 `av1PerformInverseTransformReconLuma` (`md_core.cpp:3982`),
 `av1PerformInverseTransformRecon` (`:4031`), `getEffectiveAcBias` (`:4220`),
 `skipChromaRateEst` (`:4233`), `getStartEndTxDepth` (`:4401`),
 `performDctDctTx` (`:4423`), `svtAomFullLoopUv` (`:4602`), `fullLoopCore`
 (`:4837`), plus `av1GetMaxEob` (`:3881`), `invTransformReconWrapper`
 (`:3892`), `pictureCopyY/Cb/Cr` (`:3927/:3937/:3948`) and the real leaf
 binders `flRealEstimateTransform` (`:4348`), `flRealQuantizeInvQuantize`
 (`:4362`), `flRealInvTransformRecon` (`:4377`), `bindRealFullLoopLeaves`
 (`:4391`). `mdStage1`/`mdStage2`/`mdStage3` call
 `(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)`
 (`md_core.cpp:281` / `:316` / `:426`); the drivers leave `fullLoopFn` null
 so the P2 forced/search path is unchanged and 21 `.obu` + 10 raws stay
 byte-identical. `rd_cost.h` drops its duplicate `kComponent*` constants and
 includes `l16_rdo/full_loop.h` (`rd_cost.h:32`; the constants live at
 `src/l16_rdo/full_loop.h:85-90`). Oracle (narrowed, named): `golden_p3rd` Section 11
 = 30 rows (`fl_recon_luma` 5, `fl_recon` 5, `fl_tx` 6, `fl_loop` 14) over
 the 64x64 4:2:0 q100 2x2-cell fixture; fixture leaves exact formulas in
 `main_p3rd.c:183/:197/:224` and `test_p3_4_full_loop.cpp:188/:198`
 (`coeff = residual*8`; q 93/112; `recon_coeff = quant*q`; eob = last
 nonzero scan + 1; `rec = clip(pred + recon_coeff/8)`); everything else
 reference verbatim; TXS/TXT/CFL/chroma-detector/WM-refinement/ac_bias/SSIM/
 `update_skip_ctx_dc_sign_ctx`/`bypass_encdec` assert-gated
 (`p3rd_shims.h:902-963`; P3-6/P3-7/P3-8/P3-10). Three real-leaf bridge
 tests: nonzero 32x32 inter leaf + chroma with independent
 `estimateTransformN2` + `quantizeInvQuantize` + `invTransformReconWrapper`
 composition (`test_p3_4_full_loop.cpp:781`; pins eob/quant/recon,
 `full_dist == (SSD_Y+SSD_U+SSD_V)<<4`, `full_cost == RDCOST(33847,
 total_rate, full_dist)`), zero-residual skip-mode row (`:868`;
 `full_cost 1190 / total_rate 18 / full_dist 0 / skip_mode 1` + 3 recon
 digests), and `mdStage3` null-fallback == direct `fullLoopCore` (`:915`).
 Bugs caught: `FlCtx::blk_y_has_coeff` was `uint8_t` -> `uint16_t`
 (`md_core.h:331`; `coding_unit.h:179`; 16 TUs at 64x64 depth 2; the 0xA5A5
 rows forced it); and neither oracle `main()` (`main_p3rd.c:2367`) nor the
 replay (`test_p3_4_full_loop.cpp:139`) called `svt_aom_build_tx_org()` /
 `pipeline::buildTxOrg()` (`transforms.c:55`; `coding_loop_helpers.cpp:575`),
 so every TU origin was (0,0) and M2 (`recon is_inter=false`) survived until
 the table was built. RED C2039 `bindRealFullLoopLeaves`/C3861 `fullLoopCore`
 then 3/8 cases / 28/401 assertions -> GREEN P3-4 8/401, l6_pipeline
 406/406 / 558,139 (was 396/396 / 556,413 at `1caa85a`), ctest 20/20 @
 376.34 s; 11/11 mutations killed; `expected_p3rd` 279 -> 309 rows / 24,183
 -> 27,418 B sha256 `9D067E33...964ED32`; `expected_rdo` 665,380 B /
 6,586 lines, GATE 442 / 920,805 B, `expected_p2search` 665 / 60,034 B and
 21 `.obu` + 10 raws unchanged. Deviations: aligned-width/height distortion
 cropping ported but unexercised (2x2 grid fills 64x64); fixture leaves not
 real transform math (real-leaf bridge covers one nonzero 32x32 leaf +
 chroma and the zero-residual row); `bypass_encdec` gated; TXS-enabled
 `getStartEndTxDepth` arms and `txShortcutBypassTxTh` shortcut gated (P3-6);
 chroma detector/CFL gated (P3-8). Next: P3-5.

 P3-5 (`5d2778d`, 2026-12-17) added the full-RD selector +
 block-signal commit: new `full_mode_decision.{h,cpp}` in l6 (79 + 237
 lines; 213 nb = `.cpp` 174 + `.h` 31 + `md_core.h` 8) and `md_core.h`
 +12 lines (`MdcWmParams` `:114-122`, `MdCand::drl_index` `:161`,
 `MdCand::wm_params[2]` `:163`). `pipeline::productFullModeDecision`
 (`full_mode_decision.cpp:77`) ports `svt_aom_product_full_mode_decision`
 (`mode_decision.c:3882-4132`) over `FullMdBlk` (`.h:47`) and `FullMdEnv`
 (`.h:57`; `kFullMdRefTypes` 29 `.h:40`): strict-`<` first-min over
 `full_cost` gated `stage3TotalCount > 1`; unipred bias
 `cost * uni_psy_bias[picture_qp] / 100` for single-ref INTER when
 `sharpnessUnipredBias && isNoiseLevel`; `RDCOST(full_sb_lambda_md[0],
 total_rate, full_dist)` written unless `pd_pass == 1 && fixed_partition`;
 `fillBlockModeInfo` (`:37`) projection; INTER `drl_index`/compound-average
 assert/`palette_size` 0/`predmv[0..1]`/wm copy (`copyWm` `:66`)/pd_pass 1
 `inter_mode_ctx` + `av1DrlCtx` `drl_ctx[0..1]`/`drl_ctx_near[0..1]`; INTRA
 palette no-copy + `skip_mode_allowed = 0`; TX `skip_mode |=
 !block_has_coeff` with bf y/u/v clear, `skip = !block_has_coeff`,
 tx_type/tx_type_uv, eob/quant_dc copies. `generateMdStage0Cand`
 (`md_inject.cpp:1549`) and `av1DrlCtx` (`md_slices2.cpp:428`) were already
 landed in P2; P3-5 adds compiled-SVT `full_md_drl` rows and pins
 `av1DrlCtx` through the winner commit. Oracle Section 12 = 31 rows:
 `full_md_drl` 12 (4 weight stacks x refIdx 0..2; REF_CAT_LEVEL 640 both
 ways), `full_md` 19 (145 tokens = tag + 78 inputs + 66 outputs; cases
 0-18). RED: intermediate C2039s then first complete build passed (2 cases
 / 1,325 assertions) -> 24/24 mutations killed; GREEN P3-5 2/1,325,
 l6_pipeline 406/406 / 558,139, ctest 20/20 @ 388.93 s; `expected_p3rd`
 309 -> 340 rows / 27,418 -> 34,388 B sha256
 `880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F`;
 `expected_rdo` 665,380 B / 6,586 lines, GATE 442 / 920,805 B,
 `expected_p2search` 665 / 60,034 B and 21 `.obu` + 10 raws unchanged.
 Named gates: SSIM selector (`:84`), palette pmi/color_idx_map copy (`:180`),
 bypass_encdec coeff copy (`:231`), compound winner at pd_pass 1 (`:143`;
 single-ref `av1_ref_frame_type` shim `p3rd_shims.h:971`), rows 32x32 only.
 Row-description corrections measured from the committed rows: `full_md`
 case 0's winner at idx1 is mode 16 NEWMV (not NEARMV); INTRA case 7
 outputs `skip` 1 and `skip_mode` 0 because the non-intrabc arm clears
 `skip_mode_allowed` (the `skip_mode` 1 + bf y/u/v clear arm is INTER case
 10); the oracle comments at `main_p3rd.c:1979`/`:2008` say 18 cases for 19
 rows. P3 scope at `5d2778d`: additive full-loop/selector surfaces only;
 no switch-over, no driver wiring, no new artifact, no re-baseline. P3-6
 state: `getStartEndTxDepth` folds `txsEnabled == 0` and asserts on the
 TXS-enabled arm (`md_core.cpp:4408`); `performDctDctTx` is the single-TU
 `tx_depth 0` arm; `search_dct_dct_only` returns true (TXT off);
 `perform_tx_partitioning` gated assert (`md_core.cpp:4891`); shortcut gates
 ported but no row sets them; `mds_do_txs`/`mds_do_txt` false. Next: P3-6 TX
 search (`perform_tx_partitioning` + txs-enabled `getStartEndTxDepth` arms +
 shortcuts; `golden_p3rd` Section 13 `full_tx` rows; ~600-900 nb) -> P3-7
 config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10 switch-over +
 deliberate re-baseline.

 P3-6 (`27fa48a`, 2026-12-17) added the DCT-only TX search to l6
 `md_core.{h,cpp}` (+497/-42 `.cpp`, +55/-3 `.h`; 552 added non-test src
 lines): `getEndTxDepth` (`md_core.cpp:4407`), `searchDctDctOnly` (`:4434`),
 all arms of `getStartEndTxDepth` (`:4458`; the P3-4 TXS gate is gone),
 `flFullCostCtx` (`:4496`), `initTxCandBf` (`:4534`), `updateTxCandBf`
 (`:4563`), `txTypeSearchDctOnly` (`:4591`; asserts `only_dct_dct`),
 `performTxPartitioning` (`:4789`), `fullLoopCore` (`:5314`; TX dispatch
 `:5350-5371`) and `rightSignedShift` (`:4216`); `FlCtx` TX-search fields
 `md_core.h:482-495`. The drivers still leave `txsEnabled` 0, so no artifact
 changes. Oracle: `golden_p3rd` Section 13 = 68 rows (`tx_dct_only` 22,
 `tx_start_end` 19, `full_tx` 27); `expected_p3rd` 340 -> 408 rows / 34,388
 -> 44,492 B sha256 `C6722D8A...AFCC70`; new `tests/test_p3_6_full_tx.cpp`
 (741 lines, 3 cases / 1,062 assertions); `test_p3_4_full_loop.cpp` section
 7 rewritten (P3-4 8/8 / 417, was 401); row-count cases 16 -> 19 tags (22/
 19/27). RED LNK2019 `pipeline::mdc::searchDctDctOnly` from
 `test_p3_6_full_tx.obj` (+LNK1120); port debug 120 -> 41 -> 9 -> 0 failed;
 GREEN P3-6 3/3 / 1,062, P3-4 8/8 / 417, l16 370/370 / 7,076,640, ctest
 20/20 @ 376.92 s; 10/10 mutations killed; `expected_rdo` 665,380 B / 6,586
 lines, GATE 442 / 920,805 B, `expected_p2search` 665 / 60,034 B and 21
 `.obu` + 10 raws unchanged. Named gates: intra TXS + multi-type TXT (P3-6b
 assert), ac_bias/SSIM asserted out; 16-byte `quant_dc_y` copy vs ref
 64-byte over-copy; TX_64X64 TX-domain distortion stride/cap 32; flagged
 P3-1 `xd->n8_w/n8_h` `>>3` vs ref `>>2` defect NOT fixed (fix +
 re-baseline at P3-10; fixture anchors `main_p3rd.c:388-389,471-472,
 624-625` at `964107d`, `full_tx` reset `:2766-2769`). P3-5 correction
 paragraph applied in `27fa48a` (design doc + `main_p3rd.c` comments; no row
 bytes): case 0 winner idx1 NEWMV mode 16; case 7 skip 1 / skip_mode 0;
 18 -> 19 `full_md` cases.

 P3-7a (`964107d`, 2026-12-18) replaced the P3-1 uniform tx CDF placeholders
 with the real reference defaults: `inter_rate_bridge.{h,cpp}` (+19/-12,
 +14/-10) copies l7 `InterFc::tx_size_cdf` / `txfm_partition_cdf` via
 `copyFamily` (`:123-124`) with two layout `static_assert`s (`:26-32`), and
 `initFrameRateTables` (`:158`; l16 `md_inject.cpp:1795`) derives the real
 `txSizeFacBits` / `txfmPartitionFacBits` (`md_rate_estimation.c:228-236`);
 header scope comment `:19-31` names the remaining uniform families (y_mode
 / cfl_* / restore / intrabc). Oracle: `golden_p3rd` Section 14 = 4 `tx_cdf`
 rows; `expected_p3rd` 408 -> 412 rows / 44,492 -> 44,628 B sha256
 `2B97AB04...3F53ECB`; new `tests/test_p3_7_tx_cdfs.cpp` (166 lines, 2 cases /
 114 assertions); row-count cases 19 -> 20 tags. RED first complete run
 2 cases / 0 passed / 2 failed (28 assertions / 15 passed / 13 failed; stale
 l7/bridge objects, fixed by touch+rebuild), then bridge SIGSEGV Stack
 overflow (`InterRateTables` on the stack, now heap); GREEN P3-7 2/2 / 114,
 l6 P3* 25/25 / 4,305, l7 103/103 / 97,676, l16 370/370 / 7,076,640, ctest
 20/20 @ 376.93 s; 6/6 mutations killed; `expected_rdo` 665,380 B / 6,586
 lines, GATE 442 / 920,805 B, `expected_p2search` 665 / 60,034 B and 21
 `.obu` + 10 raws unchanged. P3 scope at `964107d`: additive TX-search +
 real tx-CDF defaults only; no switch-over, no driver wiring, no new
 artifact, no re-baseline. Next: P3-7b config/stats -> P3-8 CFL -> P3-9
 partition search -> P3-10 switch-over + deliberate re-baseline.

 P3-7b/P3-8a (`fae3c5d`/`7fc81f1`, 2026-12-18): P3-7b is an l16 change
 (`mode_config` composition + coeff-level derivation) plus row-count bumps in
 l6 tests (`test_p3_2b_txb.cpp` +4/-2). P3-8a is the CFL addition to l6: new
 `src/l6_pipeline/md_cfl.{h,cpp}` (75 + 310 lines) with `cflIdxToAlpha`
 (`md_cfl.cpp:52`), `cflPredictLbd` (`:64`), `cflLumaSubsampling420Lbd`
 (`:79`), `subtractAverage` (`:91`), `computeCflAcComponents` (`:110`),
 `av1CostCalcCfl` (`:136`) and `mdCflRdPickAlpha` (`:203`), and `md_core.h`
 +10 carriers (`MdCand` `cfl_alpha_idx`/`cfl_alpha_signs` `:163-164`;
 `FlCtx` `predBufQ3`/`scratchPrediction`/`cflItrTh`/`allowScreenContentTools`/
 `allowIntrabcFrame` `:334-338`); `src/l6_pipeline/CMakeLists.txt` +1/-1 adds
 `md_cfl.cpp`; `test_p3_4_full_loop.cpp` +316/-1 adds the 8 Section 16 replay
 cases (`:1107`; P3-8 filter 8/8 / 1,982 assertions at `7fc81f1`); row-count
 cases 22 -> 29 tags in `test_p3_2b_txb.cpp` (+10/-2) and l16's
 `test_p3_1_full_cost.cpp`. `test_coding_loop_driver.cpp`'s `encodeB` heap
 OOB is fixed (`:2395-2398`, `:2409` at `7fc81f1`: recon16 12,288 B, recon8
 6,144 B, recon16_v offset 10,240; assertions unchanged; 25/25 stress runs).
 Scope: the CFL arm is gated `!is_inter && md_stage == MD_STAGE_3 &&
 cfl_ctrls.enabled && max(bh,bw) <= 32` (`product_coding_loop.c:6880-6896`),
 so CFL is NOT on the P3-10 64x64 inter-grid critical path; driver wiring is
 P3-8b. Oracle: `golden_p3rd` Sections 15-16 (`expected_p3rd` 412 -> 566 ->
 1,021 rows / 44,628 -> 72,782 -> 91,495 B sha256 `4656DB8B...282449C9`).
 GREEN: P3-7b 4/4 / 7,656, P3-8 8/8 / 1,982; l6 411/411 / 559,337 at
 `fae3c5d` then 419/419 / 561,326 at `7fc81f1`; ctest 20/20 @ 375.93 s then
 375.71 s. P3 scope at `7fc81f1`: l6 gains the CFL cost/alpha surface and
 the `encodeB` test fix; no driver wiring, no artifact move, no re-baseline;
 21 `.obu` + 10 raws unchanged. Next: P3-9 partition search -> P3-10
 switch-over + deliberate re-baseline.

 P3-9a (`66765be`, 2026-12-18): partition search foundations added to l6:
 new `src/l6_pipeline/md_partition.{h,cpp}` (149 lines / 7,047 B + 204 lines
 / 9,930 B; +353 added non-test src lines, 307 non-blank = 134 + 173) with
 `updatePartNeighs` (`md_partition.cpp:40`; `product_coding_loop.c
 :10638-10650`) and `testDepth` (`:56`; `:10788-10933`) over the carriers
 `PartGeom` (`md_partition.h:35`), `PartBlk` (`:44`), `PartTree` (`:52`),
 `PartScan` (`:66`), `PartCallbacks` (`:78`), `PartCtx` (`:108`); walls
 `:81-103` (resetParams, initBlock, skipProcessingNsq, fasterMdSettingsNsq,
 updateRedundant, encodeBlock, updateAllNeighbourArrays, copyNeighbourArrays);
 `src/l6_pipeline/CMakeLists.txt` +3/-2 adds `md_partition.cpp` and new
 `tests/test_p3_9_partition.cpp` (405 lines / 18,613 B; 388 non-blank; 4
 cases / 958 assertions at `66765be`: `:205` part_ctx, `:235` part_rate,
 `:268` part_depth, `:376` discriminators); row-count bumps 29 -> 32 tags +
 `part_ctx` 10 / `part_rate` 47 / `part_depth` 34 in `test_p3_2b_txb.cpp`
 (+6/-2) and `test_p3_4_full_loop.cpp` (+4/-1), and in l16
 `test_p3_1_full_cost.cpp` (+6/-2) / `test_p3_7b_mode_cfg.cpp` (+6/-2).
 Scope at `66765be`: additive partition-search foundations + Section 17
 oracle rows only; the real NSQ skip family (`md_core.h:1325`
 `getSkipProcessingNsqBlock`, `:1370` `fasterMdSettingsNsq`, `:1365`
 `evalSubDepthSkipCond1`, `:1360` `updateRedundant`) and the neighbour-array
 updates (`coding_loop_helpers.h:381` `mdUpdateAllNeighbourArrays`, `:387`
 `mdUpdateAllNeighbourArraysMultiple`, `:393` `copyNeighbourArrays`) are on
 tree but still record-only callbacks in Section 17; wiring them and the
 recursive tree (`test_split_partition` / `svt_aom_pick_partition`) is
 P3-9b. No driver wiring, no artifact move, no re-baseline; 21 `.obu` + 10
 raws unchanged. GREEN: P3-9a 4/4 / 958; l6 423/423 / 562,290 (was 419/419 /
 561,326; +4 cases / 958 + 6 row-count assertions in l6); l16 P3 filter
 11/11 / 16,032; ctest 20/20 @ 375.19 s (l6 pipeline 70.31 s, l16_rdo
 1.10 s); 26/26 mutations killed. Oracle: `golden_p3rd` Section 17
 (`expected_p3rd` 1,021 -> 1,112 rows / 91,495 -> 100,566 B sha256
 001F1E0D...41B42A, 91,495-byte prefix byte-identical at `66765be`). Next:
 P3-9b partition tree -> P3-10 switch-over + deliberate re-baseline.

 P3-10 (`8a5fcc3`, 2026-12-18): the full-RD inter switch-over. `runStage0`
 in `src/l6_pipeline/inter_decision.cpp` (`:2508`; +746/-10 `.cpp` = 3,453
 lines / 155,391 B, +52/-7 `.h` = 386 lines / 18,930 B) keeps the P2 MDS0
 fast pass (`runInjection` `:1544` + `mdStage0`/`fastLoopCore` fast trace)
 and then runs the real chain over the same candidate buffers:
 `configureFullRd` (`:2091`, P3-7b ENC_MR base inter cell -> TXS on /
 `TX_MODE_SELECT` / `setTxShortcutCtrls(0)`, SSSE_MDS1, `setRateEstCtrls(1)`,
 `av1LambdaAssignMd` `:2170` -> full lambda 33,847 at q100, the dtrace9
 lambda) -> `buildFullRdQuant` (`:1994`, q100 8-bit rows from l15_rc +
 invert) -> `bindRealFullLoopLeaves` (`:2269`, real l3/l16 leaves) ->
 `resetTxfmContext` (`:2066`, 0xFF invalid fill) / `updateTxfmContextLeaf`
 (`:2082`, after each chosen leaf) -> `runFullRdStages` (`:2413`): class
 slots via `candSlotOf`, `mdStage1` per class (`:2462`) -> `mdStage2`
 (`:2470`) -> `mdStage3` (`:2475`) -> `productFullModeDecision` (`:2494`),
 `pd_pass` 0 for multi-ref compound cells and 1 otherwise; TXT off, update
 stats at P3 folds, lossless false. `buildTxOrg()` is called on first use
 in `runFullRdStages` (`:2421`): the reference calls `svt_aom_build_tx_org`
 once at init and the l19 artifact drivers never run the l6 test-harness
 init, so depth-1/2 TXS and TX_64X64 origins collapsed to (0,0) (found by
 the l19 F2 bring-up; see below). `InterDecisionInput` gains
 `srcU/srcStrideU/srcV/srcStrideV` (`inter_decision.h:64-67`);
 `InterDecisionCand` gains `fullCost/fullDist/totalRate` (`:160-162`);
 `InterDecisionTrace` gains `fullRdValid` `:201`, `txDepth` `:202`,
 `totalRate` `:203`, `fullDist` `:204`, `skip` `:205`, `blockHasCoeff`
 `:206`, `cntNzCoeff` `:207`, `txTypeY/txTypeUv` `:208-209`, `eobY/U/V`
 `:210-212`, `quantDcY/U/V` `:213-215`, `reconHashY/U/V` `:216-218`.
 `buildTrace` (`:2707`) overlays the full-RD winner/cost (`:2742-2747`);
 `fillClBlk` (`:2789`) overlays the full-RD block state (`:2843-2849`);
 `runInterDecisionTrace` (`:2964`) / `runInterGridTrace` (`:3171`) stay
 fast-only and `chooseBestInterCandidate` (`:2951`) serves them and the
 fast trace. `inter_rate_bridge.cpp` (+19/-1) copies the real coefficient
 token CDFs from l7 `EcFrameContext` (`:153-165`) and sets
 `in.estimateCoefficients = true` (`:175`); l7 source untouched.
 `test_p2_10_decision.cpp`, `p2_11_grid_decision.cpp`,
 `p2_13_motion_mode.cpp`, `p2_14a_gm.cpp`, `p2_14b_gm_rot.cpp`,
 `p2_15_ifs.cpp`, `p2_15_ii.cpp` gain `srcU/srcV` fixtures, full-cost
 assertions and the new `tests/p3_10_dtrace9.h` `DT9_CHECK` replay (8
 `DT9_CHECK` sites; `P3_DTRACE9_DUMP=1` re-dumps). Scope at `8a5fcc3`: the
 first l6 driver switch-over; adds `dtrace9` Section 19 (29 rows) and
 changes `dtrace8` row 3; only F2's artifact changed (323 B sha
 `5d47245b...36d013ee`; raw 12,288 B sha `4b27786b...50120f3d`). GREEN:
 l6 423/423 / 564,447 (was 562,290; live re-run at docs pass 71.1 s); full
 ctest 20/20 @ 376.43 s (commit-message). Next: P3-9b partition tree ->
 P4-3 consumes the carried skip/TX/EOB/coeff surface.

 P3-9b (`016b5d7`, 2026-12-18): recursive partition tree added to l6.
 `md_partition.{h,cpp}` 149 -> 207 lines / 7,047 -> 10,657 B and 204 -> 469
 lines / 9,930 -> 22,069 B (+304 non-blank added = 58 + 246; 12 non-blank
 deleted). Ported: `testSplitPartition` (`md_partition.cpp:332`;
 `product_coding_loop.c:10699-10786`), `pickPartition` (`:421`;
 `:10944-10991`), the PartCtx/PartTree -> `mdc::NsqSkipCtx`/`NsqTree` bridge
 (`makeNsqSkipCtx` `:47`, `makeNsqSqBlk` `:65`, `makeNsqTree` `:78`),
 `mdUpdateAllNeighbourArraysMultiple` (`:294`; `:676-689`),
 `getSkipProcessingNsqBlock` (`:315`; `:10279-10295`) and
 `evalSubDepthSkipCond1` (`:325`; `:10297-10325`); `syncGeomForNode` (`:109`)
 syncs `ctx->geom` per node bsize. Carriers `md_partition.h`: `PartBlk` `:45`
 (+`mode`/`total_rate`/`full_dist`), `PartTree` `:57` (+`split[4]` `:68`,
 `index` `:69`, `parent` `:70`), `PartScan` `:74` (+`split[4]` `:81`, `index`
 `:82`), `PartCtx` `:120` (+`use_accurate_part_ctx` `:136`,
 `parent_cost_bias`, depth thresholds, `leaf_partition_na`,
 `full_lambda_md[2]`, `rec_dist_per_quadrant[4]`, `min_nz_h/v`, `nsq`,
 `nsq_psq_txs`, `skip_sub_depth`); `PartCallbacks::skipProcessingNsq` `:99`
 gains `const PartScan* mds` (the P3-9a replay callback is updated;
 Section 17 rows byte-identical). New `tests/test_p3_9b_partition_tree.cpp`
 (532 lines / 25,770 B; 515 non-blank; 2 cases / 2,797 assertions; replay
 `:300`, discriminators `:431`) added to CMake (+3/-2); row counts 32 -> 33
 tags + `part_tree` 42 in `test_p3_1_full_cost.cpp` (+4/-2),
 `test_p3_7b_mode_cfg.cpp` (+3/-2), `test_p3_2b_txb.cpp` (+3/-2) and
 `test_p3_4_full_loop.cpp` (+4/-1). Scope at `016b5d7`: the recursive
 driver over a single-SB 3-level flat tree + Section 18 oracle only; no
 driver wiring, no artifact move, no re-baseline; 21 `.obu` + 10 raws
 unchanged; l6 425/425 / 567,246 (live 73.1 s at this docs pass; was
 423/564,447). Next: P4-3 consumes the P3-10 full-RD surface + this tree;
 P4-8 binds the `PartCallbacks` walls to real l6/l19 implementations.

 P4-1/P4-8/P4-11 (2026-12-18) touched no l6 source or test. P4-1 is
 l7/l8 + generator only. P4-8's session (`src/l20_api/av1_gpu_enc.cpp`)
 drives the existing keyframe walks: 4:2:0 `pipeline::encodeFrameChromaQ`
 (the CS4 chroma keyframe walk, lumaB = 64; the same walk as
 `structural_keyframe_color32.obu`) and mono
 `pipeline::encodeFrameAuto64x64Q` (the FS5b walk; the same as
 `structural_keyframe_d64.obu`), then `bitstream::assembleStream` (P4-1
 generic writer) for TD + SPS + OBU_FRAME; the session keeps the tapped
 recon for `--recon`. P4-11 is tools/docs only. Still the 64x64 single-frame
 keyframe path: P4-3 swaps in the generic recursive SB walk (and binds the
 `PartCallbacks` walls), P4-4/P4-6 extend tiles/frames, and P4-8 leaves the
 P3-10 full-RD inter path untouched. Next: P4-2/P4-3.

 P4-3 (`4d79008`, 2026-12-18 05:31:13 -0500) lands the first generic
 keyframe SB-grid walk (`encodeFrameKeyframeGridQ`, `pipeline.h:296`,
 `pipeline.cpp:2551-2721`; design comment `:2524-2550`) and is the only P4
 slice that touches l6 source/tests. Scope at `4d79008`: one tile, raster
 SB order, one all-NONE 64x64 leaf per SB, on the landed l7 writers (the
 composed equivalent of `write_modes_b`'s keyframe arm; `write_modes_b`
 (449 nb) + `svt_aom_write_modes_sb` (125) + `ec_update_neighbors` (58) +
 `set_mi_row_col` (39) were NOT ported verbatim and the
 `PartCallbacks` walls stay unbound by this slice). Per SB:
 `[partition NONE at BLOCK_64X64, has_rows/has_cols from the SB origin
 (py + 32 < H / px + 32 < W)]` `[skip=0 ctx 0]` `[kf luma DC at the
 neighbour-derived ctx]` `[uv DC, cfl=0]` `[luma TX_64X64 chain (32x32
 token domain)]` `[U then V TX_32X32 chains]`; skip=0 codes a real qindex
 residual (`qindex` 1..255; artifacts q100); TX_MODE_LARGEST (no tx-size
 symbol); 64x64 is not filter-intra-eligible (no FI symbol). Edge
 prediction uses the reference counts `nTopPx = hasTop ? min(64, W-px) : 0`
 and `nLeftPx = hasLeft ? min(64, H-py) : 0`, chroma `min(32, cw-uvX)` /
 `min(32, ch-uvY)` (`pipeline.cpp:2603-2604`, `:2671-2672`); residual
 pixels outside the visible frame are 0 (source = prediction, `:2619-2625`)
 so the coefficients reproduce the visible recon while the decoder clips
 the full block; `monochrome != 0` is luma only (`:2663-2667`). No
 split/vartx/tx-size/filter-intra/CDEF/restoration symbols: the forced tree
 is all-NONE 64x64 leaves, DC_PRED luma+UV only, 8-bit 4:2:0 or mono, single
 frame, one tile. +221 non-test nb (cpp 198 + h 23); the l7 clamp is in
 `src/l7_entropy/entropy.{h,cpp}` (`+32 nb`), not l6.

 Geometry gating lives in `src/l20_api` (`genericGeometrySupported`):
 W/H multiples of 8, max(W,H) <= 256 (the `DcSignLevelCoeffNa` above/left
 arrays hold 64 mi units), every 64x64 SB root with has_rows AND has_cols.
 Partial edge SBs with >= 32 px remaining (176x168: 48 cols / 40 rows) code
 full 64x64 leaves with edge-clamped contexts; < 32 px remaining (176x144
 bottom row 16 px; 1280x720 frame 16 px) forces a partition split and is
 refused with a named reason (P4-3 tail). 64x64 frames keep the pinned
 decision walks through the session, so the committed 64x64 artifacts/CLI
 gates stay byte-identical. New l6 test
 `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (229 lines / 217 nb;
 3 cases / 66,777 assertions; CMakeLists +2/-1): independent l7 read-back
 of the emitted tile in SB order (`readPartition` `:129`, `readSkip` `:133`,
 `readKfLumaMode` `:138`, `readUvMode` `:142`, `readBlockCoeffs` `:146` /
 `:160`) vs the encoder's decisions/eob/coefficients, `ecFrameCdfsEqual`
 `:172`, full-tile consumption `:183-185`, residual energy, visible recon
 coverage; cases `:190` (128x64, 128x128), `:202` (176x168, 192x128), `:224`
 (128x64 mono). RED: compile C2664 `writeBlockCoeffs` (`pipeline.cpp:2645`/
 `:2706`) + C2665 `readBlockCoeffs` (`test_p4_3_keyframe_grid.cpp:147`/
 `:162`); decode RED on the first all-NONE 176x144 attempt (libaom
 `Corrupt frame detected` / `Failed to decode tile data`, 0 bytes;
 libdav1d 38,016 B `diff=4198 first=22528` = luma row 128 bottom SB row;
 read-back `CHECK(1 == 0)` at `readPartition` for the 3 bottom-row SBs;
 root cause bottom SB row `has_rows = 0` and the reference 2-symbol
 `partition_gather_vert_alike` alias decodes symbol 0 as PARTITION_HORZ, so
 a 64x64 NONE leaf is not signalable; resolution all-NONE requires
 `has_rows && has_cols`; >= 32-px partial edges stay all-NONE; < 32-px
 edges refused). M1c (l7 write-side clamp loosened +4 mi units) -> 176x168
 decode `diff=15103 first=11392`; l6 P4-3 filter 3 cases / 2 passed / 1
 failed, 66,777 asserts / 58,956 passed / 7,821 failed; killed. GREEN: l6
 P4-3 filter 3/3 / 66,777; l6 pipeline full 428/428 / 634,023 (was 425
 cases; commit-message measured at `4d79008` - not re-run at this docs
 pass because the build-tree exe was rebuilt from a concurrent P4-3-tail
 WIP tree); cli 10/10 / 35,195; l7 108/108 / 98,240; ctest 21/21 @ 385.02 s
 (commit-message). Committed set at `4d79008`: 27 `.obu` + 15 raws
 (P4-2 +1; P4-3 +5 `.obu` + 5 raws: 128x64 2,153 B, 128x128 4,269 B,
 192x128 6,443 B, 176x168 9,594 B, 128x64 mono 785 B; raws 12,288 / 24,576
 / 36,864 / 44,352 / 8,192 B); existing 21 `.obu` + 10 raws byte-identical.
 Next: P4-3 tail recursive partition tree for sub-32-px edges (SPLIT at
 has_rows/has_cols false to 16x16 leaves; gathered 2-symbol aliases;
 filter-intra flag <= 32x32; TX_16X16 luma / TX_8X8 chroma; chroma 8x8
 prediction at 4:2:0; edge-NA clamp) -> 176x144 and 1280x720 frames; then
 verbatim `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/
 `set_mi_row_col` if required; P4-3b full-RD carried-state emission;
 P4-4 tiles; P4-6 multi-frame; P4-9/P4-10/P4-12.

 P4-3 tail (`fbd3866`, 2026-12-18 06:15:07 -0500) replaces the flat
 all-NONE walk with the forced recursive keyframe partition tree in
 `encodeFrameKeyframeGridQ` (`pipeline.h:284-319`, `pipeline.cpp:2535-3012`;
 +494 added / -198 superseded non-blank in `pipeline.{h,cpp}`; reference
 `svt_aom_write_modes_sb` `entropy_coding.c:5423-5551` +
 `encode_partition_av1` `:932-981`): 64x64 `PARTITION_NONE` iff `has_rows &&
 has_cols` (`(py+32)<H && (px+32)<W`), else `PARTITION_SPLIT` (one flag false
 -> gathered 2-symbol alias in `writePartition`, SPLIT = symbol 1; both false
 -> symbol-less forced SPLIT `:962-965`); 32x32 SPLIT always; 16x16 NONE
 through the full 10-symbol CDF; children TL/TR/BL/BR with out-of-frame
 children skipped (`:5497-5499`); leaf nodes are `encodeKeyframeGridNode`
 `:2914-2951` over `encodeKeyframeGridLeaf64` `:2670-2790` (unchanged:
 TX_64X64 luma + TX_32X32 chroma, cfl=0, no filter-intra flag) and
 `encodeKeyframeGridLeaf16` `:2792-2912`: `[skip=0][kf DC luma][uv DC cfl=1
 :2837][filter-intra flag 0 :2842-2845, allowed per svt_aom_filter_intra_allowed
 :5047-5059 (SPS filter_intra_level=1, DC_PRED, bsize <= 32x32), never
 chosen][luma TX_16X16 DCT_DCT :2846-2849][U then V TX_8X8 DCT_DCT, chroma
 8x8 UV_DC_PRED, edge counts min(8, cw-uvX)/min(8, ch-uvY) :2875-2906]`;
 `cfl_allowed=1` (`entropy_coding.c:5032`); `is_chroma_reference` always true
 at 4:2:0 (`common_utils.h:315-320`). Partition context: new
 `updatePartitionContextFull` (`entropy.h:663-678`, `entropy.cpp:2096-2104`)
 writes the full-height `left[mi_row+i]` at the leaf (`:2936`), fixing the
 real `&15` ring bug where a 64x64 SPLIT below a split row needs the left
 byte from the preceding 16x16 leaf (32x32 at (32,64) read `left[16] =
 INVALID` -> ctx 8 instead of `left[32] = 28` -> ctx 10; libdav1d 176x144
 `diff=3439 first=22560` (row 128, x=32), 1280x720 `diff=29798 first=901152`
 (row 704, x=32); libaom 0 B); old `updatePartitionContext`
 (`entropy.cpp:2088-2094`) keeps its ring for pinned callers; the decoder's
 `MAX_MIB_SIZE=32` mi ring (`av1_common_int.h:1443-1453`/`:1541-1546`) agrees
 for the forced tree. Wide NA: `DcSignLevelCoeffNaT<N>` (`entropy.h:818-830`);
 `DcSignLevelCoeffNa = <64>` stays 128 B (l19 stack frames unchanged -
 growing the single struct to 1024 B had overflowed the l19 stack at
 `test_forced_inter_driver.cpp:410` SIGSEGV); `DcSignLevelCoeffNaWide =
 <1024>` for the tree (1280x720 = 320 mi cols / 180 mi rows; 1024 covers
 4096-px frames); `writeBlockCoeffs`/`readBlockCoeffs` templated over N
 (`entropy.h:875-890`, `entropy.cpp:2535-2582`, explicit `<64>`/`<1024>`
 instantiations `:2840-2867`). Geometry: `keyframeGridGeometryValid`
 `pipeline.cpp:2564-2585` (`pipeline.h:307`) = W/H multiples of 8, max 4096,
 every reached 16x16 leaf both flags; `keyframeGridLeafCount` `:2604-2612`;
 admits 32x32/48x48/64x80/80x64/64x96/176x144/1280x720, refuses 72x64/64x72
 (named refusal `:2541-2550`); coeffs/eobs indexed per leaf in DFS order
 (`:2987-2992`). New l6 test file 392 / 372 / 17,031 B; recursive read-back
 oracle `readBack` `:250-283` (`ReadCtx::node` `:210-246` + `readPartition`
 `:233`; `ReadCtx::leaf` `:130-208` with `updatePartitionContextFull` `:141`,
 `readSkip` `:142`, `readKfLumaMode` `:149`, `readUvMode` `:153`/`:163`,
 16x16 `filterIntraAllowed` + filter-intra symbol 0 `:157-161`, luma
 `readBlockCoeffs` `:169`/`:173`, chroma `:197`; `ecFrameCdfsEqual` `:274`,
 full-tile `odEcDecTell` `:280-282`), per-leaf coeff compare aggregated into
 one mismatch CHECK per block (`:180-184`, `:203-206`); 7 cases / 4,590
 assertions (was 3 / 66,777; lower count, same coverage): cases `:287`
 (128x64, 128x128), `:299` (176x168, 192x128), `:322` (176x144 17 leaves),
 `:343` (1280x720 300 leaves), `:353` (80x64 5, 64x96 9, 32x32 4), `:379`
 (128x64 mono), `:386` (80x64 mono). RED: compile C2039
 `keyframeGridGeometryValid`/`keyframeGridLeafCount` (`:62/63`, C3861 too);
 semantic 176x144 read NONE expected SPLIT got alias 0 -> HORZ + 1280x720 old
 `pAbove[64]` SIGSEGV; real decoders with `&15` context write (above); CLI
 gate 32,298 -> 32,299 assertions with the new artifacts absent. Mutations:
 M1 alias->0 (l6 3 failed cases / 69 failed assertions, CLI 916 failed,
 dav1d `diff=4210 first=22528`); M2 no edge split (l6 861 failed, obu 9,007
 B, `diff=4206 first=22528`); M3 `&15` clamp (l6 green, CLI 23,299/23,300,
 `diff=3439 first=22560`); M4 64-edge pred clamp (l6 green, CLI
 12,900/12,901, `diff=3734 first=11392`); all killed. GREEN live re-run at
 this docs pass: l6 pipeline 432/432 / 571,836 (P4-3 filter 7/7 / 4,590; was
 428/634,023 at `4d79008`; +4 cases, -62,187 assertions = old flat 66,777
 read-back replaced by 4,590 recursive assertions); l7 108/108 / 98,240; l8
 51/51 / 7,774; cli 10/10 / 281,462 (was 10/10 / 35,195); l19 28/28 /
 84,029; ctest 21/21 @ 377.44 s (commit-message; Lead ran filtered 3/3).
 Artifacts: +2 `.obu` + 2 raws (`structural_keyframe_176x144.obu` 7,315 B sha
 `193CE232...7145522C` + `keyframe_176x144_recon.raw` 38,016 B sha
 `7B8A7EAD...79FDD090`; `structural_keyframe_1280x720.obu` 241,216 B sha
 `50668072...9FCE6377` + `keyframe_1280x720_recon.raw` 1,382,400 B sha
 `456EBF84...F8EC4A88`), totals 29 `.obu` + 17 raws; 27 old `.obu` + 15 old
 raws byte-identical; six goldens unchanged; matrix 39. Next: P4-3b full-RD
 carried-state emission (not started; tx-size writers `entropy_coding.c:
 4486-4750`, `TX_MODE_SELECT` header bit, per-TU carried chains; dtrace9:
 every chosen leaf skip=0, txDepth=1 on B leaf3, D 2/3, D2 0/3, E 0..3, E2
 0..3, F1 leaf3, F2 1/3; A/C stay txDepth 0 -> B/D/D2/E/E2/F1/F2 + recons
 move); then P4-4 tiles, P4-6 multi-frame, P4-9/P4-10/P4-12.

 P4-3b slice 2 (`03c417d`, 2026-12-18 06:57:22 -0500) adds the carried-state
 inter emission path for artifact B (the 2x2 searched grid) and leaves
 `encodeFrameInterQ`'s non-carried path byte-identical. Slice 2 non-test
 source added 317 nb across l6 + l8 + l19 (l6: `pipeline.cpp` +135/-19,
 `inter_decision.h` +38/-3, `inter_decision.cpp` +37/-5,
 `inter_emission.cpp` +36/-2, `inter_emission.h` +16/-0,
 `coding_loop_driver.h` +6/-0; plus l8 bitstream/stream_writer and l19
 driver). A +1 line at `pipeline.cpp:5` shifts every pre-slice anchor by one
 at `03c417d`; the P4-3 tail paragraph above keeps `fbd3866` line numbers.
 Carrier: `InterCarriedState` (`inter_decision.h:258-273`) gains `dqY/U/V`
 next to `reconY/U/V` and `quantY/U/V`; `ClBlk` gains `dq_tmp_y/u/v`
 (`coding_loop_driver.h:312-317`); `fillClBlk` (`inter_decision.cpp:2789-2910`;
 carrier copy `:2880-2908`) copies the full-RD winner out of the local
 `DecisionState` (`s.bf[s.candSlotOf[s.fullMdChosen]]`) and points
 `recon_tmp_*`/`coeff_tmp_*`/`dq_tmp_*` at the caller-owned carrier;
 `decideInterBlock64` (`:3145-3146`) and `decideInterGrid2x2` (`:3241-3242`)
 take an optional carrier (`InterCarriedState*`, or a 4-entry array in leaf
 Z-order for the grid). The l19 grid driver heap-allocates the array
 (`forced_inter_driver.cpp:381`, 4 x ~55 KB; a stack array SIGSEGV'd the
 l19 test). `carriedState` is detected in `pipeline.cpp:3354-3361` from
 `searchedGrid` + non-null `coeff_tmp_y`/`dq_tmp_y` + `tx_depth` 0/1; the
 full-RD skip flag rides `plan.skip` only on that path (`:3483-3486`;
 `InterSearchedLeafPlan.skip` `inter_emission.h:107-110`). Skip context:
 `fillSearchedLeafCarriers` writes `mb.skip` + `leafSkip[leafIndex]`
 (`inter_emission.cpp:148-180`; `:177-179`); `writeSearchedInterGridLeaf`
 derives the context from the neighbour grid (`:511-516`,
 `av1_get_skip_context`; B leaf0 ctx 0, leaves 1/2/3 ctx 1). TX-size:
 `writeSearchedInterLeafTxSize` (`inter_emission.cpp:462-467`) and
 `writeSearchedInterGridLeafTxSize` (`:469-478`) emit `codeTxSizeInter` on
 the running `InterFc` at the leaf mi origin with per-tile txfm contexts
 reset to 0xFF (`:55-58`, `:103-104`); B: leaf0/1 skip -> context only;
 leaf2 txDepth 0 -> symbol 0; leaf3 txDepth 1 -> symbol 1 + four child 0
 symbols (`pipeline.cpp:3510-3521`). Chains (`:3522-3556`): per-TU luma in
 `tx_org[BLOCK_32X32][1][txDepth][ti]` order (depth 1: TL, TR, BL, BR) with
 carried eob/tx_type and flat quant/dq offsets (leaf3 eob 22/36/0/0), then U
 then V TX_16X16 (eob 4/4); skip leaves emit no chains. Recon (`:3574-3614`):
 rebuilt from the emitted syntax - the walk's l19-adapter prediction + inverse
 transforms of the carried dq (TX_32X32 depth 0; 4 x TX_16X16 at tx_org
 origins depth 1; chroma 16x16; skipped TUs not transformed; skip leaves =
 prediction), never requantized and never copied from `cb.recon`; the tile
 closes with `odEcStopEncode` (`:3628`). FINDING (recorded, not fixed):
 full-RD `cb.recon` (dtrace9 recon digests) differs from the decode-side recon
 on fractional-MV right-column leaves by +/-1 (1,259/6,144 bytes on B frame
 1: leaf1 Y 512/1,024 + U 192/1,024, leaf3 Y 555/1,024; leaf1 is skip=1) -
 the l17 MD predictor disagrees with the decoder/l19 predictor for 32x32 at
 x=32, half-pel MV (0,-36); latent since P3-10; committed B raw is the
 decode-side recon; MD-predictor fix is its own slice. Re-baseline: B
 `structural_inter_search64_g32.obu` 236 B sha `EFB41736...4F4046` -> 209 B
 sha `54E66FE7...A9ACB26` (byte 168 0x43 -> 0x28, byte 178 0x00 -> 0x02
 tx_mode_select), raw sha `E5505760...F508FC` -> `30ABD04D...561DD7`; 28
 other `.obu` + 16 other raws, 9 keyframes and forced `structural_inter_64*`
 unchanged; six goldens diff 0; dtrace2..9 unmoved; l6 tests unchanged
 432/432 / 571,836 (live re-run at this docs pass). Handoff: D/D2/E/E2/F1/F2
 (V6; heap carrier, `txModeSelect = 1`, `assembleTwoFrameTUv6(..., hp)`),
 C/C2 (compound carrier + multi-ref leaf chains), A (blocked on TX_64X64
 full-loop layout), then MD-predictor slice; design `:1799-1931`.

 P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500) touched no l6 source
 or test: no new emission code - the slice-2 carried path is generic over
 the six remaining 2x2-grid drivers (D OBMC, D2 WARPED, E GM, E2 GM ROTZOOM,
 F1 IFS, F2 inter-intra), which each allocate the heap carrier in the l19
 driver and keep the same l6 calls. l6 stays 432/432 / 571,836; the design
 slice 3 section is `:1908-2018`; l6-relevant handoff is A (single 64x64
 leaf) and C/C2 (compound carrier), with TX_64X64 carried quant blocked on
 the full-loop emission-domain layout (a3c6).

 P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500) closes that handoff
 and corrects it: the full-loop TX_64X64 quant is already in the compacted
 32x32 token domain (`estimateTransformN2` -> `handleTransform64x64N2N4`
 repacks rows 1..31 into the first 32x32 token positions; `defaultScan32x32`
 reads the 1024 positions; quant/dq are 32x32 rasters), so no emission-domain
 fix was needed. l6 source: `pipeline.cpp` +131/-35 nb (single-leaf branch
 lumaB==64: carried detection `:3157-3193`, TX_64X64 compact chain
 `:3259-3288`, chroma chains `:3290-3320`, symbol block with `carrySkip`
 `:3322-3345`, `writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0, carrySkip,
 16, 16)` `:3346`, carried chains `:3342-3360`, recon = prediction + expanded
 dq `invTxfm2dAdd64x64`/`invTxfm2dAdd32x32` only where eob > 0
 `:3377-3395`; carried skip leaf leaves recon = prediction; non-carried
 path untouched); `inter_decision.h` +3/-1 nb (`decideInterCompoundBlock64`
 optional trailing `InterCarriedState* carried` `:291-293`; forwarded at
 `inter_decision.cpp:3195-3199`); `inter_emission.h` +18/-2 nb
 (`InterSearchedMultiRefPlan` carried pointers/eob/skip/txDepth `:178-191`;
 trailing `int skip = 0` on `writeSearchedInterLeafSymbols` `:45-48` and
 `writeSearchedInterMultiRefLeafSymbols` `:193-194`); `inter_emission.cpp`
 +6/-6 nb (`writeSkip` with carried skip at `:415` and `:661`, `mb.skip`
 `:655`). Tests: 2 l19 files (`test_forced_inter_driver.cpp` +32/-2 nb,
 `test_p2_12_compound_artifact.cpp` +35/-1 nb; +67 added / -3 deleted).
 Carried state: A and C frame 1 = single 64x64 NEWMV (4,-32), skip=0,
 txDepth=0, eob y/u/v 466/56/1; C frame 2 and C2 frame 2 = skip=1,
 txDepth=0, eob 0/0/0 (exact average / DIFFWTD_38 prediction); C/C2
 frame-2 chosen decisions unchanged (C cand 2 full 440,606; C2 cand 3 full
 545,849 / fast 379,919). FINDING: old fixed-chain raw != full-RD winner's
 recon; new A/C F1 raw differs old in 1,999/6,144 bytes; fresh streams
 decode 12,288 B (A/C F1) / 18,432 B (C/C2) on libdav1d and libaom
 identical, 0 differing vs rebuilt raw; C/C2 F1 == A F1 0 diffs; x=0
 prediction parity holds; the right-column +/-1 MD-predictor finding stands
 separately (task-69 / P4-3c). l6 stays 432/432 / 571,836; slice 4 +187
 added / -51 deleted non-test src nb (net +136; cumulative 3,665 nb); design
 slice 4 `:2000-2154`; P4-3c MD-predictor parity next, then P4-4. Old A/C/C2 P2 values in this file stay
 as history; slice 4 ledger in the l19 note below / README.

 P4-3c (`6f7fde0`, 2026-12-18) lands the full-RD recon parity fix in l6
 `src/l6_pipeline/md_core.cpp` (+49/-1 nb; file 5,112 -> 5,160 nb, 5,510 ->
 5,558 lines, 300,618 -> 303,460 B): the prediction path was already
 decoder-conformant (MDS3 pred == emitted/committed pred 0/1024 for B
 leaf1/leaf3; mdpred == committed raw for the skip leaf) - the bug was what
 `cb.recon` carried after the full loop: (1) `updateTxCandBf` (`:4579`;
 reference `product_coding_loop.c:5148-5220`) never copied recon from the
 depth-1/2 scratch, so txDepth1/2 winners kept the depth-0 trial recon
 (B leaf3 Y 555/1024 apart): `:4597-4605` now copies the chosen depth's luma
 recon into `cand_bf->recon` (named deviation: reference leaves it stale;
 port contract is decode-side); (2) `full_cost` skip/skip_mode adoption
 (reference `rd_cost.c:1349-1470`) zeroed coeff/eob but left recon at the
 non-skip reconstruction (B leaf1 Y 512/1024, U 192/1024 apart):
 `fullLoopCore:5448-5470` after `flWriteBackCostCand` resets inter recon
 Y/U/V to pred when `block_has_coeff == 0` (chroma only when
 `mds_do_chroma`); (3) TX_64X64 full-loop inverse did not expand the
 compacted 32x32 dq (landed `invTxfm2dAdd64x64` is the 4096 full-raster form;
 reference facade `inv_transforms.c:2615-2628` compacts):
 `invTransformReconWrapper:3919-3934` (`:3892`) expands the compacted dq
 into a zeroed 64x64 raster before `invTxfmAddStagingHb:3935`, fixing A and
 the shared A/C/C2 frame-1 Y recon and the spatial-SSE cost (row0 A
 fullDist 722,080 -> 680,224; fullCost 96,060,958 -> 90,703,390; cand
 fullCosts 396,358,941 -> 366,837,406 and 96,060,958 -> 90,703,390). All 29
 `dtrace9` recon digests now equal the committed decode-side raw region
 hashes; all 29 `.obu` + 17 raws stay byte-identical to `63f6f4f`; dtrace2..8
 and cmp 16/17 unmoved; matrix doc byte-identical; 10/10 decode gates exit 0
 CONTENT 1:1; l6 stays 432/432 / 571,836 and l7 110/110 / 108,250 (no l7
 source change); l19 28/28 / 82,607; ctest 21/21 @ 378.57 s; +49 added / -1
 deleted non-test src nb (net +48; cumulative P4 3,714 nb); design P4-3c
 `:2156-2298`; next P4-6 F0. Pre-existing ungated observation recorded in
 the P4-3c note below (golden_mdcore 20 "una" rows). Old dtrace9 case-0
 values (96,060,958 / 722,080 / `33a7bc95...`) and old expected_rdo sha
 `CC0AE101...FB57E6` in the P3/P4-3b notes stay as history.

 P4-6 F0 (`8e85786`, 2026-12-18) adds the RPS -> frame-header projection in
 l6: `RpsHeaderState` (`pd_driver.h:459`) + `rpsHeaderState` (`:472`;
 impl `pd_driver.cpp:2733`, all-intra projection `:2735`), projecting the
 RPS output onto frame-header state (`frame_type`, `refresh_frame_mask`,
 `primary_ref_frame`, `is_ref`, show flags, ref-list counts,
 `ref_dpb_index[7]`). All-intra KEY_FRAME result: refresh mask 0xFF
 (`pd_process.c:1933`), is_ref 0 (`:1924-1926`), ref lists 0, show_frame 1 /
 has_show_existing 0 (`:1482-1494`), ref_dpb_index all 0 (`:1946-1953`),
 primary_ref PRIMARY_REF_NONE 7 (`resource_coordination_process.c:411`;
 `pic_manager_process.c:866/871`); a keyframe header writes neither
 primary_ref nor refresh_mask (`entropy_coding.c:3394`/`:3399-3402`).
 `pd_driver.{h,cpp}` +20/+25 nb (file 615 / 2,810 nb; 705 / 3,102 lines;
 30,791 / 146,632 B). Replayed by `test_p4_6_rps.cpp` (80 asserts: the
 first P4-6 F0 l6 case; l6 433/433 / 571,916, was 432/571,836); M1
 refresh-mask 0xFF -> 0x01 kills 8 asserts / 80; the new golden is
 `golden_p4rps` (6 rows / 233 B sha `d553e50c...`). No other l6 source
 changed; handoff F1 low-delay P (inter RPS/slot table, primary-ref
 selection) is next, then P4-4/P4-7/P4-9/P4-10/P4-12 -> P5/P6/P7.

 P4-6 F1 (`4c8d63b`, 2026-12-18) extends l6 for the low-delay P session:
 `RpsHeaderState.refresh_frame_context` (`pd_driver.h:474`) +
 `rpsHeaderState(..., frameEndCdfUpdateMode)` (`:484`, impl
 `pd_driver.cpp:2733`) with default 0 = pre-F1 (primary 7, refresh DISABLED;
 F0 bytes unchanged) and mode 1 = reference `frame_end_cdf_update_mode=1`
 (`pd_process.c:1772-1785` LD-CQP hierarchical_levels 0, `:1933` refresh
 0xFF keyframe, `:1482-1494` set_key_frame_rps, `pic_manager_process.c:862-868`
 I_SLICE primary NONE 7 / non-I primary = ref_index 0 / refresh BACKWARD):
 `:2745` primary 0 for non-intra (7 intra-only), `:2746` refresh BACKWARD (1)
 vs DISABLED (0). `pd_driver.{h,cpp}` +15/+10 nb (627 / 2,818 nb; 717 /
 3,110 lines; 31,559 / 147,234 B); l6 F1 test `test_p4_6_f1_rps.cpp:47`
 (117 nb, 117 asserts; `generateRpsInfo:93`, `rpsHeaderState(..., 1):100`,
 header CHECKs `:103-110`); M1 primary always 7 kills 3 CHECK(7==0) in l6 and
 moves the l19 artifact. l6 pipeline carries the adapted CDF state:
 `encodeFrameInterQ(..., keepCdfState)` (`pipeline.h:378`/`.cpp:3036`,
 `:3070-3078`, `:3792`) with `interCdfResetForKeyFrame`/`interCdfBeginFrame`/
 `interCdfEndCarryFrame` (`inter_emission.h:25`/`:29`/`:30`,
 `.cpp:896`/`:902`/`:906`), `loadSavedInterFc` (`inter_emission.cpp:67`,
 load `:74-76`), and single-leaf carried emission extended to txDepth 0/1/2
 (pre-F1 hardcoded depth 0; frame 2 chose txDepth 1). `inter_emission.{h,cpp}`
 +14/+26 nb, `pipeline.{h,cpp}` +2/+82 nb; M2 (keepCdfState=false) and M3
 (drop counter reset) both produce a 268 B stream and kill l19
 `REQUIRE(268==267)` (libdav1d diff 8,389 / both decoders stop after 6,144 B);
 M4 force `carryTxDepth 0` gives 252 B and diff 1,832 (f2 1,216, f3 616).
 l6 434/434 / 571,999 (+1 case/+83 asserts); ctest 21/21 @ 381.63 s;
 cumulative P4 non-test src 4,121 + 767 = 4,888 nb; handoff P4-4 multi-tile
 (task-76, in flight) -> P4-7 RA -> P4-9 lossless -> P4-10 HBD -> P4-12 RC
 -> P5 -> P6 -> P7. Design P4-6 F1 `:2508-2677`.

 P4-4 (`5649b5a`, 2026-12-18) adds the per-tile keyframe walk to l6:
 `keyframeUniformTiles` (`pipeline.h:330`/`.cpp:2960`) + `encodeFrameKeyframe
 TilesQ` (`:346`/`:3086`); full-SB tile surface (W/H multiples of 64, <=
 4096), uniform `2^cols x 2^rows` tiles. Each tile gets its own entropy
 writer (od_ec/pos reset), a fresh default `EcFrameContext` (keyframe
 `primary_ref = PRIMARY_REF_NONE`), tile-local partition contexts (`pAbove`/
 `pLeft` reset), coefficient NA resets, and tile-relative prediction
 availability `hasTop = py > tileY0`, `hasLeft = px > tileX0`
 (`pipeline.cpp:2673-2682`, `:2802-2803`; tile origin `:3147-3148`,
 `:3172-3173`; reference `entropy_coding.c:4687-4688`,
 `adaptive_mv_pred.c:1058-1059`); leaf output runs tile raster order then DFS
 tree order; recon is the full frame; existing forced all-NONE 64x64 /
 recursive 16x16 tree, DC_PRED luma+UV, TX_64X64 luma / TX_32X32 chroma
 unchanged; single-tile paths untouched (F0/F1 byte-identical).
 `pipeline.{h,cpp}` +36/+171 nb (438 / 3,994 nb; 486 / 4,233 lines; 31,602 /
 220,849 B). l6 F1 test file `test_p4_4_tiles.cpp` (+265 nb; 275 / 265 /
 12,558 B): geometry `:109`, tile independence `:177` (seven layouts -
 128x128 2x1/2x2/1x2, 192x128 2x1, 256x128 2x2/4x1/2x1 - every tile's
 entropy bytes and recon region equal a standalone single-tile keyframe
 encode of that tile region; compare `:238-251`; 2 cases / 308,406 asserts).
 M2 (`leaf64 hasLeft = px > 0`) fails tile 1 of 128x128 2x1
 `REQUIRE(2367==2365)`; mutated stream decodes 24,576 B but decoded recon
 differs 12,040/24,576 bytes first at offset 64 (tile boundary). l6 436/436 /
 880,405 (+2 cases/+308,406 asserts; was 434/434/571,999); ctest 21/21 @
 382.70 s author clean / 381.10 s Lead full run; cumulative P4 non-test src
 4,888 + 663 = 5,551 nb; handoff P4-9 lossless (task-78, in flight) -> P4-10
 HBD -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7. Design P4-4 `:2679-2892`.

 P4-9 (`7f88cd6`, 2026-12-18; fixup `e0c4edc`) adds keyframe lossless to l6:
 `losslessTx4x4` (`pipeline.h:322`/`.cpp:2693`) = reference 4x4 WHT
 (`transforms.c:3369-3421` `fwht4x4` + `:3440-3451` `estimate_transform`
 lossless branch: UNIT_QUANT_FACTOR `/4`, transposed output) + scan EOB; q0
 dequant 4 so `levels = fwht^T/4` and decoder inverse WHT (`>>2` on
 dq = 4*level) reconstructs exactly; `losslessRecon4x4` (`:326`/`.cpp:2710`)
 eob 1 -> iwht4x4_1 (`inv_transforms.c:2844-2873`), eob >= 2 -> iwht4x4_16
 (`:2783-2842`), eob 0 -> prediction. KEY FINDING: lossless ONLY_4X4 intra
 prediction runs PER 4x4 TU from current reconstructed neighbours (incl.
 earlier TUs of the same 64x64 block), TU-relative availability; chroma
 same, U then V; `emitLossless4x4TU` `.cpp:2740` builds 4x4 DC/UV_DC
 prediction at each TU from recon above/left/aboveLeft in place; encoder
 recon == source. `encodeKeyframeGridLeaf64` `.cpp:2781` lossless branch
 `:2810-2848`: partition NONE, skip 0, kf DC, uv DC cfl 0; luma 256 4x4 TUs
 raster, then all U 64 TUs then all V 64 TUs (dav1d recon_b_intra pl 0 then
 1); writeBlockCoeffs TX_4X4, BLOCK_64X64 luma / BLOCK_32X32 chroma,
 base_q_idx 0, no tx-size/tx-type symbols. Geometry
 `keyframeLosslessGeometryValid` `pipeline.h:318`/`.cpp:2618`: full-SB
 multiples of 64 only (64..4096). `encodeFrameKeyframeGridQ` trailing
 `lossless = 0` (`pipeline.h:328-339`/`.cpp:3181`, guard `:3238`),
 `encodeFrameKeyframeTilesQ` `:3248`. pipeline.{h,cpp} +26/+161 nb (463 /
 4,154 nb; 511 / 4,397 lines; 33,344 / 229,288 B). RED decoder: first
 complete lossless encoder chroma interleaved U/V -> libdav1d 64x64 diff
 4,064/6,144 first at 4; libaom "Corrupt frame detected"/"Failed to decode
 tile data" exit 69 0 B; after U-then-V both decoders exit 0 but predicted
 content diverged (libdav1d 3,024/6,144 at 64, 24,407/24,576 at 128; libaom
 agrees) -> isolated TU probes -> per-TU emit -> 0 differing. M1 (l7
 coded_lossless tx_mode gate removed -> extra bit) kills l8 replay
 REQUIRE(gotN == n) 21 == 20 (2 failed); M2 (WHT /4 removed) kills l6 P4-9
 2 failed cases/131 asserts (diffs up to 4,066/4,096). l6
 `test_p4_9_lossless.cpp` (3 cases / 430 asserts; WHT replay `:102`, walk
 recon==source `:160`, geometry gate `:181`); l6 439/439 / 880,835
 (+3/+430, was 436/436 / 880,405); ctest 21/21 @ 378.26 s author clean /
 382.29 s Lead at `7f88cd6`, fixup 379.78 s author; cumulative P4 non-test
 src 5,551 + 216 = 5,767 nb; handoff P4-10a 10-bit keyframe (task-80, in
 flight) -> P4-10b -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7. Design P4-9
 `:2894-3045`; fixup `:3010-3033`.

 M1-a4b/a4c (2026-12-17) added the inter emission path beside the
 intra-only composition: `encodeFrameInterQ` (`pipeline.h`, defined in
 `pipeline.cpp`) with the forced-decision 64x64 leaf (`lumaB = 64`, a4b
 `8306e01`: LAST/NEARESTMV/MV=(0,0)/EIGHTTAP_REGULAR/skip=0, luma
 TX_64X64 compacted emission domain, U/V TX_32X32) and the 2x2-of-32x32
 grid (`lumaB = 32`, a4c `b1f3bf7`: root PARTITION_SPLIT ctx 12, four
 PARTITION_NONE ctx 8, luma TX_32X32 with the inter tx-type symbol, U/V
 TX_16X16). The mode block lives in `inter_emission.{h,cpp}`
 (`writeForcedInterLeafSymbols`, `writeForcedInterGridLeaf`,
 `verifyForcedInter2x2Tile`; a4c6 `791343c` collapsed both walks onto one
 `writeForcedInterLeafSymbolsFor`) and emits through the landed l7 inter
 writers - no second inter symbol implementation. `inter_emission.cpp` is
 the ONLY l6 TU including l7 `inter_symbols.h`: l16 `rate_est.h`
 SWITCHABLE_FILTERS macros collide with l7's `InterpFilter` enum. The
 2x2 grid derives its neighbor contexts from an extent-filled l5
 `computeInterModeCtxLight` mi grid + l7 ref-count getters: single-ref
 P1/P3/P4 ctx 1 at TL then 2 at TR/BL/BR, mode_ctx 0/51/51/85 (l5
 characterization in `test_amvp.cpp`); the l6 read-back helper decodes
 the tile again through l7 readers on fresh CDF state. Prediction comes
 through the caller's `cl::InterPredictionFn` (l19 passes the real a1
 adapter; l6 tests use a forced ref-copy callable). Gate:
 `inter64_tile` / `inter2x2_tile` + the inter recon planes; l6 360/360
 cases, 550,151 assertions at 791343c.

 A6R (2026-11-14) added coding_loop_driver.{h,cpp} (1,064 nb): the coding_loop.c drivers (av1_encode_loop, av1_encode_generate_recon, perform_intra/inter_coding_loop, update_b, encode_b) + the block_structures predicates/tile setters. The pred_structure.c and move_blk_data spans duplicate A6Q/A4D and are not charged.

 A6Q (2026-11-14) added pd_driver.{h,cpp} + pd_pred_struct.{h,cpp} (2,902 nb): the pd_process.c RPS/mini-gop/sframe/HME/overlay drivers and the pred_structure.c surface.

A6P (2026-11-14) added pd_helpers.{h,cpp} (1,062 nb A6): the pd_process.c ref-management/skip-mode/sframe helpers, the pic_operators pack2d/driver remainder and the coding_loop.c CFL/recon-copy helpers. The CFL helpers themselves are intra_prediction.c surface (42 nb charged to A2).

A6C (2026-11-13) added `coding_loop_helpers.{h,cpp}` (2,420 nb): the neighbour-array update/copy/reset family, the stage/sort helpers, the NSQ/subsize/uv-txsize surfaces, the MV/ME helpers, the lambda chain and update_coeff_cdf. The context-generation wall stays parked.

Block and frame composition at 4x4..64x64, intra-only. The pipeline
raster order follows SVT's decode order: every block predicts from
RECONSTRUCTED neighbors (M1 availability), with the FR-series REAL
top-right gather (above[B..2B-1] come from the reconstructed row
above, not zeros).

- Block level: plane window (l1) + intra prediction (l4) -> int16
  residual (no clamp) -> fwdTxfm2d (l3); the Recon variants add the
  inverse round trip onto the same predictor.
- Frame level: the Recon variants run a raster grid; the Auto variants
  (`encodeFrameAuto*`) drive full frames with each block's mode chosen
  by the RD-lite policy (`rdliteDecide` wired into `decideBlockMode*`):
  all 13 intra candidates scored by variance<<4 distortion + the l16
  intraFastCost rate term through the RDCOST macro (strict < tie-break),
  with the angle delta enumerated over {-3..+3} for directional
  candidates at bsize >= 8X8 (RE6). The policy is OURS (SVT's full RD
  is not ported); the primitives inside it are 1:1 SVT. Chroma UV
  stays SAD-only (the ratified rung boundary). This is the first
  emission change since the RT-series: all nine committed artifacts
  regenerated and re-verified content-1:1 (the gated golden event).
- Quantized variants (`*Q`) wire the FP quantizer at a fixed qindex
  after the forward transform; the dequantized coefficients feed the
  inverse, so quantization loss feeds back through decisions. Scan
  order is the fixed default scan (SVT's get_scan_order per
  mode/tx-type selection is out of scope - named policy).
- Lossy regime: the 16x16 fwd/inv roundtrip is exact (recon == source);
  8x8/32x32/64x64 are lossy by design (fwd shifts sum to -2, 0 for 64).
- Chroma frame compositions run the same grid over the 4:2:0 UV plane:
  UV-sized blocks, per-plane availability, the `uv2y` fold at the call
  site, filt_type from the UV mode map; the chroma-emitting Q walk
  (CS4: `decideBlockModeUv`, uv_mode ONE per block, U-before-V
  per-component chains, the chroma-ownership rule) and the RT-series
  chroma-walk fixes (partition+skip CS5b, tree-order RT6, chroma FI
  RT7-b, the LUT-domain tx-type RT9, the bottom-left extension RT10b)
  - how it works end to end: `docs/color.md`.
- Entropy emission: the Auto/Q paths at ALL five geometries (4x4..64x64,
  FS3/FS4b) emit, per block, the kf y-mode + angle-delta + filter-intra
  symbols (BSF1; FI predicate-gated: DC_PRED, bsize <= 32x32) and - in
  the Q path - the real per-block token stream (TS3; every coded block
  writes the skip symbol with the VALUE skip = 0, which is a property of
  the data not of the emission, NA-driven contexts). THE PER-SIZE SHAPES
  DIFFER, and emission.md:27-31 is AUTHORITATIVE for them: 4x4Q emits
  skip but NO partition symbol (a 4x4 block is never a partition point);
  16x16Q emits NEITHER partition NOR skip (the ratified D3-era shape);
  8x8Q/32x32Q/64x64Q emit both as applicable. Multi-block grids emit
  running partition
  contexts (FS5a,
   `updatePartitionContext`, the fs5g32 grid gate). The chosen modes
   feed `NeighborContext` (filt_type live).
- GPU frame paths run the per-block kernel chain (`predict_block_*` +
  `subtract_*_plane` + `fwd_txfm_2d_*` (+ `quant_dequant_*`) +
  `inv_txfm_2d_add_*`), bit-exact vs host in lossless and q100 at all
  five geometries. Host decides, GPU executes: decisions and edge
  gathers stay on the host (edges are read from the device recon
  buffer), kernels execute the per-block work.
- PO1 added the struct-free pic_operators kernels (`picops.{h,cpp}`,
  namespace `pipeline::picops`): the two residual kernels (no clamp,
  the uint16 wrap-cast - the l6 convention), the three
  full-distortion kernels + the 32-single dispatcher (shift-free
  int64 SQR), the yv12 copy trio and `generatePadding16Bit`. The
  pack2d/unpack2d dispatches stay parked (their callees are PU1's
  packunpack in l9). CS1 landed the lbd hadamard family
  (`hadamard4x4..32x32`); HB1 added its hbd twin
  (`highbdHadamard8x8` with the two 26 nb first/second-pass column
  helpers).
- SRC1 added the source-ops surface (`src_ops.{h,cpp}`, namespace
  `pipeline::srcops`, 380 nb ported of `src_ops_process.c`'s 2,014):
  the TPL dispenser/synthesizer and the SSIM-rdmult driver -
  `getNeighborSamplesDc`, `roundFloor`, `getOverlapArea`,
  `deltaRateCost`, `perpixelVariance` (the AN8 offs-folded instances),
  `rateEstimator`, `tplModelUpdateB`/`tplModelUpdate` (the verbatim
  non-reset-i scan quirk fixture-pinned), `tplMcFlowSynthesizer`,
  `generateLambdaScalingFactor`, `generateR0beta` and
  `setMbSsimRdmultScaling`. The pcs/scs/me/tpl walls (the dispenser,
  `tpl_mc_flow`, the kernel pair) stay parked named (1,449 nb). The
  brief's plane copy/pad helpers do not exist in this file - the only
  pad content is one call of `svt_aom_generate_padding`.

## l7_entropy - entropy coder + symbols

 M1-a4c (2026-12-17) added the inter tx-type surface: the default table
 `inter_ext_tx_cdfs_default.inc` (mechanical extract of
 `cabac_context_model.c:316-333`, `EXT_TX_SETS_INTER = 4` from
 `definitions.h:1103`; `da45cb1`), the `inter_ext_tx_cdf` field in
 `EcFrameContext` with init/equality, the `writeTxType`/`readTxType`
 inter branch (`710267f`: DCT_IDTX eset 3, `AOM_CDF2(748)` for TX_32X32,
 no intra_dir dim; reader inverts through `av1ExtTxInv`), and a trailing
 `int is_inter = 0` threaded through `writeTxbCoeffs`/`readTxbCoeffs`/
 `writeBlockCoeffs`/`readBlockCoeffs` (`404e668`: LUMA branch only -
 chroma never signals a tx-type, and the default 0 reproduces every
 intra stream byte-for-byte). TX_64X64 folds to the DCTONLY set (no
 symbol). Tests: l7 98/98 cases, 97,521 assertions at 404e668/791343c.

 P2-12a (`a288161`, 2026-12-17): the compound-mode CDF families and
 writers landed in `inter_symbols.{h,cpp}`: `compound_type_cdf` /
 `wedge_idx_cdf` on `InterFc` with mechanical-extract defaults
 (`inter_compound_type_cdfs_default.inc` /
 `inter_wedge_idx_cdfs_default.inc`; `cabac_context_model.c:393-422`);
 `InterMbMi` gains `interinter_type`/`wedge_index`/`wedge_sign`/
 `mask_type`; writers `writeCompGroupIdx`, `writeCompoundIndex`,
 `writeCompoundType` (symbol = type - COMPOUND_WEDGE = 2), `writeWedgeIdx`
 (16), `writeWedgeSign` (literal bit), `writeDiffwtdMaskType` (1 literal
 bit) and the reference-ordered aggregate `writeCompoundMode`
 (`entropy_coding.c:5277-5338`: is_any_masked_compound_used gating, jnt-off
 `compound_idx == 1` assertion, group-0 cmp_idx vs group-1
 compound_type/wedge_idx/sign/mask). 3 new `test_inter_symbols` cases
 (compound/wedge default rows; `writeCompoundMode` walk vs oracle;
 no-second-reference no-op + wedge sign/mask bit widths); l7_entropy
 101/101 cases / 97,587 assertions (was 98/98 / 97,521 at `36d760e`;
 live exe at `6257c43` re-run 101/101 / 97,587).

 P2-12c/12d/12c2 (2026-12-17, `440d4ce`/`fe87e45`/`c19fbc4`) touched no l7
 source or test; l7 stays 101/101 cases / 97,587 assertions. The group-1
 symbols `comp_group_idx` + diffwtd mask literal are now exercised by a
 decoded block (artifact C2) through the landed `writeCompoundMode`; the
 wedge/wedge_idx/wedge_sign symbols remain covered by the l7 writer tests
 and the G2 `cmp` 12-15 rows (32x32/8x8).

 P2-13a (`3c74270`, 2026-12-17) touched no l7 source or test; the landed
 `writeMotionMode` (`inter_symbols.cpp:378`; OBMC 2-way bit at `:391`, the
 3-way `motion_mode_cdf` at `:394`) is now emitted by l6 for artifact D's
 three switchable leaves (TR bit 0, BL bit 1, BR bit 1); the warped 3-way
 arm stays unwired (P2-13b). l7_entropy stays 101/101 cases / 97,587
 assertions.

 P2-13b (`2fe6b64`, 2026-12-17) and P2-14a (`b19692f`, 2026-12-17) touched no
 l7 source or test; l7_entropy stays 101/101 cases / 97,587 assertions (live
 re-run at this docs pass). P2-13b is the first decoded emission of the
 3-way `motion_mode_cdf` arm (`inter_symbols.cpp:394`, `MOTION_MODES` 3;
 `motionModeAllowed` :343): artifact D2 carries TR WARPED (2), BL WARPED (2),
 BR OBMC (1), and the `num_proj_ref` warped gate (:365) is what makes the
 2-way OBMC vs 3-way choice reachable. P2-14a writes the GM fields through
 the landed header writer (`write_global_motion` path, `entropy_coding.c:3064-3097`)
 via l8's `HdrPcs.global_motion`; no new l7 symbol implementation.

 P2-14b (`47a36bb`, 2026-12-17) touched no l7 source or test; the ROTZOOM GM
 header (19-byte V6 header: ROTZOOM type + alpha2/alpha3 subexpfin + two
 translation terms) is written through the same landed `write_global_motion`
 path (`entropy_coding.c:3064-3097`), no new l7 symbol implementation.
 l7_entropy stays 101/101 cases / 97,587 assertions (not re-run at this docs
 pass).

 P2-15a (`51e0ab7`, 2026-12-17) touched no l7 source or test; the landed
 `writeMbInterpFilter` (`inter_symbols.cpp:586`; declared
 `inter_symbols.h:364`, A5E; covered by the l7
 `writeMbInterpFilter gates + per-dir symbols` case at
 `test_inter_symbols.cpp:883`) is now emitted by l6 for artifact F1
 (`inter_emission.cpp:553`) after the motion-mode / compound group, with
 the frame-header `interpolation_filter` = SWITCHABLE (4) and
 `enable_dual_filter` 0. No new l7 symbol implementation; l7_entropy stays
 101/101 cases / 97,587 assertions (not re-run at this docs pass).

 P2-15b (`e75d75b`, 2026-12-17) is the first l7 source change since P2-12b
 (P2-12c/d/c2/e, P2-13a/13b, P2-14a/14b and P2-15a touched no l7 source).
 `inter_symbols.{h,cpp}`: 3 mechanical extracts from
 `cabac_context_model.c:375-391` (`default_interintra_cdf`,
 `default_interintra_mode_cdf`, `default_wedge_interintra_cdf`) ->
 `inter_interintra_cdfs_default.inc` (4 lines / 290 B),
 `inter_interintra_mode_cdfs_default.inc` (7 / 378) and
 `inter_wedge_interintra_cdfs_default.inc` (7 / 649); `InterFc` gains
 `interintra_cdf` / `interintra_mode_cdf` / `wedge_interintra_cdf`
 (`inter_symbols.h:267-269`), copied by `initDefaultInterFrameContext`
 (`inter_symbols.cpp:148-151`); `InterMbMi` gains `is_interintra_used` /
 `interintra_mode` / `use_wedge_interintra` / `interintra_wedge_index`
 (`inter_symbols.h:237-240`); `writeInterIntraBlock` (`inter_symbols.cpp:1189`;
 `inter_symbols.h:498`) mirrors `entropy_coding.c:5241-5269` (gate bsize
 8x8..32x32, mode NEARESTMV..NEWMV, rf0 > INTRA, rf1 <= INTRA; flag 2, mode
 4, wedge flag 2, wedge index 16). New `test_inter_symbols.cpp:1931` /
 `:1968` (+2 cases / +89 assertions: default rows; 13-case gate/symbol-walk
 matrix vs an independent oracle; no-symbol cases against an empty-writer
 flush baseline). RED: compile C3861 `'writeInterIntraBlock': identifier not
 found` + C2039 `interintra_cdf` / `interintra_mode_cdf` /
 `wedge_interintra_cdf` not members of `entropy::InterFc`. l7 now emits the
 TL inter-intra block for artifact F2 (`inter_emission.cpp:545`: flag 2,
 mode DC 4-way, wedge flag 0; the wedge index writer path is l7-tested only,
 no artifact exercises a wedge). l7_entropy 103/103 cases / 97,676 assertions
 (was 101/97,587; live re-run at this docs pass: 103/103 / 97,676; P2-15b
 filter 2/2 cases / 89 assertions).

 P3-1/P3-2 (`6bbd2f3`/`8ffa80f`, 2026-12-17) touched no l7 source or
 test: the new `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` rows are
 filled with uniform placeholders in l6 `inter_rate_bridge.cpp` because
 l7 owns no default tx-size / txfm-partition CDF tables yet; the real
 default fill plus `allowUpdateCdf` is the P3-7 follow-up. l7_entropy
 stays 103/103 cases / 97,676 assertions (not re-run at this docs pass);
 `expected_rdo` 665,380 B / 6,586 lines unchanged.

 P3-2b/P3-3 (`e65830b`/`ecbf2b6`, 2026-12-17) also touched no l7 source or
 test. l7's `EcFrameContext` already carries the 5-table token domain
 (`TX_SIZES = TX_4X8 = 5` in its own `TxSize` enum at `entropy.h:521`;
 token/coeff families at `entropy.h:563-567`); P3-2b's `FcTokenCdfs` grew
 to `L16_TX_SIZES` 5 so the existing l6 `pipeline.cpp` token copy picks up
 the 5th table. The P3-2b/P3-3 oracle's default rate tables derive from l7
 `entropy::initDefaultEcFrameContext` (`entropy.cpp:839`; the replay builds
 the port tables from it + the port `estimateCoefficientsRate` /
 `getSyntaxRateFromCdf`). The `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]`
 placeholders are not read by ctxgen or `full_cost` and stay P3-7.
 l7_entropy count at `1caa85a`: 103/103 cases / 97,676 assertions
 (commit-message count; not re-run at this docs pass); `expected_rdo`
 665,380 B / 6,586 lines unchanged.

 P3-4/P3-5 (`2ef76a3`/`5d2778d`, 2026-12-17) also touched no l7 source or
 test. The full-loop path reuses the landed l7 rates/CDFs through l16
 (`fullCost`, `txbEstimateCoeffBits`, `codingLoopContextGeneration`) and
 the `full_md` rows read no l7 CDF tables; `av1_drl_ctx` is an l16 twin
 (`md_slices2.cpp:428`) over `REF_CAT_LEVEL 640`. No new CDF defaults,
 no `allowUpdateCdf` change (the `tx_size_cdf[3]` / `txfm_partition_cdf
 [15..20]` placeholders stay P3-7). `expected_rdo` 665,380 B / 6,586 lines
 and l7_entropy 103/103 cases / 97,676 assertions are unchanged
 (commit-message count; not re-run at this docs pass).

 P3-6 (`27fa48a`, 2026-12-17) touched no l7 source or test: the DCT-only TX
 search lives in l6 `md_core.{h,cpp}` and reuses the landed l7 rate/CDF
 tables through l16 (`fullCost`, `txSizeBits`, `getTxSizeBits`); the
 `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` placeholders are not read
 by the TX-search rows either, and stay P3-7. l7_entropy stays 103/103 cases
 / 97,676 assertions.

 P3-7a (`964107d`, 2026-12-18) is the P3-7 l7 change: `InterFc` gains the
 real default `txfm_partition_cdf[21][CDF_SIZE(2)]` and `tx_size_cdf[4][3]
 [CDF_SIZE(3)]` (`inter_symbols.h:287-288`), sized by `entropy::kMaxTxCats
 = 4`, `kTxSizeContexts = 3`, `kMaxTxDepth = 2`, `kTxFmPartitionContexts
 = 21` (`:249-252`; k-named because `l16_rdo/rate_est.h` defines the
 reference names as macros and the bridge includes both headers). New
 `tools/extract_tx_cdfs.ps1` (95 lines / 4,608 B) copies
 `cabac_context_model.c:587-592` (`default_txfm_partition_cdf`, 21 rows) and
 `:666-671` (`default_tx_size_cdf`, 4x3 rows) verbatim into
 `txfm_partition_cdfs_default.inc` (7 lines / 606 B) and
 `tx_size_cdfs_default.inc` (7 lines / 520 B), and into the oracle's
 independent copy `tools/golden_gen/tx_cdfs_ref.inc` (18 lines / 1,285 B);
 `initDefaultInterFrameContext` memcpys them (`inter_symbols.cpp:166-170`;
 reference `COPY_CDF` at `cabac_context_model.c:750,786`). The l6 bridge
 copies the families (`inter_rate_bridge.cpp:123-124`) and
 `initFrameRateTables` derives the real `txSizeFacBits` /
 `txfmPartitionFacBits` (`md_rate_estimation.c:228-236`). Oracle:
 `golden_p3rd` Section 14 = 4 `tx_cdf` rows (`expected_p3rd` 408 -> 412 rows
 / 44,492 -> 44,628 B sha256 `2B97AB04...3F53ECB`); the replay lives in l6
 `test_p3_7_tx_cdfs.cpp` (2 cases / 114 assertions), no new l7 test case;
 l7_entropy 103/103 cases / 97,676 assertions unchanged. The P3-1
 placeholder note above is superseded for these two families; the remaining
 bridge families (y_mode / cfl_* / restore / intrabc) stay uniform.

 P3-7b/P3-8a (`fae3c5d`/`7fc81f1`, 2026-12-18) touched no l7 source or test:
 P3-7b's config composition / coeff-level derivations live in l16
 `mode_config.{h,cpp}`; P3-8a's CFL kernels/cost live in l6 `md_cfl.{h,cpp}`
 and the `cfl_uvrate` rows replay l16's landed `getIntraUvFastRate`; the
 oracle's Section 16 CFL/uv rate families are fixture fillers
 (`fill_cfl_rate_families`), not l7 CDF defaults. l7_entropy stays 103/103
 cases / 97,676 assertions (unchanged; not re-run at this docs pass). Next:
 P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.

 P3-9a (`66765be`, 2026-12-18) touched no l7 source or test: the partition
 search foundations live in l6 `md_partition.{h,cpp}` and the Section 17
 partition rate families are deterministic fixture fillers (`main_p3rd.c
 :300-308`), not l7 CDF defaults; the oracle's `svt_aom_partition_rate_cost`
 rows read those fixtures. l7_entropy stays 103/103 cases / 97,676 assertions
 (unchanged; not re-run at this docs pass). Next: P3-9b partition tree ->
 P3-10 switch-over + deliberate re-baseline.

 P3-10 (`8a5fcc3`, 2026-12-18) touched no l7 source or test: the full-RD
 inter switch-over lives in l6 `inter_decision.{h,cpp}` + the l6
 `inter_rate_bridge.cpp` (+19/-1), which now copies the real default
 coefficient token CDFs (`eobFlagCdf16..1024`, `txbSkipCdf`,
 `coeffBaseEobCdf`, `coeffBaseCdf`, `eobExtraCdf`, `dcSignCdf`,
 `coeffBrCdf`) from the existing l7 `EcFrameContext` fields
 (`inter_rate_bridge.cpp:153-165`) and sets
 `in.estimateCoefficients = true` (`:175`); the arrays and their default
 fill were already landed/owned by l7 (P2-6/P3-2b/P3-7a), so no l7 edit was
 needed. `golden_rdo` gained 29 measured-pin `dtrace9` rows (Section 19)
 whose full-RD costs are measured on the port driver, not compiled-SVT
 recomputation; the `dtrace8` row 3 fast-cost echo moved because the
 full-RD BL winner feeds BR's AMVP stack (both re-baselined in
 `expected_rdo.txt`). l7_entropy stays 103/103 cases / 97,676 assertions
 (commit-message count from `e75d75b`; not re-run at this docs pass). Next:
 P3-9b partition tree; P4-3 consumes the carried skip/TX/EOB/coeff surface.

 P3-9b (`016b5d7`, 2026-12-18) touched no l7 source or test: the recursive
 partition tree lives in l6 `md_partition.{h,cpp}`; Section 18's NSQ skip
 controls (`NsqSearchCtrls`, `NsqPsqTxsCtrls`, `SkipSubDepthCtrls`) are
 fixture inputs in `main_p3rd.c` / `p3rd_shims.h` and read the already-ported
 `mdc` family (reference `product_coding_loop.c:9632-:10025`; landed
 `md_core.cpp:124-1254`, `getSkipProcessingNsqBlock` `:1754` /
 `md_core.h:1325`, `evalSubDepthSkipCond1` `:1224`); no default CDF table
 changed.
 l7_entropy stays 103/103 cases / 97,676 assertions (unchanged; not re-run
 at this docs pass). Next: P4-3 consumes the carried skip/TX/EOB/coeff
 surface; P4-8 needs the C ABI.

 P4-1 (`56afbc2`, 2026-12-18) is the P4 l7 change: `HdrSeqHeader.monochrome`
 added (`header_symbols.h:112`); `writeColorConfig`
 (`header_symbols.cpp:709-736`) threads `sh->monochrome` (was hardcoded
 `const int is_monochrome = 0`; the pinned writer comments the mono branch
 out at `entropy_coding.c:2706-2710`): non-HIGH profiles write the mono bit,
 mono writes the spec 5.5.2 4-bit color section (`color_range`, then return,
 skipping subsampling / chroma_sample_position / separate_uv_delta_q);
 `encodeQuantization` (`:339-352`) writes the Y delta then, for
 `pcs->monochrome`, `using_qmatrix` (+ qm Y if set) and returns, skipping
 the U/V delta pair (the spec `num_planes` guard the pinned writer lacks at
 `entropy_coding.c:2385-2386`). +26 added / -2 deleted non-blank (h +4, cpp
 +22/-2); non-mono bytes identical. New l7 cases at
 `test_header_symbols.cpp:1577` (`P4-1: writeColorConfig monochrome writes
 the 4-bit D1 color section`) and `:1612` (`P4-1: encodeQuantization
 monochrome skips the U/V delta_q pair`), +2 cases / +25 assertions; l7
 105/105 / 97,701 (was 103/97,676; live re-run at this docs pass: 105/105 /
 97,701; P4-1 filter 2/2 / 25). The generic l8 writer
 (`stream_writer.{h,cpp}`) and the `svtd_p4` walk exercise these arms; the
 pinned D1 mono artifacts stay byte-identical (zero-invention oracle 21/21).
 Next: P4-2/P4-3 consume the generic header surface; lossless P4-9 and HBD
 P4-10 remain open.

 P4-2 (`b13fa88`, 2026-12-18 05:11:30 -0500) adds the level derivation to
 l7: `HdrBitstreamLevel` (`header_symbols.h:572`) + `HdrLevelScs` carrier
 (`:576`, `HD_MAX_NUM_OPERATING_POINTS 32` `:571`; reference field names
 `static_config.level`, `seq_header.max_frame_width/height`,
 `operating_point[i].seq_tier`, `frame_rate`, `level[i]`) and the verbatim
 port of `does_level_match` (`header_symbols.cpp:1358`; `entropy_coding.c:
 101-109`, 9 nb) + `set_bitstream_level_tier` (`:1373`; `:111-234`, 123 nb;
 132 nb reference body with citation comments): explicit
 `static_config.level` override (`:1380-1382`), ordered chain 2.0..6.2
 (`:1383-1491`), `{9, 3}` fallback (`:1379`), 32-operating-point main-tier
 loop (`:1492-1495`; `seq_tier = 0`). `writeSequenceHeaderObu` only emits
 the derived `level_major`/`level_minor`/`seq_tier` (`:1512`, `:1521-1523`;
 the tier bit is written when major > 3). +181 non-blank source (cpp 142
 added / 3 deleted + h 39 added / 2 deleted); `golden_p4lvl` 52 rows /
 2,462 B is the compiled-SVT oracle; `golden_p4hdr` gains a 13th cell
 (1280x720 SPS, seq_level_idx 8, tier 0; 13 rows / 1,261 B). New l7 test
 `src/l7_entropy/tests/test_p4_2_level.cpp` (141 lines / 132 nb; 3 cases /
 539 assertions: oracle replay `:52`, `doesLevelMatch` boundary grid `:94`,
 explicit override `:115`; CMakeLists +3/-1); l7 108/108 / 98,240 (was 105
 / 97,701; +3 / +539; live re-run at this docs pass: 108/108 / 98,240,
 P4-2 filter 3/3 / 539). Mutations M1 (4.1 fps 60.0 -> 59.0) and M2
 (`level_minor + 1`) are in the l8/README sections; named deviations:
 tier always 0, `{9, 3}` -> 31 only via the pure function, 1280x720
 artifact has a 64x64 coded frame. `StreamConfig.frameRate` + `level`
 replace `levelMajor`/`levelMinor` on the l8 side (below); the P4-1
 zero-invention oracle feeds the parsed level back explicitly and keeps
 21/21 artifacts byte-identical.

 P4-3 (`4d79008`, 2026-12-18 05:31:13 -0500) adds the trailing
 `plane_mi_cols`/`plane_mi_rows` clamp to `writeBlockCoeffs` /
 `readBlockCoeffs` (`entropy.h:854-859`, `:862-867`; comment `:847-853`;
 `entropy.cpp:2533-2542` write, `:2573-2580` read; +32 nb = cpp 22 added /
 4 deleted + h 10 added / 2 deleted). The reference `get_txb_ctx` clamp
 (`entropy_coding.c:258-261`) limits the context sweep to
 `MIN(tx_unit, plane_mi_dims - mi_origin)` on partial edge blocks; the NA
 update keeps the full TU extent (`:596-603`, port `:2551-2562` and
 `:2589-2594`). Default 0 = unclamped (pre-P4-3 behavior), so every
 existing caller/artifact is byte-identical; the generic all-NONE keyframe
 walk passes the luma (`W/4 x H/4`) and chroma (`W/8 x H/8`) mi dims.
 Named limitation: no compiled-SVT `write_modes_b`/`write_modes_sb`
 symbol-stream oracle and the verbatim bodies did NOT land; the l6/l7
 read-back + `ecFrameCdfsEqual` + ffmpeg/libaom decode-and-recon equality
 is the oracle (M1c, +4 mi units on the write clamp, dies on the 176x168
 edge cell: decode `diff=15103 first=11392`, l6 7,821 failed of 66,777).
 l7 count unchanged at 108/108 / 98,240; l6 pipeline 428/428 / 634,023
 (commit-message). Next: P4-3 tail recursive partition tree (sub-32-px
 edges), P4-3b full-RD carried-state emission, P4-4/P4-6; lossless P4-9
 and HBD P4-10 remain open; P4-12 RC not started.

 P4-3 tail (`fbd3866`, 2026-12-18 06:15:07 -0500) adds the full-frame
 partition-context write and the wide coefficient NA (l7 +71 added / -7
 superseded non-blank: `entropy.{h,cpp}` +71 = h 28/5 + cpp 43/2; numstat
 +28/-5 and +45/-2). `updatePartitionContextFull` (`entropy.h:663-678`;
 `entropy.cpp:2096-2104`) writes the FULL-height per-mi `left[mi_row+i]`
 (reference `ec_update_neighbors` `entropy_coding.c:4156-4179` /
 `neighbor_arrays.h:194-200`; full-64 lookup 16 -> 0 with the `&15` ring in
 every live bsl bit, so the new writer and the decoder's `MAX_MIB_SIZE = 32`
 mi ring `aom av1_common_int.h:1443-1453`/:1541-1546 agree for the forced
 tree); the old `updatePartitionContext` (`entropy.cpp:2088-2094`, `&15`
 ring) stays for its pinned callers and is context-equivalent only for the
 old all-NONE 64x64 leaves. `DcSignLevelCoeffNa` becomes the template
 `DcSignLevelCoeffNaT<N>` (`entropy.h:818-830`): `DcSignLevelCoeffNa =
 <64>` stays 128 B (every existing caller's stack frame unchanged; growing
 the single struct to 1024 B fields had overflowed the l19 stack -
 `test_forced_inter_driver.cpp:410` SIGSEGV), and `DcSignLevelCoeffNaWide =
 <1024>` covers 4096-px frames (1280x720 = 320 mi cols / 180 mi rows;
 reference NA allocated at picture dims + 2*64 px). `writeBlockCoeffs` /
 `readBlockCoeffs` are templates over N (`entropy.h:875-890`;
 `entropy.cpp:2535-2575` / `:2576-2582`; legacy `readBlockCoeffs` overload
 `entropy.h:891-895` kept) with explicit `<64>`/`<1024>` instantiations
 (`entropy.cpp:2840-2867`); the P4-3 `plane_mi_cols`/`plane_mi_rows` clamp
 and full-TU NA update are unchanged inside the template body. l7 tests
 unchanged at 108/108 / 98,240 (live re-run this docs pass). Next: P4-3b
 full-RD carried-state emission needs the missing tx-size/txfm-partition
 writers (`entropy_coding.c:4486-4750`); P4-4/P4-6; lossless P4-9/HBD
 P4-10/RC P4-12 remain open.

 P4-3b slice 1 (`c1d6ca4`, 2026-12-18 06:29:29 -0500) adds the l7 tx-size /
 txfm-partition writer surface (additive; no existing artifact/CLI/ABI/golden
 change) and an independent oracle. +293 non-test nb = h 74 + cpp 219
 (numstat +83/+237 lines); tests +540 nb (+558 lines); l7 110/110 / 108,250
 (was 108/108 / 98,240; +2 cases / +10,010 assertions); ctest 21/21 @
 381.04 s; six goldens diff 0; 29 `.obu` + 17 raws unchanged. The running
 CDF carrier is the existing `InterFc` (`txfm_partition_cdf[21][2]` /
 `tx_size_cdf[4][3][3]` defaults from P3-7; no new CDF data). Header block
 `inter_symbols.h:517-598`: `TxfmCtx` `:542-547` (above/left origin pointers
 + `mb_to_right_edge`/`mb_to_bottom_edge` 1/8-pel fields; struct-free
 stand-in for the `MacroBlockD` txfm-context window), `maxBlockWide`/`High`
 `:550-551`, `txfmPartitionUpdate` `:556-557`, `txfmPartitionContext`
 `:561-562`, `writeTxSizeVartx` `:569-570`, `setTxfmCtxs` `:574-575`,
 `getTxSizeContext` `:581-583`, `writeSelectedTxSize` `:589-590`,
 `codeTxSizeInter` `:597-598`. `inter_symbols.cpp`: tables `kEbSubTxSizeMap`
 `:1234-1240` (common_utils.c:73-88), `kBlockSizeToTxSize` `:1241-1264`
 (common_utils.c:214-237); helpers `bsizeToTxSizeCat` `:1267` /
 `bsizeToMaxDepth` `:1278` (inter_prediction.h:289-310), `getSqrTxSize`
 `:1289` (entropy_coding.c:4466-4484), `txSizeToDepth` `:1306`; writers
 `maxBlockWide` `:1318`, `maxBlockHigh` `:1326` (:4427-4447),
 `txfmPartitionUpdate` `:1333` (:4449-4464), `txfmPartitionContext` `:1344`
 (:4486-4508), `writeTxSizeVartx` `:1362` (:4510-4553; symbol 0 at
 `tx_size == tx_depth_to_tx_size[txDepth][bsize]`, 1 at a split;
 `MAX_VARTX_DEPTH` and `sub_txs == TX_4X4` arms only update contexts,
 `:4541-4544`), `setTxfmCtxs` `:1394` (:4555-4573), `getTxSizeContext` `:1406`
 (:4585-4618), `writeSelectedTxSize` `:1430` (:4620-4640),
 `codeTxSizeInter` `:1439` (:4663-4722; inter arm of `av1_code_tx_size`;
 `txModeSelect` = frame-header `TX_MODE_SELECT` gate, `bsize > BLOCK_4X4` =
 `block_signals_txsize`, inter+skip emits no tx-size symbol and only
 `setTxfmCtxs` with the skip extent); file ends `:1461`. Tests
 `test_inter_symbols.cpp`: case 1 `:2151` (context/update + `writeTxSizeVartx`
 roundtrip; hand table `:2168-2193`: 64x64 d0 `{0}` / d1 `{0,3,3,3,3}`;
 32x32 d0 `{6}` / d1 `{6,9,9,9,9}` / d2 `{6,9,10,10,11}`; 16x16 d1
 `{12,15,15,15,15}`; 8x8 d0 `{18}` / d1 one symbol `{18}` at ctx 18 with
 contexts 4 over 2x2 mi; oracle walk `:2211-2263`; writer `:2274-2288`;
 read-back `:2290-2355`; exhaustive ctx `:2357-2373`), case 2 `:2374`
 (`setTxfmCtxs` skip/no-skip; `getTxSizeContext` availability x inter/intra x
 neighbour bsize; `writeSelectedTxSize` bsize 16x16/32x32/64x64 every depth +
 bsize 4x4 gate; `codeTxSizeInter` txModeSelect 0/1, skip 1, bsize 4x4,
 32x32 txDepth 1 5-symbol readback `:2510-2620`). RED: compile C2039
 `'TxfmCtx'` + C3861 `'writeTxSizeVartx'` at
 `test_inter_symbols.cpp(2270,18)`/`(2271,18)`; then a first run with 21
 failed assertions (three hand-derived expectations corrected; test-side
 reference transcription kept as oracle; the 108 older cases green). No
 mutation table recorded. Deviations: lossless segments not wired (P4-9);
 intra arm split into context + selected + ctxs rather than one `code_tx_size`.
 Handoff to slice 2 (`:1783-1797`): `tx_mode_select = 1`, carried winner
 state, per-TU chains, recon from carried dq.

 P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500) touched no l7 source
 or test: the tap/tx-size/txfm-partition writers and the two P4-3b slice 1
 cases are unchanged; l7 stays 110/110 / 108,250 and ctest 21/21 @ 379.31 s
 (commit-message). The slice 3 carried streams exercise the same
 `codeTxSizeInter` / per-tile context surface on the six additional grid
 artifacts (225/261/962/1,165/209/307 B; see the l8 note below).

 P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500) touched no l7 source
 or test; the writer surface is unchanged and l7 stays 110/110 / 108,250.
 The slice 4 single-leaf carried streams use the same `codeTxSizeInter`
 context-only arm for skip leaves (C/C2 frame 2, skip=1, txDepth=0) and the
 one-symbol d0 arm for A/C frame 1 (skip=0, txDepth=0), exercising the
 writer on TX_64X64 leaf shapes rather than a new l7 path.
 P4-3c (`6f7fde0`) and P4-6 F0 (`8e85786`) touch no l7 source or test: l7
 stays 110/110 / 108,250. P4-6 F0 reuses the landed l7 header/tile writers
 (`assembleFrameTu` composes TD + [SPS on KEY_FRAME] + OBU_FRAME; the
 keyframe `writeFrameHeaderObu` path emits no primary_ref/refresh_mask bits;
 fresh default CDFs per KEY_FRAME are the landed l7 tables); the new
 `golden_p4rps` rows are sps/fhdr from the P4-1 generic walk + pure-oracle
 RPS rows (no new l7 symbol surface). Matrix doc at `8e85786` 72 lines /
 15,845 B sha `0D8EFDFC...`; PASS 42 (A 22 / B 17 / C 3).

 P4-6 F1 (`4c8d63b`, 2026-12-18) adds the carried-CDF counter resets to l7:
 `resetEcFrameContextCounters` (`entropy.h:623`, def `entropy.cpp:908`) and
 `resetInterFcCounters` (`inter_symbols.h:614`, def `inter_symbols.cpp:189`),
 ports of `svt_av1_reset_cdf_symbol_counters` (`cabac_context_model.c:1948-2040`)
 - zero the `cdf[nsymbs]` counters while keeping the adapted probability
 values; the reference resets before saving a reference FRAME_CONTEXT
 (`packetization_process.c:764`) and reloads it for `primary_ref != NONE`
 (`ec_process.c:104-111`). `entropy.{h,cpp}` +10/+77 nb (935 / 2,720 nb;
 1,043 / 2,948 lines; 54,412 / 132,457 B); `inter_symbols.{h,cpp}` +7/+60 nb
 (545 / 1,366 nb; 616 / 1,523 lines; 32,292 / 63,328 B). l7 F1 test
 `test_inter_symbols.cpp:2643` (91 nb; CDFs kept, counters zeroed); l7
 111/111 / 108,338 (+1 case/+88, was 110/108,250); l7 still touches no
 header writer for F1 beyond existing paths; other l7 surfaces unchanged;
 l6/l7/l8/l19/cli all grew; ctest 21/21 @ 381.63 s; handoff P4-4 multi-tile
 -> P4-7 RA -> P4-9 lossless -> P4-10 HBD -> P4-12 RC -> P5 -> P6 -> P7.

 P4-4 (`5649b5a`, 2026-12-18) touches no l7 source or test: the `tile_info`
 machinery landed earlier (C3) in `header_symbols.cpp`
 (`writeTileInfoMaxTile` `:568`, `writeTileInfo` `:600`,
 `writeTileGroupHeader` `:685`, called at `:1269`; constants
 `HD_MAX_TILE_*` `header_symbols.h:50-57`) and is now driven from
 `stream_writer.cpp:277` `buildFramePcs` with the effective tile log2 pair
 + `HdrPcs.ec_writer_pos` (`:305-313`). l7 stays 111/111 / 108,338; tile
 bytes are pinned by the l8 `golden_p4tile` replay + l6 tile-independence.

 P4-9 (`7f88cd6`, 2026-12-18) touches no l7 source or test: the existing
 quantization/uncompressed-header path already writes the coded_lossless q0
 header (base_q_idx 0, zero delta_q bits, qm 0, segmentation 0, no
 delta_q_present / loopfilter / cdef / restoration / tx_mode bit,
 reduced_tx_set 1); l7 stays 111/111 / 108,338. M1 (removing the
 coded_lossless tx_mode gate) would add an extra bit and kills l8 P4-9
 replay (2 failed) - the gate is already correct; the 6 `ll_hdr_*` cells
 are pinned by `golden_p4lossless`.

 A5H (2026-11-14) added header_symbols.{h,cpp} (1,831 nb): the entropy_coding.c frame-header/tile-info writer surface and the primitive bit writers, with the sequence header, color config, global motion and film grain writers. The coefficient and inter symbol surfaces were already landed (A5E/TS1/TS2).

A5E (2026-11-13) added `inter_symbols.{h,cpp}` (818 nb): the inter symbol + context surface of `entropy_coding.c` (comp/intra-inter/motion-mode/inter-mode/drl/mv/filter/ref-mode families and write_ref_frames) with the 19 inter CDF default extracts. The frame-header and tile writers stay parked.

The SVT/AOM entropy coder as a host port, integer only, bit-exact vs
the committed gate (see `docs/bitstream.md` for the narrative):

- od_ec range coder: encoder (equal-prob, binary, cdf-coded symbol
  primitives, flush/done, tell/tell_frac) and decoder (refill/
  normalize/decode, tell) - the decoder ports the vendored aom_dsp
  `entdec.c`. `od_ec_dec_bits_` is declared-but-undefined in the
  pinned tree and stays unported.
- `updateCdf` CDF adaptation + the write/read symbol wrappers
  (nsymbs == 2 bool routing, allow_update_cdf adaptation).
- Symbol surfaces: kf luma mode + angle delta + filter-intra
  flag/mode; partition (incl. the gathered 2-symbol XOR branches);
  skip (the first arithmetic-coded symbol of each I_SLICE block);
  tx-type (DCT_DCT through eset 2, reduced_tx_set intra); and the
  token chain - per-TU coefficients (txb_skip -> eob position ->
  base/br -> signs -> golomb) driven by the NA context model
  (`DcSignLevelCoeffNa`, packed dc_sign<<6|cul_level, OR-accumulate)
  and the per-position nz-map context LUT.
- `EcFrameContext` carries the default CDF tables (verbatim; token
  slices at q_ctx = 0); writer and reader adapt them identically
  (encoder/decoder mutual-consistency test).
- Reader halves of partition/skip/txb follow the aom decoder
  semantics (out-of-tree arbiter; no aom code is extracted).
- Named scope: LUMA DCT_DCT only, whole-block TUs (txb_count = 1 at
  tx_depth = 0). Landed (CS1/CS4): the chroma uv_mode/uv-delta symbols
  and the per-component token chains. Landed (SYM1): the palette +
  segmentation symbol surface - the six palette CDF families, the
  palette/segmentation writers and the aom-mirroring readers
  (`tokenizeColorMap`, `writeSegFeatures`/`readSegFeatures`,
  `negInterleave`/`negDeinterleave`); the uv palette continuation is
  parked (the pinned writer emits no uv palette) and the seg TEMPORAL
  path stays parked (the SVT writer errors on it upstream). Deferred:
  the CFL alphas (UV_CFL_PRED is not a D2 candidate), the nonkey
  y-mode path, intrabc.

## l8_bitstream - raw-bit writer + OBU

 P2-10b (2026-12-17, `b84c009`): `writeInterFrameHeaderV4` emits the
 searched-inter v4 header (88 bits / 11 bytes, `allow_high_precision_mv =
 1`); `writeInterFrameHeaderV3` was refactored onto the shared
 `writeInterFrameHeaderCommon(dst, allow_high_precision_mv)` (v3 = 0, so the
 forced artifacts stay byte-identical), and `assembleTwoFrameTUv4` packs the
 key v3 OBU + searched inter v4 OBU (`bitstream.cpp:590` and `:677` at
 `b84c009`). Artifact A `structural_inter_search64.obu` (201 B, sha256
 e734ebfb...c09b94) and `inter_search64_recon.raw` (6,144 B, sha256
 b3291e2a...706a28) are committed; `tools/verify_decode4.ps1 -InterSearch
 64` decodes the artifact to 12,288 B under ffmpeg 8.1.2 and checks F0 vs
 the ecs432 gate planes and F1 vs the committed searched recon raw (6/6
 planes 0 differing). The committed set was 12 `.obu` files at P2-10b (13
 after the P2-11b paragraph below): the 11 old ones are byte-identical,
 and the new one is the first searched-decision (fractional NEWMV,
 allow_high_precision_mv 1) stream; v4 differs from v3 only in that one
 header bit.

 P2-11b (`36d760e`, 2026-12-17): artifact B
 `structural_inter_search64_g32.obu` (236 B, sha256
 EFB41736...4F4046) + `inter_search64_g32_recon.raw` (6,144 B, sha256
 E5505760...F508FC) joined the committed set (13 `.obu` + 2 recon raws; the
 12 old `.obu` and artifact A bytes unchanged). It is the searched
 2x2-of-32x32 stream: frame 0 = ecs432 c32 keyframe walk, frame 1 = four
 searched 32x32 leaves (root PARTITION_SPLIT; TL NEWMV mv (0,-36); TR
 NEARESTMV mv (0,-36); BL NEWMV mv (-18,-32) pred (0,-36); BR NEWMV
 mv (-26,-32) pred (-18,-32) drl 1; luma TX_32X32 inter tx-type + U/V
 TX_16X16; neighbour-derived AMVP/DRL/mode_ctx/ref contexts), emitted
 through `writeSearchedInterGridLeaf` and the landed `assembleTwoFrameTUv4`
 (v4 header, `allow_high_precision_mv = 1`). Three-way identity in l19
 `test_forced_inter_driver.cpp` (driver TU == committed file; four leaf
 decisions == `dtrace2` chosen fields; F1 recon == committed raw).
 Re-baselined at P4-3b `03c417d`: B is now 209 B sha
 `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26` / raw
 `30ABD04D...561DD7` (old 236 B / `EFB41736...` / `E5505760...` are the
 P2-11b history; ledger in the P4-3b paragraph above).
 `tools/verify_decode4.ps1 -InterSearch2 64` decodes 12,288 B (2 x 6,144),
 F0 vs `ecs432_recon_*`, F1 vs the committed raw, 6/6 planes 0 differing;
 libaom-av1 cross-decode 12,288 B, F1 0/6,144. FFMPEG VERSION CORRECTION
 (measured 2026-12-17 at `36d760e`): the ffmpeg on PATH is
 8.0.1-full_build-www.gyan.dev (libdav1d default), NOT the 8.1.2 named in
 the P2-10b paragraph above ("ffmpeg 8.1.2" is the ffmpeg on PATH at the
 time those cells were recorded); all four decode gates (`-Inter 64`,
 `-Inter2 64`, `-InterSearch 64`, `-InterSearch2 64`) re-ran exit 0 / 6/6
 planes under 8.0.1. l8 tests stay 37/37 cases / 6,566 assertions (no l8
 source/test change in P2-11b; the `dtrace2` rows are replayed in l6).

 P2-12a (`a288161`, 2026-12-17): `writeSequenceHeaderObuV3` takes
 `enableMaskedCompound` (the SPS enable_masked_compound bit at :2802;
 default 0 keeps the earlier SPS byte-identical); `InterFrameHeaderParams`
 carries the refresh mask, `ref_dpb_index[7]`, reference_mode and
 allow_high_precision_mv; `writeInterFrameHeaderV5` is V3/V4's shared
 `writeInterFrameHeaderParams` writer plus those fields; `bsf3FrameObuV3`
 grows a params form (`bsf3FrameObuV3WithParams`) and `bsf3FrameObuV5` is
 its wrapper; `assembleThreeFrameTUv5` packs TD + SPS(multi, masked=1) +
 key OBU v3 + TD + inter1 OBU v5 + TD + inter2 OBU v5. 3 new
 `test_bitstream` cases (header v5 == v4 for the v4 params + field bit
 offsets; masked SPS == multi SPS plus one bit; three-frame TU v5
 assembly). P2-12b (`6257c43`): artifact C
 `structural_inter_search64_compound.obu` (218 B, sha256
 5EA64EAC...67F1EF) + `inter_search64_compound_recon.raw` (6,144 B, sha256
 F1B7E76B...77771F) joined the committed set (14 `.obu` + 3 recon raws; the
 13 old `.obu` and the two earlier raws are byte-identical). Artifact C is
 the 3-frame v5 stream: F0 = CS4 c32 keyframe (refresh slot 0); F1 = CS4
 shifted down 4 luma / 2 chroma rows, searched single-ref LAST NEWMV
 mv (4,-32), reference_mode SELECT, refresh 0x02 (slot 1), ref_dpb all slot
 0; F2 = 50/50 rounded average of the f0/r1 recons, ref list {LAST=r1 slot
 1, BWDREF=f0 slot 0, LAST+BWDREF}, chosen candidate 2 =
 NEAREST_NEARESTMV compound AVERAGE LAST+BWDREF (MV (0,0)/(0,0), dist 0,
 cost 274,676; DIFFWTD candidates 3/5 lose on this source), ref_dpb LAST=1
 / BWDREF=0, refresh 0x04; SPS multi, enable_masked_compound=1, jnt off,
 order hints off. `tools/verify_decode4.ps1 -InterSearchC 64` decodes
 18,432 B = 3 frames under ffmpeg 8.0.1 on PATH: F0 vs `ecs432_recon_*`,
 F1 vs `inter_search64_recon.raw`, F2 vs `inter_search64_compound_recon.raw`,
 9/9 planes 0 differing; libaom-av1 cross-decode 18,432 B, 0 differing;
 the four earlier gates re-run content-1:1. l8_bitstream 40/40 cases /
 6,924 assertions (+3 cases; exe re-run at the docs pass matches).

 P2-12d (`fe87e45`, 2026-12-17): artifact C2
 `structural_inter_search64_masked.obu` (219 B, sha256
 7B137ACD...F39332) + `inter_search64_masked_recon.raw` (6,144 B, sha256
 1F0D56A4...1D846D) joined the committed set (15 `.obu` + 4 recon raws; the
 14 old `.obu` and three earlier raws byte-identical). No l8 source change:
 the stream uses the landed `assembleThreeFrameTUv5` with the same
 headers/SPS as artifact C (SPS multi, enable_masked_compound=1, jnt off;
 F1 refresh 0x02; F2 ref_dpb LAST=1 / BWDREF=0, refresh 0x04). F2 = the
 DIFFWTD_38 masked blend of r1 (LAST) / f0 (BWDREF); chosen block
 NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0), comp_group_idx 1,
 COMPOUND_DIFFWTD (type 3), mask_type 0; group-1 symbols emitted:
 `comp_group_idx` + diffwtd mask literal (no compound_type/wedge symbol at
 64x64: `is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` false).
 `tools/verify_decode4.ps1 -InterSearchM 64` (added; script 577 -> 694
 lines) decodes 18,432 B = 3 frames, 9/9 planes 0 differing (F0 vs
 `ecs432_recon_*`, F1 vs `inter_search64_recon.raw`, F2 vs masked raw);
 libaom-av1 cross-decode 18,432 B, 0 differing (re-run live at this docs
 pass: both decoders sha256 94BE9F8E82CE820FE10E16161AFFF34256827B5F649D2839149667FD92080100).
 Mask-symbol mutation: byte 217 bit 4 (0x93 -> 0x83) -> libdav1d exit
 0/18,432 B but F2 2,343/6,144 differ; libaom rejects frame 2; bytes
 218/216 flips -> both drop frame 2. P2-12c2 (`c19fbc4`) touched no l8
 source or test; l8 stays 40/40 / 6,924.

 P2-13a (`3c74270`, 2026-12-17): `writeSequenceHeaderObuV3` takes
 `enableWarpedMotion` (SPS `enable_warped_motion`, bit 55; payload byte 6
 0x98 -> 0x99); `InterFrameHeaderParams` carries
 `isMotionModeSwitchable`/`allowWarpedMotion`/`enableWarpedMotion`;
 `writeInterFrameHeaderParams` fills the flags and `writeInterFrameHeaderV6`
 (and V5, now identical for these params) writes them -
 `is_motion_mode_switchable` at bit 45 (byte 5 0x43 -> 0x47; in the
 artifact the inter OBU payload starts at file offset 169 and header byte 5
 is at offset 174); `bsf3FrameObuV6` + `assembleTwoFrameTUv6` route V6
 (`bitstream.cpp:785`/`:801`; it had called V5, bytes unchanged). Artifact
 D `structural_inter_search64_obmc.obu` 272 B (sha256
 16CAA0FA...E838F4) + `inter_search64_obmc_recon.raw` 6,144 B (sha256
 82354F1D...BA9B36) joined the committed set (16 `.obu` + 5 recon raws; the
 15 old `.obu` and 4 earlier raws byte-identical). Artifact D is the 2-frame
 v6 stream: F0 = CS4 S=32 keyframe (lumaB 64, q100); F1 = two-zone vertical
 shift (luma rows 0..35 down 4 / 36..63 down 8; chroma 0..17 down 2 / 18..31
 down 4) searched with enableObmc=1; inter header bytes `30 e0 20 00 00 47
 64 00 00 00 80` (byte 174 = 0x47 vs artifact B's 0x43; SPS unchanged,
 payload byte 6 0x98 = file offset 10); the tile emits write_motion_mode
 for TR 0 / BL 1 / BR 1. `tools/verify_decode4.ps1 -InterSearchO 64`
 (script 694 -> 785 lines) decodes 12,288 B = 2 frames under ffmpeg 8.0.1
 on PATH: F0 vs `ecs432_recon_*` 3/3, F1 vs committed raw 3/3, 0 differing;
 libaom-av1 12,288 B, F1 0/6,144; re-run live at this docs pass. New l8
 test case `test_bitstream.cpp:1270` pins byte 5 = 0x47 (bit 45), the
 allow=1 89-bit / 12-byte header and SPS byte 6 = 0x99 (bit 55); RED was
 compile C2039/C2660 then a byte assertion (0x63 vs measured 0x47).
 l8_bitstream 41/41 cases / 7,123 assertions (+1 case / +199; live re-run
 at this docs pass). The warped allow=1 path is pinned by the test only
 (P2-13b NOT wired).

 P2-13b (`2fe6b64`, 2026-12-17) touched no l8 source or test: the 89-bit /
 12-byte `allow_warped_motion` header and SPS `enable_warped_motion` bit 55
 were landed in P2-13a and are now exercised by a decoded stream. Artifact D2
 `structural_inter_search64_warped.obu` 301 B (sha256
 118EB42B...6263AF) + `inter_search64_warped_recon.raw` 6,144 B (sha256
 11229C2F...BF4A81) joined the committed set (17 `.obu` + 6 recon raws; the
 16 old `.obu` and 5 earlier raws byte-identical). D2 is the 2-frame v6
 stream: F0 = CS4 S=32 keyframe (lumaB 64, q100); F1 = CS4 rotated 6 degrees
 about (32,32) bilinearly resampled, searched with enableWarped=1; TL NEWMV
 (-14,10) SIMPLE; TR NEWMV (-14,-12) WARPED npr 1; BL NEARESTMV (-14,10)
 WARPED npr 2; BR NEWMV (-15,-21) OBMC drl 1 npr 3; overlappable 0/1/1/2;
 inter header bytes at file offset 170: `30 E0 20 00 00 47 64 00 00 00 C0 00`
 (byte 175 = 0x47; v6 89-bit / 12-byte); SPS starts at offset 2, payload
 byte 6 at offset 10 = 0x99; the tile emits motion_mode TR 2 / BL 2 / BR 1.
 `tools/verify_decode4.ps1 -InterSearchW 64` (script 785 -> 877 lines)
 decodes 12,288 B = 2 frames under ffmpeg 8.0.1 on PATH: F0 vs
 `ecs432_recon_*` 3/3, F1 vs committed warped raw 3/3, 0 differing;
 libaom-av1 12,288 B, F1 0/6,144; re-run live at this docs pass. l8 stays
 41/41 cases / 7,123 assertions (live re-run at this docs pass).

 P2-14a (`b19692f`, 2026-12-17): `InterFrameHeaderParams` gains
 `gmWmtype[8]`/`gmWmmat[8][6]` (`bitstream.h:268-269`);
 `writeInterFrameHeaderParams` fills `pcs.global_motion[LAST..ALTREF]`
 (`bitstream.cpp:583-592`) and V5/V6 pass the arrays (`:617-629`); the
 `write_global_motion` writer (`entropy_coding.c:3064-3097`) emits a
 non-identity LAST model only for artifact E, and zero defaults keep all
 pre-P2-14 headers byte-identical (no header length change). Artifact E
 `structural_inter_search64_gm.obu` 1,630 B (sha256 840E1244...551AC) +
 `inter_search64_gm_recon.raw` 12,288 B (sha256 0062BD88...0D1304) joined the
 committed set (18 `.obu` + 7 recon raws; the 17 old `.obu` and 6 earlier raws
 byte-identical). E is the 2-frame v6 stream: F0 = hash-block keyframe walk
 (key OBU payload 906 B; TU 1,630 B); F1 source = hash source shifted right
 4 / down 2 luma px (2 / 1 chroma), edge-clamped; GM LAST TRANSLATION wmmat
 (-131072,-262144,65536,0,0,65536); TL GLOBALMV (-32,-16), TR/BL/BR
 NEARESTMV (-32,-16); inter header bytes at file offset 927: base
 `30 E0 20 00 00 43 64 00 00 00` + `DD FD F0 00` (GM bytes 927..940);
 SPS payload byte 6 at offset 10 = 0x98. The 12,288 B raw is the first
 2-frame recon raw (F0 hash keyframe + F1 inter Y/U/V; the keyframe is not an
 ecs4 gate fixture). `tools/verify_decode4.ps1 -InterSearchG 64` (script
 877 -> 947 lines) decodes 12,288 B = 2 frames under ffmpeg 8.0.1 on PATH:
 6/6 planes 0 differing vs the committed raw; libaom-av1 12,288 B, 0/12,288;
 re-run live at this docs pass. l8 stays 41/41 / 7,123.

 P2-14b (`47a36bb`, 2026-12-17): `bsf3FrameObuV3WithParams`'s header-length
 probe scratch `uint8_t scrub[16]` -> `scrub[256]` (`bitstream.cpp:671`);
 the 19-byte ROTZOOM V6 header (152 bits: 88-bit V6 base + ROTZOOM 2-bit
 type code + alpha2/alpha3 subexpfin + two translation terms) overflowed the
 16-byte stack buffer (the E2 driver crashed 0xC0000409); 256 bytes covers
 the maximal 8-ref GM header. New `test_bitstream.cpp:1427` pins the 19-byte
 ROTZOOM V6 header bytes `30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff
 af 80` and the 50-byte two-frame TU (inter payload uleb 22 = 19-byte header
 + 3-byte dummy tile); l8 42/42 cases / 7,169 assertions (P2-14b filter 1/1 /
 46; live filter re-run at this docs pass). The E2 GM header is isolated to
 the V6 writer through `InterFrameHeaderParams.gmWmtype`/`gmWmmat`; v3/v4/v5
 are unchanged. Artifact E2 `structural_inter_search64_gm_rot.obu` 1,724 B
 (sha256 EC6C177E...F4F27C) + `inter_search64_gm_rot_recon.raw` 12,288 B
 (sha256 53435F4E...1D585F) joined the committed set (19 `.obu` + 8 recon
 raws; the 18 old `.obu` and 7 earlier raws byte-identical). E2 is the
 2-frame V6 ROTZOOM stream: F0 = hash-block keyframe walk (same as E); F1
 source = hash source rotated 6 degrees about (32,32); GM LAST ROTZOOM wmmat
 (-221184,228352,65418,6908,-6908,65418); all four leaves GLOBALMV at
 (-15,15)/(-15,-12)/(12,15)/(12,-12); 19-byte GM header at 927..945 = `30 E0
 20 00 00 43 64 00 00 00 FE D7 FF AF CF D5 FF AF 80`; SPS payload byte 6 at
 offset 10 = 0x98 (warped 0, motion-mode switchable 0). The 12,288 B raw is
 F0 hash keyframe Y/U/V + F1 warp-predicted GLOBALMV leaves + residuals
 Y/U/V. `tools/verify_decode4.ps1 -InterSearchG2 64` (script 947 -> 1,021
 lines, +74 net; only the mode-list header comment block changed) decodes
 12,288 B = 2 frames under ffmpeg 8.0.1 on PATH: 6/6 planes 0 differing vs
 the committed raw; libaom-av1 12,288 B, 0/12,288; re-run live at this docs
 pass (ffmpeg 6/6 content 1:1).

 P2-15a (`51e0ab7`, 2026-12-17): the IFS / inter-intra frame-level flags.
 `writeSequenceHeaderObuV3` / `bsf3SequenceHeader` gain
 `enableInterintraCompound` + `enableDualFilter` (`bitstream.cpp:159-178`,
 `:399-412`; SPS payload byte 6 0x98 -> 0x9c, byte 7 0x30 -> 0xb0; defaults
 0 keep every pre-P2-15 SPS byte-identical); `InterFrameHeaderParams` gains
 `interpolationFilter` / `enableInterintraCompound` / `enableDualFilter`
 (`bitstream.h:272-279`); `writeInterFrameHeaderParams` fills
 `pcs.frm_hdr.interpolation_filter` (`bitstream.cpp:569`) and the SPS flags
 (`:512`/`:515`); V5/V6 (`:623`/`:632`), `bsf3EncodeSpsV3` (`:643`) and
 `assembleTwoFrameTUv6` (`:816`) forward them. New
 `test_bitstream.cpp:1479` pins the switchable V6 inter header 11 bytes
 `30 e0 20 00 00 6d 90 00 00 02 00` (the is-switchable bit replaces the
 2-bit literal, so SWITCHABLE is two bits shorter than the literal walk;
 base 88 bits + 7 identity GM bits), the SPS payloads `00 00 00 02 af ff 98
 30 21` -> `... 9c 30 21` (inter-intra) / `... 98 b0 21` (dual), and the
 42-byte two-frame TU with the switchable header at byte 28; l8 43/43 cases
 / 7,246 assertions (P2-15 filter 1/1; live filter at this docs pass: 1/1
 case / 77 assertions). Artifact F1
 `structural_inter_search64_ifs.obu` 234 B (sha256 86FAF15F...A6460) +
 `inter_search64_ifs_recon.raw` 12,288 B (sha256 BD54CF5B...1576F7) joined
 the committed set (20 `.obu` + 9 recon raws; the 19 earlier `.obu` and 8
 earlier raws byte-identical). F1 is the 2-frame v6 stream: TD 2 B + SPS
 11 B (payload byte 6 at offset 10 = 0x98, byte 7 at 11 = 0x30) + CS4 key
 OBU 152 B (0x32 + uleb 149 + 149-byte payload) + TD 2 B + inter OBU 67 B
 (0x32, 0x41 = 65, 11-byte switchable header at 169..179 `30 e0 20 00 00 6d
 90 00 00 02 00`, 54-byte tile at 180..233). `tools/verify_decode4.ps1
 -InterSearchF 64` (script 1,021 -> 1,094 lines, +74/-1) decodes 12,288 B =
 2 frames under ffmpeg 8.0.1 on PATH: 6/6 planes 0 differing vs the
 committed raw (re-run live at this docs pass); libaom-av1 12,288 B,
 0/12,288. The 20 `.obu` carry 20 decode gates (9 geometry/color + 11
 inter); `enable_dual_filter` stays 0 in F1.

 P2-15b (`e75d75b`, 2026-12-17) touched no l8 source or test: the P2-15a
 `enable_interintra_compound` SPS bit (payload byte 6 at offset 10 = 0x9c)
 and the V6 header writer are exercised by a decoded artifact for the first
 time. Artifact F2 `structural_inter_search64_interintra.obu` 333 B (sha256
 18A08D8E...F520896) + `inter_search64_interintra_recon.raw` 12,288 B (sha256
 E2DAA337...DBE2AA) joined the committed set (21 `.obu` + 10 recon raws; the
 20 earlier `.obu` and 9 earlier raws byte-identical). F2 layout: TD 2 B +
 SPS 11 B (0x0a 0x09 + payload `00 00 00 02 af ff 9c 30 21`; byte 6 at offset
 10 = 0x9c, byte 7 at 11 = 0x30) + CS4 key OBU 152 B (0x32 + uleb 149 +
 149-byte payload) + TD 2 B + inter OBU 166 B (0x32, uleb `a3 01` = 163,
 11-byte header at 170..180 `30 e0 20 00 00 43 64 00 00 00 80`, 152-byte
 tile at 181..332). `tools/verify_decode4.ps1 -InterSearchII 64` (script
 1,094 -> 1,170 lines, 54,154 -> 58,152 B) decodes 12,288 B = 2 frames under
 ffmpeg 8.0.1 on PATH: 6/6 planes 0 differing vs the committed raw (re-run
 live at this docs pass); libaom-av1 12,288 B, 0/12,288. The 21 `.obu` carry
 21 decode gates (9 geometry/color + 12 inter). l8_bitstream 43/43 cases /
 7,246 assertions (live re-run at this docs pass: 43/43 / 7,246).

 P3-10 (`8a5fcc3`, 2026-12-18) touched no l8 source or test; the only l8
 changes are the two committed F2 golden files under
 `src/l8_bitstream/tests/goldens/` (re-baselined because the full-RD driver
 moved F2's BL/BR leaves from NEARESTMV `(26,-4)` to NEWMV `(16,-28)` drl
 0/1). `structural_inter_search64_interintra.obu` 333 -> 323 B sha256
 `18a08d8e...7f520896` -> `5d47245b...36d013ee`; the F2 layout at
 `8a5fcc3`: TD 2 B + SPS 11 B (`0a 09` + payload `00 00 00 02 af ff 9c 30
 21`) + CS4 key OBU 152 B (0x32 + uleb `95 01` = 149 + 149-byte payload) +
 TD 2 B + inter OBU 156 B (0x32 + uleb `99 01` = 153 + 11-byte header at
 170..180 `30 e0 20 00 00 43 64 00 00 00 80` + 142-byte tile at 181..322);
 the old 333 B stream had a 166 B inter OBU (`a3 01` = 163, 152-byte tile).
 `inter_search64_interintra_recon.raw` 12,288 B sha256
 `e2daa337...d7dbe2aa` -> `4b27786b...50120f3d`. The other 20 artifacts and
 the header/SPS writers are untouched; `-InterSearchII 64` decodes 12,288 B
 / 6/6 planes 1:1 under ffmpeg 8.0.1 (re-run live at the docs pass) and the
 21/21 decode gates exit 0 (re-run live); F2 libaom-av1 12,288 B, 0/12,288
 differing (commit-message measured; not re-run at the docs pass).

 P4-1 (`56afbc2`, 2026-12-18) adds the parameterized stream surface: new
 `stream_writer.{h,cpp}` (132 + 332 nb; 145 + 351 lines) with `StreamConfig`
 (`stream_writer.h:39`), `FrameConfig` (`:80`), `codedWidth`/`codedHeight`
 (`:101-102`; reference superres formula on width only, `super_res.c:41-56`),
 `buildSeqHeader` (`:106`), `buildFramePcs` (`:111`), `writeSequenceHeaderObu`
 (`:118`; OBU shell + l7 phase-1/phase-2 payload),
 `writeFrameHeaderObu` (`:124`; payload only through
 `entropy::writeFrameHeaderObu(sh,pcs,dst,0,0)`), `assembleFrameObu` (`:133`;
 single-tile OBU_FRAME) and `assembleStream` (`:141`; TD + SPS + OBU_FRAME(0),
 then TD + OBU_FRAME(i) per later frame); implementations
 `stream_writer.cpp:46` (`validateStream`), `:105-106`, `:108`, `:169`,
 `:264`, `:284`, `:294`, `:319`. The writer maps configs onto the landed l7
 `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs` carriers and calls the landed l7
 writer family (`writeSequenceHeaderObu`, `writeFrameHeaderObu`,
 `writeGlobalMotionParams`, `writeTileInfo`), so the SPS/frame-header walks
 have one source; it refuses configs outside the 8-bit MAIN single-tile
 shown KEY/INTER surface (10/12-bit P4-10, tiles P4-4, lossless encode P4-9).
 The v1..v6 writers/assemblers and all 21 `.obu` + 10 `.raw` are
 byte-identical. Oracle A (`test_p4_1_header_config.cpp:758`; 1 case / 141
 assertions) parses all 21 committed artifacts with an independent bit
 reader into `StreamConfig`/`FrameConfig` (no per-artifact table) and
 re-encodes: 21/21 SPS OBUs + 21/21 full streams byte-identical. Oracle B
 (`svtd_p4` walk in `tools/golden_gen/composition.c:8389-8636` +
 `main_p4hdr.c`) -> `golden_p4hdr` 12 rows / 1,155 B (`expected_p4hdr.txt`,
 sha256 `1D2A0A78...0EC392`); new cells at `composition.c:8589-8614`
 (128x64, 192x128, 176x144, render 96x48, superres 9/12/16/8-on, mono
 128x64, q0 color, 2-frame all-intra, mono 176x144). l8 tests: new
 `test_p4_1_header_config.cpp` (987 lines / 962 nb; 6 cases / 477
 assertions; case anchors `:503`, `:614`, `:721`, `:758`, `:886`, `:958`);
 l8 49/49 / 7,723 (was 43/7,246; +6 cases / +477; live re-run at this docs
 pass: 49/49 / 7,723; P4-1 filter 6/6 / 477, zero-invention 1/1 / 141).
 `expected_p4hdr.txt` is 1,155 B at `56afbc2`/`4ccbca6` (the P4-1 message
 and design note say 1,143 B; measured blob + live `golden_p4hdr` win).
 P4-8 `src/l20_api/av1_gpu_enc.cpp` emits through `assembleStream` with
 this surface (4:2:0 `runKeyframe420`; mono `runKeyframeMono`); no l8
 source/test change in P4-8 or P4-11. Next: P4-2 adds level plumbing (the
 level fields are already wired in `buildSeqHeader`); P4-3 feeds per-frame
 tile bytes; P4-4 extends tile info/prefixes; P4-6 uses the N-frame layout.

 P4-2 (`b13fa88`, 2026-12-18 05:11:30 -0500) lands the level plumbing and
 the 13-row `golden_p4hdr`: `StreamConfig.levelMajor`/`levelMinor` are
 replaced by the reference inputs `frameRate` (`stream_writer.h:65`) +
 `level` (`:66`; `static_config.level` encoding: 0 = derive, 20..63 =
 major*10+minor). `validateStream` (`stream_writer.cpp:46`) refuses a
 nonzero level outside major 2..6 / minor 0..3 (`:64-68`) and
 non-positive or non-finite fps (`:69`; `> 1.0e9` refused). `buildSeqHeader`
 (`:114`) fills the `HdrLevelScs` carrier from `cfg.maxWidth`/`maxHeight`/
 `frameRate`/`level` and calls `entropy::setBitstreamLevelTier`, then
 writes `HdrSeqHeader.level_major`/`level_minor`/`seq_tier`
 (`:169-180`). Because `level` is now derived, the P4-1 zero-invention
 oracle feeds the parsed level back explicitly (`test_p4_1_header_config.
 cpp:171`), so 21/21 SPS OBUs and 21/21 full streams stay byte-identical
 (the oracle still rejects a tier bit: no committed artifact has major >
 3). `golden_p4hdr` gains the 13th cell `kf_sps720p_64x64_q100`
 (`composition.c:8622-8625`; SPS max 1280x720, seq_level_idx 8, tier 0,
 coded 64x64 fso=1) -> `expected_p4hdr.txt` 12 -> 13 rows / 1,155 ->
 1,261 B / sha256 `1AC9FC80...0C677A` (first 12 rows byte-identical).
 New l8 test `src/l8_bitstream/tests/test_p4_2_level.cpp` (176 lines /
 167 nb; 2 cases / 47 assertions live - the P4-2 message's "51" is the net
 l8 delta incl. +4 from the 13th P4-1 cell: `buildSeqHeader` derivation `:43` -
 64x64 -> 2.0, 1280x720@30 -> 3.1, @60 -> 4.0, auto @60 == explicit 40
 bytes, 1920x1080@30 -> 4.0, 4096x2176@30/60/120 -> 5.0/5.1/5.2, explicit
 20/40/62/63 - and refusals `:136`: level 10/24/70, fps 0/-30/NaN;
 CMakeLists +2/-1); `test_p4_1_header_config.cpp` gains the 13th cell
 (`:506`) and now has 6 cases / 481 assertions (was 477; +4; live re-run
 at this docs pass: 6/6 / 481). RED: C2039 `level` (`test_p4_1_header_
 config.cpp:173`) + C2039 `frameRate` (l8 P4-2 `:36`); M2
 (`level_minor + 1`) -> 2 cases / 0 passed / 2 failed, 47 asserts / 35
 passed / 12 failed (explicit 63 minor 4 == 3; default 64x64 minor 1 ==
 0). GREEN l8: 51/51 / 7,774 (was 49 / 7,723; +2 cases, +47 assertions for
 P4-2 plus +4 for the 13th cell; live re-run at this docs pass: 51/51 /
 7,774, P4-2 filter 2/2 / 47, P4-1 filter 6/6 / 481). New artifact
 `structural_keyframe_sps720p.obu` 169 B sha `B8B6FA94...B44946F8`; ffprobe
 `level=8`; ffmpeg 8.0.1 libdav1d + libaom 6,144 B F0 0 differing vs CS4
 recon; CLI `--sps-max 1280x720 --level 40 --recon` byte-identical.

 P4-3 (`4d79008`, 2026-12-18 05:31:13 -0500) changes NO l8 source or test:
 it adds five `.obu` + five recon raws under
 `src/l8_bitstream/tests/goldens/` (the 64x64 keyframes + old raws stay
 byte-identical; total 27 `.obu` + 15 raws), and the matrix decodes the new
 geometries through `verify_stream` (B-09..B-13). `buildSeqHeader`'s level
 derivation is reused unchanged by the new generic keyframe walk through
 `Av1GpuCfg.level`/`max_width`/`max_height` (`StreamConfig.frameRate` from
 `fps_num`/`fps_den`). Matrix doc at `4d79008`: 66 lines / 56 nb / 12,955 B
 sha `A3A5B4FE...F547`; `tools/conformance_matrix.ps1` 379 / 362 / 22,965 B
 sha `C0B71657...0FEECB` (P4-2 +30/-3 lines, P4-3 +25/-5; B-07/B-08
 `:258-282`, B-09..B-13 `:284-296`). Next: P4-3 tail tile bytes/recursive
 partition tree (l6/l20), P4-4 tile info/prefixes, P4-6 N-frame layout.

 P4-3 tail (`fbd3866`, 2026-12-18 06:15:07 -0500) changes NO l8 source or
 test: it adds two `.obu` + two recon raws under
 `src/l8_bitstream/tests/goldens/`: `structural_keyframe_176x144.obu` 7,315 B
 sha256 `193CE232...7145522C` + `keyframe_176x144_recon.raw` 38,016 B sha256
 `7B8A7EAD...79FDD090`, and `structural_keyframe_1280x720.obu` 241,216 B
 sha256 `50668072...9FCE6377` + `keyframe_1280x720_recon.raw` 1,382,400 B
 sha256 `456EBF84...F8EC4A88` (the new artifacts deliberately drop the
 `structural_keyframe_grid_` prefix); the 27 old `.obu` + 15 old raws, and
 the six goldens, stay byte-identical; total 29 `.obu` + 17 raws. The same
 `buildSeqHeader` level derivation and one-tile `assembleStream` carry both
 new streams through `Av1GpuCfg.level`/`max_width`/`max_height`
 (`StreamConfig.frameRate` from `fps_num`/`fps_den`); `test_cli.cpp`
 regenerates both byte-for-byte. Matrix at `fbd3866`: 68 lines / 58 nb /
 13,961 B sha
 `DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`;
 `tools/conformance_matrix.ps1` 382 / 365 / 24,050 B sha
 `6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`
 (P4-3 tail +11/-8 lines and +9/-7; B-14/B-15 `:284-299`
 / rows `artifact_grid_176x144`, `artifact_grid_1280x720`); matrix PASS 39
 FAIL 0 SKIP 0 (A 21, B 15, C 3; Lead re-ran at `fbd3866`; `4d79008`'s
 379 / 362 / 22,965 B and 66 / 56 / 12,955 B are history). `l8_bitstream`
 remains 51/51 / 7,774 (live re-run this docs pass). Next: P4-4 tile
 info/prefixes, P4-6 N-frame layout.

 P4-3b slice 2 (`03c417d`, 2026-12-18 06:57:22 -0500) makes
 `tx_mode_select` live in the inter header and re-baselines artifact B.
 `InterFrameHeaderParams.txModeSelect` (`bitstream.h:285-289`); the private
 `writeInterFrameHeaderParams` takes a trailing `txModeSelect`
 (`bitstream.cpp:468-479`) mapping to `pcs.frm_hdr.tx_mode` =
 `HD_TX_MODE_SELECT` when 1 (`:579-582`); V5/V6 pass `p.txModeSelect`
 (`:635-650`), V4 keeps the static `writeInterFrameHeaderV4Tx` arm (`:629-633`)
 and `assembleTwoFrameTUv4` takes a trailing `txModeSelect = 0`
 (`:783-804`; `bitstream.h:232-239`); `FrameConfig.txModeSelect`
 (`stream_writer.h:97-100`) + `buildFramePcs` map to `HD_TX_MODE_SELECT`
 (`stream_writer.cpp:246-248`); the P4-1 zero-invention oracle now parses
 `tx_mode_select` into `FrameConfig.txModeSelect` instead of rejecting
 non-zero (`test_p4_1_header_config.cpp:365-368`). Artifact B
 `structural_inter_search64_g32.obu` 236 B sha `EFB41736...4F4046` -> 209 B
 sha `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26`
 (header byte 168 0x43 -> 0x28, byte 178 0x00 -> 0x02; payload from 180
 rewritten; 27 B smaller because carried skip leaves drop their chains) and
 `inter_search64_g32_recon.raw` 6,144 B sha `E5505760...F508FC` ->
 `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7` (the
 decode-side recon). 28 other `.obu` + 16 other raws, 9 keyframes and forced
 `structural_inter_64*` byte-identical (`git diff fbd3866 03c417d --
 src/l8_bitstream/tests/goldens` = the 2 B binaries only); six goldens diff
 0; dtrace2..9 unmoved. Matrix doc row A-13 `:26` 236 -> 209 only: 68 / 58 /
 13,961 B sha `DE086373...85CBE7` -> `80BEAAD5...66B75D`; script unchanged
 (382 / 365 / 24,050 B sha `6F0832B6...874F2C`); PASS 39. l8 non-test source
 added 41 nb / deleted 9 nb (`bitstream.h` +11/-1, `bitstream.cpp` +23/-7,
 `stream_writer.h` +4/-0, `stream_writer.cpp` +3/-1; numstat +42/-9 lines);
 `test_p4_1_header_config.cpp` +2/-1 nb; l8 stays 51/51 / 7,774 (live
 re-run; the P4-1 edit adds no CHECK/REQUIRE so the total does not move).
 Named deviations/handoff in the l6 P4-3b paragraph above:
 D/D2/E/E2/F1/F2/C/C2/A, MD-predictor finding.

 P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500) makes no l8 source or
 test change but re-baselines the six remaining 2x2-grid artifacts under the
 carried `TX_MODE_SELECT = 1` V6 header: `structural_inter_search64_obmc.obu`
 272 -> 225 B sha `477738F3...87CF74B`; `..._warped.obu` 301 -> 261 B sha
 `DE381FFA...AFE8BF`; `..._gm.obu` 1,630 -> 962 B sha `05F29FE3...061129`;
 `..._gm_rot.obu` 1,724 -> 1,165 B sha `93282BCB...0D50B2`; `..._ifs.obu`
 234 -> 209 B sha `4221EFCC...A76CA`; `..._interintra.obu` 323 -> 307 B sha
 `DCE37900...2ECFFE`; the six recon raws change at F1 (obmc `82354F1D...` ->
 `AC5561A2...`; warped `11229C2F...` -> `FCCACEE3...`; gm `0062BD88...` ->
 `6B672D56...`; gm_rot `53435F4E...` -> `6CD67F52...`; ifs `BD54CF5B...` ->
 `C561C2ED...`; interintra `4B27786B...` -> `8AC78D68...`; F0 of E/E2
 unchanged). F1/F2 pin the new 11-byte header bytes (`...6d 90 00 00 0a 00`
 and `...43 64 00 00 02 80`; tx_mode_select bit added, length unchanged).
 23 other `.obu` + 11 other raws (9 keyframes, forced `structural_inter_64*`,
 A, B, C, C2, sps720p, grid artifacts) unchanged; six goldens diff 0;
 dtrace2..9 unmoved; matrix doc 68 / 58 / 13,960 B sha `412BD12C...D9F274`
 (A-16..A-21 `:29-34`, B-05/B-06 `:44-45`; 1 B smaller than 13,961 B because
 "1630" -> "962"); script unchanged; matrix PASS 39. The P4-1 zero-invention
 oracle (unchanged source/test at `68a919d`) re-parses the new D..F2 headers
 and still re-encodes 21/21 SPS + full streams byte-identically; l8 stays
 51/51 / 7,774. Old P2/P4-11 D..F2 values in this file stay as history;
 full old->new ledger in the l19 P4-3b slice 3 paragraph below.

 P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500) makes no l8 source or
 test change but re-baselines the single-leaf artifacts A, C, C2 under
 `tx_mode_select = 1` (all ten searched artifacts are now carried-state
 TX_MODE_SELECT streams): `structural_inter_search64.obu` (A; v4 header)
 201 -> 194 B sha `32FA4A99...A15D7E8`; `structural_inter_search64_compound.obu`
 (C; v5 header) 218 -> 211 B sha `9C2EE299...BE7859E`;
 `structural_inter_search64_masked.obu` (C2; v5 header) 219 -> 212 B sha
 `9A80DB6A...6FEC39C2`; raws `inter_search64_recon.raw` (shared A and C F1)
 `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`; `inter_search64_compound_recon.raw`
 (C F2) `F1B7E76B...F64E1D54` -> `B63A201D...6D225766`;
 `inter_search64_masked_recon.raw` (C2 F2) `1F0D56A4...4A3276A0` ->
 `A663B7F4...34D5AC8` (full 64-hex in the README slice 4 ledger). G2
 re-baseline (same commit): `tools/golden_gen/main_rdo.c` cmp 16/17 hybrid
 constants (`:3117-3126`, `:3230-3240`): C lumaFastDist 3,711,680/3,720,592/
 348,496/318,656/530,288/3,024,288 -> 3,679,088/3,708,368/344,528/310,144/
 511,664/2,982,720; C2 1,834,576/6,279,360/348,496/654,976/249,680/1,532,800
 -> 1,823,280/6,243,184/344,528/655,696/258,288/1,559,856 and cands 4..6 mv
 `0x00040000` -> `0x00040008`; `expected_rdo.txt` 6,615 lines, 672,981 ->
 672,983 B, sha `53897685...3FDF0F` -> `CC0AE101...FB57E6`, exactly rows
 6518 (cmp 16) and 6551 (cmp 17); golden_rdo reproduces the committed file
 byte-identically; the other five goldens diff 0; dtrace2..9 unmoved. 26
 other `.obu` + 14 other raws (9 keyframes, forced `structural_inter_64*`,
 B, D, D2, E, E2, F1, F2, sps720p, grid artifacts) unchanged; matrix doc 68
 / 58 / 13,960 B sha `412BD12C...D9F274` -> `377D4ED3...DBDE4` (A-12 `:25`
 194, A-14 `:27` 211, A-15 `:28` 212); matrix PASS 39; script unchanged.
 The P4-1 zero-invention oracle re-parses the new headers byte-identically;
 l8 stays 51/51 / 7,774. Old A/C/C2 P2/P3/P4-11 values in this file stay as
 history; slice 4 ledger in the l19 note below / README.

 P4-3c (`6f7fde0`, 2026-12-18) makes no l8 source or test change and moves
 no artifact: all 29 `.obu` + 17 raws are byte-identical to `63f6f4f` (A 194 /
 B 209 / C 211 / C2 212 B; D..F2 225/261/962/1,165/209/307 B; the nine
 keyframes + forced `structural_inter_64*` untouched; C/C2 frame-2 sources
 unchanged; `git diff 63f6f4f 6f7fde0 -- src/l8_bitstream/tests/goldens`
 empty), so the P4-1 zero-invention oracle (21/21 SPS + full-stream
 re-encodes), the 21-artifact `verify_decode4` set and matrix doc 68 / 58 /
 13,960 B sha `377D4ED3...` (byte-identical) all hold unchanged. The only
 l8-adjacent move is G2 `expected_rdo.txt` (same 6,615 lines / 672,983 B,
 sha `CC0AE101...FB57E6` -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`,
 21 dtrace9 rows net 0 lines) plus `main_rdo.c` 21 changed lines net 0; l8
 stays 51/51 / 7,774; matrix PASS 39; 10/10 searched-artifact decode gates
 exit 0 CONTENT 1:1. Old P2/P3/P4-3b values in this file stay as history;
 P4-3c ledger in the l19 note below / README.

 P4-6 F0 (`8e85786`, 2026-12-18) adds `bitstream::assembleFrameTu`
 (`stream_writer.h:160`, impl `stream_writer.cpp:373`): one TU per frame =
 TD + [SPS when KEY_FRAME] + OBU_FRAME, with the SPS repeated on every
 KEY_FRAME like the reference packetizer (`packetization_process.c:779-785`);
 `assembleStream` is untouched (P4-1 cells + legacy single-frame
 byte-identical). `stream_writer.{h,cpp}` +8/+23 nb (149 / 372 nb; 163 / 392
 lines; 8,738 / 18,086 B); no l8 source or test change beyond the new P4-6
 cells and the 2 new P4-6 tests: `test_p4_1_header_config.cpp` +96 nb
 (`:1013` F0 SPS/keyframe header bytes, 22 asserts; `:1058` `assembleFrameTu`
 independent composition 12 00 + sps(11) + 32 08 + fhdr(6) + de ad = 23 B)
 and `test_p4_6_rps.cpp` (+81 nb, new; 80 asserts; SPS/fhdr rows);
 l8 53/53 / 7,823 (+2 cases/+49, was 51/7,774). Artifacts/raws all 29 prior
 `.obu` + 17 prior raws byte-identical; new `structural_f0_4frame.obu` 658 B
 + `f0_4frame_recon.raw` 24,576 B; 30 `.obu` + 18 raws; `expected_primitives`
 untouched; seven goldens diff 0 (new `golden_p4rps` 6 rows / 233 B sha
 `d553e50c...`); matrix doc 72 lines / 15,845 B sha `0D8EFDFC...` (+A-22,
 +B-04/B-05, old B-04..B-15 -> B-06..B-17); matrix PASS 42; `-F0AllIntra 64`
 ffmpeg libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1, libaom null
 exit 0 + content 0 differing, ffprobe 4 frames; l8 53/53 / 7,823; ctest
 21/21 @ 379.07 s. M2/M3 (l8) kill `CHECK(16 == 0)` and `REQUIRE(12 == 23)`.
 Old values in this file stay as history; P4-6 F0 ledger in the l19 note
 below / README.

 P4-6 F1 (`4c8d63b`, 2026-12-18) extends l8 for the low-delay P session:
 `FrameConfig.primaryRefFrame` (`stream_writer.h:106`, default 7) +
 `refreshFrameContextBackward` (`:107`, default 0) -> `buildFramePcs`
 (`stream_writer.cpp:225` `pcs->refresh_frame_context`; `:248`
 `fh.primary_ref_frame`), validated at `:99-100`; pre-F1 bytes unchanged
 (defaults keep F0 and all prior artifacts byte-identical). `stream_writer.{h,
 cpp}` +14/+10 nb (160 / 380 nb; 174 / 400 lines; 9,512 / 18,639 B). Oracle:
 new `tools/golden_gen/main_p4rps_f1.c` -> `expected_p4rps_f1.txt` 11 rows /
 435 B sha `624b924b...f5db` (sps, khdr_f0, khdr, ihdr_a, rps x4, ihdr x3;
 pure-oracle LD-CQP RPS + independent generic header walk; `khdr_f0` replays
 F0 frame-0 key header, `ihdr_a` artifact A inter header; F1 P headers
 primary 0 / masks 0x02,0x04,0x01 / LAST 0,1,2); `khdr` = `10 59 00 00 00 40`
 (BACKWARD) vs `khdr_f0` `10 d9 00 00 00 40` (DISABLED). l8 F1 test
 `test_p4_1_header_config.cpp:1110` (+184 nb; independent walk + F0/A
 cross-checks); l8 54/54 / 7,947 (+1 case/+124, was 53/7,823); M2 drop
 carried CDF / M3 drop counter reset -> 268 B stream (both decoders stop
 after 6,144 B); M4 force txDepth 0 -> 252 B stream (libdav1d diff 1,832);
 M1 primary always 7 -> l6 3 failed + l19 artifact differs. Artifact
 `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` (TU0 165 = TD +
 SPS + OBU_FRAME key hdr 6 + tile 143; TU1 29 = 11 + 14; TU2 48 = 11 + 33;
 TU3 25 = 11 + 10) + `f1_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
 `6cd601ce...471a70`; all 30 prior `.obu` + 18 prior raws byte-identical ->
 31 `.obu` + 19 raws; EIGHT goldens diff 0 (new `golden_p4rps_f1`, rdo and
 other six unchanged; `expected_primitives` untouched); matrix doc 76 lines
 / 18,054 B sha `BEE90BDB...` (+18/-14: A-23 `:36`, new B-06 `:47`/B-07
 `:48`, old B-06..B-17 -> B-08..B-19); matrix PASS 45 (A 23 / B 19 / C 3);
 `-F1LowDelay 64` exit 0, 13 CONTENT 1:1 checks, libdav1d 24,576 B = 4 frames
 0 differing, libaom identical 0 differing, ffprobe 4 frames; ctest 21/21 @
 381.63 s. Old values in this file stay as history; P4-6 F1 ledger in the
 l19 note below / README.

 P4-4 (`5649b5a`, 2026-12-18) extends l8 for multi-tile keyframes:
 `StreamConfig.tileColsLog2`/`tileRowsLog2` (`stream_writer.h:88-89`) +
 `FrameConfig` override `:124-125` (default -1 = cfg) + `effectiveTileLog2`
 `:149`/`.cpp:192`; `validateTileConfig` `:145`/`.cpp:146` (port of
 `svt_av1_get_tile_limits` entropy_coding.c:2450-2467 +
 `calculate_tile_cols`/`rows` `:2469-2535` + `set_tile_info` clamps
 `:2537-2579`; 4096-px tile width, 2304-SB area, 64x64 grid, 128 tiles;
 constants `block_structures.h:24-25`, `definitions.h:72`/`:373`; requested
 pair must be effective, uniform spacing must yield exactly `2^cols x
 2^rows` tiles, non-pow2 layouts refused); `tileSizeBytesMinus1` `.cpp:61`
 (max NON-LAST tile size -> 2-bit minus1; reference `write_tile_info`
 `:2581-2614`/`:2598-2612`); `buildFramePcs` `.cpp:277`/`:305-313` drives
 l7 C3 `writeTileInfo` via `HdrPcs.log2_tile_cols`/`rows` + `ec_writer_pos`;
 `assembleFrameTilesObu` `.cpp:436` = ONE OBU_FRAME (`svt_aom_write_frame_
 header_av1` `:3843-3918`): OBU hdr + uleb + frame header + [1-byte tile
 group header 0x00 when >1 tiles (`write_tile_group_header` `:3765-3782`,
 `:484-486`)] + raster tiles; non-last tiles prefixed by `tile_size - 1`
 in `(minus1+1)` little-endian bytes (`mem_put_varsize` `:32-53`, `:490-496`),
 last tile raw (`:497`); no separate OBU_TILE_GROUP; `assembleFrameObu`/
 `Tu` (`:430-434`/`:540-545`) are 1-tile cases and refuse count != 1
 (`:442`/`:550`); `assembleFrameTilesTu` `:547`. `stream_writer.{h,cpp}`
 +58/+186 nb (214/541 nb; 233/570 lines; 13,243/27,095 B); l8 CMake +1/-1 nb.
 l8 F1 test `test_p4_4_tiles.cpp` (new; +227 nb; 242/227/10,625 B): cells
 `:39-47`, validate table `:79`, golden replay `:154`, override/refusals
 `:200`; 3 cases / 3,343 asserts. M1 (big-endian size-1 prefix): l8 replay
 12 failed (`CHECK(143==1)` on `tiles_256x128_2x2_q100`, `CHECK(0==255)` on
 `tiles_256x128_2x1_q100`); mutated 128x128 2x1 CLI stream still 4,278 B,
 both libdav1d and libaom drop the frame (0 B, "Invalid data found", exit
 69). Artifacts new `structural_keyframe_128x128_tiles2.obu` 4,278 B sha
 `50b51a9f...b3a2ce` + `keyframe_128x128_tiles2_recon.raw` 24,576 B sha
 `292a46ef...b8b8c8f`; `structural_keyframe_256x128_tiles4.obu` 8,643 B sha
 `fde30fbb...c7a7ef` + `keyframe_256x128_tiles4_recon.raw` 49,152 B sha
 `85b9a83a...f17058`; 33 `.obu` + 21 raws (31+19 prior byte-identical; `git
 diff 4c8d63b 5649b5a -- goldens` = ONLY four new binaries); NINE goldens
 diff 0 (new `golden_p4tile` 8 rows / 9,934 B sha `387accfb...`); matrix
 doc 84 / 74 / 22,058 B sha `356F6563...` (+10/-2: A-24 `:37`, A-25 `:38`,
 B-20..B-24 `:63`..`:67`, B-01..B-19 unchanged); matrix PASS 52 (A 25 / B
 24 / ST 3); `-Tiles2 64`/`-Tiles4 64` exit 0, 3 CONTENT 1:1 checks each,
 libdav1d 24,576/49,152 B = 1 frame 0 differing, libaom identical 0
 differing, ffprobe 128x128/256x128 yuv420p 1 frame; l8 57/57 / 11,290
 (+3/+3,343, was 54/54/7,947); ctest 21/21 @ 382.70 s author clean / 381.10
 s Lead full run. Old values here stay as history; P4-4 ledger in the l19
 note below / README.

 P4-9 (`7f88cd6`, 2026-12-18; fixup `e0c4edc`) leaves `stream_writer.{h,cpp}`
 unchanged (no l7 header source change): the existing q0 path writes the
 coded_lossless header; `FrameConfig.baseQIdx = 0` (and a q100 comparison)
 replay through `bitstream::assembleStream` in the new
 `test_p4_9_lossless.cpp` (2 cases / 156 assertions; cells `:39-48`, replay
 `:68`, q0 header `:124`). Fixup `e0c4edc` touches only generator + design.
 l8 59/59 / 11,446 (+2/+156, was 57/57 / 11,290); artifacts lossless64 601 B
 / lossless128 9,884 B / F0 3,134 B + raws; 36 `.obu` + 24 raws; ten goldens
 diff 0; matrix PASS 61 (A 28 / B 30 / ST 3; doc 94 / 84 / 26,993 B sha
 DB6C42E4...); `-Lossless64 64` / `-Lossless128 128` / `-LosslessF0 64`
 exit 0; ctest 21/21 @ 378.26 s author / 382.29 s Lead at `7f88cd6`, fixup
 379.78 s author. Old values here stay as history; P4-9 ledger in the l19
 note below / README.

 M1-a4a/a4b/a4c (2026-12-17) added the multi-frame inter container path:
 `writeSequenceHeaderObuV3` takes `stillPicture` (0 = the 11-byte
 multi-frame SPS `sps_obu_v3_multi`), `writeInterFrameHeaderV3` emits the
 byte-aligned 88-bit (11-byte) forced-inter header by filling the l7
 header carriers and calling `entropy::writeFrameHeaderObu` (no second
 header source; the l7 non-key branches matched the independent generator
 walk on first execution), and `assembleTwoFrameTUv3` packs TD +
 SPS(multi) + OBU_FRAME(key, 42-bit v3 header) + TD + OBU_FRAME(inter,
 88-bit header) using `bsf3FrameObuV3With` (`fb556f1`). The two committed
 inter artifacts are `structural_inter_64.obu` (198 B, a4b `1a8579e`) and
 `structural_inter_64_g32.obu` (167 B, a4c `e4e503d`), mechanical copies
 of the generator `tu_inter64` / `tu_inter64_g32` gate lines; both are
 decoder-verified 6/6 planes (docs/decode_conformance.md;
 `tools/verify_decode4.ps1 -Inter 64` / `-Inter2 64`). Nine keyframe
 artifacts unchanged; the committed set is now 11 `.obu` files (the
 authoritative per-artifact sizes and matrix are the decode_conformance.md
 matrix, not the pre-M1 size list below).

The container ground floor and the structural keyframe assembly (see
`docs/bitstream.md`): `AomWriteBitBuffer` bit/literal writers, uleb128,
OBU header + uleb payload size, temporal delimiter (exactly 2 bytes),
then `writeSequenceHeaderObu`, the frame-header walk (v1 lossless 22
bits + pad; v2 lossy 40 bits at base_q_idx = 100; the CS3 color v3 -
mono bit 0, the 4:2:0 config, 42 bits, the D1 un-patch with the mono
producers pinned for the mono set) and
`assembleStructuralKeyframeTU`/`...v2` packing TD + SPS + OBU_FRAME in
SVT's packer structure. The committed artifacts
`src/l8_bitstream/tests/goldens/structural_keyframe*.obu` - five
grayscale (d4 30B, d8 30B, d16 44B, d32 47B, d64 441B; the d32 v2
lossy TU is the structural-keyframe milestone artifact) + four color
(color4 183B, color8 137B, color16 133B, color32 165B) - prove composed
TU == committed file == gate bytes; the grayscale set is
decoder-accepted AND content-1:1 per geometry
(tools/verify_decode4.ps1 -Geometry N), the color set full-plane
content 1:1 4/4 (color16/color32 from CS5, color8 at the CS7 fix, the
color4 last-43-V-bytes gap at RT21) per the conformance matrix
(docs/decode_conformance.md).

## l9_analysis - content analysis (AN-series)

 A11F (2026-11-14) added the noise_model.c grain surface (pointwiseMultiplyC, getGrainParameters, the half-cos window tables + getHalfCosWindow, ditherAndQuantize/applyWindowFunctionToPlane, wienerDenoise2d), the resize.c superres decision and the firstpass stats machinery (1,290 nb; 664 nb is the half-cos window TABLE, labeled).

 A11E (2026-11-14) added temporal_driver.{h,cpp} (2,209 nb): the temporal_filtering.c driver surface (block-plane-wise, subpel searches, inter-prediction drivers, produce-pic carriers, pad/decimate, save buffers).

Host-only primitives 1:1 with SVT's analysis C
(`pic_analysis_process.c`, `noise_model.c`, `noise_util.c`,
`fft_common.h`/`fft.c`, `firstpass.c`, and - wave 3 -
`temporal_filtering.c`, `pack_unpack_c.c`, `blend_a64_mask_c.c`,
`variance.c`); no GPU twin (parked, named).
They feed future RDO decisions; nothing in the encoder consumes them
yet. The families:

- Mean/variance: `mean8x8`, `meanSquare8x8`, the sub-mean pair
  (`subMean8x8`, `subMeanSquareValues`), `intermVarFour8x8` (composes
  the pair - four side-by-side 8x8 blocks, not quadrants),
  `b64Variance` (the RDO-input capstone: the 8x8/16x16/32x32/64x64
  pyramid, every fold per array), `variance16x16`/`variance8x8`.
- Sampling/stats: `calculateHistogram` (the 256-bin pixel histogram),
  `downsample2d` (the 2x2 0-phase decimation, generic over
  decim_step), the pad family, the HME downsampling driver
  (`downsampleFilteringInputPicture`).
- Detectors: the screen-content pair (`isScreenContent`,
  `isScreenContentAaAware` + the count/palette/dominant/dilate
  helpers) and `isInputLumaDominant`.
- FFT + noise model (the first float surface): the verbatim
  `fft1d2..fft1d32` / `ifft1d2..ifft1d32` macro bodies, the 2D
  drivers (`fft2dN`/`ifft2dN`, N = 2..32), the noise-tx family
  (the spectral filter whose inverse carries the 1/n normalization),
  the OD_DIVU division table, the noise strength solver, the
  flat-block finder and the noise-model init/update.
- Temporal filtering (TF1): the planewise kernel family of
  `temporal_filtering.c` - the `log1p_tab_fp16` table (227 entries,
  mechanically extracted), `noise_log1p`, the decay/shift factors,
  the expf/sqrt tables, the squared-error sum and both planewise
  kernel pairs (the zero-zig and non-zz forms); the consumed
  MeContext fields threaded as parameters.
- Pack/unpack + blend + VAR (PU1): `pack_unpack_c.c` whole (all 7
  kernels), `blend_a64_mask_c.c` whole, and `varianceCore` + the 20
  missing VAR instances (the general two-buffer shape; the AN8
  offs-folded shape coexists - the offs array is REAL even at
  bStride 0, finding pinned).
- Subpel variance (SUB1): the bilinear 2-tap pair
  (`filterBlock2dBilFirstPass`/`SecondPass`) + table, the SUBPIX_VAR
  macro + 22 instances, and the obmc core + OBMC pairs 22/22/22 - the
  bilinear table is [8][2] with row 0 {128, 0}, rounding
  (sum + 64) >> 7, offsets 0..7 per axis (all pinned by measurement
  over the full 64-offset grid).
- The hbd twins (HB1): `varianceHighbd` + `highbdMse16x16` in
  packunpack - the 8-bit-discipline parks resolve for A14's
  completion, with derivation-relationship fixtures throughout (hbd ==
  lbd widened at bd 8).
- Activity masking + preprocessing (AM1+AN20): the nine vmaf
  calculators + box blur + unsharp + the preprocess driver (the
  pa_ctx/pcs walls threaded), the preprocessing statistics
  (histogram bins + spatial statistics + gathering), the
  temporal_filtering.c helpers (`estimate_noise_fp16`, `avg_mad`,
  gradient coherence, the unsharp+blur row kernels) and the firstpass
  pure accumulation pair - the INPUT side for the A4 RDO campaign.
  The `gate_start +1` off-by-one is recorded as UNOBSERVABLE under
  the committed float bands, not faked.

## l10_filters - post-filter kernels (DF/CDEF/LR/GR)

 A8E (2026-11-14) added the restoration stripe machinery (setup/restore_processing_stripe_boundary, get_stripe_boundary_info, the wiener/sgrproj stripes + highbd twins, the boundary-line savers, the per-plane stripe walk, corners_in_sb, the allocation pair) + the restoration_pick search drivers (rsc plumbing, sse_restoration_unit, try_restoration_unit_seg, the search_*_seg/finish family, restoration_seg_search, rest_finish_search); 1,331 nb.

A8D (2026-11-14) added cdef_driver.{h,cpp} (1,583 nb): cdef_frame/pick_from_qp/propagate/finish, the cdef_process compute_dist/seg_search/copy_recon/superres path, the rest-kernel iter, the grain hbd twins and the restoration hbd extend/copy/selfguided branches.

A8R (2026-11-13) added `restoration_pick.{h,cpp}` (831 nb): the pixel-projection/subspace family, the sgr search (encode/apply/search/count), the wiener normal equations/linsolve/decompose/score/finalize/count and both hbd twins. The RestSearchCtxt/rsc drivers stay parked.

The deblocking, CDEF and restoration kernel families, 1:1 with the
pinned `deblocking_common.c`, `cdef.c`/`cdef_copy.h`/`enc_cdef.c` and
`restoration.c`, host only.
Coverage-only: nothing here is wired into an encode loop yet (the
filter enable bits in the bitstream stay literal 0), so these slices
move no conformance count - see the paired-metric caveat in
`AGENTS.md`.

- Deblocking (DF1/DF2): the mask/flat/hev gates, `filter4/6/8`, the
  `lpfHorizontal/Vertical 4/6/8` entry points, `updateSharpness`, and
  the 14-tap long-filter family (`filter14` + the mb-level edge
  walkers).
- CDEF (CDEF1-CDEF3): `cdefFindDir` (the direction-cost kernel, the
  div_table bucket weighting), the 16-bit and 8-bit pri/sec-tap
  filter kernels plus the frame-edge bounded variant, the fb/lbd
  driver chain (`cdefFilterFb`, `cdefFilterFbLbd*`) and the copy
  helpers, then the enc_cdef mse/search block (the four mse kernels,
  the dist bodies, `cdefApplyFb`'s halo/copy walk,
  `cdefSearchOneDual`/`cdefJointStrengthSearchDual`). The 16-bit
  kernel is the spec; the 8-bit twins are their own 1:1 bodies with
  the derivation relationship pinned by tests.
- Restoration (LR1/LR2/LR3): `sgrParams`, `extendFrame`/`copyTile` (the
  lowbd forms; highbd assert-parked), the `boxsum` family (edge
  handling is TRUNCATION - a 2D box sum clamped at the array bounds),
  `decodeXq` and the `xByXplus1`/`oneByX` tables, and the
  selfguided restoration internals (fast/slow + the apply
  composition). LR3 landed the stripe/unit family:
  `wholeFrameRect`, `countUnitsInTile`, `getStripeBoundaryInfo`,
  the stripe-boundary setup/restore pair, `wienerFilterStripe`,
  `sgrprojFilterStripe` and `loopRestorationFilterUnit` - the wiener
  stripe consumes `convolve::wienerConvolveAddSrc` (the l10 link line
  gained av1_convolve by judge court order), and the pinned findings
  are that `WienerInfo`'s `alignas(16)` is LOAD-BEARING (the convolve
  selects its tap row BY ADDRESS ALIGNMENT) and the wiener stripe's
  w round-up rule differs from sgrproj's plain min. The highbd
  stripes and the tile walkers stay parked.
- Film grain (GR1): the synthesis core of `grainSynthesis.c`
  (998 nb of 1,140): `gaussian_sequence` (2,048 entries transcribed,
  the caveat stated, diff-verified), the rng pair, `init_arrays`, the
  luma/chroma grain generators, scaling, `add_noise_to_block`,
  `params_equal`, the copy helpers + boundary overlaps and the frame
  driver; the hbd path and dealloc are parked.
- A8W1 added the hbd deblocking family (`deblock_hbd.{h,cpp}`, 347 nb:
  the bd-parameterized mask/flat/hev gates, `highbdFilter4/6/8/14`,
  the `lpfHorizontal/Vertical` 4/6/8/14 entries and the mb-level edge
  walkers) and the DLF-search walls (`deblock_driver.{h,cpp}`, 423 nb:
  `disableDlfTh`, `svtCopyBuffer`, `pictureSseCalculations`,
  `tryFilterFrame`, `searchFilterLevel`, `meBasedDlfSkip`,
  `svtAv1PickFilterLevel`), with the walk's hbd dispatch resolving the
  RE8A assert-parks. 315 cases / 35,207 assertions; fourteen
  judge-adjudicated staged-fixture errata; the `svt_aom_ac_quant_qtx`
  call site, the `dlf_process` SSE persistence, the recon-pic selector
  and the temp-recon allocation stay parked named.

## l11_resize - resize 1D kernels (AN21)

The resize family of `resize.c` (`resize.c:147-489`, 328 nb): the
1D resampling kernels generic over the filter phase plus the four
interpolation tables (`resize.c:36-137`) and the 1000-set from
`super_res.c` (charged to A8). RS2 landed the hbd half
(`resize.c:489-779`, 273 nb: the highbd interpolate cores, the symmetric
even/odd downsamplers, the multistep resampler, the plane drivers) -
the only bd dependence is `clip_pixel_highbd` (measured; the hbd path
does NOT scale filter coefficients by bd), with the hbd@bd8 == 8-bit-twin
sweep over the enumerated length set. `save_YUV`, the highbd
pack/unpack helpers and the `EbPictureBufferDesc` resize driver stay
parked. Host only.

## l12_convolve - convolution kernels (CV1)

The `convolve.c` kernel family (163 nb): the scalar dot products +
filter offset/base handling, the add-src horizontal/vertical half
interpolation paths, the wiener add-src convolution (the uint16
staging contract: temp stride 128, h+6 rows, sentinel row),
`convolveHoriz`/`convolveVert` + the convolve8 pair, `ConvolveParams`
+ `getConvParamsWiener` + the `sub_pel_filters_8` table (128 entries,
diff-verified). LR3's wiener stripe depends on it. The highbd half is
parked.

IP1 added the interp-filter machinery: the `InterpFilter` surface
(`extractInterpFilter`, `getConvolveFilterParams`,
`getInterpFilterParamsWithBlockSize`, `makeInterpFilters` + the five
filter tables, mechanically transcribed + diff-verified) and
`upsampledPred` (the C_DEFAULT body's four paths; the brief had
misplaced it in inter_prediction.c - grep 0 hits there).

## l13_palette - palette + k-means + segmentation (PAL1/SEG1/A12P)

 A12P (2026-11-14) added the palette.c remainder (countColorsHighbd, block dimensions, cache, palette_rd_y, search_palette_luma, color-map params/cost/tokenize) + the segmentation ROI-map surface (549 nb).

- Palette (PAL1): 389 nb of `palette.c` plus the `count_colors` body
  (its definition lives in `pic_analysis_process.c` - the one
  cross-file correction pinned), and `k_means_template.h` bodies at
  both dims (k = 2..8 enumerated; dim-2 k-means has no portable-C
  caller in the reference - ported and tested anyway).
- Segmentation (SEG1): the struct-free surface
  (`getVarianceForCu`, `calculateSegmentationData`,
  `findSegmentQps` + the params tables), with the reference's quirks
  preserved 1:1 and fixture-pinned: the ROUND identity (step_size can
  only ever be 1), the POW2 narrowing wraps, the descending bin-edge
  pairing, the transposed index pairings, and `log2f_safe` =
  `get_msb(x|1)`. The roi_map/PCS walls and the (declared-but-never-
  defined) `temporally_update_qps` stay parked.

## l14_utility - block geometry + utilities (U1 + A13U + A13V)

 A13V (2026-11-14) added the definitions.h/utility.h scalar and table helpers (svtCtzll, alignPowerOfTwo, addOffsetOrNull, the margin/sframe/blend/tx/rf constants, BlockList, getBlkGeomMds, MinigopIndex, MAX_CU_COUNT), av1_common.h SEGMENT_* geometry, object.h base-object helpers, svt_log predicates/level strings, kernel_dispatch table shapes/init/register, and encoder.h get_stats_buf_size (190 nb).

The `utility.c` surface (347 nb) + the `common_utils.c` dependencies
(31 nb): the block geometry builder `svt_aom_build_blk_geom`, the
md-scan walk, the coded-unit + mini-GOP stats arrays, the ns/d1-depth
offset tables and `hvsizeToBsize`. The full builder enumeration over
all 11 geometries and the GEOM_2 85-block cross-check against
`coded_unit_stats_array` (two independent transcriptions agreeing
through the algorithm) pin the tables. Host only.

## l15_rc - rate-control tables + arithmetic (RC1/RC2)

 A9E (2026-11-14) added the rate-control driver remainder (1,493 nb reported; 1,000 A9 + 72 A4 judge-charged): the pass2 tails, LAD queue, rc_process percentage trio, TPL r0-boost/pick-q tables, VBR correction, interval-param, CBR active-best, q pickers, CRF/CQP family, qindex driver and rate-allocation composition.

A9D (2026-11-14) added 1,691 nb: the rc_process reset/update/init/superres/sb-qindex surface, the pass2 GF allocation/interval/lap/kf/postencode families and the initial_rc tpl-group/LAD surface.

A9R (2026-11-13) added 470 nb: the rc_process.c rd-multiplier/lambda family, the initial_rc_process.c tpl-level pair + set_1pvbr_param, and the pass2_strategy.c two-pass stats/correction/GF arithmetic. The queue/PCS/SCS drivers and the TPL-lambda wall stay parked.

`rc_tables.h` in `src/l15_rc`: the 18 qindex-mapping tables x 256
entries (278 nb), mechanically extracted from the pinned reference
with a runtime diff-verify test that parses the reference file itself.
The paired-metric caveat is stated: this block moves the coverage
number by transcription, not by algorithm (the AN14 OD_DIVU precedent).
Host only.

RC2 added the rate-control arithmetic and driver families
(`rc_arith.{h,cpp}`, 2,447 nb across waves A-D): the active-quality and
one-pass target/buffer helpers, the D-series qindex/qdelta arithmetic,
the AQ series, the one-pass allocation/dynamic-resize family, the RTC
primitives and the RTC-CBR driver family (including the Kalman rcf
state), the recode helpers and `recodeLoopUpdateQ`, the VBR updater +
postencode pair + regulated pair, and the cyclic-refresh trio. The
8-bit dc/ac qlookup rows are mechanically extracted into the registry;
the 10/12-bit rows are the `CONFIG_ENABLE_HIGH_BIT_DEPTH=0` -1 branch,
pinned. Integer outputs are exact and doubles are compared at
`fabs 1e-9`; the oracles parse the reference tables and are the
authority (five hand-trace errors were caught). The TPL-lambda wall,
the mutex ops, the debug prints and the pick-q/rate-allocation shell
stay parked named.

## l16_rdo - rate estimation + trellis + symbol costs (RE-series)

 P2-9a/P2-9b (2026-12-17, `826738b`/`7f1d768`) touched NO l16_rdo source:
 the `modelRdForSb` + psy/full-dist chain, `getSwitchableRate` /
 `isInterpNeededMd` (P2-9a) and `interpolationFilterSearch` /
 `interPuPredictionAv1` (P2-9b) landed in l17_inter, and `golden_rdo`
 gained the 18 `mrd_sb` rows replayed by l17
 `tests/test_p2_9_model_rd.cpp`. `expected_rdo.txt` is 6,491 lines /
 651,517 B after P2-9a (6,473 / 650,057 after P2-8a; P2-9b added no rows;
 the 650,057-byte prefix is byte-identical). l16_rdo 361/361 cases /
 7,066,251 assertions (re-verified live at `7f1d768`); ctest 20/20 @
 373.74 s at `7f1d768` (373.19 s at `826738b`; commit-message times).
 P2-9c (the flagged `kPredGlobalGlobalMv` defect) and P2-10 (decision
 driver + artifact A) are next.

 P2-10a/P2-10b (2026-12-17, `abda317`/`b84c009`) touched NO l16_rdo source:
 the decision driver and searched emission live in l6_pipeline and consume
 the landed l16 functions (`injectInterCandidates`, `chooseBestAv1MvPred`,
 `svtAomInterFastCost`, `readRefineMeMvs`, `initFrameRateTables`) and the
 l17 `interPuPredictionAv1` dispatcher through the l6 bridge. `golden_rdo`
 gained the 6 `dtrace` rows replayed by l6
 `tests/test_p2_10_decision.cpp`; `expected_rdo.txt` is 6,497 lines /
 652,194 B after P2-10b (P2-10a 6,497 / 652,196; P2-10b re-measured case 0;
 the 651,517-byte prefix is byte-identical). l16_rdo stays 361/361 cases /
 7,066,251 assertions; ctest 20/20 @ 373.15 s at `b84c009` (commit-message
 time; P2-10a 374.45 s at `abda317`). Next: P2-10c lambda fix, then P2-11
 artifact B (2x2 32x32 searched + neighbor contexts + inter tx-type).

 P2-10c/P2-11a/P2-11b (2026-12-17, `9e16193`/`efc5168`/`36d760e`) touched NO
 l16_rdo source. P2-10c fixed the l6 lambda chain (`coding_loop_helpers`)
 to the reference bit-depth convention 8/10/12 and the reference
 `SvtAv1FrameUpdateType` ordinals (see the l6 section); P2-11a extended
 `golden_rdo` with 4 `dtrace2` rows whose costs/chosen index are the
 compiled-SVT `svt_aom_inter_fast_cost` over the echoed 2x2 contexts,
 replayed by l6 `tests/test_p2_11_grid_decision.cpp`. `expected_rdo.txt` is
 6,501 lines / 652,752 B after P2-11a (P2-10c and P2-11b left it unchanged;
 the 652,194-byte prefix is byte-identical). l16_rdo stays 361/361 cases /
 7,066,251 assertions; ctest 20/20 @ 377.26 s at `9e16193`, 373.52 s at
 `efc5168` and 374.82 s at `36d760e` (commit-message times). Next: P2-12
 artifact C (multi-reference + compound).

 P2-12a/P2-12b (2026-12-17, `a288161`/`6257c43`): P2-12a added NO l16_rdo
 source (the l7 compound writers and G2 `refs`/`cmp` rows consume the
 landed l16 `estimateRefFrameTypeBits`/`estimateRefFramesNumBits`/
 `getCompoundModeRate`/`svtAomInterFastCost`); P2-12b added the
 `md_slices2.h` `InterInjectedCandidate` `wedgeIndex`/`wedgeSign` carrier
 fields (+4 lines; no l16 function change). `golden_rdo` gained 12 `refs`
 rows (P2-12a: 3-ref list bits for LAST/BWDREF/BIDIR compound type 8 +
 `estimate_ref_frames_num_bits`) and 5 `cmp` rows (P2-12a cases 12-15,
 15-candidate compound matrix; P2-12b case 16 the 7-candidate artifact-C
 cell, hybrid: candidate list + lumaFastDist measured on the port driver,
 costs/rates compiled-SVT), replayed by l6
 `tests/test_p2_12_compound.cpp`. `expected_rdo.txt` is 6,518 lines /
 658,222 B after P2-12b (P2-12a 6,517 / 657,717; P2-11a 6,501 / 652,752;
 the 652,752-byte prefix is byte-identical; sha256 5675722A...3A23BC).
 l16_rdo stays 361/361 cases / 7,066,251 assertions; ctest 20/20 @ 373.15 s
 at `a288161` and 373.08 s at `6257c43` (commit-message times). FLAGGED
 pre-existing defect, NOT fixed in P2-12 (P2-12c): `UNIDIR_COMP_REFS` is 2
 at `6257c43` in `rate_est.h:226` vs the reference 4, so the
 `uni_comp_ref_cdf`/`uniCompRefFacBits` [UNIDIR_COMP_REFS - 1] columns are
 [][1] vs [][3]; fixing it moves ~567 G2 rows (first change line 5124
 `sr_inter_swi`). Next: P2-12c (fix + re-baseline + `pick_interinter_mask`
 G2 row), P2-12d (decoded masked-compound artifact).

 P2-12c/P2-12d/P2-12c2 (2026-12-17, `440d4ce`/`fe87e45`/`c19fbc4`): P2-12c
 fixed `UNIDIR_COMP_REFS` 2 -> 4 in `rate_est.h` (`:226` -> `:231`; the l16
 twin of the flagged defect), so `uniCompRefFacBits`/`uni_comp_ref_cdf`
 (`:445/:532`) are `[3][3][2]`/`[3][3][3]` and `inter_cost.cpp:195-202`'s
 `[1]`/`[2]` reads index the real tables instead of aliasing
 `compRefFacBits`; `test_rdo_golden.cpp` gained 2 cases (17 -> 19) for the
 constant and the Section 16 default/rate/pair rows (l16 361/361 /
 7,066,251 -> 363/363 / 7,066,398). `expected_rdo` was re-baselined
 658,222 -> 659,338 B / 6,518 -> 6,550 lines (567 rows changed, 32
 appended; first changed 1-based line 5,125 `sr_inter_swi`; `icf_comprate`
 300/320, `icf_cost` 99/99, `icf_reftype` 84/112 rt 8..28, `sr_inter_*` 84
 = 21 tags x 4), then appended by P2-12d (`cmp` 17, 659,841 B / 6,551
 lines) and P2-12c2 (10 `pi_seg`, 660,376 B / 6,561 lines; 659,338- and
 659,841-byte exact prefixes). P2-12d/c2 touched no l16 source or test.
 The fixed-vs-unfixed loop is recorded in `docs/provenance.md`: the +12
 LCG draws come from the corrected 3-column x 3-context loop, and ref
 types 20..28 now read the real uni tables. l18 `cdfavg.h` carried the
 `UNIDIR_COMP_REFS = 9` twin at `556f43b` (flagged at `440d4ce`); P2-12e
 `092d933` fixed it 9 -> 4 (`:62`/`:166`, 144 -> 54 B) with the
 `test_encdec.cpp` dimension pin (l18 151/151 / 1,411,203; ctest 20/20 @
 376.90 s; no golden/artifact change). Next: P2-13 artifact D.

 P2-13a (`3c74270`, 2026-12-17) touched one l16_rdo line:
 `inter_search.cpp:411` `singleMotionSearch` now passes 3 (`USE_8_TAPS`,
 `definitions.h:838`) for the OBMC subpel tree's `use_accurate_subpel_search`
 (was 2 = `USE_4_TAPS`; the comment already said USE_8_TAPS), with
 `convolve::upsampledPred` supplied by the l6 `upsampledPredAdapter`;
 defect 1 of P2-13a (null `upsampledPredFn` SIGSEGV, then wrong-filter
 path). No l16 test change; l16_rdo 363/363 / 7,066,398 assertions (live
 re-run at this docs pass). `golden_rdo` gained 4 `dtrace3` rows
 (compiled-SVT `svt_aom_inter_fast_cost`; replayed by l6
 `test_p2_13_motion_mode.cpp`), `expected_rdo.txt` 660,376 -> 661,202 B /
 6,561 -> 6,565 lines (660,376-byte prefix byte-identical; sha256
 297C3CF9...BA01D4); `expected_p2search` unchanged 665 / 60,034 B; ctest
 20/20 @ 373.26 s (commit-message time). Next: P2-13b warped.

 P2-13b (`2fe6b64`) and P2-14a (`b19692f`) touched no l16 source or test:
 l16_rdo stays 363/363 cases / 7,066,398 assertions (live re-run at this docs
 pass). `golden_rdo` gained the 4 `dtrace4` rows (P2-13b; compiled-SVT
 `svt_aom_inter_fast_cost` with `is_motion_mode_switchable = 1`,
 `allow_warped_motion = 1`, 20 candidates) and the 4 `dtrace5` rows (P2-14a;
 switchable 0, allow_warped 0, 9 candidates), replayed by l6
 `test_p2_13_motion_mode.cpp` and `test_p2_14a_gm.cpp`; `expected_rdo.txt`
 661,202 -> 662,336 -> 663,011 B / 6,565 -> 6,569 -> 6,573 lines (exact
 prefix chain; sha256 E0EA4640...A5820 -> 7A71446C...F1C16);
 `expected_p2search` unchanged 665 / 60,034 B; ctest 20/20 @ 373.93 s
 (`2fe6b64`) and 374.82 s (`b19692f`), commit-message times. Next: P2-14b.

 P2-14b (`47a36bb`, 2026-12-17) touched no l16 source or test: l16_rdo stays
 363/363 cases / 7,066,398 assertions (not re-run at this docs pass).
 `golden_rdo` gained 1 `gmrot` row (6,574) + 4 `dtrace6` rows (6,575-6,578;
 12 candidates, compiled-SVT `svt_aom_inter_fast_cost`, switchable 0,
 allow_warped 0), replayed by l6 `test_p2_14b_gm_rot.cpp`;
 `expected_rdo.txt` 663,011 -> 663,938 B / 6,573 -> 6,578 lines (exact
 prefix; sha256 7A71446C...F1C16 -> 5DE2B78C...3CCD33); `expected_p2search`
 unchanged 665 / 60,034 B; ctest 20/20 @ 375.10 s (commit-message time).
 Next: P2-15 artifact F (inter-intra + IFS).

 P2-15a (`51e0ab7`, 2026-12-17) touched no l16 source or test: l16_rdo stays
 363/363 cases / 7,066,398 assertions (not re-run at this docs pass).
 `golden_rdo` gained 4 `dtrace7` rows (6,579-6,582; compiled-SVT
 `svt_aom_inter_fast_cost` with `ifs_level = 1` / switchable rate over the
 real `switchable_interp_fac_bits` table, `is_motion_mode_switchable = 0`,
 `allow_warped_motion = 0`; 7 candidates, nc 2/1/2/2), replayed by l6
 `test_p2_15_ifs.cpp`; `expected_rdo.txt` 663,938 -> 664,574 B / 6,578 ->
 6,582 lines (exact prefix; sha256 5DE2B78C...3CCD33 -> D60A23D9...1F73F1;
 live re-run at this docs pass: 664,574 B / same sha256 / diff 0);
 `expected_p2search` unchanged 665 / 60,034 B; ctest 20/20 @ 373.93 s
 (commit-message time; not re-run at this docs pass). Next: P2-15b
 inter-intra (top-left 32x32 leaf; not signalable on 64x64).

 P2-15b (`e75d75b`, 2026-12-17) touched no l16 source or test: the landed
 `interIntraSearch` (P2-8b) is consumed by the l6 decision for the TL 32x32
 leaf with the exact unavailable-edge intra predictors; l16_rdo stays
 363/363 cases / 7,066,398 assertions (not re-run at this docs pass).
 `golden_rdo` gained 4 `dtrace8` rows (6,583-6,586; compiled-SVT
 `svt_aom_inter_fast_cost` with `enable_interintra_compound = 1`, regular
 filter and the real default II CDF tables, `is_motion_mode_switchable = 0`,
 `allow_warped_motion = 0`; 10 candidates, nc 4/2/2/2), replayed by l6
 `test_p2_15_ii.cpp`; `expected_rdo.txt` 664,574 -> 665,380 B / 6,582 ->
 6,586 lines (exact prefix; sha256 D60A23D9...1F73F1 -> 848C7B3B...941B1F;
 live re-run at this docs pass: 665,380 B / same sha256 / diff 0);
 `expected_p2search` unchanged 665 / 60,034 B; ctest 20/20 @ 373.69 s.
 Next: P3 full RD.

 P3-1 (`6bbd2f3`, 2026-12-17) added the full-RD cost surface in
 `src/l16_rdo/rd_cost.{h,cpp}` (183 + 374 lines; 7 `rd_cost.c` functions
 verbatim = 278 nb: `getTxSizeContext` :83, `costTxSizeVartx` :108,
 `costSelectedTxSize` :160, `txSizeBits` :183, `getTxSizeBits` :222,
 `fullCostPd0` :254, `fullCost` :264) over the `FullCostCtx`/
 `FullCostCand`/`TxSizeBitsInput`/`FullCostOut` carriers, and fixed two
 latent W25 TX-domain defects in `rate_est.{h,cpp}`: (1) `L16_TX_SIZES 5`
 (new), `MAX_TX_CATS` 3 -> 4, `TXFM_PARTITION_CONTEXTS` 15 -> 21,
 `MAX_VARTX_DEPTH 2` (new), `txfmPartitionContext` category
 `(19 - 1 - max_tx_size) * 2` -> `(L16_TX_SIZES - 1 - max_tx_size) * 2`;
 (2) `txsizeToBsize[19]` identity `{0..18}` -> reference map
 `{0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}` (`inv_transforms.h`
 :364-384). `src/l6_pipeline/inter_rate_bridge.cpp` fills the new
 `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` rows with uniform
 placeholders (l7 owns no default tx-size / txfm-partition CDF tables yet;
 the fast-cost path does not read them; real defaults + `allowUpdateCdf`
 are the P3-7 follow-up). Oracle: new independent `golden_p3rd` tool
 (`extract_p3rd.ps1` -> `svt_p3rd_gen.c`, `p3rd_shims.h`, `main_p3rd.c`,
 `expected_p3rd.txt` 59 rows / 9,981 B sha256 `341C8623...258D9DE8` at
 `6bbd2f3`); replay test `tests/test_p3_1_full_cost.cpp` (443 lines, 7
 cases); `av1_rdo` CMakeLists adds `rd_cost.cpp` + the test. RED C1083
 `'rd_cost.h'`; GREEN P3-1 7/7 / 8,338 (8,339 at `8ffa80f`), l16_rdo
 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11 mutations killed.
 G2 world untouched (`rdo_shims.h` keeps the reduced 4/3/15 domain;
 `test_rdo_golden.cpp` keeps its legacy 3/15 fill and 27/30-value
 checkSpan; `test_rate_est.cpp` two `FcSyntaxCdfs` value-inits);
 `expected_rdo` 665,380 B / 6,586 lines, GATE 920,805 B / 442 lines,
 `expected_p2search` 60,034 B / 665 rows and 21 `.obu` + 10 raws
 unchanged. P3-2 (`8ffa80f`, 2026-12-17) touched no l16 source: the
 `rd_dist` port lives in l6; the only l16 edit is the P3-1 row-count case
 4 -> 5 tags (`rd_quad` 12), so l16_rdo P3-1 is 7/7 / 8,339 at `8ffa80f`
 (full l16_rdo 370/370 / 7,074,686; not re-run full at this docs pass).
 P3 scope at `8ffa80f`: additive cost/distortion surfaces only; no
 switch-over, no driver wiring, no new artifact, no re-baseline. Next:
 P3-2b coeff bits (108 nb) -> P3-3 context generation + init_fast_loop
 (25 nb) -> P3-4 full_loop_core -> P3-5 product_full_mode_decision ->
 P3-6 TX search -> P3-7 config/stats -> P3-8 CFL -> P3-9 partition
 search -> P3-10 switch-over + deliberate re-baseline.

 P3-2b/P3-3 (`e65830b`/`ecbf2b6`, 2026-12-17) extended the l16 full-RD
 surface. P3-2b: `rd_cost.{h,cpp}` gains `txbEstimateCoeffBitsPd0`
 (`rd_cost.cpp:420` at `1caa85a`; 23 nb) + `txbEstimateCoeffBits` (`:439`;
 85 nb) and the `TxbEstimateCtx`/`TxbCoeffBufs`/`TxbEstimateIn`/
 `TxbEstimateOut` carriers (`src/l16_rdo/rd_cost.h:206-272`); `rate_est.{h,cpp}` moves
 the token/coeff tables to `L16_TX_SIZES` 5 (`rate_est.h:144`;
 `FcTokenCdfs` `:181-194`; the `TX_SIZES` 4 macro stays as the G2 replay
 tag at `:143`), loops `L16_TX_SIZES` in `estimateCoefficientsRate`
 (`rate_est.cpp:913`) and clamps the br-cdf index `AOMMIN(tx_size, TX_32X32)`
 (`:954`; reference `md_rate_estimation.c:558`); 179 + 20 non-blank port
 lines; the reference-trained `test_rate_est.cpp` oracle gets the same
 clamp, a 5-table loop and `brRate[4+1]`; `test_md_inject.cpp` fill loops 5
 tables; `test_p3_1_full_cost.cpp` pins 9 tags. P3-3: `rd_cost.{h,cpp}`
 gains `CodingLoopContextIn`/`CodingLoopContextState` (`src/l16_rdo/rd_cost.h:288-314`)
 + `codingLoopContextGeneration` (`rd_cost.cpp:476`; 19 nb);
 `inter_ctx.{h,cpp}` gains `getSkipContext` (`inter_ctx.cpp:387`; 7 nb),
 `getSkipModeContext` (`:396`; 7 nb), `getIntraInterContext` (`:405`;
 15 nb), `getKfYModeCtx` (`:425`; 17 nb) and `intraModeContext` (`:382`;
 15 nb; l16 twin of l7's table because l16 cannot link l7) over the P2-7a
 `InterCtxXd` / `collectNeighborsRefCounts` (`:353`); 164 non-blank lines
 across 7 non-test files. New l6 replay tests: `test_p3_2b_txb.cpp`
 (6 cases / 875 assertions) and `test_p3_3_ctxgen.cpp` (2 cases / 401
 assertions). RED: see the P3-2b/P3-3 provenance items. GREEN: P3-2b 6/6 /
 875, P3-3 2/2 / 401; l16_rdo 370/370 / 7,076,629 then 370/370 / 7,076,630;
 ctest 20/20 @ 377.99 s then 375.64 s. P3 scope at `1caa85a`: additive
 cost/coeff/context surfaces; no switch-over, no driver wiring, no artifact
 move, no re-baseline (`expected_p3rd` 71 -> 255 -> 279 rows / 10,701 ->
 21,819 -> 24,183 B; `expected_rdo` 665,380 B / 6,586 lines unchanged;
 GATE 442 / 920,805 B; `expected_p2search` 665 / 60,034 B; 21 `.obu` + 10
 raws unchanged). Next: P3-4 full_loop_core single-DCT -> P3-5
 product_full_mode_decision -> P3-6 TX search -> P3-7 config/stats ->
 P3-8 CFL -> P3-9 partition search -> P3-10 switch-over + deliberate
 re-baseline.

 P3-4/P3-5 (`2ef76a3`/`5d2778d`, 2026-12-17) left the l16 surface nearly
 unchanged. P3-4: `src/l16_rdo/rd_cost.h` +6/-6 only - it drops the duplicate
 `kComponent*` constants (added in P3-2b) and includes the existing
 `full_loop.h` copy (`src/l16_rdo/full_loop.h:85-90`; `#include "full_loop.h"`
 `rd_cost.h:32`); `full_loop.h` itself is unchanged (`ea1300b` holds the
 constants and the quantize/inv-quantize drivers); the full-loop bodies and
 `FullLoopLeaves` live in l6 `md_core.{h,cpp}`; `test_p3_1_full_cost.cpp`
 bumps `byTag.size()` 10 -> 14. P3-5 touched no l16 source: the selector is
 l6 `full_mode_decision.{h,cpp}` and `MdcWmParams` is an l6 `md_core.h`
 carrier; `test_p3_1_full_cost.cpp` bumps `byTag.size()` 14 -> 16 and pins
 `full_md_drl` 12 / `full_md` 19. `l16_rdo` 370/370 cases / 7,076,636
 assertions (commit-message count; not re-run at this docs pass; 7,076,630
 at `1caa85a` + 6 = 4 from the P3-4 tag bump + 2 from the P3-5 tag bump).
 P3 scope at `5d2778d`: additive cost/coeff/context/full-loop/selector
 surfaces; no switch-over, no driver wiring, no artifact move, no
 re-baseline. Next: P3-6 TX search -> P3-7 config/stats -> P3-8 CFL ->
 P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.

 P3-6/P3-7a (`27fa48a`/`964107d`, 2026-12-17/18) also touched no l16
 source; only `src/l16_rdo/tests/test_p3_1_full_cost.cpp` changes: the
 row-count case moves `byTag.size()` 16 -> 19 with the three P3-6 tag checks
 (22/19/27) at `27fa48a` (+9/-5), and 19 -> 20 with `tx_cdf` 4 at `964107d`
 (+8/-6). P3-6's TX search lives in l6 `md_core.{h,cpp}` over the landed l16
 cost helpers (`fullCost`, `txSizeBits`, `getTxSizeBits`); P3-7a's real tx
 CDF tables are l7 `InterFc` + l6 bridge, and the fac-bits derivation reuses
 the existing `l16_rdo::initFrameRateTables` (`src/l16_rdo/md_inject.cpp:1795`)
 over the copied `FcSyntaxCdfs`. `l16_rdo` 370/370 cases / 7,076,640
 assertions at `964107d` (commit-message count; 7,076,636 at `5d2778d` + 4 =
 3 P3-6 tag checks + 1 P3-7 tag check; not re-run at this docs pass). P3
 scope at `964107d`: additive TX-search + real tx-CDF defaults only; no
 switch-over, no driver wiring, no artifact move, no re-baseline. Next:
 P3-7b config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10
 switch-over + deliberate re-baseline.

 P3-7b/P3-8a (`fae3c5d`/`7fc81f1`, 2026-12-18) changed l16 in P3-7b:
 `src/l16_rdo/mode_config.{h,cpp}` gains `MdCfgPcs` / `MdCfgOut` /
 `deriveMdCfgDefault` (`mode_config.cpp:8834`; `mode_config.h:2334` /
 `:2382` / `:2437`) and `deriveIntraCoeffLevel` / `deriveInterCoeffLevel`
 (`mode_config.cpp:8800` / `:8817`; `mode_config.h:2442` / `:2444`) at
 `7fc81f1`, +600 / +158 added src lines to the pre-existing EMC2 files
 (9,368 LF / 367,110 B + 2,448 LF / 108,639 B at `7fc81f1`); new
 `tests/test_p3_7b_mode_cfg.cpp` (425 lines / 19,526 B; 4 cases / 7,656
 assertions; CMake +1/-1 adds it and appends `mode_config.cpp`); row-count
 bump `test_p3_1_full_cost.cpp` 20 -> 22 tags (+8/-5). P3-8a changed no l16
 source: only `test_p3_1_full_cost.cpp` 22 -> 29 tags (+10/-2) and
 `test_p3_7b_mode_cfg.cpp` 22 -> 29 tags (+11/-3); the CFL kernels/cost are
 l6 `md_cfl.{h,cpp}` and `cfl_uvrate` replays the existing
 `l16_rdo::getIntraUvFastRate` (`rate_est.cpp:1819`). `l16_rdo` 374/374 cases
 / 7,084,298 assertions at `fae3c5d` and 374/374 / 7,084,312 at `7fc81f1`
 (commit-message counts; not re-run at this docs pass). P3 scope at
 `7fc81f1`: additive config composition/coeff-level + CFL cost/alpha only;
 no switch-over, no driver wiring, no artifact move, no re-baseline. Next:
 P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.

 P3-9a (`66765be`, 2026-12-18) changed no l16 source: only the row-count
 cases `test_p3_1_full_cost.cpp` 29 -> 32 tags (+6/-2; +`part_ctx` 10 /
 `part_rate` 47 / `part_depth` 34) and `test_p3_7b_mode_cfg.cpp` 29 -> 32
 tags (+6/-2). `l16_rdo` P3 filter 11/11 / 16,032 assertions at `66765be`
 (P3-1 7/7 + P3-7b 4/4; commit-message count; full l16 total not quoted; not
 re-run at this docs pass). P3 scope at `66765be`: additive partition-search
 foundations + Section 17 oracle only; no switch-over, no driver wiring, no
 artifact move, no re-baseline. Next: P3-9b partition tree -> P3-10
 switch-over + deliberate re-baseline.

 P3-10 (`8a5fcc3`, 2026-12-18) changed one l16 source file and no l16 test:
 `src/l16_rdo/rd_cost.cpp` +6/-2 (502 lines / 25,998 B; was 498 / 25,741)
 fixes the flagged P3-1 n8 defect forward: `txSizeBits` (`:183`) now uses
 MI-unit `n8W`/`n8H` = `blockSizeWide/High[in.bsize] >> 2` (`:192-193`;
 old `:188-189` were `>> 3`; comment `:188-191`, reference
 `adaptive_mv_pred.c:1061-1062`, `entropy_coding.c:4704-4705`). No l16 test
 file changed (`test_p3_1_full_cost.cpp` 480 lines / 21,260 B and
 `test_p3_7b_mode_cfg.cpp` 425 lines / 19,526 B unchanged; row-count cases
 32 tags). The fix re-baselines 21 `golden_p3rd` rows (all txfm-context
 outputs; `fc_txsz` 0, 13, 14; `fc_txsz_wrap` 1, 2, 4-9; `fc_full` 7-13,
 20; `full_tx` 4, 5) and 0 l16 test edits. Counts at `8a5fcc3` (live re-run
 at the docs pass): `-tc=*P3-1*` 8/8 / 8,432 - the wildcard also matches
 P3-7b's case "P3-7b mode_cfg readable pins: the P3-10 inter full-RD cell
 levels" (+1 case / 66 assertions); P3-1 proper 7/7 / 8,366; P3-7b 4/4 /
 7,666; l16 P3 filter 11/11 / 16,032 = unchanged from `66765be`. The P3-10
 commit message quotes `l16 P3-1 8/8 / 8,432` and does not quote the full
 l16 total. M1 mutation (`>> 2` -> `>> 3`) kills `-tc=*P3-1*` 3/8 cases /
 221 assertions (`test_p3_1_full_cost.cpp:117` above 0 == 4). Scope at
 `8a5fcc3`: n8 fix only (the P3-10 switch-over itself lives in l6/l19);
 l16 has no driver wiring and no artifact. Next: P3-9b partition tree; P4-3
 consumes the carried skip/TX/EOB/coeff surface.

 P3-9b (`016b5d7`, 2026-12-18) changed no l16 source: only the row-count
 cases `test_p3_1_full_cost.cpp` 32 -> 33 tags (+4/-2; +`part_tree` 42) and
 `test_p3_7b_mode_cfg.cpp` 32 -> 33 tags (+3/-2; +`part_tree` 42).
 `l16_rdo` 374/374 / 7,084,320 assertions at `016b5d7` (was 374/374 /
 7,084,318 at `8a5fcc3`; +2 assertions = the two new row-count checks),
 live 1.1 s at this docs pass; `-tc=*P3-1*` 8/8 / 8,433 (P3-1 proper 7/7 /
 8,367; P3-7b 4/4 / 7,667; l16 P3 filter 11/11 / 16,034 = unchanged + 2).
 Scope at `016b5d7`: row-count pins only; no switch-over, no driver wiring,
 no artifact move. Next: P4-3 consumes the carried skip/TX/EOB/coeff
 surface; P4-8 needs the C ABI.

 P2-8a/P2-8b (2026-12-17, `05d4f99`/`35a6133`): the l17 refinement helpers
 and the l16 refinement drivers landed. `inter_search.{h,cpp}` (261+582
 lines) adds `interIntraSearch` (`mode_decision.c:343-511`; 4-mode loop
 over `combineInterintra` + l17 `modelRdForSbWithCurvfit`/`rdCost` or
 `sse8`, `inter_intra_mode_fac_bits[bsize_group]`, strict-< argmin, wedge
 gate, writes `interintraMode`/`useWedgeInterintra`/`interintraWedgeIndex`
 and zeroes `interpFilters`/`isInterintraUsed` before the prediction
 callback), `wmMotionRefinement` (:1911-2049; 9/5-point walk, iter-0
 `(0,0)`, `prev_mv` + `mv_record` dedup, `!local_warp_valid` continue,
 variance + light/full `mvErrCost` with `error_per_bit = fullLambda >> 6`,
 `chooseBestAv1MvPred`, corrupted-MV gate), `singleMotionSearch`
 (:2107-2218; R2 OBMC_CAUSAL arm only, `refine_level` 0/1/3 full+frac vs
 2/4 frac, mv_limits from `xd` edges + `mi_size_wide/high`,
 `obmcFullPixelSearch` + `findBestObmcSubPixelTreeUp` forcedStop 0 /
 itersPerStep 2 / USE_8_TAPS 2), `obmcMotionRefinement` (:2221-2325;
 strict `>` size gate, `calcTargetWeightedPred` when
 `obmc_weighted_pred_ready` clear, `setup_pred_block` luma origin),
 `wmParamsBridge` (l5 `warpedMotionParameters` + l17 select/find adapters)
 and `makeInjNsDrivers`. `md_inject.{h,cpp}` replaces the wall stub flags
 with `InjNsDrivers` (`interIntraSearch`/`wmMotionRefinement`/
 `warpedMotionParameters`/`obmcMotionRefinement` invoked at
 `mode_decision.c` :916/:952/:956/:991; null callback falls back to the
 legacy scalar flags); `InterInjectedCandidate` gains `interpFilters` +
 `interintraWedgeIndex`; `av1_rdo` now PUBLIC links `av1_core
 av1_transforms av1_motion av1_inter`. Oracle: P2-8b adds no G2 rows;
 `interIntraSearch` consumes the P2-8a `mrc_curv` rows (18 rows appended
 to `expected_rdo.txt`: 648,468 -> 650,057 B / 6,455 -> 6,473 lines; the
 648,468-byte prefix byte-identical). l16_rdo 361/361 cases / 7,066,251
 assertions measured live (+7 cases / +153 assertions: II 3/65, wm+bridge
 2/37, obmc+single 1/26, InjNs 1/25); 8/8 mutations killed. ctest 20/20 @
 374.30 s at `35a6133` (374.40 s at `05d4f99`; commit-message times).
 Named deviations: 8-bit cells only (hbd arms P4; 10-bit OBMC neighbor
 unpack is the injectable `unpack2d`; hbd psy not ported); the reference's
 `svt_aom_inter_prediction` inside II/wm/obmc is an injectable `predict`
 callback (full `InterPredictionCarrier` wiring is P2-13); ref-pic /
 scaled-ref / `setup_pred_block` resolution caller-side (unscaled P2 cell);
 `sadPerBit` scalar; wm/obmc rates `fullLambdaMd8` only; `interIntraSearch`
 requires `inter::initIiMasks()` + `inter::initWedgeMasks()`; `InjNsWalls`
 keeps legacy scalar fields so pre-P2-8 fixtures work with null drivers.
 P2-9 (dispatcher + model_rd + IFS) is NOT started; dependency map in
 `docs/todo.md`: already reusable from l17 - `modelRdFromVarLapndz` /
 `modelRdFromSse`, `interPrediction` + `interPuPredictionAv1Pd0` /
 `LightPd1` / `Obmc`, `getRefPicBuffer`/`getReconPic`,
 `convolve::makeInterpFilters`, `pickInterintraWedge`,
 `modelRdForSbWithCurvfit`, `rdCost`; still needed in l17 (cannot link
 l16: cycle) - the psy/full-dist chain duplicates (`getEffectiveAcBias`,
 `getSvtPsyFullDist`, 8-bit `svt_psy_distortion`, hadamard4x4/8x8 + satd,
 `svt_spatial_full_distortion_kernel_c` + the hbd full-distortion twin)
 and `getSwitchableRate`/`isInterpNeededMd` carriers; G2 `modelRdForSb`
 8-bit psy off/on rows; `interpolationFilterSearch`; `interPuPredictionAv1`;
 an IFS fixture; the six-stage routing.

 P2-7a/P2-7b (2026-12-17, `44f9823`/`5b0cf6a`): the inter pred-context
 family and the inter fast-cost family landed in two new TUs, both
 compiled-SVT-golden-verified and both library-only (no l6 caller yet).
 `inter_ctx.{h,cpp}` (222+492 lines): the `entropy_coding.c` context getters
 (`getCompIndexContextEnc`, `getCompGroupIdxContextEnc`, `getRefFilterType`,
 `getPredContextSwitchableInterp`, `getCompReferenceTypeContext`,
 `getPredContextUniCompRefP`/`P1`/`P2`, `getReferenceModeContext`,
 `collectNeighborsRefCounts`, the comp-ref/bwdref/single-ref P1..P6 family)
 plus the shared predicates (`isMaskedCompoundType`,
 `isInterinterCompoundUsed`, `isAnyMaskedCompoundUsed`,
 `isInterintraWedgeUsed`, `modeContextAnalyzer`, `haveNearmvInInterMode`,
 `getRelativeDistEnc`, `av1ExtractInterpFilter`, the ref-frame predicates)
 over the `InterBlockMi`/`InterCtxXd`/`InterSeqHeader` carriers; the l7
 twins (`entropy::getCompIndexContextEnc` etc.) cannot link into l16 so they
 are duplicated verbatim (l7-l13 precedent). `inter_cost.{h,cpp}` (147+583
 lines): `estimateRefFrameTypeBits`, `getCompoundModeRate`,
 `getSwitchableRate`, `av1InterFastCostLight`, `svtAomInterFastCost`,
 `estimateRefFramesNumBits`, the mv cost pair and the pcs-wall predicates
 (`isNontransGlobalMotion`, `isInterpNeededMd`, `motionModeAllowed`) over
 `InterCostCtx`/`InterCostPcs`/`InterCostCand`; the landed twins
 (`isInterintraAllowed`, `haveNewmvInInterMode`, `av1RefFrameType`,
 `av1SetRefFrame`, `av1DrlCtx`, `mvBitCost`, `isCompRefAllowed`,
 `estimateSyntaxRate`/`estimateMvRate`, `ebSizeGroupLookup`) are reused.
 `haveNearmvInInterMode` and the `InterCtxXd::refMvCount` field landed in
 P2-7a's header; P2-7b adds the 25-mode oracle test and is the only writer
 of `refMvCount` (no `inter_ctx` source change in `5b0cf6a`).
 Oracle G2 `expected_rdo.txt`: 579,777 -> 605,734 -> 648,468 B / 5,311 ->
 5,684 -> 6,455 lines (+373 = 361 `ic_ctx` + 12 `ic_cidx`; +771 = 99
 `icf_cost` + 112 `icf_reftype` + 240 `icf_swrate` + 320 `icf_comprate`;
 both prefixes byte-identical). l16_rdo 347/347 cases / 6,935,948
 assertions at P2-7a, 354/354 / 7,066,098 at P2-7b; 13/13 mutations killed
 on `inter_cost.cpp`; ctest 20/20 @ 372.03 s (clean) at `44f9823` and
 373.21 s at `5b0cf6a`. P2-8 refinement drivers and P2-9 dispatcher +
 model_rd + IFS are next (the strict-< first-min argmin + `MAX_MODE_COST`
 sentinel stay P2-10; landed in P2-10a `abda317`, see the l6 P2-10 note
 above).

 P2-6 (2026-12-17, `87ab7cf`): the inter rate fill landed. `rate_est.h`
 gains the inter dimensions, the 20 inter fac-bit families on
 `MdRateEstimationContext` and the 20 inter CDF families on `FcSyntaxCdfs`;
 `estimateSyntaxRate` takes `bool is_i_slice` and the `!is_i_slice` block
 (md_rate_estimation.c:270-363) is ported verbatim (comp_inter/single_ref/
 comp_ref_type/uni_comp_ref/comp_ref/comp_bwdref, inter compound/motion/
 inter-intra/wedge, comp_idx/comp_group_idx, newmv/zeromv/refmv/drl;
 `wedge_idx` gated by `getInterinterWedgeBits`); `initFrameRateTables`
 (md_config_process.c:297-331 derivation tail :318-330) lands in
 `md_inject.{h,cpp}` over `FrameRateTableIn` + `NmvRateCtx`. The oracle is
 G2 `expected_rdo.txt`, 371,537 -> 579,777 B / 5,111 -> 5,311 lines (+200
 = 4 is_i_slice=false cases x 50 rows; all 5,111 pre-P2-6 lines
 byte-identical); 4 exempt layout-UB cells are pinned divergent
 (`sr_inter_swi[0]`, `sr_inter_mm[0]`, `sr_inter_fi[0]`,
 `sr_inter_ib[0]`); l16_rdo 338/338 cases / 6,922,191 assertions. P2-7
 (inter fast costs) did not land this round.

 A4D (2026-11-14) added the product_coding_loop.c stage/pruning/move/recon remainder + rd_cost partition cost (1,423 nb A4 + 37 A3). A4E (2026-11-14) added the candidate-injection family + md_config derivations (1,450 nb A4 + 74 A3). A4F (2026-11-14) added the full_loop.c remainder (765 nb).

A4M (2026-11-14) added md_slices2 (1,087 nb): the mode_decision.c remainder. A4C (2026-11-14) added md_core (2,125 nb): the product_coding_loop.c fast-loop/stage/search/recon-chain remainder and the md_process.c tail.

EMC2 (2026-11-13) completed the `enc_mode_config.c` conveyor in `mode_config.{h,cpp}` (4,174 nb): the remaining NIC/NSQ/intra/pd0/pd1/tx/cfl/rate-est/mds0/depth-refinement setters, the max-block-size and enc-dec derivation families, and the light-pd1/default/rtc/allintra drivers. The pic-level config coordinators stay parked.

The A4 golden-regeneration campaign, in `src/l16_rdo` (namespace
`l16_rdo`; the scaffold links av1_transforms). RE1-RE4 are the
machinery rungs (CONFORMANCE-FREE: no emission change, no golden
churn); RE5-RE7 are the WIRING rungs - the first emission changes
since the RT-series, each a gated golden event that regenerated all
nine committed artifacts and re-verified them content-1:1 in the real
decoders. EMC1 and MD1 are the later coverage-only surfaces (the
mode-config conveyor and the pure-arithmetic mode-decision helpers).

- RE1, the rate-estimation core of `md_rate_estimation.c` (485 nb
  judge-charged): the cdf->cost core, the estimate_syntax_rate INTRA
  surface, the mv class + nmv cost tables, the coefficient-rate
  estimator, the interintra-allowed helpers and the header tables
  (av1_prob_cost, ext-tx). The cfl sign-cost quirk transcribed
  verbatim (the oracle caught the first draft's sign_fac_bits on both
  planes). Parks named: update_stats (BlkStruct-walled),
  update_part_stats (pcs-walled), the inter block.
- RE2, the optimize_b trellis of `full_loop.c` (562 nb + verified
  carries; 1,222 nb total charged across A1/A4/A5/A13): the cost
  helpers, the three trellis updaters + update_skip +
  update_coeff_eob_fast, `svt_fast_optimize_b`, and the driver with
  the pcs/ctx walls threaded as OptimizeBArgs; the GENERATED scan
  orders (via svt_aom_init_iscan), the tx-size tables, and the
  court-ordered nz_map_ctx_offset.inc byte-copy runtime twin-checked
  against both the l7 copy and the reference. The RD-monotonicity
  property over the full grid; the fast path's zbin-trim boundary
  fixture sharpened by the judge addendum.
- RE3, the `rd_cost.c` symbol-cost surface (576 nb judge-charged,
  three merge-time double-counts struck): transform-type rate
  estimation, update_eob_context (the cdf state-comparing grid), the
  cost_coeffs_txb driver chain and the uv/intra fast costs. Three
  judge probes all killed.
- RE4, ac_bias + the intra candidate-injection family (462 nb
  judge-verified): the psy-distortion family (the brief's "ac_bias
  tables" do not exist - corrected), the candidate-set CONSTRUCTION
  over the enumerated intra modes + the angle-delta counter walk
  (the search's definition), `is_valid_mv_diff` and the classified
  support carries. THE ERRATA (judge-adjudicated):
  FILTER_INTRA_MODES 7 -> 5 with the definitions.h mis-citation
  fixed, and fimodeToIntradir's 5th entry DC_PRED -> PAETH_PRED - a
  latent semantic bug (an FI PAETH candidate folded to DC), latent
  safe because the FI costs are not wired.
- RE5, the RD-lite D2 wiring rung (the first gated golden event):
  `rdliteLambda` (the policy lambda, q == 0 ? 0 : q),
  `initRdliteFrameCtx` (the l7 EcFrameContext -> l16
  MdRateEstimationContext bridge), the kf-y ctx bridge, and
  `rdliteDecide` (variance<<4 distortion + the landed intraFastCost +
  the RDCOST macro, strict < tie-break) wired into
  `decideBlockMode4x4..64x64` + the generator's `svtd_rdlite_decide`
  twin; chroma UV stays SAD-only (the ratified rung boundary). The
  new mode map EXPOSED two latent FI emission bugs the SAD policy
  masked: d4's FI symbol wrote through a per-site local cdf
  re-initialized from default while the decoder reads the ADAPTING
  frame_context->filter_intra_cdfs[bsize] (all six l6 sites + the
  drives now write through the adapting cdf), and d32's
  svtd_bsf3_tile_data_v2 had NO FI write at all (latent under the
  SAD map's no-DC_PRED block set; RD-lite made blocks 2-3 DC_PRED) -
  both fixed before the regen. Artifact matrix (old -> new, ALL decode
  content-1:1): d4 30->31, d8 30->30 (content changed), d16 44->43,
  d32 47->49, d64 441->440, color4 183->199, color8 137->147,
  color16 133->136, color32 165->165; GATE 884,851 -> 884,651 B
  (-207, 96 lines). The paired conformance count re-verified
  9 artifacts x decoders - it moves WITH the campaign as designed.
- RE6, the angle-delta wiring rung (the second gated golden event):
  the emission's delta=0 park (pipeline.h:156) RESOLVES -
  `rdliteDecide` enumerates angleDelta over {-3..+3} for directional
  candidates (bsize >= 8X8; at 4x4 no variants), the
  angular-pred-level policy = 1 (the full 7-delta set; ours, named),
  ModeDecision gains the angleDelta field; 11 predictor sites predict
  at the CHOSEN delta and 7 writeKfLumaMode sites emit it; UV delta
  stays 0 (the chroma rung boundary); the mirror's
  `svtd_rdlite_decide` gains the same enumeration (17 call sites).
  New gate fixtures: the bsf1q_* set (the Q emission's chosen delta
  with QUANTIZED-recon feedback) + bsf3v2_deltas. Artifact matrix
  (old -> new): d4/d8/d16/d64 byte-identical, d32 49->50,
  color4 199->209, color8 147->146, color16 136 (bytes moved); GATE
  884,651 -> 884,897 B (+246, 427 lines). 6 mutations: 4 killed + M3
  and M5 SURVIVED their first forms and were SHARPENED (the
  distortion-dominance blind spot -> the direct rate-consumption pin;
  the no-delta-3-fixture blind spot -> the written-symbol off-by-one
  kill); the judge probe (the emission delta-symbol arithmetic +1
  off) KILLED by the l7 gate-byte fixture. The paired conformance
  count re-verified 9/9.
- RE7, the tx-type rung (the third gated golden event): the derived
  intra UV tx-type (`intraUvTxType`, the l3 `transform.h:97` twin of
  `svt_aom_get_intra_uv_tx_type`) lands in the emission; the nine
  artifacts regenerate (d4 33 / d8 30 / d16 43 / d32 66 / d64 440 /
  color4 214 / color8 161 / color16 136 / color32 165 B, all
  content-1:1) and the GATE moves to 885,347 B / 427 lines.
- EMC1, the mode-config conveyor (4,050 nb of `enc_mode_config.c`,
  struct-free via mirror carriers): slice 1 + batch A (qp-th scaling,
  pf/angular, the wn/sg/dlf level families, GM correspondence and
  `setGmControls`, HME/ME search params, the prune ctrl setters, the
  sig-deriv pair), batch B (the CDEF search/recon setters, the
  dlf/intrabc/palette setters, `sigDerivMultiProcesses`, inter-comp
  ctrls, level getters + enable wrappers, OBMC controls) and batch C
  (the MD search, subpel/rdoq/shaving, txt/interpolation-search and
  cand-reduction setters). The compile-time forks
  (`CONFIG_ENABLE_GLOBAL_MOTION`/`_LOSSLESS`/`_INTER_INTRA`) thread as
  runtime parameters; the poison-and-oracle whole-struct discipline
  pins each setter. The l16 target closes at 185 cases / 4,707,133
  assertions.
- MD1, the mode-decision pure-arithmetic surface (572 nb): the
  similarity + cc1/cc2 family (`enc_dec_process.c:638-671`), the SSIM
  family (`mode_decision.c:4238-4490`, incl. the hbd twins and the
  block walkers), the hbd hadamard trio
  (`picture_operators_c.c:176-262`), the hbd psy
  (`ac_bias.c:103-144`, landed but unwired) and the MV/ME helpers
  (`is_lossless_segment`, `check_mv_validity`, the me-block-offset
  tables, `have_newmv_in_inter_mode`, `get_max_drl_index`,
  `mv_is_already_injected`, the uni/bipred validity pairs). 23
  TEST_CASEs; coverage-only.

## l17_inter - inter prediction (MC1 + A3W + A3E + A3G + P2-8a + P2-9a/P2-9b)

 P2-9a/P2-9b (2026-12-17, `826738b`/`7f1d768`): the `model_rd_for_sb` +
 psy/full-dist chain and the switchable-rate/interp-needed predicates
 landed in `enc_prediction.{h,cpp}` (P2-9a), then
 `interpolationFilterSearch` and the `interPuPredictionAv1` dispatcher
 followed (P2-9b); `inter_prediction.h` gains the `ObmcNbMi.refFrame1`
 neighbor field. P2-9a adds `modelRdForSb` (`ModelRdSbCtx`: effective
 ac_bias from ac_bias/I_SLICE/temporal layer; per-plane spatial full dist
 at `blk_org >> ss`; psy addition luma effective/chroma raw;
 `y_dequant_qtx[base_q_idx][1]` caller-side; `modelRdFromSse`),
 `getEffectiveAcBias`, `getSvtPsyFullDist` + 8-bit `psyDistortion`, `satd`,
 `hadamard4x4`/`hadamard8x8`, `spatialFullDistortionKernel`,
 `fullDistortionKernel16Bits`, `isNontransGlobalMotion` (reference 23),
 `isInterpNeededMd` and `getSwitchableRate` over the `ObmcXd` grid
 (`ObmcNbMi.refFrame1`, `InterPdCtxCarrier.interpolationFilter`/
 `switchableInterpFacBits`/`bsizeUv`). Oracle: G2 `mrd_sb` 18 rows / 74
 assertions replayed in `tests/test_p2_9_model_rd.cpp`, plus 5 cases / 35
 assertions for the psy chain and the two predicates; l17_inter 186/186
 cases / 164,728 assertions at P2-9a; `expected_rdo.txt` 650,057 ->
 651,517 B / 6,473 -> 6,491 lines (+18 `mrd_sb` rows; 650,057-byte prefix
 byte-identical). P2-9b adds IFS (nine filter sets, dual-filter skip,
 fullpel/scale gate, prediction arm via `interPrediction`, `modelRdForSb`
 on ready pred or scratch, RDCOST, smooth bias, strict-<, skip-mode
 invalidation) and the dispatcher (`getRefPicBuffer`, intrabc recon pic,
 IFS gate, chroma-skip component mask for mds>=1 valid luma with DIFFWTD
 keeping luma and `need_hbd_comp_mds3` disabling the skip) with 11 new
 cases / 911 assertions in `tests/test_p2_9_dispatcher.cpp`; l17_inter
 197/197 cases / 165,639 assertions measured live. No G2 rows for P2-9b:
 the IFS loop is pinned by a test-side transcription oracle;
 `svt_aom_upsampled_pred` has 0 hits in `src/l17_inter` (parked bridge
 `SubpelVarParams::upsampledPredFn` in l5 `subpel_tree.h`; `av1_inter`
 links only `av1_core` + `av1_convolve`). Named deviations: 8-bit cells
 only (hbd rows P4; hbd psy branch 0 under pinned CONFIG=0;
 `fullDistortionKernel16Bits` ported and unit-tested); dequant table
 pointer + baseQIdx caller-side; IFS/dispatcher ctx fields live on
 `InterPredictionCarrier`/`InterPdCtxCarrier`; `is_pred_buffer_ready`
 uses `bit_depth == 8`. FLAGGED (not changed in P2-9):
 `kPredGlobalGlobalMv = 24` at `7f1d768` is `enc_prediction.h` line 538
 and should be 23; `isGlobalMvBlock` (`enc_prediction.cpp` lines 1571,
 1876 and 1955 at `7f1d768`) compares 15 || 24, so NEW_NEWMV is treated
 as global and GLOBAL_GLOBALMV is not; `isNontransGlobalMotion` already
 uses 23. No current P2 cell is affected; P2-9c fixed it. P2-9c (2026-12-17,
 `4e82b00`): `kPredGlobalGlobalMv` 24 -> 23; `isGlobalMvBlock` exported
 (declared `enc_prediction.h:543`, defined `enc_prediction.cpp:1581`,
 calls `:1876`/`:1955`; `enc_prediction.h:538` holds 23 at `4e82b00`) and
 pinned by `tests/test_p2_9c_global_mv.cpp` (15/23/24 x
 IDENTITY/TRANSLATION/ROTZOOM/AFFINE, bsize gate, constants 15/23; RED
 compile C2039 then 7 failing assertions at 24); l17_inter 198/198 cases /
 165,666 assertions; ctest 20/20 @ 377.10 s; GATE unchanged. Next: P2-10
 decision driver + artifact A.

 P2-10a/P2-10b (2026-12-17, `abda317`/`b84c009`) touched NO l17_inter
 source: the searched decision driver and searched emission live in
 l6_pipeline and consume the landed l17 `interPuPredictionAv1` dispatcher
 (and the l17 predictor/IFS/model_rd helpers below it) through the l6
 bridge, plus l16 fast cost and l5/l16 ME/injection helpers. l17_inter
 stays 198/198 cases / 165,666 assertions; `expected_rdo.txt` 652,194 B /
 6,497 lines (6 `dtrace` rows, no new G2 rows pin l17 directly for P2-10).
 Next: P2-10c lambda fix, then P2-11 artifact B.

 P2-10c/P2-11a/P2-11b (2026-12-17, `9e16193`/`efc5168`/`36d760e`) touched NO
 l17_inter source: the searched 2x2 grid consumes the landed
 `interPuPredictionAv1` dispatcher/IFS/model_rd helpers through the l6
 bridge. l17_inter stays 198/198 cases / 165,666 assertions; no new G2 rows
 pin l17 directly for P2-11 (the `dtrace2` rows are the l6 driver + l16
 fast-cost oracle). Next: P2-12 artifact C (multi-reference + compound).

 P2-12b (2026-12-17, `6257c43`): the only l17_inter source change is the
 64x64 DIFFWTD `tempMask` fix in `pickInterinterSeg`
 (`inter_prediction.cpp:1098` at `6257c43`): `tempMask[2*32*32]` ->
 `tempMask[2*64*64]`. The reference sizes the buffer `2 * MAX_SB_SQUARE`,
 and `is_interinter_compound_used` admits DIFFWTD at 64x64 (only WEDGE stops
 at 32x32), so the old 2,048 B stack buffer overflowed on the 4,096 B
 64x64 mask. RED: l19 artifact-C calibration run exit -1073740791
 (0xC0000409), trace reached `inject candTotal=7` then crashed inside
 `prepareMaskedCompound`; with the fix DIFFWTD candidates 3/5 pick mask
 type 0 at 64x64. l17_inter stays 198/198 cases / 165,666 assertions (no
 l17 test-count change; exe re-run at the docs pass matches); no G2 row
 pins l17 directly for P2-12 (the DIFFWTD mask pick is port-produced; a
 compiled-SVT `pick_interinter_mask` row is P2-12c). Artifact C and the
 decode gate are in the l19 section below. Next: P2-12c (UNIDIR_COMP_REFS
 fix + re-baseline + `pick_interinter_mask` G2 row), P2-12d (decoded
 masked-compound artifact).

 P2-12c2 (`c19fbc4`, 2026-12-17): no l17 source change; the new l17 replay
 `src/l17_inter/tests/test_p2_12c_mask_golden.cpp` (157 lines, 1 case) pins
 the DIFFWTD arm of `pickInterinterMask` against the compiled-SVT G2
 Section 18 `pi_seg` rows (10 rows; 64x64 x3, 32x32 x3, 8x8 x2, 16x16,
 32x8; useRate 0/1; inv 0/1). It reconstructs the closed-form fixture
 identical to `main_rdo.c` `piSegFixture`, checks the 4 echoed sums per
 row, then calls `inter::pickInterinterMask` with a COMPOUND_DIFFWTD
 compound (DIFFWTD routes to `pickInterinterSeg`) and compares mask_type:
 rows 0,3,5,7,9 -> DIFFWTD_38 (0), rows 1,2,4,6,8 -> DIFFWTD_38_INV (1).
 RED: `test_p2_12c_mask_golden.cpp:156` `REQUIRE(rows == 10)` values
 `0 == 10`. The WEDGE arm (`pick_interinter_wedge` -> `pick_wedge`) still
 has no compiled-SVT row: needs the precomputed wedge-mask family
 `inter_prediction.c:1525-2223` (~700 lines: `wedge_signflip_lookup`, the
 three `wedge_codebook_16_*` tables, `WedgeParamsType` lookup with mask
 pointers, init_wedge_* + `svt_av1_init_wedge_masks`), `subtract_block` /
 `sum_squares_i16` / wedge delta-squares / sign helpers, shim surgery (a
 real `wedge_params_lookup`) and an init call; wedge selection stays
 pinned by the l17 fixed-sign transcription test + l7 writer tests / G2
 `cmp` 12-15. Count note: l17 source has 199 `TEST_CASE`s at `c19fbc4`
 (198 + 1), but the message's `198/198 / 165,666` matches only the live
 exe, which was linked without the new file (its `--list-test-cases` has
 no `golden pi_seg`); the new case holds 152 assertions -> 199 / 165,818
 derived. P2-12e `092d933` later fixed the l18 `cdfavg.h` UNIDIR twin
 (9 -> 4; no l17 change). Next: P2-13 artifact D.

 P2-13a (`3c74270`, 2026-12-17) touched no l17 source or test; the landed
 OBMC prediction/precompute surface (`interPrediction` OBMC arm,
 `precomputeObmcData`, `ObmcNbMi`/`ObmcXd` carriers) is consumed through
 the l6 decision and the l19 adapter. AUDIT FOLLOW-UP CLOSED: the
 reconfigured build reports l17 199/199 cases / 165,818 assertions (the
 199 / 165,818 derived count from P2-12c2 is now measured; live re-run at
 this docs pass) and l6 376/376 / 553,351; no separate fix commit was
 needed. Next: P2-13b warped.

 P2-13b (`2fe6b64`) and P2-14a (`b19692f`) touched no l17 source or test; the
 landed warped-motion surface (`getShearParams`, the warp predictor through
 `interPrediction` isWm, `wmParamsBridge` adapters) is consumed by the l6
 decision + l19 adapter for artifact D2, and `svtAomRansac`, `warpError`,
 `gmGetParamsCost`, `getShearParams` are consumed by the new l6 `global_me`
 for artifact E. l17_inter stays 199/199 cases / 165,818 assertions (live
 re-run at this docs pass); no new G2 row pins l17 directly for P2-13b/P2-14a
 (`dtrace4`/`dtrace5` are l6 drivers + l16 fast-cost oracle). Next: P2-14b.

 P2-14b (`47a36bb`, 2026-12-17) is the first l17 source change since P2-12b:
 `src/l17_inter/l17_inter_cost.cpp` `gmGetParamsCost` (`:133`; reference
 `global_me_cost.c:24-69`) and `upscaleWmParams` (`:104-122`; clamp factor
 `1 << 10`, was 16) are now verbatim reference transcriptions:
 `recenterNonneg` `:45`, `recenterFiniteNonneg` `:56`,
 `countPrimitiveQuniform` `:65`, `countPrimitiveSubexpfin` `:73`,
 `countPrimitiveRefsubexpfin` `:98` (reference
 `entropy_coding.c:2841-2994`), `countSignedPrimitiveRefsubexpfin` `:125`;
 constants alpha precision 15, `GM_TRANS_PREC_BITS = 6` -> prec diff 10,
 TRANSLATION `GM_TRANS_ONLY_PREC_DIFF + !allow_hp`, `n = GM_ALPHA_MAX + 1 =
 4097`. Root cause: the prior "simplified" local `countPrimitiveRefsubexpfin`
 used a fake entropy formula and wrong alpha/translation shift model with
 n=4096 -> ROTZOOM over-costed 4x (124,928 vs 31,232); global_me's
 skip-identity gate rejected ROTZOOM (ratio 0.4485 < 0.65 but
 ratio*paramsCost < 20000 failed) and the 6-degree rotated hash fixture fell
 back to translation. RED `test_p2_14b_gm_cost.cpp:54-57`: ROTZOOM 124928 ==
 31232, AFFINE 187392 == 40960, TRANSLATION 47104 == 8192 (2 cases | 1
 passed | 1 failed); GREEN ROTZOOM 31,232 / AFFINE 40,960 / TRANSLATION
 8,192 / IDENTITY 0; upscale clamp bounds +-4096 * 1024 (`:60`); l17_inter
 201/201 cases / 165,833 assertions (commit-message count; source count 201;
 live P2-14b filter at this docs pass: 2/2 cases / 15 assertions). ctest
 20/20 @ 375.10 s; GATE unchanged 442 / 920,805 B; expected_rdo 663,011 ->
 663,938 B / 6,573 -> 6,578 lines; no l8/l16/l18 source change. Next: P2-15
 artifact F (inter-intra + IFS).

 P2-15a (`51e0ab7`, 2026-12-17) touched no l17 source or test: the landed
 `interpolation_filter_search` / `interPuPredictionAv1` dispatcher (P2-9b)
 and the switchable-rate helper are consumed by the l6 decision for artifact
 F1; l17_inter stays 201/201 cases / 165,833 assertions (not re-run at this
 docs pass). The two missing surfaces the IFS path exposed were l6/l16
 state, not l17 code: the 8-bit `y_dequant_qtx` rows and the current-cell
 `InterCtxXd.mi` slot. Next: P2-15b inter-intra.

 P2-15b (`e75d75b`, 2026-12-17) touched no l17 source or test: the landed
 `combineInterintra` (`inter_prediction.c:2479-2509` twin) and the
 `interIntraSearch` / `interPrediction` surface are consumed by the l19
 adapter and the l6 decision for artifact F2; the wedge mask family stays
 the named gap. l17_inter stays 201/201 cases / 165,833 assertions (live
 re-run at this docs pass: 201/201 / 165,833).

 P2-8a (2026-12-17, `05d4f99`): the refinement helpers the P2-8b l16
 drivers consume landed in `enc_prediction.{h,cpp}` / `inter_prediction.{h,cpp}`:
 `calcTargetWeightedPred` (`enc_inter_prediction.c:1755-1819` over the
 landed `foreachOverlappableNbAbove`/`Left` walkers +
 `calcTargetWeightedPredAbove`/`Left` visitors; `TargetWeightedPredCtx` +
 `ObmcXd`), `pickInterintraWedge` (`mode_decision.c:314-341`; fixed sign 0
 -> landed `pickWedgeFixedSign`; `subtractBlockLocal`/
 `highbdSubtractBlockLocal` twins + the wedge cost row), and
 `modelRdForSbWithCurvfit` (`enc_inter_prediction.c:629-679`; per-plane
 `getPlaneBlockSize`, `sse8`/`sseHighbd`, `ROUND_POWER_OF_TWO(sse, 0)`,
 landed `modelRdWithCurvfit`; `CurvfitSbCtx`; `hbdMd` selects the 10-bit
 lambda/SSE arm). `rdCost` moved from the `inter_prediction.cpp` file-local
 inline to `inter_prediction.h` (no behavior change). Oracle: G2
 `mrc_curv` 18 rows replayed in `tests/test_p2_8_helpers.cpp` (18 rows /
 38 assertions) plus the `calcTargetWeightedPred` (4 grid fixtures / 6
 assertions) and `pickInterintraWedge` (7 fixtures / 7 assertions)
 transcription fixtures; l17_inter 180/180 cases / 164,619 assertions
 measured live (was 177); 4/4 discriminating mutations killed (lambda
 `*2`, srcScale 64*63, wedge sign 0 -> 1, `pickWedgeFixedSign` strict-<
 -> <=) with lambda `+1` recorded as RD tie-insensitive; `expected_rdo.txt`
 648,468 -> 650,057 B / 6,455 -> 6,473 lines (+18 rows, prefix
 byte-identical). Named deviations: quantizer caller-side; 8-bit golden
 cells only (`CONFIG_ENABLE_HIGH_BIT_DEPTH` folded 0 in `rdo_shims.h`;
 hbd rows P4); the validators `is_valid_mv_diff`/`check_mv_validity`/
 `mv_check_bounds` were already landed and not re-ported.

 P2-7a/P2-7b (2026-12-17, `44f9823`/`5b0cf6a`): the inter_prediction.{h,c}
 predicate twins the l16 context/fast-cost port needs (`isMaskedCompoundType`,
 `getRelativeDistEnc`, `isInterintraWedgeUsed`, `modeContextAnalyzer`; l17
 has them in `inter_prediction.cpp` over the int32 rf carrier) are
 duplicated in l16_rdo over l16 carriers because l16 cannot link l17
 (l7-l13 precedent); `have_nearmv_in_inter_mode` exists in l16_rdo and as
 an inline helper in l7 `inter_symbols.cpp`, not in l17. No l17_inter
 source changed in P2-7; the oracle is the G2 `ic_ctx`/`icf_*` rows
 replayed by l16 tests.

 A3G (2026-11-14) added the enc_inter_prediction.c masked-compound/OBMC/pd0/light-pd1/inter-intra/dispatcher drivers + the global-motion cost/warp helpers (2,790 nb A3) and blend_a64_mask.c (314 nb A12).

MC1 (2026-11-12) landed the inter-prediction compound/dist-weighted/scale
surface and the sr-convolve family in `inter_prediction.{h,cpp}` (524 nb).
A3W (2026-11-13) added the warped-motion + RANSAC surface in
`warped_motion.{h,cpp}` + `ransac.{h,cpp}` (1,019 nb): the div lut, the
projection/affine/shear fit, the 8-bit warp, the shear params, the sample
selection, and the RANSAC scoring/fitting/internal walk. The hbd warp twins
and the dead `USE_LIMITED_PREC_MULT` branch stay parked. Host only.

## l18_picmgmt - picture management + threading (A10P/A10Q/A10R/A10S)
A10P (2026-11-14) created the first picture-management layer (913 nb, ctest target l18_picmgmt): pic_buffer_desc layout calc/assign + ctor/update, reference_object ring/param updates, sequence_control_set resolution/copy, svt_threads synchronization primitives, and the pcs.c geometry/alloc-size helpers. A10R (2026-11-14) added resource coordination/sys resource/pic manager (1,397 nb). A10S (2026-11-14) added pcs/SCS/encode-context updates (251 A10 + 32 A4 + 7 A11 + 4 A13). A10Q (2026-11-14) added encdec.{h,cpp} + cdfavg.{h,cpp} (1,504 A10 + 15 A3 + 82 A4 + 6 A13): the enc_dec_process/segments/tasks/results surface, the MD-scan family, the PD0/light-PD1 detectors, the SSIM/SSE quality arithmetic and the avg_cdf_symbol family. Host only; the allocation/ctor/dctor walls are parked named.

 P2-12c defect flag (2026-12-17, `440d4ce`; NOT fixed at `556f43b`; RESOLVED
 in P2-12e `092d933`): at `556f43b`, `src/l18_picmgmt/cdfavg.h:62` defines
 `constexpr int UNIDIR_COMP_REFS = 9; // BWDREF_ALTREF_FRAMES + 1`, so
 `uni_comp_ref_cdf` at `:165` is `[UNI_COMP_REF_CONTEXTS][8][CDF_SIZE(2)]`
 instead of the reference `[3][3][3]` (`definitions.h:1409`:
 `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4`;
 `cabac_context_model.c:453-457`). `TOTAL_UNIDIR_COMP_REFS = 9`
 (`definitions.h:1406`) was conflated with `UNIDIR_COMP_REFS` (4). l18
 `avg_cdf_symbols` therefore averages 8 columns, 5 of them never
 CDF-filled. P2-12c fixed the 2 -> 4 twin in `src/l16_rdo/rate_est.h` /
 `tools/golden_gen/rdo_shims.h`; l7 `InterFc` (`inter_symbols.h:122`)
 already had 4. l18 is coverage-only (no encode-loop caller), so no
 artifact or golden row is affected. P2-12e `092d933` (following `556f43b`)
 set `cdfavg.h:62` 9 -> 4 so `uni_comp_ref_cdf` at `:166` is `[3][3][3]`
 (144 -> 54 B, 72 -> 27 elements), enumerated every other cdfavg.h family
 dimension against the reference (all match), left `cdfavg.cpp`'s
 `AVERAGE_CDF(uni_comp_ref_cdf, ..., 2)` (the reference
 `enc_dec_process.c:2620` line) unchanged, and added the `test_encdec.cpp`
 dimension pin: RED `CHECK(UNIDIR_COMP_REFS == 4)` values `9 == 4`,
 `CHECK(UNIDIR_COMP_REFS == BWD_REFS + 1)` values `9 == 4`, `CHECK(sizeof ==
 3*3*3*sizeof(AomCdfProb))` values `144 == 54` (l18 150/151 passed, 3
 failed); then `CHECK(touchedCount == 8129)` values `8084 == 8129` and the
 fixture moved to 8,084 touched / 10,406 elements. GREEN: l18 151/151 cases
 / 1,411,203 assertions; full ctest 20/20 @ 376.90 s; GATE 442 / 920,805 B
 diff 0; `expected_rdo` 660,376 B / 6,561 lines, `expected_p2search`
 60,034 B / 665 rows and 15 `.obu` unchanged.

 P2-13b (`2fe6b64`) and P2-14a (`b19692f`) touched no l18 source or test;
 l18_picmgmt stays 151/151 cases / 1,411,203 assertions (live re-run at this
 docs pass). The P2-13b/P2-14a artifacts exercise no l18 cdf-averaging path;
 `cdfavg.h` is unchanged since P2-12e.

 P2-14b (`47a36bb`, 2026-12-17) touched no l18 source or test; l18_picmgmt
 stays 151/151 cases / 1,411,203 assertions (not re-run at this docs pass).
 The E2 artifact exercises no l18 cdf-averaging path; `cdfavg.h` is unchanged
 since P2-12e.

 P2-15a (`51e0ab7`, 2026-12-17) touched no l18 source or test; l18_picmgmt
 stays 151/151 cases / 1,411,203 assertions (not re-run at this docs pass).
 The F1 IFS stream exercises no l18 cdf-averaging path.

 P2-15b (`e75d75b`, 2026-12-17) touched no l18 source or test; l18_picmgmt
 stays 151/151 cases / 1,411,203 assertions (not re-run at this docs pass).
 The F2 inter-intra stream exercises no l18 cdf-averaging path.

## l19_encoder - the M1 forced-inter drivers + P2-10b/P2-11b/P2-12b/P2-12d/P2-13a/P2-13b/P2-14a/P2-14b/P2-15a/P2-15b searched drivers (2026-12-17)

M1 sealed the encoder seam (`src/l19_encoder`, ctest target #20; M1-a5
closed 2026-12-17). The stack is still calls-only-from-tests: no C ABI,
CLI, y4m or IVF and no full RD. M1 added forced decisions only; P2-10b
adds the first searched-decision driver (`encodeSearchedInterFrame`, one
64x64 leaf), P2-11b adds the searched 2x2 grid driver
(`encodeSearchedInterGrid2x2Frame`, four 32x32 leaves), P2-12b adds
the multi-reference + compound 3-frame driver
(`encodeSearchedInterCompoundFrame`) and P2-12d adds the decoded
masked-compound sibling (`encodeSearchedInterMaskedFrame`, artifact C2);
P2-13a adds the OBMC motion-mode driver (`encodeSearchedInterObmcFrame`,
artifact D); P2-13b adds the warped motion-mode driver
(`encodeSearchedInterWarpedFrame`, artifact D2) and P2-14a adds the GM +
GLOBALMV driver (`encodeSearchedInterGmFrame`, artifact E); P2-14b adds the
ROTZOOM GM + shear-quad GLOBALMV driver (`encodeSearchedInterGmRotFrame`,
artifact E2); P2-15a adds the interpolation filter search (IFS) driver
(`encodeSearchedInterIfsFrame`, artifact F1); P2-15b adds the inter-intra
driver (`encodeSearchedInterIiFrame`, artifact F2) and closes the searched-ME
driver set.

- Adapters (landed earlier in M1): `inter_predict_adapter.{h,cpp}` (a1,
  `cl::InterPredictionFn`), `transform_adapter.{h,cpp}` (a2a) and
  `quantize_adapter.{h,cpp}` (a2b) wire the real l5/l3 host paths into
  `pipeline::performInterCodingLoop`.
- a4b (`1a8579e`): `encodeForcedInterFrame` builds the first
  decoder-verified two-frame inter stream - frame 0 through
  `pipeline::encodeFrameChromaQ` (CS4 c32 keyframe walk, lumaB 64, q100),
  frame 1 through `pipeline::encodeFrameInterQ` with the real
  `l19_encoder::interPredictAdapter` and frame 0's internally
  reconstructed planes as the reference, packed by
  `bitstream::assembleTwoFrameTUv3`. Output artifact:
  `structural_inter_64.obu` 198 B.
- a4c (`e4e503d`): `encodeForcedInter2x2Frame` is the 2x2 sibling -
  frame 0 = `encodeFrameChromaQ` lumaB 32 (ecs416), frame 1 =
  `encodeFrameInterQ` lumaB 32 (root SPLIT + four 32x32 leaves, luma
  TX_32X32 + inter tx-type, U/V TX_16X16), artifact
  `structural_inter_64_g32.obu` 167 B.
- P2-10b (`b84c009`): `encodeSearchedInterFrame` (`forced_inter_driver.cpp:165`)
  is the first searched-decision two-frame driver. Frame 0 =
  `pipeline::encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 1
  source = CS4 shifted DOWN 4 luma / 2 chroma rows; the reference planes
  are edge-replicated into their 8-px padding (`extendBorders8`); frame 1
  runs `pipeline::decideInterBlock64` (oracle: chosen NEWMV, MV (4,-32),
  predmv (0,0), drl 0, LAST) and `pipeline::encodeFrameInterQ` with the
  searched carrier + the real `interPredictAdapter`; TU =
  `bitstream::assembleTwoFrameTUv4`. Output: artifact A
  `structural_inter_search64.obu` 201 B + `inter_search64_recon.raw`
  6,144 B.
- P2-11b (`36d760e`): `encodeSearchedInterGrid2x2Frame`
  (`forced_inter_driver.cpp:275`) is the searched 2x2 grid driver. Frame 0
  = `pipeline::encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100); frame 1
  source = CS4 shifted DOWN 4 luma / 2 chroma rows; frame 0's recon is
  edge-replicated into its 8-px padding (`extendBorders8`); frame 1 runs
  `pipeline::decideInterGrid2x2` (oracle: the four leaves vs the `dtrace2`
  rows - TL NEWMV (0,-36); TR NEARESTMV (0,-36); BL NEWMV (-18,-32) pred
  (0,-36); BR NEWMV (-26,-32) pred (-18,-32) drl 1; returns 0 on any
  mismatch, else the TU size) and `pipeline::encodeFrameInterQ` lumaB 32
  over the four ClBlks with `searchedGrid` +
  `searchedAllowHighPrecisionMv = 1`; TU =
  `bitstream::assembleTwoFrameTUv4`. Output: artifact B
  `structural_inter_search64_g32.obu` 236 B + `inter_search64_g32_recon.raw`
  6,144 B (the 236 B / `EFB41736...` / `E5505760...` values are P2-11b
  history; re-baselined at P4-3b `03c417d` to 209 B sha `54E66FE7...A9ACB26`
  + raw `30ABD04D...561DD7` - see the P4-3b paragraph below).
- P2-12b (`6257c43`): `encodeSearchedInterCompoundFrame`
  (`forced_inter_driver.cpp:415` at `6257c43`; `fillMultiRefPlan` :391) is
  the multi-reference + compound 3-frame driver. Frame 0 =
  `pipeline::encodeFrameChromaQ` (CS4 c32, lumaB 64, q100; refresh slot 0);
  frame 1 source = CS4 shifted down 4 luma / 2 chroma rows, reference =
  border-extended f0 recon, searched single-ref LAST decision
  (`pipeline::decideInterBlock64`: chosen candidate 1 NEWMV, MV (4,-32),
  pred (0,0), drl 0; oracle return 0 on mismatch), `encodeFrameInterQ`
  with `searchedMultiRef` + real `interPredictAdapter`; frame 2 source =
  50/50 rounded average of the f0/r1 recons, references r1 (LAST) and f0
  (BWDREF), `pipeline::decideInterCompoundBlock64` over {LAST=r1 slot 1,
  BWDREF=f0 slot 0, LAST+BWDREF}, `encodeFrameInterQ` with
  `searchedMultiRef` + `ref1Y/U/V` + the real adapter compound arm; TU =
  `bitstream::assembleThreeFrameTUv5` (headers: F1 refresh 0x02, ref_dpb
  all slot 0; F2 ref_dpb LAST=1 / BWDREF=0, refresh 0x04; SPS multi,
  enable_masked_compound=1, jnt off). Output: artifact C
  `structural_inter_search64_compound.obu` 218 B + committed
  `inter_search64_compound_recon.raw` 6,144 B. Chosen frame-2 block =
  candidate 2 NEAREST_NEARESTMV compound AVERAGE LAST+BWDREF, MV
  (0,0)/(0,0), dist 0, cost 274,676 (DIFFWTD candidates 3/5 lose on the
  average-of-recons source). Checked by `test_p2_12_compound_artifact.cpp`
  (1 case / 6,519 assertions: driver TU == committed artifact; frame-2
  trace == G2 `cmp` 16 row; recon == committed raw) and
  `tools/verify_decode4.ps1 -InterSearchC 64` (18,432 B, 3 frames, 9/9
  planes content-1:1 under ffmpeg 8.0.1 on PATH; libaom-av1 cross-decode
  0 differing).
- P2-12d (`fe87e45`): `encodeSearchedInterMaskedFrame`
  (`forced_inter_driver.cpp:641` at `fe87e45`; header `:139`) is artifact
  C2 - the same three frames as artifact C except frame 2's source is the
  DIFFWTD_38 masked blend of r1 (LAST) and f0 (BWDREF) (built with the l17
  `buildCompoundDiffwtdMask` + `blendA64Mask` primitives). The shared body
  was factored into `encodeSearchedInter3Frame` (`:423`), with
  `encodeSearchedInterCompoundFrame` (`:633`, artifact C) calling it with
  the average source; artifact C stays byte-identical (its l19 test
  unchanged at 1 case / 6,519 assertions). Output: artifact C2
  `structural_inter_search64_masked.obu` 219 B + committed
  `inter_search64_masked_recon.raw` 6,144 B. Chosen frame-2 block =
  candidate 3 NEAREST_NEARESTMV LAST+BWDREF at MV (0,0)/(0,0),
  comp_group_idx 1, COMPOUND_DIFFWTD (type 3), mask_type 0 (DIFFWTD_38),
  lumaDist 0, fast cost 379,919 (average candidate 2: lumaDist 348,496,
  cost 44,882,164). Frame 2's tile carries `comp_group_idx = 1` + the
  diffwtd mask literal through the real l7 `writeCompoundMode`; no
  compound_type/wedge symbol at 64x64
  (`is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` false).
  Checked by `test_p2_12_compound_artifact.cpp` C2 case (1 case / 6,519
  assertions: TU == committed `.obu`; frame-2 trace == G2 `cmp` 17 with 178
  tokens; recon == committed raw; chosen fields) and
  `tools/verify_decode4.ps1 -InterSearchM 64` (18,432 B, 3 frames, 9/9
  planes content-1:1 under ffmpeg 8.0.1 on PATH; libaom-av1 cross-decode
  0 differing). Mask-symbol mutation (tile bytes 216..218): byte 217 bit 4
  -> libdav1d F2 2,343/6,144 differ + libaom rejects frame 2; bytes
  218/216 -> both drop frame 2. l19 now 22/22 cases / 66,829 assertions
  (live filtered `P2-12*` run at this docs pass: 2 cases / 13,038).
- P2-13a (`3c74270`): `encodeSearchedInterObmcFrame` (`forced_inter_driver.cpp:417`)
  is the OBMC motion-mode driver (artifact D). Frame 0 = `encodeFrameChromaQ`
  (CS4 S=32, lumaB 64, q100; same F0 as artifacts A/B); its recon is
  edge-replicated 16 px (`extendBorders16`, `:49`; the 8-px artifacts-A/B
  pad is insufficient for BR MV x=72: 9 px reach, 8-tap 13 px; with 8 px
  the driver read OOB and produced different (72 -> 62) BR decisions and
  luma diffs at x=62..63). Frame 1 source = the two-zone vertical shift
  (`:454-473`: luma rows 0..35 down 4, 36..63 down 8; chroma 0..17 down 2,
  18..31 down 4). `decideInterGrid2x2` with `enableObmc = 1` (`:489`);
  oracle TL NEWMV (0,-36) SIMPLE; TR NEARESTMV (0,-36) SIMPLE; BL NEWMV
  (64,-64) OBMC_CAUSAL drl 0; BR NEWMV (72,-64) OBMC_CAUSAL drl 1
  (`:495-510`); `encodeFrameInterQ` lumaB 32 with `motionModeLevel = 1`
  (`:522-524`); TU = `assembleTwoFrameTUv6` (`:539`; v6 88-bit header,
  is_motion_mode_switchable 1, allow_high_precision_mv 1, SPS warped 0).
  The adapter's OBMC arm (`inter_prediction_adapter.cpp:59-218`) builds the
  decided-leaf `ObmcNbMi` grid, calls the real l17 OBMC prediction
  (`interPrediction` with `motionMode = 1`), and translates the l6 component
  mask (3) to the l17 masks (6/7; `:207-214`) - without the translation
  chroma neighbour precompute was skipped and chroma blended uninitialized
  zeros. New `tests/test_p2_13_obmc_artifact.cpp` (1 case, `:62`): TU ==
  committed `.obu`; 4 leaf decisions (mode, MV, motion_mode, drl,
  overlappable 0/1/1/2) + candidate classes (BL/BR cand 2 SIMPLE / cand 3
  OBMC, fast costs differ); recon == committed raw. Output: artifact D
  `structural_inter_search64_obmc.obu` 272 B (sha256
  16CAA0FA...E838F4) + `inter_search64_obmc_recon.raw` 6,144 B (sha256
  82354F1D...BA9B36); `-InterSearchO 64` 12,288 B / 2 frames / 6/6 planes
  1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B F1 0/6,144; re-run live
  at this docs pass. l19 23/23 cases / 73,290 assertions (+1 case / +6,461;
  live re-run at this docs pass); ctest 20/20 @ 373.26 s (commit-message
  time).
- P2-13b (`2fe6b64`): `encodeSearchedInterWarpedFrame`
  (`forced_inter_driver.cpp:567`) is the warped motion-mode driver (artifact
  D2). Frame 0 = `encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100; same F0 as
  artifacts A/B/D); its recon is edge-replicated 16 px (`extendBorders16`);
  frame 1 source = CS4 rotated 6 degrees about (32,32) (chroma (16,16))
  bilinearly resampled (`rotSample`, `:552`). `decideInterGrid2x2` with
  `enableWarped = 1` (`:638`); oracle TL NEWMV (-14,10) SIMPLE; TR NEWMV
  (-14,-12) WARPED npr 1; BL NEARESTMV (-14,10) WARPED npr 2; BR NEWMV
  (-15,-21) OBMC drl 1 npr 3; overlappable 0/1/1/2 (`:645-662`);
  `encodeFrameInterQ` lumaB 32 with `motionModeLevel = 2` (`:675-677`); TU =
  `assembleTwoFrameTUv6` with v6 89-bit header (is_motion_mode_switchable 1,
  allow_warped_motion 1, hp 1, SPS enable_warped_motion 1; `:683-693`). The
  adapter's WARPED_CAUSAL arm (`inter_prediction_adapter.cpp:59-170`) reads
  `blk->wm[0]` (AFFINE wmmat), re-derives the shear quad with
  `getShearParams`, and calls the real l17 `interPrediction` with
  `motionMode = 2` and the l17 component masks translated from the l6 mask
  (`:163-165`). New
  `tests/test_p2_13b_warped_artifact.cpp` (1 case, `:62`): TU == committed
  `.obu`; 4 leaf decisions (mode, MV, motion_mode, npr, drl, overlappable)
  + WARPED AFFINE model / SIMPLE-twin fast-cost checks; recon == committed
  raw. Output: artifact D2 `structural_inter_search64_warped.obu` 301 B
  (sha256 118EB42B...6263AF) + `inter_search64_warped_recon.raw` 6,144 B
  (sha256 11229C2F...BF4A81); `-InterSearchW 64` 12,288 B / 2 frames / 6/6
  planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B F1 0/6,144; re-run
  live at this docs pass. l19 P2-13 filter 2/2 cases / 12,954 assertions
  (artifact D + D2; live re-run); full l19 25/25 / 81,509; ctest 20/20 @
  373.93 s (commit-message time).
- P2-14a (`b19692f`): `encodeSearchedInterGmFrame`
  (`forced_inter_driver.cpp:724`) + `fillHashBlocks` (`:705`) are the GM +
  GLOBALMV driver (artifact E). Frame 0 = `encodeFrameChromaQ` (CS4-style,
  lumaB 64, q100) over the deterministic 8x8-block hash texture (CS4's
  gradient is translation-degenerate for the GM RANSAC); its recon is
  edge-replicated 16 px. Frame 1 source = the hash source shifted right 4 /
  down 2 luma px (2 / 1 chroma), edge-clamped (`:757-773`); `enableGm = 1`
  and `gmRefY` = frame 0 source (`:790-792`). `decideInterGrid2x2` runs
  `estimateGlobalMotion` once after the b64 ME and before the leaves;
  oracle `gmApplied` 1 / TRANSLATION, `gmEstWmmat` (-262144,-131072,65536,0,
  0,65536), `gmWmmat` (-131072,-262144,65536,0,0,65536), TL GLOBALMV
  (-32,-16) chosen index 2, TR/BL/BR NEARESTMV (-32,-16) chosen index 0
  (`:796-820`); `encodeFrameInterQ` lumaB 32 with `motionModeLevel = 0`;
  header `hp.gmWmtype[1]` / `gmWmmat[1]` (`:847-848`); TU =
  `assembleTwoFrameTUv6` (v6 88-bit base with motion-mode flags 0 + GM LAST
  TRANSLATION). New `tests/test_p2_14a_gm_artifact.cpp` (1 case, `:91`): TU
  == committed `.obu`; GM model + 64 correspondences + refSad 153,960 +
  per-leaf mode/MV/chosen/nc (3/2/2/2) checks; recon == committed 12,288 B
  raw. Output: artifact E `structural_inter_search64_gm.obu` 1,630 B
  (sha256 840E1244...551AC) + `inter_search64_gm_recon.raw` 12,288 B
  (sha256 0062BD88...0D1304; F0 hash keyframe + F1 inter Y/U/V); the first
  2-frame recon raw, because the hash keyframe is not an ecs4 gate fixture.
  `-InterSearchG 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on
  PATH), libaom-av1 12,288 B 0/12,288; re-run live at this docs pass. l19
  P2-14 filter 1/1 / 1,726 assertions (live); full l19 25/25 / 81,509; ctest
  20/20 @ 374.82 s (commit-message time).
- P2-14b (`47a36bb`): `encodeSearchedInterGmRotFrame`
  (`forced_inter_driver.cpp:873`; declared `forced_inter_driver.h:232`) is
  the ROTZOOM GM + shear-quad GLOBALMV driver (artifact E2). Same composition
  as E: frame 0 = `encodeFrameChromaQ` over the hash texture (`fillHashBlocks`
  `:880`), recon edge-replicated 16 px; frame 1 source = the hash source
  rotated 6 degrees about (32,32) bilinearly resampled; `decideInterGrid2x2`
  with `enableGm = 1` (`:942`), `gmRefY` = frame 0 source (`:943`); oracle
  `gmApplied` 1 / ROTZOOM, `gmEstWmmat` == `gmWmmat`
  (-221184,228352,65418,6908,-6908,65418), all four leaves GLOBALMV at
  (-15,15)/(-15,-12)/(12,15)/(12,-12) chosen index 2, nc 3
  (`:948-975`); `encodeFrameInterQ` lumaB 32, `motionModeLevel = 0`
  (`:990-992`); header `hp.gmWmtype[1] = 2` / `hp.gmWmmat[1]` = field model
  (`:1005-1006`; v6 flags 0, SPS warped 0); TU = `assembleTwoFrameTUv6`
  (`:1009`). `inter_prediction_adapter.cpp:59-83` warp arm covers
  WARPED_CAUSAL (2) OR (wmtype > TRANSLATION and mode 15 GLOBALMV), with
  `motionMode` from `block_mi.motion_mode` (`:72`, `:166`) and the shear quad
  re-derived from `ClBlk.wm[0]` by `getShearParams` (`:83`). New
  `tests/test_p2_14b_gm_rot_artifact.cpp` (1 case, `:82`): TU == committed
  `.obu`; ROTZOOM model + 64 correspondences + 91,890 refSad + per-leaf
  mode/MV/chosen/nc + shear-gate luma checks; recon == committed 12,288 B
  raw (F0 hash keyframe Y/U/V + F1 warp-predicted GLOBALMV leaves +
  residuals Y/U/V). Output: artifact E2 `structural_inter_search64_gm_rot.obu`
  1,724 B (sha256 EC6C177E...F4F27C) + `inter_search64_gm_rot_recon.raw`
  12,288 B (sha256 53435F4E...1D585F); `-InterSearchG2 64` 12,288 B / 2
  frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on PATH), libaom-av1 12,288 B
  0/12,288; re-run live at this docs pass. l19 P2-14b filter 1/1 / 1,813
  assertions (live); full l19 26/26 / 83,322; ctest 20/20 @ 375.10 s
  (commit-message time). Still no C ABI/CLI/y4m/IVF and no full RD.
- P2-15a (`51e0ab7`): `encodeSearchedInterIfsFrame`
  (`forced_inter_driver.cpp:1026`; declared `forced_inter_driver.h:261`) is
  the IFS driver (artifact F1). Same CS4 fixture as artifact B: frame 0 =
  `encodeFrameChromaQ` (CS4 S=32, lumaB 64, q100; same F0 as artifacts
  A/B), recon edge-replicated 8 px; frame 1 source = CS4 shifted down 4
  luma / 2 chroma rows; `decideInterGrid2x2` with `enableIfs = 1` (`:1095`),
  oracle TL NEWMV (0,-36) / TR NEARESTMV (0,-36) / BL NEWMV (-18,-32) / BR
  NEWMV (-26,-32) drl 1, chosen 1/0/1/1, all chosen packs 65537
  (EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH), candidate packs 0/65537, 65537, 0/65537,
  131074/65537 (`:1104-1129`); `encodeFrameInterQ` lumaB 32 with
  `motionModeLevel = 0`, `ifsLevel = 1` (`:1141-1145`); header
  `interpolationFilter = 4` (SWITCHABLE), `enableDualFilter = 0`, identity
  GM bits (`:1158-1160`; 11-byte header `30 e0 20 00 00 6d 90 00 00 02 00`);
  TU = `assembleTwoFrameTUv6` (`:1162-1163`). New
  `tests/test_p2_15_ifs_artifact.cpp` (1 case, `:97`): TU == committed
  `.obu`; the 11-byte switchable header present in the TU; decision oracle
  (modes/MVs/DRL/packs/chosen); recon == committed raw. Output: artifact F1
  `structural_inter_search64_ifs.obu` 234 B (sha256 86FAF15F...A6460) +
  `inter_search64_ifs_recon.raw` 12,288 B (sha256 BD54CF5B...1576F7);
  `-InterSearchF 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on
  PATH), libaom-av1 12,288 B 0/12,288; re-run live at this docs pass. l19
  P2-15 filter 1/1 / 292 assertions (live); full l19 27/27 / 83,614; ctest
  20/20 @ 373.93 s (commit-message time). Still no C ABI/CLI/y4m/IVF and no
  full RD.
- P2-15b (`e75d75b`): `encodeSearchedInterIiFrame` (`forced_inter_driver.cpp:1180`;
  declared `forced_inter_driver.h:295`) is the inter-intra driver (artifact
  F2). Frame 0 = CS4 S=32 keyframe walk; frame 1 source = `(CS4 shift + 128 +
  1) >> 1`; `decideInterGrid2x2` with `enableInterintra = 1` (`:1252`), oracle
  TL chosen 3 NEWMV (26,-4) pred (0,0) drl 0 II DC non-wedge refs LAST/INTRA /
  TR chosen 1 NEWMV (36,-6) pred (26,-4) / BL,BR chosen 0 NEARESTMV (26,-4)
  (`kAim` `:1265-1269`); `encodeFrameInterQ` lumaB 32 with `motionModeLevel =
  0`, `ifsLevel = 0`, `interintraLevel = 1` (`:1301`); header
  `enableInterintraCompound = 1`, `interpolationFilter = 0`,
  `enableDualFilter = 0`, hp 1, motion-mode flags 0 (`:1314-1315`; 11-byte V6
  header `30 e0 20 00 00 43 64 00 00 00 80`); TU = `assembleTwoFrameTUv6`.
  `inter_prediction_adapter.cpp:627-653`: the II arm runs after the plain
  single-ref prediction and combines per component mask (32x32 luma, 16x16
  chroma) through `inter::combineInterintra` (`inter_prediction.c:2479-2509`)
  with the top-left `fillTopLeftIntra` predictors (the same
  `intra::buildIntraPredictors` unavailable-edge defaults as l6); only DC is
  emitted. New `tests/test_p2_15b_ii_artifact.cpp` (1 case / 413 assertions,
  `:94`: TU == committed `.obu`, SPS/header byte pins, decision oracle, recon
  == committed raw). Output: artifact F2
  `structural_inter_search64_interintra.obu` 333 B (sha256
  18A08D8EB5466756EFA54012A2B6AEAC9A04507305AA995756A986EF7F520896) +
  `inter_search64_interintra_recon.raw` 12,288 B (sha256
  E2DAA33711FFC93723102208EF298439AE35E2CED7CBA8FB851C0E1AD7DBE2AA);
  `-InterSearchII 64` 12,288 B / 2 frames / 6/6 planes 1:1 (ffmpeg 8.0.1 on
  PATH; re-run live at this docs pass), libaom-av1 12,288 B 0/12,288; l19
  P2-15b filter 1/1 / 413 assertions (live); full l19 28/28 / 84,027 (live;
  was 27/27 / 83,614); ctest 20/20 @ 373.69 s. Still no C ABI/CLI/y4m/IVF
  and no full RD. P2 is closed at `e75d75b`; next is P3 full RD.
- P3-1/P3-2 (`6bbd2f3`/`8ffa80f`, 2026-12-17) touched no l19 source or
  test: the P3 slices are additive cost/distortion surfaces only (no
  switch-over, no searched-driver change, no new artifact). l19_encoder
  stays 28/28 cases / 84,027 assertions; the committed set is 21 `.obu`
  + 10 recon raws, 21 decode gates (9 geometry/color + 12 inter),
  unchanged. Next: P3-2b coeff bits -> P3-3 context generation +
  init_fast_loop -> P3-4 full_loop_core -> P3-5 chooser -> P3-6 TX search
  -> P3-7 config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10
  switch-over + deliberate re-baseline.
- P3-2b/P3-3 (`e65830b`/`ecbf2b6`, 2026-12-17) touched no l19 source or
  test: additive cost/coefficient/context surfaces only (no switch-over, no
  searched-driver change, no new artifact). l19_encoder stays 28/28 cases /
  84,027 assertions (commit-message count; not re-run at this docs pass);
  the committed set is 21 `.obu` + 10 recon raws, 21 decode gates (9
  geometry/color + 12 inter), unchanged. `1caa85a` is docs-only (P3-4
  state/plan: measured spans 58 + 195 + 308 + 166 nb; `FlCtx::fullLoopFn`
  is called at `md_core.cpp:273` / `:308` / `:418` with recording stubs
  today). Next: P3-4 full_loop_core -> P3-5 chooser -> P3-6 TX search ->
  P3-7 config/stats -> P3-8 CFL -> P3-9 partition search -> P3-10
  switch-over + deliberate re-baseline.
- P3-4/P3-5 (`2ef76a3`/`5d2778d`, 2026-12-17) touched no l19 source or
  test: additive full-loop/selector surfaces only (no switch-over, no
  searched-driver change, no new artifact). The drivers still leave
  `FlCtx::fullLoopFn` null (the P2 decision path is unchanged) and no
  artifact emission changed, so the committed set is 21 `.obu` + 10 recon
  raws, 21 decode gates (9 geometry/color + 12 inter), byte-identical.
  l19_encoder stays 28/28 cases / 84,027 assertions (commit-message count;
  not re-run at this docs pass). P3 scope at `5d2778d`: P3-1..P3-5 add no
  l19 code and no artifact; switch-over + deliberate re-baseline is
  P3-10. Next: P3-6 TX search -> P3-7 config/stats -> P3-8 CFL -> P3-9
  partition search -> P3-10 switch-over + deliberate re-baseline.
- P3-6/P3-7a (`27fa48a`/`964107d`, 2026-12-17/18) touched no l19 source or
  test: additive TX-search + real tx-CDF defaults only (no switch-over, no
  searched-driver change, no new artifact). The drivers still leave
  `txsEnabled` 0 and consume none of the bridge's real tx-size /
  txfm-partition rates, and no artifact emission changed, so the committed
  set is 21 `.obu` + 10 recon raws, 21 decode gates (9 geometry/color + 12
  inter), byte-identical. l19_encoder stays 28/28 cases / 84,027 assertions
  (commit-message count; not re-run at this docs pass). P3 scope at
  `964107d`: P3-1..P3-7a add no l19 code and no artifact; switch-over +
  deliberate re-baseline is P3-10. Next: P3-7b config/stats -> P3-8 CFL ->
  P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.
- P3-7b/P3-8a (`fae3c5d`/`7fc81f1`, 2026-12-18) touched no l19 source or
  test: additive config composition/coeff-level + CFL kernels/cost surfaces
  only (no switch-over, no searched-driver change, no new artifact). The
  drivers still leave `FlCtx::fullLoopFn` null / `txsEnabled` 0 and consume
  none of the config/CFL surfaces, so the committed set is 21 `.obu` + 10
  recon raws, 21 decode gates (9 geometry/color + 12 inter), byte-identical.
  l19_encoder stays 28/28 cases / 84,027 assertions (commit-message count;
  not re-run at this docs pass). P3 scope at `7fc81f1`: P3-1..P3-8a add no
  l19 code and no artifact; switch-over + deliberate re-baseline is P3-10.
  Next: P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.
- P3-9a (`66765be`, 2026-12-18) touched no l19 source or test: additive
  partition-search foundations + Section 17 oracle only (no switch-over, no
  searched-driver change, no new artifact). The drivers still leave
  `FlCtx::fullLoopFn` null / `txsEnabled` 0 and consume none of the partition
  surface, so the committed set is 21 `.obu` + 10 recon raws, 21 decode gates
  (9 geometry/color + 12 inter), byte-identical. l19_encoder stays 28/28
  cases / 84,027 assertions (commit-message count; not re-run at this docs
  pass). P3 scope at `66765be`: P3-1..P3-9a add no l19 code and no artifact;
  switch-over + deliberate re-baseline is P3-10. Next: P3-9b partition tree
  -> P3-10 switch-over + deliberate re-baseline.
- P3-10 (`8a5fcc3`, 2026-12-18) is the first P3 slice to touch l19 source
  and artifacts. `src/l19_encoder/forced_inter_driver.cpp` +49/-8 (1,630
  lines / 82,225 B): `srcU/srcStrideU/srcV/srcStrideV` added to the
  `InterDecisionInput` at all ten sites (`:250-255`, `:361-366`, `:485-490`,
  `:637-642`, `:793-798`, `:949-954`, `:1106-1111`, `:1267-1272`,
  `:1446-1451`, `:1528-1533`), because the full loop's chroma residual
  needs the source chroma; the F2 aim table now checks `drl` per leaf and
  expects TL 3 (NEWMV `(26,-4)` pred `(0,0)` drl 0, inter-intra DC), TR 1
  (NEWMV `(36,-6)` pred `(26,-4)` drl 0), BL 1 (NEWMV `(16,-28)` pred
  `(26,-4)` drl 0) and BR 1 (NEWMV `(16,-28)` pred `(16,-28)` drl 1)
  (`:1289-1313`). Artifacts: only artifact F2 changed (`structural_inter_
  search64_interintra.obu` 333 -> 323 B sha256 `5d47245b...36d013ee`;
  `inter_search64_interintra_recon.raw` 12,288 B sha256
  `4b27786b...50120f3d`); F2's BL/BR moved from NEARESTMV `(26,-4)` (fast
  argmin 0) to NEWMV `(16,-28)` drl 0/1 under the full-RD decision, while
  TL/TR and the other 20 artifacts stayed byte-identical. The artifact
  remains decodable because BL/BR are SIMPLE NEWMV on the same fixed
  emission path. Bring-up finding: after the BL/BR move, l19 F2 returned 0
  (tuSize 0); the l6 leaf1 full cost was 20,241,195 vs l19 16,076,735 with
  identical prediction/residual hashes, which exposed the missing tx-org
  init in the l19 drivers (they never run the l6 test-harness init);
  `buildTxOrg()` in l6 `runFullRdStages` fixes it and the l19 F2 leaves
  match dtrace9 cases 25..28. The five l19 artifact tests gain
  `srcU/srcV` + full-cost/chosen assertions (`test_forced_inter_driver
  +12/-2`, `test_p2_12_compound_artifact +18/-3`,
  `test_p2_14a_gm_artifact +7/-3`, `test_p2_14b_gm_rot_artifact +3/-1`,
  `test_p2_15b_ii_artifact +10/-8`): A chosen 0 full cost 96,060,958; C
  chosen 2 full cost 440,606 (fast 274,676); C2 chosen 3 full cost 545,849
  (fast 379,919); E 399,226,140 / 655,998,313 / 492,854,633 / 353,333,054;
  E2 224,202,690 / 362,496,398 / 234,494,541 / 191,234,175; C/C2 chosen
  indexes are unchanged and are not in `dtrace9` (their full-RD costs are
  pinned by the l19 tests, `cmp` 16/17 keep the compiled-SVT fast rows).
  GREEN: l19 28/28 / 84,029 (+2; was 84,027 at `66765be`; live re-run at
  docs pass: 28/28 / 84,029); 21/21 decode gates exit 0 content 1:1 under
  ffmpeg 8.0.1 (re-run live at docs pass, including `-InterSearchII 64`
  323 B / 12,288 B / 6/6 planes); F2 libaom-av1 12,288 B decoded, 0 /
  12,288 differing (commit-message measured; not re-run). Scope at
  `8a5fcc3`: l19 drivers switch to full-RD costs/decisions and F2 only
  moves; the emitter still writes its fixed skip=0 / DCT_DCT /
  TX_64X64-or-TX_32X32 syntax (P4-3). Next: P3-9b partition tree; P4-3
  consumes the carried skip/TX/EOB/coeff surface.
- P3-9b (`016b5d7`, 2026-12-18) touched no l19 source or test: recursive
  partition tree + Section 18 oracle only (no searched-driver change, no
  artifact move). The drivers still leave `FlCtx::fullLoopFn` null /
  `txsEnabled` 0 and consume none of the partition surface; the committed
  set stays 21 `.obu` + 10 recon raws, 21 decode gates (9 geometry/color +
  12 inter), byte-identical vs `8a5fcc3`. l19_encoder stays 28/28 cases /
  84,029 assertions (commit-message count; not re-run at this docs pass).
  P3 close at `016b5d7`: P3-9b is the last P3 slice; the P3 partition-search
  arm is closed; P4-3 consumes the P3-10 full-RD block surface + the P3-9b
  tree; P4-8 needs the driver chain behind a C ABI with the PartCallbacks
  walls bound to real l6/l19 implementations. Next: P4-1/P4-8.
- The two forced streams are checked by three-way identity tests
  (generator gate line == port-composed == committed file;
  `test_forced_inter_driver.cpp`, `test_bitstream.cpp`); artifact A
  (`encodeSearchedInterFrame`) is checked by driver TU == committed file
  == direct searched walk, driver trace == G2 `dtrace` case-0 row tokens,
  and frame-1 recon == committed raw (`test_forced_inter_driver.cpp`);
  artifact B (`encodeSearchedInterGrid2x2Frame`) is checked by driver TU
  == committed file == direct walk, four leaf decisions == `dtrace2`
  chosen fields, and frame-1 recon == committed raw
  (`test_forced_inter_driver.cpp`); l19 20/20 cases, 53,791 assertions at
  P2-11b (19/19, 47,123 at P2-10b; 18/18, 40,536 at a4c6; commit-message
  counts - this docs pass re-ran the decode gates live, not the test
  suite). All four decode gates: `tools/verify_decode4.ps1 -Inter 64` /
  `-Inter2 64` / `-InterSearch 64` / `-InterSearch2 64` (12,288 B each;
  F0 vs ecs432/ecs416 recon, F1 vs inter64/inter2x2/search64/search64_g32
  recon; 6/6 planes content-1:1 under ffmpeg 8.0.1 on PATH at `36d760e` -
  the ffmpeg version correction in the l8 section applies).
- Scope limit: the M1 artifacts are forced decisions only (LAST,
  NEARESTMV, MV=(0,0), EIGHTTAP_REGULAR, skip=0); P2-10b adds the searched
  single 64x64 leaf (artifact A: NEWMV mv (4,-32) with
  allow_high_precision_mv 1, empty AMVP stack -> no DRL symbols, NEARESTMV
  + NEWMV only); P2-11b adds the searched 2x2-of-32x32 grid (artifact B:
  TL NEWMV (0,-36); TR NEARESTMV (0,-36); BL NEWMV (-18,-32) pred (0,-36);
  BR NEWMV (-26,-32) pred (-18,-32) drl 1; neighbour-derived AMVP/DRL/
  mode_ctx/ref contexts, single-ref LAST 4:2:0 only; TR NEARESTMV MV
  neighbour-derived, no MV syntax). Still no C ABI/CLI/y4m/IVF and no full
  RD; next is P2-12 artifact C (multi-reference + compound: 3-frame
  stream, ref_frame_idx/refresh_frame_flags/reference_mode, l7 compound
  writers/CDFs, multi-ref injection + reference pruning, compound average
  + masked wedge/diffwtd); a4d (16x16 leaves / more luma tx types) stays
  deferred.
- Scope at P2-12b (2026-12-17): the multi-reference + compound cell landed;
  artifact C is a 3-frame 64x64 4:2:0 q100 stream (single 64x64 leaf per
  inter frame; TX_64X64 luma + TX_32X32 chroma; 8-bit only), and its
  decoded block is COMPOUND_AVERAGE (group 0) - the DIFFWTD candidates are
  injected, mask-picked and fast-costed but lose on the average-of-recons
  fixture, so the group-1 emission/masked prediction is pinned by l7
  writers + G2 `cmp` rows + the trace, not by a decoded block (a decoded
  masked block needs a 32x32 leaf or 8x8 cell: P2-12d). Reference-border
  contract unchanged (caller extends reference planes by at least the
  MV/subpel reach; 8 px suffices here, verified by the decode gate). Still
  no C ABI/CLI/y4m/IVF and no full RD; the next slices are P2-12c
  (UNIDIR_COMP_REFS 2 -> 4 + re-baseline ~567 G2 rows + a
  `pick_interinter_mask` G2 row), P2-12d (decoded masked-compound
  artifact), P2-13 artifact D (OBMC + warped motion), P2-14 artifact E
  (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16 close.

- Scope at P2-12d/P2-12c2 (2026-12-17): artifact C2 adds the decoded
  group-1 block; the group-1 symbols exercised are `comp_group_idx` +
  diffwtd mask literal at 64x64 only (no compound_type/wedge_idx/wedge_sign:
  wedge is not signalable at 64x64; those stay covered by the l7 writer
  tests and G2 `cmp` 12-15). P2-12c2's compiled-SVT mask oracle covers the
  DIFFWTD arm at 64x64/32x32/8x8/16x16/32x8; the WEDGE arm stays
  unextracted (named blocker). Reference-border contract unchanged (8 px);
 8-bit 4:2:0 only; no C ABI/CLI/y4m/IVF and no full RD. FLAGGED
 pre-existing defect, NOT fixed at `556f43b`: l18 `cdfavg.h:62`
  `UNIDIR_COMP_REFS = 9` (and `:165` `[3][8][3]`) vs reference 4 /
  `[3][3][3]`; l18 is coverage-only so no artifact was affected. RESOLVED in
  P2-12e `092d933` (9 -> 4 at `:62`, `:166` `[3][3][3]`; `test_encdec.cpp`
  dimension pin; l18 151/151 / 1,411,203; ctest 20/20 @ 376.90 s). Next:
  P2-13 artifact D (OBMC + warped motion), P2-14 artifact E (GM + GLOBALMV),
  P2-15 artifact F (inter-intra + IFS), P2-16 close.

- Scope at P2-13a (2026-12-17): artifact D decodes OBMC only -
  single-reference LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound; the
  OBMC fast-cost prediction is the luma precompute path (`mdsDoChroma 0`)
  while emission uses the full mask; the reference-border contract for this
  cell is 16 px (8 px would read OOB). WARPED (P2-13b) NOT landed: l8
  header/SPS primitives are in and pinned (SPS enable_warped_motion bit 55;
  89-bit / 12-byte allow=1 header), `InterDecisionInput.enableWarped` only
  sets the frame-header allow_warped_motion flag, and the warped candidate
  injection (wmEnabled/wmUseForMvp controls, initWmSamples/wmParamsBridge/
  wmMotionRefinement), 3-way motion_mode_cdf emission, warped prediction and
  a warped artifact/decode gate are NOT wired; with enableWarped = 1 the
  decision still chooses SIMPLE/OBMC only. l5/l7/l17 source untouched by
  P2-13a. Still no C ABI/CLI/y4m/IVF and no full RD; the committed set is
  16 `.obu` (9 keyframe geometry/color + 7 inter) + 5 recon raws, 16 decode
  gates (9 geometry/color + 7 inter). Next: P2-13b warped motion, P2-14
  artifact E (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16
  close.

- Scope at P2-13b (2026-12-17): artifact D2 decodes WARPED + OBMC with
  single-reference LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound; TR
  (npr 1) and BL/BR (npr 2/3) carry the reference np=1 `find_affine_int`
  regularization; wm projection parameters are the decided ones carried on
  `ClBlk` (decoder re-derives the same model from decoded neighbour MVs:
  verified 1:1). The 64x64 single-leaf cell (`decideInterBlock64`, artifact
  A) has no neighbours -> WARPED not injected there (ov 0). The emitter's
  `writeMotionMode` `gm_type_rf0` is hardcoded identity
  (`inter_emission.cpp:547`), so combined warped + non-identity GM is not
  exercised by D2 or E. l5/l7/l8/l16/l17 source untouched by P2-13b. Still
  no C ABI/CLI/y4m/IVF and no full RD; the committed set after P2-13b is
  17 `.obu` + 6 recon raws, 17 decode gates (9 geometry/color + 8 inter).
  Next: P2-14a artifact E.

- Scope at P2-14a (2026-12-17): artifact E decodes GM + GLOBALMV with
  gm_level 4 / MV_8x8 correspondence only (CORNERS needs the unported fast9
  detector; other MV_* levels not wired); single 64x64 cell, single-ref
  LAST, 8-bit 4:2:0, non-compound, motion-mode header flags off; GLOBALMV is
  chosen at TL only (once a neighbour carries the global MV, NEARESTMV at
  that MV dominates GLOBALMV on the zeromv symbol); GLOBALMV with a
  nontranslational (ROTZOOM/AFFINE) model goes through the new shear gate in
  `predictInjected` (`inter_decision.cpp:879-884`) but is not exercised by
  artifact E (translation fixture; ROTZOOM/AFFINE GLOBALMV decode remains
  P2-14b); the 12,288 B raw is the first 2-frame recon raw (F0 hash keyframe
  + F1 inter); the hash keyframe tile is large (key OBU payload 906 B; TU
  1,630 B); the GM estimator lives in l6 (not l5) because it consumes l17
  ransac/warpError/gmGetParamsCost. l7/l16/l17/l18 source untouched by
  P2-14a. Still no C ABI/CLI/y4m/IVF and no full RD; the committed set is
  18 `.obu` (9 keyframe geometry/color + 9 inter) + 7 recon raws, 18 decode
  gates (9 geometry/color + 9 inter). Next: P2-14b (ROTZOOM/AFFINE GLOBALMV
  prediction + decode; GLOBAL_GLOBALMV/compound), P2-15 artifact F
  (inter-intra + IFS; may carry wedge-mask extraction/G2 row), P2-16 close.

- Scope at P2-14b (2026-12-17): artifact E2 decodes ROTZOOM GM + shear-quad
  GLOBALMV (the first non-translation model end to end). ROTZOOM is the only
  non-translation model exercised; AFFINE and the gm_level 5 / CORNERS / fast9
  correspondence modes are not wired. GLOBALMV + ROTZOOM only;
  GLOBAL_GLOBALMV / compound / inter-intra stay for later slices. Single-ref
  LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR (IFS off), 64x64 q100, one tile; frame 1
  source = the hash source rotated 6 degrees about (32,32) bilinearly
  resampled. The P2-14a `gm_type_rf0 = IDENTITY` limitation stands:
  `writeMotionMode` still passes identity (`inter_emission.cpp:547`), E2 has
  motion-mode switchable 0 so the symbol is never written, and combined
  warped/GLOBALMV + motion-mode cells remain unexercised. The E2 GM header is
  V6-only through `InterFrameHeaderParams.gmWmtype`/`gmWmmat`; v3/v4/v5
  unchanged. l5/l7/l16/l18 source untouched by P2-14b (l17
  `l17_inter_cost.cpp` and l19 driver/adapter changed; l8 `bitstream.cpp`
  scrub). Still no C ABI/CLI/y4m/IVF and no full RD; the committed set is 19
  `.obu` (9 keyframe geometry/color + 10 inter) + 8 recon raws, 19 decode
  gates (9 geometry/color + 10 inter). Next: P2-15 artifact F (inter-intra +
  IFS; may carry wedge-mask extraction/G2 row), P2-16 close.

- Scope at P2-15a (2026-12-17): artifact F1 decodes IFS at MDS0 on the
  searched 2x2-of-32x32 grid with single-reference LAST, 8-bit 4:2:0, one
  filter symbol per leaf (`enable_dual_filter = 0`; single-direction sets
  only), frame-header `interpolation_filter` = SWITCHABLE (4), no GM, no
  motion-mode flags, `enable_interintra_compound = 0`; the 9-set
  dual-filter arm is implemented in l17 but remains unexercised by any
  artifact and the G2 rows keep dual off. The frame-header
  `interpolationFilter` is plumbed as a value; only 0 (pre-P2-15 cells) and
  4 (F1) are emitted. The dtrace7 IFS rate uses the real
  `switchable_interp_fac_bits` table (captured before the 777 sentinel,
  restored for the rows). P2-15b (inter-intra) NOT landed: inter-intra is
  not signalable on a 64x64 leaf - reference
  `svt_aom_is_interintra_allowed` (`entropy_coding.c:4923-4928`) requires
  `bsize >= BLOCK_8X8 && bsize <= BLOCK_32X32` (`mode_decision.h:142-147`;
  ported twin `isInterIntraAllowedBsize` at
  `src/l16_rdo/rate_est.cpp:1033-1035`), `getIiMask(BLOCK_64X64, 0) ==
  nullptr` (`src/l17_inter/tests/test_enc_prediction.cpp:1189`), and
  `intrapred_buf` is 32*32 per mode (`md_process.c:366`). F2 must be a
  top-left 32x32 leaf. `is_interintra_wedge_used(BLOCK_32X32)` is true
  (`wedge_params_lookup[BLOCK_32X32].bits = 4`, `inter_prediction.c:2011`),
  so a non-wedge 32x32 inter-intra block still emits the `wedge_interintra`
  flag (value 0); the wedge-arm G2 row and wedge mask family remain named
  gaps. l5/l7/l16/l17/l18 source untouched by P2-15a (l6 + l8 + l19 +
  tools/verify script changed). Still no C ABI/CLI/y4m/IVF and no full RD;
  the committed set is 20 `.obu` (9 keyframe geometry/color + 11 inter) + 9
  recon raws, 20 decode gates (9 geometry/color + 11 inter). Next: P2-15b
  inter-intra (top-left 32x32 leaf; l7 3 default CDFs + `writeInterIntraBlock`,
  l6 ii injection/prediction/`intrapredBuf` 128/emission, l19
  `combineInterintra`, `dtrace8`, artifact
  `structural_inter_search64_interintra.obu`, `-InterSearchII 64`), P2-16
  close.

- Scope at P2-15b and P2 close (2026-12-17): artifact F2 decodes inter-intra
  on the top-left 32x32 leaf (NEWMV (26,-4), is_interintra_used 1,
  interintra_mode DC 0, non-wedge, refs LAST/INTRA; TR NEWMV (36,-6); BL/BR
  NEARESTMV (26,-4)), SPS `enable_interintra_compound = 1`, regular filter,
  hp 1, motion-mode flags 0; `interintra_cdf` + `wedge_interintra` flag 0;
  the other three leaves have no II candidates. The wedge mask family +
  wedge-arm G2 row, AFFINE GLOBALMV, gm_level 5/CORNERS/fast9, dual-filter
  IFS 9-set, hbd, TR/BL/BR II, multi-tile, lossless cells, >16-px edge
  extension, `performMdReferencePruning` and combined WARPED + non-identity
  GM stay named gaps. l5/l8/l16/l17/l18 source untouched by P2-15b (l6 + l7
  + l19 + goldens + generator + script; 27 files). The committed set is 21
  `.obu` + 10 recon raws, 21 decode gates (9 geometry/color + 12 inter).
  P2 close measurements (`cd0e086` .. `e75d75b`, 56 commits): `src/` added
  26,227 / deleted 228 lines across 119 files; non-test 12,370 / 199 across
  61 files (l6_pipeline 4,601, l16_rdo 2,620, l19_encoder 2,214, l5_motion
  1,239, l17_inter 1,096, l8_bitstream 304, l7_entropy 294, l18_picmgmt 2);
  tests 13,857 / 29 across 58 files; `expected_rdo` 371,537 -> 665,380 B /
  5,111 -> 6,586 lines; design estimate ~4,100 nb reference port (band
  4,000-4,400) vs measured non-test added 12,370 lines (different measures;
  no ledger move claimed). P2-16 close is the Lead's close record + roadmap
  update (`docs/p2_close_2026-12-17.md`). Still no C ABI/CLI/y4m/IVF and no
  full RD. Next: P3 full RD.

 P4-8/P4-11 (2026-12-18) touched no l19 source or test. The P4-8 C ABI
 session (`src/l20_api/av1_gpu_enc.cpp`) sits on the l6 keyframe walks
 (`pipeline::encodeFrameChromaQ` for 4:2:0, `pipeline::encodeFrameAuto64x64Q`
 for mono) and `bitstream::assembleStream`, not on the l19 searched inter
 drivers; the l19 driver tests stay 28/28 / 84,029 (P3-10 count; not re-run
 at this docs pass). P4-11 drives `av1_gpu_cli` from the matrix Section B.
 Still no inter in the CLI, no multi-frame, no tiles, no lossless, no HBD.

 P4-3b slice 2 (`03c417d`, 2026-12-18 06:57:22 -0500) changes
 `encodeSearchedInterGrid2x2Frame` (`forced_inter_driver.cpp:308`) to carry
 the full-RD winner state: it heap-allocates
 `std::vector<pipeline::InterCarriedState> gridCarried(4)` (`:379-383`) and
 passes it to `pipeline::decideInterGrid2x2` (`:382`), so recon/quant/dq
 outlive the local `DecisionState`; `pipeline::encodeFrameInterQ` runs with
 `searchedGrid` + `searchedAllowHighPrecisionMv = 1` (`:413-415`) and emits
 the carried `TX_MODE_SELECT` stream; `assembleTwoFrameTUv4(tu, keyTile,
 w0.pos, interTile, w1.pos, 64, 1)` sets `tx_mode_select` (`:421-423`). The
 `dtrace2` decision oracle rows are unchanged. `test_forced_inter_driver.cpp`
 artifact-B case (`:410`) heap-allocates the same carrier (`:511-514`), runs
 the direct walk (`:556-558`), asserts driver TU == direct TU (`:561-565`) ==
 committed artifact (`:589-592`) and F1 recon == committed raw (`:594-597`);
 `P4B_DUMP_B_RAW` dumps a fresh raw (`:575-587`). Re-baseline: B
 `structural_inter_search64_g32.obu` 236 B sha `EFB41736...4F4046` -> 209 B
 sha `54E66FE7...A9ACB26`, raw sha `E5505760...F508FC` -> `30ABD04D...561DD7`;
 28 other `.obu` + 16 other raws unchanged. l19 28/28 / 83,975 (was 28 /
 84,029; -54 = shorter B byte/raw compare loops; commit-message/Lead/AGENTS
 - not re-confirmed from a `03c417d` exe: the worktree exe rebuilt at 07:00:29
 from concurrent D/D2 WIP reports 28/28 / 83,888; see the docs-pass block at
 the end). Handoff: D/D2/E/E2/F1/F2 (heap carrier, `txModeSelect = 1`,
 `assembleTwoFrameTUv6(..., hp)`; each own re-baseline) -> C/C2 -> A TX_64X64
 layout; the MD-predictor finding needs its own slice. Still no C ABI/CLI/y4m/
 IVF for inter and no full RD.

 P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500) wires the carried-state
 stream for the six remaining 2x2-grid drivers with no new emission code:
 each of `encodeSearchedInterObmcFrame` (D, `:431`),
 `encodeSearchedInterWarpedFrame` (D2, `:589`), `encodeSearchedInterGmFrame`
 (E, `:754`), `encodeSearchedInterGmRotFrame` (E2, `:912`),
 `encodeSearchedInterIfsFrame` (F1, `:1074`), `encodeSearchedInterIiFrame`
 (F2, `:1237`) now heap-allocates `std::vector<pipeline::InterCarriedState>
 gridCarried(4)` (D `:511-512`, D2 `:667-668`, E `:830-831`, E2 `:991-992`,
 F1 `:1151-1152`, F2 `:1317-1318`), passes `gridCarried.data()` to
 `pipeline::decideInterGrid2x2`, sets `hp.txModeSelect = 1` (D `:559`, D2
 `:720`, E `:885`, E2 `:1052`, F1 `:1217`, F2 `:1383`) and assembles through
 the existing `assembleTwoFrameTUv6(..., hp, 64)` (D `:562`, D2 `:723`, E
 `:890`, E2 `:1057`, F1 `:1220`, F2 `:1386`); the B driver `:308`/`:381-382`/
 `:422` is unchanged. Carried state exercised: D leaves 2/3 txDepth 1, 0/1
 skip=1; D2 0/3 txDepth 1 + OBMC leaf3, 1/2 skip=1; E all four txDepth 1 (TL
 GLOBALMV TRANSLATION + 3 NEARESTMV); E2 all four GLOBALMV ROTZOOM (warp
 predictor from carried `blk.wm[0]`), all txDepth 1; F1 leaf3 txDepth 1,
 leaf2 txDepth 0, leaves 0/1 skip=1; F2 leaf0 txDepth 0, leaf1 skip=1
 txDepth 1, leaf2 txDepth 0, leaf3 txDepth 1. Rebuild recon = emitter
 prediction over the carried leaf grid + inverse transforms of the carried
 dq; decoded F1 == emitted raw 0 differing on libdav1d and libaom
 (byte-identical, 12,288 B); all six fresh streams decoded 12,288 B
 immediately. Tests (+64 added / -20 deleted nb; 4 files): D/D2 artifact
 tests gain `dumpIfEnv` (`P2_DUMP_OBMC`/`_RAW`, `P2_DUMP_WARPED`/`_RAW`) and
 compare a built 6,144 B raw vector (assertion count unchanged; oracle
 assertions untouched); F1/F2 pin the new 11-byte V6 header bytes (F1
 `...6d 90 00 00 0a 00` at `test_p2_15_ifs_artifact.cpp:137-139`; F2 `...43
 64 00 00 02 80`). RED: E `REQUIRE( 962 == 1630 )`, E2 `REQUIRE( 1165 ==
 1724 )`, F1 `REQUIRE( 209 == 234 )`, F2 `REQUIRE( 307 == 323 )`; D/D2
 same-size pin (225 vs 272, 261 vs 301). M1 (D `hp.txModeSelect = 0`): header
 byte 178 0x02 -> 0x00; D test fails
 `CHECK( (unsigned)tu[i] == (unsigned)artifact[i] )` at
 `test_p2_13_obmc_artifact.cpp:116` values `CHECK( 0 == 2 )` (1 failed /
 6,414; oracle assertions pass); mutated stream decodes (libdav1d exit 0,
 12,288 B) but F1 differs 2,422/6,144 vs committed OBMC raw; reverted.
 Re-baseline (12 golden files): obmc 272 -> 225 B sha `477738F3...87CF74B`;
 warped 301 -> 261 B sha `DE381FFA...AFE8BF`; gm 1,630 -> 962 B sha
 `05F29FE3...061129`; gm_rot 1,724 -> 1,165 B sha `93282BCB...0D50B2`; ifs
 234 -> 209 B sha `4221EFCC...A76CA`; interintra 323 -> 307 B sha
 `DCE37900...2ECFFE`; raws: obmc `82354F1D...` -> `AC5561A2...`, warped
 `11229C2F...` -> `FCCACEE3...`, gm `0062BD88...` -> `6B672D56...`, gm_rot
 `53435F4E...` -> `6CD67F52...`, ifs `BD54CF5B...` -> `C561C2ED...`,
 interintra `4B27786B...` -> `8AC78D68...` (full 64-hex in the l8 note above
 / README slice 3 ledger). 23 other `.obu` + 11 other raws, 9 keyframes,
 forced `structural_inter_64*`, A/B/C/C2 unchanged; six goldens diff 0;
 dtrace2..9 unmoved (E oracle fullCost pins pass); matrix doc 13,960 B sha
 `412BD12C...`; matrix PASS 39. l19 28/28 / 82,620 (was 28 / 83,975 at
 `03c417d`; -1,355 = shorter TU byte loops D -47, D2 -40, E -668, E2 -559,
 F1 -25, F2 -16; D/D2 test edits alone 83,975 -> 83,888, then E/E2/F1/F2
 -1,268; same 28 cases, no new case - the Lead's "(+2 oracle?)" is answered
 NO); full ctest 21/21 @ 379.31 s; verify_decode4 -InterSearchO/W/G/G2/F/II
 64 all exit 0 CONTENT 1:1; +35 non-test src nb (forced_inter_driver.cpp;
 -6 deleted); cumulative P4 3,478 nb. The P2-13a..P2-15b bullets above keep
 the P2 sizes/shas as history (D 272 B, D2 301 B, E 1,630 B, E2 1,724 B, F1
 234 B, F2 323 B); current values are the ledger above. Next: A + C/C2
 single-leaf carried slice (in flight): A and C frame 1 share the single
 64x64 leaf (NEWMV (4,-32), shared `inter_search64_recon.raw`); C/C2 frame 2
 is a single 64x64 compound leaf; TX_64X64 carried quant in the compact
 32x32 token domain (`fwdTxfm2d64x64N2` + `handleTransform64x64N2N4` repack,
 `scan32x32`, dq 32x32 raster -> expand dq 32x32 to 64-stride +
 `invTxfm2dAdd64x64`, emit quant via `scan32x32` +
 `writeBlockCoeffs(TX_64X64)`) -> MD-predictor slice -> P4-4/P4-6 ->
 P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

 P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500) adds carried-state
 emission for the single-leaf artifacts A (`encodeSearchedInterFrame`
 `forced_inter_driver.cpp:194`), C (`encodeSearchedInterCompoundFrame`
 `:1668`), C2 (`encodeSearchedInterMaskedFrame` `:1676`), sharing
 `encodeSearchedInter3Frame` `:1444`: A heap-allocates
 `std::vector<pipeline::InterCarriedState> gridCarried(1)` `:270-271` and
 calls `decideInterBlock64(in, &blk, &tr, gridCarried.data())` `:271`;
 C/C2 allocate `gridCarried(2)` `:1516`, frame 1 `decideInterBlock64` `:1518`,
 frame 2 `decideInterCompoundBlock64` `:1609`; `fillMultiRefPlan` `:1403`
 copies the carried quant/dq pointers, eob y/u/v, skip, txDepth into the
 multi-ref plan (`:1425-1438`); A assembles with
 `assembleTwoFrameTUv4(..., 64, 1)` `:298`; C/C2 set
 `h1.txModeSelect = 1` `:1646`, `h2.txModeSelect = 1` `:1654` and assemble
 with `assembleThreeFrameTUv5` `:1658`. Carried state: A/C frame 1 NEWMV
 mv(4,-32) pred (0,0) drl 0 LAST, skip=0, txDepth=0, eob y/u/v 466/56/1,
 cntNz 466; C frame 2 skip=1, txDepth=0, eob 0/0/0 (cand 2 average, full
 440,606); C2 frame 2 skip=1, txDepth=0, eob 0/0/0 (cand 3 comp_group_idx 1
 COMPOUND_DIFFWTD mask_type 0, full 545,849 / fast 379,919 unchanged); C/C2
 frame-2 decisions unchanged. FINDING: old fixed-chain raw was NOT the
 full-RD winner's recon; new A/C F1 raw (decode-side recon) differs old in
 1,999/6,144 bytes; fresh streams decode 12,288 B (A/C F1) / 18,432 B
 (C/C2) on libdav1d and libaom identical, 0 differing vs rebuilt raw; C/C2
 F1 == A F1 0 diffs; x=0 prediction parity holds; slice-2 right-column +/-1
 MD-predictor finding stands separately (task-69 / P4-3c). Tests: A test
 carries the decision, dumps `P4B_DUMP_A` `:255` / `P4B_DUMP_A_RAW` `:409`,
 `gridCarried(1)` `:313-314`; C test direct-walk frame-1 carries
 `gridCarried(1)` `:233-234`; C/C2 tests gain `P2_DUMP_C`/`C_RAW`
 `:143-144` and `P2_DUMP_C2`/`C2_RAW` `:416-417` (+67 added / -3 deleted nb
 across 2 files: `test_forced_inter_driver.cpp` +32/-2,
 `test_p2_12_compound_artifact.cpp` +35/-1). RED: A
 `REQUIRE( 194 == 201 )`, C `REQUIRE( 211 == 218 )`, C2 `REQUIRE( 212 ==
 219 )`; first rebaseline C 12 failed (6 lumaFastDist + 6 fastCost), C2 18
 failed (6 lumaFastDist + 3 mv 262144 vs 262152 + 6 fastCost + 3
 fastLumaRate 8193->10149, 9785->11741, 4513->6469); M1 (A
 `assembleTwoFrameTUv4(..., 64, 0)`): keeps 194 B, flips header byte 178
 0x02 -> 0x00; `test_forced_inter_driver.cpp:268` `CHECK( 0 == 2 )` and
 `:395` `CHECK( 2 == 0 )` (2 failed / 6,574); mutated stream decodes
 (libdav1d exit 0, 12,288 B) but F1 differs 4,446/6,144; reverted. Ledger
 (6 goldens): A 201 -> 194 B `32FA4A99...A15D7E8`; C 218 -> 211 B
 `9C2EE299...BE7859E`; C2 219 -> 212 B `9A80DB6A...6FEC39C2`; raws A/C
 `B3101849...B8A3D70E`, C `B63A201D...6D225766`, C2 `A663B7F4...34D5AC8`
 (full 64-hex in the l8 note above / README slice 4 ledger); 26 other
 `.obu` + 14 other raws unchanged; six goldens diff 0 with rdo 672,983 B /
 6,615 lines sha `CC0AE101...FB57E6` (rows 6518/6551); dtrace2..9 unmoved;
 matrix doc 68 / 58 / 13,960 B sha `377D4ED3...DBDE4`; matrix PASS 39.
 GREEN: l19 28/28 / 82,592 (was 28 / 82,620 at `68a919d`; -28 = A -14
 [artifact and re-assembly TU loops 201->194 twice], C -7, C2 -7; same 28
 cases); l6/l7/l8/cli unchanged; full ctest 21/21 @ 382.52 s;
 verify_decode4 -InterSearch 64 / -InterSearchC 64 / -InterSearchM 64 /
 -InterSearch2 64 all exit 0 CONTENT 1:1; libaom null decode exit 0 every
 row; GATE 920,805 B diff 0; golden_rdo == expected_rdo sha equal. NB:
 non-test src +187 added / -51 deleted nb (net +136; pipeline.cpp +131,
 forced_inter_driver.cpp +27, inter_emission.h +18, inter_emission.cpp +6,
 inter_decision.h +3, inter_decision.cpp +2; deleted: pipeline.cpp 35,
 forced_inter_driver.cpp 5, inter_emission.cpp 6, inter_emission.h 2,
 inter_decision.cpp 2, inter_decision.h 1); main_rdo.c 15 changed lines
 (net 0); cumulative P4 non-test src added 3,478 + 187 = 3,665 nb. The P2
 A/C/C2 bullets above keep their P2 sizes/shas as history (A 201 B, C
 218 B, C2 219 B); current values are the ledger above. A + C/C2 completed
 here; remaining P4-3b: MD-predictor parity (task-69 / P4-3c in flight),
 txDepth-2 chains, rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/
 P4-10/P4-12 -> P5 -> P6 -> P7.

 P4-3c (`6f7fde0`, 2026-12-18) closes the P3/P4 full-RD recon parity gap for
 all ten searched artifacts (task-69): the prediction path was already
 decoder-conformant, but `cb.recon` carried stale/incomplete recon after the
 full loop. The fix lives in l6 `md_core.cpp` (+49/-1 nb; see the l6 note
 above: `invTransformReconWrapper:3919` TX_64X64 compacted-dq expansion,
 `updateTxCandBf:4597` chosen-depth recon copy, `fullLoopCore:5448`
 skip/skip_mode-adoption pred reset). l19 driver/tests: two oracle additions
 in `test_forced_inter_driver.cpp` (+67/-2 nb; file 596 -> 661 nb, 628 -> 695
 lines, 28,279 -> 31,271 B): A pinned chosenCost `:340` refreshed to
 90,703,390; A 64x64 TX_64X64 recon oracle `:426-449` (+3 checks, RED
 chosenCost `CHECK(96060958 == 90703390)` + lumaDiff 1,610, GREEN 0); B
 12-check oracle `:662-692` (each leaf `gridCarried[li].reconY/U/V` ==
 direct-walk decode-side raw; RED 6,626 asserts / 3 failed - leaf1 lumaDiff
 512, uDiff 192; leaf3 lumaDiff 555; GREEN 0/0). MUTATIONS killed: M1 drop
 depth recon copy -> B lumaDiff `CHECK(555 == 0)` li3; M2 drop skip reset ->
 B lumaDiff `CHECK(192 == 0)`, uDiff `CHECK(192 == 0)` li1; M3 drop 64x64
 expansion -> A lumaDiff `CHECK(1610 == 0)`, chosenCost `CHECK(96060958 ==
 90703390)`. RE-BASELINE: dtrace9 Section 19 21 rows changed, net 0 lines
 (row 6,587 case 0 A: Y `33a7bc95...` -> `0e64a5af...`, fullDist 722,080 ->
 680,224, fullCost 96,060,958 -> 90,703,390, cand fullCosts 396,358,941 ->
 366,837,406 and 96,060,958 -> 90,703,390; plus 20 recon-hash rows B leaf1
 Y/U, B leaf3 Y, D 6-8, D2 9/10/12, E 13-16, E2 17-20, F1 22/24, F2 26/28;
 unchanged rows 1/3/5/11/21/23/25/27); expected_rdo 6,615 lines / 672,983 B
 sha `CC0AE101...FB57E6` -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`;
 golden_rdo reproduces byte-identically; all 29 dtrace9 recon digests now
 equal the committed decode-side raw region hashes. Artifacts/raws: all 29
 `.obu` + 17 raws byte-identical to `63f6f4f`; dtrace2..8 and cmp 16/17
 unchanged; GATE 920,805/442 sha `8F022E82...` and other 4 goldens diff 0;
 matrix doc 68 / 58 / 13,960 B sha `377D4ED3...` byte-identical; matrix PASS
 39; ten decode gates exit 0 CONTENT 1:1. GREEN: l19 28/28 / 82,607 (+15
 oracle asserts; was 82,592; same 28 cases); l6 432/432 / 571,836 (counts
 unchanged); ctest 21/21 @ 378.57 s; +49 non-test src nb (cumulative P4
 3,665 + 49 = 3,714 nb); tests +67/-2 nb; main_rdo.c 21 changed lines net 0;
 expected_rdo 21 changed lines. Old dtrace9 case-0 values (96,060,958 /
 722,080 / `33a7bc95...`) and old expected_rdo sha `CC0AE101...FB57E6` in
 the P2/P3/P4-3b notes stay as history. Pre-existing ungated observation
 (unchanged, observation only, for the generator owner): standalone
 `golden_mdcore` stdout (binary from 2026-11-15, deterministic) differs from
 `expected_mdcore.txt` in 20 "una" pool-index rows (39,543,540 vs
 441,492,212); replay test checks only prc/nic0/mbd/essc and passes 432/432.
 DEVIATIONS: 64x64 compacted-dq expansion in the l6 8-bit wrapper only (HBD
 TX_64X64 unchanged, 10-bit unwired); port `cb.recon` for skip-adopted
 blocks is the decode-side pred; spatial-SSE cost move confined to the
 TX_64X64 leaf and no decision/rate/artifact byte moved. Handoff: P4-6 F0
 (4-frame all-intra session loop + slot table + RPS header + multi-frame
 stream/CLI, in flight; task-72) -> F1 low-delay P -> P4-4 multi-tile ->
 P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
 P4-6 F0 (`8e85786`, 2026-12-18) lands the first multi-frame l19 driver:
 `f0FourFrameSources` + `encodeF0FourFrame` (`forced_inter_driver.h:371`/
 `:373`, impl `:1692`/`:1723`) build 4 deterministic CS4-derived 64x64 4:2:0
 frames (frame 0 = CS4 base; f1 down 4 luma / 2 chroma rows; f2 right 4
 luma / 2 chroma cols; f3 down+right), run the pinned 64x64 keyframe walk
 per frame with a fresh default `EcFrameContext` per KEY_FRAME, and per
 frame project the RPS output via `rpsHeaderState` into `FrameConfig{KEY_FRAME,
 baseQIdx 100, refresh 0xFF}` -> `assembleFrameTu`; `forced_inter_driver.{h,
 cpp}` +19/+116 nb (358 / 1,699 nb; 376 / 1,806 lines; 25,173 / 90,970 B).
 Artifact `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` (TU sizes
 f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143) + `f0_4frame_recon.raw`
 24,576 B = 4 x 6,144 B sha `e80e4642...ea3a39`; test
 `test_forced_inter_driver.cpp` +122 nb (F0 test `:700-782`; 25,346 asserts:
 TU == artifact, 4 per-frame recons == raw, 4 TUs structurally parsed);
 l19 29/29 / 107,953 (+1 case/+25,346, was 28/82,607); `-F0AllIntra 64`
 libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1, libaom null exit 0 +
 content 0 differing; matrix PASS 42 (A 22 / B 17 / C 3; A-22 + B-04/B-05);
 l6/l8/l19/cli all grew; ctest 21/21 @ 379.07 s (author clean run; Lead full
 run 382.22 s); cumulative P4 non-test src 3,714 + 407 = 4,121 nb; design
 P4-6 F0 `:2300-2506`. DEVIATIONS: all-intra KEY_FRAME only (trivial F0 slot
 table; no cross-frame DPB reuse; no INTRA_ONLY multi mode, no inter/P);
 only 64x64 4:2:0 F0 committed/gated (session/CLI works for any supported
 geometry, uncommitted); RPS rows pure oracle from the pinned reference
 table (named fallback: `static av1_generate_rps_info` not extracted as
 compiled SVT); RPS recomputed per frame with a fresh default `PdCtx`;
 `primary_ref` 7 intra-only, inter primary-ref selection is P4-5/F1;
 `gop_size > 1` refused until F1; CLI two-frame expectation 4 -> 0;
 `gop_size 4` refused. HANDOFF: F1 low-delay P (task-74, in flight) -> P4-4
 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 ->
 P6 -> P7. Pre-existing ungated observation: golden_mdcore 20 "una" rows
 unchanged, not gated.

 P4-6 F1 (`4c8d63b`, 2026-12-18) lands the first real inter multi-frame
 l19 driver: `F1FrameDecision` (`forced_inter_driver.h:380`),
 `LowDelayPEncoder` (`forced_inter_driver.cpp:1813`), `lowDelayPCreate`/
 `Destroy`/`EncodeFrame` (`:1866`/`:1871`/`:1873`), `encodeF1FourFrame`
 (`:2034`); `forced_inter_driver.{h,cpp}` +52/+258 nb (410 / 1,957 nb; 432 /
 2,079 lines; 28,403 / 102,938 B). Slot state = previous extended recon
 (128-px border-replicated), carried `EcFrameContext`/`InterFc`, DPB
 picture numbers, PdCtx; keyframe on `frameIndex % gopSize == 0` (pinned
 64x64 keyframe walk, fresh default CDFs, refresh 0xFF, BACKWARD); P frames
 run `decideInterBlock64` over the previous recon then `encodeFrameInterQ(
 keep=true)` + real `interPredictAdapter`; single-leaf carried emission
 extended to txDepth 0/1/2 (f2 txDepth 1 = four 32x32 luma TUs). Decisions
 frozen in `test_p4_6_f1_artifact.cpp:66` (+213 nb, 227 lines / 213 nb /
 9,252 B; `encodeF1FourFrame:101`, artifact `:134`, raw `:140`, decisions
 `:194-226`): f1 NEWMV (4,-32) 90,703,390 / 680,224 / 54,982 txDepth 0
 (= dtrace9 row 0 A cell); f2 NEWMV (-30,32) 43,329,824 / 261,088 / 149,916
 txDepth 1; f3 NEWMV (2,-32) 31,387,612 / 220,992 / 46,903 txDepth 0 (moved
 from mv(6,-32)/80,103,752 once frame 2 recon became decoder-conformant).
 Artifact `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` (TU sizes
 165/29/48/25) + `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`;
 frame 0 recon == F0 frame-0 recon; frame 1 recon == artifact A raw;
 l19 30/30 / 145,210 (+1 case/+37,257 asserts, was 29/107,953); `-F1LowDelay
 64` exit 0 13 CONTENT 1:1 checks, libdav1d 4 frames = 24,576 B 0 differing,
 libaom identical 0 differing; matrix PASS 45 (A 23 / B 19 / C 3; A-23 +
 B-06/B-07); l6/l7/l8/l19/cli all grew; ctest 21/21 @ 381.63 s; cumulative
 P4 non-test src 4,121 + 767 = 4,888 nb (CLI tool +30 more = 99 total);
 design P4-6 F1 `:2508-2677`. DEVIATIONS: `gop_size > 1` F1 surface only
 (64x64 4:2:0 8-bit qp 100 30fps level 0 auto SPS max <= 64x64; other
 configs refused); minimal single-ref LD-CQP slot table (slots 1..7 picture
 numbers only; refs prune to LAST); GM identity; single tile; no
 show_existing; DCT_DCT carried tx types as exercised; f2 only txDepth-1
 cell; f3 depends on f2 recon; golden_mdcore 20 "una" rows unchanged.
 HANDOFF: P4-4 multi-tile (task-76, in flight) -> P4-7 RA (B-slice primary
 ref = max temporal layer, non-LAST slot table) -> P4-9 lossless -> P4-10
 HBD -> P4-12 RC -> P5 -> P6 -> P7.

 P4-4 (`5649b5a`, 2026-12-18) touches no l19 source or test: multi-tile
 keyframes route from the l20 session through `encodeFrameKeyframeTilesQ`
 (l6) + `assembleFrameTilesTu` (l8); l19 stays 30/30 / 145,210; new
 `golden_p4tile` + tiles2/tiles4 artifacts are l6/l8/session surfaces.
 Handoff: P4-9 lossless (task-78, in flight) -> P4-10 HBD -> P4-7 RA
 (B-slice primary ref = max temporal layer, non-LAST slot table) -> P4-12 RC
 -> P5 -> P6 -> P7; multi-tile beyond P4-4 (non-uniform spacing, multiple
 tile groups, inter / multi-frame tiles, partial-edge tiles) open.

 P4-9 (`7f88cd6`, 2026-12-18) touches no l19 source or test: lossless routes
 through l6 `encodeKeyframeGridLeaf64` lossless branch + the existing l8 q0
 header; l19 stays 30/30 / 145,210. Fixup `e0c4edc` is generator-only.
 Handoff: P4-10a 10-bit keyframe (task-80, in flight) -> P4-10b -> P4-7 RA
 (B-slice primary ref = max temporal layer, non-LAST slot table) -> P4-12 RC
 -> P5 -> P6 -> P7; multi-tile beyond P4-4 open.

## l20_api + tools/cli - the P4-8 C ABI and CLI (2026-12-18)

`src/l20_api` is the first production library boundary (FFmpeg's native
encoder will call this C ABI); `tools/cli` is its first real consumer.
Both are new at P4-8 `58afb59`; the existing 21 artifacts, goldens and
targets are untouched; root `CMakeLists.txt` adds only the two
subdirectories (`:42-43`), and ctest gains target #21 `cli`.

- `src/l20_api/include/cusv1/av1_gpu_enc.h` (116 lines / 98 nb / 5,001 B):
  `Av1GpuCfg` (`:48`: `width`, `height`, `fps_num`, `fps_den`, `bitrate`,
  `crf`, `qp`, `preset`, `gop_size`, + additive `chroma`, `bit_depth`),
  opaque `Av1GpuEnc` (`:60`), `Av1GpuPacket` (`:62`: data/size/pts/keyframe),
  `av1_gpu_enc_create` (`:72`), `av1_gpu_enc_send_frame` (`:81`),
  `av1_gpu_enc_receive_packet` (`:89`), `av1_gpu_enc_recon` (`:96`),
  `av1_gpu_enc_destroy` (`:100`), `av1_gpu_enc_version` (`:103`),
  `av1_gpu_enc_last_error` (`:107`), `av1_gpu_enc_last_create_error`
  (`:110`). Version `0.4.0` (`:30-33`). Return codes: OK 0, AGAIN 1,
  ERR_INVALID -1, ERR_STATE -2, ERR_NOMEM -3, ERR_UNSUPPORTED -4, EOF -5
  (`:36-42`). `chroma` 420/mono (`:45-46`). P4-8 additive over the
  `docs/ffmpeg_integration.md:55-62` sketch: recon/version/error accessors,
  `Av1GpuPacket`, and the chroma/bit_depth tail fields.
- `src/l20_api/av1_gpu_enc.cpp` (311 lines / 289 nb / 11,978 B) +
  `CMakeLists.txt` (8 nb / 524 B): single-frame session. 4:2:0:
  `runKeyframe420` (`:58`) - `pixels::Plane` wrapping with arbitrary host
  strides, `pipeline::encodeFrameChromaQ` (CS4 chroma keyframe walk, lumaB =
  64, any qindex 1..255), tile bytes, `bitstream::assembleStream` (TD +
  SPS(still_picture=1) + OBU_FRAME), recon copied to `reconY/U/V`. Mono:
  `runKeyframeMono` (`:118`) - `pipeline::encodeFrameAuto64x64Q` (FS5b mono
  walk) -> D1 mono SPS + 40-bit header through the same generic writer ->
  `assembleStream`, Y-only recon. `create` (`:170`) refuses: non-64x64
  (`:176-179`), non-8-bit (`:180-183`), bad chroma (`:184-187`), qp 0
  (`:188-191`), qp outside 1..255 (`:192-195`), bitrate/crf (`:196-199`),
  preset (`:200-203`), gop > 1 (`:204-207`), negative fps (`:216-220`);
  fps 0/0 -> 30/1 (`:214-215`). `send_frame` (`:224`) validates pointers /
  strides / pts, calls the 4:2:0 or mono path, returns `ERR_STATE` on a
  second send and `ERR_UNSUPPORTED` if the walk returns 0; `receive_packet`
  (`:277`) returns the single TU once (`AGAIN` before, `EOF` after);
  `recon` (`:288`) exposes the tapped planes; `destroy` (`:309`).
- `tools/cli/y4m_reader.{h,cpp}` (72 / 61 nb / 2,201 B; 206 / 193 nb /
  9,019 B): port of `Source/App/app_input_y4m.c` (255 nb + .h 19 nb).
  `parseY4mHeader` (`tools/cli/y4m_reader.h:52`), `readY4mFile` (`:67`),
  `parseY4mBytes` (`:70`), `Y4mError` (`:31`: Ok, NotY4m, MissingField,
  BadValue, Interlaced, UnsupportedChroma, UnsupportedBitDepth, UnknownTag,
  FrameMarker, TruncatedFrame). Accepted: `YUV4MPEG2` header with W/H/F/I/A/C/X
  tags, 8-bit 4:2:0 (`420`, `420jpeg`, `420mpeg2`, `420paldv`) and `mono`,
  FRAME markers, multi-frame read. Named deviations (`tools/cli/y4m_reader.h:9-18`):
  interlace (`I t/b/?`) rejected; unknown header tags rejected (`X` accepted
  and ignored); bit depth > 8 and 411/422/444 rejected loudly; mono added;
  malformed/truncated frame or trailing garbage rejected (the reference's
  `fread` path cannot distinguish a short read).
- `tools/cli/ivf_writer.{h,cpp}` (34 / 27 nb / 1,597 B; 82 / 72 nb / 3,489
  B): port of `Source/App/app_output_ivf.c` (50 nb + .h 17 nb).
  `ivfStreamHeader` (`tools/cli/ivf_writer.cpp:31`): 32 bytes, `DKIF`, version 0,
  header size 32, fourcc `0x31305641` = 'AV01' (`:9`/`:40`), le16 width /
  height, le32 rate / scale, le32 frame count, unused 0. `ivfFrameHeader`
  (`:49`): 12 bytes, le32 byte count + le64 timestamp (`ivf_count`; low 32
  then high 32 at `:52-53`). `writeIvfFile` (`:56`): header with the packet
  count, then a frame header + packet per frame; the count is patched at
  close (the 7-frame header vs the 2-frame file test pins the patch: bytes
  0..23 + 28..31 compared, 24..27 = 2).
- `tools/cli/cli_main.cpp` (290 / 272 nb / 10,675 B) + `cli.h` (8 / 7 nb /
  263 B) + `main.cpp` (3 / 2 nb / 87 B) + `CMakeLists.txt` (15 / 13 nb / 826
  B): `cli::cliMain` (`:93`) parses `-i`, `-o`, `--qp` (1..255, default
  100), `--recon`, `--bench`, `--version`, `-h`/`--help`; output container
  by extension (`.ivf` vs `.obu`, reference `app_config.c:422-423`); exit
  codes 0 ok / 2 usage / 3 input / 4 encode / 5 write (`:35-39`); `--recon`
  appends Y then U then V for 4:2:0, Y only for mono (`:248-254`); `--bench`
  prints `bench: frames=.. bytes=.. encode_ms=.. fps=..` (`:280-286`);
  `--version` prints `av1_gpu_cli 0.4.0` + ABI line (`:101-105`). `av1_cli`
  is a static lib so tests call `cli::cliMain` in-process (no subprocess).
- `tools/cli/tests/test_cli.cpp` (681 / 649 nb / 30,028 B) +
  `test_harness.cpp` (6 / 5 nb / 121 B): 8 cases / 1,916 assertions (7
  `TEST_CASE`s + the boot case): `P4-8: y4m header parse grid` (`:140`),
  `P4-8: y4m frame reader: frames, mono, truncation, garbage` (`:209`),
  `P4-8: IVF header bytes (32+12, le fields, DKIF/AV01)` (`:290`),
  `P4-8: Av1GpuEnc C ABI create/send/receive/recon/destroy` (`:361`),
  `P4-8: CLI 64x64 4:2:0 q100 keyframe == structural_keyframe_color32.obu`
  (`:519`), `P4-8: CLI 64x64 mono q100 keyframe ==
  structural_keyframe_d64.obu` (`:582`), `P4-8: CLI bad-input error codes`
  (`:605`). Scratch fixtures under `<repo>/build/cli_test_tmp` (a sandboxed
  test process was denied `%TEMP%` writes: `create_directories` ec=5; an
  environment fact, named in the design notes).

Gates measured at P4-8: CLI 420 `.obu` 165 B == `structural_keyframe_color32.obu`
(and the C ABI with non-tight strides 68/36/36 yields the same packet; pts 7
pass-through; second send = `ERR_STATE`; second receive = `EOF`); `--recon`
6,144 B == first 6,144 B of `inter_search64_ifs_recon.raw` (diff 0); mono
`.obu` 440 B == `structural_keyframe_d64.obu` (recon 4,096 B); `.ivf` 209 B =
32 + 12 + 165; ffmpeg 8.0.1-full_build libdav1d + `-c:v libaom-av1` exit 0,
420 raw 6,144 B diff 0/6,144 vs recon, mono gray 4,096 B diff 0/4,096;
ffprobe `nb_read_frames=1`; `aomdec` absent -> SKIP; exit codes 2/3/4/5
verified. Lead independent smoke (`build/cli_smoke`): custom 64x64 4:2:0
y4m -> `out.obu` 327 B, `out.ivf` 371 B (= 32 + 12 + 327), `rec.raw` 6,144
B; both ffmpeg decoders exit 0 and produce 6,144 B byte-equal to `rec.raw`;
`out.ivf[44..370]` byte-equal to `out.obu` (re-hashed at this docs pass).
Tests: `cli` 8/8 / 1,916 (live re-run at this docs pass); ctest 21/21 @
379.94 s; GATE 442 / 920,805 B, `expected_p4hdr` 12 rows, `expected_rdo` /
`expected_p2search` / `expected_p3rd`, 21 `.obu` + 10 raws unchanged.

Deviations/limits: 64x64 only (existing keyframe walks; other geometries ->
encode error 4 = P4-3; multi-frame -> 4 = P4-6); single-frame all-intra
path only; `structural_keyframe.obu` is the 32x32 mono artifact (66 B), so
the 64x64 q100 gate is color32 (165 B) / d64 (440 B); qp 1..255 accepted,
only q100 decode-gated; qp 0 (P4-9) / 10-bit (P4-10) / bitrate/crf/preset
(P4-12) refused; host planes only (no CUDA/hwcontext); one frame per
session; `.obu` = raw TU concatenation, `.ivf` timestamps = frame index;
y4m deviations in `y4m_reader.h`. Counts: non-test src 1,042 nb (l20 395 +
cli 647); tests 654 nb; cumulative P4 1,532 nb (P4-1 490 + P4-8 1,042);
P4-11 tools/docs only. Next: P4-2 level hook in `Av1GpuCfg`; P4-3 swaps the
walks behind the same session; P4-6 frame loop/slot table/RPS; P4-11 matrix
cells; P4-12 crf/bitrate.

### P4-2 and P4-3 updates to l20_api + tools/cli (`4d79008`, 2026-12-18)

P4-2 (`b13fa88`) adds the level/geometry input surface and P4-3 (`4d79008`)
adds the generic keyframe walk behind it. The P4-8 section above stays the
P4-8 baseline (64x64-only); at `4d79008` the C ABI remains a single-frame
keyframe session at version `0.4.0`, now with two keyframe paths:

- `Av1GpuCfg` additive tail (P4-2 + P4-3; `av1_gpu_enc.h:66-74`): `level`
  (`static_config.level` encoding: 0 = derive, 20..63 = major*10+minor),
  `max_width`, `max_height` (0 = frame dims; larger = SPS max with
  `frame_size_override_flag = 1`). Additive over the FFmpeg target sketch
  and source-compatible, not binary-compatible with a pre-P4-2 caller; the
  ABI version string stays `0.4.0`. `create` refusals (`av1_gpu_enc.cpp`):
  level outside 20..63 with major 2..6 / minor 0..3 (`:334-345`);
  negative max dims (`:346-348`); max dims below width/height (`:350-356`);
  max dims above 4096 or over the single-tile area (`:357-366`); plus the
  P4-8 refusals (bit depth 8 only, chroma 420/mono, qp 1..255 with qp 0 =
  P4-9, bitrate/crf = P4-12, preset = P4-6, gop > 1 = P4-6,
  negative fps). `--sps-max 32x32` on a 64x64 frame is refused (`mw <
  width`); `--level 99` is refused (CLI maps create failure to exit 4).
- P4-2 64x64 paths: `runKeyframe420` (`av1_gpu_enc.cpp:100-160`) and
  `runKeyframeMono` (`:162-201`) pass
  `sc.maxWidth`/`sc.maxHeight` (from cfg or 64), `sc.frameRate` =
  `fps_num/fps_den`, `sc.level` = cfg.level (`:129-137`, `:177-185`). No
  other change to the pinned 64x64 walks; all committed 64x64 artifacts
  and CLI gates stay byte-identical (P4-2's new artifact is the same CS4
  64x64 tile with a 1280x720 SPS / level 4.0).
- P4-3 generic walk: `genericGeometrySupported(w, h, reason)`
  (`av1_gpu_enc.cpp:71-98`): W/H multiples of 8 (`:72-76`), max(W,H) <=
  256 (`:77-81`; `DcSignLevelCoeffNa` above/left hold 64 mi units),
  `has_rows = mi_row + 8 < miRows` AND `has_cols = mi_col + 8 < miCols`
  for every SB root (`:82-96`): a partial edge SB with >= 32 px remaining
  (176x168: 48 cols / 40 rows) codes a full 64x64 leaf; < 32 px remaining
  (176x144 bottom row 16 px; 1280x720 frame 16 px) forces a partition
  split and is refused with the named reason. 64x64 is always accepted:
  `create` gates the generic surface only when `!isPinned64` (`:296-305`);
  `send_frame` routes `pinned ? runKeyframe420/Mono : runKeyframeGrid`
  (`:421-429`); `runKeyframeGrid` (`:205-275`) wraps the planes, runs
  `pipeline::encodeFrameKeyframeGridQ`, builds `StreamConfig` (width/
  height = W/H; maxWidth/Height from cfg or W/H; stillPicture 1;
  monochrome; frameRate; level), emits through `bitstream::assembleStream`
  (P4-1 generic writer, one tile), and stores real W/H recon dims.
  `av1_gpu_enc_recon` returns the real `cfg.width`/`cfg.height` (`:453-472`),
  so a 176x168 grid session reports 176x168 (ABI test `test_cli.cpp:757-794`).
- `tools/cli/cli_main.cpp` (+42/-1 lines P4-2, +9/-4 P4-3): `--level N`
  (`parseLevel` `:65-72`; `0..63`), `--sps-max WxH` (`parseMaxDims`
  `:76-85`; lowercase `x` separator), usage/version text (`:90-98`,
  `:135-137`); CLI passes the y4m `F` field into `fps_num`/`fps_den`, so
  `--level` is optional and the auto derivation follows the source frame
  rate (1280x720@30 -> 3.1; the committed level-4.0 artifact uses
  `--sps-max 1280x720 --level 40`). The CLI accepts the same generic
  keyframe geometries as the ABI and refuses the same ones with exit 4
  (130x128, 1280x720 frame, 176x144; plus `--level 99`,
  `--sps-max 32x32` on 64x64). Usage text notes "64x64 decision walk or the
  generic all-NONE keyframe walk: multiples of 8, max 256".
- `tools/cli/tests/test_cli.cpp` at `4d79008`: 908 lines / 869 nb / 40,921 B
  (P4-2 +86/-0 lines / +81 nb; P4-3 +144/-3 lines / +142 added nb, -3
  deleted; the P4-3 message's "+144 nb" is the added-line count). 10 cases
  / 35,195 assertions (8 P4-8 cases + P4-2 case `:649-711` + P4-3 case
  `:713-795`; boot case included): P4-2 CLI/ABI `--sps-max 1280x720
  --level 40` == `structural_keyframe_sps720p.obu` byte-for-byte, recon
  6,144 B, auto (no `--level`) differs, ABI same bytes, bad
  `--level`/`--sps-max` refusals `:816-832`; P4-3 five geometries CLI +
  ABI artifact/recon byte-identical, ABI 176x168 recon dims, geometry
  refusals `:861-885`.
- Gates at `4d79008`: CLI 1280x720-SPS artifact 169 B ==
  `structural_keyframe_sps720p.obu`; P4-3 `.obu`/recon pairs byte-identical
  to the five committed grid artifacts/raws; matrix B-07..B-13 decode
  under ffmpeg 8.0.1 libdav1d + libaom-av1, 0 differing; `cli` 10/10 /
  35,195 (commit-message; Lead ran `ctest -R cli|l7_entropy|l8_bitstream`
  3/3 at `4d79008`). Test scratch stays `build/cli_test_tmp`.
- Deviations / limits at `4d79008`: single-frame keyframe only (no inter
  in the CLI, multi-frame P4-6); no tiles (P4-4); qp 0 refused (P4-9);
  10-bit refused (P4-10); bitrate/crf/preset refused (P4-12/P4-6); 4:2:0
  and mono only; `--sps-max` limited to the single-tile surface (<= 4096
  and max tile area); qindex 1..255 accepted, only q100 decode-gated; new
  geometries `.obu` decode-gated only (`.ivf` carries the same TU but no
  new-geometry IVF matrix row); C ABI host planes only (no CUDA/hwcontext
  yet); `Av1GpuCfg` additive tail fields, ABI string `0.4.0`.
  `av1_gpu_enc.h:57` still says "P4-8 keyframe walk: 64x64 only" (stale;
  the file header `:9-27` and `create`/`send_frame` describe the P4-3
  geometry surface; recorded, not edited). Next: P4-3 tail recursive
  partition tree -> 176x144/1280x720 full frames; P4-3b full-RD
  carried-state emission; P4-4 tiles; P4-6 multi-frame; P4-9/P4-10/P4-12.

### P4-3 tail updates to l20_api + tools/cli (`fbd3866`, 2026-12-18)

P4-3 tail (`fbd3866`, 2026-12-18 06:15:07 -0500) extends the same
single-frame keyframe session to the recursive forced tree; the P4-2/P4-3
section above stays the `4d79008` baseline. C ABI stays version `0.4.0`;
`Av1GpuCfg` tail fields unchanged; `av1_gpu_enc.h` unchanged (sha
`19EB2FFC...0DA74CC`; comment `:9-27` describes the surface; `:57` is still
the stale "P4-8 keyframe walk: 64x64 only" line - recorded, not edited):

- `src/l20_api/av1_gpu_enc.cpp` (445 / 420 / 18,742 B; +13/-44 non-blank):
  `genericGeometrySupported(w, h, reason)` (`:65-67`) now delegates to
  `pipeline::keyframeGridGeometryValid` (same forced tree the encoder uses;
  multiples of 8, max(W,H) <= 4096, every reached 16x16 leaf with both
  flags: admits 32x32/48x48/64x80/80x64/64x96/176x144/1280x720; refuses
  72x64/64x72 with the named 16x16-leaf reason). `create` gates the generic
  surface only when `!isPinned64` (`:268-274`; 64x64 is always accepted and
  keeps the pinned decision walk); SPS max dims stay bounded at 4096 and
  the single-tile area (`:315-336`). `runKeyframeGrid` (`:172-244`) asks
  `pipeline::keyframeGridLeafCount(W, H)` (`:178`) and sizes the per-leaf
  coeff/eob buffers as `leafCount * 1024` / `leafCount` (`:191-194`), holds
  the wide `DcSignLevelCoeffNaWide naY/naU/naV` (`:201`), calls
  `encodeFrameKeyframeGridQ` (`:206-209`), fills `StreamConfig` as before
  (`:211-222`; height `H`, max dims from cfg or W/H, `stillPicture=1`,
  mono, `frameRate`, `level`) and stores real W/H recon planes (`:230-242`).
  `send_frame` routes `pinned ? runKeyframe420/Mono : runKeyframeGrid`
  (`:390-399`); `recon` returns real `cfg.width`/`cfg.height` (`:422-440`).
- `tools/cli/cli_main.cpp` (338 / 318 / 12,865 B; +9/-7): usage now says
  "64x64 decision walk or the generic keyframe tree walk: multiples of 8,
  max 4096; 64x64 full SB roots + 16x16 partial-edge leaves" (`:88-104`);
  version string unchanged at `0.4.0` with the same surface wording
  (`:137-139`); `--level`/`--sps-max`/`--qp` unchanged whose refusals moved:
  176x144, 1280x720 and 32x32 are now accepted; 72x64 and 64x72 are the new
  refused geometries (exit 4 with the named create error); 130x128 still
  refused (not a multiple of 8); `--sps-max 32x32` on 64x64 and `--level 99`
  still refused.
- `tools/cli/tests/test_cli.cpp` at `fbd3866`: 918 / 879 / 41,672 B
  (+42/-32 lines and non-blank). 10 cases / 281,462 assertions (was 10 /
  35,195; +246,267 from the 7-artifact byte loops): the P4-3 CLI case
  (`:715-811`) now covers 7 committed artifacts - 128x64, 128x128, 192x128,
  176x168, 128x64 mono plus P4-3 tail 176x144 (`:735`) and 1280x720
  (`:736`) - comparing `.obu` and recon bytes and running the run-to-run
  determinism check; ABI 176x144 (`:772-810`) checks the `.obu` bytes and
  real 176x144 recon dims; ABI geometry refusals `:493-503` (72x64 `:500`,
  64x72 `:502`, non-multiples of 8); CLI 130x128 `:880-886`, 72x64 `:887-895`
  (176x144/1280x720 now accepted). Live re-run at this docs
  pass: full 10/10 / 281,462; `-tc=*P4-3*` 1/1 / 279,168.
- Gates at `fbd3866`: CLI 176x144 `.obu`/recon == `structural_keyframe_176x144.obu`
  / `keyframe_176x144_recon.raw` and 1280x720 == `structural_keyframe_1280x720.obu`
  / `keyframe_1280x720_recon.raw` byte-for-byte; both decode 0 differing
  under ffmpeg 8.0.1 libdav1d and `-c:v libaom-av1`; matrix B-14/B-15;
  `cli` 10/10 / 281,462 (live; commit-message too); ctest 21/21 @ 377.44 s
  (commit-message; Lead ran filtered 3/3).
- Matrix at `fbd3866`: `tools/conformance_matrix.ps1` 382 / 365 / 24,050 B
  sha `6F0832B6...874F2C` (`$gridArtifacts` `:287-299`; 176x144 `:293`,
  1280x720 `:294`; B-14 `artifact_grid_176x144`, B-15 `artifact_grid_1280x720`);
  `docs/conformance_matrix_2026-12-18.md` 68 / 58 / 13,961 B sha
  `DE086373...85CBE7`; PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3; Lead re-ran
  at `fbd3866`; not re-run at this docs pass).
- Deviations / limits at `fbd3866`: single-frame keyframe only (no inter
  in the CLI, multi-frame P4-6); no tiles (P4-4); qp 0 refused (P4-9);
  10-bit refused (P4-10); bitrate/crf/preset refused (P4-12/P4-6); 4:2:0
  and mono only; forced tree only (DC_PRED, skip=0, DCT_DCT, filter-intra
  never chosen); only 176x144 + 1280x720 have committed artifacts/decode
  rows among the admitted new geometries (32x32/48x48/64x80/80x64/64x96
  accepted; 48x48 and 64x80 not in read-back tests); no new-geometry `.ivf`
  row; ABI `0.4.0`; stale `av1_gpu_enc.h:57` comment. Next: P4-3b full-RD
  carried-state emission; P4-4 tiles; P4-6 multi-frame; P4-9/P4-10/P4-12.

 P4-6 F0 (`8e85786`, 2026-12-18) extends the session/ABI and CLI to
 multi-frame all-intra: `av1_gpu_enc.cpp` +162/-80 nb and `av1_gpu_enc.h`
 +34/-16 nb (file 530/502/22,592 B and 150/132/7,369 B) add
 `emitAllIntraFrame:104` + session state `:51-54`: `gop_size == 1` keeps
 the legacy single-frame still_picture=1 path unchanged (bytes/EOF/state
 refusal), `gop_size == 0` is a multi-frame all-intra session (send queues
 one TU per frame; `receive_packet:477` returns one TU/frame with pts,
 then AGAIN until flush `send_frame(NULL,NULL,NULL,NULL,0)` then EOF; send
 after flush = state error; recon = last sent frame; `gop_size > 1` refused
 `:334-335`; ABI version stays 0.4.0, additive). CLI (`tools/cli/cli_main.cpp:227-265`,
 +69/-40 nb; 367/347/14,992 B): N>1 y4m -> `gop_size=0` multi-frame (was
 exit 4), single-frame `gop_size=1` byte-identical; `.obu` = concatenated
 TUs, `.ivf` = one IVF frame per TU with frameCount N (738 B = 32 + 4x12 +
 658), `--recon` = per-frame recons concatenated; C ABI + 4-frame CLI
 tests `tools/cli/tests/test_cli.cpp:975`/`:1046` (+174/-2 nb); cli 12/12 / 307,431
 (+2/+25,969), was 10/281,462; M4/M5 killed (gop_size 0 refused; CLI
 forcing 0 for single-frame breaks the 64x64 gate CHECK_EQ(0,16) at obu
 byte 2 + IVF byte 44+i, 2/386). Artifacts: 30 `.obu` + 18 raws, new
 `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` +
 `f0_4frame_recon.raw` 24,576 B sha `e80e4642...ea3a39`; all 29 prior
 `.obu` + 17 prior raws byte-identical. Matrix PASS 42 (A 22 / B 17 / C 3;
 A-22 + new B-04 cli_f0_4frame_obu artifact-identical + B-05
 cli_f0_4frame_ivf; doc 72 lines / 15,845 B sha `0D8EFDFC...`); decode
 gates `-F0AllIntra 64` 12/12 planes CONTENT 1:1 (libdav1d 4 frames =
 24,576 B, libaom null exit 0 + content 0 differing, ffprobe 4 frames);
 ctest 21/21 @ 379.07 s (author clean; Lead full run 382.22 s). Handoff:
 F1 low-delay P (inter RPS/slot table, primary-ref selection, per-frame
 CDF slots; task-74, in flight) -> P4-4 multi-tile -> P4-7 RA -> P4-9
 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7. Deviations: all-intra
 KEY_FRAME only (trivial F0 slot table, no cross-frame DPB reuse, no
 INTRA_ONLY multi mode/inter/P); only 64x64 4:2:0 F0 committed/gated
 (session/CLI works for any supported geometry, uncommitted); RPS rows pure
 oracle (named fallback); RPS recomputed per frame with fresh default
 PdCtx; primary_ref 7 intra-only, inter primary-ref selection is P4-5/F1;
 `gop_size > 1` refused until F1; CLI two-frame expectation 4 -> 0;
 `gop_size 4` refused.

 P4-6 F1 (`4c8d63b`, 2026-12-18) turns `gop_size > 1` into the F1 low-delay
 P session (previously refused): `av1_gpu_enc.cpp` +112/-6 nb and header
 +18/-7 nb (608 / 143 nb; 637 / 161 lines; 27,924 / 8,163 B) add low-delay
 state `:64`, `emitLowDelayPFrame:139`, create-surface refusals `:387-414`
 (64x64, 4:2:0, 8-bit, qp 100, 30 fps, level 0 auto, SPS max <= 64x64 only),
 session create/destroy `:465-482`/`:633`, P send `:532`; same queue/flush/
 EOF contract as `gop_size == 0`; `gop_size == 1` legacy single-frame and
 `gop_size == 0` F0 all-intra paths byte-identical; ABI version stays 0.4.0
 (additive; header contract `:36-43`); `gop_size` negative/other errors as
 before. CLI (`cli_main.cpp` +30/-4 nb; 393 / 373 / 16,679 B): `--gop N`
 (2..255) at `:24-31`/`:105-111`/`:202-205` selects `lowDelayP` `:256`;
 without `--gop` multi-frame stays F0 and single-frame stays legacy;
 `.obu` = concatenated TUs, `.ivf` one frame/TU frameCount N (347 B = 32 +
 4x12 + 267), `--recon` per-frame concat; C ABI F1 session test
 `tools/cli/tests/test_cli.cpp:1108` and CLI `--gop 4` test `:1185` plus
 `--gop` usage/refusals `:1234` (+173/-1 nb; 1,278 / 1,223 / 58,309 B); cli
 15/15 / 357,214 (+3/+49,783, was 12/307,431); M4/M5-class kills: M1
 primary_ref 7 -> artifact differs, M2/M3 CDF state -> 268 B / decoder
 stop, M4 txDepth 0 -> 252 B / diff 1,832. Artifacts: 31 `.obu` + 19 raws,
 new `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` +
 `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`; all 30 prior `.obu`
 + 18 prior raws byte-identical. Matrix PASS 45 (A 23 / B 19 / C 3; A-23 +
 new B-06 `cli_f1_4frame_obu` artifact-identical + B-07 `cli_f1_4frame_ivf`;
 old B-06..B-17 -> B-08..B-19; doc 76 lines / 18,054 B sha `BEE90BDB...`);
 `-F1LowDelay 64` exit 0, 13 CONTENT 1:1 checks (libdav1d 24,576 B = 4
 frames 0 differing, libaom identical 0 differing, ffprobe 4 frames); ctest
 21/21 @ 381.63 s. Handoff: P4-4 multi-tile (task-76, in flight) -> P4-7 RA
 -> P4-9 lossless -> P4-10 HBD -> P4-12 RC -> P5 -> P6 -> P7.

 P4-4 (`5649b5a`, 2026-12-18) turns on multi-tile keyframes through the
 session and CLI: `av1_gpu_enc.{h,cpp}` +18/+194 nb (160 / 787 nb; 178 / 818
 lines; 9,336 / 37,141 B): tail fields `tile_cols_log2`/`tile_rows_log2`
 (`av1_gpu_enc.h:108-113`, additive ABI 0.4.0; contract `:47-60`), cfg
 `:103-104`, assemble `:146`/`:148`, `encodeKeyframeTilesGrid` `:334`,
 `assembleLegacyTiles` `:435`; refusals `:589-617` (log2 0..6; non-zero tile
 config requires `gop_size == 1`, W/H multiples of 64, valid uniform layout;
 F0/F1 with tiles refused); single-tile 0/0 paths unchanged.
 `tools/cli/cli_main.cpp` +53/-4 nb (422 / 19,345 B): `parseTiles` `:116`
 (power-of-two counts, `1x1` = single-tile), usage `:155-159`, option
 `:243-248`, session cfg `:304-326` (`--tiles` with multi-frame y4m/`--gop`
 reaches the create refusal -> exit 4); `.obu` = the single OBU_FRAME TU;
 `.ivf` one frame/TU (B-22 4,322 B = 32+12+4,278); `--recon` = committed raw.
 `tools/cli/tests/test_cli.cpp` +239 nb (1,462 nb; 1,525 lines; 70,421 B):
 CLI/C ABI tiles `:1286`, usage/create refusal matrix `:1423`, C ABI tail
 fields `:1357-1380`; cli 17/17 / 539,150 (+2 cases/+181,936 asserts; was
 15/15/357,214). New artifacts + `verify_decode4 -Tiles2 64`/`-Tiles4 64`
 + matrix A-24/A-25 + B-20..B-24; NINE goldens diff 0 (new `golden_p4tile`
 8 rows / 9,934 B sha `387accfb...`); 33 `.obu` + 21 raws; matrix PASS 52
 (A 25 / B 24 / ST 3; doc 84 / 74 / 22,058 B sha `356F6563...`); `-Tiles2
 64`/`-Tiles4 64` exit 0 3 CONTENT 1:1 checks each, libdav1d 0 differing,
 libaom identical 0 differing; ctest 21/21 @ 382.70 s author clean / 381.10
 s Lead full run. Handoff: P4-9 lossless (task-78, in flight) -> P4-10 HBD
 -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7.

 P4-9 (`7f88cd6`, 2026-12-18; fixup `e0c4edc`) adds lossless to the session
 and CLI: `av1_gpu_enc.{h,cpp}` qp 0 uses the generic grid walk
 (`av1_gpu_enc.cpp:726-728`: `pinned = isPinned64(W,H) && qp != 0`); refusals
 `:502` (qp range message) and `:505-520` (lossless low-delay P, lossless
 multi-tile, non-multiple-of-64); `qp` field doc `av1_gpu_enc.h:98` / `:20-23`;
 no new fields (ABI stays 0.4.0); +24+5 nb (804 / 163 nb; 835 / 181 lines;
 38,086 / 9,532 B). CLI `--lossless` == `--qp 0`; conflict `--lossless` +
 `--qp N != 0` usage exit 2 (`tools/cli/cli_main.cpp:281-285`), `--qp` 0..255
 `:277-279`; +20/-10 nb (432 / 19,973 B). P4-8 bad-cfg/qp0 expectations
 updated (qp 0 now a valid 64x64 keyframe; -1/256 remain create errors).
 `tools/cli/tests/test_cli.cpp:1536`/`:1700`/`:1765` +3 cases / +145,269 asserts; cli 20/20 /
 684,419 (+3/+145,269, was 17/17 / 539,150). Artifacts lossless64 601 B,
 lossless128 9,884 B, F0 3,134 B + raws; matrix PASS 61 (A 28 / B 30 / ST 3;
 doc 94 / 84 / 26,993 B sha DB6C42E4...); `-Lossless64 64`/`-Lossless128 128`/
 `-LosslessF0 64` exit 0 (3 plane + group line for 64/128, 6 plane + group
 for F0); libdav1d AND libaom 0 differing (6,144 / 24,576 / 12,288 B); ctest
 21/21 @ 378.26 s author / 382.29 s Lead; fixup 379.78 s author. Handoff:
 P4-10a 10-bit keyframe (task-80, in flight) -> P4-10b -> P4-7 RA -> P4-12
 RC -> P5 -> P6 -> P7.

## The frame encode flow (encodeFrameAuto16x16, step by step)

1. Raster-iterate the 16x16 grid. For each block:
2. `decideBlockMode16x16` scores all 13 intra candidates by RD-lite
   (variance<<4 distortion + the l16 intraFastCost rate term, RDCOST,
   strict < tie-break) against the reconstructed edges, with the
   angle delta enumerated over {-3..+3} for directional candidates
   (RE5/RE6); lowest cost wins.
3. The chosen mode + angle delta + neighbor modes fill
   `NeighborContext` (filt_type for the edge filter); the predictor
   builds at the chosen delta.
4. `buildIntraPredictors` (l4) builds the predictor from the
   reconstructed edges (real top-right gather).
5. Residual = source - predictor as int16 (no clamp).
6. `fwdTxfm2d16x16` (l3) transforms; the Q paths then quantize at the
   fixed qindex and dequantize.
7. `invTxfm2dAdd16x16` adds the reconstruction onto the predictor;
   the recon block is written back (later blocks predict from it).
8. Emission: the kf y-mode symbol (context pair from the decided
   neighbor modes), the angle-delta symbol carrying the CHOSEN delta
   when directional (RE6 - the delta=0 park resolved), the
   filter-intra flag where allowed (BSF1); Q paths append the token
   chain for the block's coefficients (TS3); partition + skip symbols
   where the tree codes them (ECP1/ECP2), with running partition
   contexts across blocks (FS5a).

The same flow runs at all five geometries (the Auto/Q loops at
4x4..64x64 emit; FS3/FS4b) - sizes differ in the transform/quant
wrappers, the token-table row (txs_ctx), the eob alphabet, and the
policy entry points; 64x64 is DCT-only (no tx-type symbol, no FI -
the token domain is the adjusted 32x32, 1024 positions). A 4x4 frame
is an 8x8 node in every decoder (8px alignment): the 4x4 TUs exist
only as partition leaves (FS5c). Each geometry has a committed
content-1:1 artifact (d4 33 B / d8 30 B / d16 43 B / d32 66 B / d64
440 B, the RE7 tx-type regen sizes; tools/verify_decode4.ps1
-Geometry N).

## The golden gate (tools/golden_gen)

Every expected value comes from a committed generator, never from
hand-traces:

1. `extract.ps1` pattern-locates each function/table in the vendored
   SVT tree and copies it VERBATIM (byte-for-byte body, provenance
   comment above) into `svt_gen.c` (generated, committed so the gate
   is reproducible without re-running extraction). One substitution is
   flagged inline: `get_filt_type(xd, plane)` -> `svtd_filt_type`.
2. `shims.h` is plumbing only (typedefs, RTCD name resolutions); no
   arithmetic.
3. `composition.c` wires the extracts into the dispatch tables and the
   frame/policy/chroma/bitstream/token drivers; M1 (2026-12-17) added the
   forced-inter header and emission walks (`svtd_bsf3_frame_header_inter`,
   `svtd_inter_drive`, `svtd_inter2x2_drive`, `svtd_a4a_drive`,
   `svtd_a4c_drive`) and the inter CDF extracts recorded in the `svt_gen.c`
   tail.
4. `golden_primitives.exe` dumps the primitive vectors; its output is
   diffed against `committed expected_primitives.txt` (442 lines,
   920,805 B, re-measured 2026-12-17 at 791343c and unchanged at 87ab7cf
   and 5b0cf6a and through P2-9b `7f1d768`, P2-10b `b84c009`, P2-11b
   `36d760e`, P2-12b `6257c43`, P2-12c `440d4ce`, P2-12d `fe87e45`,
   P2-12c2 `c19fbc4`, P2-12e `092d933`, P2-13a `3c74270`, P2-13b `2fe6b64`,
   P2-14a `b19692f`, P2-14b `47a36bb`, P2-15a `51e0ab7` and P2-15b `e75d75b`
   (P2-12c/d/c2/e and P2-13a/P2-13b/P2-14a/P2-14b/P2-15a/P2-15b touched no
   main-gate generator file or `expected_primitives.txt`); 427 lines /
   885,347 B before the M1 inter drives - 0 diff is a commit precondition;
   live re-run at the P2-13b/P2-14a docs pass: 920,805 B, sha256
   8F022E82...AB7C2B, diff 0; re-run live at the P2-15a docs pass: 920,805 B,
   sha256 8F022E82...AB7C2B, diff 0; re-run live at the P2-15b docs pass:
   920,805 B / same sha256 / diff 0; not re-run at the P2-14b docs pass).
   Round-trips and inequalities exit nonzero inside the generator itself.
5. `golden_frame.exe` captures the D-policy frame golden.
6. `golden_p2search.exe` (G4c/G4d, P2-1 `4b15189`) dumps the subpel-search
   goldens; its output is diffed against `expected_p2search.txt` (665 rows,
   60,034 B ASCII+LF at P2-3 `bbf1b00`, unchanged at 5b0cf6a, 35a6133 and
   through P2-9b `7f1d768`, P2-10b `b84c009`, P2-11b `36d760e` and P2-12b
   `6257c43`, P2-12c `440d4ce`, P2-12d `fe87e45`, P2-12c2 `c19fbc4` and
   P2-12e `092d933`, P2-13a `3c74270`, P2-13b `2fe6b64`, P2-14a `b19692f`,
   P2-14b `47a36bb`, P2-15a `51e0ab7` and P2-15b `e75d75b` (live re-run at
   the P2-13b/P2-14a docs pass: 60,034 B / sha256 1873FD26...025959 / diff 0;
   re-run live at the P2-15a docs pass: 60,034 B / sha256
   1873FD26...025959 / diff 0; re-run live at the P2-15b docs pass: 60,034 B
   / same sha256 / diff 0; not re-run at the P2-14b docs pass);
   separate from the main GATE). Replayed by l5
   `test_p2search_golden.cpp` and l6 `test_md_subpel_tree.cpp`.
7. `golden_rdo.exe` (G2) dumps the rate-estimation/mode-config goldens;
   `expected_rdo.txt` is 6,615 lines / 672,981 B after P3-10 `8a5fcc3`
   (P3-10 changed 1 existing row, `dtrace8` row 3 at line 6,586, and
   appended 29 `dtrace9` rows at 6,587-6,615 in Section 19 as measured
   port pins; first 6,585 rows byte-identical; sha256
   5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F; live
   re-run at this docs pass: 672,981 B / same sha256 / diff 0; P3-9a
   `66765be` left it at 6,586 / 665,380, 4 `dtrace8` rows at 6,583-6,586,
   sha256 848C7B3B...941B1F, 664,574-byte prefix byte-identical; P2-15b
   `e75d75b` 6,586 / 665,380; P2-15a `51e0ab7` 6,582 / 664,574, 4
   `dtrace7` rows at 6,579-6,582,
   663,938-byte prefix byte-identical, sha256 D60A23D9...1F73F1; P2-14b
   `47a36bb` 6,578 / 663,938, 1 `gmrot` row at 6,574 + 4 `dtrace6`
   rows at 6,575-6,578, 663,011-byte prefix byte-identical, sha256
   5DE2B78C...3CCD33; P2-14a `b19692f` 6,573 / 663,011, 4 `dtrace5`
   rows at 6,570-6,573, 662,336-byte prefix byte-identical, sha256
   7A71446C...F5F1C16; P2-13b `2fe6b64` 6,569 / 662,336, 4 `dtrace4` rows at
   6,566-6,569, 661,202-byte prefix byte-identical, sha256 E0EA4640...A5820;
   P2-13a `3c74270` 6,565 / 661,202, 4 `dtrace3` rows at 6,562-6,565,
   660,376-byte prefix byte-identical, sha256 297C3CF9...BA01D4;
   P2-12c2 `c19fbc4` 6,561 / 660,376; P2-12d `fe87e45` 6,551 /
   659,841; P2-12c `440d4ce` 6,550 / 659,338;
   P2-12b `6257c43` 6,518 / 658,222;
   P2-12a `a288161` 6,517 / 657,717; P2-11a `efc5168` 6,501 / 652,752, with
   P2-11b `36d760e` and P2-10c `9e16193` leaving it unchanged; P2-10b
   `b84c009` 6,497 / 652,194; P2-10a `abda317` 6,497 / 652,196; 6,491 /
   651,517 after P2-9a `826738b`;
   6,473 / 650,057 after P2-8a `05d4f99`; 6,455 / 648,468 after P2-7b
   `5b0cf6a`; 5,684 / 605,734 after P2-7a `44f9823`; 5,311 / 579,777 after
   P2-6 `87ab7cf`; 371,537 B / 5,111 lines before; every prefix
   byte-identical except the P2-12c re-baseline, after which `440d4ce` ->
   `fe87e45` -> `c19fbc4` -> `3c74270` -> `2fe6b64` -> `b19692f` -> `47a36bb`
   -> `51e0ab7` -> `e75d75b`
   are exact byte-prefix chains, P2-12e `092d933` left the file unchanged
   (660,376 B / 6,561 lines), P2-13a `3c74270` appended the 4 `dtrace3` rows,
   P2-13b `2fe6b64` appended the 4 `dtrace4` rows, P2-14a `b19692f` appended
   the 4 `dtrace5` rows, P2-14b `47a36bb` appended the `gmrot` + 4 `dtrace6`
   rows, P2-15a `51e0ab7` appended the 4 `dtrace7` rows and P2-15b `e75d75b`
   appended the 4 `dtrace8` rows; sha256
   08E16982...4DF8DD at P2-12c2 ->
   297C3CF9...BA01D4 at P2-13a -> E0EA4640...A5820 at P2-13b ->
   7A71446C...F5F1C16 at P2-14a -> 5DE2B78C...3CCD33 at P2-14b ->
   D60A23D9...1F73F1 at P2-15a -> 848C7B3B...941B1F at P2-15b), replayed
   by `src/l16_rdo/tests/test_rdo_golden.cpp`, `test_mode_config.cpp`,
   `test_md_inject.cpp`, `src/l17_inter/tests/test_p2_8_helpers.cpp` and
   `src/l17_inter/tests/test_p2_9_model_rd.cpp`,
   `src/l17_inter/tests/test_p2_12c_mask_golden.cpp` and l6
   `tests/test_p2_10_decision.cpp`, `tests/test_p2_11_grid_decision.cpp`
   `tests/test_p2_12_compound.cpp`, `tests/test_p2_12c_rate_bridge.cpp`,
   `tests/test_p2_13_motion_mode.cpp`, `tests/test_p2_14a_gm.cpp`,
   `tests/test_p2_14b_gm_rot.cpp`, `tests/test_p2_15_ifs.cpp` and
   `tests/test_p2_15_ii.cpp`;
   P2-7 added the `ic_ctx`/`ic_cidx` and
   `icf_cost`/`icf_reftype`/`icf_swrate`/`icf_comprate` row families; P2-8a
   added the 18 `mrc_curv` rows; P2-9a `826738b` added the 18 `mrd_sb`
   rows; P2-10a `abda317` added the 6 `dtrace` rows (P2-10b `b84c009`
   re-measured case 0 over border-extended reference planes); P2-11a
   `efc5168` added the 4 `dtrace2` rows (the P2-11a paragraph above calls
   `emit_inter_grid_decision` Section 15; measured at `0f7e725` the file
   has no Section 15 banner there - `emit_inter_grid_decision` is appended
   after Section 14, and the first Section 15 banner is P2-12a's
   (`main_rdo.c:1974` at `a288161`); P2-8b
   `35a6133`, P2-9b `7f1d768`, P2-10b, P2-10c and P2-11b added no rows and
   P2-8b/P2-9b/P2-10c/P2-11b touched no generator files other than the
   P2-10b case-0 fixture). P2-12a `a288161` added the 12 `refs` rows
   (cases 0-11, lines 6,502-6,513 at `a288161`/`6257c43`) and 4 `cmp` rows
   (cases 12-15, lines 6,514-6,517) in `main_rdo.c` Section 15
   `emit_inter_refs_compound` (:2115 `refs_emit`, :2148 `cmp_emit`, :2226
   `emit_inter_refs_compound`, call :2295 at `a288161`; +307 lines; the
   `extract_rdo.ps1`/`rdo_shims.h`/`svt_rdo_gen.c` triple unchanged); P2-12b
   `6257c43` added `cmp` case 16 (line 6,518; `candsC[7]`, +20 lines;
   `main_rdo.c` 2,317 lines at `6257c43`). P2-12c `440d4ce` added Section 16
   `emit_uni_comp_ref_defaults` (32 rows: 3 `uni_dflt_cdf`, 5 `uni_crt_dflt`,
   3 `uni_dflt_rate`, 5 `uni_crt_rate`, 16 `uni_refbits`; lines 6,519-6,550)
   and re-baselined 567 existing rows (first changed line 5,125); generator
   `extract_rdo.ps1` +7 / `svt_rdo_gen.c` +7 (`default_uni_comp_ref_cdf`,
   `:4085-4090` at `440d4ce`) / `rdo_shims.h` +5/-1 / `main_rdo.c`
   +86/-4 (`emit_uni_comp_ref_defaults` :2322, call :2397 at `440d4ce`),
   `main_rdo.c` 2,399 lines. P2-12d `fe87e45` added Section 17
   `emit_inter_masked_compound` (call :2430; +33 lines; `main_rdo.c` 2,432
   lines) emitting `cmp` 17 at line 6,551; no extract/shim edit. P2-12c2
   `c19fbc4` added Section 18 `emit_inter_mask_pick` (`piSegFixture` :2447,
   emit :2484, call :2538; +108 lines; `main_rdo.c` 2,540 lines) emitting
   10 `pi_seg` rows at 6,552-6,561; `svt_rdo_gen.c` +168 (7 extracts),
   `extract_rdo.ps1` +17, `rdo_shims.h` +27. All three are exact byte-prefix
   chains on `expected_rdo.txt` after the 12c re-baseline (659,338 B and
   659,841 B prefixes). `svt_rdo_gen.c` append-only edits leave all old
   lines unchanged (common byte prefix 192,789 of 192,790 B at 12c; 193,199
   of 193,200 B at 12c2 - the old trailing blank line is the separator).
   P2-13a `3c74270` added no extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c`
   134,015 -> 140,355 B / 2,540 -> 2,669 lines (+129) appends `Dt3Cand`
   :1986, `dt3_emit` :1991 and `emit_inter_grid_obmc_decision` :2050 at
   :1973-2099 (measured: no Section 19 banner; after the P2-11 grid rows and
   before the Section 15 banner; called LAST at :2667) emitting the 4
   `dtrace3` rows at 6,562-6,565 (43/43/63/63 tokens; compiled-SVT costs,
   replay in l6 `test_p2_13_motion_mode.cpp`). P2-13b `2fe6b64` added no
   extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c` 140,355 -> 147,103 B /
   2,669 -> 2,800 lines (+131) appends `dt4_emit` :2112 and
   `emit_inter_grid_warped_decision` :2173 at :2101-2229 (after the
   `dtrace3` block, before the Section 15 banner :2349; called :2915),
   emitting the 4 `dtrace4` rows at 6,566-6,569 (43/83/83/83 tokens; nc
   2/6/6/6 = 20 candidates measured; COUNT NOTE: the message's "26
   candidates" does not match the rows or its own cost lists).
   P2-14a `b19692f` added no extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c`
   147,103 -> 153,075 B / 2,800 -> 2,918 lines (+118) appends `dt5_emit`
   :2242 and `emit_inter_grid_gm_decision` :2299 at :2231-2347 (after the
   `dtrace4` rows, before the Section 15 banner :2349; called :2916),
   emitting the 4 `dtrace5` rows at 6,570-6,573 (53/43/43/43 tokens; nc
   3/2/2/2 = 9 candidates measured; COUNT NOTE: the message's "11
   candidates" does not match the rows or its own cost lists). P2-14b
   `47a36bb` added no extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c`
   153,075 -> 159,894 B / 2,918 -> 3,049 lines (+131) appends `dt6_emit`
   :2363 and `emit_inter_grid_gm_rot_decision` :2420 at :2349-2477 (after the
   `dtrace5` rows, before the Section 15 banner now at :2478-2479; called
   :3047), emitting the `gmrot` header row at 6,574 (18 tokens) and the 4
   `dtrace6` rows at 6,575-6,578 (53/53/53/53 tokens; nc 3/3/3/3 = 12
   candidates measured; the message's "12 measured candidates" matches).
   P2-15a `51e0ab7` added no extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c`
   159,894 -> 169,183 B / 3,049 -> 3,234 lines (+185) appends `dt7_emit`
   :2543 and `emit_inter_grid_ifs_decision` :2607 at :2487-2661 (after the
   `dtrace6` rows, before the Section 15 banner now at :2663; called :3232;
   anchors at `51e0ab7`), emitting the 4 `dtrace7` rows at 6,579-6,582
   (46/35/46/46 tokens; layout `dtrace7 leaf lambda nc meMv meFpMv meSad
   modeCtx refMvCount ov ifsc` + w0..w3 + nrc0..nrc7 + 10-token candidates
   `mode rf0 rf1 mv0 pred0 drl mm npr filt lumaDist` x nc + `chosen` + costs
   x nc; nc 2/1/2/2 = 7 candidates measured, matching the message). The
   `dtrace7` emitter captures the real `switchable_interp_fac_bits` table
   before the 777 sentinel (`:368`/`:1721`) and restores it for its rows
   (`:2612-2613`), then re-poisons `[0][0] = 777` (`:2659-2660`).
   P2-15b `e75d75b` added no extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c`
   169,183 -> 176,433 B / 3,234 -> 3,374 lines (+140) appends `dt8_emit`
   :2683 and `emit_inter_grid_ii_decision` :2745 at :2663-2800 (after the
   `dtrace7` rows, before the Section 15 banner now at :2801-2802; called
   :3372; anchors at `e75d75b`), emitting the 4 `dtrace8` rows at 6,583-6,586
   (83/53/53/53 tokens; layout `dtrace8 leaf lambda nc meMv meFpMv meSad
   modeCtx refMvCount ov` + w0..w3 + nrc0..nrc7 + 14-token candidates
   `mode rf0 rf1 mv0 pred0 drl mm npr filt iiUsed iiMode useWedge iiWedge
   luma` x nc + `chosen` + costs x nc; nc 4/2/2/2 = 10 candidates measured,
   matching the message). The `dtrace8` fast-cost oracle runs with
   `g_scs.seq_header.enable_interintra_compound = 1`, regular filter and the
   real default II CDF tables. The `main_rdo.c` 3,374 lines / 176,433 B are
   the P2 close count (anchors at `e75d75b`). P3-10 `8a5fcc3` added no
   extract/shim/`svt_rdo_gen.c` edit: `main_rdo.c` 176,433 -> 186,111 B /
   3,374 -> 3,431 lines (+63/-6; anchors at `8a5fcc3`: `dtrace8` leaf-3
   fixture `:2789-2801`; Section 19 comment `:3351-3367`,
   `emit_p3_10_dtrace9` `:3368`, rows `:3370-3398`, call `:3429`), emitting
   the 29 `dtrace9` rows at 6,587-6,615 (layout in
   `docs/provenance.md`; `70/72/74/76/80` tokens for nc 1/2/3/4/6; cases 0
   A, 1-4 B, 5-8 D, 9-12 D2, 13-16 E, 17-20 E2, 21-24 F1, 25-28 F2;
   `chosen` != `fastChosen` only on cases 27/28) and moving `dtrace8` row 3
   at 6,586 (artifact F2 BR; old and new rows in `docs/provenance.md`).
   `expected_rdo.txt` 665,380 -> 672,981 B / 6,586 -> 6,615 lines; replay:
   the l6 P2-10/11/13/14a/14b/15_ifs/15_ii tests include the new
   `tests/p3_10_dtrace9.h` (`DT9_CHECK`; `P3_DTRACE9_DUMP=1` re-dumps).

8. `golden_p3rd.exe` (G-P3RD, P3-1 `6bbd2f3`; P3-2 `8ffa80f`; P3-2b
   `e65830b`; P3-3 `ecbf2b6`; P3-4 `2ef76a3`; P3-5 `5d2778d`; P3-6
   `27fa48a`; P3-7a `964107d`; P3-7b `fae3c5d`; P3-8a `7fc81f1`; P3-9a
   `66765be`; P3-10 `8a5fcc3`; P3-9b `016b5d7`) dumps the full-RD cost, coefficient-cost, context-generation,
   full-loop, full-mode-decision, DCT-only TX-search, default tx-CDF,
   mode-decision-config, CFL, partition-search and partition-tree goldens;
   `expected_p3rd.txt` is 1,154 rows / 118,071 B ASCII+LF at `016b5d7`
   (sha256
   E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA;
   P3-9b appended 42 `part_tree` rows at 1113-1154, first 1,112 rows /
   100,578 B byte-identical; live re-run at this docs pass: 118,071 B / same
   sha256 / diff 0; at `8a5fcc3` the file was 1,112 rows / 100,578 B sha256
   93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8;
   P3-10 changed 21 rows and added/removed none; at `66765be` the file was 1,112
   rows / 100,566 B sha256
   001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A;
   Lead-verified diff 0 at `66765be`; the 91,495-byte P3-8a prefix is
   byte-identical at
   `66765be`; at `7fc81f1` the file was 1,021 rows / 91,495 B sha256
   4656DB8B...282449C9; the `964107d` snapshot was 412 rows / 44,628 B
   sha256 2B97AB04...3F53ECB). Row-family ledger: P3-1 `6bbd2f3` 59 rows / 9,981 B
   sha256 341C8623319FF6DDDC7838C671A38C51C4A6D43ABC93D7A7A1E3234E258D9DE8;
   P3-2 `8ffa80f` appended 12 `rd_quad` rows at 60-71 -> 71 rows / 10,701 B
   sha256 F54316AA45ACD60C6F8021E4C9A38E350F0F8D0D895E194F172FE01F52488930
   (9,981-byte prefix byte-identical); P3-2b `e65830b` appended 184 rows at
   72-255 (`txb` 95, `txb_pd0` 76, `txb_comp` 5, `txb_upd` 8) -> 255 rows /
   21,819 B sha256
   866689978ACF627B15567F102A35F6106438D5CB2C5FA8B36AB39AA1AF5D4844
   (10,701-byte prefix byte-identical); P3-3 `ecbf2b6` appended 24 rows at
   256-279 (`ctxgen`) -> 279 rows / 24,183 B sha256
   B0B16575774F61EB85A03AC1FC340C398F37E37B8CE2C7AA8C0C1DD686A21175
   (21,819-byte prefix byte-identical); P3-4 `2ef76a3` appended 30 rows at
   280-309 (`fl_recon_luma` 5, `fl_recon` 5, `fl_tx` 6, `fl_loop` 14) -> 309
   rows / 27,418 B sha256
   9D067E338DC6997856FA7F12CE12FF9857B65D1170F450FCBB8C1B6C7964ED32
   (24,183-byte prefix byte-identical); P3-5 `5d2778d` appended 31 rows at
   310-340 (`full_md_drl` 12, `full_md` 19) -> 340 rows / 34,388 B sha256
   880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F
   (27,418-byte prefix byte-identical; the 24,183-byte P3-3 prefix is
   byte-identical at `5d2778d`); P3-6 `27fa48a` appended 68 rows at 341-408
   (`tx_dct_only` 22, `tx_start_end` 19, `full_tx` 27) -> 408 rows / 44,492 B
   sha256 C6722D8A3782A55108213F83568AC05412E2284EB098957E457FE42F16AFCC70
   (34,388-byte prefix byte-identical); P3-7a `964107d` appended 4 rows at
   409-412 (`tx_cdf`) -> 412 rows / 44,628 B sha256
   2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB
   (44,492-byte prefix byte-identical; the 24,183-byte P3-3 prefix and
   34,388-byte P3-5 prefix are byte-identical at `964107d`); P3-7b `fae3c5d`
   appended 154 rows at 413-566 (`mode_cfg` 118, `coeff_lvl` 36) -> 566 rows /
   72,782 B sha256
   992BEB09BF98C941F58E01ABBBA66464E2F9C5B8273AA17991C1BA6324882223
   (44,628-byte prefix byte-identical); P3-8a `7fc81f1` appended 455 rows at
   567-1021 (`cfl_alpha` 256, `cfl_predict` 126, `cfl_ac` 7, `cfl_ac_comp` 7,
   `cfl_cost` 33, `cfl_pick` 6, `cfl_uvrate` 20) -> 1,021 rows / 91,495 B
   sha256
   4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9
   (72,782-byte prefix byte-identical; the 44,628-byte P3-7a prefix is also
   byte-identical at `fae3c5d`); P3-9a `66765be` appended 91 rows at
   1022-1112 (`part_ctx` 10, `part_rate` 47, `part_depth` 34) -> 1,112 rows
   / 100,566 B sha256
   001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A
   (91,495-byte prefix byte-identical at `66765be`); P3-10 `8a5fcc3`
   re-baselined 21 rows (same 1,112-row set; no new family): `fc_txsz` 0,
   13, 14; `fc_txsz_wrap` 1,2,4,5,6,7,8,9; `fc_full` 7..13,20; `full_tx`
   4,5 -> 100,578 B, sha256
   93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8 (every
   changed token a txfm-context output; ledger in `docs/provenance.md`; the
   91,495-byte P3-8a prefix is no longer a contiguous prefix because
   changed rows sit in rows 1-53 and 386-387); P3-9b `016b5d7` appended 42
   `part_tree` rows at 1113-1154 (first 1,112 rows / 100,578 B byte-identical
   at `016b5d7`) -> 1,154 rows / 118,071 B sha256
   E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA
   (33 families). Separate from G2
   (`golden_rdo`) and the
   main GATE: the P3-1 bodies need the reference TX domain (TX_SIZES 5,
   MAX_TX_CATS 4, TXFM_PARTITION_CONTEXTS 21) while G2's `rdo_shims.h` keeps
   the reduced 4/3/15 domain baked into the committed P2-6 rows. Files at
   `964107d`: `extract_p3rd.ps1` (323 lines / 24,967 B; `Emit-Block` calls
   158 = 145 at `5d2778d` + 13 P3-6; `Emit-Lines-To` 4),
   `extract_tx_cdfs.ps1` (new, 95 lines / 4,608 B; copies the two reference
   tables into the l7 `.inc` files + the oracle's independent
   `tx_cdfs_ref.inc`, 18 lines / 1,285 B, included at `main_p3rd.c:249`) ->
   `svt_p3rd_gen.c` (6,752 lines / 6,260 non-blank / 399,046 B LF-only;
   5,708 / 5,291 / 341,079 at `5d2778d`; 5,426 / 326,758 at `2ef76a3`;
   3,738 / 236,535 at `1caa85a`), `p3rd_shims.h` (1,048 lines / 50,250 B;
   976 / 47,088 at `5d2778d`; 846 / 40,923 at `2ef76a3`; 572 / 25,080 at
   `1caa85a`), `main_p3rd.c` (2,974 lines / 147,368 B; 2,382 / 115,567 at
   `5d2778d`; 1,970 / 91,950 at `2ef76a3`; 1,333 / 61,901 at `1caa85a`;
   anchors at `964107d`: header comment :1-123, `#include "p3rd_shims.h"`
   :149, `#include "svt_p3rd_gen.c"` :242, `#include "tx_cdfs_ref.inc"` :249,
   Sections 1-10 anchors unchanged from `1caa85a` (`init_rate_tables` :143,
   Section 4 `emit_full_pd0` :629, Section 5 `init_quad_planes` :676,
   `emit_rd_quad` :720, P3-2b `init_default_rate_tables` :792,
   `fill_txb_coeff` :820, `txb_prepare` :838, `txb_eob_grid` :869, Section 6
   `emit_txb` :879, Section 7 `emit_txb_pd0` :948, Section 8
   `emit_txb_comp` :1000, `hash_txb_cdfs` :1058, Section 9 `emit_txb_upd`
   :1093, Section 10 `emit_ctxgen` :1182, print :1313), Sections 11-12
   anchors at `964107d` = the `5d2778d` anchors +7 (P3-6 header comment grew
   7 lines): Section 11 banner :1442, `emit_fl_recon_luma` :1668,
   `emit_fl_recon` :1719, `emit_fl_tx` :1796, `emit_fl_loop` :1846, Section
   12 banner :1945, `emit_full_md_drl` :1962, column comment :1986-2012,
   `emit_full_md` :2013, `emit_full_loop` :2877, `main` :2950-2974; Section
   13 banner :2360, `emit_tx_dct_only` :2531, `emit_tx_start_end` :2604,
   `emit_full_tx` :2695, `n8_w/n8_h` reset :2766-2769; Section 14 banner
   :2893, `emit_tx_cdf` :2913, call :2972; the `5d2778d` anchors were header
   comment :1-123, P3-4 fixture banner :125-148, `#include "p3rd_shims.h"`
   :149, `#include "svt_p3rd_gen.c"` :242, Sections 1-10 anchors as above,
   Section 11 banner :1435, `emit_fl_recon_luma` :1661, `emit_fl_recon`
   :1712, `emit_fl_tx` :1789, `emit_fl_loop` :1839, Section 12 banner :1938,
   `emit_full_md_drl` :1955, column comment :1979-2005, `emit_full_md`
   :2006, `emit_full_loop` :2347, `main` :2362-2382; the `1caa85a` anchors
   were header comment :1-123, `#include
   "svt_p3rd_gen.c"` :125, `init_rate_tables` :143, Section 4
   `emit_full_pd0` :629, Section 5 `init_quad_planes` :676, `emit_rd_quad`
   :720, P3-2b `init_default_rate_tables` :792, `fill_txb_coeff` :820,
   `txb_prepare` :838, `txb_eob_grid` :869, Section 6 `emit_txb` :879,
   Section 7 `emit_txb_pd0` :948, Section 8 `emit_txb_comp` :1000,
   `hash_txb_cdfs` :1058, Section 9 `emit_txb_upd` :1093, Section 10
   `emit_ctxgen` :1182 (print :1313), `main` :1317-1333; the `8ffa80f`
   anchors header :1-51, Section 1 :133, Section 5 :604/:648/:680, `main`
   :684-693 remain `8ffa80f` anchors - the header comment grew in P3-2b
   and P3-4, shifting the later sections), and
   `expected_p3rd.txt`; target added in `tools/golden_gen/CMakeLists.txt`
   (`/GS-`, MSVC).
   At `7fc81f1` (after P3-7b/P3-8a): `extract_p3rd.ps1` 384 lines /
   30,272 B (`Emit-Block` calls 196 = 158 at `964107d` + 22 P3-7b + 16
   P3-8a; `Emit-Lines-To` 4 calls; file table adds `enc_mode_config.c` `:50`,
   `md_config_process.c` `:51`, `cfl_c.c` `:52`, `intra_prediction.c` `:53`,
   `intra_prediction.h` `:54`), `svt_p3rd_gen.c` 8,606 lines / 7,977
   non-blank / 480,948 B LF-only (8,080 / 7,497 / 453,993 at `fae3c5d`),
   `p3rd_shims.h` 1,352 lines / 64,076 B (1,262 / 59,411 at `fae3c5d`),
   `main_p3rd.c` 4,262 lines / 194,117 B (3,830 / 174,496 at `fae3c5d`;
   anchors at `7fc81f1`: Section 15 banner `:2984`, `mcBase` `:3081`,
   `mc_emit` `:3128`, `emit_mode_cfg` `:3300`, `emit_coeff_lvl` `:3798`,
   Section 16 comment `:3018-3061`, `fill_cfl_rate_families` `:270`,
   `emit_cfl_alpha` `:3899`, `emit_cfl_predict` `:3915`, `emit_cfl_ac`
   `:3952`, `emit_cfl_ac_comp` `:4022`, `fl_cfl_cost_setup` `:4059`,
   `emit_cfl_cost` `:4085`, `emit_cfl_pick` `:4125`, `emit_cfl_uvrate`
   `:4157`, `main` `:4229-4262`; the `964107d` anchors above remain the
   `964107d` ones - P3-7b/P3-8a grew the header comment and appended the
   sections, shifting later lines). Row families: `fc_txsz` 20,
   `fc_txsz_wrap` 12,
   `fc_full` 21, `fc_full_pd0` 6, `rd_quad` 12, `txb` 95, `txb_pd0` 76,
   `txb_comp` 5, `txb_upd` 8, `ctxgen` 24, `fl_recon_luma` 5, `fl_recon` 5,
   `fl_tx` 6, `fl_loop` 14, `full_md_drl` 12, `full_md` 19, `tx_dct_only` 22,
   `tx_start_end` 19, `full_tx` 27, `tx_cdf` 4, `mode_cfg` 118, `coeff_lvl`
   36 (P3-7b, Section 15), `cfl_alpha` 256, `cfl_predict` 126, `cfl_ac` 7,
   `cfl_ac_comp` 7, `cfl_cost` 33, `cfl_pick` 6, `cfl_uvrate` 20 (P3-8a,
   Section 16), `part_ctx` 10, `part_rate` 47, `part_depth` 34 (P3-9a,
   Section 17) = 32 families / 1,112 rows. Replayed by
   `src/l16_rdo/tests/test_p3_1_full_cost.cpp` (7 cases),
   `src/l6_pipeline/tests/test_p3_2_rd_dist.cpp` (2 cases / 106
   assertions), `src/l6_pipeline/tests/test_p3_2b_txb.cpp` (6 cases / 889
   assertions at `7fc81f1`; 882 at `fae3c5d`; 879 at `964107d`; 875 at
   `e65830b`), `src/l6_pipeline/tests/
   test_p3_3_ctxgen.cpp` (2 cases / 401 assertions),
   `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (P3-4 8 cases / 417
   assertions at `964107d`; 401 at `2ef76a3`; P3-8 adds 8 cases / 1,982
   assertions under the P3-8 filter at `7fc81f1`), `src/l6_pipeline/tests/
   test_p3_5_full_md.cpp` (2 cases / 1,325 assertions),
   `src/l6_pipeline/tests/test_p3_6_full_tx.cpp` (3 cases / 1,062
   assertions), `src/l6_pipeline/tests/test_p3_7_tx_cdfs.cpp` (2 cases / 114
   assertions), `src/l16_rdo/tests/test_p3_7b_mode_cfg.cpp` (4 cases /
   7,656 assertions; 425 lines / 19,526 B at `7fc81f1`) and
   `src/l6_pipeline/tests/test_p3_9_partition.cpp` (4 cases / 958
   assertions; 405 lines / 18,613 B; 388 non-blank at `66765be`; 406 lines
   / 18,669 B / 389 non-blank at `016b5d7`).
   P3-9b adds `src/l6_pipeline/tests/test_p3_9b_partition_tree.cpp` (2 cases
   / 2,797 assertions; 532 lines / 25,770 B; 515 non-blank at `016b5d7`) for
   Section 18; row-count cases pin 33 tags + `part_tree` 42 in
   `test_p3_1_full_cost.cpp`, `test_p3_7b_mode_cfg.cpp`,
   `test_p3_2b_txb.cpp` and `test_p3_4_full_loop.cpp`.
   `main_p3rd.c` is the only TU (`#include
   "svt_p3rd_gen.c"`; `#include "tx_cdfs_ref.inc"`).
   At `66765be` (after P3-9a): `extract_p3rd.ps1` 406 lines / 32,061 B
   (`Emit-Block` calls 208 = 196 at `7fc81f1` + 12 P3-9a; `Emit-Lines-To` 4;
   P3-9a comment `:378-387`, 12 bodies `:388-399`), `svt_p3rd_gen.c` 9,003
   lines / 8,334 non-blank / 499,790 B LF-only, `p3rd_shims.h` 1,527 lines /
   72,809 B, `main_p3rd.c` 4,838 lines / 220,402 B (anchors at `66765be`:
   Section 17 comment `:4239-4280`, rate families `:300-308`, fixture state
   `:4291`, hooks `:4315-4361`, `emit_part_ctx` `:4363`, `emit_part_rate`
   `:4404`, `emit_part_depth` `:4521`, `main` `:4802-4838`; the `7fc81f1`
   anchors above remain the `7fc81f1` ones - P3-9a grew the header comment
   and appended Section 17, shifting later lines). Row families:
   `part_ctx` 10, `part_rate` 47, `part_depth` 34 (P3-9a, Section 17) are
   the three new tags (32 families / 1,112 rows); the Section 17 banner
   comment at `main_p3rd.c:4255` says "part_depth x20" while 34 rows are
   emitted. Replay: new `src/l6_pipeline/tests/test_p3_9_partition.cpp`
   (`:205` part_ctx, `:235` part_rate, `:268` part_depth, `:376`
   discriminators; explicit pins `:255-265`); row-count cases 29 -> 32 tags +
   `part_ctx` 10 / `part_rate` 47 / `part_depth` 34 in
   `test_p3_1_full_cost.cpp`, `test_p3_2b_txb.cpp`,
   `test_p3_7b_mode_cfg.cpp` and `test_p3_4_full_loop.cpp`.
   At `8a5fcc3` (after P3-10): `extract_p3rd.ps1` 406 lines / 32,061 B
   (unchanged), `svt_p3rd_gen.c` 9,003 lines / 8,334 non-blank / 499,790 B
   LF-only (unchanged), `p3rd_shims.h` 1,527 lines / 72,809 B (unchanged),
   `main_p3rd.c` 4,845 lines / 220,856 B (+18/-11; anchors at `8a5fcc3`: n8
   fixture sites `:423-424`, `:506-507`, `:659-660`, `:2817-2818`;
   Section 17 comment `:4246-4287`, banner `:4262` "part_depth x34"; the
   `66765be` anchors above remain `66765be` anchors). `expected_p3rd.txt`
   100,578 B / 1,112 rows, sha256
   93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8; 21
   rows re-baselined by the n8 `>> 2` fix (`fc_txsz` 0,13,14; `fc_txsz_wrap`
   1,2,4,5,6,7,8,9; `fc_full` 7..13,20; `full_tx` 4,5), 0 rows added or
   removed; row families unchanged (32 families / 1,112 rows). The changed
   rows are replayed by the existing `test_p3_1_full_cost.cpp` cases and the
   l6 `test_p3_6_full_tx.cpp` TX row replay; no new `golden_p3rd` test or
   row family was added at `8a5fcc3` (the new `p3_10_dtrace9.h` header
   belongs to `golden_rdo`). Live re-run at this docs pass: 100,578 B / same
   sha256 / diff 0.
   At `016b5d7` (after P3-9b): `extract_p3rd.ps1` 424 lines / 33,589 B
   (`Emit-Block` calls 217 = 208 at `8a5fcc3` + 9 P3-9b; comment `:401-408`,
   nine bodies `:409-417`), `svt_p3rd_gen.c` 9,581 lines / 8,840 non-blank /
   529,490 B LF-only (P3-9b bodies `:9005-9580`, banner `:9004`), `p3rd_shims.h` 1,608
   lines / 76,929 B (`+87/-6`), `main_p3rd.c` 5,500 lines / 254,381 B
   (anchors at `016b5d7`: Section 18 comment `:4820-4856`, `PT_NODES` `:4857`,
   `PartTreeFx` `:4861`, `PartTreeCase` `:4869`, `pt_defaults` `:4894`,
   `pt_build` `:4918`, `pt_emit` `:4994`, `emit_part_tree` `:5177`, cases
   `:5180-5460`, call `:5498`, `p3rd_part_node_geom[21]` `:4308`,
   `g_partDepthBias` `:4300`; the `8a5fcc3` anchors above remain the
   `8a5fcc3` ones - P3-9b grew the Section 14-17 banner comments and appended
   Section 18, shifting later lines). `expected_p3rd.txt` 118,071 B / 1,154
   rows, sha256
   E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA;
   P3-9b appended 42 `part_tree` rows at 1113-1154 (first 1,112 rows /
   100,578 B byte-identical), 0 rows changed or removed. Row families: 33
   families / 1,154 rows; the Section 18 layout (142 values + tag: 79
   inputs, 63 outputs) and the 42-row table are in `docs/provenance.md`.

9. `golden_p4hdr.exe` (G-P4HDR, P4-1 `56afbc2`, 2026-12-18) dumps the 12
   new header-parameterization cells; its output is diffed against
   `expected_p4hdr.txt` (12 rows / 1,155 B ASCII+LF at `4ccbca6`, sha256
   `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`;
   separate from the main GATE, G2, G4 and P3RD). The target is
   `main_p4hdr.c` (23 lines / 22 non-blank / 1,121 B; `#include
   "composition.c"`; `main` calls `svtd_p4_drive`); the writer is the
   independent spec-order walk in `composition.c:8389-8636` (`SvtdP4Cell`
   `:8389`, `svtd_p4_sps_payload` `:8416`, `svtd_p4_frame_header` `:8463`,
   `svtd_p4_write_sps` `:8543`, `svtd_p4_frame_obu` `:8555`,
   `svtd_p4_drive` `:8575`, 12 cells `:8589-8614`), which calls no l7/l8
   code. The 12 cells cover what the 21 committed artifacts do not:
   128x64 / 192x128 / 176x144 geometry (incl. non-power-of-two SPS max
   dims), render-size != frame (96x48 over 128x64), superres denominators
   9/12/16 and 8-with-enable_superres, mono at 128x64 and 176x144, q0
   color (coded_lossless header), and a 2-frame all-intra stream
   (`still_picture=0`): rows `kf_128x64_q100` 25 B, `kf_192x128_q100`
   24 B, `kf_176x144_q100` 26 B, `kf_128x64_render96x48_q100` 28 B,
   `kf_128x64_sr9_q100` 24 B, `kf_128x64_sr12_q100` 23 B,
   `kf_128x64_sr16_q100` 23 B, `kf_128x64_sr8_on_q100` 23 B,
   `kf_128x64_mono_q100` 23 B, `kf_64x64_420_q0` 20 B,
   `kf2_128x64_q100` 35 B, `kf_176x144_mono_q100` 23 B. Replayed full-stream
   by `src/l8_bitstream/tests/test_p4_1_header_config.cpp:886` (`P4-1:
   generic writer matches the independent svtd_p4 walk on the new cells`).
   Live re-run at this docs pass: `build\tools\golden_gen\Release\
   golden_p4hdr.exe` -> 1,155 B / 12 rows / same sha256 / diff 0. Guards at
   `4ccbca6`: main GATE 442 / 920,805 B sha256
   `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B` diff
   0; `expected_rdo` 6,615 / 672,981 B sha256
   `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F` diff
   0; `expected_p2search` 665 / 60,034 B sha256
   `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959` diff
   0; `expected_p3rd` 1,154 / 118,071 B sha256
   `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA` diff
   0; 21 `.obu` + 10 recon raws byte-identical (F2 323 B sha
   `5D47245B...36D013EE`). Note: the P4-1 commit message and design note
    say `expected_p4hdr.txt` is 1,143 B; the blob at `56afbc2` and `4ccbca6`
    is 1,155 B (measured; live binary reproduces 1,155 B).

   At `4d79008` (P4-2 `b13fa88` + P4-3 `4d79008`; the P4-1 paragraph above
   stays anchored at `4ccbca6`): `golden_p4hdr` gains the 13th cell
   `kf_sps720p_64x64_q100` (SPS max 1280x720, `seq_level_idx` 8 = level
   4.0, tier 0, 64x64 coded frame fso=1): `expected_p4hdr.txt` 12 -> 13
   rows / 1,155 -> 1,261 B / sha256
   `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`, first
   12 rows byte-identical. `SvtdP4Cell` gains `seq_level_idx`/`seq_tier`
   (`composition.c:8400-8403`), `svtd_p4_sps_payload` writes the 5-bit
   level and the tier bit when major > 3 (`:8428-8431`), the walk spans
   `:8389-8648` (`svtd_p4_drive` `:8582`, 13 cells `:8597-8626`; 13th
   `:8622-8625`); `main_p4hdr.c` unchanged (23 / 22 / 1,121 B); replay
   case at `test_p4_1_header_config.cpp:899` (6 cases / 481 assertions;
   live re-run at this docs pass: 6/6 / 481). Live re-run of
   `golden_p4hdr` at this docs pass -> 1,261 B / 13 rows / same sha256 /
   diff 0. Guards at `4d79008`: six golden oracles diff 0 (main GATE 442 /
   920,805 B; rdo 6,615 / 672,981 B; p2search 665 / 60,034 B; p3rd 1,154 /
   118,071 B; p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B); 27 `.obu` + 15 raws
   clean.
10. `golden_p4lvl.exe` (G-P4LVL, P4-2 `b13fa88`, 2026-12-18) dumps the 52
    level-derivation rows from the compiled-SVT extracts; its output is
    diffed against `expected_p4lvl.txt` (52 rows / 2,462 B ASCII+LF at
    `4d79008`, sha256
    `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`;
    separate from the main GATE, G2, G4, P3RD and P4HDR). The target is
    `main_p4lvl.c` (116 lines / 112 non-blank / 5,323 B; `#include
    "svt_p4lvl_gen.c"`; 52-row table `:30-85`; row emit `:87-115`); the
    extracts are `svt_p4lvl_gen.c` (148 / 144 / 6,706 B) generated VERBATIM
    by `extract_p4lvl.ps1` (77 / 67 / 3,479 B) from `entropy_coding.c:
    101-109` (`does_level_match`) and `:111-234` (`set_bitstream_level_tier`)
    with the minimal carriers in `p4lvl_shims.h` (49 / 42 / 1,734 B); no
    textual substitution. Row layout `<id> <maxW> <maxH> <fps>
    <explicitLevel> <major> <minor> <tier> <op>`, where `explicitLevel` is
    the reference `static_config.level` encoding (0 = derive, 20..63 =
    major*10+minor) and `op` = number of the 32 operating points that
    received the identical `{level, tier}` (32). The 52 rows cover the
    chain 2.0..6.2, luma-pel / dim-mult / display-rate boundaries, `{9, 3}`
    -> seq_level_idx 31 (8192x4352@121) and explicit
    20/23/30/33/40/41/43/50/53/60/62/63 overrides (full table in
    `tools/golden_gen/README.md` P4-2 and `docs/provenance.md`). Replayed
    against the l7 port by `src/l7_entropy/tests/test_p4_2_level.cpp`
    (3 cases / 539 assertions; `:52`, `:94`, `:115`) and against the l8
    generic writer's SPS level bits by
    `src/l8_bitstream/tests/test_p4_2_level.cpp` (2 cases / 47 assertions
    live; the message's "51" is the net l8 delta incl. +4 from the 13th
    P4-1 cell; `:43`, `:136`). Live re-run at this docs pass: 2,462 B / 52 rows / same
    sha256 / diff 0. Separate from the main GATE (expected_primitives.txt
    stays 442 lines / 920,805 B).

   At `fbd3866` (P4-3 tail `fbd3866`, 2026-12-18 06:15:07 -0500) the golden
   set does not move: no generator file changes (only `tools/golden_gen/
   README.md` in the docs pass), the six goldens stay byte-identical and
   diff 0 - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 /
   672,981 B sha `53897685...803FDF0F`; p2search 665 / 60,034 B sha
   `1873FD26...025959`; p3rd 1,154 / 118,071 B sha `E8D2572B...C510DA`;
   p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl 52 / 2,462 B sha
   `5C281624...63A75E15`. Oracle counts: 29 `.obu` + 17 raws at `fbd3866`
   (27/15 at `4d79008`; 22/10 after P4-2; 21/10 at `4ccbca6`): P4-3 tail
   adds `structural_keyframe_176x144.obu` 7,315 B sha `193CE232...7145522C`
   + `keyframe_176x144_recon.raw` 38,016 B sha `7B8A7EAD...79FDD090` and
   `structural_keyframe_1280x720.obu` 241,216 B sha `50668072...9FCE6377`
   + `keyframe_1280x720_recon.raw` 1,382,400 B sha `456EBF84...F8EC4A88`;
   old 27 `.obu` + 15 old raws byte-identical (`git diff 4d79008 fbd3866 --
   src/l8_bitstream/tests/goldens` = 4 added binaries); matrix PASS 39 FAIL
   0 SKIP 0 (A 21, B 15, C 3; new B-14 `artifact_grid_176x144`, B-15
   `artifact_grid_1280x720`; script 382 / 365 / 24,050 B sha
   `6F0832B6...874F2C`; doc 68 / 58 / 13,961 B sha `DE086373...85CBE7`);
   ctest 21/21 @ 377.44 s (commit-message; Lead ran filtered 3/3 and the
   matrix PASS 39; this docs pass re-ran the l6/l7/l8/cli/l19 exes live).

   At `03c417d` (P4-3b slice 1 `c1d6ca4` 06:29:29 -0500 + slice 2 `03c417d`
   06:57:22 -0500) the golden set does not move either: no generator code or
   expected file changes in either commit (`git diff fbd3866 03c417d --
   tools/golden_gen` = README only, from the docs commits between them), the
   six goldens stay byte-identical and diff 0 - GATE 442 / 920,805 B sha
   `8F022E82...AB7C2B`; rdo 6,615 / 672,981 B sha `53897685...803FDF0F`;
   p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B
   sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`;
   p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. Oracle counts: 29 `.obu` +
   17 raws at `03c417d` (same counts as `fbd3866`; B re-baselined in place):
   `structural_inter_search64_g32.obu` 236 B sha `EFB41736...4F4046` -> 209 B
   sha `54E66FE7...A9ACB26` + `inter_search64_g32_recon.raw` sha
   `E5505760...F508FC` -> `30ABD04D...561DD7`; 28 other `.obu` + 16 other
   raws, 9 keyframes and forced `structural_inter_64*` byte-identical (`git
   diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = the 2 B binaries
   only); dtrace2..9 unmoved; matrix PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3;
   A-13 209; Lead re-ran PASS 39; script unchanged 382 / 365 / 24,050 B sha
   `6F0832B6...874F2C`; doc 68 / 58 / 13,961 B sha `80BEAAD5...66B75D`);
   ctest 21/21 @ 376.93 s (381.04 s at `c1d6ca4`; Lead ran filtered 4/4);
   l7 110/110 / 108,250; l19 28/28 / 83,975 (-54); l6/l8/cli unchanged at
   432/432, 51/51, 10/10. This docs pass re-ran l6/l7/l8/cli exes and
   `verify_decode4 -InterSearch2 64` live; l19 was not re-run from a
   `03c417d` exe (worktree exe rebuilt for D/D2 WIP gives 83,888).

   At `68a919d` (P4-3b slice 3, 2026-12-18 07:11:08 -0500) the golden set does
   not move: no generator code or expected file change (68a919d touches no
   tools/ file), the six goldens stay byte-identical and diff 0 - GATE 442 /
   920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,981 B sha
   `53897685...803FDF0F`; p2search 665 / 60,034 B sha `1873FD26...025959`;
   p3rd 1,154 / 118,071 B sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha
   `1AC9FC80...0C677A`; p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. Oracle
   set: 29 `.obu` + 17 raws at `68a919d` (same counts; D..F2 re-baselined in
   place): `structural_inter_search64_obmc.obu` 225 B sha `477738F3...87CF74B`;
   `..._warped.obu` 261 B sha `DE381FFA...AFE8BF`; `..._gm.obu` 962 B sha
   `05F29FE3...061129`; `..._gm_rot.obu` 1,165 B sha `93282BCB...0D50B2`;
   `..._ifs.obu` 209 B sha `4221EFCC...A76CA`; `..._interintra.obu` 307 B sha
   `DCE37900...2ECFFE`; the six recon raws change at F1 (obmc `AC5561A2...`,
   warped `FCCACEE3...`, gm `6B672D56...`, gm_rot `6CD67F52...`, ifs
   `C561C2ED...`, interintra `8AC78D68...`; F0 of E/E2 unchanged). `git diff
   03c417d 68a919d -- src/l8_bitstream/tests/goldens` = those 12 binaries
   only; 23 other `.obu` + 11 other raws, 9 keyframes, forced
   `structural_inter_64*`, A/B/C/C2 unchanged; dtrace2..9 unmoved; matrix
   PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3; A-16..A-21 225/261/962/1165/209/307;
   B-05/B-06 209/307; Lead re-ran PASS 39; not re-run at this docs pass);
   script unchanged 382 / 365 / 24,050 B sha `6F0832B6...874F2C`; doc 68 / 58
   / 13,960 B sha `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274`
   (rows A-16..A-21 `:29-34` and B-05/B-06 `:44-45`; 1 B smaller than
   13,961 B because "1630" -> "962"). ctest 21/21 @ 379.31 s (commit-message;
   376.93 s at `03c417d`; Lead ran filtered 4/4); l19 28/28 / 82,620 (was
   83,975; -1,355 = D -47, D2 -40, E -668, E2 -559, F1 -25, F2 -16); l6
   432/432 / 571,836, l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 /
   281,462 unchanged. This docs pass re-ran the six
   `-InterSearchO/W/G/G2/F/II 64` gates live (all exit 0 CONTENT 1:1; libaom
   == libdav1d; 225/261/962/1165/209/307-byte artifacts) and the l7/l8/cli
   exes live; l19/full l6 were not re-run from a `68a919d` build (worktree
   l6/l19 exes are being rebuilt for the in-flight A + C/C2 slice).

   At `63f6f4f` (P4-3b slice 4, 2026-12-18 07:27:00 -0500) the golden set
   moves once: `expected_rdo.txt` 6,615 lines / 672,981 -> 672,983 B sha
   `53897685...3FDF0F` -> `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`
   (exactly rows 6518 cmp 16 and 6551 cmp 17; G2 cmp 16/17 hybrid constants
   in `tools/golden_gen/main_rdo.c:3117-3126`/`:3230-3240`; golden_rdo
   reproduces the file byte-identically). The other five oracles stay
   diff 0: GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; p2search 665 /
   60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B sha
   `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl
   52 / 2,462 B sha `5C281624...63A75E15`. Oracle set: 29 `.obu` + 17 raws
   at `63f6f4f` (same counts; A/C/C2 re-baselined in place):
   `structural_inter_search64.obu` 201 -> 194 B sha `32FA4A99...A15D7E8`;
   `structural_inter_search64_compound.obu` 218 -> 211 B sha
   `9C2EE299...BE7859E`; `structural_inter_search64_masked.obu` 219 -> 212 B
   sha `9A80DB6A...6FEC39C2`; raws `inter_search64_recon.raw` (A and C F1)
   `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`;
   `inter_search64_compound_recon.raw` (C F2) `F1B7E76B...F64E1D54` ->
   `B63A201D...6D225766`; `inter_search64_masked_recon.raw` (C2 F2)
   `1F0D56A4...4A3276A0` -> `A663B7F4...34D5AC8` (full 64-hex in the l8
   note above / README slice 4 ledger). `git diff 68a919d 63f6f4f --
   src/l8_bitstream/tests/goldens` = those 6 binaries only; 26 other `.obu`
   + 14 other raws, 9 keyframes, forced `structural_inter_64*` and
   B/D/D2/E/E2/F1/F2/sps720p/grid artifacts unchanged; dtrace2..9 unmoved.
   Matrix PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3; A-12 194, A-14 211,
   A-15 212; Lead re-ran PASS 39; not re-run at this docs pass); script
   unchanged 382 / 365 / 24,050 B sha `6F0832B6...874F2C`; doc 68 / 58 /
   13,960 B sha
   `377D4ED32E3542F0EF02A148FE563334966D6B6846FF98F5D812C5A96BDDBDE4`
   (rows A-12 `:25`, A-14 `:27`, A-15 `:28`; was `412BD12C...D9F274`);
   ctest 21/21 @ 382.52 s (commit-message; 379.31 s at `68a919d`; Lead ran
   filtered 4/4); l19 28/28 / 82,592 (was 82,620; -28 = A -14, C -7, C2 -7);
   l6 432/432 / 571,836, l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 /
   281,462 unchanged. This docs pass re-ran the four
   `-InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64` gates live
   (all exit 0 CONTENT 1:1; libaom == libdav1d; 194/211/212/209-byte
   artifacts); l19/full l6, full ctest, matrix and golden_rdo were not
   re-run from a `63f6f4f` build (worktree l6/l19 exes being rebuilt for
   the in-flight P4-3c slice).

   At `6f7fde0` (P4-3c, 2026-12-18) the golden set moves once, by rdo only:
   `expected_rdo.txt` 6,615 lines / 672,983 B (size unchanged), sha
   `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` ->
   `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`; 21
   changed lines, net 0 lines - row 6,587 (`dtrace9` case 0 A: Y
   `33a7bc95...` -> `0e64a5af...`, fullDist 722,080 -> 680,224, fullCost
   96,060,958 -> 90,703,390, cand fullCosts 396,358,941 -> 366,837,406 and
   96,060,958 -> 90,703,390) and 20 recon-hash rows (B leaf1 Y/U, B leaf3 Y,
   D 6-8, D2 9/10/12, E 13-16, E2 17-20, F1 22/24, F2 26/28; rows 6,589/
   6,591/6,593-6,597/6,599-6,607/6,609/6,611/6,613/6,615); `main_rdo.c`
   Section 19 `emit_p3_10_dtrace9:3368` (`:3370-3398`) 21 changed lines net 0
   (186,092 -> 186,093 B); `golden_rdo` reproduces the committed file
   byte-identically. All 29 dtrace9 recon digests (Y/U/V) now independently
   equal the committed decode-side raw region hashes. The other five oracles
   stay diff 0: GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; p2search 665 /
   60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B sha
   `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl
   52 / 2,462 B sha `5C281624...63A75E15`. Oracle set at `6f7fde0`: 29
   `.obu` + 17 raws, byte-identical to `63f6f4f` (`git diff 63f6f4f 6f7fde0
   -- src/l8_bitstream/tests/goldens` empty; A 194 / B 209 / C 211 / C2 212
   B; D..F2 225/261/962/1,165/209/307 B; nine keyframes + forced
   `structural_inter_64*` untouched); dtrace2..8 and cmp 16/17 unchanged;
   matrix doc 68 / 58 / 13,960 B sha
   `377D4ED32E3542F0EF02A148FE563334966D6B6846FF98F5D812C5A96BDDBDE4`
   (byte-identical); script unchanged; matrix PASS 39 FAIL 0 SKIP 0 (Lead
   re-ran; not re-run at this docs pass). Ten decode gates -InterSearch/
   -InterSearchC/-InterSearchM/-InterSearch2/-InterSearchO/-InterSearchW/
   -InterSearchG/-InterSearchG2/-InterSearchF/-InterSearchII 64 all exit 0
   CONTENT 1:1 (T; this pass re-ran the first four live, libaom == libdav1d).
   l19 28/28 / 82,607 (+15 oracle asserts; was 82,592; T); l6 432/432 /
   571,836 (T); l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 / 281,462
   unchanged; full ctest 21/21 @ 378.57 s (T; 382.52 s at `63f6f4f`); l6
   md_core.cpp +49/-1 nb (net +48); cumulative P4 non-test src added 3,714
   nb. Pre-existing ungated observation (unchanged, observation only, for
   the generator owner): standalone `golden_mdcore` stdout (binary from
   2026-11-15, deterministic) differs from `expected_mdcore.txt` in 20 "una"
   pool-index rows (39,543,540 vs 441,492,212); the replay test checks only
   prc/nic0/mbd/essc and passes 432/432.

   At `8e85786` (P4-6 F0, 2026-12-18) the golden set gains a seventh oracle
   and the artifact set gains one multi-frame stream, with no main-GATE move:
   new `golden_p4rps` 6 rows / 233 B sha
   `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`
   (`sps 11 0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6 10 d9 00 00 00 40`;
   4 rows `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0`; pure-oracle RPS from
   the pinned reference table, named fallback - `static
   av1_generate_rps_info` is not extracted as compiled SVT - plus
   `svtd_p4_write_sps` + `wb` bits probe for sps/fhdr); `expected_primitives`
   untouched at 920,805 / 442 sha `8F022E82...AB7C2B` diff 0 (the main GATE
   still has 442 rows); rdo 672,983 / 6,615 sha `a1d5f09b...acd94885`;
   p2search 60,034 / 665; p3rd 118,071 / 1,154; p4hdr 1,261 / 13; p4lvl
   2,462 / 52 - all diff 0. Artifacts: 30 `.obu` + 18 raws at `8e85786` -
   NEW `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` (TU sizes
   f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143) +
   `f0_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha `e80e4642...ea3a39`;
   all 29 prior `.obu` + 17 prior raws byte-identical (`git diff 6f7fde0
   8e85786 -- src/l8_bitstream/tests/goldens` = the two new binaries only;
   9 keyframes + forced `structural_inter_64*` + sps720p + grid/176x144/
   1280x720 unchanged); matrix doc 72 lines / 62 nb / 15,845 B sha
   `0D8EFDFC...` (+18/-14; A-22 `:35`, new B-04 `:44` and B-05 `:45`, old
   B-04..B-15 -> B-06..B-17); script 460 / 440 / 28,598 B; verify_decode4
   1,238 / 1,189 / 61,490 B; matrix PASS 42 FAIL 0 SKIP 0 (A 22 / B 17 /
   C 3; Lead re-ran PASS 42, doc not dirty; not re-run at this docs pass).
   Decode: `-F0AllIntra 64` (renamed from `-F0`: PowerShell `$f0` collision)
   libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1 ("F0 CONTENT 1:1:
   frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"); libaom-av1 null decode
   exit 0 + content 24,576 B 0 differing; ffprobe `nb_read_frames=4`; B-04/
   B-05 libdav1d + libaom 24,576 B 0 differing. Tests: l6 433/433 / 571,916
   (+80); l8 53/53 / 7,823 (+2 cases/+49); l19 29/29 / 107,953 (+1 case/
   +25,346); cli 12/12 / 307,431 (+2/+25,969); l7 110/110 / 108,250
   unchanged; ctest 21/21 @ 379.07 s (T; author's clean run; Lead full run
   382.22 s). NB: non-test src +407 added nb (API files also -80/-16
   deleted; net +310); tools/cli +69; tests +473; generator +63 + 6 rows;
   tools +146; CMake +4; matrix doc +18/-14; design +208 lines / +195 nb;
   cumulative P4 non-test src 3,714 + 407 = 4,121 nb (CLI tool +69 more).

   At `4c8d63b` (P4-6 F1, 2026-12-18) the golden set gains an eighth oracle
   and the artifact set gains the 4-frame low-delay P stream, with no
   main-GATE move: new `golden_p4rps_f1` 11 rows / 435 B sha
   `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db`
   (`sps`; `khdr_f0 6 10 d9 00 00 00 40`; `khdr 6 10 59 00 00 00 40`;
   `ihdr_a 11 30 e0 20 00 00 43 64 00 00 02 80`; `rps 0 0 0 255 1 0 0 1 0 0
   7 1 0 0 0 0 0 0 0`; `rps 1 1 1 2 1 1 0 1 0 0 0 1 0 0 0 0 0 0 0`; `ihdr 1
   11 30 00 40 00 00 41 64 00 00 02 80`; `rps 2 1 1 4 1 1 0 1 0 0 0 1 1 1 1
   1 1 1 1`; `ihdr 2 11 30 00 84 92 49 41 64 00 00 02 80`; `rps 3 1 1 1 1
   1 0 1 0 0 0 1 2 2 2 2 2 2 2`; `ihdr 3 11 30 00 29 24 92 41 64 00 00 02
   80`; pure-oracle LD-CQP RPS from the pinned reference table, named
   fallback, plus independent generic header walk replayed against committed
   F0 frame-0 key header and artifact A inter header). `expected_primitives`
   untouched at 920,805 / 442 sha `8F022E82...AB7C2B` diff 0 (main GATE
   still 442 rows); rdo 672,983 / 6,615 sha `a1d5f09b...acd94885`; p2search
   60,034 / 665; p3rd 118,071 / 1,154; p4hdr 1,261 / 13; p4lvl 2,462 / 52;
   p4rps 233 / 6 sha `d553e50c...` - all diff 0. Artifacts: 31 `.obu` + 19
   raws at `4c8d63b` - NEW `structural_f1_4frame.obu` 267 B sha
   `14fe323b...162d95` (TU0 165 = TD + SPS + OBU_FRAME key hdr 6 + tile 143;
   TU1 29 = TD + OBU_FRAME inter hdr 11 + tile 14; TU2 48 = 11 + 33; TU3 25
   = 11 + 10) + `f1_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
   `6cd601ce...471a70`; frame 0 recon == F0 frame-0 recon; frame 1 recon ==
   artifact A raw; all 30 prior `.obu` + 18 prior raws byte-identical (`git
   diff 8e85786 4c8d63b -- src/l8_bitstream/tests/goldens` = those two
   binaries only). Matrix doc 76 lines / 66 nb / 18,054 B sha `BEE90BDB...`
   (+18/-14; A-23 `:36`, new B-06 `:47` and B-07 `:48`, old B-06..B-17 ->
   B-08..B-19); script 497 / 475 / 31,685 B; verify_decode4 1,309 / 1,257 /
   65,055 B; matrix PASS 45 FAIL 0 SKIP 0 (A 23 / B 19 / C 3; Lead re-ran
   PASS 45, doc clean; not re-run at this docs pass). Decode: `-F1LowDelay
   64` exit 0, 13 CONTENT 1:1 checks, `"F1 CONTENT 1:1: frames 0, 1, 2 and 3
   (Y, U, V) all byte-exact"`; ffmpeg 8.0.1 libdav1d 24,576 B = 4 frames 0
   differing on all 12 planes vs `f1_4frame_recon.raw`; `-c:v libaom-av1`
   identical 24,576 B 0 differing; libaom-av1 null decode exit 0; aomdec
   SKIP; ffprobe `nb_read_frames=4`; B-06/B-07 libdav1d + libaom 24,576 B 0
   differing. Tests: l6 434/434 / 571,999 (+1 case/+83); l7 111/111 / 108,338
   (+1/+88); l8 54/54 / 7,947 (+1/+124); l19 30/30 / 145,210 (+1/+37,257);
   cli 15/15 / 357,214 (+3/+49,783); ctest 21/21 @ 381.63 s (T; author clean; Lead full run 382.57 s). NB:
   non-test src +767 added nb (net +728); tools/cli +30; tests +778;
   generator +202 + 11 rows; tools +109; CMake +6; matrix doc +18/-14;
   design +171 lines / +161 nb; cumulative P4 non-test src 4,121 + 767 =
   4,888 nb (CLI tool +30 more = 99 total).

   At `5649b5a` (P4-4, 2026-12-18) the golden set gains a ninth oracle and
   the artifact set gains the first multi-tile streams, with no main-GATE
   move: new `golden_p4tile` 8 rows / 9,934 B sha
   `387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331`
   (`tiles_128x128_2x1_q100` 31 B - 2x1 sizes 4/3, 1-byte prefix;
   `tiles_128x128_2x1_big_q100` 329 B - 2x1 sizes 300/3, 2-byte prefix;
   `tiles_128x128_1x2_q100` 329 B - 1x2, 2-byte; `tiles_192x128_2x1_q100`
   332 B - odd-SB 128+64 px columns; `tiles_256x128_2x2_q100` 998 B - 2x2
   sizes 300/260/400/7, 3 prefixes; `tiles_256x128_2x2_small_q100` 53 B -
   2x2 sizes 5/6/7/8, 1-byte; `tiles_256x128_2x1_q100` 582 B - 2x1 sizes
   256/300, max non-last 256 -> 2-byte; `tiles_256x128_2x1_edge255_q100`
   580 B - 2x1 sizes 255/300, 255 stays 1-byte, last excluded from max;
   complete TD+SPS+OBU_FRAME streams; independent spec-order walk
   `svtd_p4tile_*` `composition.c:8677`/`:8693`/`:8782`/`:8794`/`:8842` +
   `main_p4tile.c`). `expected_primitives` untouched at 920,805 / 442 sha
   `8F022E82...` diff 0; rdo 672,983 / 6,615 sha `a1d5f09b...`; p2search
   60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps
   233/6 sha `d553e50c...`; p4rps_f1 435/11 sha `624b924b...` - all diff 0.
   Artifacts: 33 `.obu` + 21 raws at `5649b5a` - NEW
   `structural_keyframe_128x128_tiles2.obu` 4,278 B sha
   `50b51a9f...b3a2ce` + `keyframe_128x128_tiles2_recon.raw` 24,576 B sha
   `292a46ef...b8b8c8f`; NEW `structural_keyframe_256x128_tiles4.obu` 8,643
   B sha `fde30fbb...c7a7ef` + `keyframe_256x128_tiles4_recon.raw` 49,152 B
   sha `85b9a83a...f17058`; all 31 prior `.obu` + 19 prior raws
   byte-identical (`git diff 4c8d63b 5649b5a -- src/l8_bitstream/tests/
   goldens` = those four binaries only). Matrix doc 76 -> 84 lines, 66 -> 74
   nb, 18,054 -> 22,058 B sha `BEE90BDB...` -> `356F6563...` (+10/-2;
   A-24 `:37`, A-25 `:38`; B-20..B-24 appended `:63`..`:67`, B-01..B-19
   unchanged); script 590 / 562 / 38,662 B; verify_decode4 1,404 / 1,349 /
   69,659 B; matrix PASS 52 FAIL 0 SKIP 0 (A 25 / B 24 / ST 3; Lead re-ran
   PASS 52, doc clean; not re-run at this docs pass). Decode: `-Tiles2 64`
   and `-Tiles4 64` exit 0, 3 CONTENT 1:1 checks each ("TILES2 CONTENT 1:1:
   128x128 2 tile columns (2 tiles) (Y, U, V) all byte-exact"; "TILES4
   CONTENT 1:1: 256x128 2x2 tiles (4 tiles) (Y, U, V) all byte-exact");
   libdav1d 24,576 / 49,152 B = 1 frame yuv420p 0 differing on all planes vs
   committed raws; libaom-av1 identical 0 differing; libaom null exit 0;
   aomdec SKIP; ffprobe av1 128x128 / 256x128 yuv420p 1 frame. Tests: l6
   436/436 / 880,405 (+2 cases/+308,406); l8 57/57 / 11,290 (+3/+3,343);
   cli 17/17 / 539,150 (+2/+181,936); l7 111/111 / 108,338 and l19 30/30 /
   145,210 unchanged; ctest 21/21 @ 382.70 s author clean / 381.10 s Lead
   full run. NB: non-test src +663 added nb (stream_writer.h 58,
   stream_writer.cpp 186, pipeline.h 36, pipeline.cpp 171, av1_gpu_enc.h 18,
   av1_gpu_enc.cpp 194; deletions 49) + CMake +5 + tools/cli 53 = 721;
   tests +731; generator +251 + 8 rows; tools +186; matrix doc +10/-2;
   design +215 lines / +202 nb; cumulative P4 non-test src 4,888 + 663 =
   5,551 nb (CLI tool +53 more = 152 total). Slice total added nb 2,101;
   numstat +2,185/-65 = 2,101 nb + 84 blank added / 65 deleted.

   At `e0c4edc` (P4-9 `7f88cd6` + generator UB fixup `e0c4edc`, 2026-12-18)
   TEN goldens diff 0: new `golden_p4lossless` 14 rows / 2,428 B sha
   `9338ef8d...d22e11` (6 `ll_hdr_*` coded_lossless q0 cells: 64x64 4:2:0
   20 B, 64x64 mono 19 B, 128x128 4:2:0 23 B, 128x128 mono 20 B, 176x144
   4:2:0 22 B, 128x128 superres 12 21 B; + 8 `wht4x4_*` rows, 65 ints each:
   16 src + 16 pred + 16 levels + 1 eob + 16 recon; eob 0 / 1 / 16x6;
   fixup makes eob deterministic, committed expected file unchanged) and the
   nine prior goldens unchanged (GATE 920,805/442 sha `8F022E82...`; rdo
   672,983/6,615 sha `a1d5f09b...`; p2search 60,034/665; p3rd 118,071/1,154;
   p4hdr 1,261/13; p4lvl 2,462/52; p4rps 233/6 sha `d553e50c...`; p4rps_f1
   435/11 sha `624b924b...`; p4tile 9,934/8 sha `387accfb...`).
   Artifacts 36 `.obu` + 24 raws at `e0c4edc`: NEW
   `structural_keyframe_lossless_64.obu` 601 B sha `1c3c0466...b0364a` +
   `keyframe_lossless_64_recon.raw` 6,144 B sha `5a2b2f65...a22f7`; NEW
   `structural_keyframe_lossless_128.obu` 9,884 B sha `815e9e3a...13d860` +
   `keyframe_lossless_128_recon.raw` 24,576 B sha `efc717cd...51f9ec`; NEW
   `structural_f0_lossless_2frame.obu` 3,134 B sha `ebc30cc9...d378615` +
   `f0_lossless_2frame_recon.raw` 12,288 B sha `c8e23c74...9ffc08`; all 33
   prior `.obu` + 21 prior raws byte-identical (`git diff 5649b5a e0c4edc --
   src/l8_bitstream/tests/goldens` = those 6 binaries only). Matrix doc
   84 -> 94 lines, 74 -> 84 nb, 22,058 -> 26,993 B, sha `356F6563...` ->
   `DB6C42E4...` (+12/-2; A-26 `:39`, A-27 `:40`, A-28 `:41`; B-25..B-30
   appended `:71`..`:76`, B-01..B-24 unchanged; P4-9 note `:93`); script
   675 / 645 / 46,438 B; verify_decode4 1,544 / 1,485 / 76,255 B; matrix
   PASS 61 FAIL 0 SKIP 0 (A 28 / B 30 / ST 3; Lead-verified PASS 61, doc
   clean; not re-run at this docs pass). Decode: `-Lossless64 64` /
   `-Lossless128 128` / `-LosslessF0 64` exit 0, 3 plane CONTENT 1:1 + 1
   group line each for 64/128 (matrix rows count 4), 6 plane + 1 group for
   F0 (matrix row counts 7 checks: "F0 LOSSLESS CONTENT 1:1: frames 0 and 1
   (Y, U, V) all byte-exact (== source)"); "LOSSLESS64 CONTENT 1:1: 64x64 lossless keyframe
   (q0, ONLY_4X4 WHT; Y/U/V == source) (Y, U, V) all byte-exact"; "LOSSLESS128
   CONTENT 1:1: 128x128 lossless keyframe (q0, ONLY_4X4 WHT; Y/U/V == source)
   (Y, U, V) all byte-exact"; libdav1d AND libaom-av1 exit 0, 0 differing
   bytes vs source/recon every plane/frame (6,144 / 24,576 / 12,288 B);
   libaom null exit 0; aomdec SKIP; ffprobe yuv420p. Tests: l6 439/439 /
   880,835 (+3/+430, was 436/436/880,405); l8 59/59 / 11,446 (+2/+156, was
   57/57/11,290); cli 20/20 / 684,419 (+3/+145,269, was 17/17/539,150); l7
   111/111 / 108,338 and l19 30/30 / 145,210 unchanged; ctest 21/21 @
   378.26 s author clean / 382.29 s Lead full run at `7f88cd6`; fixup
   `e0c4edc` 21/21 @ 379.78 s author. NB: non-test src added 216 (l20 29, l6
   187) + CMake added 6 / -2 + CLI added 20 / -10 = 242 added; tests +623
   added / -3; generator +290 added (composition cumulative 261, main 15,
   expected 14) + 14 rows; tools +225 added / -6; matrix doc +12/-2; design
   +153 lines / +141 nb; cumulative P4 non-test src 5,551 + 216 = 5,767 nb
   (5,793 incl. CMake +6 + CLI +20; message +244 / 5,795 double-counts CMake
   net 4 in "l6 pipeline 191" and uses net 4 instead of added 6).
   `golden_mdcore` 20 "una" rows observation pre-existing, ungated,
   unchanged.

## Test suite map

Twenty-one doctest targets (l0_core, l1_pixels, l2_gpurt, l3_transforms,
l4_intra, l5_motion, l7_entropy, l6_pipeline, l8_bitstream,
l9_analysis, l10_filters, l11_resize, l12_convolve, l13_palette,
l14_utility, l15_rc, l16_rdo, l17_inter, l18_picmgmt, l19_encoder, cli), each
with a "test runner boots" guard plus real test files. The M1 seam added
target #20, l19_encoder; P4-8 added target #21, `cli` (`tools/cli`,
`av1_cli_tests`, 8 cases / 1,916 assertions at P4-8; 9 / 2,283 at P4-2;
10 / 35,195 at P4-3; 10 / 281,462 at P4-3 tail and P4-3b; a 0.05 s target).
ctest 21/21 passed in 378.26 s at `7f88cd6` (2026-12-18, P4-9 author's clean
run; Lead full run 382.29 s; fixup e0c4edc author 379.78 s; 381.10 s at
`5649b5a` P4-4 Lead full run, author's clean run 382.70 s; 381.63 s at
`4c8d63b` P4-6 F1 author's
clean run, Lead full run 382.57 s; 382.22 s
at `8e85786` P4-6 F0 Lead full run, author's clean run 379.07 s; 378.57 s at
`6f7fde0` P4-3c, 382.52 s
at `63f6f4f` P4-3b slice 4;
379.31 s at `68a919d` P4-3b slice 3;
376.93 s at `03c417d` P4-3b slice 2;
381.04 s at `c1d6ca4` P4-3b slice 1; 377.44 s at `fbd3866` P4-3 tail; 385.02 s at
`4d79008` P4-3; 386.87 s at `b13fa88` P4-2; 379.86 s at `4ccbca6` P4-11;
379.94 s at `58afb59` P4-8; 377.67 s at `56afbc2` P4-1; earlier ctest 20/20
passed in 373.69 s at `e75d75b`
  (2026-12-17, P2-15b; 376.53 s at `016b5d7` P3-9b; 376.43 s at `8a5fcc3` P3-10; 375.19 s at `66765be` P3-9a; 375.71 s at `7fc81f1` P3-8a; 375.93 s at `fae3c5d`
P3-7b; 388.93 s at `5d2778d` P3-5; 376.34 s at `2ef76a3`
P3-4; 375.64 s at `ecbf2b6` P3-3; 377.99 s at `e65830b` P3-2b; 382.98 s
at `8ffa80f` P3-2; 380.17 s at `6bbd2f3` P3-1; 373.93 s at `51e0ab7`
P2-15a; 375.10 s at `47a36bb`
P2-14b; 374.82 s at `b19692f` P2-14a; 373.93 s at `2fe6b64`
P2-13b; 373.26 s at 3c74270
P2-13a; 373.08 s at 6257c43 P2-12b; 373.60 s at c19fbc4 P2-12c2; 373.76 s at fe87e45
P2-12d; 376.80 s at 440d4ce P2-12c; 373.15 s at a288161 P2-12a; 374.82 s at 36d760e
P2-11b; 373.52 s at efc5168 P2-11a; 377.26 s at 9e16193 P2-10c; 374.30 s
at 35a6133 P2-8b; 373.15 s at b84c009 P2-10b; 374.45 s at abda317 P2-10a;
373.74 s at 7f1d768 P2-9b; 373.19 s at 826738b P2-9a; 374.40 s at 05d4f99
P2-8a; 373.21 s at 5b0cf6a P2-7b; 372.03 s clean re-run at 44f9823 P2-7a;
388.65 s at 87ab7cf P2-6; 406.67 s at bbf1b00 P2-3, 398.00 s at bd6bc12
P2-4, 390.39 s at 57d1dd9 P2-5, 382.59 s at 4b15189 P2-1; 397.36 s at
791343c M1-a4c; docs quoting 19/19 are pre-M1; the P2-8/P2-9/P2-10/P2-11/
P2-12 ctest times are commit-message times - the P2-9 docs pass re-ran the
l17/l16 targets live, the P2-10 docs pass re-ran l19 and l8 live, the
P2-11 docs pass re-ran the four inter decode gates live, the P2-12 docs
pass re-ran `-InterSearchC 64` and the l7/l8/l17 test exes live, not the
full suite; the lead re-ran the six filtered targets pipeline, l19_encoder,
l8_bitstream, l7_entropy, l17_inter and l16_rdo 6/6 in 70.91 s at `6257c43`
per the `db51c9e` message; the l16 exe re-run during the P2-12 docs pass hit
the concurrent uncommitted P2-12c RED tests in `test_rdo_golden.cpp`, so
l16's 361/361 is the commit-message count). The P2-12c/12d/12c2 docs pass
re-ran only the artifact-C2 decode gate live (`-InterSearchM 64`: exit 0,
18,432 B, 9/9 planes 1:1) plus the libaom-av1 cross-decode (18,432 B, 0
differing), `golden_rdo` live against the committed `expected_rdo.txt`
(660,376 B / 6,561 lines / sha256 08E16982...4DF8DD, diff 0), the l19
filtered `P2-12*` cases (2 cases / 13,038 assertions, clean) and the l17
full exe (198/198 / 165,666, clean but WITHOUT the new `pi_seg` case; see
the count note below); it did not re-run full ctest. P2-12e `092d933`
landed during this docs pass with its own ctest run 20/20 @ 376.90 s (l18
151/151 / 1,411,203; GATE/`expected_rdo`/`expected_p2search`/15 `.obu`
unchanged). P2-13a (`3c74270`) docs pass: re-ran live the three golden
generators (`golden_primitives` 920,805 B / diff 0; `golden_p2search` 60,034
B / diff 0; `golden_rdo` 661,202 B / diff 0), the new `-InterSearchO 64`
decode gate (exit 0, 12,288 B, 6/6 planes) + libaom-av1 cross-decode
(12,288 B, F1 0/6,144), and the l17 (199/199 / 165,818), l6 (376/376 /
553,351, with the CUDA v12.2 `bin` on PATH), l16 (363/363 / 7,066,398), l18
(151/151 / 1,411,203), l19 (23/23 / 73,290) and l8 (41/41 / 7,123) test
exes; full ctest was not re-run (commit-message time 20/20 @ 373.26 s).
The P2-13b/P2-14a docs pass: re-ran live the three golden generators
(`golden_primitives` 920,805 B / sha256 8F022E82...AB7C2B / diff 0;
`golden_p2search` 60,034 B / sha256 1873FD26...025959 / diff 0; `golden_rdo`
663,011 B / sha256 7A71446C...F5F1C16 / diff 0), all nine inter decode gates
(exit 0; `-InterSearchW 64` and `-InterSearchG 64` 12,288 B / 6/6 planes;
libaom-av1 cross-decode D2 12,288 B F1 0/6,144 and E 12,288 B 0/12,288), the
six artifact-E GM-header byte mutations (table in `docs/provenance.md`), and
the l5 (221/221 / 102,080), l6 (380/380 / 554,090; P2-13 filter 4/4 / 764,
P2-14 filter 2/2 / 312), l7 (101/101 / 97,587), l8 (41/41 / 7,123), l16
(363/363 / 7,066,398), l17 (199/199 / 165,818), l18 (151/151 / 1,411,203)
and l19 (25/25 / 81,509; P2-13 filter 2/2 / 12,954, P2-14 filter 1/1 /
1,726) test exes with the CUDA v12.2 `bin` on PATH. The committed set is 18
`.obu` + 7 recon raws, 18 decode gates (9 geometry/color + 9 inter). Full
ctest was not re-run at this docs pass (commit-message times 20/20 @
373.93 s at `2fe6b64` and 20/20 @ 374.82 s at `b19692f`). Count note: the
`2fe6b64` message's 26 `dtrace4` candidates and the `b19692f` message's 11
`dtrace5` candidates are measured as 20 and 9 from the rows (see
`docs/provenance.md` item 20).
The P2-14b docs pass: re-ran live `golden_rdo` (663,938 B / sha256
5DE2B78C...3CCD33 / diff 0; the 663,011 B snapshot at `b19692f` is an exact
prefix), the `-InterSearchG2 64` decode gate (exit 0, 12,288 B, 6/6 planes
content-1:1 under ffmpeg 8.0.1 on PATH), and the P2-14b test filters: l17
2/2 cases / 15 assertions, l6 2/2 / 376, l8 1/1 / 46, l19 1/1 / 1,813. The
committed set is 19 `.obu` + 8 recon raws, 19 decode gates (9 geometry/color
+ 10 inter). Full ctest was not re-run at this docs pass (commit-message
time 20/20 @ 375.10 s at `47a36bb`); `golden_primitives` and
`golden_p2search` were not re-run (`expected_p2search` and the main GATE are
unchanged by P2-14b: P2-14b touched no main-gate generator file, no
`expected_primitives.txt` and no `expected_p2search.txt`).
The P2-15a docs pass (the eight other docs are in `a1814d1`): re-ran live
all three golden generators
(`golden_primitives` 920,805 B / sha256 8F022E82...AB7C2B / diff 0;
`golden_p2search` 60,034 B / sha256 1873FD26...025959 / diff 0; `golden_rdo`
664,574 B / sha256 D60A23D9...1F73F1 / diff 0; the 663,938 B snapshot at
`47a36bb` is an exact prefix), the `-InterSearchF 64` decode gate (exit 0,
12,288 B, 6/6 planes content-1:1 under ffmpeg 8.0.1 on PATH), and the
P2-15 test filters: l6 2/2 cases / 265 assertions, l8 1/1 / 77, l19 1/1 /
292. The committed set is 20 `.obu` + 9 recon raws, 20 decode gates (9
geometry/color + 11 inter). Full ctest was not re-run at this docs pass
(commit-message time 20/20 @ 373.93 s at `51e0ab7`). Count note: the
`51e0ab7` message's "7 candidates" matches the `dtrace7` rows (nc 2/1/2/2);
the mutation numbering skips M5 (M1-M4, M6-M8 are named).
The P2-15b docs pass (the other docs are in the Lead's P2-close/docs
commits): re-ran live all three golden generators
(`golden_primitives` 920,805 B / sha256 8F022E82...AB7C2B / diff 0;
`golden_p2search` 60,034 B / sha256 1873FD26...025959 / diff 0; `golden_rdo`
665,380 B / sha256 848C7B3B...941B1F / diff 0; the 664,574 B snapshot at
`51e0ab7` is an exact prefix), the `-InterSearchII 64` decode gate (exit 0,
12,288 B, 2 frames, 6/6 planes content-1:1 under ffmpeg 8.0.1 on PATH), and
the P2-15b test filters: l7 2/2 cases / 89 assertions, l6 2/2 / 299, l19 1/1
/ 413; full exes re-run live: l6 386/386 / 555,030 (71.2 s), l7 103/103 /
97,676, l8 43/43 / 7,246, l17 201/201 / 165,833, l19 28/28 / 84,027. The
committed set is 21 `.obu` + 10 recon raws, 21 decode gates (9 geometry/color
+ 12 inter). Full ctest was not re-run at this docs pass (commit-message time
20/20 @ 373.69 s at `e75d75b`). Count note: the `e75d75b` message's "all 10
candidates" matches the `dtrace8` rows (nc 4/2/2/2); the message's
"BL/BR/TR chosen leaves inherit TL MV (26,-4)" shorthand is measured as TR's
chosen NEWMV (36,-6) pred (26,-4), BL/BR chosen NEARESTMV (26,-4); the BL/BR
NEWMV candidates are (16,-28) and lose. P2 close: 56 commits
(`cd0e086`..`e75d75b`); see `docs/p2_close_2026-12-17.md`; next P3 full RD.
Count note: at `c19fbc4` l17 source has
199 `TEST_CASE`s (198 + `test_p2_12c_mask_golden.cpp`'s 1 case, 152
assertions), while the `c19fbc4` message's `198/198 / 165,666` matches the
live exe, which was linked without the new file (its vcxproj omits it; the
`.obj` exists at 16:25:49). Derived l17 total: 199 / 165,818. CLOSED at
`3c74270`: l17 199/199 / 165,818 and l6 376/376 / 553,351 are measured
(reconfigured build; both re-run live at this docs pass; the l6 exe needs
the CUDA v12.2 `bin` on PATH, else 0xC0000135). l6's
`374/374 / 552,980` in the `fe87e45`/`c19fbc4` messages repeats the
`440d4ce` count; P2-12d's row-17 replay adds 139 assertions -> 553,119
derived (the l6 exe does not start in this build tree, 0xC0000135).
The P3-1/P3-2 docs pass (code at `8ffa80f`; docs commit `88ecc19`): re-ran
live `golden_p3rd` (10,701 B / 71 rows / sha256 F54316AA...52488930 / diff
0), `golden_primitives` (920,805 B / sha256 8F022E82...AB7C2B / diff 0),
`golden_rdo` (665,380 B / sha256 848C7B3B...941B1F / diff 0) and
`golden_p2search` (60,034 B / sha256 1873FD26...025959 / diff 0), and the
P3 test filters: l16 `P3-1` 7/7 cases / 8,339 assertions, l6 `P3-2` 2/2 /
106 assertions (with the CUDA v12.2 `bin` on PATH). The committed set is
21 `.obu` + 10 recon raws, 21 decode gates (unchanged; no new artifact).
Full ctest was not re-run at this docs pass (commit-message time 20/20 @
382.98 s at `8ffa80f`; 380.17 s at `6bbd2f3`). Count note: P3-1's own
commit message reports 7/7 / 8,338; at `8ffa80f` the P3-1 row-count case
pins 5 tags (`rd_quad` 12) so the live P3-1 filter count is 7/7 / 8,339
(also quoted in the P3-2 message). P3-1/P3-2 touched no l5/l7/l8/l17/l18/
l19 source; l16_rdo 370/370 / 7,074,686 and l6_pipeline 388/388 / 555,136
are the commit-message counts (not re-run full at this docs pass).

The P3-2b/P3-3 docs pass (code at `1caa85a`): verified against the
`1caa85a` blobs: `expected_p3rd.txt` 279 rows / 24,183 B sha256
B0B16575...A686A21175; `expected_rdo.txt` 665,380 B / 6,586 lines sha256
848C7B3B...941B1F; `expected_p2search.txt` 60,034 B / 665 rows sha256
1873FD26...025959; `expected_primitives.txt` 920,805 B / 442 lines sha256
8F022E82...AB7C2B (all diff 0 per the Lead-verified guard at `1caa85a`;
the golden binaries and ctest were not re-run at this docs pass). Committed
set: 21 `.obu` + 10 recon raws, 21 decode gates, unchanged. Counts
(commit-message; guards Lead-verified diff 0 at `1caa85a`): P3-1 7/7 / 8,339,
P3-2 2/2 / 106, P3-2b
6/6 / 875, P3-3 2/2 / 401; l16_rdo 370/370 / 7,076,630; l6_pipeline 396/396
/ 556,413; ctest 20/20 @ 377.99 s at `e65830b`, 375.64 s at `ecbf2b6`
(full ctest not re-run at this docs pass). P3-2b/P3-3 touched no
l5/l7/l8/l17/l18/l19 source; l19_encoder stays 28/28 / 84,027 (not re-run
at this docs pass). Count note: `ecbf2b6`'s message says `svt_p3rd_gen.c`
"3,348 -> 3,463 lines / 220,257 -> 236,535 B"; measured against the blobs,
`8ffa80f` is 816 lines / 35,453 B, `e65830b` is 3,598 lines / 230,488 B,
and `ecbf2b6`/`1caa85a` is 3,738 lines (3,463 non-blank) / 236,535 B (the
"3,463 lines" is the non-blank count; the P3-2b start figures do not match
the `e65830b` blob). `docs/p3_full_rd_design_2026-12-17.md` is 583 lines /
48,964 B at `1caa85a` (P3-4 state/plan; docs-only). Next: P3-4
full_loop_core single-DCT, then P3-5 chooser, P3-6 TX search, P3-7
config/stats, P3-8 CFL, P3-9 partition search, P3-10 switch-over +
deliberate re-baseline.

The P3-4/P3-5 docs pass (code at `5d2778d`): verified against the
`5d2778d` blobs: `expected_p3rd.txt` 340 rows / 34,388 B sha256
880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F;
`expected_rdo.txt` 665,380 B / 6,586 lines sha256 848C7B3B...941B1F;
`expected_p2search.txt` 60,034 B / 665 rows sha256 1873FD26...025959;
`expected_primitives.txt` 920,805 B / 442 lines sha256 8F022E82...AB7C2B
(all diff 0 per the Lead-verified guard at `5d2778d`; the golden binaries,
the decode gates and ctest were not re-run at this docs pass). Committed
set: 21 `.obu` + 10 recon raws, 21 decode gates, unchanged. Counts
(commit-message; guards Lead-verified diff 0 at `5d2778d`): P3-4 8/8 / 401,
P3-5 2/2 / 1,325; l16_rdo 370/370 / 7,076,636; l6_pipeline 406/406 /
558,139; ctest 20/20 @ 376.34 s at `2ef76a3`, 388.93 s at `5d2778d` (full
ctest not re-run at this docs pass). P3-4/P3-5 touched no
l5/l7/l8/l17/l18/l19 source; l19_encoder stays 28/28 / 84,027 (not re-run
at this docs pass). Count notes (measured against the blobs; all anchored
at `5d2778d` unless stated): P3-4 appended 30 rows at 280-309 (24,183 ->
27,418 B / 279 -> 309 rows, sha256
9D067E338DC6997856FA7F12CE12FF9857B65D1170F450FCBB8C1B6C7964ED32), P3-5
appended 31 rows at 310-340 (27,418 -> 34,388 B / 309 -> 340 rows); the
24,183-byte P3-3 prefix and the 27,418-byte P3-4 prefix are byte-identical
at `5d2778d`. `svt_p3rd_gen.c` is 3,738 -> 5,426 lines / 236,535 ->
326,758 B at `2ef76a3` and 5,426 -> 5,708 lines (5,291 non-blank) /
326,758 -> 341,079 B at `5d2778d`; the P3-4/P3-5 commit messages quote
only the `main_p3rd.c`/`p3rd_shims.h`/`extract_p3rd.ps1` line counts and
omit the `svt_p3rd_gen.c` growth (+1,688 and +282 lines; +90,223 and
+14,321 B) and the +25 / +8 `Emit-Block` calls (plus one `Emit-Lines-To`
in P3-4; call sites 112 -> 137 -> 145). `p3rd_shims.h` 572 -> 846 -> 976
lines / 25,080 -> 40,923 -> 47,088 B; `main_p3rd.c` 1,333 -> 1,970 ->
2,382 lines / 61,901 -> 91,950 -> 115,567 B; `extract_p3rd.ps1` 250 ->
288 -> 304 lines / 18,292 -> 21,835 -> 23,287 B. `docs/p3_full_rd_design_
2026-12-17.md` is 691 lines / 56,171 B at `2ef76a3` and 832 lines /
65,371 B at `5d2778d` (P3-4 +108 lines, P3-5 +141 lines). `kComponent*`
constants were already in `src/l16_rdo/full_loop.h:85-90` (since `ea1300b`);
P3-4 removes the duplicate in `rd_cost.h` and adds the include (+6/-6).
Row-description corrections vs the commit messages / design doc: `full_md`
case 0's winner at idx1 is mode 16 NEWMV (candidate 1, cost 3000; candidate
0 is NEARMV at 5000); INTRA case 7 outputs `skip` 1 / `skip_mode` 0
because the non-intrabc arm clears `skip_mode_allowed` (the `skip_mode` 1
+ bf y/u/v clear arm is INTER case 10, input y/u/v 1/1/1 -> 0/0/0); the
oracle comments at `main_p3rd.c:1979`/`:2008` say 18 `full_md` cases while
19 rows are emitted and `:2029`/`:2066` repeat the two row inaccuracies;
`interp_filters` case 6 carries 1 (EIGHTTAP_SMOOTH) and outputs 1, and the
SWITCHABLE+skip_mode IMPLIES assert is vacuous (env interpolation_filter
0 in every row), so the "rows use EIGHTAP_REGULAR" shorthand is imprecise.
Next: P3-6 TX search, P3-7 config/stats, P3-8 CFL, P3-9 partition search,
P3-10 switch-over + deliberate re-baseline.

The P3-6/P3-7a docs pass (code at `964107d`): verified against the
`964107d` blobs: `expected_p3rd.txt` 412 rows / 44,628 B sha256
2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB
(34,388-byte P3-5 prefix and 44,492-byte P3-6 prefix byte-identical);
`expected_rdo.txt` 665,380 B / 6,586 lines; `expected_p2search.txt` 60,034 B
/ 665 rows; `expected_primitives.txt` 920,805 B / 442 lines (all diff 0 per
the Lead-verified guard at `964107d`; the golden binaries, the decode gates
and ctest were not re-run at this docs pass). Committed set: 21 `.obu` + 10
recon raws, 21 decode gates, unchanged. Counts (commit-message; guards
Lead-verified diff 0 at `964107d`): P3-6 3/3 / 1,062, P3-7 2/2 / 114 (plus
P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 879, P3-3 2/2 / 401, P3-4 8/8 / 417,
P3-5 2/2 / 1,325); l16_rdo 370/370 / 7,076,640; l7_entropy 103/103 / 97,676;
l6 P3* 25/25 / 4,305; ctest 20/20 @ 376.92 s at `27fa48a`, 376.93 s at
`964107d` (full ctest not re-run at this docs pass). Count notes (measured
against the blobs; anchored at `964107d`): P3-6 `svt_p3rd_gen.c` 5,708 ->
6,752 lines (6,260 non-blank) / 341,079 -> 399,046 B; `p3rd_shims.h` 976 ->
1,048 lines / 47,088 -> 50,250 B (+93/-21); `main_p3rd.c` 2,382 -> 2,974
lines / 115,567 -> 147,368 B (+531/-5); `extract_p3rd.ps1` 304 -> 323 lines
/ 23,287 -> 24,967 B (+19; `Emit-Block` 145 -> 158, `Emit-Lines-To` 4);
P3-6 is 13 files +3,260/-103. P3-7a: `svt_p3rd_gen.c` unchanged; new
`extract_tx_cdfs.ps1` 95 lines / 4,608 B; `tx_cdfs_ref.inc` 18 lines /
1,285 B; the two l7 `.inc` 7 lines / 606 B and 7 / 520 B; 15 files
+519/-31; non-test src 78 added / 22 deleted (net +56, not 68 net).
`docs/p3_full_rd_design_2026-12-17.md` 1,028 lines / 77,968 B at `964107d`
(832 / 65,371 at `5d2778d`; P3-6 +126/-8, P3-7a +78). The P3-6 commit
message and design note cite the P3-1 `n8_w/n8_h` fixture lines as
`main_p3rd.c:381-382,464-465,617-618` - the `5d2778d` anchors; at `964107d`
they are `388-389,471-472,624-625` (+7 from the P3-6 header comment). The
commit message says "P3-6 rows 4,5 set g_xd.n8_w/n8_h = bsize>>3"; measured,
`emit_full_tx` sets it before every `full_tx` row (`:2766-2769`), and rows
4,5 are the only TX_MODE_SELECT rows. The `964107d` commit timestamp is
2026-12-18 00:04:57 -0500. `l6 P3* 25/25 / 4,305` (commit message) vs the
per-slice sum 4,304 remains a one-assertion discrepancy. Next: P3-7b
config/stats, P3-8 CFL, P3-9 partition search, P3-10 switch-over +
deliberate re-baseline.

The P3-7b/P3-8a docs pass (code at `7fc81f1`): verified against the
`7fc81f1` blobs: `expected_p3rd.txt` 1,021 rows / 91,495 B sha256
4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9 (the
24,183-byte P3-3, 34,388-byte P3-5, 44,492-byte P3-6, 44,628-byte P3-7a and
72,782-byte P3-7b prefixes are byte-identical at `7fc81f1`; the 44,628-byte
prefix is also byte-identical at `fae3c5d`); `expected_rdo.txt` 665,380 B /
6,586 lines; `expected_p2search.txt` 60,034 B / 665 rows;
`expected_primitives.txt` 920,805 B / 442 lines (all diff 0 per the
Lead-verified guard at `7fc81f1`; the golden binaries, the decode gates and
ctest were not re-run at this docs pass). Committed set: 21 `.obu` + 10
recon raws, 21 decode gates, unchanged. Counts (commit-message; guards
Lead-verified diff 0 at `7fc81f1`): P3-7b 4/4 / 7,656, P3-8 8/8 / 1,982 (plus
P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 889, P3-3 2/2 / 401, P3-4 8/8 / 417,
P3-5 2/2 / 1,325, P3-6 3/3 / 1,062, P3-7 2/2 / 114); l16_rdo 374/374 /
7,084,312; l6 419/419 / 561,326; l6 P3-2b filter 6/6 / 889; ctest 20/20 @
375.93 s at `fae3c5d` and 375.71 s at `7fc81f1` (full ctest not re-run at
this docs pass). Count notes (measured against the blobs; anchored at
`7fc81f1`): P3-7b `mode_config.{h,cpp}` pre-existed (8,768 LF / 343,686 B +
2,290 LF / 101,420 B at `dbc34b2`; 9,368 LF / 367,110 B + 2,448 LF / 108,639
B at `7fc81f1`), +600 / +158 numstat added lines (non-blank added 718), new
code at the end (`mode_config.cpp:8800` / `:8817` / `:8834`; `mode_config.h`:
`:2334` / `:2382` / `:2437` / `:2442` / `:2444`); `svt_p3rd_gen.c` 6,752 ->
8,080 LF lines (6,260 -> 7,497 non-blank) / 399,046 -> 453,993 B;
`p3rd_shims.h` 1,048 -> 1,262 lines / 50,250 -> 59,411 B (+214);
`main_p3rd.c` 2,974 -> 3,830 lines / 147,368 -> 174,496 B (+856);
`extract_p3rd.ps1` 323 -> 354 lines / 24,967 -> 27,870 B (+31; `Emit-Block`
158 -> 180, `Emit-Lines-To` 4 calls); P3-7b is 12 files +3,887/-9. P3-8a:
`svt_p3rd_gen.c` 453,993 -> 480,948 B (8,080 -> 8,606 LF lines; 7,497 ->
7,977 non-blank); `p3rd_shims.h` 1,262 -> 1,352 lines / 59,411 -> 64,076 B
(+96/-6); `main_p3rd.c` 3,830 -> 4,262 lines / 174,496 -> 194,117 B (+432);
`extract_p3rd.ps1` 354 -> 384 lines / 27,870 -> 30,272 B (+30; `Emit-Block`
180 -> 196); new `md_cfl.{h,cpp}` 75 lines / 3,901 B + 310 lines / 15,780 B
(+385 numstat; 347 non-blank added) and `md_core.h` +10 (395 added src
lines); new `test_p3_7b_mode_cfg.cpp` 425 lines / 19,526 B; `test_p3_4_
full_loop.cpp` 1,377 lines; P3-8a is 15 files +2,427/-19. The P3-7b/P3-8a
commit messages quote `svt_p3rd_gen.c` as "7,497 lines" / "7,497 -> 7,977
lines" - those are the non-blank counts; the LF line counts are 8,080 and
8,606, and the +1,328 / +526 deltas are LF deltas. `docs/p3_full_rd_design_
2026-12-17.md` is 1,282 lines / 94,039 B at `7fc81f1` (1,143 / 85,360 at
`fae3c5d`; 1,028 / 77,968 at `964107d`; P3-7b +116/-1, P3-8a +139). Commit
timestamps: P3-7b 2026-12-18 00:45:59 -0500; P3-8a 2026-12-18 01:28:14
-0500. Next: P3-9 partition search, P3-10 switch-over + deliberate
re-baseline; P3-7c (stats) and P3-8b (CFL driver) remain open.

The P3-9a docs pass (code at `66765be`): verified against the `66765be`
blobs: `expected_p3rd.txt` 1,112 rows / 100,566 B sha256
001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A (the
91,495-byte P3-8a prefix is byte-identical at `66765be`; the 24,183-byte
P3-3, 34,388-byte P3-5, 44,492-byte P3-6, 44,628-byte P3-7a and 72,782-byte
P3-7b prefixes remain byte-identical at `7fc81f1`); `expected_rdo.txt`
665,380 B / 6,586 lines sha256 848C7B3B...941B1F; `expected_p2search.txt`
60,034 B / 665 rows sha256 1873FD26...025959; `expected_primitives.txt`
920,805 B / 442 lines sha256 8F022E82...AB7C2B (all diff 0 per the
Lead-verified guard at `66765be`; the golden binaries, the decode gates and
ctest were not re-run at this docs pass). Committed set: 21 `.obu` + 10
recon raws, 21 decode gates, unchanged. Counts (commit-message; guards
Lead-verified diff 0 at `66765be`): P3-9a 4/4 / 958 (plus P3-1 7/7, P3-2 2/2
/ 106, P3-2b 6/6 / 889, P3-3 2/2 / 401, P3-4 8/8 / 417, P3-5 2/2 / 1,325,
P3-6 3/3 / 1,062, P3-7 2/2 / 114, P3-7b 4/4 / 7,656, P3-8 8/8 / 1,982); l16
P3 filter 11/11 / 16,032; l6 423/423 / 562,290 (was 419/419 / 561,326 at
`7fc81f1`); ctest 20/20 @ 375.19 s at `66765be` (l6 pipeline 70.31 s,
l16_rdo 1.10 s; full ctest not re-run at this docs pass). Count notes
(measured against the blobs; anchored at `66765be`): new
`md_partition.{h,cpp}` 149 lines / 7,047 B + 204 lines / 9,930 B (+353
numstat added non-test src lines; non-blank added 307 = 134 + 173); new
`test_p3_9_partition.cpp` 405 lines / 18,613 B (388 non-blank); 14 files
(2,238 added / 10 deleted); `extract_p3rd.ps1` 384 -> 406 lines / 30,272 ->
32,061 B (+22;
`Emit-Block` 196 -> 208, `Emit-Lines-To` 4 unchanged); `p3rd_shims.h`
1,352 -> 1,527 lines / 64,076 -> 72,809 B (+176/-1); `main_p3rd.c` 4,262 ->
4,838 lines / 194,117 -> 220,402 B (+576); `svt_p3rd_gen.c` 480,948 ->
499,790 B (8,606 -> 9,003 LF lines; 7,977 -> 8,334 non-blank); row-count
cases 29 -> 32 tags + `part_ctx` 10 / `part_rate` 47 / `part_depth` 34 in
`test_p3_1_full_cost.cpp` (+6/-2), `test_p3_2b_txb.cpp` (+6/-2),
`test_p3_7b_mode_cfg.cpp` (+6/-2) and `test_p3_4_full_loop.cpp` (+4/-1).
`docs/p3_full_rd_design_2026-12-17.md` is 1,475 lines / 106,694 B at
`66765be` (1,282 / 94,039 at `7fc81f1`; P3-9a +193). Commit timestamp:
2026-12-18 02:01:13 -0500. Row-description correction: the Section 17 banner
comment at `main_p3rd.c:4255` says "part_depth x20" while the emitter prints
34 rows and `expected_p3rd.txt` carries 34; the `l16 P3 filter 11/11 /
16,032` is the only l16 count reported by the P3-9a message (full l16 total
not quoted). Next: P3-9b partition tree, then P3-10 switch-over + deliberate
re-baseline; P3-7c (stats) and P3-8b (CFL driver) remain open.

The P3-10 docs pass (code at `8a5fcc3`; working-tree code state = `8a5fcc3`,
the Lead's state commit `02ab914` touches no code/golden): verified against
the `8a5fcc3` blobs and live runs: `expected_p3rd.txt` 1,112 rows / 100,578
B sha256 93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8
(21 rows re-baselined vs `66765be`; 1,112-row set otherwise byte-identical);
`expected_rdo.txt` 6,615 lines / 672,981 B sha256
5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F (first
6,585 rows byte-identical vs `66765be`; `dtrace8` row 3 at line 6,586
changed; 29 `dtrace9` rows at 6,587-6,615); `expected_p2search.txt` 60,034
B / 665 rows sha256 1873FD26...025959; `expected_primitives.txt` 920,805 B /
442 lines sha256 8F022E82...AB7C2B. All four golden binaries
(`golden_primitives`, `golden_p3rd`, `golden_rdo`, `golden_p2search`) were
re-run live at this docs pass and reproduce the committed files
byte-for-byte (diff 0). 21/21 decode gates were re-run live (one
`tools/verify_decode4.ps1` invocation per gate), all exit 0 with content
1:1 under ffmpeg 8.0.1-full_build, including `-InterSearchII 64` (323 B
artifact, 12,288 B, 6/6 planes vs the regenerated raw); F2 libaom-av1
cross-decode 12,288 B / 0 differing is commit-message measured and was not
re-run (`libaom-av1` not on PATH here). l6 was re-run live: 423/423 /
564,447 (71.1 s); l19 live: 28/28 / 84,029; l16 live: `-tc=*P3-1*` 8/8 /
8,432 (the wildcard also matches the P3-7b case "P3-7b mode_cfg readable
pins: the P3-10 inter full-RD cell levels"), P3-1 proper 7/7 / 8,366,
P3-7b 4/4 / 7,666, P3 filter 11/11 / 16,032 (unchanged from `66765be`).
Full ctest was not re-run (commit-message time 20/20 @ 376.43 s at
`8a5fcc3`; 375.70 s pre-cleanup). Committed set: 21 `.obu` + 10 recon raws;
only F2 changed (`structural_inter_search64_interintra.obu` 323 B sha256
5d47245b...36d013ee; `inter_search64_interintra_recon.raw` 12,288 B sha256
4b27786b...50120f3d); the other 20 are byte-identical. Count notes
(measured against the blobs; anchored at `8a5fcc3`): P3-10 is 25 files
+1,516/-110; non-test src +872 numstat / 854 non-blank added
(`inter_decision.cpp` +746/-10 = 3,453 lines / 155,391 B, `.h` +52/-7 = 386
lines / 18,930 B, `forced_inter_driver.cpp` +49/-8 = 1,630 lines / 82,225
B, `inter_rate_bridge.cpp` +19/-1 = 179 lines / 9,088 B, `rd_cost.cpp`
+6/-2 = 502 lines / 25,998 B); tests/header +327/-43 (new
`p3_10_dtrace9.h` 197 lines / 184 non-blank / 11,503 B); generator tools
+132 numstat / 131 non-blank (`main_p3rd.c` +18/-11 = 4,845 lines / 220,856
B; `main_rdo.c` +63/-6 = 3,431 lines / 186,111 B; `expected_p3rd` +21;
`expected_rdo` +30); design doc +185 / 168 non-blank = 1,660 lines /
118,020 B (1,475 / 106,694 at `66765be`). The "+854 nb" is the non-blank
added count (numstat +872), so cumulative P3 = 3,644 + 854 = 4,498 under
that convention (4,516 under numstat); remaining measured A4 surface >=
5,121 nb (9,619 - 4,498). `l16 P3-1 8/8 / 8,432` is the `-tc=*P3-1*` filter
count (see above); l16's full total was not quoted by the P3-10 message.
Row-description corrections: the Section 17 banner now reads "part_depth
x34" at `main_p3rd.c:4262` (the P3-9a docs' "x20" note at 66765be `:4255`
is history); the n8 fixture sites are at `main_p3rd.c:423-424`, `:506-507`,
`:659-660`, `:2817-2818` (66765be anchors `:419`, `:502`, `:655`,
`:2808-2810`), and `rd_cost.cpp:192-193` (66765be `:188-189`). Plan
deviations: only 1 existing `expected_rdo` row moved (`dtrace8` row 3),
`cmp` 16/17 and `pi_seg` stayed byte-identical, only F2 changed, and
`fc_txsz` / `fc_txsz_wrap` rows 4,5 did not move (`full_tx` 4,5 did; the
changed `fc_txsz` / `fc_txsz_wrap` rows are 0,13,14 and 1,2,4-9). Commit
timestamp: 2026-12-18 03:14:41 -0500. Next: P3-9b partition tree, then P4-3
(full-RD emission); P3-7c (stats) and P3-8b (CFL driver) remain open.

The P3-9b docs pass (code at `016b5d7`): verified against the `016b5d7`
blobs and live runs: `expected_p3rd.txt` 1,154 rows / 118,071 B sha256
E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA (first
1,112 rows / 100,578 B byte-identical vs `8a5fcc3`; 42 `part_tree` rows
appended at 1113-1154); `expected_rdo.txt` 6,615 lines / 672,981 B sha256
5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F;
`expected_p2search.txt` 60,034 B / 665 rows sha256
1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959;
`expected_primitives.txt` 920,805 B / 442 lines sha256
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B. All
four golden binaries were re-run live and reproduce the committed files
byte-for-byte (diff 0). 21/21 decode gates were re-run live (one
`tools/verify_decode4.ps1` invocation per gate), all exit 0 with content
1:1 under ffmpeg 8.0.1-full_build; F2 libaom-av1 cross-decode is
commit-message measured and was not re-run (`libaom-av1` not on PATH here).
Live test runs: P3-9b 2/2 / 2,797; P3-9a 4/4 / 958; l6 425/425 / 567,246
(73.1 s); l16 374/374 / 7,084,320 (1.1 s); l16 `-tc=*P3-1*` 8/8 / 8,433
(P3-1 proper 7/7 / 8,367; P3-7b 4/4 / 7,667; l16 P3 filter 11/11 /
16,034). Full ctest was not re-run (commit-message time 20/20 @ 376.53 s
at `016b5d7`; l6 pipeline 70.86 s, l16_rdo 1.18 s; earlier 376.43 s at
`8a5fcc3`). Committed set: 21 `.obu` + 10 recon raws, byte-identical vs
`8a5fcc3` (no P3-9b artifact change; F2 323 B sha256
5D47245B2F94385118DA8BF6B1DC4D7862A9EA92746480CC93BF862F36D013EE). Count
notes (measured against the blobs; anchored at `016b5d7`): P3-9b is 15
files +2,497/-36; non-test src +304 non-blank added / 12 non-blank
deleted (`md_partition.h` +58 = 149 -> 207 lines / 10,657 B;
`md_partition.cpp` +246 = 204 -> 469 lines / 22,069 B); tests/CMake +535
non-blank (new `test_p3_9b_partition_tree.cpp` 532 lines / 25,770 B / 515
non-blank; `test_p3_9_partition.cpp` +3/-2 = 406 lines / 18,669 B;
row-count +14; CMake +3); generator tools 1,262 non-blank (extract 17 =
406 -> 424 lines / 33,589 B; shims 84 = 1,527 -> 1,608 lines / 76,929 B;
main_p3rd 655 = 4,845 -> 5,500 lines / 254,381 B; svt_p3rd_gen 506 =
9,003 -> 9,581 LF lines / 8,840 non-blank / 529,490 B) plus 42
`expected_p3rd` golden data lines (1,304 including them; the message's
"1,262 incl. 42 golden data lines" is off by those 42); design doc +212
non-blank / +223 lines (1,660 -> 1,883 lines / 118,020 -> 132,547 B).
The "test 515" is the new test file alone; `l16 +2` = P3-1 proper 8,367 +
P3-7b 7,667. Row-description corrections: the new test's header comment at
`test_p3_9b_partition_tree.cpp:7` still says "(39 rows" and the Section 18
banner at `main_p3rd.c:4822` says "part_tree xN" while the test requires 42
(`:303`, `:434`) and the emitter prints 42; rows win, recorded not edited.
Commit timestamp: 2026-12-18 03:59:14 -0500. P3 close: P3-9b is the last P3
slice; the P3 partition-search arm is closed; cumulative P3 non-test src
added 4,802 nb; remainder >= 4,817 nb; P3-7c (stats) and P3-8b (CFL
driver) remain open. Next: P4-1/P4-8 (P4-1 `56afbc2` and P4-8 `58afb59`
landed mid-pass after the live runs; anchors stay at `016b5d7` and neither
commit touches the files cited here).

The P4 docs pass (code at `4ccbca6`; working-tree code state = `4ccbca6` at
the pass start; P4-2/P4-3 may be in flight after it, so every anchor here is
the `4ccbca6` blob). Verified against the `4ccbca6` blobs: five golden
oracles - main GATE 442 lines / 920,805 B sha256
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B;
`expected_rdo.txt` 6,615 lines / 672,981 B sha256
5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F;
`expected_p2search.txt` 665 rows / 60,034 B sha256
1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959;
`expected_p3rd.txt` 1,154 rows / 118,071 B sha256
E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA;
`expected_p4hdr.txt` 12 rows / 1,155 B sha256
1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392. 21 `.obu`
+ 10 recon raws clean (F2 323 B sha 5D47245B...36D013EE). Live runs at
this docs pass: `golden_p4hdr` re-run -> 1,155 B / 12 rows / same sha256 /
diff 0; test exes: `cli` 8/8 / 1,916, `l7_entropy` 105/105 / 97,701 (P4-1
filter 2/2 / 25), `l8_bitstream` 49/49 / 7,723 (P4-1 filter 6/6 / 477;
zero-invention case 1/1 / 141); Lead smoke artifacts under `build/cli_smoke`
re-hashed: `out.obu` 327 B, `out.ivf` 371 B, `rec.raw` 6,144 B,
`dec.obu.yuv` / `dec.ivf.yuv` / `dec.libaom.yuv` 6,144 B each and
byte-equal to `rec.raw`, `out.ivf[44..370]` byte-equal to `out.obu`. Not
re-run at this docs pass: full ctest (commit-message 21/21 @ 379.86 s at
`4ccbca6`; Lead ran `ctest -R cli|l7_entropy|l8_bitstream` 3/3), the other
four golden binaries (Lead verified all five diff 0 at `4ccbca6`), the 21
decode gates and the 30-row matrix (commit-message 30/30 and Lead-verified).
Counts (measured against the blobs; anchored at `4ccbca6`): P4-1 12 files
+2,046/-5; non-test src 490 added nb (l7 26 added / 2 deleted; l8 464 =
132 + 332), test/tools 1,333 nb (l8 test 962, l7 test 94, composition 243,
main_p4hdr 22, expected 12); P4-8 15 files +1,995; non-test src 1,042 nb
(l20 395 = 98 + 289 + 8; cli 647 = 61 + 193 + 27 + 72 + 272 + 7 + 2 + 13),
tests 654 nb (649 + 5), root CMakeLists +2 lines; P4-11 4 files +690
(tools/docs only; 190 + 319 = 509 tool non-blank lines + 49-line matrix +
103 design lines). Cumulative P4 non-test src added 1,532 nb (P4-1 490 +
P4-8 1,042). Design doc `docs/p4_p5_p6_design_2026-12-17.md` 805 lines /
84,413 B at `332032b` -> 1,216 lines / 1,101 non-blank / 109,468 B at
`4ccbca6` (P4-1 +147, P4-8 +161, P4-11 +103). Commit timestamps: P4-1
2026-12-18 04:22:55 -0500; P4-8 04:36:43 -0500; P4-11 04:48:18 -0500.
Discrepancies recorded (measured blob wins): (1) `expected_p4hdr.txt` is
1,155 B at `56afbc2` and `4ccbca6` while the P4-1 commit message and design
note say 1,143 B; (2) `tools/conformance_matrix.ps1` is 332 lines / 319
non-blank / 19,678 B at `4ccbca6` while the P4-11 message, design note and
`AGENTS.md` say 318 non-blank / 19,590 B (no later commit touches it);
(3) `tools/verify_stream.ps1:188` prints a `PASS: ...` line before `FAIL: ...
content mismatch` on a content-mismatch run (verdict = exit 6, ST-02);
(4) Section C source comments say `C-01`/`C-02`/`C-03` while the emitted rows
are `ST-01`/`ST-02`/`ST-03`; (5) P4-1 "+26/-2 nb" is added/deleted
non-blank (net +24; numstat l7 source +26/-2). State: P4-1/P4-8/P4-11
landed; still 64x64-only single-frame keyframe CLI/ABI; next P4-2 level
derivation -> P4-3 generic SB walk + A5 emitters -> P4-3b full-RD
carried-state emission -> P4-4 -> P4-6 -> P4-9/P4-10/P4-12 -> P5 -> P6 ->
P7.

The P4-2/P4-3 docs pass (code at `4d79008`; working tree at the pass had
concurrent P4-3-tail/P4-3b edits in `src/l6_pipeline/{pipeline.{h,cpp},
tests/test_p4_3_keyframe_grid.cpp}`, `src/l7_entropy/entropy.{h,cpp}`,
`src/l20_api/av1_gpu_enc.cpp`, `tools/cli/{cli_main.cpp,tests/test_cli.cpp}`,
`tools/conformance_matrix.ps1` and new untracked 176x144/1280x720 golden
binaries, plus the design doc, so every anchor here is the `git show
4d79008:<file>` blob and the build-tree `l6_pipeline` exe, rebuilt at 05:41
from that WIP tree, is not a `4d79008` oracle; the 27 `.obu` + 15 raws count
is the `4d79008` committed set, not the working tree's extra untracked
files). Verified
against the `4d79008` blobs: six golden oracles - main GATE 442 lines /
920,805 B sha256
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B;
`expected_rdo.txt` 6,615 lines / 672,981 B sha256
5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F;
`expected_p2search.txt` 665 rows / 60,034 B sha256
1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959;
`expected_p3rd.txt` 1,154 rows / 118,071 B sha256
E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA;
`expected_p4hdr.txt` 13 rows / 1,261 B sha256
1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A;
`expected_p4lvl.txt` 52 rows / 2,462 B sha256
5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15. 27 `.obu`
+ 15 recon raws at `4d79008` (P4-2 +1 `.obu` 169 B sha
B8B6FA94...B44946F8; P4-3 +5 `.obu` + 5 raws; old 21 `.obu` + 10 raws
byte-identical; `git diff 4ccbca6 4d79008 -- ...
src/l8_bitstream/tests/goldens` = 11 added binaries). Matrix script 379
lines / 362 non-blank / 22,965 B sha
C0B716578BCE23D836447571286E68CE71B935FEBAF54DC0627812770F0FEECB; matrix
doc 66 lines / 56 non-blank / 12,955 B sha
A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547; design
doc 1,511 lines / 1,381 non-blank / 128,079 B (1,216 / 1,101 / 109,468 at
`4ccbca6`; P4-2 +118 lines, P4-3 +177 lines). Live runs at this docs pass:
`golden_p4hdr` -> 1,261 B / 13 rows / same sha256 / diff 0;
`golden_p4lvl` -> 2,462 B / 52 rows / same sha256 / diff 0; `l7_entropy`
108/108 / 98,240 (P4-2 filter 3/3 / 539); `l8_bitstream` 51/51 / 7,774 (P4-2
filter 2/2 / 47; P4-1 filter 6/6 / 481). Not re-run at this docs pass: full
ctest (commit-message 21/21 @ 385.02 s at `4d79008`; 386.87 s at `b13fa88`;
Lead ran `ctest -R cli|l7_entropy|l8_bitstream` 3/3 at `4d79008`); the
`l6_pipeline` full exe (commit-message 428/428 / 634,023; build-tree exe was
concurrent WIP); `cli` 10/10 / 35,195 (commit-message); the 37-row matrix
(Lead re-ran PASS 37 at `4d79008`; a non-`-NoWrite` run would rewrite the
generated doc); the 5 new + 21 old decode gates (commit-message/Lead
measured).

Counts (measured against the blobs; anchored at `4d79008` unless stated):
P4-2 `b13fa88` 25 files +1,348/-33; non-test src added 302 nb (l7 181 =
142 cpp + 39 h; l8 31 = 20 + 11; l20 50 = 42 + 8; cli 40); test/tools/
generator added non-blank: l7 test 132, l8 test 167, `test_p4_1` +18,
`test_cli` +81, matrix +28, `main_p4lvl` 112, `p4lvl_shims` 42, extract 67,
`svt_p4lvl_gen` 144, `expected_p4lvl` 52, composition +13, `expected_p4hdr`
+1, CMake `golden_gen` +6 / l7 +3 / l8 +2 (868 total; docs not counted);
`golden_p4hdr` 12 -> 13 rows / 1,155 -> 1,261 B;
`golden_p4lvl` 52 rows / 2,462 B new. P4-3 `4d79008` 23 files +1,001/-39;
non-test src added 412 nb (l6 221 = 198 cpp + 23 h; l7 32 = 22 + 10; l20 150
= 135 + 15; cli 9); l6 test 217 nb, `test_cli` +142 added / -3 deleted nb
(numstat +144/-3 lines; the P4-3 message's "+144 nb" is the added-line
count), matrix +23/-5; 5 `.obu` + 5 raws new. Cumulative P4 non-test src
added 2,246 nb (490 + 1,042 + 302 + 412; P4-11 tools/docs only). P4-2
message/design's `golden_p4hdr` 13 rows / 1,261 B and `golden_p4lvl` 52
rows / 2,462 B match the blobs and live binaries; the P4-2 design's
"16384/16385 in the direct matcher" is in the l7 test (`:111-112`), not in
the 52 golden rows; rows 38-39 (`auto_6144x3456_30_6_0`,
`auto_6150x3456_30_6_0`) are present in the blob but not named in the
message/design. The P4-2 message's "l8 test_p4_2_level.cpp (2 cases / 51
assertions)" is the net l8 delta: live `-tc=*P4-2*` is 2 cases / 47
assertions and `-tc=*P4-1*` is 6 cases / 481 assertions (+4 for the 13th
cell); 7,246 (other 45 cases) + 47 + 481 = 7,774 = the l8 full count. `tools/conformance_matrix.ps1` grew 332 -> 379 lines (319
-> 362 nb, 19,678 -> 22,965 B) across P4-2 (+30/-3) and P4-3 (+25/-5); the
P4-11 "318 nb / 19,590 B" note was already superseded for `4ccbca6`.
`tools/verify_stream.ps1` is unchanged (196 / 190 / 9,222 B). Discrepancy:
`src/l20_api/include/cusv1/av1_gpu_enc.h:57` still says "coded dimensions;
P4-8 keyframe walk: 64x64 only" while the file header `:9-27` and
`create`/`send_frame` implement the P4-3 generic geometry surface; recorded,
not edited. P4-1 anchors shift at `4d79008`:
`test_p4_1_header_config.cpp` zero-invention `:758` -> `:771`, replay `:886`
-> `:899` (REQUIRE `:901`), cell table gains `:506`; `composition.c` walk
`:8389-8636` / 12 cells -> `:8389-8648` / 13 cells; the P4-1 paragraphs
above stay `4ccbca6` anchors. Scope at `4d79008`: P4-1/P4-8/P4-11/P4-2/P4-3
landed; single-frame keyframe-only CLI/ABI (`cli` 10 cases); 64x64 keeps
the pinned decision walks and other supported geometries (multiples of 8,
max 256, every SB root has_rows && has_cols) run the generic all-NONE
64x64-leaf SB-grid walk (DC_PRED luma+UV, skip=0 real residual, TX_64X64
luma + TX_32X32 chroma, 4:2:0/mono, q 1..255, q100 decode-gated); level
derivation through `--level`/`--sps-max` (tier always 0; `{9, 3}` pure
oracle only); 27 `.obu` + 15 raws; matrix 37; no inter in the CLI, no
multi-frame, no tiles, no full-RD carried-state emission, no lossless /
10-bit / rate control. Next: P4-3 tail recursive partition tree (< 32-px
edges -> 176x144, 1280x720 full frames) -> P4-3b full-RD carried-state
emission -> P4-4 -> P4-6 -> P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

The P4-3 tail docs pass (code at `fbd3866`; working tree at the pass began
clean at `7065862`/`fbd3866` and turned dirty in
`src/l7_entropy/inter_symbols.{cpp,h}` during it from concurrent P4-3b work,
so every anchor here is the `git show fbd3866:<file>` blob; the build-tree
l6/l7/l8/cli/l19 exes re-run here were timestamped 06:06-06:07 and their
counts match the `fbd3866` commit message exactly). Verified against the
`fbd3866` blobs: six golden oracles unchanged and diff 0 - main GATE 442
lines / 920,805 B sha256
`8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
`expected_rdo.txt` 6,615 lines / 672,981 B sha256
`5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
`expected_p2search.txt` 665 rows / 60,034 B sha256
`1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
`expected_p3rd.txt` 1,154 rows / 118,071 B sha256
`E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
`expected_p4hdr.txt` 13 rows / 1,261 B sha256
`1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
`expected_p4lvl.txt` 52 rows / 2,462 B sha256
`5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`. 29
`.obu` + 17 recon raws at `fbd3866` (27/15 at `4d79008`; 22/10 after P4-2;
21/10 at `4ccbca6`; `git diff 4d79008 fbd3866 -- src/l8_bitstream/tests/
goldens` = 4 added binaries): new `structural_keyframe_176x144.obu` 7,315 B
sha256 `193CE2320ED71250D5CBB599ACD2357FFF7FD660F8C89F72E6693B477145522C`
+ `keyframe_176x144_recon.raw` 38,016 B sha256
`7B8A7EAD1A59FF8E9AF6B925AE024B3403791A7874160C82DFDD3DB279FDD090`;
`structural_keyframe_1280x720.obu` 241,216 B sha256
`506680727F5BC8CD305904396089AEA7B6A6C187E33CB31742364DB79FCE6377` +
`keyframe_1280x720_recon.raw` 1,382,400 B sha256
`456EBF845835E5A2AA8837984B6B83B43AD8B66D3E014CA9DACF79C1F8EC4A88`;
old 27 `.obu` + 15 old raws byte-identical. Matrix script 382 lines / 365
non-blank / 24,050 B sha256
`6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`;
matrix doc 68 lines / 58 non-blank / 13,961 B sha256
`DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`;
design doc 1,714 lines / 1,577 non-blank / 141,649 B (1,511 / 1,381 /
128,079 at `4d79008`; +203 lines / +196 non-blank). Live runs at this docs
pass: `l6_pipeline` 432/432 / 571,836 (P4-3 filter 7/7 / 4,590; was 428 /
634,023 at `4d79008`; +4 cases, -62,187 assertions because the old 3-case
66,777-assertion flat read-back is replaced by the 7-case 4,590-assertion
recursive oracle); `l7_entropy` 108/108 / 98,240; `l8_bitstream` 51/51 /
7,774; `cli` 10/10 / 281,462 (P4-3 filter 1/1 / 279,168; was 10/10 /
35,195); `l19_encoder` 28/28 / 84,029; CLI geometry probe: 48x48 and 64x80
exit 0, 80x64 and 32x32 exit 0, 72x64 and 64x72 exit 4 with the named
16x16-leaf refusal. Not re-run at this docs pass: full ctest
(commit-message 21/21 @ 377.44 s; Lead ran `ctest -R
cli|l7_entropy|l8_bitstream` 3/3), matrix (Lead ran PASS 39, not the
script), the 28 decode gates (commit-message/Lead), the six golden binaries
(unchanged from `4d79008`).
Counts: P4-3 tail 15 files +1,121/-399 lines; non-test src +587 added / -256
superseded (net +331; l6 494 = h 28/15 + cpp 466/183; l7 71 = h 28/5 + cpp
43/2; l20 13/44; cli 9/7); test_p4_3 +251/-96 non-blank (+259/-96 lines; 217
-> 372 nb, 229 -> 392 lines, 17,031 B); test_cli +42/-32; matrix +11/-8;
matrix doc +9/-7; design +203 lines (+196 nb). Cumulative P4 non-test src
added 2,833 nb (490 + 1,042 + 302 + 412 + 587). Scope at `fbd3866`:
P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail landed; single-frame keyframe-only
CLI/ABI at `0.4.0`; 64x64 keeps the pinned decision walks; other admitted
geometries (multiples of 8, max 4096, every reached 16x16 leaf both flags)
run the forced recursive tree - 64x64 NONE iff has_rows && has_cols else
SPLIT, 32x32 SPLIT, 16x16 NONE (full CDF); 16x16 leaf `[skip=0][kf DC][uv DC
cfl=1][filter-intra flag 0][TX_16X16 luma][U/V TX_8X8]`; 176x144 = 17 leaves,
1280x720 = 300 leaves (220 64 + 80 16); no inter in the CLI, no multi-frame,
no tiles, no full-RD carried-state emission, no lossless / 10-bit / rate
control. Next: P4-3b full-RD carried-state emission (tx-size writers
`entropy_coding.c:4486-4750`, `TX_MODE_SELECT` header bit, per-TU carried
chains; dtrace9: every chosen leaf skip=0, txDepth=1 on B leaf3, D 2/3, D2
0/3, E 0..3, E2 0..3, F1 leaf3, F2 1/3; A/C stay txDepth 0; B/D/D2/E/E2/F1/
F2 + recons move in the named re-baseline; 9 keyframes + forced
`structural_inter_64*` unchanged unless the forced path is wired) -> P4-4 ->
P4-6 -> P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
Discrepancies recorded (measured blob wins): (1) the task brief quoted the
`4d79008` matrix script/doc sizes (379 / 362 / 22,965 B sha
`C0B71657...0FEECB`; 66 / 56 / 12,955 B sha `A3A5B4FE...F547`); at
`fbd3866` they are 382 / 365 / 24,050 B sha `6F0832B6...874F2C` and 68 / 58
/ 13,961 B sha `DE086373...85CBE7` (`fbd3866` touches both: +11/-8 and
+9/-7); the P4-3 tail commit also adds the matrix doc rows (unlike P4-3,
which left it at 66 / 56 / 12,955 B). (2) The P4-3 tail message groups
"32x32/48x48/64x80/80x64/64x96 accepted ... and read-back-tested": the
read-back tests cover 80x64 (5 leaves), 64x96 (9), 32x32 (4) plus 176x144
(17), 1280x720 (300), 128x64/128x128/176x168/192x128 and mono 128x64/80x64;
48x48 and 64x80 are admitted (predicate + CLI probe exits 0) but are NOT in
the read-back matrix. (3) The message's
`test_p4_3_keyframe_grid.cpp +251/-96 (451 nb, ...)` has no 451 match in the blob: measured added
non-blank 251 / deleted 96 (net +155; 217 -> 372 nb, 229 -> 392 lines); 7
cases / 4,590 assertions is live-confirmed. (4) The message's "+3 P4-3
cases / +66,777" belongs to `4d79008`; at `fbd3866` the P4-3 file adds +4
cases (3 -> 7), full l6 goes 428 -> 432, assertions drop 634,023 -> 571,836
because the aggregated per-block coefficient compare replaces the flat
66,777-assertion read-back. (5) `src/l20_api/include/cusv1/av1_gpu_enc.h:57`
still says "coded dimensions; P4-8 keyframe walk: 64x64 only" while header
`:9-27` and `create`/`send_frame`/`recon` implement the P4-3/P4-3 tail
surface; recorded, not edited. (6) The new artifacts drop the
`structural_keyframe_grid_` prefix (`structural_keyframe_176x144.obu`,
`structural_keyframe_1280x720.obu`); matrix B-14/B-15 use explicit
filenames. (7) `tools/verify_stream.ps1` unchanged (196 / 190 / 9,222 B);
`l19 28/28 / 84,029`, `l7 108/108 / 98,240` and `l8 51/51 / 7,774` are
unchanged from `4d79008` (l19/l7/l8 live-confirmed).

The P4-3b slice 1+2 docs pass (code at `03c417d`; working tree at the pass began clean
at `03c417d` and turned dirty during it from concurrent D/D2 work:
`src/l19_encoder/forced_inter_driver.cpp`, two l19 D/D2 test files, four
D/D2 golden binaries; Lead docs were also in flight, so every anchor here is
the `git show 03c417d:<file>` blob; the build-tree l6/l7/l8/cli exes re-run
here report the `03c417d` commit-message counts exactly, while the l19 exe
was rebuilt at 07:00:29 from the D/D2 WIP and reports 28/28 / 83,888, not a
`03c417d` oracle). Verified against the `03c417d` blobs: six golden oracles
unchanged and diff 0 - main GATE 442 lines / 920,805 B sha256
`8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
`expected_rdo.txt` 6,615 lines / 672,981 B sha256
`5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
`expected_p2search.txt` 665 rows / 60,034 B sha256
`1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
`expected_p3rd.txt` 1,154 rows / 118,071 B sha256
`E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
`expected_p4hdr.txt` 13 rows / 1,261 B sha256
`1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
`expected_p4lvl.txt` 52 rows / 2,462 B sha256
`5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`. 29
`.obu` + 17 recon raws at `03c417d` (same set/counts as `fbd3866`; B
re-baselined in place, no new files): B
`structural_inter_search64_g32.obu` 236 B sha256
`EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046` ->
209 B sha256
`54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26`;
`inter_search64_g32_recon.raw` 6,144 B sha256
`E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC` ->
`30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7`;
first diffs: byte 168 0x43 -> 0x28, byte 178 0x00 -> 0x02 (`tx_mode_select`),
payload from 180 rewritten. `git diff fbd3866 03c417d -- src/l8_bitstream/
tests/goldens` = the 2 B binaries only; 28 other `.obu` + 16 other raws, 9
keyframes and forced `structural_inter_64*` byte-identical; dtrace2..9
unmoved. Matrix script 382 / 365 / 24,050 B sha
`6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`
(unchanged); matrix doc 68 / 58 / 13,961 B sha
`80BEAAD5EC4A204264F8E36964EC4B892DDB6CC7AF6CA6E16729ACD5FE66B75D` (was
`DE086373...85CBE7`; A-13 `:26` 236 -> 209 only); design doc 1,931 / 1,778 /
155,136 B (1,714 / 1,577 / 141,649 at `fbd3866`; +217 lines / +201 nb:
slice 1 +83 / +76, slice 2 +134 / +125). Live runs at this docs pass:
`l6_pipeline` 432/432 / 571,836; `l7_entropy` 110/110 / 108,250;
`l8_bitstream` 51/51 / 7,774; `cli` 10/10 / 281,462;
`verify_decode4 -InterSearch2 64` (209-byte B; ffmpeg 8.0.1 exit 0; F0/F1
6/6 planes CONTENT 1:1; libaom 12,288 B == libdav1d). Not re-run at this docs
pass: the l19 full exe at `03c417d` (commit-message 28/28 / 83,975; worktree
exe 28/28 / 83,888 from D/D2 WIP), full ctest (commit-message 21/21 @
376.93 s at `03c417d`; 381.04 s at `c1d6ca4`; Lead ran filtered 4/4), matrix
(Lead re-ran PASS 39, not the script), the decode gates, the six golden
binaries (unchanged from `fbd3866`).
Counts: slice 1 `c1d6ca4` 4 files +961/-0 lines; non-test src +293 nb (h 74
+ cpp 219; numstat +83/+237); tests +540 nb (+558 lines); design +83 lines
(+76 nb). Slice 2 `03c417d` 17 files +493/-45 lines; non-test src +317 added
/ -41 deleted nb (net +276; added: pipeline.cpp 135, inter_decision.h 38,
inter_decision.cpp 37, inter_emission.cpp 36, inter_emission.h 16,
bitstream.cpp 23, bitstream.h 11, coding_loop_driver.h 6, stream_writer.h 4,
stream_writer.cpp 3, forced_inter_driver.cpp 8; deleted: pipeline.cpp 19,
bitstream.cpp 7, inter_decision.cpp 5, inter_decision.h 3, forced_inter_driver
3, inter_emission.cpp 2, bitstream.h 1, stream_writer.cpp 1); tests +36
added / -3 deleted nb; design +134 lines (+125 nb); matrix doc +1/-1 line.
Cumulative P4 non-test src added 3,443 nb (490 + 1,042 + 302 + 412 + 587 +
293 + 317; P4-11 tools/docs only). Scope at `03c417d`:
P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail/P4-3b slices 1+2 landed; CLI/ABI
unchanged (single-frame keyframe at `0.4.0`; no inter in the CLI, no
multi-frame, no tiles, no lossless/10-bit/rate control); B is the first
`TX_MODE_SELECT` + carried full-RD-state inter stream, decoder-verified
(recon rebuilt from emitted syntax); the MD-predictor finding is open.
Next: P4-3b D/D2 (in flight) -> E/E2/F1/F2 -> C/C2 -> A TX_64X64 layout fix
-> MD-predictor slice -> P4-4 tiles -> P4-6 multi-frame ->
P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
Discrepancies recorded (measured blob wins): (1) the slice 2 message says
l8 51/51 / 7,774 "(+2 P4-1 oracle)", but the assertion total is 7,774 at
both `fbd3866` and `03c417d` (live-confirmed): the P4-1 diff
(`test_p4_1_header_config.cpp:365-368`) replaces `if (r.bit() != 0) fail(...)`
with `fc.txModeSelect = r.bit()` and adds no CHECK/REQUIRE (+2/-1 nb is
added/deleted lines, net +1 line); slice 1 left l8 untouched. (2) l19 83,975
is commit-message/Lead/AGENTS measured; the worktree l19 exe rebuilt at
07:00:29 for the D/D2 WIP reports 28/28 / 83,888 (-87), so the `03c417d`
count cannot be live-confirmed from this tree; -54 = 84,029 -> 83,975 is the
B byte/raw compare-loop delta. (3) "non-test src +317" is added non-blank;
deleted non-blank is -41 (net +276; per-file added matches exactly); tests
+36 added / -3 deleted; cumulative added 3,443 nb. (4) Neither commit has a
mutation table: slice 1 RED = compile C2039/C3861 + first run 21 failed
assertions (three corrected hand-derived expectations); slice 2 RED =
artifact pin 209==236, two decoder-failure experiments, and the isolation
ladder (syntax-only intermediate 12,288 B old recon 0 diffs; rebuilt from
carried dq + emitter prediction 0/6,144; decoded F1 vs full-RD carried recon
1,259/6,144). (5) The matrix doc keeps its 13,961 B size but changes sha256
`DE086373...85CBE7` -> `80BEAAD5...66B75D` because A-13's "236" -> "209" is
the same digit count. (6) B's first differing byte is offset 168 (0x43 ->
0x28); offset 178 is 0x00 -> 0x02 (`tx_mode_select`); payload from 180
changes; the 236 -> 209 B shrink comes from carried skip leaves dropping
coefficient chains. (7) `src/l6_pipeline/pipeline.h:388-393` still says the
"residual chains (luma TX_32X32 + U/V TX_16X16) are unchanged" without the
carried-path caveat; true only on the non-carried path; recorded, not
edited. (8) stale `av1_gpu_enc.h:57` "P4-8 keyframe walk: 64x64 only" remains
(recorded earlier, still not edited).

The P4-3b slice 3 docs pass (code at `68a919d`; working tree at the pass
began dirty with concurrent A + C/C2 work - `src/l6_pipeline/inter_decision.
{cpp,h}`, `inter_emission.{cpp,h}`, `src/l19_encoder/forced_inter_driver.cpp`
plus Lead docs - and started from the slice 1+2 working edits on top of
`68a919d`, so every slice 3 anchor is the `git show 68a919d:<file>` blob and
every slice 1+2 anchor is `git show 03c417d:<file>`; no commit was made).
Verified against `68a919d` blobs: six golden oracles unchanged and diff 0
(shas in the golden-gate paragraph above); 29 `.obu` + 17 raws at the new
D..F2 values - `structural_inter_search64_obmc.obu` 272 -> 225 B sha256
`477738F33523CB0FCAFB35D18FF8B6732F966F9D42CDA5F916E98135587CF74B`,
`..._warped.obu` 301 -> 261 B sha256
`DE381FFAA44C65772EBC229B40288D9DF24B8A7435784820496F23A774AFE8BF`,
`..._gm.obu` 1,630 -> 962 B sha256
`05F29FE3B95AEDD05B721DD49D304833151E0C09A1960093204986A1C5061129`,
`..._gm_rot.obu` 1,724 -> 1,165 B sha256
`93282BCB0464B55D551DFCA6D1175550DFF720B12201772C74C819C05F0D50B2`,
`..._ifs.obu` 234 -> 209 B sha256
`4221EFCC41415744CF83A670D8F6B26EA213786757E0E01FB948B8D11E2A76CA`,
`..._interintra.obu` 323 -> 307 B sha256
`DCE379004DA68FC3A416D0B62D7E5AC0303DCE77726FB881F222B5AF462ECFFE`;
recons obmc `AC5561A2D388A8BC4A365B38BCB7767266FAFDA0429B6FDD06DC1A9CBAA74235`,
warped `FCCACEE30DE0CD3DA6CF2F9A8A6978C97FC5607A587AD306905317F9FD41E0FE`,
gm `6B672D565FE407529E6DCB9888D0371B4F3348536745F58FE5E70306ED3888C7`,
gm_rot `6CD67F52E75C224F021397BB3D9FA503633B24200503302C7DCBAA5C4D0183A6`,
ifs `C561C2EDA7978DD0F3B01C3F5BFC5B352A5A5DAE9651B0A3388AE9555FB36306`,
interintra `8AC78D684AD38AFE5988C4FEE24FA99DB23486C8CB38883ADBA4FF0DE12189A6`;
`git diff 03c417d 68a919d -- src/l8_bitstream/tests/goldens` = those 12
binaries only; 23 other `.obu` + 11 other raws, 9 keyframes and forced
`structural_inter_64*` byte-identical; dtrace2..9 unmoved. Matrix script
unchanged 382 / 365 / 24,050 B sha `6F0832B6...874F2C`; matrix doc 68 / 58 /
13,960 B sha `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274`
(rows A-16..A-21 `:29-34`, B-05/B-06 `:44-45`; sha `80BEAAD5...66B75D` ->
`412BD12C...D9F274`; -1 B because "1630" -> "962"); design doc 2,018 / 1,856
/ 160,439 B (slice 3 `:1908-2018`; +87 lines / +78 nb; P4-3b total +304 /
+279). Live runs at this docs pass: `verify_decode4 -InterSearchO/W/G/G2/F/II
64` all exit 0 CONTENT 1:1 (225/261/962/1165/209/307-byte artifacts; libaom
12,288 B == libdav1d); l7 110/110 / 108,250; l8 51/51 / 7,774; cli 10/10 /
281,462. Not re-run at this docs pass: l19/full l6 from a `68a919d` build
(commit-message l19 28/28 / 82,620; worktree l6/l19 exes being rebuilt for
the in-flight A + C/C2 slice), full ctest (commit-message 21/21 @ 379.31 s;
Lead ran filtered 4/4), matrix (Lead re-ran PASS 39), the other decode gates
and the six golden binaries (re-hashed). Counts: slice 3 `68a919d` 19 files
+203/-42 lines (12 goldens; 4 l19 test files; `forced_inter_driver.cpp`;
design; matrix doc); non-test src +35 added / -6 deleted nb (net +29; all
`forced_inter_driver.cpp`); tests +64 added / -20 deleted nb (D +30/-8, D2
+29/-8, F1 +3/-2, F2 +2/-2); design +92/-5 lines (+83/-5 nb); matrix doc
+8/-8 lines/nb; cumulative P4 non-test src added 3,478 nb. RED: E
`REQUIRE( 962 == 1630 )`, E2 `REQUIRE( 1165 == 1724 )`, F1 `REQUIRE( 209 ==
234 )`, F2 `REQUIRE( 307 == 323 )`, D/D2 same-size pin (225 vs 272, 261 vs
301); M1 (D `hp.txModeSelect = 0`): header byte 178 0x02 -> 0x00, D test
`CHECK( 0 == 2 )` at `test_p2_13_obmc_artifact.cpp:116` (1 failed / 6,414),
mutated stream decodes (libdav1d exit 0, 12,288 B) but F1 differs 2,422/6,144
vs committed OBMC raw; reverted. Scope at `68a919d`: P4-1/P4-8/P4-11/P4-2/
P4-3/P4-3 tail/P4-3b slices 1-3 landed; CLI/ABI unchanged (single-frame
keyframe at `0.4.0`); B, D, D2, E, E2, F1, F2 are decoder-verified
carried-state inter streams; A, C, C2 not yet carried; MD-predictor finding
open. Next: A + C/C2 single-leaf carried slice (in flight: A and C frame 1
share the single 64x64 leaf NEWMV (4,-32), shared `inter_search64_recon.raw`;
C/C2 frame 2 single 64x64 compound leaf; TX_64X64 carried quant in the
compact 32x32 token domain via `fwdTxfm2d64x64N2` +
`handleTransform64x64N2N4` repack, `scan32x32`, dq 32x32 raster -> expand to
64-stride + `invTxfm2dAdd64x64`, emit quant via `scan32x32` +
`writeBlockCoeffs(TX_64X64)`) -> MD-predictor fix slice -> P4-4/P4-6 ->
P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
Discrepancies recorded for the slice 3 pass: (1) `AGENTS.md` says l19 was
"83,888 before the +732 from added F1/F2 checks -> 82,620", which does not
match the commit message or blobs: 28 cases unchanged, no new case, no +732;
83,975 -> 82,620 = -1,355 = D -47, D2 -40, E -668, E2 -559, F1 -25, F2 -16
(D/D2 edits alone -87 -> 83,888, then E/E2/F1/F2 -1,268); Lead's "(+2
oracle?)" is answered NO. (2) tests "+64" = added nb (+64 added / -20
deleted; 4 files; net +44). (3) The provenance reference F2 row was stale at
the P2-15b 333 B / `18A08D8E...` value (P3-10's 323 B / `5D47245B...` had not
been propagated there); fixed in this pass with both earlier values kept as
history. (4) Matrix doc 13,961 -> 13,960 B (-1 B from "1630" -> "962"); sha
`80BEAAD5...` -> `412BD12C...`. (5) Commit stat 19 files +203/-42 includes
the two 1-line text diffs of `gm_recon.raw` and `gm_rot_recon.raw`; the
other 6 binaries are `- -` in numstat. (6) The slice 2 handoff list
D/D2/E/E2/F1/F2 is history completed by slice 3; remaining P4-3b work is
A + C/C2.

The P4-3b slice 4 docs pass (code at `63f6f4f`; working tree at the pass
began clean on tracked files at `63f6f4f` - the concurrent P4-3c
MD-predictor work by p3-m3k was expected later in the pass; every slice 4
anchor is the `git show 63f6f4f:<file>` blob, and slices 1-3 anchors remain
`03c417d`/`68a919d`; no commit was made). Verified against `63f6f4f` blobs:
six golden oracles diff 0 with `expected_rdo.txt` 6,615 lines / 672,983 B
sha `53897685...3FDF0F` -> `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`
(rows 6518/6551; `main_rdo.c` +15/-15 lines net 0); 29 `.obu` + 17 raws at
the new A/C/C2 values - A `structural_inter_search64.obu` 201 -> 194 B sha
`32FA4A99F3BF477E9118F213A34364CA07C57CE83D3CCB809552268BAA15D7E8`, C
`structural_inter_search64_compound.obu` 218 -> 211 B sha
`9C2EE299087A116FFE7144F3A67F825801D06A4C03D8D41A301FE6A93BE7859E`, C2
`structural_inter_search64_masked.obu` 219 -> 212 B sha
`9A80DB6A80FCBD1611DC67359AD24BF0858AD8399489338C11A7F5926FEC39C2`;
raws `inter_search64_recon.raw` `B310184900D2B37039D833E99727F369B04F299D9484245606A27B31B8A3D70E`,
`inter_search64_compound_recon.raw` `B63A201D23C38A44590C7E0EFF2BC24252BDF98FC38026FE1EE8C96A6D225766`,
`inter_search64_masked_recon.raw` `A663B7F4AB74DBB623257209D8AEB718392D8C58322C88916F07811DB1345AC8`;
`git diff 68a919d 63f6f4f -- src/l8_bitstream/tests/goldens` = those 6
binaries only; 26 other `.obu` + 14 other raws, 9 keyframes and forced
`structural_inter_64*` byte-identical; B/D/D2/E/E2/F1/F2 keep their
68a919d/03c417d values; dtrace2..9 unmoved. Matrix doc 68 / 58 / 13,960 B
sha `412BD12C...D9F274` -> `377D4ED3...DBDE4` (rows A-12 `:25`, A-14 `:27`,
A-15 `:28`; same digit widths so size stays 13,960 B); script unchanged 382
/ 365 / 24,050 B `6F0832B6...`; design doc 2,154 / 1,981 / 168,484 B (slice
4 `:2000-2154`; +136 lines / +125 nb; P4-3b total +440 / +404); commit 18
files +431/-93. Live runs at this docs pass: `verify_decode4 -InterSearch
64`, `-InterSearchC 64`, `-InterSearchM 64`, `-InterSearch2 64` all exit 0
CONTENT 1:1 (194/211/212/209-byte artifacts; libaom 12,288/18,432 B ==
libdav1d). Not re-run at this docs pass: l19/full l6 from a `63f6f4f` build
(commit-message l19 28/28 / 82,592), full ctest (commit-message 21/21 @
382.52 s; Lead ran filtered 4/4), matrix (Lead re-ran PASS 39), golden_rdo
(commit-message byte-identical), the other decode gates. Counts: slice 4
non-test src +187 added / -51 deleted nb (net +136; added pipeline.cpp 131,
forced_inter_driver.cpp 27, inter_emission.h 18, inter_emission.cpp 6,
inter_decision.h 3, inter_decision.cpp 2; deleted pipeline.cpp 35,
forced_inter_driver.cpp 5, inter_emission.cpp 6, inter_emission.h 2,
inter_decision.cpp 2, inter_decision.h 1); tests +67 added / -3 deleted nb
(2 files: `test_forced_inter_driver.cpp` +32/-2,
`test_p2_12_compound_artifact.cpp` +35/-1); `main_rdo.c` 15 changed lines
(net 0); design +155/-19 lines (+144/-19 nb); matrix doc +3/-3 lines/nb;
cumulative P4 non-test src added 3,478 + 187 = 3,665 nb. RED: A
`REQUIRE( 194 == 201 )`, C `REQUIRE( 211 == 218 )`, C2 `REQUIRE( 212 ==
219 )`; first rebaseline C 12 failed (6 lumaFastDist + 6 fastCost), C2 18
failed (6 lumaFastDist + 3 mv 262144 vs 262152 + 6 fastCost + 3
fastLumaRate 8193->10149, 9785->11741, 4513->6469); M1 (A
`assembleTwoFrameTUv4(..., 64, 0)`): keeps 194 B, header byte 178 0x02 ->
0x00, `test_forced_inter_driver.cpp:268` `CHECK( 0 == 2 )` and `:395`
`CHECK( 2 == 0 )` (2 failed / 6,574); mutated stream decodes (libdav1d exit
0, 12,288 B) but F1 differs 4,446/6,144; reverted. Scope at `63f6f4f`:
P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail/P4-3b slices 1-4 landed; CLI/ABI
unchanged (single-frame keyframe at `0.4.0`); all ten searched artifacts
(A, B, C, C2, D, D2, E, E2, F1, F2) are decoder-verified carried-state
TX_MODE_SELECT streams; old fixed-chain raw finding recorded; the slice-2
right-column +/-1 MD-predictor finding is still open (P4-3c, task-69 in
flight). Next: P4-3c MD-predictor parity slice -> txDepth-2 chains, rect TX,
lossless gate -> P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
Discrepancies for the slice 4 pass: (1) the task brief's CONTEXT listed
`test_p2_13_obmc_artifact.cpp`; commit stat/diff show the two changed l19
tests are `test_forced_inter_driver.cpp` and
`test_p2_12_compound_artifact.cpp` (no `test_p2_13` change in `63f6f4f`).
(2) "+187 non-test src" is added nb; deleted is -51 (net +136); tests +67
added / -3 deleted; cumulative added 3,665. (3) expected_rdo 672,981 ->
672,983 B (+2 bytes, same 6,615 lines; digit-width changes and C2 cands
4..6 mv 0x00040000 -> 0x00040008); the brief's old-sha prefix
`53897685...4BAA` is wrong: full old sha is
`5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`
(suffix 3FDF0F). (4) Design doc slice 4 delta measured +136 lines / +125 nb
(numstat +155/-19; non-blank +144/-19); overall 2,154 / 1,981 / 168,484 B.
(5) `63f6f4f` stat 18 files +431/-93; the 6 golden binaries are `- -` in
numstat while expected_rdo is 2/2. (6) The slice-2/3 handoff "TX_64X64
blocked on emission-domain fix a3c6" was WRONG; slice 4 corrects it (quant
already in the compacted 32x32 token domain, no fix needed; old handoff
text stays as history).

The P4-3c docs pass (code at `6f7fde0`; baseline HEAD `9d4a288`; working
tree at the pass began clean on tracked files at `6f7fde0` with only
pre-existing untracked scratch - the concurrent P4-6 F0 work by p3-m3k was
starting in src/l20_api + tools/cli + src/l6_pipeline + src/l19_encoder and
was expected later in the pass; every P4-3c anchor is the `git show
6f7fde0:<file>` blob and earlier anchors remain `63f6f4f`/`9d4a288`; no
commit was made). Verified against `6f7fde0` and `9d4a288` blobs: six
goldens diff 0 with rdo new sha
`a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` (6,615
lines / 672,983 B; 21 changed lines, net 0) and `main_rdo.c` 21 changed
lines (186,093 B; `:3370-3398`); 29 `.obu` + 17 raws byte-identical to
`63f6f4f` (`git diff 63f6f4f 6f7fde0 -- src/l8_bitstream/tests/goldens`
empty); 21 changed `dtrace9` rows (row 6,587 case 0 A: Y `33a7bc95f4c90cea`
-> `0e64a5afac14d6e4`, fullDist 722,080 -> 680,224, fullCost 96,060,958 ->
90,703,390, cand fullCosts 396,358,941 -> 366,837,406 and 96,060,958 ->
90,703,390; plus 20 recon-hash rows B leaf1 Y/U, B leaf3 Y, D 6-8, D2
9/10/12, E 13-16, E2 17-20, F1 22/24, F2 26/28; unchanged 6,588/6,590/
6,592/6,598/6,608/6,610/6,612/6,614; all 29 dtrace9 recon digests equal the
committed decode-side raw region hashes); dtrace2..8 and cmp 16/17
unchanged; GATE 920,805/442 sha `8F022E82...` and p2search/p3rd/p4hdr/p4lvl
diff 0; matrix doc 68 / 58 / 13,960 B sha `377D4ED3...` byte-identical;
design doc 2,298 / 2,114 / 177,722 B (P4-3c `:2156-2298`; +144 lines / +133
nb); `6f7fde0` stat 5 files +304/-45. Live runs at this docs pass:
`verify_decode4 -InterSearch 64`, `-InterSearchC 64`, `-InterSearchM 64`,
`-InterSearch2 64` all exit 0 CONTENT 1:1 (194/211/212/209-byte artifacts;
libaom == libdav1d), plus `cite_check` and the table audit. Not re-run at
this docs pass: golden_rdo, full ctest (T 21/21 @ 378.57 s), matrix (T
PASS 39), l19/full l6 from a `6f7fde0` build (T l19 28/28 / 82,607, l6
432/432 / 571,836), the other six decode gates. Counts: md_core.cpp +49
added / -1 deleted nb (net +48; file 5,112 -> 5,160 nb, 5,510 -> 5,558
lines, 300,618 -> 303,460 B); test_forced_inter_driver.cpp +67 added / -2
deleted nb (596 -> 661 nb, 628 -> 695 lines, 28,279 -> 31,271 B; numstat
+69/-2); main_rdo.c +21/-21 lines (net 0; 186,092 -> 186,093 B);
expected_rdo +21/-21 lines (net 0; 672,983 B); design +144/-0 lines
(+133/-0 nb); cumulative P4 non-test src added 3,665 + 49 = 3,714 nb. Scope
at `6f7fde0`: P4-3b closed for all ten searched artifacts; P3/P4 full-RD
recon parity gap closed (all 29 dtrace9 recon digests == committed
decode-side raw hashes; no decision/rate/artifact byte moved); CLI/ABI
unchanged (single-frame keyframe at `0.4.0`); remaining: P4-3b handoff
items not exercised (txDepth-2 chains, rect TX, lossless gate) and P4-6 F0
(4-frame all-intra session loop + slot table + RPS header + multi-frame
stream/CLI, in flight; task-72) -> F1 low-delay P -> P4-4 multi-tile ->
P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
Discrepancies for the P4-3c pass: (1) task brief "+49/-1 nb" and cumulative
"+49": measured non-blank added 49 / deleted 1 (net +48; file 5,112 -> 5,160
nb); cumulative added 3,714 nb counts added lines. (2) test file numstat
+69/-2 lines; measured non-blank +67/-2 (596 -> 661 nb; 628 -> 695 lines).
(3) main_rdo.c 186,092 -> 186,093 B (+1 byte; 21/21 lines changed; LF/nb
unchanged at 3,431 / 3,335). (4) expected_rdo stays 672,983 B / 6,615 lines
(21/21 lines changed; sha `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`
-> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`);
brief's short sha `a1d5f09b...` matches. (5) design P4-3c +144 lines / +133
nb (numstat +144/-0; 168,484 -> 177,722 B; 2,154 -> 2,298 lines; 1,981 ->
2,114 nb). (6) `6f7fde0` stat 5 files +304/-45; the 6 golden binaries are
`- -` in numstat. (7) old dtrace9 case-0 values (96,060,958 / 722,080 /
`33a7bc95...`) in the P2-10b/P3-10 histories are superseded; old values stay
as history. (8) the pre-existing ungated golden_mdcore observation (20
"una" rows 39,543,540 vs 441,492,212; replay checks only prc/nic0/mbd/essc
and passes 432/432) is recorded as observation only, left for the generator
owner. Lead's full ctest run at `6f7fde0` under the concurrent P4-6 build
measured 383.69 s (author's clean run 378.57 s).

The P4-6 F0 docs pass (code at `8e85786`; baseline docs HEAD `ab1a1b9`;
working tree at the pass began clean on tracked files at `8e85786` with
only pre-existing untracked scratch - p3-m3k was concurrently starting F1
low-delay P (task-74) in src/ + tools/ + design doc and Lead docs were
being edited; every P4-6 F0 anchor is the `git show 8e85786:<file>` blob
and earlier anchors remain `6f7fde0`/`63f6f4f`/`9d4a288`; no commit was
made). Verified against `8e85786` and `ab1a1b9` blobs: seven goldens diff
0 with new `golden_p4rps` 6 rows / 233 B sha
`d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf` and
`expected_primitives` untouched at 920,805 / 442 sha `8F022E82...`; rdo
672,983 / 6,615 sha `a1d5f09b...`; p2search 60,034/665; p3rd 118,071/1,154;
p4hdr 1,261/13; p4lvl 2,462/52; 30 `.obu` + 18 raws (new
`structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` + TU sizes
165/171/157/165; `f0_4frame_recon.raw` 24,576 B sha `e80e4642...ea3a39`;
all 29 prior `.obu` + 17 prior raws byte-identical; `git diff 6f7fde0
8e85786 -- src/l8_bitstream/tests/goldens` = the two new binaries only);
matrix doc 72 lines / 62 nb / 15,845 B sha `0D8EFDFC...` (+18/-14; A-22
`:35`, B-04 `:44`, B-05 `:45`, old B-04..B-15 -> B-06..B-17); script 460 /
440 / 28,598 B; verify_decode4 1,238 / 1,189 / 61,490 B; design doc 2,506 /
2,309 / 190,606 B (P4-6 F0 `:2300-2506`; +208 lines / +195 nb); `8e85786`
stat 23 files +1,441/-160. Live runs at this docs pass: `verify_decode4
-F0AllIntra 64` exit 0 CONTENT 1:1 (libdav1d 4 frames = 24,576 B 12/12
planes, libaom == libdav1d), `cite_check`, table audit. Not re-run at this
docs pass: full ctest (T 21/21 @ 379.07 s author clean; Lead full run
382.22 s), matrix (T PASS 42), l6/l8/l19/cli/l7 exes from an `8e85786`
build (T/Lead measured), golden generators (T; new p4rps byte-identical),
other decode gates. Counts: non-test src +407 added nb (API files also
-80/-16 deleted; net +310); tools/cli +69 added nb; tests +473 added nb
(4 files); generator +63 nb + 6 rows; tools +146; CMake +4; matrix doc
+18/-14; design +208 lines / +195 nb; cumulative P4 non-test src 3,714 +
407 = 4,121 nb (CLI +69 more). Scope at `8e85786`: first multi-frame
milestone - 4-frame all-intra stream through the real session loop, RPS
table, per-frame header state and CLI; `gop_size` 0/1 semantics + flush/
EOF; all-intra KEY_FRAME only (trivial F0 slot table); only 64x64 4:2:0 F0
committed/gated; RPS pure oracle; ABI 0.4.0 additive; expected_primitives
untouched; 30 `.obu` + 18 raws; handoff F1 low-delay P (in flight; task-74)
-> P4-4 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC ->
P5 -> P6 -> P7. Discrepancies for the P4-6 F0 pass: (1) commit stat 23
files +1,441/-160; non-test src +407 is added non-blank, net +310; CLI
+69 added (net +29); cumulative 4,121 counts added lines (3,714 + 407).
(2) tests +473 added nb across 4 files (test_p4_6_rps 81, test_p4_1 96,
test_forced_inter_driver 122, test_cli 174/-2; numstat 91, 98, 127,
183/-2); test_cli.cpp 1,099/1,051/49,949 B. (3) design P4-6 F0 +208 lines
/ +195 nb (numstat +208/-0; 2,298 -> 2,506 lines; 2,114 -> 2,309 nb;
177,722 -> 190,606 B; brief's "207 lines" is 208 LF added, 13 blank).
(4) matrix doc +18/-14 lines, 68 -> 72 LF, 13,960 -> 15,845 B, sha
`377D4ED3...` -> `0D8EFDFC...`; old B-04..B-15 renumber B-06..B-17.
(5) verify_decode4 +66 nb (numstat +69/-1), conformance_matrix +80 nb
(numstat +83/-5), tools +146. (6) CMake +4 added nb (src/l6_pipeline 2/1;
tools/golden_gen 3 lines/2 nb). (7) expected_p4rps.txt 6 lines / 233 B (1
sps, 1 fhdr, 4 rps; ASCII+LF). (8) `-F0AllIntra 64` current parameter name
(`-F0` collides with `$f0` in PowerShell). (9) golden_mdcore 20 "una" rows
observation pre-existing, ungated, unchanged. (10) HEAD at pass end may
advance or tree may turn dirty from F1 (task-74) + Lead docs edits; anchors
are `git show 8e85786:<file>` blobs.

The P4-6 F1 docs pass (code at `4c8d63b`; baseline docs HEAD `5efc874`;
working tree at the pass began clean on tracked files at `4c8d63b` with
only pre-existing untracked scratch - p3-m3k was concurrently starting P4-4
multi-tile (task-76) in src/ + tools/ + design doc and Lead docs were being
edited; every P4-6 F1 anchor is the `git show 4c8d63b:<file>` blob and
earlier anchors remain `8e85786`/`6f7fde0`/`63f6f4f`/`9d4a288`; no commit
was made). Verified against `4c8d63b` and `5efc874` blobs: EIGHT goldens
diff 0 with new `golden_p4rps_f1` 11 rows / 435 B sha
`624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db` and
`expected_primitives` untouched at 920,805 / 442 sha `8F022E82...`; rdo
672,983 / 6,615 sha `a1d5f09b...`; p2search 60,034/665; p3rd 118,071/1,154;
p4hdr 1,261/13; p4lvl 2,462/52; p4rps 233/6 sha `d553e50c...`; 31 `.obu` +
19 raws (new `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` + TU
sizes 165/29/48/25; `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`;
frame 0 recon == F0 frame-0 recon; frame 1 recon == artifact A raw; all 30
prior `.obu` + 18 prior raws byte-identical; `git diff 8e85786 4c8d63b --
src/l8_bitstream/tests/goldens` = ONLY those two binaries); matrix doc 76
lines / 66 nb / 18,054 B sha `BEE90BDB...` (+18/-14; A-23 `:36`, B-06 `:47`,
B-07 `:48`, old B-06..B-17 -> B-08..B-19); script 497 / 475 / 31,685 B;
verify_decode4 1,309 / 1,257 / 65,055 B; design doc 2,677 / 2,470 / 201,695
B (P4-6 F1 `:2508-2677`; +171 lines / +161 nb); `4c8d63b` stat 34 files
+2,181/-67. Live runs at this docs pass: `verify_decode4 -F1LowDelay 64`
exit 0, 13 CONTENT 1:1 checks (libdav1d 4 frames = 24,576 B 0 differing,
libaom == libdav1d), `cite_check`, table audit. Not re-run at this docs
pass: full ctest (T 21/21 @ 381.63 s author clean; Lead full run 382.57 s), matrix (T PASS 45), l6/l7/l8/l19/cli
exes from a `4c8d63b` build (T/Lead measured), golden generators (T; new
p4rps_f1 byte-identical), other decode gates. Counts: non-test src +767
added nb (net +728); tools/cli +30 added nb (net +26); tests +778 added nb
(5 files); generator +202 nb + 11 rows; tools +109 (verify_decode4 69,
conformance_matrix 40); CMake +6; matrix doc +18/-14; design +171 lines /
+161 nb; cumulative P4 non-test src 4,121 + 767 = 4,888 nb (CLI +30 more =
99 total). Scope at `4c8d63b`: first real inter multi-frame encode path -
4-frame low-delay P chain through the session loop and CLI, carried adapted
CDFs with mandatory between-frame counter reset (`resetEcFrameContext
Counters`/`resetInterFcCounters`; both carriers keepCdfState +
interCdfBeginFrame/EndCarryFrame), primary_ref 0 + refresh BACKWARD for
P_SLICE, minimal LAST slot table, txDepth 0/1/2 single-leaf carried
emission (f2 txDepth 1), F1 surface bounded to 64x64 4:2:0 8-bit qp 100 30
fps level 0 SPS max <= 64x64 (`gop_size > 1`, `--gop` 2..255; other configs
refused); ABI 0.4.0 additive; expected_primitives untouched; 31 `.obu` + 19
raws; handoff P4-4 multi-tile (in flight; task-76) -> P4-7 RA -> P4-9
lossless -> P4-10 HBD -> P4-12 RC -> P5 -> P6 -> P7. Discrepancies for the
P4-6 F1 pass: (1) commit stat 34 files +2,181/-67; non-test src +767 is
added non-blank (net +728); tools/cli +30 added (net +26); cumulative 4,888
counts added lines. (2) tests +778 added nb across 5 files (test_p4_6_f1_rps
117, test_inter_symbols 91, test_p4_1 184, test_p4_6_f1_artifact 213,
test_cli 173/-1). (3) design P4-6 F1 +171 lines / +161 nb (numstat +171/-0;
2,506 -> 2,677 lines; 2,309 -> 2,470 nb; 190,606 -> 201,695 B). (4) matrix
doc +18/-14 lines, 72 -> 76 LF, 62 -> 66 nb, 15,845 -> 18,054 B, sha
`0D8EFDFC...` -> `BEE90BDB...`; actual B rows B-01..B-19 (A 23 / B 19 /
C 3 = 45), old B-06..B-17 -> B-08..B-19, NOT "B-08..B-21" as the commit
message says. (5) verify_decode4 +69 nb (61,490 -> 65,055 B),
conformance_matrix +40 nb (28,598 -> 31,685 B), tools +109. (6) CMake +6
added nb (src/l19_encoder 1/-1, src/l20_api 1/-1, src/l6_pipeline 2/-1,
tools/golden_gen 2/0). (7) expected_p4rps_f1.txt 11 lines / 435 B (1 sps, 1
khdr_f0, 1 khdr, 1 ihdr_a, 4 rps, 3 ihdr; ASCII+LF). (8) `-F1LowDelay 64`
current parameter name. (9) golden_mdcore 20 "una" rows observation
pre-existing, ungated, unchanged. (10) HEAD at pass end may advance or tree
may turn dirty from P4-4 multi-tile (task-76) + Lead docs edits; anchors are
`git show 4c8d63b:<file>` blobs.

The P4-4 docs pass (code at `5649b5a`; baseline docs HEAD `00f0455`; working
tree at the pass began clean on tracked files at `5649b5a` with only
pre-existing untracked scratch - p3-m3k was concurrently starting P4-9
lossless (task-78) in src/ + tools/ + design doc and Lead docs were being
edited; every P4-4 anchor is the `git show 5649b5a:<file>` blob and earlier
anchors remain `4c8d63b`/`8e85786`/`6f7fde0`/`63f6f4f`/`68a919d` as cited;
no commit was made). Verified against `5649b5a` and `00f0455` blobs: NINE
goldens diff 0 with new `golden_p4tile` 8 rows / 9,934 B sha
`387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331` and
`expected_primitives` untouched at 920,805 / 442 sha `8F022E82...`; rdo
672,983 / 6,615 sha `a1d5f09b...`; p2search 60,034/665; p3rd 118,071/1,154;
p4hdr 1,261/13; p4lvl 2,462/52; p4rps 233/6 sha `d553e50c...`; p4rps_f1
435/11 sha `624b924b...`; 33 `.obu` + 21 raws (new
`structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f...b3a2ce` +
`keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46ef...b8b8c8f`;
`structural_keyframe_256x128_tiles4.obu` 8,643 B sha `fde30fbb...c7a7ef` +
`keyframe_256x128_tiles4_recon.raw` 49,152 B sha `85b9a83a...f17058`; all 31
prior `.obu` + 19 prior raws byte-identical; `git diff 4c8d63b 5649b5a -- src/
l8_bitstream/tests/goldens` = ONLY those four binaries); matrix doc 84 lines
/ 74 nb / 22,058 B sha `356F6563...` (+10/-2; A-24 `:37` 4,278 B 1 frame,
A-25 `:38` 8,643 B 1 frame; B-20 `:63`, B-21 `:64`, B-22 `:65`, B-23 `:66`,
B-24 `:67`; B-01..B-19 unchanged); script 590 / 562 / 38,662 B;
verify_decode4 1,404 / 1,349 / 69,659 B; design doc 2,892 / 2,672 / 215,188
B (P4-4 `:2679-2892`; +215 lines / +202 nb); `5649b5a` stat 24 files
+2,185/-65. Live runs at this docs pass: `verify_decode4 -Tiles2 64` and
`-Tiles4 64` (both exit 0, 3 CONTENT 1:1 checks each, libdav1d 0 differing,
libaom == libdav1d), `cite_check`, table audit. Not re-run at this docs
pass: full ctest (T 21/21 @ 382.70 s author clean; Lead full run 381.10 s),
matrix (T PASS 52; Lead re-ran PASS 52), l6/l8/cli exes from a `5649b5a`
build, golden generators (T; new p4tile byte-identical), other decode gates.
Counts: non-test src +663 added nb (stream_writer.h 58, stream_writer.cpp
186, pipeline.h 36, pipeline.cpp 171, av1_gpu_enc.h 18, av1_gpu_enc.cpp 194;
deletions 49) + CMake +5 + tools/cli 53 = 721; tests +731 (l6 test_p4_4_tiles
265, l8 test_p4_4_tiles 227, test_cli 239); generator +251 (composition.c
223, main_p4tile.c 20, expected_p4tile.txt 8) + 8 rows; tools +186
(verify_decode4.ps1 93, conformance_matrix.ps1 93); matrix doc +10/-2;
design +215 lines / +202 nb; cumulative P4 non-test src 4,888 + 663 = 5,551
nb (CLI +53 more = 152 total). Scope at `5649b5a`: first decoder-verified
multi-tile AV1 streams - uniform power-of-two tiles on the full-SB keyframe
surface, one OBU_FRAME tile group (1-byte 0x00 tile group header when >1
tiles; LE size-1 prefixes for non-last tiles; last raw), `tile_info` uniform
flag + unary cols/rows + tile id + 2-bit size field from max NON-LAST,
per-tile fresh CDFs + tile-local pAbove/pLeft/NA + tile-relative prediction
availability, tile-relative availability finding, session/CLI `--tiles CxR`,
keyframes only (F0/F1 with tiles refused), ABI 0.4.0 additive,
expected_primitives untouched, 33 `.obu` + 21 raws; handoff P4-9 lossless
(in flight; task-78) -> P4-10 HBD -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7;
multi-tile beyond P4-4 open. Discrepancies for the P4-4 pass: (1) commit
stat 24 files +2,185/-65; non-test src +663 is added nb (deletions 49); CMake
+5 added nb (l6 +2/-1, l8 +1/-1, golden_gen +2/-0; numstat +6/-2, one blank
added); tools/cli +53 added nb (numstat +54/-4); 721 = 663 + 5 + 53;
cumulative 5,551 counts added lines (4,888 + 663); CLI tool +53 more = 152
total. (2) tests +731 added nb across 3 files (l6 265, l8 227, test_cli 239);
numstat added 275/242/247. (3) design P4-4 +215 lines / +202 nb (numstat
+215/-0; 2,677 -> 2,892 lines; 2,470 -> 2,672 nb; 201,695 -> 215,188 B) -
brief/design NB says "+201"; measured +202. (4) matrix doc +10/-2, 76 -> 84
LF, 66 -> 74 nb, 18,054 -> 22,058 B, sha `BEE90BDB...` -> `356F6563...`;
A-24/A-25 + B-20..B-24 appended, no renumbering of B-01..B-19. (5)
verify_decode4 +93 added nb (numstat +96/-1; 65,055 -> 69,659 B),
conformance_matrix +93 added nb (numstat +99/-6; 31,685 -> 38,662 B), tools
+186. (6) generator +251 added nb (composition.c 223, main_p4tile.c 20,
expected_p4tile.txt 8; numstat +229/-1, +21/0, +8/0; +8 rows); composition.c
+229 numstat / +223 nb. (7) expected_p4tile.txt 8 lines / 9,934 B ASCII+LF,
8 cells; row byte fields 31/329/329/332/998/53/582/580. (8) `-Tiles2 64`/
`-Tiles4 64` current parameter names. (9) `golden_mdcore` 20 "una" rows
observation pre-existing, ungated, unchanged. (10) slice total added nb
2,101 (663 + 5 + 53 + 731 + 251 + 186 + 10 + 202) vs design NB "+2,100" (off
by one, the design +201 vs +202); deleted nb 65 matches numstat -65; numstat
+2,185 = 2,101 nb + 84 blank added lines. (11) HEAD at pass end may advance
or tree may turn dirty from P4-9 lossless (task-78) + Lead docs edits;
anchors are `git show 5649b5a:<file>` blobs.

The P4-9 lossless + fixup docs pass (code `7f88cd6`, generator UB fixup
`e0c4edc`; baseline docs HEAD `023de87`; working tree at pass start was clean
on tracked files at `e0c4edc` with only pre-existing untracked scratch -
p3-m3k was concurrently starting P4-10a 10-bit keyframe (task-80) in src/ +
tools/ + design doc and Lead docs were being edited; every anchor is the
`git show e0c4edc:<file>` blob, falling back to `git show 7f88cd6:<file>`
where e0c4edc did not touch; no commit was made). Verified against `e0c4edc`
and `023de87` blobs: TEN goldens diff 0 with new `golden_p4lossless` 14 rows /
2,428 B sha `9338ef8d...d22e11` (6 header cells 20/19/23/20/22/21 B + 8 WHT
rows with 65 ints; eob 0/1/16) and GATE 920,805/442 sha `8F022E82...`, rdo
672,983/6,615 sha `a1d5f09b...`, p2search 60,034/665, p3rd 118,071/1,154,
p4hdr 1,261/13, p4lvl 2,462/52, p4rps 233/6 sha `d553e50c...`, p4rps_f1 435/11
sha `624b924b...`, p4tile 9,934/8 sha `387accfb...` unchanged; 36 `.obu` + 24
raws (new lossless64 601 B sha `1c3c0466...b0364a` + raw 6,144 B sha
`5a2b2f65...a22f7`; lossless128 9,884 B sha `815e9e3a...13d860` + raw 24,576
B sha `efc717cd...51f9ec`; F0 lossless 3,134 B sha `ebc30cc9...d378615` + raw
12,288 B sha `c8e23c74...9ffc08`; all 33 prior `.obu` + 21 prior raws
byte-identical; `git diff 5649b5a e0c4edc -- src/l8_bitstream/tests/goldens`
= ONLY the 6 new binaries); expected_primitives untouched; matrix doc 94
lines / 84 nb / 26,993 B sha `DB6C42E4...` (+12/-2; A-26..A-28 `:39-41`,
B-25..B-30 `:71-76`, P4-9 note `:93`; B-01..B-24 unchanged); script 675 /
645 / 46,438 B; verify_decode4 1,544 / 1,485 / 76,255 B; design doc 3,045 +
/ 2,813 nb / 224,570 B (P4-9 `:2894-3045`; fixup `:3010-3033`; P4-9 +129
lines/+118 nb then fixup +24/+23 = +153/+141); `7f88cd6` 24 files +1,577/-35
(18 text + 6 binaries; 3 CMake edits), `e0c4edc` 2 files +27/-4. FIXUP STORY:
committed `golden_p4lossless` at `7f88cd6` was UB/nondeterministic - both WHT
eob loops in `svtd_p4lossless_drive` did `lv[q] = buf[q]/4; if (lv[scan[q]]
!= 0) eob = q + 1;` in one loop where `lv` is raster order and `scan[q]` maps
scan position -> raster index, so `scan[q] > q` read an unwritten `lv` slot
(q=2, scan[2]=4 reads lv[4]); author's zero-stack run hid it; Lead's clean
rebuild gave 2,429 B / 14 lines vs expected 2,428 B, 4 Compare-Object diffs
(`wht4x4_0` eob 10 then 11; `wht4x4_1` src[0]=130 vs 129, levels
{1,0,0,0,1,...}); a scratch stack-dirtying harness reproduced it; committed
expected file was already correct. `e0c4edc` fixes both loops (+3/-4:
populate all 16 lv first then compute eob; dq stays lv*4); expected file NOT
regenerated (sha unchanged); clean rebuild 6/6 runs byte-identical; 0xA5 and
0x5A dirty-stack harness byte-identical; ten goldens diff 0; ctest 21/21 @
379.78 s author. The earlier "ten goldens diff 0" claim at `7f88cd6` is
SUPERSEDED for the generator; `e0c4edc` is the reproducible state; design note
`:3010-3033` records it. Live runs at this docs pass: `verify_decode4
-Lossless64 64`, `-Lossless128 128`, `-LosslessF0 64` (all exit 0; 3 plane
CONTENT 1:1 + group line for 64/128, 6 plane + group for F0; libaom ==
libdav1d), `cite_check`, table audit. Not re-run at this docs pass: full
ctest (T 21/21 @ 378.26 s author clean; Lead full run 382.29 s at `7f88cd6`;
fixup author 379.78 s), matrix (T PASS 61; Lead verified PASS 61), l6/l8/cli
exes from a `7f88cd6`/`e0c4edc` build, golden generators (T; clean rebuild 6/6
byte-identical after fixup), other decode gates. Counts: non-test src added
216 (l20 29, l6 187) + CMake added 6 / -2 + CLI added 20 / -10 = 242 added;
tests +623 added / -3; generator +290 added (composition cumulative 261,
main 15, expected 14) + 14 rows; tools +225 added / -6; matrix doc +12/-2;
design +153 lines / +141 nb; cumulative P4 non-test src 5,551 + 216 = 5,767 nb
(5,793 incl. CMake +6 + CLI +20; message +244 / 5,795 double-counts CMake
net 4 inside "l6 pipeline 191" and counts CMake net 4 instead of added 6).
Scope at `e0c4edc`: keyframe lossless landed and reproducible - qp 0 /
`--lossless` coded_lossless/all_lossless q0 header (existing l7 path, no
header source change) + ONLY_4X4 4x4 WHT walk over the forced tree, per-TU 4x4
intra prediction from current recon (U then V), 64x64 CS4 + 128x128 grid
4:2:0 keyframes + F0 2-frame all-intra, 64x64 mono walked; lossless low-delay
P (`--gop`), lossless multi-tile and non-multiple-of-64 refused at create;
`--lossless` + non-zero `--qp` usage exit 2; ABI 0.4.0 unchanged;
expected_primitives untouched; 36 `.obu` + 24 raws; handoff P4-10a 10-bit
keyframe (task-80, in flight) -> P4-10b -> P4-7 RA -> P4-12 RC -> P5 -> P6 ->
P7. Discrepancies for the P4-9 pass: (1) `7f88cd6` 24 files +1,577/-35 (18
text + 6 binaries; 3 CMake edits), `e0c4edc` 2 files +27/-4; union 24 files
+1,604/-39. (2) non-test src added 216 (l20 24+5=29, l6 161+26=187); CMake
added 6 / deleted 2 (l6 2/1, l8 2/1, golden_gen 2/0; net 4); CLI added 20 /
deleted 10; 216+6+20 = 242 added nb; the `7f88cd6` message's "non-test src
+244 (l20 29, l6 pipeline 191, CMake 4, cli_main 20)" double-counts the CMake
net 4 inside "l6 pipeline 191" (= 187+4) and adds CMake 4 again; cumulative
P4 non-test src 5,767 nb (non-test-src-only) or 5,793 incl. CMake+CLI added,
5,795 only under +244. (3) tests added nb 623 (l8 147, l6 181, test_cli 295)
/ deleted 3; message "+661 added (l8 157, l6 193, cli 311)" uses numstat
added LINES for l8/l6 and overstates cli by 3 (numstat +308/-3; 658 added
lines, 623 added nb). (4) generator added nb 290 (composition cumulative 261,
main_p4lossless 15, expected 14) + 14 rows; P4-9 alone composition +262 nb,
fixup +3/-4 -> cumulative +261 (numstat final composition +269/-0; 8,876/
8,493/462,540 -> 9,145/8,754/472,967 B). (5) design P4-9 +129/+118 then fixup
+24/+23 -> +153/+141 (2,892/2,672/215,188 -> 3,045/2,813/224,570 B; at
`7f88cd6` 3,021/2,790/223,026 B); message says +129 lines. (6) matrix doc
+12/-2, 84 -> 94 LF, 74 -> 84 nb, 22,058 -> 26,993 B, sha `356F6563...` ->
`DB6C42E4...`; A-26..A-28 + B-25..B-30 appended, no renumbering of
B-01..B-24; B-25 at `:71` (not `:63`); PASS 61 = A 28 + B 30 + C 3
(ST-01..ST-03). (7) verify_decode4 +137 added nb / -1 deleted (numstat
+141/-1; 69,659 -> 76,255 B), conformance_matrix +88 added nb / -5 deleted
(numstat +90/-5; 38,662 -> 46,438 B), tools +225. (8) expected_p4lossless 14
lines / 2,428 B: 6 header cells 20/19/23/20/22/21 B + 8 WHT rows (65 ints
each; eob 0/1/16x6); sha unchanged by fixup. (9) matrix rows count 4/4/7
CONTENT 1:1 checks (plane + group); the brief's "3 each" counts group lines
only. (10) no B IVF row for F0 lossless (test_cli checks IVF exit 0).
(11) `golden_mdcore` 20 "una" rows observation unchanged. (12) ctest: Lead
382.29 s / author 378.26 s at `7f88cd6`, fixup author 379.78 s; AGENTS
current state matches. (13) HEAD at pass end may advance or tree may turn
dirty from P4-10a 10-bit keyframe (task-80) + Lead docs edits; anchors are
`git show e0c4edc:<file>` blobs.

GPU-required tests
skip with a `SKIP:`-prefixed message when no CUDA device is present.
`ctest --test-dir build` runs all twenty-three.

## 2026-12-26: l17_inter highbd warp twin landed

- `l17_inter::highbdWarpAffineC`, `l17_inter::highbdWarpPlane`, and
  `l17_inter::av1WarpPlane` in `src/l17_inter/warped_motion.h` /
  `warped_motion.cpp` port the parked `svt_av1_highbd_warp_affine_c`
  (`warped_motion.c:719-:827`), `highbd_warp_plane` (`:829-:866`), and
  `svt_av1_warp_plane` (`:868-:904`) from the CuPort-generated reference
  extractions under `build/cuport/needed/reference/` and
  `build/cuport/needed_extra/reference/`.
  It uses packed 10-bit reference planes (`ref8b` plus `ref2b`, two low bits)
  and the existing port helpers `roundPowerOfTwo`, `clampInt`, `aomMin`,
  `aomMax` and `warpedFilter`.
- The compiled-vendor A3W golden now includes 18 highbd rows (`hbwarp` x6,
  `hbwarpc` x1, `hbwarp_comp` x3, `hbwplane` x6, `hwplane` x2) generated by
  `tools/golden_gen/main_a3w.c` through `svt_a3w_gen.c`. The first 519
  expected lines are byte-identical; the file is 537 lines / 15,499 B,
  SHA-256 `05104B70D337C4BA6568A5B1A914B3966143DAF96EDAC7653C267933B156DA13`.
- Regression test `golden hbwarp/hbwarpc/hbwarp_comp` in
  `src/l17_inter/tests/test_inter_golden.cpp` (plus highbd plane and
  dispatcher rows): 1 case / 636 assertions passed. Full `l17_inter`: 202/202
  cases, 166,757 assertions passed.
- Full Release CTest: 25/25 passed in 197.87 s (after the NVRTC PTX cache, av1_bench_verify, and the experimental GPU64 bit-exact test). GATE remains 920,805 B / 442
  lines, byte-identical. `makeMaskedWarpInterPredictor` and
  `encMakeInterPredictor` now route the `is16bit` arm through
  `av1WarpPlane`; the lowbd arm is unchanged. `test_enc_prediction.cpp`
  covers the highbd route and masked-warp staging tests (full l17_inter
  203/203 cases, 167,271 assertions). The CLI still refuses 10-bit inter.
- `l10_filters::grain::addFilmGrain` in `src/l10_filters/grain.h` /
  `grain.cpp` ports the generated reference `svt_av1_add_film_grain`
  (`Codec/enc_dec_process.c:349-415`) over a minimal `FilmGrainPicture`
  carrier. New compiled-vendor target `golden_grain` compiles pinned
  `grainSynthesis.c` plus the verbatim wrapper and emits the 42-byte golden
  `grainwrap 1480618065 645328287 4151669123` (SHA-256
  `A047F7C37D0858CB8BDF21BF3223AD933C012D75B72BE1B4525594CCF99D3D29`).
  `test_grain.cpp` replay passes 6/6 assertions. The highbd branch inside
  `addFilmGrainRun` and encoder film-grain signalling remain parked.

## 2026-12-27: native FFmpeg adapter and CUDA-frame input

- `Av1GpuEnc` adopts an externally supplied `CUcontext`/`CUstream` per encoder
  operation on the calling thread (`Av1GpuCfg.cuda_context` /
  `cuda_stream`), avoiding cross-thread destruction of gpurt's thread-local
  adoption scope. `av1_cli_tests` verifies create on the main thread and
  send/receive/destroy on a worker thread: 181 assertions passed.
- `tools/ffmpeg_plugin/av1_gpuenc.c` is built as an FFmpeg 7.1 `FFCodec` in
  sibling checkout `../ffmpeg-cusv1` (commit `adcf20da26...`) with
  `--enable-ffnvcodec` and nv-codec-headers `sdk/12.2`. It lists
  `av1_gpu`, supports `yuv420p`, `yuv420p10le`, `gray`, and `AV_PIX_FMT_CUDA`.
  The CUDA-frame path uses `av_hwframe_transfer_data` (copy, not zero-copy);
  a 64x64 CUDA-frame encode produced the same 110-byte IVF / 66-byte payload
  as the software path and CLI, and independent decode matched the 6,144-byte
  recon raw 1:1.
- The adapter maps FFmpeg `-g 0` to CuSV1 all-intra multi-frame,
  `-g > 1` to low-delay P, and uses `AV_CODEC_CAP_DELAY` plus a `frame == NULL`
  flush/drain path. Complete-sequence FATE smoke runs (20/33/32/10/10/10/20
  frames all-intra, plus 20-frame 64x64 low-delay P) all matched IVF header,
  packet count, FFprobe frame count, PTS `0..N-1`, and decoder agreement.
- `tools/fate/fate_matrix.json` and `tools/fate/run_fate_matrix.ps1` now drive
  the FATE regression workflow without committing samples: 18 single-frame
  rows plus 8 complete-sequence multi-frame rows, all PASS, with cache
  size/SHA-256 checks and separate `fate_regression` output. This is not AV1
  conformance and not an SVT-AV1 parity claim.

## 2026-12-30: multi-tile and monochrome loop restoration

- Multi-tile restoration (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `encodeFrameKeyframeTilesQ` accepts optional `KeyframeRestorationState` and a
  per-tile array of `entropy::RestorationRunningRefs*`; each tile starts from
  default restoration refs. `encodeKeyframeTilesGrid` runs pass 1, the
  full-frame multi-unit `restorationDriveFrame`, resets per-tile writers/CDFs,
  runs pass 2 with per-tile restoration coefficient emission, and keeps the
  filtered recon. `assembleLegacyTiles` copies restoration type/unit-size into
  `FrameConfig`. Explicit multi-tile keyframe/all-intra restoration is no
  longer refused at create.
- Monochrome restoration (`src/l10_filters/restoration_pick.cpp`,
  `src/l7_entropy/header_symbols.cpp`, `src/l19_encoder/forced_inter_driver.cpp`,
  `src/l20_api/av1_gpu_enc.cpp`): `restorationDriveFrame` has a monochrome mode
  (plane 0 only, chroma `RESTORE_NONE`); `encodeRestorationMode` writes
  `av1_num_planes(cm)` planes (1 for monochrome; AV1 spec 5.9.20, dav1d/libaom;
  the pinned SVT reference hardcodes 3). Tile-local `encodeFrameKeyframeGridQ`
  emission adds the restoration state's tile origin to SB coordinates, and
  64x64 mono restoration routes through the generalized low-delay helper.
- Multi-tile and all-intra multi-frame deblock/CDEF (`src/l20_api/av1_gpu_enc.cpp`):
  `encodeKeyframeTilesGrid` runs deblock then CDEF after pass 1, snapshots the
  deblocked recon before CDEF for restoration stripe boundaries, and feeds the
  filtered recon into restoration pass 2; `assembleLegacyTiles` and
  `emitAllIntraFrame` write the deblock/CDEF header fields; create accepts
  explicit tiles and `gop_size == 0` for these filters, while low-delay P
  remains refused.
- 10-bit restoration (`src/l12_convolve/convolve.cpp`,
  `src/l10_filters/restoration_pick.cpp`, `src/l6_pipeline/pipeline.cpp`,
  `src/l20_api/av1_gpu_enc.cpp`): added production
  `convolve::wienerConvolveAddSrcHighbd`, `restorationDriveFrameHighbd`
  (8-bit downshifted search then highbd filtering), and optional restoration
  emission in `encodeFrameKeyframeGridHbd10Q` and `encodeFrameInterHbd10Q`;
  the 10-bit keyframe encoders and `lowDelayPEncodeFrame10` run the two-pass
  restoration orchestration for single/multi-tile, all-intra and low-delay P
  frames.
- Monochrome deblock/CDEF (`src/l20_api/av1_gpu_enc.cpp`,
  `src/l6_pipeline/cdef_apply.cpp`, `src/l7_entropy/header_symbols.cpp`):
  deblock uses zero chroma scratch and copies luma only;
  `applyCdefToRecon8` takes a trailing monochrome flag and sets
  `numPlanes = 1`; `encodeLoopfilter` and `encodeCdef` omit chroma levels and
  UV strength for monochrome, matching the decoders.
  Mono keyframes support deblock, CDEF and the full deblock -> CDEF -> restoration chain.
- Low-delay P deblock/CDEF (`src/l19_encoder/forced_inter_driver.cpp`,
  `src/l6_pipeline/deblock_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `LowDelayPEncoder` carries deblock/CDEF flags; `lowDelayPEncodeMultiTile`
  applies deblock then CDEF after pass 1, keeps pre-CDEF recon for
  restoration boundaries, writes the picked header parameters, and keeps the
  filtered recon when restoration is off.
  64x64 deblock/CDEF sessions route through this generalized helper.
  `applyDeblockToRecon8` takes optional per-64x64-tile `DeblockBlockInfo`
  (mode, refFrame0, txDepth, skip) so P-frame deblocking uses the decided
  transform depth.
  8-bit 4:2:0 and monochrome low-delay P are supported; 10-bit low-delay P is
  wired below (CDEF-4d R4b-10).
- 10-bit keyframe deblock/CDEF (`src/l6_pipeline/deblock_apply.cpp`,
  `src/l6_pipeline/cdef_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `applyDeblockToRecon10` and `applyCdefToRecon10` take uint16 planes and
  sample strides.
  The highbd keyframe helpers wire them before restoration and
  snapshot pre-CDEF context through `restorationDriveFrameHighbd`.
  Both 10-bit keyframe encoders run deblock, CDEF and restoration in
  reference order for single/multi-tile, all-intra and monochrome frames.
  10-bit low-delay P deblock/CDEF is wired by CDEF-4d R4b-10 (below).
- 10-bit low-delay P deblock/CDEF (`src/l19_encoder/forced_inter_driver.cpp`,
  `src/l6_pipeline/deblock_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `lowDelayPEncodeFrame10` runs deblock then CDEF after pass 1, snapshots the
  deblocked recon before CDEF for restoration boundaries, feeds the filtered
  recon into the highbd two-pass restoration drive, and writes the picked
  deblock levels and CDEF strength into the frame header.
  `applyDeblockToRecon10` gained the optional per-64x64-tile `DeblockBlockInfo`
  override; the 10-bit P deblock grid uses the signalled single-ref LAST,
  skip=0, tx_depth=0 HBD leaf state with the decided prediction mode.
  The create refusals for 10-bit low-delay P deblock/CDEF were removed.
  External probe over 12 cases (4:2:0 and monochrome, 64x64 single-tile through
  192x128 3x2, 2 to 8 frames, deblock/CDEF/full chain): all enc/dec exit 0,
  streams and recons differ from baseline, and FFmpeg/libdav1d decoded raw
  equals encoder recon; libaom-av1 also matched recon on the 2-frame 4:2:0/mono
  and 64x64 mono cases.
- Lossless filter combinations (CDEF-4d R4b-11, 2026-12-30)
  (`src/l20_api/av1_gpu_enc.cpp`, `src/l19_encoder/forced_inter_driver.cpp`):
  lossless frames accept the `--deblock`, `--cdef` and `--restoration` flags and
  bypass the filters, matching the reference's `coded_lossless`/`all_lossless`
  gates (`md_config_process.c:1035-1048`); the frame header writer omits the
  loop-filter/CDEF/restoration syntax in those cases. Every keyframe and
  low-delay encode path guards filter application with `qp != 0`. The create
  refusals for lossless filter flags were removed, and the cdef/restoration
  64-alignment check now applies only to lossy frames (qp != 0). External probe over 17
  lossless cases (8/10-bit keyframe and low-delay P, 4:2:0 and monochrome,
  single/multi-tile, partial-edge 176x144, full chain and
  single-flag/restoration-only arms): all
  enc/dec exit 0, recon equals source, and FFmpeg/libdav1d and libaom-av1
  decoded raw equals recon/source. FFmpeg acceptance includes
  `ldp128_lossless_filters.obu` and `ten10_ldp128_2f_lossless_filters.obu`.
- 8-bit 4:4:4 lossless keyframes (4:4:4 slice 1, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l8_bitstream/stream_writer.cpp`,
  `src/l20_api/av1_gpu_enc.cpp`, `tools/cli/y4m_reader.cpp`):
  `AV1_GPU_CHROMA_444` and C444 y4m input; `StreamConfig.chroma444` selects
  the HIGH profile (1) with subsampling 0/0; `encodeFrameKeyframeGridQ`
  gained `chroma444`, running the lossless 4x4 WHT leaf path with full-size
  chroma planes and luma-sized chroma blocks; recon returns full-size U/V.
  Supported: 8-bit 4:4:4 lossless single-tile keyframes at multiples of 64,
  single-frame and all-intra multi-frame. 4:4:4 lossy, 10-bit 4:4:4, 4:4:4
  low-delay P/multi-tile and 4:2:2 remain open. External probe over 6 cases
  (64x64, 128x128, 192x128, 256x128; 1 and 2 frames; one with bypassed
  filter flags): FFmpeg/libdav1d and libaom-av1 decode to the exact 4:4:4
  source bytes and recon equals source. FFmpeg acceptance includes
  `y444_lossless_128_2f.obu`.
- 8-bit 4:4:4 lossy keyframes (4:4:4 slice 2, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): the
  4:4:4 lossless-only refusal was lifted for 8-bit single-tile keyframes at
  64-multiple dimensions. In `encodeKeyframeGridLeaf64` the 4:4:4 lossy
  chroma branch codes each 64x64 DC_PRED block as four TX_32X32 DCT_DCT TUs
  per plane (AV1 caps chroma transforms at TX_32X32 via
  `av1_get_adjusted_tx_size(TX_64X64)`), with per-TU prediction from the
  current reconstruction in raster order; chroma coefficient buffers hold
  4x1024 entries per leaf. 4:4:4 in-loop filters are refused for lossy
  frames; 4:4:4 low-delay P/multi-tile/10-bit and 4:2:2 remain open.
  External probe over 6 lossy cases (64x64 q100; 128x128 q100/q50;
  192x128 and 256x128 q100; 128x128 2f q100): FFmpeg/libdav1d and
  libaom-av1 decode to encoder recon. FFmpeg acceptance includes
  `y444_lossy_128_2f.obu`.
- 8-bit 4:4:4 multi-tile keyframes (4:4:4 slice 3, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l6_pipeline/pipeline.h`,
  `src/l20_api/av1_gpu_enc.cpp`): the 4:4:4 multi-tile create refusal was
  removed. `encodeFrameKeyframeTilesQ` gained a trailing `chroma444` flag and
  uses full-size chroma planes (cw=W, ch=H) for 4:4:4; `encodeKeyframeTilesGrid`
  validates and copies full-size chroma, allocates 4x1024 chroma coefficient
  slots per leaf, and passes the flag through. The per-tile 64x64 leaf chroma
  branches are the four-TX_32X32 lossy / 4x4 WHT lossless paths from slices 1-2.
  Supported: 8-bit 4:4:4 lossless and lossy explicit-tile keyframes at
  64-multiple dimensions, single-frame and all-intra multi-frame. 4:4:4
  in-loop filters are refused for lossy frames; low-delay P, 10-bit 4:4:4
  and all 4:2:2 remain open. External probe over 8 multi-tile cases (lossless
  and qp100; 128x128 1f 2x1, 128x128 2f 2x2, 192x128 1f 2x1, 256x128 2f 2x2):
  lossless recon equals source, lossy recon differs from source, and
  FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg acceptance
  includes `y444_mt_lossless_128_2f.obu` and `y444_mt_lossy_128_2f.obu`.
- 10-bit 4:4:4 lossless keyframes (4:4:4 slice 4, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l6_pipeline/pipeline.h`,
  `src/l20_api/av1_gpu_enc.cpp`, `src/l8_bitstream/stream_writer.cpp`,
  `tools/cli/y4m_reader.cpp`): added the C444p10 y4m tag (2 bytes/sample
  little-endian, full-size U/V planes); `validateStream` admits HIGH-profile
  (profile 1) 10-bit 4:4:4; `encodeFrameKeyframeGridHbd10Q` gained a trailing
  `chroma444` flag that requires non-monochrome lossless 64-multiple frames,
  sets cw/ch to width/height and emits full-size leaf64 chroma as 4x4 WHT TUs
  with BLOCK_64X64 chroma blocks; `encodeKeyframeTileGrid10` sizes, loads and
  returns full-size chroma planes and passes the flag; CLI default U/V strides
  for 10-bit 4:4:4 are width*2 bytes. Supported: 10-bit 4:4:4 lossless
  single-tile keyframes at 64-multiple dimensions, single-frame and all-intra
  multi-frame. 10-bit 4:4:4 lossy/multi-tile and all 4:4:4 low-delay P remain
  refused. External probe over 5 lossless cases (64x64 1f, 128x128 1f/2f,
  192x128 1f, 256x128 1f): recon == source and FFmpeg/libdav1d and libaom-av1
  decode raw yuv444p10le equal to recon/source. FFmpeg acceptance includes
  `y444p10_lossless_64_2f.obu`.
- 10-bit 4:4:4 lossy keyframes (4:4:4 slice 5, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): the
  HBD leaf64 walk gained a 4:4:4 lossy chroma branch coding each 64x64
  DC_PRED chroma block at luma coordinates as four TX_32X32 DCT_DCT TUs per
  plane with per-TU DC prediction from the current reconstruction in raster
  order (HBD forward/inverse transform, quantizeFpHb, BLOCK_64X64 emission,
  full-size recomposed U/V). The create path accepts 10-bit 4:4:4 lossy
  single-tile keyframes and keeps refusing 10-bit 4:4:4 multi-tile; 4:4:4
  in-loop filters remain refused for all lossy frames. External probe over 6
  lossy cases (64x64 1f q100, 128x128 1f q100/q50, 128x128 2f q100, 192x128
  1f q100, 256x128 1f q100): recon differs from source and FFmpeg/libdav1d and
  libaom-av1 decode raw yuv444p10le equal to encoder recon. FFmpeg acceptance
  includes `y444p10_lossy_64_2f.obu`.
- 10-bit 4:4:4 multi-tile keyframes (4:4:4 slice 6, 2026-12-30)
  (`src/l20_api/av1_gpu_enc.cpp`): removed the 10-bit 4:4:4 multi-tile create
  refusal. `encodeKeyframeTilesGrid10` derives full-size 4:4:4 chroma geometry
  (cw/ch = W/H, per-tile chroma = tile dims), copies full-size source tiles and
  writes full-size recon tiles, and passes the trailing `chroma444` flag to
  every per-tile HBD walk; the leaf64 HBD 4:4:4 lossless/lossy branches from
  slices 4-5 run per tile. Supported: 10-bit 4:4:4 lossless and lossy
  explicit-tile keyframes at 64-multiple dimensions (2x1/2x2; single-frame and
  all-intra multi-frame). 4:4:4 in-loop filters remain refused for lossy
  frames, so filtered 4:4:4 multi-tile remains open. External probe over 8
  multi-tile cases (lossless and qp100 for 128x128 1f 2x1, 128x128 2f 2x2,
  192x128 1f 2x1, 256x128 2f 2x2): lossless recon == source, lossy recon differs
  from source, and FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le equal
  to encoder recon. FFmpeg acceptance includes
  `y444p10_mt_lossless_128_2f.obu` and `y444p10_mt_lossy_128_2f.obu`.
- 4:4:4 deblock (4:4:4 slice 7, 2026-12-30)
  (`src/l10_filters/deblock_driver.h`, `src/l10_filters/deblock_driver.cpp`,
  `src/l6_pipeline/deblock_apply.h`, `src/l6_pipeline/deblock_apply.cpp`,
  `src/l20_api/av1_gpu_enc.cpp`): `DeblockContext` gained
  `chromaSubsamplingX/Y` (default 1/1, 4:2:0 unchanged); `loopFilterSb` sets
  the chroma DeblockPlane subsampling from the context and `setupDstPlanes`
  derives chroma dims and strides from each plane's subsampling, so 0/0
  filters 4:4:4 chroma (TX_32X32 inside a 64x64 block: internal 32px edges
  plus coding-block edges). `applyDeblockToRecon8/10` gained a trailing
  `chroma444` flag (cStride >= full chroma width, ctx subsampling 0/0);
  `deblockEncRecon`/`keyframeDeblock10` size and copy full-size chroma
  scratch. Lossy 8-bit and 10-bit 4:4:4 keyframes accept `--deblock`;
  create refuses only CDEF and restoration on 4:4:4 lossy frames. External
  probe over 6 cases (8-bit 64x64 q200, 128x128 2f 2x1 q100, 192x128 2x1
  q100; 10-bit 64x64 q100, 128x128 2f 2x1 q100, 192x128 2x1 q100): stream and
  recon differ from the unfiltered baseline and FFmpeg/libdav1d and libaom-av1
  decode to encoder recon. FFmpeg acceptance includes
  `y444_deblock_128_2f.obu` and `y444p10_deblock_128_2f.obu`.
- 4:4:4 CDEF (4:4:4 slice 8, 2026-12-30)
  (`src/l10_filters/cdef_driver.h`, `src/l10_filters/cdef_driver.cpp`,
  `src/l10_filters/cdef.cpp`, `src/l6_pipeline/cdef_apply.h`,
  `src/l6_pipeline/cdef_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `CdefFrameCtx` gained trailing `chromaSubsamplingX/Y` (default 1/1) and
  `cdefFrame` derives xdec/ydec from it. The 8-bit `cdefFilterFbLbd`
  dispatch sends 4:4:4 chroma (xdec=ydec=0, pli!=0) to
  `cdefFilterFbLbdImpl` with BLOCK_8X8, bsizex=bsizey=3, pli=1 and
  isLuma=0: chroma strength/damping semantics while reusing the luma-derived
  8x8 direction, matching libaom `av1_cdef_filter_fb` (the pinned SVT
  enc_cdef.c hardcodes 4:2:0); the 16-bit `cdefFilterFb` already handled
  xdec=ydec=0 with pli=1. `applyCdefToRecon8/10` gained a trailing
  `bool chroma444 = false` (cStride >= full chroma width, full-size padded
  chroma and stride, ctx subsampling 0/0), and `cdefApplyEnc`/
  `keyframeCdef10` pass the full-size chroma stride and flag. Lossy 8-bit
  and 10-bit 4:4:4 keyframes accept `--cdef` and `--deblock --cdef`; create
  refuses only restoration on lossy 4:4:4. External probe over 8 CDEF/chain
  cases (64x64 1f q100, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100 with
  --cdef plus 128x128 2f 2x1 q100 with --deblock --cdef, both bit depths):
  stream and recon differ from the unfiltered baseline and FFmpeg/libdav1d
  and libaom-av1 decode to encoder recon. FFmpeg acceptance includes
  `y444_cdef_128_2f.obu`, `y444_full_128_2f.obu`, `y444p10_cdef_128_2f.obu`
  and `y444p10_full_128_2f.obu`.
- 4:4:4 restoration (4:4:4 slice 9, 2026-12-30)
  (`src/l10_filters/restoration_pick.h`, `src/l10_filters/restoration_pick.cpp`,
  `src/l7_entropy/header_symbols.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `restorationDriveFrame`/`restorationDriveFrameHighbd` gained a trailing
  `chroma444` flag (full-size chroma dims, `RestCm`/`SaverCm` subsampling
  0/0, Highbd forwarding the flag to its 8-bit search drive). The l20
  keyframe glue passes full-size chroma strides and the flag to the drive
  and sets SaverCm subsampling 0/0; the 8-bit single-tile pass-1 walk and
  multi-tile pass-2 tile walk now carry chroma444 as well. In
  `encodeRestorationMode`, the chroma restoration unit-size bit is written
  only when min(subsampling_x, subsampling_y) != 0 (AV1 spec 5.9.20 /
  libaom `read_restoration_mode`); for 4:4:4 the decoder derives chroma
  unit size from the luma unit size without reading a bit. The first probe
  run exposed the old unconditional bit: libdav1d failed with `zero_bit out
  of range: 1, but must be in [0,0]` in av1_frame_merge; gating the bit
  fixed all cases. Lossy 8-bit and 10-bit 4:4:4 keyframes accept
  `--restoration` and `--deblock --cdef --restoration`; create refuses only
  low-delay P on 4:4:4. External probe over 8 restoration/full-chain cases
  (64x64 1f q100, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100 with
  --restoration plus 128x128 2f 2x1 q100 full chain, both bit depths):
  stream and recon differ from the unfiltered baseline and FFmpeg/libdav1d
  and libaom-av1 decode to encoder recon. FFmpeg acceptance includes
  `y444_restoration_128_2f.obu`, `y444_restoration_full_128_2f.obu`,
  `y444p10_restoration_128_2f.obu` and `y444p10_restoration_full_128_2f.obu`.
- 8-bit 4:4:4 partial-edge keyframes (4:4:4 slice 10, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `encodeKeyframeGridLeaf16` gained 4:4:4 branches. Lossless: full-size 4x4
  WHT chroma TUs over 16x16 with BLOCK_16X16 chroma blocks. Lossy: a 16x16
  DC_PRED chroma block at luma coordinates coded as one TX_16X16 DCT_DCT TU
  per plane (AV1 chroma max tx for a 16x16 4:4:4 block).
  `encodeFrameKeyframeGridQ` restricts chroma444 only against monochrome, so
  8-bit 4:4:4 runs the generic keyframe-grid geometry; create accepts it for
  single-tile keyframes. 10-bit 4:4:4 still requires 64-multiple dims;
  multi-tile still requires 64-multiple dims; partial-edge 4:4:4 is
  unfiltered (deblock refused explicitly, CDEF/restoration keep their
  64-multiple refusals). External probe over 6 cases (176x144, 40x48, 16x16;
  lossless and qp100): lossless recon == source, lossy recon differs from
  source, and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg
  acceptance includes `y444_pe_lossless_176x144.obu` and
  `y444_pe_lossy_176x144.obu`.
- 10-bit 4:4:4 partial-edge keyframes (4:4:4 slice 11, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): the HBD
  leaf16 gained 4:4:4 branches. Lossless: full-size 4x4 WHT chroma TUs over
  16x16 with BLOCK_16X16 chroma blocks. Lossy: a 16x16 DC_PRED chroma block
  at luma coordinates coded as one TX_16X16 HBD DCT_DCT TU per plane with
  `highbdFwdTxfmHb`, `quantizeFpHb` logScale 0, `writeBlockCoeffs`
  TX_16X16/BLOCK_16X16 and `invTxfm2dAddHb` TX_16X16.
  `encodeFrameKeyframeGridHbd10Q` restricts chroma444 only against monochrome,
  so 10-bit 4:4:4 runs the generic keyframe-grid geometry; create accepts it
  for single-tile keyframes. Multi-tile still requires 64-multiple dims and
  partial-edge 4:4:4 is unfiltered (deblock refused explicitly, CDEF/
  restoration keep their 64-multiple refusals). External probe over 6 cases
  (176x144, 40x48, 16x16; lossless and qp100, decoded as yuv444p10le):
  lossless recon == source, lossy recon differs from source, and
  FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg acceptance
  includes `y444p10_pe_lossless_176x144.obu` and
  `y444p10_pe_lossy_176x144.obu`.
- 4:4:4 deblock on partial-edge keyframes (4:4:4 slice 12, 2026-12-30)
  (`src/l20_api/av1_gpu_enc.cpp`): removed the explicit partial-edge 4:4:4
  deblock create refusal. The deblock driver already models generic mi grids
  (`keyframeTreeMiBsize`) and per-plane chroma subsampling
  (`chromaSubsamplingX/Y` 0/0 for 4:4:4), and the l20 glue uses full-size
  chroma scratch, so 8-bit and 10-bit 4:4:4 keyframes on the generic
  keyframe grid now accept `--deblock`. CDEF and restoration remain
  restricted to 64-multiple dimensions (general partial-edge follow-up).
  External probe over 6 deblock cases (8-bit 176x144 q100, 40x48 q200, 16x16
  q100; 10-bit same at q100): recon differs from the unfiltered baseline
  where edges exist (137/181 and 5,431/312 bytes; 0 for the 16x16 leaf) and
  FFmpeg/libdav1d and libaom-av1 decode raw yuv444p/yuv444p10le to encoder
  recon. FFmpeg acceptance includes `y444_pe_deblock_176x144.obu` and
  `y444p10_pe_deblock_176x144.obu`.
- 8-bit 4:2:2 lossless keyframes (4:2:2 slice 1, 2026-12-30)
  (`src/l20_api/av1_gpu_enc.cpp`, `src/l20_api/include/cusv1/av1_gpu_enc.h`,
  `src/l8_bitstream/stream_writer.h`, `src/l8_bitstream/stream_writer.cpp`,
  `src/l6_pipeline/pipeline.h`, `src/l6_pipeline/pipeline.cpp`,
  `tools/cli/y4m_reader.cpp`, `tools/cli/cli_main.cpp`): added
  `AV1_GPU_CHROMA_422` (=3) and C422 y4m input (chroma=3, chroma plane
  (w/2)*h); CLI maps it to the new enum and sizes 4:2:2 recon as W/2 x H.
  `StreamConfig.chroma422` selects PROFESSIONAL profile (2) with subsampling
  1/0; `validateStream` admits 8-bit profile-2 4:2:2. The 8-bit keyframe grid
  walk gained `KeyframeGridCtx.chroma422`: cw=W/2, ch=H; the lossless leaf64
  chroma walk uses full-height chroma and BLOCK_32X64 chroma blocks with 4x4
  WHT TUs. Create accepts 8-bit 4:2:2 lossless single-tile keyframes at
  64-multiple dims (single-frame and all-intra multi-frame); 10-bit, lossy,
  multi-tile, non-64-multiple and low-delay P 4:2:2 are refused. The first
  full CLI run crashed in `P4-9: lossless multi-tile all-intra multi-frame
  reconstructs exactly` because the multi-tile walk left `g.chroma422`
  uninitialized; default initializers plus `g.chroma422 = 0` in
  `encodeFrameKeyframeTilesQ` fixed it. External probe over 4 lossless cases
  (64x64 1f, 128x128 1f/2f, 192x128 1f): FFmpeg/libdav1d and libaom-av1 decode
  raw yuv422p equal to recon/source. FFmpeg acceptance includes
  `y422_lossless_128_2f.obu`.
- 10-bit 4:2:2 lossless keyframes (4:2:2 slice 2, 2026-12-30)
  (`src/l20_api/av1_gpu_enc.cpp`, `src/l8_bitstream/stream_writer.cpp`,
  `src/l6_pipeline/pipeline.h`, `src/l6_pipeline/pipeline.cpp`,
  `tools/cli/y4m_reader.cpp`): added C422p10 y4m input (chroma=3, 10-bit,
  2-byte little-endian samples, chroma plane (w/2)*h*2); `validateStream`
  admits 10-bit PROFESSIONAL profile (2) 4:2:2, where the pinned SPS writer
  emits the profile-2 10-bit depth bits and derives subsampling 1/0.
  `encodeFrameKeyframeGridHbd10Q` gained a trailing `chroma422` flag:
  cw=W/2, ch=H; the lossless leaf64 chroma walk uses full-height chroma and
  BLOCK_32X64 chroma blocks with HBD 4x4 WHT TUs. `encodeKeyframeTileGrid10`
  derives cw/ch for chroma422 and passes the flag; `encodeKeyframeTilesGrid10`
  refuses 4:2:2 defensively. Create accepts 10-bit 4:2:2 lossless
  single-tile keyframes at 64-multiple dims (single-frame and all-intra
  multi-frame); lossy, multi-tile, non-64 and low-delay P 4:2:2 are refused.
  External probe over 4 lossless cases (64x64 1f, 128x128 1f/2f, 192x128 1f):
  FFmpeg/libdav1d and libaom-av1 decode raw yuv422p10le equal to
  recon/source. FFmpeg acceptance includes `y422p10_lossless_128_2f.obu`.
- 8-bit and 10-bit 4:2:2 lossless multi-tile keyframes (4:2:2 slice 3,
  2026-12-30) (`src/l6_pipeline/pipeline.h`, `src/l6_pipeline/pipeline.cpp`,
  `src/l20_api/av1_gpu_enc.cpp`): `encodeFrameKeyframeTilesQ` gained a trailing
  `chroma422` flag (guard: non-monochrome lossless 64-multiple; cw=W/2, ch=H;
  g.chroma422 set per tile so the lossless leaf64 full-height BLOCK_32X64
  chroma path runs per tile). The 8-bit `encodeKeyframeTilesGrid` derives
  cw/ch and passes the flag; the 10-bit `encodeKeyframeTilesGrid10` derives
  cw/ch and per-tile tcw/tch, copies full-height chroma tiles and writes
  full-height chroma recon, and passes the flag to every per-tile HBD walk.
  Create no longer refuses multi-tile 4:2:2; lossy and low-delay P 4:2:2
  remain refused. External probe over 6 multi-tile cases (8-bit and 10-bit
  for 128x128 2f 2x1, 192x128 1f 2x1, 256x128 2f 2x2): recon_diff=0 and
  FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to
  recon/source. FFmpeg acceptance includes `y422_mt_lossless_128_2f.obu` and
  `y422p10_mt_lossless_128_2f.obu`.
- 8-bit and 10-bit 4:2:2 lossless partial-edge keyframes (4:2:2 slice 4,
  2026-12-30) (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  the 8-bit `encodeKeyframeGridLeaf16` lossless chroma walk and the HBD
  `leaf16` lambda generalize to 4:2:2 (uvX=px/2, uvY=py, 8x16 chroma,
  BLOCK_8X16, full-height chroma tile origin); the `chroma422` guards in
  `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeGridHbd10Q` drop the
  64-multiple restriction (non-monochrome lossless only), and create drops
  the 4:2:2 non-64 refusal. 4:2:2 lossless single-tile keyframes now cover
  the generic partial-edge keyframe grid; multi-tile 4:2:2 stays on the
  64-multiple tile surface and lossy/low-delay P 4:2:2 remain refused.
  External probe over 10 partial-edge cases (8/10-bit for 176x144 1f/2f,
  64x80 1f, 96x64 1f, 40x48 2f): FFmpeg/libdav1d and libaom-av1 decode raw
  yuv422p/yuv422p10le equal to recon/source. FFmpeg acceptance includes
  `y422_pe_lossless_176x144.obu` and `y422p10_pe_lossless_176x144.obu`.
- 8-bit 4:2:2 lossy keyframes (4:2:2 slice 5, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): a 64x64
  luma leaf maps to a 32x64 chroma block at uvX=px/2, uvY=py. AV1's chroma
  transform for a 64x64 luma block at 4:2:2 is TX_32X32 (dav1d/libaom
  table BS_64x64 layout 422), so each plane is two TX_32X32 DCT_DCT TUs
  stacked vertically; each TU builds its DC predictor from the current
  chroma recon and emits with bsize BLOCK_32X64. An initial TX_32X64
  attempt was rejected by both decoders. The chroma422 grid guards allow
  lossy 4:2:2 at 64-multiple dims; both single/multi-tile coefficient
  allocations reserve two 1024-coefficient chroma TUs per leaf (the
  multi-tile allocation caused an encoder crash in the first 2x2/2x1
  probe run and was fixed). Create accepts 8-bit 4:2:2 lossy
  single/multi-tile keyframes at 64-multiple dims and refuses 10-bit
  lossy, lossy partial-edge, 4:2:2 in-loop filters and low-delay P.
  External probe over 6 lossy cases (64x64 1f q100; 128x128 1f/2f q100;
  192x128 1f q100; 256x128 2f q100 2x2; 128x128 2f q200 2x1):
  FFmpeg/libdav1d and libaom-av1 decode raw yuv422p equal to encoder
  recon. FFmpeg acceptance includes `y422_lossy_128_2f.obu` and
  `y422_mt_lossy_128_2f.obu`.
- 10-bit 4:2:2 lossy keyframes (4:2:2 slice 6, 2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): the HBD
  `leaf64` lambda gained a `chroma422` lossy branch mirroring the 8-bit
  slice (uvX=px/2, uvY=py, uvw<=32, uvh<=64; two TX_32X32 DCT_DCT TUs per
  plane stacked vertically, per-TU DC prediction from current chroma
  recon, highbdFwdTxfmHb at TX_32X32, quantizeFpHb log_scale 1,
  writeBlockCoeffs TX_32X32 / bsize BLOCK_32X64, invTxfm2dAddHb32x32).
  The HBD chroma422 grid guard allows lossy 4:2:2 at 64-multiple dims;
  create drops the 10-bit lossy refusal and keeps the lossy partial-
  edge, lossy in-loop filter and low-delay P refusals. The full CLI run
  caught the stale P4-8 bad10 entry "10-bit chroma 3 (4:2:2 not wired)"
  at `tools/cli/tests/test_cli.cpp:846`/`:847`; it is now "10-bit
  chroma 4 (invalid)". External probe over 6 lossy 10-bit cases
  (64x64 1f q100; 128x128 1f/2f q100; 192x128 1f q100; 256x128 2f q100
  2x2; 128x128 2f q200 2x1): FFmpeg/libdav1d and libaom-av1 decode raw
  yuv422p10le equal to encoder recon. FFmpeg acceptance includes
  `y422p10_lossy_128_2f.obu` and `y422p10_mt_lossy_128_2f.obu`.
- 8-bit and 10-bit 4:2:2 deblock on lossy keyframes (4:2:2 slice 7,
  2026-12-30) (`src/l6_pipeline/deblock_apply.h`,
  `src/l6_pipeline/deblock_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `applyDeblockToRecon8`/`applyDeblockToRecon10` gained a trailing
  `chroma422` flag and set `ctx.chromaSubsamplingY` to 0 for 4:2:2 (the
  driver already parameterized chroma planes through its subsampling
  fields). `deblockEncRecon` and `keyframeDeblock10` derive full-height
  chroma for 4:2:2 and pass the flag. Create allows `--deblock` for
  lossy 4:2:2 at 64-multiple dims and refuses only CDEF/restoration
  ("4:2:2 CDEF/restoration are not wired yet (lossy 4:2:2 keyframes:
  deblock only)"). External probe over 10 deblock cases (8/10-bit for
  64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100,
  256x128 2f q200 2x2): FFmpeg/libdav1d and libaom-av1 decode raw
  yuv422p/yuv422p10le equal to deblocked encoder recon. FFmpeg
  acceptance includes `y422_deblock_128_2f.obu` and
  `y422p10_deblock_128_2f.obu`.
- 8-bit and 10-bit 4:2:2 CDEF on lossy keyframes (4:2:2 slice 8,
  2026-12-30) (`src/l6_pipeline/cdef_apply.h`,
  `src/l6_pipeline/cdef_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `applyCdefToRecon8`/`applyCdefToRecon10` gained a trailing `chroma422`
  flag with full-height half-width chroma and `chromaSubsamplingY=0`
  (the CDEF driver already derives chroma filter extents from
  xdec/ydec); `cdefApplyEnc` and `keyframeCdef10` pass the flag. Create
  allows `--cdef` for lossy 4:2:2 at 64-multiple dims and refuses only
  restoration ("4:2:2 restoration is not wired yet (lossy 4:2:2
  keyframes: deblock and CDEF only)"). External probe over 10 CDEF
  cases (8/10-bit for 64x64 1f q100, 128x128 2f q100, 128x128 2f q200
  2x1, 192x128 1f q100, 256x128 2f q200 2x2): FFmpeg/libdav1d and
  libaom-av1 decode raw yuv422p/yuv422p10le equal to CDEF-filtered
  encoder recon. FFmpeg acceptance includes `y422_cdef_128_2f.obu` and
  `y422p10_cdef_128_2f.obu`.
- 8-bit and 10-bit 4:2:2 restoration on lossy keyframes (4:2:2 slice 9,
  2026-12-30) (`src/l10_filters/restoration_pick.h`,
  `src/l10_filters/restoration_pick.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `restorationDriveFrame` and `restorationDriveFrameHighbd` gained a
  trailing `chroma422` flag (half-width/full-height chroma, subsampling
  1/0 on the drive and SaverCm; HBD forwards the flag to its 8-bit-
  downshifted search); the restoration core and pick driver already
  parameterize stripe/unit geometry by independent ss_x/ss_y. The four
  encoder call sites pass the flag and set emission SaverCm
  subsamplingY to 0. Create accepts all three in-loop filters for lossy
  4:2:2 at 64-multiple dims. External probe over 10 restoration cases
  and 8 combined --deblock --cdef --restoration cases (8/10-bit):
  FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal
  to encoder recon. FFmpeg acceptance includes
  `y422_restoration_128_2f.obu`, `y422_filters_128_2f.obu`,
  `y422p10_restoration_128_2f.obu` and `y422p10_filters_128_2f.obu`.
- CDEF on partial-edge keyframes (2026-12-30) (`src/l6_pipeline/cdef_apply.h`,
  `src/l6_pipeline/cdef_apply.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `applyCdefToRecon8`/`applyCdefToRecon10` accept positive multiple-of-4
  geometries, use ceil filter-block counts and build the mi-grid from
  `keyframeTreeMiBsize` (64x64 roots plus 16x16 leaves; identical to the
  uniform grid at 64-multiple dims). The CDEF driver computes per-block
  lists from the per-MI bsize and clamps filter blocks at the frame edge,
  so no driver change was needed. Create drops the non-64 CDEF refusal;
  CDEF now covers partial-edge 8/10-bit 4:2:0 and 4:4:4 keyframes (4:2:2
  lossy remains 64-multiple only; restoration remains 64-multiple only
  on partial-edge geometries). External probe over 12 partial-edge CDEF
  cases and 12 combined --deblock --cdef cases (4:4:4/4:2:0, 8/10-bit,
  176x144 q100, 40x48 q200, 128x96 q100): FFmpeg/libdav1d and libaom-av1
  decode raw equal to encoder recon. FFmpeg acceptance includes
  `y444_pe_cdef_176x144.obu`, `y444p10_pe_cdef_176x144.obu` and
  `y420_pe_cdef_176x144.obu`.
- 8-bit and 10-bit lossy partial-edge 4:2:2 keyframes (4:2:2 slice 10,
  2026-12-30) (`src/l3_transforms/transform.h`,
  `src/l3_transforms/transform.cpp`, `src/l6_pipeline/pipeline.h`,
  `src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`): a
  16x16 luma partial-edge leaf maps to an 8x16 chroma block coded as one
  TX_8X16 DCT_DCT TU per plane (dav1d BS_16x16 layout-422 table
  RTX_8X16). transforms gained `defaultScan8x16` (SVT init_iscan default
  tall-block scan at W=8/H=16) and `quantizeFp8x16` (quantizeFpN at 128
  coefficients, log_scale 0). 8-bit `encodeKeyframeGridLeaf16` and the
  HBD `leaf16` lambda gained chroma422 lossy branches (8x16 DC
  prediction from recon, TX_8X16 fwd/quant/emission/inverse, visible
  8x16 recon write); KeyframeGridCtx.uscan8x16 is initialized in both
  grid walks and the HBD walk initializes its local scan8x16. The
  chroma422 grid guards reject only monochrome; create drops the 4:2:2
  lossy non-64 refusal, so partial-edge lossy 4:2:2 allows deblock and
  CDEF while restoration stays 64-multiple only (multi-tile 4:2:2 stays
  64-multiple only). External probe over 16 lossy partial-edge 4:2:2
  cases (8/10-bit; 176x144 1f/2f, 64x80 1f, 96x64 1f, 40x48 2f, 128x96
  1f, plus --deblock --cdef for 176x144 2f and 128x96 1f): enc=0 dec=0
  aom=0, recon differs from source, and FFmpeg/libdav1d and libaom-av1
  decode raw yuv422p/yuv422p10le equal to encoder recon. FFmpeg
  acceptance includes `y422_pe_lossy_176x144.obu`,
  `y422_pe_filters_176x144.obu`, `y422p10_pe_lossy_176x144.obu` and
  `y422p10_pe_filters_176x144.obu`.
- Restoration on partial-edge keyframes (2026-12-30)
  (`src/l10_filters/restoration_pick.h`,
  `src/l10_filters/restoration_pick.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `restorationDriveFrame`/`restorationDriveFrameHighbd` accept non-64
  dimensions with ceil unit counts, the four encoder `restUnits`
  calculations match, and create drops the restoration non-64 refusal.
  The drive runs one search segment (SVT PARALLEL_LEVEL_1) instead of
  `unitsCols x unitsRows` with only segment 0 executed; the old
  segmentation left later units unsearched and crashed ASan in
  `searchNorestoreSeg` (`restoration_pick.cpp:2685`, heap-buffer-overflow
  at 4:2:0 128x96 full chain because the segment-0 chroma loop ran past
  the plane tile height). The full deblock -> CDEF -> restoration chain
  is wired on partial-edge 4:2:0/4:4:4/4:2:2 at both bit depths.
  External probe over 24 cases (4:2:0/4:4:4/4:2:2, 8/10-bit; 176x144 1f
  restoration, 176x144 2f full chain, 40x48 2f restoration, 128x96 1f
  full chain): FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder
  recon. Existing 64-multiple restoration probes still pass. FFmpeg
  acceptance includes `y420_pe_restoration_176x144.obu`,
  `y444_pe_restoration_176x144.obu`, `y444p10_pe_restoration_176x144.obu`,
  `y422_pe_restoration_176x144.obu` and
  `y422p10_pe_restoration_176x144.obu`.
- Multi-tile keyframes on the partial-edge grid (2026-12-30)
  (`src/l6_pipeline/pipeline.cpp`, `src/l20_api/av1_gpu_enc.cpp`):
  `keyframeUniformTiles` accepts multiples of 8 with ceil SB counts and
  clamps the last tile column/row at W/H; 8-bit
  `encodeFrameKeyframeTilesQ` fixes its per-tile SB loop bounds to ceil
  and its 4:4:4 guard rejects only monochrome; 10-bit
  `encodeKeyframeTilesGrid10` drops its top-level 64-multiple guard and
  per-tile multiple-of-64 refusal; create drops the 10-bit/generic
  multi-tile 64-multiple refusals. The full deblock -> CDEF ->
  restoration chain is wired on partial-edge multi-tile lossy keyframes
  for 4:2:0/4:4:4/4:2:2 at both bit depths. External probe over 24
  cases (4:2:0/4:4:4/4:2:2, 8/10-bit; 176x144 lossless 2x2; 176x144
  qp100 full-chain 2x2/2x1; 128x96 2f qp100 full-chain 2x1):
  FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon.
  FFmpeg acceptance includes `y420_pe_tiles_176x144.obu`,
  `y444_pe_tiles_176x144.obu`, `y444p10_pe_tiles_176x144.obu`,
  `y422_pe_tiles_176x144.obu` and `y422p10_pe_tiles_176x144.obu`.
- Lossless 8x8 partial-edge keyframe leaves (2026-12-30):
  `keyframeGridValidNode` gains an `allow8x8` mode used by
  `keyframeLosslessGeometryValid`; an incomplete 16x16 node splits into 8x8
  children and 8x8 becomes a leaf. The 8-bit `encodeKeyframeGridNode` and the
  HBD `node` lambda split incomplete 16x16 nodes and dispatch to
  `encodeKeyframeGridLeaf8` / `leaf8`; the 8x8 lossless leaf codes luma as four
  4x4 WHT TUs (`BLOCK_8X8`) and chroma as 4x4 (4:2:0, `BLOCK_4X4`), 8x8 (4:4:4,
  `BLOCK_8X8`) or 4x8 (4:2:2, `BLOCK_4X8`), each covered by 4x4 WHT TUs.
  Lossless CFL is written only for the 4:2:0 8x8 luma leaf (4x4 chroma).
  Every width/height multiple of 8 up to 4096 is now covered for lossless
  keyframes at 8/10-bit and all three chroma formats, single-tile and
  multi-tile; lossy frames still require complete 16x16 leaves. External probe
  over 36 cases (4:2:0/4:4:4/4:2:2, 8/10-bit; 72x64, 88x64, 24x24, 72x72 2f,
  72x72 2x2 tiles, 72x64 2x1 tiles): FFmpeg/libdav1d and libaom-av1 decode raw
  equal to encoder recon. FFmpeg acceptance includes `ll_8x8_72x64.obu`,
  `y444_ll_8x8_72x64.obu` and `y422_ll_8x8_72x64.obu`.
- 8x8 partial-edge keyframe leaves for lossy frames (2026-12-30): 8x8 luma
  is TX_8X8 DCT_DCT; 8x8 chroma is TX_4X4 (4:2:0), TX_8X8 (4:4:4) or TX_4X8
  (4:2:2). Transforms gain `defaultScan4x8` and `quantizeFp4x8`; HBD 4:2:0
  4x4 chroma uses `fwdTxfm2d4x4N2` with the live bit depth (the pinned highbd
  forward dispatcher no-ops TX_4X4; the reference default estimate path
  routes 4x4 through svt_av1_fwd_txfm2d_4x4). `keyframeTreeWalk` and
  `keyframeTreeMiBsize` split incomplete 16x16 nodes into 8x8 leaves and
  write BLOCK_8X8, so deblock, CDEF and restoration run on the full chain.
  The temporary allow8x8 geometry distinction is removed; every
  multiple-of-8 dimension up to 4096 is covered for lossless and lossy
  keyframes. External probe over 42 cases (4:2:0/4:4:4/4:2:2, 8/10-bit;
  72x64/88x64/24x24/72x72/72x72 2f with the full filter chain, 72x72 2x2 and
  72x64 2x1 tiles, plus plain qp100): FFmpeg/libdav1d and libaom-av1 decode
  raw equal to encoder recon. FFmpeg acceptance includes
  `l8_8x8_72x64_full.obu`, `y444_l8_8x8_72x64_full.obu` and
  `y422_l8_8x8_72x64_full.obu`.
- 8-bit lossless low-delay P for 4:4:4 and 4:2:2 (2026-12-30):
  `encodeFrameInterLosslessChromaQ` codes a 64x64 tile with zero-MV
  single-reference LAST prediction (reference tile copied into recon),
  forced inter leaf symbols and ONLY_4X4 WHT residual TUs (luma
  BLOCK_64X64; chroma BLOCK_64X64 for 4:4:4 or BLOCK_32X64 for 4:2:2),
  spanning the inter CDF frame for carried CDFs. Keyframes at GOP
  boundaries call the lossless keyframe grid walk per tile with
  chroma444/chroma422. `emitLowDelayFrame` and `LowDelayPEncoder` use
  full-size 4:4:4 or half-width/full-height 4:2:2 chroma pads and recon;
  the low-delay helper fills reference borders at the matching chroma
  geometry and sets StreamConfig chroma/profile fields. Lossless bypasses
  filters. Lossy and 10-bit 4:4:4/4:2:2 low-delay P remain refused.
  External probe over 10 cases (4:4:4/4:2:2, 8-bit; 64x64 4f gop4,
  128x128 4f gop4, 192x128 4f gop4 3x2 tiles, 64x64 6f gop3, 128x128 8f
  gop4): FFmpeg/libdav1d and libaom-av1 decode raw equal to recon/source.
  FFmpeg acceptance includes `ldp444_lossless_4f.obu` and
  `ldp422_lossless_4f.obu`. Full CLI 69/69 cases, 950,604 assertions.
- 8-bit lossy low-delay P for 4:4:4 and 4:2:2 (2026-12-30):
  `encodeFrameInterZeroMvChromaQ` extends the zero-MV leaf to lossy: after
  the searched/forced leaf plan it writes the TX_MODE_SELECT tx-size symbol,
  then TX_64X64 DCT_DCT luma on the compacted 32x32 token domain and
  TX_32X32 DCT_DCT chroma TUs (four per 64x64 4:4:4 plane, two per 32x64
  4:2:2 plane). Keyframes and restoration pass-2 emission call
  encodeFrameKeyframeGridQ with chroma flags/rstTile; deblock/CDEF chroma
  flags, restoration subsampling and P-frame deblock decisions follow the
  chroma format; chroma coefficient buffers are 4096 entries per plane.
  Fixed in-slice: the missing tx-size symbol (first probe decoded
  prediction-only) and the too-small 4:4:4 keyframe chroma buffers (heap
  corruption). External probe over 12 cases (4:4:4/4:2:2, 8-bit; 64x64 4f
  plain/full, 128x128 4f full, 192x128 4f 3x2 full, 64x64 6f gop3 full,
  128x128 8f gop4 full): FFmpeg/libdav1d and libaom-av1 decode raw equal to
  encoder recon. The lossless chroma probe (10 cases) was re-run ALL_OK.
  FFmpeg acceptance includes `ldp444_lossy_full_4f.obu` and
  `ldp422_lossy_full_4f.obu`. Full CLI 69/69 cases, 950,670 assertions.
- 10-bit low-delay P for 4:4:4 and 4:2:2 (2026-12-30):
  `encodeFrameInterZeroMvChromaHbd10Q` codes one 64x64 tile with zero-MV
  LAST prediction, the searched leaf plan, TX_MODE_SELECT tx-size symbol
  and HBD residual: lossless HBD WHT4x4 TUs or lossy HBD TX_64X64 luma
  (compacted token domain) and TX_32X32 chroma TUs (four per 64x64 4:4:4
  plane, two per 32x64 4:2:2 plane). `lowDelayPEncodeFrame10` generalizes
  tile/plane chroma geometry, keyframe and pass-2 restoration paths,
  deblock/CDEF/restoration chroma flags and StreamConfig HIGH/PROFESSIONAL
  fields; `emitLowDelayFrame` builds cw/ch 16-bit planes/recon; create
  admits 10-bit 4:4:4/4:2:2 low-delay P. Fixed during the slice:
  `copyReconToPrev16` used W/2,H/2 dims/stride for prevU16/prevV16, which
  misplaced the 10-bit chroma reference for 4:4:4/4:2:2 P frames. External
  probe over 14 cases (4:4:4/4:2:2, 10-bit; 64x64 4f lossless/plain/full,
  128x128 4f full, 192x128 4f 3x2 full, 64x64 6f gop3 full, 128x128 8f gop4
  full): FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon.
  FFmpeg acceptance includes `ldp444p10_lossless_4f.obu`,
  `ldp444p10_lossy_full_4f.obu`, `ldp422p10_lossless_4f.obu` and
  `ldp422p10_lossy_full_4f.obu`. Full CLI 69/69 cases, 950,736 assertions.
- 12-bit 4:4:4 and 4:2:2 keyframes (2026-12-30): y4m accepts `444p12` and
  `422p12`; `encodeFrameKeyframeGridHbd10Q` and `emitHbdLossless4x4TU` take
  a bit-depth parameter (default 10; 12-bit passes bd=12 through highbd
  prediction, transforms and WHT). Stream writer admits PROFESSIONAL profile
  12-bit 4:4:4 (0/0) and 4:2:2 (1/0), still HIGH profile for 8/10-bit 4:4:4.
  Create admits bit_depth 12 for 4:4:4/4:2:2 keyframes only, lossless and
  lossy, generic grid (16x16 and 8x8 partial-edge leaves), single/multi-tile;
  12-bit low-delay P, in-loop filters and 4:2:0/mono are refused. External
  probe over 20 cases (4:4:4/4:2:2; 64x64 1f ll/q100, 128x128 2f q100,
  192x128 2x2 q100, 176x144 ll/q100, 40x48 ll/q100, 72x64 ll/q100):
  FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon. FFmpeg
  acceptance includes `y444p12_64x64_lossless.obu`, `y444p12_64x64_q100.obu`,
  `y422p12_64x64_lossless.obu` and `y422p12_64x64_q100.obu`. Full CLI 70/70
  cases, 950,872 assertions.
- 12-bit deblock (2026-12-30): `applyDeblockToRecon10` takes a trailing
  `bitDepth` (default 10) used for the filter-level quant
  (`acQuantQtx(qindex, 0, bitDepth)`), `PickQParams`, `ctx.encoderBitDepth`
  and `loopFilterFrame`; `keyframeDeblock10` passes `cfg.bit_depth`.
  Create admits `--deblock` for 12-bit 4:4:4/4:2:2 keyframes and refuses
  `--cdef`/`--restoration`. External probe over 12 cases (4:4:4/4:2:2;
  64x64 1f q200, 128x128 2f q100, 192x128 2x2 q200, 176x144 q100,
  40x48 q200, 72x64 q100): enc=0 base=0 dec=0 aom=0, filtered recon
  differs from unfiltered recon, FFmpeg/libdav1d and libaom-av1 decode raw
  equal to encoder recon. FFmpeg acceptance includes
  `y444p12_deblock_64x64_q100.obu` and `y422p12_deblock_64x64_q100.obu`.
  Full CLI 70/70 cases, 950,903 assertions.
- 12-bit CDEF (2026-12-30): `applyCdefToRecon10` takes a trailing
  `bitDepth` (default 10) used for `PickQpParams.bitDepth` and
  `ctx.encoderBitDepth`; the CDEF driver derives `coeffShift =
  encoderBitDepth - 8` (4 at 12-bit) and the 12-bit CDEF quant table is
  read through `l15_rc::acQuantQtx`. `keyframeCdef10` passes
  `cfg.bit_depth`. Create admits `--cdef` and `--deblock --cdef` for
  12-bit and refuses `--restoration`. External probe over 12 cases
  (4:4:4/4:2:2; CDEF and CDEF+deblock): enc=0 base=0 dec=0 aom=0,
  filtered recon differs from unfiltered recon, FFmpeg/libdav1d and
  libaom-av1 decode raw equal to encoder recon. FFmpeg acceptance
  includes `y444p12_cdef_64x64_q100.obu` and `y422p12_cdef_64x64_q100.obu`.
  Full CLI 70/70 cases, 950,918 assertions.
- 12-bit restoration (2026-12-30): `restorationDriveFrameHighbd` takes a
  trailing `bitDepth` (default 10) used for the 8-bit search downshift
  (`>> (bitDepth - 8)`: 2 at 10-bit, 4 at 12-bit), `cm.bitDepth` and
  `saverCm.bitDepth`; the highbd restore/search path already had 12-bit
  arms. Both keyframe call sites pass `cfg.bit_depth`; create admits
  `--restoration` and the full `--deblock --cdef --restoration` chain
  for 12-bit keyframes and refuses only low-delay P. External probe over
  12 cases (4:4:4/4:2:2; restoration and full chain): enc=0 base=0 dec=0
  aom=0, filtered recon differs from unfiltered recon, FFmpeg/libdav1d and
  libaom-av1 decode raw equal to encoder recon. FFmpeg acceptance includes
  `y444p12_restoration_64x64_q100.obu`, `y444p12_full_64x64_q100.obu`,
  `y422p12_restoration_64x64_q100.obu` and `y422p12_full_64x64_q100.obu`.
  Full CLI 70/70 cases, 950,931 assertions.
- 12-bit low-delay P for 4:4:4/4:2:2 (2026-12-30):
  `encodeFrameInterZeroMvChromaHbd10Q` takes a trailing `bitDepth`
  (default 10) used for quant tables, highbd forward/inverse transforms
  and lossless WHT (`emitHbdLosslessInter4x4TU` takes `bd`);
  `LowDelayPEncoder` carries `bitDepth` and `lowDelayPEncodeFrame10`
  passes it to the keyframe walk, zero-MV P leaf, deblock, CDEF,
  restoration and pass-2 calls. The 10-bit low-delay P `StreamConfig`
  block sets `encoderBitDepth = enc->bitDepth` and PROFESSIONAL profile
  for 12-bit 4:4:4 (HIGH for 8/10-bit); `emitLowDelayFrame` routes
  `bit_depth >= 10` to the 16-bit session. External probe over 16 cases
  (4:4:4/4:2:2; 4f/6f gop 4/3; 64x64/128x128/192x128 3x2; lossless and
  q100 full chain): enc=0 dec=0 aom=0, lossless recon == source, lossy
  recon != source, FFmpeg/libdav1d and libaom-av1 decode raw equal to
  encoder recon. FFmpeg acceptance includes `ldp444p12_lossless_4f.obu`,
  `ldp444p12_lossy_full_4f.obu`, `ldp422p12_lossless_4f.obu` and
  `ldp422p12_lossy_full_4f.obu`. Full CLI 71/71 cases, 951,040 assertions.
- 12-bit 4:2:0 keyframes (2026-12-30): y4m accepts `420p12`; validateStream
  and makeStreamConfig use PROFESSIONAL profile for 12-bit 4:2:0;
  create admits 12-bit 4:2:0 keyframes (lossless/lossy, single-frame and
  all-intra multi-frame, single/multi-tile, generic grid) with
  deblock/CDEF/restoration and refuses 12-bit 4:2:0 low-delay P and
  12-bit monochrome. The HBD keyframe walker and filter apply paths
  were already bit-depth parameterized. Create bit-depth validation is
  tightened to exactly 8/10/12 (11/13-bit were admitted after hbd10
  became >=10). External probe over 16 cases (4:2:0; 64/128/192x128 2x2/
  176x144/40x48/72x64, lossless and q100, deblock/CDEF/restoration and
  full chain): enc=0 base=0 dec=0 aom=0, filtered recon differs from
  unfiltered, FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder
  recon. FFmpeg acceptance includes `y420p12_64x64_lossless.obu`,
  `y420p12_64x64_q100.obu` and `y420p12_full_64x64_q100.obu`. Full CLI
  72/72 cases, 951,119 assertions.
- 12-bit 4:2:0 low-delay P (2026-12-30): `encodeHbd10InterLeaf` and
  `encodeFrameInterHbd10Q` take a trailing `bitDepth` (default 10) used
  for `carrier.bit_depth`/`carrier.encoder_bit_depth`, quant tables, HBD
  TX_64X64/TX_32X32 transforms and lossless inter WHT. The 4:2:0 branch
  of `lowDelayPEncodeFrame10` shifts decision planes by
  `>> (enc->bitDepth - 8)` and passes `enc->bitDepth` to the HBD inter
  leaf; the low-delay P driver StreamConfig uses PROFESSIONAL profile
  for 12-bit 4:2:0 (MAIN profile made frame assembly fail with
  rc=-4). P keeps the named 8-bit-downshifted decision. External probe
  over 7 cases (4:2:0; 4f/6f/8f gop 4/3; 64x64/128x128/192x128 3x2;
  lossless and q100 full chain): enc=0 dec=0 aom=0, lossless recon ==
  source, lossy recon != source, FFmpeg/libdav1d and libaom-av1 decode
  raw equal to encoder recon. FFmpeg acceptance includes
  `ldp420p12_lossless_4f.obu` and `ldp420p12_lossy_full_4f.obu`. Full
  CLI 73/73 cases, 951,158 assertions.
- 12-bit monochrome keyframes and low-delay P (2026-12-30): y4m accepts
  `mono12`; validateStream and create admit 12-bit monochrome under
  PROFESSIONAL profile; the HBD 4:2:0/mono walker and low-delay P branch
  already handled the monochrome plane count. External probe over 18
  cases (mono 64x64 1f lossless/q100, 128x128 2f q100, 192x128 2x2 q100,
  176x144 lossless/q100, 40x48/72x64 lossless, deblock/CDEF/restoration
  and full chain, and 4f/6f gop 4/3 low-delay P lossless and q100 full
  chain): enc=0 base=0 dec=0 aom=0, lossless recon == source, lossy recon
  != source, filtered recon differs from unfiltered, FFmpeg/libdav1d and
  libaom-av1 decode raw equal to encoder recon. FFmpeg acceptance includes
  `ymono12_64x64_lossless.obu`, `ymono12_full_64x64_q100.obu`,
  `ldpmono12_lossless_4f.obu` and `ldpmono12_lossy_full_4f.obu`. Full CLI
  74/74 cases, 951,267 assertions.
- Bounded every-size / multi-frame decoder-verified matrix (2026-12-30):
  `tools/probe_size_matrix.py` (committed) encodes with av1_gpu_cli and
  decodes with FFmpeg/libdav1d and libaom-av1, requiring decoded raw ==
  encoder recon (lossless recon == source, lossy recon != source).
  8,544 cases, 0 failures, 1,323.3 s: keyframes for every (w,h)
  multiple of 8 in 8..128 (256 shapes) x all 12 420/mono/444/422 x
  8/10/12-bit combinations x lossless/q100 (6,144); all-intra 2-frame
  for every 16-multiple shape up to 128 (1,536); low-delay P 4f gop4 full
  chain for 14 64-multiple shapes (336); multi-tile 2x2 (168) and 3x2
  (72); thin/4096-extent shapes 8x8..4096x16 (168); large shapes
  64x4096, 4096x64, 1024x64, 64x1024, 1024x576, 1280x720 (120).
  Coverage boundaries: keyframe matrices unfiltered; shapes above 128
  sampled; 4096x4096 not run; exhaustive 129..4096/filter/frame proof
  remains open.
- Bounded size-matrix proof part 2 (2026-12-30): `tools/probe_size_matrix.py`
  extended with `--mindim` and `--filter-set`; 5,136 more cases, 0
  failures, 912.7 s: full-chain filtered keyframes over all 64
  16-multiple shapes up to 128 x 12 formats x ll/q100 (1,536); single
  filters deblock/CDEF/restoration on 64x64, 128x128, 176x144, 192x128 x
  12 formats (96 each); exhaustive shapes 136..256 x 6 formats x ll/q100
  (3,072); all-intra 4 frames (96); low-delay P 8 frames gop4 full chain
  (96); 8 frames gop3 full chain (48). Cumulative bounded matrix 13,680
  cases, 0 failures. Boundaries: 264..4096 sampled only; 4096x4096 not
  run; no matrix beyond 8 frames; single-filter matrices cover 4 shapes.
- Full high-bit-depth restoration search for 10-bit and 12-bit (2026-12-30):
  the pinned reference's normal build has CONFIG_ENABLE_HIGH_BIT_DEPTH=1, so
  the port wires the highbd search branches: getPixelProjError ->
  highbdPixelProjError, searchWienerSeg -> computeStatsHighbd(..., bitDepth),
  highbd uint16 element offsets in searchSgrprojSeg, driveSsePartHighbd, the
  highbd convolve wall in tryRestorationUnitSeg, and restorationSearchFrameHbd
  running the search on the real bit-depth planes in
  restorationDriveFrameHighbd (no 8-bit downshift; the 8-bit drive is
  unchanged). Focused l10 tests 2 cases/7 assertions; 10/12-bit restoration
  and filter probes ALL_OK with decoded raw == encoder recon.
- High-bit-depth low-delay P decision, slice 1 (2026-12-31):
  `chooseInterHbdCandidate` in `src/l6_pipeline/inter_decision.h/.cpp`
  re-evaluates the 8-bit-decision trace's simple single-reference candidates
  on the real high-bit-depth planes: HBD prediction through the landed wall
  (`l19_encoder::interPredictAdapter`) with the `encodeHbd10InterLeaf`
  carrier geometry (64x64 luma / 32x32 4:2:0 chroma, widened bit depth,
  EIGHTAP_REGULAR), real uint16 SSE over luma plus both chroma planes
  (luma only for monochrome), cost
  `RDCOST(full_lambda_md[1], 8-bit full-RD total rate, hbdSse)`, strict-<
  argmin in injection order. `interDecisionLambdas` exposes the
  `av1LambdaAssignMd` pair (q100: full_lambda_md[0]=33,847,
  full_lambda_md[1]=511,088); `configureFullRd` shares the extracted
  `makeDecisionMdCfgOut`/`assignDecisionLambdas` helpers. The 4:2:0/mono
  branch of `lowDelayPEncodeFrame10` re-ranks with the live `enc->bitDepth`
  and replaces the emitted ClBlk's mode/MV/ref/predmv/drl with the winner
  (tileDecisions updated, so pass-2 uses it). NAMED DEVIATION: the full-RD
  stage (MDS1..MDS3/productFullModeDecision, quant/tx) and the ME/injection
  front-end remain 8-bit; the rate term is the 8-bit full-RD total rate.
  Focused l19 tests 4 cases/22 assertions; full l19 37/37 cases, 145,236
  assertions; `probe_hbd_rerank_diff.py` 12 old-vs-new cases with 8 stream
  differences and dec == recon; 10/12-bit 4:2:0 and mono filter/restoration
  probes ALL_OK.
- High-bit-depth low-delay P decision, slice 2 (2026-12-31): for lossy
  qindex > 0, `chooseInterHbdCandidate` scores each injected candidate on
  the real fixed-emission HBD chain (`evaluateHbdLossy`):
  `highbdFwdTxfmHb` (TX_64X64 DCT_DCT luma compacted to the 32x32 token
  domain, TX_32X32 chroma), `quantizeFpHb` with
  `buildQuantTablesBd(qindex, bitDepth)`, inverse transform on the
  prediction for the reconstruction SSE over luma and both chroma planes,
  and `txbEstimateCoeffBits` over the default inter rate tables; cost =
  `RDCOST(full_lambda_md[1], fastLumaRate + coeffBits, reconSse)`.
  `InterHbdRerankInput` gains `qindex` and `allowHighPrecisionMv`,
  `InterHbdRerankResult` gains `candHbdRate`; lossless qindex == 0 keeps
  slice-1 prediction-SSE scoring with the 8-bit full-RD total rate.
  NAMED DEVIATION remaining: candidate set/ME/injection and the
  trace-producing 8-bit full-RD stage remain 8-bit; the HBD scoring uses
  the fixed emission TX (no MDS1..MDS3 TX-mode search). Focused l19 tests
  5 cases/38 assertions; full l19 38/38 cases, 145,252 assertions;
  slice-1-vs-slice-2 probe 12 cases all dec == recon with 6 stream
  differences; qp50/100/200 10/12-bit 4:2:0 and mono probes dec == recon.
- Searched 4:4:4/4:2:2 low-delay P leaf, slice 1 (2026-12-31): the
  zero-MV LAST leaf is replaced by a searched P leaf for 8-bit and HBD
  10/12-bit. `inter_prediction_adapter.cpp` predicts chroma at the real
  subsampling (4:4:4 0/0, 4:2:2 1/0; 4:2:0 unchanged).
  `pipeline.cpp/.h` add `predictInterSearchedChroma` and trailing
  `searchedDecision`/`interPredictionFn` (plus HBD ref strides) to the
  4:4:4/4:2:2 emitters: searched mode/MV prediction on real planes,
  searched inter leaf symbols, unchanged residual chain. The low-delay P
  driver runs `decideInterBlock64` for 8-bit on the real luma tile + a
  4:2:0 chroma proxy downsampled from the real 4:4:4/4:2:2 chroma, and for
  HBD on an 8-bit downshifted luma + proxy decision, then emits the
  searched leaf; restoration pass-2 uses the stored searched decisions.
  NAMED DEVIATION: decision chroma geometry is the 4:2:0 proxy and HBD's
  decision is 8-bit downshifted; prediction/symbols/residual use the real
  formats at the searched MV. Focused l19 2 cases/40,962 assertions; full
  l19 40/40 cases, 186,214 assertions; 12 old-vs-new probe cases all
  dec == recon with 12 stream differences; HBD 4:4:4/4:2:2 and 12-bit LDP
  probes ALL_OK.
- HBD 4:4:4/4:2:2 low-delay P re-rank on the real planes (2026-12-31):
  `InterHbdRerankInput` gains `chroma444`/`chroma422`; `evaluateHbdCandidate`
  predicts with the real subsampling and measures SSE over all real chroma
  samples; `evaluateHbdLossy` scores each chroma TX_32X32 DCT_DCT TU
  (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane, one per 32x32
  4:2:0 plane) with highbdFwdTxfmHb, quantizeFpHb, inverse recon SSE and
  txbEstimateCoeffBits. The 10/12-bit 4:4:4/4:2:2 driver branch runs
  chooseInterHbdCandidate on the real uint16 planes after the proxy
  decision and emits the winner (tileDecisions updated for pass-2).
  NAMED DEVIATION: candidate set still from the 8-bit downshifted proxy
  decision; 8-bit 4:4:4/4:2:2 has no real-plane re-rank yet. Focused HBD
  re-rank tests 6 cases/76 assertions; full l19 42/42 cases, 186,254
  assertions; probe_hbd_chroma_rerank.py 8 old-vs-new cases all dec ==
  recon with 4 stream differences; probe_ldp_hbd_chroma.py and
  probe_12bit_ldp.py ALL_OK.
- 8-bit 4:4:4/4:2:2 low-delay P re-rank on the real planes (2026-12-31):
  `InterRerankInput`/`InterRerankResult` and `chooseInterCandidate`
  re-evaluate each simple single-reference trace candidate on the real
  8-bit planes: prediction through the l19 adapter at the real
  subsampling (4:4:4 0/0, 4:2:2 1/0); lossless qindex == 0 scores the
  real-plane prediction SSE with the trace candidate's totalRate; lossy
  qindex > 0 scores the fixed-emission 8-bit chain (TX_64X64 luma
  compacted to the 32x32 token domain via quantizeFp64x64Token, per-
  TX_32X32-TU chroma via quantizeFp32x32: four TUs per 64x64 4:4:4
  plane, two per 32x64 4:2:2 plane; inverse recon SSE;
  txbEstimateCoeffBits; rate = fastLumaRate + coeff bits) with
  RDCOST(full_lambda_md[0], rate, dist). The 8-bit driver branch runs
  chooseInterCandidate on the real luma/chroma planes after
  decideInterBlock64 and emits the winner (tileDecisions updated for
  pass-2). NAMED DEVIATION: candidate set from the 4:2:0-proxy
  decision; lossless re-rank keeps the trace totalRate. Focused 8-bit
  re-rank tests 2 cases/28 assertions; full l19 44/44 cases, 186,282
  assertions; probe_8bit_chroma_rerank.py 10 old-vs-new cases all dec ==
  recon with 6 stream differences; HBD cases unchanged vs 6a6fd23;
  probe_ldp_hbd_chroma.py and probe_12bit_ldp.py ALL_OK.
- Bounded size-matrix proof, part 3: searched low-delay P surface
  (2026-12-31): tools/probe_size_matrix.py gained
  `--pattern ramp|checker|noise` (default ramp byte-identical) and the
  instrument re-baselined the searched low-delay P code over all 12
  format/depth combinations with FFmpeg/libdav1d and libaom-av1: 20
  64-multiple shapes up to 384x384 lossless/q100 full chain (480); --qp
  50 and --qp 180 on 4 shapes (96 each); 8 frames gop 4 (96) and gop 3
  (48); 4 frames gop 8 (48); multi-tile 2x2/3x2/4x4 (24 each); checker
  and noise patterns (96 each) - 1,128 new cases, 0 failures, 543.1 s;
  cumulative bounded matrix 14,808 cases, 0 failures. No encoder/CLI
  code changed.
- Lossless 4:4:4/4:2:2 low-delay P re-rank on real-plane WHT coefficient
  bits (2026-12-31): lossless qindex == 0 no longer scores prediction
  SSE with the trace totalRate. Lossless recon is exact (SSE 0), so
  the re-rank estimates each real-plane 4x4 TU's WHT coefficient bits
  (fwht4x4, reference transpose, /4 - the lossless inter TU emitter's
  levels) with txbEstimateCoeffBits over the default inter rate tables
  at qindex 0 for TX_4X4, for luma and both real chroma planes (HBD
  10/12-bit residual too); rate = fastLumaRate + WHT bits, cost =
  RDCOST(fullLambda, rate, 0). NAMED DEVIATION remaining: candidate
  set from the 4:2:0-proxy decision. Focused lossless tests 3 cases/68
  assertions; full l19 46/46 cases, 186,338 assertions;
  probe_lossless_rerank.py 24 old-vs-new lossless cases all src == recon
  == decode with 1 stream difference (C422p12 tiny_move 64x64).
- 8-bit low-delay P CDEF skip-grid and inter strength fix (2026-12-31):
  applyCdefToRecon8 gained trailing isKeyFrame (default true) and
  blockSkip; applyCdefToRecon10 gained trailing isKeyFrame. The
  low-delay P driver passes its frame-type flag and, for the
  8-bit path, a per-64x64 skip grid from the emitted tile
  decisions so computeCdefList drops skipped blocks exactly as
  decoders do; P frames take the reference inter CDEF formulas
  (enc_cdef.c:835). Found by proof-matrix part 4 --qp 220: pre-fix
  CDEF-only diffs 21,551 bytes on 420_8 192x128 and 31,705 on
  mono_8 128x128; first at mono qp193; keyframes and 10-bit clean.
  New l6 tests: P5 CDEF-1d (skipped 64x64 block unfiltered, kept
  block filtered) and P5 CDEF-1e (8-bit inter pick (4,0) at q100;
  10-bit inter pick (17,13) at q220). Focused 6 cases/39
  assertions; full l6 576/576 cases, 1,499,070 assertions; full
  l19 46/46, 186,338; CLI 74/74, 951,267. Bounded size-matrix
  proof part 4: 1,392 new low-delay P cases, 0 failures
  (exhaustive 64-multiple shapes 64..384 x 12 formats, 864;
  single-filter P deblock/CDEF/restoration 96 each; qp 20 and qp
  220 full chain 96 each; 16-frame gop 4 48), cumulative 16,200
  cases. Full Release CTest 25/25 in 280.17 s; full Debug ASan
  CTest 25/25 in 1091.18 s; FATE PASS 32 / FAIL 0.
- HBD low-delay P decision slice 1: HBD skip decision and
  skip-aware HBD inter leaf (2026-12-31): InterHbdRerankInput
  gains skipSearch and InterHbdRerankResult gains candHbdSkip.
  For lossy qindex > 0 chooseInterHbdCandidate compares the
  coded-residual HBD RDCOST (fastLumaRate + coeffBits, reconSse)
  with the skip RDCOST (fastLumaRate, predSse; recon = prediction,
  no coefficient bits); ties prefer skip. The driver normalizes
  the proxy skip/tx_depth, enables skipSearch on the HBD
  4:2:0/mono branch and copies the winning skip flag into ClBlk,
  tileDecisions and F1FrameDecision; encodeHbd10InterLeaf honors
  it (skip flag and TX_MODE_SELECT tx-size with the skip context,
  no residual blocks when skip=1; lossless and 4:4:4/4:2:2 keep
  skip=0); the 10-bit deblock mi-grid and the new
  applyCdefToRecon10 trailing blockSkip grid follow the signalled
  skip (shared markSkippedBlocks). New tests: HBD re-rank skip
  option (10/12-bit q220 high-frequency residual; skipSearch
  off/on) and P5 CDEF-1d for 10-bit. RED: C2660
  applyCdefToRecon10 15 arguments; C2039 candHbdSkip/skipSearch.
  GREEN: focused l6 7 cases/43 assertions; l19 skip 1/20; full
  l6 577/577 cases, 1,499,074 assertions; full l19 47/47, 186,358;
  CLI 74/74, 951,267; probe_hbd_skip.py 32 cases ALL_OK (25 HBD
  streams changed; 420_10 128x128 full chain 10,043 -> 4,033
  bytes at q100, 1,124 -> 693 at q220; 8-bit, 4:4:4/4:2:2 controls
  and lossless byte-identical); 9 existing probes ALL_OK; part-3
  (936) and part-4 (1,392) matrix reruns 0 failures with isolated
  output dirs. Full Release CTest 25/25 in 271.57 s; full Debug
  ASan CTest 25/25 in 1095.11 s; FATE PASS 32 / FAIL 0.
- HBD low-delay P decision slice 2: HBD TX-depth decision and
  depth-1 HBD leaf emission (2026-12-31): InterHbdRerankInput gains
  int txSearch and InterHbdRerankResult gains candHbdTxDepth.
  evaluateHbdLossy takes txDepth: depth 0 keeps the TX_64X64 chain
  (log_scale 2), depth 1 transforms/quantizes/inverse-reconstructs
  and coefficient-bit-estimates four TX_32X32 luma TUs (log_scale
  1). chooseInterHbdCandidate evaluates both depths per candidate
  with the skip option per depth and picks the lowest HBD RDCOST;
  encodeHbd10InterLeaf honors tx_depth 0/1 (depth 1: tx-size
  symbol 1 and four TX_32X32 luma TUs in txOrg[64x64][inter] order
  through highbdFwdTxfmHb / quantizeFpHb / invTxfm2dAddHb32x32; chroma
  stays TX_32X32; lossless and 4:4:4/4:2:2 keep depth 0). The
  driver sets hrIn.txSearch=1, copies the winning depth into
  ClBlk/tileDecisions/F1FrameDecision and the 10-bit deblock
  mi-grid carries the signalled txDepth (deblock level selection
  uses the block TX size). New l19 test: TX search picks depth 1
  for a 10/12-bit checkerboard residual at qindex 10 (txSearch
  off keeps depth 0; on picks depth 1 with lower candHbdSse and
  candCost). RED: C2039 candHbdTxDepth (1445, 1451), txSearch
  (1447), red_hbd_tx_build.log. GREEN: focused 1 case/16
  assertions; full l19 48/48 cases, 186,374 assertions; full l6
  577/577, 1,499,074; CLI 74/74, 951,267; probe_hbd_tx.py 36 cases
  ALL_OK (14 high-frequency HBD streams changed where depth 1
  wins; ramp, qp180/qp220 checker, lossless, 8-bit and
  4:4:4/4:2:2 controls byte-identical); 10 probes ALL_OK;
  part-3 (936 cases, 496.2 s) and part-4 (1,392 cases, 734.6 s)
  matrix reruns 0 failures in isolated output dirs. Full Release
  CTest 25/25 in 277.71 s; full Debug ASan CTest 25/25 in
  1071.77 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- HBD low-delay P decision slice 3: lossy re-rank rate aligned to
  reference svt_aom_full_cost (2026-12-31): coded-residual rate =
  fastLumaRate + fastChromaRate + coefficient bits +
  getTxSizeBits (new hbdTxSizeBits with the 64x64 decision cell's
  zero neighbor TX context and TX_MODE_SELECT) + skipFacBits[0][0];
  zero-coefficient arm rate = fastLumaRate + fastChromaRate +
  skipFacBits[0][1] and skip=1; skipSearch skip option rate =
  fastLumaRate + fastChromaRate + skipFacBits[0][1] (no TX-size
  bits for an inter skip), chosen only when strictly cheaper
  (reference <). InterHbdRerankResult gains candHbdCoeffBits;
  evaluateHbdLossy reports blockHasCoeff (any eob > 0 across luma
  and chroma). Lossless qindex == 0 keeps the real-plane WHT
  coefficient-bit model. Tests: zero-coefficient fullCost skip
  arm; lossy rate follows the reference fullCost components
  (oracle getTxSizeBits + skipFacBits, fastChromaRate inclusion,
  strict-< skip on a coded high-frequency residual). RED: C2039
  candHbdCoeffBits (1370, 1477, 1480), red_hbd_cost_build.log.
  GREEN: focused 5 cases/124 assertions; full l19 49/49 cases,
  186,410 assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267;
  probe_hbd_cost.py 68 cases ALL_OK (7 twelve-bit streams changed
  where cost components flip marginal decisions; all 10-bit,
  8-bit, 4:4:4/4:2:2 controls and lossless byte-identical); 11
  probes ALL_OK; part-3 (936 cases, 490.4 s) and part-4 (1,392
  cases, 730.5 s) matrix reruns 0 failures in isolated output
  dirs. Full Release CTest 25/25 in 264.25 s; full Debug ASan
  CTest 25/25 in 1067.32 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- HBD 4:4:4/4:2:2 low-delay P skip decision (steering item 1/3,
  slice 4) (2026-12-31): the HBD 4:4:4/4:2:2 branch sets
  hrIn.skipSearch=1, copies hr.candHbdSkip[hbdChosen] to
  blk.block_mi.skip and F1FrameDecision.skip, and
  encodeFrameInterZeroMvChromaHbd10Q honors skip (skip flag via
  writeSearchedInterLeafSymbols, TX_MODE_SELECT tx-size with the
  skip context, luma TX_64X64 + chroma TX_32X32 residual chains
  skipped when skip=1 so recon stays the prediction; lossless and
  the 8-bit leaf unchanged); the 10-bit deblock mi-grid and CDEF
  blockSkip grid already follow tileDecisions[t].block_mi.skip.
  New l19 test 'HBD 4:4:4/4:2:2 low-delay P: zero-residual P
  frame is coded as skip' (10/12-bit 4:4:4/4:2:2, P frame =
  frame-0 recon: F1FrameDecision.skip == 1, recon == source). RED:
  CHECK(d1.skip == 1u) values 0==1 for all four cases
  (red_hbd_skip_444.log). GREEN: focused 1 case/20 assertions; full
  l19 50/50 cases, 186,430 assertions; l6 577/577, 1,499,074; CLI
  74/74, 951,267; probe_hbd_skip444.py 74 cases ALL_OK (39 HBD
  4:4:4/4:2:2 streams changed and mostly shrank, e.g. 422_10 ramp
  128x128 q100 17,731 -> 5,155 bytes; 8-bit 4:4:4/4:2:2,
  4:2:0/mono HBD and lossless controls byte-identical); 13 probes
  ALL_OK; part-3 (936 cases, 500.5 s) and part-4 (1,392 cases,
  753.9 s) matrix reruns 0 failures in isolated output dirs. Full
  Release CTest 25/25 in 267.56 s; full Debug ASan CTest 25/25 in
  1076.46 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- 8-bit 4:4:4/4:2:2 low-delay P fullCost-aligned re-rank, skip
  decision and skip-aware leaf (steering item 3, slice 5)
  (2026-12-31): InterRerankInput gains skipSearch;
  InterRerankResult gains candCoeffBits and candSkip; evaluateLossy8
  reports blockHasCoeff. cellTxSizeBits (renamed from hbdTxSizeBits,
  shared by both re-ranks) supplies getTxSizeBits for the 64x64
  cell's zero TX context. chooseInterCandidate (lossy qindex > 0):
  coded residual rate = fastLumaRate + fastChromaRate + coeffBits +
  cellTxSizeBits(0,true) + skipFacBits[0][0]; zero-coeff arm skip=1
  with fastLumaRate + fastChromaRate + skipFacBits[0][1];
  skipSearch skip option uses that skip rate with strict <. The
  driver's 8-bit 4:4:4/4:2:2 branch normalizes proxy skip/tx_depth,
  sets rrIn.skipSearch=1, copies rr.candSkip to blk.block_mi.skip
  and F1FrameDecision.skip; encodeFrameInterZeroMvChromaQ honors
  skip (skip flag + TX_MODE_SELECT tx-size with skip context,
  luma TX_64X64 + chroma TX_32X32 residual chains skipped when
  skip=1 so recon stays the prediction; lossless keeps WHT chain
  with skip=0). 8-bit deblock/CDEF skip grids already follow
  tileDecisions. Tests: zero-residual P frame coded as skip (64x64
  4:4:4/4:2:2 8-bit); lossy rate follows fullCost components;
  zero-coefficient residual fullCost no-coeff arm. RED: behavioral
  CHECK(d1.skip==1u) 0==1 (red_8bit_skip_444.log); C2039
  candSkip/candCoeffBits/skipSearch (red_8bit_cost_build.log). GREEN:
  focused 5 cases/98 assertions; full l19 53/53 cases, 186,498
  assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267;
  probe_8bit_cost.py 38 cases ALL_OK (17 eight-bit 4:4:4/4:2:2
  streams changed and shrank, e.g. 444_8 ramp q180 6,060 -> 1,523
  bytes, 422_8 checker 128x128 q100 12,739 -> 4,126; HBD, 8-bit
  4:2:0/mono and lossless controls byte-identical); 14 probes
  ALL_OK; part-3 (936 cases, 490.6 s) and part-4 (1,392 cases,
  732.0 s) matrix reruns 0 failures in isolated output dirs. Full
  Release CTest 25/25 in 267.94 s; full Debug ASan CTest 25/25 in
  1078.77 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- HBD 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 HBD
  zero-MV chroma leaf (steering item 1/3, slice 6) (2026-12-31):
  forced_inter_driver.cpp HBD 4:4:4/4:2:2 branch sets
  hrIn.txSearch = 1 (chooseInterHbdCandidate already scores TX
  depth 0 vs 1 for any chroma geometry through evaluateHbdLossy),
  copies hr.candHbdTxDepth[hbdChosen] to blk.block_mi.tx_depth
  and reports F1FrameDecision.txDepth (was 0); tileDecisions
  stores the signalled block so the 10-bit deblock txDepth grid
  follows it. encodeFrameInterZeroMvChromaHbd10Q derives txDepth
  from the searched block, signals it via
  writeSearchedInterLeafTxSize(w, BLOCK_64X64, txDepth,
  skip ? 1 : 0, 16, 16), and at depth 1 codes four TX_32X32
  DCT_DCT luma TUs in txOrg[64x64][inter] order (highbdFwdTxfmHb,
  quantizeFpHb log_scale 1, per-TU writeBlockCoeffs at oy/4,
  ox/4, invTxfm2dAddHb32x32 recon) instead of the TX_64X64
  compacted 32x32 token chain; chroma TX_32X32 TUs unchanged;
  lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep TX
  depth 0. Test: TX search picks depth 1 for a high-frequency P
  residual (10/12-bit 4:4:4/4:2:2 64x64 checkerboard residual;
  skip==0, txDepth==1, luma TU eobs > 0). RED: depth-0-only
  leaf coded the checkerboard as skip (CHECK(d1.skip == 0u)
  values 1==0; CHECK(d1.txDepth == 1u) values 0==1, all four
  cases; red_hbd_tx_444.log). GREEN: focused 2 cases/40
  assertions; full l19 54/54 cases, 186,518 assertions; l6
  577/577, 1,499,074; CLI 74/74, 951,267; probe_hbd_tx444.py 72
  cases ALL_OK (28 HBD 4:4:4/4:2:2 streams changed: e.g. 444_10
  checker q40 5,325 -> 3,284 bytes, 444_10 ramp q100 7,429 ->
  5,617, 444_10 noise q40 24,683 -> 31,145; 8-bit 4:4:4/4:2:2,
  HBD 4:2:0/mono and lossless controls byte-identical); 15 probes
  ALL_OK; part-3 (936 cases, 492.4 s) and part-4 (1,392 cases,
  736.1 s) matrix reruns 0 failures in isolated output dirs.
  Full Release CTest 25/25 in 269.48 s; full Debug ASan CTest
  25/25 in 1075.56 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- 8-bit 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 8-bit
  zero-MV chroma leaf (steering item 3, slice 7) (2026-12-31):
  InterRerankInput gains txSearch; InterRerankResult gains
  candTxDepth; evaluateLossy8 takes txDepth and at depth 1 scores
  four TX_32X32 DCT_DCT luma TUs in raster order
  (fwdTxfm2d32x32, quantizeFp32x32, invTxfm2dAdd32x32, per-TU
  txbEstimateCoeffBits with cleared level/context buffers) beside
  the depth-0 TX_64X64 compacted token chain; chroma TX_32X32 TUs
  unchanged. chooseInterCandidate (lossy qindex > 0) loops
  td = 0..(txSearch ? 1 : 0), uses
  cellTxSizeBits(me, td, c.refFrame[0], true) for the chosen
  depth, applies the no-coefficient / skipSearch arms per depth
  and keeps the cheaper RDCOST option (skip reports depth 0).
  forced_inter_driver.cpp 8-bit 4:4:4/4:2:2 branch sets
  rrIn.txSearch = 1, copies rr.candTxDepth[chosen8] to
  blk.block_mi.tx_depth and reports F1FrameDecision.txDepth;
  tileDecisions stores the signalled block so the 8-bit deblock
  txDepth grid follows it; the stale HBD deblock comment claiming
  the 4:4:4/4:2:2 leaf keeps skip=0/tx_depth=0 was corrected
  forward. encodeFrameInterZeroMvChromaQ derives txDepth from
  the searched block, signals it via writeSearchedInterLeafTxSize
  and at depth 1 codes four TX_32X32 DCT_DCT luma TUs in txOrg
  order (writeBlockCoeffs at oy/4, ox/4, invTxfm2dAdd32x32 recon);
  lossless qindex == 0 and depth 0 keep the existing chains.
  Tests: 8-bit low-delay P TX search picks depth 1 for a
  high-frequency P residual; 8-bit re-rank TX search picks depth
  1 when four TX_32X32 TUs beat one TX_64X64. RED: depth-0-only
  8-bit leaf coded the checkerboard as skip (CHECK(d1.skip == 0u)
  values 1==0; CHECK(d1.txDepth == 1u) values 0==1, both formats;
  red_8bit_tx_behavior.log) and C2039 candTxDepth/txSearch
  (red_8bit_tx_build.log). GREEN: focused 3 cases/42 assertions;
  full l19 56/56 cases, 186,550 assertions; l6 577/577, 1,499,074;
  CLI 74/74, 951,267; probe_8bit_tx.py 38 cases ALL_OK (18
  eight-bit 4:4:4/4:2:2 streams changed: e.g. 444_8 checker q100
  6,962 -> 4,069 bytes, 444_8 checker 128x128 q100 25,069 ->
  15,787, 422_8 checker 128x128 q100 4,126 -> 12,960, 444_8 noise
  q40 21,959 -> 27,970, 422_8 noise q40 12,259 -> 18,429; HBD,
  8-bit 4:2:0/mono and lossless controls byte-identical); 16 probes
  ALL_OK; part-3 (936 cases, 506.1 s) and part-4 (1,392 cases,
  757.7 s) matrix reruns 0 failures in isolated output dirs.
  Full Release CTest 25/25 in 268.75 s; full Debug ASan CTest
  25/25 in 1078.63 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Lossless low-delay P fullCost lossless rate arms and skip=1 for
  zero-coefficient blocks (steering item 3, slice 8) (2026-12-31):
  reference svt_aom_full_cost (rd_cost.c:1372, 1409-1417) charges
  fastLumaRate + fastChromaRate + skip_factor_bits at lossless as
  well (svt_aom_tx_size_bits :1754-1755 returns 0 for a lossless
  segment); the skip comparison is gated on
  !svt_av1_is_lossless_segment and mode_decision.c:3819 /
  adaptive_mv_pred.c:1463 set block_mi.skip = !block_has_coeff.
  inter_decision.cpp: losslessTuBits reports whether any WHT TU
  has a non-zero level; estimateLosslessBits8 /
  estimateLosslessBitsHbd return blockHasCoeff; both re-rank
  lossless arms price a coded residual at fastLumaRate +
  fastChromaRate + coefficient bits + skipFacBits[0][0] (skip=0)
  and a zero-coefficient block at fastLumaRate + fastChromaRate +
  skipFacBits[0][1] (skip=1, coefficient bits dropped; sse 0;
  tx depth 0). pipeline.cpp: lossless emission honours skip=1:
  encodeFrameInterQ (8-bit 4:2:0/mono) no longer forces
  carrySkip = 0 at qindex 0 and runs its WHT loops only when
  carrySkip == 0; encodeHbd10InterLeaf (HBD 4:2:0/mono),
  encodeFrameInterZeroMvChromaQ and
  encodeFrameInterZeroMvChromaHbd10Q (4:4:4/4:2:2) use skip =
  block_mi.skip != 0 for all qindex and run the WHT loops only
  when !skip, leaving recon = prediction. Tests: lossless
  low-delay P zero-residual P frame is coded as skip (8-bit
  4:4:4/4:2:2 and 4:2:0/mono; 10/12-bit 4:2:0/mono and
  4:4:4/4:2:2; skip == 1, recon == source); the two lossless WHT
  oracle tests now assert the fullCost lossless arms. RED:
  CHECK(d1.skip == 1u) values 0==1 for all ten 4:4:4/4:2:2 and
  HBD 4:2:0/mono cases (red_lossless_skip_behavior.log); 8-bit
  4:2:0/mono already reported skip=1 from the 8-bit full-RD path
  but its emitter forced skip=0. GREEN: full l19 57/57 cases,
  186,646 assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267;
  probe_lossless_skip.py 22 static lossless cases ALL_OK (both
  decoders, recon == source; all 22 streams changed: P-frame
  bytes 18 -> 15 for HBD and 8-bit 4:4:4/4:2:2, 16 -> 15 for 8-bit
  4:2:0/mono, e.g. 444_8 checker 8,701 -> 8,698, 420_10 ramp
  2,820 -> 2,817, mono_8 checker 3,377 -> 3,376) plus 6 moving
  lossless controls byte-identical; 17 probes ALL_OK; part-3
  (936 cases, 508.3 s) and part-4 (1,392 cases, 759.1 s) matrix
  reruns 0 failures in isolated output dirs. Full Release CTest
  25/25 in 268.40 s; full Debug ASan CTest 25/25 in 1075.07 s;
  GATE unchanged; FATE PASS 32 / FAIL 0.
- One-pass CBR rate control for 10-bit and 12-bit sessions (P4-12g)
  (2026-12-31): removed the 8-bit-only bitrate create refusal
  (av1_gpu_enc_create); the l15 picks (pickKeyframeQindexCbr /
  pickPframeQindexAndLambdaCbr) already take the session bit depth
  through their carriers and lambdaAssign (8/10/12-bit SAD lambda
  tables and rd-mult). emitLowDelayFrame keeps the fixed-qp 8-bit
  proxy lambda lowDelayPFullLambda(frameQIdx) on the HBD low-delay
  P path (the pick's MD lambda is consumed on the 8-bit path only),
  so an HBD CBR stream is byte-identical to the fixed-qp stream at
  the picked qindex. CLI --bitrate help updated to 8/10/12-bit
  single-frame, all-intra multi-frame and low-delay P; P4-12e stays
  the CRF design label. Tests: CLI P4-12g keyframe (10-bit 4:2:0
  128x128 and 12-bit 4:4:4 64x64 vs --qp 16 byte-identical) and
  low-delay P 10-bit (accepted and RC-regulated); P4-12b refusal
  test drops the 10-bit expectation. RED: REQUIRE_EQ(4, 0) for both
  new cases, stderr "bitrate rate control is 8-bit only (P4-12b)"
  (red_hbd_cbr_behavior.log; tests written P4-12e, renamed P4-12g).
  GREEN: focused 4 cases / 48,470 assertions; full CLI 76/76 cases,
  958,142 assertions; l19 57/57, 186,646; l6 577/577, 1,499,074;
  probe_hbd_cbr.py 46 cases ALL_OK (24 keyframes x 8 HBD formats x
  1/50/20 kbps, 18 low-delay P 4-frame cases, 4 all-intra
  multi-frame; both decoders match recon; every 1 Mbps stream ==
  --qp 16; 10-bit 4:2:0 keyframe at 50 kbps == --qp 93; 50 kbps
  low-delay P differs from --qp 16 and --qp 100); 17 probes ALL_OK;
  part-3 (936 cases, 502.4 s) and part-4 (1,392 cases, 755.7 s)
  matrix reruns 0 failures in isolated output dirs. Full Release
  CTest 25/25 in 270.44 s; full Debug ASan CTest 25/25 in
  1099.47 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Stateful one-pass CBR buffer feedback for low-delay P (P4-12h)
  (2026-12-31): the per-call CBR picks rebuilt the RC state every frame
  (the P-frame target never saw spent bits; at 1 Mbps the low-delay P
  stream equaled --qp 16: 8-frame 8-bit ramp 44,022 B, 8-frame 10-bit
  noise 150,930 B). l15_rc::CbrSession carries the reference
  RATE_CONTROL / rc_cfg / ppcs state: cbrSessionInit runs rc_init once
  with the resolved CBR config defaults (under/over_shoot_pct 25,
  enc_handle.c:4539-4549; buffer 600/600/1000 ms, enc_settings.c:981-
  983); cbrSessionPickKeyframe / cbrSessionPickPframe pick over the
  carried state (calcPframeTargetSizeOnePassCbr reads rc.bufferLevel);
  cbrSessionPostEncode runs postencodeUpdate + updateRcCounts with the
  frame's actual coded bits. av1_gpu_enc.cpp seeds the session for
  low-delay P + bitrate at create and updates it after every emitted
  frame; keyframe-only/all-intra CBR keeps the stateless single pick
  (keyframe CBR streams byte-identical old vs new). Fix-forwards: CRF
  refusal message restored to the P4-12e design label (regression test
  P4-12e: CRF create refusal names the P4-12e design label); CLI help
  corrected for the 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframe and
  low-delay P surface, the searched low-delay P leaf, full filter
  coverage, power-of-two tiles and the stateful CBR session. Tests:
  l15 stateful CBR session carries the buffer level and q history
  across low-delay P frames (carried first P pick == stateless entry;
  after two 70,000-bit overshoots the next pick rises above the q16
  floor; fresh session keeps the floor); CLI P4-12h low-delay P CBR
  regulates away from the fixed-qp floor (8-frame 10-bit noise and
  8-frame 8-bit ramp at 1 Mbps differ from and are smaller than --qp
  16). RED: l15 C2039 CbrSession not a member of l15_rc; CRF label test
  failed (P4-12e absent, P4-12g at offset 35); CLI CHECK(bw != q16)
  failed 65,590 vs 65,590 B and 21,998 vs 21,998 B; final 8-frame
  fixtures on the old CLI measured CBR == --qp 16 (red_cbr_state_*.log).
  GREEN: focused 2 cases / 20 assertions; rate-control CLI 6 cases /
  48,490 assertions; full l15 311/311 cases, 31,606 assertions; full
  CLI 78/78, 958,162; l19 57/57, 186,646; l6 577/577, 1,499,074;
  probe_cbr_state.py 47 cases ALL_OK (12 keyframes byte-identical old
  vs new; 27 low-delay P format x bitrate cases; 8 larger/noise cases;
  both decoders match recon; e.g. 420_8 300k 20,384 -> 16,976 B =
  1,223.0 -> 1,018.6 kbps; 10-bit noise 1M 75,250 -> 55,232 B =
  4,515.0 -> 3,313.9 kbps); fixed-qp probes ALL_OK; part-3 (936 cases,
  525.5 s) and part-4 (1,392 cases, 784.3 s) matrix reruns 0 failures
  in isolated output dirs. Full Release CTest 25/25 in 279.17 s; full
  Debug ASan CTest 25/25 in 1114.19 s; GATE unchanged; FATE PASS 32 /
  FAIL 0.
- CBR tuning knobs exposed through the C ABI and CLI (P4-12i)
  (2026-12-31): Av1GpuCfg gains undershoot_pct / overshoot_pct /
  max_intra_bitrate_pct / max_inter_bitrate_pct (0 = unset -> the
  reference-resolved defaults 25 / 25 / 300 / 0; CBR-only, ranges
  validated). rc_wiring threads them as trailing parameters on
  pickKeyframeQindexCbr / pickPframeQindexCbr /
  pickPframeQindexAndLambdaCbr and stores them in the carried
  CbrSession RcConfig at cbrSessionInit; the API resolves and passes
  them to the stateless picks and the stateful session. CLI adds
  --undershoot-pct / --overshoot-pct / --max-intra-bitrate-pct /
  --max-inter-bitrate-pct with usage refusals (out of range,
  non-integer, or without --bitrate). Defaults are unchanged: the
  probe reproduces the P4-12h baseline sizes and explicit
  reference-default values are byte-identical to the default runs.
  Tests: l15 cbr tuning max intra bitrate pct caps the keyframe target
  and moves the pick (10-bit 128x128 1 Mbps default q16 vs
  maxIntra100 above the floor; explicit defaults equal the default
  calls); CLI P4-12i tuning knobs and usage refusals. RED: l15 C2660
  pickKeyframeQindexCbr does not take 12 arguments (267/272) and
  pickPframeQindexAndLambdaCbr does not take 14 (279); CLI
  --max-intra-bitrate-pct unknown argument, runCli returned 2. GREEN:
  focused P4-12i 1 case / 27 assertions; full l15 312/312 cases,
  31,611 assertions; full CLI 79/79, 958,189; l19 57/57, 186,646; l6
  577/577, 1,499,074; probe_cbr_tuning.py 8 cases ALL_OK (both
  decoders match recon; keyframe 10-bit 1M default 6,654 B vs
  maxIntra100 6,525 B; 50k 3,164 vs 1,517 B; ldp 420_10 300k default
  13,418 / under100 13,393 / inter50 11,287 B; 50k 6,840 / 6,101 /
  4,369 B; 8f 10-bit noise 1M 78,137 / 75,226 / 58,564 B; 420_8
  300k 16,976 B, 50k 6,972 B); fixed-qp probes ALL_OK; part-3 (936
  cases, 514.7 s) and part-4 (1,392 cases, 769.2 s) matrix reruns 0
  failures in isolated output dirs. Full Release CTest 25/25 in
  279.09 s; full Debug ASan CTest 25/25 in 1111.27 s; GATE
  unchanged; FATE PASS 32 / FAIL 0.
- Frame-level global motion for 8-bit 4:2:0/mono low-delay P (P4-12j)
  (2026-12-31): production multi-tile low-delay P now runs the reference
  ENC_MR gm_level 2 CORNERS estimation (enc_mode_config.c:2555-2572)
  over current vs previous source on the square 2x2/4x4 grids
  (128x128, 256x256). global_me: setGmControlsLevel2;
  estimateGlobalMotion CORNERS buffers sized by num_frm_corners
  (global_me.c:344-353, 371). inter_decision: InterDecisionInput.
  gmPresetWmtype/gmPresetWmmat seeds GLOBALMV injection and the wm[0]
  carrier. stream_writer: FrameConfig.refGmWmtype/refGmWmmat feeds
  pcs->ref_global_motion (the write_global_motion delta predictor).
  forced_inter_driver: LowDelayPEncoder prevSrcY/prevGm*; per-frame GM
  preset per tile; frame header gm and refGm for LAST; F1FrameDecision
  gmApplied/gmWmtype/gmWmmat; heap corners buffer (Release 1 MB stack).
  Named deviation: 64x64 single-tile, 4:4:4/4:2:2, HBD and
  non-square/non-power-of-two grids keep identity GM; ME-SAD level
  gate uses the zero-motion frame SAD proxy. Tests: l6 P4-12j gm_level
  2 controls + CORNERS estimation recover a frame translation; l19
  P4-12j preset GM injects GLOBALMV at (-32,-16) and low-delay P
  8-bit 4:2:0 estimates frame-level GM. RED: l6 C2039
  setGmControlsLevel2; l19 C2039 gmPresetWmtype/gmPresetWmmat/
  gmApplied/gmWmtype. GREEN: focused l6 1 case/18 assertions, l19 2
  cases/9 assertions; full l6 578/578, 1,499,092; l19 59/59, 186,655;
  l15 312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm.py 8 cases
  ALL_OK (old = c518858 CLI: 128x128 translated 7,043 -> 6,527 B,
  256x256 28,058 -> 25,901 B, mono 7,025 -> 6,506 B changed and both
  decoders match recon; static 2,486 B, 4:4:4 25,748 B, 10-bit
  18,230 B, 192x128 10,536 B, 128x256 14,119 B unchanged and decode);
  fixed-qp probes ALL_OK; part-3 (936 cases, 503.9 s) and part-4
  (1,392 cases, 755.1 s) matrix reruns 0 failures in isolated output
  dirs. Full Release CTest 25/25 in 276.40 s; full Debug ASan CTest
  25/25 in 1115.11 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Global-motion fix-forward: TRANSLATION-only on verified tile grids
  (P4-12k) (2026-12-31): P4-12j's GM decoded wrong on rotated content
  (ROTZOOM: tile decisions at origin vs the decoder's frame-position
  GLOBALMV derivation; 34,259 byte diffs on rotated 128x128) and on
  several grids. forced_inter_driver now accepts only
  gr.field.wmtype == TRANSLATION and only on gmGridVerified = 2x2,
  4x4, 4x2, 2x1 tiles (128x128, 256x256, 256x128, 128x64); ROTZOOM/
  AFFINE and all other grids keep identity GM. 256x128 and 128x64 now
  carry translation GM. Test: l19 P4-12k production GM accepts
  TRANSLATION on the verified 4x2 grid and rejects ROTZOOM. RED on
  8b1cb49: 256x128 translated gmApplied 0 vs 1 / gmWmtype 0 vs 1;
  rotated 128x128 gmApplied 1 vs 0 / gmWmtype 2 vs 0. GREEN: focused
  3 cases / 20 assertions; full l19 60/60, 186,666; l6 578/578,
  1,499,092; l15 312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm.py
  14 cases ALL_OK (rotated 128x128 10,202 B identity and decodes;
  256x128 14,005 -> 12,920 B, 128x64 3,546 -> 3,287 B changed and
  decode; 128x128 7,043 -> 6,527 B, 256x256 28,058 -> 25,901 B, mono
  7,025 -> 6,506 B; static/4:4:4/10-bit/192x128/128x256/64x128/
  320x192/384x256 identity and decode); fixed-qp probes ALL_OK;
  part-3 (936 cases, 514.5 s) and part-4 (1,392 cases, 770.6 s)
  matrix reruns 0 failures in isolated output dirs. Full Release
  CTest 25/25 in 280.87 s; full Debug ASan CTest 25/25 in
  1121.21 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Restoration pass-2 low-delay P re-decision honours the frame-level GM
  model (P4-12l) (2026-12-31): the restoration pass-2 re-decision (blk2)
  now sets the same gmPresetWmtype/gmPresetWmmat as pass 1;
  F1FrameDecision gains pass2GmApplied/pass2Mode. RED (pre-fix pass-2
  preset removed): l19 P4-12l CHECK(d1.pass2Mode == 15) values 16 vs 15.
  GREEN: focused 4 cases/27 assertions; full l19 61/61, 186,673; l6
  578/578, 1,499,092; l15 312/312, 31,611; CLI 79/79, 958,189;
  probe_ldp_gm.py 14 cases ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK
  (restoration translated 128x128 7,205 -> 6,638 B, 256x256 28,452 ->
  26,342 B, deblock+CDEF+restoration 7,221 -> 6,656 B, changed and
  decode; static 4,660 B unchanged and decodes); fixed-qp probes
  ALL_OK; part-3 (936 cases, 513.2 s) and part-4 (1,392 cases,
  767.6 s) matrix reruns 0 failures in isolated output dirs. Full
  Release CTest 25/25 in 281.15 s; full Debug ASan CTest 25/25 in
  1121.39 s; GATE unchanged; FATE PASS 32 / FAIL 0. 8-bit 4:4:4/4:2:2
  GM was explored and reverted at P4-12l; P4-12m below enables it on
  the verified grids (P4-12n below adds HBD).
- Frame-level GM for 8-bit 4:4:4/4:2:2 low-delay P and the encoder
  ref-MV stack global-MV default (P4-12m) (2026-12-31): the earlier
  decode failure came from the decoder filling empty nearest/near MV
  slots with the global MV when a GM header is present (aom
  mvref_common.c lines 776-784), while gridAmvp built the stack under
  identity. GridAmvpInput gains gmWmtype/gmWmmat; gridAmvp seeds
  gmParams[LAST]; buildAmvp passes the explicit frame-level preset;
  the driver's GM block and 4:4:4/4:2:2 proxy decision carry the
  TRANSLATION model; F1FrameDecision reports GM for 4:4:4/4:2:2.
  RED: l6 compile error C2039 gmWmtype not a member of GridAmvpInput;
  l19 gmApplied 0 vs 1, gmWmtype 0 vs 1, mode not 15/13, mvX 30 vs 32,
  mvY 14 vs 16 (16 assertions, 8 failed). GREEN: focused l6 1 case/6
  assertions; l19 P4-12l:*,P4-12m:* 2 cases/23 assertions; full l6
  579/579, 1,499,098; l19 62/62, 186,689; l15 312/312, 31,611; CLI
  79/79, 958,189; probe_ldp_gm_444.py 16 cases ALL_OK (4:4:4 128x128
  85,526 -> 31,632 B, 256x256 364,474 -> 126,357 B, 256x128 163,796
  -> 63,289 B, 128x64 27,814 -> 15,860 B, restoration 85,420 ->
  31,692 B; 4:2:2 128x128 55,925 -> 21,355 B, 256x256 236,747 ->
  85,296 B, 256x128 106,805 -> 42,810 B, 128x64 18,080 -> 10,741 B,
  restoration 55,958 -> 21,403 B; static, rotated and 192x128
  unchanged; all new streams decode with libdav1d and libaom to the
  encoder recon); probe_ldp_gm.py 14 cases ALL_OK; probe_ldp_gm_rest.py
  4 cases ALL_OK; fixed-qp probes ALL_OK; part-3 (936 cases, 512.6 s)
  and part-4 (1,392 cases, 767.7 s) matrix reruns 0 failures in
  isolated output dirs. Full Release CTest 25/25 in 281.61 s; full
  Debug ASan CTest 25/25 in 1123.53 s; GATE unchanged; FATE PASS 32 /
  FAIL 0. The estimated-GM 2x2 artifact grid driver keeps its
  pre-P4-12m stack behaviour (committed dtrace5 golden).
- Frame-level GM for HBD low-delay P on the verified tile grids (P4-12n)
  (2026-12-31): lowDelayPEncodeFrame10 estimates the TRANSLATION model
  on the downshifted 8-bit luma of the current vs previous source,
  presets it into both 8-bit proxy decisions (4:4:4/4:2:2 and
  4:2:0/mono), writes the HBD header GM/refGm fields, reports
  gmApplied/gmWmtype/gmWmmat and stores prevSrcY/prevGm* at end of
  frame. RED: l19 P4-12n gmApplied 0 vs 1, gmWmtype 0 vs 1, mode not
  15/13, mvX 30 vs 32, mvY 16/18 vs 16 (32 assertions, 16 failed).
  GREEN: focused l19 1 case/32 assertions; full l19 63/63, 186,721;
  l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189;
  probe_ldp_gm_hbd.py 23 cases ALL_OK (10-bit 4:2:0 128x128 43,720 ->
  16,341 B, 256x256 175,897 -> 65,153 B, 256x128 84,264 -> 32,635 B,
  128x64 20,082 -> 8,200 B, restoration 43,817 -> 16,394 B; 12-bit
  4:2:0 43,907 -> 16,313 B, restoration 43,979 -> 16,382 B; 10-bit
  mono 28,167 -> 11,079 B; 10-bit 4:4:4 92,719 -> 31,752 B,
  256x128 179,171 -> 63,575 B, restoration 92,838 -> 31,843 B;
  10-bit 4:2:2 60,030 -> 21,489 B, 256x128 116,428 -> 42,956 B,
  restoration 60,138 -> 21,556 B; static, rotated and 192x128
  unchanged; all new streams decode with libdav1d and libaom to the
  encoder recon); probe_ldp_gm.py 14 cases ALL_OK (10-bit 4:2:0 case
  now changed 18,230 -> 8,195 B); probe_ldp_gm_444.py 16 cases
  ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK; fixed-qp probes ALL_OK;
  part-3 (936 cases, 513.3 s) and part-4 (1,392 cases, 767.8 s)
  matrix reruns 0 failures in isolated output dirs. Full Release
  CTest 25/25 in 282.00 s; full Debug ASan CTest 25/25 in
  1127.85 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- TRANSLATION GM on every low-delay P tile grid (P4-12o) (2026-12-31):
  the gmGridVerified restriction is removed in lowDelayPEncodeMultiTile
  (8-bit) and lowDelayPEncodeFrame10 (HBD); the earlier out-of-scope
  grid mismatches were the P4-12m ref-MV stack bug. RED on a0b701a:
  l19 P4-12o (192x128 3x2; 8-bit 4:2:0, 10-bit 4:2:0, 8-bit 4:4:4)
  gmApplied 0 vs 1, gmWmtype 0 vs 1, mode not 15/13;
  mvY 18 vs 16 (kind 0), 14 vs 16 (kinds 1/2); 24 assertions, 12 failed. GREEN: focused 7 cases/99
  assertions; full l19 64/64, 186,745; l6 579/579, 1,499,098; l15
  312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm.py 14 cases
  ALL_OK (192x128 10,536 -> 9,792 B, 128x256 14,119 -> 13,091 B,
  64x128 3,617 -> 3,376 B, 320x192 26,319 -> 24,284 B, 384x256
  42,031 -> 38,924 B); probe_ldp_gm_444.py 22 cases ALL_OK (4:4:4
  192x128 142,773 -> 47,416 B, 128x256 170,361 -> 63,183 B, 64x128
  35,010 -> 15,863 B, restoration 192x128 142,864 -> 47,496 B; 4:2:2
  192x128 92,649 -> 32,005 B, 128x256 108,798 -> 42,689 B, 64x128
  22,536 -> 10,761 B, restoration 192x128 92,747 -> 32,079 B);
  probe_ldp_gm_hbd.py 30 cases ALL_OK (10-bit 4:2:0 192x128 67,609 ->
  24,440 B, 128x256 80,182 -> 32,536 B, 64x128 16,294 -> 8,204 B,
  restoration 192x128 67,721 -> 24,522 B; 10-bit 4:4:4 192x128
  143,430 -> 47,681 B, 128x256 171,314 -> 63,462 B, restoration
  192x128 143,552 -> 47,799 B; 10-bit 4:2:2 192x128 93,052 ->
  32,210 B, 128x256 110,408 -> 42,902 B, restoration 192x128 93,203
  -> 32,313 B); probe_ldp_gm_rest.py 5 cases ALL_OK (192x128
  10,709 -> 9,963 B); fixed-qp probes ALL_OK; part-3 (936 cases,
  507.5 s) and part-4 (1,392 cases, 758.8 s) matrix reruns 0
  failures in isolated output dirs. Full Release CTest 25/25 in
  282.00 s; full Debug ASan CTest 25/25 in 1131.93 s; GATE
  unchanged; FATE PASS 32 / FAIL 0. ROTZOOM/AFFINE remained identity
  here; P4-12p below accepts ROTZOOM on the 8-bit 4:2:0/mono path
  through the tile's padded reference window.
- ROTZOOM global motion on the 8-bit 4:2:0/mono low-delay P path (P4-12p)
  (2026-12-31): the gm_level 2 CORNERS estimator's ROTZOOM model is
  accepted when the warped footprint of every 64x64 tile stays inside
  the tile's 128-px padded reference window (ldpGmRotzoomFits); each tile
  decision gets a TRANSLATION preset at the tile-centre global MV
  (ldpGmRotzoomTileMv) and every leaf is coded GLOBALMV; the emission
  predicts through the warp with the frame model in tile window
  coordinates (encodeFrameInterQ trailing gmBorder = 128: window-base
  refs, block origin 128, 320x320 frame dims, destination-origin override; the
  translational blocks read the same pixels), and the frame header
  carries the frame-coordinate ROTZOOM model (gmWmtype 2) with the
  identity reference model spelled out for the header delta (zeros
  desynced it). AFFINE is not produced; 4:4:4/4:2:2 and HBD kept identity
  for nontranslational estimates (P4-12q extends ROTZOOM to 8-bit
  4:4:4/4:2:2). RED on ae9db9f: l19 P4-12p (128x128
  rotated 4 deg) gmApplied 0 vs 1, gmWmtype 0 vs 2, mode not 15; 7
  assertions, 3 failed. GREEN: focused 8 cases/107 assertions; full l19
  65/65, 186,753; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79,
  958,189; probe_ldp_gm.py 22 cases ALL_OK (rotated 128x128 10,202 ->
  10,526 B, 192x128 15,306 -> 15,828 B, 128x256 20,453 -> 21,256 B, 256x256
  40,748 -> 43,036 B, 128x64 5,104 -> 5,320 B, mono 10,178 -> 10,497 B,
  textured chroma 18,015 -> 18,657 B, restoration 10,260 -> 9,852 B;
  rotated static 2,970 B unchanged; all new streams decode with libdav1d
  and libaom to the encoder recon); probe_ldp_gm_444.py 22 cases ALL_OK;
  probe_ldp_gm_hbd.py 30 cases ALL_OK; probe_ldp_gm_rest.py 5 cases
  ALL_OK; fixed-qp probes ALL_OK; part-3 (936 cases, 514.3 s) and
  part-4 (1,392 cases, 771.1 s) matrix reruns 0 failures in isolated
  output dirs. Full Release CTest 25/25 in 282.90 s; full Debug ASan
  CTest 25/25 in 1133.66 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- ROTZOOM global motion on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P4-12q)
  (2026-12-31): the 8-bit 4:4:4/4:2:2 leaf accepts the frame-level ROTZOOM
  model; the 4:2:0 proxy decision keeps the TRANSLATION preset at the
  tile-centre global MV and every leaf is emitted GLOBALMV with the window
  model. The emission predicts through the warp on the real 4:4:4/4:2:2
  planes via the new pipeline::predictGmWarpWindowQ8
  (src/l6_pipeline/gm_warp_window.cpp/.h: l17 av1WarpPlane on Y/U/V with
  the window base pointers, window model and real subsampling - 4:4:4
  borders 128/128, 4:2:2 borders 64/128 - bypassing the 4:2:0-only adapter
  warp arm); the 4:4:4/4:2:2 real-plane re-rank is skipped on ROTZOOM
  frames (skip=0, tx_depth=0 emitted). The large EcFrameContext
  frame-start snapshot and per-tile working contexts in both low-delay P
  multi-tile paths moved to heap vectors after the extra locals tipped the
  Release 1 MB stack (Debug ASan passed, Release l19 aborted with stack
  overflow; the heap fix restored both and the 4:2:0/HBD probe bytes are
  unchanged). RED on a20d41e: l19 P4-12q (128x128 rotated 4 deg, 4:4:4 and
  4:2:2) gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15; 14 assertions, 6
  failed. GREEN: full l19 66/66, 186,767; l6 579/579, 1,499,098; l15
  312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm_444.py 30 cases ALL_OK
  (rotated 4:4:4 128x128 31,299 -> 8,007 B, 192x128 46,906 -> 11,973 B,
  128x256 62,722 -> 15,915 B, restoration 31,352 -> 8,075 B; 4:2:2 128x128
  31,297 -> 8,006 B, 192x128 46,903 -> 11,971 B, 128x256 62,719 -> 15,912 B,
  restoration 31,350 -> 8,073 B; rotated static unchanged; all decode with
  libdav1d and libaom to the encoder recon); probe_ldp_gm.py 22 cases
  ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; probe_ldp_gm_hbd.py 30 cases
  ALL_OK; fixed-qp probes ALL_OK; part-3 (936 cases, 503.3 s) and part-4
  (1,392 cases, 753.7 s) matrix reruns 0 failures in isolated output dirs.
  Full Release CTest 25/25 in 281.73 s; full Debug ASan CTest 25/25 in
  1128.65 s; GATE unchanged; FATE PASS 32 / FAIL 0. HBD still keeps
  identity for nontranslational estimates.

- HBD ROTZOOM global motion on the 10/12-bit low-delay P leaf (P4-12r)
  (2026-12-31): the HBD low-delay P multi-tile path (4:2:0, mono, 4:4:4 and
  4:2:2) accepts the frame-level ROTZOOM model under the same
  ldpGmRotzoomFits footprint check and header-precision quantization as
  the 8-bit path (gmBorder = kF1Border = 128); the 8-bit downshifted proxy
  decision keeps a TRANSLATION preset at the tile-centre global MV, the
  HBD real-plane re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0
  emitted), every leaf is forced to GLOBALMV at the tile-centre MV with the
  window model, and pass-1/restoration pass-2 emission pass gmBorder. The
  emission predicts on the real uint16 planes via the new
  pipeline::predictGmWarpWindowHbd (src/l6_pipeline/gm_warp_window.cpp/.h)
  and the new l17 native 16-bit warp highbdWarpPlane16
  (src/l17_inter/warped_motion.h/.cpp: same integer arithmetic and ROTZOOM
  expansion/shear terms as highbdWarpPlane over plain uint16 reference
  planes - named deviation: the reference highbd warp reads the packed
  8+2-bit form limited to 10-bit samples; the twin lets 10-bit and 12-bit
  share one path). encodeFrameInterZeroMvChromaHbd10Q and
  encodeFrameInterHbd10Q gained trailing gmBorder (default 0). Release
  stack finding: buildDefaultInterRateTables zeroes the heap
  InterRateTables in place with std::memset(out, 0, sizeof(*out)); the old
  `*out = InterRateTables{}` materialized an ~850 KB stack temporary
  (measured frame 849,728 B) that tripped the Release 1 MB stack in the HBD
  re-rank chain once the driver frame grew (frame now below 2 KB, emitted
  bits unchanged). RED on 9bd58a4: l19 P4-12r (10-bit 4:2:0, 12-bit 4:2:0,
  10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2 rotated 4 deg, textured chroma)
  gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15; 35 assertions, 15
  failed. GREEN: full l17 205/205, 167,885 (new l17 twin test 12
  assertions); l19 67/67, 186,802; l6 579/579, 1,499,098; l15 312/312,
  31,611; CLI 79/79, 958,189; probe_ldp_gm_hbd.py 42 cases ALL_OK (rotated
  10-bit 4:2:0 50,620 -> 25,169 B, 12-bit 4:2:0 50,611 -> 25,168 B, 10-bit
  4:2:0 restoration 50,696 -> 25,258 B, 12-bit 4:2:0 restoration 50,678 ->
  25,247 B, mono 10-bit 31,392 -> 8,019 B, 4:4:4 108,461 -> 76,228 B, 4:2:2
  70,233 -> 47,531 B, 4:4:4 restoration 108,580 -> 76,355 B, 4:2:2
  restoration 70,326 -> 47,635 B, 4:4:4 3x2 grid 162,651 -> 114,140 B, 4:2:2
  2x4 grid 140,836 -> 95,000 B, rotated static unchanged; both decoders match
  encoder recon); probe_ldp_gm.py 22 ALL_OK; probe_ldp_gm_rest.py 5 ALL_OK;
  probe_ldp_gm_444.py 30 ALL_OK; 16 legacy probes ALL_OK; part-3 (936 cases,
  512.7 s) and part-4 (1,392 cases, 768.0 s) matrix reruns 0 failures in
  isolated output dirs. Full Release CTest 25/25 in 282.02 s; full Debug
  ASan CTest 25/25 in 1133.55 s; GATE unchanged; FATE PASS 32 / FAIL 0. HBD
  ROTZOOM frames skip the HBD real-plane re-rank (proxy skip/tx normalized
  to 0/0, always GLOBALMV); AFFINE is not produced.
- ROTZOOM leaves run the real-plane skip/TX-depth decision (P4-12s)
  (2026-12-31): ROTZOOM leaves on the 8-bit 4:4:4/4:2:2 and HBD low-delay P
  paths no longer emit the proxy's forced skip=0/tx_depth=0. The real-plane
  re-rank predicts the single eligible GLOBALMV single-reference candidate
  through the windowed warp (8-bit: new pipeline::predictGmWarpWindowQ8Raw,
  with predictGmWarpWindowQ8 forwarding to it; HBD: predictGmWarpWindowHbd)
  and runs the existing skip option / luma TX-depth 0/1 / lossless WHT
  scoring on that prediction. InterRerankInput/InterHbdRerankInput gained
  gmBorder/gmWmtype/gmWmmat[6]; evaluateCandidate8/evaluateHbdCandidate
  restrict the gmBorder > 0 path to the GLOBALMV single-reference candidate
  and keep the adapter path for every other caller. The driver's three
  ROTZOOM re-rank sites (8-bit 4:4:4/4:2:2 pass-1, HBD 4:4:4/4:2:2, HBD
  4:2:0/mono) pass ldpGmRotzoomWindowModel and keep the leaf GLOBALMV at the
  tile-centre MV with the window model after the winner is copied;
  restoration pass-2 re-emits tileDecisions with the chosen skip/tx. RED on
  1d1d517: l19 P4-12s behavioral 40 assertions, 5 failed (skip 0 vs 1 for the
  five 8-bit 4:4:4/4:2:2 and HBD 4:2:0/4:4:4/4:2:2 configs at qindex 255;
  captured before the 8-bit lambda was switched to the qindex-derived value)
  and oracle compile RED C2039 on the missing gm* members. GREEN: P4-12s 3
  cases, 58 assertions; full l19 70/70, 186,860; l17 205/205, 167,885; l6 579/579, 1,499,098; l15
  312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm_444.py 30 ALL_OK (rotated 8-bit 4:4:4
  128x128 31,299 -> 28,421 B, 192x128 46,906 -> 42,503 B, 128x256 62,722 ->
  56,506 B, restoration 31,352 -> 28,474 B; 4:2:2 31,297 -> 28,420 B, 46,903 ->
  42,501 B, 62,719 -> 56,503 B, restoration 31,350 -> 28,472 B; rotated static
  unchanged; the forced P4-12q output was 8,007 B because the skipped re-rank
  suppressed TX-depth/skip options); probe_ldp_gm_hbd.py 42 ALL_OK (rotated
  10-bit 4:2:0 50,620 -> 45,662 B, 12-bit 4:2:0 50,611 -> 45,658 B, 10-bit
  4:2:0 restoration 50,696 -> 45,732 B, 12-bit 4:2:0 restoration 50,678 ->
  45,711 B, mono 10-bit 31,392 -> 28,514 B, 4:4:4 108,461 -> 96,726 B, 4:2:2
  70,233 -> 68,030 B, 4:4:4 restoration 108,580 -> 96,830 B, 4:2:2 restoration
  70,326 -> 68,112 B, 4:4:4 3x2 162,651 -> 144,804 B, 4:2:2 2x4 140,836 ->
  135,741 B, rotated static unchanged; both decoders match encoder recon);
  probe_ldp_gm.py 22 ALL_OK; probe_ldp_gm_rest.py 5 ALL_OK; 16 legacy probes
  ALL_OK; part-3 (936 cases, 501.0 s) and part-4 (1,392 cases, 748.0 s) 0
  failures in isolated output dirs; Release CTest 25/25 in 283.17 s; Debug ASan
  CTest 25/25 in 1117.64 s; GATE unchanged; FATE PASS 32 / FAIL 0.

- Public C ABI contract and CLI diagnostics refresh (P4-12t) (2026-12-31):
  documentation/diagnostic slice. The `av1_gpu_enc.h` contract block, `Av1GpuCfg`
  field comments and create/send_frame/recon docs now describe the shipped
  2026-12-31 surface (8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframes and low-delay
  P; generic keyframe grid DC_PRED/UV_DC_PRED leaves as a named limitation; the
  low-delay P decision/re-rank/GM/filter/CBR surfaces above). The CLI
  maintainer header, usage text and --version banner were refreshed; the y4m
  unsupported-bit-depth diagnostic now reports 8/10/12-bit 420/422/444/mono only
  (9/14/16-bit rejected) instead of the stale P4-10a 4:2:0 subset; stale internal
  contract comments in av1_gpu_enc.cpp were corrected and README's "what
  works" lines updated to 12-bit and low-delay-P filters. RED on 706035e: new
  CLI assertions in `P4-8: y4m frame reader` 2 failed (old message lacked the
  shipped set and contained P4-10a); GREEN after the message fix 42/42. Full CLI
  79/79 cases, 958,191 assertions; full Release CTest 25/25 in 259.21 s; Debug
  ASan CTest 25/25 in 1094.30 s; GATE unchanged; FATE PASS 32 / FAIL 0. No
  encoder path changed; probes/matrices not re-run.

- Switchable interpolation filter search on the 8-bit 4:2:0/mono low-delay P
  leaf (P4-12u) (2026-12-31): the landed P2-15 IFS machinery (IFS_MDS0;
  the reference ENC_MR arm sets the switchable header) is wired into the production 8-bit 4:2:0/mono low-
  delay P multi-tile leaf. When frame-level GM is off (gmBorder == 0) the
  P-frame header signals interpolation_filter = SWITCHABLE (4) and each
  searched 64x64 inter leaf writes the per-block switchable filter symbol via
  writeMbInterpFilter after the mode/MV suffix (identity GM default;
  isInterpNeeded drops the symbol for nontranslation GLOBALMV leaves); the
  restoration pass-2 re-decision and emission use the same flag. ROTZOOM
  frames (gmBorder > 0), 4:4:4/4:2:2, 10/12-bit leaves and the pinned legacy
  64x64 plain path keep EIGHTTAP_REGULAR (header 0) and write no filter
  symbol; enable_dual_filter stays 0. TDD: new l19 test `P4-12u: 8-bit low-
  delay P 4:2:0 selects switchable interpolation filters` RED on the
  reporting-only step (3 of 8 assertions failed: d[1].ifs 0 vs 1, d[2].ifs 0
  vs 1, d[1].interpFilters 0 vs 65537) and GREEN after wiring (8/8; 4:2:0
  blobs frame 1 pack 0x10001 = EIGHTTAP_SMOOTH both directions). Full l19
  71/71 cases, 186,868 assertions; l17 205/205, 167,885; l6 579/579,
  1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191. 9 synthetic IFS-enabled
  8-bit 4:2:0 streams (128x128, 4 frames, qp 100, blobs and sinusoids) decode
  equal to recon under FFmpeg/libdav1d and libaom-av1. probe_ldp_gm.py 22
  ALL_OK; probe_ldp_gm_rest.py 5 ALL_OK; probe_ldp_gm_444.py 30 ALL_OK;
  probe_ldp_gm_hbd.py 42 ALL_OK; 16 legacy probes ALL_OK; static 8-bit 4:2:0
  streams now legitimately change bytes at the same size (expectation flags
  moved False -> True); rotated 8-bit 4:2:0 384x256 42,031 -> 38,923 B. Proof-
  matrix part 3 (936 cases, 491.7 s) and part 4 (1,392 cases, 732.6
  s) re-run: 0 failures. Release CTest 25/25 in 273.11 s; Debug ASan CTest
  25/25 in 1110.37 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: IFS only
  on this leaf; ROTZOOM, 4:4:4/4:2:2, HBD and the legacy 64x64 plain path keep
  EIGHTTAP_REGULAR; TX types stay DCT_DCT only.

- Switchable interpolation filter search on the 8-bit 4:4:4/4:2:2 low-delay P
  leaf (P4-12v) (2026-12-31): the P4-12u IFS wiring is extended to the real
  8-bit 4:4:4/4:2:2 multi-tile P leaf. The 8-bit multi-tile P header now
  signals interpolation_filter = SWITCHABLE (4) whenever gmBorder == 0 for
  every format on that path; the 4:4:4/4:2:2 proxy decision enables IFS on the
  real 64x64 luma plus the 4:2:0 chroma proxy, the real-plane re-rank scores
  each candidate with its decided pack through the real-format prediction
  adapter, and encodeFrameInterZeroMvChromaQ writes the per-leaf switchable
  filter symbol on pass-1 and restoration pass-2. ROTZOOM frames (gmBorder >
  0), 10/12-bit and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR.
  TDD: new l19 test `P4-12v: 8-bit low-delay P 4:4:4/4:2:2 selects switchable
  interpolation filters` RED (16 assertions, 10 passed / 6 failed: both
  formats d[1].ifs 0 vs 1, d[2].ifs 0 vs 1, d[1].interpFilters 0 vs 65537) and
  GREEN 16/16 (pack 0x10001 = EIGHTTAP_SMOOTH for both formats). Existing
  P4-12m expectation updated: with IFS on, the 4:2:2 real-plane re-rank picks
  NEWMV (30,16) pack 0x10001 instead of the global-MV candidate while the
  frame-level GM model is still applied (gmApplied 1, gmWmtype 1); 4:4:4 keeps
  NEARESTMV (32,16) pack 0. Full l19 72/72 cases, 186,888 assertions; l17
  205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79,
  958,191. 6 synthetic 4:4:4/4:2:2 IFS streams (128x128, 4 frames, qp 100,
  blobs and sinusoids, incl. restoration pass-2) decode equal to recon under
  FFmpeg/libdav1d and libaom-av1. probe_ldp_gm_444.py 30 ALL_OK: static
  4:4:4/4:2:2 streams change at unchanged size (30,245 / 20,506 / 10,787 /
  10,784 B; flags False -> True); probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5,
  probe_ldp_gm_hbd.py 42 ALL_OK; 16 legacy probes ALL_OK. Proof-matrix part 3
  (936 cases, 499.2 s) and part 4 (1,392 cases, 744.8 s) re-run: 0 failures.
  Release CTest 25/25 in 270.04 s; Debug ASan CTest 25/25 in 1112.05 s; GATE
  unchanged; FATE PASS 32 / FAIL 0. Limits: IFS only on 8-bit multi-tile low-
  delay P leaves; ROTZOOM, HBD and the legacy 64x64 plain path keep
  EIGHTTAP_REGULAR; 4:4:4/4:2:2 IFS decision uses a 4:2:0 chroma proxy; dual
  filter 0; TX types stay DCT_DCT only.

- Switchable interpolation filter search on the HBD (10/12-bit) low-delay P
  leaf (P4-12w) (2026-12-31): the P4-12u/P4-12v IFS wiring is extended to the
  10/12-bit low-delay P multi-tile leaf for 4:2:0/mono and 4:4:4/4:2:2. Both
  HBD proxy decisions enable IFS when gmBorder == 0; the HBD re-rank predicts
  each candidate with its decided pack through the 16-bit adapter and scores
  it on the real HBD planes; the HBD frame header signals interpolation_filter
  = SWITCHABLE (4) when gmBorder == 0; and the HBD 4:2:0/mono
  (encodeHbd10InterLeaf) and 4:4:4/4:2:2 (encodeFrameInterZeroMvChromaHbd10Q)
  leaf writers emit the per-leaf filter symbol on pass-1 and restoration
  pass-2. ROTZOOM frames (gmBorder > 0) and the pinned legacy 64x64 plain path
  keep EIGHTTAP_REGULAR. TDD: new l19 test `P4-12w: HBD low-delay P 10/12-bit
  selects switchable interpolation filters` over 5 configs (10/12-bit 4:2:0,
  10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2): RED 40 assertions, 25 passed / 15
  failed (every config ifs 0 vs 1 on both P frames, pack 0 vs 65537); GREEN
  50/50 after per-format content selection (sine 4:2:0/mono -> 0x20002
  MULTITAP_SHARP; blob 4:4:4/4:2:2 -> 0x10001 EIGHTTAP_SMOOTH; P frame 2 legal
  and direction-equal). Full l19 73/73 cases, 186,938 assertions; l17 205/205,
  167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191. 9
  synthetic HBD IFS streams (10/12-bit 4:2:0/mono/4:4:4/4:2:2, incl.
  restoration pass-2) decode equal to recon under FFmpeg/libdav1d and libaom-
  av1. probe_ldp_gm_hbd.py 42 ALL_OK: 7 static HBD streams change at
  unchanged/1-byte-larger size (flags False -> True); probe_ldp_gm.py 22,
  probe_ldp_gm_rest.py 5, probe_ldp_gm_444.py 30 ALL_OK; 16 legacy probes
  ALL_OK. Proof-matrix part 3 (936 cases, 488.1 s) and part 4 (1,392 cases,
  730.2 s) re-run: 0 failures. Release CTest 25/25 in 268.94 s; Debug ASan
  CTest 25/25 in 1113.57 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits:
  IFS on all low-delay P multi-tile leaves; ROTZOOM and the legacy 64x64 plain
  path keep EIGHTTAP_REGULAR; HBD IFS decision uses the 8-bit downshifted
  proxy; dual filter 0; TX types stay DCT_DCT only.

- Multi-type transform search (TXT) on the 8-bit 4:2:0/mono low-delay P leaf
  (P3-6d) (2026-12-31): the P3-6b DCT-only TXT fold is replaced by the full
  `tx_type_search` port and enabled on the production 8-bit 4:2:0/mono low-
  delay P multi-tile leaf (pass-1 decision and restoration pass-2 re-
  decision). Under the ENC_MR reduced_tx_set = 1 inter set the TX_32X32 TUs
  (depth 1; 64x64 blocks are capped at inter TX-depth class 1) evaluate
  DCT_DCT and IDTX per TU under the TXT rate-cost threshold (txtRateCostTh =
  250), the 15% inter SATD early exit and the coefficient/distortion early-
  exit thresholds; the TX_64X64 depth-0 arm stays DCT_DCT.
  `InterDecisionInput::enableTxt` gates the search per call, so
  keyframes/intra, the pinned legacy 64x64 path, the 4:4:4/4:2:2 and HBD
  leaves and every other caller stay byte-identical. For inter blocks the
  chroma transform type follows the luma TU0 type (av1_get_tx_type; carried as
  blk.tx_type_uv) and the carried emission and recon chains use it; luma TUs
  emit their own tx-type symbol per coded TU. TDD: 3 new l6 tests (IDTX RD
  selection, SATD early exit, rate-cost threshold): RED 3 cases failing
  (transform_type 0 vs 9 etc.), GREEN 3 cases / 29 assertions; 3 new l19 tests
  (IDTX selection, DCT SATD control, restoration pass-2 carry): RED
  pass2TxTypeY/Uv 0 vs 9, GREEN 3 cases / 35 assertions; enableTxt=0 mutation
  fails the IDTX test on txTypeY/txTypeUv/fullDist/totalRate/chosenCost while
  the DCT control passes. Full l19 76/76 cases, 186,973 assertions; l17
  205/205, 167,885; l6 582/582, 1,499,137; l15 312/312, 31,611; CLI 79/79,
  958,191. Decoder validation: probe_p3_6d.py 12/12 cases (IDTX streams 113 ->
  74 B, frame-1 luma SSE 21,919 -> 976 = 15,616/16; restoration+IDTX 125 -> 88
  B; 4:4:4/flat/step-3 controls unchanged; FFmpeg/libdav1d and libaom-av1
  equal recon). 16 legacy probes ALL_OK (the 64x64 filtered P chain 3,199 ->
  2,426 B etc., both decoders == recon; the restoration pass-2 omission was
  found and fixed here). Proof-matrix part 3 (936 cases, 479.5 s) and part 4
  (1,392 cases, 724.3 s) re-run: 0 failures. Release CTest 25/25 in 262.15 s;
  Debug ASan CTest 25/25 in 1115.09 s; GATE unchanged; FATE PASS 32 / FAIL 0.
  Limits: TXT only on the 8-bit 4:2:0/mono low-delay P leaf (DCT_DCT/IDTX
  under reduced_tx_set = 1); keyframes/intra, legacy 64x64, 4:4:4/4:2:2 and
  HBD leaves stay DCT_DCT only; non-reduced tx sets, intra TXT, ssim/ac_bias
  and update_skip_ctx_dc_sign_ctx remain open.

- Multi-type transform search (TXT) on the 8-bit 4:4:4/4:2:2 low-delay P leaf
  (P3-6e) (2026-12-31): the P3-6d TXT search is extended to the real 8-bit
  4:4:4/4:2:2 low-delay P multi-tile leaf. The proxy decision keeps its DCT-
  only fold; the real-plane re-rank (evaluateLossy8 in inter_decision.cpp)
  evaluates DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the
  ENC_MR level-3 TXT controls (tx-type symbol rate gate 250, 15% inter SATD
  early exit, no non-DCT type with eob 0, strict RDCOST with the IDTX symbol
  rate in the non-skip rate; re-rank raw-SSE/lambda scaling), and the emitter
  encodeFrameInterZeroMvChromaQ transforms, quantizes, writes (per-TU tx-type
  symbol) and inverse-transforms each luma TU with
  searchedDecision->tx_type[ti]. Inter chroma follows the luma transform type
  at the chroma TU's origin (av1_get_tx_type): 4:4:4 TUs map 1:1 to luma
  TU0..TU3; the 4:2:2 chroma TU at (0,32) maps to luma TU2.
  InterRerankInput::txtSearch gates the search, InterRerankResult::candTxType
  carries the per-TU types into blk.tx_type[0..3]/blk.tx_type_uv, and
  restoration pass-2 (which reuses the pass-1 block for 4:4:4/4:2:2) emits the
  same types the drive filtered. TX depth 0, lossless qindex 0, skip=1,
  keyframes/intra, the legacy 64x64 path, the HBD leaves and the proxy
  decision stay DCT_DCT. TDD: 3 new l19 tests over 128x128 4:4:4 and 4:2:2
  (corner-TU0 IDTX, chroma-follows-luma mixed TU, DCT smooth-ramp control):
  compile RED then behavioral RED 3 cases / 88 assertions, 64 passed / 24
  failed; GREEN 3 cases / 88 assertions; full l19 79/79 cases, 187,061
  assertions (was 76/76, 186,973); rrIn.txtSearch=0 mutation fails both IDTX
  tests (1 passed / 2 failed, 68/88) while the control passes; the emitter
  chroma-mapping mutation fails exactly the three mixed-TU decoder-probe
  streams. Decoder validation: probe_p3_6e.py 14/14 cases (4:4:4 and 4:2:2
  corner-TU0 IDTX 57 -> 74 B, frame-1 luma SSE 230,400 -> 556; mixed-TU 57 ->
  106 B; stride-3 57 -> 89 B; restoration+deblock+CDEF 66 -> 87 B / 126 B;
  ramp/flat/noise controls unchanged; FFmpeg/libdav1d and libaom-av1 equal
  recon). 16 legacy probes ALL_OK; probe_ldp_gm_444.py 30, probe_ldp_gm.py 22,
  probe_ldp_gm_rest.py 5, probe_ldp_gm_hbd.py 42 ALL_OK; probe_p3_6d.py 12/12
  after its superseded imp_444_128 control was updated. Proof-matrix part 3
  (936 cases, 497.3 s) and part 4 (1,392 cases, 744.6 s) re-run: 0 failures.
  Release CTest 25/25 in 261.09 s; Debug ASan CTest 25/25 in 1134.13 s; GATE
  unchanged; FATE PASS 32 / FAIL 0. Limits: TXT on the 8-bit 4:2:0/mono and
  4:4:4/4:2:2 low-delay P leaves (DCT_DCT/IDTX under reduced_tx_set = 1);
  keyframes/intra, legacy 64x64 and HBD leaves stay DCT_DCT only; non-reduced
  tx sets, intra TXT, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain
  open.

- Multi-type transform search (TXT) on the HBD (10/12-bit) 4:2:0/mono low-
  delay P leaf (P3-6f) (2026-12-31): the P3-6e TXT search is extended to the
  HBD 4:2:0/mono low-delay P multi-tile leaf. The 8-bit downshifted proxy
  decision keeps its DCT-only fold; the HBD real-plane re-rank
  (evaluateHbdLossy in inter_decision.cpp) evaluates DCT_DCT and IDTX for each
  lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls (tx-
  type symbol rate gate 250, 15% inter SATD early exit, no non-DCT type with
  eob 0, strict RDCOST with the IDTX symbol rate in the non-skip rate; HBD
  transform chain highbdFwdTxfmHb / quantizeFpHb / invTxfm2dAddHb32x32, raw
  HBD reconstruction SSE with fullLambdaHbd), and encodeHbd10InterLeaf
  transforms, quantizes, writes (per-TU tx-type symbol) and inverse-transforms
  each luma TU with blk.tx_type[ti] and the single 4:2:0 chroma TU with
  blk.tx_type_uv (chroma follows luma TU0; mono has no chroma).
  InterHbdRerankInput::txtSearch gates the search (only the HBD 4:2:0/mono
  leaf sets it), InterHbdRerankResult::candHbdTxType carries the per-TU types
  into blk.tx_type[0..3]/blk.tx_type_uv, and restoration pass-2 (reusing the
  pass-1 block) emits the same types the drive filtered. TX depth 0, lossless
  qindex 0, skip=1, keyframes/intra, the legacy 64x64 path, the HBD
  4:4:4/4:2:2 leaves (re-rank and encodeFrameInterZeroMvChromaHbd10Q) and the
  proxy decision stay DCT_DCT. TDD: 2 new l19 tests over 128x128 (10/12-bit
  4:2:0 + 10-bit mono corner-TU0 IDTX; 10-bit 4:2:0/mono smooth-ramp DCT
  control): RED 2 cases / 72 assertions, 62 passed / 10 failed; GREEN 2 cases
  / 72 assertions; full l19 81/81 cases, 187,133 assertions (was 79/79,
  187,061); hrIn.txtSearch=0 mutation fails the corner test (1 passed / 1
  failed, 62/72) while the ramp control passes; the HBD chroma-always-DCT
  emission mutation fails exactly the two chroma-residual decoder-probe
  streams. Decoder validation: probe_p3_6f.py 15/15 cases (10-bit 4:2:0 corner
  161 -> 75 B, frame-1 luma SSE 134,433 -> 4,201; 12-bit 161 -> 75 B, SSE
  2,146,145 -> 57,516; 10-bit mono 160 -> 74 B; 4:2:0 with chroma residual 58
  -> 107 B; stride-3 58 -> 90 B; ramp/flat/noise and HBD 4:4:4/4:2:2 controls
  unchanged; restoration+deblock+CDEF 67 -> 127 B / 167 -> 80 B / 174 -> 88 B;
  FFmpeg/libdav1d and libaom-av1 equal recon). 16 legacy probes ALL_OK;
  probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22,
  probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (936 cases, 525.6 s) and
  part 4 (1,392 cases, 745.2 s) re-run: 0 failures. Release CTest 25/25 in
  277.50 s; Debug ASan CTest 25/25 in 1158.30 s; GATE unchanged; FATE PASS 32
  / FAIL 0. Limits: TXT on the 8-bit 4:2:0/mono, 8-bit 4:4:4/4:2:2 and HBD
  4:2:0/mono low-delay P leaves (DCT_DCT/IDTX under reduced_tx_set = 1); HBD
  4:4:4/4:2:2 leaves, keyframes/intra and legacy 64x64 stay DCT_DCT only; non-
  reduced tx sets, intra TXT, ssim/ac_bias and update_skip_ctx_dc_sign_ctx
  remain open.

- Multi-type transform search (TXT) on the HBD (10/12-bit) 4:4:4/4:2:2 low-
  delay P leaf (P3-6g) (2026-12-31): the P3-6f HBD TXT search is extended to
  the HBD 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit downshifted proxy
  decision keeps its DCT-only fold; the HBD real-plane re-rank
  (evaluateHbdLossy in inter_decision.cpp, shared with P3-6f) evaluates
  DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR
  level-3 TXT controls (tx-type symbol rate gate 250, 15% inter SATD early
  exit, no non-DCT type with eob 0, strict RDCOST with the IDTX symbol rate in
  the non-skip rate; HBD transform chain highbdFwdTxfmHb / quantizeFpHb /
  invTxfm2dAddHb32x32, raw HBD reconstruction SSE with fullLambdaHbd), and
  encodeFrameInterZeroMvChromaHbd10Q transforms, quantizes, writes (per-TU tx-
  type symbol) and inverse-transforms each depth-1 luma TU with
  searchedDecision->tx_type[ti] and each chroma TU with the luma type at its
  origin (av1_get_tx_type: 4:4:4 TUs 1:1 to luma TU0..TU3; 4:2:2 chroma TU0 ->
  luma TU0 and chroma TU1 (0,32) -> luma TU2). hrIn.txtSearch = 1 is set on
  the HBD 4:4:4/4:2:2 re-rank; InterHbdRerankResult::candHbdTxType is carried
  into blk.tx_type[0..3]/blk.tx_type_uv and tile-0 reports txTypeY/txTypeUv
  plus txTypeYTu[4]/txTypeUvTu[4]; restoration pass-2 (reusing the pass-1
  block) emits the same types the drive filtered. TX depth 0, lossless qindex
  0, skip=1, keyframes/intra, the legacy 64x64 path, the proxy decision and
  the HBD 4:2:0/mono leaf stay as before. TDD: 3 new l19 tests over 128x128
  (10/12-bit 4:4:4 + 10-bit 4:2:2 corner-TU0 IDTX; 4:4:4/4:2:2 chroma-follows-
  luma mapping; smooth-ramp DCT control): RED 3 cases / 111 assertions, 87
  passed / 24 failed; GREEN 3 cases / 111 assertions; full l19 84/84 cases,
  187,244 assertions (was 81/81, 187,133); hrIn.txtSearch=0 mutation fails the
  corner and mapping tests (1 passed / 2 failed, 87/111) while the ramp
  control passes; the HBD 4:4:4/4:2:2 chroma-always-DCT emission mutation
  fails exactly the 7 chroma-residual decoder-probe streams. Decoder
  validation: probe_p3_6g.py 20/20 cases (10-bit 4:4:4 corner 57 -> 74 B,
  frame-1 luma SSE 3,686,400 -> 4,201; 12-bit 4:4:4 161 -> 75 B, SSE 2,146,145
  -> 57,516; 10-bit 4:2:2 58 -> 75 B; 12-bit 4:2:2 161 -> 75 B; luma+chroma
  TU0 57 -> 107 B / 58 -> 108 B; chroma mapping 57 -> 106 B / 58 -> 107 B;
  stride-3 57 -> 89 B / 58 -> 90 B; ramp/flat/noise and 4:2:0/mono controls
  unchanged; restoration+deblock+CDEF 66 -> 127 B / 67 -> 128 B;
  FFmpeg/libdav1d and libaom-av1 equal recon). 16 legacy probes ALL_OK;
  probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22,
  probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (936 cases, 482.4 s) and
  part 4 (1,392 cases, 720.1 s) re-run: 0 failures. Release CTest 25/25 in
  264.14 s; Debug ASan CTest 25/25 in 1123.98 s; GATE unchanged; FATE PASS 32
  / FAIL 0. Limits: TXT on the 8-bit 4:2:0/mono, 8-bit 4:4:4/4:2:2 and HBD
  4:2:0/mono and 4:4:4/4:2:2 low-delay P leaves (DCT_DCT/IDTX under
  reduced_tx_set = 1); keyframes/intra and legacy 64x64 stay DCT_DCT only;
  non-reduced tx sets, intra TXT, ssim/ac_bias and update_skip_ctx_dc_sign_ctx
  remain open.

- Intra multi-type transform search (TXT) on the 8-bit keyframe 16x16/8x8
  lossy luma leaves (P3-7a) (2026-12-31): encodeKeyframeGridLeaf16 (TX_16X16)
  and encodeKeyframeGridLeaf8 (TX_8X8) now call chooseIntraLumaTxt<B> instead
  of fixed DCT_DCT. The search follows the reference tx_type_search for
  reduced_tx_set = 1, is_inter = 0 and allintra ENC_MR txt_level = 2: the
  DTT4_IDTX set {DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX} in reference
  group order, rate gate 250 against dct_dct_cost, fixed 20% intra SATD early
  exit (satd_th_q_weight = 1, qp scaling off at ENC_MR), rejection of a non-
  DCT type with eob 0, the early distortion prune and strict RDCOST. MD stage
  3 has spatial SSE on for all-intra, so distortion is the TU reconstruction
  SSE << 4; the rate is txbEstimateCoeffBits over the frame-start default
  keyframe tables (buildDefaultInterRateTables; mds_fast_coeff_est_level = 1,
  subres step 0) and includes the tx-type estimate; the pre-transform gate
  uses transformTypeRateEstimation; the full lambda is rdliteLambda (29,748 at
  qindex 100). The reference TX_8X8 reduced DTT4_IDTX rate row is unpopulated
  (0), so its tx-type estimate is 0 as in the reference. The chosen type
  drives writeBlockCoeffs (luma tx-type symbol), the inverse transform and the
  reconstruction. KeyframeGridCtx carries txtTables/txtLambda and
  initKeyframeTxt runs in both encodeFrameKeyframeGridQ and
  encodeFrameKeyframeTilesQ. Keyframe chroma stays DCT_DCT; 64x64 leaves,
  lossless qindex 0, HBD keyframe leaves, the low-delay P leaves and the
  legacy 64x64 path are unchanged. TDD: 4 new l6 tests in
  test_p4_3_keyframe_grid.cpp (128x96 4:2:0 leaf16 and 72x72 mono leaf8
  corner-impulse IDTX plus smooth-cosine DCT controls): RED 4 cases / 880
  assertions, 2 passed / 2 failed, 878 passed / 2 failed assertions (the two
  corner-impulse tests: `types[2]` 0 vs 9 at leaf16 and `types[1]` 0 vs 9 at
  leaf8; both smooth controls passed); GREEN 4 cases / 880 assertions; full l6
  586/586 cases, 1,500,371 assertions (was 582/582, 1,499,137); all-DCT
  candidate mutation fails exactly the two impulse tests (2 passed / 2 failed,
  878/880). Decoder validation probe_p3_7a.py 19/19 (128x96 leaf16 C420 102 ->
  74 B, SSE 4,071 -> 16; C444 101 -> 72 B; C422 100 -> 72 B; Cmono 95 -> 66 B;
  72x72 leaf8 C420 91 -> 76 B, SSE 1,116 -> 16; C444 89 -> 74 B; C422 89 -> 74
  B; Cmono 83 -> 69 B; 2x1 tile 114 -> 86 B / 113 -> 85 B; full filters 114 ->
  87 B; smooth, 128x128 and HBD controls unchanged; FFmpeg/libdav1d and
  libaom-av1 equal recon). 16 legacy probes ALL_OK; probe_ldp_gm_hbd.py 42,
  probe_ldp_gm_444.py 30, probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK.
  Proof-matrix part 3 (936 cases, 509.1 s) and part 4 (1,392 cases, 761.0 s)
  re-run: 0 failures. Release CTest 25/25 in 279.32 s; Debug ASan CTest 25/25
  in 1156.79 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: intra TXT on
  the 8-bit keyframe 16x16/8x8 lossy luma leaves (DTT4_IDTX under
  reduced_tx_set = 1); keyframe 64x64 leaves, HBD keyframe leaves, keyframe
  chroma and legacy 64x64 stay DCT_DCT only; non-reduced tx sets, keyframe
  intra mode search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra multi-type transform search (TXT) on the HBD (10/12-bit) keyframe
  16x16/8x8 luma leaves (P3-7b) (2026-12-31): the P3-7a intra TXT search is
  extended to the HBD keyframe grid walk. encodeFrameKeyframeGridHbd10Q builds
  the frame-start default keyframe rate tables and the HBD keyframe full
  lambda once (keyframeHbdLambda: reference full_lambda_md[1] = 10-bit
  KEY_FRAME RD multiplier x16; lambda_weight 0, lambda_scale_factor[KF] 128,
  temporal layer 0), and its leaf16 (TX_16X16) and leaf8 (TX_8X8) lossy luma
  paths call chooseIntraLumaTxtHb<16/8> instead of fixed DCT_DCT. The search
  follows the P3-7a controls (allintra ENC_MR txt_level 2, DTT4_IDTX set
  {DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX} in reference group order,
  rate gate 250, fixed 20% intra SATD early exit, non-DCT eob 0 rejected,
  early distortion prune, strict RDCOST) on the HBD chain: highbdFwdTxfmHb
  with the chosen type (TxfmParamHb TX_16X16/TX_8X8, bd, isHbd 1),
  quantizeFpHb (log scale 0), invTxfm2dAddHb and HBD reconstruction SSE << 4;
  the rate is txbEstimateCoeffBits over the same default keyframe tables and
  the pre-transform gate uses transformTypeRateEstimation; the reference
  TX_8X8 reduced DTT4_IDTX rate row is 0. The chosen type drives the luma
  writeBlockCoeffs tx-type symbol, the inverse HBD transform and the
  reconstruction. Keyframe chroma stays DCT_DCT; 64x64 leaves (HBD included),
  lossless q0, the 8-bit keyframe leaves, the low-delay P leaves and the
  legacy 64x64 path are unchanged. TDD: 4 new l6 tests in test_p4_10_hbd.cpp
  (16x16 4:2:0 and 8x8 mono corner-impulse IDTX plus smooth-cosine DCT
  controls; compact partition/luma-tx-type/chroma read-back with CDF
  equality): RED 4 cases / 66 assertions, 2 passed / 2 failed, 64 passed / 2
  failed assertions (the two corner-impulse tests fail on tx type 0 vs 9; both
  smooth controls pass); GREEN 4 cases / 66 assertions; full l6 590/590 cases,
  1,500,437 assertions (was 586/586, 1,500,371); all-DCT HBD candidate
  mutation fails exactly the two impulse tests (2 passed / 2 failed, 64/66).
  Decoder validation probe_p3_7b.py 26/26 (128x96 leaf16 C420p10 102 -> 74 B,
  SSE 66,293 -> 361; C420p12 102 -> 74 B, SSE 1,011,742 -> 6,889; C444p10 101
  -> 72 B; C444p12 103 -> 74 B; C422p10 102 -> 74 B; C422p12 102 -> 74 B;
  Cmono10 95 -> 66 B; Cmono12 95 -> 66 B; 72x72 leaf8 C420p10 92 -> 76 B, SSE
  19,275 -> 361; C420p12 92 -> 76 B, SSE 296,102 -> 7,056; C444p10 90 -> 74 B;
  C444p12 92 -> 76 B; C422p10 92 -> 76 B; C422p12 92 -> 76 B; Cmono10 84 -> 69
  B; Cmono12 84 -> 69 B; 2x1 tile C420p10 114 -> 86 B / C444p12 115 -> 87 B;
  full filters C420p10 116 -> 87 B / C444p12 116 -> 88 B; smooth, 128x128 and
  8-bit controls unchanged; FFmpeg/libdav1d and libaom-av1 equal recon). No
  committed artifact changed; conformance matrix PASS 72 / FAIL 0 / SKIP 0. 16
  legacy probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30,
  probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (936
  cases, 522.4 s) and part 4 (1,392 cases, 775.4 s) re-run: 0 failures.
  Release CTest 25/25 in 286.19 s; Debug ASan CTest 25/25 in 1160.61 s; GATE
  unchanged; FATE PASS 32 / FAIL 0. Limits: intra TXT on the 8-bit and HBD
  (10/12-bit) keyframe 16x16/8x8 lossy luma leaves (DTT4_IDTX under
  reduced_tx_set = 1); keyframe 64x64 leaves (HBD included), keyframe chroma
  and legacy 64x64 stay DCT_DCT only; non-reduced tx sets, keyframe intra mode
  search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the 8-bit keyframe 8x8 lossy leaves (P3-8a)
  (2026-12-31): encodeKeyframeGridLeaf8 now calls chooseIntraLumaMode8 instead
  of fixed DC_PRED. It evaluates the 13 intra luma modes with the 7 angle
  deltas -3..+3 for the directional modes (V_PRED..D67_PRED, BLOCK_8X8), each
  candidate predicting from the reconstructed neighbours and their decided
  modes (intra::NeighborContext above/left), running the P3-7a TXT search with
  lumaMode = candidate (tx-type rate row and symbol CDF follow the mode), and
  scoring the reference-shaped luma RD cost: mode symbol
  (me.yModeFacBits[topCtx][leftCtx][mode]) + angle-delta symbol
  (me.angleDeltaFacBits[mode - V_PRED][delta + 3]) + filter-intra flag
  estimate for DC (filterIntraCost8 from the default
  filter_intra_cdfs[BLOCK_8X8]) + coefficient/tx-type bits over reconstruction
  SSE << 4 with the keyframe lambda; ties keep the first candidate. The chosen
  mode/angle drive writeKfLumaMode, the predictor and reconstruction, the luma
  writeBlockCoeffs intra_dir, the UV mode CDF row (writeUvMode with the luma
  mode) and the filter-intra flag (only when allowed for the mode), and update
  per-mi modeAbove/modeLeft contexts (KeyframeGridCtx; reset per tile).
  leaf64/leaf16 read the actual neighbour modes for their predictor context
  and getKfYModeCtx but keep DC_PRED; chroma stays UV_DC_PRED. Only geometries
  with 8x8 leaves (dimension residues 8/24 mod 64) change; no committed
  artifact has 8x8 leaves; HBD keyframe leaves stay DC_PRED. TDD: 2 new l6
  tests in test_p4_3_keyframe_grid.cpp (72x72 mono V-copy/H-copy patterns at
  leaf 17, neighbour contrast making PAETH/DC wrong; read-back extended for
  mode/angle, mode contexts, mode-indexed UV CDF row and conditional filter-
  intra flag): RED 2 cases, 244 assertions, 240 passed / 4 failed - modes 0 vs
  V_PRED (1) and angle 0 vs 3, modes 0 vs H_PRED (2) and angle 0 vs 3; the
  leaf 0 DC checks pass; GREEN 2 cases / 212 assertions; full l6 592/592
  cases, 1,500,318 assertions (was 590/590, 1,500,437); DC-only mode-loop
  mutation fails exactly the two tests (0 passed / 2 failed, 240/244). Decoder
  validation probe_p3_8a.py 12/12 (72x72 V/H patterns Cmono 98 -> 83 B, C420
  106 -> 92 B, C444/C422 104 -> 90 B, recon unchanged; 72x72 C420 cosine 78 B
  changed mode same recon; 128x96 leaf16, 128x128 and HBD 72x72 leaf8 controls
  unchanged; FFmpeg/libdav1d and libaom-av1 equal recon). No committed
  artifact changed; conformance matrix PASS 72 / FAIL 0 / SKIP 0. 16 legacy
  probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30,
  probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (936
  cases, 525.9 s) and part 4 (1,392 cases, 788.7 s) re-run: 0 failures.
  Release CTest 25/25 in 278.01 s; Debug ASan CTest 25/25 in 1180.65 s; GATE
  unchanged; FATE PASS 32 / FAIL 0. Limits: mode search only on the 8-bit
  keyframe 8x8 lossy leaves; keyframe 16x16/64x64 leaves and HBD keyframe
  leaves stay DC_PRED; non-reduced tx sets, the remaining keyframe intra mode
  search, filter-intra/CFL search, ssim/ac_bias and
  update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the 8-bit keyframe 16x16 lossy leaves (P3-8b) (2026-12-31): encodeKeyframeGridLeaf16 now calls chooseIntraLumaMode<16> (the P3-8a search templated over B with IntraModeChoice<B>) instead of fixed DC_PRED. It evaluates the 13 intra luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED, BLOCK_16X16); each candidate predicts from the reconstructed above/left edges, aboveLeft and the decided neighbour modes (intra::NeighborContext), runs the P3-7a TXT search via chooseIntraLumaTxt<16> with lumaMode = candidate, and is scored with RDCOST(keyframe lambda, me.yModeFacBits[topCtx][leftCtx][mode] + me.angleDeltaFacBits[mode - V_PRED][delta + 3] + filterIntraCost16 (DC only, from default filter_intra_cdfs[BLOCK_16X16]) + coefficient/tx-type bits, reconstruction SSE << 4); ties keep the first candidate. The chosen mode/angle drive writeKfLumaMode(BLOCK_16X16), the predictor and reconstruction, the luma writeBlockCoeffs intra_dir, the UV mode CDF row (writeUvMode with the luma mode) and the filter-intra flag (only when allowed for the mode), and update per-mi modeAbove/modeLeft over the leaf's 4x4 mi span. Directional predictors now use the reference above-right and below-left reference pixels: keyframeGridTopRightPx and keyframeGridBottomLeftPx mirror svt_aom_intra_has_top_right / svt_aom_intra_has_bottom_left (intra_prediction.c:705-761, 967-1035) for sb_size 64, PARTITION_NONE, one BxB transform, row_off = col_off = 0 with the has_tr/has_bl Z-order tables and tile-relative top/left; the 8x8 and 16x16 leaves gather the extra pixels into above[B..]/left[B..] and pass the counts to buildIntraPredictors (the P3-8a 8x8 directional candidates get the same fix; no committed artifact has 8x8 leaves). KeyframeGridCtx gains tileX1/tileY1 (single-tile W/H; multi-tile ce/re) and filterIntraCost16. Committed 16x16-leaf artifacts were re-baselined from the CLI grid fixture (the P3-8a CLI reproduces the prior bytes exactly): structural_keyframe_176x144.obu 7309 -> 7120 B, keyframe_176x144_recon.raw 38016 B changed, structural_keyframe_1280x720.obu 241198 -> 239449 B, keyframe_1280x720_recon.raw 1382400 B changed; other artifacts unchanged. TDD: 2 new l6 tests in test_p4_3_keyframe_grid.cpp (128x96 4:2:0 V-copy/H-copy at leaf 3 (16,64), neighbour contrast making PAETH/DC wrong; read-back oracle accepts a searched mode on 16x16 leaves and updates above/left mode contexts over 4x4 mi): RED 2 cases failed, 4 failed assertions - modes[3] 0 vs V_PRED (1), angles[3] 0 vs 3, modes[3] 0 vs H_PRED (2), angles[3] 0 vs 3 (doctest filter run: 8 cases, 469 assertions, 465 passed / 4 failed); GREEN same filter run: 8 cases, 451 assertions passed; full l6 594/594 cases, 1,500,186 assertions (was 592/592, 1,500,318; +2 cases); DC-only mode-loop mutation fails exactly the two tests (4 of 469 assertions). A first probe run showed grid176x144 luma mismatches vs both decoders (2,610 bytes in the bottom 16x16 leaf row, chroma clean); with the edge availability fixed the probe is 17/17 PROBE_OK. Decoder validation probe_p3_8b.py 17/17 (old = P3-8a CLI, new = P3-8b CLI; FFmpeg/libdav1d and libaom-av1 equal recon): 128x96 V/H patterns Cmono 87 -> 83 / 195 -> 191 B, C420 95 -> 92 / 203 -> 200 B, C444/C422 93/201 -> 90/198 B; 176x144 two-frame grid 14656 -> 14271 B, last-frame luma SSE 5,426,240 -> 5,425,680; 128x96 leaf16 impulse/cosine controls byte-identical (74/77 B, full filters 87 B, 2x1 tiles 86 B); 72x72 8x8 mode patterns (92/83 B), 128x128 (50/48 B) and HBD leaf8/leaf16 (76/74 B) controls byte-identical to P3-8a. Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc refreshed); 16 legacy probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (9 blocks, 936 cases, 525.4 s) and part 4 (7 blocks, 1,392 cases, 780.6 s) re-run: 0 failures. Release CTest 25/25 in 285.07 s; Debug ASan CTest 25/25 in 1202.61 s; GATE unchanged; FATE PASS 32 / FAIL 0; av1_cli_tests 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611). Limits: mode search only on the 8-bit keyframe 16x16 and 8x8 lossy leaves; keyframe 64x64 leaves, HBD keyframe leaves and keyframe chroma stay DC_PRED; non-reduced tx sets, the remaining keyframe intra mode search, filter-intra/CFL search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the HBD (10/12-bit) keyframe 8x8 lossy leaves (P3-8c) (2026-12-31): encodeFrameKeyframeGridHbd10Q's leaf8 now calls chooseIntraLumaModeHb<8> instead of fixed DC_PRED. The 13 intra luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED, BLOCK_8X8); each candidate predicts with intra::buildIntraPredictorsHigh from the reconstructed above/left edges, aboveLeft and the decided neighbour modes (reference above-right/bottom-left counts from keyframeGridTopRightPx/keyframeGridBottomLeftPx at single-tile bounds), runs chooseIntraLumaTxtHb<8> with lumaMode = candidate (the helper gains optional lumaMode/coeffBitsOut/sseOut; leaf16/leaf64 keep the DC default), and is scored with RDCOST(HBD keyframe full lambda, me.yModeFacBits[topCtx][leftCtx][mode] + me.angleDeltaFacBits[mode - V_PRED][delta + 3] + filterIntraCost8 (DC only, default filter_intra_cdfs[BLOCK_8X8]) + coefficient/tx-type bits, reconstruction SSE << 4); ties keep the first candidate. The chosen mode/angle drive writeKfLumaMode(BLOCK_8X8), the HBD predictor and reconstruction (invTxfm2dAddHb), the luma writeBlockCoeffs intra_dir, the UV mode CDF row (writeUvMode with the luma mode) and the filter-intra flag (only when allowed), and update per-mi modeAbove/modeLeft over the 2x2 mi span. modeAbove/modeLeft are reset at frame start; HBD leaf64 and leaf16 read the actual neighbour modes for getKfYModeCtx and their predictor context and record DC_PRED. No committed artifact has HBD 8x8 leaves: committed artifacts and the conformance matrix doc are unchanged. TDD: 2 new l6 tests in test_p4_10_hbd.cpp (72x72 10-bit mono V-copy/H-copy at leaf 17 (64,64), values 720/240/512, aboveLeft 720) with the new full-tile oracle readHbdModeTile72Mono (all 18 leaves, modes/angles, contexts, filter-intra flag, coeffs with decoded mode, CDF equality); the two P3-7b full-frame 8x8 TXT tests moved onto the same 72x72 oracle because a no-neighbour full-frame 8x8 leaf now legitimately prefers SMOOTH_PRED over DC+filter-intra flag (TXT expectations IDTX/DCT_DCT unchanged): RED 2 cases, 162 assertions, 158 passed / 4 failed - modes[17] 0 vs V_PRED (1) and angle 0 vs 3, modes[17] 0 vs H_PRED (2) and angle 0 vs 3; GREEN *P3-7b*,*P3-8c* 6 cases / 290 assertions, full l6 596/596 cases, 1,500,410 assertions (was 594/594, 1,500,186; +2 cases); HBD-only mode-loop mutation fails exactly the two P3-8c tests (4 of 162 assertions). Decoder validation probe_p3_8c.py 14/14 (old = P3-8b CLI, new = P3-8c CLI; FFmpeg/libdav1d and libaom-av1 equal recon): HBD 72x72 V/H patterns C420p10 106 -> 92 B (last-frame luma SSE 1,472 -> 1,152), Cmono10 98 -> 83 B (SSE 1,472 -> 1,152); HBD 88x72 two-frame grid 1,328 -> 1,284 B (SSE 1,231,181 -> 1,212,903); HBD 72x72 impulse/cosine controls change mode with unchanged SSE (76 -> 77 B, 78 -> 78 B, full filters 89 B); HBD 128x96 leaf16 impulse/cosine 74/77 B, HBD 128x128 50 B, HBD 176x144 5,321 B and 8-bit 72x72/128x128 controls byte-identical to P3-8b. Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); 16 legacy probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (9 blocks, 936 cases, 515.5 s) and part 4 (7 blocks, 1,392 cases, 767.9 s) re-run: 0 failures. Release CTest 25/25 in 288.19 s; Debug ASan CTest 25/25 in 1201.99 s; GATE unchanged; FATE PASS 32 / FAIL 0; av1_cli_tests 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611). Limits: mode search only on the 8-bit keyframe 16x16/8x8 and HBD keyframe 8x8 lossy leaves; keyframe 64x64 leaves, HBD 16x16 leaves and keyframe chroma stay DC_PRED; non-reduced tx sets, the remaining keyframe intra mode search, filter-intra/CFL search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the HBD (10/12-bit) keyframe 16x16 lossy leaves (P3-8d) (2026-12-31): encodeFrameKeyframeGridHbd10Q's leaf16 now calls chooseIntraLumaModeHb<16> instead of fixed DC_PRED, reusing the P3-8c templated helper. The 13 intra luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED, BLOCK_16X16); each candidate predicts with intra::buildIntraPredictorsHigh from the reconstructed above/left edges, aboveLeft and the decided neighbour modes (reference above-right/bottom-left counts from keyframeGridTopRightPx/keyframeGridBottomLeftPx at single-tile bounds), runs chooseIntraLumaTxtHb<16> with lumaMode = candidate, and is scored with RDCOST(HBD keyframe full lambda, me.yModeFacBits[topCtx][leftCtx][mode] + me.angleDeltaFacBits[mode - V_PRED][delta + 3] + filterIntraCost16 (DC only, default filter_intra_cdfs[BLOCK_16X16]) + coefficient/tx-type bits, reconstruction SSE << 4); ties keep the first candidate. The chosen mode/angle drive writeKfLumaMode(BLOCK_16X16), the HBD predictor and reconstruction (invTxfm2dAddHb, TX_16X16), the luma writeBlockCoeffs intra_dir, the UV mode CDF row (writeUvMode with cflAllowed = 1 and the chosen luma mode) and the conditional filter-intra flag (only when allowed), and update per-mi modeAbove/modeLeft over the 4x4 mi span. The q0/no-TXT-tables path keeps the DC predictor + DCT_DCT fallback. No committed artifact has HBD 16x16 leaves (the only committed HBD artifact is the 128x128 64x64-leaf keyframe): committed artifacts and the conformance matrix doc are unchanged. TDD: 2 new l6 tests in test_p4_10_hbd.cpp (80x80 10-bit mono V-copy/H-copy at leaf 9, the 16x16 leaf at (64,64); 16x16 blocks at (64,48) and (48,64) carry the neighbour strips; values 720/240/512, aboveLeft 720) with the full-tile oracle readHbdModeTileMono generalized from the P3-8c 72x72 oracle (r.W x r.H forced tree, expected leaf count, per-tile mi dims W/4 x H/4; 80x80 = 10 leaves). The P3-7b 16x16 4:2:0 TXT tests still pass unchanged (at no neighbours and flat 512 left/top edges the 16x16 search still selects DC for the impulse and cosine residuals, keeping IDTX / DCT_DCT and the fixed-DC read-back oracle): RED 2 cases, 96 assertions, 92 passed / 4 failed - modes[9] 0 vs V_PRED (1) and angle 0 vs 3, modes[9] 0 vs H_PRED (2) and angle 0 vs 3; GREEN *P3-7b*,*P3-8c*,*P3-8d* 8 cases / 374 assertions, full l6 598/598 cases, 1,500,494 assertions (was 596/596, 1,500,410; +2 cases); HBD mode-loop DC mutation fails exactly the four mode-search tests (P3-8c + P3-8d; 8 failed of 451 assertions, P3-7b still green). Decoder validation probe_p3_8d.py 19/19 (old = P3-8c CLI, new = P3-8d CLI; FFmpeg/libdav1d and libaom-av1 equal recon): HBD 80x80 16x16-leaf V/H patterns C420p10 88 -> 79 B (last-frame luma SSE 3,840 -> 2,560), Cmono10 82 -> 72 B, C444p10 86 -> 78 B, C422p10 88 -> 80 B (same SSE 3,840 -> 2,560); HBD grids 80x80 1,425 -> 1,290 B (SSE 1,275,079 -> 1,180,702), 128x96 2,713 -> 2,468 B (SSE 2,739,437 -> 2,548,026), 176x144 5,321 -> 5,144 B (SSE 6,844,158 -> 6,770,142), 88x72 1,284 -> 1,208 B (SSE 1,212,903 -> 1,156,248; the x=64..80 column is 16x16 leaves and its x=80..88 column 8x8 leaves); HBD 128x128 50 B, HBD 64x64 44 B, HBD 72x72 8x8 mode V/H 92/83 B, HBD 72x72 8x8 grid 1,031 B, HBD 128x96 16x16 impulse/cosine 74/77 B and 8-bit 72x72/128x128 controls 92/50 B all byte-identical to P3-8c. Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); 16 legacy probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (9 blocks, 936 cases, 514.2 s) and part 4 (7 blocks, 1,392 cases, 767.7 s) re-run: 0 failures. Release CTest 25/25 in 288.02 s; Debug ASan CTest 25/25 in 1218.68 s; GATE unchanged; FATE PASS 32 / FAIL 0; av1_cli_tests 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611). Limits: mode search only on the 8-bit keyframe 16x16/8x8 and HBD keyframe 16x16/8x8 lossy leaves; keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED) and lossless leaves stay DC_PRED; non-reduced tx sets, the remaining keyframe intra mode search (8-bit and HBD 64x64 leaves), filter-intra/CFL search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the HBD (10/12-bit) keyframe 64x64 lossy leaves (P3-8e) (2026-12-31): encodeFrameKeyframeGridHbd10Q's lossy leaf64 now calls chooseIntraLumaModeHb64 instead of fixed DC_PRED, through the new IntraModeChoiceHb64. At BLOCK_64X64 the luma transform is the single TX_64X64 DCT_DCT: the extended tx set is DCTONLY, so there is no tx-type symbol and no TXT search (chooseIntraLumaTxtHb is 8x8/16x16 only), filter-intra is not allowed (filter_intra_allowed_bsize <= 32x32) so no flag and no filter-intra cost, and bottom-left reference pixels are never available at sb 64. Above-right reference pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile (svt_aom_intra_has_top_right at sb 64: row_off 0, blk_row_in_sb 0 -> have_top && right_available). The 13 intra luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED) are scored as follows: the HBD predictor is built with intra::buildIntraPredictorsHigh from the reconstructed above/left edges (above[0..vw + topRightPx), left[0..vh)), aboveLeft and the decided neighbour modes; partial-edge leaves (vw/vh 33..63) pass nTop = hasTop ? vw : 0, nLeft = hasLeft ? vh : 0 and topRight = 0; the visible-region residual is transformed by highbdFwdTxfmHb TX_64X64 DCT_DCT, the top-left 32x32 of the 64x64 coefficients is compacted in raster order into coeffTok[1024], quantized by quantizeFpHb(scan32, logScale 2) and reconstructed (dq expanded back to 64x64, invTxfm2dAddHb64x64) for the reconstruction SSE over the visible region (pred-vs-source when eob == 0). Coefficient bits come from l16_rdo::txbEstimateCoeffBits with a TxbEstimateCtx matching the P3-8c/P3-8d TXT context (me, mdsSubresStep = 0, mdsFastCoeffEstLevel = 1, lumaMode = candidate, filterIntraMode = 5, isInter = false, reducedTxSet = true, TX_64X64, DCT_DCT, zero skip/DC contexts, fc = fcSyntax = nullptr); rate = me.yModeFacBits[topCtx][leftCtx][mode] + out.y + me.angleDeltaFacBits[mode - V_PRED][delta + 3] (the last term for directional modes only); cost = RDCOST(txtLambda, rate, sse << 4); ties keep the first candidate (strict <). The chosen mode/angle drive writeKfLumaMode(BLOCK_64X64), the 16x16 mi span of modeAbove/modeLeft, the HBD predictor and reconstruction, the luma writeBlockCoeffs intra_dir and the UV mode CDF row (writeUvMode with cflAllowed = 0 and UV_DC_PRED); the lossless leaf64 branch, the q0/no-TXT-tables fixed-DC fallback and chroma are unchanged. The single committed HBD artifact (128x128 4:2:0 10-bit q100, four 64x64 leaves) is re-baselined: structural_keyframe_10bit_128.obu 2,973 -> 2,898 B (sha CD76FB7DA5B7BF64CFD4D2F86143B974D620D494BE404E53C27191F91E89283D -> D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15), keyframe_10bit_128_recon.raw (49,152 B) sha 56A84FFBE89E7F8501A4CF9E6B81F8D4EAB4E4FD421E751672A1E605187A8B90 -> F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C; the P3-8d CLI reproduced the pre-change artifact byte-for-byte from the exact matrix fixture (hbd_128x128_10bit.y4m, 49,200 B, sha 38CD3FD61CAD2FAF87A3485EEC2F38778AB801A60C9B64D58CF76E1A1B5A1D4C). TDD: 2 new l6 tests in test_p4_10_hbd.cpp (128x128 10-bit mono V-copy/H-copy; leaf 0 (0,0) = 720; the 64x64 leaves above and left of the target at (64,0) and (0,64) carry the neighbour strips 720/240; target leaf 3 (64,64) = 720; aboveLeft (63,63) stays 720; values 720/240/512) with the existing full-tile oracle readHbdModeTileMono(r, 4). RED 2 cases, 38 assertions, 34 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angle 0 vs 3, modes[3] 0 vs H_PRED (2) and angle 0 vs 3; GREEN *P3-7b*,*P3-8c*,*P3-8d*,*P3-8e*,*P4-10* 15 cases / 212,464 assertions after the re-baseline, full l6 600/600 cases, 1,500,457 assertions (was 598/598, 1,500,494; +2 cases / +38 assertions, minus 75 tile-byte comparisons in the artifact test because the tile shrank 2,973 -> 2,898 B); forcing the 64x64 candidate loop to DC-only (mode <= DC_PRED in chooseIntraLumaModeHb64, mut_p3_8e_dc64_l6.log) fails 3 of 15 - the two P3-8e tests plus the artifact recon comparison - while P3-7b/8c/8d stay green (212,539 assertions, 11,694 failed). Decoder validation probe_p3_8e.py 24/24 (old = P3-8d CLI, new = P3-8e CLI; FFmpeg/libdav1d and libaom-av1 equal recon): HBD 128x128 64x64-leaf V/H patterns C420p10 59 -> 57 B, Cmono10 57 -> 55 B (V) / 57 -> 54 B (H), C444p10 57 -> 55 B, C422p10 59 -> 57 B, last-frame luma SSE 20,480 -> 16,384 for all; HBD grids 128x128 3,003 -> 2,867 B (SSE 4,537,619 -> 4,482,658), 128x64 1,512 -> 1,423 B (SSE 2,249,653 -> 2,212,062), 192x128 4,542 -> 4,285 B (SSE 6,957,381 -> 6,879,908), 176x144 5,144 -> 4,862 B (SSE 6,770,142 -> 6,643,324), 64x176 2,281 -> 2,302 B (SSE 3,194,660 -> 3,149,314), 128x96 2,468 -> 2,384 B (SSE 2,548,026 -> 2,519,758), 80x80 1,290 B (SSE 1,180,702 -> 1,175,700), 72x72 1,031 -> 1,034 B (SSE 1,116,104 -> 1,109,509); 12-bit 4:2:0 128x128 grid 8,658 -> 8,508 B (SSE 961,596,283 -> 958,100,106) and 12-bit 64x64-leaf V pattern 59 -> 61 B (SSE 1,904,640 -> 1,402,415); controls byte-identical: HBD 128x128 lossless (20,210 B), HBD 32x32 grid (151 B), HBD 128x128 flat+impulse (50 B) and cosine bump (55 B), HBD 72x72 8x8 V pattern (92 B), HBD 80x80 16x16 V pattern (79 B), 8-bit 72x72 mode (92 B) and 8-bit 128x128 (50 B). Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated: A-29/B-31/B-32 and the P4-10a note now 2,898 B / intra mode search walk); 16 legacy probes ALL_OK; probe_ldp_gm_hbd.py 42, probe_ldp_gm_444.py 30, probe_ldp_gm.py 22, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3 (9 blocks, 936 cases, 586.0 s) and part 4 (7 blocks, 1,392 cases, 873.8 s) re-run: 0 failures. Release CTest 25/25 in 300.79 s; Debug ASan CTest 25/25 in 1509.28 s; GATE unchanged; FATE PASS 32 / FAIL 0; av1_cli_tests 79/79 cases, 955,958 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611). Limits: mode search only on the 8-bit keyframe 16x16/8x8 and HBD keyframe 16x16/8x8/64x64 lossy leaves; 8-bit keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED), lossless leaves and the legacy 64x64 path stay DC_PRED/DCT_DCT; keyframe 64x64 leaves stay DCT_DCT only; non-reduced tx sets, the remaining 8-bit keyframe 64x64 mode search, filter-intra/CFL search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain open.

- Intra luma mode search on the 8-bit keyframe 64x64 lossy leaves (P3-8f) (2027-01-01): encodeKeyframeGridLeaf64's lossy branch now calls chooseIntraLumaMode64 instead of fixed DC_PRED, through the new IntraModeChoice64. At BLOCK_64X64 the luma transform is the single TX_64X64 DCT_DCT: the extended tx set is DCTONLY, so there is no tx-type symbol and no TXT search (chooseIntraLumaTxt is 8x8/16x16 only), filter-intra is not allowed (filter_intra_allowed_bsize <= 32x32) so no flag and no filter-intra cost, and bottom-left reference pixels are never available at sb 64. Above-right reference pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile: encodeKeyframeGridLeaf64 computes topRightPx = (hasTop && px + 64 < g.tileX1) ? min(64, g.tileX1 - (px + 64)) : 0 (nBottomLeft = 0). The 13 intra luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED) are scored as follows: the predictor is built by intra::buildIntraPredictors(pred, 64, mode, delta, 64, 64, aboveLeft, above, nTopPx, topRightPx, left, nLeftPx, 0, nctx, 0) from the reconstructed above/left edges (above[0..nTopPx + topRightPx], left[0..nLeftPx)), aboveLeft and the decided neighbour modes; the residual is formed over the visible vw x vh region only (vw = min(64, W - px), vh = min(64, H - py); partial 64x64 leaves occur in 176x168 (48x64, 64x40, 48x40) and 176x144 (48x64)), transformed by fwdTxfm2d64x64 TX_64X64 DCT_DCT, the top-left 32x32 of the 64x64 coefficients is compacted in raster order into cbTok[1024], quantized by quantizeFp64x64Token(cbTok, qt, lscan32, qc, dq, &eob) and reconstructed (dq expanded back to 64x64, invTxfm2dAdd64x64(dq64, blk, 64, DCT_DCT)) for the reconstruction SSE over the visible region (pred-vs-source over vw x vh when eob == 0). Coefficient bits come from l16_rdo::txbEstimateCoeffBits with a TxbEstimateCtx matching the P3-8a/P3-8b TXT context (me, mdsSubresStep = 0, mdsFastCoeffEstLevel = 1, levelsBuf, coeffContexts, lumaMode = candidate, filterIntraMode = 5, isInter = false, reducedTxSet = true, zero skip/DC contexts, allowUpdateCdf = 0, fc = fcSyntax = nullptr), bufs.yBuffer = (const uint8*)qc, tin.txSize = entropy::TX_64X64, tin.txType = 0, component luma; rate = me.yModeFacBits[topCtx][leftCtx][mode] + out.y + me.angleDeltaFacBits[mode - V_PRED][delta + 3] (the last term for directional modes only); cost = RDCOST(txtLambda, rate, sse << 4); ties keep the first candidate (strict <). The chosen mode/angle drive writeKfLumaMode(BLOCK_64X64), the 16x16 mi span of modeAbove/modeLeft (written after the choice), the predictor and reconstruction, the luma writeBlockCoeffs intra_dir and the UV mode CDF row (writeUvMode with cflAllowed = 0 and UV_DC_PRED); the lossless leaf64 branch (DC_PRED + lossless 4x4 WHT TUs), the q0/no-TXT-tables fixed-DC fallback (reuses the outer predictor buffer after memset) and chroma are unchanged. A partial-leaf determinism bug was caught and fixed before the final re-baseline: the first implementation scored the full 64x64 (residual and SSE loops over 64x64), so partial leaves read srcY out of frame and repeated runs of the 176x168 CLI stream produced different sizes (first observed 9986/9880/9661 B, then 9582/9590/9877/9591 B; old P3-8e CLI deterministic at 9594 B sha A18F4FC3...). Scoring only the visible vw x vh region made repeated runs byte-identical: 176x168 9488 B sha FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658, 176x144 7010 B, checked by 3 CLI runs per fixture and by the probe's 2-run determinism re-checks. Nine committed 8-bit OBU+recon pairs are re-baselined: structural_keyframe_grid_128x64.obu 2,153 -> 2,085 B sha 8D79C8BE... -> 1C67FFB14E7ED64F258CEE7F66FFB492687437CC1AC051DC51803D425A00783A, grid_128x128 4,269 -> 4,206 B sha 1B81F225... -> B94D1C6046DF20B0C0DA1EF705B2974C700612F15A0FB9DBA8CCD489D3789250, grid_192x128 6,443 -> 6,289 B sha 74D24583... -> A647A0E107458AC4969A5859A7F2128756CA071ED62535D297BCB927631B34B8, grid_176x168 9,594 -> 9,488 B sha A18F4FC3... -> FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658, grid_128x64_mono 785 -> 716 B sha 351578D4... -> 251C0367DECFD20EEAA87FB1492670E63E460E58F4E8E472060897ABE1F39654, keyframe_176x144 7,120 -> 7,010 B sha E2517E99... -> D851A7C6BAD56187D61F68B23413C0F63A47F03F433D487D961C3FA1715B6826, keyframe_1280x720 239,449 -> 230,706 B sha C77A983D... -> E11341B5E17CE59C5A58BE8BB131900D07200D94DE5C7D12A1B82BF73CAA693F, 128x128_tiles2 4,278 -> 4,289 B sha 50B51A9F... -> 1D554863CDD01B4980250DE936083D9268311B931D4AE168004E23EC1848CF11, 256x128_tiles4 8,643 -> 8,512 B sha FDE30FBB... -> E5BAED8B0753CED33FC0DC653650F476B0D8BFC3F62E82EDBE2D69D7E93B1D1A; each with its recon raw (keyframe_grid_128x64_recon.raw sha 3BC64106... -> A107F9698B0EE23938DBAD3C9219F7FAEF7E4EFE87A22A01F74CD07BA9292888, keyframe_grid_128x128_recon.raw C2837AB8... -> D993767678EE069089702480249086E6B787308E4C75443125D2243452220ECB, keyframe_grid_192x128_recon.raw A6D187BB... -> 65DB674326F31E9A9AA8DCB024B91EAE92B9AAE55CA8F47B6A68C78E22AF5A37, keyframe_grid_176x168_recon.raw 40101DC5... -> FA0E438ED29F4876718043F70EDD8348C2FD040693AC51BEB9889666E2F8B1B5, keyframe_grid_128x64_mono_recon.raw 6EFD3CB8... -> 9EDEBEF5A766CD5B7043CC51CDB915E7D0BFB108A4C6E9F7D070F26B8889D318, keyframe_176x144_recon.raw 5B5E33E6... -> EDA79FF2EC36E8B63B87AB5639D244CE6E63AC2D9D0E532907DA4D4BD29F4FC5, keyframe_1280x720_recon.raw 74209702... -> F3A81FA1558B5B8DAEF2F6FFA1A732D065FB9632D0DADF97F48401C251304CCB, keyframe_128x128_tiles2_recon.raw 292A46EF... -> EC8BC7055D4C8E0567A91FB4505219D93A9DAA6315A7717A7FC0833EF245C4AE, keyframe_256x128_tiles4_recon.raw 85B9A83A... -> B1B32A599FE18B58BE9DA0A96383C05539A22921C994067327E16C2B0D4096C5); the P3-8e CLI reproduced the pre-change OBU and recon raw byte-for-byte from the exact matrix fixtures for all 10 cases (the 64x64 F0 4-frame stream is unchanged: 658 B sha AD6A430A6AC5497D3D126BDF7D2D17008EF7407E603C796B61718CFE25668915, recon 24,576 B sha E80E464293A7F5D149DEDC9A996CD7FE86EAB0B66A9476A41CF20E8C32EA3A39). TDD: 2 new l6 tests in test_p4_3_keyframe_grid.cpp (128x128 8-bit mono; modeTile128(bool vertical): leaf 0 (0,0) = 180, V leaf 1 (64,0) = 180 and leaf 2 (0,64) = 60, H swaps them, target leaf 3 (64,64) = 180, aboveLeft (63,63) = 180), using the existing readBack oracle whose hardcoded b == 64 DC_PRED/angle-0 assertion was removed (64x64 read-back now records the decoded mode/angle and drives the per-mi contexts). RED 2 cases, 60 assertions, 56 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angle 0 vs 3, modes[3] 0 vs H_PRED (2) and angle 0 vs 3; GREEN *P3-8f*,*P4-3* 12 cases / 269,585 assertions, *P3-8* 26 cases / 2,950 assertions, full l6 602/602 cases, 1,499,118 assertions (was 600/600, 1,500,457: +2 cases; the two new tests add 60 assertions and the P3-8b H leaf-0 expectation gains one mode+angle check, while the read-back oracle no longer emits the two fixed DC_PRED/angle-0 checks per 64x64 leaf, -1,400 across the P4-3 and P3-8a/P3-8b read-backs). The existing P3-8b H test's leaf 0 (the top-left 64x64, whose own bottom row carries the stripe at cols 16..31) now expects V_PRED with raw angle 3 (was DC_PRED/0); P3-8a and the P3-8b V test are unchanged. Mutation: chooseIntraLumaMode64's candidate loop restricted to DC_PRED (mode <= DC_PRED, mut_p3_8f_dc64_l6.log): 602 cases, 599 passed / 3 failed, 1,499,442 assertions, 1,499,436 passed / 6 failed - the two P3-8f tests plus the P3-8b H leaf-0 expectation; after restoring pipeline.cpp from the saved copy and touching its mtime, the rebuilt pipeline SHA was re-verified as 6855AB4C5045D9213A1BCDE16B5C2C6A28AF686FF2EEDE5A428A681ECD46FB49 and the full l6 suite re-run (602/602, 1,499,118; l6_final2_p3_8f.log). Decoder validation probe_p3_8f.py 20 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8e CLI av1_gpu_cli_p3_8e.exe, new = P3-8f CLI av1_gpu_cli_p3_8f.exe; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == --recon): 8-bit textured 128x128 64x64-leaf V/H patterns C420 101 -> 107 B (V) / 101 -> 83 B (H), Cmono 99 -> 105 B (V) / 98 -> 80 B (H), C444 99 -> 105 B (V), C422 99 -> 81 B (H), last-frame luma SSE 280,448 -> 279,296 (V) and 275,520 -> 273,536 (H) for all six; 8-bit grids with 64x64 leaves 128x128 8,559 -> 8,393 B (SSE 3,721,768 -> 3,722,201), 128x64 4,272 -> 4,139 B (SSE 1,836,824 -> 1,836,865), 192x128 12,893 -> 12,595 B (SSE 5,749,190 -> 5,747,651), 176x144 14,271 -> 13,991 B (SSE 5,425,680 -> 5,404,833), 64x176 6,428 -> 6,464 B (SSE 2,622,030 -> 2,588,463), 176x168 19,140 -> 18,926 B (SSE 7,167,474 -> 7,095,947), 128x128 C444 24,659 -> 24,493 B and C422 13,922 -> 13,756 B (same luma SSE as C420); the 128x128/128x64 grids are RD-optimal, so their luma SSE rises by 433/41 while the B/RD-chosen streams shrink; controls byte-identical: 8-bit 32x32 grid (245 B), 8-bit 128x128 lossless (20,209 B), 8-bit 72x72 8x8 V pattern (92 B), 8-bit 64x64 2-frame legacy stream (2,143 B), 10-bit 128x128 grid (2,867 B), 64x64 4-frame --gop 4 (2,060 B). Conformance matrix re-run: PASS 72 / FAIL 0 / SKIP 0 (conformance_matrix_p3_8f.log); docs/conformance_matrix_2026-12-18.md regenerated in the same commit: 14 lines change (A-24 4,289 B, A-25 8,512 B; B-13..B-19 sizes 2,085/4,206/6,289/9,488/716/7,010/230,706 B and the note now says luma mode search on 64x64 leaves (P3-8f) and 16x16 edge leaves (P3-8b); B-20/B-21 CLI streams 4,289/8,512 B; B-23/B-24 artifacts 4,289/8,512 B; P4-4 note 4,289/8,512 B with the IVF size 32 + 12 + 4289 = 4,333 B). Legacy probes (probes_after_p3_8f_run.log): 16/16 ALL_OK. Low-delay P GM/IFS probes: probe_ldp_gm_hbd.py 42 ALL_OK, probe_ldp_gm_444.py 30 ALL_OK, probe_ldp_gm.py 22 ALL_OK, probe_ldp_gm_rest.py 5 ALL_OK. Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 609.4 s (size3_run_p3_8f.log); part 4: 7 blocks, 1,392 cases, 0 failed, 907.9 s (size4_run_p3_8f.log); cumulative 16,200 cases, 0 failures. Full Release CTest 25/25 in 322.37 s (ctest_release_gm17.log); full Debug ASan CTest 25/25 in 2001.03 s (ctest_asan_p3_8f.log); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC, gate_out_p3_8f.txt); FATE PASS 32 / FAIL 0 (fate_after_p3_8f.log); av1_cli_tests 79/79 cases, 947,129 assertions (was 955,958; the per-byte equality loops over the re-baselined streams shrink with them); l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611), l8 68/68 (11,585). Limits: keyframe luma mode search is now wired on every keyframe luma leaf size (8-bit 16x16/8x8/64x64 and HBD 16x16/8x8/64x64 lossy leaves; 13 modes + 7 angle deltas for directional modes, the reference above-right/bottom-left edge availability, 8-bit single-tile and multi-tile, HBD single-tile). Keyframe chroma (UV_DC_PRED, no CFL search), all lossless leaves and the pinned legacy 64x64 path stay DC_PRED/DCT_DCT; keyframe 64x64 leaves stay DCT_DCT only (DCTONLY: no TXT/tx-type symbol, no filter-intra). Intra TXT runs on the 8-bit and HBD keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

- Filter-intra mode search on the 8-bit keyframe 8x8/16x16 lossy leaves (P3-8g) (2027-01-01): chooseIntraLumaMode<B> now appends the five filter-intra candidates to the regular 13-mode/angle search, matching the reference inject_filter_intra_candidates (mode_decision.c:3298-3345). allintra ENC_MR sets filter_intra_level = 1 (enc_mode_config.c:8871-8882), set_filter_intra_ctrls (:6305-6324) admits FILTER_DC_PRED..FILTER_PAETH_PRED, and the SPS carries filter_intra_level = 1. Each FI candidate keeps luma mode DC_PRED and angle 0, builds its predictor with intra::buildIntraPredictors(pred, B, DC_PRED, 0, B, B, aboveLeft, above, nTopPx, topRightPx, left, nLeftPx, bottomLeftPx, nctx, fi) (the FI dispatch ignores above-right/bottom-left), and runs the P3-7a TXT search through chooseIntraLumaTxt<B>, which gained filterIntraMode: the tx-type rate row and TxbEstimateCtx.filterIntraMode use the mapped intra direction fimodeToIntradir[fi] (common_utils.c:33) while luma mode stays DC_PRED. Rate = yModeFacBits[topCtx][leftCtx][DC_PRED] + coefficient/tx-type bits + filterIntraOnCost8/16 (flag=1) + filterIntraModeCost[fi], all from the frame-start default CDFs in initKeyframeTxt; regular DC keeps filterIntraCost8/16 (flag=0). Cost = RDCOST(g.txtLambda, rate, sse << 4), strict <, regular candidates first then FI modes 0..4. IntraModeChoice<B> gained filterIntra (0..4, 5 = FILTER_INTRA_MODES). Emission: writeFilterIntra(bsize, filterIntra) writes the flag and optional mode (entropy_coding.c:5047-5059); writeBlockCoeffs receives the mapped intra direction for FI candidates (the luma tx-type CDF row); modeAbove/modeLeft and the UV mode CDF row follow the DC_PRED symbol. Chroma remains UV_DC_PRED, so the reference FI-derived UV mode is not searched. The port's l16_rdo::fimodeToIntradir[4] was PAETH_PRED instead of the reference DC_PRED; fixed with a mapping test and a corrected l16 tx-type oracle table. Tests: P3-8g in test_p4_3_keyframe_grid.cpp (all five FI modes on 8x8 and 16x16 exact-prediction fixtures, plus a coded FILTER_PAETH residual through the mapped tx-type context) and the read-back oracle now reads readFilterIntra and uses the mapped intra direction for the luma coefficient chain. No committed artifact changed; probe_p3_8g.py 24 cases + 2 determinism re-checks PROBE_OK with both decoders.

- Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 64x64 lossy leaves (P3-8k) (2027-01-01): encodeKeyframeGridLeaf64's 4:2:0 lossy chroma now runs the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 32x32 chroma block (TX_32X32) instead of fixed UV_DC_PRED. The reference call site admits every sq_size < 128 block (product_coding_loop.c:9326, :9547). chooseKeyframeChroma420<DB> is instantiated with DB = 32: 13 UV modes with the 7 angle deltas for the directional ones (61 candidates), variancePair32x32Rect (two-buffer VAR(32,32) over Cb/Cr, visible chroma region only) fast loop with the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17), predictor via intra::buildIntraPredictorsUv from the reconstructed chroma edges and the decided chroma neighbour UV modes, UV-derived tx type getIntraUvTxType(uv, TX_32X32, 1) = DCT_DCT (TX_32X32 is DCTONLY), fwdTxfm2d32x32/quantizeFp32x32 (uscan32)/invTxfm2dAdd32x32 on Cb/Cr, reconstruction chroma SSE << 4, txbEstimateCoeffBits cb/cr coefficient bits at TX_32X32, getIntraUvFastRate at luma bsize BLOCK_64X64/bwidth 64/bheight 64 and the mapped luma row, RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4), strict <. Chroma availability: cfl_allowed 0 for 64x64 (rd_cost.c:483), UV mode symbol at uv_mode_cdf[0][lumaRow], UV angle delta with BLOCK_64X64, tile-limited top-right count haveTR = hasTop && (px + 64) < tileX1, nTR = min(32, (tileX1 - (px + 64)) / 2), no bottom-left. Partial edge 64x64 leaves score only the visible chroma region (zero residual outside the visible region, full 32x32 transform, SSE over visible only, recon written only visible). Emission: writeUvMode(cfl_allowed = 0, choice.mode, chosen), writeUvAngleDelta(BLOCK_64X64, uvMode, angle), chroma writeBlockCoeffs (TX_32X32/BLOCK_32X32, uscan32, uv2y direction, UV-derived tx type) and the inverse-transform chroma recon; uvModeAbove/uvModeLeft updated over the 8x8 chroma mi. Named re-baseline: keyframe_grid_128x128 OBU 4,206 -> 4,107 B, grid_192x128 OBU 6,289 -> 6,128 B, grid_176x168 OBU 9,488 -> 9,043 B, keyframe_176x144 OBU 6,936 -> 6,802 B, keyframe_1280x720 OBU 230,366 -> 218,908 B, 128x128_tiles2 OBU 4,289 -> 4,201 B, 256x128_tiles4 OBU 8,512 -> 8,513 B, recon raws unchanged in size, libdav1d == libaom == recon; grid_128x64 byte-identical old vs new; matrix doc refreshed (PASS 72 / FAIL 0 / SKIP 0). 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED; 64x64-frame artifacts use the pinned legacy path unchanged. Tests: P3-8k in test_p4_3_keyframe_grid.cpp (64x64 V_PRED with a custom chroma base, H_PRED, PAETH_PRED, UV_V_PRED angle delta -3, coded TX_32X32 chroma residual, UV_D45_PRED top-right count on a non-rightmost leaf, flat-chroma UV_DC_PRED control); chromaTarget420 generalized to lumaB 64 (32x32 chroma arrays, DB 32) and the read-back oracle reads UV mode and angle on every non-mono 8x8/16x16/64x64 leaf (cfl_allowed 0 at 64x64) with uv2y chroma direction. RED 7 cases / 758 assertions, 1 passed / 6 failed; GREEN focus 7 cases / 758 assertions; full l6 627/627, 1,504,396; l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,092). probe_p3_8k.py 31 cases + 2 determinism re-checks PROBE_OK with both decoders; Release CTest 25/25 in 313.49 s; Debug ASan CTest 25/25 in 2056.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- CFL chroma search on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves (P3-8l) (2027-01-01): the grid chroma search now also competes the reference CFL candidate (UV_CFL_PRED) against the independent winner (cfl_allowed 1; allintra ENC_MR cfl_level 1 -> itr_th 2, enc_mode_config.c:6469-6472; full-loop call product_coding_loop.c:6879-6885). Entropy: cfl_sign_cdf (8 symbols) and cfl_alpha_cdf (6 contexts x 16 symbols), defaults cabac_context_model.c:335-346, COPY_CDF :790-791, counter reset :2057-2058; writeCflAlphas/readCflAlphas (entropy_coding.c:1060-1072; aom decodemv.c:150-176, called at :826-828 when UV_CFL_PRED is decoded); CFL_* macros identical to the l16 rate_est.h copies. chooseKeyframeChroma420<DB> (DB 4/8 only): CFL AC from the leaf luma reconstruction via mdc::cflLumaSubsampling420Lbd + mdc::subtractAverage (Q3), DC base from the leaf predictor, mdc::cflPredictLbd, DCT_DCT fwdTxfm2d4x4/8x8 + quantizeFp4x4/8x8 + invTxfm2dAdd4x4/8x8, reconstruction SSE << 4, txbEstimateCoeffBits cb/cr bits with fresh zeroed level/coeff-context buffers, md_cfl_rd_pick_alpha (:3500-3631) over both planes, both nonzero signs and c = 0..15 with the itr_th = 2 early exit and me.cflAlphaFacBits, final both-plane eval at mdc::cflIdxToAlpha, getIntraUvFastRate at UV_CFL_PRED (f.cflAlphaSigns/f.cflAlphaIdx, angle 0), RDCOST(g.txtLambda, cflBits + uvRateCfl, cflDist << 4), check_best_indepedant_cfl (:3850-3958) keeps the independent leaf only when strictly cheaper (ties select CFL). encodeKeyframeGridLeaf16/8 reconstruct the luma leaf before the chroma search and emit writeCflAlphas after writeUvMode when UV_CFL_PRED wins; writeUvAngleDelta folds UV_CFL_PRED to DC_PRED (no angle symbol); chroma coefficients use the existing uv2y(UV_CFL_PRED) = DC_PRED direction. 64x64 (DB 32, cfl_allowed 0), 8-bit 4:4:4/4:2:2, monochrome, HBD, lossless and the legacy 64x64 path unchanged. Named re-baseline of only 2 of the 8 committed grid pairs: keyframe_176x144 OBU 6,802 -> 6,802 B (sha 367EE3C5... -> 642BC861...; recon 38,016 B 753BE886... -> 992654C1...), keyframe_1280x720 OBU 218,908 -> 218,892 B (75EA4F00... -> D5104516...; recon 1,382,400 B 9EAB6897... -> 46CAB8F9...); grid_128x64, grid_128x128, grid_192x128, grid_176x168, 128x128_tiles2 and 256x128_tiles4 byte-identical old vs new; libdav1d == libaom == recon; matrix doc refreshed (PASS 72 / FAIL 0 / SKIP 0). Tests: 6 new P3-8l cases in test_p4_3_keyframe_grid.cpp (16x16 CFL searched alphas U +4/V -3 -> sign 6 idx 0x32; zero-sign U plane -> sign 1 idx 0x03 with the U magnitude symbol omitted; 8x8 CFL U +3/V +2 -> sign 7 idx 0x21; coded residual under CFL with DCT_DCT chroma transforms; flat chroma with luma AC keeping the independent UV_DC_PRED winner; 64x64 leaf never selecting CFL), a CflTarget420/cflTarget420 oracle, readCflAlphas in the read-back, and a l7 CFL alpha round-trip/default/reset test; the P3-8j filter-intra fixture now selects UV_CFL_PRED (CFL cost 2,421,575 < independent 2,969,699) so its assertion changes from UV_V_PRED to UV_CFL_PRED and it no longer discriminates the mapped UV row. RED l6 6 cases / 922 assertions, 2 passed / 4 failed, 828 passed / 94 failed; entropy RED compile error. GREEN focus 6 cases / 1,217 assertions; full l6 633/633, 1,505,617; l7 156/156 (109,012); l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,076). probe_p3_8l.py 28 cases + 2 determinism re-checks PROBE_OK with both decoders == recon (cfl16_31/cfl16_zeroU/cfl8_31 target chroma SSE 72/41/8 -> 0; cfl64 and 4:4:4/4:2:2/mono/lossless/HBD/gop 4 controls unchanged; 7 natural fixtures change, 5 unchanged including grid176x168). Release CTest 25/25 in 334.32 s; Debug ASan CTest 25/25 in 2070.39 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 16x16 lossy leaves (P3-8m) (2027-01-01): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16` now runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) on the 8x8 chroma block (TX_8X8), the HBD analog of P3-8j. `chooseKeyframeChroma420Hb` (`KeyframeChromaChoiceHb`): 61 candidates, `analysis::temporal::highbd10Var8x8` fast loop (the vf_hbd_10 target) with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, HBD predictor via `intra::buildIntraPredictorsHigh` from the reconstructed chroma edges and the new `uvModeAbove`/`uvModeLeft` arrays mapped through uv2y, luma-based chroma top-right/bottom-left availability (P3-8m omitted the reference frame-edge clamp on these counts; P3-8n adds it), `getIntraUvTxType(uv, TX_8X8, 1)`, `highbdFwdTxfmHb`/`quantizeFpHb`/`invTxfm2dAddHb`, chroma SSE << 4 and `txbEstimateCoeffBits` cb/cr bits, `getIntraUvFastRate` at BLOCK_16X16 and `RDCOST` with `keyframeHbdLambda(qindex)`, strict <. Emission writes `writeUvMode(cfl_allowed 1, ...)`, `writeUvAngleDelta(BLOCK_16X16, ...)` and chroma `writeBlockCoeffs(TX_8X8, BLOCK_8X8)` at `uv2y(uvMode)`, updating the chroma mi mode arrays over 2x2 chroma mi. HBD 64x64/8x8 4:2:0 leaves, HBD 4:4:4/4:2:2, mono, lossless, 8-bit and legacy paths stay UV_DC_PRED; CFL is not searched on HBD. No committed artifact changed (the committed 10-bit 128x128 artifact has only 64x64 leaves: CLI .obu 2,898 B byte-identical, recon 49,152 B). Tests: 8 new cases in `test_p4_10_hbd.cpp` with `readHbdChromaTile`/`hbdChromaTarget420`/`hbdChromaVBase`; RED `red_p3_8m_l6.log` 8 cases 2 passed / 6 failed, 734 assertions 716 passed / 18 failed; full l6 641/641, 1,506,351 (was 633/633, 1,505,617); l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), CLI 79/79 (927,076); `probe_p3_8m.py` 18 cases + 3 determinism re-checks PROBE_OK with both decoders == recon (target chroma SSE 5,960/11,582/61,952 -> 0; natural 10-bit 128x96/80x72/80x80/176x144 and 12-bit 128x96 change; 64x64-only HBD, 72x72, 4:4:4/4:2:2, mono, lossless and 8-bit controls byte-identical). Release CTest 25/25 in 312.13 s; Debug ASan CTest 25/25 in 2040.99 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 8x8 lossy leaves (P3-8n) (2027-01-01): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` now runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) on the 4x4 chroma block (TX_4X4), the HBD analog of P3-8i. New l9 primitive `analysis::temporal::highbd10Var4x4` (svt_psnr.c:180 HIGHBD_VAR(4, 4); same core/shifts; 1 new l9 case / 8 assertions; full l9 378/378, 292,340). `chooseKeyframeChroma420Hb4` (`KeyframeChromaChoiceHb4`): 61 candidates, `highbd10Var4x4` fast loop over Cb/Cr with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, HBD 4x4 predictor via `intra::buildIntraPredictorsHigh` from the reconstructed chroma edges and `uvModeAbove`/`uvModeLeft` mapped through uv2y, luma 8x8 `keyframeGridTopRightPx`/`BottomLeftPx` availability clamped to the frame edge (`nTR = min(4, cw - (uvX + 4))`, `nBL = min(4, ch - (uvY + 4))`), `getIntraUvTxType(uv, TX_4X4, 1)`, `fwdTxfm2d4x4N2`/`quantizeFpHb(scan4)`/`invTxfm2dAddHb`, chroma SSE << 4 and `txbEstimateCoeffBits` cb/cr bits at TX_4X4, `getIntraUvFastRate` at BLOCK_8X8 and the reference best_uv_mode row (mapped `fimodeToIntraMode[fi]` for filter-intra candidates), `RDCOST` with `keyframeHbdLambda(qindex)`, strict <. Emission writes `writeUvMode(cfl_allowed 1, ...)`, `writeUvAngleDelta(BLOCK_8X8, ...)` and chroma `writeBlockCoeffs(TX_4X4, BLOCK_4X4)` at `uv2y(uvMode)`, updating `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`. Fix-forwards: the P3-8m 16x16-leaf helper `chooseKeyframeChroma420Hb` now clamps `nTR`/`nBL` to the frame edge (reconintra.c:1739-1754, :1804-1820; its 88x72 recon disagreed with libdav1d/libaom in 827 of 19,008 16-bit samples before (old 72x88 matched at 0; the pre-clamp new search disagreed in 733 on 88x72 and 66 on 72x88)) and receives the mapped filter-intra UV row (output-neutral). HBD 64x64 4:2:0, HBD 4:4:4/4:2:2, mono, lossless, all 8-bit paths (code untouched) and legacy stay UV_DC_PRED; CFL is not searched on HBD. No committed artifact changed (128x128 10-bit CLI .obu 8,442 B old == new; committed recon control passes). Tests: 9 new cases in `test_p4_10_hbd.cpp` plus `hbdChromaVBaseAt` and the clamped `hbdChromaTarget420`; 1 new l9 case; RED l9 build `red_p3_8n_l9_build.log`; RED l6 `red_p3_8n_l6.log` 7 cases 1 passed / 6 failed, 907 assertions 889 passed / 18 failed; GREEN focus P3-8m*+P3-8n* 17 cases / 1,955 assertions; full l6 650/650, 1,507,572 (was 641/641, 1,506,351); l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), full l9 378/378 (292,340), CLI 79/79 (927,076); `probe_p3_8n.py` 23 cases + 4 determinism re-checks PROBE_OK with both decoders == recon (8x8-leaf targets chrH8/PAETH8/H12 SSE 876/1,116/400 -> 0; grids with 8x8 leaves change; 16x16/64x64-only, 4:4:4/4:2:2, mono, lossless and 8-bit controls byte-identical; new CLI fixes the old 88x72 recon mismatch). Release CTest 25/25 in 312.27 s; Debug ASan CTest 25/25 in 2064.37 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Frame-edge clamp on the 8-bit 4:2:0 keyframe 16x16-leaf chroma search (P3-8o) (2027-01-01): fixes forward the P3-8j..P3-8l independent chroma search reading zero plane padding past partial right/bottom superblock edges. `chooseKeyframeChroma420<DB>` now computes `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0` and `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0` for DB=4/8 (reference `n_topright_px = clamp(xr, 0, txwpx)`, `n_bottomleft_px = clamp(yd, 0, txhpx)`, reconintra.c:1739-1754, :1804-1820); DB=8 (16x16 leaf) was the defect, DB=4 is defensive, DB=32 (64x64 leaf) was already clamped (P3-8k). Oracle `chromaTarget420` mirrors the clamp. Tests: 2 new cases in `test_p4_3_keyframe_grid.cpp` (88x72 leaf 4 at (64,16) UV_D45_PRED target, requires `nTR = 4`; 72x88 leaf 15 at (32,64) UV_D203_PRED target, requires `nBL = 4`); RED `red_p3_8o_l6.log` 2 cases 0 passed / 2 failed, 922 assertions 917 passed / 5 failed; GREEN focus P3-8i..P3-8o 26 cases / 6,731 assertions; full l6 652/652, 1,508,494 (was 650/650, 1,507,572); other suites unchanged (l7 156/156, l8 68/68, l15 312/312, l16 458/458, l17 205/205, l19 84/84, l9 378/378, CLI 79/79). `probe_p3_8o.py` 42 cases + 4 determinism re-checks PROBE_OK with both decoders == recon on every new-CLI case: 13 old-baseline 8-bit 4:2:0 shapes mismatched libdav1d and libaom before (20..2,111 differing recon bytes) and now agree at 0; 15 streams change (those 13 plus 72x88 3,092 -> 3,093 B and 72x80 2,952 -> 2,953 B); all 21 8-bit 4:2:0 controls (including 176x168 18,056 B, 176x144 13,581 B, 128x128 8,197 B, 192x128 12,271 B, 256x128 16,417 B, 128x64 4,141 B, 128x96 5,956 B), 88x72 4:4:4/4:2:2/mono/lossless and HBD 88x72/72x88 controls byte-identical; no committed artifact changed. Release CTest 25/25 in 312.73 s; Debug ASan CTest 25/25 in 2019.83 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 64x64 lossy leaves (P3-8p) (2027-01-01): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf64` 4:2:0 chroma now runs the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 32x32 chroma block (TX_32X32, cfl_allowed 0). New `chooseKeyframeChroma420Hb32` + `KeyframeChromaChoiceHb32` + visible-region `highbd10Var32x32Rect`: 61 candidates, reference stable sort, 16+DC full loop, buildIntraPredictorsHigh 32x32, getIntraUvTxType(TX_32X32)=DCT_DCT, highbdFwdTxfmHb/quantizeFpHb(logScale 1)/invTxfm2dAddHb, txbEstimateCoeffBits, getIntraUvFastRate at BLOCK_64X64 under the luma mode, HBD keyframe lambda, chroma SSE << 4, strict '<'; haveTR = hasTop && (px+64) < width with nTR = min(32,(width-(px+64))/2), haveBL = 0. Emission: writeUvMode(0, luma, chosen), writeUvAngleDelta(BLOCK_64X64), chroma writeBlockCoeffs(TX_32X32/BLOCK_32X32, scan32, uv2y(uvMode)), visible-only recon, uvModeAbove/Left over the 8x8 chroma mi (DC fallback writes UV_DC_PRED). HBD 4:4:4/4:2:2, lossless, mono, 8-bit and legacy paths unchanged. Tests: 9 new cases in `test_p4_10_hbd.cpp` (V/H/PAETH/angle +3/8x8 +64 coded residual/12-bit V on 128x128 leaf 3; D45 top-right nTR = 32 on 192x128 leaf 4; flat 128x128 and flat partial-edge 104x72 DC controls); `hbdChromaTarget420` optional patchW/patchH; `readHbdChromaTile` real SB grid. Fixture fix-forwards: P3-8m 64x64 control replaced, P3-8n 80x72 leaf 0 now UV_H_PRED, P3-8m angle/coded-residual bases adjusted. RED `red_p3_8p_l6.log` 9 cases 2 passed / 7 failed, 463 assertions 440 passed / 23 failed; GREEN `focus_p3_8mnp_l6.log` 25 cases / 2,392 assertions; full l6 660/660, 1,508,864 (was 652/652, 1,508,494); CLI 79/79 (926,841). Named re-baseline: `structural_keyframe_10bit_128.obu` 2,898 -> 2,831 B (sha D57C0BA4... -> 23F029C1...), `keyframe_10bit_128_recon.raw` sha F454D881... -> 39193726...; old CLI reproduces the old pair; new decoders == new recon; `tools/cli/tests/test_cli.cpp` hardcoded size 2,831 and `tools/conformance_matrix.ps1` P4-10a note updated (matrix doc regenerated). `probe_p3_8p.py` 32 cases + 4 determinism re-checks PROBE_OK: 13 changed streams (artifact, three explicit 64x64 V/H/PAETH targets, nine natural HBD shapes), 19 controls byte-identical (including six HBD 4:2:0 shapes where DC still wins), both decoders == recon. Release CTest 25/25 in 315.80 s; Debug ASan CTest 25/25 in 2060.22 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the 8-bit 4:4:4 keyframe 8x8 lossy leaves (P3-8q) (2027-01-02): `encodeKeyframeGridLeaf8`'s 4:4:4 lossy chroma now runs the shared independent chroma search `chooseKeyframeChroma420<8>` (new trailing `bool chroma444 = false`) mapped to AV1-spec 4:4:4 geometry (8x8 chroma block at luma coordinates, TX_8X8, luma 8x8 availability tables with the P3-8o frame-edge clamp). 61 candidates, variancePair8x8 fast loop, reference stable sort, 16+DC full loop, buildIntraPredictorsUv 8x8, UV-derived tx type from getIntraUvTxType(TX_8X8), fwdTxfm2d8x8/quantizeFp8x8(g.uscan8)/invTxfm2dAdd8x8, chroma SSE << 4, txbEstimateCoeffBits, getIntraUvFastRate at BLOCK_8X8 under the leaf's luma mode (filter-intra winners mapped through fimodeToIntraMode), keyframe lambda, strict '<'. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so this is the same algorithm mapped to 4:4:4; CFL is not searched on 4:4:4 yet (lumaRecon nullptr, CFL block gated off). Emission: writeUvMode(cfl_allowed = 1), writeUvAngleDelta(BLOCK_8X8), TX_8X8/BLOCK_8X8 chroma writeBlockCoeffs(uscan8, uv2y(uvMode), UV-derived tx type), recon from predU/predV, uvModeAbove/Left updates; the no-txtTables DC fallback remains. Fix-forward: the 4:4:4 16x16/8x8 leaves (and leaf-8 fallback) now write chroma coefficients at the 4-slot stride idx*4096 matching the leaf-64 layout; pipeline.h documents the per-leaf chroma stride. Tests: 8 new cases in `test_p4_3_keyframe_grid.cpp` plus the ChromaTarget444 oracle (72x72 leaf 17 V/H/PAETH copies, angle -3, +48 coded residual under a non-DC mode, flat DC control; 88x72 leaf 21 D45 with nTR = 8; 72x72 leaf 3 D203 with nBL = 8). RED `red_p3_8q_l6_final.log` (HEAD pipeline + final tests) 8 cases 1 passed / 7 failed, 2,924 assertions 2,320 passed / 604 failed (582 coefficient-slot mismatches from the old idx*1024 4:4:4 stores plus 22 behavior failures); after the stride fix-forward (`red_p3_8q_l6_final_behavior.log`) 2,902 passed / 22 failed (old UV mode 0 on the targets; V eobs 29/29, H 3/3, PAETH 8/8, angle 15/7, D45 40/40 + recon diff 113, D203 3/3 + recon diff 97); GREEN `green_p3_8q_l6.log` 8/8, 2,924 assertions; full l6 668/668, 1,511,788 (was 660/660, 1,508,864); CLI 79/79 (926,841). `probe_p3_8q.py` 30 cases + 4 determinism re-checks PROBE_OK: 10 changed C444 streams (seven natural grids + three explicit 8x8-leaf V/H/PAETH targets), 20 controls byte-identical, both decoders == recon; no committed artifact changed. Release CTest 25/25 in 331.37 s; Debug ASan CTest 25/25 in 2064.46 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves (P3-8r) (2027-01-02): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` now runs the existing HBD 8x8-chroma search `chooseKeyframeChroma420Hb` (new trailing `bool chroma444 = false`) mapped to AV1-spec 4:4:4 geometry (8x8 chroma block at luma coordinates, TX_8X8, luma 8x8 availability tables with the P3-8o frame-edge clamp). 61 candidates (13 UV modes; 7 angle deltas for directional modes), highbd10Var8x8 fast loop with the reference stable sort, 16+DC full loop, buildIntraPredictorsHigh 8x8 from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes, UV-derived tx type from getIntraUvTxType(TX_8X8), quantizeFpHb/invTxfm2dAddHb, chroma SSE << 4, txbEstimateCoeffBits, getIntraUvFastRate at BLOCK_8X8 under the leaf's luma mode (filter-intra winners mapped through fimodeToIntraMode), HBD keyframe lambda, strict '<'. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so this is the same algorithm mapped to 4:4:4; CFL is not searched on the HBD path (no HBD CFL kernels, cfl_allowed = 0 on the emitted UV mode row). Emission: writeUvMode(0, luma mode, chosen), writeUvAngleDelta(BLOCK_8X8), TX_8X8/BLOCK_8X8 chroma writeBlockCoeffs(scan8, uv2y(uvMode), chosen tx type), recon from crec into crecon at (uvX, uvY), uvModeAbove/Left updates; the no-txtTables DC fallback remains. Tests: 9 new cases in `test_p4_10_hbd.cpp` plus the HbdChromaTarget444 oracle (72x72 leaf 17 V/H/PAETH copies on the steep base, angle -3, +192 coded residual under a non-DC mode, flat DC control; 88x72 leaf 21 D45 with nTR = 8; 72x72 leaf 3 D203 with nBL = 8; 12-bit V copy). RED `red_p3_8r_l6.log` (HEAD pipeline + final tests) 9 cases 1 passed / 8 failed, 1,214 assertions 1,184 passed / 30 failed (old UV mode 0 on the targets: V eobs 29/29 diff 120, H 3/3 diff 128, PAETH 8/8 diff 121, angle 15/15 diff 118, D45 35/35 diff 123, D203 10/10 diff 124, 12-bit V 29/29 diff 128); GREEN `green_p3_8r_l6.log` 9/9, 1,214 assertions; full l6 677/677, 1,513,002 (was 668/668, 1,511,788); CLI 79/79 (926,841). `probe_p3_8r.py` 40 cases + 4 determinism re-checks PROBE_OK: 13 changed HBD 4:4:4 streams (seven C444p10 grids, three C444p12 grids, target8V/H/PAETH), 27 controls byte-identical, both decoders == recon, luma SSE unchanged; no committed artifact changed. Release CTest 25/25 in 314.72 s; Debug ASan CTest 25/25 in 2098.74 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the 8-bit 4:4:4 keyframe 16x16 lossy leaves (P3-8s) (2027-01-02): `encodeKeyframeGridLeaf16`'s 4:4:4 lossy chroma now runs the shared search `chooseKeyframeChroma420<16>` (new DB = 16 arm: local `variancePair16x16` fast-loop metric, TX_16X16, `fwdTxfm2d16x16` -> `quantizeFp16x16(g.lscan16)` -> `invTxfm2dAdd16x16`) at luma coordinates (16x16 chroma block at uvX = px, uvY = py) with the luma 16x16 availability tables (`keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 16) and the P3-8o frame-edge clamp. 61 candidates (13 UV modes; 7 angle deltas for directional modes), reference stable sort, 16+DC full loop, buildIntraPredictorsUv 16x16 from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes, UV-derived tx type from getIntraUvTxType(TX_16X16), chroma SSE << 4, txbEstimateCoeffBits at TX_16X16, getIntraUvFastRate at BLOCK_16X16 under the leaf's luma mode (filter-intra winners mapped through fimodeToIntraMode), keyframe lambda, strict '<'; the CFL block stays gated to DB = 4/8. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so this is the same algorithm mapped to 4:4:4; CFL is not searched on 4:4:4. Emission: writeUvMode(cfl_allowed = 1, luma mode, chosen), writeUvAngleDelta(BLOCK_16X16), TX_16X16/BLOCK_16X16 chroma writeBlockCoeffs(g.lscan16, uv2y(uvMode), chosen tx type), coefficients stored at idx * 4096, recon from crec into crecon at (uvX, uvY), uvModeAbove/Left updates over the 4x4 chroma mi; the no-txtTables 16x16 DC_PRED/TX_16X16 fallback remains. Tests: 10 new cases in `test_p4_3_keyframe_grid.cpp` plus the `chromaTarget444` oracle generalized to db = 8/16 and the 4:4:4 leaf-16 read-back taking the searched UV direction (80x80 leaf 9 V/H/PAETH copies on the steep/default bases, angle -3, +160 4x4-patch coded residual under a non-DC mode, flat chroma under DC luma -> UV_DC_PRED, flat chroma under H_PRED luma -> UV_H_PRED from the reference UV rate term, 96x80 leaf 5 D45/D203 with full nTR/nBL = 16, 88x80 leaf 17 D45 with nTR = 8). RED `red_p3_8s_l6.log` (HEAD pipeline + final tests) 10 cases 1 passed / 9 failed, 2,296 assertions 2,267 passed / 29 failed (old UV mode 0 on the targets: V eobs 121/121 diff 256, H 21/21 diff 16, PAETH 122/122, angle 153/153, coded residual mode 0, flat-under-H_PRED 0 vs 2, D45 96x80 100/100 diff 454, D203 34/34 diff 378, D45 88x80 225/225 diff 458); GREEN `green_p3_8s_l6.log` 10/10, 2,296 assertions; full l6 687/687, 1,515,298 (was 677/677, 1,513,002); CLI 79/79 (926,841). `probe_p3_8s.py` 58 cases + 4 determinism re-checks PROBE_OK: 15 changed 8-bit 4:4:4 streams (12 grids with 16x16 leaves + target16V/H/PAETH), 43 controls byte-identical, both decoders == recon, luma SSE unchanged; no committed artifact changed. Release CTest 25/25 in 320.63 s; Debug ASan CTest 25/25 in 2117.63 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the HBD (10/12-bit) 4:4:4 keyframe 16x16 lossy leaves (P3-8t) (2027-01-02): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16` now runs the HBD independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 16x16 chroma block at luma coordinates (TX_16X16), the HBD analog of P3-8s. `chooseKeyframeChroma420Hb` is now `template <int DB>` (DB = 8 keeps the P3-8r 8x8 4:4:4 leaf and the HBD 4:2:0 8x8 chroma; DB = 16 is new): `lumaB = chroma444 ? DB : 16`, `nTop = DB`, the P3-8o clamp `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0` / `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0`, `above/left[2][32]`, `srcBuf[2][256]`, fast loop `highbd10Var16x16` for DB = 16 (`highbd10Var8x8` for DB = 8; analysis::temporal, temporal_filter.cpp:1069), `txSizeInt = TX_16X16`, full loop `highbdFwdTxfmHb(res, cb, DB, tp)` -> `quantizeFpHb(cb, qt, scan, kN, 0, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAddHb(dq[comp], blk, DB, kTxSize, tt, bd)` over `kN = DB*DB`, and rate row `BLOCK_16X16`/16 px. `KeyframeChromaChoiceHb` arrays enlarged to [256]. 61 candidates (13 UV modes; 7 angle deltas for directional modes), reference stable sort, 16+DC full loop, `buildIntraPredictorsHigh` at DB from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes mapped through `uv2y`, `getIntraUvTxType(c.uv, TX_16X16, 1)` tx type, chroma SSE << 4, `txbEstimateCoeffBits` at TX_16X16, `getIntraUvFastRate` at BLOCK_16X16/16/16 under the leaf luma mode (fimodeToIntraMode for a filter-intra winner), keyframe lambda, strict '<'. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so this is the same algorithm mapped to AV1-spec 4:4:4 geometry; CFL is not searched on the HBD path (no HBD CFL kernels). Emission: `leaf16` runs the search when `!monochrome && chroma444 && txtTables != nullptr` into `chroma444Choice`, emits `writeUvMode(cfl_allowed = 1, luma mode, chosen)`, `writeUvAngleDelta(BLOCK_16X16, chosenUv, chosenAngle)` when `chromaChosen || chroma444Chosen`, and the `if (chroma444)` branch first handles `chroma444Chosen`: `uvModeAbove/Left` updates over the 4x4 chroma mi, `uvDir = uv2y(chroma444Choice.uvMode)`, per-plane `writeBlockCoeffs` at TX_16X16/BLOCK_16X16 with `scan16` and the chosen tx type, recon copy at `(uvY+y)*cw+uvX+x`; the no-txtTables 16x16 DC_PRED/TX_16X16 fallback remains. Tests: 11 new cases in `test_p4_10_hbd.cpp` plus `hbdChromaTarget444` generalized to db = lumaB (8/16; 16x16 oracle availability rows) and `hbdLumaTileBump` (10-bit V/H/PAETH copies, V angle -3, coded residual, flat DC control under cosine-bump luma, flat chroma under V_PRED luma -> UV_V_PRED angle 0 with measured rate 1,132 vs DC 1,459 bits, 96x80 leaf 5 D45/D203 with full nTR/nBL = 16, 88x80 leaf 17 D45 with nTR = 8, 12-bit V copy). RED `red_p3_8t_l6.log` (P3-8s pipeline + final tests) 11 cases 1 passed / 10 failed, 940 assertions 905 passed / 35 failed; GREEN `green_p3_8t_l6.log` 11/11, 940 assertions; full l6 `green_p3_8t_l6_full.log` 698/698, 1,516,238 (was 687/687, 1,515,298); other suites l7 156, l8 68, l15 312, l16 458, l17 205, l19 84, l9 378, CLI 79 all pass. `probe_p3_8t.py` 101 cases + 6 determinism re-checks PROBE_OK: 30 changed HBD 4:4:4 streams (24 grids + 6 targets; luma SSE unchanged), 71 controls byte-identical; determinism bytes grid80x80_C444p10 9,017, grid96x80_C444p10 10,558, grid128x96_C444p10 17,140, grid80x80_C444p12 9,213, target16V_C444p10 6,019, target16V_C444p12 6,121. Gates: Release CTest 25/25 in 323.73 s; ASan 25/25 in 2106.23 s; GATE unchanged 920,796 B / 442 lines sha 6156095278...; FATE 32/0; matrix 72/0/0; proofs part 3 (936 cases) 578.1 s and part 4 (1,392 cases) 861.8 s; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- CFL chroma search on the 8-bit 4:4:4 keyframe 8x8 and 16x16 lossy leaves (P3-8u) (2027-01-02): the P3-8l CFL candidate now runs on the 8-bit 4:4:4 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483); the 64x64 4:4:4 leaf keeps cfl_allowed 0. `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+17 / -1): new `mdc::cflLuma444Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` maps the reference 4:2:0 luma subsampling (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) to 4:4:4 geometry: no subsampling, every luma reconstruction sample enters the AC buffer at Q3 (`output_q3[i] = input[i] << 3`, rows at `kCflBufLine` stride, `input += input_stride`). `cflLumaSubsampling420Lbd`, `subtractAverage`, `cflPredictLbd`, the CflPlane evaluation and the CDF/alpha helpers are unchanged; `md_cfl.cpp` also gains the missing final newline. `src/l6_pipeline/pipeline.cpp` (+39 / -17): the CFL candidate block of `chooseKeyframeChroma420<DB>` is now `if constexpr (DB == 4 || DB == 8 || DB == 16)` and gates on `if (lumaRecon != nullptr)` (the `!chroma444` restriction is removed). AC select: `if (chroma444) mdc::cflLuma444Lbd(lumaRecon, lumaStride, acQ3, DB, DB); else mdc::cflLumaSubsampling420Lbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB);`; `const int log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4);`; `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db);`. `evalCflPlane`'s transform chain gains the DB = 16 arm: `if constexpr (DB == 4)` 4x4 (`fwdTxfm2d4x4` / `quantizeFp4x4(cb, g.qt, g.lscan4, ...)` / `invTxfm2dAdd4x4`), `else if constexpr (DB == 8)` 8x8 (`fwdTxfm2d8x8` / `quantizeFp8x8(cb, g.qt, g.uscan8, ...)` / `invTxfm2dAdd8x8`), `else` 16x16 (`fwdTxfm2d16x16(res, cb, 16, tt)` / `quantizeFp16x16(cb, g.qt, g.lscan16, ev->qc, ev->dq, &ev->eob)` / `invTxfm2dAdd16x16(ev->dq, blk, 16, tt)`), all DCT_DCT. The CFL alpha search (reference `av1_cost_calc_cfl` / `md_cfl_rd_pick_alpha`), `cflPredictLbd` prediction, `checkBestIndependentCfl` selection (the independent winner keeps the leaf only when strictly cheaper; ties select CFL) and the alpha CDFs are the landed P3-8l machinery. `encodeKeyframeGridLeaf16`'s 4:4:4 call is now `chooseKeyframeChroma420<16>(g, px, py, uvRow, 16, hasTop, hasLeft, lumaRec, 16, true)` and `encodeKeyframeGridLeaf8`'s is `chooseKeyframeChroma420<8>(g, px, py, uvRow, 8, hasTop, hasLeft, lumaRec, 8, true)`. 4:4:4 emission: `encodeKeyframeGridLeaf16` now writes the CFL alphas as `entropy::writeCflAlphas(g.w, g.fc, chromaChosen ? chroma.cflAlphaIdx : chroma444Choice.cflAlphaIdx, chromaChosen ? chroma.cflAlphaSigns : chroma444Choice.cflAlphaSigns)` when `chosenUv == UV_CFL_PRED`; `encodeKeyframeGridLeaf8` writes them when `chosenUv == UV_CFL_PRED && (chromaChosen || chroma444Chosen)` from `chroma` if `chromaChosen` else `chroma444Choice`. The UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:4:4 leaves, the coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED` (intra.cpp:20-25) with the chosen DCT_DCT tx type, and the chroma reconstruction is the search's reconstructed CFL prediction. The 64x64 4:4:4 leaf still emits `cfl_allowed = 0` and never reaches the CFL block (DB = 32). Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma in its CFL AC derivation (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) and its CFL search (product_coding_loop.c:7466-7734, enc_intra_prediction.c:442-443), so the 4:4:4 CFL AC is a mapped extension: full-resolution luma reconstruction at Q3 with the same average subtraction (`(DB*DB)>>1`, `2*log2db`), not a verbatim SVT 4:4:4 code path; CFL remains unsearched on the HBD path (no HBD CFL kernels; the HBD UV row keeps `cfl_allowed = 1` as a symbol-only allowance). `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+264 / -4): new `CflTarget444` struct and `cflTarget444(W, H, px, py, alphaU, alphaV, yOverride, cornerDelta, patchW, patchH, expectB)` inside the anonymous namespace (before `}  // namespace`): the 4:4:4 target chroma region is the flat-128 base (DC predictor 128) plus `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, where `ac = (lumaRecon << 3)` minus the block average with `round_offset (DB*DB)>>1`, `num_pel_log2 2*log2(DB)`, `DB = lumaB` (8/16/64). Six new P3-8u cases at the end of the file: (1) 16x16 CFL searched alphas on 80x80 leaf 9 (`cflLumaTile420(W,H,64,64,16)`, alpha U +4 / V -3: `t.signs == 6`, `t.idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs U/V 0, 16x16 recon U/V diff 0); (2) 16x16 zero-sign U plane (alpha U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, recon U all 128 and V diff 0); (3) 8x8 CFL on 72x72 leaf 17 with alpha U +3 / V +2 (`signs == 7`, `idx == 0x21`, eobs 0/0, recon diff 0); (4) 16x16 coded residual under CFL (`cornerDelta 40` on the top-left 8x8 patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`; DCT_DCT); (5) flat 4:4:4 chroma with the cosine-bump luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`). `readBack`'s 4:4:4 64 branch now accumulates `chromaEnergy` from `lastEob` (the never-CFL fixture runs `readBack` with `requireChromaEnergy = true`); two stale preambles (P3-8q and P3-8s saying CFL is not searched on 4:4:4) are updated. RED (`red_p3_8u_l6.log`, unmodified P3-8t pipeline + final 6-test file): 6 cases, 1 passed / 5 failed, 743 assertions, 722 passed / 21 failed. The 1 pass is the flat-chroma control (the old DC-only 4:4:4 leaves already emit UV_DC_PRED there). Failures on the old code (4:4:4 leaves emitted UV mode 0 and no CFL alphas): 16x16 CFL `uvModes[9]` 0 vs 13, cflSigns -1 vs 6, cflIdx -1 vs 0x32, eobs U/V 5/5 vs 0/0, recon diff 114; zero-sign U 0 vs 13, -1 vs 1, -1 vs 3, eobsV 5 vs 0, diff 54; 8x8 CFL 0 vs 13, -1 vs 7, -1 vs 0x21, eobs 5/5 vs 0/0, diff 64; coded residual mode 0 vs 13, cflSigns -1, cflIdx -1; 64x64 never-CFL failed only `c.chromaEnergy > 0` (0 > 0) before the read-back energy fix. GREEN (`green_p3_8u_l6.log`, P3-8u focus): 6 cases / 743 assertions. Full l6 (`green_p3_8u_l6_full.log`): 704/704 cases, 1,516,981 assertions (was 698/698, 1,516,238); the existing P3-8q/P3-8s independent-search tests still pass (CFL did not steal those winners). Other suites (`suites_after_p3_8u.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8u.py` 71 cases plus 8 determinism re-checks, `cases=71 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8t CLI `av1_gpu_cli_p3_8t.exe`, new = P3-8u CLI `av1_gpu_cli_p3_8u.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True on every row): 16 changed 8-bit 4:4:4 streams: grid80x80_C444 8,932 -> 8,930 B, grid96x80_C444 10,436 -> 10,439 B, grid72x80_C444 7,969 -> 7,976 B, grid88x80_C444 9,359 -> 9,359 B (same size, different bytes), grid80x96_C444 10,461 -> 10,459 B, grid96x96_C444 12,059 -> 12,060 B, grid88x72_C444 8,319 -> 8,320 B, grid72x88_C444 8,379 -> 8,385 B, grid96x72_C444 9,442 -> 9,440 B, grid88x88_C444 9,774 -> 9,773 B, grid104x88_C444 13,275 -> 13,274 B, grid72x72_C444 7,182 -> 7,183 B, grid104x72_C444 11,801 -> 11,800 B, grid72x104_C444 12,561 -> 12,565 B, target16H_C444 4,250 -> 4,248 B and target16PAETH_C444 4,255 -> 4,248 B; luma SSE unchanged in every case (only chroma recon changed); 55 controls byte-identical (target16V_C444 and 7 C444 grids where CFL does not win or is not allowed: ctrl_grid128x128_C444, ctrl_grid64x64_C444, ctrl_grid64x128_C444, ctrl_grid128x64_C444, ctrl_grid192x128_C444, ctrl_grid104x104_C444, ctrl_grid128x96_C444; all 8-bit 4:2:0/4:2:2/monochrome grids; all HBD C444p10/C444p12 grids in the control set; HBD C420p10/C422p10/Cmono10/C420p12/C422p12 grids; 8-bit and HBD lossless; P3-8r HBD 8x8 targets ctrl_target8V/H/PAETH_C444p10). Determinism bytes: grid80x80_C444 8,930; grid72x72_C444 7,183; grid88x72_C444 8,320; grid96x80_C444 10,439; grid128x96_C444 17,004; target16V_C444 5,970; grid80x80_C444p10 9,017; grid80x80_C444p12 9,213. No committed artifact changed. Gates: Release CTest 25/25 in 321.59 s (`ctest_release_p3_8u.log`); Debug ASan CTest 25/25 in 2129.26 s (`ctest_asan_p3_8u.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8u.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8u.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8u.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8u.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8u.log`; doc unchanged); proof part 3 936 cases / 580.9 s (`size3_run_p3_8u.log`; per-run logs `size3_*_p3_8u.log`), part 4 1,392 cases / 865.8 s (`size4_run_p3_8u.log`; per-run logs `size4_*_p3_8u.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8u.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8u.log`).
- CFL chroma search on the HBD (10/12-bit) 4:2:0 keyframe 8x8 and 16x16 lossy leaves (P3-8v) (2027-01-02): the P3-8l CFL candidate now runs on the HBD (10/12-bit) 4:2:0 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483); the HBD 64x64 leaf keeps cfl_allowed 0 and the HBD 4:4:4/4:2:2 leaves stay independent-only. `src/l6_pipeline/md_cfl.h` (+10) / `src/l6_pipeline/md_cfl.cpp` (+30): HBD twins of the reference CFL kernels. `mdc::cflPredictHbd(const std::int16_t* pred_buf_q3, std::uint16_t* pred, std::int32_t pred_stride, std::uint16_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_predict_hbd_c` (C_DEFAULT/cfl_c.c:45-58) over `get_scaled_luma_q0` (:16-20), adding the prediction to the base and clipping at the live bit depth (`clipPixelHighbd`, 10 or 12). `mdc::cflLumaSubsampling420Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_luma_subsampling_420_hbd_c` (intra_prediction.c:437-445): each 2x2 luma sum enters at Q3 (`(a+b+c+d) << 1`) with rows at `kCflBufLine`. `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+356 / -30): new `struct CflHbdResult` and `template <int DB> void cflSearchHbd420(...)` shared by the HBD keyframe 16x16 (DB = 8, TX_8X8) and 8x8 (DB = 4, TX_4X4) 4:2:0 lossy leaves. AC: `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)` then `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : 3` (mirrors compute_cfl_ac_components, product_coding_loop.c:3656-3661). `evalCflPlane(comp, alphaQ3, ...)` predicts over the DC base with `mdc::cflPredictHbd`, takes the residual, runs DCT_DCT (`fwdTxfm2d4x4N2` for DB = 4, `highbdFwdTxfmHb` for DB = 8), `quantizeFpHb`, `invTxfm2dAddHb`, SSE and `txbEstimateCoeffBits` with `txSizeInt` TX_4X4/TX_8X8 and `kComponentChromaCb`/`kComponentChromaCr` (mirrors the HBD arms of av1_cost_calc_cfl, :3375-3385 and :3449-3459). Alpha search mirrors `md_cfl_rd_pick_alpha` (:3500-3631): zero-alpha initialization over both joint signs of the other plane (PLANE_SIGN_TO_JOINT_SIGN :3494), alphabet c = 0..15 with alpha = +-(c + 1), `kCflItrTh = 2`, `me.cflAlphaFacBits` and the `me.intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]` mode cost; the final per-plane CFL full loop prices with `l16_rdo::getIntraUvFastRate(..., uvRateBs, uvRatePx, uvRatePx, px, py, true, 0, 0)` and `RDCOST(lam, cflBits + uvRateCfl, cflDist << 4)`. `chooseKeyframeChroma420Hb<DB>` gains trailing `lumaRecon = nullptr, lumaStride = 0`; its new `if constexpr (DB == 8)` CFL block runs only when `lumaRecon != nullptr && !chroma444`, builds the DC base with `predict(cands[0], dcPred)` and calls `cflSearchHbd420<DB>` with `BLOCK_16X16`/16; the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). `chooseKeyframeChroma420Hb4` gains trailing `lumaRecon = nullptr, lumaStride = 0, lumaB = 0` and runs `cflSearchHbd420<4>` (`BLOCK_8X8`/8) only when `lumaRecon != nullptr`. `KeyframeChromaChoiceHb` and `KeyframeChromaChoiceHb4` gain `cflAlphaIdx` and `cflAlphaSigns`. In `encodeFrameKeyframeGridHbd10Q` the 16x16 and 8x8 leaf luma reconstructions (`invTxfm2dAddHb` over `choice.pred`, written to `reconY`) moved before the chroma search so the CFL candidate can read them; the 4:2:0 calls pass `lumaRec, 16` / `lumaRec, 8, 8`, the 4:4:4 calls keep the defaults (no mapped HBD 4:4:4 CFL). Emission: the UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:2:0 leaves (`rd_cost.c:483`); both HBD leaves now write the searched CFL alphas (`entropy::writeCflAlphas`) immediately after the UV mode symbol whenever the decoded UV mode is `UV_CFL_PRED`, before `writeUvAngleDelta`. The coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED`, the CFL tx type is DCT_DCT (`product_coding_loop.c:3750`), and the chroma reconstruction is the search's reconstructed CFL prediction. The 8-bit paths, the HBD 4:4:4/4:2:2/monochrome leaves and the HBD 64x64 leaves are unchanged. Named deviation / mapping note: the HBD 4:2:0 CFL is the reference geometry, not a 4:4:4-style mapped extension: AC is the reference 4:2:0 HBD subsampling (`intra_prediction.c:437-445`), prediction is `svt_cfl_predict_hbd_c` at the live bit depth, and the R-D search mirrors the `SVT_EFFECTIVE_HBD_MD` arms of av1_cost_calc_cfl / md_cfl_rd_pick_alpha (`product_coding_loop.c:3327-3631`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:4:4/4:2:2 leaves (the mapped HBD 4:4:4 AC extension is deliberately not added in this slice) and on lossless leaves. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+298 / -1): new `CflTarget420Hbd` struct, `cflRoundPow2Signed` and `cflTarget420Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace before `}  // namespace`: flat mid-grey chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC via the reference HBD 4:2:0 subsampling + average subtraction, target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8v cases at the end of the file: (1) 10-bit 16x16 CFL on 128x96 leaf 17 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[17] == UV_CFL_PRED`, `uvAngles[17] == 0`, `cflSigns[17] == 6`, `cflIdx[17] == 0x32`, eobs 0/0, 64 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 16 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[17] > 0`, `eobsV[17] > 0`); (5) flat chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 16x16 CFL with alphas +4/-3 (`signs == 6`, `idx == 0x32`, eobs 0/0, 64 chroma samples per plane diff 0). Fix-forward: the P3-8m `UV_H_PRED` horizontal-copy test now builds its base with constant 200 on the left and vertical 20/1000 stripes above (via `fillChroma420Hbd`), because the default-gradient base now makes the left neighbour (leaf 16) choose CFL and leaves a sloped left column; the port's chroma coefficient-bit estimate uses the fixed zero txb-skip context (pre-existing named limit), which can rank a one-coefficient H_PRED angle delta below the all-zero angle 0 when the column has slope; the striped base keeps the horizontal copy the unique zero-residual predictor and every H angle delta ties at eob 0 (angle 0 then wins on the angle-delta rate). The other P3-8m tests are unchanged. RED (`red_p3_8v_l6.log`, unmodified P3-8u pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 820 assertions, 476 passed / 344 failed. The 2 passes are the flat-chroma control (the old HBD leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 121 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 56 U + 60 V recon mismatches); zero-sign U 60 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 56 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 27 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 12 U + 10 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 133 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 64 U + 64 V recon mismatches). GREEN (`green_p3_8v_l6.log`, P3-8v focus: 7 cases / 820 assertions; `green_p3_8v_p3_8m_l6.log`, P3-8m focus: 7 cases / 707 assertions). Full l6 (`green_p3_8v_l6_full.log`): 711/711 cases, 1,517,801 assertions (was 704/704, 1,516,981 at P3-8u), 48.1 s. Other suites (`suites_after_p3_8v.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8v.py` 94 cases plus 8 determinism re-checks, `cases=94 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8u CLI `av1_gpu_cli_p3_8u.exe`, new = P3-8v CLI `av1_gpu_cli_p3_8v.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 40 changed streams = 34 HBD 4:2:0 grid streams (10-bit 15: grid80x80 3,153 -> 3,153 B, grid72x72 2,575 -> 2,578 B, grid72x88 3,072 -> 3,072 B, grid128x96 5,995 -> 5,990 B, grid96x80 3,524 -> 3,524 B, grid80x96 3,672 -> 3,672 B, grid96x96 4,108 -> 4,109 B, grid72x104 4,396 -> 4,398 B, grid104x88 3,984 -> 3,983 B, grid88x88 3,365 -> 3,365 B, grid88x80 3,258 -> 3,258 B, grid72x80 2,968 -> 2,970 B, grid72x96 3,488 -> 3,489 B, grid88x96 3,787 -> 3,788 B, grid96x88 3,656 -> 3,656 B; 12-bit 19: grid80x80 3,263 -> 3,262 B, grid72x72 2,686 -> 2,701 B, grid88x72 2,965 -> 2,985 B, grid72x88 3,219 -> 3,219 B, grid128x96 6,294 -> 6,298 B, grid96x80 3,624 -> 3,631 B, grid80x96 3,817 -> 3,808 B, grid96x96 4,258 -> 4,261 B, grid104x72 3,506 -> 3,518 B, grid72x104 4,521 -> 4,493 B, grid104x88 4,114 -> 4,118 B, grid88x88 3,494 -> 3,505 B, grid88x80 3,390 -> 3,400 B, grid72x80 3,122 -> 3,121 B, grid80x72 2,856 -> 2,865 B, grid72x96 3,691 -> 3,686 B, grid96x72 3,227 -> 3,244 B, grid88x96 3,953 -> 3,958 B, grid96x88 3,754 -> 3,761 B) plus the 6 explicit HBD CFL targets (target16_10_43 747 -> 742 B, target16_10_zeroU 745 -> 743 B, target8_10_32 556 -> 553 B, target16_10_coded 767 -> 767 B, target16_12_43 779 -> 774 B, target8_12_32 608 -> 604 B; every target recon changed, luma SSE unchanged); 54 controls byte-identical: HBD 4:2:0 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192 at 10 and 12 bit), 6 HBD 4:2:0 grids where the searched CFL candidate loses on every leaf (10-bit 88x72, 104x72, 104x104, 80x72, 96x72; 12-bit 104x104), all 8-bit streams (4:2:0/4:4:4/4:2:2/mono), HBD 4:4:4/4:2:2/monochrome grids, and 8-bit and HBD lossless. Determinism bytes: grid80x80_C420p10 3,153; grid72x72_C420p10 2,578; grid128x96_C420p10 5,990; grid80x80_C420p12 3,262; target16_10_43 742; target8_10_32 553; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444 8,930. No committed artifact changed. Gates: Release CTest 25/25 in 325.69 s (`ctest_release_p3_8v.log`); Debug ASan CTest 25/25 in 2179.95 s (`ctest_asan_p3_8v.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8v.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8v.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8v.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8v.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8v.log`; doc unchanged); proof part 3 936 cases / 580.1 s (`size3_run_p3_8v.log`; per-run logs `size3_*_p3_8v.log`), part 4 1,392 cases / 882.0 s (`size4_run_p3_8v.log`; per-run logs `size4_*_p3_8v.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8v.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8v.log`).
- CFL chroma search on the HBD (10/12-bit) 4:4:4 keyframe 8x8 and 16x16 lossy leaves (P3-8w) (2027-01-02): the P3-8u mapped 4:4:4 CFL candidate now runs on the HBD (10/12-bit) 4:4:4 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483); the HBD 4:4:4 64x64 leaf keeps cfl_allowed 0 and the HBD 4:2:2 leaves stay independent-only. `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+15): `mdc::cflLuma444Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)`, the HBD twin of the P3-8u mapped `cflLuma444Lbd`: every uint16 luma reconstruction sample enters the AC buffer at Q3 (`input[i] << 3`, no subsampling; 4095 << 3 = 32760 fits int16) with rows at `kCflBufLine`; `subtractAverage` then removes the block average. `cflPredictHbd`, `cflLumaSubsampling420Hbd`, `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+72 / -48): `cflSearchHbd420<DB>` is renamed `cflSearchHbd<DB>` and takes a trailing `bool chroma444` before the result pointer. AC: `chroma444` selects `mdc::cflLuma444Hbd(lumaRecon, lumaStride, acQ3, DB, DB)` (the mapped full-resolution uint16 luma at Q3) and otherwise keeps `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)`; `subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4)` (DB = 16 uses num_pel_log2 8). The forward/inverse tx sizes generalize to TX_4X4 (DB = 4, `fwdTxfm2d4x4N2`), TX_8X8 (DB = 8) and TX_16X16 (DB = 16), both through `highbdFwdTxfmHb` for DB > 4, and `txbEstimateCoeffBits` uses the matching `txSizeInt`/`txSizeUv`; `CflHbdResult` arrays grow from 64 to 256 entries so the DB = 16 copy of `qc`/`dq`/`pred` fits. `chooseKeyframeChroma420Hb<DB>` now runs the CFL block for `DB == 8 || DB == 16` whenever `lumaRecon != nullptr` (dropping the `!chroma444` gate): the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). The `getIntraUvFastRate` block size is `BLOCK_16X16`/16 when `DB == 16 || !chroma444` and `BLOCK_8X8`/8 for the 4:4:4 8x8 leaf. In `encodeFrameKeyframeGridHbd10Q` the 4:4:4 8x8/16x16 call sites now pass the leaf's `lumaRec` (stride 8/16) instead of the defaults; the 4:2:0 calls are unchanged apart from the rename. The already generic emission writes `entropy::writeCflAlphas` for the 4:4:4 choice where `chosenUv == UV_CFL_PRED` and reconstructs from the search's `qc`/`pred` with DCT_DCT. Emission: the 4:4:4 leaf UV mode symbol already uses `cfl_allowed = 1` (`rd_cost.c:483`); the 16x16 and 8x8 leaf writers already emitted `entropy::writeCflAlphas` after `writeUvMode` whenever the chosen UV mode is `UV_CFL_PRED` (generic `chromaChosen || chroma444Chosen` branch, used since P3-8v), before `writeUvAngleDelta`, and the 4:4:4 reconstruction path emits each plane's coefficients with `uv2y(UV_CFL_PRED) = DC_PRED`, DCT_DCT and the search's reconstructed prediction. The 4:2:0 HBD path, all 8-bit paths, HBD 4:2:2/monochrome leaves and the HBD 4:4:4 64x64 leaves are byte-identical. Named deviation / mapping note: the reference hardcodes 4:2:0 luma subsampling (`intra_prediction.c:421-431` 8-bit, `:437-445` HBD), so the HBD 4:4:4 AC input is a mapped extension exactly parallel to the P3-8u 8-bit mapping: every full-resolution uint16 luma sample enters at Q3 (`luma << 3`, fitting int16 for 10 and 12 bit) and `subtractAverage` removes the block average with `num_pel_log2 = 2 * log2(db)` (db 8 -> 6, 16 -> 8); prediction is the reference `svt_cfl_predict_hbd_c` at the live bit depth (`cfl_c.c:45-58`), the alpha search is `md_cfl_rd_pick_alpha` (`product_coding_loop.c:3500-3631`), and the comparison with the independent winner is `check_best_indepedant_cfl` (:3850-3958). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:2:2 leaves, the HBD 4:4:4 64x64 leaf (`cfl_allowed = 0`) and lossless leaves. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+264): new `CflTarget444Hbd` struct and `cflTarget444Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace beside `cflTarget420Hbd`: flat mid-grey 4:4:4 chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC as `uint16 luma << 3` with average subtraction `num_pel_log2 = 2 * log2(db)` (8 -> 6, 16 -> 8, 64 -> 12), target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8w cases at the end of the file: (1) 10-bit 4:4:4 16x16 CFL on 80x80 leaf 9 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs 0/0, 256 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 4:4:4 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 64 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`); (5) flat 4:4:4 chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 4:4:4 16x16 CFL with alphas U +3 / V -3 (`signs == 6`, `idx == 0x22`, eobs 0/0, 256 chroma samples per plane diff 0). Fix-forward: the first 12-bit draft used U +4 / V -3 and failed after the implementation because `md_cfl_rd_pick_alpha`'s reference early exit (`c > itr_th (2) && progress < c`, `product_coding_loop.c:3566-3568`) can stop before U `c = 3` on the 12-bit 16x16 block, selecting U alpha 0 / V alpha 3 (`cflIdx` 0x02) with a coded U residual; the 12-bit fixture now uses alphas inside `itr_th` reach and a comment records that reference search behavior. The 10-bit 16x16 case still reaches `c = 3` and pins U +4. No existing P3-8r/P3-8t/P3-8v test was changed. RED (`red_p3_8w_l6.log`, unmodified P3-8v pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 2,003 assertions, 962 passed / 1,041 failed. The 2 passes are the flat-chroma control (the old HBD 4:4:4 leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD 4:4:4 leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 292 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 196 U + 91 V recon mismatches); zero-sign U 200 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 196 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 101 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 52 U + 44 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 445 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 246 U + 194 V recon mismatches). GREEN (`green_p3_8w_l6.log`, P3-8w focus: 7 cases / 2,003 assertions; `green_p3_8w_rtv_l6.log`, P3-8r/P3-8t/P3-8v focus: 27 cases / 2,974 assertions). Full l6 (`green_p3_8w_l6_full.log`): 718/718 cases, 1,519,804 assertions (was 711/711, 1,517,801 at P3-8v), 48.3 s. Other suites (`suites_after_p3_8w.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8w.py` 125 cases plus 8 determinism re-checks, `cases=125 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8v CLI `av1_gpu_cli_p3_8v.exe`, new = P3-8w CLI `av1_gpu_cli_p3_8w.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 60 changed streams = 54 HBD 4:4:4 grid streams (10-bit 27: grid80x80 9,017 -> 9,018 B, grid96x80 10,558 -> 10,561 B, grid72x80 8,049 -> 8,048 B, grid88x80 9,476 -> 9,471 B, grid80x96 10,539 -> 10,538 B, grid96x96 12,163 -> 12,166 B, grid88x72 8,423 -> 8,416 B, grid72x88 8,441 -> 8,439 B, grid96x72 9,554 -> 9,552 B, grid88x88 9,869 -> 9,860 B, grid104x88 13,374 -> 13,378 B, grid72x72 7,256 -> 7,255 B, grid104x72 11,920 -> 11,919 B, grid72x104 12,694 -> 12,697 B, grid128x96 17,140 -> 17,144 B, grid80x72 7,993 -> 7,991 B, grid96x88 10,982 -> 10,985 B, grid88x96 11,017 -> 11,009 B, grid72x96 9,405 -> 9,408 B, grid104x80 12,937 -> 12,947 B, grid80x88 9,416 -> 9,413 B, grid88x104 14,411 -> 14,394 B, grid72x112 13,211 -> 13,212 B, grid112x72 12,064 -> 12,063 B, grid80x104 13,850 -> 13,844 B, grid112x80 13,412 -> 13,416 B, grid80x112 14,588 -> 14,584 B; 12-bit 27: grid80x80 9,213 -> 9,303 B, grid96x80 10,838 -> 10,910 B, grid72x80 8,297 -> 8,358 B, grid88x80 9,753 -> 9,884 B, grid80x96 10,847 -> 10,886 B, grid96x96 12,572 -> 12,622 B, grid88x72 8,584 -> 8,733 B, grid72x88 8,725 -> 8,773 B, grid96x72 9,742 -> 9,814 B, grid88x88 10,200 -> 10,295 B, grid104x88 13,716 -> 13,736 B, grid72x72 7,419 -> 7,445 B, grid104x72 12,019 -> 12,043 B, grid72x104 12,826 -> 12,872 B, grid128x96 17,661 -> 17,649 B, grid80x72 8,134 -> 8,202 B, grid96x88 11,319 -> 11,382 B, grid88x96 11,406 -> 11,506 B, grid72x96 9,806 -> 9,845 B, grid104x80 13,225 -> 13,246 B, grid80x88 9,674 -> 9,743 B, grid88x104 14,582 -> 14,678 B, grid72x112 13,344 -> 13,381 B, grid112x72 12,267 -> 12,301 B, grid80x104 13,992 -> 14,000 B, grid112x80 13,765 -> 13,802 B, grid80x112 14,713 -> 14,767 B) plus 6 explicit mapped HBD 4:4:4 CFL targets (target444_16_10_43 749 -> 741 B, target444_16_10_zeroU 745 -> 742 B, target444_8_10_32 556 -> 552 B, target444_16_10_coded 791 -> 790 B, target444_16_12_33 781 -> 774 B, target444_8_12_32 609 -> 604 B; every target recon changed, luma SSE unchanged); 65 controls byte-identical: HBD 4:4:4 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128 and the 104x104 layout at 10 and 12 bit), 30 HBD 4:2:0 grid streams (15 at 10-bit and 15 at 12-bit; the HBD 4:2:0 path is unchanged by P3-8w), 8-bit 4:4:4/4:2:0/4:2:2/monochrome grids, HBD 4:2:2/monochrome grids, and HBD and 8-bit lossless. Determinism bytes: grid80x80_C444p10 9,018; grid72x72_C444p10 7,255; grid128x96_C444p10 17,144; grid80x80_C444p12 9,303; target444_16_10_43 741; target444_8_10_32 552; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444 8,930. No committed artifact changed. Gates: Release CTest 25/25 in 327.11 s (`ctest_release_p3_8w.log`); Debug ASan CTest 25/25 in 2160.04 s (`ctest_asan_p3_8w.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8w.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8w.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8w.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8w.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8w.log`; doc unchanged); proof part 3 936 cases / 584.2 s (`size3_run_p3_8w.log`; per-run logs `size3_*_p3_8w.log`), part 4 1,392 cases / 858.3 s (`size4_run_p3_8w.log`; per-run logs `size4_*_p3_8w.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8w.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8w.log`).
- independent chroma UV mode search on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8x) (2027-01-02): the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves now run the mapped independent chroma UV mode search (previously fixed UV_DC_PRED) instead of emitting one DC_PRED TX_8X16 / TX_4X8 TU per plane; the 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL is not searched on 4:2:2. `src/l6_pipeline/pipeline.cpp` (+366 / -6): new `KeyframeChromaChoiceRectT<CW, CH>` struct beside `KeyframeChromaChoiceT<DB>` carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` with `CW * CH` entries (128 for the 16x16 leaf's 8x16 chroma block, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422<CW, CH, LB>(g, px, py, lumaRow, hasTop, hasLeft)` after `chooseKeyframeChroma420`: the chroma block sits at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; `haveTR`/`haveBL` come from `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` at the luma `px, py, LB` and the counts are clamped to the chroma block and frame edge (`nTR = min(CW, g.cw - (uvX + CW))`, `nBL = min(CH, g.ch - (uvY + CH))`, `nTop = CW`, `nLeft = CH`; mapped luma 8x8/16x16 availability). The neighbour UV modes come from `g.uvModeAbove[uvmiCol]` / `g.uvModeLeft[uvmiRow]` through `intra::uv2y`. The candidate set and search mirror the 4:2:0 search: 61 candidates (13 UV modes `UV_DC_PRED`..`UV_PAETH_PRED`, 7 angle deltas `-3`..`+3` for the eight directional `UV_V_PRED`..`UV_D67_PRED`), fast loop `analysis::variance8x16` (LB = 16) or `analysis::variance4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsUv` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (TX_4X8), `txbEstimateCoeffBits` (`txSizeInt` = `txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = the UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and cost `RDCOST(g.txtLambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<` (ties keep the earlier candidate). Wiring: `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!g.monochrome && g.chroma422 && g.txtTables != nullptr` into `KeyframeChromaChoiceRectT<8, 16>` / `<4, 8>`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise. The chosen UV mode and angle feed `writeUvMode` and `writeUvAngleDelta` (the condition gains `chroma422Chosen`; CFL alphas stay limited to the 4:2:0/4:4:4 CFL paths). The chosen 4:2:2 path updates `g.uvModeAbove`/`g.uvModeLeft` for the chroma mi units (2x4 for the 8x16 block, 1x2 for the 4x8 block), stores `coeffs[idx * 2048 + i]` (i < 128 or i < 32) and the eob, emits `writeBlockCoeffs(..., g.uscan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., g.uscan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs 8x16/4x8 chroma from `predU`/`predV`, and returns; the old 4:2:2 DC fallback loops remain the `else` path. Emission: the 4:2:2 leaf UV mode and angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8) symbols with the chosen independent mode and angle; the chroma coefficient writer uses the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` path and the UV-derived tx type. The 4:2:2 64x64 leaf fallback (`UV_DC_PRED`, two TX_32X32 TUs per plane), all 4:2:0 and 4:4:4 leaves, HBD 4:2:2/4:4:4/4:2:0/monochrome leaves, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor and independent-mode search (`enc_intra_prediction.c:442-443` ss_x = ss_y = 1, `product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path. The mapped chroma availability is the luma 8x8/16x16 `have_tr`/`have_bl` decision because `svt_aom_intra_has_top_right` and `svt_aom_intra_has_bottom_left` keep the same plane_bw/bh ratios at 4:2:2 (`intra_prediction.c:705-761`, `:967-1035`), with counts clamped to the chroma block size and frame edge (`reconintra.c:1739-1754`, `:1804-1820`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL is not searched on the 4:2:2 leaves yet; the 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+762 / -10): `runWalk` gains trailing `bool chroma444 = false, bool chroma422 = false` (4:2:2 sets `cw = W / 2`, `ch = H`, `chromaSlots = 2`); `ReadCtx` gains `bool chroma422` and scans `uscan8x16[128]` / `uscan4x8[32]`; `readBack` gains the trailing 4:2:2 flags. `ReadCtx::leaf`'s 4:2:2 read-back decodes b == 64 as two TX_32X32 TUs per plane stacked vertically (BLOCK_32X64, DC_PRED, uscan32, coeffs `((idx * 2 + tuIdx) * 1024) + i`), b == 16 as one TX_8X16 TU per plane (BLOCK_8X16, searched uvDir, uscan8x16, coeffs `idx * 2048 + i` i < 128) and b == 8 as one TX_4X8 TU per plane (BLOCK_4X8, searched uvDir, uscan4x8, coeffs `idx * 2048 + i` i < 32), checking eob/coeffs/chromaEnergy. New `ChromaTarget422` struct and `chromaTarget422(W, H, px, py, uvMode, angle, cornerDelta = 0, uBase = nullptr, vBase = nullptr, patchW = 1, patchH = 1)` beside `cflTarget420`: a base 4:2:2 walk establishes the reconstructed neighbour edges, the target leaf's chroma block is `lumaB / 2 x lumaB` at half-width/full-height coordinates, the helper mirrors the luma 8x8/16x16 top-right/bottom-left tables and the chroma frame-edge clamps, the prediction is `buildIntraPredictorsUv` at that block size, and the target chroma is the optional base plane (steep gradient `x * 25 + y * 7 + 29`, or `y * 25 + x * 7 + 29` for H) overwritten with the predictor, plus an optional `patchW x patchH` +160 patch at the top-left. Seventeen new cases: 16x16 (V on the steep horizontal gradient, H on the steep vertical gradient, PAETH, angle -3, coded residual V + 4x4 +160 patch on the steep horizontal base, flat 4:2:2 chroma DC control, TR D45 on a non-rightmost leaf, BL D203 on a left-column leaf) and 8x8 (V, H, PAETH, angle -3, coded residual V + 2x2 +160 patch, flat DC control, TR D45, BL D203), plus a 4:2:2 64x64 leaf control that keeps UV_DC_PRED. Fix-forward: the first H fixture used the horizontal gradient `x * 25 + y * 7 + 29` and the first 16x16 coded-residual fixture used the default shallow 4:2:2 base (`x * 7 + y * 3 + 29`); both failed after the implementation because the exact copy's candidate SSE was zero but the frame-start default `txb_skip_cdf` makes the all-zero TX_8X16 chroma estimate about 3,243 units per plane (on the 16x16 residual fixture UV_DC_PRED won RD 23,399,760 vs 24,814,477 at the shallow base). The H fixture now uses the steep mirror gradient `y * 25 + x * 7 + 29` and both coded-residual fixtures use the steep horizontal base `x * 25 + y * 7 + 29` with the 4x4 (16x16) / 2x2 (8x8) +160 patch (comments in the tests record the RD reason). No existing P3-8i..P3-8w test was changed. RED (`red_p3_8x_l6.log`, unmodified P3-8w pipeline + final 17-test file): 17 cases, 3 passed / 14 failed, 4,784 assertions, 4,735 passed / 49 failed. The 3 passes are the flat 4:2:2 16x16 control, the flat 4:2:2 8x8 control and the 4:2:2 64x64 control (the old code already emits UV_DC_PRED there). Failures on the old code (every 4:2:2 leaf emitted UV mode 0 with DC_PRED residuals): 16x16 V 4 checks (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, chroma diff 144), 16x16 H 4 (`uvModes` 0 vs 2, eobs 100/100, diff 168), 16x16 PAETH 4 (`uvModes` 0 vs 12, eobs 13/13, diff 189), 16x16 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 8/8), 16x16 coded residual 1 (`uvModes` 0 != 0), 16x16 TR 4 (`uvModes` 0 vs 3, eobs 19/19, diff 208), 16x16 BL 4 (`uvModes` 0 vs 7, eobs 27/27, diff 203); 8x8 V 4 (`uvModes` 0 vs 1, eobs 7/7, diff 48), 8x8 H 4 (`uvModes` 0 vs 2, eobs 3/3, diff 4), 8x8 PAETH 3 (`uvModes` 0 vs 12, eobs 5/5), 8x8 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 4/4), 8x8 coded residual 1 (`uvModes` 0 != 0), 8x8 TR 4 (`uvModes` 0 vs 3, eobs 6/6, diff 51), 8x8 BL 4 (`uvModes` 0 vs 7, eobs 14/14, diff 56). GREEN (`green_p3_8x_l6.log`, P3-8x focus: 17 cases / 4,784 assertions). Full l6 (`green_p3_8x_l6_full.log`): 735/735 cases, 1,524,588 assertions (was 718/718, 1,519,804 at P3-8w), 49.0 s. Other suites (`suites_after_p3_8x.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8x.py` 85 cases plus 9 determinism re-checks, `cases=85 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8w CLI `av1_gpu_cli_p3_8w.exe`, new = P3-8x CLI `av1_gpu_cli_p3_8x.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 34 changed streams = 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,975 -> 4,901 B, grid96x80 5,827 -> 5,659 B, grid72x80 4,573 -> 4,498 B, grid88x80 5,291 -> 5,149 B, grid80x96 5,864 -> 5,729 B, grid96x96 6,804 -> 6,581 B, grid88x72 4,686 -> 4,574 B, grid72x88 4,807 -> 4,709 B, grid96x72 5,183 -> 5,018 B, grid88x88 5,529 -> 5,359 B, grid104x88 7,527 -> 7,343 B, grid72x72 4,128 -> 4,085 B, grid104x72 6,536 -> 6,454 B, grid72x104 7,164 -> 7,148 B, grid128x96 9,497 -> 9,283 B, grid80x72 4,422 -> 4,346 B, grid96x88 6,123 -> 5,900 B, grid88x96 6,198 -> 6,004 B, grid72x96 5,337 -> 5,217 B, grid104x80 7,235 -> 7,102 B, grid80x88 5,240 -> 5,111 B, grid88x104 8,135 -> 8,017 B, grid72x112 7,431 -> 7,413 B, grid112x72 6,891 -> 6,805 B, grid80x104 7,744 -> 7,679 B, grid112x80 7,576 -> 7,451 B, grid80x112 8,173 -> 8,120 B) plus 7 explicit 8-bit 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (target422_16_V 3,443 -> 3,379 B, target422_16_H 3,459 -> 3,379 B, target422_16_PAETH 3,521 -> 3,379 B, target422_8_V 2,631 -> 2,549 B, target422_8_H 2,638 -> 2,549 B, target422_16_V_coded 3,515 -> 3,470 B, target422_8_V_coded 2,650 -> 2,576 B; the coded targets add a +160 top-left patch; every target recon changed, luma SSE unchanged); 51 controls byte-identical: 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104, where the 64x64 leaf keeps the UV_DC_PRED TX_32X32 fallback), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,085; grid128x96_C422 9,283; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 320.24 s (`ctest_release_p3_8x.log`); Debug ASan CTest 25/25 in 2197.94 s (`ctest_asan_p3_8x.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8x.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8x.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8x.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8x.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8x.log`; doc unchanged); proof part 3 936 cases / 563.5 s (`size3_run_p3_8x.log`; per-run logs `size3_*_p3_8x.log`), part 4 1,392 cases / 865.6 s (`size4_run_p3_8x.log`; per-run logs `size4_*_p3_8x.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8x.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8x.log`).
- mapped CFL chroma search on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8y) (2027-01-02): the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves now also test the CFL candidate (UV_CFL_PRED with searched alphas) against the mapped independent winner; the 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback. `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+8 / +15): new `mdc::cflLumaSubsampling422Lbd(input, input_stride, output_q3, width, height)`, the mapped 4:2:2 CFL AC input (ss_x = 1, ss_y = 0): for each row, every chroma column takes the average of its two horizontal luma samples at Q3 (`(input[2 * i] + input[2 * i + 1]) << 2`) into `output_q3` at stride `kCflBufLine`; the caller then runs the landed `subtractAverage` over the CW x CH chroma block (round_offset `(CW * CH) >> 1`, `num_pel_log2` = log2(CW * CH)). The pinned reference only carries the 4:2:0 luma subsampling (`intra_prediction.c:421-443`), so this has the same mapped-extension status as the P3-8u 4:4:4 AC input. `src/l6_pipeline/pipeline.cpp` (+246 / -14): `KeyframeChromaChoiceRectT<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422<CW, CH, LB>` gains trailing `const std::uint8_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 AC via `mdc::cflLumaSubsampling422Lbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictLbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, 8, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (LB = 16, TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (LB = 8, TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb` / `kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), and `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL, `check_best_indepedant_cfl` :3850-3958), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the 4:2:2 call sites in `encodeKeyframeGridLeaf16` / `encodeKeyframeGridLeaf8` pass `lumaRec, 16` / `lumaRec, 8`; the `writeCflAlphas` call now takes `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` (16x16 after the UV mode; 8x8 under `chromaChosen || chroma444Chosen || chroma422Chosen`). The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: the 4:2:2 leaf UV mode/angle symbols already carry `cfl_allowed = 1`; on a CFL win `writeCflAlphas` writes the joint sign and the nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` (16x16 leaf) or `TX_4X8`/`BLOCK_4X8` (8x8 leaf) `writeBlockCoeffs` call with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the 4:2:2 leaf emits the independent winner exactly as at P3-8x. 4:2:0, 4:4:4, HBD, monochrome, lossless, the 4:2:2 64x64 fallback and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 luma subsampling for CFL (`intra_prediction.c:421-443`) and hardcodes 4:2:0 chroma geometry in its CFL alpha search / independent search (`product_coding_loop.c:3500-3631`, `:7466-7734`), so the 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The 8-bit 4:2:2 64x64 leaf (two TX_32X32 chroma TUs per plane) keeps its UV_DC_PRED fallback and does not search CFL. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; HBD 4:2:2 and the full reference-shaped HBD full-RD low-delay P decision remain open. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+263): new `CflTarget422` struct and `cflTarget422(W, H, px, py, alphaU, alphaV, yOverride = nullptr, cornerDelta = 0, patchW = 1, patchH = 1)` beside `cflTarget444`: a first 4:2:2 walk with a flat-128 chroma base establishes the target leaf's luma reconstruction, the mapped 4:2:2 AC input is the horizontal pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact CFL prediction `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional top-left patch. Six new pipeline cases: 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays 128), 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch, eobs > 0, DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, and a 4:2:2 64x64 leaf CFL control (`uvModes` != UV_CFL_PRED, `cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+39): one primitive case `P3-8y mapped cfl_luma_subsampling_422: horizontal pair average at Q3` checking the 8x16 (16x16 luma leaf) and 4x8 (8x8 luma leaf) outputs plus the untouched samples outside the written region. No existing P3-8i..P3-8x test was changed. RED: first a compile-failure RED on the old tree (`red_p3_8y_step1_build.log`): the new primitive test fails with `error C2039: 'cflLumaSubsampling422Lbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1219)` and `(1234)`. After adding only the primitive (`green_p3_8y_primitive.log`: 1 case, 6 assertions passed), the behavioural RED on the unmodified P3-8x pipeline + final test file (`red_p3_8y_l6.log`): 7 cases, 3 passed / 4 failed, 1,537 assertions, 94 failed. The 3 passes are the primitive test, the flat 4:2:2 16x16 control and the 4:2:2 64x64 control; the four CFL cases fail on the old code (old 4:2:2 leaves emitted the independent winner UV_DC_PRED with no CFL): 16x16 CFL 26 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` 5/5 vs 0/0, 21 reconU sample mismatches), 16x16 zero-sign U 25 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` 5 vs 0, 21 reconV sample mismatches; U flat 128 matched), 8x8 CFL 40 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` 5/5 vs 0/0, 26 reconU + 9 reconV sample mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0). GREEN (`green_p3_8y_l6.log`, P3-8y focus: 7 cases / 1,537 assertions). Full l6 (`green_p3_8y_l6_full.log`): 742/742 cases, 1,526,125 assertions (was 735/735, 1,524,588 at P3-8x), 50.4 s. Other suites (`suites_after_p3_8y.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8y.py` 89 cases plus 12 determinism re-checks, `cases=89 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8x CLI `av1_gpu_cli_p3_8x.exe`, new = P3-8y CLI `av1_gpu_cli_p3_8y.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 31 changed streams = all 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,901 -> 4,901 B, grid96x80 5,659 -> 5,657 B, grid72x80 4,498 -> 4,500 B, grid88x80 5,149 -> 5,151 B, grid80x96 5,729 -> 5,728 B, grid96x96 6,581 -> 6,575 B, grid88x72 4,574 -> 4,580 B, grid72x88 4,709 -> 4,708 B, grid96x72 5,018 -> 5,021 B, grid88x88 5,359 -> 5,359 B, grid104x88 7,343 -> 7,345 B, grid72x72 4,085 -> 4,089 B, grid104x72 6,454 -> 6,456 B, grid72x104 7,148 -> 7,147 B, grid128x96 9,283 -> 9,280 B, grid80x72 4,346 -> 4,348 B, grid96x88 5,900 -> 5,900 B, grid88x96 6,004 -> 5,991 B, grid72x96 5,217 -> 5,217 B, grid104x80 7,102 -> 7,102 B, grid80x88 5,111 -> 5,113 B, grid88x104 8,017 -> 8,014 B, grid72x112 7,413 -> 7,415 B, grid112x72 6,805 -> 6,807 B, grid80x104 7,679 -> 7,689 B, grid112x80 7,451 -> 7,451 B, grid80x112 8,120 -> 8,124 B) plus 4 explicit mapped 4:2:2 CFL targets whose target leaf chroma is the exact CFL prediction built from the leaf's luma reconstruction (cfl422_16 733 -> 727 B, cfl422_16_zeroU 730 -> 727 B, cfl422_16_coded 764 -> 762 B with a +40 top-left 4x4 patch, cfl422_8 541 -> 537 B; every CFL target recon changed, luma SSE unchanged: 832,642 for the 16x16 targets and 824,795 for the 8x8 target); 58 controls byte-identical: the 7 P3-8x explicit 8-bit 4:2:2 independent-predictor targets (target422_16_V/H/PAETH 3,379 B, target422_8_V/H 2,549 B, target422_16_V_coded 3,470 B, target422_8_V_coded 2,576 B; the independent exact copy still beats CFL), 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,089; grid128x96_C422 9,280; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; cfl422_16 727; cfl422_16_coded 762; cfl422_8 537; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 328.04 s (`ctest_release_p3_8y.log`); Debug ASan CTest 25/25 in 2165.67 s (`ctest_asan_p3_8y.log`; pre-existing `golden_gen` link/compile errors `golden_a3w` `IMPLIES` in `asan_build_p3_8y.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8y.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8y.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8y.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8y.log`; doc unchanged); proof part 3 936 cases / 575.5 s (`size3_run_p3_8y.log`; per-run logs `size3_*_p3_8y.log`), part 4 1,392 cases / 870.7 s (`size4_run_p3_8y.log`; per-run logs `size4_*_p3_8y.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8y.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8y.log`).
- mapped independent chroma UV mode search on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8z) (2027-01-02): the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves now run the mapped independent chroma UV mode search (previously fixed UV_DC_PRED) instead of emitting one DC_PRED TX_8X16 / TX_4X8 TU per plane; the HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL is not searched on HBD 4:2:2. `src/l9_analysis/temporal_filter.h` / `src/l9_analysis/temporal_filter.cpp` (+10 / +25): two verbatim reference `HIGHBD_VAR` instances, `highbd10Var8x16` (`HIGHBD_VAR(8, 16)`, `svt_psnr.c:176`) and `highbd10Var4x8` (`HIGHBD_VAR(4, 8)`, `svt_psnr.c:179`) - the `fn_ptr->vf_hbd_10` targets for the 8x16 / 4x8 chroma blocks of the HBD 4:2:2 16x16 / 8x8 luma leaves (`BLOCK_8X16` / `BLOCK_4X8`). Both reuse the landed `highbd10VarCore` accumulation and `ROUND_POWER_OF_TWO` dispatch shifts (`*sse = (sseLong + 8) >> 4`, `sum = (sumLong + 2) >> 2`, `var = sse - sum * sum / (W * H)` clamped at 0). `src/l6_pipeline/pipeline.cpp` (+368 / -8): new `KeyframeChromaChoiceRectHb<CW, CH>` struct carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` (`CW * CH` entries: 128 for the 16x16 leaf's 8x16 chroma, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422Hb<CW, CH, LB>(me, lambda, qt, scan, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, lumaRow, bd, aboveUv, leftUv, out)` after `chooseKeyframeChroma420Hb`: chroma at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; mapped luma 8x8/16x16 availability via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, LB, 0, 0, width, height)` clamped to `cw`/`ch`; neighbour UV modes passed from `uvModeAbove[(px / 2) / 4]`/`uvModeLeft[py / 4]` through `intra::uv2y`. Candidate set and search mirror the 4:2:0 HBD search: 61 candidates (13 UV modes, 7 angle deltas for the eight directional modes), fast loop `analysis::temporal::highbd10Var8x16` (LB = 16) or `highbd10Var4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsHigh` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `highbdFwdTxfmHb`/`quantizeFpHb` with `scan8x16` / `scan4x8` and `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` with `TxSize::TX_4X8` (TX_4X8), `txbEstimateCoeffBits` (`txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and `RDCOST(lambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<`. Wiring: the HBD 16x16 and 8x8 lossy leaf lambdas run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!monochrome && chroma422 && txtTables`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise; the chosen UV mode and angle feed `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (the condition gains `chroma422Chosen`). The chosen 4:2:2 path updates `uvModeAbove`/`uvModeLeft` (2x4 chroma mi for 8x16, 1x2 for 4x8), emits `writeBlockCoeffs(..., scan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., scan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs the 8x16/4x8 chroma from `predU`/`predV`, and returns; the old HBD 4:2:2 DC fallback remains the `else` path. The HBD 4:2:2 64x64 leaf (two TX_32X32 TUs per plane) keeps its `UV_DC_PRED` fallback; CFL is not searched on HBD 4:2:2. Emission: HBD 4:2:2 leaf UV mode/angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8); chroma coefficients use the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path and the UV-derived tx type, and reconstruction comes from the search `predU`/`predV`. The HBD 4:2:2 64x64 fallback, the HBD 4:2:0/4:4:4/monochrome leaves, every 8-bit stream, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling (ss_x = ss_y = 1, `enc_intra_prediction.c:442-443`) and 4:2:0 chroma geometry in `search_best_independent_uv_mode` (`product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path; the two highbd_10 variance instances it consumes (`HIGHBD_VAR(8, 16)`, `HIGHBD_VAR(4, 8)`) are verbatim reference instances. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback, and CFL remains unsearched on the HBD 4:2:2 leaves. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+433 / -9): `runTxt` gains a trailing `chroma422` flag after `chroma444` and the 4:2:2 chroma height `H`; `readHbdChromaTile` gains a `chroma422` mode that reads the 4:2:2 chroma layout: a 64x64 leaf as two `TX_32X32`/`BLOCK_32X64` TUs per plane stacked vertically, a 16x16 leaf as one `TX_8X16`/`BLOCK_8X16` TU per plane and an 8x8 leaf as one `TX_4X8`/`BLOCK_4X8` TU per plane, at half-width/full-height coordinates with `uv2y(uvMode)` and the default rectangular scans. New `fillChroma422Hbd` and `HbdChromaTarget422` / `hbdChromaTarget422(W, H, px, py, uvMode, angle, cornerDelta, bd, expectedLeaves, uBase, vBase, patchW, patchH)` builder: a first 4:2:2 walk establishes the reconstructed 4:2:2 chroma edges and neighbour UV modes (mapped luma 8x8/16x16 availability tables and frame-edge clamps); the target 8x16 / 4x8 chroma block is the exact independent predictor of those edges. Nine new cases: 10-bit 16x16 leaf UV_V_PRED vertical copy (exact 8x16 recon match), 16x16 UV_H_PRED horizontal copy, 16x16 UV_PAETH_PRED copy, 16x16 UV_V_PRED angle delta +3, 16x16 coded residual under UV_V_PRED with a +192 2x2 corner patch (eobsU/eobsV > 0, TX_8X16), 10-bit 8x8 leaf UV_V_PRED vertical copy (exact 4x8 recon match), 12-bit 16x16 leaf UV_V_PRED vertical copy, flat 4:2:2 chroma keeping UV_DC_PRED, and a 4:2:2 64x64 leaf control keeping UV_DC_PRED. `src/l9_analysis/tests/test_temporal.cpp` (+91): new case `l9 temporal highbd10Var8x16 and highbd10Var4x8 instances` with an independent oracle, poison-carrier windows, zero-residual and constant-offset checks (sse 200 for 128 samples x 25 and 50 for 32 samples x 25) for both new variance instances. No existing P3-8i..P3-8y test was changed. RED: first a compile-failure RED for the l9 primitives (`red_p3_8z_l9_step1_build.log`): `error C2039: 'highbd10Var8x16': is not a member of 'analysis::temporal'` and `'highbd10Var4x8'` plus `error C3861` at `test_temporal.cpp(2320)`, `(2321)`, `(2353)`, `(2360)`, `(2367)`; after adding the l9 primitives (`green_p3_8z_l9_primitive.log`: 1 case, 16 assertions passed), the behavioural RED on the unmodified P3-8y pipeline + final l6 test file (`red_p3_8z_l6.log`): 9 cases, 2 passed / 7 failed, 871 assertions, 22 failed. The 2 passes are the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the seven searched families fail on the old code (old HBD 4:2:2 leaves emitted UV_DC_PRED with TX_8X16/TX_4X8 DC residuals): 10-bit 16x16 V (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, 256 recon sample mismatches), 16x16 H (`uvModes` 0 vs 2, `eobsU`/`eobsV` 1/1 vs 0/0), 16x16 PAETH (`uvModes` 0 vs 12, `eobs` 7/7 vs 0/0), 16x16 angle delta (`uvModes` 0 vs 1, `uvAngles` 0 vs 3, `eobs` 38/38 vs 0/0), 16x16 coded residual (`uvModes` 0 vs != 0), 10-bit 8x8 V (`uvModes` 0 vs 1, `eobs` 7/7 vs 0/0, 64 recon sample mismatches), 12-bit 16x16 V (`uvModes` 0 vs 1, `eobs` 29/29 vs 0/0). GREEN (`green_p3_8z_l6.log`, P3-8z focus: 9 cases / 871 assertions; `green_p3_8z_l9_primitive.log`: 1 case / 16 assertions). Full l6 (`green_p3_8z_l6_full.log`): 751/751 cases, 1,526,996 assertions (was 742/742, 1,526,125 at P3-8y), 50.6 s. Full l9 (`green_p3_8z_l9_full.log`): 379/379 cases, 292,356 assertions (was 378/378, 292,340). Other suites (`suites_after_p3_8z.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), av1_cli_tests 79/79 (926,841). `probe_p3_8z.py` 81 cases plus 11 determinism re-checks, `cases=81 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8y CLI `av1_gpu_cli_p3_8y.exe`, new = P3-8z CLI `av1_gpu_cli_p3_8z.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 45 changed streams = all 27 10-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (sizes old -> new: grid80x80 5,034 -> 4,955 B, grid96x80 5,899 -> 5,723 B, grid72x80 4,620 -> 4,542 B, grid88x80 5,354 -> 5,197 B, grid80x96 5,914 -> 5,783 B, grid96x96 6,858 -> 6,636 B, grid88x72 4,747 -> 4,617 B, grid72x88 4,844 -> 4,739 B, grid96x72 5,254 -> 5,075 B, grid88x88 5,578 -> 5,388 B, grid104x88 7,583 -> 7,408 B, grid72x72 4,173 -> 4,123 B, grid104x72 6,608 -> 6,511 B, grid72x104 7,241 -> 7,218 B, grid128x96 9,576 -> 9,361 B, grid80x72 4,480 -> 4,395 B, grid96x88 6,185 -> 5,953 B, grid88x96 6,253 -> 6,044 B, grid72x96 5,375 -> 5,254 B, grid104x80 7,305 -> 7,171 B, grid80x88 5,288 -> 5,155 B, grid88x104 8,235 -> 8,105 B, grid72x112 7,506 -> 7,484 B, grid112x72 6,973 -> 6,879 B, grid80x104 7,826 -> 7,765 B, grid112x80 7,655 -> 7,523 B, grid80x112 8,261 -> 8,209 B) plus all 10 12-bit 4:2:2 grid streams (grid80x80 5,105 -> 5,060 B, grid72x72 4,270 -> 4,250 B, grid128x96 9,706 -> 9,587 B, grid96x80 5,965 -> 5,860 B, grid88x72 4,819 -> 4,761 B, grid80x96 5,998 -> 5,907 B, grid72x88 4,954 -> 4,900 B, grid96x96 6,949 -> 6,809 B, grid104x88 7,646 -> 7,544 B, grid80x112 8,287 -> 8,262 B) plus 8 explicit HBD 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (10-bit: t422b10_16_V 1,902 -> 1,844 B, t422b10_16_H 1,899 -> 1,844 B, t422b10_16_PAETH 1,904 -> 1,844 B, t422b10_8_V 1,440 -> 1,400 B, t422b10_16_V_coded 1,934 -> 1,880 B and t422b10_8_V_coded 1,451 -> 1,415 B with a +160 10-bit top-left patch; 12-bit: t422b12_16_V 1,927 -> 1,904 B, t422b12_8_V 1,490 -> 1,478 B; every target recon changed, luma SSE unchanged: 13,383,979 for the 10-bit 16x16 targets, 13,252,573 for the 10-bit 8x8 target, 214,994,666 for t422b12_16_V and 212,667,513 for t422b12_8_V); 36 controls byte-identical: 16 8-bit streams (grid80x80/72x72/128x96/88x96 4:2:2, 80x80/72x72/128x96 4:2:0, 80x80/72x72/88x96 4:4:4, 80x80/72x72 monochrome and 5 lossless streams), 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit: the HBD 4:2:2 64x64 leaf keeps UV_DC_PRED and two TX_32X32 TUs per plane) and 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72). Determinism bytes: grid80x80_C422p10 4,955; grid72x72_C422p10 4,123; grid128x96_C422p12 9,587; t422b10_16_V 1,844; t422b10_8_V 1,400; t422b10_16_V_coded 1,880; t422b12_16_V 1,904; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 321.37 s (`ctest_release_p3_8z.log`); Debug ASan CTest 25/25 in 2221.77 s (`ctest_asan_p3_8z.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8z.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8z.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8z.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8z.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8z.log`; doc unchanged); proof part 3 936 cases / 568.5 s (`size3_run_p3_8z.log`; per-run logs `size3_*_p3_8z.log`), part 4 1,392 cases / 854.2 s (`size4_run_p3_8z.log`; per-run logs `size4_*_p3_8z.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8z.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8z.log`).
- mapped CFL chroma search on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8aa) (2027-01-02): the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves now also test the CFL candidate (UV_CFL_PRED with searched alphas) against the mapped independent winner; the HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback. `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+7 / +19): new `mdc::cflLumaSubsampling422Hbd(input, input_stride, output_q3, width, height)`, the HBD twin of the mapped 4:2:2 CFL AC input: each chroma sample is the average of its two horizontal uint16 luma samples at Q3 (`(a + b) << 2`; 12-bit ceiling 4095 + 4095 = 8190, << 2 = 32760 fits int16) at stride `kCflBufLine`; the caller then runs `subtractAverage` over the CW x CH chroma block. Same mapped-extension status as the LBD 4:2:2 and the 4:4:4 AC inputs (the pinned reference only carries 4:2:0 subsampling, `intra_prediction.c:437-445`). `src/l6_pipeline/pipeline.cpp` (+245 / -14): `KeyframeChromaChoiceRectHb<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422Hb<CW, CH, LB>` gains trailing `const std::uint16_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 HBD AC via `mdc::cflLumaSubsampling422Hbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictHbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, bd, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, HBD transform `highbdFwdTxfmHb` (`TxfmParamHb`, `TX_8X16`/`TX_4X8`, `bd`, `isHbd = 1`) + `quantizeFpHb` with `scan8x16`/`scan4x8` + `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` (TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb`/`kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the HBD 4:2:2 call sites pass `lumaRec, 16` / `lumaRec, 8`; the inherited `writeCflAlphas` call gains `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` in both HBD writers. The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: on a CFL win `writeCflAlphas` writes the joint sign and nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the HBD 4:2:2 leaf emits the independent winner exactly as at P3-8z. The HBD 4:2:2 64x64 fallback, HBD 4:2:0/4:4:4/monochrome, every 8-bit stream, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 HBD luma subsampling for CFL (`intra_prediction.c:437-445`) and 4:2:0 chroma geometry in its CFL alpha search (`product_coding_loop.c:3500-3631`), so the HBD 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only uint16 luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` fallback; CFL is not allowed at 64x64 (`rd_cost.c:483`). Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; the full reference-shaped HBD full-RD low-delay P decision remains open. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+288): new `CflTarget422Hbd` struct and `cflTarget422Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta = 0, patchW = 1, patchH = 1)` builder: a first 4:2:2 walk with flat mid-grey chroma (`1 << (bd - 1)`) and `hbdLumaTileBump` establishes the target leaf's luma reconstruction; the mapped 4:2:2 AC input is the horizontal uint16 pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact HBD CFL prediction `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional 10-bit-unit scaled corner patch. Seven new pipeline cases: 10-bit 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays mid), 10-bit 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch; eobsU/eobsV > 0; DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, 12-bit 16x16 leaf CFL with alphas (4, -3) (sign 6, index 0x32; exact recon match), and a 4:2:2 64x64 leaf control never selecting CFL (`cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+53): one primitive case `P3-8aa mapped cfl_luma_subsampling_422_hbd: horizontal pair average at Q3` covering the 8x16 and 4x8 outputs, the 12-bit ceiling pair (4095 + 4095 -> 32760) and untouched samples outside the written region. No existing P3-8i..P3-8z test was changed. RED: first a compile-failure RED (`red_p3_8aa_step1_build.log`): `error C2039: 'cflLumaSubsampling422Hbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1259)`, `(1275)`, `(1285)`; after adding only the primitive (`green_p3_8aa_primitive.log`: 1 case, 7 assertions passed), the behavioural RED on the unmodified P3-8z pipeline + final l6 test file (`red_p3_8aa_l6.log`): 8 cases, 3 passed / 5 failed, 1,239 assertions, 578 failed. The 3 passes are the primitive test, the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the five CFL cases fail on the old code (old HBD 4:2:2 leaves emitted the independent winner with no CFL): 10-bit 16x16 CFL 189 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` nonzero vs 0/0, 90 recU + 94 recV mismatches), 16x16 zero-sign U 94 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` nonzero vs 0, 90 recV mismatches; U mid matched), 8x8 CFL 49 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` nonzero vs 0/0, 28 recU + 16 recV mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0), 12-bit 16x16 CFL 243 (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobs` nonzero vs 0/0, 124 recU + 114 recV mismatches). GREEN (`green_p3_8aa_l6.log`, P3-8aa focus: 8 cases / 1,239 assertions; `green_p3_8aa_primitive.log`: 1 case / 7 assertions). Full l6 (`green_p3_8aa_l6_full.log`): 759/759 cases, 1,528,235 assertions (was 751/751, 1,526,996 at P3-8z), 53.6 s. Other suites (`suites_after_p3_8aa.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (926,841). `probe_p3_8aa.py` 80 cases plus 12 determinism re-checks, `cases=80 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8z CLI `av1_gpu_cli_p3_8z.exe`, new = P3-8aa CLI `av1_gpu_cli_p3_8aa.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 49 changed streams = 26 of the 27 10-bit 4:2:2 grid streams (grid128x96 unchanged 9,361 B; grid80x80 4,955 -> 4,954 B, grid96x80 5,723 -> 5,727 B, grid72x80 4,542 -> 4,538 B, grid88x80 5,197 -> 5,197 B, grid80x96 5,783 -> 5,782 B, grid96x96 6,636 -> 6,636 B, grid88x72 4,617 -> 4,621 B, grid72x88 4,739 -> 4,737 B, grid96x72 5,075 -> 5,084 B, grid88x88 5,388 -> 5,388 B, grid104x88 7,408 -> 7,408 B, grid72x72 4,123 -> 4,124 B, grid104x72 6,511 -> 6,513 B, grid72x104 7,218 -> 7,219 B, grid80x72 4,395 -> 4,396 B, grid96x88 5,953 -> 5,956 B, grid88x96 6,044 -> 6,047 B, grid72x96 5,254 -> 5,251 B, grid104x80 7,171 -> 7,170 B, grid80x88 5,155 -> 5,152 B, grid88x104 8,105 -> 8,107 B, grid72x112 7,484 -> 7,487 B, grid112x72 6,879 -> 6,881 B, grid80x104 7,765 -> 7,765 B, grid112x80 7,523 -> 7,522 B, grid80x112 8,209 -> 8,205 B), all 10 12-bit 4:2:2 grid streams (grid80x80 5,060 -> 5,074 B, grid72x72 4,250 -> 4,270 B, grid128x96 9,587 -> 9,619 B, grid96x80 5,860 -> 5,911 B, grid88x72 4,761 -> 4,807 B, grid80x96 5,907 -> 5,933 B, grid72x88 4,900 -> 4,915 B, grid96x96 6,809 -> 6,872 B, grid104x88 7,544 -> 7,570 B, grid80x112 8,262 -> 8,276 B) plus 7 explicit HBD 4:2:2 CFL targets whose target leaf chroma is the exact HBD CFL prediction built from the leaf's luma reconstruction (10-bit: cfl422b10_16 613 -> 607 B, cfl422b10_16_zeroU 610 -> 607 B, cfl422b10_16_coded 614 -> 612 B with a +40 10-bit top-left 4x4 patch, cfl422b10_8 485 -> 481 B, cfl422b10_8_coded 498 -> 498 B (same size, different bytes; +160 10-bit patch); 12-bit: cfl422b12_16 639 -> 632 B, cfl422b12_8 514 -> 510 B; every CFL target recon changed, luma SSE unchanged: 5,192,033 for the 10-bit 16x16 targets, 5,074,176 for the 10-bit 8x8 targets, 83,725,654 for cfl422b12_16 and 81,443,177 for cfl422b12_8) plus 6 of the 8 P3-8z explicit independent-predictor 4:2:2 targets (t422b10_16_V 1,847 -> 1,844 B, t422b10_16_H 1,846 -> 1,844 B, t422b10_16_PAETH 1,847 -> 1,844 B, t422b10_16_V_coded 1,881 -> 1,881 B (same size, different bytes), t422b12_16_V 1,909 -> 1,904 B, t422b12_8_V 1,478 -> 1,479 B; the exact-copy target leaf keeps its independent mode as the P3-8z unit tests confirm, while other 8x8/16x16 leaves in those grids now test CFL and can win on them; t422b10_8_V 1,400 B and t422b10_8_V_coded 1,415 B stayed identical); 28 strict controls byte-identical: 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit; CFL is not allowed at 64x64), 6 8-bit grids (4:2:2 80x80/72x72/128x96, 4:2:0 80x80, 4:4:4 96x80, monochrome 80x80), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 4 lossless streams (8-bit 4:2:2, 10-bit 4:2:2, 12-bit 4:2:2, 8-bit 4:4:4). Determinism bytes: grid80x80_C422p10 4,954; grid72x72_C422p10 4,124; grid128x96_C422p12 9,619; cfl422b10_16 607; cfl422b10_16_coded 612; cfl422b10_8 481; cfl422b12_16 632; t422b10_16_V 1,844; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 337.64 s (`ctest_release_p3_8aa.log`); Debug ASan CTest 25/25 in 2254.70 s (`ctest_asan_p3_8aa.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8aa.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8aa.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8aa.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8aa.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8aa.log`; doc unchanged); proof part 3 936 cases / 588.4 s (`size3_run_p3_8aa.log`; per-run logs `size3_*_p3_8aa.log`), part 4 1,392 cases / 883.3 s (`size4_run_p3_8aa.log`; per-run logs `size4_*_p3_8aa.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8aa.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8aa.log`).
- keyframe TX_MODE_SELECT bitstream plumbing and depth-0 transform emission on the 8-bit generic keyframe grid (P3-9a) (2027-01-02): the 8-bit generic keyframe grid now codes the frame header in TX_MODE_SELECT and emits one luma tx_size depth symbol per lossy leaf (depth 0 = the existing whole-block TX_64X64 / TX_16X16 / TX_8X8 transform) after the mode info and before the luma coefficients, with per-mi transform-context tracking; the reconstruction, coefficients and eobs are unchanged from P3-8aa. `src/l7_entropy/entropy.h` (+34) / `src/l7_entropy/entropy.cpp` (+108 / -1): `EcFrameContext` gains the transform-size / transform-partition CDF families `txfm_partition_cdf[21][CDF_SIZE(2)]` and `tx_size_cdf[4][3][CDF_SIZE(3)]`, initialized from the existing `txfm_partition_cdfs_default.inc` / `tx_size_cdfs_default.inc` extracts (`cabac_context_model.c:587`, `cabac_context_model.c:666`), reset by `resetEcFrameContextCounters` (`cabac_context_model.c:2011`, `cabac_context_model.c:2043-2046`) and included in `ecFrameCdfsEqual`; the `kMaxTxCats` / `kTxSizeContexts` / `kMaxTxDepth` / `kTxFmPartitionContexts` enum moves ahead of `EcFrameContext` and leaves `src/l7_entropy/inter_symbols.h` (-12). New keyframe intra surface: `kfTxSizeContext(above, left, hasAbove, hasLeft, bsize)` = `above[0] >= max_tx_wide` + `left[0] >= max_tx_high` with the availability masking of `get_tx_size_context` (`entropy_coding.c:4590-4624`); `setKfTxfmCtxs(tx_size, n8w, n8h, above, left)` writes the TU width/height bytes per mi (`set_txfm_ctxs`, `entropy_coding.c:4555-4573`); `writeKfTxSize` / `readKfTxSize` code the depth symbol at `tx_size_cdf[bsize_to_tx_size_cat(bsize)][txCtx]` with alphabet `max_depths + 1` (`write_selected_tx_size`, `entropy_coding.c:4626-4643`; aom `read_selected_tx_size`, `decodeframe.c:1127-1141`) and map depth through `txDepthToTxSize` (64x64: TX_64X64 / TX_32X32 / TX_16X16; 16x16: TX_16X16 / TX_8X8 / TX_4X4; 8x8: TX_8X8 / TX_4X4); lossless blocks code TX_4X4 with no symbol. `src/l6_pipeline/pipeline.h` (+4 / -2) / `src/l6_pipeline/pipeline.cpp` (+45 / -2): `KeyframeGridCtx` gains `txModeSelect`, `txfmAbove[1024]` and `txfmLeft[1024]`; new `emitKeyframeTxSize(g, miRow, miCol, size, txSize, bs, hasTop, hasLeft)` computes `kfTxSizeContext`, writes the tx_size symbol and updates the transform-context bytes. The 8-bit leaf writers (`encodeKeyframeGridLeaf64`, `encodeKeyframeGridLeaf16`, `encodeKeyframeGridLeaf8`) emit the depth-0 luma symbol (`TX_64X64` / `TX_16X16` / `TX_8X8` at `BLOCK_64X64` / `16X16` / `8X8`) after the mode info and filter-intra symbols and before the luma coefficients when `txModeSelect && !lossless`. `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` gain trailing `int txModeSelect = 0` and initialize the transform-context arrays to `INVALID_NEIGHBOR_DATA` per frame / per tile; the default 0 keeps the forced-inter driver, HBD grid and every existing test caller unchanged. `src/l8_bitstream/stream_writer.cpp` (+6 / -3) / `src/l8_bitstream/stream_writer.h` (+4 / -3): the frame-header `tx_mode` is now `frame.txModeSelect ? HD_TX_MODE_SELECT : HD_TX_MODE_LARGEST` for every frame (the header writer already writes the `tx_mode_select` bit whenever `coded_lossless` is 0, `src/l7_entropy/header_symbols.cpp:1535-1539`); lossless frames skip the bit and code no tx_size symbol. The previous `inter &&` gate is gone, so keyframe FrameConfigs can select TX_MODE_SELECT. `src/l20_api/av1_gpu_enc.cpp` (+22 / -11): the 8-bit generic keyframe grid callers pass `txModeSelect = 1` to `encodeFrameKeyframeGridQ` / `encodeFrameKeyframeTilesQ` and set `frame.txModeSelect` on the keyframe `FrameConfig` in `assembleLegacySingle`, `assembleLegacyTiles` and `emitAllIntraFrame`; the keyframe branch passes `kfTxSelect = (!hbd10 && !pinned) ? 1 : 0`. The pinned 64x64 legacy walk (`isPinned64`), the HBD grid (`encodeKeyframeTileGrid10` / `encodeKeyframeTilesGrid10`), lossless frames (no bit / no symbol) and the forced-inter driver's keyframe grid callers keep TX_MODE_LARGEST byte-identically. Coverage / mapping note: this slice is syntax plumbing only. Every 8-bit lossy generic keyframe leaf still codes its existing whole-block transform at depth 0 (`TX_64X64` for 64x64 leaves, `TX_16X16` for 16x16 leaves, `TX_8X8` for 8x8 leaves), so the luma/chroma reconstruction, quantized coefficients and eobs are byte-identical to P3-8aa; only the frame-header bit, per-leaf tx_size symbols, transform-context state and adapted tx CDFs are new. The reference allintra arm uses TX_MODE_SELECT with a transform-depth search (`product_coding_loop.c:5222-5371`); the depth search itself lands in the next slices. `txfm_partition_cdf` is carried in `EcFrameContext` and equal-compared but unused by the 8-bit keyframe grid (no split-tx partition symbols yet). `src/l7_entropy/tests/test_entropy.cpp` (+134): `P3-9a keyframe tx_size depth symbol and transform context round-trip`: writes/reads depth 0 (`TX_64X64`, ctx 0), depth 1 (`TX_32X32`, ctx 1 via a 64-byte left context) and depth 2 (`TX_16X16`, ctx 1 via a 64-byte above context), a 16x16 leaf depth 1 (`TX_8X8`) and an 8x8 leaf depth 1 (`TX_4X4`), checking the tx_size CDF array values against the reference default rows, the transform-context bytes written by `setKfTxfmCtxs` (byte width/height per mi, neighbours left untouched), reader/writer symmetry, adapted CDF-state equality and that an adapted context differs from a fresh default context (1 case / 43 assertions). `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+105 / -7): `runWalk` gains trailing `bool txModeSelect = false`; `ReadCtx` gains the tx-mode flag, the transform-context arrays (0xFF initial) and a tx-depth out-vector; `leaf()` reads the tx_size symbol with `kfTxSizeContext` / `readKfTxSize` and updates the context with `setKfTxfmCtxs` after filter-intra and before luma coefficients. Two new cases: `P3-9a: keyframe grid TX_MODE_SELECT emits depth-0 tx_size symbols (176x144 4:2:0)` (17 leaves, both 64x64 and 16x16, read-back depths all 0, recon / eobs / coeffs byte-identical to the TX_MODE_LARGEST walk, tile bytes differ) and `P3-9a: keyframe grid TX_MODE_SELECT depth-0 on mono, 4:4:4 and 4:2:2 grids` (128x64 grids: 2 leaves each, depths 0, recon identical, tile bytes differ). No existing P4-3 test was changed. RED: compile-failure RED at both layers. (1) l7 (`red_p3_9a_l7_build.log`): the new entropy test built against the pre-P3-9a headers fails with `error C2039: 'kfTxSizeContext': is not a member of 'entropy'` / `error C3861` at `test_entropy.cpp(2618)`, `writeKfTxSize` at `(2620)` and `setKfTxfmCtxs` at `(2621)`. (2) l6 (`red_p3_9a_l6_build.log`): the new P4-3 tests built against HEAD (P3-8aa sources, P3-9a test file) fail with `error C2660: 'pipeline::encodeFrameKeyframeGridQ': function does not take 24 arguments` at `test_p4_3_keyframe_grid.cpp(101)` and `error C2039: 'kfTxSizeContext'` / `'readKfTxSize'` / `'setKfTxfmCtxs': is not a member of 'entropy'` at `(260)`, `(264)`, `(267)`. After the implementation was added, one assertion was adjusted: the 128x64 4:4:4 and 4:2:2 tile lengths happened to stay equal (6,114 B and 3,414 B) because the extra symbols are absorbed by arithmetic-coder byte rounding, so the second case compares tile content (`sel.tile != base.tile`) rather than length; the 176x144 case shows both length (13,581 -> 13,586 B) and content change. GREEN (`green_p3_9a_l7.log`: 1 case / 43 assertions; `green_p3_9a_l6_new.log` the two new cases: 2 cases / 522 assertions; `green_p3_9a_l6.log` P3-9a filter: 6 cases / 1,480 assertions including four pre-existing partition-search P3-9a tests). Full l6 (`green_p3_9a_l6_full.log`): 761/761 cases, 1,528,757 assertions (was 759/759, 1,528,235 at P3-8aa), 52.2 s. Full l7 (`l7_after_p3_9a.log`): 157/157 cases, 109,055 assertions (was 156/156, 109,012). Other suites (`suites_after_p3_9a.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (926,886). `probe_p3_9a.py` 79 cases plus 12 determinism re-checks, `cases=79 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8aa CLI `av1_gpu_cli_p3_8aa.exe` 2,103,808 B, new = P3-9a CLI `av1_gpu_cli_p3_9a.exe` 2,106,368 B; both libdav1d and libaom-av1 decode == recon on every old and new case; the recon raw is byte-identical old vs new on all 79 cases): 61 changed streams = all 8-bit lossy generic keyframe grids tested, covering 4:2:0 (128x64, 128x128, 192x128, 176x168, 176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72, 40x48, 32x32, 1280x720 at qp=100; 128x128 at qp=20), 4:4:4, 4:2:2 and monochrome (13 grids each at qp=100), the 512x512 OBS-like 4:2:0 fixtures (`obs512_bars`: horizontal flat bars with sharp edges straddling 64-row leaf boundaries, 492 -> 497 B; `obs512_flat`: flat bars in whole 64-row blocks, 94 -> 98 B), multi-tile grids (`--tiles 2x1` 128x128 8,424 -> 8,428 B; `--tiles 2x2` 256x128 17,010 -> 17,014 B), the 64x64 4:2:0 `--restoration` two-pass stream (2,168 -> 2,168 B, same size different bytes) and the two-frame all-intra streams (every probe fixture has two frames, so each grid case exercises two KEY_FRAMEs with fresh default CDFs; single-frame syntax is covered by the re-baselined golden artifacts through `av1_cli_tests` and the conformance matrix). 18 strict controls byte-identical: pinned 64x64 4:2:0 / mono legacy keyframes, five 8-bit lossless grids, nine HBD grids (10-bit 4:2:0, 4:4:4, 4:2:2, mono; 12-bit 4:2:0, 4:4:4, 4:2:2; 128x128/80x80/72x72/128x96), a 10-bit 4:4:4 lossless stream and a 128x128 `--gop 4` low-delay P stream (its KEY_FRAME uses the forced-inter driver's grid emission, TX_MODE_LARGEST). Determinism bytes: obs512_bars 497; obs512_flat 98; grid128x128_C420 8,199; grid128x128_C444 24,495; grid72x72_C422 4,091; grid80x80_Cmono 1,473; rest64 2,168; tiles2_128x128 8,428; allintra2f_128x128_C420 8,199; ctrl_pinned64 2,143; ctrl_grid128x128_C420p10 8,240; ctrl_ldp_gop4_128x128 5,455. Committed artifacts: nine `src/l8_bitstream/tests/goldens/` `.obu` files re-baselined from the new CLI on the held single-frame grid fixture formulas, with every recon raw byte-identical: grid_128x64 2,085 -> 2,086 B (sha 1C67FFB1... -> C5C7A46D...), grid_128x128 4,107 -> 4,108 B (0CC4BFB7... -> AF851359...), grid_192x128 6,128 -> 6,130 B (B9AEC922... -> CC6615E9...), grid_176x168 9,043 -> 9,044 B (A85A6228... -> 296FAC40...), grid_128x64_mono 716 -> 717 B (251C0367... -> 96F93F5F...), keyframe_176x144 6,802 -> 6,804 B (642BC861... -> F8736CF8...), keyframe_1280x720 218,892 -> 218,900 B (D5104516... -> 7D3287BB...), 128x128_tiles2 4,201 -> 4,203 B (95F28F8A... -> 8598D53A...), 256x128_tiles4 8,513 -> 8,516 B (507C38B2... -> CE861C43...). All other committed `.obu` artifacts (HBD, lossless, pinned 64x64, inter, F0/F1 streams) are byte-identical. Gates: Release CTest 25/25 in 322.09 s (`ctest_release_p3_9a.log`); Debug ASan CTest 25/25 in 2216.66 s (`ctest_asan_p3_9a.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_9a.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9a.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9a.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9a.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9a.log`; doc regenerated, 18 lines changed: the re-baselined artifact byte sizes and the 8-bit lossy keyframe CLI scratch streams deblock/cdef/bitrate); proof part 3 936 cases / 575.2 s (`size3_run_p3_9a.log`; per-run logs `size3_*_p3_9a.log`), part 4 1,392 cases / 861.9 s (`size4_run_p3_9a.log`; per-run logs `size4_*_p3_9a.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9a.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9a.log`). Limits at P3-9a: TX_MODE_SELECT is emitted only by the 8-bit lossy generic keyframe grid (single-tile, multi-tile, restoration two-pass, all-intra multi-frame); the pinned 64x64 legacy keyframe walk, the HBD grid, lossless frames and the forced-inter driver's keyframe grids stay TX_MODE_LARGEST. All 8-bit grid leaves still code depth 0 (one TX_64X64 / TX_16X16 / TX_8X8 luma TU, chroma unchanged); the transform-depth search (`product_coding_loop.c:5222-5371`: depth 0/1/2 for 64x64 and 16x16, depth 0/1 for 8x8, with per-TU TXT at <=32x32 and DCT-only TX_64X64) is the next slice, followed by content-adaptive partition search on the generic keyframe grid (8-pixel boundaries, flat rows flat-only). `txfm_partition_cdf` is carried and comparison-checked but no transform-partition symbols are emitted yet.
- 64x64 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (P3-9b) (2027-01-02): every full 64x64 leaf of the 8-bit lossy generic keyframe grid now searches luma transform depth 0 (one TX_64X64 DCT_DCT), depth 1 (four raster-order TX_32X32 DCT_DCT TUs) and depth 2 (sixteen TX_16X16 TUs with the P3-7a DTT4_IDTX intra TXT search), with per-TU intra prediction from the current reconstruction, spatial-SSE RD cost including the tx_size symbol estimate, and prev_depth_coeff_exit_th = 1; partial edge leaves and the 16x16/8x8 leaves stay at depth 0. `src/l6_pipeline/pipeline.h` (+6 / -2) / `src/l6_pipeline/pipeline.cpp` (+354 / -25): new `LumaTxChoice64` (txDepth, tuCount, tuSize, per-TU txType/eob/qc/dq, 64x64 recon), `buildLumaTxDepth0_64` and `keyframeLumaTxSearch64(g, px, py, W, H, hasTop, hasLeft, aboveMode, leftMode, txCtx, luma, out)`; `IntraModeChoice64` gains the chosen candidate's `coeffBits`/`sse`; `encodeKeyframeGridLeaf64` runs the depth search after the depth-0 luma-mode and chroma searches, emits the winning depth (`emitKeyframeTxSize` with `TX_64X64`/`TX_32X32`/`TX_16X16`, then the 1/4/16 luma `writeBlockCoeffs` calls in raster order at the TU origins) and copies the winner's 64x64 recon; luma `coeffsY` storage becomes 4096 int32 per leaf (depth 0: compacted 1024 at offset 0; depth 1: four 1024-slot TUs; depth 2: sixteen 256-slot TUs at `tu * T * T`), also in `encodeKeyframeGridLeaf16`/`Leaf8` (first 256 / 64 entries); `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` gain trailing `int txDepthSearch = 0, std::uint16_t* leafTUEobsOut = nullptr, int* leafTxDepthOut = nullptr` (per-TU luma eobs, leafCount * 16; per-leaf chosen luma tx depth, leafCount entries) wired through `KeyframeGridCtx`. `src/l20_api/av1_gpu_enc.cpp` (+28 / -15): the 8-bit generic keyframe grid call sites pass `txDepthSearch = 1` (single-tile, two-pass restoration and multi-tile), the two luma coefficient buffers (single/multi-tile) are sized leafCount * 4096, and the walk's per-leaf `leafTxDepth` is threaded into `deblockEncRecon` for the keyframe deblock walk. `src/l6_pipeline/deblock_apply.h` (+6 / -1) / `src/l6_pipeline/deblock_apply.cpp` (+37 / -8): `applyDeblockToRecon8` gains trailing `const int* leafTxDepth = nullptr, int leafTxCount = 0`; the keyframe tree walk (`keyframeTreeWalk`) assigns each leaf's MI cells the chosen luma tx depth (validated against the expected leaf count) so the deblock loop filter's `getTransformSize`/transform-edge mask and filter length match the decoder on depth-1/2 blocks. The pinned 64x64 legacy path keeps all-zero txDepth, and the low-delay P per-64x64 `DeblockBlockInfo` override is unchanged. Reference path: `perform_tx_partitioning` (`product_coding_loop.c:5222-5371`) for a full 64x64 intra block, start depth 0, end depth 2 (a block not fully inside the aligned frame keeps end = 0, `get_start_end_tx_depth`, `product_coding_loop.c:6635-6674`); depth table `txDepthToTxSize` (64x64: TX_64X64 / TX_32X32 / TX_16X16); TUs in intra raster order (`tx_org[BLOCK_64X64][0][depth]`, `transforms.c:59-67`); per-TU intra prediction for depth > 0 from the current reconstruction (`av1_intra_luma_prediction`, `product_coding_loop.c:3960-4025`) with the full-leaf availability rules of libaom `av1_predict_intra_block` (`reconintra.c:1732-1820`: `n_top_px`/`n_left_px` from block-level up/left or TU row/col offset, `has_top_right`/`has_bottom_left` for a 64x64 block under PARTITION_NONE); per-TU tx_type search: TX_64X64 and TX_32X32 are DCTONLY under reduced_tx_set = 1 (DCT_DCT only, no tx-type symbol), TX_16X16 uses the P3-7a DTT4_IDTX intra TXT search (`chooseIntraLumaTxt<16>`); spatial SSE << 4 distortion; the tx_size symbol estimate `me.txSizeFacBits[3][ctx][depth]` added to the luma coefficient bits before `RDCOST(lambda, coeffBits + txSizeBits, sse << 4)`; `prev_depth_coeff_exit_th = 1` skips deeper depths when the best depth so far has zero coefficients; strict < keeps the lower depth on ties. Edge-filter fix found by the decoder probe: the intra edge-filter type (`get_intra_edge_filter_type`, libaom `reconintra.c:974-987`) uses the block-level `xd->above_mbmi`/`left_mbmi` neighbour modes (smooth or not) for every TU in the 64x64 block, not the current block's own mode for interior TUs, so the per-TU prediction passes the leaf's above/left neighbour modes to `buildIntraPredictors` for all TUs. Named deviation / heuristic: the luma mode/angle is the P3-8f depth-0 (TX_64X64) mode-search winner and the depth search then picks the transform depth for that fixed mode; the reference runs `perform_tx_partitioning` inside the per-candidate full loop so every luma mode candidate is scored at its own best depth. The coefficient-bit estimate keeps the pre-existing fixed zero skip / dc-sign contexts and frame-start rate tables; chroma is independent of the luma depth (the 64x64 chroma paths are unchanged, no CFL at 64x64). The search is enabled only when `txModeSelect`, `txDepthSearch`, `qindex > 0` and the TXT tables exist, and only on full 64x64 leaves. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+228 / -30): `runWalk` gains trailing `bool txDepthSearch = false`; `WalkOut` gains `tuEobsY` (leafCount * 16) and luma `coeffsY` becomes leafCount * 4096; `ReadCtx::leaf` reads the depth symbol and, for a 64x64 leaf at depth 1/2, reads the 4 TX_32X32 or 16 TX_16X16 TUs (P3-7a TXT for depth 2), comparing every TU's eob with `tuEobsY`, its coefficients with the `idx*4096 + tu*T*T` slots, the last TU eob with `eobsY`, and CDF equality with the writer; `readBack` gains a trailing `requireLumaEnergy` flag for the flat control. Five new cases: `P3-9b: keyframe 64x64 leaf TX-depth search selects depth 1 for a 32x32 block checker` (128x128, cell 32: all 4 leaves depth 1, recon differs from the depth-0 walk), `P3-9b: keyframe 64x64 leaf TX-depth search selects depth 2 for a 16x16 block checker` (128x128, cell 16: all 4 leaves depth 2), `P3-9b: keyframe 64x64 leaf TX-depth search keeps depth 0 on a flat leaf and skips deeper depths` (128x64 flat: tile bytes and recon equal the txDepthSearch=0 walk; all depths 0, tuEobsY all 0 - prev_depth_coeff_exit_th), `P3-9b: partial edge 64x64 leaves keep depth 0 (get_start_end_tx_depth end=0)` (176x168: leaves 2,5,6,7,8 are partial edge blocks -> depth 0; full leaves 0,1,3,4 in 0..2), and `P3-9b: keyframe 64x64 leaf TX-depth search on mono, 4:4:4 and 4:2:2 grids` (128x64 checker16: 2 leaves, both depth 2 in all three chroma formats). No existing P4-3 test was changed apart from the shared harness. `src/l6_pipeline/tests/test_p4_4_tiles.cpp` (+4 / -2) and `src/l6_pipeline/tests/test_restoration_wiring.cpp` (+2 / -1): luma coefficient buffers widened to 4096 per leaf (their callers keep txDepthSearch = 0). RED: compile-failure RED (`red_p3_9b_l6_build.log`): the new test file built against the pre-P3-9b API fails with `error C2660: 'pipeline::encodeFrameKeyframeGridQ': function does not take 26 arguments` at `test_p4_3_keyframe_grid.cpp(107)`. After adding the implementation the first full l6 run exposed a stride regression: 684 passed / 81 failed, 2,008 failed assertions of 1,529,349, because `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` still wrote `coeffsY` at the old 1024 stride while the read-back used the new 4096 stride; moving them to `idx * 4096` made the full suite green. The first CLI probe then found a real decoder mismatch: `grid128x128_C420_q20` (1,146 recon bytes differed from both libdav1d and libaom) and `tiles2_128x128_C420` (1,704 bytes), confined to the bottom-right 64x64 leaf; mapping the diffs per 16x16 TU and diagnosing the TX types and edge filter showed that per-TU prediction must pass the leaf's block-level above/left neighbour modes to the intra edge-filter type for interior TUs too (`get_intra_edge_filter_type` uses `xd->above_mbmi`/`left_mbmi`); with that fix both decoders match recon on every case. Experiment evidence: removing top-right/bottom-left availability raised the diffs to 4,355 / 7,829; disabling the edge filter raised them to 17,752 / 23,935. The conformance matrix then exposed a second real decoder mismatch on the two deblock-filtered rows: B-33 (deblock_176x144) differed in 79 luma bytes and B-40 (full-chain rest_64 --restoration --deblock --cdef) in 64 luma bytes from both decoders, because the keyframe deblock driver still recorded txDepth 0 for every MI cell; threading the walk's chosen per-leaf depth into the keyframe deblock MI grid fixed both rows and the matrix was rerun PASS 72 / FAIL 0 / SKIP 0. GREEN: `green_p3_9b_l6_new.log` (the five new cases: 5 cases / 880 assertions; the three keyframe depth cases alone were 3 cases / 372 assertions before the chroma-format case was added); `green_p3_9b_l6_full.log`: 766/766 cases, 1,529,637 assertions (was 761/761, 1,528,757 at P3-9a; +5 cases / +880 assertions), 52.4 s. Other suites (`suites_after_p3_9b.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (1,043,495). `probe_p3_9b.py` 88 cases plus 15 determinism re-checks, `cases=88 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-9a CLI `av1_gpu_cli_p3_9a.exe` 2,106,368 B, new = P3-9b CLI `av1_gpu_cli_p3_9b.exe` 2,113,536 B; both libdav1d and libaom-av1 decode == recon on every old and new case): 57 changed streams = every 8-bit lossy generic grid tested that contains at least one full 64x64 leaf, covering 4:2:0/4:4:4/4:2:2/monochrome grids (128x64, 128x128, 192x128, 176x168, 176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72 at qp 100; 1280x720 4:2:0; 128x128 qp 20), the two-frame all-intra streams, `--tiles 2x1` 128x128 and `--tiles 2x2` 256x128, the 64x64 `--restoration` two-pass stream, the block-checker fixtures (32x32 and 16x16 cells at 128x128 and 512x512) and the 512x512 OBS-like frames (`obs512_bars`: flat bars with edges straddling 64-row leaves 497 -> 627 B; `obs512_blocks`: 16x16 block pattern 16,011 -> 2,273 B). Every one of the 57 changed streams has LOWER luma SSE than the P3-9a depth-0 stream (sse_improved_count=57, sse_regressed_count=0): obs512_bars 7,791,681 -> 53,540; obs512_blocks 119,714,390 -> 12,345; chk32_128x128 2,706,767 -> 6,684; chk16_128x128 7,971,615 -> 12,345; chk32_512x512 41,326,757 -> 6,684; chk16_512x512 119,714,390 -> 12,345; grid128x128_C420 3,722,201 -> 120,066 (8,199 -> 11,210 B); grid1280x720_C420 215,420,195 -> 6,186,036 (439,195 -> 527,482 B); grid128x128 qp20 3,668,202 -> 10,991 (15,426 -> 21,449 B); tiles2 3,713,913 -> 144,502 (8,428 -> 12,467 B); tiles4 7,811,870 -> 260,050 (17,014 -> 22,804 B); rest64 782,164 -> 27,789 (2,168 -> 3,232 B). 31 streams byte-identical: the 16x16-leaf-only grids (32x32 and 40x48 in all four formats; no 64x64 leaf), `obs512_flat` (flat bars in whole 64-row blocks, luma SSE 0), the pinned 64x64 4:2:0/mono legacy keyframes, five 8-bit lossless grids, nine HBD grids, the 10-bit lossless stream and the 128x128 `--gop 4` low-delay P stream. Determinism bytes: chk32_128x128 114; chk16_128x128 380; chk16_512x512 2,242; obs512_bars 627; obs512_flat 98; obs512_blocks 2,273; grid128x128_C420 11,210; grid128x128_C444 27,505; grid72x72_C422 5,106; grid80x80_Cmono 2,518; rest64 3,232; tiles2_128x128 12,467; ctrl_pinned64 2,143; ctrl_grid128x128_C420p10 8,240; ctrl_ldp_gop4_128x128 5,455. Committed artifacts: nine `src/l8_bitstream/tests/goldens/` `.obu` + recon `.raw` pairs re-baselined from the new CLI on the held single-frame grid fixture formulas (`rebuild_goldens_p3_9b.py --apply`; `--verify` reports all nine byte-identical to the CLI): grid_128x64 obu 2,086 -> 2,937 B (sha C5C7A46D... -> 4D2ADC87...), raw sha A107F969... -> 099D7006...; grid_128x128 4,108 -> 5,617 B (AF851359... -> 93E5236F...), raw BFA8653D... -> 1D2FE1E0...; grid_192x128 6,130 -> 8,068 B (CC6615E9... -> 030FA852...), raw F63A9AA7... -> 6D9C39B0...; grid_176x168 9,044 -> 10,635 B (296FAC40... -> 820C352A...), raw 153C7276... -> D0E79722...; grid_128x64_mono 717 -> 1,569 B (96F93F5F... -> 5535E96C...), raw 9EDEBEF5... -> 56FFFD1C...; keyframe_176x144 6,804 -> 8,351 B (F8736CF8... -> 102B13C1...), raw 992654C1... -> D7841A99...; keyframe_1280x720 218,900 -> 263,710 B (7D3287BB... -> 15AE69A8...), raw 46CAB8F9... -> B8A0BF21...; 128x128_tiles2 4,203 -> 6,193 B (8598D53A... -> A0BDE710...), raw 0CCF761C... -> 212D4775...; 256x128_tiles4 8,516 -> 11,403 B (CE861C43... -> 03645707...), raw B4A280A6... -> C81131D0.... Recon raw lengths are unchanged on all nine. All other committed `.obu`/`.raw` artifacts (HBD 10-bit 128, lossless 64/128, pinned 64x64 color/d4..d64, inter and F0/F1 streams) are byte-identical. Gates: Release CTest 25/25 in 337.14 s (`ctest_release_p3_9b.log`); Debug ASan CTest 25/25 in 2252.39 s (`ctest_asan_p3_9b.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_9b.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9b.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9b.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9b.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9b.log`, rerun with the final CLI; doc regenerated, 20 lines changed: the re-baselined artifact byte sizes/recon and the 8-bit lossy keyframe CLI/deblock scratch streams; the deblock_176x144 and rest_full full-chain rows decode == recon after the deblock txDepth wiring); proof part 3 936 cases / 586.0 s (`size3_run_p3_9b.log`; per-run logs `size3_*_p3_9b.log`), part 4 1,392 cases / 855.6 s (`size4_run_p3_9b.log`; per-run logs `size4_*_p3_9b.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9b.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9b.log`). Limits at P3-9b: the transform-depth search runs on full 64x64 leaves of the 8-bit lossy generic keyframe grid only; partial edge 64x64 blocks stay at depth 0 (`get_start_end_tx_depth`), and the 16x16/8x8 keyframe leaves still emit depth 0 (their depth search is the next slice). The luma mode/angle is the depth-0 winner (named heuristic; not a joint mode+depth re-search), chroma is independent of the luma depth, and the coefficient-bit estimate keeps the fixed zero skip/dc-sign contexts. HBD keyframe leaves remain TX_MODE_LARGEST / depth 0; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms and the full reference-shaped HBD full-RD low-delay P decision remain open.
- 16x16 and 8x8 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (P3-9c) (2027-01-02): every 16x16 leaf of the 8-bit lossy generic keyframe grid now searches luma transform depth 0 (one TX_16X16), depth 1 (four raster-order TX_8X8 TUs with the P3-7a DTT4_IDTX intra TXT search) and depth 2 (sixteen TX_4X4 TUs with intra TXT), and every 8x8 leaf searches depth 0 (one TX_8X8) and depth 1 (four TX_4X4 TUs), with per-TU intra prediction from the current reconstruction, the libaom top-right/bottom-left availability tables for 16x16/8x8, spatial-SSE RD cost including the tx_size symbol estimate, and prev_depth_coeff_exit_th = 1; the luma mode/angle stays the depth-0 leaf-size winner (named heuristic). `src/l6_pipeline/pipeline.cpp` (+417 / -40): `intraTxtTransform<B>`/`chooseIntraLumaTxt<B>` extended to B=4 (TX_4X4 DTT4_IDTX intra TXT search - DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX - via `fwdTxfm2d4x4`/`quantizeFp4x4`/`invTxfm2dAdd4x4` with luma scan `lscan4`; the TX_4X4 tx-type rate row is zero in the pinned reference, as for TX_8X8); `IntraModeChoice<B>` gains the chosen candidate's `coeffBits`/`sse`; new availability tables `kKfHasTr16x16`/`kKfHasBl16x16`/`kKfHasTr8x8`/`kKfHasBl8x8`, helper templates `keyframeTuTopRightPx<T>`/`keyframeTuBottomLeftPx<T>`, `LumaTxChoiceT<B>` (txDepth, tuCount, tuSize, per-TU txType/eob/qc/dq, leaf recon), `buildLumaTxDepth0<B>` and `keyframeLumaTxSearchT<B>` (kMaxDepth 2 for 16x16 and 1 for 8x8, kCat 1 for 16x16 and 0 for 8x8, prev_depth_coeff_exit_th = 1, strict <); `encodeKeyframeGridLeaf16` searches depth 0..2 (TX_16X16 / four raster-order TX_8X8 TUs / sixteen TX_4X4 TUs) and `encodeKeyframeGridLeaf8` searches depth 0..1 (TX_8X8 / four TX_4X4 TUs), both before the chroma search so the CFL candidate derives its AC input from the winning luma reconstruction; the emission writes the winning tx_size depth symbol and the 1/4/16 luma `writeBlockCoeffs` calls in raster order at the TU origins, and storage keeps luma `coeffsY` at `idx*4096 + tu*T*T` (depth 0 compacted at offset 0), per-TU eobs in `tuEobsY` (the leaf's `eobsY` is the last TU's eob) and the chosen depth in `txDepthOut`. No API change: the P3-9b trailing `txDepthSearch`/`leafTUEobsOut`/`leafTxDepthOut` parameters now cover every leaf size. `src/l20_api/av1_gpu_enc.cpp`: no change - the P3-9b call sites already pass `txDepthSearch = 1` and the per-leaf `leafTxDepth` vector, and `keyframeTreeWalk` in `src/l6_pipeline/deblock_apply.cpp` already maps each leaf's chosen luma tx depth to its MI cells for every leaf size, so the 16x16/8x8 depths flow into the keyframe deblock filter grid without a further source change. Reference path: `perform_tx_partitioning` (`product_coding_loop.c:5222-5371`) for a full 16x16 intra block (depths 0..2: TX_16X16 / four TX_8X8 / sixteen TX_4X4) and 8x8 intra block (depths 0..1: TX_8X8 / four TX_4X4); `get_end_tx_depth` (`product_coding_loop.c:4059-4071`) gives 2 for 16x16 and 1 for 8x8, and every 16x16/8x8 keyframe leaf is a full block inside the frame and tile by the keyframe geometry rule (partial edge blocks exist only at 64x64 and stay depth 0); TUs in intra raster order (`tx_org`, `transforms.c:59-67`); per-TU intra prediction for depth > 0 from the current reconstruction (`av1_intra_luma_prediction`, `product_coding_loop.c:3960-4025`) with the full-leaf availability rules of libaom `av1_predict_intra_block` (`reconintra.c:1732-1820`; `has_top_right`/`has_bottom_left` derived from the libaom `has_tr_8x8`/`has_tr_16x16`/`has_bl_8x8`/`has_bl_16x16` tables, `reconintra.c:88-91`, `:99-101`, `:275-278`, `:285-287`, for sb_size 64 and PARTITION_NONE, clamped to the frame and tile); per-TU tx_type search: TX_16X16, TX_8X8 and TX_4X4 all use the P3-7a DTT4_IDTX intra TXT set under reduced_tx_set = 1; spatial SSE << 4 distortion; the tx_size symbol estimate `me.txSizeFacBits[kCat][ctx][depth]` (kCat 1 for 16x16, 0 for 8x8) added to the luma coefficient bits before `RDCOST(lambda, coeffBits + txSizeBits, sse << 4)`; `prev_depth_coeff_exit_th = 1` skips deeper depths when the best depth so far has zero coefficients; strict < keeps the lower depth on ties; per-TU edge-filter neighbour modes are the block-level above/left modes. Named deviation / heuristic: as P3-9b, the luma mode/angle is the depth-0 mode-search winner for that leaf size and the depth search then picks the transform depth for that fixed mode; the reference runs `perform_tx_partitioning` inside the per-candidate full loop so every luma mode candidate is scored at its own best depth. The coefficient-bit estimate keeps the pre-existing fixed zero skip / dc-sign contexts and frame-start rate tables. Chroma is independent of the luma depth (the 16x16/8x8 CFL candidates now read the winning-depth luma reconstruction as their AC input). The search is enabled only when `txModeSelect`, `txDepthSearch`, `qindex > 0` and the TXT tables exist; lossless leaves keep the existing lossless path. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+128 / -14): `ReadCtx::leaf` generalizes the multi-TU read-back to 16x16 leaves (depth 1: four TX_8X8 TUs; depth 2: sixteen TX_4X4 TUs) and 8x8 leaves (depth 1: four TX_4X4 TUs), reading each TU's eob and coefficients at `idx*4096 + tu*T*T`, comparing the last TU eob with the leaf's `eobsY`, checking the TX_4X4/TX_8X8/TX_16X16 tx_type allowed set (DCT/ADST/IDTX; TX_32X32 stays DCT_DCT) and CDF equality with the writer. Five new cases: `P3-9c: 16x16 leaf TX-depth search selects depth 1 for an 8x8 block checker` (32x32, cell 8: all 4 leaves depth 1; tile and recon differ from the txDepthSearch=0 walk), `P3-9c: 16x16 leaf TX-depth search selects depth 2 for a 4x4 block checker` (32x32, cell 4: all 4 leaves depth 2), `P3-9c: 16x16 leaf TX-depth search keeps depth 0 on a flat grid and skips deeper depths` (32x32 flat: all depths 0, tile and recon equal the base walk, tuEobsY all 0 - prev_depth_coeff_exit_th), `P3-9c: 8x8 leaf TX-depth search selects depth 1 for a 4x4 block checker` (24x8, cell 4: 3 leaves, all depth 1) and `P3-9c: 8x8 leaf TX-depth search keeps depth 0 on a flat grid` (24x8 flat: all depths 0). RED: behavioural RED (`red_p3_9c_l6.log`): the five new cases plus four pre-existing `*P3-9c*` partition-search cases ran against the pre-P3-9c code: 9 cases / 6 passed / 3 failed, 428 assertions / 15 failed; the three depth expectation cases failed at `test_p4_3_keyframe_grid.cpp(4227)` `CHECK( d == 1 )`, `(4244)` `CHECK( d == 2 )` and `(4279)` `CHECK( d == 1 )` (four leaves each on the 32x32 checker8 and checker4 cases and three 8x8 leaves on the 24x8 checker4 case; the two flat controls and the four pre-existing partition tests passed). The read-back harness extension compiled against the pre-P3-9c code, so no compile-failure RED was needed; the first build after the implementation was green. GREEN: `green_p3_9c_l6_new.log`: the five new depth cases 5 cases / 674 assertions passed; `green_p3_9c_l6_full.log`: 771/771 cases, 1,530,535 assertions (was 766/766, 1,529,637 at P3-9b; +5 cases / +898 assertions), 51.9 s. Other suites (`suites_after_p3_9c.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (1,041,886); `release_build_p3_9c.log` rc 0. `probe_p3_9c.py` 118 cases plus 18 determinism re-checks, `cases=118 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-9b CLI `av1_gpu_cli_p3_9b.exe` 2,115,584 B, new = P3-9c CLI `av1_gpu_cli_p3_9c.exe` 2,130,432 B sha256 a473abc4a4e054223c027d5951c1cc28ec806d4f5f68b8862d6e51c31d6b48b7; both libdav1d and libaom-av1 decode == recon on every old and new case): 48 changed streams = the 8-bit lossy generic grids whose 16x16/8x8 leaves pick a deeper depth, covering 4:2:0/4:4:4/4:2:2/monochrome grids (176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72, 32x32 at qp 100; 1280x720 4:2:0), the block-checker fixtures that exercise 16x16/8x8 leaves (32x32 cells 8 and 4; 24x8 cell 4; 24x24 cells 8 and 4; 24x24 cell 4 in 4:4:4/4:2:2/mono; 24x8 cell 4 in 4:4:4), qp 20 checker4 fixtures (24x24 and 24x8), 72x72 cell 4, and `--tiles 2x1` 72x72 cell 4 / 80x80 / 176x144. Every one of the 48 changed streams has LOWER luma SSE (sse_improved_count=48, sse_regressed_count=0, sse_equal_count=0): grid32x32 2,907 -> 1,411 (225 -> 185 B); grid72x72 45,308 -> 44,116; grid80x80 53,149 -> 47,815; grid96x80 61,455 -> 51,914; grid128x96 91,307 -> 81,845; grid176x144 1,810,342 -> 1,802,021; grid1280x720 6,186,036 -> 6,139,680 (527,482 -> 525,004 B); chk8_32x32 3,376 -> 512 (255 -> 72 B); chk4_32x32 4,304 -> 1,024 (265 -> 155 B); chk4_24x8 720 -> 192 (85 -> 57 B); chk4_24x24 2,848 -> 576 (185 -> 109 B); chk4_24x8 qp20 84 -> 0; chk4_24x24 qp20 326 -> 0; chk4_72x72 28,962 -> 22,777; tiles2_72x72_chk4 26,831 -> 22,497 (1,157 -> 1,031 B); tiles2_80x80 55,439 -> 46,959; tiles2_176x144 1,819,022 -> 1,810,668. 70 streams byte-identical: every grid made only of full 64x64 leaves (128x64, 128x128, 192x128, 176x168 in all four formats; 128x128 qp20), the checkers on pure 64x64-leaf grids (chk16/chk32 128x128 and 512x512, chk8/chk4 64x64 and 128x128, obs512_blocks), chk8_72x72, the smooth grids where depth 0 wins (24x24, 24x8, 32x8 and 40x48 in all four formats), the OBS 512x512 bars/flat fixtures, pure-64x64 tiles 128x128 2x1 and 256x128 2x2, rest64, all-intra 128x128, seven 8-bit lossless grids, ten HBD grids/streams, and the 128x128 --gop 4 low-delay P stream. Determinism byte counts: chk8_128x128 3,640; chk4_128x128 3,577; chk4_24x24 109; chk4_24x8 57; chk8_24x24 56; chk4_24x24_C444 109; chk8_64x64 252; tiles2_72x72_chk4 1,031; tiles2_176x144 16,419; obs512_bars 627; obs512_flat 98; obs512_blocks 2,273; grid128x128 11,210; rest64 3,232; ctrl_lossless24x24 700; ctrl_grid24x24_C420p10 138. Gates: Release CTest 25/25 in 337.40 s (`ctest_release_p3_9c.log`); Debug ASan CTest 25/25 in 2260.41 s (`ctest_asan_p3_9c.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` remain in `asan_build_p3_9c.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9c.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9c.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9c.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9c.log`; doc regenerated, 3 lines changed: the two re-baselined 8-bit lossy keyframe artifacts' byte sizes and recon); proof part 3 936 cases / 576.4 s (`size3_run_p3_9c.log`), part 4 1,392 cases / 861.4 s (`size4_run_p3_9c.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9c.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9c.log`). Limits at P3-9c: the transform-depth search runs on the 8-bit lossy generic keyframe grid leaves - full 64x64 leaves (P3-9b) and all 16x16/8x8 leaves (P3-9c); partial edge 64x64 blocks stay at depth 0 (`get_start_end_tx_depth`). The luma mode/angle is the depth-0 winner for each leaf size (named heuristic; not a joint mode+depth re-search), chroma is independent of the luma depth, and the coefficient-bit estimate keeps the fixed zero skip/dc-sign contexts. HBD keyframe leaves remain TX_MODE_LARGEST / depth 0; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms and the full reference-shaped HBD full-RD low-delay P decision remain open.
- Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 16x16 lossy leaves (P3-8j) (2027-01-01): encodeKeyframeGridLeaf16's 4:2:0 lossy chroma now runs the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 8x8 chroma block (TX_8X8) instead of fixed UV_DC_PRED. chooseKeyframeChroma420<DB> is templated on the chroma block size: 13 UV modes with the 7 angle deltas for the directional ones (61 candidates), variancePair8x8 (two-buffer VAR(8,8) over Cb/Cr) fast loop with the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17), predictor via intra::buildIntraPredictorsUv from the reconstructed chroma edges and the decided chroma neighbour UV modes, UV-derived tx type getIntraUvTxType(uv, TX_8X8, 1), fwdTxfm2d8x8/quantizeFp8x8 (uscan8)/invTxfm2dAdd8x8 on Cb/Cr, reconstruction chroma SSE << 4, txbEstimateCoeffBits cb/cr coefficient bits at TX_8X8, getIntraUvFastRate at luma bsize BLOCK_16X16 and the reference best_uv_mode row (emitted luma mode for a regular candidate, fimode_to_intramode[fi] for a filter-intra candidate; P3-8m passed the FI symbol DC row and P3-8n fixes that forward), RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4), strict <. Emission: writeUvMode, writeUvAngleDelta(BLOCK_16X16), chroma writeBlockCoeffs with the UV-derived tx type and the inverse-transform chroma recon; uvModeAbove/uvModeLeft updated over the 2x2 chroma mi. Fix-forwards: chroma top-right/bottom-left availability reuses the luma 8x8/16x16 helpers (svt_aom_scale_chroma_bsize leaves BLOCK_8X8/BLOCK_16X16 unchanged; has_tr_8x8/has_tr_16x16/has_bl_8x8/has_bl_16x16); P3-8i's keyframeChroma420TopRight/BottomLeft are removed; a filter-intra luma winner uses the UV fast-rate row fimode_to_intramode[fi] instead of DC_PRED. Named re-baseline: keyframe_176x144 OBU 7,010 -> 6,936 B, keyframe_1280x720 OBU 230,706 -> 230,366 B, recon raws unchanged in size, libdav1d == libaom == recon; matrix doc refreshed (PASS 72 / FAIL 0 / SKIP 0). 64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED. Tests: P3-8j in test_p4_3_keyframe_grid.cpp (16x16 V_PRED with a custom chroma base, H_PRED, PAETH_PRED, UV_V_PRED angle delta -3, coded TX_8X8 chroma residual, 64x64 UV_DC_PRED control, FI row mapping); chromaTarget420 generalized to 8x8/16x16 leaves with the reference luma-based availability and actual neighbour UV-mode context. RED 5 failed cases / 14 failed assertions; FI row RED 1 failed assertion; GREEN focus 12 cases / 4,028 assertions; full l6 621/621, 1,504,682; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79, 946,641. probe_p3_8j.py 25 cases + 2 determinism re-checks PROBE_OK with both decoders; Release CTest 25/25 in 329.03 s; Debug ASan CTest 25/25 in 2006.48 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8 lossy leaves (P3-8i) (2027-01-01): encodeKeyframeGridLeaf8's 4:2:0 lossy chroma now runs the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 4x4 chroma block of the 8x8 leaf instead of fixed UV_DC_PRED: 13 UV modes with the 7 angle deltas for the directional ones (61 candidates), chroma variance fast loop (analysis::variance4x4 over Cb/Cr) and the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17), predictor via intra::buildIntraPredictorsUv from the reconstructed chroma edges and the decided chroma neighbour UV modes (new uvModeAbove/uvModeLeft per chroma mi), reference chroma top-right/bottom-left availability (keyframeChroma420TopRight/keyframeChroma420BottomLeft: BLOCK_4X4, TX_4X4, ss_x = ss_y = 1, PARTITION_NONE, has_tr_4x4/has_bl_4x4 bitmaps), UV-derived tx type getIntraUvTxType(uv, TX_4X4, 1), fwdTxfm2d4x4/quantizeFp4x4/invTxfm2dAdd4x4 on Cb/Cr, reconstruction chroma SSE << 4, txbEstimateCoeffBits cb/cr coefficient bits (frame-start default tables, zero skip/dc-sign contexts), getIntraUvFastRate at the emitted luma row (DC_PRED for filter-intra candidates; CFL not searched), RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4), strict <. Emission: writeUvMode, writeUvAngleDelta for directional UV modes, chroma writeBlockCoeffs with the UV-derived tx type and the inverse-transform chroma recon. 16x16/64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED. No committed artifact changed (176x168 stays byte-identical). Tests: P3-8i in test_p4_3_keyframe_grid.cpp (UV_V_PRED, UV_H_PRED, UV_PAETH_PRED, UV_V_PRED angle delta -3, coded non-DC chroma residual, 16x16/64x64 UV_DC_PRED control); the read-back oracle records UV mode/angle and reads the 8x8 leaf's TX_4X4 chroma chain. RED 6 cases / 1,121 assertions, 1,107 passed / 14 failed; GREEN focus 6/1,122; full l6 615/615, 1,501,776; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79. probe_p3_8i.py 16 cases + 2 determinism re-checks PROBE_OK with both decoders; Release CTest 25/25 in 323.39 s; Debug ASan CTest 25/25 in 2010.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; legacy probes 16/16; GM/IFS probes 42/30/22/5.
- Filter-intra mode search on the HBD (10/12-bit) keyframe 8x8/16x16 lossy leaves (P3-8h) (2027-01-01): chooseIntraLumaModeHb<B> now appends the five filter-intra candidates after the regular 13-mode/angle search, mirroring P3-8g on the HBD chain (inject_filter_intra_candidates, mode_decision.c:3298-3345). Each candidate keeps luma mode DC_PRED and angle 0, builds its predictor with intra::buildIntraPredictorsHigh(pred, B, DC_PRED, 0, B, B, aboveLeft, above, hasTop ? B : 0, topRightPx, left, hasLeft ? B : 0, bottomLeftPx, nctx, fi, false, bd) (which dispatches to hbdFilterIntraPredictor at bit depth bd), and runs the HBD TXT search through chooseIntraLumaTxtHb<B>, which gained filterIntraMode: the tx-type rate row and TxbEstimateCtx.filterIntraMode use the mapped direction fimodeToIntradir[fi] (common_utils.c:33) while luma mode stays DC_PRED. Rate = yModeFacBits[topCtx][leftCtx][DC_PRED] + coefficient/tx-type bits + flag=1 (fic8[1]/fic16[1]) + filter mode symbol (from filter_intra_mode_cdf); regular DC keeps its flag=0 cost. Cost = RDCOST(txtLambda, rate, sse << 4), strict <, regular candidates first then FI 0..4. IntraModeChoiceHb<B> gained filterIntra (0..4, 5 = FILTER_INTRA_MODES). Emission: lossy HBD leaf16/leaf8 call writeFilterIntra(bsize, choice.filterIntra) and pass the mapped intra direction to writeBlockCoeffs; modeAbove/modeLeft and the UV mode CDF row follow DC_PRED. Chroma remains UV_DC_PRED. The HBD lossless branches, the HBD 64x64 leaf and all 8-bit paths are unchanged. Tests: P3-8h in test_p4_10_hbd.cpp (10-bit 8x8 and 16x16 all five FI modes from exact-FI-prediction fixtures, 12-bit 8x8 f=4, coded FILTER_PAETH residual); the HBD mode oracle now reads readFilterIntra, records FI modes and eobs and passes the mapped intra direction to the luma coefficient chain. No committed artifact changed; probe_p3_8h.py 27 cases + 2 determinism re-checks PROBE_OK with both decoders.

- Decode probes (FFmpeg/libdav1d, plus libaom for mono low-delay) confirm
  decoded raw equals encoder recon for 4:2:0 and monochrome restoration across
  single-tile/multi-tile/all-intra/low-delay P; FFmpeg acceptance includes
  `rst_mt_f0_2f.obu` and `rst_mono_128.obu`. Measured 2026-12-30:
  `av1_cli_tests` 56/56 cases / 949,541 assertions; Release CTest 25/25 in
  237.62 s; Debug ASan CTest 25/25 in 868.65 s.

## Where the deep detail lives

- `AGENTS.md` - the layer map with the standing rules and citations.
- `docs/provenance.md` - the function-by-function provenance table.
- `tools/golden_gen/README.md` - the extraction inventory, gate-line
  documentation, EC3 scope statement, REFERENCE PINNING note.
- `docs/bitstream.md`, `docs/emission.md`, `docs/color.md`,
  `docs/decode_conformance.md` - the bitstream path, the per-geometry
  emission walks, the chroma/color pipeline, and decoder-acceptance
  status.
