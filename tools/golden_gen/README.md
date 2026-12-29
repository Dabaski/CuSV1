# tools/golden_gen - SVT-AV1 golden-vector generator

Generates every golden vector used by the test suites in `src/`, directly
from the vendored SVT-AV1 tree (`third_party/SVT-AV1`). The extraction is
mechanical: `extract.ps1` locates each function/table in the SVT sources by
signature and copies it **verbatim** (byte-for-byte body, provenance comment
above each). No golden is hand-typed.

## Layout

- `extract.ps1` - pulls the symbols listed below out of
  `third_party/SVT-AV1/Source/Lib/...` into `svt_gen.c` (generated, committed
  so the gate is reproducible without re-running extraction). M1 (2026-12-17):
  the a4b five inter default CDF tables and the a4c inter tx-type table are
  recorded in `extract.ps1` as PROVENANCE ONLY - the committed `svt_gen.c`
  tail already carries them verbatim, hand-appended under the G2 pattern
  (`svt_gen.c` is the source of truth; the extractor entries are the
  provenance record, not a regeneration path for the tail).
- `shims.h` - plumbing only (typedefs, RTCD name resolutions like
  `svt_av1_dr_prediction_z1 -> ..._c`, `clip_pixel`), each citing its SVT
  header. No arithmetic.
- `composition.c` - wires the extracts together: dispatch-table population
  (`svtd_eb_pred[13][5]` / `svtd_dc_pred[2][2][5]`, the TX_32X32 and
  TX_64X64 columns populated via the SVTD_ADAPTER32 adapters and plain
  64x64 static functions), the FIVE 2D core pairs - documented
  specializations of `av1_tranform_two_d_core_c` / `inv_txfm2d_add_c`,
  all five enumerated:
  TX_4X4 (fwd_shift {2,0,0}, cos_bit 13/13),
  TX_8X8 ({2,-1,0}, 13/13),
  TX_16X16 ({2,-2,0}, col 13 / row 12),
  TX_32X32 ({2,-4,0}, 12/12),
  TX_64X64 (DCT-only, {0,-2,-2}, col 13 / row 10);
  the default scans up to 64x64 (svt_aom_init_iscan at W=H=32/64), the
  log_scale 1/2 quantizer entries
  (`svtd_quantize_fp_32x32/_b_32x32/_64x64/_b_64x64`, n_coeffs 1024/4096),
  and the frame-policy drivers (`svtd_frame_auto_32x32_blocks/_q`,
  `svtd_frame_v_dct_32x32/_q`, `svtd_frame_auto_64x64_blocks/_q`,
  `svtd_frame_v_dct_64x64/_q` - 2x2 grids on 64x64 / 128x128 frames with the
  FR-series REAL recon top-right gather), plus the entropy/bitstream
  composition blocks: the BSF3 packer family (svtd_bsf3_sps_payload/
  frame_header(+_v2)/frame_obu(+_v2)/encode_sps/tile_data(+_v2)), the
  TS-series token drives (svtd_ts1/ts2/ts3_drive,
  svtd_write/read_coeffs_txb, svtd_eob_from_coeffs), the chroma frame
  drivers (svtd_frame_chroma_*), the ECP1 partition helpers; M1 inter
  surface (2026-12-17): the forced-inter header walks
  (svtd_bsf3_frame_header_inter - the independent 88-bit decoder-order
  walk, svtd_bsf3_sps_payload_v3 stillPicture,
  svtd_bsf3_encode_sps_v3_multi, svtd_bsf3_frame_obu_v3_inter,
  svtd_a4a_drive), the forced-inter emission walks (svtd_inter_drive
  single 64x64 leaf, svtd_inter2x2_drive 2x2 32x32 grid, svtd_a4c_drive
  g32 TU assembly) with the is_inter wrappers
  svtd_write/read_coeffs_txb_ex and Ts1FrameContext.inter_ext_tx_cdf.
  P4-1 (2026-12-18) adds the independent spec-order header walk
  `svtd_p4_*` (at `4ccbca6`: `composition.c:8389-8636`, `SvtdP4Cell` `:8389`,
  `svtd_p4_sps_payload` `:8416`, `svtd_p4_frame_header` `:8463`,
  `svtd_p4_write_sps` `:8543`, `svtd_p4_frame_obu` `:8555`,
  `svtd_p4_drive` `:8575`, 12 cells `:8589-8614`; no l7/l8 calls). P4-2
  `b13fa88` extends the walk to 13 cells: `SvtdP4Cell.seq_level_idx`/
  `seq_tier` (`composition.c:8400-8403` at `4d79008`), the 5-bit
  `seq_level_idx` write and the tier bit when major > 3 (`:8428-8431`), and
  the 13th cell `kf_sps720p_64x64_q100` (`:8624-8625`); at `4d79008` the
  walk spans `:8389-8648` (`svtd_p4_drive` `:8582`, 13 cells `:8597-8626`);
  it reuses only the already-listed SVT extracts
  (`write_obu_header`, `svt_aom_uleb_size_in_bytes`/`svt_aom_uleb_encode`,
  `svt_aom_encode_td_av1`, `wb` writers, `add_trailing_bits`, `svt_log2f`).
- `main_primitives.c` - per-primitive golden dump (diffed against
  `expected_primitives.txt` by the validation gate).
- `main_frame.c` - frame-policy composition: raster 4x4 loop where each
  block's mode is decided by the D2 policy (all 13 PredictionModes scored by
  SAD, lowest wins, tie = lowest index) against RECONSTRUCTED neighbors.
  Outputs mode map + recon + coeffs.
- `main_fdct32_n2.c` / `fdct32_n2_stubs.c` / `fdct32_n2_alternatename.rsp` /
  `expected_fdct32_n2.txt` - the compiled-vendor oracle for
  `svt_av1_fdct32_new_N2` (`golden_fdct32_n2`, MSVC only). It includes
  `third_party/SVT-AV1/Source/Lib/Codec/transforms.c` directly and emits one
  input vector with the 32 N2 outputs at cos_bit 11, 12 and 13;
  `src/l3_transforms/tests/test_fdct32_n2_ref.cpp` replays it against the
  port. The alternatename list supplies link-only placeholders for unrelated
  vendor references and does not name the N2 function. This target is not
  part of the `golden_primitives` GATE.
- `main_grain.c` / `grain_wrapper_ref.c` / `grain_ref_shim.c` /
  `expected_grain.txt` - the compiled-vendor oracle for
  `svt_av1_add_film_grain` (`golden_grain`, MSVC only). It compiles the pinned
  `third_party/SVT-AV1/Source/Lib/Codec/grainSynthesis.c` plus the verbatim
  extracted wrapper and emits per-plane FNV checksums;
  `src/l10_filters/tests/test_grain.cpp` replays it against the port. The
  shim supplies only the vendor `svt_memcpy` dispatch and logging sink. This
  target is not part of the `golden_primitives` GATE.
- `main_subpel_controls.c` / `subpel_controls_stubs.c` /
  `expected_subpel_controls.txt` - the compiled-vendor oracle for
  `enc_mode_config.c` `md_subpel_me_controls` levels 0-10
  (`golden_subpel_controls`, MSVC only). It includes the pinned vendor
  `enc_mode_config.c` directly; the stubs satisfy unreferenced symbols in that
  TU. The G2 test in `src/l6_pipeline/tests/test_pipeline.cpp` replays every
  field against the port's production subpel-control derivation. This target is
  not part of the `golden_primitives` GATE.
- `main_wedge.c` / `wedge_oracle_stubs.c` / `expected_wedge.txt` - the
  compiled-vendor oracle for the WEDGE arm of `pick_interinter_mask`
  (`pick_interinter_wedge` / `pick_wedge`, plus `pick_wedge_fixed_sign`).
  `main_wedge.c` includes the pinned vendor `inter_prediction.c` and
  `enc_inter_prediction.c` directly and emits 36 WEDGE rows (9 wedge-capable
  block sizes x 2 fixtures x useRate 0/1) plus 18 fixed-sign rows. Replayed by
  `src/l17_inter/tests/test_p2_12c_wedge_golden.cpp`. Not part of the
  `golden_primitives` GATE.
- `main_intra_fast_cost.cpp` / `intra_fast_cost_bridge.c` /
  `svt_intra_fast_cost_gen.c` / `intra_fast_cost_stubs.c` /
  `expected_intra_fast_cost.txt` - Slice B0 compiled-vendor oracle for
  `svt_aom_intra_fast_cost` (`rd_cost.c:526`) driven over the CS4 64x64 color
  walk state from `expected_primitives.txt`. The bridge compiles vendor
  `rd_cost.c` directly with pinned CDF tables and helper extracts;
  `intra_fast_cost_stubs.c` contains link-only symbols outside the executed
  I-slice/palette-off/filter-off/no-UV path. Emits 5,429 candidate rows
  (plus header) with rate, distortion, cost and winner.
  `src/l6_pipeline/tests/test_intra_fast_cost_golden.cpp` replays all rows
  through the port `intraFastCost` and production rdlite winners. Not part of
  the `golden_primitives` GATE.
- `main_intra_stage.cpp` / `intra_stage_bridge.c` / `intra_stage_rtcd.c` /
  `svt_intra_stage_tables.c` / `intra_stage_stubs.c` /
  `expected_intra_stage.txt` - Slice B1 stage oracle compiling pinned vendor
  `rd_cost.c`, `transforms.c`, `inv_transforms.c`, `full_loop.c`,
  `md_config_process.c`, `coefficients.c`, `md_rate_estimation.c`,
  `cabac_context_model.c`, and `C_DEFAULT/encode_txb_ref_c.c` separately from
  `svt_p3rd_gen`. It emits forward coefficients, quantized levels,
  dequantized values, inverse reconstruction and coefficient bits for all 85
  CS4 blocks. The vendor setup uses `svt_aom_init_mode_probs`,
  `svt_av1_default_coef_probs`, `svt_aom_estimate_coefficients_rate`,
  `svt_aom_estimate_syntax_rate`, and the FP quantizer
  `svt_av1_quantize_fp_facade` (qindex 100, 8-bit, RDOQ and coefficient
  shaving off). Coefficient cost uses `av1_cost_skip_txb` for `eob == 0` and
  `svt_av1_cost_coeffs_txb` otherwise. The TX_64X64 forward hash is taken
  before `svt_handle_transform64x64` in-place packing, matching the port's
  pre-compaction `fwdTxfm2d64x64`; the generator packs the top-left 32x32
  before quantization as `quantizeFp64x64Token` does. The replay test in
  `src/l6_pipeline/tests/test_intra_stage_cs4_golden.cpp` passes
  **1,534/1,534 assertions** in Release and Debug ASan; no production code
  was changed.
- `main_svt_tx_quant.cpp` / `svt_tx_quant_bridge.c` /
  `svt_tx_quant_patterns.h` / `expected_svt_tx_quant.txt` and
  `replay_svt_tx_quant.cpp` - borrowed SVT transform/quantize fixture oracle.
  Provenance: parameter matrices and edge-case shapes are borrowed from the
  pinned SVT unit tests under `third_party/SVT-AV1/test/` (BSD 2-Clause
  Clear License and Alliance for Open Media Patent License 1.0; copyright
  notices are in the SVT test sources, including
  `Copyright(c) 2019 Netflix, Inc.` and `Copyright (c) 2016, Alliance for
  Open Media`). Pinned commit:
  `fd116158a00986d923db8a1fdddd0dbd5fd0e240`. No SIMD kernel is copied and
  no SVT RNG is reimplemented; deterministic inputs come from
  `svt_tx_quant_patterns.h`, and expected values come from direct calls to
  the pinned vendor C functions.
  Generator: `golden_svt_tx_quant` calls `svt_av1_transform_two_d_*_c` /
  `svt_av1_fwd_txfm2d_*_c` (plus `_N2_c` and `_N4_c` variants),
  `svt_av1_inv_txfm_add_c`, `svt_av1_quantize_fp[_32x32|_64x64]_c`,
  `svt_av1_highbd_quantize_fp_c`, `svt_av1_build_quantizer`,
  `get_scan_order`, `svt_av1_fwht4x4_c`, the pinned 1D transform kernels,
  and `svt_av1_txb_init_levels_c`. Expected file:
  `svt_tx_quant_vendor_v1` header plus **2,660 rows**, 2,661 lines,
  **114,133 bytes**, SHA-256
  `65D6AB0C43E58FF4BB7189FAB38A3E9F0D12CB167E1F00A9405EE344713EE251`.
  Row coverage: `fwd2d` 486 (SVT's 162 allowed shape/type pairs x 3 patterns),
  `fwd2d_n2` 162, `fwd2d_n4` 162, `inv2d` 597 (SVT's 199 non-lossless
  shape/type pairs x 3 patterns), `quant` 975 (13 shapes x bit-depth
  8/10/12 x qindex 0/25/100/200/255 x 5 edge patterns), `fwd1d` 36,
  `inv1d` 36, `fwht` 23, `scan` 162, `default_scan` 4, `token_scan64` 1,
  `levels` 16.
  Replay: `replay_svt_tx_quant` calls the port's production
  `transforms::fwdTxfm2d`, `invTxfm2dAdd`, `fwdTxfm2d*N2/N4`,
  `quantizeFp*`, `buildQuantTables`/`buildQuantTablesBd`,
  `quantizeFpHb`, 1D wrappers, `fwdFwht4x4`, `defaultScan*`,
  `l16_rdo::getScanOrder` and `l16_rdo::txbInitLevels`. Measured result:
  **rows=2660, assertions=7857, passed=7857, failed=0, unsupported=5**.
  The 5 unsupported rows are TX_64X64 IDTX (`fwd2d` x3, `fwd2d_n2`,
  `fwd2d_n4`), because `transforms::fwdTxfmSupported` rejects non-DCT types
  at 64x64; this is an explicit coverage gap, not a measured mismatch.
  Neither `golden_svt_tx_quant` nor `replay_svt_tx_quant` is registered with
  CTest.
- `main_svt_b2a_s4.cpp` / `svt_b2a_s4_bridge.c` /
  `svt_b2a_s4_pred_rtcd.c` / `svt_b2a_s4_stubs.c` /
  `svt_b2a_s4_vendor.txt` and `replay_svt_b2a_s4.cpp` - Slice B2a compiled-
  vendor S=4 luma-only full walk.
The generator compiles real pinned vendor
  `entropy_coding.c` and `enc_intra_prediction.c` into the bridge and links
  real vendor `transforms.c`, `inv_transforms.c`, `full_loop.c`,
  `md_config_process.c`, `coefficients.c`, `C_DEFAULT/encode_txb_ref_c.c`,
  `C_DEFAULT/filterintra_c.c`, `C_DEFAULT/variance.c`,
  `C_DEFAULT/intra_prediction_c.c`, `intra_prediction.c`, `rd_cost.c`,
  `md_rate_estimation.c`, `cabac_context_model.c`, `convolve.c`,
  `bitstream_unit.c`, `common_utils.c`, `svt_log.c`, and the test-only
  predictor RTCD bindings.
It constructs a real `PictureControlSet` with a `mi_grid_base`,
  per-leaf `ModeDecisionContext`/`BlkStruct`/`EcBlkStruct`, a 64-leaf MI
  grid, luma coefficient and partition neighbor arrays, and a live
  `FRAME_CONTEXT` seeded with qindex-100 default mode/token CDFs and updated
  in Z-order by the vendor entropy writer.
  Golden file `svt_b2a_s4_vendor.txt`: 195 lines, **34,505 bytes**,
  SHA-256
  `4366CF4B8161DBF66EF427CA713248D5AAE1C3FFBE2682387D26D80106A860EC`.
  It records 64 `leaf` rows (bidx, bx, by, top/left contexts, above/left
  modes, availability counts, mode, delta, txType, rate, distortion, cost,
  eob, per-leaf CDF hash, per-leaf NA hash), 64 explicit luma `qcoeff` rows,
  64 explicit per-leaf `recon` rows, the full `recon_y` plane, and the final
  luma-only bitstream/CDF/NA state.
  `replay_svt_b2a_s4` runs the production port luma-only walk with
  `pipeline::initRdliteFrameCtx`, `pipeline::decideBlockMode8x8`,
  `intra::buildIntraPredictors`, `transforms::fwdTxfm2d8x8`,
  `transforms::quantizeFp8x8`, `transforms::invTxfm2dAdd8x8`, and the
  production l7 entropy writer (`writePartition`, `updatePartitionContext`,
  `writeSkip`, `writeKfLumaMode`, `writeBlockCoeffs`).
Measured replay:
  **rows=64, assertions=25,668, passed=25,668, failed=0**, including
  **12,416/12,416 vendor-vs-committed-gate assertions**.
Final luma-only
  port state: `bitstream_len=102 bitstream_hash=678561305 cdf_hash=3936177724
  na_hash=2681817753`.
Neither `golden_svt_b2a_s4` nor `replay_svt_b2a_s4` is registered with CTest.
  TX_64X64 IDTX classification: SVT's test-only `is_txfm_allowed` permits
  `TX_64X64` + `IDTX` and the raw low-bit-depth vendor forward kernels have
  an IDTX path, but AV1 production ext-tx sets force `EXT_TX_SET_DCTONLY`
  for `txsize_sqr_up > TX_32X32` (`av1_ext_tx_used` row 0 allows only
  `DCT_DCT`), and the vendor inverse 64x64 facade asserts
  `tx_type == DCT_DCT`.
The port's `transforms::fwdTxfmSupported` rejects
  non-`DCT_DCT` at width/height >= 64; this is a port predicate/coverage gap
  at an SVT-test-matrix-only combination, not a production-signalable path
  and not a missing kernel.
No production code was changed for it.
- `main_deblock_me_skip.c` / `deblock_me_skip_bridge.c` /
  `deblock_me_skip_stubs.c` / `deblock_me_skip_vendor.txt` - INV-06
  compiled-vendor `me_based_dlf_skip` oracle.
The bridge compiles pinned
  `deblocking_filter.c` and calls its static `me_based_dlf_skip` on explicit
  PCS-like fields (I-slice early return, leaf/default/hierarchical multipliers,
  threshold boundary, prior DLF distance gate).
Golden: `deblock_me_skip_vendor_v1`
  plus 6 rows, 7 lines, 326 bytes, SHA-256
  `5762BFA5AB095A4EAA286EF687A16DBD9E4D20D77FF629FB182BBDAD62241406`.
  The replay test is in `src/l6_pipeline/tests/test_p5_3_deblock_apply.cpp`.
  `applyDeblockToRecon8` has an optional `DlfWalls*` overload that routes
  `doY`/`doUv` through `l10_filters::deblock::meBasedDlfSkip`; the null path
  uses an I-slice wall, preserving the keyframe behavior.
- `main_intra_prediction.cpp` / `intra_prediction_bridge.c` /
  `svt_intra_prediction_tables.c` / `expected_intra_prediction.txt` - the
  compiled-vendor prediction part of Slice B1. Includes the existing verbatim
  vendor predictor extract (`svt_gen.c` via `composition.c`) and drives it
  over all 85 CS4 blocks at the chosen luma mode/angle delta (derived from the
  same walk state) plus 4 zero-residual flat fixtures. Expected rows contain
  metadata, FNV hash and every predicted pixel byte.
  `src/l6_pipeline/tests/test_intra_prediction_cs4_golden.cpp` replays them
  against the production intra path. Not part of the `golden_primitives` GATE.
- `extract_p2search.ps1` / `p2search_shims.h` / `main_p2search.c` /
  `svt_p2search_gen.c` / `expected_p2search.txt` - the G4c/G4d subpel-search
  oracle (P2-1..P2-4, 2026-12-17). `extract_p2search.ps1` copies VERBATIM
  into `svt_p2search_gen.c` (38 blocks, no textual substitution): 18
  functions from `mcomp.c` + the `mcomp.h` pair `svt_mv_cost` /
  `svt_av1_is_subpelmv_in_range`, 11 functions/tables from `av1me.c` + its
  five `DIST` / `CHECK_BETTER*` / `SECOND_LEVEL_CHECKS_BEST` macros,
  `rd_cost.c`'s `svt_av1_get_mv_joint` and the `MvJointType` enum.
  `p2search_shims.h` holds minimal verbatim-field carriers plus the four
  reference LUTs (`eb_num_pels_log2_lookup`, `block_size_wide/high`,
  `mi_size_wide/high`, `svt_aom_eb_av1_var_offs`), each citing its SVT
  header. `main_p2search.c` is the only TU and emits 16 row families (665
  rows / 60,034 B ASCII+LF); replayed by
  `src/l5_motion/tests/test_p2search_golden.cpp` and, through the real l6
  binding, `src/l6_pipeline/tests/test_md_subpel_tree.cpp`. Separate from
  the main GATE.
- `extract_rdo.ps1` / `rdo_shims.h` / `main_rdo.c` / `svt_rdo_gen.c` /
  `expected_rdo.txt` - the G2 rate-estimation + mode-config oracle
  (`golden_rdo`), 6,615 lines / 672,983 B ASCII+LF at P4-3c `6f7fde0`
  (2026-12-18; sha256
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`; 21
  changed rows, net 0 lines: row 6,587 `dtrace9` case 0 A and 20 recon-hash
  rows 6,589/6,591/6,593-6,597/6,599-6,607/6,609/6,611/6,613/6,615). The
  P3-10 update (`8a5fcc3`) had put it at 672,981 B / sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F` (1
  changed `dtrace8` row + 29 `dtrace9` rows at 6,587-6,615); P4-3b slice 4
  `63f6f4f` re-baselined it to 672,983 B / 6,615 lines sha256
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` (rows
  6518 cmp 16 and 6551 cmp 17); P4-3c `6f7fde0` re-baselined it again to the
  current sha above (all 29 `.obu` + 17 raws byte-identical to `63f6f4f`).
  On 2026-12-26 the `fdct32N2` stage-2 fix re-baselined 22 of the 29
  `dtrace9` rows at lines 6,587-6,615 (still 672,983 B / 6,615 lines, sha256
  `A82EB8EE6750D0672A9DF859602B0DB14AF5E25FADD01B24560694F357715B43`);
  every non-`dtrace9` byte is unchanged.
  Both earlier states stay as P3-10 / slice 4 history; ledger in the P4-3b
  slice 4 and P4-3c subsections below; `golden_rdo` reproduces the committed
  file byte-identically at `6f7fde0`; history: 6,586 / 665,380 at P2-15b `e75d75b`, 6,582 / 664,574 at P2-15a
  `51e0ab7`, 6,578 / 663,938 at P2-14b `47a36bb`, 6,573 / 663,011 at P2-14a
  `b19692f`, 6,569 / 662,336 at P2-13b `2fe6b64`, 6,565 / 661,202 at P2-13a
  `3c74270`; P2-15b `e75d75b` appended
  4 `dtrace8` rows at 6,583-6,586 after P2-15a `51e0ab7` appended 4
  `dtrace7` rows at 6,579-6,582 after P2-14b `47a36bb` appended 1 `gmrot`
  row at 6,574 and 4 `dtrace6` rows at 6,575-6,578 after P2-14a `b19692f`
  appended 4 `dtrace5` rows at 6,570-6,573 after P2-13b `2fe6b64` appended
  4 `dtrace4` rows at 6,566-6,569; 661,202 -> 662,336 -> 663,011 -> 663,938
  -> 664,574 -> 665,380 B, exact byte-prefix extensions; history: 6,582 /
  664,574 at P2-15a, 6,578 / 663,938 at P2-14b, 6,573 / 663,011 at P2-14a,
  6,569 / 662,336 at P2-13b, 6,565 / 661,202 at P2-13a
  `3c74270` (4 `dtrace3` rows at 6,562-6,565); P2-12c2 appended 10 `pi_seg`
  rows at 6,561 / 660,376 B, P2-12d appended one `cmp` row at 6,551 /
  659,841 B, P2-12c re-baselined 567 rows and appended 32 at 6,550 / 659,338
  B, and P2-12e `092d933` left it unchanged; history: 6,550 / 659,338 at
  P2-12c, 6,551 / 659,841 at P2-12d, 6,518 / 658,222 at P2-12b, 6,517 /
  657,717 at P2-12a, 6,501 / 652,752 at P2-11a (unchanged by P2-11b), 6,497
  / 652,194 at P2-10b (P2-10a 6,497 / 652,196), 6,491 / 651,517 at P2-9a,
  6,473 / 650,057 at P2-8a, 6,455 / 648,468 at P2-7b, 5,311 / 579,777 at
  P2-6, 5,684 / 605,734 at P2-7a; every prefix byte-identical except the
  P2-12c re-baseline, after which 440d4ce -> fe87e45 -> c19fbc4 -> 3c74270
  -> 2fe6b64 -> b19692f -> 47a36bb -> 51e0ab7 -> e75d75b are exact
  byte-prefix chains; P3-10 `8a5fcc3` breaks the prefix chain at line 6,586
  only: `dtrace8` row 3 changed and the 29 `dtrace9` rows follow, while
  Sections 1-13 and 16 and all pure compiled-SVT rows stay byte-identical);
  replayed by `src/l16_rdo/tests/test_rdo_golden.cpp`,
  `src/l17_inter/tests/test_p2_8_helpers.cpp`,
  `src/l17_inter/tests/test_p2_9_model_rd.cpp` and
  `src/l17_inter/tests/test_p2_12c_mask_golden.cpp`
  plus the l6 `tests/test_p2_10_decision.cpp`, `test_p2_11_grid_decision.cpp`,
  `test_p2_12_compound.cpp`, `test_p2_12c_rate_bridge.cpp`,
  `test_p2_13_motion_mode.cpp`, `test_p2_14a_gm.cpp`, `test_p2_14b_gm_rot.cpp`,
  `test_p2_15_ifs.cpp` and `test_p2_15_ii.cpp` replay tests (the last seven
  include the P3-10 `tests/p3_10_dtrace9.h` header and replay the `dtrace9`
  rows)
  and the mode-config and md-inject tests. See the P2 golden surfaces
  section below.
- `extract_p3rd.ps1` / `p3rd_shims.h` / `main_p3rd.c` / `svt_p3rd_gen.c` /
  `expected_p3rd.txt` - the G-P3RD full-RD cost oracle (`golden_p3rd`,
  P3-1..P3-10 incl. P3-9b, 2026-12-17/18). Deliberately SEPARATE from G2
  (`golden_rdo`):
  G2's `rdo_shims.h` carries the reduced TX domain (TX_SIZES 4, MAX_TX_CATS
  3, TXFM_PARTITION_CONTEXTS 15) baked into the committed P2-6 rows, while
  the P3-1 bodies need the reference domain (TX_SIZES 5, MAX_TX_CATS 4,
  TXFM_PARTITION_CONTEXTS 21). `extract_p3rd.ps1` copies VERBATIM into
  `svt_p3rd_gen.c` (9,581 lines / 8,840 non-blank / 529,490 B LF-only at
  `016b5d7` - P3-9b added 578 lines / 506 non-blank / 29,700 B: the nine
  verbatim bodies at `:9005-9580`, banner `:9004`; 9,003 lines / 8,334
  non-blank / 499,790 B at `8a5fcc3` and `66765be` - P3-10 touched no
  extract, shim or generated body, only the 4 n8 `>> 2` fixture sites + the
  Section 17 banner in `main_p3rd.c`; 8,606 lines / 7,977 non-blank /
  480,948 B LF-only at
  `7fc81f1`; 8,080 lines / 7,497 non-blank / 453,993 B at `fae3c5d`; 6,752
  lines / 6,260 non-blank / 399,046 B at `964107d`; 5,708 lines / 5,291
  non-blank / 341,079 B at `5d2778d`; 3,738 lines / 3,463 non-blank /
  236,535 B at `1caa85a`): the
  `rd_cost.c` tx-size bits family + `svt_aom_full_cost` /
  `svt_aom_full_cost_pd0` + the `common_utils`/`inv_transforms.h` tables and
  pure helpers they read (P3-1); `svt_spatial_full_distortion_kernel_c`
  (`C_DEFAULT/picture_operators_c.c`) and
  `calc_scr_to_recon_dist_per_quadrant` (`product_coding_loop.c`, P3-2); the
  `rd_cost.c` coefficient-cost chain over `costCoeffsTxb`/`costSkipTxb` +
  `coefficients.c/h` scan/nz-map tables + default token CDF tables + the
  rate-estimation helpers (P3-2b); and `intra_mode_context` + the
  skip/kf-Y/skip-mode/intra-inter/getters + `collect_neighbors_ref_counts`
  + `coding_loop_context_generation` + `product_coding_loop_init_fast_loop`
  (P3-3); the recon / `perform_dct_dct_tx` / `full_loop_core` /
  `svt_aom_full_loop_uv` blocks plus the leaf helpers and RTCD C bodies they
  call (P3-4); the `product_full_mode_decision` helper family
  (`is_inter_compound_mode`, `is_inter_singleref_mode`,
  `have_nearmv_in_inter_mode`, `av1_drl_ctx`, `svt_av1_allow_palette`,
  `uni_psy_bias`, `derive_ssim_threshold_factor_for_full_md`) + the
  `svt_aom_product_full_mode_decision` body itself (P3-5); and the DCT-only
  TX search surface (`av1_ext_tx_used`, `tx_type_group`, `get_end_tx_depth`,
  `copy_txt_data`, `get_tx_type_group`, `search_dct_dct_only`,
  `av1_txt_rate_est`, `derive_ssim_threshold_factor_for_tx_type_search`,
  `tx_type_search`, `init_tx_cand_bf`, `update_tx_cand_bf`,
  `perform_tx_partitioning`, `get_start_end_tx_depth`, P3-6); the OQ default
  mode-decision-config composition (`svt_aom_sig_deriv_mode_decision_config_default`
  + the level-getter / `set_cdf_controls` / `mfmv_controls` /
  `set_pic_pd0_lvl_default` / DLF helper family from `enc_mode_config.c`) and
  `derive_intra_coeff_level` / `derive_inter_coeff_level`
  (`md_config_process.c`, P3-7b); and the CFL kernel + cost/alpha surface
  (`get_scaled_luma_q0`, `svt_cfl_predict_lbd_c`,
  `svt_cfl_luma_subsampling_420_lbd_c`, `svt_subtract_average_c`,
  `cfl_idx_to_alpha`, `compute_cfl_ac_components`, `av1_cost_calc_cfl`,
  `md_cfl_rd_pick_alpha`, `svt_aom_get_intra_uv_fast_rate` and its pure
  helpers, P3-8a; and `svt_aom_subsize_lookup`, `num_ns_per_shape`,
  `ns_blk_offset_md`, `ns_blk_offset_128_md`, `from_shape_to_part`,
  `get_sqr_bsize_idx`, `get_partition_subsize`, `partition_mi_offset`,
  `svt_aom_partition_rate_cost`, `svt_aom_do_md_recon`, `update_part_neighs`
  and `test_depth`, P3-9a); and `from_part_to_shape` plus
  `update_skip_nsq_based_on_split_rate` / `_sq_recon_dist` /
  `update_skip_nsq_shapes` / `_sq_txs` + `eval_sub_depth_skip_cond1` +
  `md_update_all_neighbour_arrays_multiple` + `test_split_partition` +
  `svt_aom_pick_partition` (P3-9b). `p3rd_shims.h` (1,608 lines / 76,929 B
  at `016b5d7`: P3-9b +87/-6 = +84 non-blank added, +4,120 B: the four
  skip-family control structs `NsqPsqTxsCtrls` / `NsqSearchCtrls` /
  `DepthEarlyExitCtrls` / `SkipSubDepthCtrls` `:1152-1183`, the
  `ModeDecisionContext` partition windows `:1197-1206`,
  `CONSERVATIVE_OFFSET_0` / `AGGRESSIVE_OFFSET_1` `:102-104`, the extracted
  declarations `:1517-1530`, per-node geoms in `get_blk_geom_mds`
  `:1532-1541`, the four-arm `get_skip_processing_nsq_block` shim
  `:1563-1577` and the `md_encode_block` `node_mds_idx` argument
  `:1587-1596`; 1,527 lines / 72,809 B at `8a5fcc3` and `66765be`; 1,352
  lines / 64,076 B at
  `7fc81f1`; 1,262 lines / 59,411 B at
  `fae3c5d`; 1,048 lines / 50,250 B at `964107d`; 976 lines / 47,088 B at
  `5d2778d`; 572 lines / 25,080 B at `1caa85a`) holds the minimal
  verbatim-field carriers; `main_p3rd.c` (5,500 lines / 254,381 B at
  `016b5d7`: P3-9b +662/-7 = +655 non-blank added, +33,525 B, the Section 18
  `part_tree` machinery at `:4820-5460`: banner/row-layout comment
  `:4820-4856`, `PartTreeFx` `:4861-4867`, `PartTreeCase` `:4869-4892`,
  `pt_defaults` `:4894`, `pt_build` `:4918`, `pt_emit` `:4994`,
  `emit_part_tree` `:5177`, cases `:5180-5460`, call `:5498`; plus the
  depth-bias term and deterministic `total_rate` / `full_dist` / `mode` /
  `has_coeff` / `cnt_nz_coeff` fills in `p3rd_part_encode_block`
  `:4348-4368`, `p3rd_part_node_geom[21]` `:4308`, and the signed
  `g_partDepthBias` `:4300`; 4,845 lines / 220,856 B at `8a5fcc3`, P3-10
  +18/-11: four n8 `>> 2` fixture sites at `:423-424`, `:506-507`,
  `:659-660`, `:2817-2818` + the Section 17 banner at `:4262`;
  4,838 lines / 220,402 B at `66765be`; 4,262 lines / 194,117 B at `7fc81f1`;
  3,830 lines / 174,496 B
  at `fae3c5d`; 2,974 lines / 147,368 B at `964107d`; 2,382 lines / 115,567 B
  at `5d2778d`; 1,333 lines / 61,901 B at `1caa85a`) emits thirty-three row
  families across Sections 1..18 (Section 11 is P3-4, Section 12 is P3-5,
  Section 13 is P3-6, Section 14 is P3-7a, Section 15 is P3-7b, Section 16
  is P3-8a, Section 17 is P3-9a, Section 18 is P3-9b; the output has no
  in-band section markers - each row carries its tag): `fc_txsz` 20,
  `fc_txsz_wrap` 12, `fc_full` 21,
  `fc_full_pd0` 6 (P3-1), `rd_quad` 12 (P3-2), `txb` 95, `txb_pd0` 76,
  `txb_comp` 5, `txb_upd` 8 (P3-2b), `ctxgen` 24 (P3-3), `fl_recon_luma` 5,
  `fl_recon` 5, `fl_tx` 6, `fl_loop` 14 (P3-4), `full_md_drl` 12, `full_md`
  19 (P3-5), `tx_dct_only` 22, `tx_start_end` 19, `full_tx` 27 (P3-6),
  `tx_cdf` 4 (P3-7a), `mode_cfg` 118, `coeff_lvl` 36 (P3-7b), `cfl_alpha`
  256, `cfl_predict` 126, `cfl_ac` 7, `cfl_ac_comp` 7, `cfl_cost` 33,
  `cfl_pick` 6, `cfl_uvrate` 20 (P3-8a), `part_ctx` 10, `part_rate` 47,
  `part_depth` 34 (P3-9a), `part_tree` 42 (P3-9b) = 1,154 rows / 118,071 B
  ASCII+LF at `016b5d7`, sha256
  E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA.
  Section 18 appended 42 `part_tree` rows at lines 1113-1154; the first
  1,112 rows (the whole `8a5fcc3` file, 100,578 bytes) are byte-identical at
  `016b5d7` (prefix diff 0; append-only). At `8a5fcc3` the file was 1,112
  rows / 100,578 B sha256
  93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8;
  P3-10 changed 21 rows there (no row added or removed; the n8 `>> 2`
  MI-width fix moves txfm-context output entries only): `fc_txsz` 0, 13,
  14; `fc_txsz_wrap` 1, 2, 4, 5, 6, 7, 8, 9; `fc_full` 7..13, 20; `full_tx`
  4, 5. At `66765be` the file was 1,112 rows / 100,566 B sha256
  001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A; live
  `golden_p3rd` re-run at this P3-9b docs pass: 118,071 B / same sha256 /
  diff 0. The per-row old/new ledger for P3-10 is in `docs/provenance.md`;
  the P3-9b Section 18 layout and row table are in `docs/provenance.md` too.
  (P3-1..P3-2 were 71 rows / 10,701 B sha256 F54316AA...52488930 at
  `8ffa80f`; P3-2b -> 255 rows / 21,819 B, P3-3 -> 279 rows / 24,183 B,
  P3-4 -> 309 rows / 27,418 B sha256 9D067E33...964ED32, P3-5 -> 340 rows
  / 34,388 B sha256 880F37EA...641C34F, P3-6 -> 408 rows / 44,492 B sha256
  C6722D8A...AFCC70, P3-7a -> 412 rows / 44,628 B sha256
  2B97AB04...3F53ECB, P3-7b -> 566 rows / 72,782 B sha256
  992BEB09...4882223, P3-8a -> 1,021 rows / 91,495 B sha256
  4656DB8B...282449C9, P3-9a -> 1,112 rows / 100,566 B sha256
  001F1E0D...41B42A, each append-only; the 91,495-byte P3-8a prefix is
  byte-identical at `66765be`; the 24,183-byte P3-3 prefix is byte-identical
  at `7fc81f1`, as are the 34,388-byte P3-5, 44,492-byte P3-6, 44,628-byte
  P3-7a and 72,782-byte P3-7b prefixes. P3-10's 21 changed rows are all in
  the 1,112-row set inherited from `66765be`; every other row of that set
  is byte-identical at `8a5fcc3`; P3-9b appended 42 `part_tree` rows at
  1113-1154 (100,578-byte prefix byte-identical at `016b5d7`) -> 1,154 rows
  / 118,071 B sha256
  E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA.)
  Replayed by
  `src/l16_rdo/tests/test_p3_1_full_cost.cpp`,
  `src/l6_pipeline/tests/test_p3_2_rd_dist.cpp`,
  `src/l6_pipeline/tests/test_p3_2b_txb.cpp`,
  `src/l6_pipeline/tests/test_p3_3_ctxgen.cpp`,
  `src/l6_pipeline/tests/test_p3_4_full_loop.cpp`,
  `src/l6_pipeline/tests/test_p3_5_full_md.cpp`,
  `src/l6_pipeline/tests/test_p3_6_full_tx.cpp`,
  `src/l6_pipeline/tests/test_p3_7_tx_cdfs.cpp` and
  `src/l6_pipeline/tests/test_p3_9_partition.cpp` (Section 17) and
  `src/l6_pipeline/tests/test_p3_9b_partition_tree.cpp` (Section 18; new at
  `016b5d7`, 532 lines / 25,770 B / 515 non-blank, 2 cases / 2,797
  assertions);
  `test_p3_7b_mode_cfg.cpp` replays Section 15 and `test_p3_4_full_loop.cpp`'s
  P3-8 cases replay Section 16; the Section 14 reference bytes come from
  `tools/extract_tx_cdfs.ps1` -> `tools/golden_gen/tx_cdfs_ref.inc` (the
  same script writes the l7 tables, see P3-7a). The P3-10 re-baselined rows
  are replayed by the same `test_p3_1_full_cost.cpp` cases (the `fc_txsz` /
  `fc_txsz_wrap` / `fc_full` rows) and the l6 `test_p3_6_full_tx.cpp` TX row
  replay; no new `golden_p3rd` rows or families were added by P3-10. P3-9b
  appended Section 18; the row-count cases moved 32 -> 33 tags and pin
  `part_tree` 42 in `test_p3_1_full_cost.cpp`, `test_p3_7b_mode_cfg.cpp`,
  `test_p3_2b_txb.cpp` and `test_p3_4_full_loop.cpp`.
  Separate from the main GATE and from `golden_rdo`/`golden_p2search`. See
  the P3 golden surfaces section below.

- `extract_p4lvl.ps1` / `p4lvl_shims.h` / `main_p4lvl.c` /
  `svt_p4lvl_gen.c` / `expected_p4lvl.txt` - the G-P4LVL P4-2 level-
  derivation oracle (`golden_p4lvl`; 52 rows / 2,462 B ASCII+LF, sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15` at
  `4d79008`; target added by P4-2 `b13fa88`; separate from the main GATE,
  G2, G4, P3RD and P4HDR). `extract_p4lvl.ps1` (77 lines / 67 nb / 3,479 B)
  copies VERBATIM into `svt_p4lvl_gen.c` (148 lines / 144 nb / 6,706 B):
  `does_level_match` (`entropy_coding.c:101-109`) and
  `set_bitstream_level_tier` (`:111-234`); `p4lvl_shims.h` (49 lines /
  42 nb / 1,734 B) carries the minimal reference-named fields
  (`static_config.level`, `seq_header.max_frame_width/height`,
  `operating_point[32].seq_tier`, `frame_rate`, `level[32]`, `BitstreamLevel`;
  `MAX_NUM_OPERATING_POINTS = 8 * 4 = 32`); `main_p4lvl.c` (116 lines /
  112 nb / 5,323 B) is the only TU (`#include "svt_p4lvl_gen.c"`) and emits
  52 rows; no textual substitution inside any extract. Row shape:
  `<id> <maxW> <maxH> <fps> <explicitLevel> <major> <minor> <tier> <op>` -
  `explicitLevel` is the reference `static_config.level` encoding (0 =
  derive, 20..63 = major*10+minor); `op` = count of the 32 operating points
  that received the identical `{level, tier}` (32; a negative count would
  mean drift). Replayed against the l7 port by
  `src/l7_entropy/tests/test_p4_2_level.cpp` and against the l8 generic
  writer's SPS level bits by `src/l8_bitstream/tests/test_p4_2_level.cpp`.
  Rows cover the whole chain 2.0..6.2, luma-pel / dim-multiplier /
  display-rate boundaries, the `{9, 3}` -> seq_level_idx 31 default
  (8192x4352@121) and explicit 20/23/30/33/40/41/43/50/53/60/62/63
  overrides; the full 52-row table is in the P4-2 subsection below.
- `main_p4hdr.c` / `expected_p4hdr.txt` - the G-P4HDR P4-1 header
  parameterization oracle (`golden_p4hdr`; 12 rows / 1,155 B ASCII+LF,
  sha256 `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`
  at `4ccbca6`; target added by P4-1 `56afbc2`; separate from the main
  GATE, G2, G4 and P3RD). P4-2 `b13fa88` appends the 13th cell
  `kf_sps720p_64x64_q100`: at `4d79008` 13 rows / 1,261 B, sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`; the
  first 12 rows are byte-identical to the `4ccbca6` blob. `main_p4hdr.c`
  (23 lines / 22 non-blank / 1,121 B) is the only TU
  (`#include "composition.c"`; `main` calls `svtd_p4_drive`); the writer is
  the independent spec-order walk in `composition.c` named in the
  `composition.c` bullet above (the walk and `SvtdP4Cell` at `:8389-8648`
  at `4d79008`, 13 cells `:8597-8626`; `:8389-8636`, 12 cells `:8589-8614`
  at `4ccbca6`). `expected_p4hdr.txt` row layout: `<cellId> <nbytes>
  <hex bytes...>` - the complete TD + SPS OBU + OBU_FRAME(s) stream per
  cell. Replayed full-stream by
  `src/l8_bitstream/tests/test_p4_1_header_config.cpp`
  (`P4-1: generic writer matches the independent svtd_p4 walk on the new
  cells`: `:886` at `4ccbca6`, `:899` at `4d79008`, with the `in.good()`
  REQUIRE at `:901`; the 13th cell is registered at `:506` at `4d79008`).
- `main_p4rps.c` / `expected_p4rps.txt` - the G-P4RPS P4-6 F0 RPS/header
  oracle (`golden_p4rps`; 6 rows / 233 B ASCII+LF, sha256
  `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf` at
  `8e85786`; target added by P4-6 F0 `8e85786`; separate from the main GATE,
  G2, G4, P3RD, P4HDR and P4LVL). `main_p4rps.c` (64 lines / 63 nb / 3,185 B)
  is the only TU: it walks the independent generic header writer
  `svtd_p4_write_sps` (F0 StreamConfig: 64x64 4:2:0 q100 30fps,
  `still_picture=0`) and the `wb` header-bits probe for the keyframe header,
  and prints pure-oracle RPS rows from the pinned reference RPS table
  (`av1_generate_rps_info` is NOT extracted as compiled SVT - named fallback;
  the rows encode the reference's all-intra KEY_FRAME result: refresh mask
  0xFF, primary_ref PRIMARY_REF_NONE 7, ref lists 0, show_frame 1). Row
  shape: `sps <n> <hex...>` (11 bytes `0a 09 00 00 00 02 af ff 98 30 21`),
  `fhdr <n> <hex...>` (6 bytes `10 d9 00 00 00 40`), then 4 rows
  `rps <f> 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0`. Replayed against the l6 RPS
  driver by `src/l6_pipeline/tests/test_p4_6_rps.cpp` (80 asserts), against
  the l8 SPS/header bits and `assembleFrameTu` by
  `src/l8_bitstream/tests/test_p4_1_header_config.cpp:1013`/`:1058`, and
  against the l19 F0 driver by `test_forced_inter_driver.cpp:712`; 6 rows
  are listed in the P4-6 F0 subsection below.
- `main_p4rps_f1.c` / `expected_p4rps_f1.txt` - the G-P4RPS-F1 P4-6 F1
  low-delay P header/RPS oracle (`golden_p4rps_f1`; 11 rows / 435 B
  ASCII+LF, sha256
  `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db` at
  `4c8d63b`; target added by P4-6 F1 `4c8d63b`; separate from the main GATE,
  G2, G4, P3RD, P4HDR, P4LVL and P4RPS). `main_p4rps_f1.c` (210 lines / 202
  nb / 10,917 B) is the only TU: the independent generic header walk
  (`svtd_p4_write_sps` + `writeFrameHeaderObu` + `wb` bits, replaying the
  committed F0 frame-0 key header `khdr_f0 = 10 d9 00 00 00 40` and artifact
  A inter header `ihdr_a = 30 e0 20 00 00 43 64 00 00 02 80`) plus pure-oracle
  RPS rows from the pinned reference LD-CQP table (`refresh_frame_context`
  BACKWARD, `primary_ref` 0 for P_SLICE, LD-CQP refresh masks 0x02/0x04/0x01,
  LAST slots 0,1,2). Row order: `sps`, `khdr_f0`, `khdr`, `ihdr_a`, `rps 0`,
  `rps 1`, `ihdr 1`, `rps 2`, `ihdr 2`, `rps 3`, `ihdr 3` (11 rows; `khdr` =
  `10 59 00 00 00 40` = F1 keyframe with BACKWARD bit; `ihdr 1/2/3` = 11-byte
  inter headers `30 00 40 00 00 41 64 00 00 02 80` / `30 00 84 92 49 41 64 00
  00 02 80` / `30 00 29 24 92 41 64 00 00 02 80`; the rps rows are listed in
  the P4-6 F1 subsection below).- P4-1 (`56afbc2`, 2026-12-18) header parameterization: `src/l7_entropy/
  header_symbols.{h,cpp}` gains the monochrome arm (`HdrSeqHeader.monochrome`
  `header_symbols.h:112`; `writeColorConfig` `header_symbols.cpp:709-736`;
  `encodeQuantization` `:346-352`); new `src/l8_bitstream/stream_writer.{h,cpp}`
  (145 lines / 132 non-blank / 7,492 B and 351 / 332 / 15,869 B) adds
  `StreamConfig` (`stream_writer.h:39`), `FrameConfig` (`:80`),
  `codedWidth`/`codedHeight` (`:101-102`), `buildSeqHeader` (`:106`),
  `buildFramePcs` (`:111`), `writeSequenceHeaderObu` (`:118`),
  `writeFrameHeaderObu` (`:124`), `assembleFrameObu` (`:133`) and
  `assembleStream` (`:141`); implementations `stream_writer.cpp:46`
  (`validateStream`), `:105-106`, `:108` (`buildSeqHeader`), `:169`
  (`buildFramePcs`), `:264`, `:284`, `:294` and `:319`. The v1..v6
  writers/assemblers and every committed artifact are untouched.
  Zero-invention oracle: `test_p4_1_header_config.cpp:758` (1 case / 141
  assertions) parses all 21 committed artifacts with an independent bit
  reader into `StreamConfig`/`FrameConfig` (no per-artifact config table)
  and re-encodes through the generic writer: 21/21 SPS OBUs and 21/21 full
  streams byte-identical. New cells: `svtd_p4` -> `expected_p4hdr.txt` 12
  rows; P4-1 6 cases / 477 assertions; l7 105/105 / 97,701; l8 49/49 /
  7,723; ctest 20/20 @ 377.67 s; +490 non-test non-blank src lines (l7 26
  added / 2 deleted, l8 464). Details/deviations in the P4 section below.
- P4-8 (`58afb59`, 2026-12-18) C ABI + CLI: `src/l20_api/include/cusv1/
  av1_gpu_enc.h` (98 nb), `src/l20_api/av1_gpu_enc.cpp` (289 nb),
  `src/l20_api/CMakeLists.txt` (8 nb); `tools/cli/y4m_reader.{h,cpp}`
  (61 + 193 nb), `tools/cli/ivf_writer.{h,cpp}` (27 + 72 nb),
  `tools/cli/cli_main.cpp` (272 nb), `tools/cli/{cli.h,main.cpp,
  CMakeLists.txt}` (7 + 2 + 13 nb), `tools/cli/tests/test_cli.cpp` (649 nb)
  + `test_harness.cpp` (5 nb); ctest target #21 `cli`; root `CMakeLists.txt`
  +2 lines. Gate: CLI 64x64 4:2:0 q100 `.obu` 165 B ==
  `structural_keyframe_color32.obu`; mono `.obu` 440 B ==
  `structural_keyframe_d64.obu`; `--recon` 6,144 B == the committed CS4 F0
  raw; `.ivf` 209 B = 32 + 12 + TU; ffmpeg 8.0.1 libdav1d + libaom-av1
  exit 0, decoded == recon; +1,042 non-test nb (l20 395 + cli 647); tests
  +654; cli 8 cases / 1,916 assertions; ctest 21/21 @ 379.94 s.
  Details/deviations in the P4 section below.
- P4-11 (`4ccbca6`, 2026-12-18) decode conformance harness:
  `tools/verify_stream.ps1` (190 nb / 9,222 B) + `tools/conformance_matrix.ps1`
  (332 lines / 319 non-blank / 19,678 B at `4ccbca6`) +
  `docs/conformance_matrix_2026-12-18.md` (59 lines / 9,607 B, LF, ASCII,
  sha256 `2FA91435920B127D4B8D5E56B2D4F5C81BFA1FE4B28D5D1D01F0CD963355ECDE`);
  matrix PASS 30 FAIL 0 SKIP 0 (Section A 21, B 6, C 3); tools/docs only,
  no build input change; ctest 21/21 @ 379.86 s. Details/deviations in the
  P4 section below.
- P4-2 (`b13fa88`, 2026-12-18 05:11:30 -0500) level derivation:
  `src/l7_entropy/header_symbols.{h,cpp}` (+142 nb cpp / +39 nb h; at
  `4d79008` 1,561 lines / 1,477 nb / 68,077 B and 595 / 554 / 28,901 B) adds
  the `HdrBitstreamLevel`/`HdrLevelScs` carrier (`header_symbols.h:571-589`)
  and the verbatim port `doesLevelMatch` (`header_symbols.cpp:1358`) +
  `setBitstreamLevelTier` (`:1373`; explicit `static_config.level` override,
  ordered chain 2.0..6.2, `{9, 3}` -> seq_level_idx 31, 32-operating-point
  loop `:1492`, tier 0). `StreamConfig.levelMajor/Minor` replaced by
  `frameRate`/`level` (`stream_writer.h:65-66`); `validateStream` refuses
  out-of-range level / non-positive or non-finite fps; `buildSeqHeader`
  calls `entropy::setBitstreamLevelTier` and fills `level_major`/
  `level_minor`/`seq_tier` (`stream_writer.cpp:169-180`); `Av1GpuCfg` tail
  fields `level`/`max_width`/`max_height` (`av1_gpu_enc.h:66-73`); CLI
  `--level`/`--sps-max WxH`. Oracle: `golden_p4lvl` 52 rows / 2,462 B (table
  in the P4-2 subsection); `golden_p4hdr` 12 -> 13 rows / 1,155 -> 1,261 B
  (first 12 byte-identical). Artifact: `structural_keyframe_sps720p.obu`
  169 B sha256 `B8B6FA94...B44946F8` (SPS max 1280x720, seq_level_idx 8 =
  level 4.0, tier 0, coded frame 64x64 fso=1; ffprobe level=8 width=64
  height=64; ffmpeg 8.0.1 libdav1d + libaom 6,144 B, F0.Y/U/V 0 differing vs
  CS4 recon); existing 21 `.obu` + 10 raws byte-identical. Matrix:
  B-07/B-08 -> PASS 32 (A 21, B 8, C 3). Tests: l7
  `test_p4_2_level.cpp` 3 cases / 539 assertions; l8 `test_p4_2_level.cpp`
  2 / 47 (live; the P4-2 message's "51" is the net l8 delta incl. +4 from
  the 13th P4-1 cell); `test_p4_1_header_config.cpp` 13th cell; `test_cli`
  P4-2 case.
  RED: C2039 `HdrLevelScs` (`test_p4_2_level.cpp:61`), C2039 `level`
  (`test_p4_1_header_config.cpp:173`) / `frameRate` (l8 P4-2 `:36`).
  Mutations: M1 4.1 fps bound 60.0 -> 59.0 (l7 P4-2 3 cases | 2 passed | 1
  failed, 4 failed assertions: `auto_1280x720_153_4_0` major 5 == 4 / minor
  0 == 1, `auto_1920x1080_68_4_1` major 5 == 4); M2 `level_minor + 1` (l8
  P4-2 2 cases | 0 passed | 2 failed, 12 failed assertions). GREEN: l7
  108/108 / 98,240; l8 51/51 / 7,774; cli 9/9 / 2,283; ctest 21/21 @
  386.87 s. +302 non-test nb (l7 181, l8 31, l20 50, cli 40).
  Deviations/handoff in the P4-2 subsection below.
- P4-3 (`4d79008`, 2026-12-18 05:31:13 -0500) generic keyframe SB-grid walk:
  `src/l6_pipeline/pipeline.{h,cpp}` (+221 nb; `encodeFrameKeyframeGridQ`
  `pipeline.cpp:2551`, decl `pipeline.h:296`) walks one tile in raster SB
  order with one all-NONE 64x64 leaf per SB (DC_PRED luma+UV, skip=0 real
  qindex residual, TX_64X64 luma + TX_32X32 chroma, reference edge counts +
  visible-only residual, mono); `src/l7_entropy/entropy.{h,cpp}` (+32 nb)
  adds the trailing `plane_mi_cols`/`plane_mi_rows` context clamp to
  `writeBlockCoeffs` (`entropy.cpp:2525-2549`) / `readBlockCoeffs`
  (`:2565-2588`), default 0 = pre-P4-3 (reference `get_txb_ctx` :258-261; NA
  update keeps the full TU extent :596-603); `src/l20_api` (+150 nb) keeps
  the pinned 64x64 decision walks and routes other geometries through
  `runKeyframeGrid`; `genericGeometrySupported` (`av1_gpu_enc.cpp:71`)
  requires W/H multiples of 8, max dim 256, every SB root with
  has_rows && has_cols; CLI (+9 nb) usage/version text. Five additive
  artifacts + five recon raws (full table in the P4-3 subsection): 128x64
  2,153 B sha `8D79C8BE...B89C69D` / raw 12,288; 128x128 4,269 B sha
  `1B81F225...5AD3A4` / raw 24,576; 192x128 6,443 B sha `74D24583...C23A3A`
  / raw 36,864; 176x168 9,594 B sha `A18F4FC3...C17B47` / raw 44,352 (3x3
  SBs, partial 48-px right / 40-px bottom); 128x64 mono 785 B sha
  `351578D4...E63AA8` / raw 8,192; total 27 `.obu` + 15 raws; existing 21
  `.obu` + 10 raws byte-identical. Oracle: l6
  `test_p4_3_keyframe_grid.cpp` 3 cases / 66,777 assertions - independent l7
  read-back (`readPartition`/`readSkip`/`readKfLumaMode`/`readUvMode`/
  `readBlockCoeffs`) + `ecFrameCdfsEqual` + full-tile consumption (no
  compiled-SVT `write_modes_sb` symbol oracle). Matrix B-09..B-13 -> PASS 37
  (A 21, B 13, C 3); all five decode ffmpeg 8.0.1 libdav1d + libaom-av1
  with 0 differing bytes vs recon. RED: compile C2664 `writeBlockCoeffs`
  `transforms::TxType` -> `entropy::TxType` (`pipeline.cpp:2645`/`:2706`) +
  C2665 `readBlockCoeffs` (`test_p4_3_keyframe_grid.cpp:147`/`:162`); decode
  RED on the first all-NONE 176x144 attempt: libaom `Corrupt frame detected`
  / `Failed to decode tile data` (0 bytes), libdav1d 38,016 B diff=4198
  first=22528 (=176*128, bottom SB row); root cause bottom SB row
  has_rows=0 -> reference 2-symbol `partition_gather_vert_alike` decodes
  symbol 0 as PARTITION_HORZ, so a 64x64 NONE leaf is not signalable at a
  16-px row; resolution all-NONE needs has_rows && has_cols (>=32-px partial
  edges stay all-NONE, 176x168; <32-px refused: 176x144, 1280x720 frame).
  M1c write-side clamp loosened +4 mi units: 176x168 diff=15103 first=11392
  (=176*64+128), l6 P4-3 filter 3 cases | 2 passed | 1 failed, 7,821 failed
  of 66,777. GREEN: l6 428/428 / 634,023; cli 10/10 / 35,195; l7 108/108 /
  98,240; ctest 21/21 @ 385.02 s. +412 non-test nb (l6 221, l7 32, l20 150,
  cli 9). Deviations/handoff in the P4-3 subsection below.
- P4-3 tail (`fbd3866`, 2026-12-18 06:15:07 -0500) forced recursive keyframe
  partition tree + 176x144 / 1280x720 artifacts: `src/l6_pipeline/pipeline.{h,cpp}`
  (+494 added / -198 superseded non-blank) adds the recursive tree
  in `encodeFrameKeyframeGridQ` (`pipeline.h:284-319`, `pipeline.cpp:2535-3012`):
  64x64 `PARTITION_NONE` iff `has_rows && has_cols`, else
  `PARTITION_SPLIT` (one-false gathered 2-symbol alias, SPLIT = 1; both-false
  symbol-less SPLIT), 32x32 SPLIT always, 16x16 NONE full 10-symbol CDF,
  children TL/TR/BL/BR with out-of-frame skipped; 64x64 leaf unchanged;
  16x16 leaf `[skip=0][kf DC luma][uv DC cfl=1][filter-intra flag 0][TX_16X16
  luma][U,V TX_8X8]`; new `updatePartitionContextFull` writes the full-height
  left array (fixes the `&15` ring bug: a 64x64 SPLIT below a split row needs
  the left byte from the preceding 16x16 leaf); `keyframeGridGeometryValid`/
  `keyframeGridLeafCount` (multiples of 8, max 4096, reached 16x16 leaves
  full; admits 32x32/48x48/64x80/80x64/64x96/176x144/1280x720; refuses
  72x64/64x72); per-leaf DFS coeff/eob indexing. `src/l7_entropy/entropy.{h,cpp}`
  (+71/-7 nb): `DcSignLevelCoeffNaT<N>` (`<64>` stays 128 B - fixes
  the l19 stack overflow at `test_forced_inter_driver.cpp:410` when the
  single struct grew to 1024 B; `<1024>` wide NA for the walk),
  `writeBlockCoeffs`/`readBlockCoeffs` templates with `<64>`/`<1024>`
  instantiations (`entropy.cpp:2840-2867`). `src/l20_api/av1_gpu_enc.cpp` (+13/-44) delegates
  `genericGeometrySupported` to the predicate, sizes per-leaf buffers by
  `keyframeGridLeafCount`, routes pinned 64x64 vs generic, returns real recon
  dims; `tools/cli/cli_main.cpp` (+9/-7) usage/refusals. No generator change;
  six goldens unchanged. Two additive `.obu` + two raws: 176x144 `.obu`
  7,315 B sha `193CE232...7145522C` (17 leaves) + recon 38,016 B sha
  `7B8A7EAD...79FDD090`; 1280x720 `.obu` 241,216 B sha `50668072...9FCE6377`
  (300 leaves = 220 64 + 80 16) + recon 1,382,400 B sha `456EBF84...F8EC4A88`;
  totals 29 `.obu` + 17 raws; both decode 0 differing under ffmpeg 8.0.1
  libdav1d and libaom-av1; new artifacts drop the `structural_keyframe_grid_`
  prefix. Matrix B-14/B-15 -> PASS 39 (A 21, B 15, C 3); matrix doc 68 / 58 /
  13,961 B sha `DE086373...85CBE7`; script 382 / 365 / 24,050 B sha
  `6F0832B6...874F2C`. Oracle: recursive independent l7 read-back
  (`test_p4_3_keyframe_grid.cpp` 392 / 372 / 17,031 B; 7 cases / 4,590
  assertions, was 3 / 66,777 - per-leaf coeff compare aggregated into one
  mismatch CHECK per block) + `ecFrameCdfsEqual` + full-tile `odEcDecTell` +
  decoder equality. RED: C2039 `keyframeGridGeometryValid`/
  `keyframeGridLeafCount` (`:62/63`); 176x144 read alias 0 -> HORZ + 1280x720
  old `pAbove[64]` SIGSEGV; `&15` decoders 176x144 `diff=3439 first=22560`
  (row 128, x=32), 1280x720 `diff=29798 first=901152` (row 704, x=32), libaom
  0 B; CLI artifact gate 32,298 -> 32,299 assertions. M1 alias->0 (l6 3
  failed cases / 69 failed asserts, CLI 916 failed, `diff=4210 first=22528`);
  M2 no edge split (l6 861 failed, obu 9,007 B, `diff=4206 first=22528`); M3
  `&15` clamp (l6 green, CLI 23,299/23,300, `diff=3439 first=22560`); M4
  64-edge pred clamp (l6 green, CLI 12,900/12,901, `diff=3734 first=11392`);
  all killed. GREEN: l6 432/432 / 571,836 (P4-3 filter 7/4,590); l7 108/108 /
  98,240; l8 51/51 / 7,774; cli 10/10 / 281,462; l19 28/28 / 84,029; ctest
  21/21 @ 377.44 s. +587 non-test nb (l6 494, l7 71, l20 13, cli 9; -256
  superseded; cumulative P4 2,833 nb). Deviations/handoff in the P4-3 tail
  subsection below.
- P4-3b slice 1 (`c1d6ca4`, 2026-12-18 06:29:29 -0500) adds the tx-size /
  txfm-partition symbol writers to `src/l7_entropy/inter_symbols.{h,cpp}`
  (additive; no existing artifact, CLI, ABI or golden change) and an
  independent test-side oracle in `test_inter_symbols.cpp`: +293 nb non-test
  src (h 74 + cpp 219; numstat +83/+237 lines), tests +540 nb (+558 lines),
  docs +83 lines (+76 nb); 2 cases / 10,010 assertions (l7 110/110 / 108,250,
  was 108 / 98,240). The running CDF carrier is the existing `InterFc`
  (`txfm_partition_cdf[21][2]` / `tx_size_cdf[4][3][3]` from P3-7; no new CDF
  data). Ports: `TxfmCtx` (`inter_symbols.h:542-547`), `maxBlockWide`/`High`
  (`inter_symbols.cpp:1318`/`:1326`; `entropy_coding.c:4427-4447`),
  `txfmPartitionUpdate` (`:1333`; `:4449-4464`), `getSqrTxSize` (`:1289`;
  `:4466-4484`), `txfmPartitionContext` (`:1344`; `:4486-4508`),
  `writeTxSizeVartx` (`:1362`; `:4510-4553`), `setTxfmCtxs` (`:1394`;
  `:4555-4573`), `getTxSizeContext` (`:1406`; `:4585-4618`),
  `writeSelectedTxSize` (`:1430`; `:4620-4640`), `codeTxSizeInter` (`:1439`;
  inter arm of `av1_code_tx_size`, `:4663-4722`), plus the two tables l7
  lacked (`kEbSubTxSizeMap` `:1234-1240` = common_utils.c:73-88,
  `kBlockSizeToTxSize` `:1241-1264` = :214-237) and `bsizeToTxSizeCat`/
  `bsizeToMaxDepth`/`txSizeToDepth` (`:1267`/`:1278`/`:1306`;
  inter_prediction.h:289-310). Deviations: lossless segments
  (`svt_av1_is_lossless_segment`) not wired (P4-9) so non-lossless is
  assumed; intra arm split into `getTxSizeContext` + `writeSelectedTxSize` +
  `setTxfmCtxs` (caller threads the context) instead of one `code_tx_size`
  entry. Handoff: slice 2 sets `tx_mode_select = 1`, carries the winner's
  recon/quant state, emits per-leaf tx-size + per-TU chains over
  `tx_blocks_per_depth`, and rebuilds recon from carried dq.
- P4-3b slice 2 (`03c417d`, 2026-12-18 06:57:22 -0500) is the first
  end-to-end carried-state stream: artifact B (searched 2x2 grid) now emits
  the full-RD winner's skip / tx-depth / tx-type / EOB / quantized
  coefficients under a `tx_mode_select = 1` header; both decoders reproduce
  the committed frame-1 recon byte-exactly and the committed B raw is the
  decode-side recon. Changes: `InterFrameHeaderParams.txModeSelect`
  (`bitstream.h:285-289`), trailing `txModeSelect` on
  `writeInterFrameHeaderParams` (`bitstream.cpp:468-479`; V5/V6 pass it, V4
  has `writeInterFrameHeaderV4Tx` `:629-633`), `assembleTwoFrameTUv4(...,
  txModeSelect)` (`:783-804`), `FrameConfig.txModeSelect` ->
  `HD_TX_MODE_SELECT` (`stream_writer.h:97-100`, `stream_writer.cpp:246-248`),
  P4-1 oracle parses `tx_mode_select` (`test_p4_1_header_config.cpp:365-368`);
  `InterCarriedState` gains `dqY/U/V` and `ClBlk` gains `dq_tmp_y/u/v`
  (`inter_decision.h:258-273`, `coding_loop_driver.h:312-317`), `fillClBlk`
  copies the winner's recon/quant/dq (`inter_decision.cpp:2880-2908`),
  `decideInterBlock64`/`decideInterGrid2x2` take an optional carrier array;
  `InterSearchedLeafPlan.skip` (`inter_emission.h:107-110`) is honored only
  on the carried path (pre-P4-3b fixed drivers keep skip = 0);
  `writeSearchedInterGridLeaf` derives skip context from the neighbour grid
  (`inter_emission.cpp:511-516`; B leaf0 ctx 0, leaves 1/2/3 ctx 1);
  `writeSearchedInterLeafTxSize`/`writeSearchedInterGridLeafTxSize`
  (`:462-478`) emit `codeTxSizeInter` with per-tile txfm contexts reset to
  0xFF (`:55-58`, `:103-104`); carried per-TU chains live in `pipeline.cpp`
  (`carriedState` `:3354-3361`, `plan.skip` `:3483-3486`, tx-size `:3510-3521`,
  luma/chroma chains `:3522-3556`, recon rebuild `:3574-3614`); l19 grid
  driver heap-allocates the carrier (`forced_inter_driver.cpp:381`). Named
  re-baseline: B `structural_inter_search64_g32.obu` 236 B sha
  `EFB41736...4F4046` -> 209 B sha `54E66FE7...A9ACB26` (header byte 178
  0x00 -> 0x02; byte 168 0x43 -> 0x28) + `inter_search64_g32_recon.raw` sha
  `E5505760...F508FC` -> `30ABD04D...561DD7`; matrix doc A-13 236 -> 209
  (same 13,961 B; sha `DE086373...` -> `80BEAAD5...`); 28 other `.obu` + 16
  other raws and the 9 keyframes + forced `structural_inter_64*` unchanged;
  six goldens diff 0; dtrace2..9 do not move. FINDING (recorded, not fixed):
  full-RD `cb.recon` != decode-side recon on fractional-MV right-column
  leaves (decoded F1 vs carried recon 1,259/6,144 bytes apart: leaf0 0, leaf1
  Y 512/1,024 + U 192/1,024, leaf2 0, leaf3 Y 555/1,024, all +/-1; leaf1 is
  skip=1, so the l17 MD predictor disagrees with the decoder/l19 predictor
  for a 32x32 block at x=32 with half-pel MV (0,-36); the same MV at x=0
  matches). Latent since P3-10 (dtrace9 recon pins were never
  decoder-verified); fixing it moves full-RD recon/costs/decisions and all
  dtrace/artifact baselines -> own slice. GREEN: l19 28/28 / 83,975 (-54),
  l8 51/51 / 7,774, l6 432/432 / 571,836, l7 110/110 / 108,250, cli 10/10 /
  281,462; ctest 21/21 @ 376.93 s; `verify_decode4 -InterSearch2 64` F0/F1
  6/6 planes CONTENT 1:1 (libaom 12,288 B == libdav1d); matrix PASS 39.
  +317 added / -41 deleted non-test nb (net +276; cumulative 3,443 nb);
  tests +36 added / -3 deleted. Delegation/handoff for D/D2/E/E2/F1/F2/C/
  C2/A in the P4-3b slice 2 subsection below.
- P4-3b slice 3 (`68a919d`, 2026-12-18 07:11:08 -0500) wires the carried-state
  stream for the remaining six 2x2-grid artifacts D (OBMC), D2 (WARPED), E
  (GM), E2 (GM ROTZOOM), F1 (IFS), F2 (inter-intra) with a named re-baseline;
  no new emission code - the slice-2 carried path (skip grid, per-tile txfm
  ctx, per-TU chains in tx_org order, carried-dq recon rebuild,
  decoder-conformant prediction incl. OBMC/WARPED/GM/IFS/inter-intra) is
  generic over the grid drivers. `src/l19_encoder/forced_inter_driver.cpp`
  (+35 added / -6 deleted nb; numstat +35/-6 lines): each driver
  heap-allocates `std::vector<pipeline::InterCarriedState> gridCarried(4)`
  passed to `decideInterGrid2x2`, sets `hp.txModeSelect = 1`, and assembles
  through the existing `assembleTwoFrameTUv6(..., hp)`: D `:431`/carrier
  `:511-512`/`hp :559`/`assemble :562`; D2 `:589`/`:667-668`/`:720`/`:723`;
  E `:754`/`:830-831`/`:885`/`:890`; E2 `:912`/`:991-992`/`:1052`/`:1057`;
  F1 `:1074`/`:1151-1152`/`:1217`/`:1220`; F2
  `:1237`/`:1317-1318`/`:1383`/`:1386` (anchors at `68a919d`; the B driver
  `:308`/`:381-382`/`:422` is unchanged). Tests (+64 added / -20 deleted nb;
  4 files): `test_p2_13_obmc_artifact.cpp` (+30/-8) and
  `test_p2_13b_warped_artifact.cpp` (+29/-8) gain `dumpIfEnv` helpers
  (`P2_DUMP_OBMC`/`_RAW`, `P2_DUMP_WARPED`/`_RAW`) and compare a built
  6,144 B raw vector (assertion count unchanged); F1/F2 pin the new 11-byte
  V6 header bytes (`...6d 90 00 00 02 00` -> `...6d 90 00 00 0a 00` at
  `test_p2_15_ifs_artifact.cpp:137-139`; `...43 64 00 00 00 80` ->
  `...43 64 00 00 02 80` in `test_p2_15b_ii_artifact.cpp`) - header length
  unchanged, tx_mode_select bit added. All six fresh streams decoded
  12,288 B on libdav1d and libaom (byte-identical) and 0 differing vs the
  rebuilt raw; `verify_decode4 -InterSearchO/W/G/G2/F/II 64` each exit 0
  CONTENT 1:1. Named re-baseline (12 golden files): obmc 272 -> 225 B sha
  `477738F33523CB0FCAFB35D18FF8B6732F966F9D42CDA5F916E98135587CF74B`; warped
  301 -> 261 B sha
  `DE381FFAA44C65772EBC229B40288D9DF24B8A7435784820496F23A774AFE8BF`; gm
  1,630 -> 962 B sha
  `05F29FE3B95AEDD05B721DD49D304833151E0C09A1960093204986A1C5061129`;
  gm_rot 1,724 -> 1,165 B sha
  `93282BCB0464B55D551DFCA6D1175550DFF720B12201772C74C819C05F0D50B2`; ifs
  234 -> 209 B sha
  `4221EFCC41415744CF83A670D8F6B26EA213786757E0E01FB948B8D11E2A76CA`;
  interintra 323 -> 307 B sha
  `DCE379004DA68FC3A416D0B62D7E5AC0303DCE77726FB881F222B5AF462ECFFE`; recon
  raws (same lengths): obmc `82354F1D...` -> `AC5561A2D388A8BC4A365B38BCB7767266FAFDA0429B6FDD06DC1A9CBAA74235`;
  warped `11229C2F...` -> `FCCACEE30DE0CD3DA6CF2F9A8A6978C97FC5607A587AD306905317F9FD41E0FE`;
  gm `0062BD88...` -> `6B672D565FE407529E6DCB9888D0371B4F3348536745F58FE5E70306ED3888C7`;
  gm_rot `53435F4E...` -> `6CD67F52E75C224F021397BB3D9FA503633B24200503302C7DCBAA5C4D0183A6`;
  ifs `BD54CF5B...` -> `C561C2EDA7978DD0F3B01C3F5BFC5B352A5A5DAE9651B0A3388AE9555FB36306`;
  interintra `4B27786B...` -> `8AC78D684AD38AFE5988C4FEE24FA99DB23486C8CB38883ADBA4FF0DE12189A6`;
  23 other `.obu` + 11 other raws unchanged; six goldens diff 0; dtrace2..9
  unmoved. Matrix doc 68 / 58 / 13,960 B sha
  `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274` (A-16..A-21
  and B-05/B-06 sizes only; script unchanged 382 / 365 / 24,050 B sha
  `6F0832B6...874F2C`); matrix PASS 39. RED: E `REQUIRE(962 == 1630)`, E2
  `REQUIRE(1165 == 1724)`, F1 `REQUIRE(209 == 234)`, F2 `REQUIRE(307 == 323)`,
  D/D2 same-size pin (fresh 225 vs 272, 261 vs 301); M1 (D
  `hp.txModeSelect = 0`) keeps the 225 B TU, flips header byte 178 0x02 ->
  0x00, fails `CHECK( (unsigned)tu[i] == (unsigned)artifact[i] )` at
  `test_p2_13_obmc_artifact.cpp:116` values `CHECK( 0 == 2 )` (1 failed /
  6,414; oracle assertions pass); mutated stream decodes (libdav1d exit 0)
  but F1 differs 2,422/6,144 vs the committed OBMC raw. GREEN: l19 28/28 /
  82,620 (was 28 / 83,975 at `03c417d`; -1,355 = shorter TU byte loops for
  the six shrunken artifacts D -47, D2 -40, E -668, E2 -559, F1 -25, F2 -16;
  D/D2 test edits alone moved 83,975 -> 83,888, then E/E2/F1/F2 -1,268);
  l6/l7/l8/cli unchanged; ctest 21/21 @ 379.31 s; +35 non-test src nb,
  cumulative P4 3,478 nb. Handoff: C/C2 (3-frame V5: carrier into compound
  decision + txModeSelect + carried chains in the multi-ref leaf writer); A
  (single 64x64 leaf, blocked on the TX_64X64 full-loop emission-domain
  layout); depth-2 TX, rect TX, lossless gate not exercised; MD-predictor
  finding own slice. Details in the P4-3b slice 3 subsection below.
- P4-3b slice 4 (`63f6f4f`, 2026-12-18 07:27:00 -0500) adds carried-state
  emission for the single-leaf artifacts A, C, C2 and re-baselines G2
  cmp 16/17; all ten searched artifacts (A, B, C, C2, D, D2, E, E2, F1, F2)
  are now carried-state TX_MODE_SELECT streams. No emission-domain fix was
  needed after all: the full-loop TX_64X64 quant is already in the compacted
  32x32 token domain (`estimateTransformN2` -> `handleTransform64x64N2N4`
  repacks rows 1..31; `defaultScan32x32` reads the 1024 token positions;
  quant/dq are 32x32 rasters), so expand the carried 32x32 dq to a 64-stride
  buffer for `invTxfm2dAdd64x64` and emit the carried 32x32 quant with
  `scan32x32` / `writeBlockCoeffs(TX_64X64)`. `inter_decision.h`:
  `decideInterCompoundBlock64` gains optional trailing `InterCarriedState*
  carried` (`:291-293`, forwarded at `inter_decision.cpp:3195-3199`);
  `forced_inter_driver.cpp` (+27 added / -5 deleted nb): A `:194` carrier
  `:270-271` assemble `assembleTwoFrameTUv4(..., 64, 1)` `:298`; C/C2 shared
  body `encodeSearchedInter3Frame` `:1444` with `gridCarried(2)` `:1516`,
  frame 1 `decideInterBlock64` `:1518`, `fillMultiRefPlan` `:1534`/`:1625`,
  frame 2 `decideInterCompoundBlock64` `:1609`, `h1.txModeSelect = 1` `:1646`,
  `h2.txModeSelect = 1` `:1654`, `assembleThreeFrameTUv5` `:1658`;
  `fillMultiRefPlan` `:1403` copies quant/dq pointers, eob y/u/v, skip,
  txDepth into the plan (`:1425-1438`). `inter_emission.h/.cpp`:
  `InterSearchedMultiRefPlan` carried fields `:163-191`; trailing `int skip =
  0` on `writeSearchedInterLeafSymbols` `:45-48` (`:396-415`, `writeSkip
  :415`) and `writeSearchedInterMultiRefLeafSymbols` `:193-194` (`:620`,
  `writeSkip` at `:661`); `writeSearchedInterLeafTxSize` `:56-57` (`:462-467`).
  `pipeline.cpp` single-leaf branch (lumaB==64): carried detection `:3157-3193`
  (assert `carryTxDepth == 0` at `:3193`, guarded by `!carriedState`); TX_64X64 compact
  chain `:3259-3288`; chroma chains `:3290-3320`; symbol block with
  `carrySkip` `:3322-3345`; `writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0,
  carrySkip, 16, 16)` `:3346` (one txfm_partition symbol 0 for d0/skip=0;
  context-only for skip=1); carried chains unless skip `:3342-3360`; recon =
  wall prediction + expanded dq `invTxfm2dAdd64x64` / `invTxfm2dAdd32x32`
  only where eob > 0 `:3377-3395`; carried skip recon = prediction. Carried
  state: A/C frame 1 NEWMV mv(4,-32) skip=0 txDepth=0 eob y/u/v 466/56/1;
  C frame 2 skip=1 txDepth=0 eob 0/0/0 (50/50 average prediction exact); C2
  frame 2 skip=1 txDepth=0 eob 0/0/0 (DIFFWTD_38 prediction exact); C chosen
  cost 440,606; C2 cand 3 fast cost 379,919 / chosen 545,849 unchanged.
  FINDING: old fixed-chain raw != full-RD winner's recon; new A/C F1 raw
  differs old in 1,999/6,144 bytes; fresh streams decode 12,288 B (A/C F1) /
  18,432 B (C/C2) on libdav1d and libaom identical, 0 differing vs rebuilt
  raw; right-column +/-1 MD-predictor finding stands separately (task-69).
  G2 cmp 16/17 re-baseline (`tools/golden_gen/main_rdo.c` 15 changed lines,
  net 0; `:3117-3126` cmp 16, `:3230-3240` cmp 17): C lumaFastDist
  3711680/3720592/348496/318656/530288/3024288 ->
  3679088/3708368/344528/310144/511664/2982720; C2 lumaFastDist
  1834576/6279360/348496/654976/249680/1532800 ->
  1823280/6243184/344528/655696/258288/1559856 and cands 4..6 mv
  0x00040000 -> 0x00040008 (C cands 4..6 stay 0x00060008); expected_rdo.txt
  6,615 lines, 672,981 -> 672,983 B, sha `53897685...3FDF0F` ->
  `CC0AE101...FB57E6`, exactly rows 6518 (cmp 16) and 6551 (cmp 17); golden_rdo
  reproduces the committed file byte-identically; other five goldens diff 0.
  Ledger (6 goldens): A 201 -> 194 B sha `32FA4A99...A15D7E8`; C 218 -> 211 B
  sha `9C2EE299...BE7859E`; C2 219 -> 212 B sha `9A80DB6A...6FEC39C2`; raws
  A/C `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`; C `F1B7E76B...F64E1D54`
  -> `B63A201D...6D225766`; C2 `1F0D56A4...4A3276A0` -> `A663B7F4...34D5AC8`;
  `git diff 68a919d 63f6f4f -- src/l8_bitstream/tests/goldens` = those 6
  binaries only; 26 other `.obu` + 14 other raws unchanged; dtrace2..9
  unmoved. Matrix doc 68 / 58 / 13,960 B sha `412BD12C...D9F274` ->
  `377D4ED3...DBDE4` (rows A-12 `:25` 201->194, A-14 `:27` 218->211, A-15
  `:28` 219->212; script unchanged); matrix PASS 39. RED: A `REQUIRE(194 ==
  201)`, C `REQUIRE(211 == 218)`, C2 `REQUIRE(212 == 219)`; first re-baseline
  run C 12 failed assertions (6 lumaFastDist + 6 fastCost; candidate fields /
  rates unchanged), C2 18 failed (6 lumaFastDist + 3 mv 262144 vs 262152 + 6
  fastCost + 3 fastLumaRate 8193->10149, 9785->11741, 4513->6469); all three
  fresh streams decoded immediately. M1 (A driver `assembleTwoFrameTUv4(...,
  64, 0)`) keeps 194 B, fails `CHECK( 0 == 2 )` at
  `test_forced_inter_driver.cpp:268` and `CHECK( 2 == 0 )` at `:395` (2 failed
  / 6,574 assertions); mutated stream decodes (libdav1d exit 0, 12,288 B) but
  F1 differs 4,446/6,144; reverted. GREEN: l19 28/28 / 82,592 (-28 = A -14
  [artifact + re-assembly TU loops 201->194 twice], C -7, C2 -7; same 28
  cases); l6/l7/l8/cli unchanged; ctest 21/21 @ 382.52 s; verify_decode4
  -InterSearch 64 / -InterSearchC 64 / -InterSearchM 64 / -InterSearch2 64
  all exit 0 CONTENT 1:1; libaom null decode exit 0 every matrix row; GATE
  920,805 B == out.txt 0 diff; golden_rdo == expected_rdo sha equal. Non-test
  src +187 added / -51 deleted nb (net +136; added: pipeline.cpp 131,
  forced_inter_driver.cpp 27, inter_emission.h 18, inter_emission.cpp 6,
  inter_decision.h 3, inter_decision.cpp 2); tests +67 added / -3 deleted nb
  (2 files: test_forced_inter_driver.cpp +32/-2, test_p2_12_compound_artifact.cpp
  +35/-1); main_rdo.c 15 changed lines (net 0); cumulative P4 non-test src
  added 3,478 + 187 = 3,665 nb. Handoff: MD-predictor parity slice (task-69 /
  P4-3c in flight), txDepth-2 chains, rect TX, lossless gate; then P4-4/P4-6/
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

## Regeneration

```
powershell -ExecutionPolicy Bypass -File tools/golden_gen/extract.ps1
cmake -S tools/golden_gen -B build/golden_gen
cmake --build build/golden_gen --config Release
build\golden_gen\Release\golden_primitives.exe   # diff vs expected_primitives.txt
build\golden_gen\Release\golden_frame.exe        # D-policy frame golden

# P3 full-RD cost oracle (golden_p3rd; separate from G2 and the main GATE):
powershell -ExecutionPolicy Bypass -File tools/extract_tx_cdfs.ps1
powershell -ExecutionPolicy Bypass -File tools/golden_gen/extract_p3rd.ps1
cmake --build build/golden_gen --config Release --target golden_p3rd
build\golden_gen\Release\golden_p3rd.exe         # diff vs expected_p3rd.txt

# P4-1 header-parameterization oracle (golden_p4hdr; separate from the main
# GATE, G2, G4 and P3RD; no extract step - the walk is in composition.c):
cmake --build build/golden_gen --config Release --target golden_p4hdr
build\golden_gen\Release\golden_p4hdr.exe        # diff vs expected_p4hdr.txt (13 rows)
# (the root build places the target at build\tools\golden_gen\Release\
#  golden_p4hdr.exe; the P4 docs pass re-ran that path live)

# P4-2 level-derivation oracle (golden_p4lvl; separate from the main GATE, G2,
# G4, P3RD and P4HDR; the extractor rewrites svt_p4lvl_gen.c from the
# pinned vendored SVT tree):
powershell -ExecutionPolicy Bypass -File tools/golden_gen/extract_p4lvl.ps1
cmake --build build/golden_gen --config Release --target golden_p4lvl
build\golden_gen\Release\golden_p4lvl.exe        # diff vs expected_p4lvl.txt (52 rows)

# P4-10a 10-bit keyframe oracle (golden_p4hbd; separate from the main GATE,
# G2, G4, P3RD, P4HDR, P4LVL, P4RPS, P4TILE and P4LOSSLESS; 10/12-bit qtx
# tables + 10-bit 4:2:0 header walk in composition.c; no extract step):
cmake --build build/golden_gen --config Release --target golden_p4hbd
build\golden_gen\Release\golden_p4hbd.exe        # diff vs expected_p4hbd.txt (6 rows / 1,080 tokens)
# (the root build places the target at build\tools\golden_gen\Release\
#  golden_p4hbd.exe)
```

## Provenance table

| Extracted symbol | SVT file | What it feeds |
| --- | --- | --- |
| svt_av1_fdct4_new / svt_av1_fadst4_new | Codec/transforms.c | l3 fwd goldens |
| svt_av1_fdct8_new / svt_av1_fadst8_new, svt_av1_fdct16_new / svt_av1_fadst16_new | Codec/transforms.c | l3 fwd goldens (8x8/16x16) |
| svt_av1_fdct32_new, static av1_fadst32_new | Codec/transforms.c | l3 fwd goldens (32x32; fadst32 is static - extractor pattern matches the static name) |
| svt_av1_fdct64_new | Codec/transforms.c:762 | l3 fwd golden fdct64 (DCT-only) |
| fwd_shift_4x4/8x8/16x16/32x32/64x64, fwd_cos_bit_col/row | Codec/transforms.c | fwd 2D core config (fwd_shift_64x64 = {0,-2,-2}; cos_bit row[4][4] = 10, the only pass below 12) |
| svt_av1_idct4_new / svt_av1_iadst4_new | Codec/inv_transforms.c | l3 inverse goldens |
| svt_av1_idct8_new/iadst8_new, svt_av1_idct16_new/iadst16_new | Codec/inv_transforms.c | l3 inverse goldens (8x8/16x16) |
| svt_av1_idct32_new, static av1_iadst32_new | Codec/inv_transforms.c | l3 inverse goldens (32x32) |
| svt_av1_idct64_new | Codec/inv_transforms.c:1567 | l3 inverse golden idct64 (DCT-only; no ADST at 64x64, av1_txfm_type_ls[4] = DCT64/INVALID/INVALID/IDENTITY64, inv_transforms.h:196) |
| g_uv2y, fimode_to_intradir | Codec/common_utils.c:14, :33 | CH0 chroma fold: get_uv_mode (common_utils.h:130-133) maps UvPredictionMode -> luma PredictionMode (UV_CFL_PRED -> DC_PRED); chroma never uses FI (enc_intra_prediction.c:641) |
| UvPredictionMode enum | Codec/definitions.h:1210-1227 | UV_DC..UV_PAETH + UV_CFL_PRED (+UV_INTRA_MODES/UV_MODE_INVALID sentinels) |
| inv_shift_4x4/8x8/16x16/32x32/64x64, INV_COS_BIT, inv_cos_bit_col/row | Codec/inv_transforms.{c,h} | inv 2D core config (inv_shift_64x64 = {-2,-4}) |
| svt_av1_gen_inv_stage_range (recomputed inline, cited) | Codec/inv_transforms.c:44, inv_transforms.h:221-222 | gen_inv_range_{8x8,16x16,32x32_dct,64x64_dct} gate lines (stage_range shim per size; 64x64 DCT-only, 12 x 16) |
| half_btf, round_shift, round_shift_array_c, clamp_value, clamp_buf, clamp64 | Codec/inv_transforms.{c,h}, definitions.h | transform helpers |
| svt_aom_eb_av1_cospi_arr_data / sinpi_arr_data | Codec/inv_transforms.c | cos_bit 12/13 table rows |
| sm_weight_arrays, sm_weights_sanity_checks, divide_round | Codec/intra_prediction.c | smoothPredict |
| eb_dr_intra_derivative, get_dx, get_dy | Codec/intra_prediction.c | drZ1/2/3 + drPredictor |
| svt_av1_dr_prediction_z1/z2/z3_c | Codec/intra_prediction.c | directional zones |
| svt_aom_use_intra_edge_upsample, svt_aom_intra_edge_filter_strength, svt_av1_filter_intra_edge_c, filter_intra_edge_corner | Codec/intra_prediction.c | edge pipeline |
| dc_128/dc_left/dc_top/dc/v/h/smooth/smooth_v/smooth_h/paeth predictors | Codec/intra_prediction.c | builder dispatch |
| svt_aom_dr_predictor | Codec/intra_prediction.c | dr dispatch |
| extend_modes, mode_to_angle_map, av1_is_directional_mode, need-flags enum | Codec/intra_prediction.{c,h} | builder config |
| build_intra_predictors (get_filt_type shimmed) | Codec/enc_intra_prediction.c | whole prediction path |
| svt_av1_upsample_intra_edge_c | C_DEFAULT/intra_prediction_c.c | edge upsample |
| FILTER_INTRA_SCALE_BITS, eb_av1_filter_intra_taps, svt_av1_filter_intra_predictor_c | C_DEFAULT/filterintra_c.c | filter-intra |
| svt_nxm_sad_kernel_helper_c | C_DEFAULT/compute_sad_c.c | SAD scoring (4x4/16x16/32x32/64x64 dims; 8x8 has its own dedicated kernel in motion_estimation.c:71) |
| svt_aom_quantize_b_c, quantize_fp_helper_c | Codec/full_loop.c:31, :222 | quantize entries at log_scale = av1_get_tx_scale_tab[TxSize] = 0/0/0/1/2 (full_loop.c:22; fp at TX_4X4 via log_scale 0, full_loop.c:286; escalated arithmetic at :228/:244/:246/:249 and b at :36/:67/:69-70/:74) |
| dc_qlookup_QTX, ac_qlookup_QTX, svt_aom_dc/ac_quant_qtx, svt_aom_get_qzbin_factor, svt_aom_invert_quant | Codec/inv_transforms.c:3412, :3357, :3467, :3484, :3501, :3516 | quantizer tables (qindex {0,1,100,200,255}) |
| TranLow, QmVal, clamp, MINQ, MAXQ, QINDEX_RANGE | Codec/definitions.h:986, :987, :687, :1641-1643 | quantizer plumbing |
| AOM_QM_BITS | Codec/inv_transforms.h:27 | quantizer plumbing |
| EbBitDepth (shim, full enum) | API/EbSvtAv1Formats.h:101 | get_qzbin_factor switch needs all enumerators |
| CDF_PROB_BITS/CDF_PROB_TOP/AOM_ICDF | Codec/cabac_context_model.h:39, :40, :47 | EC0 entropy-coder plumbing |
| EC_PROB_SHIFT/EC_MIN_PROB/OD_BITRES/OD_ICDF/OD_ILOG_NZ, OdEcWindow, OD_EC_WINDOW_SIZE, OD_MEASURE_EC_OVERHEAD, OdEcEnc struct | Codec/bitstream_unit.h:85-120 | EC0 od_ec encoder context |
| encoder prototypes (Emit-Lines block) | Codec/bitstream_unit.h:122-131 | EC0: the .c extracts call each other; SVT declares them here |
| BSwap64 + HToBE64 line | Codec/bitstream_unit.h:203, :162 | EC0: od_ec_enc_flush byte write (see deviation note 2 below) |
| svt_log2f = get_msb macro + portable get_msb body | Codec/definitions.h:592, :628-644 | EC0: rng leading-zero count in normalize/refill paths |
| svt_od_ec_encode_* / enc_done / tell / tell_frac, od_ec_enc_flush, propagate_carry_bwd | Codec/bitstream_unit.c:77-408 | EC0 encoder side |
| od_ec_dec typedef + struct | third_party/aom_dsp/inc/entdec.h:21, :27-51 | EC0 decoder context (vendored aom_dsp subtree, referenced by the pinned tree's test/CMakeLists.txt:82) |
| od_ec_dec_refill/normalize/init, decode_bool_q15/decode_cdf_q15, dec_tell/tell_frac | third_party/aom_dsp/src/entdec.c:78-283 | EC0 decoder side |
| AomCdfProb, update_cdf | Codec/cabac_context_model.h:31, :76-105 | EC2: the one CDF adaptation primitive in the pinned tree (shared by aom_write_symbol and aom_read_symbol_) |
| AomWriter struct, aom_stop_encode, aom_write_symbol (nsymbs==2 -> bool specialization + allow_update_cdf) | Codec/bitstream_unit.h:222-228, :245-253, :265-279 | EC2: adapted writer surface (OutputBitstreamUnit opaque via shims.h; aom_start_encode/ensure_capacity glue not extracted) |
| ACCT_STR macros, aom_read_cdf macro, aom_reader struct/typedef, aom_reader_init, aom_read_cdf_, aom_read_symbol_ | third_party/aom_dsp/inc/bitreader.h:20-47, :84-98 + src/bitreader.c:14-22 | EC2: reader-side wrapper (decode + update_cdf) |
| CONFIG_ENABLE_FILTER_INTRA (=1 line) | API/EbConfigMacros.h:203 | EC3: non-RTC defaults are live (generator builds with neither RTC_BUILD nor MINIMAL_BUILD, SVT-AV1/CMakeLists.txt:53/86); deviation note 3 |
| KF_MODE_CONTEXTS, CDF_SIZE, AOM_CDF2..AOM_CDF16 macro family | Codec/cabac_context_model.h:262, :38, :50-65 | EC3: CDF table plumbing |
| BlockSize enum, DIRECTIONAL_MODES, MAX_ANGLE_DELTA | Codec/definitions.h:883-905, :1305, :1306 | EC3: symbol surface enums |
| intra_mode_context, block_size_wide/high | Codec/common_utils.c:134-148, :286-291 | EC3: KF mode contexts + FI allowed predicate |
| svt_aom_default_kf_y_mode_cdf, default_angle_delta_cdf, default_filter_intra_mode_cdf, default_filter_intra_cdfs | Codec/cabac_context_model.c:59, :87, :614, :618 | EC3: default CDF tables (verbatim) |
| svt_aom_filter_intra_allowed_bsize, svt_aom_filter_intra_allowed | Codec/mode_decision.c:108-119 | EC3: FI signalling predicate (DC_PRED-only, palette 0, bsize <= 32x32) |
| INVALID_NEIGHBOR_DATA, PARTITION_PLOFFSET/PARTITION_BLOCK_SIZES/PARTITION_CONTEXTS, PartitionType enum, partition_context_lookup | Codec/definitions.h:334, :911-925, :943-945, :1547-1573 | ECP1: partition context derivation inputs (fresh 0xFF cells -> 0; ctx = (left*2+above) + bsl*4) |
| cdf_element_prob, partition_gather_horz_alike, partition_gather_vert_alike | Codec/cabac_context_model.h:373-405 | ECP1: XOR-edge 2-symbol gathered cdfs (entropy_coding.c:970-977) |
| default_partition_cdf | Codec/cabac_context_model.c:134-155 | ECP1: 20-row partition cdf defaults (PARTITION_CONTEXTS = 5 * 4) |
| svt_aom_partition_cdf_length | Codec/entropy_coding.c:922-930 | ECP1: partition alphabet 10/10/10/4/8 (16/32/64/8x8/128) |
| SKIP_CONTEXTS, default_skip_cdfs | Codec/definitions.h:1313, Codec/cabac_context_model.c:594-596 | ECP2: skip symbol cdfs (the FIRST arithmetic-coded symbol of each I_SLICE block, write_modes_b :4980-4985 via encode_skip_coeff_av1 :995-1000; context av1_get_skip_context :983-989) |
| AomWriteBitBuffer, wb prototypes | Codec/entropy_coding.h:116-127 | BSF2: raw-bit-writer struct + prototypes (the .c extracts call svt_aom_wb_write_bit before its definition, :1368 -> :1372) |
| k_maximum_leb_128_size/value, svt_aom_uleb_size_in_bytes, svt_aom_uleb_encode | Codec/entropy_coding.c:1310-1341 | BSF2: uleb128 ground floor |
| svt_aom_wb_is_byte_aligned, svt_aom_wb_bytes_written, wb_write_bit/literal(+_inlined)/inv_signed_literal | Codec/entropy_coding.c:1343-1382 | BSF2: raw bit/literal writers + alignment/size probes |
| write_obu_header, write_uleb_obu_size, svt_aom_encode_td_av1 | Codec/entropy_coding.c:3639-3666, :3953-3960 | BSF2: OBU header (forbidden 0/type 4b/ext/has_size hardcoded 1 :3646/reserved), uleb obu size, temporal delimiter (2 bytes 12 00) |
| ObuType, AomCodecErr | Codec/av1_structs.h:22-32, Codec/definitions.h:1493-1535 | BSF2: OBU type enum (TD=2/SPS=1/FRAME=6) + codec return codes (OK/ERROR consumed by write_uleb_obu_size) |
| eb_av1_nz_map_ctx_offset (all 19 sub-tables + the pointer array) | Codec/coefficients.c:24-303 | TS1: per-position 2D nz-map context offsets (consumed by get_nz_map_ctx_from_stats :157-194) |
| TOKEN_CDF_Q_CTXS..MAX_BASE_BR_RANGE constants | Codec/cabac_context_model.h:109-129, definitions.h:410-426 | TS1: token chain constants |
| av1_default_txb_skip_cdfs, av1_default_dc_sign_cdfs, eob_extra/eob_multi16..1024/coeff_lps/coeff_base_multi/coeff_base_eob_multi | Codec/cabac_context_model.c:801-1860 | TS1: token CDF defaults (q_ctx=0 slice extracted for the l7 3D field) |
| coefficients.h nz-map helpers (nz_map_ctx_offset_1d, get_lower_levels_ctx_eob, get_br_ctx_eob, get_br_ctx, get_padded_idx, get_nz_mag, get_nz_map_ctx_from_stats, get_lower_levels_ctx) | Codec/coefficients.h:28-200 | TS1: level-context derivation (the l7 ports all; the DCT_DCT path uses only TX_CLASS_2D) |
| svt_av1_txb_init_levels_c | Codec/rd_cost.c:93-105 | TS1: abs/clamp level init |
| get_nz_map_ctx_c + svt_av1_get_nz_map_contexts_c | C_DEFAULT/encode_txb_ref_c.c:17-44 | TS1: the nz-map context filler |
| get_eob_pos_token, get_txsize_entropy_ctx | Codec/entropy_coding.h:94-102, :110-112 | TS1: eob position token + entropy tx size |
| write_golomb | Codec/entropy_coding.c:236-243 | TS1: golomb writer (the l7 ports the read twin from aom decodetxb.c) |
| tx_blocks_per_depth, txsize_to_bsize, eb_tx_size_wide_unit/high_unit | Codec/transforms.c:24-46, Codec/inv_transforms.h:319-339, Codec/common_utils.c:65-72 | TS2: per-block TU loop bookkeeping |
| EbErrorType (EB_ErrorNone) | API/EbSvtAv1.h:122-124 | BSF2: TD return type (only EB_ErrorNone consumed by svt_aom_encode_td_av1) |
| default_newmv_cdf (cabac_context_model.c:348-350), default_zeromv_cdf (:352-354), default_refmv_cdf (:356-358), default_intra_inter_cdf (:441-443), default_single_ref_cdf (:459-463) | Codec/cabac_context_model.c | a4b (2026-12-17) forced-inter walk: the five inter default CDF tables, verbatim in the svt_gen.c tail (G2) |
| MvReferenceFrame enum + mode-context macros (NEWMV/GLOBALMV/REFMV_MODE_CONTEXTS, offsets, masks, INTRA_INTER_CONTEXTS, REF_CONTEXTS) | Codec/definitions.h:1319-1329, :1346, :1348, :1357-1386 | a4b: inter CDF table dimensions; svt_gen.c tail |
| default_inter_ext_tx_cdf, EXT_TX_SETS_INTER (=4) | Codec/cabac_context_model.c:316-333, Codec/definitions.h:1103 | a4c: luma inter tx-type CDFs (eset 3, DCT_IDTX; svt_gen.c tail) + the l7 `.inc` extract |
| svt_upsampled_pref_error (mcomp.c:112-152), svt_check_better_fast (:176-215), svt_check_better (:219-246), svt_first_level_check (:256-284), svt_second_level_check_v2 (:289-348), svt_upsampled_setup_center_error (:351-359), first_level_check_fast (:364-418), second_level_check_fast (:422-554), two_level_checks_fast (:559-595), svt_av1_find_best_sub_pixel_tree_pruned (:599-681), svt_av1_find_best_sub_pixel_tree (:683-770), plus the cost carries (svt_mv_err_cost, svt_mv_err_cost_, svt_get_subpel_part, svt_get_buf_from_mv, svt_estimated_pref_error, get_best_diag_step, svt_aom_fp_mv_err_cost) and svt_mv_cost / svt_av1_is_subpelmv_in_range | Codec/mcomp.c, Codec/mcomp.h | G4c (P2-1/P2-2/P2-3): subpel helpers + both subpel trees; `extract_p2search.ps1` -> `svt_p2search_gen.c` |
| svt_aom_mv_err_cost_light, svt_aom_mv_err_cost, svt_av1_set_mv_search_range, set_subpel_mv_search_range, search_step_table (av1me.c:708-721), setup_obmc_center_error, upsampled_obmc_pref_error (:811-848), upsampled_setup_obmc_center_error (:850-866), sp (:869-871), pre (:873-876), svt_av1_find_best_obmc_sub_pixel_tree_up (:878-1054), DIST / CHECK_BETTER / CHECK_BETTER0 / CHECK_BETTER1 / SECOND_LEVEL_CHECKS_BEST | Codec/av1me.c | G4d (P2-1/P2-4): the OBMC subpel tree surface; `extract_p2search.ps1` -> `svt_p2search_gen.c` |
| svt_av1_get_mv_joint + MvJointType | Codec/rd_cost.c, Codec/cabac_context_model.h | G4c/G4d: mv joint classifier |
| eb_num_pels_log2_lookup (common_utils.c:39), block_size_wide/high (:286-289), mi_size_wide/high (:292-293), svt_aom_eb_av1_var_offs (pic_analysis_process.c:936) | Codec/common_utils.c, Codec/pic_analysis_process.c | G4c/G4d `p2search_shims.h` reference LUTs (the four tables the compiled trees index) |
| get_interinter_wedge_bits (md_rate_estimation.c:24-27) + svt_aom_get_wedge_params_bits (inter_prediction.c:2001-2024 bits column) | Codec/md_rate_estimation.c, Codec/inter_prediction.c | P2-6 (G2, `extract_rdo.ps1`): wedge_idx fill gate; `svt_rdo_gen.c` +6 lines |
| P2-7a inter pred-context family: `svt_aom_get_comp_index_context_enc`, `svt_aom_get_comp_group_idx_context_enc`, `svt_aom_get_ref_filter_type`, `svt_aom_get_pred_context_switchable_interp`, `svt_aom_get_comp_reference_type_context_new`, `svt_av1_get_pred_context_uni_comp_ref_p/_p1/_p2`, `svt_aom_get_reference_mode_context_new`, `svt_aom_collect_neighbors_ref_counts_new`, the comp-ref/bwdref/single-ref P1..P6 family, plus `has_second_ref`/`has_uni_comp_refs`/`is_inter_block`, `is_interinter_compound_used`, `is_any_masked_compound_used`, `have_nearmv_in_inter_mode`, `av1_extract_interp_filter`, `svt_aom_is_masked_compound_type`, `svt_aom_get_relative_dist_enc`, `svt_aom_is_interintra_wedge_used`, `svt_aom_mode_context_analyzer` | Codec/entropy_coding.c, Codec/inter_prediction.{c,h}, Codec/block_structures.h, Codec/definitions.h, Codec/filter.h, Codec/common_utils.c | P2-7a (G2, `extract_rdo.ps1`): 8 new source-file map entries + 52 verbatim blocks (26 `entropy_coding.c` context getters + 26 supporting predicate/plumbing blocks) appended to `svt_rdo_gen.c` (+1,435 lines; pre-P2-7 prefix byte-identical); `rdo_shims.h` P2-7 reference-named carrier shims; `main_rdo.c` Section 10 `ic_ctx` (361 rows x 29 context/count values) + `ic_cidx` (12 compound-index hint drives); feeds `src/l16_rdo/inter_ctx.{h,cpp}` |
| P2-7b inter fast-cost family: `estimate_ref_frame_type_bits`, `get_compound_mode_rate`, `svt_aom_get_switchable_rate`, `av1_inter_fast_cost_light`, `svt_aom_inter_fast_cost`, `mv_cost`/`svt_av1_mv_bit_cost_light`/`svt_av1_mv_bit_cost`, `estimate_ref_frames_num_bits`, `svt_aom_is_nontrans_global_motion`, `svt_aom_motion_mode_allowed`, `av1_is_interp_needed_md`, `av1_drl_ctx` (+ `eb_size_group_lookup`, `svt_aom_have_newmv_in_inter_mode`, `svt_is_interintra_allowed`) | Codec/rd_cost.{c,h}, Codec/product_coding_loop.c, Codec/entropy_coding.c, Codec/inter_prediction.c, Codec/common_utils.c, Codec/mode_decision.c | P2-7b (G2, `extract_rdo.ps1` 18 blocks + `main_rdo.c` Section 11): `icf_cost` 99 rows (33 profiles x approx 0/1/2, full + light arms + refbits), `icf_reftype` 112, `icf_swrate` 240, `icf_comprate` 320; feeds `src/l16_rdo/inter_cost.{h,cpp}` |
| P2-8a curvfit RD model: `svt_aom_ss_size_lookup`, `get_plane_block_size`, `bsize_curvfit_model_cat_lookup`, `sse_norm_curvfit_model_cat_lookup`, `interp_rgrid_curv`, `interp_dgrid_curv`, `av1_model_rd_curvfit`, `model_rd_with_curvfit`, `svt_aom_sse_c`, `model_rd_for_sb_with_curvfit` | Codec/common_utils.{c,h}, Codec/enc_inter_prediction.c | P2-8a (G2, `extract_rdo.ps1` 10 blocks -> `svt_rdo_gen.c` +251 lines, 145,360 -> 158,668 B, pre-P2-8 prefix byte-identical; `rdo_shims.h` folds `CONFIG_ENABLE_HIGH_BIT_DEPTH` to 0 and maps `svt_aom_sse` -> `svt_aom_sse_c`, adds QuantizationParams/Dequants/EncodeContext + `hbd_md`/`full_lambda_md`; `main_rdo.c` Section 12 `emit_model_rd_curvfit` -> 18 `mrc_curv` rows); feeds `src/l17_inter/enc_prediction.{h,cpp}` |
| P2-9a model_rd_for_sb + psy/full-dist chain: `get_effective_ac_bias`, `svt_aom_satd_c`, `hadamard_col4`/`hadamard_col8`, `svt_aom_hadamard_4x4_c`/`svt_aom_hadamard_8x8_c`, `svt_psy_distortion`, `get_svt_psy_full_dist`, `svt_spatial_full_distortion_kernel_c`, `svt_full_distortion_kernel16_bits_c`, `eb_num_pels_log2_lookup`, `model_rd_norm`, `svt_av1_model_rd_from_var_lapndz`, `model_rd_from_sse`, `model_rd_for_sb` | Codec/ac_bias.c, C_DEFAULT/picture_operators_c.c, Codec/pic_operators.c, Codec/common_dsp_rtcd.c, Codec/common_utils.c, Codec/enc_inter_prediction.c | P2-9a (G2, `extract_rdo.ps1` 4 new source-file map entries + 15 verbatim blocks -> `svt_rdo_gen.c` +444 lines / 158,668 -> 179,061 B, pre-P2-9 prefix byte-identical; `rdo_shims.h` 45,236 -> 47,170 B; `main_rdo.c` Section 13 `emit_model_rd_sb` -> 18 `mrd_sb` rows); feeds `src/l17_inter/enc_prediction.{h,cpp}` |
| P2-9b IFS + dispatcher: no new extract blocks or golden rows (`extract_rdo.ps1`, `rdo_shims.h`, `svt_rdo_gen.c`, `main_rdo.c` unchanged; `expected_rdo.txt` unchanged 651,517 B / 6,491 lines) | Codec/enc_inter_prediction.c `interpolation_filter_search`, `svt_aom_inter_pu_prediction_av1` (not G2-extracted) | P2-9b (no G2 append; the IFS selection loop is pinned by a test-side transcription oracle over the P2-9a golden-tested primitives); feeds `src/l17_inter/enc_prediction.{h,cpp}` |
| P4-1 header parameterization (no new extract): `write_sequence_header_obu` (entropy_coding.c:3699-3763), `write_uncompressed_header_obu` (:3294-3637), `write_color_config` (:2687-2752; spec 5.5.2 mono arm), `encode_quantization` (:2367-2392; the spec `num_planes` guard the pinned writer lacks at :2385-2386), `write_frame_header_av1` (:3843-3920), `encode_sps_av1` (:3925-3948), `write_global_motion` (:3064-3097), `write_tile_info` (:2403-2614), plus `write_obu_header` (:3639-3654), the uleb/TD writers (:1313-1341, :3953-3960) and the `wb` writers (:1343-1382) already listed above. P4-8 app-side ports (not extracted): `Source/App/app_input_y4m.c` (255 nb + .h 19 nb) and `Source/App/app_output_ivf.c` (50 nb + .h 17 nb). P4-11 tools have no SVT counterpart. | P4-1: `src/l8_bitstream/stream_writer.{h,cpp}` (132 + 332 nb; generic `StreamConfig`/`FrameConfig` -> `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs` writer over the landed l7 writer family; `codedWidth`/`codedHeight` use the reference superres formula, `super_res.c:41-56`; OBU_FRAME/stream shells follow `entropy_coding.c:3843-3960` and `packetization_process.c`) + `src/l7_entropy/header_symbols.{h,cpp}` mono arms (+26/-2 nb: `HdrSeqHeader.monochrome` `header_symbols.h:112`, `writeColorConfig` `header_symbols.cpp:709-736`, `encodeQuantization` `:346-352`); `svtd_p4` independent walk in `tools/golden_gen/composition.c:8389-8636` -> `golden_p4hdr` 12 rows; `src/l8_bitstream/tests/test_p4_1_header_config.cpp` zero-invention oracle over the 21 artifacts. P4-8: `tools/cli/{y4m_reader,ivf_writer}.{h,cpp}` port `Source/App/app_input_y4m.c` / `app_output_ivf.c` (named deviations in `y4m_reader.h`: interlace, unknown tags, bit depth > 8, 411/422/444 rejected; `X` accepted and ignored; truncation/trailing garbage rejected; mono added), `tools/cli/cli_main.cpp` (CLI, exit codes 0/2/3/4/5; container by extension), `src/l20_api/av1_gpu_enc.cpp` (session over `pipeline::encodeFrameChromaQ` / `encodeFrameAuto64x64Q` and `bitstream::assembleStream`). P4-11: `tools/verify_stream.ps1` + `tools/conformance_matrix.ps1` (no SVT source). | exact (hand) + adapted; no new SVT extract in P4-1/P4-8/P4-11; the P4-1 header walks reuse the landed l7 writer family (`writeSequenceHeaderObu`, `writeFrameHeaderObu`, `writeColorConfig`, `encodeQuantization`, `writeGlobalMotionParams`, `writeTileInfo`, `writeObuMetadata`) and the mono arms express the spec 5.5.2 / D1 walk on the generic writer; the `svtd_p4` walk writes the spec bit order directly with no l7/l8 call; P4-1's mono `subsampling_x/y = 0/0` carrier convention is the reference's mono-override convention. App-side y4m/IVF ports are outside the golden generator; the P4-8 session refuses configs outside the 64x64 single-frame keyframe surface. See the P4 golden surfaces section below and `docs/provenance.md` items 40/41/42. |
| P4-2 level derivation (compiled-SVT oracle only; no new extract in the port): `does_level_match` (`entropy_coding.c:101-109`) and `set_bitstream_level_tier` (`:111-234`, the explicit `static_config.level` override, ordered 2.0..6.2 chain, `{9, 3}` fallback, 32-operating-point main-tier write). P4-3 keyframe-grid clamp reference: `svt_aom_get_txb_ctx` clamp (`entropy_coding.c:258-261`) and the NA update over the full TU extent (`:596-603`); no P4-3 generator change (P4-3 has no golden rows). | P4-2: `tools/golden_gen/extract_p4lvl.ps1` -> `svt_p4lvl_gen.c` (verbatim `does_level_match` + `set_bitstream_level_tier`), `p4lvl_shims.h` (minimal reference-named fields), `main_p4lvl.c` -> `golden_p4lvl`, `expected_p4lvl.txt` 52 rows / 2,462 B sha256 `5C281624...63A75E15`; `src/l7_entropy/header_symbols.{h,cpp}` (`HdrBitstreamLevel`/`HdrLevelScs` `header_symbols.h:571-589`, `doesLevelMatch` `:1358`, `setBitstreamLevelTier` `:1373`), `src/l8_bitstream/stream_writer.{h,cpp}` (`frameRate`/`level` `:65-66`, derivation `:169-180`), `src/l20_api` + `tools/cli` (`--level`/`--sps-max`), `composition.c` 13th `svtd_p4` cell; `golden_p4hdr` 13 rows / 1,261 B sha256 `1AC9FC80...0C677A`. P4-3: `src/l6_pipeline/pipeline.{h,cpp}` `encodeFrameKeyframeGridQ`, `src/l7_entropy/entropy.{h,cpp}` trailing `plane_mi_cols`/`plane_mi_rows` clamp (default 0 = unclamped), `src/l20_api` geometry surface, `tools/cli` usage text; no new generator files or golden rows; five additive `.obu` + five recon raws, matrix B-09..B-13. | exact (hand) + compiled-SVT oracle (P4-2) / composed equivalent + independent l7 read-back + decoder oracle (P4-3): P4-2: `golden_p4lvl` is a separate oracle; 52 rows cover the whole chain, luma-pel / dim-mult / display-rate boundaries, `{9, 3}` -> seq_level_idx 31 and explicit overrides; `golden_p4hdr` first 12 rows byte-identical; P4-2 RED C2039 x3, mutations M1 (fps bound 60.0 -> 59.0) and M2 (`level_minor + 1`); artifact `structural_keyframe_sps720p.obu` 169 B. P4-3: no compiled-SVT `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/`set_mi_row_col` symbol oracle (those verbatim bodies did NOT land); oracle is the independent l7 read-back + `ecFrameCdfsEqual` + full-tile consumption + ffmpeg libdav1d/libaom decode-and-recon equality; five artifacts 128x64/128x128/192x128/176x168/128x64 mono + five raws; 176x144/1280x720 full frame NOT landed (has_rows/has_cols false at 16-px edge rows). See the P4 golden surfaces section below and `docs/provenance.md` items 43/44. |

| P4-3 tail recursive keyframe partition tree (no new extract): `svt_aom_write_modes_sb` (entropy_coding.c:5423-5551) + `encode_partition_av1` (`:932-981`, 64x64 NONE iff `has_rows && has_cols` else SPLIT; 32x32 SPLIT; 16x16 NONE), `ec_update_neighbors` (`:4156-4179` / `neighbor_arrays.h:194-200`, full-frame partition context), `svt_aom_filter_intra_allowed` (`:5047-5059`, only the zero flag at 16x16), cfl_allowed at 16x16 (`:5032`); no generator change (P4-3 tail adds no golden rows). | `src/l6_pipeline/pipeline.{h,cpp}`: forced recursive tree `encodeKeyframeGridNode` (64 -> SPLIT -> 32 SPLIT -> 16x16 NONE, gathered 2-symbol aliases, both-false symbol-less SPLIT), 16x16 leaf (`[skip=0][kf DC][uv DC cfl=1][filter-intra flag 0][TX_16X16 luma][U,V TX_8X8]`), `updatePartitionContextFull` (full-height left array), `keyframeGridGeometryValid`/`keyframeGridLeafCount` (multiples of 8, max 4096; 48x48/64x80/80x64/64x96/176x144/1280x720/32x32 admitted; 72x64/64x72 refused), `DcSignLevelCoeffNaWide` (`<1024>`); `src/l7_entropy/entropy.{h,cpp}`: `DcSignLevelCoeffNaT<N>` (`<64>` = 128 B unchanged), `writeBlockCoeffs`/`readBlockCoeffs<64>` + `<1024>` template instantiations, `updatePartitionContextFull`; `src/l20_api/av1_gpu_enc.cpp` (`genericGeometrySupported` delegates to the predicate; `runKeyframeGrid`; recon dims) + `tools/cli/cli_main.cpp` (usage/refusals); no generator files or golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B), matrix B-14/B-15; totals 29 `.obu` + 17 raws. | composed equivalent over the landed l7 writers; no compiled-SVT `write_modes_sb` symbol oracle: recursive independent l7 read-back (7 cases / 4,590 assertions: 16x16 `[filter_intra flag 0][TX_16X16][TX_8X8]` reader + per-leaf coeff compare) + `ecFrameCdfsEqual` + full-tile `odEcDecTell` + ffmpeg 8.0.1 libdav1d/libaom decode-and-recon equality (176x144 38,016 B and 1280x720 1,382,400 B, 0 differing). See the P4-3 tail subsection below and `docs/provenance.md` item 45. |

| P4-3b tx-size / txfm-partition writers + carried-state inter emission (no new extract in the port): `write_tx_size_vartx` + `txfm_partition_update` + `txfm_partition_context` + `av1_code_tx_size` inter arm + `tx_mode_select` (entropy_coding.c:4427-4722; tables `eb_sub_tx_size_map` / `blocksize_to_txsize` common_utils.c:73-88 / :214-237; the header `write_uncompressed_header_obu` :3294-3637 was already extracted) | `src/l7_entropy/inter_symbols.{h,cpp}` (+293 nb: `TxfmCtx`, `maxBlockWide`/`maxBlockHigh`, `txfmPartitionUpdate`/`txfmPartitionContext`, `writeTxSizeVartx`, `setTxfmCtxs`, `getTxSizeContext`, `writeSelectedTxSize`, `codeTxSizeInter`; tables `:1234-1264`, writers `:1318-1460`); `src/l6_pipeline/inter_emission.{h,cpp}` (`writeSearchedInterLeafTxSize`/`writeSearchedInterGridLeafTxSize`, skip grid, carried skip/tx-size/txType/EOB/coeff chains), `inter_decision.{h,cpp}` (`InterCarriedState`, `fillClBlk` carrier copy), `pipeline.cpp` carried path (`:3354-3361` at `03c417d`); `src/l8_bitstream/bitstream.{h,cpp}` + `stream_writer.{h,cpp}` (`InterFrameHeaderParams.txModeSelect`, `FrameConfig.txModeSelect`, `writeInterFrameHeaderV4Tx`, `assembleTwoFrameTUv4(..., txModeSelect)`) | slice 1 `c1d6ca4` (l7 writers + oracle 2 cases / 10,010 assertions; l7 110/110 / 108,250); slice 2 `03c417d` (artifact B re-baseline 236 -> 209 B sha `54E66FE7...A9ACB26`, raw `30ABD04D...561DD7`; TX_MODE_SELECT + carried skip/txDepth/txType/EOB/coeffs + recon rebuilt from carried dq; both decoders 0 differing; MD-predictor finding recorded); slice 3 `68a919d` (D, D2, E, E2, F1, F2 re-baselined in place to 225/261/962/1,165/209/307 B + 6 raws; B 209 B; 23 other `.obu` + 11 other raws unchanged; six goldens diff 0); slice 4 `63f6f4f` (single-leaf A, C, C2 carried-state emission: A/C frame 1 skip=0 txDepth=0 eob 466/56/1, C/C2 frame 2 skip=1 eob 0/0/0; all ten searched artifacts now TX_MODE_SELECT; A/C/C2 re-baselined to 194/211/212 B sha `32FA4A99...`/`9C2EE299...`/`9A80DB6A...` + raws `B3101849...`/`B63A201D...`/`A663B7F4...`; 26 other `.obu` + 14 other raws unchanged; G2 cmp 16/17 re-baseline: expected_rdo 672,981 -> 672,983 B sha `CC0AE101...FB57E6`, rows 6518/6551; other five goldens diff 0; matrix 39; MD-predictor finding still open, task-69). See the P4-3b slices 1-4 subsections below and `docs/provenance.md` items 46/47/48. |

| P4-3c full-RD recon parity with decode-side recon (no new extract): reference `update_tx_cand_bf` (`product_coding_loop.c:5148-5220`, copied depth-winner recon), `full_cost` skip/skip_mode adoption (`rd_cost.c:1349-1470`, decoded recon of adopted-skip syntax is the prediction), and the TX_64X64 compacted-dq inverse facade (`inv_transforms.c:2615-2628`; landed `invTxfm2dAdd64x64` is the 4096 full-raster form) | `src/l6_pipeline/md_core.cpp` (+49/-1 nb: `invTransformReconWrapper:3919` expands the compacted 32x32 dq into a zeroed 64x64 raster before `invTxfmAddStagingHb`; `updateTxCandBf:4597` copies the chosen depth's luma recon into `cand_bf->recon` (named deviation); `fullLoopCore:5448` after `flWriteBackCostCand` resets inter recon Y/U/V to pred when `block_has_coeff == 0`, chroma only when `mds_do_chroma`); `src/l19_encoder/tests/test_forced_inter_driver.cpp` +67/-2 nb (B oracle `:662-692` 12 checks; A oracle `:426-449` 3 checks; A chosenCost pin `:340` -> 90,703,390); `tools/golden_gen/main_rdo.c` Section 19 `emit_p3_10_dtrace9:3368`, row0 `:3370`, 21 changed lines net 0; expected_rdo.txt 21 changed lines, same 6,615 lines / 672,983 B, sha `CC0AE101...FB57E6` -> `a1d5f09b...acd94885`; all 29 `.obu` + 17 raws unchanged | `md_core.cpp` output-side parity fix, no emission/rate/decision change: all 29 dtrace9 recon digests (Y/U/V) now independently equal the committed decode-side raw region hashes (A, B, D, D2, E, E2, F1, F2; C/C2 frame-1 = A's TX_64X64 leaf; C/C2 F2 skip leaves = pred); B oracle RED 6,626 asserts / 3 failed (leaf1 lumaDiff 512, uDiff 192; leaf3 lumaDiff 555), A oracle RED chosenCost CHECK(96060958 == 90703390) + lumaDiff 1,610; M1/M2/M3 killed; GREEN l19 28/28 / 82,607 (+15), l6 432/432 / 571,836, ctest 21/21 @ 378.57 s, 10/10 decode gates CONTENT 1:1, matrix PASS 39 (doc byte-identical). See the P4-3c subsection below and `docs/provenance.md` item 49. |

| P4-6 F0 4-frame all-intra multi-frame session (no new SVT extract; RPS oracle is pure from the pinned reference table): reference `pd_process.c:1933` (refresh 0xFF), `:1924-1926` (is_ref 0), `:1482-1494` (show_frame 1 / show_existing 0), `:1946-1953` (ref_dpb_index 0), `resource_coordination_process.c:411` + `pic_manager_process.c:866/871` (primary_ref NONE 7), `entropy_coding.c:3394/:3399-3402` (keyframe header writes no primary_ref/refresh_mask), `packetization_process.c:779-785` (SPS repeated on every KEY_FRAME) | `src/l6_pipeline/pd_driver.{h,cpp}` (+20/+25 nb: `RpsHeaderState` `pd_driver.h:459`, `rpsHeaderState` `:472` / `pd_driver.cpp:2733`; `:2735` all-intra projection); `src/l8_bitstream/stream_writer.{h,cpp}` (+8/+23 nb: `assembleFrameTu` `stream_writer.h:160`, impl `stream_writer.cpp:373` = TD + [SPS on KEY_FRAME] + OBU_FRAME; `assembleStream` untouched); `src/l19_encoder/forced_inter_driver.{h,cpp}` (+19/+116 nb: `f0FourFrameSources` `:371`/`:1692`, `encodeF0FourFrame` `:373`/`:1723`; 4 CS4-derived frames, fresh default CDFs per KEY_FRAME, per-frame RPS -> `FrameConfig` -> `assembleFrameTu`); `src/l20_api/av1_gpu_enc.cpp` + header (+162/-80 and +34/-16 nb: `emitAllIntraFrame:104`, session `gop_size` 0/1, send `:388`, receive `:477`, header contract `:21-36`, `gop_size` `:76`); `tools/cli/cli_main.cpp` (+69/-40 nb: `:18-26` semantics, `:227-265` multi-frame path); `tools/golden_gen/main_p4rps.c` + `expected_p4rps.txt` (63 nb; 6 rows / 233 B sha `d553e50c...7dff`); tests +473 added nb (test_p4_6_rps.cpp 81, test_p4_1_header_config.cpp 96, test_forced_inter_driver.cpp 122, test_cli.cpp 174) | new oracle `golden_p4rps` 6 rows (`sps 11` bytes `0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6` `10 d9 00 00 00 40`; 4 `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0`); new artifact `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` + `f0_4frame_recon.raw` 24,576 B = 4x6,144 B sha `e80e4642...ea3a39`; TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143; 30 `.obu` + 18 raws total (29 prior `.obu` + 17 prior raws byte-identical; expected_primitives untouched); `-F0AllIntra 64` libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1, libaom null+content 0 differing, ffprobe 4 frames; matrix PASS 42 (A 22 / B 17 / C 3; A-22 + B-04 cli_f0_4frame_obu artifact-identical + B-05 cli_f0_4frame_ivf); matrix doc 15,845 B / 72 / 62 sha `0D8EFDFC...` (+18/-14 lines); l6 433/433 / 571,916, l8 53/53 / 7,823, l19 29/29 / 107,953, cli 12/12 / 307,431; ctest 21/21 @ 379.07 s. See the P4-6 F0 subsection below and `docs/provenance.md` item 50. |

| P4-6 F1 4-frame low-delay P multi-frame session (no new SVT extract; header/RPS oracle pure-oracle + generic header walk): reference `pd_process.c:1772-1785` (LD-CQP hierarchical_levels 0), `:1933` (refresh 0xFF keyframe), `:1482-1494` (set_key_frame_rps), `pic_manager_process.c:862-868` (I_SLICE primary_ref NONE 7; non-I primary_ref = ref_index 0; refresh_frame_context BACKWARD), `packetization_process.c:764` (reset CDF counters before saving reference FRAME_CONTEXT), `ec_process.c:104-111` (reload saved FRAME_CONTEXT for primary_ref != NONE), `cabac_context_model.c:1948-2040` (svt_av1_reset_cdf_symbol_counters) | `src/l6_pipeline/pd_driver.{h,cpp}` (+15/+10 nb: `refresh_frame_context` `pd_driver.h:474`, `rpsHeaderState(..., frameEndCdfUpdateMode)` `:484`/`pd_driver.cpp:2733`; `:2745-2746` primary 0/7 + refresh BACKWARD/DISABLED; F1 default 0 pre-F1 bytes unchanged); `src/l8_bitstream/stream_writer.{h,cpp}` (+14/+10 nb: `primaryRefFrame` `stream_writer.h:106` default 7, `refreshFrameContextBackward` `:107` default 0 -> `buildFramePcs` `stream_writer.cpp:225`/`:248`); `src/l7_entropy/{entropy,inter_symbols}.{h,cpp}` (+10/+77/+7/+60 nb: `resetEcFrameContextCounters` `entropy.h:623`/`entropy.cpp:908`; `resetInterFcCounters` `inter_symbols.h:614`/`inter_symbols.cpp:189`); `src/l6_pipeline/{inter_emission,pipeline}.{h,cpp}` (+14/+26/+2/+82 nb: `interCdfResetForKeyFrame` `inter_emission.h:25`/`.cpp:896`; `interCdfBeginFrame` `:29`/`:902`; `interCdfEndCarryFrame` `:30`/`:906`; `loadSavedInterFc` `inter_emission.cpp:67`; `encodeFrameInterQ(..., keepCdfState)` `pipeline.h:378`/`pipeline.cpp:3036`; `:3070-3078`, `:3792`; single-leaf txDepth 0/1/2 carried emission); `src/l19_encoder/forced_inter_driver.{h,cpp}` (+52/+258 nb: `F1FrameDecision` `forced_inter_driver.h:380`, `LowDelayPEncoder` `.cpp:1813`, `lowDelayPCreate` `:1866`/`lowDelayPDestroy` `:1871`/`lowDelayPEncodeFrame` `:1873`, `encodeF1FourFrame` `:2034`); `src/l20_api/av1_gpu_enc.cpp` + header (+112/+18 nb: low-delay state `:64`; `emitLowDelayPFrame` `:139`; create surface refusals `:387-414`; session `:465-482`; P send `:532`; destroy `:633`; header contract `:36-43`); `tools/cli/cli_main.cpp` (+30 nb: `--gop` `:24-31`/`:111`/`:202-205`; `lowDelayP` `:256`); `tools/golden_gen/main_p4rps_f1.c` + `expected_p4rps_f1.txt` (202 nb; 11 rows / 435 B sha `624b924b...`); tests +778 added nb (test_p4_6_f1_rps.cpp 117, test_inter_symbols.cpp 91, test_p4_1_header_config.cpp 184, test_p4_6_f1_artifact.cpp 213, test_cli.cpp 173) | EIGHT goldens diff 0: new `golden_p4rps_f1` 11 rows / 435 B sha `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db`; primitives 920,805/442 untouched, rdo 672,983/6,615, p2search 60,034/665, p3rd 118,071/1,154, p4hdr 1,261/13, p4lvl 2,462/52, p4rps 233/6; NEW artifact `structural_f1_4frame.obu` 267 B sha `14fe323bec28c850b38e6016899a7e5ab66d72198540b3e7829f49f80e162d95` (TU0 165 = TD+SPS+OBU_FRAME key hdr 6 + tile 143; TU1 29 = TD+OBU_FRAME inter hdr 11 + tile 14; TU2 48 = 11 + 33; TU3 25 = 11 + 10) + `f1_4frame_recon.raw` 24,576 B sha `6cd601cedaff1f49b04fe0656e01d04cc991c832c501e77c86cd4021aa471a70`; 31 `.obu` + 19 raws total (all 30 prior `.obu` + 18 prior raws byte-identical; `git diff 8e85786 4c8d63b -- src/l8_bitstream/tests/goldens` = ONLY those two binaries); `-F1LowDelay 64` exit 0, 13 CONTENT 1:1 checks ("F1 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"); libdav1d 4 frames = 24,576 B 0 differing, libaom-av1 identical 24,576 B 0 differing, libaom null exit 0; ffprobe 4 frames; matrix PASS 45 (A 23 / B 19 / C 3; A-23 + B-06 `cli_f1_4frame_obu` artifact-identical + B-07 `cli_f1_4frame_ivf`; old B-06..B-17 -> B-08..B-19; doc 76 lines / 18,054 B sha `BEE90BDB...`; +18/-14); l6 434/434 / 571,999, l7 111/111 / 108,338, l8 54/54 / 7,947, l19 30/30 / 145,210, cli 15/15 / 357,214; ctest 21/21 @ 381.63 s. See the P4-6 F1 subsection below and `docs/provenance.md` item 51. |
| P4-4 multi-tile keyframes (no new SVT extract; `tile_info`/tile-group oracle independent spec-order walk + generic header writer): reference `svt_av1_get_tile_limits` (`entropy_coding.c:2450-2467`; `block_structures.h:24-25` MAX_TILE_WIDTH 4096 / MAX_TILE_AREA 4096*2304), `calculate_tile_cols`/`calculate_tile_rows` uniform count (`:2469-2535`), `set_tile_info` log2 clamps (`:2537-2579`), `write_tile_info` (`:2581-2614`; uniform flag, cols/rows unary, tile id over cols_log2+rows_log2 bits, 2-bit `tile_size_bytes_minus_1` from max NON-LAST tile size `:2598-2612`), `write_tile_group_header` (`:3765-3782`, `tile_start_and_end_present_flag=0` -> 1-byte 0x00 when >1 tiles), `svt_aom_write_frame_header_av1` (`:3843-3918`: ONE OBU_FRAME per frame, no separate OBU_TILE_GROUP), `mem_put_varsize` (`:32-53` LE size-1 prefixes for non-last tiles, last raw), `up_available` (`:4687-4688`) / `left_available` (`adaptive_mv_pred.c:1058-1059`); `definitions.h:72` MAX_TILE_CNTS 128 / `:373` MAX_TILE_COLS 64; l7 mirrors `HD_MAX_TILE_*` `header_symbols.h:50-57` | `src/l8_bitstream/stream_writer.{h,cpp}` (+58/+186 nb: `tileColsLog2`/`tileRowsLog2` `stream_writer.h:88-89`, `FrameConfig` override `:124-125` default -1, `validateTileConfig` `:145`/`.cpp:146`, `effectiveTileLog2` `:149`/`.cpp:192`, `tileSizeBytesMinus1` `.cpp:61`; `buildFramePcs` `.cpp:277`/`:305-313` sets `log2_tile_cols`/`rows` + `ec_writer_pos`; `assembleFrameTilesObu` `:436` OBU_FRAME + tile group header `:484` + LE size-1 `:491`, `assembleFrameTilesTu` `:547`; `assembleFrameObu`/`assembleFrameTu` `:433`/`:544` = 1-tile cases, refuse count != 1); l7 `header_symbols.cpp:568` `writeTileInfoMaxTile`/`:600` `writeTileInfo`/`:685` `writeTileGroupHeader` driven from l8 (no l7 source change); `src/l6_pipeline/pipeline.{h,cpp}` (+36/+171 nb: `keyframeUniformTiles` `pipeline.h:330`/`.cpp:2960`, `encodeFrameKeyframeTilesQ` `:346`/`:3086`; per-tile fresh `EcFrameContext` + tile-local pAbove/pLeft/NA + tile-relative availability `tileX0`/`tileY0` `.cpp:2673-2682`/`:3172-3173`); `src/l20_api/av1_gpu_enc.{h,cpp}` (+18/+194 nb: tail fields `tile_cols_log2`/`tile_rows_log2` `av1_gpu_enc.h:108-113`; `encodeKeyframeTilesGrid` `.cpp:334`, `assembleLegacyTiles` `:435`; refusals `:589-617` gop_size != 1 / non-multiple-64 / invalid layout); `tools/cli/cli_main.cpp` (+53 nb: `parseTiles` `:116`, `--tiles` `:243-248`, usage `:155-159`, session cfg `:304-326`); `tools/golden_gen/{composition.c,main_p4tile.c,expected_p4tile.txt}` (generator +251 nb; 8 rows / 9,934 B sha `387accfb...f7a331`); tests +731 nb (l8 `test_p4_4_tiles.cpp` 227, l6 `test_p4_4_tiles.cpp` 265, `test_cli.cpp` 239) | NINE goldens diff 0: primitives 920,805/442 sha `8F022E82...`, rdo 672,983/6,615 sha `a1d5f09b...`, p2search 60,034/665, p3rd 118,071/1,154, p4hdr 1,261/13, p4lvl 2,462/52, p4rps 233/6, p4rps_f1 435/11, NEW `golden_p4tile` 8 rows / 9,934 B sha `387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331`; NEW `structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f06b71d052d4e66e2392feaa9e9a7da7c2db3ec8aff3f847d84b3a2ce` + `keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46efcb6edcafd32e10064c5a6b5a3bc52dd42d2fe45302deffdc3b8b8c8f` (128x128 4:2:0 q100, 2x1 tiles = 2 x 64x128; cols_log2=1/rows_log2=0; tile id 1; 2-byte minus1; one 2-byte LE prefix); NEW `structural_keyframe_256x128_tiles4.obu` 8,643 B sha `fde30fbbf20f10e40482c4093db2db764699f9a55f3343ee289d6c4546c7a7ef` + `keyframe_256x128_tiles4_recon.raw` 49,152 B sha `85b9a83ac869d5ea744adce6ab577d117169d77c124d788bb76d40bd89f17058` (256x128 4:2:0 q100, 2x2 tiles = 4 x 128x64; cols_log2=1/rows_log2=1; tile id 3; 2-byte minus1; three 2-byte LE prefixes, last raw); 33 `.obu` + 21 raws total (all 31 prior `.obu` + 19 prior raws byte-identical; `git diff 4c8d63b 5649b5a -- src/l8_bitstream/tests/goldens` = ONLY those four binaries); `-Tiles2 64` / `-Tiles4 64` exit 0, 3 CONTENT 1:1 checks each ("TILES2 CONTENT 1:1: 128x128 2 tile columns (2 tiles) (Y, U, V) all byte-exact"; "TILES4 CONTENT 1:1: 256x128 2x2 tiles (4 tiles) (Y, U, V) all byte-exact"); libdav1d 24,576 / 49,152 B = 1 frame yuv420p 0 differing, libaom-av1 identical 0 differing, libaom null exit 0; ffprobe av1 128x128 / 256x128 yuv420p 1 frame; matrix PASS 52 FAIL 0 SKIP 0 (A 25 / B 24 / ST 3; new A-24/A-25 at `:37`/`:38` + appended B-20..B-24 at `:63`..`:67`, no renumbering of B-01..B-19; doc 84 lines / 22,058 B sha `356F6563...`; +10/-2); l6 436/436 / 880,405, l8 57/57 / 11,290, cli 17/17 / 539,150; ctest 21/21 @ 382.70 s. See the P4-4 subsection below and `docs/provenance.md` item 52. |
| P4-9 lossless keyframes (no new SVT extract; independent 4x4 WHT/lossless-recon + q0 coded_lossless header oracle, generic header writer): reference `transforms.c:3369-3421` `fwht4x4` + `:3440-3451` `estimate_transform` lossless branch (UNIT_QUANT_FACTOR `/4`, transposed output), `inv_transforms.c:2783-2842` `iwht4x4_16` + `:2844-2873` `iwht4x4_1`, q0 dequant 4 (`levels = fwht^T/4`), and ONLY_4X4 per-4x4-TU intra prediction from current recon (U then V; `emitLossless4x4TU`) | `svtd_p4lossless_drive` (`composition.c:9038`) + `main_p4lossless.c` (16 lines) -> `golden_p4lossless` / `expected_p4lossless.txt` (14 rows / 2,428 B sha256 `9338EF8D...D22E11`): 6 `ll_hdr_*` q0 header cells (64x64/128x128 4:2:0 and mono, 176x144, superres 12 all_lossless=0) + 8 `wht4x4_*` rows (16 src + 16 pred + 16 levels + eob + 16 recon; eob 0 / 1 / 16); `e0c4edc` fixup makes the WHT eob deterministic | P4-9 `7f88cd6` + fixup `e0c4edc`: `structural_keyframe_lossless_64.obu` 601 B + `keyframe_lossless_64_recon.raw` 6,144 B; `structural_keyframe_lossless_128.obu` 9,884 B + `keyframe_lossless_128_recon.raw` 24,576 B; `structural_f0_lossless_2frame.obu` 3,134 B + `f0_lossless_2frame_recon.raw` 12,288 B; 36 `.obu` + 24 raws (33+21 prior byte-identical); matrix 61 (A 28 / B 30 / ST 3); doc 94 / 84 / 26,993 B sha `DB6C42E4...`; `-Lossless64 64` / `-Lossless128 128` / `-LosslessF0 64` exit 0; full material in the P4-9 subsection below |

Second documented deviation (EC0): the WORDS_BIGENDIAN `#if` guard around the
HToLE/HToBE macro family (bitstream_unit.h:148-164) is dropped; the
little-endian branch line `#define HToBE64(X) BSwap64(X)` is taken verbatim.
The generator targets LE hosts (x86-64) only, where the guard's `#else`
branch is the live one.

Deviation note (EC0): `od_ec_dec_bits_` (third_party/aom_dsp/inc/entdec.h:64)
is DECLARED in the pinned tree but has NO definition anywhere in it
(grep-verified). Raw-bits decode is therefore unported; the
`od_ec_dec_bits` macro (entdec.h:24) and `OD_ACC_STR` (entdec.h:23) stay
unextracted with it. Not needed by the intra-frame symbol subset (EC3).

The only textual substitution inside an extract: `get_filt_type(xd, plane)`
inside `build_intra_predictors` is replaced by a generator-controlled global
(`svtd_filt_type`), flagged inline in `svt_gen.c`.

## Validation gate

`expected_primitives.txt` holds the golden values transcribed from the
committed tests (test_transform.cpp, test_intra.cpp, test_motion.cpp,
test_pipeline.cpp). The gate is `golden_primitives.exe` output diffed against
that file - currently **442/442 lines identical**, covering (re-measured
2026-12-17 at 920,805 B; 427 lines / 885,347 B before the M1 inter drives):

- transforms: fdct/fadst/idct/iadst 1D vectors at 4/8/16/32/64 (fdct64/idct64
  DCT-only), fwd2d/inv2d gate lines at 4x4/8x8/16x16/32x32 (DCT + ADST) and
  64x64 (DCT-only), gen_inv_range stage-range lines for 8x8/16x16/32x32/64x64;
- quantizer: qscan4x4..64x64 (default scan up to 4096 coeffs), luma quantizer
  tables at qindex {0,1,100,200,255}, fp/b quantize+dequantize+eob vectors at
  log_scale 0/1/2 with fp-vs-b discriminators;
- builder gate lines: b4/b8/b16/b32/b64 families (V/DC/DC128/D45/D135/D203/
  smooth/paeth/fiv) with the upsample/corner-blend regime differences per
  size;
- CH-series chroma gate lines: uv2y (the 16-entry g_uv2y fold table,
  sentinels -> INTRA_INVALID), the bc4_uv* builder lines (V/DC/D45/
  D45(-1)/CFL/SMOOTH/PAETH at TX_4X4 on the distinct UV fixture), and
  the bcf16 frame lines (modes/recon/coeffs, +q and forced-V variants -
  9 lines: the 4:2:0 box-average UV plane, 2x2 grid of 16x16 UV blocks
  through the same D2 driver + g_uv2y fold);
- frame-policy gate lines: f16/f32/f64 mode maps + recon + coeffs (lossless
  + q100) and forced-mode f16v/f32v/f64v (+q) recon/coeffs captured from the
  SVT-composed drivers (`svtd_frame_auto_*` / `svtd_frame_v_dct_*`);
- entropy-coder gate lines (EC0): bool_eq / bool(f) / cdf13 encode byte
  dumps, decode-back symbol lines, the bool_eq-vs-bool(f=16384) equivalence,
  and enc tell/tell_frac (round-trip equality is also asserted in-generator;
  the generator exits nonzero on mismatch);
- CDF adaptation gate lines (EC2): binary-CDF 40-step adaptation snapshots
  (counter through the rate-4/5/6 transitions), 13-symbol adapted dump,
  dec tell, and adapted-symbol wrapper round-trips at 2 and 13 symbols
  (writer/reader adapted CDFs end identical);
- EC3 intra-frame KF symbol lines: eckf_ctx (context pairs via
  intra_mode_context), eckf_bytes (mode + angle-delta + filter-intra pair
  with adaptation), eckf_rt (decode-back), eckf_cdf_eq.
- BSF1 l6-emission gate lines: bsf1_modes (f16dc fixture - top half = f16
  ramp, bottom-left 16x16 flat 94, bottom-right 16x16 flat 126 - decided by
  the same svtd_frame_auto_16x16_blocks D2 driver to {V, D203, DC, DC}),
  bsf1_ctx (context pairs from the DECIDED neighbor modes,
  unavailable -> DC_PRED context), bsf1_bytes (the kf y mode + angle-delta +
  filter-intra flag=0 symbol stream over that frame, adaptation on),
  bsf1_rt (decode-back in write order), bsf1_cdf_eq. Symbols only per the
  ratified D5: no partition/skip symbols (ECP1/ECP2), no tile assembly
  (BSF3/BSF4).
- ECP1 partition-symbol gate lines (court-ordered l7 exception): ecpart_ctx
  (context sequence 8 4 4 4 4 for the ratified structural tree - 64x64
  forced SPLIT with no symbol, coded 10-symbol SPLIT at 32x32 ctx 8, four
  coded 10-symbol NONEs at 16x16 ctx 4; settles the BSF0 hand-prediction of
  ctx 7 to the measured 4), ecpart_bytes 1 b5, ecpart_rt 3 0 0 0 0,
  ecpart_cdf_eq, ecpart_gather 10923 0 10380 0 1 (XOR-edge gathered
  2-symbol branches from the fresh row-8 cdf + round-trip; unreachable in
  the structural tree itself). Writer walk = encode_partition_av1
  (entropy_coding.c:932-981); reader walk = the aom read_partition
  semantics (decodeframe.c:1266-1293, out-of-tree arbiter).
- ECP2 skip-symbol gate lines (court-ordered l7 exception): ecskip_ctx
  (context combos 0 1 2 0 - both edges unavailable, mixed, both available,
  all three SKIP_CONTEXTS), ecskip_bytes 2 f8 0c, ecskip_rt 1 0 0 1,
  ecskip_cdf_eq. Symbol order mirrors write_modes_b :4980-4985 (first
  arithmetic-coded symbol of each I_SLICE block via encode_skip_coeff_av1
  :995-1000, the ACTIVE skip write; the :4978/:5123 write_skip comments are
  superseded aom-style calls - court ruling C1).
- BSF2 bitstream ground-floor gate lines: obu_hdr (header byte per type -
  SPS 0x0a / TD 0x12 / FRAME 0x32, has_size hardcoded 1), td_bytes 2 12 00
  a7 (the temporal delimiter is exactly 2 bytes, poison tail intact),
  uleb boundary classes 0/127/128/255/16383/16384 (1/1/2/2/2/3 bytes; note
  16383 = ff 7f - the measured value, not the intuitive ff 3f), wblit
  (bit+literal+inv_signed_literal packing across byte boundaries = 20 bits
  -> 3 bytes aa bf 60 with byte 3 untouched), wbalign (zero-pad to byte
  alignment -> 3 whole bytes, aligned).
- TS1 token-chain gate lines: ectok_eob 21 10 0 (16x16 eob 21, 8x8 eob 10,
  4x4 eob 0 = txb_skip-only), ectok_bytes 16 (1a 76 83 60 70 4d 64 92 25 9b
  7e 88 e5 d4 60 ec - the 3-TU token stream through od_ec with adaptation;
  regenerated by TS3 for the tx-type symbol), ectok_rt 21 10 0, ectok_cdf_eq 1
  (all 13 token tables identical after adaptation). Fixture: f16 source,
  block 0 (16x16, eob 21), block (bx=1, by=0) (8x8, eob 10), block (bx=0,
  by=1) (4x4, eob 0). Whole-block TUs: txb_skip_ctx = 0 (get_txb_ctx
  :298-299), dc_sign_ctx = 0. DCT_DCT only. The eb_av1_nz_map_ctx_offset[19]
  per-position offset LUT (coefficients.c:24-303) is the critical context
  input - extracted whole, consumed by get_nz_map_ctx_from_stats.
- TS2 per-block txb-ctx + NA gate lines: ecblk_ctx 0 2 2 2 (dc_sign_ctx
  across the 4-block 64x32 grid - fresh NA at (0,0) -> 0, accumulated
  neighbors -> 2 for the rest), ecblk_bytes 18 (the 4-block token stream
  through od_ec with adaptation), ecblk_rt 21 21 0 0 (block 2 eob 0 =
  txb_skip-only), ecblk_cdf_eq 1. The NA model: above[16]/left[8] uint8_t
  arrays, packed (dc_sign << 6 | cul_level), sweep + OR-accumulate per
  svt_aom_get_txb_ctx :248-315. txb_skip_ctx = 0 always (whole-block TUs,
  :298-299); the skip_contexts table branch and the chroma branch are
  ported but dead for our luma whole-block case.
- TS3 tx-type gate lines (merged into ectok/ecblk): the token chain now
  emits the DCT_DCT symbol through intra_ext_tx_cdf[2][sq][intra_dir]
  (eset 2 = DTT4_IDTX, 5 symbols, reduced_tx_set=1 intra) for q>0 TUs.
  The reader twin reads the tx-type symbol between txb_skip and eob_pt
  (entropy_coding.c:374-376 mirror: aom decodetxb.c av1_read_tx_type).
  ecblk bytes 18 -> 19 (one extra tx-type symbol per q>0 TU); ectok
  bytes 16 -> 16 (the 4x4 TU with eob=0 skips the tx-type via the
  eob==0 early return). The intra_ext_tx_cdf table is ported whole
  ([EXT_TX_SETS_INTRA][EXT_TX_SIZES][INTRA_MODES][CDF_SIZE(TX_TYPES)]).
- TS3 l6-integration ecfrm gate lines: the f16 fixture at q100 through
  the full l6-shaped pipeline (D2 decision against the recon feedback,
  decided modes, kf symbols, NA-driven chains): ecfrm_modes 1 7 2 2,
  ecfrm_eobs 21 16 1 0, ecfrm_bytes 25 (the token byte stream),
  ecfrm_rt 1 21 7 16 2 1 2 0 (decode-back modes + reobs), ecfrm_cdf_eq 1,
  ecfrm_coeffs (4x256 raster, TS3c) and ecfrm_recon (32x32 raster, TS3c)
  published for the l6 bit-exact acceptance (modes AND eobs AND coeffs
  AND recon AND the byte stream all equal). TS3c root cause named in the
  commit: the drive's above-edge gather had swapped (row, col) args -
  fixed; the prior modes/eobs deviation was withdrawn as that bug.
- BSF3 structural-keyframe assembly gate lines: sps_obu 11 0a 09 10 00 00
  02 27 fe 60 c2 a0 (the ratified sequence header - 9-byte payload = 66
  field bits + the trailing 1 bit, phase-2 uleb rewrite :3925-3948),
  frame_obu 10 32 08 10 c0 04 c5 2d b8 76 0c (22-bit uncompressed header
  per the ratified BSF0(b) walk - reconciled bit-by-bit, BSF4-fix
  regenerated (disable_cdf_update 0 + the refresh_frame_context bit
  live) - NO trailing-bits marker :3858, tile-group header 0 bytes,
  5 tile bytes), tu_bytes 23 (TD + SPS + OBU_FRAME). Composition = SVT
  packer + court-ratified D1 mono patch (three named spans: :2689 const,
  :2706-2710 commented branch live, :2385-2386 quantization U/V deltas
  skipped for mono). Tile data = decode-order symbols through od_ec:
  partition plane + per-leaf skip/kf-mode/angle-delta for modes {1,7,2,2},
  all skip=1.
- TS4 lossy header v2 + TU v2 gate lines: sps_obu_v2 (byte-identical to
  sps_obu - the SPS carries no lossy state, qidx is frame-header state;
  the generator HALTs with exit 1 if it moves), frame_obu_v2 32 32 1e 10
  d9 00 00 01 bc b0 41 26 4e 5b 2f 02 7b 5c 16 8d 09 2b de c5 8c 39 f2 d3
  1e ca 88 7a 81, tu_bytes_v2 45 (TD + SPS + OBU_FRAME with the lossy
  uncompressed header: 22 structural bits with base_q_idx = 100 +
  delta_q_present 1 bit = 0 (delta_lf nested inside, :3565-3587) +
  encode_loopfilter zeros 6+6+3+1 (the level[2]/[3] U/V pair skipped at
  zero and for mono, :2290-2299) + tx_mode_select 1 bit = 0 =
  TX_MODE_LARGEST (:3603-3607) = 40 bits, exactly 5 bytes 10 d9 00 00 01,
  NO byte_alignment padding; CDEF/restoration still skipped - seq
  cdef_level = 0 / enable_restoration = 0). Tile v2 = the v1 partition/
  kf-mode walk with skip = 0 (context 0 everywhere: all neighbors coded
  skip = 0) and the TS3-proven token chain appended per leaf
  (svtd_bsf3_tile_data_v2: the same deterministic encode as the TS3
  drive - NA-driven dc_sign_ctx, intra_dir = the decided mode; the tile
  is 25 bytes). The v2 TU is the regenerated
  src/l8_bitstream/tests/goldens/structural_keyframe.obu artifact
  (three-way identity: composed == file == gate).
- FS2 per-size Q-emission gate lines: the fs2S_* families (7 lines
  each: part/modes/eobs/bytes/coeffs/recon/rt) at S = 4/8/16/32/64 -
  one single-TU SxS frame per geometry (the fs2 fixture, q100), the
  full per-block symbol walk [partition iff the frame reads one]
  [skip=0 ctx 0][kf mode + the angle-delta symbol after a
  directional kf mode at bsize >= 8x8][FI iff DC && bsize <= 32x32]
  [token chain, the tx-type gate inside]; the TX_64X64 drive runs
  the scan-contract settle (the compacted 1024-entry 32-wide
  quadrant; all rt = 1). Also the per-size SPS lines sps_obu_d4/d8/
  d16/d32/d64 (the max-dims-parameterized SPS: frame_width_bits =
  msb(dims)).
- FS5 grid + artifact gate lines: fs5g32_* (the 2x2 grid of 32x32 at
  64x64 with the RUNNING partition contexts via ecpart_derive_ctx/
  ecpart_update_ctx + the running coefficient NA - modes 10 5 3 7,
  rt 1 1 1 1); fs5g4_* (the 4x4-geometry grid: the 8x8 frame coded
  as [part@8 SPLIT ctx 0][4x 4x4-TU leaf walks] - the decoders align
  frame dims to 8 px, so a 4x4 frame reads the partition symbol at
  the 8x8 node; modes 1 7 2 2, rt 1 1 1 1); the per-geometry
  artifact lines tu_bytes_v2_d4 30 / d8 30 / d16 44 / d64 441 (TD +
  sps_obu_dS + OBU_FRAME(v2 + the tile); the d4 artifact's SPS =
  d8). All five committed artifacts decode content-1:1 per
  geometry (tools/verify_decode4.ps1 -Geometry, the FS5c gate).
- M1 inter gate lines (2026-12-17; a4a `fb556f1`, a4b `98773b6`, a4c
  `b1f3bf7`; GATE moved 427 -> 430 -> 435 -> 442 lines, 885,347 ->
  886,881 -> 903,164 -> 920,805 B; the existing lines stayed
  byte-identical at every rung, ecs4_gate.inc 0 diff). The oracle for
  both inter streams is the DECODER: ffmpeg 8.1.2 (libdav1d) decodes
  the generator TU and the committed artifact to 12,288 B (2 x 6,144)
  with all six planes content-1:1; the committed streams are gated by
  `tools/verify_decode4.ps1 -Inter 64` / `-Inter2 64`. The generator
  walk is a SECOND independent implementation of the same decoder-order
  stream that l6/l19 emit, so three agents (generator, port, ffmpeg)
  agree byte-for-byte on the TU and planes.
  - a4a: `sps_obu_v3_multi` 11 B (0a 09 00 00 00 02 af ff 98 30 21 - the
    still_picture=0 multi-frame SPS; one bit apart from the key SPS, payload
    byte 0: 0x10 -> 0x00), `frame_obu_v3_inter` and `tu_inter64`
    (TD + SPS_multi + key OBU + TD + inter OBU). `svtd_bsf3_frame_header_inter`
    is an independent bit-by-bit transcription of the aom decoder read
    order (decodeframe.c:4569-5230) for the forced-inter config (LAST
    only, MV=(0,0), EIGHTTAP_REGULAR, primary_ref NONE, refresh_frame_context
    DISABLED, refresh flags 0x01, ref_frame_idx all 0, TX_MODE_LARGEST,
    reduced_tx_set 1, q100, 64x64 4:2:0, one tile); field count 88 bits
    = 11 bytes with no byte_alignment padding: 30 e0 20 00 00 03 64 00 00
    00 80. a4a's tile was a PLACEHOLDER (the CS4 c32 keyframe tile for
    both frames: 157 B / 324 B lines), retired by a4b.
  - a4b: `inter64_tile` 18 B (24 33 ee 65 6a 7a f3 f0 bb 17 e2 23 f2 92
    f2 68 a9 c0), `inter64_eobs` (467 1 1), `inter64_recon_y/u/v`, and
    the two a4a lines re-written to the real tile (`frame_obu_v3_inter`
    31 B = 32 1d + 11-byte header + 18-byte tile; `tu_inter64` 198 B).
    Generated by `svtd_inter_drive`: the CS4 c32 fixture and its captured
    frame-0 recon are the reference; the forced MV=(0,0) EIGHTTAP_REGULAR
    prediction is the reference copy; luma runs fwd64 -> top-left 32x32
    compaction -> quantizeFp64x64Token -> token walk -> dq expansion ->
    inv64, U then V run fwd32 -> quantizeFp32x32 -> token walk -> inv32.
    The symbol walk is hand-rolled in decoder order (no l7 call):
    [partition NONE at the 64x64 root][skip=0 ctx 0][is_inter=1 ctx 0]
    [single ref LAST p1/p3/p4 bits 0,0,0 at ctx 1][inter mode NEARESTMV
    at mode_ctx 0: newmv=1, zeromv=1, refmv=0][luma TX_64X64 chain][U
    TX_32X32 chain][V TX_32X32 chain]; an independent read twin mirrors
    the decoder order and memcmps the CDF state. Before any port work the
    generator TU already decoded 6/6 planes content-1:1 under ffmpeg
    8.1.2; the l6 walk (`encodeFrameInterQ`, `8306e01`) then matched
    tile/eobs/recon, and the l19 driver + artifact (`1a8579e`) closed the
    three-way identity.
  - a4c: `inter2x2_tile` 16 B (ba 76 c3 9c ac 69 07 c1 cb 86 8d 36 b6 77
    ef c0), `inter2x2_eobs` (luma,U,V per raster leaf: 36 104 107 16 11 0
    0 1 0 0 0 0), `inter2x2_recon_y/u/v`, `frame_obu_v3_inter_g32` 29 B,
    `tu_inter64_g32` 167 B. Generated by `svtd_inter2x2_drive`: the CS4
    S=16 c16 (ecs416) frame-0 recon is the reference; root
    PARTITION_SPLIT ctx 12, four PARTITION_NONE at BLOCK_32X32 ctx 8;
    per leaf [skip=0 ctx 0][is_inter=1 ctx 0][single ref LAST p1/p3/p4
    bits 0,0,0 at ctx 1 (TL) / 2 (TR/BL/BR)][inter mode NEARESTMV at
    mode_ctx 0/51/51/85][luma TX_32X32 DCT_DCT + inter tx-type symbol
    (eset 3, AOM_CDF2(748), symbol 1)][U/V TX_16X16 DCT_DCT, no tx-type].
    `Ts1FrameContext` carries `inter_ext_tx_cdf` (ts1_init memcpys
    default_inter_ext_tx_cdf, G2-tailed in svt_gen.c); the mode-ctx and
    single-ref derivation is hand-rolled and asserted in-drive against
    the expected table; a read twin re-decodes the tile with per-plane NA
    contexts and memcmps the CDF state. `svtd_a4c_drive` packs the g32
    two-frame TU over the ecs416 key tile. ffmpeg 8.1.2 decoded the
    generator TU 6/6 planes content-1:1; the l6 2x2 walk (`b1f3bf7`)
    agrees byte-for-byte; the l19 driver and
    `structural_inter_64_g32.obu` (`e4e503d`) close the three-way
    identity. Nine keyframe artifacts and `structural_inter_64.obu`
    stayed byte-identical through a4c.
  - FFMPEG VERSION CORRECTION (measured 2026-12-17 at `36d760e`): the
    ffmpeg on PATH on this machine is 8.0.1-full_build-www.gyan.dev
    (libdav1d default), not 8.1.2 as the a4 paragraphs above name; the
  "ffmpeg 8.1.2" there is the ffmpeg on PATH at the time those cells
  were recorded. All four decode gates (`-Inter 64`, `-Inter2 64`,
  `-InterSearch 64`, `-InterSearch2 64`) re-ran exit 0 / 6/6 planes
  under 8.0.1.
- P4-1 header-parameterization oracle (`golden_p4hdr`; target added by P4-1
  `56afbc2`; separate from the main GATE, G2, G4 and P3RD): at `4ccbca6`
  12 rows / 1,155 B ASCII+LF, sha256
  `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`;
  P4-2 `b13fa88` appends the 13th cell (`kf_sps720p_64x64_q100`) -> at
  `4d79008` 13 rows / 1,261 B ASCII+LF, sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`, the
  first 12 rows byte-identical (measured: `expected_p4hdr.txt` +1 line /
  +106 B between `4ccbca6` and `4d79008`). The main
  `expected_primitives.txt` stays 442 lines / 920,805 B (the P4-1 commit's
  own message and design note say 1,143 B for `expected_p4hdr.txt`; the blob
  at `56afbc2` and `4ccbca6` measures 1,155 B and a live `golden_p4hdr`
  re-run at the P4 docs pass reproduced it byte-for-byte). Replayed by
  `test_p4_1_header_config.cpp` (`:886` at `4ccbca6`; `:899`, REQUIRE at
  `:901`, at `4d79008`).
- P4-2 level-derivation oracle (`golden_p4lvl`; target added by P4-2
  `b13fa88`; separate from the main GATE, G2, G4, P3RD and P4HDR): 52 rows /
  2,462 B ASCII+LF at `4d79008`, sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  Compiled-SVT extracts: `does_level_match` + `set_bitstream_level_tier`
  appended verbatim into `svt_p4lvl_gen.c` by `extract_p4lvl.ps1`; rows
  replayed against the l7 port by `src/l7_entropy/tests/test_p4_2_level.cpp`
  (3 cases / 539 assertions) and against the l8 generic writer's SPS level
  bits by `src/l8_bitstream/tests/test_p4_2_level.cpp` (2 cases / 47
  assertions, live; the P4-2 message's "51" is the net l8 delta incl. +4
  from the 13th P4-1 cell); the full
  52-row table is in the P4-2 subsection below.
- P4-6 F0 RPS/header oracle (`golden_p4rps`; target added by P4-6 F0
  `8e85786`; separate from the main GATE, G2, G4, P3RD, P4HDR and P4LVL):
  6 rows / 233 B ASCII+LF at `8e85786`, sha256
  `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`:
  `sps 11 0a 09 00 00 00 02 af ff 98 30 21`, `fhdr 6 10 d9 00 00 00 40`,
  and 4 rows `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0` (f = 0..3).
  The rps rows are a pure oracle from the pinned reference RPS table (named
  fallback: `static av1_generate_rps_info` not extracted as compiled SVT);
  the sps/fhdr rows come from `svtd_p4_write_sps` + the `wb` bits probe.
  Replayed by `src/l6_pipeline/tests/test_p4_6_rps.cpp` (80 asserts), l8
  `test_p4_1_header_config.cpp:1013`/`:1058`, l19
  `test_forced_inter_driver.cpp:712`, and `tools/cli/tests/test_cli.cpp`
  (C ABI session + 4-frame y4m). P4-6 F0 adds the F0 artifact
  `structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw` 24,576 B; the
  full P4-6 F0 subsection is below.
- P4-6 F1 low-delay P oracle (`golden_p4rps_f1`; target added by P4-6 F1
  `4c8d63b`; separate from the main GATE, G2, G4, P3RD, P4HDR, P4LVL and
  P4RPS): 11 rows / 435 B ASCII+LF at `4c8d63b`, sha256
  `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db`:
  `sps`, `khdr_f0` (F0 frame-0 key header), `khdr` (F1 BACKWARD keyframe),
  `ihdr_a` (artifact A inter header), 4 `rps` rows (refresh 0xFF keyframe,
  then 0x02/0x04/0x01 with primary_ref 0 / BACKWARD / LAST slots 0,1,2), and
  `ihdr 1/2/3` (11-byte P headers). Replayed by
  `src/l6_pipeline/tests/test_p4_6_f1_rps.cpp` (117 asserts),
  `src/l8_bitstream/tests/test_p4_1_header_config.cpp:1110` (F1 headers),
  `src/l19_encoder/tests/test_p4_6_f1_artifact.cpp` and the CLI F1 tests.
  P4-6 F1 adds `structural_f1_4frame.obu` 267 B + `f1_4frame_recon.raw`
  24,576 B; full P4-6 F1 subsection is below.
- P4-4 multi-tile oracle (`golden_p4tile`; target added by P4-4 `5649b5a`;
  separate from the main GATE, G2, G4, P3RD, P4HDR, P4LVL, P4RPS and
  P4RPS_F1): 8 rows / 9,934 B ASCII+LF at `5649b5a`, sha256
  `387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331`:
  complete TD + SPS + OBU_FRAME streams for synthetic uniform-tile cells
  (`tiles_128x128_2x1_q100` 31 B, `tiles_128x128_2x1_big_q100` 329 B,
  `tiles_128x128_1x2_q100` 329 B, `tiles_192x128_2x1_q100` 332 B,
  `tiles_256x128_2x2_q100` 998 B, `tiles_256x128_2x2_small_q100` 53 B,
  `tiles_256x128_2x1_q100` 582 B, `tiles_256x128_2x1_edge255_q100` 580 B):
  1-byte vs 2-byte tile size-1 prefix arms across the 255/256
  max-NON-LAST-size boundary, last-tile exclusion from that maximum,
  1x2 / 2x1 / 2x2 tile grids, and the 192x128 odd-SB grid (128 + 64 px
  columns). Independent spec-order walk
  `tools/golden_gen/composition.c:8693`/`:8794`/`:8842` (`svtd_p4tile_*`) +
  `tools/golden_gen/main_p4tile.c` (21 lines / 20 nb); replayed by
  `src/l8_bitstream/tests/test_p4_4_tiles.cpp:154` (with the validate/override
  cases, 3 cases / 3,343 assertions). P4-4 adds
  `structural_keyframe_128x128_tiles2.obu` 4,278 B +
  `keyframe_128x128_tiles2_recon.raw` 24,576 B and
  `structural_keyframe_256x128_tiles4.obu` 8,643 B +
  `keyframe_256x128_tiles4_recon.raw` 49,152 B; full P4-4 subsection is
- P4-9 lossless oracle (`golden_p4lossless`; target added by P4-9 `7f88cd6`,
  fixup `e0c4edc`; separate from the main GATE, G2, G4, P3RD, P4HDR, P4LVL,
  P4RPS, P4RPS_F1 and P4TILE): 14 rows / 2,428 B ASCII+LF at `e0c4edc`, sha256
  `9338ef8dab6b7b74223b0618a1a53c6a209129880a4cad41226c900c76d22e11`:
  6 coded_lossless q0 header cells (`ll_hdr_64x64_420_q0` 20 B,
  `ll_hdr_64x64_mono_q0` 19 B, `ll_hdr_128x128_420_q0` 23 B,
  `ll_hdr_128x128_mono_q0` 20 B, `ll_hdr_176x144_420_q0` 22 B,
  `ll_hdr_128x128_sr12_q0` 21 B; complete TD + SPS OBU + OBU_FRAME streams
  replayed through the P4-1 header writer) + 8 independent WHT rows
  (`wht4x4_0..7`: 16 src + 16 pred + 16 levels + 1 eob + 16 recon ints each;
  _0 eob 0 / _1 eob 1 iwht4x4_1 arm / _2.._7 eob 16; recon == src) from
  `svtd_p4lossless_drive` (`composition.c:9038`; WHT helpers `:8902`
  `ll_fwht4x4`, `:8954` `ll_iwht4x4_16`, `:9000` `ll_iwht4x4_1`) +
  `main_p4lossless.c` (16 lines / 15 nb); replayed by
  `src/l8_bitstream/tests/test_p4_9_lossless.cpp` (2 cases / 156 assertions;
  header rows) and `src/l6_pipeline/tests/test_p4_9_lossless.cpp` (3 cases /
  430 assertions; WHT rows). FIXUP: the committed generator at `7f88cd6` was
  UB/nondeterministic (both WHT eob loops read uninitialized `lv[scan[q]]`);
  `e0c4edc` fixes the two loops (+3/-4) and makes the committed expected file
  reproducible; see the P4-9 subsection and fixup note below.
  below.
- P4 guards at `4ccbca6` (Lead-verified at the P4-11 commit; the P4 docs pass
  re-measured `golden_p4hdr` live and re-ran the `cli`, `l7_entropy` and
  `l8_bitstream` test exes): five golden oracles diff 0 - main GATE 442/442
  lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 12 rows / 1,155 B sha256
  `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`.
  21 `.obu` + 10 recon raws byte-identical (no artifact moved in P4-1/P4-8/
  P4-11). ctest 21/21 passed, 0 failed, 379.86 s at `4ccbca6` (P4-11
  message; P4-8 21/21 @ 379.94 s; P4-1 20/20 @ 377.67 s).
- P4-2/P4-3 guards at `4d79008` (Lead-verified at the P4-3 commit: six golden
  oracles diff 0, ctest `-R cli|l7_entropy|l8_bitstream` 3/3 and the matrix
  re-run PASS 37; this docs pass re-ran `golden_p4hdr` live -> 1,261 B / 13
  rows / same sha256 / diff 0, `golden_p4lvl` live -> 2,462 B / 52 rows /
  same sha256 / diff 0, `l7_entropy` live -> 108/108 / 98,240 (P4-2 filter
  3/3 / 539), `l8_bitstream` live -> 51/51 / 7,774 (P4-2 filter 2/2 / 47;
  P4-1 filter 6/6 / 481), and re-hashed the committed blobs; the
  `l6_pipeline` full run, `cli` run, full ctest, decode gates and the matrix
  are commit-message/Lead measured, not re-run at this docs pass):
  six golden oracles diff 0 - main GATE 442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 rows / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 rows / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  27 `.obu` + 15 recon raws clean (the 21 `.obu` + 10 raws from `4ccbca6`
  byte-identical; P4-2 adds `structural_keyframe_sps720p.obu` 169 B; P4-3
  adds 5 `.obu` + 5 raws). ctest 21/21 passed, 0 failed, 385.02 s at
  `4d79008` (P4-2 21/21 @ 386.87 s; P4-11 21/21 @ 379.86 s); matrix
  `PASS 37 FAIL 0 SKIP 0` (A 21, B 13, C 3) at `4d79008` (P4-2 32: A 21,
  B 8, C 3). P4-2 + P4-3 non-test src added 714 nb (302 + 412; cumulative
  P4 2,246 nb).
- P4-3 tail guards at `fbd3866` (P4-3 tail commit, 2026-12-18 06:15:07 -0500;
  Lead-verified at the commit: six golden oracles diff 0, 29 `.obu` + 17
  raws clean, ctest `-R cli|l7_entropy|l8_bitstream` 3/3, matrix re-run PASS
  39; this docs pass re-ran the l6/l7/l8/cli/l19 test exes live - counts
  below match the commit message exactly - and re-hashed the committed
  blobs; full ctest, the matrix and the 28 decode gates are
  commit-message/Lead measured, not re-run at this docs pass): six golden
  oracles unchanged and diff 0 - main GATE 442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 rows / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 rows / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  29 `.obu` + 17 recon raws at `fbd3866` (27 old `.obu` + 15 old raws
  byte-identical; P4-3 tail adds `structural_keyframe_176x144.obu` 7,315 B
  sha256 `193CE232...7145522C` + `keyframe_176x144_recon.raw` 38,016 B sha256
  `7B8A7EAD...79FDD090`, and `structural_keyframe_1280x720.obu` 241,216 B
  sha256 `50668072...9FCE6377` + `keyframe_1280x720_recon.raw` 1,382,400 B
  sha256 `456EBF84...F8EC4A88`). ctest 21/21 passed, 0 failed, 377.44 s at
  `fbd3866`; matrix `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; new B-14
  `artifact_grid_176x144`, B-15 `artifact_grid_1280x720`). P4-3 tail
  non-test src added 587 nb (l6 494 = h 28 + cpp 466; l7 71 = h 28 + cpp 43;
  l20 13; cli 9; -256 superseded; cumulative P4 2,833 nb). Tests: l6
  pipeline 432/432 / 571,836 (P4-3 subset 7/4,590); cli 10/10 / 281,462;
  l7 108/108 / 98,240; l8 51/51 / 7,774; l19 28/28 / 84,029.
- P4-3b guards at `03c417d` (slice 1 `c1d6ca4` 06:29:29 -0500 + slice 2
  `03c417d` 06:57:22 -0500; Lead-verified at `03c417d`: six golden oracles
  diff 0, 29 `.obu` + 17 raws clean with B 209 B sha `54E66FE7...A9ACB26` +
  raw `30ABD04D...561DD7`, ctest `-R cli|l7_entropy|l8_bitstream|l19_encoder`
  4/4, `-InterSearch2 64` exit 0 CONTENT 1:1, matrix re-run PASS 39; this
  docs pass re-ran the l6/l7/l8/cli exes live and the `-InterSearch2 64`
  decode gate live - their counts match the `03c417d` message exactly - and
  re-hashed the committed blobs; full ctest, the matrix, the 28 decode gates
  and the six golden binaries are commit-message/Lead measured, not re-run at
  this docs pass): six golden oracles unchanged and diff 0 - main GATE
  442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 rows / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 rows / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  29 `.obu` + 17 recon raws at `03c417d` (same counts as `fbd3866`; B
  re-baselined in place): `structural_inter_search64_g32.obu` 236 -> 209 B
  sha256 `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26`
  and `inter_search64_g32_recon.raw` 6,144 B sha256
  `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7`;
  `git diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = exactly
  those 2 modified binaries, so 28 other `.obu` + 16 other raws, the 9
  keyframe `.obu` and the forced `structural_inter_64*` streams are
  byte-identical. ctest 21/21 passed, 0 failed, 376.93 s at `03c417d`
  (381.04 s at `c1d6ca4`); matrix `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3;
  A-13 209); script 382 / 365 / 24,050 B sha
  `6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`
  (unchanged); doc 68 / 58 / 13,961 B sha
  `80BEAAD5EC4A204264F8E36964EC4B892DDB6CC7AF6CA6E16729ACD5FE66B75D` (was
  `DE086373...85CBE7` at `fbd3866`; only row A-13 `:26` changed 236 -> 209,
  same byte size). P4-3b non-test src added 293 + 317 = 610 nb; -41 deleted
  in slice 2 (net +569; cumulative P4 2,833 + 610 = 3,443 nb added). Tests:
  l7 110/110 / 108,250 (was 108/98,240; +2 / +10,010); l19 28/28 / 83,975
  (was 28 / 84,029; -54); l6 432/432 / 571,836 (unchanged); l8 51/51 / 7,774
  (unchanged; the P4-1 oracle change adds no CHECK/REQUIRE); cli 10/10 /
  281,462 (unchanged). dtrace2..9 unmoved.
- P4-3b slice 3 guards at `68a919d` (2026-12-18 07:11:08 -0500; Lead-verified
  at the commit: six golden oracles diff 0, 29 `.obu` + 17 raws clean with
  D/D2/E/E2/F1/F2 at the new sizes/shas, `-InterSearchO/W/G/G2/F/II 64` all
  exit 0 CONTENT 1:1, matrix re-run PASS 39, ctest `-R
  cli|l7_entropy|l8_bitstream|l19_encoder` 4/4; this docs pass re-hashed the
  committed blobs and re-ran the six `-InterSearchO/W/G/G2/F/II 64` decode
  gates live (all exit 0 CONTENT 1:1, libaom == libdav1d), while
  l6/l7/l8/cli/full ctest and the matrix are commit-message/Lead measured
  and the six golden binaries are re-hashed only): six golden oracles
  unchanged and diff 0 (full shas as in
  the `03c417d` guard bullet above); 29 `.obu` + 17 raws at `68a919d` (same
  counts; D..F2 re-baselined in place): `structural_inter_search64_obmc.obu`
  272 -> 225 B sha `477738F3...87CF74B`; `..._warped.obu` 301 -> 261 B sha
  `DE381FFA...AFE8BF`; `..._gm.obu` 1,630 -> 962 B sha `05F29FE3...061129`;
  `..._gm_rot.obu` 1,724 -> 1,165 B sha `93282BCB...0D50B2`;
  `..._ifs.obu` 234 -> 209 B sha `4221EFCC...A76CA`; `..._interintra.obu`
  323 -> 307 B sha `DCE37900...2ECFFE`; recon raws changed at F1 for all six
  (obmc `82354F1D...` -> `AC5561A2...`; warped `11229C2F...` ->
  `FCCACEE3...`; gm `0062BD88...` -> `6B672D56...`; gm_rot `53435F4E...` ->
  `6CD67F52...`; ifs `BD54CF5B...` -> `C561C2ED...`; interintra
  `4B27786B...` -> `8AC78D68...`; F0 of E/E2 unchanged). `git diff 03c417d
  68a919d -- src/l8_bitstream/tests/goldens` = those 12 binaries only, so 23
  other `.obu` + 11 other raws, 9 keyframes, forced `structural_inter_64*`
  and A/B/C/C2/grid artifacts are byte-identical; dtrace2..9 unmoved (E
  oracle pins fullCost 399,226,140 and 655,998,313 / 492,854,633 /
  353,333,054 still pass). ctest 21/21 passed, 0 failed, 379.31 s at
  `68a919d` (376.93 s at `03c417d`); matrix `PASS 39 FAIL 0 SKIP 0` (A 21,
  B 15, C 3; A-16..A-21 225/261/962/1165/209/307); script unchanged 382 /
  365 / 24,050 B sha `6F0832B6...874F2C`; matrix doc 68 / 58 / 13,960 B sha
  `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274` (was
  13,961 B / `80BEAAD5...66B75D`; rows A-16..A-21 and B-05/B-06 only; 1 byte
  smaller because "1630" -> "962"). l19 28/28 / 82,620 (was 28 / 83,975;
  -1,355 = D -47, D2 -40, E -668, E2 -559, F1 -25, F2 -16); l6 432/432 /
  571,836, l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 / 281,462 all
  unchanged. P4-3b slice 3 non-test src added 35 nb (forced_inter_driver.cpp;
  -6 deleted, net +29); cumulative P4 3,443 + 35 = 3,478 nb added. M1 (D
  `hp.txModeSelect = 0`): header byte 178 0x02 -> 0x00; D artifact test
  `CHECK( 0 == 2 )` at `test_p2_13_obmc_artifact.cpp:116` (1 failed / 6,414);
  mutated stream decodes but F1 differs 2,422/6,144. Next: A + C/C2
  single-leaf carried slice (in flight) -> MD-predictor slice -> P4-4...
- P4-3b slice 4 guards at `63f6f4f` (2026-12-18 07:27:00 -0500; Lead-verified
  at the commit: six goldens diff 0 with rdo now 672,983 B / 6,615 lines sha
  `CC0AE101...FB57E6`, 29 `.obu` + 17 raws clean with A 194 B / C 211 B /
  C2 212 B and the three new raws, `-InterSearch 64` / `-InterSearchC 64` /
  `-InterSearchM 64` / `-InterSearch2 64` exit 0 CONTENT 1:1, matrix re-run
  PASS 39, ctest `-R cli|l7_entropy|l8_bitstream|l19_encoder` 4/4; this docs
  pass re-hashed the committed blobs and ran the four decode gates live -
  all exit 0 CONTENT 1:1, libaom == libdav1d - while full ctest/matrix/l19
  and golden_rdo are commit-message/Lead measured): six golden oracles diff
  0 - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` (was
  672,981 B / `53897685...3FDF0F`; rows 6518/6551); p2search 665 / 60,034 B
  sha `1873FD26...025959`; p3rd 1,154 / 118,071 B sha `E8D2572B...C510DA`;
  p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`; p4lvl 52 / 2,462 B sha
  `5C281624...63A75E15`. 29 `.obu` + 17 raws at `63f6f4f` (same counts): A
  `structural_inter_search64.obu` 201 -> 194 B sha `32FA4A99...A15D7E8`; C
  `structural_inter_search64_compound.obu` 218 -> 211 B sha
  `9C2EE299...BE7859E`; C2 `structural_inter_search64_masked.obu` 219 ->
  212 B sha `9A80DB6A...6FEC39C2`; raws `inter_search64_recon.raw` (A and C
  F1) `B3291E2A...644BBABF` -> `B3101849...B8A3D70E`;
  `inter_search64_compound_recon.raw` (C F2) `F1B7E76B...F64E1D54` ->
  `B63A201D...6D225766`; `inter_search64_masked_recon.raw` (C2 F2)
  `1F0D56A4...4A3276A0` -> `A663B7F4...34D5AC8`; 26 other `.obu` + 14 other
  raws, 9 keyframes and forced `structural_inter_64*` byte-identical (`git
  diff 68a919d 63f6f4f -- src/l8_bitstream/tests/goldens` = those 6 binaries
  only); dtrace2..9 unmoved. Matrix doc 68 / 58 / 13,960 B sha
  `377D4ED32E3542F0EF02A148FE563334966D6B6846FF98F5D812C5A96BDDBDE4` (rows
  A-12 `:25` 194, A-14 `:27` 211, A-15 `:28` 212; was `412BD12C...D9F274`);
  script unchanged; matrix `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3).
  `golden_rdo` reproduces expected_rdo byte-identically (commit message/Lead;
  not re-run at this docs pass). l19 28/28 / 82,592 (was 82,620 at `68a919d`;
  -28 = A -14, C -7, C2 -7; T - worktree l19 exe may be rebuilt for in-flight
  P4-3c); l6 432/432 / 571,836, l7 110/110 / 108,250, l8 51/51 / 7,774, cli
  10/10 / 281,462 unchanged; ctest 21/21 @ 382.52 s (T; 379.31 s at `68a919d`).
  M1 (A driver `tx_mode_select=0`): header byte 178 0x02 -> 0x00, 194 B TU
  unchanged, `CHECK( 0 == 2 )` at `test_forced_inter_driver.cpp:268` and
  `CHECK( 2 == 0 )` at `:395` (2 failed / 6,574); mutated stream decodes
  12,288 B but F1 differs 4,446/6,144. Non-test src +187 added / -51 deleted
  nb; cumulative P4 3,665 nb. Next: A + C/C2 completed here - remaining
  P4-3b = MD-predictor parity (task-69 / P4-3c, in flight), txDepth-2
  chains, rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/P4-10/P4-12.
- P4-3c guards at `6f7fde0` (2026-12-18; Lead-verified at the commit: six
  goldens diff 0 with rdo now 6,615 / 672,983 B sha
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`; 29
  `.obu` + 17 raws clean and byte-identical to `63f6f4f`; ten decode gates
  `-InterSearch/-InterSearchC/-InterSearchM/-InterSearch2/-InterSearchO/
  -InterSearchW/-InterSearchG/-InterSearchG2/-InterSearchF/-InterSearchII
  64` exit 0 CONTENT 1:1; matrix re-run PASS 39, doc byte-identical; commit
  message/Lead measured full ctest 21/21 @ 378.57 s, l19 28/28 / 82,607, l6
  432/432 / 571,836; this docs pass re-hashed the blobs and ran four
  `-InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64` gates live,
  all exit 0 CONTENT 1:1, libaom == libdav1d; golden_rdo, full ctest, matrix
  and l19 were not re-run from a `6f7fde0` build): six golden oracles diff 0
  - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` (was
  `CC0AE101...FB57E6`); p2search 665 / 60,034 B sha `1873FD26...025959`;
  p3rd 1,154 / 118,071 B sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha
  `1AC9FC80...0C677A`; p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. All 29
  `.obu` + 17 raws at `6f7fde0` are byte-identical to `63f6f4f` (A 194 B /
  C 211 B / C2 212 B; nine keyframes + forced `structural_inter_64*`
  untouched; C/C2 frame-2 sources unchanged; `git diff 63f6f4f 6f7fde0 --
  src/l8_bitstream/tests/goldens` empty). dtrace2..8 unchanged; dtrace9
  Section 19: 21 rows changed, net 0 lines (row 6,587 case 0 A: Y
  `33a7bc95...` -> `0e64a5af...`, fullDist 722,080 -> 680,224, fullCost
  96,060,958 -> 90,703,390, candidate fullCosts 396,358,941 -> 366,837,406
  and 96,060,958 -> 90,703,390; plus 20 recon-hash rows: B leaf1 Y/U, B
  leaf3 Y, D 6-8, D2 9/10/12, E 13-16, E2 17-20, F1 22/24, F2 26/28); all
  29 dtrace9 recon digests (Y/U/V) now independently equal the committed
  decode-side raw region hashes (A, B, D, D2, E, E2, F1, F2; C/C2 frame 1
  shared TX_64X64 leaf; C/C2 F2 skip leaves pred). Matrix doc 68 / 58 /
  13,960 B sha `377D4ED3...DBDE4` unchanged; script unchanged; matrix
  `PASS 39 FAIL 0 SKIP 0`. l19 28/28 / 82,607 (was 28 / 82,592: +12 B
  oracle + 3 A oracle asserts; same 28 cases); l6 432/432 / 571,836,
  l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 / 281,462 unchanged;
  ctest 21/21 @ 378.57 s (T; 382.52 s at `63f6f4f`). Non-test src +49 added
  / -1 deleted nb (md_core.cpp; net +48); tests +67 added / -2 deleted nb
  (test_forced_inter_driver.cpp); `main_rdo.c` 21 changed lines (net 0);
  expected_rdo 21 changed lines/sha; cumulative P4 non-test src added
  3,665 + 49 = 3,714 nb. Mutation kills: M1 drop depth recon copy -> B
  lumaDiff `CHECK(555==0)` li3; M2 drop skip reset -> B
  `CHECK(192==0)`/`uDiff CHECK(192==0)` li1; M3 drop 64x64 expansion -> A
  lumaDiff `CHECK(1610==0)` and chosenCost `CHECK(96060958 == 90703390)`.
  Next: P4-6 F0 4-frame all-intra session loop + slot table + RPS header +
  multi-frame stream/CLI (in flight; task-72) -> F1 low-delay P -> P4-4
  multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 ->
  P6 -> P7.
- P4-6 F0 guards at `8e85786` (2026-12-18; Lead-verified at the commit:
  seven goldens diff 0 with the new `golden_p4rps` 6 rows / 233 B sha
  `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf` and
  primitives/rdo/p2search/p3rd/p4hdr/p4lvl unchanged; 30 `.obu` + 18 raws
  clean (all 29 prior `.obu` + 17 prior raws byte-identical;
  `expected_primitives.txt` untouched); new `structural_f0_4frame.obu`
  658 B sha `ad6a430a...668915` + `f0_4frame_recon.raw` 24,576 B sha
  `e80e4642...ea3a39`; `-F0AllIntra 64` exit 0, 12/12 planes CONTENT 1:1,
  libdav1d 4 frames = 24,576 B; matrix re-run PASS 42 FAIL 0 SKIP 0, matrix
  doc not dirty after re-run; commit-message measured full ctest 21/21 @
  379.07 s, l6 433/433 / 571,916, l8 53/53 / 7,823, l19 29/29 / 107,953,
  cli 12/12 / 307,431; this docs pass re-hashed the blobs, re-ran
  `-F0AllIntra 64` live (exit 0 CONTENT 1:1, libaom == libdav1d) and
  compared the 29+17 prior artifacts vs `6f7fde0`; full ctest/matrix/l6/l8/
  l19/cli/golden generators were not re-run from an `8e85786` build):
  `golden_p4rps` 233 B / 6 rows sha
  `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`
  (`sps 11` bytes `0a 09 00 00 00 02 af ff 98 30 21`; `fhdr 6` bytes
  `10 d9 00 00 00 40`; 4 `rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0`
  rows); other six goldens diff 0 - GATE 442 / 920,805 B sha
  `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `a1d5f09b...acd94885`; p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B;
  p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B. Artifacts: 30 `.obu` + 18 raws at
  `8e85786` (new `structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw`
  24,576 B; TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3 165/143;
  all 29 prior `.obu` + 17 prior raws byte-identical;
  `git diff 6f7fde0 8e85786 -- src/l8_bitstream/tests/goldens` = the two new
  binaries only). Matrix doc 68 -> 72 lines, 13,960 -> 15,845 B, sha
  `377D4ED3...DBDE4` -> `0D8EFDFC...` (+18/-14 lines: row A-22 `:35`, new
  B-04 `:44` and B-05 `:45`, old B-04..B-15 renumbered B-06..B-17; A-22
  658 B 4 frames, B-04 658 B 4 frames artifact-identical, B-05 IVF 738 B 4
  frames); matrix PASS 42 FAIL 0 SKIP 0 (A 22, B 17, C 3); script 460 / 440
  / 28,598 B, verify_decode4 1,238 / 1,189 / 61,490 B. l6 433/433 / 571,916
  (+80), l8 53/53 / 7,823 (+2 cases/+49), l19 29/29 / 107,953 (+1/+25,346),
  cli 12/12 / 307,431 (+2/+25,969); l7 110/110 / 108,250 unchanged; ctest
  21/21 @ 379.07 s (T). NB: non-test src +407 added nb (pd_driver.h 20,
  pd_driver.cpp 25, stream_writer.h 8, .cpp 23, forced_inter_driver.h 19,
  .cpp 116, av1_gpu_enc.cpp 162, av1_gpu_enc.h 34; deleted -80/-16 on the API
  files); tools/cli +69 nb; tests +473 added nb (4 files); generator +63 nb
  + 6 rows; tools +146 nb (verify_decode4 66, conformance_matrix 80); CMake
  +4; matrix doc +18/-14; cumulative P4 non-test src 3,714 + 407 = 4,121 nb
  (CLI tool +69 more). Next: F1 low-delay P (in flight; task-74) -> P4-4
  multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 ->
  P6 -> P7.
- P4-6 F1 guards at `4c8d63b` (2026-12-18; Lead-verified at the commit: EIGHT
  goldens diff 0 with new `golden_p4rps_f1` 11 rows / 435 B sha
  `624b924b...f5db` and primitives/rdo/p2search/p3rd/p4hdr/p4lvl/p4rps
  unchanged; 31 `.obu` + 19 raws clean, all 30 prior `.obu` + 18 prior raws
  byte-identical, `git diff 8e85786 4c8d63b -- src/l8_bitstream/tests/goldens`
  = ONLY `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` +
  `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`; `-F1LowDelay 64`
  exit 0, libdav1d 4 frames = 24,576 B 13 CONTENT 1:1 checks, libaom same 0
  differing; matrix re-run PASS 45 FAIL 0 SKIP 0, matrix doc clean after
  re-run; commit-message measured full ctest 21/21 @ 381.63 s (author's clean run; Lead full run 382.57 s), l6 434/434 /
  571,999, l7 111/111 / 108,338, l8 54/54 / 7,947, l19 30/30 / 145,210, cli
  15/15 / 357,214; this docs pass re-hashed the blobs, re-ran `-F1LowDelay
  64` live (exit 0 CONTENT 1:1, libaom == libdav1d), compared the 30+18 prior
  artifacts vs `8e85786`, and re-read expected_p4rps_f1; full ctest/matrix/
  l6/l7/l8/l19/cli/golden generators were not re-run from a `4c8d63b`
  build): `golden_p4rps_f1` 11 rows / 435 B sha
  `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db` (rows:
  `sps 11 0a 09 00 00 00 02 af ff 98 30 21`; `khdr_f0 6 10 d9 00 00 00 40`;
  `khdr 6 10 59 00 00 00 40`; `ihdr_a 11 30 e0 20 00 00 43 64 00 00 02 80`;
  `rps 0 0 0 255 1 0 0 1 0 0 7 1 0 0 0 0 0 0 0`; `rps 1 1 1 2 1 1 0 1 0 0 0
  1 0 0 0 0 0 0 0`; `ihdr 1 11 30 00 40 00 00 41 64 00 00 02 80`; `rps 2 1 1
  4 1 1 0 1 0 0 0 1 1 1 1 1 1 1 1`; `ihdr 2 11 30 00 84 92 49 41 64 00 00
  02 80`; `rps 3 1 1 1 1 1 0 1 0 0 0 1 2 2 2 2 2 2 2`; `ihdr 3 11 30 00 29 24
  92 41 64 00 00 02 80`). Other seven goldens diff 0: GATE 442 / 920,805 B
  sha `8F022E82...`; rdo 6,615 / 672,983 B sha `a1d5f09b...`; p2search
  665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl 52 /
  2,462 B; p4rps 6 / 233 B sha `d553e50c...`. Artifacts: 31 `.obu` + 19 raws
  at `4c8d63b` (new `structural_f1_4frame.obu` 267 B sha
  `14fe323b...162d95` + `f1_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
  `6cd601ce...471a70`; TU sizes 165/29/48/25; all 30 prior `.obu` + 18 prior
  raws byte-identical). Matrix doc 72 -> 76 lines, 15,845 -> 18,054 B, sha
  `0D8EFDFC...` -> `BEE90BDB...` (+18/-14 lines: A-23 `:36`; B-06 `:47` and
  B-07 `:48` F1 CLI obu/ivf; old B-06..B-17 -> B-08..B-19); matrix PASS 45
  (A 23 / B 19 / C 3); script 497 / 475 / 31,685 B; verify_decode4 1,309 /
  1,257 / 65,055 B. l6 434/434 / 571,999 (+1/+83); l7 111/111 / 108,338
  (+1/+88); l8 54/54 / 7,947 (+1/+124); l19 30/30 / 145,210 (+1/+37,257);
  cli 15/15 / 357,214 (+3/+49,783); ctest 21/21 @ 381.63 s (T). NB: non-test
  src +767 added nb (pd_driver.h 15, pd_driver.cpp 10, inter_emission.h 14,
  inter_emission.cpp 26, pipeline.h 2, pipeline.cpp 82, entropy.h 10,
  entropy.cpp 77, inter_symbols.h 7, inter_symbols.cpp 60, stream_writer.h
  14, stream_writer.cpp 10, forced_inter_driver.h 52, forced_inter_driver.cpp
  258, av1_gpu_enc.cpp 112, av1_gpu_enc.h 18; API/stream deletions -6/-7 etc);
  tools/cli +30 nb; tests +778 added nb; generator +202 nb + 11 rows; tools
  +109 (verify_decode4 69, conformance_matrix 40); CMake +6; matrix doc
  +18/-14; design +171 lines / +161 nb; cumulative P4 non-test src 4,121 +
  767 = 4,888 nb (CLI tool +30 more, 99 total). Next: P4-4 multi-tile (in
  flight; task-76) -> P4-7 RA -> P4-9 lossless -> P4-10 hbd -> P4-12 RC ->
  P5 -> P6 -> P7.
- P4-4 guards at `5649b5a` (2026-12-18; Lead-verified at the commit: NINE
  goldens diff 0 with new `golden_p4tile` 8 rows / 9,934 B sha
  `387accfb...f7a331` and primitives/rdo/p2search/p3rd/p4hdr/p4lvl/p4rps/
  p4rps_f1 unchanged; 33 `.obu` + 21 raws clean, all 31 prior `.obu` + 19
  prior raws byte-identical, `git diff 4c8d63b 5649b5a --
  src/l8_bitstream/tests/goldens` = ONLY
  `structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f...b3a2ce` +
  `keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46ef...b8b8c8f` +
  `structural_keyframe_256x128_tiles4.obu` 8,643 B sha `fde30fbb...c7a7ef` +
  `keyframe_256x128_tiles4_recon.raw` 49,152 B sha `85b9a83a...f17058`;
  `-Tiles2 64` and `-Tiles4 64` exit 0, 3 CONTENT 1:1 checks each
  ("TILES2 CONTENT 1:1: 128x128 2 tile columns (2 tiles) (Y, U, V) all
  byte-exact"; "TILES4 CONTENT 1:1: 256x128 2x2 tiles (4 tiles) (Y, U, V) all
  byte-exact"), libdav1d 24,576 / 49,152 B = 1 frame 0 differing, libaom same
  0 differing; matrix re-run PASS 52 FAIL 0 SKIP 0, matrix doc clean after
  re-run; commit-message measured full ctest 21/21 @ 382.70 s (author clean; Lead full run 381.10 s), l6 436/436 /
  880,405, l8 57/57 / 11,290, cli 17/17 / 539,150; this docs pass re-hashed
  the blobs, re-ran `-Tiles2 64` and `-Tiles4 64` live (both exit 0 CONTENT
  1:1, libaom == libdav1d), compared the 31+19 prior artifacts vs `4c8d63b`,
  and re-read expected_p4tile; full ctest/matrix/l6/l8/cli/golden generators
  were not re-run from a `5649b5a` build): `golden_p4tile` 8 rows / 9,934 B
  sha `387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331`
  (cells in the P4-4 subsection below). Other eight goldens diff 0: GATE 442
  / 920,805 B sha `8F022E82...`; rdo 6,615 / 672,983 B sha `a1d5f09b...`;
  p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl
  52 / 2,462 B; p4rps 6 / 233 B sha `d553e50c...`; p4rps_f1 11 / 435 B sha
  `624b924b...`. Artifacts: 33 `.obu` + 21 raws at `5649b5a` (new
  `structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f...b3a2ce`
  + `keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46ef...b8b8c8f`;
  new `structural_keyframe_256x128_tiles4.obu` 8,643 B sha
  `fde30fbb...c7a7ef` + `keyframe_256x128_tiles4_recon.raw` 49,152 B sha
  `85b9a83a...f17058`; all 31 prior `.obu` + 19 prior raws byte-identical).
  Matrix doc 76 -> 84 lines, 66 -> 74 nb, 18,054 -> 22,058 B, sha
  `BEE90BDB...` -> `356F6563...` (+10/-2 lines: A-24 `:37`, A-25 `:38`;
  B-20..B-24 appended `:63`..`:67`, B-01..B-19 unchanged); matrix PASS 52
  (A 25 / B 24 / ST 3); script 590 / 562 / 38,662 B; verify_decode4 1,404 /
  1,349 / 69,659 B. l6 436/436 / 880,405 (+2 cases/+308,406 asserts); l8
  57/57 / 11,290 (+3/+3,343); cli 17/17 / 539,150 (+2/+181,936); ctest 21/21
  @ 382.70 s (T; author clean; Lead full run 381.10 s). NB: non-test src +663 added nb (stream_writer.h 58,
  stream_writer.cpp 186, pipeline.h 36, pipeline.cpp 171, av1_gpu_enc.h 18,
  av1_gpu_enc.cpp 194) + CMake +5 + tools/cli 53 = 721; tests +731 added nb
  (l6 265, l8 227, test_cli 239); generator +251 nb (composition.c 223,
  main_p4tile.c 20, expected_p4tile.txt 8) + 8 rows; tools +186 (verify_decode4
  93, conformance_matrix 93); matrix doc +10/-2; design +215 lines / +202 nb;
  cumulative P4 non-test src 4,888 + 663 = 5,551 nb (CLI tool +53 more, 152
  total). Next: P4-9 lossless (in flight; task-78) -> P4-10 HBD -> P4-7 RA ->
  P4-12 RC -> P5 -> P6 -> P7. P4-9 keyframe lossless landed after this
  pass at `7f88cd6` + generator UB fixup `e0c4edc`; see the P4-9
  subsection and the P4 summary at `e0c4edc` below (new `golden_p4lossless`
  14 rows / 2,428 B, lossless64/128/F0 artifacts 601 / 9,884 / 3,134 B
  + raws 6,144 / 24,576 / 12,288 B, 36 `.obu` + 24 raws, matrix 61,
  ctest 378.26 s author / 382.29 s Lead at `7f88cd6`; P4-4 and the other
  nine goldens unchanged).

## P2 subpel-search, inter-rate, inter fast-cost, curvfit, model_rd and inter-decision goldens (P2-1..P2-16, 2026-12-17)

NOTE (current state at `e0c4edc`): the P2-10b/P2-12b/P2-12d and
P2-13a..P2-15b artifact records below (and the P4-11 "measured" matrix table)
quote the sizes/shas as landed at their own commits. Artifacts B, D, D2, E,
E2, F1, F2 were re-baselined at P4-3b slice 2 (`03c417d`) and slice 3
(`68a919d`), A, C, C2 at slice 4 (`63f6f4f`); all ten searched artifacts are
carried-state TX_MODE_SELECT streams and unchanged at P4-3c `6f7fde0`, P4-6
F0 `8e85786`, P4-6 F1 `4c8d63b`, P4-4 `5649b5a` and P4-9 `7f88cd6`/`e0c4edc`. F0 adds
`structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw` 24,576 B; F1 adds
`structural_f1_4frame.obu` 267 B + `f1_4frame_recon.raw` 24,576 B; P4-4 adds
`structural_keyframe_128x128_tiles2.obu` 4,278 B +
`keyframe_128x128_tiles2_recon.raw` 24,576 B and
`structural_keyframe_256x128_tiles4.obu` 8,643 B +
`keyframe_256x128_tiles4_recon.raw` 49,152 B; P4-9 adds `structural_keyframe_lossless_64.obu` 601 B + `keyframe_lossless_64_recon.raw` 6,144 B, `structural_keyframe_lossless_128.obu` 9,884 B + `keyframe_lossless_128_recon.raw` 24,576 B and `structural_f0_lossless_2frame.obu` 3,134 B + `f0_lossless_2frame_recon.raw` 12,288 B (totals 36 `.obu` + 24 raws, all 33 prior `.obu` + 21 prior raws byte-identical).
`expected_rdo.txt` was re-baselined at slice 4 to 672,983 B / 6,615 lines
(cmp 16/17, rows 6518/6551) and again at P4-3c to sha
`a1d5f09b...acd94885` (same 6,615 lines / 672,983 B; 21 dtrace9 rows,
including the old case-0 values 96,060,958 / 722,080 / `33a7bc95...`);
`golden_p4rps` is new at P4-6 F0 (6 rows / 233 B sha `d553e50c...`),
`golden_p4rps_f1` at P4-6 F1 (11 rows / 435 B sha `624b924b...`) and
`golden_p4tile` at P4-4 (8 rows / 9,934 B sha `387accfb...`) and `golden_p4lossless` at P4-9 (14 rows / 2,428 B sha `9338ef8d...`; fixup `e0c4edc` makes the WHT eob rows deterministic).
Current sizes/shas and the full old->new ledgers are in the P4-3b slice
2/3/4, P4-3c, P4-6 F0, P4-6 F1, P4-4 and P4-9 subsections below (and
`docs/provenance.md` items 46/47/48/49/50/51/52/53); the old values here and in
the P3/P4 histories stay as history.

- G4c/G4d `golden_p2search` (`extract_p2search.ps1`, `p2search_shims.h`,
  `main_p2search.c` includes `svt_p2search_gen.c`, output diffed against
  `expected_p2search.txt`; target added by P2-1 `4b15189`; separate from
  the main GATE). The oracle is the COMPILED SVT bodies, replayed by l5
  `test_p2search_golden.cpp` and l6 `test_md_subpel_tree.cpp` (P2-3
  `bbf1b00`).
  - Shims: `p2search_shims.h` carries the minimal verbatim-field
    `MacroBlockD` / `Av1Common` / `ModeDecisionContext` / `IntraBcContext`
    windows and the four reference LUTs above. The deterministic variance
    shims `svtd_vf` / `svtd_svf` / `svtd_ovf` / `svtd_osvf` and the
    injected `svt_aom_upsampled_pred` bridge live in `main_p2search.c` and
    are mirrored by both replay tests: the golden pins tree arithmetic,
    not the l12 upsampled predictor. Every row carries all scalar inputs.
  - Row families (16, 665 rows / 60,034 B ASCII+LF at P2-3; unchanged at
    P2-4): g4c_uppred 42, g4c_upsetup 60, g4c_cbf 32, g4c_cb 24, g4c_flc
    17, g4c_slc2 16, g4c_flcf 18, g4c_slcf 20, g4c_tlcf 11 (240 helper
    rows total), g4c_treep 113, g4c_tree 106 (219 tree rows; all 22 block
    sizes + config sweeps: allow_hp, forced_stop 0..3, iters 0..3,
    pred_variance_th, abs_th_mult, round_dev_th 0..100000, skip_diag 0..4,
    bias_fp, cost types ENTROPY/L1/OPT/NONE, ictx fp_me_dist / mvp-skip /
    PME arms, matched-ref scenario), g4c_mdc 16 (the `md_subpel_search`
    derivation + pruned tree), g4d_step 12, g4d_obmcpref 36, g4d_obmcsetup
    48, g4d_obmc 94 (all 22 sizes + allow_hp / forced_stop 0..3 / iters
    1..3 / is_second / approx_inter_rate lp 0-1 /
    use_accurate_subpel_search 0-2 / tight-limits / set_subpel clamp).
  - Determinism and growth: two consecutive generator runs were
    byte-identical (raw stdout 60,699 B at P2-3, CR-stripped to LF for
    `expected_p2search.txt`); P2-1's first emit was 615 rows / 53,775 B,
    and P2-3 appended +50 tree rows (treep 88 -> 113, tree 81 -> 106) to
    665 rows / 60,034 B. P2-3 also fixed the 128-wide src-fixture OOB with
    a 256-wide `svtd_src_big` plane and added the skip_diag 0..4 sweep.
    P2-2 replayed all 240 helper rows and P2-4 all 190 g4d rows on first
    build.
- G2 `golden_rdo` P2-6 update (`87ab7cf`). The serialized G2 generator
  event: the four inter CONFIG forks in `rdo_shims.h` (`CONFIG_ENABLE_OBMC`,
  `_INTER_COMPOUND`, `_INTER_INTRA`, `_WARP`) flip 0 -> 1 to the pinned
  non-RTC defaults (EbConfigMacros.h:167/:187/:191/:226);
  `extract_rdo.ps1` adds `get_interinter_wedge_bits`
  (md_rate_estimation.c:24-27) -> +6 lines in `svt_rdo_gen.c`; the shim
  FRAME_CONTEXT gains the 20 inter CDF families (appended LCG draws at the
  END of `fill_fc_lcg`, so pre-P2-6 fixtures are unchanged) and a
  `svt_aom_get_wedge_params_bits` bits-column shim (inter_prediction.c:
  2001-2024; 4 for the nine wedge sizes, else 0); `main_rdo.c` adds
  `emit_estimate_syntax_rate_inter` (4 is_i_slice=false cases at the end
  of main(), sr_inter_* tags: init + 29 shared spans + 20 inter spans = 50
  rows per case).
  - `expected_rdo.txt` guard (measured old vs new): 371,537 -> 579,777 B
    (+208,240 B), 5,111 -> 5,311 lines (+200 = 4 cases x 50 rows); the
    first 371,537 bytes compare equal, so all 5,111 pre-P2-6 lines are
    byte-identical and the old 4 golden rows replay unchanged; two runs
    byte-identical to the committed file.
  - Four exempt cells in the is_i_slice=false rows are reference
    layout-UB landings vs the port's struct order, pinned divergent by a
    dedicated test: sr_inter_swi[0], sr_inter_mm[0], sr_inter_fi[0],
    sr_inter_ib[0] (the reference's row terminators land on different
    struct fields; see `src/l16_rdo/rate_est.h` `onePastGuard` and
    `test_rdo_golden.cpp` "golden sr_inter exempt cells"). Every other
    cell is strict, including sr_inter_ii_m[0][0] and sr_inter_cm[0][0].
- G2 `golden_rdo` P2-7a/P2-7b update (`44f9823`, `5b0cf6a`). The serialized
  G2 events append after Section 9 so the pre-P2-7 golden prefix stayed
  byte-identical:
  - P2-7a (`44f9823`): `rdo_shims.h` gains the reference-named P2-7 carrier
    shims (`BlockModeInfo`/`MbModeInfo`/`MacroBlockD`, `ModeDecisionContext`,
    `ModeDecisionCandidate`/`Buffer`, `BlockGeom`/`BlkStruct`,
    `SeqHeader`/`OrderHintInfo`/`FrameHeader`, the `Mv` union/CandidateMv,
    `RefList`, `RDCOST`/`MV_COST_WEIGHT`, `IfsLevel`, the P2-7 enums and
    macros); `extract_rdo.ps1` adds 8 source-file map entries and 52 verbatim
    blocks (26 `entropy_coding.c` context getters + 26 supporting
    predicate/plumbing blocks from `inter_prediction.{c,h}`,
    `block_structures.h`, `definitions.h`, `filter.h`, `common_utils.c`)
    appended to `svt_rdo_gen.c` (+1,435 lines). `main_rdo.c` Section 10
    `emit_inter_ctx` emits `ic_ctx` (361 rows = 1 no-edge + 18 above-only +
    18 left-only + 18 x 18 both-edges over the 18-state neighbor table, x 29
    context/count values) and `ic_cidx` (12 compound-index hint drives x 12
    context/count values). The extract includes `have_nearmv_in_inter_mode`
    (defined in P2-7a's `inter_ctx`; its 25-mode oracle test lands in
    P2-7b). NOTE: the P2-7a commit ALSO carries the P2-7b
    extraction scaffolding in `rdo_shims.h` / `extract_rdo.ps1` /
    `svt_rdo_gen.c` (18 `rd_cost.c`/`product_coding_loop.c`/etc. blocks; NO
    P2-7b rows and NO P2-7b port) so the shared
    generator files stayed append-only.
  - P2-7b (`5b0cf6a`): no new shim/extract edits (the scaffolding landed in
    P2-7a) and no `inter_ctx.{h,cpp}` change (only the `inter_cost` pair,
    the l16 CMakeLists, the tests, `main_rdo.c` Section 11 and the golden).
    `main_rdo.c`
    Section 11 `emit_inter_cost` emits four row
    families: `icf_cost` 99 rows (33 profiles x approx 0/1/2; full + light
    arms with all 50 scalar inputs echoed, the full cost/luma/chroma and
    light cost/luma, plus the two `estimate_ref_frames_num_bits` entries),
    `icf_reftype` 112 rows (7 single + 21 compound ref types x 4
    neighbor-state pairs), `icf_swrate` 240 rows (2 frame filters x dual 0/1
    x 3 ref pairs x 5 filter pairs x 4 neighbor-state pairs), `icf_comprate`
    320 rows (5 ref pairs x 8 compound variants x jnt 0/1 x 2 order hints x
    2 neighbor-state pairs). Tables = `fill_fc_lcg("RDO6")` ->
    `estimate_syntax_rate(is_i_slice=false)` -> `estimate_mv_rate(approx=0,
    hp=0, intrabc=0)`. The two P2-6 layout-UB cells the fast cost reads
    (`switchable_interp_fac_bitss[0][0]=777`, `motion_mode_fac_bits[0][0]=888`)
    and `skip_mode_fac_bits[2][1]=900000` are pinned on BOTH sides so the
    `skip_mode_rate >= luma_rate` arm is exercised. Lambdas/distortions are
    fixed per-row inputs (`lambda = 100000 + (ci*977)%50000`,
    `dist = 20000 + (ci*131)%70000`; real RC lambda is P3).
  - `expected_rdo.txt` guard: 579,777 -> 605,734 -> 648,468 B, 5,311 ->
    5,684 -> 6,455 lines (+25,957 B / +373 = 361 `ic_ctx` + 12 `ic_cidx`;
    +42,734 B / +771 = 99 `icf_cost` + 112 `icf_reftype` + 240 `icf_swrate`
    + 320 `icf_comprate`). Byte-prefix compares: the 579,777-byte prefix and
    the 605,734-byte prefix both compare equal, so all prior golden lines are
    byte-identical; the pre-P2-7b golden was re-verified deterministic twice
    (two runs byte-identical at 605,734 B) and the lead re-verified HEAD
    `golden_rdo` 648,468 B / 6,455 lines / diff 0.
  - Named deviations: (1) the skip-mode `strict-<` boundary
    (`skip_mode_rate < luma_rate`) is observationally identical to `<=` on
    the tie (both return RDCOST over the same rate/distortion); the chooser's
    strict-< first-min argmin and the `MAX_MODE_COST` sentinel
    (product_coding_loop.c:1262/:1271) are NOT in the P2-7b cost surface and
    remain P2-10 targets (landed in P2-10a `abda317`; see the P2-10 bullet
    below); (2) the extreme-MV clamp landing is the
    reference's own layout UB (the `mv_cost` CLIP3 +/-16384 indexes one past
    the [-16383..16383] row onto adjacent `nmv_costs_hp[0][0]`; both sides
    zero-init, profile 3 exercises the boundary and pins the end state);
    (3) `InterCtxXd.refMvCount` was gained in P2-7a's header but is populated
    only by the P2-7b cost path (P2-7a tests leave it zero).
- G2 `golden_rdo` P2-8a update (`05d4f99`; P2-8b `35a6133` touched no
  `tools/golden_gen` file and left the golden unchanged). Section 12 is
  appended after Section 11, so the pre-P2-8 golden prefix and the
  pre-P2-8 `svt_rdo_gen.c` prefix stayed byte-identical:
  - `extract_rdo.ps1` appends 10 verbatim blocks (112 -> 122 `Emit-Block`
    calls) after the P2-7 blocks: `common_utils.c`
    `svt_aom_ss_size_lookup`; `common_utils.h` `get_plane_block_size`;
    `enc_inter_prediction.c` `bsize_curvfit_model_cat_lookup`,
    `sse_norm_curvfit_model_cat_lookup`, `interp_rgrid_curv`,
    `interp_dgrid_curv`, `av1_model_rd_curvfit`, `model_rd_with_curvfit`,
    `svt_aom_sse_c`, `model_rd_for_sb_with_curvfit`. `svt_rdo_gen.c` grows
    3,167 -> 3,418 lines (+251) and 145,360 -> 158,668 B (+13,308 B).
  - `rdo_shims.h` (42,502 -> 45,236 B) folds `CONFIG_ENABLE_HIGH_BIT_DEPTH`
    to 0 with the `SVT_EFFECTIVE_BIT_DEPTH` / `_IS_16BIT_PIPELINE` /
    `_HBD_MD` macros (the reference's own `#else` arm; the hbd rows are P4),
    maps the rtcd `svt_aom_sse` to the extracted C body `svt_aom_sse_c`,
    adds `QuantizationParams` + `FrameHeader.quantization_params`,
    `Dequants`/`EncodeContext` on the SCS, and `ModeDecisionContext.hbd_md`
    + `full_lambda_md[2]`.
  - `main_rdo.c` (78,233 -> 82,337 B) adds Section 12
    `emit_model_rd_curvfit` (called last in `main()`): 18 rows tag
    `mrc_curv`, 23 tokens each (tag + case + 10 echoed inputs bsize/bw/bh/
    planeFrom/planeTo/srcStride/predStride/quantizer/fullLambda/hbdMd + 11
    outputs rateSum, distSum, three plane rates, three plane SSEs, three
    plane dists). Shape rows: 5 square (4x4, 8x8, 16x16, 32x32, 64x64) + 7
    NSQ (4x8, 8x16, 16x8, 4x16, 16x4, 8x32, 32x8); 4 plane-range rows
    (`0..2`, `1..2`, `0..1`, `0..2`); a quantizer-1 row (case 16); a
    zero-SSE row (case 17, pred == src). Quantizers span 1..512.
  - Fixture: src/pred are closed-form and identical in `main_rdo.c` and
    `src/l17_inter/tests/test_p2_8_helpers.cpp`; `y_dequant_qtx[0][1] =
    quantizer`, `base_q_idx = 0`; the plane arrays are zero-init on BOTH
    sides because the reference writes only planes in `[planeFrom,
    planeTo]`.
  - `expected_rdo.txt` guard: 648,468 -> 650,057 B (+1,589 B), 6,455 ->
    6,473 lines (+18 `mrc_curv` rows); the 648,468-byte prefix compares
    equal (hence the 371,537 B and 579,777 B and 605,734 B prefixes too);
    a live `golden_rdo` run at HEAD is byte-identical to the committed
    file.
  - Ports pinned by these rows: `modelRdForSbWithCurvfit` (the golden
    replay in `test_p2_8_helpers.cpp`; 18 rows / 38 assertions) plus the
    l17 helpers `calcTargetWeightedPred` and `pickInterintraWedge`
    (transcription / mutation-proven). Mutations: `modelRdForSbWithCurvfit`
    lambda `*2` -> `mrc_curv` case 5 rate 0 want 24,706 (killed); lambda
    `+1` survived (RD cost tie-insensitive, recorded, not a discriminating
    survivor); `calcTargetWeightedPred` srcScale 64*63 killed (3 fixture
    failures); `pickInterintraWedge` sign 0 -> 1 killed (7/7 fixture
    failures); `pickWedgeFixedSign` strict-< -> <= killed (tie fixtures).
  - Named deviations: the G2 cells are 8-bit only (`CONFIG_ENABLE_HIGH_BIT_DEPTH`
    folded to 0 in `rdo_shims.h`; hbd rows are P4); the quantizer
    (`dequants->y_dequant_qtx[base_q_idx][1]`) is a caller-side fixture
    (`y_dequant_qtx[0][1] = quantizer`, `base_q_idx = 0`); the plane out
    arrays are written only for planes in `[planeFrom, planeTo]`. P2-8b's
    predictor/wall deviations are recorded in `docs/provenance.md`; the
    generator side adds no rows for P2-8b.
  - P2-8b (`35a6133`) added no rows and no generator edits; its l16
    `interIntraSearch` consumes the same `mrc_curv` rows through the l17
    helper.
- G2 `golden_rdo` P2-9a update (`826738b`; P2-9b `7f1d768` touched no
  `tools/golden_gen` file and left the golden unchanged). Section 13 is
  appended after Section 12, so the pre-P2-9 golden prefix and the
  pre-P2-9 `svt_rdo_gen.c` prefix stayed byte-identical:
  - `extract_rdo.ps1` adds 4 source-file map entries (`ac_bias.c`,
    `C_DEFAULT/picture_operators_c.c`, `pic_operators.c`,
    `common_dsp_rtcd.c`; `common_utils.c` and `enc_inter_prediction.c`
    were already mapped) and 15 verbatim `Emit-Block` calls appended after
    the P2-8 blocks: `get_effective_ac_bias`; `svt_aom_satd_c`;
    `hadamard_col4`, `svt_aom_hadamard_4x4_c`, `hadamard_col8`,
    `svt_aom_hadamard_8x8_c`; `svt_psy_distortion`, `get_svt_psy_full_dist`;
    `svt_spatial_full_distortion_kernel_c`;
    `svt_full_distortion_kernel16_bits_c`; `eb_num_pels_log2_lookup`;
    `model_rd_norm`, `svt_av1_model_rd_from_var_lapndz`, `model_rd_from_sse`,
    `model_rd_for_sb`. Invocations 121 -> 136 (the P2-8a note's
    "112 -> 122" counts the `function Emit-Block` definition too - see
    `docs/provenance.md` count corrections). `svt_rdo_gen.c` grows
    3,418 -> 3,862 lines (+444) and 158,668 -> 179,061 B (+20,393 B).
  - `rdo_shims.h` (45,236 -> 47,170 B, +44 lines): rtcd name maps
    `svt_aom_satd` -> `_c`, `svt_aom_hadamard_4x4/8x8` -> `_c`,
    `svt_spatial_full_distortion_kernel` -> `_c`,
    `svt_full_distortion_kernel16_bits` -> `_c`; `MAX_PLANES`, `TranLow`;
    `BlockGeom` gains `bwidth_uv`/`bheight_uv`/`bsize_uv`; `SliceType`
    (definitions.h:1874-1878 verbatim: B_SLICE 0, I_SLICE 1,
    INVALID_SLICE 0xFF); `EbPictureBufferDesc` (flattened buffers + strides);
    `EbSpatialFullDistType`; `ppcs->enhanced_pic`;
    `pcs->input_frame16bit`/`slice_type`/`temporal_layer_index`;
    `ModeDecisionContext.blk_org_x`/`blk_org_y`.
  - `main_rdo.c` (82,337 -> 87,938 B, +116 lines) adds Section 13
    `emit_model_rd_sb` (called last in `main()`): 18 rows tag `mrd_sb`,
    28 tokens each (tag + 27 values: 26 echoed ints + int64 distSum).
    Shapes: 8x8 cases 0-5, 16x16 cases 6-9/15-16, 32x32 cases 10/17,
    64x64 case 13, 8x16 case 11, 16x8 case 12, 4x4 case 14. Plane ranges:
    luma-only (0..0) cases 0-5 and 8, luma+chroma (0..2) cases 6-7/10-17,
    chroma-only (1..2) case 9. Psy: ac_bias 0 / 1.0 / 1.5 / 2.0, I_SLICE
    cases 2/10/16 (B_SLICE the rest), temporal layers 0..3 (cases 0/2/3/4/5
    sweep t0..t3; NSQ cases 11/12 use t1/t2). Dequant rows: base_q_idx 0 and
    1 (case 16 uses base_q_idx 1, quantizer 512), quantizers 1..512 (case 17
    uses q1); one pred==src row (case 15, zero=1); strides 96/80/72.
    Source/prediction buffers are closed-form deterministic and identical in
    `src/l17_inter/tests/test_p2_9_model_rd.cpp`.
  - `expected_rdo.txt` guard: 650,057 -> 651,517 B (+1,460 B), 6,473 ->
    6,491 lines (+18 `mrd_sb` rows); the 650,057-byte prefix compares equal
    from the git blobs (hence all earlier prefixes too); the P2-9a commit
    records `golden_rdo` run twice byte-identical. Old sha256
    48AA4FBD...B59EB9AF -> new CF0DA41A...C4DA8A378 (the live
    `expected_rdo.txt` sha256 matches; this docs pass did not rebuild the
    generator, whose existing exe predates P2-9a).
  - Ports pinned by these rows: `modelRdForSb` replayed by
    `src/l17_inter/tests/test_p2_9_model_rd.cpp` (18 rows / 74 assertions),
    plus the psy chain (3 cases), `getSwitchableRate` (1) and
    `isInterpNeededMd` (1): 5 cases / 35 assertions; P2-9a measured live
    6 cases / 109 assertions.
  - Named deviations: 8-bit cells only (`CONFIG_ENABLE_HIGH_BIT_DEPTH`
    folded to 0 in `rdo_shims.h`; hbd rows are P4; `getSvtPsyFullDist`'s
    hbd branch returns 0 under the pinned CONFIG=0);
    `fullDistortionKernel16Bits` is ported and unit-tested without a golden
    row; `modelRdForSb`'s dequant table pointer + `baseQIdx` are caller-side
    (`ModelRdSbCtx::yDequantQtx[baseQIdx][1]`; the P2-8a `CurvfitSbCtx`
    precedent). P2-9b adds no rows and no generator edits: its IFS
    selection loop is pinned by a test-side transcription oracle; see
    `docs/provenance.md`.
- G2 `golden_rdo` P2-10a/P2-10b update (`abda317`, `b84c009`). Section 14 is
  appended after Section 13, so the pre-P2-10 golden prefix and the
  pre-P2-10 `svt_rdo_gen.c` prefix stayed byte-identical:
  - P2-10a (`abda317`): `extract_rdo.ps1` adds no new source-file map entry
    (`cabac_context_model.c` was already mapped by the G2 oracle `63e2bf3`)
    and appends 24 verbatim `Emit-Block` calls after the P2-9 blocks (136 ->
    160 invocations; 161 with the helper definition): the default
    (primary_ref NONE) inter FRAME_CONTEXT tables `default_newmv_cdf`,
    `default_zeromv_cdf`, `default_refmv_cdf`, `default_drl_cdf`,
    `default_inter_compound_mode_cdf`, `default_interintra_cdf`,
    `default_interintra_mode_cdf`, `default_wedge_interintra_cdf`,
    `default_compound_type_cdf`, `default_wedge_idx_cdf`,
    `default_motion_mode_cdf`, `default_obmc_cdf`, `default_intra_inter_cdf`,
    `default_comp_inter_cdf`, `default_comp_ref_type_cdf`,
    `default_single_ref_cdf`, `default_comp_ref_cdf`,
    `default_comp_bwdref_cdf`, `default_skip_cdfs`, `default_skip_mode_cdfs`,
    `default_compound_idx_cdfs`, `default_comp_group_idx_cdfs`,
    `default_switchable_interp_cdf` and `default_nmv_context` (24 blocks,
    all from `cabac_context_model.c`). The TX_SIZES/PARTITION-dependent
    tables are NOT extracted: the RDO shim TX_SIZES domain is the reduced
    P2-6 one (4, not the reference 5) and the inter fast cost does not read
    them. `svt_rdo_gen.c` grows 3,862 -> 4,085 lines and 179,061 -> 192,790 B
    (+223 lines / +13,729 B).
  - `rdo_shims.h` (47,170 -> 48,506 B, 968 -> 986 lines): the
    `AOM_EXPAND_LIST` / `AOM_CDF2`..`AOM_CDF16` default-table initializer
    macros (cabac_context_model.h:50-65) and `SKIP_MODE_CONTEXTS 3`
    (definitions.h:1314).
  - `main_rdo.c` (87,938 -> 98,684 B, 1,652 -> 1,876 lines) adds Section 14
    `emit_inter_decision` (called last in `main()`; anchors at `b84c009`:
    Section 14 :1638, `dt_init_default_tables` :1656, `dt_emit` :1756,
    `emit_inter_decision` :1799): 6 rows tag `dtrace`. Row shape: tag + case
    + lambda + nc + the ME triple (meMv, meFpMv, meSad) + per candidate
    (mode, rf0, rf1, mv0, pred0, drl, lumaDist) + chosen index + per
    candidate fast cost. Oracle: `svt_aom_inter_fast_cost` (rd_cost.c:1005-
    1202) over the default inter tables built by `dt_init_default_tables`
    (default CDFs copied into `g_fc`; `svt_aom_estimate_syntax_rate` +
    `svt_aom_estimate_mv_rate`; the layout-UB cells
    `switchable_interp_fac_bitss[0][0] = 777`,
    `motion_mode_fac_bits[0][0] = 888`, `skip_mode_fac_bits[2][1] = 900000`
    are pinned generator-side as in P2-7b) plus the strict-< first-min
    chooser. Rows:
    case 0 the artifact-A cell (2 candidates, lambda 33,847, ME triple
    -2,097,148 / -2,097,152 / 42,629), case 1 exact tie (three identical
    NEARESTMV -> chosen 0), case 2 GLOBALMV vs NEWMV vs NEARESTMV, case 3
    single candidate, case 4 two tied NEARESTMV + lower-distortion NEWMV,
    case 5 three NEWMV with MVs / pred MVs / DRL indices.
  - `expected_rdo.txt` guard: 651,517 -> 652,196 B (P2-10a) -> 652,194 B /
    6,497 lines (P2-10b); +6 `dtrace` rows. The first 651,517 bytes compare
    equal from the git blobs, so every pre-P2-10 line is byte-identical;
    P2-10b changed only case 0 (NEWMV luma distortion 7,171,872 -> 687,200
    and cost 918,502,627 -> 884,646,111; NEARESTMV unchanged 15,593,824 /
    1,996,164,758; chosen still NEWMV; -2 B = both numbers lose one digit).
    The 6 `dtrace` rows are lines 6,492-6,497; the case-0 row at `b84c009`
    is `dtrace 0 33847 2 -2097148 -2097152 42629 13 1 -1 0 0 0 15593824 16
    1 -1 -2097148 0 0 687200 1 1996164758 88464611`; the live file sha256
    6a040acf...a4be68 matches the `b84c009` blob and the P2-10b commit
    records `golden_rdo` run twice byte-identical.
  - Replay: `src/l6_pipeline/tests/test_p2_10_decision.cpp` (3 cases:
    `chooseBestInterCandidate` strict-</sentinel; `fastLoopCore`
    `MAX_MODE_COST` sentinel arms at md_core.cpp:2068/:2078; the full
    `decideInterBlock64` driver vs all 6 rows). Cases 1-5 are pure-SVT rows
    over explicit descriptors; case 0 is hybrid (named deviation).
  - Named deviations: (1) hybrid case-0 row - the generator has no
    extracted SVT ME, MVP/injection or inter-prediction walk, so case 0's
    ME triple, candidate descriptors and luma fast distortions are fixture
    inputs measured on the port driver over the artifact-A cell while the
    fast costs and chosen index come from the compiled-SVT oracle; a fully
    SVT-derived artifact-cell walk is a named follow-up; (2) the bridge
    copies the l7-owned key/intra/palette/tx families from
    `initDefaultEcFrameContext` and the l7-owned inter families from
    `initDefaultInterFrameContext`, and uniform-fills only the families the
    l7 split does not carry (`y_mode`, `cfl_*`, `tx_size`,
    `txfm_partition`, restoration, `intrabc`, `compound_type`, `wedge_idx`,
    `wedge_interintra`, `interintra`, `interintra_mode`; token cdfs are
    zeroed). The inter fast cost reads only families that are real defaults
    on both sides for this single-ref non-II cell; the generator's unused
    families carry the LCG fill; (3) 8-bit
    cells only (`CONFIG_ENABLE_HIGH_BIT_DEPTH` folded 0; hbd rows are P4);
    (4) the P2-10 lambda is a reference-derived fixture (33,847 = the q100
    full lambda: dc_qlookup_QTX[100] = 93; inter LF_UPDATE base rdmult =
    (int64)((3.2 + 0.0015 * 93) * 93 * 93) = 28,883; temporal layer 1 /
    hierarchical 3 -> INTNL_ARF factor 150 -> (28883 * 150) >> 7), because
    the landed
    `av1LambdaAssignMd`/`computeRdMult` pass bit_depth 0/1 while
    `l15_rc::dcQuantQtx` expects kEbEightBit = 8 (pre-existing defect
    flagged for P2-10c; see `docs/provenance.md`); (5) the chooser is
    argmin over MDS0 fast costs only (full RD is P3).
  - P2-10b (`b84c009`): the generator side is the case-0 fixture
    re-measurement over the border-extended reference planes (above); no
    other generator edit. Artifact A `structural_inter_search64.obu`
    (201 B) and `inter_search64_recon.raw` (6,144 B) are committed l8/l19
    goldens, not GATE lines: the searched leaf decision is pinned by
    `dtrace` case 0, the stream by the `tools/verify_decode4.ps1
    -InterSearch 64` six-plane gate and the l19 driver identity test. See
    `docs/provenance.md` for the P2-10b port row.
- G2 `golden_rdo` P2-11a update (`efc5168`; P2-11b `36d760e` touched no
  `tools/golden_gen` file and left the golden unchanged). Section 15 is
  appended after Section 14, so the pre-P2-11 golden prefix and the
  pre-P2-11 `svt_rdo_gen.c` prefix stayed byte-identical:
  - P2-11a (`efc5168`): `extract_rdo.ps1` and `rdo_shims.h` are unchanged
    (no new source-file map entry, no new `Emit-Block` call);
    `svt_rdo_gen.c` is unchanged at 4,085 lines / 192,790 B. `main_rdo.c`
    grows 1,876 -> 1,990 lines and 98,684 -> 104,386 B (+114 lines /
    +5,702 B) and adds Section 15 `emit_inter_grid_decision` (called last
    in `main()`; anchors at `efc5168`: `dt2_emit` :1869,
    `emit_inter_grid_decision` :1923, call :1988): 4 rows tag `dtrace2`,
    appended after the 6 `dtrace` rows. Row layout: tag + leaf + lambda +
    nc + the ME triple (meMv, meFpMv, meSad; the 64x64 b64-0 ME runs once
    over the frame, all 85 PUs, and each 32x32 leaf subpel-refines its own
    PU slot) + modeCtx + refMvCount + w0..w3 (AMVP stack weights) + nrc0..
    nrc7 (neighbor ref counts) + the per-candidate tuple (mode, rf0, rf1,
    mv0, pred0, drl, lumaDist) * nc + chosen + costs * nc. Costs/chosen are
    the compiled-SVT `svt_aom_inter_fast_cost` over the echoed context
    (the same default-inter-table `dt_init_default_tables` oracle as P2-10
    `dtrace`). Case rows (q100, lambda 33,847; artifact-B cell: frame 0 =
    CS4 S=32 keyframe recon, frame 1 source = CS4 shifted down 4 luma / 2
    chroma rows; the row's ME triple is meMv/meFpMv/meSad):
    - leaf 0 TL: modeCtx 0, refMvCount 0, weights 0/0/0/0, nrc 0; ME
      -2,359,296 / -2,097,152 / 838; 2 cands; chosen NEWMV mv (0,-36),
      predmv (0,0), drl 0 (ME fp (0,-32) -> subpel); costs 15154838 /
      2516230.
    - leaf 1 TR (left = TL): modeCtx 50, refMvCount 1, weight 688,
      nrc[LAST]=1; ME -2,359,296 / -2,097,152 / 954; 1 cand (the refined
      ME MV equals the neighbour MV, so NEWMV dedupes); chosen NEARESTMV
      mv (0,-36); cost 3067144.
    - leaf 2 BL (above = TL): modeCtx 50, refMvCount 1, weight 692,
      nrc[LAST]=1; ME -2,031,634 / -2,031,640 / 11,750; 2 cands; chosen
      NEWMV mv (-18,-32), predmv (0,-36), drl 0; costs 38616328 / 24031802.
    - leaf 3 BR (above = TR, left = BL): modeCtx 84, refMvCount 2,
      weights 692/688, nrc[LAST]=2; ME -2,031,642 / -2,031,648 / 30,341;
      2 cands; chosen NEWMV mv (-26,-32), predmv (-18,-32), drl 1; costs
      105597429 / 62173838.
  - `expected_rdo.txt` guard: 652,194 -> 652,752 B (+558 B), 6,497 ->
    6,501 lines (+4 `dtrace2` rows at lines 6,498-6,501). The first
    652,194 bytes compare equal from the git blobs, so every pre-P2-11
    line is byte-identical; sha256 6a040acf...a4be68 -> c15caa70...1b4c45
    (the live file sha256 matches
    c15caa70f252665da4a5bab6835bfacee8e20c1ca3492a10a5daa3f8441b4c45).
    P2-11b regenerated `golden_rdo` diff 0.
  - Replay: `src/l6_pipeline/tests/test_p2_11_grid_decision.cpp` (new in
    P2-11a: 2 cases / 538 assertions; P2-11b adds a third case for
    searched-vs-forced emission equivalence, 27 assertions; l6
    P2-10/P2-11/inter2x2 filtered 8/8 cases / 13,347 assertions at
    P2-11b). P2-11a RED (mutation capture: fast-cost callback
    `drl_index` forced to 0; BR is the only leaf whose chosen NEWMV writes
    a DRL symbol): `test_p2_11_grid_decision.cpp:252` at `efc5168`
    `CHECK(ac.fastCost == r.costs[c])` values CHECK(62193737 == 62173838)
    at leaf 3 cand 1; `:257` chosenCost 62193737 == 62173838; 2 cases | 1
    passed | 1 failed; assertions 538 | 536 passed | 2 failed. (The P2-11a
    commit message cites `:253`; measured at `efc5168` the check is at
    :252 and moves to :253 at `36d760e` after P2-11b inserts the emission
    case above it - see `docs/provenance.md` count corrections.)
  - Named deviations for the `dtrace2` cells: 8-bit cells only
    (`CONFIG_ENABLE_HIGH_BIT_DEPTH` folded 0; hbd rows are P4); the
    searched cell covers single-ref LAST 4:2:0 only; the TR NEARESTMV MV
    is the neighbour-derived stack[0] (no MV syntax); BL/BR subsampled
    chroma MV rounding goes through the existing wall; the chooser is
    argmin over MDS0 fast costs only (full RD is P3); the P2-10
    reference-border contract is unchanged (8-px caller-side edge
    extension, `extendBorders8`).
  - P2-11b (`36d760e`): no generator edits. Artifact B
    `structural_inter_search64_g32.obu` (236 B, sha256
    EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046)
    and `inter_search64_g32_recon.raw` (6,144 B, sha256
    E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC)
    are committed l8/l19 goldens, not GATE lines: the four searched leaf
    decisions are pinned by `dtrace2` rows 0-3, the stream by the
    `tools/verify_decode4.ps1 -InterSearch2 64` six-plane gate and the l19
    driver identity test (`test_forced_inter_driver.cpp`, artifact-B
    three-way case). It is the first searched multi-leaf stream: frame 0 =
    the ecs432 c32 keyframe walk, frame 1 = the four searched 32x32
    leaves in a 2x2 grid (root PARTITION_SPLIT; neighbour-derived
    AMVP/DRL/mode_ctx/ref contexts; luma TX_32X32 inter tx-type + U/V
    TX_16X16), emitted through `writeSearchedInterGridLeaf` and
    `assembleTwoFrameTUv4` (v4 headers, allow-high-precision bit 1).
    Re-baselined at P4-3b `03c417d`: B is now 209 B sha
    `54E66FE7...A9ACB26` and the raw 6,144 B sha `30ABD04D...561DD7`; the
    236 B / `EFB41736...` / `E5505760...` values above are the P2-11b
    history (ledger in the P4-3b slice 2 subsection below).
  - FFMPEG VERSION CORRECTION (measured 2026-12-17 at `36d760e`): the
    ffmpeg on PATH here is 8.0.1-full_build-www.gyan.dev (libdav1d
    default), NOT the 8.1.2 named in the a4/P2-10 paragraphs above
    ("ffmpeg 8.1.2" is the ffmpeg on PATH at the time those cells were
    recorded). Under 8.0.1, `-InterSearch2 64` decoded artifact B: exit 0,
    yuv420p, 2 frames, 12,288 B = 2 x 6,144 B; F0 Y/U/V vs gate
    `ecs432_recon_y/u/v`; F1 Y/U/V vs the committed grid recon raw; 6/6
    planes 0 differing, "INTER-SEARCH2 CONTENT 1:1". libaom-av1
    cross-decode: 12,288 B, F1 vs committed recon raw 0/6,144 bytes
    differ. The other three gates (`-Inter 64`, `-Inter2 64`,
    `-InterSearch 64`) re-ran 6/6 planes content-1:1 under the same PATH
    ffmpeg (all four re-run live for this docs pass).
- G2 `golden_rdo` P2-12c update (`440d4ce`, 2026-12-17). `UNIDIR_COMP_REFS`
  2 -> 4 in `src/l16_rdo/rate_est.h` (`:226` at `6257c43` -> `:231` at
  `440d4ce`) and `tools/golden_gen/rdo_shims.h` (`:334` at `6257c43` ->
  `:338` at `440d4ce`, `:357` at `c19fbc4` after P2-12c2's top-of-file
  shims), matching the pinned reference
  (`third_party/SVT-AV1/Source/Lib/Codec/definitions.h:1396-1410`:
  LAST_LAST2 0, LAST_LAST3 1, LAST_GOLDEN 2, BWDREF_ALTREF 3 ->
  `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4` at `:1409`; note
  `TOTAL_UNIDIR_COMP_REFS = 9` at `:1406` is a different enumerator). The
  fix removes the `[][1]` aliasing of `uni_comp_ref_cdf` / `uniCompRefFacBits`
  (`rate_est.h:445/:532` at `440d4ce`; `rdo_shims.h:843/:923` at `440d4ce`,
  `:870/:950` at `c19fbc4`): `inter_cost.cpp:195-202`'s `[1]`/`[2]` reads
  previously landed in `compRefFacBits`. The compiled oracle had aliased the
  same way, which is why the earlier `icf_reftype` rows for ref types 20..28
  matched while both sides were wrong. Generator edits:
  - `extract_rdo.ps1` 28,684 -> 29,171 B / 361 -> 368 lines (+7): appends the
    `default_uni_comp_ref_cdf` `Emit-Block` (`cabac_context_model.c:453-457`,
    `[UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1][CDF_SIZE(2)]` =
    `[3][3][3]`).
  - `svt_rdo_gen.c` 192,790 -> 193,200 B / 4,085 -> 4,092 lines (+7): the
    verbatim block lands at `:4085-4090` at `440d4ce`. Append-only in the
    line sense: all 4,085 pre-P2-12c lines are unchanged; the measured
    common byte prefix is 192,789 of 192,790 B because the old trailing
    blank line becomes the separator before the appended block (the older
    "prefix byte-identical" phrasing is off by that one newline).
  - `rdo_shims.h` 48,506 -> 48,789 B / 986 -> 990 lines (+5/-1): the
    `UNIDIR_COMP_REFS` comment/constant block at `:353-357`; the shim's
    `TOTAL_UNIDIR_COMP_REFS 9` comment still cites `definitions.h:1367`
    (`:441`; the reference enumerator is at `:1406`, and `:1367` is
    `REF_FRAMES` - a stale comment in the shim, recorded here).
  - `main_rdo.c` 122,713 -> 126,782 B / 2,317 -> 2,399 lines (+86/-4, +82
    net) adds the `Section 16 (P2-12c)` banner (`:2300`),
    `emit_uni_comp_ref_defaults` (`:2322`) and its `main()` call (`:2397`;
    anchors at `440d4ce`): 3 `uni_dflt_cdf` (11 tokens: tag, ctx, 3 columns x
    3 CDF values), 5 `uni_crt_dflt` (5 tokens), 3 `uni_dflt_rate` (8 tokens),
    5 `uni_crt_rate` (4 tokens), 16 `uni_refbits` (6 tokens: case, above,
    left, ref type 20..23 = LAST_LAST2 / LAST_LAST3 / LAST_GOLDEN /
    BWDREF_ALTREF over the 4 Section-11 neighbour-state pairs, bits) = 32
    rows.
  - RED (captured before the fix; `440d4ce` message): l16
    `test_rdo_golden.cpp:1790` `REQUIRE( 2 == 4 )` and `:1809`
    `REQUIRE( t.size() == 11 )` values `0 == 11` (2 cases, 0 passed, 2
    failed); l6 `test_p2_12c_rate_bridge.cpp:70` (the message cites :69; the
    REQUIRE is measured at :70) `REQUIRE( cdfRows.size() == 3 )` values
    `0 == 3` (1 case, 0 passed, 1 failed).
  - GREEN: l16 363/363 cases / 7,066,398 assertions (was 361/361 /
    7,066,251); l6 374/374 / 552,980; ctest 20/20 @ 376.80 s; `golden_rdo`
    rebuilt byte-identical; GATE 442 / 920,805 B diff 0; `expected_p2search`
    665 / 60,034 B diff 0; all 14 `.obu` unchanged; 14 decode gates green.
  - `expected_rdo.txt` re-baseline (prefix-identical rule waived for this
    commit only, lead sign-off): 658,222 B / 6,518 lines -> 659,338 B /
    6,550 lines (+1,116 B, +32 rows). 567 existing rows changed, 32 appended,
    0 removed; first changed 1-based line 5,125 (`sr_inter_swi`; the
    messages' "line 5124" is the 0-based row index), last changed line
    6,455. Changed rows by tag: `icf_comprate` 300 of 320, `icf_cost` 99 of
    99, `icf_reftype` 84 of 112 (ref types 8..28: the 12 bidir pairs'
    fixture shifts by +12 LCG draws from the corrected 3-column x 3-context
    loop, and the 9 unidirectional ref types 20..28 now read the real
    3-column tables; rt 1..7 unchanged), `sr_inter_*` 84 = 21 tags x 4
    (measured tags: cbr cgi ci cm cr ct drl ib icm ii ii_m mm mm1 mvn rmv sr
    swi ucr w wii zvm). Appended Section 16 rows at lines 6,519-6,550:
    `uni_dflt_cdf` 6,519-6,521, `uni_crt_dflt` 6,522-6,526, `uni_dflt_rate`
    6,527-6,529, `uni_crt_rate` 6,530-6,534, `uni_refbits` 6,535-6,550.
    sha256 5675722A4420BD882F8DC4CE9D106FB91FDFC645D736D53281CEE868263A23BC ->
    A625104BDBB1DF9900FB1DC04841425B569EB2E40E32F04FB4A2D9118D2A6717.
  - Replay: `src/l16_rdo/tests/test_rdo_golden.cpp` (+101 lines: the P2-12c
    constant case + the Section 16 default/rate/refbits replay; 17 -> 19
    cases) and new `src/l6_pipeline/tests/test_p2_12c_rate_bridge.cpp` (1
    case, 121 lines: l7 `initDefaultInterFrameContext` +
    `pipeline::buildDefaultInterRateTables` vs the compiled-SVT default
    CDF/rate rows; +CMake).

- G2 `golden_rdo` P2-12d update (`fe87e45`, 2026-12-17). No extract/shim
  edit; `main_rdo.c` 126,782 -> 129,183 B / 2,399 -> 2,432 lines (+33; `git
  diff --numstat` +33) adds the `Section 17 (P2-12d)` banner (`:2381`),
  `emit_inter_masked_compound` (`:2394`) and its `main()` call (`:2430`;
  anchors at `fe87e45`): one appended `cmp 17` row (178 tokens, 7
  candidates, hybrid like `cmp` 16: candidate list + `lumaFastDist` from the
  port driver's trace; fast costs / rates compiled-SVT
  `svt_aom_inter_fast_cost` + `get_compound_mode_rate`):
  - cand 0: NEARESTMV LAST, MV (0,0), lumaDist 1,834,576, fastCost
    234,996,087, lumaRate 2,577, compoundRate 0.
  - cand 1: NEARESTMV BWDREF, MV (0,0), dist 6,279,360, cost 803,963,872,
    lumaRate 3,113, compoundRate 0.
  - cand 2: NEAREST_NEARESTMV LAST+BWDREF AVERAGE (group 0), MV
    (0,0)/(0,0), dist 348,496, cost 44,882,164, lumaRate 4,155, compoundRate
    153.
  - cand 3: NEAREST_NEARESTMV LAST+BWDREF DIFFWTD (group 1, maskType 0), MV
    (0,0)/(0,0), dist 0, cost 379,919, lumaRate 5,747, compoundRate 1,745 -
    the strict-< first-min argmin winner.
  - cand 4: NEW_NEARESTMV LAST+BWDREF AVERAGE (group 0), MV (0,4)/(0,0),
    dist 654,976, cost 84,378,546, lumaRate 8,193, compoundRate 153.
  - cand 5: NEW_NEARESTMV LAST+BWDREF DIFFWTD (group 1, maskType 0), MV
    (0,4)/(0,0), dist 249,680, cost 32,605,901, lumaRate 9,785, compoundRate
    1,745.
  - cand 6: NEWMV LAST, MV (0,4), dist 1,532,800, cost 196,496,743, lumaRate
    4,513, compoundRate 0.
  (The commit message lists candidates 3/2/5 only; the full table above is
  measured from the committed row.) `expected_rdo.txt` 659,338 -> 659,841 B /
  6,550 -> 6,551 lines (+503 B, one appended row at line 6,551; the entire
  659,338-byte P2-12c file is an exact byte prefix); sha256
  EC503468F62ACAEE3A7D39C164F1427B84029774BFAA1F9E2BA9087255C2591C.
  `golden_rdo` re-run byte-identical.

- Artifact C2 (`fe87e45`, 2026-12-17):
  `src/l8_bitstream/tests/goldens/structural_inter_search64_masked.obu`
  (219 B, sha256 7B137ACDEB810509BDE1C0C268E5BEC77081D913BB29D738CFD62652F0F39332)
  and `inter_search64_masked_recon.raw` (6,144 B, sha256
  1F0D56A44A3276A0F83E413784C4AD84F6D03BED41A7D3F0DC4B679E571D846D) are
  committed l8/l19 goldens, not GATE lines (so the GATE diff is untouched);
  15 `.obu` + 4 recon raws total, the 14 old `.obu` byte-identical. It is a
  3-frame v5 stream whose frames 0/1 are byte-identical to artifact C (CS4
  c32 keyframe; searched single-ref LAST NEWMV mv (4,-32), refresh 0x02;
  same headers/SPS: SPS multi, enable_masked_compound=1, jnt off) and whose
  frame 2 is decided on the DIFFWTD_38 masked blend of the two references
  (r1 = LAST, f0 = BWDREF; built with the l17 `buildCompoundDiffwtdMask` +
  `blendA64Mask` primitives). Chosen frame-2 block: 64x64 single leaf,
  NEAREST_NEARESTMV LAST+BWDREF at MV (0,0)/(0,0), comp_group_idx 1,
  COMPOUND_DIFFWTD (type 3), mask_type 0 (DIFFWTD_38), lumaDist 0, fast cost
  379,919 (average candidate 2: lumaDist 348,496, cost 44,882,164). Group-1
  symbols exercised by a decoded block: `comp_group_idx = 1` + the diffwtd
  mask literal (no compound_type/wedge symbol at 64x64:
  `is_interinter_compound_used(COMPOUND_WEDGE, BLOCK_64X64)` is false).
  `tools/verify_decode4.ps1 -InterSearchM 64` was added in `fe87e45`
  (`verify_decode4.ps1` 577 -> 694 lines / 28,243 -> 34,014 B, +118/-1):
  exit 0, yuv420p 18,432 B = 3 frames, 9/9 planes byte-exact (F0 vs
  `ecs432_recon_*`, F1 vs `inter_search64_recon.raw`, F2 vs
  `inter_search64_masked_recon.raw`); libaom-av1 cross-decode 18,432 B, 0
  differing (both decoders: sha256
  94BE9F8E82CE820FE10E16161AFFF34256827B5F649D2839149667FD92080100; gate and
  cross-decode re-run live at this docs pass). Decoded F2 Y equals the 8-bit
  DIFFWTD_38 blend of r1/f0 plus the encoded residual exactly (diff 0; vs
  the inverse-mask blend 1,997/4,096) -> the decoder read mask_type 0 and
  comp_group_idx 1. Mask-symbol mutation (single-bit flips of the committed
  artifact, inter2 tile bytes 216..218; live tail bytes 7c 93 80 at
  216/217/218): byte 217 bit 4 (0x93 -> 0x83): libdav1d exit 0 / 18,432 B
  but F2 diverges Y 1,677/4,096, U 504/1,024, V 162/1,024 (2,343/6,144),
  F0+F1 unchanged (0/12,288); libaom-av1 rejects frame 2 (decodes 12,288 B
  only); byte 218 bit 7 / byte 216 bit 0: both decoders drop frame 2
  (12,288 B). Replay: l6 `test_p2_12_compound.cpp` extended to 6 `cmp` rows
  (row 17: best index 3; every candidate's cost/rates vs compiled SVT incl.
  group-1 compoundRate 1,745; +12/-2 lines) and l19
  `test_p2_12_compound_artifact.cpp` C2 case (+128/-2; 1 case / 6,519
  assertions: TU == committed `.obu`, frame-2 trace == `cmp` 17 with 178
  tokens, recon == raw, chosen candidate 3 / compGroupIdx 1 / compoundType
  3 / maskType 0).

- G2 `golden_rdo` P2-12c2 (mask row) update (`c19fbc4`, 2026-12-17). The
  compiled-SVT oracle for the DIFFWTD `mask_type` selection
  (`pick_interinter_seg`, the DIFFWTD arm of `pick_interinter_mask`); the
  WEDGE arm stays unextracted (named blocker below). Generator edits:
  - `extract_rdo.ps1` 29,171 -> 30,592 B / 368 -> 385 lines (+17): appends
    seven `Emit-Block` calls (`definitions.h:716-718` `negative_to_zero`;
    `inter_prediction.c:71-80` `diffwtd_mask`, `:82-140`
    `diffwtd_mask_highbd`, `:142-155`
    `svt_av1_build_compound_diffwtd_mask_highbd_c`, `:157-169`
    `svt_av1_build_compound_diffwtd_mask_c`, `:2468-2477`
    `svt_av1_wedge_sse_from_residuals_c`; `enc_inter_prediction.c:540-584`
    `pick_interinter_seg`).
  - `svt_rdo_gen.c` 193,200 -> 200,937 B / 4,092 -> 4,260 lines (+168):
    pre-P2-12c2 lines unchanged, measured common byte prefix 193,199 of
    193,200 B (same trailing-blank-line note as P2-12c). Anchors at
    `c19fbc4`: `negative_to_zero` `:4092`, `diffwtd_mask` `:4097`,
    `diffwtd_mask_highbd` `:4109`,
    `svt_av1_build_compound_diffwtd_mask_highbd_c` `:4170`,
    `..._mask_c` `:4186`, `svt_av1_wedge_sse_from_residuals_c` `:4201`,
    `pick_interinter_seg` `:4213`.
  - `rdo_shims.h` 48,789 -> 50,249 B / 990 -> 1,017 lines (+27): P2-12c2
    constants at the top (`MAX_SB_SIZE` 128, `MAX_SB_SQUARE`,
    `AOM_BLEND_A64_ROUND_BITS` 6, `AOM_BLEND_A64_MAX_ALPHA` 64,
    `DIFF_FACTOR_LOG2` 4, `DIFF_FACTOR` 16, `WEDGE_WEIGHT_BITS` 6,
    `MAX_MASK_VALUE` 64; RTCD pointer -> C-body maps
    `svt_av1_wedge_sse_from_residuals`,
    `svt_av1_build_compound_diffwtd_mask`,
    `svt_av1_build_compound_diffwtd_mask_highbd`); `InterCompCtrls.use_rate`
    at `:827` (struct `:794-796`, comment `:792/:826`).
  - `main_rdo.c` 129,183 -> 134,015 B / 2,432 -> 2,540 lines (+108; `git
    diff --numstat` +108) adds the `Section 18 (P2-12c2)` banner (`:2413`),
    `piSegFixture` (`:2447`), `emit_inter_mask_pick` (`:2484`) and its
    `main()` call (`:2538`; anchors at `c19fbc4`). The `pi_seg` row is 14
    tokens: tag, case, bsize, bw, bh, useRate, quantizer, fullLambda, inv,
    sumP0, sumP1, sumRes1, sumDiff10, maskType; the four sums are echoed
    fixture checksums the l17 replay re-derives before the output compare.
  - Section 18 rows at `expected_rdo.txt` lines 6,552-6,561 (10 rows,
    appended after `cmp` 17, so the whole 659,841-byte P2-12d file is an
    exact byte prefix):
    - 0: 64x64, useRate 1, q 120, lambda 400,000, inv 0 -> mask_type 0
      (DIFFWTD_38); sums 522240 / 522184 / 82 / -56.
    - 1: 64x64, 1, 120, 400,000, 1 -> 1 (DIFFWTD_38_INV); 522240 / 522308 /
      30 / 68.
    - 2: 64x64, 0, 120, 400,000, 1 -> 1; 522240 / 522302 / 30 / 62.
    - 3: 32x32, 1, 80, 100,000, 0 -> 0; 130560 / 129956 / 391 / -604.
    - 4: 32x32, 1, 80, 100,000, 1 -> 1; 130560 / 130077 / 194 / -483.
    - 5: 32x32, 0, 80, 100,000, 0 -> 0; 130560 / 130164 / 253 / -396.
    - 6: 8x8, 1, 40, 50,000, 1 -> 1; 8800 / 8378 / 169 / -422.
    - 7: 8x8, 0, 40, 50,000, 0 -> 0; 8864 / 8592 / 164 / -272.
    - 8: 16x16, 1, 200, 80,000, 1 -> 1; 32640 / 32664 / 6 / 24.
    - 9: 32x8, 1, 60, 60,000, 0 -> 0; 32640 / 32798 / -104 / 158.
    Rows 0,3,5,7,9 -> DIFFWTD_38; rows 1,2,4,6,8 -> DIFFWTD_38_INV; both
    mask types win on their intended fixture under SSE-only (useRate 0) and
    RD (`model_rd_with_curvfit`, useRate 1) scoring.
  - `expected_rdo.txt` 659,841 -> 660,376 B / 6,551 -> 6,561 lines (+535 B,
    10 rows appended, 0 changed, 0 removed); sha256
    08E16982009544A980E8368408452C33331DF1B9DBF011578A220D34AA4DF8DD.
    `golden_rdo` re-run byte-identical (re-run live at this docs pass:
    660,376 B / sha256 08E16982...4DF8DD / 6,561 lines).
  - RED (`c19fbc4` message): `test_p2_12c_mask_golden.cpp:156`
    `REQUIRE( rows == 10 )` values `0 == 10` (1 case, 0 passed, 1 failed).
  - Replay: new `src/l17_inter/tests/test_p2_12c_mask_golden.cpp` (157
    lines, 1 `TEST_CASE`; reconstructs the same closed-form fixture, checks
    the 4 checksums + mask_type per row through `inter::pickInterinterMask`
    with a COMPOUND_DIFFWTD compound; +CMake).
  - Named deviation / blocker (WEDGE arm): `pick_interinter_mask` dispatches
    WEDGE to `pick_interinter_wedge` -> `pick_wedge`
    (`enc_inter_prediction.c:424-487`, `:525-538`), which needs the
    precomputed wedge-mask family in `inter_prediction.c:1525-2223` (~700
    lines: `wedge_signflip_lookup` 398 lines, the three `wedge_codebook_16_*`
    tables, `WedgeParamsType` lookup with mask pointers, init_wedge_* +
    `svt_av1_init_wedge_masks`), plus `svt_aom_subtract_block_c` /
    `svt_aom_sum_squares_i16` / wedge delta-squares / sign helpers, shim
    surgery (a real `wedge_params_lookup` replacing the bits-only table;
    `svt_aom_is_interintra_wedge_used` is already extracted and reads it)
    and an init call before the rows. The `pi_seg` rows therefore cover
    DIFFWTD `mask_type` selection only. Wedge selection remains pinned by
    the l17 fixed-sign transcription test and the l7 writer tests / G2 `cmp`
    rows at 32x32 and 8x8 (cmp 12-15). `cmp` 17's trace still carries the
    driver-produced mask_type 0; the mask_type SELECTION is now
    compiled-SVT-oracled at 64x64/32x32/8x8/16x16/32x8, and the decoded C2
    artifact proves the decoder read mask_type 0 + comp_group_idx 1.

- P2-12e (`092d933`, 2026-12-17): l18 cdfavg UNIDIR fix (not a generator
  change; follows `556f43b`). `src/l18_picmgmt/cdfavg.h:62`
  `UNIDIR_COMP_REFS` 9 -> 4 (with the `:63` comment noting 9 is
  `TOTAL_UNIDIR_COMP_REFS`, `:1406`), so `uni_comp_ref_cdf` at `:166` is
  `[3][3][3]` (144 B -> 54 B, 72 -> 27 elements). The reference enum
  (`definitions.h:1396-1410`) defines `UNIDIR_COMP_REFS =
  BWDREF_ALTREF_FRAMES + 1 = 4`; 9 was `TOTAL_UNIDIR_COMP_REFS` (`:1406`),
  all uni-directional pairs, not the signaled subset. All other cdfavg.h
  family dimensions were enumerated against the reference and match;
  `cdfavg.cpp`'s `AVERAGE_CDF(uni_comp_ref_cdf, ..., 2)` is the reference
  line (`enc_dec_process.c:2620`) and needs no edit; no consumer outside l18
  includes cdfavg.h. RED (`test_encdec.cpp` new `TEST_CASE`): `CHECK(
  UNIDIR_COMP_REFS == 4)` values `9 == 4`, `CHECK(UNIDIR_COMP_REFS ==
  BWD_REFS + 1)` values `9 == 4`, `CHECK(sizeof(...uni_comp_ref_cdf) ==
  3*3*3*sizeof(AomCdfProb))` values `144 == 54` (l18 150/151 passed, 3
  failed); after the header fix the `avgCdfSymbols` `touchedCount` check
  fails `8084 == 8129` (-45 = 3 x 5 x 3) and the fixture is updated to
  8,084 touched / 10,406 elements (was 8,129 / 10,451). GREEN: l18 151/151
  cases / 1,411,203 assertions; full ctest 20/20 @ 376.90 s; GATE 442 /
  920,805 B diff 0; `expected_rdo` 660,376 B / 6,561 lines unchanged;
  `expected_p2search` 60,034 B / 665 rows unchanged; 15 `.obu` unchanged.
  l18-only: no golden/artifact change.

- P2-13a (`3c74270`, 2026-12-17): OBMC motion mode (artifact D). The G2
  `golden_rdo` oracle gained 4 `dtrace3` rows; no `extract_rdo.ps1` /
  `rdo_shims.h` / `svt_rdo_gen.c` edit. `main_rdo.c` 134,015 -> 140,355 B /
  2,540 -> 2,669 lines (+6,340 B / +129 lines; `git diff --numstat` +129):
  `Dt3Cand` (:1986), `dt3_emit` (:1991) and `emit_inter_grid_obmc_decision`
  (:2050) were appended at :1973-2099, AFTER the P2-11 grid rows
  (:1923-1971) and BEFORE the Section 15 banner (:2102; separator :2101),
  and the call is
  LAST in `main()` (:2667, after `emit_inter_mask_pick` :2666). There is NO
  Section 19 banner at `3c74270`: "Section 19" is a row-family label only;
  the rows still land at the end of the file because the call is last
  (anchors at `3c74270`). `dtrace3` row layout: `dtrace3 leaf lambda nc meMv
  meFpMv meSad modeCtx refMvCount ov w0..w3 nrc0..nrc7` (10 tokens incl.
  tag), then per candidate 9 tokens `mode rf0 rf1 mv0 pred0 drl mm npr
  lumaDist`, then `chosen`, then `nc` costs (43 tokens at nc=2; 63 at nc=4);
  the layout comment is at `main_rdo.c:1982-1985`. Candidate descriptors,
  lumaDist, the ME triple, neighbour contexts and `ov` are the port driver's
  measured inputs; costs and the strict-< chosen index are compiled-SVT
  `svt_aom_inter_fast_cost` with `frm_hdr.is_motion_mode_switchable = 1`
  (`allow_warped_motion = 0`). Compiled-SVT and port costs agree for all 12
  candidates (4 leaves, nc 2/2/4/4; confirmed in `3c74270`):
  - leaf 0 TL: `meMv` (0,-36), `meFpMv` (0,-32), `meSad` 838, `modeCtx` 0,
    `refMvCount` 0, `ov` 0, weights 0/0/0/0, nrc all 0; nc 2, chosen 1:
    cand 0 NEARESTMV (0,0) pred (0,0) drl 0 mm 0 npr 0 lumaDist 117,184 ->
    fastCost 15,154,838; cand 1 NEWMV (0,-36) pred (0,0) drl 0 mm 0 npr 0
    lumaDist 16,112 -> 2,516,230.
  - leaf 1 TR: `meMv` (0,-36), `meFpMv` (0,-32), `meSad` 954, `modeCtx` 50,
    `refMvCount` 1, `ov` 1, weight 688, nrc[LAST] 1; nc 2, chosen 0:
    cand 0 NEARESTMV (0,-36) SIMPLE lumaDist 23,568 -> 3,078,713; cand 1
    NEARESTMV (0,-36) OBMC lumaDist 23,568 -> 3,142,903 (the OBMC twin loses
    on the motion-mode bit).
  - leaf 2 BL: `meMv` (-18,-44), `meFpMv` (-24,-32), `meSad` 138,012,
    `modeCtx` 50, `refMvCount` 1, `ov` 1, weight 692, nrc[LAST] 1; nc 4,
    chosen 3: cand 0 NEARESTMV (0,-36) SIMPLE lumaDist 3,137,616 ->
    401,676,857; cand 1 NEARESTMV (0,-36) OBMC lumaDist 3,137,616 ->
    401,741,047; cand 2 NEWMV (-18,-44) pred (0,-36) drl 0 SIMPLE lumaDist
    2,301,984 -> 295,148,964; cand 3 NEWMV (64,-64) pred (0,-36) drl 0 OBMC
    lumaDist 196,352 -> 25,855,081.
  - leaf 3 BR: `meMv` (-26,-44), `meFpMv` (-32,-32), `meSad` 379,024,
    `modeCtx` 84, `refMvCount` 2, `ov` 2, weights 692/688, nrc[LAST] 2; nc 4,
    chosen 3: cand 0 NEARESTMV (0,-36) SIMPLE lumaDist 8,741,424 ->
    1,118,973,734; cand 1 NEARESTMV (0,-36) OBMC lumaDist 7,853,760 ->
    1,005,416,932; cand 2 NEWMV (-26,-44) pred (0,-36) drl 0 SIMPLE lumaDist
    6,327,840 -> 810,519,483; cand 3 NEWMV (72,-64) pred (64,-64) drl 1 OBMC
    lumaDist 663,568 -> 85,308,029.
  - `expected_rdo.txt` 660,376 -> 661,202 B / 6,561 -> 6,565 lines (+4 rows
    appended at 6,562-6,565, after `pi_seg` 9 at 6,561; the first 660,376
    bytes compare byte-identical); sha256
    297C3CF9CE306E2C83708B8C0F7BBD53C9CA3BBABAE542C672FCEBB4CFBA01D4. Live
    re-run at this docs pass: `golden_rdo` stdout 661,202 B, same sha256,
    byte-identical to the committed file. `expected_p2search` unchanged (665
    rows / 60,034 B).
  - Artifact D: `structural_inter_search64_obmc.obu` (272 B, sha256
    16CAA0FA3DA856C3B2350A0DFBE6E6CF8C6CF3E054198CA06AC8C2B6CFE838F4) +
    `inter_search64_obmc_recon.raw` (6,144 B, sha256
    82354F1DCE19DAF4F5D50B96BF7CCF84F3F4C3D1839645A1F65365A8EEBA9B36) are
    committed l8/l19 goldens, not GATE lines: a 2-frame v6 stream (TD + multi
    SPS + key OBU v3 + TD + inter OBU v6). Frame 0 = CS4 S=32 keyframe walk
    (lumaB 64, q100), the same frame 0 as artifacts A/B; frame 1 source = the
    two-zone vertical shift (luma rows 0..35 down 4, rows 36..63 down 8;
    chroma rows 0..17 down 2, rows 18..31 down 4), searched with
    `enableObmc = 1` over frame 0's 16-px edge-replicated recon. Decisions:
    TL NEWMV (0,-36) SIMPLE; TR NEARESTMV (0,-36) SIMPLE; BL NEWMV (64,-64)
    OBMC_CAUSAL drl 0; BR NEWMV (72,-64) OBMC_CAUSAL drl 1; overlappable
    0/1/1/2. Header: v6 88 bits / 11 bytes, `is_motion_mode_switchable = 1`
    (header byte 5 0x43 -> 0x47; bit 45 in the l8 MSB-first `bitAt` order =
    byte 5 mask 0x04; in the artifact the inter OBU payload starts at file
    offset 169 and byte 174 is 0x47 vs artifact B's 0x43),
    `allow_high_precision_mv = 1`, `allow_warped_motion = 0`,
    `enable_warped_motion = 0` (SPS unchanged, byte 6 0x98). The tile emits
    `write_motion_mode` for the three switchable leaves: TR bit 0, BL bit 1,
    BR bit 1. Warped primitives (P2-13b, NOT wired): the allow=1 v6 header is
    89 bits / 12 bytes (`allow_warped_motion` inserted after
    `reference_mode`; `bitstream.cpp:568`), SPS `enable_warped_motion` = bit
    55 (byte 6 0x98 -> 0x99; `:176`), pinned by the new l8 test only.
  - Decode gate: `tools/verify_decode4.ps1 -InterSearchO 64` (script 694 ->
    785 lines; +92/-1): ffmpeg 8.0.1-full_build on PATH exit 0, 12,288 B = 2
    frames; F0 vs `ecs432_recon_y/u/v` 3/3 planes 0 differing; F1 vs the
    committed OBMC raw 3/3 planes 0 differing; libaom-av1 cross-decode
    (`-c:v libaom-av1`) exit 0, 12,288 B, F1 0/6,144 differing. Re-run live
    at this docs pass: ffmpeg 8.0.1 gate exit 0 / 6/6 planes; libaom-av1
    12,288 B (sha256
    4E29458E2B3CEFB1F2A5019CC5C9F91A9B3D18E8033E436E73C3A3282FF48459), F1
    0/6,144. The 15 earlier `.obu` are byte-identical (the 16-file set and 5
    recon raws; see `docs/layers.md`).
  - Wiring defects found and fixed during P2-13a (all in `3c74270`; recorded
    in `docs/provenance.md` as well): (1) l16 `singleMotionSearch` passed 2
    for the OBMC subpel tree's `use_accurate_subpel_search` (comment said
    USE_8_TAPS; reference enum `definitions.h:838` `USE_8_TAPS = 3`, 2 is
    `USE_4_TAPS`), which first called a null `upsampledPredFn` (SIGSEGV) and
    then the wrong filter path; fixed to 3 plus `convolve::upsampledPred`
    (`src/l16_rdo/inter_search.cpp:407-413` at `3c74270`). (2) l6
    `interFastCostCb` mapped a single-ref candidate's `ref_frame[1]`
    NONE_FRAME (-1) to 0 (INTRA_FRAME); the reference motion-mode rate gate
    reads `rf[1] != INTRA_FRAME` (`entropy_coding.c:1160` /
    `is_motion_variation_allowed_compound` :1177), so SIMPLE and OBMC had
    identical fast cost; -1 is preserved (`inter_decision.cpp:869-874`); no
    existing `expected_rdo` row moved. (3) l6's component mask (luma 1 |
    chroma 2 = 3) was passed to l17's OBMC precompute/ready gates, which
    compare against `kPicBufDescFullMask` 7 / `kPicBufDescChromaMask` 6, so
    chroma neighbour precompute was skipped and chroma blended uninitialized
    zeros; the l19 adapter translates the mask (`l17Mask`;
    `inter_prediction_adapter.cpp:207-214`). (4) the 8-px reference padding
    of artifacts A/B is insufficient for BR MV x = 72 (9 px; the 8-tap filter
    reaches 13 px right): artifact D and the l6 fixture edge-replicate 16 px
    (`forced_inter_driver.cpp:49` `extendBorders16`; decoder has the full UMV
    border); with 8-px padding the driver read OOB and produced different
    (72 -> 62) BR decisions and luma diffs at x=62..63. (5)
    `assembleTwoFrameTUv6` was routing through `bsf3FrameObuV5`; now
    `bsf3FrameObuV6` (`bitstream.cpp:801`; V5 and V6 write identical bytes
    for the current params, so artifact D bytes are unchanged).
  - RED / mutations: the l8 P2-13a test (`test_bitstream.cpp:1270`) was
    written first and failed to compile (C2039 isMotionModeSwitchable /
    allowWarpedMotion / enableWarpedMotion / writeInterFrameHeaderV6; C2660
    writeSequenceHeaderObuV3 5 arguments); after the writer compiled, the
    first byte assertions failed (initial expected byte 0x63 vs measured
    0x47, corrected to pin 0x47 / bit 45, the 89-bit / 12-byte allow=1
    header, and SPS byte 6 0x99 / bit 55). The l6 dtrace3 replay
    (`test_p2_13_motion_mode.cpp:204`, 1 case) and l19 artifact test
    (`test_p2_13_obmc_artifact.cpp:62`, 1 case) were written after the
    implementation and proven discriminating by mutation probes (all
    reverted): M1 `nsCtrls.obmcEnabled = 0` -> l6 replay fails 12+ CHECKs and
    l19 `REQUIRE(tuSize > 0)` 0 > 0; M2 emitted motion_mode forced 0 -> l19
    TU mismatch; M3 `is_motion_mode_switchable` cleared -> l8 bitAt(v6,45)
    0 == 1 and byte 5 67 == 71 (3 failed) + l19 TU mismatch. New l6 cases:
    dtrace3 replay (:204) + OBMC-toggle discriminator (:295); l19 artifact D
    case (:62).
  - Deviations: OBMC only, single-reference LAST, 8-bit 4:2:0,
    EIGHTTAP_REGULAR, non-compound; the OBMC fast-cost prediction is the luma
    precompute path (`mdsDoChroma 0`) while emission uses the full mask.
    WARPED (P2-13b) NOT landed: the l8 header/SPS primitives are in and
    pinned, and `InterDecisionInput.enableWarped` only sets the frame-header
    `allow_warped_motion` flag (`inter_decision.cpp:735-736`); the warped
    candidate injection (`wmEnabled` 0, `wmUseForMvp` 0, `allowWarpedMotion`
    false, no `initWmSamples` / `wmParamsBridge` / `wmMotionRefinement`), the
    3-way `motion_mode_cdf` emission, warped prediction and a warped
    artifact/decode gate are NOT wired; with `enableWarped = 1` the decision
    still chooses SIMPLE/OBMC only (`obmcOn = enableObmc || enableWarped`,
    :1301). Also: `writeMotionMode` is called with `BLOCK_32X32` (the
    artifact-D 2x2 leaf size; `inter_emission.cpp:541`). l5/l7/l17 source is
    untouched by P2-13a; the l17/l6 P2-12c2 count audit is closed (below).
    Next: P2-13b warped motion, P2-14 artifact E (GM + GLOBALMV), P2-15
    artifact F (inter-intra + IFS), P2-16 close.

- P2-13b (`2fe6b64`, 2026-12-17): warped motion (WARPED_CAUSAL
  injection/refinement, 3-way `motion_mode_cdf` emission, warp prediction,
  artifact D2). The G2 `golden_rdo` oracle gained 4 `dtrace4` rows; no
  `extract_rdo.ps1` / `rdo_shims.h` / `svt_rdo_gen.c` edit. `main_rdo.c`
  140,355 -> 147,103 B / 2,669 -> 2,800 lines (+131 lines): `dt4_emit`
  (:2112), `emit_inter_grid_warped_decision` (:2173) were appended after the
  P2-13a `dtrace3` block and before the Section 15 banner (:2349), and the
  call is :2915 (after `emit_inter_grid_obmc_decision` :2914; anchors at
  `b19692f`). `dtrace4` layout is identical to `dtrace3`: header `dtrace4
  leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov` + w0..w3 +
  nrc0..nrc7 + 9-token candidates `mode rf0 rf1 mv0 pred0 drl mm npr
  lumaDist` x nc + `chosen` + costs x nc (43 tokens at nc=2, 83 at nc=6;
  layout comment :2101-2111). Costs and the strict-< chosen index are
  compiled-SVT `svt_aom_inter_fast_cost` with
  `frm_hdr.is_motion_mode_switchable = 1`, `allow_warped_motion = 1`
  (`dt4_emit` :2127-2128); descriptors, lumaDist, ME triple and neighbour
  contexts are measured on the port driver. COUNT NOTE: the `2fe6b64`
  message says "all 26 candidates"; the four rows carry nc 2/6/6/6 = **20
  candidates**, and the message's cost lists cover 2 + 6 + 6 + 6 = 20; the
  rows are the authority. Compiled-SVT and port costs agree for all 20
  (leaf 0: 121,120,406 / 52,790,078; leaf 1: 384,368,482 / 387,565,538 /
  384,476,633 / 15,148,776 / 2,956,310 / 14,439,208; leaf 2: 2,619,234 /
  1,161,186 / 2,727,385 / 2,785,921 / 3,049,663 / 2,797,856; leaf 3:
  591,152,207 / 509,568,208 / 285,096,647 / 134,945,086 / 131,010,606 /
  82,696,052). Four leaves (all rf0 LAST, rf1 -1; full candidate matrix in
  `docs/provenance.md`):
  - leaf 0 TL: no neighbours, modeCtx 0, refMvCount 0, ov 0; nc 2, chosen
    1: NEARESTMV (0,0) SIMPLE npr 0 lumaDist 945,040 -> 121,120,406; NEWMV
    (-14,10) SIMPLE npr 0 lumaDist 408,000 -> 52,790,078.
  - leaf 1 TR (left = TL): modeCtx 50, refMvCount 1, weight 688, nrc[LAST]
    1, ov 1; nc 6, chosen 4: NEWMV (-14,-12) pred (-14,10) WARPED drl 0 npr 1
    lumaDist 19,248 -> 2,956,310 (the plain NEWMV (-12,-12) twin costs
    15,148,776; the OBMC twin (-22,-12) 14,439,208; NEARESTMV SIMPLE /
    WARPED / OBMC 384,368,482 / 387,565,538 / 384,476,633).
  - leaf 2 BL (above = TL, top-right = TR): modeCtx 50, refMvCount 2,
    weights 688/644, nrc[LAST] 1, ov 1; nc 6, chosen 1: NEARESTMV (-14,10)
    WARPED npr 2 lumaDist 7,840 -> 1,161,186, beating its SIMPLE twin at the
    same MV (lumaDist 19,984 -> 2,619,234; OBMC twin 2,727,385); the NEWMV
    plain/WARPED/OBMC candidates (14,20) / (10,17) / (14,18) cost 2,785,921
    / 3,049,663 / 2,797,856.
  - leaf 3 BR (above = TR, left = BL, tl = TL): modeCtx 84, refMvCount 2,
    weights 692/688, nrc[LAST] 2, ov 2; nc 6, chosen 5: NEWMV (-15,-21) pred
    (-14,-12) OBMC drl 1 npr 3 lumaDist 642,176 -> 82,696,052 (plain NEWMV
    (-32,-14) 134,945,086; WARPED twin (-35,-17) 131,010,606; NEARESTMV
    SIMPLE / WARPED / OBMC 591,152,207 / 509,568,208 / 285,096,647).
  - `expected_rdo.txt` 661,202 -> 662,336 B / 6,565 -> 6,569 lines (+4 rows
    at 6,566-6,569, after the `dtrace3` rows 6,562-6,565; the first 661,202
    bytes compare byte-identical); sha256
    E0EA4640A0ABBFAD9343CEF7F44EA48FB705E07415A1504DCE36EA8EE89A5820.
    `expected_p2search` unchanged (665 / 60,034 B).
  - Artifact D2: `structural_inter_search64_warped.obu` (301 B, sha256
    118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF) +
    `inter_search64_warped_recon.raw` (6,144 B, sha256
    11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81) are
    committed l8/l19 goldens, not GATE lines: a 2-frame v6 stream. Frame 0 =
    CS4 S=32 keyframe walk (lumaB 64, q100, the same F0 as artifacts A/B/D);
    frame 1 source = CS4 rotated 6 degrees about (32,32) (chroma (16,16)),
    bilinearly resampled (`rotSample`, `forced_inter_driver.cpp:552`).
    Decisions: TL NEWMV (-14,10) SIMPLE; TR NEWMV (-14,-12) WARPED npr 1; BL
    NEARESTMV (-14,10) WARPED npr 2; BR NEWMV (-15,-21) OBMC drl 1 npr 3;
    overlappable 0/1/1/2. Header: v6 89-bit / 12-byte `allow_warped_motion`
    (is_motion_mode_switchable 1, allow_warped_motion 1, hp 1; SPS
    enable_warped_motion 1): inter OBU payload starts at file offset 170,
    header bytes are `30 E0 20 00 00 47 64 00 00 00 C0 00` (byte 175 = 0x47
    vs artifact B's 0x43); the SPS starts at offset 2 and its payload byte 6
    is at offset 10 = 0x99 (was 0x98). The tile emits the 3-symbol
    `motion_mode_cdf` symbols TR WARPED (2), BL WARPED (2), BR OBMC (1)
    through the landed l7 `writeMotionMode` (`inter_symbols.cpp:378`).
  - Decode gate: `tools/verify_decode4.ps1 -InterSearchW 64` (script 785 ->
    877 lines; +92 net): ffmpeg 8.0.1-full_build on PATH exit 0, 12,288 B =
    2 frames; F0 vs `ecs432_recon_*` 3/3 planes 0 differing; F1 vs committed
    warped raw 3/3 planes 0 differing; libaom-av1 cross-decode 12,288 B, F1
    0/6,144. Re-run live at this docs pass: gate exit 0 / 6/6 planes; libaom
    12,288 B, F1 0/6,144. The 16 earlier `.obu` are byte-identical (17 `.obu`
    + 6 recon raws after D2).
  - RED / mutations: RED captured before restoring the warped wiring
    (`warpedOn=false`): l6 dtrace4 test `CHECK(t.numCands == r.numCands) 4
    == 6` (leaf 1), `CHECK(ac.numProjRef == ec.npr) 0 == 1`,
    `CHECK(ac.motionMode == ec.mm) 1 == 2`, `CHECK(ac.fastCost == r.costs[c])
    384369209 == 384368482`; 2 failed cases / 98 failed assertions (367
    total); l19 artifact D2 `REQUIRE(tuSize > 0) 0 > 0`. M1 emitted
    `motion_mode` WARPED -> OBMC (pipeline `plan.motionMode` 2 -> 1): TU
    differs 70 bytes (first at byte 231), ffmpeg decodes 12,288 B, F1
    1,298/6,144 differ (first Y offset 35) vs committed recon. M2 wm-params
    mutation (`fillClBlk` `wm[0].wmmat[0] += 4096` for WARPED): TU differs 72
    bytes, mutated recon 512/6,144 differ (first at 32), decoded F1 448/6,144
    differ (first at 32). M3 header `allow_warped_motion=0` (SPS warped bit
    kept): libdav1d "Invalid data found when processing input", only frame 0
    decoded (6,144 B), frame 1 dropped. All reverted; final tree green.
  - Counts: l8 41/41 (unchanged); l6 P2-13 filter 4/4 cases / 764 assertions
    (dtrace4 + dtrace3 + toggles); l19 P2-13 filter 2/2 / 12,954 assertions
    (artifact D + D2); full ctest 20/20 @ 373.93 s (commit-message time);
    GATE 442 / 920,805 B diff 0; `expected_p2search` 60,034 B / 665 rows
    diff 0; 16 old `.obu` unchanged (+2 new files).
  - Deviations: warped cell single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR,
    non-compound; fast-cost warp prediction goes through
    `interPuPredictionAv1` (luma); TR (1 sample) and BL/BR (2/3 samples)
    carry the reference np=1 `find_affine_int` regularization; wm projection
    parameters are the decided ones carried on `ClBlk` (the decoder
    re-derives the same model from decoded neighbour MVs: verified 1:1); the
    64x64 single-leaf cell (`decideInterBlock64`) has no neighbours ->
    WARPED not injected there (ov 0). The emitter's `writeMotionMode`
    `gm_type_rf0` is hardcoded identity (`inter_emission.cpp:547`), so a
    combined warped + non-identity-GM cell is not exercised by D2 or E.
    Next: P2-14a artifact E (GM + GLOBALMV).

- P2-14a (`b19692f`, 2026-12-17): global motion estimation + GLOBALMV
  emission (artifact E). New `src/l6_pipeline/global_me.{h,cpp}` (110 + 345
  lines) adds `estimateGlobalMotion` (gm_level 4 controls via
  `setGmControlsLevel4`: enabled, TRANSLATION..ROTZOOM, skip_identity 1,
  bypass_based_on_me 1, 5 refinement steps, GM_FULL, chess_rfn 1,
  rfn_early_exit 1, MV_8x8 correspondence) and `setGlobalMotionField`
  (TRANSLATION `convert_to_trans_prec * 8192` + the AV1 spec wmmat[0]/[1]
  swap); wired into `inter_decision` (`enableGm`/`gmRefY`/`gmRefStrideY`, GM
  once after the b64 ME and before the leaves, GLOBALMV injection through
  `gmMd[1]`/`gmWmtype[1]`/`icPcs.gm_wmtype[1]`, `gmSkipIdentity` 1) and the
  l8 header (`InterFrameHeaderParams.gmWmtype[8]`/`gmWmmat[8][6]` ->
  `write_global_motion`; zero defaults keep old headers byte-identical). The
  G2 `golden_rdo` oracle gained 4 `dtrace5` rows; no `extract_rdo.ps1` /
  `rdo_shims.h` / `svt_rdo_gen.c` edit. `main_rdo.c` 147,103 -> 153,075 B /
  2,800 -> 2,918 lines (+118 lines): `dt5_emit` (:2242),
  `emit_inter_grid_gm_decision` (:2299) appended after the P2-13b rows and
  before the Section 15 banner (:2349), call :2916 (after :2915; anchors at
  `b19692f`). `dtrace5` layout is identical to `dtrace3`/`dtrace4`: header
  + w0..w3 + nrc0..nrc7 + 9-token candidates x nc + `chosen` + costs x nc
  (53 tokens at nc=3, 43 at nc=2; layout comment :2231-2241). Costs and
  chosen index are compiled-SVT `svt_aom_inter_fast_cost` with
  `is_motion_mode_switchable = 0`, `allow_warped_motion = 0`; descriptors,
  lumaDist, ME triple and contexts are measured on the port driver. COUNT
  NOTE: the `b19692f` message says "all 11 candidates"; the four rows carry
  nc 3/2/2/2 = **9 candidates** (the message's own lists cover 3 + 2 + 2 + 2
  = 9); the rows are the authority. Compiled-SVT and port costs agree for
  all 9: leaf 0 (3 cands) 6,044,343,958 / 394,030,021 / 393,728,703; leaf 1
  (2) 646,405,439 / 646,527,936; leaf 2 (2) 480,755,007 / 480,877,504; leaf
  3 (2) 338,867,989 / 338,972,835. Four leaves (all rf0 LAST, rf1 -1, SIMPLE
  npr 0; full candidate matrix in `docs/provenance.md`):
  - leaf 0 TL: no neighbours, modeCtx 0, refMvCount 0, ov 0; nc 3, chosen 2:
    GLOBALMV (-32,-16) lumaDist 3,073,904 -> 393,728,703, beating its NEWMV
    twin at the same MV and distortion (394,030,021) on the MV rate;
    NEARESTMV (0,0) lumaDist 47,220,224 -> 6,044,343,958.
  - leaf 1 TR (left = TL): modeCtx 51, refMvCount 1, weight 688, nrc[LAST]
    1, ov 1; nc 2, chosen 0: NEARESTMV (-32,-16) lumaDist 5,049,776 ->
    646,405,439 vs GLOBALMV 646,527,936.
  - leaf 2 BL (above = TL): modeCtx 51, refMvCount 1, weight 692, nrc[LAST]
    1, ov 1; nc 2, chosen 0: NEARESTMV (-32,-16) lumaDist 3,755,632 ->
    480,755,007 vs GLOBALMV 480,877,504.
  - leaf 3 BR (above = TR, left = BL): modeCtx 85, refMvCount 1, weight 740,
    nrc[LAST] 2, ov 2; nc 2, chosen 0: NEARESTMV (-32,-16) lumaDist
    2,647,056 -> 338,867,989 vs GLOBALMV 338,972,835.
  - `expected_rdo.txt` 662,336 -> 663,011 B / 6,569 -> 6,573 lines (+4 rows
    at 6,570-6,573, after the `dtrace4` rows 6,566-6,569; the first 662,336
    bytes compare byte-identical); sha256
    7A71446C4FD2BB3F11C7480E7EB5D927A9D236F85C93F53E5C2960E22F5F1C16.
    `expected_p2search` unchanged (665 / 60,034 B).
  - Artifact E: `structural_inter_search64_gm.obu` (1,630 B, sha256
    840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC) +
    `inter_search64_gm_recon.raw` (12,288 B, sha256
    0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304), the
    first 2-frame recon raw (F0 hash-keyframe Y/U/V + F1 inter Y/U/V; the
    keyframe is not an ecs4 gate fixture, so both frames travel in the raw).
    Frame 0 = keyframe walk over a deterministic 8x8-block hash texture
    (`fillHashBlocks`, `forced_inter_driver.cpp:705`; key OBU payload 906 B,
    TU 1,630 B); frame 1 source = the hash source shifted right 4 / down 2
    luma px (2 / 1 chroma), edge-clamped. GM estimate: TRANSLATION wmmat
    (-262144,-131072) (-4,-2 px) -> `set_global_motion_field` / header wmmat
    (-131072,-262144,65536,0,0,65536) (swapped); spec-reversed global MV
    (-32,-16) packed -983072; 64 correspondences; ref SAD 153,960. Header:
    v6 88-bit base with motion-mode flags 0 plus write_global_motion LAST
    TRANSLATION; inter OBU payload starts at file offset 927; GM header bytes
    at 927..940 are base `30 E0 20 00 00 43 64 00 00 00` then `DD FD F0 00`;
    SPS at offset 2, payload byte 6 at offset 10 = 0x98 (warped 0).
    Decisions: TL GLOBALMV (-32,-16); TR/BL/BR NEARESTMV (-32,-16) (the
    global MV inherited through the AMVP stack; once a neighbour carries it,
    NEARESTMV at that MV dominates GLOBALMV on the zeromv symbol), so the 2x2
    grid yields one GLOBALMV leaf.
  - Decode gate: `tools/verify_decode4.ps1 -InterSearchG 64` (script 877 ->
    947 lines; +70 net): ffmpeg 8.0.1-full_build on PATH exit 0, 12,288 B =
    2 frames, 6/6 planes 0 differing vs the committed 12,288 B raw;
    libaom-av1 cross-decode exit 0, 12,288 B, 0/12,288 differing. Re-run
    live at this docs pass: gate exit 0 / 6/6 planes; libaom 12,288 B,
    0/12,288. All nine inter gates re-run exit 0 at this docs pass
    (`-Inter 64`, `-Inter2 64`, `-InterSearch 64`, `-InterSearch2 64`,
    `-InterSearchC 64`, `-InterSearchM 64`, `-InterSearchO 64`,
    `-InterSearchW 64`, `-InterSearchG 64`). The 17 earlier `.obu` are
    byte-identical (18 `.obu` + 7 recon raws after E).
  - RED / mutations: l5 `convertToParams` negative floor test RED 4 of 6
    assertions failed: `CHECK(model[0] == -256 * 1024) -261120 == -262144`,
    `CHECK(model[1] == -32 * 1024) -31744 == -32768`, `CHECK(model[3] == -33
    * 2) -64 == -66` (same model[4]; C++ truncation vs the reference
    floor(x + 0.5), `global_motion.c:38-45`); GREEN l5 221/221 / 102,080.
    M1 `setGmControlsLevel4` `enabled=0`: l6 P2-14a 2 cases failed / 49
    failed assertions of 272 (`gmApplied 0 == 1`, `gmWmmat 0 == -131072`,
    luma/MV divergences); l19 artifact E `REQUIRE(tuSize > 0) 0 > 0`. M2
    swap removed in `setGlobalMotionField`: l6 2 cases failed / 37 failed
    assertions of 312 (`gmWmmat -262144 == -131072` and `-131072 ==
    -262144`; GLOBALMV mv `-2031632 == -983072`; luma `32854320 ==
    3073904`); l19 `REQUIRE(tuSize > 0) 0 > 0`. Artifact E GM-header byte
    mutations (temp copies, libdav1d; F0 0 differing in all; live re-run at
    this docs pass; first positions are in the 12,288 B raw, i.e. 6144 + F1
    offset): byte 938 ^ 0x40 -> F1 3,536/6,144 differ (first 6,272; libaom
    agrees); 938 ^ 0x20 -> 5,792 (first 6,144); 939 ^ 0x10 -> 5,984 (first
    6,144); 939 ^ 0x40 -> 4,156 (first 6,148); 937 ^ 0x10 (translation wmtype
    bit) -> frame 1 dropped (6,144 B; libaom "zero_bit out of range: 1");
    937 ^ 0x04 -> 6,096 (first 6,144).
  - Counts: l5 221/221 / 102,080; l8 41/41 / 7,123; l6 380/380 / 554,090;
    l19 25/25 / 81,509; full ctest 20/20 @ 374.82 s (commit-message time;
    pipeline 69.82 s, l4_intra 264.04 s, l5_motion 22.88 s); GATE 442 /
    920,805 B diff 0; `expected_p2search` 60,034 B / 665 rows diff 0;
    artifacts 17 -> 18 `.obu` and 6 -> 7 recon raws.
  - Deviations: gm_level 4 / MV_8x8 correspondence only (CORNERS needs the
    unported fast9 detector `third_party/SVT-AV1/third_party/fastfeat/fast_9.c`;
    other MV_* levels not wired); single 64x64 cell, single-ref LAST, 8-bit 4:2:0,
    non-compound, motion-mode header flags off; GLOBALMV chosen at TL only;
    GLOBALMV with a nontranslational (ROTZOOM/AFFINE) model goes through the
    new shear gate in `predictInjected` (`inter_decision.cpp:879-884`) but is
    not exercised by artifact E (translation fixture; ROTZOOM/AFFINE GLOBALMV
    decode remains P2-14b); the 12,288 B raw is the first 2-frame recon raw
    rather than the 6,144 B frame-1-only shape; the hash keyframe tile is
    large (key OBU payload 906 B; TU 1,630 B) because the fixture is
    high-frequency texture; the GM estimator lives in l6 (not l5) because it
    consumes l17 `svtAomRansac`/`warpError`/`gmGetParamsCost`, which l5
    cannot link (`global_me.h:10-16`). Next: P2-14b (ROTZOOM/AFFINE GLOBALMV
    prediction + decode; GLOBAL_GLOBALMV/compound), P2-15 artifact F
    (inter-intra + IFS; may carry wedge-mask extraction/G2 row), P2-16 close.

- P2-14b (`47a36bb`, 2026-12-17): ROTZOOM global motion + shear-quad GLOBALMV
  on the searched 2x2 grid (artifact E2). Root cause of the unexercised shear
  gate flagged at P2-14a: the ported l17_inter::gmGetParamsCost
  (`src/l17_inter/l17_inter_cost.cpp:133`; reference `global_me_cost.c:24-69`)
  was a "simplified" transcription whose local countPrimitiveRefsubexpfin
  used a fake entropy formula and the wrong alpha/translation shift model
  with n=4096. It over-costed ROTZOOM 4x (124,928 vs 31,232), so global_me's
  skip-identity gate rejected ROTZOOM (ratio 0.4485 < 0.65 but
  ratio*paramsCost < 20000 failed) and the 6-degree rotated hash fixture fell
  back to a translation model. RED `src/l17_inter/tests/test_p2_14b_gm_cost.cpp:47`:
  `CHECK(l17_inter::gmGetParamsCost(&rz, &kIdentity, 1) == 31232)` values
  124928 == 31232; AFFINE (10000,-20000,66000,1000,-500,65000)
  `CHECK(... == 40960)` values 187392 == 40960; TRANSLATION
  (-131072,-262144,65536,0,0,65536) `CHECK(... == 8192)` values 47104 == 8192;
  second case at `:60` pins the upscaleWmParams clamp; 2 cases | 1 passed |
  1 failed. GREEN: verbatim transcription of recenter_nonneg /
  recenter_finite_nonneg / count_primitive_quniform / count_primitive_subexpfin
  / count_primitive_refsubexpfin (`entropy_coding.c:2841-2994`;
  `l17_inter_cost.cpp:45/:56/:65/:73/:98`) with the reference constants
  (alpha precision 15, non-translation GM translation terms at
  GM_TRANS_PREC_BITS=6 -> prec diff 10, TRANSLATION GM_TRANS_ONLY_PREC_DIFF +
  !allow_hp, n = GM_ALPHA_MAX+1 = 4097); `upscaleWmParams` clamp factor
  GM_TRANS_DECODE_FACTOR 16 -> 1<<10 (`:104-122`). ROTZOOM 31,232 / AFFINE
  40,960 / TRANSLATION 8,192 / IDENTITY 0; l17 201/201 / 165,833 (+2 cases /
  +15 assertions).
  - Wiring: l19 `inter_prediction_adapter.cpp:59-83` warp arm now covers
    WARPED_CAUSAL (mode 2) OR (wmtype > TRANSLATION and mode 15 GLOBALMV);
    `motionMode` is carried from `block_mi.motion_mode` (`:72`, `:166`)
    instead of hardcoded 2. The ROTZOOM GM predicts through the l17 warp
    predictor with the shear quad re-derived from the header model
    (`ClBlk.wm[0]` = the injected GLOBALMV candidate's GM model;
    `getShearParams` at `:83`). l19 `forced_inter_driver.{h,cpp}`:
    `encodeSearchedInterGmRotFrame` (`forced_inter_driver.cpp:873`; declared
    `forced_inter_driver.h:232`) - hash-block keyframe (same as E) + frame 1
    source = hash source rotated 6 degrees about (32,32) bilinear resampled +
    `decideInterGrid2x2` with `enableGm = 1` (`:942-943`) + oracle assertions
    + `encodeFrameInterQ` + header `hp.gmWmtype[1] = 2` / `hp.gmWmmat[1] =
    gd.gmWmmat` (`:1005-1006`) + `assembleTwoFrameTUv6` (`:1009`).
  - l8 `bitstream.cpp`: `bsf3FrameObuV3WithParams` header-size probe scratch
    `uint8_t scrub[16]` -> `scrub[256]` (`bitstream.cpp:671`); the 19-byte
    ROTZOOM V6 header overflowed the 16-byte stack buffer (the E2 driver
    crashed 0xC0000409 before the buffer was sized for the maximal 8-ref GM
    header). New l8 test `test_bitstream.cpp:1427` pins the 19-byte ROTZOOM
    V6 header bytes `30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80`
    (152 bits: 88-bit V6 base + ROTZOOM 2-bit type code + alpha2/alpha3
    subexpfin + the two translation terms) and the 50-byte two-frame TU with
    the 19-byte header at the inter OBU (inter payload uleb 22 = 19 + 3-byte
    dummy tile); l8 42/42 / 7,169.
  - G2 rows: `main_rdo.c` gains `dt6_emit` (`main_rdo.c:2363`) +
    `emit_inter_grid_gm_rot_decision` (`:2420`) at `:2349-2477` (after the
    P2-14a `dtrace5` block; before the Section 15 banner, now `:2478-2479`;
    called `:3047`; anchors at `47a36bb`). A `gmrot` header row (18 tokens:
    applied 1, ROTZOOM 2, est 2, 64 correspondences, refSad 91,890, est ==
    field wmmat = (-221184, 228352, 65418, 6908, -6908, 65418) - the AV1
    wmmat[0]/[1] swap is TRANSLATION-only) and four `dtrace6` rows at
    6,575-6,578 (layout identical to `dtrace5`: 10-token header + w0..w3 +
    nrc0..nrc7 + 9-token candidates x nc + `chosen` + costs x nc; 53 tokens
    each at nc=3). 12 measured candidates (4 leaves x 3: NEARESTMV, NEWMV,
    GLOBALMV) have identical compiled-SVT and port fast costs; per-leaf
    matrix in `docs/provenance.md`. `expected_rdo.txt` 663,011 -> 663,938 B /
    6,573 -> 6,578 lines (+5 rows; the existing 663,011-byte prefix is
    byte-identical); sha256
    5DE2B78C4F49BAB2DFFF4CB7C90DDB8B81A756B840B6376ABD8DD12EA13CCD33.
    `main_rdo.c` 153,075 -> 159,894 B / 2,918 -> 3,049 lines (+131); no
    `extract_rdo.ps1` / `rdo_shims.h` / `svt_rdo_gen.c` edit.
  - l6 `test_p2_14b_gm_rot.cpp` (2 cases): `:252` replays gmrot + dtrace6
    against `decideInterGrid2x2` (frame-level ROTZOOM model, all four leaves
    mode 15 GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2,
    3 candidates, motionMode 0, refs LAST/NONE, shear-gate luma
    1,675,360/2,576,560/1,799,056/1,339,520), plus an independent shear-quad
    transcription of the GLOBALMV MVs (`:238`, `:359-374`) and header
    quantization round-trip checks (translations >> 10, alphas >> 1); `:381`
    `enableGm=0` drops ROTZOOM/GLOBALMV and TL chooses NEWMV (candidate
    count 3 -> 2, no mode-15/23 candidates). l6 382/382 / 554,466.
  - Artifact E2: `structural_inter_search64_gm_rot.obu` (1,724 B, sha256
    EC6C177EB6431191F0E2EAD82C1AFE8BF98067A5B9C919541F2067E613F4F27C) +
    `inter_search64_gm_rot_recon.raw` (12,288 B, sha256
    53435F4EEAD0D9EFB9BF818B18A70A2B56E8542EEA27BFD9EE787C37071D585F); the
    12,288 B shape is F0 hash keyframe Y/U/V + F1 warp-predicted GLOBALMV
    leaves + residuals Y/U/V. Frame 1 source = the hash source rotated 6
    degrees about (32,32). E2 header: inter OBU payload starts at file offset
    927; the 19-byte GM header at 927..945 is `30 E0 20 00 00 43 64 00 00 00
    FE D7 FF AF CF D5 FF AF 80`; SPS payload byte 6 at offset 10 = 0x98
    (warped 0, motion-mode switchable 0). l19
    `test_p2_14b_gm_rot_artifact.cpp` (1 case, `:82`) is a three-way pin:
    emitted TU == committed artifact, decision == oracle (ROTZOOM model, four
    GLOBALMV leaves, chosen index 2, nc 3, motionMode 0, refs LAST/NONE),
    recon == committed raw; l19 26/26 / 83,322 (+1 case / +1,813).
  - Decode gate: `tools/verify_decode4.ps1 -InterSearchG2 64` (script 947 ->
    1,021 lines, +74 net; only its mode-list header comment block changed):
    ffmpeg 8.0.1 on PATH exit 0, 12,288 B = 2 frames, 6/6 planes 0 differing
    vs the committed raw; libaom-av1 cross-decode exit 0, 12,288 B, 0/12,288
    differing. Re-run live at this docs pass: ffmpeg 6/6 content 1:1. The 18
    earlier `.obu` are byte-identical (19 `.obu` + 8 recon raws after E2).
  - RED / mutations: RED decode gate (adapter nontrans-GLOBALMV arm
    disabled, predMode 15 -> 99): emitted stream decoded under ffmpeg 8.0.1
    with F1 5,926/6,144 bytes differing from the committed warp-model recon
    (first differing byte at offset 6,144); restored, 6/6 passes. E2
    GM-header byte mutations (temp copies; first positions are in the 12,288
    B raw, i.e. 6144 + F1 offset): byte 937 ^ 0x40 (ROTZOOM wmtype bit read
    as TRANSLATION) -> ffmpeg only frame 0 (6,144 B; frame 1 dropped), libaom
    rejects frame 1 (`zero_bit out of range`); byte 939 ^ 0x04 (alpha) ->
    frame 1 dropped; byte 943 ^ 0x10 (ROTZOOM translation) -> frame 1
    dropped; byte 940 ^ 0x20 (alpha) -> both decoders 12,288 B, F1
    4,881/6,144 differ. M5 source `set_global_motion_field` applies the
    TRANSLATION swap to ROTZOOM too -> l6 fails field wmmat[0] 229,376 ==
    -221,184, GLOBALMV MV -2,621,400 == 1,048,561, luma 105,458,896 ==
    1,675,360, cost 13,499,007,679 == 214,715,071. M6 source: the decision
    shear gate drops its wmtype > TRANSLATION arm -> l6 P2-14b 12 assertions
    fail, TL GLOBALMV luma 2,253,936 == 1,675,360, cost 288,772,799 ==
    214,715,071.
  - Counts: l5 221/221 / 102,080 (untouched); l17 201/201 / 165,833; l6
    382/382 / 554,466; l8 42/42 / 7,169; l16 363/363 / 7,066,398 (untouched);
    l18 151/151 / 1,411,203 (untouched); l19 26/26 / 83,322; full ctest
    20/20 @ 375.10 s (commit-message time); GATE 442 / 920,805 B diff 0;
    `expected_p2search` 60,034 B / 665 rows diff 0; artifacts 18 -> 19 `.obu`
    and 7 -> 8 recon raws.
  - Deviations: ROTZOOM is the only non-translation model exercised end to
    end; AFFINE and the gm_level 5 / CORNERS / fast9 correspondence modes are
    not wired (the no-swap conversion of est == field is pinned by the gmrot
    row and M5 for ROTZOOM); GLOBALMV + ROTZOOM only, GLOBAL_GLOBALMV /
    compound / inter-intra stay for later slices; single-ref LAST, 8-bit
    4:2:0, EIGHTTAP_REGULAR (IFS off), 64x64 q100, one tile; the P2-14a named
    limitation stands (inter_emission's `writeMotionMode` passes
    `gm_type_rf0 = IDENTITY`; E2 has motion-mode switchable 0, so the symbol
    is never written, and combined warped/GLOBALMV + motion-mode cells remain
    unexercised); the E2 GM header is isolated to the V6 writer through
    `InterFrameHeaderParams.gmWmtype`/`gmWmmat` (v3/v4/v5 unchanged).
    Next: P2-15 artifact F (inter-intra + IFS; may carry wedge-mask
    extraction/G2 row), P2-16 close.

- P2-15a (`51e0ab7`, 2026-12-17): interpolation filter search (IFS) at MDS0
  end to end on the searched 2x2 grid (artifact F1). The l8 frame-level
  plumbing shared by IFS and inter-intra: `writeSequenceHeaderObuV3` /
  `bsf3SequenceHeader` gain `enableInterintraCompound` + `enableDualFilter`
  (defaults 0; SPS payload byte 6 0x98 -> 0x9c for inter-intra, byte 7
  0x30 -> 0xb0 for dual filter; `bitstream.cpp:159`/`:175`/`:178`/`:399`),
  `InterFrameHeaderParams` gains `interpolationFilter` /
  `enableInterintraCompound` / `enableDualFilter` (`bitstream.h:272-279`;
  `writeInterFrameHeaderParams` fills `frm_hdr.interpolation_filter` at
  `bitstream.cpp:569`), V5/V6 (`:623`/`:632`), `bsf3EncodeSpsV3` (`:643`)
  and `assembleTwoFrameTUv6` (`:816`) forward them. New l8 test
  `test_bitstream.cpp:1479` ("P2-15 IFS/inter-intra flags: switchable V6
  header, SPS bits, TU layout") pins the measured bytes: the switchable V6
  inter header is 11 bytes `30 e0 20 00 00 6d 90 00 00 02 00` (base 88 bits +
  7 identity GM bits; the is-switchable bit replaces the 2-bit literal, two
  bits shorter than the literal walk), the SPS payload `00 00 00 02 af ff 98
  30 21` -> `... 9c 30 21` (inter-intra) / `... 98 b0 21` (dual), and a
  42-byte two-frame TU with the switchable header at byte 28; l8 43/43 cases
  / 7,246 assertions (+1 case / +77).
  - l6 decision (`inter_decision.{h,cpp}`): `InterDecisionInput.enableIfs`
    (`inter_decision.h:110`), `InterDecisionCand.interpFilters` (`:146`);
    `enableIfs = 1` sets the header `interpolation_filter = SWITCHABLE (4)`
    and `IFS_MDS0` (`applyMotionModeHeader`, `:758-765`; `s.ifsLevel = 1`;
    `wirePrediction` `:676`/`:690`/`:723`; `runStage0` `:1807`/`:1809`),
    `interpolation_filter_search` runs inside `interPuPredictionAv1` for
    every candidate, and the selected pack is written back from
    `blockMi.interpFilters` -> `inj.interpFilters` (`predictInjected`
    `:917`) -> `fastCand[ci].interp_filters` (`:932`) -> trace -> grid/ClBlk
    (`buildTrace` `:1930`); `fillInterCostCtx` charges the switchable rate
    through `svt_aom_inter_fast_cost` (`c.ifs_level = s.ifsLevel`, `:784`).
    Two missing surfaces the first probe run surfaced (SIGSEGV inside
    `svt_aom_inter_fast_cost`) and landed in this slice: (a) the 8-bit
    `y_dequant_qtx` rows the l17 `modelRdForSb` IFS path reads at
    `[baseQIdx][1]` (`prepareDecisionState` fills `[256][8]` from
    `l15_rc::dcQuantQtx` / `acQuantQtx`, `:376`/`:811-813`; `predC.yDequantQtx`
    at `:669`); (b) `InterCtxXd.mi` must be the CURRENT cell slot
    `&l16Grid[miRow*16+miCol]` (`:1121`), not the array base, because
    `svt_aom_get_pred_context_switchable_interp` indexes `mi[-1]` /
    `mi[-miStride]`. New l6 `tests/test_p2_15_ifs.cpp` (2 cases / 265
    assertions): `:192` replays the four dtrace7 rows on the CS4-shift
    fixture (all 7 candidates: descriptors, filter packs, ME triples,
    contexts, `ifsc` 3/1/1/1, costs; chosen 1/0/1/1); `:279` is the
    enableIfs=0 toggle (all packs 0, switchable rate dropped, chosen
    modes/MVs unchanged, on-state luma rate strictly larger). l6 384/384
    cases / 554,731 assertions (+2 cases / +265).
  - l6 emission (`inter_emission.{h,cpp}`, `pipeline.{h,cpp}`):
    `InterSearchedLeafPlan` gains `interpFilters` / `interpolationFilter` /
    `enableDualFilter` / `gmWmtype[8]` (`inter_emission.h:112-115`),
    `fillSearchedLeafCarriers` sets `mbmi.interp_filters = plan.interpFilters`
    (`:156`), and `writeSearchedInterGridLeaf` calls
    `entropy::writeMbInterpFilter` at the reference position (after the
    motion-mode / compound group, before the coefficients; `:553`; only a
    SWITCHABLE header writes the symbol, `isInterpNeeded` skips
    WARPED_CAUSAL / non-translation GLOBALMV). `encodeFrameInterQ` gains a
    trailing `int ifsLevel = 0` (`pipeline.h:339`; `pipeline.cpp:2545`;
    assert `:2560`, searched 2x2 grid + motionModeLevel 0) and fills the
    plan fields (`:2976-2980`). `writeMbInterpFilter` itself is the landed
    A5E writer (`inter_symbols.cpp:586`); no l7 source change in P2-15a.
  - l19 driver (`forced_inter_driver.{h,cpp}`): `encodeSearchedInterIfsFrame`
    (`forced_inter_driver.cpp:1026`; declared `forced_inter_driver.h:261`):
    CS4 keyframe F0 + CS4-shift (down 4 luma / 2 chroma) F1,
    `decideInterGrid2x2` with `enableIfs = 1`, oracle (four leaves: TL NEWMV
    (0,-36), TR NEARESTMV (0,-36), BL NEWMV (-18,-32), BR NEWMV (-26,-32)
    drl 1; chosen 1/0/1/1; candidate packs 0/65537, 65537, 0/65537,
    131074/65537; all chosen packs 65537), `encodeFrameInterQ(..., 1 ifsLevel)`,
    V6 header `interpolationFilter = 4`, `enableDualFilter = 0`,
    `assembleTwoFrameTUv6`. New `tests/test_p2_15_ifs_artifact.cpp` (1 case,
    `:97`; three-way pin: TU == committed F1, decision oracle, recon == raw;
    the 11-byte switchable header appears inside the TU). l19 27/27 cases /
    83,614 assertions (+1 case / +292). RED: test-first compile
    C2039/C3861 (`encodeSearchedInterIfsFrame` not a member / identifier not
    found); the artifact/recon assertions pass on first build after
    generation and are proven discriminating by M1-M4.
  - G2 rows (`main_rdo.c`): no `extract_rdo.ps1` / `rdo_shims.h` /
    `svt_rdo_gen.c` edit; `main_rdo.c` 159,894 -> 169,183 B / 3,049 -> 3,234
    lines (+185) appends `dt7_emit` :2543 and `emit_inter_grid_ifs_decision`
    :2607 at :2487-2661 (after the P2-14b `dtrace6` rows; before the Section
    15 banner, now `:2663`; called `:3232`; anchors at `51e0ab7`). The IFS
    fast-cost rows use the REAL `switchable_interp_fac_bits` table: captured
    before `dt_init_default_tables`' sentinel overwrite (`:368`, `:1721`) and
    restored around the rows (`:2612-2613`), then `[0][0] = 777` re-poisoned
    (`:2659-2660`). 4 `dtrace7` rows at 6,579-6,582 (layout:
    `dtrace7 leaf lambda nc meMv meFpMv meSad modeCtx refMvCount ov ifsc` +
    w0..w3 + nrc0..nrc7 + 10-token candidates `mode rf0 rf1 mv0 pred0 drl mm
    npr filt lumaDist` x nc + `chosen` + costs x nc; 46/35/46/46 tokens; nc
    2/1/2/2 = 7 candidates). Compiled-SVT and port costs match on all 7:
    leaf0 15,162,044 / 1,578,508; leaf1 1,448,173; leaf2 38,702,863 /
    24,077,855; leaf3 105,159,363 / 62,121,587; chosen 1/0/1/1. All four
    chosen leaves pick EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH (pack 65537); the
    candidate lists also exercise EIGHTTAP_REGULAR (0) and MULTITAP_SHARP
    (131074). `expected_rdo.txt` 663,938 -> 664,574 B / 6,578 -> 6,582 lines
    (+4 rows; the 663,938-byte prefix is byte-identical; sha256
    D60A23D93294E5F7E5423CBA263D6711074ECD4A9E414A05A7181EB7EE1F73F1;
    live re-run at this docs pass: 664,574 B / same sha256 / diff 0).
  - Artifact F1: `structural_inter_search64_ifs.obu` (234 B, sha256
    86FAF15F5C80982C8037C4BEC55CA07412CBA9B0183461C2DF44236A2BAA6460) +
    `inter_search64_ifs_recon.raw` (12,288 B, sha256
    BD54CF5BC6A2478F39388C02CC335C057303CE547170FC02FD35B9F14E1576F7; F0
    CS4 recon Y/U/V + F1 IFS inter recon Y/U/V). TU layout: TD (2 B,
    0..1) + SPS (11 B, 2..12: 0x0a 0x09 + payload `00 00 00 02 af ff 98 30
    21`; payload byte 6 at offset 10 = 0x98, byte 7 at 11 = 0x30) + CS4 key
    OBU (152 B, 13..164: 0x32 + uleb 149 + 149-byte payload) + TD (2 B,
    165..166) + inter OBU (67 B, 167..233: 0x32, 0x41 = 65 B, 11-byte
    header at 169..179 `30 e0 20 00 00 6d 90 00 00 02 00`, 54-byte tile at
    180..233). `tools/verify_decode4.ps1 -InterSearchF 64` (script 1,021 ->
    1,094 lines, +74/-1): ffmpeg 8.0.1 on PATH exit 0, 12,288 B = 2 frames,
    6/6 planes 0 differing vs the committed raw (re-run live at this docs
    pass); libaom-av1 cross-decode 12,288 B, 0/12,288. The 19 earlier `.obu`
    and 8 earlier recon raws are byte-identical (20 `.obu` + 9 recon raws
    after F1); the commit message records `-InterSearch2 64` and
    `-InterSearchG2 64` re-ran PASS.
  - RED / mutations (M1-M4, M6-M8; M5 is not named in the commit message):
    M1 emission omits `writeMbInterpFilter` -> l19 `REQUIRE` 233 != 234,
    both decoders drop frame 1 (output 6,144 B = F0 only; F0 0/6,144
    differing); M2 header `interpolationFilter` forced 0 while the tile
    carries switchable symbols -> l19 4 byte assertions fail, both decoders
    drop frame 1 (6,144 B = F0 only); M3 emission forces symbol 0 while the
    encoder predicts SMOOTH -> l19 52 byte assertions fail (TU differs;
    driver recon still equals the committed raw); ffmpeg decodes 12,288 B
    with F1 1,297/6,144 bytes differing from the committed raw (F0
    0/6,144); M4 driver `enableIfs = 0` (header still SWITCHABLE) -> oracle
    rejects (no 65537 pack), l19 `REQUIRE(tuSize > 0)` fails; M6
    `fillInterCostCtx` `ifs_level = 0` -> l6 2/2 cases fail, 15/265
    assertions (e.g. 15,154,838 == 15,162,044; 1,479,942 == 1,578,508); M7
    SPS `enable_interintra_compound` forced 0 -> l8 1 failed assertion; M8
    header `interpolation_filter` forced regular -> l8 8 failed assertions.
    The l8 test has no separate compile-RED (API + measured-bytes test
    written together); the l6 first-probe SIGSEGV and the l19 compile RED
    are the RED evidence.
  - Counts: l5 221/221 / 102,080 (untouched); l17 201/201 / 165,833
    (untouched); l6 384/384 / 554,731; l8 43/43 / 7,246; l16 363/363 /
    7,066,398 (untouched); l18 151/151 / 1,411,203 (untouched); l7 101/101 /
    97,587 (untouched); l19 27/27 / 83,614; full ctest 20/20 @ 373.93 s
    (commit-message time); GATE 442 / 920,805 B diff 0 (rebuilt per commit
    message; live re-run at this docs pass: 920,805 B, sha256
    8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B, diff
    0); `expected_p2search` 60,034 B / 665 rows diff 0 (live re-run: 60,034
    B, sha256 1873FD26...025959, diff 0); artifacts 19 -> 20 `.obu` and
    8 -> 9 recon raws.
  - Deviations: IFS is wired for the single-reference LAST 2x2-of-32x32
    8-bit 4:2:0 cell; `enable_dual_filter = 0` (one filter symbol per leaf,
    dir 0; the single-direction filter sets {0,0},{1,1},{2,2} of
    `interpolation_filter_search`; the 9-set dual-filter arm is not
    exercised by any artifact; the l17 search implements it and the G2 rows
    keep dual off); the frame-header `interpolationFilter` is plumbed as a
    value and only 0 (all pre-P2-15 cells) and 4 SWITCHABLE (F1) are
    emitted; the dtrace7 IFS rate relies on the real
    `switchable_interp_fac_bits` table (sentinel 777 retained for the
    other emitters); F1 keeps `enable_interintra_compound = 0`. The F1
    fixture's BL/BR NEARESTMV candidates read the flat CS4 region, so they
    select REGULAR/SHARP; all four chosen leaves select SMOOTH in both
    directions. The "inter-intra" SPS/header bits are landed and pinned by
    the l8 test only.
  - P2-15b (inter-intra) NOT landed; the investigation corrected the
    earlier brief: inter-intra cannot be signalled on a 64x64 leaf.
    Reference `svt_aom_is_interintra_allowed` (`entropy_coding.c:4923-4928`)
    requires `svt_aom_is_interintra_allowed_bsize` = `bsize >= BLOCK_8X8 &&
    bsize <= BLOCK_32X32` (`mode_decision.h:142-147`); the ported twin is
    `isInterIntraAllowedBsize` (`src/l16_rdo/rate_est.cpp:1033-1035`);
    `getIiMask(BLOCK_64X64, 0) == nullptr` is pinned at
    `src/l17_inter/tests/test_enc_prediction.cpp:1189`; `intrapred_buf` is
    32*32 per mode (`md_process.c:366`). So F2 must be a top-left 32x32
    leaf (32x32 inter-intra; the 64x64 leaf cannot carry the mode).
    `is_interintra_wedge_used(BLOCK_32X32)` is true
    (`wedge_params_lookup[BLOCK_32X32].bits = 4`,
    `inter_prediction.c:2011`), so a non-wedge 32x32 inter-intra block
    still emits the `wedge_interintra` flag (value 0); only the wedge
    mask/index path is avoidable. Named remaining gaps: the wedge-arm G2
    row and the wedge mask family are not extracted. Next: P2-15b
    inter-intra (top-left 32x32 leaf; blueprint: l7 3 default CDFs +
    `writeInterIntraBlock`; l6 ii injection/prediction/`intrapredBuf` 128/
    emission/`iiEnabled` top-left-only; l19 adapter `combineInterintra`;
    `dtrace8`; artifact `structural_inter_search64_interintra.obu`;
    `-InterSearchII 64`), P2-16 close.

- P2-15b (`e75d75b`, 2026-12-17): inter-intra on the top-left 32x32 leaf +
  artifact F2. Inter-intra is not signalable on a 64x64 leaf (see the P2-15a
  bsize correction above), so F2 is the 2x2-of-32x32 grid with the II block
  on the TL leaf; the SPS `enable_interintra_compound` bit makes every
  allowed 32x32 candidate pay the `interintra_cdf` session flag, and a
  non-wedge 32x32 II block still emits the `wedge_interintra` flag 0.
  - l7 entropy (`inter_symbols.{h,cpp}`, 3 new `.inc` extracts):
    `inter_interintra_cdfs_default.inc` (4 lines / 290 B),
    `inter_interintra_mode_cdfs_default.inc` (7 / 378) and
    `inter_wedge_interintra_cdfs_default.inc` (7 / 649) are the mechanical
    extracts of `cabac_context_model.c:375-391` into the `InterFc` families
    `interintra_cdf[BlockSize_GROUPS][CDF_SIZE(2)]`,
    `interintra_mode_cdf[BlockSize_GROUPS][CDF_SIZE(INTERINTRA_MODES)]` and
    `wedge_interintra_cdf[BLOCK_SIZES_ALL][CDF_SIZE(2)]` (`inter_symbols.h:267-269`;
    `initDefaultInterFrameContext` memcpy `inter_symbols.cpp:148-151`);
    `InterMbMi` gains `is_interintra_used` / `interintra_mode` /
    `use_wedge_interintra` / `interintra_wedge_index` (`inter_symbols.h:237-240`).
    `writeInterIntraBlock` (`inter_symbols.cpp:1189`; declared
    `inter_symbols.h:498`) mirrors `entropy_coding.c:5241-5269`: gate
    `enable_interintra_compound && is_interintra_allowed` (bsize 8x8..32x32,
    mode NEARESTMV..NEWMV, rf0 > INTRA, rf1 <= INTRA); write
    `interintra_cdf[group]` (2); if used `interintra_mode_cdf[group]` (4);
    if wedge-used (`wedge_params_lookup` bits > 0) `wedge_interintra_cdf
    [bsize]` (2) and, if used, `wedge_idx_cdf[bsize]` (16). New l7 test
    cases `test_inter_symbols.cpp:1931` (default rows) and `:1968` (13-case
    gate/symbol-walk matrix vs an independent oracle; no-symbol cases against
    an empty-writer flush baseline): +2 cases / +89 assertions. RED: compile
    C3861 `'writeInterIntraBlock': identifier not found` and C2039
    `'interintra_cdf'` / `'interintra_mode_cdf'` / `'wedge_interintra_cdf'`
    not members of `entropy::InterFc`. l7 103/103 / 97,676 (was 101/97,587).
  - l6 decision (`inter_decision.{h,cpp}`): `InterDecisionInput.enableInterintra`
    (`inter_decision.h:121`); `InterDecisionCand` / `MdCand` / `BlockModeInfo`
    carry the II fields (`inter_decision.h:160-163`); `applyMotionModeHeader`
    sets `seqHdr.enableInterintraCompound = 1` (`inter_decision.cpp:843-845`).
    `runInjection` for the TL leaf (`px == 0 && py == 0`) sets
    `nsCtrls.iiEnabled = 1`, `interIntraCfg = 1`, `wedgeModeSq/Nsq = 0`;
    fills `InterIntraSearchCtx` (bsize BLOCK_32X32, source origin,
    `interIntraModeFacBits`, `wedgeIdxFacBits[bsize]`, `useRdModel = 0` SSE
    arm, lambda 33,847, quantizer) and `nsDriverCtxt.ii`; calls
    `inter::initIiMasks()` (`:1541-1560`); `makeInjNsDrivers` now runs when
    `iiOn || (obmcOn && ov != 0) || warpedOn` (`:1857`) - the TL leaf has
    `ov = 0`, so the old `(obmcOn && ov != 0)` gate never bound the II
    callback; the builder binds only non-null carriers, so pre-P2-15b cells
    keep their exact driver set.
  - Top-left intra predictors: `fillIiIntraBuffers` (`:546`) builds the four
    precomputed luma predictors with `intra::buildIntraPredictors` at the
    picture origin, where every neighbour is unavailable: DC 128, V 127,
    H 129, SMOOTH from above 127 / left 129 / corner 128 (AV1 spec 7.11.2.2,
    reference `enc_intra_prediction.c:86-225`); the chroma `predictIntra`
    callback does the same for 16x16 planes. This is a deliberate deviation
    from the briefed "constant 128" simplification: constant 128 is exact
    only for DC, and the real unavailable-edge defaults keep the l6 search
    and the l19/decoder prediction exact for all four INTERINTRA_MODES.
    `predictInjected` / `interPredictCb` carry the II fields into the l17
    `interPrediction` (isInterintraUsed + the precomputed luma buffers /
    chroma callback); `interFastCostCb` projects `c.interintra_mode` /
    `c.use_wedge` / `c.interintra_wedge_index` instead of hardcoded zeros
    (`:1105-1110`); `buildTrace` / `fillClBlk` / `putGridLeaf` carry them on.
  - l6 rate bridge + emission: `inter_rate_bridge.cpp:97-99` replaces the
    `interintra_cdf` / `interintra_mode_cdf` / `wedge_interintra_cdf` uniform
    placeholders with real copies of the l7 default arrays.
    `InterSearchedLeafPlan` gains `isInterintraUsed` / `interintraMode` /
    `useWedgeInterintra` / `interintraWedgeIndex` / `enableInterintraCompound`
    (`inter_emission.h:120-124`); `fillSearchedLeafCarriers` sets
    `mb.ref_frame[1] = INTRA_FRAME` for an II block (`:158`),
    `writeSearchedInterGridLeaf` calls `writeInterIntraBlock` after the MV
    suffix and before the motion-mode block (`:545`). `encodeFrameInterQ`
    gains trailing `int interintraLevel = 0` (`pipeline.h:340`;
    `pipeline.cpp:2545`, assert `:2563`, plan field `:2990`): existing
    callers keep their bytes. New l6 `tests/test_p2_15_ii.cpp` (2 cases / 299
    assertions): `:178` replays the four dtrace8 rows on the blended-CS4
    fixture (`s1'(x,y) = (shifted + 128 + 1) >> 1`), `:241` is the
    enableInterintra=0 toggle. Chosen TL candidate 3: NEWMV mv (26,-4) packed
    -262118, pred (0,0), drl 0, is_interintra_used 1, interintra_mode DC 0,
    non-wedge, refs LAST/INTRA, cost 2,527,390; TR NEWMV (36,-6) pred (26,-4);
    BL/BR NEARESTMV (26,-4).
  - l19 adapter + artifact F2: `interPredictAdapter` gains the inter-intra arm
    (`inter_prediction_adapter.cpp:627-653`): after the plain single-ref
    prediction writes the inter part, `inter::combineInterintra` (the l17
    mode mask, not a hand blend) combines it with the top-left intra predictor
    per component mask (32x32 luma + 16x16 chroma; the same
    `intra::buildIntraPredictors` values as l6); only mode DC is emitted by
    this cell. `encodeSearchedInterIiFrame` (`forced_inter_driver.cpp:1180`;
    declared `forced_inter_driver.h:295`): frame 0 = CS4 S=32 keyframe; frame
    1 source = `(CS4 shift + 128 + 1) >> 1`; `decideInterGrid2x2` with
    `enableInterintra = 1` (`:1252`); oracle pins the four leaves above;
    `encodeFrameInterQ(..., 0 motionModeLevel, 0 ifsLevel, 1 interintraLevel)`
    (`:1301`); header `enableInterintraCompound = 1`, `interpolationFilter =
    0` (`:1314-1315`); TU = `assembleTwoFrameTUv6`. New
    `tests/test_p2_15b_ii_artifact.cpp` (1 case / 413 assertions, `:94`):
    TU == committed F2, SPS/header byte pins, decision oracle, recon ==
    committed raw; RED before generation: `REQUIRE(readFileBytes("...obu..."))`
    false.
  - Artifact F2: `structural_inter_search64_interintra.obu` (333 B, sha256
    18A08D8EB5466756EFA54012A2B6AEAC9A04507305AA995756A986EF7F520896) +
    `inter_search64_interintra_recon.raw` (12,288 B, sha256
    E2DAA33711FFC93723102208EF298439AE35E2CED7CBA8FB851C0E1AD7DBE2AA; F0
    CS4 recon Y/U/V + F1 inter-intra recon Y/U/V). TU layout: TD (2 B, 0..1)
    + SPS (11 B, 2..12: 0x0a 0x09 + payload `00 00 00 02 af ff 9c 30 21`;
    payload byte 6 at offset 10 = 0x9c = enable_interintra_compound, byte 7
    at 11 = 0x30) + CS4 key OBU (152 B, 13..164: 0x32 + uleb 149 + 149-byte
    payload) + TD (2 B, 165..166) + inter OBU (166 B, 167..332: 0x32 + uleb
    `a3 01` = 163 + 163-byte payload; 11-byte V6 header at 170..180
    `30 e0 20 00 00 43 64 00 00 00 80` = regular filter, allow_high_precision
    1, motion-mode flags 0; 152-byte tile at 181..332).
    `tools/verify_decode4.ps1 -InterSearchII 64` (script 1,094 -> 1,170
    lines, 54,154 -> 58,152 B): ffmpeg 8.0.1 on PATH exit 0, 12,288 B = 2
    frames, 6/6 planes 0 differing vs the committed raw (re-run live at this
    docs pass); libaom-av1 cross-decode 12,288 B, 0/12,288 (commit message).
    The 20 earlier `.obu` and 9 earlier raws are byte-identical (21 `.obu` +
    10 recon raws after F2).
  - G2 rows (`main_rdo.c`): no `extract_rdo.ps1` / `rdo_shims.h` /
    `svt_rdo_gen.c` edit; `main_rdo.c` 169,183 -> 176,433 B / 3,234 -> 3,374
    lines (+140) appends `dt8_emit` :2683 and `emit_inter_grid_ii_decision`
    :2745 at :2663-2800 (after the P2-15a `dtrace7` rows; before the Section
    15 banner, now `:2801-2802`; called `:3372`; anchors at `e75d75b`). 4
    `dtrace8` rows at 6,583-6,586 (layout: `dtrace8 leaf lambda nc meMv
    meFpMv meSad modeCtx refMvCount ov` + w0..w3 + nrc0..nrc7 + 14-token
    candidates `mode rf0 rf1 mv0 pred0 drl mm npr filt iiUsed iiMode useWedge
    iiWedge luma` x nc + `chosen` + costs x nc; 83/53/53/53 tokens; nc
    4/2/2/2 = 10 candidates). The compiled-SVT `svt_aom_inter_fast_cost` runs
    with `g_scs.seq_header.enable_interintra_compound = 1`, regular filter
    and the real default II CDF tables; compiled-SVT and port costs match on
    all 10: leaf 0 99,606,037 / 4,438,930 / 101,536,545 / 2,527,390; leaf 1
    102,245,510 / 101,195,302; leaf 2 93,273,222 / 123,350,874; leaf 3
    254,376,308 / 324,473,532; chosen 3/1/0/0. TL nc4 = 2 ordinary + 2 II
    twins (NEARESTMV (0,0) and NEWMV (26,-4)); TR/BL/BR nc2 with no II
    candidates. `expected_rdo.txt` 664,574 -> 665,380 B / 6,582 -> 6,586
    lines (+4 rows; the 664,574-byte `51e0ab7` prefix is byte-identical;
    sha256 848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F;
    live re-run at this docs pass: 665,380 B / same sha256 / diff 0).
  - RED / mutations (M1-M4): M1 `writeInterIntraBlock` forces
    `is_interintra_used` 0 -> l19 `REQUIRE(tuSize == artifact.size())` fails;
    mutated stream dumps 332 B (vs 333); ffmpeg decodes 12,288 B with F1
    1,536/12,288 bytes differing from the committed raw (first at 6,144 = F1.Y
    start); M2 driver SPS `enable_interintra_compound` forced 0 -> l19 TU
    byte compare fails; mutated stream 333 B; libdav1d "Invalid data found
    when processing input", output 6,144 B = F0 only; M3
    `fillIiIntraBuffers` intrapred 128 -> value change (`iiIntraBuf[j][0] ^=
    1`) -> l6 dtrace8 replay fails; TL II candidate luma 13,872 vs 13,808 and
    fast cost 2,527,390 vs 2,519,198 (also the chosen-cost check); M4 l19
    adapter II blend arm disabled -> l19 `REQUIRE(tuSize == artifact.size())`
    fails; mutated stream 350 B; ffmpeg 12,288 B with F1 1,536/12,288
    differing (first at 6,144). Sources restored byte-identically; F2 hashes
    rechecked. The l6 dtrace8 replay and the l19 artifact test pass on first
    build after generation and are proven discriminating by M3 and M1/M2/M4;
    the TDD RED evidence for this slice is the l7 compile RED and the l19
    artifact-missing RED.
  - Counts: l5 221/221 / 102,080 (untouched); l17 201/201 / 165,833
    (untouched); l6 386/386 / 555,030 (+2 cases / +299); l8 43/43 / 7,246
    (untouched); l16 363/363 / 7,066,398 (untouched); l18 151/151 /
    1,411,203 (untouched); l7 103/103 / 97,676 (+2 / +89); l19 28/28 / 84,027
    (+1 / +413); full ctest 20/20 @ 373.69 s (commit-message time); GATE
    442 / 920,805 B diff 0 (live re-run at this docs pass: 920,805 B, sha256
    8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B, diff
    0); `expected_p2search` 60,034 B / 665 rows diff 0 (live re-run: 60,034
    B, sha256 1873FD26...025959, diff 0); artifacts 20 -> 21 `.obu` and
    9 -> 10 recon raws.
  - Deviations: inter-intra is wired for the top-left 32x32 leaf only
    (artifact-F2 cell); TR/BL/BR inter-intra needs current-frame reconstructed
    neighbour arrays the l6 decision state does not carry - those leaves have
    no II candidates and still emit session flag 0. Non-wedge only
    (`wedgeModeSq/Nsq = 0`, `use_wedge_interintra = 0`); the wedge mask family
    (`inter_prediction.c` wedge masks, ~700 lines) and the wedge-arm G2 row
    remain the named P2-15b gaps; F2 emits the `wedge_interintra` flag 0 and
    the `wedge_idx` writer path is covered by l7 tests only. The l6/l19 top-left
    intra predictors use the exact AV1 unavailable-edge defaults (DC 128 /
    V 127 / H 129 / SMOOTH 127-129) instead of the briefed constant 128; the
    emitted cell selects DC, where both agree; non-DC modes are exact at the
    origin only (any future off-origin II block needs real neighbour arrays).
    II injection runs for the two simple-translation candidates of the TL
    leaf (NEARESTMV and NEWMV); the fixture's blended source makes the NEWMV
    II twin win; the wedge/NEWMV-pred variants and an IFS+II combined header
    are not exercised. Single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, 64x64
    one tile; the II candidate's inter part uses the plain single-ref
    prediction; no hbd arm. TR's chosen NEWMV predicts from the TL MV
    (26,-4); BL/BR choose the inherited NEARESTMV (26,-4); BL/BR NEWMV
    candidates (16,-28) lose. modeCtx 0/50/50/84, ov 0/1/1/2, modes
    16/16/13/13. Next: P2 close (P2-16), then P3 full RD.

- P2 CLOSE summary at `e75d75b` (P2-15b `e75d75b`; P2 series `cd0e086`
  (`4b15189^`) .. `e75d75b` = 56 commits; P2-16 close is the Lead's close
  record + roadmap update `docs/p2_close_2026-12-17.md`, not a code commit;
  a separate P2-15b docs commit carries these three docs and touches no
  code, generator or golden): main GATE 442/442 lines / 920,805 B diff 0
  (sha256 8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B;
  live re-run at this docs pass: 920,805 B / same sha256 / diff 0);
  golden_p2search 665 rows / 60,034 B diff 0 (sha256
  1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959; live
  re-run: 60,034 B / same sha256 / diff 0); expected_rdo 6,586 lines /
  665,380 B (sha256
  848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F; 4
  `dtrace8` rows at 6,583-6,586; exact byte-prefix chain 663,938 -> 664,574
  -> 665,380; live re-run at this docs pass: 665,380 B / same sha256 / diff
  0; the 664,574 B P2-15a snapshot is an exact prefix); l5_motion 221/221 /
  102,080 (untouched, P2-14a count); l17_inter 201/201 / 165,833 (untouched,
  P2-14b count; live re-run: 201/201 / 165,833); l6_pipeline 386/386 /
  555,030 (P2-15b filter 2/2; live re-run: 386/386 / 555,030 and P2-15b
  filter 2/2 cases / 299 assertions); l8_bitstream 43/43 / 7,246 (untouched;
  live re-run: 43/43 / 7,246); l16_rdo 363/363 / 7,066,398 (untouched);
  l18_picmgmt 151/151 / 1,411,203 (untouched); l7_entropy 103/103 / 97,676
  (P2-15b filter 2/2; live re-run: 103/103 / 97,676 and filter 2/2 cases /
  89 assertions); l19_encoder 28/28 / 84,027 (P2-15b filter 1/1; live
  re-run: 28/28 / 84,027 and filter 1/1 case / 413 assertions); ctest 20/20
  passed, 373.69 s at `e75d75b` (commit-message time; full ctest not re-run
  at this docs pass). 21 committed `.obu` artifacts (9 keyframe
  geometry/color + 12 inter; F2 is the 12th inter) and 10 recon raws; 21
  decode gates (9 geometry/color + 12 inter; `-InterSearchII 64` re-ran live
  at this docs pass: exit 0, 12,288 B, 2 frames, 6/6 planes content-1:1
  under ffmpeg 8.0.1; libaom-av1 cross-decode 0/12,288 per the commit
  message). P2 series measurements (measured; `cd0e086` .. `e75d75b`): 56
  commits; `src/` +26,227 / -228 lines across 119 files; NON-TEST `src/`
  +12,370 / -199 lines across 61 files by layer: l6_pipeline 4,601, l16_rdo
  2,620, l19_encoder 2,214, l5_motion 1,239, l17_inter 1,096, l8_bitstream
  304, l7_entropy 294, l18_picmgmt 2; TESTS `src/` +13,857 / -29 lines across
  58 files; expected_rdo 371,537 -> 665,380 B / 5,111 -> 6,586 lines (P2
  start `cd0e086` through `e75d75b`); the P2 reference-port floor estimate
  was ~4,100 nb (band 4,000-4,400; itemization estimate for reference
  bodies) vs measured non-test `src/` added 12,370 lines (includes wiring,
  adapters, headers, comments and test fixtures; not a coverage-rubric nb
  count, and no ledger move is claimed). P2 is CLOSED (P2-1..P2-16; P2-15b
  is the last code slice, P2-16 is the Lead's close record/roadmap update).
  Still no C ABI/CLI/y4m/IVF and no full RD. Next: P3 full RD (full-RD
  decision loop + rate-control integration; see
  `docs/p2_close_2026-12-17.md` section 6 and
  `docs/production_program_2026-12-17.md`); then P4/P5 stream/filters and
  CLI/C ABI.

- P2 summary counts at `51e0ab7` (P2-15a `51e0ab7`; the P2-15a docs commit
  `a1814d1` carries the eight other docs and touches no code, generator or
  these three docs): main GATE 442/442 lines / 920,805 B diff 0 (sha256
  8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B; live
  re-run at this docs pass: 920,805 B / same sha256 / diff 0);
  golden_p2search 665 rows / 60,034 B diff 0 (sha256
  1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959; live
  re-run: 60,034 B / same sha256 / diff 0); expected_rdo 6,582 lines /
  664,574 B (sha256
  D60A23D93294E5F7E5423CBA263D6711074ECD4A9E414A05A7181EB7EE1F73F1; 4
  `dtrace7` rows at 6,579-6,582; exact byte-prefix chain 663,938 -> 664,574;
  live re-run at this docs pass: 664,574 B / same sha256 / diff 0; the
  663,938 B P2-14b snapshot is an exact prefix); l5_motion 221/221 / 102,080
  (untouched, P2-14a count); l17_inter 201/201 / 165,833 (untouched, P2-14b
  count); l6_pipeline 384/384 / 554,731 (P2-15 filter 2/2; live P2-15 filter
  at this docs pass: 2/2 cases / 265 assertions); l8_bitstream 43/43 / 7,246
  (P2-15 filter 1/1; live: 1/1 case / 77 assertions); l16_rdo 363/363 /
  7,066,398 (untouched); l18_picmgmt 151/151 / 1,411,203 (untouched);
  l7_entropy 101/101 / 97,587 (untouched); l19_encoder 27/27 / 83,614
  (P2-15 filter 1/1; live: 1/1 case / 292 assertions); ctest 20/20 passed,
  373.93 s at `51e0ab7` (commit-message time; full ctest not re-run at this
  docs pass). 20 committed `.obu` artifacts (9 keyframe geometry/color + 11
  inter; F1 is the 11th inter) and 9 recon raws; 20 decode gates (9
  geometry/color + 11 inter; `-InterSearchF 64` re-ran live at this docs
  pass: exit 0, 12,288 B, 6/6 planes content-1:1 under ffmpeg 8.0.1). P2-15a
  landed IFS (l8 SPS/header flags, l6 IFS_MDS0 + emission, `dtrace7`, artifact
  F1, `-InterSearchF 64`). P2-15b inter-intra NOT landed: F2 must be a
  top-left 32x32 leaf (inter-intra is not signalable on 64x64, see the
  P2-15a bullet). Still no C ABI/CLI/y4m/IVF and no full RD. Next: P2-15b
  inter-intra, P2-16 close.

- P2 summary counts at `47a36bb` (P2-14b `47a36bb`; a separate P2-14b
  docs commit carries the eight other docs and touches no code, generator or
  these three docs): main GATE 442/442 lines / 920,805 B diff 0
  (sha256 8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B);
  golden_p2search 665 rows / 60,034 B diff 0 (sha256
  1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959);
  expected_rdo 6,578 lines / 663,938 B (sha256
  5DE2B78C4F49BAB2DFFF4CB7C90DDB8B81A756B840B6376ABD8DD12EA13CCD33; 1 `gmrot`
  row at 6,574 and 4 `dtrace6` rows at 6,575-6,578; exact byte-prefix chain
  661,202 -> 662,336 -> 663,011 -> 663,938; live re-run at this docs pass:
  663,938 B / same sha256 / diff 0); l5_motion 221/221 / 102,080 (untouched, P2-14a
  count); l17_inter 201/201 / 165,833 (new gm cost/upscale cases; live
  P2-14b filter at this docs pass: 2/2 cases / 15 assertions); l6_pipeline
  382/382 / 554,466 (P2-14b filter 2/2; live P2-14b filter at this docs
  pass: 2/2 cases / 376 assertions); l8_bitstream 42/42 / 7,169 (live
  P2-14b filter at this docs pass: 1/1 case / 46 assertions); l16_rdo
  363/363 / 7,066,398 (untouched); l18_picmgmt 151/151 / 1,411,203
  (untouched); l7_entropy 101/101 / 97,587 (untouched); l19_encoder 26/26 /
  83,322 (P2-14b filter 1/1; live P2-14b filter at this docs pass: 1/1 case
  / 1,813 assertions); ctest 20/20 passed, 375.10 s at `47a36bb`
  (commit-message time; full ctest not re-run at this docs pass). 19
  committed `.obu` artifacts (9 keyframe geometry/color + 10 inter; E2 is the
  10th inter) and 8 recon raws; 19 decode gates (9 geometry/color + 10
  inter; `-InterSearchG2 64` re-ran live at this docs pass: exit 0, 12,288 B,
  6/6 planes content-1:1 under ffmpeg 8.0.1). P2-14b landed ROTZOOM global
  motion + shear-quad GLOBALMV (the l17 gmGetParamsCost/upscaleWmParams
  transcription fix, the l19 nontrans-GLOBALMV warp arm, the l8 19-byte V6
  header + scrub[256] fix, dtrace6, artifact E2, `-InterSearchG2 64`). Still
  no C ABI/CLI/y4m/IVF and no full RD. Next: P2-15 artifact F (inter-intra +
  IFS; may carry wedge-mask extraction/G2 row), P2-16 close.

- P2 summary counts at `b19692f` (P2-13b `2fe6b64` + P2-14a `b19692f`; the
  docs commit `495b8d3` is the P2-13b/P2-14a code-state docs commit for the
  eight other docs and touches no code, generator or these three docs):
  main GATE 442/442 lines / 920,805 B diff 0 (live re-run at this docs pass:
  920,805 B, sha256 8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B,
  byte-identical); golden_p2search 665 rows / 60,034 B diff 0 (live re-run:
  60,034 B, sha256 1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959,
  byte-identical); expected_rdo 6,573 lines / 663,011 B (sha256
  7A71446C4FD2BB3F11C7480E7EB5D927A9D236F85C93F53E5C2960E22F5F1C16; 4
  `dtrace4` rows at 6,566-6,569 and 4 `dtrace5` rows at 6,570-6,573; exact
  byte-prefix chain 661,202 -> 662,336 -> 663,011; live re-run: 663,011 B,
  same sha256, diff 0); l5_motion 221/221 / 102,080 (live); l8_bitstream
  41/41 / 7,123 (live); l6_pipeline 380/380 / 554,090 (live; P2-13 filter
  4/4 / 764; P2-14 filter 2/2 / 312); l16_rdo 363/363 / 7,066,398 (live;
  untouched); l17_inter 199/199 / 165,818 (live; untouched); l18_picmgmt
  151/151 / 1,411,203 (live; untouched); l7_entropy 101/101 / 97,587 (live;
  untouched); l19_encoder 25/25 / 81,509 (live; P2-13 filter 2/2 / 12,954;
  P2-14 filter 1/1 / 1,726); ctest 20/20 passed, 373.93 s at `2fe6b64` and
  374.82 s at `b19692f` (commit-message times; full ctest not re-run at
  this docs pass). 18 committed `.obu` artifacts (9 keyframe geometry/color
  + 9 inter) and 7 recon raws; 18 decode gates (9 geometry/color + 9 inter;
  the two new ones `-InterSearchW 64` and `-InterSearchG 64` plus the seven
  earlier inter gates re-ran live at this docs pass: exit 0, 12,288 B,
  content-1:1 under ffmpeg 8.0.1; libaom-av1 cross-decode for D2 12,288 B F1
  0/6,144 and for E 12,288 B 0/12,288). P2-13b landed warped motion
  (wm_level 1 controls, init_wm_samples, P2-8 wm refinement/bridge, 3-symbol
  motion_mode_cdf, WARPED prediction, artifact D2, `-InterSearchW 64`);
  P2-14a landed frame-level GM estimation (gm_level 4 / MV_8x8
  correspondence) + GLOBALMV injection/emission (artifact E,
  `-InterSearchG 64`), with the l5 convertToParams floor fix and the GM
  header write. Still no C ABI/CLI/y4m/IVF and no full RD. Next: P2-14b
  (ROTZOOM/AFFINE GLOBALMV prediction + decode; GLOBAL_GLOBALMV/compound),
  P2-15 artifact F (inter-intra + IFS; may carry wedge-mask extraction/G2
  row), P2-16 close.

- P2 summary counts at `3c74270` (P2-13a `3c74270`; the docs commit
  `e0b794f` before it added the P2-12c/12d/c2/e provenance to these three
  docs and `68de420` updated the six other docs; neither touches code or a
  generator): main GATE 442/442 lines /
  920,805 B (diff 0; live re-run at this docs pass: 920,805 B, sha256
  8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B,
  byte-identical); golden_p2search 665 rows / 60,034 B (diff 0; live re-run
  byte-identical, sha256 1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959);
  expected_rdo 6,565 lines / 661,202 B (sha256 297C3CF9...BA01D4; 4
  `dtrace3` rows appended at 6,562-6,565; first 660,376 bytes byte-identical;
  live re-run byte-identical); l8_bitstream 41/41 cases / 7,123 assertions
  (+1 case / +199; live); l6_pipeline 376/376 cases / 553,351 assertions (+2
  cases / +232; live re-run with CUDA v12.2 bin on PATH; source count 376);
  l16_rdo 363/363 / 7,066,398 (live; one-line `inter_search.cpp` fix, no
  test change); l17_inter 199/199 / 165,818 (live; reconfigured build; no
  l17 source change; audit follow-up closed - see the P2-12c2 note and
  `docs/provenance.md`); l18_picmgmt 151/151 / 1,411,203 (live; untouched);
  l19_encoder 23/23 cases / 73,290 assertions (+1 case / +6,461; live);
  l5_motion 220/220 / 102,074 and l7_entropy 101/101 / 97,587 (untouched; l5
  exe not re-run at this docs pass); ctest 20/20 passed @ 373.26 s
  (commit-message time; not re-run at this docs pass). 16 committed `.obu`
  artifacts (the 15 earlier byte-identical + artifact D 272 B) and 5 recon
  raws (4 earlier byte-identical + 6,144 B OBMC raw); 16 decode gates (9
  geometry/color + 7 inter incl. the new `-InterSearchO 64`; the earlier 15
  were verified under ffmpeg 8.0.1 on PATH and the new one re-ran live at
  this docs pass: exit 0, 12,288 B, 2 frames, 6/6 planes content-1:1;
  libaom-av1 cross-decode 12,288 B, F1 0/6,144). P2-13a landed the l8 v6
  header/SPS primitives, the l6 OBMC decision/emission wiring + `dtrace3`
  rows, the l19 OBMC prediction arm and driver, artifact D, and the
  `-InterSearchO 64` gate; it fixed five wiring defects (l16 USE_8_TAPS, l6
  `refFrame[1]` -1, l6/l17 component-mask translation, 16-px reference
  border, TUv6 V6 routing). OBMC only; warped (P2-13b) NOT landed. Still no
  C ABI/CLI/y4m/IVF and no full RD. Next: P2-13b warped motion, P2-14
  artifact E (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16
  close.

- P2 summary counts at `c19fbc4` (P2-12c `440d4ce` + P2-12d `fe87e45` +
  P2-12c2 `c19fbc4`; the `556f43b` docs commit is the P2-12c/12d code-state
  docs commit for `AGENTS.md` / `README.md` / `docs/decode_conformance.md` /
  `docs/gap_itemization_2026-12-17.md` /
  `docs/p2_m2_searched_me_design_2026-12-17.md` /
  `docs/production_program_2026-12-17.md` / `docs/project_status.md` /
  `docs/todo.md` and touches no code, generator or these three docs): main
  GATE 442/442 lines / 920,805 B (diff 0, unchanged); golden_p2search 665
  rows / 60,034 B (diff 0, unchanged); expected_rdo 6,561 lines / 660,376 B
  (sha256 08E16982...4DF8DD; live re-run byte-identical at this docs pass;
  since `6257c43` the appended/normalized rows are 3 `uni_dflt_cdf` + 5
  `uni_crt_dflt` + 3 `uni_dflt_rate` + 5 `uni_crt_rate` + 16 `uni_refbits` +
  `cmp` 17 + 10 `pi_seg`, and 567 existing rows re-baselined by P2-12c; the
  first 659,338 bytes are a prefix of the 659,841 file and the first 659,841
  bytes are a prefix of the 660,376 file); l16_rdo 363/363 cases / 7,066,398
  assertions (+2 cases / +147; P2-12d and P2-12c2 touched no l16 source or
  test); l6_pipeline 374/374 cases (source count; messages report 552,980
  assertions at `440d4ce`; P2-12d's row-17 replay adds 139 assertions ->
  553,119 derived at `fe87e45`/`c19fbc4`, not re-measured because the l6
  exe does not start in this build tree, 0xC0000135); l17_inter: 199 cases
  in source at `c19fbc4` (198 + the new `pi_seg` case; the messages' 198/198
  / 165,666 is the stale-exe count and does NOT include the new case, which
  contributes 152 assertions -> 165,818 derived; see the measured
  discrepancy note below); l19_encoder 22/22 cases / 66,829 assertions (+1
  case / +6,519 for artifact C2; live filtered `P2-12*` run at this docs
  pass: 2 cases / 13,038 assertions); l7_entropy 101/101 / 97,587 and
  l8_bitstream 40/40 / 6,924 (both untouched by P2-12c/d/c2); ctest 20/20 @
  376.80 s at `440d4ce`, 373.76 s at `fe87e45` and 373.60 s at `c19fbc4`
  (commit-message times; not re-run at this docs pass). 15 committed `.obu`
  artifacts (14 old byte-identical + 219 B artifact C2) and 4 recon raws (3
  old byte-identical + 6,144 B masked raw); all 15 decode gates green (9
  geometry/color + 6 inter incl. the new `-InterSearchM 64`, which re-ran
  live at this docs pass: exit 0, 18,432 B, 9/9 planes; libaom-av1
  cross-decode 18,432 B / 0 differing). P2-12c fixed the `UNIDIR_COMP_REFS`
  defect and re-baselined `expected_rdo`; P2-12d landed the decoded
  masked-compound artifact C2 + `cmp` 17 + `-InterSearchM 64`; P2-12c2
  added the compiled-SVT DIFFWTD `mask_type` oracle (`pi_seg` 10 rows) + the
  l17 replay. FLAGGED AT `440d4ce`, NOT FIXED at `556f43b`: at `556f43b`
  `src/l18_picmgmt/cdfavg.h:62` defined `UNIDIR_COMP_REFS = 9` (comment
  "BWDREF_ALTREF_FRAMES + 1") and its `uni_comp_ref_cdf` at `:165` was
  `[3][8][3]` vs the reference `[3][3][3]`, so l18 `avg_cdf_symbols`
  averaged 8 columns of which 5 were never CDF-filled;
  `TOTAL_UNIDIR_COMP_REFS` (9) was conflated with `UNIDIR_COMP_REFS` (4);
  l7 `inter_symbols.h:122` already had 4. RESOLVED in P2-12e `092d933`
  (follows `556f43b`): `cdfavg.h:62` 9 -> 4, `:166` `[3][3][3]` (144 -> 54
  B), plus the `test_encdec.cpp` dimension pin (see the P2-12e bullet
  above). Next: P2-13 artifact D (OBMC + warped motion), P2-14 artifact E
  (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16 close.
  - NOTE (measured discrepancies at `c19fbc4`/`fe87e45`): (1) the l17
    `TEST_CASE` count in source is 199 at `c19fbc4` (198 at `6257c43` plus
    `test_p2_12c_mask_golden.cpp`'s one case), and the new case contains 152
    assertions (15 checks per row x 10 rows + 2 `REQUIRE`s) if all pass, so
    a build that links the new case should report 199/199 / 165,818. The
    `c19fbc4` message reports 198/198 / 165,666, and the live
    `build/src/l17_inter/Release/av1_l17_inter_tests.exe` (16:27:11) indeed
    lists 198 cases, does not list `golden pi_seg`, and reports 198/198 /
    165,666; its generated `av1_l17_inter_tests.vcxproj` does not mention
    the new file (the `test_p2_12c_mask_golden.obj` exists in the build tree
    at 16:25:49, so CMake was not re-run before the reported GREEN/ctest).
    The RED run (`1 case | 0 passed | 1 failed`) came from an executable
    that did include the case. Recorded, not silently: the new case's GREEN
    counts are derived (199 / 165,818), not measured, and a reconfigure +
    rebuild + l17/ctest re-run is a follow-up. (2) l6: the `fe87e45` and
    `c19fbc4` messages repeat `374/374 / 552,980` from `440d4ce`, but P2-12d
    extends the `cmp` replay from 5 to 6 rows, adding 139 assertions
    (4 per-row + 7 x 15 candidate checks + 1 `numCands` + 7 x 4 rate checks +
    1 argmin check) -> 553,119 derived; the l6 exe does not start in this
    build tree (0xC0000135), so this is derived, not measured. (3) the
    `440d4ce` message cites the rate-bridge RED at `:69`; the REQUIRE is at
    `:70` (`:69` is `loadSection16("uni_crt_rate ")`). (4) "first change at
    line 5124 `sr_inter_swi`" in the P2-12b/12c messages is the 0-based row
    index; the measured first changed 1-based line is 5,125. (5) "pre-P2-12c
    prefix byte-identical" for `svt_rdo_gen.c` holds for all lines, with a
    192,789-of-192,790-byte common prefix (the old trailing blank line is
    the separator); the same holds at P2-12c2 (193,199 of 193,200 B).
    CLOSED at `3c74270` (P2-13a): the reconfigured build reports l17
    199/199 / 165,818 and l6 376/376 / 553,351, both live re-run at this
    docs pass (the l6 exe needs the CUDA v12.2 `bin` on PATH; without it it
    exits 0xC0000135). No separate fix commit was needed; P2-13a's own two
    l6 cases (+232 assertions) bring the derived 553,119 to 553,351 exactly.
- G2 `golden_rdo` P2-12a/P2-12b update (`a288161`, `6257c43`). The P2-12a
  block is labeled `// Section 15 (P2-12a): multi-reference + compound
  oracle rows (artifact C)` (`main_rdo.c:1974` at `a288161` and `6257c43`)
  and is appended after the P2-11 grid rows, so the pre-P2-12 golden prefix
  stayed byte-identical; `extract_rdo.ps1`, `rdo_shims.h` and
  `svt_rdo_gen.c` are unchanged (28,684 B / 361 lines, 48,506 B / 986
  lines and 192,790 B / 4,085 lines):
  - P2-12a (`a288161`): `main_rdo.c` 104,386 -> 121,135 B / 1,990 -> 2,297
    lines (+16,749 B / +307 lines; `git diff --numstat` +307) adds
    `refs_emit` (:2115), `cmp_emit` (:2148) and `emit_inter_refs_compound`
    (:2226; called last in `main()` at :2295; anchors at `a288161`, the call
    is :2315 at `6257c43`): 12 `refs` rows (cases 0-11 =
    4 above/left neighbour-state pairs x 3 nrc fixtures;
    `estimate_ref_frame_type_bits` for LAST, BWDREF and the BIDIR compound
    type 8 + `estimate_ref_frames_num_bits` over the 3-entry list; 29
    tokens each) and 4 `cmp` rows (cases 12-15, 15 candidates each, 330
    tokens each: `svt_aom_inter_fast_cost` + `get_compound_mode_rate`;
    case 12 state 0 (no neighbour), case 13 state 3 (compound neighbours),
    case 14 masked compound off, case 15 BLOCK_8X8). NOTE: the P2-11 bullet
    above calls `emit_inter_grid_decision` Section 15; measured at
    `0f7e725` the file has no Section 15 banner there - the P2-11 function
    is appended after Section 14, and the `Section 15` banner is P2-12a's
    (the 4 `dtrace2` rows are the rows immediately before it).
  - P2-12b (`6257c43`): `main_rdo.c` 121,135 -> 122,713 B / 2,297 -> 2,317
    lines (+1,578 B / +20 lines; `git diff --numstat` +20) adds the
    artifact-C frame-2 cell after the four P2-12a `cmp` rows: case 16,
    BLOCK_64X64, 7 candidates, 178 tokens; a hybrid row as `dtrace` case 0
    (candidate list + lumaFastDist measured on the port driver; costs/rates
    compiled-SVT):
    - cand 0: NEARESTMV LAST, MV (0,0), lumaFastDist 3,711,680, fastCost
      475,265,399, lumaRate 2,577, compoundRate 0.
    - cand 1: NEARESTMV BWDREF, MV (0,0), dist 3,720,592, cost 476,441,568,
      lumaRate 3,113, compoundRate 0.
    - cand 2: NEAREST_NEARESTMV LAST+BWDREF AVERAGE (group 0), MV
      (0,0)/(0,0), dist 0, cost 274,676, lumaRate 4,155, compoundRate 153.
    - cand 3: NEAREST_NEARESTMV LAST+BWDREF DIFFWTD (group 1, mask type 0),
      MV (0,0)/(0,0), dist 348,496, cost 44,987,407, lumaRate 5,747,
      compoundRate 1,745.
    - cand 4: NEW_NEARESTMV LAST+BWDREF AVERAGE (group 0), MV (8,6)/(0,0),
      dist 318,656, cost 41,516,009, lumaRate 11,013, compoundRate 153.
    - cand 5: NEW_NEARESTMV LAST+BWDREF DIFFWTD (group 1, mask type 0), MV
      (8,6)/(0,0), dist 530,288, cost 68,710,148, lumaRate 12,605,
      compoundRate 1,745.
    - cand 6: NEWMV LAST, MV (8,6), dist 3,024,288, cost 387,593,630,
      lumaRate 7,333, compoundRate 0.
    DIFFWTD candidates 3/5 carry compoundRate 1,745 (group-1: comp_group_idx
    + 1 mask literal; no compound_type symbol at 64x64 because wedge is not
    signalable); average candidates 2/4 carry 153. The strict-< first-min
    argmin over the fast costs selects candidate 2 (cost 274,676); no chosen
    token is emitted in the row - the replay and the l19 trace compute it.
  - `expected_rdo.txt` guard: 652,752 B / 6,501 -> 657,717 B / 6,517 (P2-12a:
    +4,965 B / +16 rows) -> 658,222 B / 6,518 (P2-12b: +505 B / +1 row). The
    first 652,752 bytes and the first 657,717 bytes both compare equal from
    the git blobs (measured), so every pre-P2-12 line is byte-identical.
    sha256 c15caa70...1b4c45 -> BBC1BEA9D2A7239DDCEEB5073546D58CA9AB87B5281C85082354D5BA64D61816
    (P2-12a) -> 5675722A4420BD882F8DC4CE9D106FB91FDFC645D736D53281CEE868263A23BC
    (P2-12b; the `6257c43` blob, live at the docs pass). Row
    lines: `refs` 0-11 at 6,502-6,513 and `cmp` 12-16 at 6,514-6,518 (cmp 16
    is line 6,518); an `refs` row is 29 tokens and a 15-candidate `cmp` row
    330 tokens. `golden_rdo` rebuilt diff 0 in `a288161`; the lead
    re-verified at `6257c43` `golden_rdo` 658,222 B / 6,518 lines / diff 0
    and the 652,752-byte prefix byte-identical (`db51c9e` message). This
    docs pass re-measured the blobs/prefixes/sha256/row layout, not the
    generator exe.
  - Replay: `src/l6_pipeline/tests/test_p2_12_compound.cpp` (new in P2-12a:
    2 cases; `refs` 12 rows at 29 tokens each; `cmp` 5 rows; case 16's
    strict-< argmin == 2 with chosen cost 274,676 and compoundRate 153; 372
    assertions at `a288161`, 408 at `6257c43`). P2-12b's artifact C case is
    `src/l19_encoder/tests/test_p2_12_compound_artifact.cpp` (1 case / 6,519
    assertions: TU == committed artifact; frame-2 trace == `cmp` 16 row
    including all 7 candidates' fields; recon == committed raw). l7 added 3
    cases (`test_inter_symbols.cpp`: default compound/wedge CDF rows,
    `writeCompoundMode` walk vs oracle, no-second-reference no-op + wedge
    sign/mask bit widths); l8 added 3 cases (`test_bitstream.cpp`: header v5
    == v4 for the v4 params + field bit offsets, masked SPS == multi SPS
    plus one bit, three-frame TU v5 assembly).
  - Artifact C: `src/l8_bitstream/tests/goldens/
    structural_inter_search64_compound.obu` (218 B, sha256
    5EA64EAC6C82E41324243C27263EB6D8EC1DDA6976DBF9D5D09625EE0867F1EF) and
    `inter_search64_compound_recon.raw` (6,144 B, sha256
    F1B7E76BF64E1D54F9789347E3656543F762A509275769D372E9DEB63A77771F) are
    committed l8/l19 goldens, not GATE lines: a 3-frame v5 stream (TD +
    SPS multi with enable_masked_compound=1 and jnt off + key OBU v3 + TD +
    inter1 OBU v5 + TD + inter2 OBU v5). Frame 0 = CS4 c32 keyframe (slot
    0); frame 1 = CS4 shifted down 4 rows, searched single-ref LAST (NEWMV
    mv (4,-32), pred (0,0), drl 0), reference_mode SELECT, refresh 0x02
    (slot 1); frame 2 = source is the 50/50 rounded average of the f0/r1
    recons, ref list {LAST=r1 slot 1, BWDREF=f0 slot 0, LAST+BWDREF},
    ref_dpb LAST=1 / BWDREF=0, refresh 0x04, chosen candidate 2. The
    decisions are pinned by `cmp` case 16 (frame 2) and `dtrace` case 0
    (frame 1), the stream by the l19 artifact test and the
    `tools/verify_decode4.ps1 -InterSearchC 64` nine-plane gate (ffmpeg
    8.0.1: 18,432 B = 3 frames, 9/9 planes byte-exact; libaom-av1
    cross-decode 18,432 B, 0 differing), and `verify_decode4.ps1` grew
    464 -> 577 lines (+114 / -1 from `0f7e725`, `git diff --numstat`).
  - Named deviations: `cmp` case 16 is hybrid (candidate list + lumaFastDist
    from the port driver; costs/rates compiled-SVT); artifact C's decoded
    block is COMPOUND_AVERAGE (group 0) - the two DIFFWTD candidates are
    injected, mask-picked (mask type 0) and fast-costed but lose on the
    average-of-recons source (dist 0); group-1 symbol emission and the
    masked prediction path are pinned by the l7 writers + G2 `cmp` rows +
    the l19 trace, not by a decoded block (wedge is not signalable above
    32x32, so a decoded masked block needs a 32x32 leaf or 8x8 cell:
    P2-12d); `pick_interinter_mask` has no compiled-SVT G2 row yet (P2-12c);
    `performMdReferencePruning` not wired/exercised;
    `svt_aom_calc_pred_masked_compound` is not a separate port
    (`prepareMaskedCompound` does the equivalent); reference-border
    contract unchanged (8 px); both inter frames are single 64x64 leaf
    layouts (TX_64X64 luma + TX_32X32 chroma).
  - FLAGGED PRE-EXISTING DEFECT, NOT fixed (P2-12c next):
    at `6257c43`, `UNIDIR_COMP_REFS` is 2 in `src/l16_rdo/rate_est.h:226`
    and `tools/golden_gen/rdo_shims.h:334` (comment `definitions.h:1409
    (BWDREF_ALTREF_FRAMES + 1)`), but the pinned reference enum makes
    `BWDREF_ALTREF_FRAMES = 3` (`definitions.h:1400`: LAST_LAST2 0,
    LAST_LAST3 1, LAST_GOLDEN 2, BWDREF_ALTREF 3), so
    `UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4` (`definitions.h:1409`).
    The [UNIDIR_COMP_REFS - 1] dimensions are therefore [][1] vs the
    reference [][3] (`uni_comp_ref_cdf` / `uniCompRefFacBits` at
    `rate_est.h:440/:527` and `rdo_shims.h:839/:919`, line anchors at
    `6257c43`; reference
    `cabac_context_model.h:315` / `md_rate_estimation.h:79`):
    `uni[1][1]` reads `comp_ref[0][0]` etc. Fixing the constant to 4 was
    measured to move ~567 existing G2 rows (prefix broken; first change at
    line 5124 `sr_inter_swi` because the LCG fixture stream shifts), so it
    is NOT done in P2-12. Artifact C uses the BIDIR pair {LAST, BWDREF}
    (comp type 8) and no artifact uses the unidirectional pair, so no
    artifact is affected. P2-12c: fix `UNIDIR_COMP_REFS = 4` + re-baseline
    those ~567 rows + add a compiled-SVT G2 row for `pick_interinter_mask`
    (lead sign-off given). P2-12d: decoded masked-compound artifact (32x32
    leaf or 8x8 cell).
- P2 summary counts at `6257c43` (P2-12a `a288161` + P2-12b `6257c43`;
  HEAD `db51c9e` is the P2-12 code-state docs commit for `AGENTS.md` /
  `README.md` / `docs/decode_conformance.md` /
  `docs/gap_itemization_2026-12-17.md` /
  `docs/p2_m2_searched_me_design_2026-12-17.md` /
  `docs/production_program_2026-12-17.md` / `docs/project_status.md` /
  `docs/todo.md` and touches no code, generator or these three docs):
  main GATE 442/442 lines / 920,805 B (diff 0, unchanged); golden_p2search
  665 rows / 60,034 B (diff 0, unchanged); expected_rdo 6,518 lines /
  658,222 B (diff 0, lead-verified at `6257c43`; 12 `refs` + 5 `cmp` rows
  appended, first 652,752 bytes byte-identical; sha256
  5675722A...3A23BC); l6 P2-12a filtered 2/2 cases / 408 assertions (372 at
  `a288161`); l7_entropy 101/101 cases / 97,587 assertions (+3 cases);
  l8_bitstream 40/40 cases / 6,924 assertions (+3 cases; two goldens
  added); l16_rdo 361/361 / 7,066,251 (no test-count change;
  `md_slices2.h` gained `InterInjectedCandidate.wedgeIndex`/`wedgeSign` in
  P2-12b); l17_inter 198/198 / 165,666 (no test-count change;
  `pickInterinterSeg` 64x64 DIFFWTD `tempMask` fix in P2-12b); l19_encoder
  21/21 cases / 60,310 assertions (+1 case for artifact C; 20/20 / 53,791
  at P2-11b); ctest 20/20 @ 373.15 s at `a288161` (P2-12a) and 373.08 s at
  `6257c43` (P2-12b; commit-message times; the lead re-ran the filtered
  `pipeline|l19_encoder|l8_bitstream|l7_entropy|l17_inter|l16_rdo` targets
  at `6257c43` 6/6 in 70.91 s per the `db51c9e` message). 14 committed
  `.obu` artifacts (13 old ones byte-identical + 218 B artifact C) plus 3
  recon raws (the two earlier ones byte-identical + 6,144 B compound
  raw); five decode gates `-Inter 64`, `-Inter2 64`, `-InterSearch 64`,
  `-InterSearch2 64` and `-InterSearchC 64` exit 0 (6/6 or 9/9 planes)
  under ffmpeg 8.0.1 on PATH; `-InterSearchC 64` re-ran live for this docs
  pass (18,432 B, 3 frames, 9/9 planes content-1:1). P2-12a landed the l7
  compound CDFs/writers, l8 v5 headers/masked SPS/3-frame TU, l6
  ref-list/refs/cmp traces and G2 `refs`+`cmp` rows; P2-12b landed the
  multi-ref + compound decision/emission, artifact C, `-InterSearchC 64`,
  the l17 64x64 DIFFWTD tempMask fix and the heap-allocated CDF aggregates
  in `buildDefaultInterRateTables`. Still no C ABI/CLI/y4m/IVF and no full
  RD. Next: P2-12c (UNIDIR_COMP_REFS 2 -> 4 + re-baseline ~567 G2 rows +
  `pick_interinter_mask` G2 row), P2-12d (decoded masked-compound
  artifact), P2-13 artifact D (OBMC + warped motion), P2-14 artifact E
  (GM + GLOBALMV), P2-15 artifact F (inter-intra + IFS), P2-16 close.
  - NOTE (measured discrepancy): the `36d760e` summary below reports l7
    101/101 / 97,587; at the committed `36d760e`/`0f7e725` tree
    `test_inter_symbols.cpp` has 24 `TEST_CASE`s (l7 total 98) and the 3
    compound cases land at `a288161` (27 `TEST_CASE`s, l7 101/101 /
    97,587; the live exe re-run matches at `6257c43`). The `0f7e725`
    message itself warns that the live exes predated `36d760e` and
    concurrent P2-12 WIP was in `src/l7_entropy`; the old summary line is
    left as history.
- P2 summary counts at `36d760e` (P2-10c `9e16193` + P2-11a `efc5168` +
  P2-11b `36d760e`; HEAD `b3d52a9` is docs-only: it updates `AGENTS.md` /
  `README.md` / `docs/decode_conformance.md` / `docs/gap_itemization_2026-
  12-17.md` / `docs/p2_m2_searched_me_design_2026-12-17.md` /
  `docs/production_program_2026-12-17.md` / `docs/project_status.md` /
  `docs/todo.md` and touches no code, generator or these three docs):
  main GATE 442/442 lines / 920,805 B (diff 0, unchanged); golden_p2search
  665 rows / 60,034 B (diff 0, unchanged); expected_rdo 6,501 lines /
  652,752 B (diff 0; 4 `dtrace2` rows appended by P2-11a at 6,498-6,501;
  first 652,194 bytes byte-identical; live sha256 c15caa70...1b4c45);
  l6_pipeline 8/8 filtered cases / 13,347 assertions at P2-11b (P2-11a
  2/2 / 538; P2-10+P2-11 6/6 / 825); l19_encoder 20/20 cases / 53,791
  assertions (+1 case for artifact B; 19/19 / 47,123 at P2-10b);
  l8_bitstream 37/37 cases / 6,566 assertions (no l8 source/test change;
  two goldens added); l17_inter 198/198 / 165,666 (no l17 change); l16_rdo
  361/361 / 7,066,251 (no l16 change); ctest 20/20 @ 377.26 s at `9e16193`
  (P2-10c), 373.52 s at `efc5168` (P2-11a) and 374.82 s at `36d760e`
  (P2-11b; commit-message times; this docs pass re-ran the four decode
  gates live and verified the artifact hashes and `expected_rdo.txt`
  prefix/sha256, not the full suite). 13 committed `.obu` artifacts (the
  12 earlier ones byte-identical + artifact B 236 B at P2-11b; B is
  re-baselined to 209 B at P4-3b `03c417d`, see the P4-3b ledger) plus 2 recon raws
  (`inter_search64_recon.raw`, `inter_search64_g32_recon.raw`); decode
  gates `-Inter 64`, `-Inter2 64`, `-InterSearch 64` and `-InterSearch2 64`
  are all six planes content-1:1 under ffmpeg 8.0.1 on PATH. P2-10c fixed
  the l6 lambda chain bit-depth convention (8/10/12) and the reference
  `SvtAv1FrameUpdateType` ordinals; P2-11a landed the per-leaf searched 2x2
  driver + neighbour contexts + `dtrace2` rows; P2-11b landed the searched
  2x2 emission + artifact B + `-InterSearch2` gate. Still no C ABI/CLI/y4m/
  IVF and no full RD. Next: P2-12 artifact C (multi-reference + compound:
  3-frame stream, ref_frame_idx/refresh_frame_flags/reference_mode, the l7
  compound writers/CDFs, multi-ref injection + reference pruning, compound
  average + masked wedge/diffwtd; enable_jnt_comp off first, compound_idx
  == 1 asserted, order hints off), P2-13..P2-15 artifacts D-F, P2-16 close.
- P2 summary counts at `b84c009` (P2-10a `abda317` + P2-10b `b84c009`;
  HEAD `bececd1` is the P2-10 code-state docs commit for `AGENTS.md` /
  `README.md` / `docs/decode_conformance.md` / `docs/todo.md` /
  `docs/project_status.md` / `docs/gap_itemization_2026-12-17.md` /
  `docs/p2_m2_searched_me_design_2026-12-17.md` /
  `docs/production_program_2026-12-17.md` and touches no code, generator
  or these three docs): main GATE 442/442 lines / 920,805 B (diff 0,
  unchanged); golden_p2search 665 rows / 60,034 B (diff 0, unchanged);
  expected_rdo 6,497 lines / 652,194 B (diff 0; 6 `dtrace` rows appended
  by P2-10a, case 0 re-measured by P2-10b; first 651,517 bytes
  byte-identical; live sha256 6a040acf...a4be68); l6_pipeline 366/366
  cases / 551,870 assertions (was 362/362 / 551,583; P2-10a 365/365 /
  551,855, +3 cases / +272 assertions; P2-10b +1 case / +15 assertions);
  l19_encoder 19/19 cases / 47,123 assertions (+1 case; re-verified live
  by this docs pass); l8_bitstream 37/37 cases / 6,566 assertions
  (re-verified live); l16_rdo 361/361 / 7,066,251 (no l16 source change);
  ctest 20/20 @ 373.15 s at `b84c009` and 374.45 s at `abda317`
  (commit-message times; this docs pass re-ran l19 and l8 live, not the
  full suite). 12 committed `.obu` artifacts (11 old byte-identical + new
  201 B artifact A) plus the 6,144 B searched recon raw; decode gates
  `-Inter 64`, `-Inter2 64` and `-InterSearch 64` are all six planes
  content-1:1. P2-10 covered the searched single-leaf decision driver
  (P2-10a) and the searched emission + artifact A + v4 header (P2-10b);
  mutations P2-10a M1-M4 killed, P2-10b M5-M6 killed, and the
  reference-border contract is pinned by the RED runs (decode-gate F1
  divergence and dtrace case-0 mismatch). P2-10c `9e16193` RESOLVED the
  flagged lambda defect (l6 chain switched to the reference bit-depth
  convention 8/10/12; `SvtFrameUpdateType` ordinals aligned to the reference
  KF 0, LF 1, GF 2, ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6; RED trip
  35b 8/8 assertions failed at -1/3), ctest 20/20 @ 377.26 s; GATE,
  expected_rdo (652,194 / 6,497), expected_p2search and artifact A bytes
  unchanged. Next: P2-11 artifact B (2x2 32x32 searched + neighbor contexts
  + inter tx-type), P2-12..P2-15 artifacts C-F, P2-16 close.
- P2 summary counts at `7f1d768` (P2-9a `826738b` + P2-9b `7f1d768`;
  HEAD `fd6c24c` is docs-only and touches no code or generator): main GATE
  442/442 lines / 920,805 B (diff 0); golden_p2search 665 rows / 60,034 B
  (diff 0); expected_rdo 6,491 lines / 651,517 B (diff 0; 18 `mrd_sb` rows
  appended by P2-9a, unchanged by P2-9b); l17_inter 197/197 cases /
  165,639 assertions (was 180/180 / 164,619 at P2-8b; P2-9a 186/186 /
  164,728, P2-9b +11 cases / +911 assertions); l16_rdo 361/361 cases /
  7,066,251 assertions (unchanged; re-verified live); ctest 20/20 @
  373.74 s at `7f1d768` and 373.19 s at `826738b` (commit-message times;
  this docs pass re-ran the l17/l16 targets live, not the full suite).
  P2-9 covered `model_rd_for_sb` + the psy/full-dist chain + switchable
  rate/isInterpNeededMd (P2-9a) and `interpolationFilterSearch` +
  `interPuPredictionAv1` (P2-9b); P2-9c `4e82b00` fixed the flagged
  `kPredGlobalGlobalMv` constant (24 -> 23; `isGlobalMvBlock` exported and
  pinned by `tests/test_p2_9c_global_mv.cpp`; +1 case; l17_inter 198/198
  cases / 165,666 assertions; ctest 20/20 @ 377.10 s; GATE unchanged), then
  P2-10 decision driver + artifact A (landed at `b84c009`; see the P2-10
  summary above; dependency map in `docs/todo.md`). The P2-9a message's line 530
  citation for the flagged `enc_prediction.h` constant is stale: measured
  lines 537 at `826738b` and 538 at `7f1d768` (see `docs/provenance.md`).
- P2 summary counts at 87ab7cf (HEAD 5c50c65 is docs-only; code unchanged):
  main GATE 442/442 lines / 920,805 B (diff 0); golden_p2search 665 rows /
  60,034 B (diff 0); expected_rdo 5,311 lines / 579,777 B; l5_motion
  220/220 cases / 102,074 assertions; l6 pipeline 362/362 / 551,583;
  l16_rdo 338/338 / 6,922,191; ctest 20/20 @ 388.65 s. P2-7 (inter fast
  costs) did NOT land this round (named in 87ab7cf; scoped in 5c50c65).
- P2 summary counts at `5b0cf6a` (HEAD `e5760ca` is docs-only; code and
  generator unchanged): main GATE 442/442 lines / 920,805 B (diff 0);
  golden_p2search 665 rows / 60,034 B (diff 0); expected_rdo 6,455 lines /
  648,468 B (diff 0); l16_rdo 354/354 cases / 7,066,098 assertions
  (347/347 / 6,935,948 at P2-7a; 338/338 / 6,922,191 at P2-6); l5_motion
  220/220 / 102,074; l6 pipeline 362/362 / 551,583 (no l6 code changed by
  P2-7); ctest 20/20 @ 373.21 s at `5b0cf6a` (372.03 s clean commit-state
  re-run at `44f9823`; the P2-7a commit message quotes 372.86 s, an
  in-flight run). 13/13 mutations killed on `inter_cost.cpp`. P2-7 covered
  the pred-context family + the fast-cost family + pcs predicates; P2-8
  refinement drivers and P2-9 dispatcher + model_rd + IFS are next.
- P2 summary counts at `35a6133` (P2-8a `05d4f99` + P2-8b `35a6133`;
  HEAD `3688981` is docs-only and touches no code or generator): main GATE
  442/442 lines / 920,805 B (diff 0); golden_p2search 665 rows / 60,034 B
  (diff 0); expected_rdo 6,473 lines / 650,057 B (diff 0; 18 `mrc_curv`
  rows appended by P2-8a, unchanged by P2-8b); l17_inter 180/180 cases /
  164,619 assertions (was 177; 3 new cases); l16_rdo 361/361 cases /
  7,066,251 assertions (was 354/354 / 7,066,098; +7 cases / +153
  assertions); ctest 20/20 @ 374.30 s at `35a6133` and 374.40 s at
  `05d4f99` (commit-message times; this docs pass re-ran `golden_rdo` +
  the l17/l16 targets live, not the full suite). 4/4 discriminating P2-8a
  mutations killed (lambda `+1` tie-insensitivity recorded); 8/8 P2-8b
  driver mutations killed. P2-8 covered the l17 refinement helpers + the
  l16 refinement drivers + real `InjNsDrivers`; P2-9 dispatcher + model_rd
  + IFS is next (dependency map in `docs/todo.md`). The P2-8a message's
  "6 NSQ shapes" is a miscount: the 18 rows hold 7 NSQ shapes (see
  `docs/provenance.md` count corrections).

## P3 full-RD cost, coefficient-cost, context-generation, full-loop, TX-search, default tx-CDF, mode-decision-config, CFL, partition-search, full-RD switch-over and partition-tree goldens (P3-1..P3-10 incl. P3-9b; P3 partition-search arm closed, 2026-12-17/18)

- P3 design (`8d7a217`, docs-only): `docs/p3_full_rd_design_2026-12-17.md`
  (380 lines at `8d7a217`; 419 lines / 37,700 B at `8ffa80f` after the
  P3-1/P3-2 execution notes) maps the reference full-RD decision loop onto
  the ported pieces. Measured unported-A4 inventory at `e75d75b`: the gap's
  8,595 unported + 934 audit-unlisted = 9,529 nb at P2 start; P2 took
  1,432 nb (380 product_coding_loop + 504 mode_decision + 515 rd_cost + 33
  md_config_process), leaving 8,097 nb P3/P4 portable A4 remainder (with
  the 90 nb inter rate block = 9,619 nb total measured A4 surface);
  rd_cost.c live unported 405 nb (the gap's 766 omitted 135 nb of bodies:
  `svt_aom_txb_estimate_coeff_bits` 85, `cost_selected_tx_size` 21,
  `svt_aom_tx_size_bits` 29). Six corrections to the brief: the five
  libaom-style rd-cost primitives do not exist in the pinned SVT tree;
  `calc_scr_to_recon_dist` is `calc_scr_to_recon_dist_per_quadrant`
  (product_coding_loop.c:7980-8033, 50 nb); the port's TX domain was one
  short and `txsize_to_bsize` was the identity; the gap's rd_cost.c 766 nb
  omits 135 nb; P2's chooser is a driver-equivalent, not a verbatim
  `svt_aom_product_full_mode_decision`; the full-cost path is threaded in
  l6 (`FlCtx::fullLoopFn`/`fullLoopPd0Fn`/`fullLoopLightPd1Fn`,
  `md_core.h:367-376`) but unwired. Ordered P3-1..P3-10 slice plan with nb,
  oracle source, RED test and guards; switch-over + re-baseline plan for
  P3-10 (expected_rdo P2 rows, expected_p2search, GATE, 21 `.obu` + 10 raws
  + 21 decode gates; `dtrace..dtrace8` 30 rows and `cmp` 16/17 hybrid rows
  to revisit; Sections 1-13, 16 + `pi_seg` expected stable). No source
  edited by `8d7a217`.

- P3-1 (`6bbd2f3`, 2026-12-17): full-RD cost surface. New
  `src/l16_rdo/rd_cost.{h,cpp}` (183 + 374 lines) ports 7 `rd_cost.c`
  functions verbatim = 278 nb: `get_tx_size_context` 31
  (rd_cost.c:1686-1720), `cost_tx_size_vartx` 47 (:1591-1649),
  `cost_selected_tx_size` 21 (:1722-1745), `svt_aom_tx_size_bits` 29
  (:1749-1778), `svt_aom_get_tx_size_bits` 31 (:1782-1816),
  `svt_aom_full_cost_pd0` 12 (:1330-1343), `svt_aom_full_cost` 107
  (:1349-1470), through the landed `rate_est.h` primitives over the
  `FullCostCtx`/`FullCostCand`/`TxSizeBitsInput`/`FullCostOut` carriers.
  Two latent W25 TX-domain defects fixed on the way (P2 never called the
  helpers, so both were invisible to the fast-cost surface):
  (1) `src/l16_rdo/rate_est.h` carried `MAX_TX_CATS 3` /
  `TXFM_PARTITION_CONTEXTS 15` (TX_SIZES miscounted as 4); reference
  `definitions.h:975` has TX_4X4..TX_64X64, TX_4X8=5 -> TX_SIZES 5,
  MAX_TX_CATS 4 (:407), TXFM_PARTITION_CONTEXTS (5-1)*6-3 = 21 (:1353).
  Fixed (`L16_TX_SIZES 5`, `MAX_TX_CATS 4`, `TXFM_PARTITION_CONTEXTS 21`,
  `MAX_VARTX_DEPTH 2`), and `txfmPartitionContext` in `rate_est.cpp` now
  uses `(L16_TX_SIZES - 1 - max_tx_size) * 2` (was `(19 - 1 - max) * 2`).
  (2) `rate_est.cpp` `txsizeToBsize` was the identity `{0..18}`; the
  reference `txsize_to_bsize` (`inv_transforms.h:364-384`) maps TxShape to
  BlockSize enum values `{0,3,6,9,12,1,2,4,5,7,8,10,11,16,17,18,19,20,21}`.
  Identity made `txfmPartitionUpdate` write wrong `mi_size_wide/high`
  counts at every 8x8/16x16/non-square shape (caught by the `fc_txsz`
  context outputs). `inter_rate_bridge.cpp` fills the new
  `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` rows with uniform
  placeholders (l7 owns no default tx-size / txfm-partition CDF tables
  yet; the fast-cost path does not read them; real defaults + allowUpdateCdf
  are the P3-7 follow-up). Oracle: new independent `golden_p3rd` tool
  (see the Layout entry above): `extract_p3rd.ps1` -> `svt_p3rd_gen.c`
  (739 lines / 31,435 B LF-only) + `p3rd_shims.h` + `main_p3rd.c`;
  `expected_p3rd.txt` 59 rows / 9,981 B, sha256
  `341C8623319FF6DDDC7838C671A38C51C4A6D43ABC93D7A7A1E3234E258D9DE8`:
  `fc_txsz` 20 (bsize 8x8..128x128 x tx_mode SELECT/LARGEST x
  tx_size/tx_depth x skip x inter/intra x availability x neighbour-inter
  flags x base contexts 4/8/16/32/64 x edges -32/-32; bits + 16 above + 16
  left context outputs), `fc_txsz_wrap` 12 (candidate wrapper: neighbour
  array copy from blkOrgX/blkOrgY, txfm context outputs), `fc_full` 21
  (block_has_coeff, skip decision win/lose/TIE, skip_mode_allowed
  win/lose/TIE, tx_mode SELECT/LARGEST, shut_fast_rate, blk_skip_decision,
  tune_ssim off/on, skip-adoption txDepth 1 -> 0; fullCost/totalRate/
  fullDist/fullCostSsim/cand fields/context outputs), `fc_full_pd0` 6.
  Replay test `src/l16_rdo/tests/test_p3_1_full_cost.cpp` (443 lines, 7
  cases): replays all rows field by field, pins the row counts and
  constants (`L16_TX_SIZES 5`, `MAX_TX_CATS 4`, `TXFM_PARTITION_CONTEXTS
  21`), enumerates the full `txfmPartitionContext` range (18 non-4x4 tx
  shapes x 21 non-4x4 bsizes x above/left {0,1}: context 0..20 equal to
  the reference formula; BLOCK_4X4 returns 0 for TX_4X4), and pins cat-3
  (64x64), 8x8 context 20, the inter-neighbour override and the 8x8 cost
  path. RED: `test_p3_1_full_cost.cpp(22,10): error C1083: Cannot open
  include file: 'rd_cost.h': No such file or directory
  [av1_l16_rdo_tests.vcxproj]`. GREEN: P3-1 7/7 cases / 8,338 assertions
  at `6bbd2f3` (8,339 at `8ffa80f` after P3-2 bumped the row-count case
  4 -> 5 tags; live re-run at this docs pass: 7/7 / 8,339); l16_rdo
  370/370 / 7,074,686; ctest 20/20 @ 380.17 s. 11/11 mutations killed:
  M1 txsizeToBsize identity (4 passed / 3 failed; first above[i] :117),
  M2 txfmPartitionContext 19-1-max (2/5; first bits :114), M3 skip tie
  < -> <= (6/1; totalRate :266), M4 skip_mode tie <= -> < (6/1;
  transformType[0] :274), M5 non-skip tx bits with skip=1 (6/1; fullCost
  :265), M6 costSelectedTxSize depth=0 (3/4; first bits :114), M7
  write_txfm_partition always 1 (5/2; first bits :114), M8 RDCOST drops
  +256 (5/2; fullCost :265), M9 fullCostPd0 partition [0][1] (6/1; pd0
  fullCost :302), M10 skip adoption keeps txDepth (6/1; txDepth :273),
  M11 set_txfm_ctxs skip flag 0 (5/2; aboveCtx :172). Guards at `6bbd2f3`:
  expected_rdo 665,380 B / 6,586 lines sha256 `848C7B3B...941B1F` diff 0;
  GATE 920,805 B / 442 lines sha256 `8F022E82...AB7C2B` diff 0;
  expected_p2search 60,034 B / 665 rows diff 0; 21 `.obu` + 10 raws
  untouched. Deviations: G2 world untouched (`rdo_shims.h` keeps the
  reduced TX domain; `test_rdo_golden.cpp` keeps its legacy 3/15 fill and
  27/30-value checkSpan; the new entries are pinned by `expected_p3rd`);
  `inter_rate_bridge` placeholder rows as above; lossless gates fold false
  (`CONFIG_ENABLE_LOSSLESS 0`, `EbConfigMacros.h:89`); internal carrier
  structs until the P3-10 switch-over mapping; `svt_p3rd_gen.c` generated
  LF-only.

- P3-2 (`8ffa80f`, 2026-12-17): per-quadrant source-to-recon distortion.
  New `src/l6_pipeline/rd_dist.{h,cpp}` (55 + 46 lines) ports
  `calc_scr_to_recon_dist_per_quadrant` (`product_coding_loop.c:7980-8033`,
  50 nb) over the landed `picops::spatialFullDistortion` (port of
  `svt_spatial_full_distortion_kernel_c`, `C_DEFAULT/picture_operators_c.c`
  :53-71) as `pipeline::calcScrToReconDistPerQuadrant` over the
  `QuadDistInput` carrier. Behavior: four quadrants in `c + (r << 1)`
  order (d0=(0,0), d1=(1,0), d2=(0,1), d3=(1,1)); `quadrant_size =
  sq_size >> 1`; chroma (4:2:0, half-size quadrants) added only when
  `has_uv && uv_mode <= CHROMA_MODE_1 && quadrant_size > 4`
  (`quadrant_size == 4` and 2 are luma-only, the reference's "does not
  support smaller than 4x4" guard). Oracle: `golden_p3rd` Section 5
  `rd_quad` 12 rows (fixed 96x96 luma / 48x48 chroma stride fixture; sq
  4/8/16/32/64 + rect 8x16, has_uv 0/1, uv_mode 0/1/2, offset origins;
  formulas in `main_p3rd.c` header). `extract_p3rd.ps1` now also extracts
  `svt_spatial_full_distortion_kernel_c` + `calc_scr_to_recon_dist_per_quadrant`
  into `svt_p3rd_gen.c` (739 -> 816 lines, 31,435 -> 35,453 B, LF-only,
  CR count 0); `p3rd_shims.h` gains the `EbPictureBufferDesc` / `UvCtrls` /
  `ChromaLevel` windows, `BlockGeom.sq_size`, `ModeDecisionCandidateBuffer.recon`
  and the P3-2 `ModeDecisionContext` fields; the 16-bit kernel arm is a
  declared stub under the port's current 8-bit fold (`SVT_EFFECTIVE_HBD_MD`
  folds to 0). HBD wording corrected in the P3-2b/P3-3 pass: that fold is a
  PORT choice, not a reference pin - the reference non-RTC default has
  `HIGH_BIT_DEPTH = 1` (`EbConfigMacros.h`) and the 10/12-bit qtx tables +
  HBD bodies are live there; HBD/lossless stay P4-9/P4-10 (the `8ffa80f`
  record used the older "pinned `CONFIG_ENABLE_HIGH_BIT_DEPTH 0`" wording).
  `expected_p3rd.txt` 59 -> 71 rows /
  9,981 -> 10,701 B, sha256
  `F54316AA45ACD60C6F8021E4C9A38E350F0F8D0D895E194F172FE01F52488930`
  (deterministic; live re-run at this docs pass: 10,701 B / same sha256 /
  diff 0). Replay test `src/l6_pipeline/tests/test_p3_2_rd_dist.cpp`
  (148 lines, 2 cases / 106 assertions): replays all 12 `rd_quad` rows,
  pins quadrant order by single-pixel perturbations (one quadrant changes
  per perturbation), and pins the chroma gates (mode0/mode1 add chroma
  when quadrant_size > 4; mode2 and has_uv 0 do not; 8x8 quadrant_size 4
  is luma-only). The P3-1 row-count case is bumped 4 -> 5 tags (`rd_quad`
  12) for the new section; its four sections stay pinned. RED:
  `test_p3_2_rd_dist.cpp(19,10): error C1083: Cannot open include file:
  'rd_dist.h': No such file or directory [av1_l6_pipeline_tests.vcxproj]`.
  GREEN: P3-2 2/2 cases / 106 assertions (live re-run at this docs pass:
  2/2 / 106); l6_pipeline 388/388 / 555,136 (was 386/386 / 555,030);
  l16_rdo P3-1 7/7 / 8,339; ctest 20/20 @ 382.98 s. 10/10 mutations
  killed: M1 quadrantSize >>1 -> >>2 (2 failed / 51 failed asserts; d[q]
  :104), M2 quadrant index transposed (2/28), M3 uvMode <=1 -> <=2 (2/8),
  M4 quadrantSize >4 -> >=4 (2/8), M5 luma src stride +1 (2/27), M6
  chroma c offset *quadrantSize (1/8), M7 hasUv gate removed (2/16), M8
  chroma area *quadrantSize (1/28), M9 luma height quadrantSize>>1 (1/48),
  M10 V plane reads srcU (1/28). Guards at `8ffa80f` (live re-run at this
  docs pass): GATE 920,805 B / 442 lines / sha256 `8F022E82...AB7C2B` /
  diff 0; golden_rdo 665,380 B / 6,586 lines / sha256 `848C7B3B...941B1F`
  / diff 0; golden_p2search 60,034 B / 665 rows / sha256
  `1873FD26...025959` / diff 0; golden_p3rd 10,701 B / 71 rows / sha256
  `F54316AA...52488930` / diff 0; 21 `.obu` + 10 raws untouched.
  Deviations: internal `QuadDistInput` carrier (the P3-10 switch-over maps
  the l6 types onto it); chroma gate written `uvMode <= 1` with the
  `CHROMA_MODE_1` comment (CHROMA_MODE_2 = 2); `hbd_md` not carried (the
  port's current 8-bit fold, `SVT_EFFECTIVE_HBD_MD 0`; the 16-bit arm is a
  declared stub - a PORT choice, not a reference pin: the reference non-RTC
  default is `HIGH_BIT_DEPTH = 1`, HBD/lossless stay P4-9/P4-10); 4x4
  blocks (quadrant_size 2)
  exercised by row 7 although the reference comment only states the
  4x4-quadrant limitation (both take the luma-only path); the planned
  P3-2 coeff-bits slice is renamed P3-2b and P3-3 keeps context generation
  + init_fast_loop.

- P3-2b (`e65830b`, 2026-12-17): coefficient-cost chain. `src/l16_rdo/rd_cost.{h,cpp}`
  gains `txbEstimateCoeffBitsPd0` (`svt_aom_txb_estimate_coeff_bits_pd0`,
  `rd_cost.c:1206-1231`, 23 nb; `rd_cost.cpp:420`) and `txbEstimateCoeffBits`
  (`svt_aom_txb_estimate_coeff_bits`, `rd_cost.c:1233-1328`, 85 nb;
  `rd_cost.cpp:439`) over the landed `costCoeffsTxb`/`costSkipTxb` chain,
  with the `TxbEstimateCtx` / `TxbCoeffBufs` / `TxbEstimateIn` /
  `TxbEstimateOut` carriers (`src/l16_rdo/rd_cost.h:206-272` at `1caa85a`). 179 non-blank
  port lines added in `rd_cost.{h,cpp}` + 20 in `rate_est.{h,cpp}`. Luma
  cost is shifted by `mds_subres_step`, chroma is not; `eob == 0` routes to
  `av1_cost_skip_txb`; the component arms LUMA / CHROMA / CHROMA_CB /
  CHROMA_CR / ALL write only their selected outputs; `pd0` keeps the
  reference wrapper's literal `reduced_transform_set_flag = 0`
  (`rd_cost.c:1222`), independent of `frm_hdr.reduced_tx_set`. Oracle:
  `golden_p3rd` Sections 6-9 appended to `expected_p3rd.txt` (71 -> 255 rows
  / 10,701 -> 21,819 B; first 10,701 bytes byte-identical; sha256
  `866689978ACF627B15567F102A35F6106438D5CB2C5FA8B36AB39AA1AF5D4844`;
  deterministic re-run): `txb` 95 (19 shapes x 5-point eob grid,
  `main_p3rd.c:879`; txType / txSizeUv / mode / filterIntraMode /
  reducedTxSet / subresStep / fastCoeffEstLevel / contexts / origins; LCG
  coefficient buffers at the row's origin index, last scanned coeff forced
  non-zero when eob > 0), `txb_pd0` 76 (19 shapes x eob {0, 1, n/2, n},
  `main_p3rd.c:948`), `txb_comp` 5 (component arms over qindex
  0/40/61/100/130 = all four `TOKEN_CDF_Q_CTXS` buckets; unselected outputs
  pinned at sentinel `0x5A5A5A5AA5A5A5A5`, `main_p3rd.c:1000`), `txb_upd` 8
  (`allow_update_cdf = 1`; bits + FNV-1a 64 hash of the post-call
  token/ext-tx cdf state, `main_p3rd.c:1093` / `hash_txb_cdfs` :1058; the
  walk order is inter_ext_tx, intra_ext_tx, eob_flag16..1024, txb_skip,
  coeff_base_eob, coeff_base, eob_extra, dc_sign, coeff_br).
  `extract_p3rd.ps1` grows 147 -> 235 lines / 9,202 -> 17,008 B
  (`Emit-Block` calls 46 -> 103: verbatim `rd_cost.c` chain :84-474 +
  :1206-1328, `coefficients.c/h` scan orders + nz-map offset tables,
  `encode_txb_ref_c.c` nz contexts, `cabac_context_model.c/h` default token
  CDF tables + `update_cdf`, `md_rate_estimation.c/h` `av1_cost_symbol` +
  `svt_aom_get_syntax_rate_from_cdf` + `svt_aom_estimate_coefficients_rate`,
  `entropy_coding.h` eob/tx-size helpers). `svt_p3rd_gen.c` 816 -> 3,598
  lines / 35,453 -> 230,488 B LF-only; `p3rd_shims.h` 379 -> 559 lines /
  15,467 -> 24,186 B; `main_p3rd.c` 693 -> 1,136 lines / 32,466 -> 53,438 B.
  Two latent TX-domain defects found by the oracle and fixed:
  (1) `FcTokenCdfs` and `MdRateEstimationContext::coeffFacBits` were
  dimensioned with the G2 legacy `TX_SIZES = 4`; the reference domain is
  `TX_SIZES = 5` and `TX_64X64` / `TX_32X64` / `TX_64X32` have `txs_ctx` 4.
  The port token/coeff tables now use `L16_TX_SIZES` (5) (`rate_est.h:144`;
  `FcTokenCdfs` :181-194), `estimateCoefficientsRate` loops 5
  (`rate_est.cpp:913`), and the existing `pipeline.cpp` token copy
  (`:375-391` at `1caa85a`) carries the 5th table because the
  `sizeof(token.txbSkipCdf)` copy grew with the struct (the old 4-table copy
  truncated it; no `pipeline.cpp` edit was needed). `TX_SIZES` stays 4 as
  the G2 replay tag (`rate_est.h:143`) so `expected_rdo` stays
  byte-identical. (2) `estimateCoefficientsRate` indexed
  `fc->coeffBrCdf[tx_size]` directly; the reference clamps
  `AOMMIN(tx_size, TX_32X32)` (`md_rate_estimation.c:558`; the loop header
  is :553-554). Found by diffing the full reference vs port coeff/eob
  tables: only `lps_cost` for `txs_ctx` 4 differed (1,077 ints) and byte
  31800 mapped to `lps_cost[4][0]`. The reference-trained test oracle in
  `test_rate_est.cpp` was fixed the same way and its loop extended to 5
  tables (also fixed the test's 4-entry `brRate` local one-past write ->
  `[4 + 1]`). Replay test `src/l6_pipeline/tests/test_p3_2b_txb.cpp`
  (505 lines at `1caa85a`, 6 cases / 875 assertions; lives in l6 because
  only that target links l7_entropy + av1_rdo): replays all 184 `txb*` rows,
  pins the row counts / `L16_TX_SIZES 5` / `txs_ctx 4` for the
  64-participating shapes, and pins that a `TX_64X64` block reads
  `coeffFacBits[4]` (+1000 move) and not `[3]` (no move). Row-count case
  bumps in `test_p3_1_full_cost.cpp` (5 -> 9 tags), `test_md_inject.cpp`
  (`fillAllTokenCdfs` loops 5 tables), and `test_rate_est.cpp` (5-table loop
  + clamp). RED: port API absent (`kMaxTxSquare` / `TxbEstimateCtx` /
  `txbEstimateCoeffBits` undeclared -> C2065 / C4430 / C2146); then stub
  bodies zeroing the outputs -> first-row `CHECK(out.y == (std::uint64_t)r[22])`
  `0 == 12226`, `out.cb` `0 == 240`, `out.cr` `0 == 575`. GREEN: P3-2b
  6/6 / 875; l6_pipeline 394/394 / 556,011 (was 388/388 / 555,136);
  l16_rdo 370/370 / 7,076,629; ctest 20/20 @ 377.99 s. 16/16 mutations
  killed: M1 pd0 drop subres shift (5/6; 7750 == 15500), M2 pd0 reduced
  flag from ctx (5/6; 114036 == 117898), M3 full drop luma shift (5/6;
  11800 == 23600), M4 cb uses yOrigin (3/6; 5488 == 10128), M5 cr uses
  uBuffer (3/6; 13741 == 12717), M6 CHROMA_CB also writes Cr (5/6;
  38509 == 6510615556690126245), M7 CHROMA also writes luma (5/6;
  6567836 == 6510615556690126245), M8 luma tx type forced DCT_DCT (3/6;
  25024 == 23600), M9 allowUpdateCdf forced 0 (5/6; 11859 == 0, `txb_upd`
  hash), M10 full reduced flag false (4/6; 14060 == 12226), M11 cb skip
  ctx +1 (3/6; 371 == 240), M12 dcSign ctx forced 0 (3/6; 19368 == 19504),
  M13 cr uses cb skip ctx (3/6; 240 == 575), M14 rate loop back to 4 tables
  (2/6; 1821 == 4730), M15 br-cdf clamp removed (3/6; 4536 == 4730), M16
  one-eob arm gated eob>2 (4/6; 25544 == 23600). Guards at `e65830b`:
  `expected_p3rd` 255 rows / 21,819 B sha256 `86668997...1AF5D4844` diff 0;
  `expected_rdo` 665,380 B / 6,586 lines sha256 `848C7B3B...941B1F` diff 0;
  GATE 920,805 B / 442 lines sha256 `8F022E82...AB7C2B` diff 0;
  `expected_p2search` 60,034 B / 665 rows diff 0; 21 `.obu` + 10 raws
  untouched. Deviations: the oracle rate tables are the reference's
  default CDF-derived tables (`svt_av1_default_coef_probs(qindex)` +
  `default_intra/inter_ext_tx_cdf` -> `svt_aom_estimate_coefficients_rate`
  + `svt_aom_get_syntax_rate_from_cdf`); the replay builds the port tables
  from l7 `entropy::initDefaultEcFrameContext` + the same port routines (a
  default-CDF divergence would also fail rows; none did); G2's `cr_ctx` rows
  stay on their LCG fixture over the first 4 tables; `golden_p3rd` now
  emits unbuffered (`setvbuf`) and calls `svt_aom_init_iscan` before the
  `txb` rows (scan pools computed, not transcribed); `txb_upd`'s hash pins
  the default CDF families it walks; HBD wording corrected (the 16-bit arm
  is a stub under the port's current 8-bit fold; the reference non-RTC
  default is `HIGH_BIT_DEPTH = 1`; HBD/lossless stay P4-9/P4-10); no
  HBD/lossless expansion; P3-3/P3-4 stay on the 8-bit path.

- P3-3 (`ecbf2b6`, 2026-12-17): coding-loop context generation.
  `src/l16_rdo/rd_cost.{h,cpp}` gains `codingLoopContextGeneration`
  (`svt_aom_coding_loop_context_generation`, `rd_cost.c:1475-1494`, 19 nb;
  `rd_cost.cpp:476`) with the `CodingLoopContextIn` /
  `CodingLoopContextState` carriers (`src/l16_rdo/rd_cost.h:288-314` at `1caa85a`).
  `src/l16_rdo/inter_ctx.{h,cpp}` gains the four mode-context getters and
  the KF mode-context table: `getSkipContext` (`av1_get_skip_context`,
  `entropy_coding.c:983-990`, 7 nb; `inter_ctx.cpp:387`), `getKfYModeCtx`
  (`svt_aom_get_kf_y_mode_ctx`, `:1004-1021`, 17 nb; `:425`),
  `getSkipModeContext` (`av1_get_skip_mode_context`, `:1097-1104`, 7 nb;
  `:396`), `getIntraInterContext` (`svt_av1_get_intra_inter_context`,
  `:1126-1143`, 15 nb; `:405`) and `intraModeContext`
  (`common_utils.c:134-148`, 15 nb; `:382`, duplicated as an l16 twin
  because l16_rdo cannot link `l7_entropy::intraModeContext`); it reuses the
  P2-7a `collectNeighborsRefCounts` (`entropy_coding.c:1883-1908`;
  `inter_ctx.cpp:353`). `src/l6_pipeline/coding_loop_helpers.{h,cpp}` gains
  `productCodingLoopInitFastLoop` (`product_coding_loop.c:958-964`, 6 nb;
  `coding_loop_helpers.cpp:2235`): sets `ctx->tx_depth =
  ctx->blk_ptr->block_mi.tx_depth = 0` then calls the l16 generation; the
  parked note is retired. 164 non-blank port lines added across seven
  non-test files (`inter_ctx.h/.cpp` +78; `rd_cost.h/.cpp` +68;
  `coding_loop_helpers.h/.cpp` +40; `md_core.cpp` +2/-9 net -7: the
  file-local `isInterSinglerefMode` copy is removed now that the new
  `inter_ctx.h` include makes `l16_rdo::isInterSinglerefMode` visible via
  ADL; the two call sites (`md_core.cpp:1929` / `:2313` at `1caa85a`) use
  `l16_rdo::isInterSinglerefMode`, range-identical
  NEARESTMV..NEAREST_NEARESTMV = 13..16). The reference's pointer-null vs
  availability split is preserved: skip / skip_mode contexts read
  `above_mbmi` / `left_mbmi` when non-null without consulting the
  availability flags; collect and intra/inter consult the flags; kf-Y reads
  the decided modes at `xd->mi[-1]` / `xd->mi[-xd->mi_stride]`. Oracle:
  `golden_p3rd` Section 10 `ctxgen`, 24 rows appended to
  `expected_p3rd.txt` (255 -> 279 rows / 21,819 -> 24,183 B; first 21,819
  bytes byte-identical; sha256
  `B0B16575774F61EB85A03AC1FC340C398F37E37B8CE2C7AA8C0C1DD686A21175`;
  deterministic re-run): 6 scenario classes (I_SLICE full; I_SLICE
  approx=2/update=0; I_SLICE intrabc; B_SLICE full; B_SLICE shut_fast_rate;
  B_SLICE approx=2/update=0) x 4 availability patterns (none / up / left /
  both), run through the reference `product_coding_loop_init_fast_loop`
  (`main_p3rd.c:1182`). Priors are visible in the outputs: tx_depth 2/2,
  contexts 0x51..0x55, `neighbors_ref_counts` 0x50+i, so each gate
  (shut_fast_rate, approx_inter_rate < 2, update_skip_coeff_ctx, slice_type,
  allow_intrabc, availability, pointer-null vs availability) is pinned. For
  B_SLICE rows the neighbour inter/intra type is independent of availability
  and compound refs sit on available edges (row 17 above 2+1, row 18 left
  6+1); I_SLICE intrabc sits on an available edge (row 9 above, row 11
  left), so collect counts ref_frame[0]=INTRA (0) and kf-Y takes the intrabc
  arm. The first fixture draft entangled availability with inter/intra
  (B_SLICE inter neighbours only ever unavailable), leaving compound-ref
  counting unexercised: mutation M17 (drop the above second-ref count)
  survived, forcing the fixture rework; all 21/21 mutations now die.
  `extract_p3rd.ps1` grows 235 -> 250 lines / 17,008 -> 18,292 B
  (`Emit-Block` calls 103 -> 112: `intra_mode_context`, `has_second_ref`
  6 nb, the five `entropy_coding.c` helpers incl. the 22 nb
  `svt_aom_collect_neighbors_ref_counts_new`,
  `svt_aom_coding_loop_context_generation`, `product_coding_loop_init_fast_loop`);
  `svt_p3rd_gen.c` 3,598 -> 3,738 lines (3,463 non-blank; the commit
  message quotes the non-blank count as "3,463 lines") / 230,488 -> 236,535
  B LF-only; `p3rd_shims.h` 559 -> 572 lines / 24,186 -> 25,080 B;
  `main_p3rd.c` 1,136 -> 1,333 lines / 53,438 -> 61,901 B. `p3rd_shims.h`
  adds `CONFIG_ENABLE_INTER_COMPOUND=1` / `CONFIG_ENABLE_INTRA_BC=1` (non-RTC
  defaults), `I_SLICE` / `B_SLICE`, `av1_zero`, `REF_FRAMES`,
  `BlockModeInfo.skip`, `BlkStruct.block_mi`,
  `MacroBlockD.neighbors_ref_counts`, `ModeDecisionContext.tx_depth`.
  Replay test `src/l6_pipeline/tests/test_p3_3_ctxgen.cpp` (171 lines at
  `1caa85a`, 2 cases / 401 assertions: the 24-row replay through
  `pipeline::productCodingLoopInitFastLoop` plus a gate-matrix coverage
  pin); row counts updated in `test_p3_1_full_cost.cpp` and
  `test_p3_2b_txb.cpp` (10 tags, ctxgen 24). RED: port API absent
  (`InterBlockMi` / `CodingLoopContextIn` /
  `productCodingLoopInitFastLoop` undeclared -> C2182 / C2065); then stub
  body -> first-row `CHECK(st.context.intraLumaTopCtx == static_cast<std::uint8_t>(r[28]))`
  `81 == 0`, `intraLumaLeftCtx` `82 == 0`, `isInterCtx` `83 == 0`,
  `skipModeCtx` `84 == 0`, `skipCoeffCtx` `85 == 0`. GREEN: P3-3 2/2 / 401;
  l6_pipeline 396/396 / 556,413 (was 394/394 / 556,011); l16_rdo 370/370 /
  7,076,630; ctest 20/20 @ 375.64 s. 21/21 mutations killed: M1 wrapper
  keeps blkTxDepth (1/2; 2 == 0), M2 keeps txDepth (1/2; 2 == 0), M3 kf-Y
  gate dropped (1/2; 0 == 81), M4 kf-Y outputs swapped (1/2; 0 == 4), M5
  shut_fast_rate gate dropped (1/2; 0 == 83), M6 skipModeCtx not written
  (1/2; 84 == 0), M7 isInterCtx not written (1/2; 83 == 0), M8 skipCoeff
  uses skipMode ctx (1/2; 0 == 1), M9 allowIntrabc gate dropped (1/2;
  80 == 0), M10 approx gate < 3 (1/2; 0 == 80), M11 collect slice gate
  inverted (1/2; 0 == 80), M12 update=0 yields skipCoeff 1 (1/2; 1 == 0),
  M13 skip ctx reads skipMode (1/2; 0 == 1), M14 skipMode ctx reads skip
  (1/2; 1 == 0), M15 both-intra ctx 2 not 3 (1/2; 2 == 3), M16 one-edge
  factor 1 not 2 (1/2; 1 == 2), M17 collect drops above second ref (1/2;
  0 == 1), M18 intra_mode_context[3] 2 not 3 (1/2; 2 == 3), M19 kf-Y
  ignores left availability (1/2; 0 == 4), M20 kf-Y top reads mi[-1]
  (1/2; 4 == 1), M21 collect drops left second ref (1/2; 0 == 1). Guards
  at `ecbf2b6`: `expected_p3rd` 279 rows / 24,183 B sha256
  `B0B16575...A21175` diff 0; `expected_rdo` 665,380 B / 6,586 lines sha256
  `848C7B3B...941B1F` diff 0; GATE 920,805 B / 442 lines sha256
  `8F022E82...AB7C2B` diff 0; `expected_p2search` 60,034 B / 665 rows diff
  0; 21 `.obu` + 10 raws untouched. Deviations/notes: observed transient,
  not reproduced and not touched by P3-3 -- one standalone full l6 run
  logged `svtPmeSadLoopKernel` `CHECK(best_cost == want_cost)` `4067 ==
  4066` in `test_coding_loop_helpers.cpp`; the case passed in isolation
  12/12 and in the next two full runs; flagged as a possible pre-existing
  order/uninitialized-data flake. `inter_rate_bridge` uniform placeholders
  for `tx_size_cdf[3]` / `txfm_partition_cdf[15..20]` are not read by
  ctxgen (nor by `full_cost`); they stay P3-7 (P3-6's TX search does not
  read them either). The oracle's `ctxgen` rows run the reference
  `product_coding_loop_init_fast_loop` (not
  `svt_aom_coding_loop_context_generation` directly), so the tx_depth
  zeroing and the generation are pinned by the same rows. HBD wording as
  above; no HBD/lossless expansion; no switch-over, no driver wiring, no
  new artifact, no re-baseline.

- P3-4 (`2ef76a3`, 2026-12-17): `full_loop_core` single-DCT path.
  `src/l6_pipeline/md_core.cpp` ports the reference bodies as
  `pipeline::mdc::` functions: `av1PerformInverseTransformReconLuma`
  (`md_core.cpp:3982`; `product_coding_loop.c:695-752`, 58 nb),
  `av1PerformInverseTransformRecon` (`:4031`; `:754-953`, 195 nb),
  `getEffectiveAcBias` (`:4220`; `ac_bias.c:197`), `skipChromaRateEst`
  (`:4233`; `full_loop.c:1793`), `getStartEndTxDepth` (`:4401`;
  `product_coding_loop.c:6635-6665`, txs-off fold), `performDctDctTx`
  (`:4423`; `:5520-5845`, 308 nb), `svtAomFullLoopUv` (`:4602`;
  `full_loop.c:2033-2497`) and `fullLoopCore` (`:4837`; `:6772-6962`,
  166 nb), plus the supported leaf helpers (`av1GetMaxEob` `:3881`,
  `invTransformReconWrapper` `:3892`, `pictureCopyY/Cb/Cr`
  `:3927/:3937/:3948`, the tx_org lookup, residual kernels, 32-bit full
  distortion, max uv txsize). Production nb 834 = `md_core.cpp` 746 nb
  (`+851/-37` lines) + `md_core.h` 87 nb (`+144/-1`) + `rd_cost.h` 1 nb
  (`+6/-6`: drops the duplicate `kComponent*` constants and includes the
  existing `l16_rdo/full_loop.h` copy, `src/l16_rdo/full_loop.h:85-90`, at
  `rd_cost.h:32`). `FlCtx`/`MdCand`/`MdCandBf` gain the consumed full-loop
  window in `md_core.h` (`FlCtx::fullLoopLeaves` `:469`; `MdCandBf::
  blk_y_has_coeff` `uint16_t` `:331`). `mdStage1`/`mdStage2`/`mdStage3`
  call `(ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore)`
  (`md_core.cpp:281` / `:316` / `:426`); the drivers leave `fullLoopFn`
  null, so the P2 forced/search decision path is unchanged and all 21
  `.obu` + 10 raws stay byte-identical (switch-over is P3-10). Real leaves
  bind through `bindRealFullLoopLeaves(ctx, &quantCarrier)` (`:4391`):
  `transforms::estimateTransformN2` (`flRealEstimateTransform` `:4348`),
  `l16_rdo::quantizeInvQuantize` through a `QuantInvQuantCarrier`
  (`flRealQuantizeInvQuantize` `:4362`) and `mdc::invTransformReconWrapper`
  (`flRealInvTransformRecon` `:4377`); fixture leaves are injectable
  through `FlCtx::fullLoopLeaves` (`FullLoopLeaves` `md_core.h:176`).
  Oracle (narrowed, named): `golden_p3rd` Section 11 = 30 rows over the
  64x64 4:2:0 q100 2x2-cell fixture: `fl_recon_luma` x5 (2x2 32x32 depth 1
  masks 0x0F/0x05; 64x64 depth 2 intra and inter 0xA5A5; 64x64 depth 0),
  `fl_recon` x5 (luma+chroma, has_uv 0/1, uv_mode 0/1), `fl_tx` x6
  (inter/intra, leaves 0/1/2/3, tx-skip leaf 2 on row 4, spatial-SSE and
  TX-domain distortion rows), `fl_loop` x14 (2x2 inter grid, 2x2 intra grid,
  MDS1-style luma-only TX-domain row, skip/skip_mode/block_skip_decision
  arms). Digests are
  FNV-1a 64 over the block planes; buffers are 0x5A-sentineled so untouched
  bytes are pinned. This is NOT a compiled-SVT `full_loop_core` transcript:
  the reference body pulls ~15 function bodies plus the
  transform/quantizer/inverse-transform chains whose oracles belong to the
  transform campaign. The three leaves are exact fixture formulas in both
  `main_p3rd.c` (`:183` estimate, `:197` quantize, `:224` inv recon) and
  the replay (`test_p3_4_full_loop.cpp:188` / `:198` / `:221`
  `fixtureInvRecon`):
  estimate `coeff = residual * 8`; quantize `q = 93 (DC) / 112 (AC)` =
  `dc/ac_qlookup_QTX[100]`, `quant = trunc(coeff/q)`, `recon_coeff = quant*q`,
  eob = last nonzero scan index + 1; inverse recon
  `rec = clip(pred + recon_coeff/8)`. Everything else is reference code
  verbatim; the TXS/TXT/CFL/chroma-detector/WM-refinement arms, the
  ac_bias/SSIM distortion arms, `update_skip_ctx_dc_sign_ctx` and
  `bypass_encdec` are gated off by shims that assert if reached
  (`p3rd_shims.h:902-963`; named P3-6/P3-7/P3-8/P3-10). The replay closes
  the gap with three real-leaf tests: (a) a nonzero 32x32 inter leaf
  composed independently from `estimateTransformN2` + `quantizeInvQuantize`
  (reference q100 quant rows built from `dcQuantQtx`/`acQuantQtx` +
  reference `invert_quant`) + `invTransformReconWrapper` pins
  eob/quant/recon bytes, `full_dist == (SSD_Y+SSD_U+SSD_V) << 4` and
  `full_cost == RDCOST(33847, total_rate, full_dist)`
  (`test_p3_4_full_loop.cpp:781`); (b) the oracle zero-residual skip-mode
  row (real leaves collapse to the fixture leaves when eob == 0)
  reproduces `full_cost 1190 / total_rate 18 / full_dist 0 / skip_mode 1`
  and the three recon digests (`:868`); (c) `mdStage3` with `fullLoopFn`
  null equals a direct `fullLoopCore` call (`:915`). Bug caught by the
  oracle: `FlCtx::blk_y_has_coeff` was `uint8_t` while the reference
  `BlkStruct.y_has_coeff` is `uint16_t` (`coding_unit.h:179`) and 64x64
  tx-depth 2 has 16 TUs; the 0xA5A5 rows forced the width fix
  (`md_core.h:331`). Also caught before commit: neither oracle `main()`
  (`main_p3rd.c:2367`) nor the replay (`test_p3_4_full_loop.cpp:139`)
  called the init-time `svt_aom_build_tx_org()` / `pipeline::buildTxOrg()`
  (`transforms.c:55`; `coding_loop_helpers.cpp:575`), so every TU origin
  was (0,0); the M2 mutation (`recon is_inter=false`) survived until the
  table was built, then is killed by the 64x64 depth-2 inter digest (quad
  vs raster order). RED: first build of `test_p3_4_full_loop.cpp` against
  the pre-port tree failed to compile: `C2039 'bindRealFullLoopLeaves': is
  not a member of 'pipeline::mdc'`, `C3861 'fullLoopCore': identifier not
  found`, `C2039 'fullLoopCore': is not a member of 'pipeline::mdc'`;
  after the port was in place the replay failed 3 of 8 cases / 28 of 401
  assertions on the first run (missing `coeffRateEstLvl = 1` in the replay
  fixture: oracle 1,439,241 == port 444,428 on `fl_loop` total_rate; chroma
  residual stride bug in the test's independent composition: `eob_u 84 ==
  85`, `eob_v 113 == 73`, `full_dist 6,342,944 == 12,188,320`), fixed in
  the test fixture. Mutation table (`-tc=*P3-4*`, 8 cases / 401 assertions;
  11/11 killed):

  | mutation | killed by |
  | --- | --- |
  | M1 recon_luma rec origin +1 | 5 failed (digest) |
  | M2 recon `is_inter=false` | 1 failed (64x64 depth-2 digest; only after the tx_org init fix) |
  | M3 tx-skip branch negated | 3 cases / 111 failed |
  | M4 `fullLoopCore` inter residual negated | 3 cases / 57 failed |
  | M5 chroma gate off | 3 cases / 105 failed |
  | M6 `v_has_coeff` inverted | 2 cases / 11 failed |
  | M7 `full_lambda + 1` | 2 cases / 13 failed |
  | M8 tx_type DCT_ADST | 3 cases / 52 failed |
  | M9 spatial shift 4 -> 3 | 3 cases / 31 failed |
  | M10 `skipModeCtx = 0` | 2 cases / 4 failed |
  | M11 `skipCoeffCtx = (ctx+1)%3` | 1 case / 24 failed |

  GREEN: P3-4 8 cases / 401 assertions; l6_pipeline 406/406 / 558,139;
  l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 376.34 s. Guards at `2ef76a3`:
  GATE 920,805 B / 442 lines diff 0; expected_rdo 665,380 B / 6,586 lines
  diff 0; expected_p2search 60,034 B / 665 rows diff 0; expected_p3rd
  24,183 -> 27,418 B / 279 -> 309 rows (first 279 rows byte-identical, 30
  appended) sha256
  `9D067E338DC6997856FA7F12CE12FF9857B65D1170F450FCBB8C1B6C7964ED32`;
  21 `.obu` + 10 raws byte-identical. Shared row-count cases updated
  `byTag.size()` 10 -> 14. Deviations: (1) the 2x2 grid of 32x32 leaves
  fills the 64x64 fixture exactly, so the aligned_width/height distortion
  cropping fold is ported but unexercised; (2) fixture leaves are not the
  real transform/quantizer math - the real-leaf bridge covers one nonzero
  32x32 leaf + chroma and the zero-residual row, while 64x64 depth-2
  real-leaf recon stays oracle-only via fixture leaves; (3) `bypass_encdec`
  recon-pointer branch ported but gated off; (4) TXS-enabled
  `getStartEndTxDepth` arms and `txShortcutBypassTxTh` shortcut gated off
  (P3-6); (5) chroma detector/CFL arms gated off (P3-8).

- P3-5 (`5d2778d`, 2026-12-17): `product_full_mode_decision` (full-RD
  selector + block-signal commit). New
  `src/l6_pipeline/full_mode_decision.{h,cpp}` (79 + 237 lines; 213 nb
  production = `.cpp` 174 + `.h` 31 + `md_core.h` 8; CMake adds
  `full_mode_decision.cpp` and `tests/test_p3_5_full_md.cpp`):
  `pipeline::productFullModeDecision(ctx, bufferPtrArray,
  candidateTotalCount, bestCandidateIndexArray, env, FullMdBlk* out)`
  (`full_mode_decision.cpp:77`) ports
  `svt_aom_product_full_mode_decision` (`mode_decision.c:3882-4132`).
  `FullMdBlk` (`.h:47`) carries the `cl::ClBlk` carrier plus `cost` /
  `full_dist`; `FullMdEnv` (`.h:57`) threads `stage3TotalCount`,
  `sharpnessUnipredBias`, `isNoiseLevel`, `pictureQp`, `mdPaletteLevel`,
  `interpolationFilter`, `fullSbLambdaMd[2]`, `refMvStack[29]`,
  `refMvCount`, `interModeCtx`; `MdCand` gains `drl_index` and
  `wm_params[2]` (`MdcWmParams`, `md_core.h:114-126`; `md_core.h` `+12`
  lines / 8 nb). Behavior mirrored: strict-`<` first-min over `full_cost`
  gated by `stage3TotalCount > 1`; unipred bias `cost * uni_psy_bias[
  picture_qp] / 100` for single-ref INTER when `sharpnessUnipredBias &&
  isNoiseLevel` (`mdc::uniPsyBias`, `md_process.c:29`); cost =
  `RDCOST(full_sb_lambda_md[0], total_rate, full_dist)` written unless
  `pd_pass == PD_PASS_1 && fixed_partition`; `fillBlockModeInfo` projection
  (`:37`); INTER: `drl_index`, compound-average assert, `palette_size` 0,
  `predmv[0]`/`predmv[1]` (`hasSecondRef`), wm copy for WARPED_CAUSAL /
  GLOBALMV / GLOBAL_GLOBALMV (`copyWm` `:66`), pd_pass 1 `inter_mode_ctx` +
  `av1DrlCtx` `drl_ctx[0..1]` (NEWMV, `ref_mv_count > idx+1`) and
  `drl_ctx_near[0..1]` (`haveNearmvInInterMode`, near stack offset 1..2);
  INTRA: palette no-copy + `skip_mode_allowed = 0` (non-intrabc); TX:
  `block_has_coeff`/`cnt_nz_coeff`, `skip_mode |= !block_has_coeff` (with
  candidate y/u/v clear), `skip = !block_has_coeff`, tx_type/tx_type_uv,
  eob/quant_dc copies. `generateMdStage0Cand` (`md_inject.cpp:1549`) and
  `av1DrlCtx` (`md_slices2.cpp:428`) were already landed in P2; P3-5 adds
  compiled-SVT rows for `av1_drl_ctx` and pins it through the winner
  commit. Oracle Section 12 = 31 rows. `full_md_drl` x12: four 4-entry
  weight stacks {700,700,500,100}, {500,500,700,100}, {640,640,639,640},
  {640,639,640,639} x refIdx 0..2; the last two pin the
  `>= REF_CAT_LEVEL` (640) / `< REF_CAT_LEVEL` comparisons exactly.
  `full_md` x19: each row carries its own 78 input columns and 66 output
  columns (order in `main_p3rd.c` `emit_full_md` `:2006`, mirrored in
  `test_p3_5_full_md.cpp`; `kInputs` 78 / `kCols` 144 at `:75-76`), so the
  replay builds the fixture from the row and compares every output:
  0 = 3-cand strict-< sort (costs 5000/3000/7000; winner idx1, mode 16
  NEWMV; pd_pass 0, non-zero tx/eob/quant_dc/drl signals); 1 = NEWMV
  pd_pass 1, stack {700,700,500,100}, count 4 -> drl_ctx 0/1,
  inter_mode_ctx 77; 2 = NEARMV pd_pass 1 -> drl_ctx_near 1/2; 3 = NEWMV
  pd_pass 1, ref_mv_count 2 -> drl_ctx 0/-1; 4 = NEWMV pd_pass 1, stack
  {500,500,700,0} -> drl_ctx 2/0; 5 = GLOBALMV winner pd_pass 0 -> wm0
  (ROTZOOM 11..16) and wm1 (TRANSLATION 21..26) copied; 6 = NEARESTMV,
  motion_mode WARPED_CAUSAL, pd_pass 0 -> wm0 AFFINE 31..36, wm1 ROTZOOM
  41..46, non-zero projection fields (interp 1, angle 5/-2, filter_intra
  3, tx_depth 1, inter-intra 1, wedge use/index/sign, comp_group 1,
  interinter_type 3, mask_type 1); 7 = INTRA DC_PRED, skip_mode_allowed 1,
  has_coeff 0 -> skip 1, block_has_coeff 0, bf 0/0/0, skip_mode 0 and the
  candidate's skip_mode_allowed cleared (INTRA non-intrabc arm); 8 = INTRA
  DC_PRED, skip_mode_allowed 1, has_coeff 1 -> skip 0, skip_mode 0,
  skip_mode_allowed cleared, bf 1/1/0 preserved; 9 = INTRA palette_info
  non-null, palette_level 0 -> palette sizes 0/0 (no-copy arm), has_coeff
  0 -> skip 1; 10 = INTER skip_mode_allowed 1, has_coeff 0, input y/u/v
  1/1/1 -> skip_mode 1, block_has_coeff 0, bf y/u/v cleared 0/0/0, skip 1;
  11 = INTER skip_mode_allowed 1, has_coeff 1 -> skip_mode 0, skip 0, bf
  1/0/0 preserved; 12 = unipred bias on (noise 1, qp 20 -> 95): NEARESTMV
  1000 -> 950 beats DC 960 -> idx0; 13 = noise 0 -> no scaling, idx1;
  14 = bias on at qp 48 (100) -> idx1; 15 = tie 4000/4000 -> strict-<
  first-min idx0; 16 = single candidate (stage3_total 1) -> loop skipped,
  idx0; 17 = fixed_partition 1 + pd_pass 1 -> cost/full_dist not written
  (0), total_rate/drl/inter_mode_ctx 77 written; 18 = compound NEW_NEWMV
  winner (LAST+BWDREF, AVERAGE, comp_group_idx 0, compound_idx 1) pd_pass
  0 -> predmv[1] copied, compound average assert holds,
  av1_ref_frame_type not read. RED: no separate RED run - the port and
  oracle were written together and the replay passed its first complete
  build (2 cases / 1,325 assertions); the intermediate build failures were
  port compile errors (`C2039 'isInterSinglerefMode' is not a member of
  'pipeline::l16_rdo'` from a forward declaration inside namespace
  pipeline shadowing `::l16_rdo`; `C2039 cost/full_dist not members of
  cl::ClBlk`; `C2039 drl_index not a member of MdCand`). Per the
  first-build-pass rule the slice is proven discriminating by 24/24
  mutations killed (`-tc=*P3-5*`, 2 cases / 1,325 assertions; M1-M22 in
  `full_mode_decision.cpp`, M23-M24 in `md_slices2.cpp` `av1DrlCtx`):

  | mutation | killed by |
  | --- | --- |
  | M1 tie `<` -> `<=` | 6 failed |
  | M2 `lowestCost` init 0 | 20 |
  | M3 unipred bias neutralized | 7 |
  | M4 `isNoiseLevel` gate dropped | 7 |
  | M5 stage3TotalCount > 100 | 20 |
  | M6 fixed_partition gate removed | 2 |
  | M7 fullSbLambdaMd[0]+1 | 3 |
  | M8 drl ref_mv_count `>` -> `>=` | 1 |
  | M9 drl_near loop idx<3 -> idx<2 | 1 |
  | M10 have_nearmv always true | 7 |
  | M11 NEWMV drl_ctx gate off | 3 |
  | M12 inter_mode_ctx zeroed | 5 |
  | M13 wm GLOBALMV arm dropped | 14 |
  | M14 wm copy crosses lists | 14 |
  | M15 second-ref predmv dropped | 1 |
  | M16 predmv[0] from pred1 | 7 |
  | M17 intra skip_mode_allowed clear removed | 5 |
  | M18 skip_mode bf_y clear removed | 4 |
  | M19 skip = 0 | 4 |
  | M20 tx_type_uv from tx_type[0] | 4 |
  | M21 interp_filters zeroed | 1 |
  | M22 skip_mode |= inverted | 12 |
  | M23 av1DrlCtx >= -> > | 3 |
  | M24 av1DrlCtx < -> <= | 2 |

  GREEN: P3-5 2 cases / 1,325 assertions; l6_pipeline 406/406 / 558,139;
  l16_rdo 370/370 / 7,076,636; ctest 20/20 @ 388.93 s. Guards at `5d2778d`:
  GATE 920,805 B / 442 lines diff 0; expected_rdo 665,380 B / 6,586 lines
  diff 0; expected_p2search 60,034 B / 665 rows diff 0; expected_p3rd
  27,418 -> 34,388 B / 309 -> 340 rows (first 309 rows byte-identical, 31
  appended) sha256
  `880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F`;
  21 `.obu` + 10 raws byte-identical. Row-count cases updated 14 -> 16.
  Deviations: (1) SSIM two-pass selector gated (`tune_ssim_level > 0`);
  only the SSD->RD arm ported; (2) palette pmi/color_idx_map copy gated
  (P4); only palette_info non-null + level 0 no-copy pinned; (3)
  bypass_encdec coeff_tmp copy gated (P4); (4) compound winner at pd_pass 1
  gated (`av1_ref_frame_type` is a single-ref shim); the compound row runs
  at pd_pass 0 where it is not read; (5) generate_md_stage_0_cand already
  landed in P2 and not re-oracled; (6) 32x32 rows only, 64x64 palette rows
  unexercised; (7) inter-intra fields projection-only; (8) wm
  alpha/beta/gamma/delta copied, not oracled; `interp_filters` is copied
  (case 6 carries 1 and outputs 1) but the SWITCHABLE+skip_mode IMPLIES
  assert is not exercised (env interpolation_filter is 0 in every row).

- P3-6 (`27fa48a`, 2026-12-17): DCT-only TX search. `src/l6_pipeline/md_core.{h,cpp}`
  gains +497/-42 `.cpp` and +55/-3 `.h` = 552 added non-test src lines (net
  +507); `src/l6_pipeline/CMakeLists.txt` +2/-1 adds `tests/test_p3_6_full_tx.cpp`.
  Ported reference bodies (`pipeline::mdc::`, anchors at `964107d`):
  `getEndTxDepth` (`md_core.cpp:4407`; `product_coding_loop.c:4059-4071`),
  `searchDctDctOnly` (`:4434`; `:4475-4503`), all arms of
  `getStartEndTxDepth` (`:4458`; `:6635-6674`; the P3-4 TXS gate is removed),
  `flFullCostCtx` (`:4496`; feeds `fullCost` + the tx-size-bits calls with the
  above/left txfm-context pointers from `txfmContextArray` via `naTopPtr`/
  `naLeftPtr`), `initTxCandBf` (`:4534`; `:5039-5146`), `updateTxCandBf`
  (`:4563`; `:5148-5220`), `txTypeSearchDctOnly` (`:4591`; `:4534-5037`
  narrowed to the DCT_DCT arm, asserts `only_dct_dct`), `performTxPartitioning`
  (`:4789`; `:5222-5371`: tx_depth loop, depth-1/2 candidate buffer hand-off,
  prev-depth coeff exit threshold, per-TU coefficient bits + distortion,
  tx-size-bits RD cost for TX_MODE_SELECT, quadrant_th_sf early exit,
  best-depth write-back) and `fullLoopCore` (`:5314`) dispatch at `:5350-5371`
  mirroring `:6838-6857`: `sq_size <= 64 && start == 0 && end == 0 &&
  searchDctDctOnly(...)` runs `performDctDctTx`, else `performTxPartitioning`.
  `rightSignedShift` (`:4216`; reference `RIGHT_SIGNED_SHIFT`,
  `definitions.h:547`) replaces the plain shift and fixes a latent P3-4
  `performDctDctTx` negative-shift UB for TX_64X64 spatial=0. New `FlCtx`
  fields (`md_core.h:482-495`): `txsPrevDepthCoeffExitTh`,
  `txsIntraClassMaxDepthSq`, `txsInterClassMaxDepthSq`, `txsIntraClassMaxDepthNsq`,
  `txsInterClassMaxDepthNsq`, `txsQuadrantThSf`, `cand_bf_tx_depth_1/2`,
  `tx_depth`, `txb_itr`, `txb_1d_offset`. Oracle: `golden_p3rd` Section 13 = 68
  rows appended to `expected_p3rd.txt` (340 -> 408 rows / 34,388 -> 44,492 B,
  first 34,388 B byte-identical, sha256
  C6722D8A3782A55108213F83568AC05412E2284EB098957E457FE42F16AFCC70; Section 13
  banner `main_p3rd.c:2360`, `emit_tx_dct_only` `:2531`, `emit_tx_start_end`
  `:2604`, `emit_full_tx` `:2695`): `tx_dct_only` x22 (lines 341-362; 16
  fields = case, bsize, txDepth, isInter, reducedTxSet, mdsDoTxt, mdStage,
  useTxShortcutsMds3, performMds1, bypassTxTh, blockHasCoeff, lumaFastDist,
  bwidth, bheight, qpIndex, result; cases 0-21 span bsize 32x32/64x64/16x16/
  8x8/4x4, inter/intra, reduced 0/1, mds_do_txt 0/1, mdStage 1/2/3,
  use_tx_shortcuts_mds3 0/1, perform_mds1 0/1, bypass 0/10/10240/20000,
  block_has_coeff 0/1, luma_fast_dist 0/100/10240/20000, qp 100/0);
  `tx_start_end` x19 (lines 363-381; 26 fields = case, bsize, blkOrgX, blkOrgY,
  alignedW, alignedH, shape, isIntra, mdsDoTxs, txsEnabled, candTxDepth,
  performMds1, mdStage, bypass, blockHasCoeff, lumaFastDist, bwidth, bheight,
  qpIndex, mimicOnlyTx4x4, intraSq, intraNsq, interSq, interNsq, start, end;
  all `get_start_end_tx_depth` arms: TXS off, cand fold + class clamp (PART_N
  vs NSQ), in-picture x/y bounds blkOrg (40,0)/(0,40), 8x8/4x4 mimic_only_tx_4x4,
  bypass at/below threshold 10240/20000, mdStage 2, 32x16 PART_H, 64x64 and
  128x128); `full_tx` x27 (lines 382-408; 68 tokens = tag + 30 inputs + 37
  outputs; 32x32 2x2 leaves 0..3 and 64x64 leaves 0/2/3; tx depth 0..2;
  TX_MODE_LARGEST/SELECT; TXS on; TXT on/off; class max sq/nsq 0..2;
  prev_depth_exit 255; quadrant_th 10 and 1; bypass hit/miss/off;
  apply_pf_on_coeffs; use_tx_shortcuts_mds3; mimic 8x8; spatial SSE vs
  TX-domain distortion; coeff_rate_est_lvl 0/1; srcMode 0/1/3; skip ctx 0/1;
  blk_skip_decision 0/1; skip_mode_allowed 1). `extract_p3rd.ps1` 304 -> 323
  lines / 23,287 -> 24,967 B (`Emit-Block` calls 145 -> 158; +13 P3-6 bodies:
  `av1_ext_tx_used` 4907, `tx_type_group` 4917, `get_end_tx_depth` 4933,
  `copy_txt_data` 4948, `get_tx_type_group` 4981, `search_dct_dct_only` 5004,
  `av1_txt_rate_est` 5035, `derive_ssim_threshold_factor_for_tx_type_search`
  5061, `tx_type_search` 5066, `init_tx_cand_bf` 5572, `update_tx_cand_bf`
  5682, `perform_tx_partitioning` 5757, `get_start_end_tx_depth` 6237;
  `svt_p3rd_gen.c` 5,708 -> 6,752 lines / 341,079 -> 399,046 B (+1,044 /
  +57,967 B); `p3rd_shims.h` 976 -> 1,048 lines / 47,088 -> 50,250 B (+93/-21)
  gains `TxsControls`/`TxtControls` (`:735-758`), `ModeDecisionContext` and
  sequence/picture fields + gated no-op shims; `main_p3rd.c` 2,382 -> 2,974
  lines / 115,567 -> 147,368 B (+531/-5)). Replay test
  `src/l6_pipeline/tests/test_p3_6_full_tx.cpp` (741 lines, 3 cases / 1,062
  assertions: tx_dct_only 23, tx_start_end 39, full_tx 1,000);
  `test_p3_4_full_loop.cpp` section 7 rewritten to pin the P3-6
  `getStartEndTxDepth` arms (70/-16 lines); row-count cases
  `test_p3_1_full_cost.cpp` and `test_p3_2b_txb.cpp` 16 -> 19 tags plus the
  three new tag counts (22/19/27). RED: `cmake --build build --config
  Release --target av1_l6_pipeline_tests` failed at link with `error LNK2019:
  unresolved external symbol` for `pipeline::mdc::searchDctDctOnly` referenced
  from `test_p3_6_full_tx.obj` plus `fatal error LNK1120: 1 unresolved
  externals`. Captured during the port (not the committed RED run): full_tx
  case 3 failed 9 assertions (TX-domain per-TU distortion overwritten by
  `pictureFullDistortion32Single`'s set-to-zero contract and the [0][1]/[0][0]
  DIST_CALC slot mix-up), then the 64x64 rows failed (negative
  `RIGHT_SIGNED_SHIFT` shift for TX_64X64), and the residual plane copy in
  `initTxCandBf` used the element stride as bytes (fixed; 120 -> 41 -> 9 -> 0
  failed assertions over the debugging passes). GREEN: P3-6 3/3 / 1,062;
  P3-4 8/8 / 417 (was 8/8 / 401 before the section-7 rewrite);
  l16_rdo 370/370 / 7,076,640; full ctest 20/20 @ 376.92 s (first run 19/20:
  l16_rdo 369/370 with the stale `byTag.size() == 16` assertion in
  `test_p3_1_full_cost.cpp`, fixed 16 -> 19). 10/10 mutations killed
  (`-tc=*P3-6*,*P3-4*`, 11 cases / 1,479 assertions baseline):

  | mutation | killed by |
  | --- | --- |
  | M1 `getEndTxDepth` 8x8 -> 2 | 1 failed; tx_start_end row 9 end |
  | M2 in-bounds check -> true | 2 cases / 3 |
  | M3 inter sq/nsq class max swapped | 2 / 8 |
  | M4 prev-depth `<` -> `>` | 1 case / 222 failed, 24 rows |
  | M5 spatial per-TU `<< 4` on the accumulator | 18 failed; rows 17,19 |
  | M6 `rightSignedShift` -> plain `>>` | 9; row 18 |
  | M7 `updateTxCandBf` zeroes `eob_y` | 26; 12 rows |
  | M8 quadrant `>` -> `<` | 9; row 26 |
  | M9 lvl-0 coeff-bits base 3000 -> 4000 | 4; rows 15,20 |
  | M10 mimic sq_size 8 -> 16 | 5 |

  Gates/deviations: (1) intra TXS and multi-type TXT are named P3-6b assert
  gates: rows are INTER + `update_skip_ctx_dc_sign_ctx == 0`,
  `tx_initialize_neighbor_arrays` / `tx_update_neighbor_arrays` /
  `av1_intra_luma_prediction` / `svt_aom_get_qp_based_th_scaling_factors` /
  `svt_aom_satd` are assert-gated shims, and `txTypeSearchDctOnly` asserts
  `only_dct_dct` (the non-DCT_DCT tx-type candidate loop is not exercised);
  (2) ac_bias/psy and tune_ssim full distortion are asserted out (0); (3)
  `updateTxCandBf` copies the 16 luma `quant_dc_y` bytes only; the reference's
  64-byte `memcpy` over-copies into u/v/eob.y, overwritten before any read
  (named); (4) TX_64X64 TX-domain distortion uses the reference stride/cap 32,
  i.e. only the top-left 32x32 coefficient window is measured; (5) the per-TU
  spatial `<< 4` shift is applied to the TU's local values, not the
  accumulator; (6) FLAGGED pre-existing P3-1 defect, NOT fixed (append-only
  prefix): reference `svt_aom_init_xd` (`adaptive_mv_pred.c:1061-1062`) and
  `set_mi_row_col` (`entropy_coding.c:4704-4705`) set `xd->n8_w/n8_h =
  mi_size_wide/high[bsize] = bwidth>>2 / bheight>>2`, but the P3-1 fixture
  uses `>> 3`: at `964107d` those lines are `main_p3rd.c:388-389` (fixture
  init), `:471-472` (`g_above`), `:624-625` (`g_left`), and `rd_cost.cpp:188-189`
  (`n8W/n8H`); the P3-6 commit message and design note cite
  `main_p3rd.c:381-382,464-465,617-618`, which are the `5d2778d` line numbers
  before the P3-6 header comment grew. `n8_w/n8_h` are read only by
  `set_txfm_ctxs` after the tx-size bits are computed, so TX costs are
  identical; what differs is that the TX_MODE_SELECT write-back fills 4 of
  the block's 8 txfm-context entries per row. `emit_full_tx` sets
  `g_xd.n8_w/n8_h = block_size_wide/high[bsize] >> 3` before every `full_tx`
  row (`main_p3rd.c:2766-2769`) to stay P3-1-consistent; rows 4,5 are the
  only TX_MODE_SELECT rows (the commit message's "rows 4,5 set ..." names
  where the write-back is observable, not the full extent of the fixture
  reset). Fix forward at the P3-10 re-baseline (change both to `>> 2` /
  `mi_size_wide` and re-baseline `fc_txsz`/`fc_txsz_wrap` + `full_tx` rows
  4,5); (7) no driver switch-over (P3-10): drivers leave `txsEnabled` 0, no
  `.obu` changes.

  P3-5 correction paragraph (applied in `27fa48a`, no oracle row bytes
  changed): the docs-p3c corrections were applied to the design doc (+126/-8,
  `docs/p3_full_rd_design_2026-12-17.md`) and to the `main_p3rd.c` comments;
  the README/provenance P3-5 descriptions already matched the committed rows.
  The corrected facts: `full_md` case 0's winner at idx1 is NEWMV (mode 16,
  cost 3000) over idx0 NEARMV (mode 14, cost 5000); case 7 measures `skip` 1,
  `skip_mode` 0, `block_has_coeff` 0, bf 0/0/0 (the non-intrabc INTRA arm
  clears `skip_mode_allowed`; the `skip_mode` 1 + bf-clear arm is INTER case
  10); "18 full_md cases" -> 19; `kComponent*` already lived at
  `src/l16_rdo/full_loop.h:85-90` since `ea1300b` (P3-4 only drops the
  `rd_cost.h` duplicate and includes it); generator growth recorded: P3-4
  +1,688 lines / +90,223 B (3,738 -> 5,426 lines / 236,535 -> 326,758 B),
  P3-5 +282 / +14,321 B (5,426 -> 5,708 / 326,758 -> 341,079 B), P3-6
  +1,044 / +57,967 B (5,708 -> 6,752 / 341,079 -> 399,046 B).

- P3-7a (`964107d`, 2026-12-18 00:04 -0500): real default `tx_size_cdf` /
  `txfm_partition_cdf` (l7 `InterFc` + l6 rate bridge). 78 added / 22 deleted
  non-test src lines (net +56) + `src/l6_pipeline/CMakeLists.txt` +2/-1;
  tests +178/-8; tools +95/+18; `docs/p3_full_rd_design_2026-12-17.md` +78;
  15 files, +519/-31 total (tests +178/-8; new tools +95/+18 for
  `extract_tx_cdfs.ps1` + `tx_cdfs_ref.inc`; `main_p3rd.c` +66;
  `expected_p3rd.txt` +4; docs +78). New `tools/extract_tx_cdfs.ps1` (95
  lines / 4,608 B) mechanically copies the two
  reference tables verbatim from `third_party/SVT-AV1/Source/Lib/Codec/
  cabac_context_model.c:587-592` (`default_txfm_partition_cdf`, 21 rows) and
  `:666-671` (`default_tx_size_cdf`, 4x3 rows; no hand-transcribed values),
  validates AOM_CDF-only row lines + ASCII + LF, and writes
  `src/l7_entropy/txfm_partition_cdfs_default.inc` (7 lines / 606 B),
  `src/l7_entropy/tx_size_cdfs_default.inc` (7 lines / 520 B) and the
  oracle's independent copy `tools/golden_gen/tx_cdfs_ref.inc` (18 lines /
  1,285 B). l7: `src/l7_entropy/inter_symbols.h` +16 gains `InterFc`
  `txfm_partition_cdf[21][CDF_SIZE(2)]` and `tx_size_cdf[4][3]
  [CDF_SIZE(3)]` (`:287-288`), sized by `entropy::kMaxTxCats=4`,
  `kTxSizeContexts=3`, `kMaxTxDepth=2`, `kTxFmPartitionContexts=21`
  (`:249-252`; k-named because `l16_rdo/rate_est.h` defines the reference
  names as macros and the bridge TU includes both headers);
  `src/l7_entropy/inter_symbols.cpp` +15 adds the two default extracts
  (`:117-122`) and the two `initDefaultInterFrameContext` memcpys
  (`:166-170`; reference `COPY_CDF(txfm_partition_cdf, ...)` /
  `COPY_CDF(tx_size_cdf, ...)` at `cabac_context_model.c:750,786`).
  Bridge: `src/l6_pipeline/inter_rate_bridge.{h,cpp}` (+19/-12 `.cpp`,
  +14/-10 `.h`) replaces the P3-1 uniform-row loops with
  `copyFamily(syn->tx_size_cdf, ifc->tx_size_cdf)` and
  `copyFamily(syn->txfm_partition_cdf, ifc->txfm_partition_cdf)` (`:123-124`)
  + two `static_assert`s on the l7/l16 byte-layout equality (`:26-32`);
  `initFrameRateTables` (`l16_rdo/md_inject.cpp:1795`; called at
  `inter_rate_bridge.cpp:158`) derives the real `txSizeFacBits` /
  `txfmPartitionFacBits` through `svt_aom_get_syntax_rate_from_cdf`
  (`md_rate_estimation.c:228-236`); header scope comment (`:19-31`) names the
  remaining uniform families (y_mode / cfl_* / restore / intrabc). Oracle:
  `golden_p3rd` Section 14 = 4 `tx_cdf` rows appended (408 -> 412 rows /
  44,492 -> 44,628 B, first 44,492 B byte-identical, sha256
  2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB; Section
  14 banner `main_p3rd.c:2893`, `#include "tx_cdfs_ref.inc"` `:249`,
  `emit_tx_cdf` `:2913`, called at `:2972`): row 0 = 0, table 0, count 21,
  hash 3052252290203792866 (reference `default_txfm_partition_cdf` bytes);
  row 1 = 1, table 1, count 12, hash 3039682267266677382 (reference
  `default_tx_size_cdf` bytes); row 2 = 2, table 2, count 36, hash
  2332715083853330627 (derived `tx_size_fac_bits[4][3][3]` int32; cat 0's
  depth-2 cost is 0 because its rows are AOM_CDF2 two-symbol rows); row 3 =
  3, table 3, count 42, hash 2336482101281119171 (derived
  `txfm_partition_fac_bits[21][2]` int32). Hash = FNV-1a 64 over the
  little-endian bytes masked to 62 bits (`tx_cdf_fnv1a64` in both
  `main_p3rd.c` and the replay). Replay test
  `src/l6_pipeline/tests/test_p3_7_tx_cdfs.cpp` (166 lines, 2 cases / 114
  assertions): case 1 replays the `InterFc` defaults (hash rows 0,1 +
  readable pins from `cabac_context_model.c:588,667,668,670`, incl.
  `tx_size_cdf[0][0][2] == 0`), case 2 the bridge-derived
  `txSizeFacBits`/`txfmPartitionFacBits` (hash rows 2,3 + depth-cost
  positivity); the multi-MB `InterRateTables` is heap-allocated. Row-count
  cases 19 -> 20 tags + `tx_cdf` 4 in `test_p3_1_full_cost.cpp` and
  `test_p3_2b_txb.cpp`. RED: the replay was written against the extracted
  oracle rows after wiring the extract + l7 defaults + bridge; first complete
  run 2 cases / 0 passed / 2 failed, 28 assertions / 15 passed / 13 failed
  (the `InterFc` hash and readable pins read garbage because the l7/bridge
  objects restored around the P3-6 commit split kept pre-split mtimes and
  MSBuild did not rebuild them against the new `InterFc` layout; fixed by
  touching those sources and rebuilding); the bridge case then crashed with
  `SIGSEGV - Stack overflow` because the test put `InterRateTables` on the
  stack (now heap-allocated). GREEN: P3-7 2/2 / 114 assertions; l6 P3* 25/25
  / 4,305 (commit-message count; the per-slice sum is 4,304 - see
  `docs/provenance.md` count notes); l7 103/103 / 97,676; l16 370/370 /
  7,076,640; full ctest 20/20 @ 376.93 s. 6/6 mutations killed
  (`-tc=*P3-7*`, 2 cases / 114 assertions baseline):

  | mutation | killed by |
  | --- | --- |
  | M1 `initDefaultInterFrameContext` drops the `tx_size` memcpy | 2 cases / 29 failed |
  | M2 `txfm_partition` memcpy half size | 2 / 13 |
  | M3 bridge `tx_size_cdf` back to uniform rows | 1 / 4 |
  | M4 bridge `txfm_partition_cdf` back to uniform rows | 1 / 1 |
  | M5 one txfm default value off by 1 | 1 / 2 |
  | M6 one tx_size default value off by 1 | 1 / 2 |

  Deviations / open items: (1) P3-7b (config/stats) not started; (2) families
  outside the l7 split stay uniform rows in the bridge (y_mode / cfl_* /
  restore / intrabc), unchanged from P2; (3) oracle and l7 tables come from
  the same extraction script but are separate copies
  (`src/l7_entropy/*.inc` vs `tools/golden_gen/tx_cdfs_ref.inc`), so the
  replay compares two independently built artifacts and the reference hash
  rows are over the reference-extract bytes; (4) no driver switch-over
  (P3-10): the bridge derives real tx-size / txfm-partition rates, but the
  forced-decision drivers consume none; the 21 `.obu` are unchanged.

- P3-7b (`fae3c5d`, 2026-12-18 00:45 -0500): default mode-decision-config
  composition + coeff-level derivation. 12 files, +3,887/-9: the existing
  EMC2 `src/l16_rdo/mode_config.{h,cpp}` gains +600 / +158 src lines (at
  `dbc34b2` it is 8,768 LF / 343,686 B + 2,290 LF / 101,420 B; at `7fc81f1`
  9,368 LF / 367,110 B + 2,448 LF / 108,639 B); the new functions sit at the
  end of the existing files (`src/l16_rdo/mode_config.cpp:8800` /
  `:8817` / `:8834` for `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` /
  `deriveMdCfgDefault`; `src/l16_rdo/mode_config.h:2334` `struct MdCfgPcs`,
  `:2382` `struct MdCfgOut`, `:2437` `deriveMdCfgDefault`, `:2442` /
  `:2444` the coeff-level declarations, at `7fc81f1`). Also new
  `src/l16_rdo/tests/test_p3_7b_mode_cfg.cpp` (+417; 425 lines / 19,526 B at
  `7fc81f1`), row-count bumps `test_p3_1_full_cost.cpp` (+8/-5) and
  `test_p3_2b_txb.cpp` (+4/-2) both 20 -> 22 tags + `mode_cfg` 118 /
  `coeff_lvl` 36, `src/l16_rdo/CMakeLists.txt` +1/-1, and the oracle:
  `extract_p3rd.ps1` +31, `p3rd_shims.h` +214, `main_p3rd.c` +856,
  `expected_p3rd.txt` +154, `svt_p3rd_gen.c` +1,328,
  `docs/p3_full_rd_design_2026-12-17.md` +116/-1.
  Ported (`l16_rdo::mode_config`, anchors at `7fc81f1`): `MdCfgPcs` (42
  reference inputs), `MdCfgOut` (61 outputs) and `deriveMdCfgDefault`
  reproduce `svt_aom_sig_deriv_mode_decision_config_default`
  (`enc_mode_config.c:8981-9557`) over the P3-10-used field set, reusing the
  landed EMC helpers (`getFilterIntraLevelDefault`, `getIntraModeLevelsDefault`,
  `getInterCompoundLevel`, `getChromaLevelDefault`, `getInterIntraLevel`,
  `getObmcLevel`, `getNicLevelDefault`, `getDisallow4x4Default`,
  `getBypassEncdecDefault`, `getNsqGeomLevelDefault`, `getNsqSearchLevelDefault`,
  `getUpdateCdfLevelDefault`, `setCdfCtrls`, `mfmvCtrls`,
  `setPicPd0LvlDefault`, `getDlfLevelDefault`, `setDlfCtrls`).
  `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` port
  `derive_intra_coeff_level` / `derive_inter_coeff_level`
  (`md_config_process.c:623-683`). The 61 outputs are rdoq / coeff-shaving /
  rate-est / CDF mv+se+coef+enabled / filter-intra / HP-MV+WM+switchable /
  OBMC / approx-inter-rate / skip-intra / intra + dist-ang / cand-reduction /
  TXT + tx-shortcut / PD0 bias / interp search + filter / chroma / CFL /
  new-nearest + unipred3x3 + bipred3x3 injection / inter-compound /
  dist-based-ref-pruning / spatial-SSE / NSQ geom + search / inter-intra /
  TXS + TX mode / NIC / MDSQ + MDNSQ + MDPME + ME-subpel + PME-subpel / MDS0
  / disallow-4x4 / bypass-encdec / PD0 lvl / depth-removal / block-based-
  depth-refinement / LPD1 / lambda weight / use-ref-frame-MVs / DLF
  enabled+SB+pick+avg+refY+refUV+convergence+zero+prev + accurate-part-ctx.
  Oracle: `golden_p3rd` Section 15 = 154 rows appended (`expected_p3rd.txt`
  412 -> 566 rows / 44,628 -> 72,782 B, first 44,628 B byte-identical,
  sha256 992BEB09BF98C941F58E01ABBBA66464E2F9C5B8273AA17991C1BA6324882223;
  Section 15 banner `main_p3rd.c:2984` at `7fc81f1`, `emit_mode_cfg`
  `:3300`, `emit_coeff_lvl` `:3798`, calls `:4252-4253`):
  - `mode_cfg` x118 (lines 413-530; 105 tokens = tag + case + 42 inputs + 61
    outputs; layout comment `main_p3rd.c:2984-3014`): fixture sweep over
    enc modes MR(-1) and M0..M13 (cases 0-14), temporal layer 0/1, I/B slice,
    transition, sc_class5, highest layer, non-ref, error-resilient,
    inputResolution 0/1/3/4/5/6 (240p..8K; base is 2), picture_qp
    10/15/16/55/56/61/62/63,
    extended-CRF offsets 1/2/4, tunes 3/3/2, coeff_lvl 0/1/3, fast_decode
    1/2, seq_qp_mod bands 40/44/46/47/57/61/62, mfmv/tpl/r0 boundary (case
    62 sets `r0Bp` 40 at tl2), ref-L0/L1 mfmv arms, HP-MV thresholds
    128/150/196, WM/hier axes, depth-removal, block-based depth refinement,
    LPD1 (incl. sb128 / sc_class5), DLF flag 0/1/2 (case 103 sets
    `enableDlfFlag` 2 at ENC_M12), ref-list pruning, inter-intra / iic,
    intrabc and segmentation; `mcBase` `main_p3rd.c:3081`, `mc_emit` `:3128`.
  - `coeff_lvl` x36 (lines 531-566; 9 tokens = tag + case, isIntra,
    normMeDist, picAvgVariance, qp, inputResolution, coeffLvl, want): every
    row satisfies `derive_*_coeff_level == want`; thresholds are the
    reference buckets (`definitions.h:254-260` scaled 1.7/1.3/1.2 by
    resolution); inter rows sweep normMeDist 100..18,000 at res 0/2/3/6 (two
    qp 0 rows exercise MAX(1,qp)=1); intra rows sweep picAvgVariance
    700..6,000 at res 0..6 (three qp 20 rows at res 0); `want` equals the
    derived level on all 36 rows.
  Replay test `test_p3_7b_mode_cfg.cpp` (4 cases / 7,656 assertions, 417
  added lines at `fae3c5d`): case 0 coeff_lvl replay, case 1 118 x 61
  mode_cfg replay, case 2 readable pins for the P3-10 inter full-RD cell
  levels (cases 0 MR, 1 M0, 2 M1, 3 M2, 4 M3, 12 M11, 13 M12, 14 M13 and 10
  M9 DLF), case 3 prefix chain + tag counts. `extract_p3rd.ps1` 323 -> 354
  lines / 24,967 -> 27,870 B (`Emit-Block` calls 158 -> 180; file table adds
  `enc_mode_config.c` / `md_config_process.c` at `:50-51`; 22 bodies at
  `:329-350`); `svt_p3rd_gen.c` 399,046 -> 453,993 B (LF 6,752 -> 8,080;
  non-blank 6,260 -> 7,497; the commit message's "7,497 lines" is the
  non-blank count); `p3rd_shims.h` 1,048 -> 1,262 lines / 50,250 -> 59,411 B
  (+214); `main_p3rd.c` 2,974 -> 3,830 lines / 147,368 -> 174,496 B (+856).
  RED: the replay was written against the new API; compiling it with
  `mode_config.{h,cpp}` at the pre-slice tree fails C2039
  `'deriveIntraCoeffLevel': is not a member of 'l16_rdo::mode_config'`, C2039
  `'MdCfgPcs'`, C3861 `'deriveInterCoeffLevel'`, C2737 `'got': const object
  must be initialized`, `LNK2019` for `deriveMdCfgDefault` /
  `deriveIntraCoeffLevel` / `deriveInterCoeffLevel` + `LNK1120: 3 unresolved
  externals`. First complete build with the port failed only the 4
  hand-written readable-pin assertions; all 118 x 61 mode_cfg and 36
  coeff_lvl rows replayed green. GREEN: P3-7b 4/4 / 7,656; l16 374/374 /
  7,084,298; l6 411/411 / 559,337 (P3-2b filter 6/6 / 882); full ctest 20/20
  @ 375.93 s. 16/16 mutations killed (`-tc=*P3-7b*`, baseline 4 cases /
  7,656):

  | mutation | killed by |
  | --- | --- |
  | M1 rdoq ladder M10 -> M9 | 7 failed |
  | M2 cdf update level base -> 1 | 52 |
  | M3 hp-mv `<` -> `<=` | 1 |
  | M4 wm hier<=3 base 1 -> 2 | 1 |
  | M5 switchable drops the OBMC arm | 28 |
  | M6 txt ladder M10 -> M9 | 7 |
  | M7 lambda qp>=16 -> >=17 | 1 |
  | M8 nsq_search qp -> 0 | 9 |
  | M9 depth-removal M1 -> M0 | 49 |
  | M10 IQ lambda +128 -> +127 | 2 |
  | M11 inter coeff HIGH `>` -> `>=` | 1 |
  | M12 pme_subpel always 1 | 116 |
  | M13 dlf enable_dlf_flag=2 shift -3 -> -2 | 1 |
  | M14 r0-modulation `<` -> `<=` | 2 |
  | M15 mfmv drops the ref-L0 arm | 1 |
  | M16 mfmv drops the ref-L1 arm | 1 |

  A first M5 variant (drop `!error_resilient_mode` from allow_warped_motion)
  survived as an equivalent mutant (the wm block already zeroes wm_level on
  error_resilient_mode) and was replaced by the switchable-OBMC mutation. Two
  fixture adjustments were driven by the sweep: the r0 == r0_th boundary
  (`r0=0.40` at tl2) and `enable_dlf_flag=2` at ENC_M12 (-3 -> M9 vs -2 ->
  M10 crosses the DLF ladder). Deviations / open items: (1) the P3-7b stats
  half (`svt_aom_update_stats` / `svt_aom_update_part_stats`) is NOT landed
  and is now P3-7c; measured P3-10 need: the P3-10 switch-over decides per
  block inside one 64x64 SB, the reference calls `svt_aom_update_stats` only
  from `update_b`'s `update_se` tail after the encode step
  (`coding_loop.c:1729-1734`) and `svt_aom_update_part_stats` only from
  `svt_aom_encode_sb` (`coding_loop.c:1849`), and the CDF rows they write are
  consumed at the next SB/frame boundary (`enc_dec_process.c:2806-2905`);
  P3-10 consumes the config composition + `sigDerivEncDec*` +
  `av1LambdaAssignMd` (now fed `lambda_weight`), not `update_stats`; P3-7c
  binds the real functions, adds the missing `y_mode` / `cfl_*` / `intrabc`
  CDF families and `UpdatePartStatsFn`, and is required for multi-SB /
  multi-frame CDF parity (P4-3/P4-6); (2) rtc / allintra dispatchers not
  ported (P4); (3) `scs->input_resolution` and `ppcs->input_resolution` are
  separate carrier inputs and the oracle fixture sets both from one column;
  (4) `hbd_md` is the pinned 0 fold in the lpd1 gate (P4-10 hbd). No driver
  switch-over (P3-10); 21 `.obu` + 10 raws unchanged.

- P3-8a (`7fc81f1`, 2026-12-18 01:28 -0500): CFL kernels + cost/alpha. New
  `src/l6_pipeline/md_cfl.{h,cpp}` (75 lines / 3,901 B + 310 lines / 15,780 B;
  +385 added src lines, 347 non-blank added) + `src/l6_pipeline/md_core.h`
  +10; 15 files, +2,427/-19 total (the other changes:
  `test_p3_4_full_loop.cpp` +316/-1 for the P3-8 cases, `test_p3_7b_mode_cfg.cpp` +11/-3,
  `test_p3_1_full_cost.cpp` +10/-2, `test_p3_2b_txb.cpp` +10/-2,
  `test_coding_loop_driver.cpp` +6/-4, `src/l6_pipeline/CMakeLists.txt`
  +1/-1, `extract_p3rd.ps1` +30, `main_p3rd.c` +432, `p3rd_shims.h` +96/-6,
  `svt_p3rd_gen.c` +526, `expected_p3rd.txt` +455 and
  `docs/p3_full_rd_design_2026-12-17.md` +139).
  Scope finding: in `full_loop_core` the CFL arm is gated by
  `!is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled &&
  max(bh,bw) <= 32` (`product_coding_loop.c:6880-6896`); every P3-10
  inter-grid candidate is an inter mode (or inter-intra), so CFL is NOT on
  the P3-10 64x64 inter-grid critical path. CFL and the independent/S3 uv
  search become reachable at intra-MDS3 (P4 keyframe path) or if the P3-10
  candidate set admits intra candidates; per the slice contract this commit
  lands the kernels + oracle (P3-8a) and keeps `cfl_prediction` /
  `check_best_indepedant_cfl` driver gates as P3-8b. Ported (anchors at
  `7fc81f1`): `cflIdxToAlpha` (`src/l6_pipeline/md_cfl.cpp:52`;
  `intra_prediction.h:134-142`), `cflPredictLbd` (`:64`; `cfl_c.c:26-41`
  over `get_scaled_luma_q0` `:16-20` + `clip_pixel_highbd`),
  `cflLumaSubsampling420Lbd` (`:79`; `intra_prediction.c:421-443`),
  `subtractAverage` (`:91`; `:451-477`), `computeCflAcComponents` (`:110`;
  `product_coding_loop.c:3633-3676`, luma recon via the landed
  `av1PerformInverseTransformReconLuma`), `av1CostCalcCfl` (`:136`;
  `:3327-3488`; CB/CR arms through the landed `svtAomFullLoopUv`) and
  `mdCflRdPickAlpha` (`:203`; `:3500-3631`). `svt_aom_get_intra_uv_fast_rate`
  (`rd_cost.c:476-530`) was already ported as `l16_rdo::getIntraUvFastRate`
  (`src/l16_rdo/rate_est.cpp:1819`); the `cfl_uvrate` rows replay against
  that landed function (no new code). `md_core.h` carriers: `MdCand`
  `cfl_alpha_idx` / `cfl_alpha_signs` (`:163-164`), `FlCtx` `predBufQ3` /
  `scratchPrediction` / `cflItrTh` / `allowScreenContentTools` /
  `allowIntrabcFrame` (`:334-338`).
  Oracle: `golden_p3rd` Section 16 = 455 rows appended (`expected_p3rd.txt`
  566 -> 1,021 rows / 72,782 -> 91,495 B, first 72,782 B byte-identical,
  sha256 4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9;
  Section 16 comment `main_p3rd.c:3018-3061` at `7fc81f1`,
  `emit_cfl_alpha` `:3899`, `emit_cfl_predict` `:3915`, `emit_cfl_ac`
  `:3952`, `emit_cfl_ac_comp` `:4022`, `fl_cfl_cost_setup` `:4059`,
  `emit_cfl_cost` `:4085`, `emit_cfl_pick` `:4125`, `emit_cfl_uvrate`
  `:4157`, calls `:4254-4260`). `extract_p3rd.ps1` 354 -> 384 lines /
  27,870 -> 30,272 B (`Emit-Block` calls 180 -> 196; file table adds
  `cfl_c.c` / `intra_prediction.c` / `intra_prediction.h` at `:52-54`; 16
  bodies at `:362-377`, incl. `g_uv2y`, `get_uv_mode`, `is_chroma_reference`,
  `av1_is_directional_mode`, `cfl_idx_to_alpha`, `clip_pixel_highbd`,
  `svt_aom_allow_palette`, `svt_aom_allow_intrabc`, `get_scaled_luma_q0`,
  `svt_cfl_predict_lbd_c`, `svt_cfl_luma_subsampling_420_lbd_c`,
  `svt_subtract_average_c`, `compute_cfl_ac_components`,
  `av1_cost_calc_cfl`, `md_cfl_rd_pick_alpha`,
  `svt_aom_get_intra_uv_fast_rate`); `svt_p3rd_gen.c` 453,993 -> 480,948 B
  (LF 8,080 -> 8,606; non-blank 7,497 -> 7,977); `p3rd_shims.h` 1,262 ->
  1,352 lines / 59,411 -> 64,076 B (+96/-6: CFL constants/enums
  `CFL_BUF_LINE`/`SQUARE`, `CFL_ALPHABET_SIZE*`, `CFL_JOINT_SIGNS`,
  `CFL_SIGN_*`, `CFL_IDX_*`, `UvPredictionMode`, `PALETTE_UV_MODE_CONTEXTS`,
  `DIRECTIONAL_MODES`, `MAX_ANGLE_DELTA`, rtcd shims + hbd stubs,
  `INTRA_INVALID`, `g_uv2y`/`get_uv_mode`/`is_chroma_reference`/
  `av1_is_directional_mode`/`cfl_idx_to_alpha`/`clip_pixel_highbd`/
  `svt_aom_allow_palette`/`svt_aom_allow_intrabc`, the
  `MdRateEstimationContext` CFL/uv fac families,
  `FrameHeader.allow_screen_content_tools`, `Ppcs.slice_type`, `MdCtx`
  `pred_buf_q3`/`scratch_prediction_ptr`); `main_p3rd.c` 3,830 -> 4,262
  lines / 174,496 -> 194,117 B (+432). Rows (lines 567-1021):
  - `cfl_alpha` x256 (567-822; 6 tokens = tag + case, jointSign, plane,
    alphaIdx, alphaQ3): all 8 joint signs x 2 planes x 16 alphabet indices;
    the 33 distinct alpha values -16..16 incl 0; plane 0 (U) indices are
    `k << 4`, plane 1 (V) indices are `k`.
  - `cfl_predict` x126 (823-948; 11 tokens = tag + case, w, h, alphaQ3,
    inPlace, d00, d0w, dh0, dhw, dstHash): 9 chroma sizes (4x4, 8x8, 16x16,
    8x4, 4x8, 16x8, 8x16, 16x4, 4x16) x 7 alphas {-16,-9,-1,0,1,5,16} x
    out-of-place/in-place; `pred_buf_q3` pattern
    `((r*7 + c*13 + 5) % 31 - 15) * 48` (exercises clipping), pred plane
    `90 + (r*5 + c*9 + 3) % 60`, dst prefilled 0xA5; 4 edge samples + FNV.
  - `cfl_ac` x7 (949-955; 10 tokens = tag + case, w, h, hashBefore,
    sumBefore, hashAfter, sumAfter, firstAfter, lastAfter): subsample +
    subtract average over luma 32x32 stride 32 `96 + (r*11 + c*17 + 5) % 64`
    for shapes 8x8, 16x8, 8x16, 16x16, 32x32, 32x16, 16x32; hashes/sums over
    the `(w/2 x h/2)` chroma region at stride 32.
  - `cfl_ac_comp` x7 (956-962; 10 tokens = tag + case, bsize, txDepth, yMask,
    hashCflTemp, hashQ3, sumQ3, firstQ3, lastQ3): `compute_cfl_ac_components`
    over the Section 11 recon fixture; 32x32 d1 masks 0xF/0x5/0x0 (cases
    0-2), 32x32 d0 0x1 (3), 64x64 d2 0x1/0x5 (4-5), 64x64 d0 0x1 (6).
  - `cfl_cost` x33 (963-995; 14 tokens = tag + case, bsize, leaf, alphaIdx,
    signs, checkDc, coeffBits, fullSsdRes, fullSsdPred, hashScratchU,
    hashScratchV, firstScratchU, lastScratchV): `av1_cost_calc_cfl`
    (COMPONENT_CHROMA) over the 32x32 DC fixture: all 8 signs at idx 0x00
    (cases 0-7), 15 alpha magnitudes 0x11..0xFF with signs 7 (8-22), mixed
    pairs 0x53/0x4C/0x07/0x80/0xF1 (23-27), `check_dc=1` pair (28-29),
    leaves 1/2/3 (30-32).
  - `cfl_pick` x6 (996-1001; 12 tokens = tag + case, bsize, leaf, itrTh,
    alphaIdx, signs, bestRd, nonCflBits, nonCflDist, hashScratchU,
    hashScratchV): `md_cfl_rd_pick_alpha` for leaves 0..3 at itr_th 1 and
    leaves 0/1 at itr_th 2; picks (idx 17, signs 3), (33, 6), (0, 6), (2, 6);
    itr_th 1 and 2 pick the same on leaves 0/1; `nonCflBits`/`nonCflDist` are
    the `check_dc=1` pair.
  - `cfl_uvrate` x20 (1002-1021; 12 tokens = tag + case, bsize, mode, uvMode,
    angleDelta, alphaIdx, signs, useAccurate, allowScreen, paletteKind,
    rate): `svt_aom_get_intra_uv_fast_rate` over bsize 32x32 (cases 0-15),
    64x64 (16), 4x4 (17), 8x8 (18), 16x16 (19); directional/smooth/CFL uv
    modes, angle deltas -3..2, accurate-CFL 0/1, palette off (0) / y-only
    (1) / y+uv (2), allow_screen_content_tools 0/1.
  Replay: `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` +316/-1 (1,377
  lines at `7fc81f1`; P3-8 section from `:1107`: 7 kernel/cost cases
  (`:1128` cfl_alpha, `:1142` cfl_predict, `:1176` cfl_ac, `:1207`
  cfl_ac_comp, `:1283` cfl_cost, `:1310` cfl_pick, `:1339` cfl_uvrate) +
  row-count case `:1368` = 8 cases / 1,982 assertions under the P3-8
  filter); row-count cases 22 -> 29 tags + the seven `cfl_*` counts in
  `test_p3_1_full_cost.cpp` and `test_p3_2b_txb.cpp`, and 22 -> 29 tags in
  `test_p3_7b_mode_cfg.cpp` (+11/-3). RED: the new replay references
  `md_cfl.h` / the `md_cfl` symbols; with `md_cfl.cpp` absent the pipeline
  build fails `error C1083: Cannot open source file: ...\md_cfl.cpp`; with
  `md_cfl.h` absent, `md_cfl.cpp(2,10): error C1083: Cannot open include
  file: 'md_cfl.h': No such file or directory`. First complete build:
  `cfl_alpha` / `cfl_predict` / `cfl_ac` / `cfl_uvrate` green; the first
  `cfl_ac_comp` run exposed an oracle fixture bug (`emit_cfl_ac_comp` read
  `fl.geom` before `fl_prep_luma_tx` rebuilt it, so case 4 - the first 64x64
  row - hashed case 3's 32x32 UV dims: got CflTemp hash
  -2103029996871094193 vs expected 4600079969360507637, q3 hash
  -5417558148756555035 vs 4895362276147709641; moving the bw/bh/cw/ch reads
  after the fixture setup fixed the oracle). `cfl_cost` / `cfl_pick` then
  exposed a port defect: the CB/Cr distortion zero loops used `c < 3` on
  `[2][2]` arrays (stack-cookie fail-fast 0xC0000409 at `av1CostCalcCfl`
  return; fixed to `c < 2` at `src/l6_pipeline/md_cfl.cpp:155` / `:180`).
  All 8 cases green after those two fixes. GREEN: P3-8 8/8 / 1,982; l6
  419/419 / 561,326; l16 374/374 / 7,084,312; l6 P3-2b filter 6/6 / 889;
  full ctest 20/20 @ 375.71 s. 16/16 mutations killed (baseline 8 cases /
  1,982):

  | mutation | killed by |
  | --- | --- |
  | M1 cflIdxToAlpha pos +1 dropped | 247 failed |
  | M2 alpha V index low -> high nibble | 115 |
  | M3 signed-round negative branch drops +32 | 328 |
  | M4 clip 255 -> 254 | 48 |
  | M5 subsample `<<1` -> `<<2` | 271 |
  | M6b subtract round_offset doubled | 56 |
  | M7 subtract half avg | 276 |
  | M8 ac round_offset `>>2` | 6 |
  | M9 CB check_dc ignored | 10 |
  | M10 Cr alpha uses U plane | 82 |
  | M11 mode_rd cfl_allowed 1 -> 0 | 6 |
  | M13 alpha idx U/V swapped | 3 |
  | M14 alpha_rate joint_sign -> 0 | 6 |
  | M15b CB prediction distortion subtracted | 33 |
  | M16 progress flag 0 | 4 |
  | M17 progress += 1 | 2 |

  The plain drop-round_offset M6 variant fails compile C4100 and was replaced
  by M6b. Survivors, reported: M12/M12b (`itr_th` guard `>` vs `>=`, and
  `+1`) survive because in all 6 pick rows c=0 improves, so progress >= 1 at
  c=1; the `itr_th` semantics are pinned by M16/M17. M15 (CB call with
  COMPONENT_CHROMA instead of CB) is equivalent because `av1_cost_calc_cfl`
  discards the Cr half of the CB call. Named fixture deviations: (1) the four
  CFL/uv rate families are deterministic fixture fillers
  (`fill_cfl_rate_families` `main_p3rd.c:270`, called at `:308` and `:4062`:
  `1000 + im*17 + uv*5` (+113 allowed), `500 + js*31 + pl*23 + k*7`,
  `300 + d*11 + a*13`, `700 + y*29 + u*17`), not default-CDF-derived (the
  real tables are the l16 bridge's, P3-7a); `g_flMe` otherwise carries
  Section 13's q100 defaults + `tx_size`/`txfm_partition` overrides; (2)
  `cfl_uvrate` palette modelling maps `palette_info != NULL &&
  palette_size > 0` onto `IntraFastCandidate.paletteSize[0/1]` (-1 = no
  palette_info); (3) hbd twins gate off (`SVT_EFFECTIVE_HBD_MD == 0`;
  fail-closed stubs); (4) `cfl_prediction` / `check_best_indepedant_cfl`
  remain gated; `search_best_independent_uv_mode` not started. No driver
  switch-over (P3-10); 21 `.obu` + 10 raws unchanged. Intrinsic test-fixture
  fix in the same commit: `src/l6_pipeline/tests/test_coding_loop_driver.cpp`
  `encodeB` convert-recon sub-block sized `recon16` at 8,192 B and `recon8`
  at 4,096 B while writing 4:2:0 u/v at byte offsets 8,192/12,288 and
  4,096/5,120 - a heap OOB read/write, the flaky SIGSEGV in "l6 cl encodeB:
  the intra/inter dispatch, the palette scaling and the convert gate" (~1/6
  runs; the same 34-cases/1,506-assertions failure was seen at P3-7b HEAD
  before any P3-8 edit). Fixed (`:2395-2398`, `:2409` at `7fc81f1`):
  `recon16` 12,288 B (y 8,192 + u 2,048 + v 2,048), `recon8` 6,144 B
  (y 4,096 + u 1,024 + v 1,024), `recon16_v` offset 8,192 + 2,048 = 10,240.
  Assertions unchanged; 25/25 stress runs of `l6 cl encodeB*` pass.

- P3-9a (`66765be`, 2026-12-18 02:01 -0500): partition search foundations.
  New `src/l6_pipeline/md_partition.{h,cpp}` (149 lines / 7,047 B + 204
  lines / 9,930 B; +353 added non-test src lines, 307 non-blank = 134 + 173)
  + `src/l6_pipeline/tests/test_p3_9_partition.cpp` (405 lines / 18,613 B;
  388 non-blank; 4 cases / 958 assertions); 14 files, +2,238/-10 total (the
  other changes: `src/l6_pipeline/CMakeLists.txt` +3/-2 adds
  `md_partition.cpp` and the test; row-count bumps 29 -> 32 tags +
  `part_ctx` 10 / `part_rate` 47 / `part_depth` 34 in
  `test_p3_1_full_cost.cpp` (+6/-2), `test_p3_2b_txb.cpp` (+6/-2),
  `test_p3_7b_mode_cfg.cpp` (+6/-2) and `test_p3_4_full_loop.cpp` (+4/-1);
  `extract_p3rd.ps1` +22; `main_p3rd.c` +576; `p3rd_shims.h` +176/-1;
  `svt_p3rd_gen.c` +397; `expected_p3rd.txt` +91;
  `docs/p3_full_rd_design_2026-12-17.md` +193). No `md_core` change; no
  driver switch-over (P3-10); 21 `.obu` + 10 raws unchanged.
  Ported (anchors at `66765be`):
  - `pipeline::mdp::updatePartNeighs` (`src/l6_pipeline/md_partition.cpp:40`;
    `product_coding_loop.c:10638-10650`): the ctx `leaf_partition_na`
    left/top byte at the square block origin (`blk_org_x/y = mi_col/mi_row
    << 2` through the landed `cl::naLeftPtrPu` / `cl::naTopPtrPu` =
    `neighbor_arrays.h:194-200`, 4-px PU granularity), with
    `INVALID_NEIGHBOR_DATA` (`0xFF`, `md_partition.h:24`) -> 0.
  - `pipeline::mdp::testDepth` (`md_partition.cpp:56`;
    `product_coding_loop.c:10788-10933`): the shape-set loop over `PartScan`
    (`MdScan`), the shape validity/boundary gates and the `shape_block_cnt`
    decrement (H4/V4 `mi_row|mi_col + 3*quarter_step >= mi_rows|mi_cols`),
    `nsBlkOffsetMd` / `nsBlkOffset128Md` block indexing, `partitionRateCost`
    per shape, `partitionMiOffset` per-nsi origin, `rdCost(full_lambda,
    part_rate, 0)` + the per-block cost sum, the parent-rdc early exit
    (`part_cost >= rdc`, with `tested_blk` set before the break), the
    mid-shape break, the strict-< `valid_part` update, the
    `copy_neigh_arrays` flag (`tot_shapes > 2 || split_flag || (tot_shapes >
    1 && shapes[0] != PART_N)`), the save (MD -> NSQ, `kMdNeighborArrayIndex
    -> kNsqNeighborArrayIndex`) and restore (NSQ -> MD) copies through
    `copied_neigh_arrays`, `updateAllNeighbourArrays` on `nsi + 1 <
    shape_block_cnt`, the `params_status == 1` reset arm select (`allintra ?
    1 : rtc ? 2 : 0`), the 8-bit vs 10-bit-at-MDS3 lambda fold
    (`encoder_bit_depth > 8 && bypass_encdec && pd_pass == 1 && do_md_recon`;
    `SVT_EFFECTIVE_HBD_MD` is the pinned 0 fold), the `slice_type != I_SLICE`
    faster-settings gate (`kSliceISlice = 1`, the reference ordinal B 0 /
    I 1) and the `redundant_blk` / `updateRedundant` encode gate.
  - Carriers in `md_partition.h`: `PartGeom` `:35` (bsize, sq_size, bwidth,
    bheight), `PartBlk` `:44` (cost, block_has_coeff, cnt_nz_coeff, mds_idx),
    `PartTree` `:52` (PC_TREE window: bsize, partition, mi_row/mi_col,
    rdc_valid/rdc_rd_cost, left/above_part_ctx, `tested_blk[9][4]`,
    `block_data[9][4]`), `PartScan` `:66` (mds_idx, bsize, tot_shapes,
    shapes[9], is_child, split_flag), `PartCallbacks` `:78`, `PartCtx`
    `:108`. Walls (the P3-4 `fullLoopFn` pattern): `resetParams` (`:81`),
    `initBlock` (`:85`; `init_block_data`'s partition-observable subset:
    blk_org_x/y, shape, blk_ptr->mds_idx), `skipProcessingNsq` (`:88`),
    `fasterMdSettingsNsq` (`:91`), `updateRedundant` (`:94`), `encodeBlock`
    (`:97`; `md_encode_block`), `updateAllNeighbourArrays` (`:100`),
    `copyNeighbourArrays` (`:103`). P3-9a binds the deterministic child-cost
    fixture in the oracle/replay; P3-9b binds the real NSQ skip family; P3-10
    binds the real `md_encode_block` / `init_block_data` path.
  Oracle: `golden_p3rd` Section 17 = 91 rows appended (`expected_p3rd.txt`
  1,021 -> 1,112 rows / 91,495 -> 100,566 B, first 91,495 bytes byte-identical
  vs `7fc81f1`, sha256
  001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A):
  - `part_ctx` x10 (1022-1031; 8 tokens = tag + case, miRow, miCol, leftByte,
    topByte, leftOut, aboveOut): `updatePartNeighs` over a fixture
    `leaf_partition_na` ring (`left[i] = i & 0x3F`, `top[i] = (i*3+1) &
    0x3F`, the selected entry replaced, ring pre-state `0x55`); cases
    `(miRow, miCol, leftByte, topByte)` = (3,5,3,1), (0,0,0,0), (7,9,0xFF,2),
    (6,4,4,0xFF), (8,11,0xFF,0xFF), (1,2,1,4), (15,31,4,4), (2,14,5,5),
    (12,6,0,3), (10,20,2,0) - valid contexts 0..5 and
    `INVALID_NEIGHBOR_DATA` on the left / top / both.
  - `part_rate` x47 (1032-1078; 11 tokens = tag + case, bsize, miRow, miCol,
    miRows, miCols, leftCtx, aboveCtx, p, rate): `partitionRateCost` over the
    deterministic partition rate families (`main_p3rd.c:300-308`:
    `partition_fac_bits[ctx][p] = 200 + ctx*31 + p*7`; vert_alike
    `300 + ctx*29 + p*11`; horz_alike `400 + ctx*37 + p*13`; 128x128
    vert_alike `500 + ctx*41 + p*17`; 128x128 horz_alike
    `600 + ctx*43 + p*19`): cases 0-19 in-bounds (5 bsize 8x8..128x128 x 4
    (left, above) context-bit pairs with the other bits set, pinning
    `(ctx >> bsl) & 1` and the `bsl*4` context index; p = `(bsl*4 + lb*2 +
    ab) % 10`; 64x64 picture except 128x128 -> 128x128); cases 20-43 the
    bottom / right / both-out arms for 16x16..128x128 (vert_alike /
    horz_alike and the 128x128 tables, p NONE and SPLIT); cases 44-46 the
    <8x8 zero arm (4x4, 4x8, 8x4 -> 0).
  - `part_depth` x34 (1079-1112; 60 value columns = 40 inputs + 20 outputs):
    `testDepth` over deterministic child-cost trees
    `cost = enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 +
    mi_col*11 + seed*13) % 11)` written by the `md_encode_block` fixture
    hook. Inputs `row[0..39]`: case, bsize, mi_row, mi_col, mi_rows, mi_cols,
    mds_idx, tot_shapes, shapes[8], is_child, split_flag, lam8, lam10,
    hbd_md, bit_depth, bypass, pd_pass, params_status, allintra, rtc,
    slice_type, parent_valid, parent_cost, parent_part, left_ctx, above_ctx,
    redundant_blk, copied_neigh, seed, enc_base, enc_step, redundant_ret,
    mdrecon_flags. Outputs `row[40..59]`: do_md_recon, return, partition,
    rdc valid, rdc cost, params_status, copied_neigh_arrays, sig arm, sig
    count, FNV-1a 64 call digest, encode-call digest, 48-block cost digest,
    tested mask, the sig counter at row[48], and the seven remaining counters
    at row[53..59] (init, encode, skip, faster, redundant, update, copy).
    Rows cover: shape accumulation (SQ / NSQ / H4-V4, incl. uniform-cost
    ties), parent-rdc early exit, strict-< parent retention at exact equality
    (row 30: parent cost 2,117 == the SQ RD cost - 1,117 part rate
    (`partition_fac_bits[12][0]` 572 -> RDCOST(1000, 572) = 1,117) + 1,000
    block cost - parent HORZ kept), mid-shape break (row 31: H 2-block, H[0]
    1,600 then H[1] 1,900 crosses parent 3,000; tested 0x30 = H[0]+H[1] but
    only nsi 0 reached the neighbour update), bottom/right/corner bounds
    (row 7: both out -> nothing tested, return 0; rows 5/6 bottom/right),
    H4/V4 quarter_step (rows 8/9), 128x128 `nsBlkOffset128Md` (rows 10/11),
    the params_status reset arm select (rows 12-14: default/allintra/rtc),
    the I_SLICE vs B_SLICE faster_md_settings_nsq gate (row 16),
    is_child (row 17), the redundant_blk/update_redundant encode gate (rows
    18/19: redundant return 1 skips encodeBlock, 0 encodes), the
    copy_neigh_arrays / copied_neigh_arrays save and restore copies (rows
    20-23), the 8-bit vs 10-bit-at-MDS3 lambda fold via
    `svt_aom_do_md_recon` (rows 24-27, incl. the hbd_md 0 fold and
    do_md_recon 0 with 10-bit inputs), and the lambda-threshold pair rows
    32/33 (parent cost 2,000; the SQ shape costs 2,750 at the 10-bit lambda
    vs 1,875 at the 8-bit lambda: do_md_recon 1 keeps the parent,
    do_md_recon 0 lets the shape win).
  `main_p3rd.c` anchors at `66765be`: Section 17 comment `:4239-4280` (the
  banner at `:4255` says "part_depth x20" while the emitter prints 34 rows -
  the rows win), partition rate families `:300-308`, `PartDepthCase` `:4505`,
  fixture state `:4291`, hooks `p3rd_part_reset_params` `:4315`,
  `p3rd_part_init_block` `:4320`, `p3rd_part_skip_nsq` `:4325`,
  `p3rd_part_faster_nsq` `:4330`, `p3rd_part_update_redundant` `:4334`,
  `p3rd_part_encode_block` `:4339`, `p3rd_part_update_neigh` `:4353`,
  `p3rd_part_copy_neigh` `:4357`, `emit_part_ctx` `:4363`, `emit_part_rate`
  `:4404`, `emit_part_depth` `:4521`, calls `:4834-4836`. `extract_p3rd.ps1`
  384 -> 406 lines / 30,272 -> 32,061 B (`Emit-Block` calls 196 -> 208, +12;
  `Emit-Lines-To` 4 unchanged; P3-9a comment `:378-387`, the 12 bodies
  `:388-399` at `66765be`). `svt_p3rd_gen.c` 480,948 -> 499,790 B (LF 8,606 ->
  9,003, +397; non-blank 7,977 -> 8,334). `p3rd_shims.h` 1,352 -> 1,527
  lines / 64,076 -> 72,809 B (+176/-1; +P3-9a carriers PC_TREE/MdScan/
  `PartitionContextType`, the four neighbour-derived partition rate
  families, `ModeDecisionContext`/`BlkStruct`/ppcs/scs/ctx fields,
  `SVT_ALLINTRA`/`SVT_RTC_TUNE`, the record-only wall shims + fixture hooks).
  `main_p3rd.c` 4,262 -> 4,838 lines / 194,117 -> 220,402 B (+576). Replay:
  `src/l6_pipeline/tests/test_p3_9_partition.cpp` (405 lines at `66765be`;
  4 cases: `:205` part_ctx, `:235` part_rate, `:268` part_depth, `:376`
  discriminators; explicit pins `:255-265`; row-count case additions in the
  four files above). RED: the replay was added before `md_partition.cpp`; the
  build failed at link: `test_p3_9_partition.obj : error LNK2019: unresolved
  external symbol "void __cdecl pipeline::mdp::updatePartNeighs(...)"
  referenced in function DOCTEST_ANON_FUNC_2`, `... unresolved external
  symbol "bool __cdecl pipeline::mdp::testDepth(...)" referenced in function
  DOCTEST_ANON_FUNC_12`, `av1_l6_pipeline_tests.exe : fatal error LNK1120: 2
  unresolved externals`. First complete build: part_ctx, part_depth and the
  discriminators passed; two hand-written part_rate pins in the test were
  wrong (128x128 vert_alike table used for a 64x64 bottom row, and ctx 12
  instead of 15 for the 64x64 in-bounds row; measured 746 = 300 + 15*29 + 11
  and 665 = 200 + 15*31); pins corrected, 4/4 green. GREEN: P3-9a 4/4 cases /
  958 assertions; l6 423/423 / 562,290 (was 419/419 / 561,326; +4 cases / 958
  + 6 row-count assertions in l6 = the 3 `test_p3_2b_txb` + 3
  `test_p3_4_full_loop` checks); l16 P3 filter 11/11 / 16,032 (P3-1 7/7 +
  P3-7b 4/4; full l16 count not reported in the commit message); full ctest
  20/20, 0 failed, 375.19 s (l6 pipeline 70.31 s, l16_rdo 1.10 s). 26/26
  mutations killed (`-tc=*P3-9a*`, baseline 4 cases / 958):

  | mutation | killed by |
  | --- | --- |
  | M1 above INVALID fallback dropped | 2 failed |
  | M2 left ctx uses the above byte | 5 |
  | M3 left/top ring arrays swapped | 18 (first x/y-swap variant was a C4100 warning-as-error build failure, replaced) |
  | M4 params_status gate inverted | 105 |
  | M5 allintra/rtc arm swap | 4 |
  | M6 copy_neigh_arrays tot_shapes > 2 -> > 3 | 12 |
  | M7 hbs >> 1 -> >> 2 | 40 |
  | M8 right-boundary shape exemption swapped | 5 |
  | M9 boundary shape_block_cnt decrement dropped | 48 |
  | M10 H4 quarter_step 3 -> 2 | 9 |
  | M11 10-bit lambda pd_pass == 1 -> 0 | 3 |
  | M12 lambda select swapped | 3 |
  | M13 block-cost accumulation dropped | 153 |
  | M14 early-exit gate disabled | 125 |
  | M15 early-exit >= -> > AND strict-< update -> <= | 1 (row 30 partition) |
  | M16 tested_blk set after the early-exit | 25 |
  | M17 redundant_blk gate inverted | 73 |
  | M18 neighbour-update nsi gate < -> <= | 76 |
  | M19 copied_neigh_arrays save gate dropped | 18 |
  | M20 128x128 offset table -> normal table | 3 |
  | M21 I_SLICE faster_md_settings gate dropped | 2 |
  | M22 NSQ shape gate dropped | 70 |
  | M23 restore-copy nsi gate 0 -> 1 | 20 |
  | M24 partition ctx left/above swapped (md_core.cpp) | 20 |
  | M25 partition boundary arm swapped (md_core.cpp) | 23 |
  | M26 128 vert arm -> normal table (md_core.cpp) | 4 |

  Equivalent-mutant note: flipping only the early-exit `>=` -> `>` or only
  the update `<` -> `<=` survives because the other branch keeps the parent
  on equality; the tie is pinned jointly and the combined flip (M15) is
  killed by row 30. M24-M26 target the landed `md_core.cpp` partition rate
  surface (not new P3-9a code) and are counted in the 26. Named fixture
  deviations: (1) the partition rate tables and child costs are
  deterministic fixtures, not default-CDF-derived (Section 17 oracles the
  rate/context/selection arithmetic; the real default-CDF-derived partition
  rate family is pinned by the l16 `rate_est` tests and wired by P3-10); (2)
  the NSQ skip family (`get_skip_processing_nsq_block`,
  `faster_md_settings_nsq`), `update_redundant`, the neighbour-array updates
  and the sig_deriv config trio are record-only callbacks in Section 17 (the
  skip family is pinned by the A4D S2 tests, the config composition by
  P3-7b; real wiring is P3-9b); (3) the 64-entry `blk_geom_mds` table is
  folded to the row's one `BlockGeom` and `init_block_data` is stubbed to its
  partition-observable subset (blk_org_x/y, shape, blk_ptr->mds_idx); (4)
  `svt_aom_do_md_recon` is extracted verbatim and re-derived in replay
  through the landed `l16_rdo::doMdRecon`; `hbd_md` is the pinned 0
  `SVT_EFFECTIVE_HBD_MD` fold (hbd is P4-10); (5) `PartCtx::slice_type`
  follows the reference SliceType ordinal (B 0 / I 1), older l6 carriers use
  other folds; (6) 8x8 boundary rows are not exercised (the reference
  `svt_aom_partition_rate_cost` asserts `bsize != BLOCK_8X8` in the two
  boundary arms); (7) tie semantics as above. P3-9b state at `66765be`: not
  started (no WIP), full-MD `test_split_partition` (`product_coding_loop.c
  :10699-10786`, 79 nb) + `svt_aom_pick_partition` (`:10944-10991`, 42) +
  `from_part_to_shape` + `md_update_all_neighbour_arrays_multiple`
  (`:676-689`, ~19) + `eval_sub_depth_skip_cond1` + real NSQ/neighbour
  callbacks; the PD0/LPD1 arms (`test_split_partition_pd0` 78,
  `svt_aom_pick_partition_pd0` 46, `_lpd1` 91+16, `svt_aom_init_sb_data` 44)
  are deferred to P4. Plan: (a) extract; (b) `PartTree` `split[4]` +
  `block_data`/`tested_blk` windows + `PartScan` `split[4]` +
  `parent_cost_bias`/`split_cost_th`/`early_exit_th`/
  `use_accurate_part_ctx`/`split_flag` + the `copied_neigh_arrays &&
  split_flag` restore arm; (c) bind the real NSQ skip family
  (`md_core.h:1325` `getSkipProcessingNsqBlock` / `:1370`
  `fasterMdSettingsNsq` / `:1365` `evalSubDepthSkipCond1` / `:1360`
  `updateRedundant`) + `mdUpdateAllNeighbourArrays` /
  `mdUpdateAllNeighbourArraysMultiple` (`coding_loop_helpers.h:381`/:387)
  and `copyNeighbourArrays` (`:393`); (d) Section 17 `part_tree` rows +
  replay + ~10-14 mutations; estimated ~350-450 nb. P3-10 state at
  `66765be`: not started; the next switch-over slice. Plan: replace the
  PinStage0 arm in `inter_decision.cpp` `runStage0` (`:1874`;
  `decideInterBlock64` `:2384`, `decideInterGrid2x2` `:2478`;
  `chooseBestInterCandidate` `:2220`/`:2294`) with the MDS1..MDS3
  `fullLoopCore` + TX search + `productFullModeDecision` +
  `bindRealFullLoopLeaves`; the driver hardcodes `fl.shut_fast_rate = 0`
  `:1948`, `fl.pd_pass = 1` `:1949`, `fl.bypass_encdec = 0` `:1951`,
  `fl.uv_intra_comp_only = 0` `:1953`, `fl.mds_do_chroma = 0` `:1955`; fix
  the flagged P3-1 `n8_w`/`n8_h` `>>3` -> `>>2` defect
  (`tools/golden_gen/main_p3rd.c:419`, `:502`, `:655`, the fixture
  convention `:2808-2810`, and `src/l16_rdo/rd_cost.cpp:188-189`); re-baseline
  `fc_txsz`/`fc_txsz_wrap`/`full_tx` rows 4,5 and the `expected_rdo`
  Sections 14-15 30 rows (`dtrace`..`dtrace8`) + hybrid `cmp` 16/17 +
  `pi_seg`; apart from the named rows 4,5, Sections 1-13 and 16-17 are
  expected stable; `expected_p2search` expected unchanged; new `dtrace9`
  full-RD rows; 21 `.obu` + 21 decode gates re-baselined for the searched
  artifacts.

- P3-10 (`8a5fcc3`, 2026-12-18 03:14:41 -0500): full-RD inter switch-over +
  n8 `>> 2` fix + deliberate re-baseline. 25 files, +1,516/-110 (measured
  numstat; design doc +185, non-test src +872 numstat / 854 non-blank added,
  tests/header +327 / 314 non-blank added, generator tools +132 / 131
  non-blank added including 51 golden data lines). Docs-only `8d7e72a`
  (P3-9a docs) and the Lead's state commit `02ab914` (7 files +222/-19)
  are the surrounding docs/state changes.
  Source at `8a5fcc3`:
  - `src/l6_pipeline/inter_decision.{h,cpp}` (+746/-10 `.cpp`, 3,453 lines /
    155,391 B; +52/-7 `.h`, 386 lines / 18,930 B): `runStage0` keeps the P2
    MDS0 fast pass (candidate injection, `mdStage0` + `fastLoopCore`, fast
    trace) and then runs the real full-RD chain over the same candidate
    buffers. New `configureFullRd` (`inter_decision.cpp:2091`) composes the
    P3-7b `deriveMdCfgDefault` ENC_MR base inter cell: `txsLevel` 2 -> TXS
    on with `TX_MODE_SELECT` and `setTxShortcutCtrls(0)`;
    `setSpatialSseFullLoopLevel(1)` -> SSSE_MDS1; `setRateEstCtrls(1)`;
    `av1LambdaAssignMd` (`:2170`) with the P2-10c bit-depth convention
    (rtc 0, stats 0, tl 2, hier 3, `lambda_weight` from the cell; ENC_MR
    gives 0 -> full lambda 33,847 at q100). `buildFullRdQuant` (`:1994`)
    builds the q100 8-bit `dc/ac_quant_qtx` rows from `l15_rc` and inverts
    them; `bindRealFullLoopLeaves` (`:2269`) binds them into the full-loop
    carrier. `resetTxfmContext` (`:2066`, 0xFF invalid fill) +
    `updateTxfmContextLeaf` (`:2082`) run per leaf. `runFullRdStages`
    (`:2413`) assigns the class buffer slots (`candSlotOf`), runs `mdStage1`
    per class (`:2462`) -> `mdStage2` (`:2470`) -> `mdStage3` (`:2475`) ->
    `productFullModeDecision` (`:2494`); `pd_pass` is 0 for the multi-ref
    compound cells and 1 otherwise; TXT stays off (`mds_do_txt = 0`,
    `txtEnabled = 0`), the update-stats flags stay at their P3 folds
    (`updateSkipCtxDcSignCtx = 0`; `blkSkipDecision = 1`), lossless false.
    `buildTxOrg()` is called on first use in `runFullRdStages` (`:2421`): the
    reference calls `svt_aom_build_tx_org` once at init and the l19 artifact
    drivers never run the l6 test-harness init, so without it the depth-1/2
    TXS origins and TX_64X64 origins collapsed to (0,0). `InterDecisionInput`
    gains `srcU/srcStrideU/srcV/srcStrideV` (`inter_decision.h:64-67`);
    `InterDecisionCand` gains `fullCost/fullDist/totalRate` (`:160-162`);
    `InterDecisionTrace` gains `fullRdValid` (`:201`), `txDepth` (`:202`),
    `totalRate` (`:203`), `fullDist` (`:204`), `skip` (`:205`),
    `blockHasCoeff` (`:206`), `cntNzCoeff` (`:207`), `txTypeY` / `txTypeUv`
    (`:208-209`), `eobY/U/V` (`:210-212`), `quantDcY/U/V` (`:213-215`) and
    `reconHashY/U/V` (`:216-218`). `buildTrace` (`:2707`) keeps the P2 fast
    trace and overlays the full-RD winner/cost (`:2742-2747`); `fillClBlk`
    (`:2789`) overlays the full-RD `tx_depth/skip/skip_mode/uv_mode/tx
    types/eob/quant_dc/block_has_coeff/cnt_nz/y/u/v_has_coeff`,
    `inter_mode_ctx` and `drl_ctx` (`:2843-2849`). `runInterDecisionTrace`
    (`:2964`) and `runInterGridTrace` (`:3171`) keep fast-only semantics;
    `chooseBestInterCandidate` (`:2951`) still serves them and the fast
    trace.
  - `src/l6_pipeline/inter_rate_bridge.cpp` (+19/-1, 179 lines / 9,088 B):
    copies the real default coefficient token CDFs from l7 `EcFrameContext`
    (`eobFlagCdf16..1024`, `txbSkipCdf`, `coeffBaseEobCdf`, `coeffBaseCdf`,
    `eobExtraCdf`, `dcSignCdf`, `coeffBrCdf` at `:153-165`) and sets
    `in.estimateCoefficients = true` (`:175`).
  - `src/l16_rdo/rd_cost.cpp` (+6/-2, 502 lines / 25,998 B): the P3-1 n8
    defect fix. The reference `xd->n8_w/n8_h` are MI units
    (`mi_size_wide/high[bsize] = bsize >> 2`, `adaptive_mv_pred.c:1061-1062`,
    `entropy_coding.c:4704-4705`); P3-1 used `>> 3` (half). `txSizeBits`
    now uses `>> 2` (`:192-193`).
  - `src/l19_encoder/forced_inter_driver.cpp` (+49/-8, 1,630 lines /
    82,225 B): `srcU/srcV` added at all ten `InterDecisionInput` sites
    (`:250-255`, `:361-366`, `:485-490`, `:637-642`, `:793-798`,
    `:949-954`, `:1106-1111`, `:1267-1272`, `:1446-1451`, `:1528-1533`);
    the F2 aim table now checks `drl` per leaf and expects TL 3 / TR 1 /
    BL 1 / BR 1 with BL/BR NEWMV `(16,-28)` (`:1289-1313`).
  - `tools/golden_gen/main_p3rd.c` (+18/-11, 4,845 lines / 220,856 B): four
    n8 fixture sites `>> 3` -> `>> 2` (`:423-424` `emit_txsz`, `:506-507`
    `emit_txsz_wrap`, `:659-660` `emit_full`, `:2817-2818` `emit_full_tx`)
    and the Section 17 banner `part_depth x20` -> `x34` (`:4262`; the
    emitter prints 34 rows and `expected_p3rd.txt` carries 34).
    `extract_p3rd.ps1`, `p3rd_shims.h`, `svt_p3rd_gen.c` unchanged.
  - `tools/golden_gen/main_rdo.c` (+63/-6, 3,431 lines / 186,111 B): the
    `dtrace8` leaf-3 fixture re-pinned (`:2789-2801`) and Section 19
    `emit_p3_10_dtrace9` (`:3351-3398`, call `:3429`) appending the 29
    measured-pin rows. `extract_rdo.ps1`, `rdo_shims.h`, `svt_rdo_gen.c`
    unchanged.
  - Tests (+327/-43 numstat, 314 non-blank added): new
    `src/l6_pipeline/tests/p3_10_dtrace9.h` (197 lines / 184 non-blank /
    11,503 B; `Dtrace9Row` `:39`, `loadDtrace9Rows` `:84`, `dumpDtrace9`
    `:122`, `DT9_CHECK` `:148`, `firstMinFull` / `firstMinFast` `:68` /
    `:76`; `P3_DTRACE9_DUMP=1` re-dumps) included by the l6 P2-10/11/13/14a/
    14b/15_ifs/15_ii tests (`DT9_CHECK` at `test_p2_10_decision.cpp:445`,
    `test_p2_11_grid_decision.cpp:264`, `test_p2_13_motion_mode.cpp:275` /
    `:542`, `test_p2_14a_gm.cpp:274`, `test_p2_14b_gm_rot.cpp:343`,
    `test_p2_15_ifs.cpp:262`, `test_p2_15_ii.cpp:231`); the nine l6 test
    files also gain `srcU/srcV` fixture fields and full-cost/chosen updates
    (test_p2_10_decision +7/-1, p2_11_grid_decision +7/-1,
    p2_13_motion_mode +18/-6, p2_14a_gm +9/-3, p2_14b_gm_rot +7/-1,
    p2_15_ifs +7/-1, p2_15_ii +25/-13); the five l19 artifact tests gain
    `srcU/srcV` and full-cost/chosen assertions (test_forced_inter_driver
    +12/-2, test_p2_12_compound_artifact +18/-3, test_p2_14a_gm_artifact
    +7/-3, test_p2_14b_gm_rot_artifact +3/-1, test_p2_15b_ii_artifact
    +10/-8). `docs/p3_full_rd_design_2026-12-17.md` +185 (1,660 lines /
    118,020 B at `8a5fcc3`; 1,475 / 106,694 at `66765be`).
  Re-baseline ledger (measured old vs new at `66765be` -> `8a5fcc3`):
  - `expected_p3rd.txt`: 100,566 -> 100,578 B (+12 B), 1,112 -> 1,112 rows
    (0 added / 0 removed), 21 changed rows, sha256
    `001F1E0D...41B42A` -> `93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8`:
    `fc_txsz` 0 (row 1: `above[2]` / `left[2]` 0 -> 4), 13 (row 14:
    `above[1..2]` / `left[1..2]` 4 -> 8), 14 (row 15: `left[3..4]` 0 -> 16);
    `fc_txsz_wrap` 1 (row 22: 16 tokens -> 64), 2 (row 23: 15 tokens -> 32),
    4 (row 25: `above[4..7]` / `left[4..7]` -> 32), 5 (row 26: `above[1]` /
    `left[1]` -> 8), 6 (row 27: `above[0..1]` / `left[0..1]` -> 8), 7
    (row 28: `above[2..3]` / `left[2..3]` -> 16), 8 (row 29: `above[2..3]` /
    `left[2..3]` -> 8), 9 (row 30: 16 tokens -> 64); `fc_full` 7..13 (rows
    40-46: `aboveOut` / `leftOut` entries -> 64 / 32 / 16, 8-32 tokens per
    row), 20 (row 53: `aboveOut[4..7]` / `leftOut[4..7]` -> 32); `full_tx`
    4 (row 386) and 5 (row 387): `aboveTxfm[8]` / `leftTxfm[8]` -> 32 (16
    tokens each). Every changed token is a txfm-context output column; no
    `bits` / `fullCost` / `totalRate` / `fullDist` / eob / quant / tx-depth
    column changed. The P3-9a plan predicted `fc_txsz`/`fc_txsz_wrap`/
    `full_tx` rows 4,5; measured, `full_tx` 4,5 moved but the `fc_txsz` /
    `fc_txsz_wrap` rows that moved are the nine/three listed above (rows
    4,5 of `fc_txsz` and `fc_txsz_wrap` are unchanged).
  - `expected_rdo.txt`: 665,380 -> 672,981 B (+7,601 B), 6,586 -> 6,615
    lines (+29), sha256 `848C7B3B...941B1F` ->
    `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`.
    The first 6,585 rows are byte-identical (all rows before line 6,586,
    including Sections 1-13 and 16, `cmp` 16/17, `pi_seg` and the `dtrace`..
    `dtrace8` rows 0-2). One existing row changed: line 6,586 =
    `dtrace8` row 3 (artifact F2 BR). The full-RD BL winner NEWMV `(16,-28)`
    (dtrace9 case 27) now feeds BR's AMVP stack, so NEARESTMV is TR's chosen
    NEWMV `(36,-6)` = -393,180 (was `(26,-4)` = -262,118), the NEWMV
    candidate keeps `(16,-28)` = -1,834,992 with pred -1,834,992 (was
    -262,118) and drl 1 (was 0), lumaDist 1,984,624 (was 1,986,816) /
    2,530,496; context echo meSad 146,532 -> 146,314, refMvCount 2 -> 3,
    weights `{692,688,0,0}` -> `{688,688,4,0}`; compiled-SVT fast costs
    254,376,308 / 324,473,532 -> 254,095,732 / 324,089,713; fast argmin
    stays 0, full-RD winner is 1. Old and new rows are quoted in full in
    `docs/provenance.md`. 29 rows appended at lines 6,587-6,615 = Section 19
    `dtrace9` (measured port pins; the compiled-SVT G2 extract has no
    `full_loop_core` / `product_full_mode_decision`). Layout: `dtrace9 case
    tag leaf nc lambda chosen fastChosen fullCost totalRate fullDist skip
    txDepth txTypeY txTypeUv hasCoeff cntNz reconY reconU reconV` +
    `eobY[16] eobU[4] eobV[4]` + `qdcY[16] qdcU[4] qdcV[4]` +
    `candFullCost[nc] candFastCost[nc]`; fixed 68 tokens + 2*nc (70 / 72 /
    74 / 76 / 80 tokens for nc 1 / 2 / 3 / 4 / 6; 72 for nc 2); recon
    digests are 16-hex 62-bit FNV-1a; lambda 33,847 on every row; all
    `txTypeY` / `txTypeUv` 0 (DCT_DCT), `txDepth` 0 or 1; `skip` 1 on 11
    zero-residual rows (cases 1, 2, 5, 6, 10, 11, 14, 15, 16, 21, 22);
    `chosen` differs from `fastChosen` only on cases 27 and 28 (F2 BL/BR:
    chosen 1 NEWMV, fastChosen 0 NEARESTMV); case 25 F2 TL is chosen 3 /
    fastChosen 3; case 0 A is chosen 1 / fastChosen 1. Cases: 0 A; 1-4 B;
    5-8 D; 9-12 D2; 13-16 E; 17-20 E2; 21-24 F1; 25-28 F2.
  Unchanged guards at `8a5fcc3` (all four golden binaries re-run live at
  this docs pass, byte-identical): main GATE 442/442 lines / 920,805 B
  sha256 `8F022E82...AB7C2B` diff 0; `golden_p2search` 665 rows / 60,034 B
  sha256 `1873FD26...025959` diff 0; `golden_p3rd` 100,578 B sha
  `93F41E0E...1530CA8` diff 0; `golden_rdo` 672,981 B sha
  `53897685...803FDF0F` diff 0.
  Artifacts and decode: only F2 changed. `structural_inter_search64_
  interintra.obu`: 333 -> 323 B, sha256 `18a08d8e...f520896` ->
  `5d47245b2f94385118da8bf6b1dc4d7862a9ea92746480cc93bf862f36d013ee`;
  `inter_search64_interintra_recon.raw`: 12,288 B (same size), sha256
  `e2daa337...d7dbe2aa` -> `4b27786b4378f7814109786791c50dac1e92177b23bfe16e2a6a55bd50120f3d`.
  F2 frame-1 BL/BR are now NEWMV `(16,-28)` with pred `(26,-4)` / `(16,-28)`
  and drl 0/1; TL (chosen 3 NEWMV `(26,-4)`, inter-intra DC) and TR (chosen
  1 NEWMV `(36,-6)`, pred `(26,-4)`, drl 0) are unchanged. The other 20
  artifacts (9 keyframes, forced `structural_inter_64*`, and searched
  A/B/C/C2/D/D2/E/E2/F1 + recon raws) are byte-identical. F2 remains
  decodable because BL/BR are SIMPLE NEWMV on the same fixed emission path.
  Decode: 21/21 `tools/verify_decode4.ps1` gates re-run live at this docs
  pass, all exit 0 with content 1:1 under ffmpeg 8.0.1-full_build (including
  `-InterSearchII 64`: 323 B artifact, 12,288 B, 6/6 planes vs the
  regenerated raw). F2 libaom-av1 cross-decode: 12,288 B decoded, 0 / 12,288
  differing (commit-message/design-doc measured; not re-run at this docs
  pass because `libaom-av1` is not on PATH here).
  Tests and RED (RED evidence is quoted from the `8a5fcc3` commit message;
  line numbers are the red-tree test lines - tests updated to the full-RD
  expectations first, code/dist still at the old driver):
  - test_forced_inter_driver.cpp:322 `CHECK(chosenCost == 88464611)` got
    96060958; test_p2_12_compound_artifact.cpp:318 440606 vs 274676, :400
    545849 vs 379919; test_p2_14a_gm_artifact.cpp:180 399226140 vs
    393728703, :189 655998313 vs 646405439 / 492854633 vs 480755007 /
    353333054 vs 338867989; test_p2_14b_gm_rot_artifact.cpp:154 224202690 vs
    214715071 / 362496398 vs 329956288 / 234494541 vs 230435776 / 191234175
    vs 171608227; test_p2_13_motion_mode.cpp:337 off BL/BR mode 13 == 16;
    test_p2_15_ii.cpp:239 254159525 == 254095732, :308 -262118 == 0; l19 F2
    `encodeSearchedInterIiFrame` returned 0 (tuSize 0) after the BL/BR
    full-RD move. Bring-up trace: l6 leaf1 full cost 20,241,195 vs l19
    16,076,735 with identical prediction/residual hashes -> the missing
    tx-org init; with `buildTxOrg()` in `runFullRdStages` the l19 F2 leaves
    match dtrace9 cases 25..28. n8 re-baseline mutation M1 (below) also
    gives RED: `-tc=*P3-1*` 8 cases / 3 failed / 221 assertions.
  - GREEN (commit-message counts; live re-run at this docs pass where
    noted): l6 423/423 cases / 564,447 assertions (was 562,290; +2,157;
    live: 423/423 / 564,447 in 71.1 s); l19 28/28 / 84,029 (+2; was
    84,027; live: 28/28 / 84,029); l16 `-tc=*P3-1*` 8/8 / 8,432 (live:
    8/8 / 8,432; the wildcard also matches the P3-7b case "P3-7b mode_cfg
    readable pins: the P3-10 inter full-RD cell levels", +1 case / 66
    assertions; P3-1 proper 7/7 / 8,366, P3-7b 4/4 / 7,666, l16 P3 filter
    11/11 / 16,032 = unchanged from `66765be`); full ctest 20/20 passed, 0
    failed, 376.43 s (commit-message time; also 375.70 s pre-cleanup; not
    re-run at this docs pass).
  - Mutations killed (applied one at a time, reverted before commit):
    M1 `rd_cost.cpp` `>> 2` -> `>> 3`: l16 `-tc=*P3-1*` 8 cases / 3 failed /
    221 assertions (e.g. `test_p3_1_full_cost.cpp:117` above 0 == 4);
    M2 full lambda 33,847 -> 28,883: l6 P2-10 4 cases / 1 failed / 8
    assertions (chosenCost 96,060,958 == 95,527,891); M3 fast-cost chooser
    in `buildTrace`: l6 P2-10 chosenCost 88,464,611 == 96,060,958 (3
    assertions); M4 TXS off (`txsEnabled = 0`, `txMode = 0`): l6 P2-11 2
    cases / 1 failed / 14 assertions (B leaf3 full cost 40,300,699 ==
    28,968,883); M5 tx-org init removed: l19 F2 `REQUIRE(tuSize > 0)` 0 > 0;
    M6 SSSE off (`spatialSseLevel = 3`): l6 P2-10 4 cases / 1 failed / 7
    assertions (cost 10,047,390 == 96,060,958, dist 50,099 == 722,080, recon
    digests differ); M7 txfm-context invalid fill 0xFF -> 0x00: l6 P2-11 1
    failed (leaf1 full cost 12,982,181 == 12,956,003; totalRate 47,715 ==
    47,311). Survivor note: a first M7 attempt that only removed
    `updateTxfmContextLeaf` survived on the 2x2 grid because the 32x32 TL
    leaf's context is 32/max and `getTxSizeBits` treats anything >= max as
    the same branch; the invalid-fill mutation is the discriminating one.
  Deviations, limits, handoff:
  - The P2/M1 emitter still writes its fixed `skip=0` / `DCT_DCT` /
    `TX_64X64-or-TX_32X32` coefficient chain. Full-RD costs/decisions are
    carried in `InterDecisionTrace`, `ClBlk` and `dtrace9`, but skip, TX
    types, EOB and quantized coefficients are not yet emitted; wiring them
    into streams is P4-3. Current artifacts remain decodable because their
    chosen blocks' syntax is unchanged or expressible by the fixed emitter
    (F2 BL/BR are SIMPLE NEWMV on the same path).
  - TXT stays off (P3-6b fold); update-stats flags stay at their P3 folds
    (`updateSkipCtxDcSignCtx = 0`, `blkSkipDecision = 1`); lossless stays
    false; IFS runs at MDS0 only when the cell enables it (`mds_do_ifs` at
    MDS3 is 0 for non-IFS cells; F1's chosen packs are unchanged).
  - C/C2 compound cells are not in `dtrace9` (their chosen indexes are
    unchanged: C chosen 2 full cost 440,606, fast 274,676; C2 chosen 3 full
    cost 545,849, fast 379,919; the full-RD costs are pinned in the l19
    tests and `cmp` 16/17 keep the compiled-SVT fast rows).
  - txfm-context invalid fill is 0xFF (P3-4 carrier fill) while the decoder
    uses 64; both are >= the 32x32 max txfm size in this fixture world and
    `getTxSizeBits` maps them identically (pinned by the M7 survivor note).
  - `dtrace9` rows are measured port pins, not compiled-SVT recomputation;
    the compiled-SVT oracle remains the fast-cost rows (`dtrace`..`dtrace8`)
    and the `cmp` / `pi_seg` rows.
  - Design predictions vs measured: the P3-9a plan expected `expected_rdo`
    Sections 14-15 30 rows + `cmp` 16/17 + `pi_seg` to need re-baselining;
    measured only one existing row moved (`dtrace8` row 3), `cmp` 16/17 and
    `pi_seg` and all pure-SVT rows stayed byte-identical. The plan expected
    all 21 `.obu` gates to be re-baselined; measured only F2 changed. The
    plan's `fc_txsz` / `fc_txsz_wrap` / `full_tx` rows 4,5 prediction is
    corrected in the ledger above.
  - Count notes: "+1,516/-110" is the full-commit numstat (25 files,
    including the binary golden pair and the design doc). The "+854 nb"
    non-test src figure is the non-blank added-line count
    (`inter_decision.cpp` 728, `.h` 52, `forced_inter_driver.cpp` 49,
    `inter_rate_bridge.cpp` 19, `rd_cost.cpp` 6); the numstat addition count
    for non-test src is +872 (`inter_decision.cpp` +746, `.h` +52,
    `forced_inter_driver.cpp` +49, `inter_rate_bridge.cpp` +19,
    `rd_cost.cpp` +6). Cumulative P3 non-test src is 3,644 + 854 = 4,498
    under the non-blank-additions convention used by the P3-10 message and
    design doc; under the numstat convention the cumulative figure would be
    4,516. The remaining measured A4 surface is >= 5,121 nb (9,619 - 4,498).
    "tests/header 314" (numstat +327) includes the new 197-line
    `p3_10_dtrace9.h` (184 non-blank) and the 13 edited test files;
    "generator tools 131" (numstat +132) = `main_p3rd.c` 18 + `main_rdo.c`
    62 non-blank (63 added) + 51 golden data lines (`expected_p3rd` +21,
    `expected_rdo` +30); the design doc adds +185 lines / 168 non-blank.
    `l16 P3-1 8/8 / 8,432` is the `-tc=*P3-1*` filter (P3-1 proper is
    7/7 / 8,366); l16's full total is not quoted by the P3-10 message.
  - Handoff: P3-9b (recursive partition tree) is still the next P3 slice;
    it consumes `productFullModeDecision` and the per-block `ClBlk` /
    full-RD trace surface landed here. P4-3 consumes the carried
    skip/TX/EOB/coeff state on `ClBlk` / trace and replaces the fixed
    emitter. P3-7c (stats) and P3-8b (CFL driver) remain open for multi-SB
    CDF parity / intra-MDS3. Still no C ABI/CLI/y4m/IVF.

- P3-9b (`016b5d7`, 2026-12-18 03:59:14 -0500): recursive partition tree
  (`test_split_partition` / `svt_aom_pick_partition`) + Section 18
  `part_tree` oracle. This is the last P3 slice; the P3 partition-search arm
  is closed. 15 files, +2,497/-36 (numstat); non-test src +304 non-blank
  added (12 non-blank deleted), tests/CMake +535 non-blank added, generator
  tools 1,262 non-blank added (plus 42 `expected_p3rd` golden data lines),
  design doc +212 non-blank (223 lines). Source at `016b5d7`:
  - `src/l6_pipeline/md_partition.{h,cpp}`: `.h` 149 -> 207 lines / 7,047 ->
    10,657 B; `.cpp` 204 -> 469 lines / 9,930 -> 22,069 B. `testSplitPartition`
    (`md_partition.cpp:332`; `product_coding_loop.c:10699-10786`):
    out-of-bounds guard (`mi_row >= mi_rows || mi_col >= mi_cols`), the
    `used_10bit_at_mds3` lambda fold (`encoder_bit_depth > 8 && bypass_encdec
    && pd_pass == 1 && do_md_recon`; `full_sb_lambda_md[1]` else `[0]`, with
    `SVT_EFFECTIVE_HBD_MD` pinned false), `partitionRateCost(...,
    PARTITION_SPLIT)`, the `!use_accurate_part_ctx` `above_split_rate *= 2`
    bias, the per-quadrant loop with `last_quad_valid`, the depth early-exit
    thresholds (`depth_split_cost_th` at `i == 0`, `depth_early_exit_th` at
    `i > 0`; 0 -> 1000) and `parent_cost_bias` comparison (`rdc * th * bias
    <= split_cost * 1000 * 1000`), the recursive `pickPartition` call, the
    parent-cost retention (`bias * rdc <= split_cost * 1000`), the
    `PARTITION_SPLIT` assignment, `array_update_part = last_quad_valid ?
    split[3] : nullptr`, and the `array_update_part->partition !=
    PARTITION_SPLIT` gate before `mdUpdateAllNeighbourArraysMultiple`.
  - `pickPartition` (`md_partition.cpp:421`; `product_coding_loop.c
    :10944-10991`): `mi_row`/`mi_col`/`rdc_valid = 0` reset, `updatePartNeighs`
    from `ctx->leaf_partition_na`, `testDepth` when `mds->tot_shapes`, the
    `skip_sub_depth` gate (`enabled && sq_size <= max_size && split_flag &&
    tested_blk[PART_N][0] && evalSubDepthSkipCond1`) clearing
    `mds->split_flag`, the `copied_neigh_arrays && split_flag` restore copy
    (NSQ -> MD), `copied_neigh_arrays = 0`, `testSplitPartition`, the
    `!valid_part && rdc_valid` multiple update and the `rdc_valid &&
    mds->index < 3` multiple update.
  - `mdUpdateAllNeighbourArraysMultiple` (`:294`; `:676-689`):
    `fromPartToShape`, `numNsPerShape`, the `tested_blk` gate and the
    single-block `PartCallbacks::updateAllNeighbourArrays` wall.
  - `getSkipProcessingNsqBlock` (`:315`; `:10279-10295`) and
    `evalSubDepthSkipCond1` (`:325`; `:10297-10325`): bridges from
    `PartCtx`/`PartTree` to the landed `mdc::NsqSkipCtx` / `mdc::NsqTree` /
    `mdc::NsqCtrls` / `mdc::NsqPsqTxsCtrls` / `mdc::SkipSubDepthCtrls`
    carriers (`makeNsqSkipCtx` `:47`, `makeNsqSqBlk` `:65`, `makeNsqTree`
    `:78`; reference `product_coding_loop.c:9632-:10025`, landed
    `md_core.cpp:124-1254` with `getSkipProcessingNsqBlock` `:1754` /
    `md_core.h:1325` and `evalSubDepthSkipCond1` `md_core.cpp:1224`). The four skip arms
    (`update_skip_nsq_based_on_split_rate`, `_sq_recon_dist`,
    `update_skip_nsq_shapes`, `_sq_txs`) and `eval_sub_depth_skip_cond1`
    were already ported and pinned by A4D S2; P3-9b wires them into the
    tree.
  - Carriers (`md_partition.h` at `016b5d7`): `PartBlk` `:45` gains
    `mode` (`block_mi.mode`), `total_rate`, `full_dist`; `PartTree` `:57`
    gains `split[4]` `:68`, `index` `:69`, `parent` `:70`; `PartScan` `:74`
    gains `split[4]` `:81`, `index` `:82`; `PartCtx` `:120` gains
    `use_accurate_part_ctx` `:136`, `pred_depth_only`, `parent_cost_bias`,
    `depth_split_cost_th`, `depth_early_exit_th`, `leaf_partition_na`,
    `full_lambda_md[2]`, `rec_dist_per_quadrant[4]`, `min_nz_h/v`, `nsq`,
    `nsq_psq_txs` and `skip_sub_depth`. `PartCallbacks::skipProcessingNsq`
    (`:99`) gains the `const PartScan* mds` argument; `test_p3_9_partition.cpp`
    updates its callback signature and its Section 17 rows stay
    byte-identical. `testDepth` (`:141`) syncs `ctx->geom` from
    `pc_tree->bsize` when the node bsize differs (per-node square geometry,
    pixel `sq_size`), leaving Section 17's single-bsize fixture geometry
    untouched. `syncGeomForNode` is `md_partition.cpp:109`.
  - `src/l6_pipeline/tests/test_p3_9b_partition_tree.cpp` (new; 532 lines /
    25,770 B / 515 non-blank; 2 cases / 2,797 assertions): replay case at
    `:300` (every emitted output of the 42 rows) and discriminators at
    `:431` (hand-written pins). `CMakeLists.txt` adds the source and test
    (+3/-2); row-count cases move 32 -> 33 tags and pin `part_tree` 42 in
    `test_p3_1_full_cost.cpp` (+4/-2), `test_p3_7b_mode_cfg.cpp` (+3/-2),
    `test_p3_2b_txb.cpp` (+3/-2) and `test_p3_4_full_loop.cpp` (+4/-1).
  Oracle: `extract_p3rd.ps1` +18 lines (406 -> 424 / 32,061 -> 33,589 B)
  adds nine verbatim extracts at `:401-417`: `from_part_to_shape`
  (`common_utils.c:282-283`); `update_skip_nsq_based_on_split_rate`
  (`product_coding_loop.c:9632`), `update_skip_nsq_based_on_sq_recon_dist`
  (`:9771`), `update_skip_nsq_shapes` (`:9909`),
  `update_skip_nsq_based_on_sq_txs` (`:9988`), `eval_sub_depth_skip_cond1`
  (`:10297-10325`), `md_update_all_neighbour_arrays_multiple` (`:676-689`),
  `test_split_partition` (`:10699-10786`) and `svt_aom_pick_partition`
  (`:10944-10991`). `svt_p3rd_gen.c` 499,790 -> 529,490 B (9,003 -> 9,581
  LF lines / 8,334 -> 8,840 non-blank; the nine bodies at `:9005-9580`).
  `p3rd_shims.h` 72,809 -> 76,929 B (+87/-6; 1,527 -> 1,608 LF lines):
  `CONSERVATIVE_OFFSET_0` / `AGGRESSIVE_OFFSET_1`, the four control structs
  `NsqPsqTxsCtrls` / `NsqSearchCtrls` / `DepthEarlyExitCtrls` /
  `SkipSubDepthCtrls` (`:1152-1183`), the `ModeDecisionContext` partition
  windows, extracted declarations, per-node geoms in `get_blk_geom_mds`
  (`:1532-1541`), the `get_skip_processing_nsq_block` shim that records the
  call and runs the four arms (`:1563-1577`), and the `md_encode_block`
  `node_mds_idx` argument (`:1587-1596`). `main_p3rd.c` 220,856 -> 254,381 B
  (+662/-7; 4,845 -> 5,500 lines): Section 18 banner/layout comment
  `:4820-4856`, `PT_NODES 21` / `PT_STRIDE 32` / `PT_BLKS 672` `:4857-4859`,
  `PartTreeFx` `:4861-4867`, `PartTreeCase` `:4869-4892`, `pt_defaults`
  `:4894`, `pt_build` `:4918`, `pt_emit` `:4994`, `emit_part_tree` `:5177`,
  the 42 cases `:5180-5460`, call `:5498`; plus `p3rd_part_node_geom[21]`
  `:4308`, the signed `g_partDepthBias` `:4300`, and the depth-bias plus
  deterministic `total_rate`/`full_dist`/`mode`/`block_has_coeff`/
  `cnt_nz_coeff` fills in `p3rd_part_encode_block` `:4348-4368`.
  `expected_p3rd.txt` 100,578 -> 118,071 B, 1,112 -> 1,154 rows, first 1,112
  rows byte-identical, sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`.
  - `part_tree` x42 (lines 1113-1154; 142 values + tag = 143 tokens): a
    deterministic flat 3-level tree (root -> 4 children -> 16 grandchildren;
    21 nodes; `mds_idx = node * 32`; per-node `block_data`/`tested_blk`) with
    child cost `enc_base + enc_step * ((blk_idx*3 + shape*5 + mi_row*7 +
    mi_col*11 + seed*13) % 11) + depth_bias * depth` (clamped at 0; depth 0
    root / 1 children / 2 grandchildren) and deterministic `total_rate` /
    `full_dist` / `block_mi.mode` / `block_has_coeff` / `cnt_nz_coeff`.
    Inputs 0..78: case, root bsize/origin/mi dims, root/child/leaf
    `tot_shapes` + shapes[8], root/child `split_flag`, lam8/lam10, hbd_md,
    bit_depth, bypass, pd_pass, allintra, rtc, slice_type,
    `use_accurate_part_ctx`, `parent_cost_bias`, `split_cost_th`,
    `early_exit_th`, `skip_sub` controls, `rec_dist[4]`, the NSQ controls,
    `sq_weight`, `hv_weight`, `sub_depth_block_lvl`, `nsq_psq_txs` controls,
    `min_nz_h/v`, `copied_neigh_init`, `redundant_blk/ret`, `seed`,
    `enc_base`, `enc_step`, `depth_bias`, `mdrecon_flags`. Outputs 79..141:
    `do_md_recon`, `ret`, root `partition`/`rdc_valid`/`rdc_cost`,
    `node_part[21]` (84-104), `node_cost[21]` (105-125), `node_valid_mask`,
    tested/cost/call/encode FNV-1a 64 digests, `copied_neigh_arrays`,
    `params_status`, `sig_arm`, `counters[8]` (init, encode, skip, faster,
    redundant, update, copy, sig). Rows cover: parent wins (0, root
    PARTITION_NONE, root cost 6,117), split wins (1, PARTITION_SPLIT, 4,802),
    split with grandchildren (2; update 12 / copy 9), `last_quad_valid`
    boundaries (3-5: 1 / 2 / 2 quadrants in bounds; costs 955 / 3,151 /
    3,534), `parent_cost_bias` 900 vs 1100 at the near-tie (6: parent 6,117;
    7: split 6,018), `use_accurate_part_ctx` 0 vs 1 (8: parent 6,117; 9:
    split 5,218), depth early exit at `i == 0` and `i == 1` (10/11; encode 3
    and 8), `eval_sub_depth_skip_cond1` true / high deviation / `max_size`
    32 (12-14), NSQ arms `nsq_split_cost_th` (15), `H_vs_V` 100 / 102
    (16/17), `non_HV` (18), `lower_depth_split_cost_th` with `split_flag=1`
    (19), `component_multiple_th` (20), `max_part0_to_part1_dev` flat /
    asymmetric (21/22), `sq_weight` 50 / 300 (23/37), `hv_weight` 90 (24),
    `sq_txs` `h_to_v` 10 / 50 and `min_nz` 10/10 (25-27), `copied_neigh`
    save/restore with shape order `{H,V,N}` (28; copy 10) and
    `copied_neigh_init=1` (29; copy 3), 10-bit-at-MDS3 lambda fold vs 8-bit
    (30: cost 9,473 / 31: 4,802), root `tot_shapes=0` (32), invalid child
    (33; update 1), root `split_flag=0` index 0 < 3 (34), `redundant_blk`
    gate (35: encode 0 / cost 1,117; 36: encode 2 / cost 6,117), H4
    conservative offset (38), bottom-boundary H-only `tested_blk` gate (39:
    PARTITION_HORZ cost 6,346, update 1 not 2), out-of-bounds root guard (40;
    origin (64,0), PARTITION_HORZ cost 6,316, update 1), and root origin
    (8,8) partition context (41: ctx 15, cost 6,309 vs 6,127 without the
    neighbour read). The `{V,H,N,HA}` order in rows 23/24/37/38 is
    deliberate: H/V rate costs differ, so V first lets both V blocks run
    before the parent-rdc early exit.
  RED: `test_p3_9b_partition_tree.cpp` was added before the Section 18 rows
  existed; the build succeeded and the tests failed at
  `test_p3_9b_partition_tree.cpp(303): FATAL ERROR: REQUIRE( rows.size() ==
  39 ) is NOT correct! values: REQUIRE( 0 == 39 )` and
  `test_p3_9b_partition_tree.cpp(434): FATAL ERROR: REQUIRE( rows.size() ==
  39 ) is NOT correct! values: REQUIRE( 0 == 39 )`. The row count was later
  extended to 42 (rows 39-41 for the `tested_blk` gate, out-of-bounds guard
  and neighbour-context wiring); the replay then passed on the first
  complete run except two hand-written discriminator pins (row 19
  `lower_depth` arm gated on `mds->split_flag`; row 22 H0+H1 both run),
  which were corrected.
  GREEN: P3-9b 2/2 cases / 2,797 assertions; l6 425/425 / 567,246 (was
  423/564,447; +2 cases / +2,799); l16 374/374 / 7,084,320 (+2 assertions:
  one `part_tree` row-count check each in `test_p3_1_full_cost.cpp` and
  `test_p3_7b_mode_cfg.cpp`); full ctest 20/20, 0 failed, 376.53 s (l6
  pipeline 70.86 s, l16_rdo 1.18 s). Live re-runs at this docs pass: P3-9b
  2/2 / 2,797; P3-9a 4/4 / 958; l6 425/425 / 567,246 (73.1 s); l16 374/374
  / 7,084,320 (1.1 s); l16 `-tc=*P3-1*` 8/8 / 8,433 (P3-1 proper 7/7 /
  8,367, P3-7b 4/4 / 7,667, l16 P3 filter 11/11 / 16,034); all four golden
  binaries byte-identical; 21/21 decode gates exit 0 content 1:1 under
  ffmpeg 8.0.1-full_build (runs on the `016b5d7` tree, before P4-1
  `56afbc2` and P4-8 `58afb59` landed mid-pass). Full ctest was not re-run
  at this docs pass.
  20/20 mutations killed + 3 equivalent survivors (baseline 2 cases /
  2,797; `-tc=*P3-9b*`):

  | mutation | killed by |
  | --- | --- |
  | M1 accurate bias `*=2` -> `*=1` | 4 failed |
  | M2 `*=2` -> `*=4` | 13 |
  | M3 parent retention `<=` -> `>=` | 56 |
  | M4 early-exit `<=` -> `>=` | 280 |
  | M5 threshold select `i==0` -> `i!=0` | 24 |
  | M8b `array_update_part != SPLIT` gate inverted | 24 |
  | M9 `mds->index < 3` -> `<= 3` | 22 |
  | M10 `!valid_part` gate inverted | 18 |
  | M11 `eval_sub_depth` `split_flag` clear dropped | 20 |
  | M12 `pick_partition` restore copy dropped | 4 |
  | M13 `copied_neigh_arrays` reset dropped | 50 |
  | M14 `split_cost` accumulation dropped | 64 |
  | M15 early-exit `rdc.valid` gate dropped | 75 |
  | M16 out-of-bounds guard dropped | 6 |
  | M17 `tested_blk` gate dropped | 4 |
  | M18 multiple shape `fromPartToShape` -> `PART_N` | 22 |
  | M19 `skip_sub` `max_size <=` -> `>=` | 20 |
  | M20 `updatePartNeighs` call dropped | 2 |
  | M21 skip callback dropped | 139 (constant-false is a C4127 build failure; the mutation uses `(ctx->mi_rows < 0)`) |
  | M22 `updateAll` callback dropped | 84 |

  Equivalent survivors: M6 `last_quad_valid = false -> true` and M7
  `array_update_part = split[3]` always: when `last_quad_valid` is false,
  quadrant 3 is out of bounds and untested, so the `tested_blk` gate makes
  the multiple a no-op (the reference has the same property); M8 dropping
  the `partition != PARTITION_SPLIT` gate: `from_part_to_shape[
  PARTITION_SPLIT]` is `PART_S` (9), so `numNsPerShape[9]` reads one byte
  past the 9-entry table (0 in this build) and the loop is empty; the gate
  is a UB guard and the inverted-gate M8b is killed.
  Guards at `016b5d7`: GATE 920,805 B / 442 lines diff 0 (sha
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`);
  expected_rdo 672,981 B / 6,615 lines diff 0 (sha
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`);
  expected_p2search 60,034 B / 665 diff 0 (sha
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`);
  expected_p3rd 118,071 B / 1,154 diff 0; 21 `.obu` + 10 raws byte-identical
  vs `8a5fcc3` (F2 323 B sha
  `5D47245B2F94385118DA8BF6B1DC4D7862A9EA92746480CC93BF862F36D013EE`).
  Deviations/risks: deterministic fixture rate tables and child costs (as
  P3-9a); `faster_md_settings_nsq`, `update_redundant`, the single-block
  `md_update_all_neighbour_arrays` and `svt_aom_copy_neighbour_arrays` stay
  record-only walls in Section 18 (the `update_redundant` stub returns the
  row's `redundant_ret` for every shape including SQ; the real one is
  ported at `md_core.cpp:1142` and pinned by A4D S2); the
  `get_skip_processing_nsq_block` shim records the call and runs the four
  verbatim arms; `testSplitPartition` and the bridge read `ctx->do_md_recon`
  (the replay computes it through `l16_rdo::doMdRecon`); the 64-entry
  `blk_geom_mds` table is folded to the current node's square geometry;
  `PartCtx::geom` syncs only when the bsize differs; `last_quad_valid` is
  redundant under the `tested_blk` gate and kept verbatim; PD0/LPD1 arms
  (`test_split_partition_pd0` 78 nb, `svt_aom_pick_partition_pd0` 46,
  `_lpd1` 91+16, `svt_aom_init_sb_data` 44) are deferred to P4; 128x128
  nodes and `ns_blk_offset_128_md` are pinned by Section 17, not `part_tree`.
  P3 close / P4 handoff: P3-9b is the last P3 slice; the P3 partition-search
  arm is closed. Cumulative P3 non-test src added = 4,498 + 304 = 4,802
  non-blank lines; remainder >= 4,817 nb of the 9,619 nb measured A4
  surface. P4-1/P4-2 need no P3-9b change (headers/artifacts unchanged; l8
  header walks + `main_rdo.c` remain the source). P4-3 consumes the P3-10
  full-RD block surface (`InterDecisionTrace` / `ClBlk`: `tx_depth`, `skip`,
  `skip_mode`, `uv_mode`, `txTypeY/Uv`, `eobY/Uv`, `quantDcY/Uv`,
  `blockHasCoeff`, `cntNzCoeff`, `inter_mode_ctx`, `drl_ctx`) plus the
  P3-9b `PartTree`/`PartScan`/`PartBlk` tree; the current tree is single-SB
  3-level, so P4-3 must build the flat tree per SB, call `pickPartition` per
  SB, and extend `PartBlk` or read `ClBlk` for the full-RD coeff/EOB/recon
  payload. P4-8 needs the l6/l19 driver chain behind a C ABI; the
  caller-owned flat tree suits it, but the `PartCallbacks` walls
  (`encodeBlock`, `initBlock`, `updateAllNeighbourArrays`,
  `copyNeighbourArrays`) must be bound to real l6/l19 implementations rather
  than replay fixtures. PD0/LPD1 partition arms remain a P4 named arm.
  P3-7c (stats) and P3-8b (CFL driver) remain open follow-ups; still no
  C ABI/CLI/y4m/IVF. Count/consistency notes: the `1,262` generator-tool
  non-blank count is `extract_p3rd.ps1` 17 + `p3rd_shims.h` 84 +
  `main_p3rd.c` 655 + `svt_p3rd_gen.c` 506 and EXCLUDES the 42
  `expected_p3rd` golden data rows (including them gives 1,304); the
  P3-9b commit message and design doc attach "(incl. 42 golden data lines)"
  to 1,262, which is off by those 42. "test 515" is the new test file
  alone; tests/CMake non-blank added is 535 (515 + 3 `test_p3_9_partition`
  callback lines + 14 row-count lines + 3 CMake). `l16 +2` assertions
  splits as P3-1 proper 7/7 / 8,367 and P3-7b 4/4 / 7,667. The new test's
  header comment at `test_p3_9b_partition_tree.cpp:7` still says "(39
  rows" and the Section 18 banner says "part_tree xN" while the test
  requires 42 (`:303`, `:434`) and the emitter prints 42; rows win,
  recorded not edited.

- P3 summary at `8ffa80f` (docs commit `88ecc19`; 2026-12-17): P3-1
  `6bbd2f3` + P3-2 `8ffa80f` + design `8d7a217`; 21 committed `.obu` + 10
  recon raws (unchanged; no new artifact, no switch-over, no re-baseline);
  main GATE 442/442 lines / 920,805 B diff 0; golden_rdo 6,586 lines /
  665,380 B diff 0; golden_p2search 665 rows / 60,034 B diff 0;
  golden_p3rd 71 rows / 10,701 B diff 0; P3-1 7/7 / 8,339 (8,338 at
  `6bbd2f3`), P3-2 2/2 / 106; l16_rdo 370/370 / 7,074,686; l6_pipeline
  388/388 / 555,136; ctest 20/20 passed, 0 failed, 382.98 s at `8ffa80f`
  (commit-message time; full ctest not re-run at this docs pass). Still no
  C ABI/CLI/y4m/IVF and no full RD wired into the driver. Next: P3-2b
  `svt_aom_txb_estimate_coeff_bits_pd0` + `svt_aom_txb_estimate_coeff_bits`
  (108 nb) -> P3-3 context generation + init_fast_loop (25 nb) -> P3-4
  full_loop_core single-DCT -> P3-5 product_full_mode_decision -> P3-6 TX
  search -> P3-7 config/stats (real tx CDF defaults + allowUpdateCdf) ->
  P3-8 CFL -> P3-9 partition search -> P3-10 switch-over + deliberate
  re-baseline (see `docs/p3_full_rd_design_2026-12-17.md`).

- P3 summary at `1caa85a` (docs commit `1caa85a`; P3-2b `e65830b`, P3-3
  `ecbf2b6`, 2026-12-17): P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b`
  + P3-3 `ecbf2b6` + design `8d7a217` + P3-4 state/plan `1caa85a`; 21
  committed `.obu` + 10 recon raws (unchanged; no new artifact, no
  switch-over, no driver change, no re-baseline); main GATE 442/442 lines /
  920,805 B diff 0; golden_rdo 6,586 lines / 665,380 B diff 0;
  golden_p2search 665 rows / 60,034 B diff 0; golden_p3rd 279 rows / 24,183
  B sha256 `B0B16575774F61EB85A03AC1FC340C398F37E37B8CE2C7AA8C0C1DD686A21175`
  diff 0. Tests: P3-1 7/7 / 8,339, P3-2 2/2 / 106, P3-2b 6/6 / 875, P3-3
  2/2 / 401; l16_rdo 370/370 / 7,076,630; l6_pipeline 396/396 / 556,413;
  ctest 20/20 passed, 0 failed, 375.64 s at `ecbf2b6` (commit-message time;
  full ctest not re-run at this docs pass). `1caa85a` is docs-only
  (`docs/p3_full_rd_design_2026-12-17.md` +32 lines: the P3-4 state/plan;
  the design doc is 583 lines / 48,964 B at `1caa85a`). P3-4 measured
  spans: `av1_perform_inverse_transform_recon_luma` `product_coding_loop.c:695-752`
  (58 nb), `av1_perform_inverse_transform_recon` :754-953 (195 nb),
  `perform_dct_dct_tx` :5520-5845 (308 nb), `full_loop_core` :6772-6962
  (166 nb); reusable surfaces: `pipeline::residualKernel`, the P3-1/P3-2/
  P3-2b/P3-3 cost/coeff/context primitives, l3 transforms +
  `transforms::invTransformRecon8bit`/`invTransformReconHb`, `FlCtx` /
  `MdCandBf` (whose `fullLoopFn` is called at `md_core.cpp:273/:308/:418`
  with only recording stubs bound today). Planned split: (a) extract the
  recon / `perform_dct_dct_tx` / `full_loop_core` blocks into `golden_p3rd`
  with a deterministic prediction callback and TX search / CFL /
  chroma-detector gates folded OFF, emitting `full_loop` rows; (b) port the
  two recon functions + `perform_dct_dct_tx`; (c) port `full_loop_core` and
  bind `FlCtx::fullLoopFn`; (d) RED compile + first recon/full_cost
  mismatch + mutation sweep. Still no C ABI/CLI/y4m/IVF and no full RD
  wired into the driver. Next: P3-4 full_loop_core single-DCT (state/plan
  at `1caa85a`) -> P3-5 product_full_mode_decision -> P3-6 TX search ->
  P3-7 config/stats (real tx CDF defaults + allowUpdateCdf) -> P3-8 CFL ->
  P3-9 partition search -> P3-10 switch-over + deliberate re-baseline.

- P3 summary at `5d2778d` (docs pass after P3-4 `2ef76a3` and P3-5
  `5d2778d`; 2026-12-17): P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b`
  + P3-3 `ecbf2b6` + P3-4 `2ef76a3` + P3-5 `5d2778d` + design `8d7a217` +
  P3-4 state/plan `1caa85a`; 21 committed `.obu` + 10 recon raws (unchanged;
  no new artifact, no switch-over, no driver change, no re-baseline).
  Guards at `5d2778d`: main GATE 442/442 lines / 920,805 B sha256
  `8F022E82...AB7C2B` diff 0; golden_rdo 6,586 lines / 665,380 B sha256
  `848C7B3B...941B1F` diff 0; golden_p2search 665 rows / 60,034 B diff 0;
  golden_p3rd 340 rows / 34,388 B sha256
  `880F37EACEAA4A8E94D8047FA322F46A886E9C993D106157DC0499F18641C34F`
  diff 0 (24,183-byte P3-3 prefix byte-identical vs `1caa85a`; 27,418-byte
  P3-4 prefix vs `2ef76a3`). Tests: P3-4 8/8 / 401, P3-5 2/2 / 1,325;
  l16_rdo 370/370 / 7,076,636; l6_pipeline 406/406 / 558,139; ctest 20/20
  passed, 0 failed, 388.93 s at `5d2778d` (376.34 s at `2ef76a3`;
  commit-message times; full ctest not re-run at this docs pass).
  `docs/p3_full_rd_design_2026-12-17.md` is 832 lines / 65,371 B at
  `5d2778d` (691 lines / 56,171 B at `2ef76a3`; Section 7 `:585`, P3-4
  `:587`, P3-5 `:693`, P3-6 state/plan `:808`). Cumulative P3 port: 1,508 nb
  of >= 9,619 nb measured A4 surface = P3-1 278 + P3-2 50 + P3-2b 108
  (23 + 85) + P3-3 25 (19 + 6) + P3-4 834 + P3-5 213; P3-4/P3-5 are
  added non-blank non-comment production lines, P3-1..P3-3 are
  reference-body nb (their added non-blank production lines were 199 and
  164). P3-6 state at `5d2778d`: not started; `getStartEndTxDepth` folds
  `txsEnabled == 0` and asserts on the TXS-enabled arm
  (`md_core.cpp:4408`); `performDctDctTx` runs the single-TU `tx_depth 0`
  arm only; `search_dct_dct_only` is a shim returning true (TXT off);
  `perform_tx_partitioning` is a gated assert shim (`md_core.cpp:4891`);
  `tx_shortcut_bypass_tx_th` / `use_tx_shortcuts_mds3` gates are ported
  but no row sets them nonzero; `mds_do_txs` / `mds_do_txt` fold false.
  Next: P3-6 TX search (`perform_tx_partitioning` + `search_dct_dct_only`
  + txs-enabled `getStartEndTxDepth` arms + shortcuts; `golden_p3rd`
  Section 13 `full_tx` rows, 32x32 2x2-grid leaves at tx_depth 0..2, TXS
  on/off, mds_do_txt on/off, shortcut thresholds; ~600-900 nb; the main
  risk is the `perform_tx_partitioning` call graph) -> P3-7 config/stats
  (real tx CDF defaults + allowUpdateCdf) -> P3-8 CFL -> P3-9 partition
  search -> P3-10 switch-over + deliberate re-baseline. Still no
  C ABI/CLI/y4m/IVF and no full RD wired into the driver.

- P3 summary at `964107d` (docs pass after P3-6 `27fa48a` and P3-7a
  `964107d`; 2026-12-17/18): P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b
  `e65830b` + P3-3 `ecbf2b6` + P3-4 `2ef76a3` + P3-5 `5d2778d` + P3-6
  `27fa48a` + P3-7a `964107d` + design `8d7a217` + P3-4 state/plan
  `1caa85a`; 21 committed `.obu` + 10 recon raws (unchanged; no new
  artifact, no switch-over, no driver change, no re-baseline). Guards at
  `964107d` (blob sizes verified live; golden binaries/ctest not re-run at
  this docs pass): main GATE 442/442 lines / 920,805 B diff 0; golden_rdo
  6,586 lines / 665,380 B diff 0; golden_p2search 665 rows / 60,034 B
  diff 0; golden_p3rd 412 rows / 44,628 B sha256
  `2B97AB0489AA7F82F66757B330EDE903155A2BB3356F9FEE4C35EDFF93F53ECB`
  diff 0 (34,388-byte P3-5 prefix and 44,492-byte P3-6 prefix byte-identical
  at `964107d`; 24,183-byte P3-3 prefix likewise). Tests (commit-message
  counts): P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 879 (875 at `e65830b` + 3
  P3-6 tag checks + 1 P3-7 tag check), P3-3 2/2 / 401, P3-4 8/8 / 417,
  P3-5 2/2 / 1,325, P3-6 3/3 / 1,062, P3-7 2/2 / 114; l16_rdo 370/370 /
  7,076,640; l6 P3* 25/25 / 4,305; l7_entropy 103/103 / 97,676; ctest 20/20
  passed, 0 failed, 376.92 s at `27fa48a` and 376.93 s at `964107d`
  (commit-message times; full ctest not re-run at this docs pass). Count
  notes: `l6 P3* 25/25 / 4,305` does not equal the sum of the per-slice
  assertion counts as recorded (106 + 879 + 401 + 417 + 1,325 + 1,062 + 114
  = 4,304); the commit-message count is quoted and the one-assertion
  difference is unresolved. `svt_p3rd_gen.c` at `964107d`: 6,752 lines /
  6,260 non-blank / 399,046 B LF-only; `p3rd_shims.h` 1,048 lines / 50,250
  B; `main_p3rd.c` 2,974 lines / 147,368 B; `extract_p3rd.ps1` 323 lines /
  24,967 B (`Emit-Block` calls 158, `Emit-Lines-To` 4);
  `docs/p3_full_rd_design_2026-12-17.md` 1,028 lines / 77,968 B at
  `964107d` (832 / 65,371 at `5d2778d`; P3-6 +126/-8, P3-7a +78). Cumulative
  P3 port: 2,138 added non-test src lines (P3-1 278 + P3-2 50 + P3-2b 108 +
  P3-3 25 + P3-4 834 + P3-5 213 + P3-6 552 + P3-7a 78); P3-6 is
  `md_core.cpp` +497 + `md_core.h` +55; P3-7a is 78 added / 22 deleted (net
  +56) non-test src lines, and its 78 added lines are the recorded
  contribution. P3-6 state at `964107d`: DCT-only TX search landed;
  remaining named gates are P3-6b (intra TXS + multi-type TXT), ac_bias/SSIM
  distortion, and the flagged P3-1 `xd->n8_w/n8_h` defect. P3-7 state at
  `964107d`: real tx CDF defaults landed in l7 + bridge (P3-7a); P3-7b
  config/stats not started. Next: P3-7b config/stats -> P3-8 CFL -> P3-9
  partition search -> P3-10 switch-over + deliberate re-baseline (incl. the
  flagged P3-1 `xd->n8_w/n8_h` `>>3` -> `>>2` fix and re-baseline of
  `fc_txsz` / `fc_txsz_wrap` / `full_tx` rows 4,5; `expected_rdo` / GATE /
  p2search / 21 `.obu` + 21 decode gates; `dtrace..dtrace8` 30 rows + `cmp`
  16/17 hybrid rows to revisit; Sections 1-13, 16 + `pi_seg` expected
  stable). Still no C ABI/CLI/y4m/IVF and no full RD wired into the driver.

- P3 summary at `7fc81f1` (docs pass after P3-7b `fae3c5d` and P3-8a
  `7fc81f1`; 2026-12-18): P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b`
  + P3-3 `ecbf2b6` + P3-4 `2ef76a3` + P3-5 `5d2778d` + P3-6 `27fa48a` +
  P3-7a `964107d` + P3-7b `fae3c5d` + P3-8a `7fc81f1` + design `8d7a217` +
  P3-4 state/plan `1caa85a`; 21 committed `.obu` + 10 recon raws (unchanged;
  no new artifact, no switch-over, no driver change, no re-baseline). Guards
  at `7fc81f1` (blob sizes verified live; golden binaries/ctest not re-run at
  this docs pass; Lead-verified diff 0 at `7fc81f1`): main GATE 442/442
  lines / 920,805 B diff 0; golden_rdo 6,586 lines / 665,380 B diff 0;
  golden_p2search 665 rows / 60,034 B diff 0; golden_p3rd 1,021 rows /
  91,495 B sha256
  `4656DB8B6F065C1177629F3A695DDE4F895663A713CBA0D7242D40CE282449C9`
  diff 0 (the 24,183-byte P3-3, 34,388-byte P3-5, 44,492-byte P3-6,
  44,628-byte P3-7a and 72,782-byte P3-7b prefixes are byte-identical at
  `7fc81f1`; the 44,628-byte prefix is also byte-identical at `fae3c5d`).
  Tests (commit-message counts): P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 889
  at `7fc81f1` (882 at `fae3c5d`; 879 at `964107d`), P3-3 2/2 / 401, P3-4
  8/8 / 417, P3-5 2/2 / 1,325, P3-6 3/3 / 1,062, P3-7 2/2 / 114, P3-7b
  4/4 / 7,656, P3-8 8/8 / 1,982; l16_rdo 374/374 / 7,084,312 at `7fc81f1`
  (7,084,298 at `fae3c5d`); l6 419/419 / 561,326 at `7fc81f1` (411/411 /
  559,337 at `fae3c5d`); l7_entropy 103/103 / 97,676 (unchanged; not re-run);
  ctest 20/20 passed, 0 failed, 375.93 s at `fae3c5d` and 375.71 s at
  `7fc81f1` (commit-message times; full ctest not re-run at this docs pass).
  Oracle file sizes at `7fc81f1`: `svt_p3rd_gen.c` 8,606 lines / 7,977
  non-blank / 480,948 B LF-only; `p3rd_shims.h` 1,352 lines / 64,076 B;
  `main_p3rd.c` 4,262 lines / 194,117 B; `extract_p3rd.ps1` 384 lines /
  30,272 B (`Emit-Block` calls 196, `Emit-Lines-To` calls 4);
  `docs/p3_full_rd_design_2026-12-17.md` 1,282 lines / 94,039 B at
  `7fc81f1` (1,143 / 85,360 at `fae3c5d`; 1,028 / 77,968 at `964107d`;
  P3-7b +116/-1, P3-8a +139). Count notes: the P3-7b message's "7,497
  lines" and the P3-8a message's "7,497 -> 7,977 lines" are the
  `svt_p3rd_gen.c` non-blank counts; the LF line counts are 8,080 and 8,606
  (the +1,328 / +526 deltas are LF counts). The P3-7b "+758 nb" is
  `mode_config.cpp` +600 + `mode_config.h` +158 (both pre-existing files; the
  new code is appended at the end), and the P3-8a "+385 nb" is
  `md_cfl.h` 75 + `md_cfl.cpp` 310, plus `md_core.h` +10 = 395; those are
  numstat added lines (the non-blank added lines are 718 for P3-7b and 357
  for P3-8a). Cumulative P3 port: 3,291 added non-test src lines (P3-1 278 +
  P3-2 50 + P3-2b 108 + P3-3 25 + P3-4 834 + P3-5 213 + P3-6 552 + P3-7a 78
  + P3-7b 758 + P3-8a 395). Of the 9,619 nb measured A4 (P3/P4) surface
  recorded in the design (`8d7a217`), the remaining surface is therefore
  >= 6,328 nb (9,619 - 3,291); the design's own P3 remaining estimate was
  ~7,679 nb, so the added-lines convention and the reference-line estimate
  are different measures. P3-7 state at `7fc81f1`: config composition +
  coeff-level derivation landed (P3-7b); P3-7c (`svt_aom_update_stats` /
  `_part_stats`, plus the missing `y_mode` / `cfl_*` / `intrabc` CDF
  families and `UpdatePartStatsFn`) is open and is required for multi-SB /
  multi-frame CDF parity (P4-3/P4-6), not for P3-10. P3-8 state at
  `7fc81f1`: CFL kernels + cost/alpha landed (P3-8a); CFL is NOT on the
  P3-10 64x64 inter-grid critical path; P3-8b (driver wiring + independent/S3
  uv search) is open for intra-MDS3 parity (P4 keyframe path). Next: P3-9
  partition search (`test_depth` 128, `test_split_partition` 79,
  `test_split_partition_pd0` 78, `svt_aom_pick_partition_pd0` 46,
  `svt_aom_init_sb_data` 44, `svt_aom_pick_partition` 42, `_lpd1` 16+91,
  `update_part_neighs`, `update_skip_nsq_*`; already on tree: l7 default
  partition CDFs + `writePartition`/`readPartition`/`updatePartitionContext`,
  `partitionRateCost` `src/l6_pipeline/md_core.h:1009` /
  `src/l6_pipeline/md_core.cpp:76`, `update_skip_nsq_*`
  `src/l6_pipeline/md_core.h:1306-1322`, fullModeDecision/fullLoopCore/TX
  search, P2 grid/neigh state) -> P3-10 switch-over + deliberate re-baseline
  (at `7fc81f1`: replace the PinStage0 arm in `inter_decision.cpp` `runStage0`
  `:1874`; `decideInterBlock64` `:2384`, `decideInterGrid2x2` `:2478`;
  `chooseBestInterCandidate` `:2220`/`:2294`; the driver hardcodes
  `fl.shut_fast_rate = 0` `:1948`, `fl.pd_pass = 1` `:1949`,
  `fl.bypass_encdec = 0` `:1951`, `fl.uv_intra_comp_only = 0` `:1953`,
  `fl.mds_do_chroma = 0` `:1955` and reads `approx_inter_rate`; replace with
  the MDS1..MDS3 chain `fullLoopCore` + TX search + `productFullModeDecision`
  + `bindRealFullLoopLeaves`; lambda 33,847 / `full_lambda_md` from
  `av1LambdaAssignMd`; fix the flagged P3-1 `n8_w`/`n8_h` `>>3` -> `>>2`
  defect in `tools/golden_gen/main_p3rd.c:410-411`, `:493-494`, `:646-647`,
  the fixture convention `:2799-2802` and
  `src/l16_rdo/rd_cost.cpp:188-189`, and re-baseline
  `fc_txsz`/`fc_txsz_wrap`/`full_tx` rows 4,5; re-baseline the `expected_rdo`
  Sections 14-15 30 rows (`dtrace`..`dtrace8`) + hybrid `cmp` 16/17 +
  `pi_seg`; Sections 1-13, 16 expected stable; `expected_p2search` expected
  unchanged; new `dtrace9` full-RD rows; 21 `.obu` + 21 decode gates
  re-baselined for the searched artifacts, with a line-by-line GATE
  explanation). Still no C ABI/CLI/y4m/IVF and no full RD wired into the
  driver.

- P3 summary at `66765be` (docs pass after P3-9a `66765be`; 2026-12-18):
  P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b` + P3-3 `ecbf2b6` + P3-4
  `2ef76a3` + P3-5 `5d2778d` + P3-6 `27fa48a` + P3-7a `964107d` + P3-7b
  `fae3c5d` + P3-8a `7fc81f1` + P3-9a `66765be` + design `8d7a217` + P3-4
  state/plan `1caa85a`; 21 committed `.obu` + 10 recon raws (unchanged; no
  new artifact, no switch-over, no driver change, no re-baseline). Guards at
  `66765be` (blob sizes verified live; Lead-verified diff 0 at `66765be`;
  golden binaries/ctest not re-run at this docs pass): main GATE 442/442
  lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`
  diff 0; golden_rdo 6,586 lines / 665,380 B sha256
  `848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F`
  diff 0; golden_p2search 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`
  diff 0; golden_p3rd 1,112 rows / 100,566 B sha256
  `001F1E0D9BDCCB8DB5CAFDB5FAF5F6DD958F86C3636691C20356B24C9841B42A`
  diff 0 (the 91,495-byte P3-8a prefix is byte-identical at `66765be`; the
  24,183-byte P3-3, 34,388-byte P3-5, 44,492-byte P3-6, 44,628-byte P3-7a
  and 72,782-byte P3-7b prefixes remain byte-identical at `7fc81f1`).
  Tests (commit-message counts): P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 889,
  P3-3 2/2 / 401, P3-4 8/8 / 417, P3-5 2/2 / 1,325, P3-6 3/3 / 1,062, P3-7
  2/2 / 114, P3-7b 4/4 / 7,656, P3-8 8/8 / 1,982, P3-9a 4/4 / 958; l16 P3
  filter 11/11 / 16,032 (P3-1 + P3-7b); l6 423/423 / 562,290 at `66765be`
  (419/419 / 561,326 at `7fc81f1`); ctest 20/20 passed, 0 failed, 375.19 s
  at `66765be` (l6 pipeline 70.31 s, l16_rdo 1.10 s; commit-message time;
  full ctest not re-run at this docs pass; earlier: 375.71 s at `7fc81f1`,
  375.93 s at `fae3c5d`). Oracle file sizes at `66765be`: `svt_p3rd_gen.c`
  9,003 lines / 8,334 non-blank / 499,790 B LF-only; `p3rd_shims.h` 1,527
  lines / 72,809 B; `main_p3rd.c` 4,838 lines / 220,402 B; `extract_p3rd.ps1`
  406 lines / 32,061 B (`Emit-Block` calls 208, `Emit-Lines-To` 4);
  `docs/p3_full_rd_design_2026-12-17.md` 1,475 lines / 106,694 B at
  `66765be` (1,282 / 94,039 at `7fc81f1`; P3-9a +193). Count notes: the
  P3-9a "+353 nb" is the numstat addition count (`md_partition.h` 149 +
  `md_partition.cpp` 204; non-blank added 307 = 134 + 173); the P3-9a
  message's "`svt_p3rd_gen.c` 480,948 -> 499,790 B (+397 LF lines: 8,606 ->
  9,003)" matches the blobs (non-blank 7,977 -> 8,334); `p3rd_shims.h`
  +176/-1 = 1,352 -> 1,527 LF; `main_p3rd.c` +576 = 4,262 -> 4,838;
  `extract_p3rd.ps1` +22 = 384 -> 406 with +12 `Emit-Block` calls (196 ->
  208); the Section 17 banner comment at `main_p3rd.c:4255` says
  "part_depth x20" while the emitter prints 34 rows and `expected_p3rd.txt`
  carries 34; `l16 P3 filter 11/11 / 16,032` is the only l16 count reported
  by the P3-9a message (full l16 total not quoted). Cumulative P3 port:
  3,644 added non-test src lines (P3-1 278 + P3-2 50 + P3-2b 108 + P3-3 25 +
  P3-4 834 + P3-5 213 + P3-6 552 + P3-7a 78 + P3-7b 758 + P3-8a 395 +
  P3-9a 353). Of the 9,619 nb measured A4 (P3/P4) surface recorded in the
  design (`8d7a217`), the remaining surface is therefore >= 5,975 nb
  (9,619 - 3,644); the design's own P3 remaining estimate was ~7,679 nb.
  P3-9 state at `66765be`: P3-9a landed the partition search foundations
  (`updatePartNeighs`, `testDepth`, Section 17); P3-9b (`test_split_partition`
  / `svt_aom_pick_partition` / `from_part_to_shape` /
  `md_update_all_neighbour_arrays_multiple` / `eval_sub_depth_skip_cond1`
  + real NSQ/neighbour callbacks + `part_tree` rows; PD0/LPD1 arms to P4;
  ~350-450 nb) is open and is the next slice. P3-10 (switch-over + deliberate
  re-baseline) is not started. Next: P3-9b -> P3-10 switch-over (at
  `66765be`: `inter_decision.cpp:1874` `runStage0`, `:2384`
  `decideInterBlock64`, `:2478` `decideInterGrid2x2`, `:2220`/`:2294`
  `chooseBestInterCandidate`, hardcodes `:1948-1955`; `n8_w`/`n8_h` fix at
  `main_p3rd.c:419`/`:502`/`:655` and `:2808-2810`, `rd_cost.cpp:188-189`;
  re-baseline `expected_rdo` Sections 14-15 30 rows + hybrid `cmp` 16/17 +
  `pi_seg`, `fc_txsz`/`fc_txsz_wrap`/`full_tx` rows 4,5, new `dtrace9`, 21
  `.obu` + 21 decode gates; `expected_p2search` expected unchanged; Sections
  1-13, 16-17 otherwise expected stable). P3-7c (stats) and P3-8b (CFL
  driver) remain open for multi-SB CDF parity / intra-MDS3. Still no
  C ABI/CLI/y4m/IVF and no full RD wired into the driver.

- P3 summary at `8a5fcc3` (docs pass after P3-10 `8a5fcc3`; 2026-12-18):
  P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b` + P3-3 `ecbf2b6` + P3-4
  `2ef76a3` + P3-5 `5d2778d` + P3-6 `27fa48a` + P3-7a `964107d` + P3-7b
  `fae3c5d` + P3-8a `7fc81f1` + P3-9a `66765be` + P3-10 `8a5fcc3` + design
  `8d7a217` + P3-4 state/plan `1caa85a` (the P3-9a docs commit `8d7e72a`
  and the Lead's P3-10 state commit `02ab914` touch no code/golden).
  21 committed `.obu` + 10 recon raws; P3-10 is the first P3 slice to change
  an artifact: only F2 changed (`structural_inter_search64_interintra.obu`
  323 B sha256 `5d47245b...d013ee`; `inter_search64_interintra_recon.raw`
  12,288 B sha256 `4b27786b...120f3d`); the other 20 are byte-identical.
  Guards at `8a5fcc3` (blob sizes verified live; all four golden binaries
  re-run live at this docs pass and byte-identical; 21/21 decode gates
  re-run live, exit 0 content 1:1 under ffmpeg 8.0.1-full_build): main GATE
  442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`
  diff 0; golden_rdo 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`
  diff 0 (first 6,585 rows byte-identical vs `66765be`; 1 changed =
  `dtrace8` row 3; +29 `dtrace9` rows Section 19); golden_p2search 665 rows
  / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`
  diff 0; golden_p3rd 1,112 rows / 100,578 B sha256
  `93F41E0E4CD72A7EF1FCF7C812CCE7EA3F0788FDEF3D6267D2A82609B1530CA8`
  diff 0 (21 re-baselined rows vs `66765be`; every other row byte-identical;
  the 91,495-byte P3-8a prefix is no longer a contiguous byte-prefix of the
  file because the changed rows sit inside the first 409 rows; the
  `fc_txsz` / `fc_txsz_wrap` / `fc_full` / `full_tx` row set is the same
  1,112 rows).
  Tests: P3-10 l6 423/423 / 564,447 (live 71.1 s), l19 28/28 / 84,029
  (live), l16 `-tc=*P3-1*` 8/8 / 8,432 (live; P3-1 proper 7/7 / 8,366,
  P3-7b 4/4 / 7,666, l16 P3 filter 11/11 / 16,032 unchanged); earlier
  per-slice counts: P3-1 7/7, P3-2 2/2 / 106, P3-2b 6/6 / 889, P3-3 2/2 /
  401, P3-4 8/8 / 417, P3-5 2/2 / 1,325, P3-6 3/3 / 1,062, P3-7 2/2 / 114,
  P3-7b 4/4 / 7,656, P3-8 8/8 / 1,982, P3-9a 4/4 / 958; l7_entropy 103/103
  / 97,676 (unchanged; not re-run); ctest 20/20 passed, 0 failed, 376.43 s
  at `8a5fcc3` (commit-message time; also 375.70 s pre-cleanup; full ctest
  not re-run at this docs pass; earlier: 375.19 s at `66765be`). Oracle
  file sizes at `8a5fcc3`: `svt_p3rd_gen.c` 9,003 lines / 8,334 non-blank /
  499,790 B LF-only (unchanged); `p3rd_shims.h` 1,527 lines / 72,809 B
  (unchanged); `main_p3rd.c` 4,845 lines / 220,856 B; `extract_p3rd.ps1`
  406 lines / 32,061 B (unchanged); `main_rdo.c` 3,431 lines / 186,111 B;
  `svt_rdo_gen.c` 4,260 lines / 200,937 B (unchanged); `rdo_shims.h` 1,017
  lines / 50,249 B (unchanged); `extract_rdo.ps1` 385 lines / 30,592 B
  (unchanged); `docs/p3_full_rd_design_2026-12-17.md` 1,660 lines / 118,020
  B (P3-10 +185; 1,475 / 106,694 at `66765be`). Commit timestamp
  `8a5fcc3`: 2026-12-18 03:14:41 -0500. Count notes: the "+854 nb" P3-10
  non-test src figure is non-blank added lines; the numstat addition count
  is +872, so cumulative P3 is 4,498 under the message/design non-blank
  convention (4,516 under the numstat convention); remaining measured A4
  surface >= 5,121 nb (9,619 - 4,498); the design's own P3 remaining
  estimate was ~7,679 nb. `l16 P3-1 8/8 / 8,432` is the `-tc=*P3-1*` filter
  which also matches the P3-7b case "P3-7b mode_cfg readable pins: the
  P3-10 inter full-RD cell levels" (+1 case / 66 assertions); P3-1 proper
  is 7/7 / 8,366. State at `8a5fcc3`: P3-10 landed the full-RD inter
  switch-over + n8 `>> 2` fix + deliberate re-baseline; P3-9b (recursive
  partition tree) is open and next; P4-3 consumes the carried skip/TX/EOB/
  coeff state on `ClBlk` / trace; P3-7c (stats) and P3-8b (CFL driver)
  remain open; still no C ABI/CLI/y4m/IVF.

- P3 summary at `016b5d7` (docs pass after P3-9b `016b5d7`; 2026-12-18):
  P3-1 `6bbd2f3` + P3-2 `8ffa80f` + P3-2b `e65830b` + P3-3 `ecbf2b6` + P3-4
  `2ef76a3` + P3-5 `5d2778d` + P3-6 `27fa48a` + P3-7a `964107d` + P3-7b
  `fae3c5d` + P3-8a `7fc81f1` + P3-9a `66765be` + P3-10 `8a5fcc3` + P3-9b
  `016b5d7` + design `8d7a217` + P3-4 state/plan `1caa85a` (the P3-9a docs
  commit `8d7e72a`, the P3-10 docs commit `563ea81` and the Lead's P3-10
  state commit `02ab914` touch no code/golden). P3-9b is the last P3 slice;
  the P3 partition-search arm is closed. 21 committed `.obu` + 10 recon raws,
  21 decode gates, byte-identical vs `8a5fcc3` (no P3-9b artifact change; F2
  323 B sha256 `5D47245B...36D013EE`). Guards at `016b5d7`: main GATE
  442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B` diff 0;
  golden_rdo 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F` diff
  0; golden_p2search 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959` diff
  0; golden_p3rd 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA` diff 0
  (first 1,112 rows / 100,578 B byte-identical vs `8a5fcc3`; 42 `part_tree`
  rows appended at 1113-1154). All four golden binaries re-run live at this
  docs pass (on the `016b5d7` tree): byte-identical. 21/21 decode gates
  re-run live: exit 0, content
  1:1 under ffmpeg 8.0.1-full_build (including `-InterSearchII 64`: 323 B,
  12,288 B, 6/6 planes); `libaom-av1` is not on PATH here, so the F2 libaom
  cross-decode remains commit-message measured. Tests: P3-9b 2/2 / 2,797;
  P3-9a 4/4 / 958; l6 425/425 / 567,246 (live 73.1 s; was 423/564,447);
  l16 374/374 / 7,084,320 (live 1.1 s; was 374/374 / 7,084,318 at
  `8a5fcc3`; the +2 assertions are the two new row-count checks, P3-1
  proper 7/7 / 8,367, P3-7b 4/4 / 7,667, l16 P3 filter 11/11 / 16,034);
  l7/l19 unchanged; ctest 20/20 passed, 0 failed, 376.53 s at `016b5d7`
  (commit-message time; l6 pipeline 70.86 s, l16_rdo 1.18 s; full ctest not
  re-run at this docs pass). Counts at `016b5d7`: P3-9b 15 files
  +2,497/-36; non-test src +304 non-blank added (12 non-blank deleted;
  `md_partition.h` +58 / `md_partition.cpp` +246); tests/CMake +535
  non-blank (new test file 515 + 3 callback-signature lines + 14 row-count
  lines + 3 CMake); generator tools 1,262 non-blank (extract 17, shims 84,
  main_p3rd 655, svt_p3rd_gen 506) plus 42 `expected_p3rd` golden data
  lines (1,304 including them); design doc +212 non-blank / +223 lines
  (1,660 -> 1,883 lines / 118,020 -> 132,547 B). Cumulative P3 non-test src
  added = 4,498 + 304 = 4,802 non-blank lines; remainder >= 4,817 nb of the
  9,619 nb measured A4 surface. State at `016b5d7`: P3 partition-search arm
  closed; P4-1/P4-2 need no P3-9b change; P4-3 consumes the P3-10 full-RD
  block surface plus the P3-9b `PartTree`/`PartScan`/`PartBlk` tree (it
  must build the flat tree per SB and extend `PartBlk` or read `ClBlk` for
  coeff/EOB/recon); P4-8 needs the l6/l19 driver chain behind a C ABI with
  the `PartCallbacks` walls bound to real implementations; PD0/LPD1 arms
  remain a P4 named arm; P3-7c (stats) and P3-8b (CFL driver) remain open
  follow-ups; still no C ABI/CLI/y4m/IVF. Next: P4-1/P4-8.
  (P4-1 `56afbc2` and P4-8 `58afb59` landed mid-pass after the live runs;
  anchors here stay at `016b5d7`, and neither commit touches the files cited
  for P3-9b.)

## P4 assembly, parameterization, C ABI/CLI, level derivation, keyframe SB-grid/tree, carried-state inter emission and decode-conformance goldens (P4-1, P4-2, P4-3, P4-3 tail, P4-3b, P4-8, P4-11; 2026-12-18)

P4 is the assembly + parameterization + verification arm
(`docs/p4_p5_p6_design_2026-12-17.md`; section 8 holds the P4 execution
notes; 1,216 lines at `4ccbca6`, P4-1 +147 / P4-8 +161 / P4-11 +103; 1,511
lines / 1,381 non-blank / 128,079 B at `4d79008`, P4-2 +118 / P4-3 +177;
1,714 lines / 1,577 non-blank / 141,649 B at `fbd3866`, P4-3 tail +203
lines / +196 non-blank; 1,931 lines / 1,778 non-blank / 155,136 B at
`03c417d`, P4-3b +217 lines / +201 non-blank = slice 1 +83 lines / +76 nb,
slice 2 +134 lines / +125 nb; 2,018 lines / 1,856 non-blank / 160,439 B at
`68a919d`, P4-3b slice 3 +87 lines / +78 nb; 2,154 lines / 1,981 non-blank /
168,484 B at `63f6f4f`, slice 4 +136 lines / +125 nb; P4-3b total +440 lines
/ +404 nb).
Three slices landed before the P4-1/P4-8/P4-11 docs pass: P4-1 `56afbc2`
(header parameterization), P4-8 `58afb59` (Av1GpuEnc C ABI + av1_gpu_cli)
and P4-11 `4ccbca6` (decode conformance matrix harness). None of them moves
the main GATE, `expected_rdo`, `expected_p2search`, `expected_p3rd` or any
of the 21 committed `.obu` + 10 recon raws; P4-1 adds a fifth, separate
oracle (`golden_p4hdr`). P4-8 lands the first end-to-end encode path
(y4m -> `.obu`/`.ivf`), still 64x64 single-frame keyframe only.

Two more slices landed after that docs pass, before this second P4 docs
pass: P4-2 `b13fa88` (level derivation, 05:11:30 -0500) and P4-3 `4d79008`
(generic keyframe SB-grid walk + five multi-SB artifacts, 05:31:13 -0500).
At `4d79008` the encoder is no longer 64x64-only: the pinned 64x64 decision
walks remain behind `Av1GpuCfg` for 64x64 (byte-identical committed
artifacts), and other supported geometries run the generic all-NONE
keyframe SB-grid walk. P4-2 adds the sixth separate oracle (`golden_p4lvl`,
52 rows) and a 13th `golden_p4hdr` row; P4-3 adds no golden rows (its
oracle is an independent l7 read-back + decoder checks) and five additive
artifacts + five recon raws (27 `.obu` + 15 raws total). The main GATE,
`expected_rdo`, `expected_p2search` and `expected_p3rd` stay untouched.
One more slice landed after that docs pass: P4-3 tail `fbd3866` (2026-12-18
06:15:07 -0500) adds the forced recursive keyframe partition tree (64x64
SPLIT on partial edges -> 32x32 SPLIT -> 16x16 NONE), the full-frame
partition-context arrays, the wide `DcSignLevelCoeffNaT<1024>` coefficient
NA, and two additive artifacts (`176x144` 7,315 B + `1280x720` 241,216 B,
plus two recons) decoded 0 differing under ffmpeg 8.0.1 libdav1d and
libaom-av1. At `fbd3866`: 29 `.obu` + 17 raws; the six goldens, GATE and
the 27 old `.obu` + 15 old raws are unchanged; matrix PASS 39 FAIL 0 SKIP 0
(A 21, B 15, C 3; new B-14 `artifact_grid_176x144`, B-15
`artifact_grid_1280x720`); `--sps-max`/`--level` and the geometry/CLI/ABI
surface extend to 16x16 partial-edge leaves; ctest 21/21 @ 377.44 s.
Next: P4-3b full-RD carried-state emission (documented handoff below), P4-4
tiles, P4-6 multi-frame, P4-9 lossless, P4-10 HBD, P4-12 RC.

Two more slices landed after that docs pass, before this pass: P4-3b slice 1
`c1d6ca4` (2026-12-18 06:29:29 -0500; l7 tx-size / txfm-partition writers +
independent oracle, additive - no artifact, CLI, ABI or golden change) and
P4-3b slice 2 `03c417d` (2026-12-18 06:57:22 -0500; first full-RD
carried-state end-to-end stream: artifact B emits the full-RD winner's skip /
tx-depth / tx-type / EOB / quantized coefficients under a TX_MODE_SELECT
header, and both decoders reproduce the committed frame-1 recon byte-exactly;
recon is rebuilt from carried dq + the emitter's decoder-conformant
prediction). Slice 1 moves l7 to 110/110 / 108,250 (+2 cases / +10,010) and
ctest to 21/21 @ 381.04 s; slice 2 leaves the goldens untouched (all six diff
0) and the decisions unmoved (dtrace2..9 do not move) but re-baselines
artifact B 236 B sha `EFB41736...4F4046` -> 209 B sha `54E66FE7...A9ACB26`
and its raw 6,144 B sha `E5505760...F508FC` -> `30ABD04D...561DD7`; 28 other
`.obu` + 16 other raws and the 9 keyframes + forced `structural_inter_64*`
stay byte-identical; matrix PASS 39; l19 28/28 / 83,975; ctest 21/21 @
376.93 s; cumulative P4 non-test src added 3,443 nb. FINDING (recorded, not
fixed): the full-RD `cb.recon` (the dtrace9 recon digests) is NOT the
decode-side recon on fractional-MV right-column leaves (1,259/6,144 bytes
apart on B frame 1; latent since P3-10; the committed B raw is the
decode-side recon) - the MD predictor needs its own slice. Next at `03c417d`:
P4-3b D/D2 (in flight) -> E/E2/F1/F2 -> C/C2 -> A TX_64X64 layout fix -> MD
predictor slice -> P4-4 tiles -> P4-6 multi-frame -> P4-5/P4-9/P4-10/P4-12 ->
P5 -> P6 -> P7.

One more slice landed after that docs pass: P4-3b slice 3 `68a919d`
(2026-12-18 07:11:08 -0500; carried-state emission for the remaining 2x2
grid artifacts D, D2, E, E2, F1, F2 - no new emission code, the slice-2
carried path is generic over the six drivers; per-driver heap
`InterCarriedState[4]` -> `decideInterGrid2x2`, `hp.txModeSelect = 1`,
existing `assembleTwoFrameTUv6`). All six fresh streams decoded 12,288 B on
libdav1d and libaom (identical) and 0 differing vs the rebuilt raw. Named
re-baseline: obmc 272 -> 225 B sha `477738F3...87CF74B`; warped 301 -> 261 B
sha `DE381FFA...AFE8BF`; gm 1,630 -> 962 B sha `05F29FE3...061129`; gm_rot
1,724 -> 1,165 B sha `93282BCB...0D50B2`; ifs 234 -> 209 B sha
`4221EFCC...A76CA`; interintra 323 -> 307 B sha `DCE37900...2ECFFE`; the six
recon raws change at F1 (F0 of E/E2 unchanged); 23 other `.obu` + 11 other
raws unchanged; six goldens diff 0; dtrace2..9 unmoved; matrix doc 68 / 58 /
13,960 B sha `412BD12C...D9F274` (A-16..A-21 and B-05/B-06 rows only);
matrix PASS 39; l19 28/28 / 82,620 (-1,355); ctest 21/21 @ 379.31 s; +35
non-test src nb (forced_inter_driver.cpp); cumulative P4 non-test src added
3,478 nb. M1 (D txModeSelect forced 0) fails `CHECK(0 == 2)` at
`test_p2_13_obmc_artifact.cpp:116` (1 failed / 6,414); mutated stream decodes
but F1 differs 2,422/6,144. Next: A + C/C2 single-leaf carried slice (p3-m3k
in flight: A and C frame 1 share the single 64x64 leaf NEWMV (4,-32) with
shared `inter_search64_recon.raw`; C/C2 frame 2 is a single 64x64 compound
leaf; TX_64X64 carried quant in the compact 32x32 token domain via
`fwdTxfm2d64x64N2` + `handleTransform64x64N2N4` repack, `scan32x32`, dq
32x32 raster -> expand to 64-stride + `invTxfm2dAdd64x64`, emit quant via
`scan32x32` + `writeBlockCoeffs(TX_64X64)`) -> MD-predictor fix slice ->
P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

One more slice landed after the slice 3 docs pass: P4-3b slice 4 `63f6f4f`
(2026-12-18 07:27:00 -0500; carried-state emission for the single-leaf
artifacts A, C, C2 + G2 cmp 16/17 re-baseline - all ten searched artifacts
(A, B, C, C2, D, D2, E, E2, F1, F2) are now carried-state TX_MODE_SELECT
streams). KEY CORRECTION to the earlier P3-10 handoff note: the full-loop
TX_64X64 quant is ALREADY in the compacted 32x32 token domain
(`estimateTransformN2` -> `handleTransform64x64N2N4` repacks rows 1..31 into
the first 32x32 indices; `defaultScan32x32` reads the 1024 token positions;
quant/dq are 32x32 rasters), so NO emission-domain fix was needed: expand
the carried 32x32 dq into a 64-stride buffer for `invTxfm2dAdd64x64` and emit
the carried 32x32 quant with `scan32x32` / `writeBlockCoeffs(TX_64X64)`.
A/C frame 1 share the single 64x64 leaf (NEWMV (4,-32), pred (0,0), drl 0,
LAST; skip=0, txDepth=0, eob y/u/v 466/56/1, cntNz 466); C/C2 frame 2 are
skip=1, txDepth=0, eob 0/0/0 (exact average / DIFFWTD_38 prediction), chosen
decisions unchanged. FINDING: the old fixed-chain raw was NOT the full-RD
winner's recon - new A/C frame 1 raw (decode-side recon) differs from the
old raw in 1,999/6,144 bytes; fresh streams decode 12,288 B (A/C F1) and
18,432 B (C/C2) on libdav1d and libaom identical, decoded F1 == new raw
0/6,144; the slice-2 right-column +/-1 MD-predictor finding stands
separately (task-69 / P4-3c). G2 re-baseline: C2 frame-2 source = DIFFWTD_38
blend of carried F1 recon, C frame-2 source = average of carried F1 recon;
`tools/golden_gen/main_rdo.c` cmp 16/17 hybrid constants updated (C lumaFastDist
3,711,680/3,720,592/348,496/318,656/530,288/3,024,288 ->
3,679,088/3,708,368/344,528/310,144/511,664/2,982,720; C2
1,834,576/6,279,360/348,496/654,976/249,680/1,532,800 ->
1,823,280/6,243,184/344,528/655,696/258,288/1,559,856; C2 cands 4..6 ME mv
0x00040000 (0,4) -> 0x00040008 (8,4)); `expected_rdo.txt` 6,615 lines,
672,981 -> 672,983 B, sha `53897685...3FDF0F` -> `CC0AE101...FB57E6`,
exactly rows 6518 (cmp 16) and 6551 (cmp 17); golden_rdo reproduces the file
byte-identically; all other goldens diff 0. Re-baseline ledger: A 201 -> 194 B
sha `32FA4A99...A15D7E8`; C 218 -> 211 B sha `9C2EE299...BE7859E`; C2 219 ->
212 B sha `9A80DB6A...6FEC39C2`; raws A/C `B3101849...B8A3D70E`, C
`B63A201D...6D225766`, C2 `A663B7F4...34D5AC8`; matrix rows A-12 194,
A-14 211, A-15 212; 26 other `.obu` + 14 other raws unchanged; dtrace2..9
unmoved. RED: A `REQUIRE(194 == 201)`, C `REQUIRE(211 == 218)`, C2
`REQUIRE(212 == 219)`; first re-baseline run C 12 failed (6 lumaFastDist + 6
fastCost), C2 18 failed (6 lumaFastDist + 3 mv 262144 vs 262152 + 6 fastCost
+ 3 fastLumaRate 8193->10149, 9785->11741, 4513->6469); M1 (A driver
`assembleTwoFrameTUv4(..., 64, 0)`) keeps the 194 B TU, fails `CHECK(0 == 2)`
at `test_forced_inter_driver.cpp:268` and `CHECK(2 == 0)` at `:395` (2
failed / 6,574), mutated stream decodes but F1 differs 4,446/6,144. GREEN:
l19 28/28 / 82,592 (-28 = A -14, C -7, C2 -7); l6/l7/l8/cli unchanged; full
ctest 21/21 @ 382.52 s; `-InterSearch/-InterSearchC/-InterSearchM/
-InterSearch2 64` all exit 0 CONTENT 1:1; matrix PASS 39; GATE 920,805 B
diff 0; golden_rdo == expected_rdo sha equal. Non-test src +187 added (net
+136; +131 pipeline.cpp, +27 forced_inter_driver.cpp, +18 inter_emission.h,
+6 inter_emission.cpp, +3 inter_decision.h, +2 inter_decision.cpp); tests +67
(2 files); `main_rdo.c` 15 changed lines (net 0); cumulative P4 non-test src
added 3,478 + 187 = 3,665 nb. Handoff: MD-predictor parity slice (task-69 in
flight; moves dtrace9/dtrace2..8 + likely decisions/costs/artifacts),
txDepth-2 chains, rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/P4-10/
P4-12 -> P5 -> P6 -> P7.

### P4-1 header parameterization (`56afbc2`, 2026-12-18 04:22:55 -0500)

Scope: `StreamConfig`/`FrameConfig` -> `HdrSeqHeader`/`HdrAv1Common`/`HdrPcs`;
the generic SPS / frame-header / OBU / stream writers; the monochrome arms in
`writeColorConfig` and `encodeQuantization`; the zero-invention oracle over
all 21 committed artifacts; the independent `svtd_p4` walk for 12 new header
cells. Additive: the v1..v6 writers/assemblers and all committed artifacts
stay byte-identical.

Files: `src/l7_entropy/header_symbols.{h,cpp}` (+26 added / -2 deleted
non-blank: `HdrSeqHeader.monochrome` `header_symbols.h:112`;
`writeColorConfig` `header_symbols.cpp:709-736`, the spec 5.5.2 mono arm
`color_range` then return, replacing the pinned writer's commented-out
branch at `entropy_coding.c:2706-2710`; `encodeQuantization`
`header_symbols.cpp:346-352`, the spec `num_planes` guard the pinned writer
lacks at `entropy_coding.c:2385-2386`); new
`src/l8_bitstream/stream_writer.{h,cpp}` (132 + 332 non-blank):
`StreamConfig` (`stream_writer.h:39`), `FrameConfig` (`:80`),
`codedWidth`/`codedHeight` (`:101-102`; reference superres formula on width
only, `super_res.c:41-56`), `buildSeqHeader` (`:106`), `buildFramePcs`
(`:111`), `writeSequenceHeaderObu` (`:118`; OBU shell + l7 phase-1/phase-2
payload), `writeFrameHeaderObu` (`:124`; uncompressed payload only through
`entropy::writeFrameHeaderObu(sh,pcs,dst,0,0)`), `assembleFrameObu` (`:133`;
single-tile OBU_FRAME), `assembleStream` (`:141`; TD + SPS + OBU_FRAME(0),
then TD + OBU_FRAME(i) per later frame); implementations at
`stream_writer.cpp:46` (`validateStream`), `:105-106`, `:108`, `:169`,
`:264`, `:284`, `:294`, `:319`. The writer refuses configs outside the P4-1
surface (return 0): 8-bit MAIN only, single tile, shown KEY/INTER only;
10-bit/12-bit is P4-10, tiles P4-4, lossless encode P4-9. `svtd_p4` walk:
`tools/golden_gen/composition.c:8389-8636` (+249 lines / +243 non-blank)
+ `main_p4hdr.c` (23 lines / 22 non-blank / 1,121 B) ->
`expected_p4hdr.txt` (12 rows / 1,155 B, sha256
`1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392`; separate
from the main GATE, which stays 920,805 B / 442 lines). Tests:
`src/l8_bitstream/tests/test_p4_1_header_config.cpp` (987 lines / 962
non-blank) + `test_header_symbols.cpp` (+95/-1 numstat, 94 added non-blank).
P4-1 non-test src added: 490 nb (l7 26 + l8 464). Test/tools added: 1,333
nb (l8 test 962, l7 test 94, composition 243, main_p4hdr 22, expected 12).

Zero-invention oracle (`test_p4_1_header_config.cpp:758`, 1 case / 141
assertions): an independent bit reader parses every one of the 21 committed
artifacts - OBU shell, SPS (profile through film grain + trailing bits) and
the uncompressed frame header (keyframe v1/v2/v3 22/40/42-bit walks; inter
88/89-bit walks through v3..v6 including refresh mask, 7 ref indices, HP MV,
interp filter, motion-mode switch, hybrid-pred bit, warped flag, 7-ref GM
wmtype + TRANSLATION/ROTZOOM primitive decode and reduced_tx_set) - into
`StreamConfig`/`FrameConfig` with no per-artifact config table (any bit
pattern outside the P4-1 surface fails the parse loudly). The config is
re-encoded through `writeSequenceHeaderObu` / `writeFrameHeaderObu` /
`assembleStream` and compared byte-for-byte: **21/21 SPS OBUs and 21/21 full
streams byte-identical** (the per-artifact table is in `docs/provenance.md`).

New cells (`expected_p4hdr.txt`, 12 rows / 1,155 B; replayed full-stream by
`P4-1: generic writer matches the independent svtd_p4 walk on the new
cells`, `test_p4_1_header_config.cpp:886`; the walk writes the AV1 spec bit
order directly, no l7/l8 call, and pins SPS lengths, the 42/40/22-bit frame
headers, fso=1 frame+render dims, superres bits and the TD-per-frame
one-SPS layout):

| row | cell | config (max/frame dims, render, superres, mono, qidx, frames) | SPS OBU | stream bytes |
| --- | --- | --- | --- | --- |
| 1 | `kf_128x64_q100` | 128x64 / 128x64, no render, sr off, color, q100, 1 frame | 12 | 25 |
| 2 | `kf_192x128_q100` | 192x128 / 192x128, no render, sr off, color, q100, 1 frame | 12 | 24 |
| 3 | `kf_176x144_q100` | 176x144 / 176x144, no render, sr off, color, q100, 1 frame | 12 | 26 |
| 4 | `kf_128x64_render96x48_q100` | 128x64 frame, render 96x48, sr off, color, q100, 1 frame | 12 | 28 |
| 5 | `kf_128x64_sr9_q100` | 128x64, superres denom 9, color, q100, 1 frame | 12 | 24 |
| 6 | `kf_128x64_sr12_q100` | 128x64, superres denom 12, color, q100, 1 frame | 12 | 23 |
| 7 | `kf_128x64_sr16_q100` | 128x64, superres denom 16, color, q100, 1 frame | 12 | 23 |
| 8 | `kf_128x64_sr8_on_q100` | 128x64, enable_superres with denom 8 (`use_superres=0`), color, q100, 1 frame | 12 | 23 |
| 9 | `kf_128x64_mono_q100` | 128x64 mono, q100, 1 frame | 11 | 23 |
| 10 | `kf_64x64_420_q0` | 64x64 4:2:0, q0 (coded_lossless header), 1 frame | 11 | 20 |
| 11 | `kf2_128x64_q100` | 128x64, 2-frame all-intra, `still_picture=0`, color, q100 | 12 | 35 |
| 12 | `kf_176x144_mono_q100` | 176x144 mono, q100, 1 frame | 12 | 23 |

RED (in order, with the exact failures from the commit message):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | l7 mono tests added first: C2039 `'monochrome': is not a member of 'entropy::HdrSeqHeader'` (`test_header_symbols.cpp:1590`) | `HdrSeqHeader.monochrome` added; mono color/quant arms land |
| 2 | l8 test added before `stream_writer` existed: C1083 `Cannot open include file: 'stream_writer.h'` (`test_p4_1_header_config.cpp:27`) | `stream_writer.{h,cpp}` land; include resolves |
| 3 | new-cell replay added before `expected_p4hdr.txt` existed: `test_p4_1_header_config.cpp(869): FATAL ERROR: REQUIRE( in.good() ) is NOT correct! values: REQUIRE( false )` (the pre-file line; the check is at `:888` in the final file) | `svtd_p4` walk + `expected_p4hdr.txt` land; replay green |
| 4 | discriminating mutation `base_q_idx ^ 1` in `buildFramePcs`: oracle `frame 0 header byte 2 mismatch` + `svtd` `stream mismatch` -> 2 cases / 2 failed (24 assertions, 22 passed); reverted, rebuilt green | mutation killed |

Two defects the oracle/golden caught while landing: (a) `buildSeqHeader`
must derive `frame_width_bits`/`frame_height_bits` (the
`frame_size_override_flag = 1` walk reads them via `write_frame_size`,
`entropy_coding.c:2660`): the render cell emitted a 10-byte header (frame
width 128 written as 65) instead of 11; (b) `tile_info` terminator bits: a
single-tile frame wider than 64 writes a 0 terminator when
`max_log2_tile_cols > 0` (`sb_cols > 1`: 128x64 -> 1 bit; 192x128 and
176x144 -> 2 bits; 128-wide superres with coded 114/65 -> 1 bit, coded 43
-> 0); the `svtd_p4` walk originally wrote the uniform bit only (64x64 needs
no terminator). The l7 `writeTileInfo` bytes were right; the independent walk
was corrected to the reference `get_tile_limits` / `write_tile_info_max_tile`
rule.

GREEN: P4-1 6 cases / 477 assertions (live re-run at this docs pass: 6/6 /
477; zero-invention case 1/1 / 141); l8 49/49 / 7,723 (was 43/7,246; live
re-run); l7 105/105 / 97,701 (was 103/97,676; P4-1 filter 2/2 / 25; live
re-run); full ctest 20/20, 0 failed, 377.67 s (l4_intra 265.73 s). Guards:
GATE 920,805 B / 442 lines diff 0; `expected_p4hdr` 12 rows diff 0 on
regeneration; 21 `.obu` + 10 `.raw` sha256 identical (F2 323 B sha
`5D47245B...D013EE`); `expected_rdo` / `expected_p2search` / `expected_p3rd`
untouched (no file edits; `composition.c` additions are additive functions
only).

Deviations / limits (also named in `stream_writer.h` and the design doc
section 8): 8-bit MAIN, single tile, shown KEY/INTER frames only; no
segmentation / delta-q / qmatrix / CDEF / restoration / film grain; loop
filter zeros; `TX_MODE_LARGEST`; `reduced_tx_set = 1`; `primary_ref_frame`
NONE; `refresh_frame_context` DISABLED; error_resilient 0; order hints off.
`levelMajor`/`levelMinor` are carried as given (2.0 in every new cell; > 3.3
adds the tier bit via l7); level derivation is P4-2, 10/12-bit P4-10,
lossless encode P4-9 (the q0 cell pins the 22/24-bit coded_lossless header
only). Mono carriers use the reference's mono-override convention
(`subsampling_x/y = 0/0`, `writeFilmGrainParams`' mono fact) and the spec
5.5.2 4-bit color section. Render-size != frame sets
`pcs->frame_resize_enabled = 1`, which by the reference
`write_uncompressed_header_obu` (`:3386`) also sets
`frame_size_override_flag = 1`. Superres scales width only, clamps the
downscaled width to min(16, w), derives coded `mi_cols`/`mi_rows` as
`2*((coded+7)>>3)`, and writes `use_superres` + `coded_denom` for
denominators 9..16 and `use_superres=0` for `enable_superres=1` with
denominator 8. `validateStream` rejects a single tile needing > 1 tile (max
dim > 4096 px or max-tile area exceeded); `tileColsLog2`/`tileRowsLog2` are
reserved and refused (P4-4). `FrameConfig.gmWmmat` is consumed only for
non-identity `wmtype` (IDENTITY refs use the default-warp values).

Handoff: P4-2 wires `StreamConfig.levelMajor/levelMinor` -> `HdrSeqHeader`
level fields in `buildSeqHeader` (already wired; a 1280x720 SPS needs no
P4-1 change: fwb 11 / fhb 10, single tile, 20x12 SBs <= max tile area); P4-3
feeds per-frame SB tile bytes into `assembleFrameObu`/`assembleStream`; P4-4
extends `validateStream`, `buildFramePcs` (`setTileInfo` already computes
the grid from log2 cols/rows), `assembleFrameObu` (per-tile size prefixes)
and the `svtd_p4` tile walk; P4-6 uses `assembleStream`'s N-frame layout
(TD + SPS + frame 0, TD + frame i; `stillPicture == (frameCount == 1)`
enforced); P4-8 emits through this surface. No P4-1 change is needed for
P4-2/P4-3 beyond the level fields and tile-buffer plumbing.

### P4-8 Av1GpuEnc C ABI + av1_gpu_cli (`58afb59`, 2026-12-18 04:36:43 -0500)

Scope: `src/l20_api` (the C ABI + session over the existing 64x64 keyframe
walk) and `tools/cli` (y4m reader port, IVF writer port, `av1_gpu_cli`, new
ctest target `cli` = #21). Existing 21 artifacts, goldens and targets
untouched; root `CMakeLists.txt` +2 lines (`add_subdirectory(src/l20_api)` /
`add_subdirectory(tools/cli)` at `:42-43`).

- `src/l20_api/include/cusv1/av1_gpu_enc.h` (116 lines / 98 non-blank / 5,001
  B): `Av1GpuCfg` (`:48`), opaque `Av1GpuEnc` (`:60`), `Av1GpuPacket` (`:62`),
  `av1_gpu_enc_create` (`:72`), `av1_gpu_enc_send_frame` (`:81`),
  `av1_gpu_enc_receive_packet` (`:89`), `av1_gpu_enc_recon` (`:96`; additive,
  `--recon`), `av1_gpu_enc_destroy` (`:100`), `av1_gpu_enc_version` (`:103`),
  `av1_gpu_enc_last_error` (`:107`), `av1_gpu_enc_last_create_error` (`:110`);
  version `0.4.0` (`:30-33`); return codes `OK 0`, `AGAIN 1`, `ERR_INVALID
  -1`, `ERR_STATE -2`, `ERR_NOMEM -3`, `ERR_UNSUPPORTED -4`, `EOF -5`
  (`:36-42`); `chroma` 420/mono (`:45-46`) and `bit_depth` are additive
  tail fields of the FFmpeg target's `Av1GpuCfg`; P4-8 additive extensions
  over the `docs/ffmpeg_integration.md:55-62` sketch are named.
- `src/l20_api/av1_gpu_enc.cpp` (311 lines / 289 non-blank / 11,978 B) +
  `CMakeLists.txt` (8 nb): single-frame session. 4:2:0:
  `runKeyframe420` (`:58`) -> `pipeline::encodeFrameChromaQ` (CS4 chroma
  walk, lumaB = 64, any qindex 1..255) -> tile -> `bitstream::assembleStream`
  (TD + SPS(still_picture=1) + OBU_FRAME). Mono: `runKeyframeMono` (`:118`)
  -> `pipeline::encodeFrameAuto64x64Q` (FS5b mono walk) -> D1 mono SPS +
  header through the same generic writer (the P4-1 `StreamConfig` mono
  surface). `create` (`:170`) validates loudly: 64x64 only (`:176-179`),
  8-bit (`:180-183`), chroma 420/mono (`:184-187`), qp 1..255 with qp 0
  refused (`:188-195`), bitrate/crf (`:196-199`), preset (`:200-203`),
  gop_size 0/1 (`:204-207`); `send_frame` (`:224`) encodes synchronously and
  keeps the tapped recon for `--recon`; `receive_packet` (`:277`) returns
  OK once, `AGAIN` before a frame, `EOF` after the packet; a second
  `send_frame` returns `ERR_STATE`; `recon` at `:288`; `destroy` at `:309`.
- `tools/cli/y4m_reader.{h,cpp}` (72 lines / 61 nb / 2,201 B; 206 / 193 nb /
  9,019 B): port of `Source/App/app_input_y4m.c` (255 nb + .h 19 nb):
  W/H/F/I/A/C/X header parse, 8-bit 4:2:0 variants (`420`, `420jpeg`,
  `420mpeg2`, `420paldv`) + `mono`, FRAME markers, multi-frame read. Named
  deviations in `y4m_reader.h`: interlace (`I t/b/?`) rejected, unknown tags
  rejected (`X` accepted and ignored), bit depth > 8 and 411/422/444
  rejected loudly, mono added, truncation / bad FRAME marker / trailing
  garbage rejected.
- `tools/cli/ivf_writer.{h,cpp}` (34 lines / 27 nb / 1,597 B; 82 / 72 nb /
  3,489 B): port of `Source/App/app_output_ivf.c` (50 nb + .h 17 nb): 32-byte
  DKIF/AV01 stream header (`ivfStreamHeader` `:31`: version 0, header size
  32, fourcc `0x31305641` = 'AV01', le16 width/height, le32 rate/scale,
  le32 frame count, unused 0) and 12-byte frame headers (`ivfFrameHeader`
  `:49`: le32 byte count + le64 timestamp = the reference's `ivf_count`).
  The count is patched at close (`writeIvfFile` `:56`; 7-frame test header
  vs 2-frame patch pinned by the test).
- `tools/cli/cli_main.cpp` (290 lines / 272 nb / 10,675 B) + `cli.h` (8 / 7
  nb / 263 B) + `main.cpp` (3 / 2 nb / 87 B) + `CMakeLists.txt` (15 / 13 nb
  / 826 B): `-i in.y4m -o out.obu|out.ivf [--qp N] [--recon out.raw]
  [--bench] [--version]`; container by extension (reference
  `app_config.c:422-423`); exit codes 0 ok / 2 usage / 3 input / 4 encode /
  5 write (`tools/cli/cli_main.cpp:35-39`); `--recon` raw video (Y U V for 4:2:0, Y
  for mono; `:248-254`); `--bench` prints one measured encode line
  (`:280-286`, no perf claim); `--version` prints `av1_gpu_cli 0.4.0` + the
  ABI line (`:101-105`).
- `tools/cli/tests/test_cli.cpp` (681 lines / 649 nb / 30,028 B) +
  `test_harness.cpp` (6 / 5 nb / 121 B): 8 cases / 1,916 assertions (7
  `TEST_CASE`s + the runner-boot case): `P4-8: y4m header parse grid`
  (`:140`; 9 good + 23 bad), `P4-8: y4m frame reader: frames, mono,
  truncation, garbage` (`:209`), `P4-8: IVF header bytes (32+12, le fields,
  DKIF/AV01)` (`:290`), `P4-8: Av1GpuEnc C ABI
  create/send/receive/recon/destroy` (`:361`), `P4-8: CLI 64x64 4:2:0 q100
  keyframe == structural_keyframe_color32.obu` (`:519`), `P4-8: CLI 64x64
  mono q100 keyframe == structural_keyframe_d64.obu` (`:582`), `P4-8: CLI
  bad-input error codes` (`:605`).

RED / failures observed while landing:

| # | RED state | resolution |
| --- | --- | --- |
| 1 | first `av1_api` compile: C2143/C2059 syntax errors at `src/l7_entropy/inter_symbols.h:48-49` (`SWITCHABLE = SWITCHABLE_FILTERS + 1`): `pipeline.h` pulls `l16_rdo/rate_est.h` and its `SWITCHABLE_FILTERS` macro first | production TU includes `stream_writer.h` (`header_symbols.h` -> `inter_symbols.h`) before `pipeline.h` (the `inter_rate_bridge.h:13-16` precedent); not a test-side include tweak |
| 2 | mutation `ivf_writer.cpp` fourcc `0x31305641` -> `0x31305642`: `IVF header bytes` fails `CHECK_EQ((int)hdr[i], (int)wantHdr[i])` at the fourcc bytes and the file-bytes check (2 failures of 115 assertions in the filtered pair) | mutation killed; reverted |
| 3 | mutation `runKeyframeMono` `StreamConfig.monochrome` 1 -> 0: `CLI 64x64 mono q100 keyframe == structural_keyframe_d64.obu` fails `REQUIRE(got.size() == artifact.size())` | mutation killed; reverted |
| 4 | first green run exposed one test-side bug: the IVF file check compared all 32 header bytes against the 7-frame header while `writeIvfFile` correctly patches the count to 2 | test compares bytes 0..23 + 28..31 and pins 24..27 = 2 |

Gates (measured):

| gate | measured result |
| --- | --- |
| CLI 64x64 4:2:0 q100 `.obu` | 165 B byte-identical to `structural_keyframe_color32.obu` (`tools/cli/tests/test_cli.cpp:519`); C ABI path with non-tight strides (68/36/36) yields the same packet, `pts` 7 pass-through, second `send_frame` = `ERR_STATE`, second receive = `EOF` (`:361`) |
| `--recon` (4:2:0) | 6,144 B == the first 6,144 B of committed `inter_search64_ifs_recon.raw`, diff 0/6,144 |
| CLI 64x64 mono q100 `.obu` | 440 B byte-identical to `structural_keyframe_d64.obu` (`:582`); mono `--recon` 4,096 B (Y only) |
| `.ivf` | 209 B = 32-byte DKIF/AV01 (64x64, rate 30, scale 1, count 1) + 12-byte frame header (165 le32 + timestamp 0) + 165-byte TU; unit test pins every le field and the count patch |
| ffmpeg 8.0.1-full_build (libdav1d default + `-c:v libaom-av1`) | `.obu` 420, `.ivf`, mono `.obu`: `-f null -` exit 0; raw decodes exit 0: both decoders 6,144 B, diff 0/6,144 vs `--recon` (420); mono gray 4,096 B, diff 0/4,096; `ffprobe -count_frames` `nb_read_frames=1`; `aomdec` absent -> SKIP |
| `--bench` / `--version` | `bench: frames=1 bytes=165 encode_ms=0.995 fps=1004.6` (one measured run, no claim); `av1_gpu_cli 0.4.0` + ABI line |
| bad-input exit codes | 2 usage, 3 input (missing / non-y4m / truncated / 10-bit / header-only), 4 encode (`--qp 0`, 128x128, 2-frame), 5 write (missing output dir) |
| Lead independent smoke (2026-12-18, `build/cli_smoke`) | custom 64x64 4:2:0 y4m -> `out.obu` 327 B, `out.ivf` 371 B = 32 + 12 + 327, `rec.raw` 6,144 B; ffmpeg 8.0.1 default libdav1d and `-c:v libaom-av1` exit 0, 6,144 B, decoded == recon 0 differing; this docs pass re-hashed the artifacts: the three decoded raws are 6,144 B each and byte-equal to `rec.raw`, and `ivf[44..370]` is byte-equal to `out.obu` |

Guards: GATE 920,805 B / 442 lines diff 0; `expected_p4hdr` 12 rows diff 0;
21 `.obu` + 10 `.raw` sha256 identical; `expected_rdo` / `expected_p2search`
/ `expected_p3rd` untouched; full ctest 21/21, 0 failed, 379.94 s (l4_intra
267.76 s, l5_motion 22.61 s, pipeline ~73 s, `cli` 0.05 s = 8 cases / 1,916
assertions; live re-run at this docs pass: 8/8 / 1,916).

Deviations / limits: P4-8 encodes 64x64 only - the existing keyframe walks
(`encodeFrameChromaQ` lumaB=64 for 4:2:0; `encodeFrameAuto64x64Q` for mono);
other geometries are refused with encode error 4 (generic recursive walk is
P4-3), multi-frame with error 4 (P4-6). Single-frame all-intra path only: no
inter, no tiles, no RC, no filters. The briefed "64x64 q100 keyframe from the
CLI equals `structural_keyframe.obu`" cannot hold as written:
`structural_keyframe.obu` is the 32x32 mono D1 artifact (66 B; SPS max_frame
32x32, parsed by the P4-1 oracle), so the committed 64x64 q100 artifacts
`structural_keyframe_color32.obu` (4:2:0, 165 B) / `structural_keyframe_d64.obu`
(mono, 440 B) are the gate (byte-identical). qindex 1..255 is accepted by
the session; only q100 is decode-gated this round; `qp 0` lossless is refused
(P4-9); bitrate/crf/preset/gop > 1 refused (P4-12 / P4-6); bit_depth must be
8 (P4-10); chroma 420 or mono only. C ABI additive extensions named above;
host planes only (no CUDA/hwcontext yet); one frame per session; `send_frame`
encodes synchronously (errors at send time). `.obu` is the raw concatenation
of emitted temporal units; `.ivf` frames carry the complete TU; IVF
timestamps are the frame index (`ivf_count`), not the pts. Test scratch is
under `build/cli_test_tmp` because on this host a sandboxed test process was
denied writes under `%TEMP%` (`create_directories` ec=5); named as an
environment fact, not product behavior.

Handoff: P4-2 adds a level field/hook to `Av1GpuCfg` (the session currently
uses StreamConfig's default level 2.0); P4-3 swaps the 64x64 keyframe walks
behind the same session and removes the 64x64 refusal in `create`; P4-6 adds
the frame loop/multi-frame receive and `gop_size`/`preset` handling; P4-11
drives `av1_gpu_cli` + `--recon`; P4-12 wires crf/bitrate onto `qp` + l15_rc.

### P4-11 decode conformance matrix harness (`4ccbca6`, 2026-12-18 04:48:18 -0500)

Scope: two new tools + the generated matrix; no `src/`, test, CMake, golden
or artifact change (tools/docs only, 4 files +690 lines: `verify_stream.ps1`
+196, `conformance_matrix.ps1` +332, `docs/conformance_matrix_2026-12-18.md`
+59, design doc +103).

- `tools/verify_stream.ps1` (196 lines / 190 non-blank / 9,222 B): generic
  decode + content verification, generalizing `tools/verify_decode4.ps1`
  (which hardcodes the 21 artifact paths/modes). Parameters
  (`tools/verify_stream.ps1:18-32`): `-Stream -Width -Height -Frames -BitDepth
  -Chroma 420|mono -ReconRaw -ExpectLosslessSource -Grain -Decoders
  libdav1d,libaom -Cell -RowOut -ScratchDir`. Decodes with ffmpeg
  (`-c:v libaom-av1` for libaom, `-c:v av1` for `av1`, default libdav1d),
  checks decoded raw size = frames x plane bytes, and diffs every
  frame/plane against the recon raw (`--recon`) or, for lossless cells, the
  y4m source; raw layouts: 4:2:0 = Y U V; mono = Y; 8-bit and 10/12-bit LE
  (`yuv420p10le`/`gray10le` etc.) at `:48-65`; prints
  `PASS/FAIL ... diffs=[F0.Y:0 ...]`. Exit codes (`:16-17`, `:42-45`,
  `:127-196`): 0 PASS, 1 usage/unknown decoder, 2 ffmpeg missing (SKIP),
  3 decode failed / no raw, 5 byte-count or recon-length mismatch, 6
  content mismatch. Comma lists are split at `:35-37` (`pwsh -File` passes
  `-Decoders libdav1d,libaom` as one literal string).
- `tools/conformance_matrix.ps1` (332 lines / 319 non-blank / 19,678 B):
  generates `docs/conformance_matrix_2026-12-18.md` (59 lines / 9,607 B,
  LF, ASCII, sha256
  `2FA91435920B127D4B8D5E56B2D4F5C81BFA1FE4B28D5D1D01F0CD963355ECDE`).
  Section A: the 21 committed artifacts (9 keyframes + 12 inter): libdav1d
  content-1:1 through `verify_decode4.ps1` (exit 0 + `CONTENT 1:1`
  checks), libaom-av1 null-decode exit 0, aomdec `--summary` when present
  else SKIP recorded in the header and every row (`:293-300`). Section B:
  P4-8 CLI cells (64x64 4:2:0 q100 `.obu` and `.ivf`, 64x64 mono `.obu`;
  artifact-identity checks vs the committed goldens; `.ivf` = 32+12+TU
  bytes), a synthetic IVF wrapper around `structural_keyframe_color32.obu`
  (independent of the CLI), and the committed multi-frame artifacts F1/F2
  against their committed recon raws - each through `verify_stream` with
  libdav1d + libaom-av1. Section C: known-bad self-tests that must fail
  (truncated stream, wrong recon raw, non-AV1 input). Exit: 0 every row
  PASS and self-test PASS; 1 any FAIL or CLI missing; 2 ffmpeg missing;
  3 CLI executable missing (Section B SKIP rows, Section A still runs);
  scratch under `build/verify_tmp/matrix`; `-OutFile`, `-NoWrite`,
  `-ScratchDir` overrides.

Measured (2026-12-18, commit-message and Lead-verified): `matrix: PASS 30
FAIL 0 SKIP 0`, exit 0 (Section A 21, Section B 6, Section C 3).

| section | rows | measured |
| --- | --- | --- |
| A: committed artifacts | A-01..A-28 | 28/28 `verify_decode4` exit 0 (mono keyframes 1 `CONTENT 1:1` line each: A-01 66 B, A-02 33 B, A-03 30 B, A-04 43 B, A-05 440 B; color 4 lines: A-06 214 B, A-07 161 B, A-08 136 B, A-09 165 B; inter 7 lines for 2-frame / 10 for 3-frame: A-10 198 B, A-11 167 B, A-12 201 B, A-13 236 B (the P4-11 measurement; re-baselined to 209 B at P4-3b `03c417d`, see the P4-3b ledger), A-14 218 B, A-15 219 B (A-12/A-14/A-15 re-baselined at P4-3b `63f6f4f` to 194 / 211 / 212 B, see the slice 4 ledger), A-16 272 B, A-17 301 B, A-18 1,630 B, A-19 1,724 B, A-20 234 B, A-21 323 B (the P4-11 measurements; A-16..A-21 are re-baselined at P4-3b `68a919d` to 225 / 261 / 962 / 1,165 / 209 / 307 B - see the slice 3 ledger), A-22 `structural_f0_4frame.obu` 658 B 4 frames at P4-6 F0 `8e85786` (`-F0AllIntra 64`, 12/12 planes CONTENT 1:1; see the P4-6 F0 ledger), A-23 `structural_f1_4frame.obu` 267 B 4 frames at P4-6 F1 `4c8d63b` (`-F1LowDelay 64`, 13 CONTENT 1:1 checks; see the P4-6 F1 ledger), A-24 `structural_keyframe_128x128_tiles2.obu` 4,278 B 1 frame (`-Tiles2 64`, 3 CONTENT 1:1 checks) and A-25 `structural_keyframe_256x128_tiles4.obu` 8,643 B 1 frame (`-Tiles4 64`, 3 CONTENT 1:1 checks) at P4-4 `5649b5a` (see the P4-4 ledger), A-26 `structural_keyframe_lossless_64.obu` 601 B 1 frame (`-Lossless64 64`, 4 CONTENT 1:1 checks: 3 planes + group), A-27 `structural_keyframe_lossless_128.obu` 9,884 B 1 frame (`-Lossless128 128`, 4 CONTENT 1:1 checks) and A-28 `structural_f0_lossless_2frame.obu` 3,134 B 2 frames (`-LosslessF0 64`, 7 CONTENT 1:1 checks: 6 planes + group) at P4-9 `7f88cd6`/fixup `e0c4edc` (see the P4-9 ledger)); 28/28 libaom null-decode exit 0 (A-22: libaom-av1 content decode 24,576 B 0 differing; A-23: 24,576 B 0 differing; A-24/A-25: 24,576 / 49,152 B 0 differing; A-26/A-27/A-28: 6,144 / 24,576 / 12,288 B 0 differing); aomdec absent -> SKIP on all rows and in the header |
| B: CLI + synthetic IVF + F1/F2 | B-01..B-30 (P4-6 F0 adds B-04/B-05, old B-04..B-15 -> B-06..B-17; P4-6 F1 adds B-06/B-07, old B-06..B-17 -> B-08..B-19; P4-4 appends B-20..B-24, B-01..B-19 unchanged; P4-9 appends B-25..B-30, B-01..B-24 unchanged) | B-01 `.obu` 165 B artifact-identical to `structural_keyframe_color32.obu`; B-02 `.ivf` 209 B = 32+12+TU; B-03 mono `.obu` 440 B artifact-identical to `structural_keyframe_d64.obu`; B-04 `cli_f0_4frame_obu` 658 B 4 frames artifact-identical to `structural_f0_4frame.obu` and B-05 `cli_f0_4frame_ivf` 738 B = 32 + 4x12 + 658 frameCount 4 at P4-6 F0 `8e85786`; B-06 `cli_f1_4frame_obu` (artifact-identical to `structural_f1_4frame.obu`, 267 B) and B-07 `cli_f1_4frame_ivf` (347 B = 32 + 4x12 + 267) at P4-6 F1 `4c8d63b` (--gop 4); B-08 synthetic IVF 209 B; B-09 F1 234 B (209 B at P4-3b `68a919d`) / B-10 F2 323 B (307 B at `68a919d`); later rows B-11..B-19 grid/176x144/1280x720; B-20 `cli_tiles2_128x128_obu` (4,278 B artifact-identical to `structural_keyframe_128x128_tiles2.obu`) / B-21 `cli_tiles4_256x128_obu` (8,643 B artifact-identical to `structural_keyframe_256x128_tiles4.obu`) / B-22 `cli_tiles2_128x128_ivf` (4,322 B = 32+12+4,278) / B-23 `artifact_tiles2_128x128` / B-24 `artifact_tiles4_256x128` at P4-4 `5649b5a` (`--tiles 2x1` / `2x2`), B-25 `cli_lossless_64_obu` (601 B artifact-identical to `structural_keyframe_lossless_64.obu`; `--lossless`; recon == committed raw), B-26 `cli_lossless_128_obu` (9,884 B artifact-identical to `structural_keyframe_lossless_128.obu`; `--qp 0`), B-27 `artifact_lossless_64` (601 B), B-28 `artifact_lossless_128` (9,884 B), B-29 `cli_f0_lossless_2frame_obu` (3,134 B artifact-identical to `structural_f0_lossless_2frame.obu`; `--lossless` F0 2-frame, 2 frames; IVF wrapping also exercised in test_cli), B-30 `artifact_f0_lossless_2frame` (3,134 B 2 frames) at P4-9 `7f88cd6`/fixup `e0c4edc`; full matrix doc 94 lines / 26,993 B sha `DB6C42E4...` at `e0c4edc`, PASS 61 FAIL 0 SKIP 0, A 28 / B 30 / ST 3): libdav1d + libaom decoded per frame/plane diffs 0 (6,144 B 420 / 4,096 B mono / 12,288 B 2-frame / 24,576 B 4-frame F0 and F1 / 24,576 B 128x128 tiles2 / 49,152 B 256x128 tiles4 / lossless 6,144 B 64, 24,576 B 128, 12,288 B F0 2-frame) |
| C: known-bad self-tests | ST-01..ST-03 | ST-01 truncated stream (first 100 B of `cs4_420.obu`) -> exit 3; ST-02 wrong recon raw (byte 0 flipped) -> exit 6; ST-03 non-AV1 input (`cs4_420.y4m` passed as `-Stream`) -> exit 6; all three expected nonzero and PASS |

RED / harness defects caught before landing:

1. First matrix run: `matrix: PASS 23 FAIL 7` (exit 1). Six Section B rows
   printed `FAIL: unknown decoder libdav1d,libaom`: `pwsh -File` passes
   `-Decoders libdav1d,libaom` as ONE literal string, so `[string[]]` got a
   single element; `verify_stream` now splits comma lists (and still accepts
   separate elements).
2. The first ST-03 was "IVF frame byte count +7" and `verify_stream`
   returned exit 0: ffmpeg ignored the over-declared count and decoded the
   payload correctly, so that known-bad was not discriminating. Replaced by
   a non-AV1 input (deterministic nonzero); ST-01 (truncation, exit 3) /
   ST-02 (wrong recon, exit 6) pin decode-failure and content-mismatch
   discrimination.
3. `verify_stream` smoke before the matrix: F1 artifact (2 frames) vs
   committed IFS raw -> libdav1d and libaom both `decoded=12288
   ref=recon-raw diffs=[F0.Y:0 F0.U:0 F0.V:0 F1.Y:0 F1.U:0 F1.V:0]`.

After fixes: `PASS 30 FAIL 0 SKIP 0`, exit 0; full ctest 21/21 @ 379.86 s
(l4_intra 268.26 s, l5_motion 22.63 s, `cli` 0.05 s) on the unchanged build.

Guards: no build-input change; GATE 920,805 B / 442 lines diff 0; 21 `.obu` +
10 `.raw` sha256 identical; `expected_p4hdr` 12 rows diff 0; `expected_rdo`
/ `expected_p2search` / `expected_p3rd` untouched.

Deviations / limits: libdav1d content-1:1 for the 21 committed artifacts is
delegated to `tools/verify_decode4.ps1` (the authoritative per-mode expected
content table); `verify_stream.ps1` does the byte-level per-frame/per-plane
diff for streams with a committed or `--recon` raw (Section B). `-Grain` is
accepted for future film-grain cells but no row uses it (no grain artifact
exists yet). `-ExpectLosslessSource` is implemented (y4m header + frame
parse, decoded == source per frame) and is first exercised by P4-9; no
lossless stream exists at P4-11. The matrix is a self-test/evidence
generator, not a ctest target (needs ffmpeg + a built CLI, ~30 s); the ctest
list is 21 targets. `docs/conformance_matrix_2026-12-18.md` is generated;
re-run `pwsh tools/conformance_matrix.ps1` to regenerate it; the per-row
`aomdec: SKIP (absent)` cells are machine-generated from PATH. A matrix row
whose only `aomdec` check SKIPs is still PASS (SKIP is recorded in the
checks column; the summary's SKIP counter counts row verdicts, so it reads 0
with aomdec absent). Note: the script's Section C source comments label the
  three cells `C-01`/`C-02`/`C-03` (`tools/conformance_matrix.ps1:255`, `:267`,
`:278`) while the emitted rows are `ST-01`/`ST-02`/`ST-03` (`:265`, `:276`,
`:285`); the matrix doc and the `ST-*` names are authoritative.

Handoff: extend `conformance_matrix.ps1` with cells as P4-3/P4-4/P4-6/P4-9/
P4-10/P4-12 land: run `av1_gpu_cli` with `--recon`, then `verify_stream.ps1`
with `-ReconRaw` (and `-ExpectLosslessSource` for lossless cells);
multi-frame cells pass `-Frames N`; mono cells pass `-Chroma mono`; bit
depths 10/12 pass `-BitDepth 10|12`. Section A rows stay reusable unchanged
as the artifact regression matrix: new artifacts are additive rows; the
existing 21 rows must stay PASS with unchanged artifact bytes.

### P4-2 level derivation (`b13fa88`, 2026-12-18 05:11:30 -0500)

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
+1,348/-33 lines; non-test src added 302 nb (l7 181 = cpp 142 + h 39; l8 31
= cpp 20 + h 11; l20 50 = cpp 42 + h 8; cli 40).

Files (LF lines / non-blank / bytes at `4d79008`; the full P4-2 file table is
in `docs/provenance.md`):

| file | lines / nb / bytes | P4-2 change | role |
| --- | --- | --- | --- |
| `src/l7_entropy/header_symbols.h` | 595 / 554 / 28,901 | +40/-2 lines (+39 nb / -2 nb) | `HdrBitstreamLevel` `:572`, `HdrLevelScs` `:576`, `HD_MAX_NUM_OPERATING_POINTS 32` `:571`, `doesLevelMatch` `:591`, `setBitstreamLevelTier` `:594`; `HdrSeqHeader.level_major`/`level_minor`/`seq_tier` `:151-155` already existed |
| `src/l7_entropy/header_symbols.cpp` | 1,561 / 1,477 / 68,077 | +145/-3 lines (+142 nb / -3 nb) | `doesLevelMatch` `:1358`; `setBitstreamLevelTier` `:1373` (explicit override `:1380-1382`, ordered chain `:1383-1491`, 32-operating-point loop `:1492-1495`); the writer emits level/tier `:1512`, `:1521-1523` |
| `src/l8_bitstream/stream_writer.h` | 150 / 137 / 7,882 | +11/-6 lines (+11 nb / -6 nb) | `frameRate` `:65`, `level` `:66` (input encoding comment `:59-64`); `StreamConfig` `:40` |
| `src/l8_bitstream/stream_writer.cpp` | 366 / 347 / 16,697 | +20/-5 lines (+20 nb / -5 nb) | `validateStream` level gate `:64-69`, fps gate `:69`; `buildSeqHeader` calls `setBitstreamLevelTier` and fills `level_major`/`level_minor`/`seq_tier` `:169-180` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 132 / 114 / 6,092 | +15/-7 lines (+15 nb / -7 nb) | P4-2 additive tail fields `level`, `max_width`, `max_height` `:66-73` (ABI string stays `0.4.0`) |
| `src/l20_api/av1_gpu_enc.cpp` | 476 / 451 / 20,281 | +138/-11 lines (+135 nb / -11 nb) | level refusal `:334-345`, max-dims refusals `:346-367`, `sc.level`/`maxWidth`/`maxHeight` plumbing `:132-137`, `:180-185`, `:245-250` |
| `tools/cli/cli_main.cpp` | 336 / 316 / 12,747 | +42/-1 lines (+40 nb / -1 nb) | `parseLevel` `:65`, `parseMaxDims` `:76`, usage `:90-98`, `--level`/`--sps-max` parse `:168-177`, cfg `:236-238` |
| `src/l7_entropy/tests/test_p4_2_level.cpp` | 141 / 132 / 5,589 | new | 3 cases / 539 assertions: oracle replay `:52`, `doesLevelMatch` boundary grid `:94`, explicit override `:115` |
| `src/l8_bitstream/tests/test_p4_2_level.cpp` | 176 / 167 / 5,415 | new | 2 cases / 47 assertions (live; the P4-2 message's "51" is the net l8 delta incl. +4 from the 13th P4-1 cell): `buildSeqHeader` derivation `:43`, refusals `:136` |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,000 / 975 / 41,905 | +18/-5 lines (+18 nb / -5 nb) | 13th cell `kf_sps720p_64x64_q100` `:506`; parsed level re-fed explicitly `:171`; zero-invention oracle `:771`; new-cell replay `:899` |
| `tools/cli/tests/test_cli.cpp` | 908 / 869 / 40,921 | +86/-0 lines (+81 nb) | P4-2 case `:649` (CLI artifact + ABI identical; auto 3.1 differs); `--level`/`--sps-max` bad-input refusals `:816-832` |
| `tools/golden_gen/p4lvl_shims.h` | 49 / 42 / 1,734 | new | G-P4LVL minimal carriers (`BitstreamLevel`, `SvtdP4LvlSeqHeader`, `SequenceControlSet`) |
| `tools/golden_gen/extract_p4lvl.ps1` | 77 / 67 / 3,479 | new | verbatim extractor for `does_level_match` + `set_bitstream_level_tier` into `svt_p4lvl_gen.c` |
| `tools/golden_gen/svt_p4lvl_gen.c` | 148 / 144 / 6,706 | new | generated verbatim extracts (provenance comments `:12`, `:23`) |
| `tools/golden_gen/main_p4lvl.c` | 116 / 112 / 5,323 | new | G-P4LVL single TU: 52-row table `:30-85`, row emit `:87-115` |
| `tools/golden_gen/expected_p4lvl.txt` | 52 / 52 / 2,462 | new | 52 rows; sha256 `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15` |
| `tools/golden_gen/expected_p4hdr.txt` | 13 / 13 / 1,261 | +1 row (+106 B) | 13th row `kf_sps720p_64x64_q100` appended; first 12 rows byte-identical |
| `tools/golden_gen/composition.c` | 8,647 / 8,271 / 452,053 | +13/-1 lines (+13 nb / -1 nb) | `SvtdP4Cell.seq_level_idx`/`seq_tier` `:8400-8403`; 5-bit level + tier write `:8428-8431`; 13th cell `:8622-8625` |
| `tools/golden_gen/CMakeLists.txt` | 135 / 121 / 7,186 | +7 lines (+6 nb) | `golden_p4lvl` target `:33-38` |
| `src/l8_bitstream/tests/goldens/structural_keyframe_sps720p.obu` | - | new 169 B | sha256 `B8B6FA94E3E97E383044BDC21B8D03BDC30CDB3123E8FB4EEF5A4FD5B44946F8` |
| `tools/conformance_matrix.ps1` | 379 / 362 / 22,965 | +30/-3 lines (+28 nb / -3 nb) | B-07/B-08 cells `:258-282`, `Cli-Check` generalized to `Cli-CheckWH` `:62`/`:65` |
| `docs/conformance_matrix_2026-12-18.md` | 66 / 56 / 12,955 | +3/-1 lines (+3 nb / -1 nb) | regenerated; sha256 `A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,334 / 1,212 / 116,766 at `b13fa88` | +118 lines (+111 nb) | P4-2 execution notes |

`golden_p4lvl` row layout: `<id> <maxW> <maxH> <fps> <explicitLevel> <major>
<minor> <tier> <op>`; `explicitLevel` is the reference `static_config.level`
encoding (0 = derive, 20..63 = major*10+minor); `tier` = `operating_point[0].
seq_tier`; `op` = number of the 32 operating points that received the
identical `{level, tier}` (32; the emitter prints a negative count if the 32
ever disagree). All 52 rows:

| # | id | WxH | fps | explicit | -> level | tier | op |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | `auto_64x64_30` | 64x64 | 30 | 0 | 2.0 | 0 | 32 |
| 2 | `auto_512x288_30_edge_2_0` | 512x288 | 30 | 0 | 2.0 | 0 | 32 |
| 3 | `auto_512x288_30p001_over_fps_2_1` | 512x288 | 30.001 | 0 | 2.1 | 0 | 32 |
| 4 | `auto_512x289_30_over_pels_2_1` | 512x289 | 30 | 0 | 2.1 | 0 | 32 |
| 5 | `auto_513x288_30_over_pels_2_1` | 513x288 | 30 | 0 | 2.1 | 0 | 32 |
| 6 | `auto_704x396_30_2_1` | 704x396 | 30 | 0 | 2.1 | 0 | 32 |
| 7 | `auto_704x397_30_3_0` | 704x397 | 30 | 0 | 3.0 | 0 | 32 |
| 8 | `auto_1088x612_30_3_0` | 1088x612 | 30 | 0 | 3.0 | 0 | 32 |
| 9 | `auto_1088x613_30_3_1` | 1088x613 | 30 | 0 | 3.1 | 0 | 32 |
| 10 | `auto_1376x774_30_3_1` | 1376x774 | 30 | 0 | 3.1 | 0 | 32 |
| 11 | `auto_1377x774_30_4_0` | 1377x774 | 30 | 0 | 4.0 | 0 | 32 |
| 12 | `auto_1280x720_30_3_1` | 1280x720 | 30 | 0 | 3.1 | 0 | 32 |
| 13 | `auto_1280x720_60_4_0` | 1280x720 | 60 | 0 | 4.0 | 0 | 32 |
| 14 | `auto_1280x720_153_4_0` | 1280x720 | 153 | 0 | 4.0 | 0 | 32 |
| 15 | `auto_1280x720_154_5_0` | 1280x720 | 154 | 0 | 5.0 | 0 | 32 |
| 16 | `auto_1920x1080_30_4_0` | 1920x1080 | 30 | 0 | 4.0 | 0 | 32 |
| 17 | `auto_1920x1080_60_4_1` | 1920x1080 | 60 | 0 | 4.1 | 0 | 32 |
| 18 | `auto_1920x1080_68_4_1` | 1920x1080 | 68 | 0 | 4.1 | 0 | 32 |
| 19 | `auto_1920x1080_69_5_0` | 1920x1080 | 69 | 0 | 5.0 | 0 | 32 |
| 20 | `auto_2048x1152_30_4_0` | 2048x1152 | 30 | 0 | 4.0 | 0 | 32 |
| 21 | `auto_2049x1152_30_5_0` | 2049x1152 | 30 | 0 | 5.0 | 0 | 32 |
| 22 | `auto_2048x1153_30_5_0` | 2048x1153 | 30 | 0 | 5.0 | 0 | 32 |
| 23 | `auto_3072x768_30_4_0` | 3072x768 | 30 | 0 | 4.0 | 0 | 32 |
| 24 | `auto_6144x384_30_4_0_dim_mult_edge` | 6144x384 | 30 | 0 | 4.0 | 0 | 32 |
| 25 | `auto_6145x300_30_5_0_over_dim_mult` | 6145x300 | 30 | 0 | 5.0 | 0 | 32 |
| 26 | `auto_4096x2176_30_5_0` | 4096x2176 | 30 | 0 | 5.0 | 0 | 32 |
| 27 | `auto_4096x2176_60_5_1` | 4096x2176 | 60 | 0 | 5.1 | 0 | 32 |
| 28 | `auto_4096x2176_120_5_2` | 4096x2176 | 120 | 0 | 5.2 | 0 | 32 |
| 29 | `auto_4096x2177_30_6_0` | 4096x2177 | 30 | 0 | 6.0 | 0 | 32 |
| 30 | `auto_8192x1088_30_5_0_dim_mult_edge` | 8192x1088 | 30 | 0 | 5.0 | 0 | 32 |
| 31 | `auto_8193x1087_30_6_0_over_dim_mult` | 8193x1087 | 30 | 0 | 6.0 | 0 | 32 |
| 32 | `auto_8192x4352_30_6_0` | 8192x4352 | 30 | 0 | 6.0 | 0 | 32 |
| 33 | `auto_8192x4352_60_6_1` | 8192x4352 | 60 | 0 | 6.1 | 0 | 32 |
| 34 | `auto_8192x4352_120_6_2` | 8192x4352 | 120 | 0 | 6.2 | 0 | 32 |
| 35 | `auto_8192x4352_121_default_9_3` | 8192x4352 | 121 | 0 | 9.3 | 0 | 32 |
| 36 | `auto_64x64_1080_2_0` | 64x64 | 1080 | 0 | 2.0 | 0 | 32 |
| 37 | `auto_64x64_1081_2_1` | 64x64 | 1081 | 0 | 2.1 | 0 | 32 |
| 38 | `auto_6144x3456_30_6_0` | 6144x3456 | 30 | 0 | 6.0 | 0 | 32 |
| 39 | `auto_6150x3456_30_6_0` | 6150x3456 | 30 | 0 | 6.0 | 0 | 32 |
| 40 | `explicit_64x64_lvl20` | 64x64 | 30 | 20 | 2.0 | 0 | 32 |
| 41 | `explicit_1280x720_lvl20` | 1280x720 | 30 | 20 | 2.0 | 0 | 32 |
| 42 | `explicit_1280x720_lvl23` | 1280x720 | 30 | 23 | 2.3 | 0 | 32 |
| 43 | `explicit_1280x720_lvl30` | 1280x720 | 30 | 30 | 3.0 | 0 | 32 |
| 44 | `explicit_1280x720_lvl33` | 1280x720 | 30 | 33 | 3.3 | 0 | 32 |
| 45 | `explicit_1280x720_lvl40` | 1280x720 | 30 | 40 | 4.0 | 0 | 32 |
| 46 | `explicit_1280x720_lvl41` | 1280x720 | 30 | 41 | 4.1 | 0 | 32 |
| 47 | `explicit_1280x720_lvl43` | 1280x720 | 30 | 43 | 4.3 | 0 | 32 |
| 48 | `explicit_1280x720_lvl50` | 1280x720 | 30 | 50 | 5.0 | 0 | 32 |
| 49 | `explicit_1280x720_lvl53` | 1280x720 | 30 | 53 | 5.3 | 0 | 32 |
| 50 | `explicit_1280x720_lvl60` | 1280x720 | 30 | 60 | 6.0 | 0 | 32 |
| 51 | `explicit_1280x720_lvl62` | 1280x720 | 30 | 62 | 6.2 | 0 | 32 |
| 52 | `explicit_1280x720_lvl63` | 1280x720 | 30 | 63 | 6.3 | 0 | 32 |

Boundary rows (enumerated, not spot-checked): the chain entries are
512x288@30 dim4 -> 2.0, 704x396@30 dim4 -> 2.1, 1088x612@30 dim4 -> 3.0,
1376x774@30 dim4 -> 3.1, 2048x1152@30/60 dim3 -> 4.0/4.1, 4096x2176@30/60/
120 dim2 -> 5.0/5.1/5.2, 8192x4352@30/60/120 dim2 -> 6.0/6.1/6.2.
Luma-pel/dim edges: 512x288 -> 2.0 vs 512x289 and 513x288 -> 2.1; 704x396
-> 2.1 vs 704x397 -> 3.0; 1088x612 -> 3.0 vs 1088x613 -> 3.1; 1376x774 ->
3.1 vs 1377x774 -> 4.0; 2048x1152 -> 4.0 vs 2049x1152 / 2048x1153 -> 5.0;
4096x2176 -> 5.0 vs 4096x2177 -> 6.0. Display-rate edges: 30 vs 30.001 ->
2.0 vs 2.1; 64x64 1080 vs 1081 -> 2.0 vs 2.1; 1280x720 30 -> 3.1, 60 ->
4.0, 153 -> 4.1, 154 -> 5.0; 1920x1080 30 -> 4.0, 60 -> 4.1, 68 -> 4.1,
69 -> 5.0. Dim-multiplier edges: 6144x384@30 -> 4.0 vs 6145x300@30 -> 5.0
(4.0's 2048x1152 dim3 fails the 6145 width); 8192x1088@30 -> 5.0 vs
8193x1087@30 -> 6.0 (5.0's 4096x2176 dim2 fails the 8193 width); 6144x3456@30
and 6150x3456@30 -> 6.0 (8192/4352 covers both). Default: 8192x4352@121
matches nothing -> `{9, 3}` (seq_level_idx 31, tier 0). Explicit overrides:
20/23/30/33/40/41/43/50/53/60/62/63 -> 2.0/2.3/3.0/3.3/4.0/4.1/4.3/5.0/5.3/
6.0/6.2/6.3 (wins over dims/fps). The direct `doesLevelMatch` matcher is
also exercised at 16384x1 / 16385x1 (6.2 dim2, l7 test `:111-112`) and at
`{9, 3}` -> 31 (`:82-84`); seq_tier is always 0 because the reference
`set_bitstream_level_tier` hardcodes `operating_point[i].seq_tier = 0`.

`golden_p4hdr` 13th cell (append-only; 12 -> 13 rows, 1,155 -> 1,261 B,
sha256 `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
first 12 rows byte-identical): `kf_sps720p_64x64_q100 27 12 00 0a 0b 10 00 00
42 a6 7f d9 e6 0c 08 40 32 0a 12 0f c3 f6 c8 00 00 02 ab cd` - SPS OBU 12 B
(payload 10 B), total stream 27 B; SPS max dims 1280x720, `seq_level_idx` 8
(`seq_tier` bit 0), coded frame 64x64 with `frame_size_override_flag = 1`
(`svtd_p4` writes `seq_level_idx` `8` explicitly; the l8 generic writer
derives the same bits from `level = 40` or from 1280x720@60). `SvtdP4Cell`
gains `seq_level_idx`/`seq_tier`; the walk writes the 5-bit level and only
writes the tier bit when `((seq_level_idx >> 2) + 2) > 3`
(`composition.c:8428-8431`).

Artifact (additive; 1 new `.obu`, 0 new raws at P4-2):

| artifact | bytes | sha256 | SPS / frame | decode |
| --- | --- | --- | --- | --- |
| `structural_keyframe_sps720p.obu` | 169 | `B8B6FA94E3E97E383044BDC21B8D03BDC30CDB3123E8FB4EEF5A4FD5B44946F8` | SPS max 1280x720, `seq_level_idx` 8 = level 4.0, tier 0; coded frame 64x64 (`frame_size_override_flag = 1`; tile = the CS4 64x64 q100 keyframe) | `ffprobe`: `level=8`, `width=64`, `height=64`; ffmpeg 8.0.1 libdav1d + `-c:v libaom-av1` decode 6,144 B, F0.Y/U/V 0 differing vs the CS4 F0 recon (first 6,144 B of `inter_search64_ifs_recon.raw`); CLI `--sps-max 1280x720 --level 40 --recon` reproduces the artifact byte-for-byte; matrix B-07/B-08 |

Matrix (P4-2): B-07 CLI 1280x720-SPS / level-4.0 stream (`sps720p.obu`,
artifact-identical, ffprobe `level=8`, coded frame 64x64, libdav1d + libaom
0 differing) and B-08 committed artifact vs committed CS4 F0 recon ->
`PASS 32 FAIL 0 SKIP 0` (Section A 21, B 8 = B-01..B-08, C 3);
`docs/conformance_matrix_2026-12-18.md` regenerated at P4-2: 61 lines / 51
nb / 10,558 B, sha256
`EC6C3A13E34446CF7AB4D394F00EF72144F5C75CED8E2D0EEA330C3BBD8CF8B7` (was 59
lines / 9,607 B at `4ccbca6`; the final 66 lines / 12,955 B blob is the P4-3
update).

RED (measured before the slice landed; implementation diff stashed, tests
built against the pre-slice headers):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | l7 `test_p4_2_level.cpp(61): error C2039: 'HdrLevelScs': is not a member of 'entropy'` (+ C2065 `'HdrLevelScs'` undeclared identifier, C2146 syntax error) | `HdrBitstreamLevel`/`HdrLevelScs` + the port land in `header_symbols.{h,cpp}` |
| 2 | l8 `test_p4_1_header_config.cpp(173): error C2039: 'level': is not a member of 'bitstream::StreamConfig'`; `test_p4_2_level.cpp(36): error C2039: 'frameRate': is not a member of 'bitstream::StreamConfig'` | `StreamConfig.frameRate`/`level` land; derivation wired in `buildSeqHeader` |

Mutations (reverted after measuring):

| mutation | measured failure | verdict |
| --- | --- | --- |
| M1: `header_symbols.cpp` 4.1 entry fps `60.0` -> `59.0` | l7 P4-2 filter: 3 cases / 2 passed / 1 failed; 539 assertions / 535 passed / 4 failed (`auto_1280x720_153_4_0`: major 5 == 4, minor 0 == 1; `auto_1920x1080_68_4_1`: major 5 == 4) | killed |
| M2: `stream_writer.cpp` `level_minor = lscs.level[0].minor + 1` | l8 P4-2 filter: 2 cases / 0 passed / 2 failed; 47 assertions / 35 passed / 12 failed (`explicit 63`: minor 4 == 3; default 64x64: minor 1 == 0) | killed |

GREEN (measured): l7_entropy 108/108 cases / 98,240 assertions (was 105 /
97,701; +3 cases / +539); l8_bitstream 51/51 / 7,774 (was 49 / 7,723; +2 /
+51); cli 9/9 / 2,283 (was 8 / 1,916; +1 / +367); full ctest 21/21 passed,
0 failed, 386.87 s (l4_intra 272.27 s, l5_motion 22.79 s). GATE 920,805 B /
442 lines diff 0; `golden_p4hdr` 13 rows diff 0 (first 12 byte-identical);
`golden_p4lvl` 52 rows re-generated twice identical (this docs pass re-ran
`golden_p4lvl` live -> 2,462 B / 52 rows / same sha256 / diff 0);
`golden_rdo` / `golden_p2search` / `golden_p3rd` untouched; existing 21
`.obu` + 10 raws byte-identical. P4-2 non-test src added: 302 nb (l7 181, l8
31, l20 50, cli 40); test/tools added: l7 test 132, l8 test 167, test_p4_1
+18, test_cli +81, matrix +28, generator 417 (main_p4lvl 112 + p4lvl_shims
42 + extract 67 + svt_p4lvl_gen 144 + expected_p4lvl 52) + composition 13 +
expected_p4hdr +1 + CMake +6.

Deviations / limits:

- The 1280x720 artifact is an SPS-max 1280x720 stream with a 64x64 coded
  frame (`frame_size_override_flag = 1`); a full 1280x720 frame needs the
  generic frame walk (P4-3, and its < 32-px edge tail). Auto level for
  1280x720 @30 fps is 3.1 (1376x774@30 covers it); the level-4.0 artifact
  uses explicit `--level 40` (`static_config.level = 40`).
- `seq_tier` is always 0 (main tier): the reference
  `set_bitstream_level_tier` hardcodes `operating_point[i].seq_tier = 0`.
  The `{9, 3}` default (`seq_level_idx` 31) is reachable only through the
  pure derivation function / `golden_p4lvl` (the single-tile SPS surface
  refuses frames above 4096 px; 8192x4352 exceeds it).
- `StreamConfig.levelMajor`/`levelMinor` were replaced by `frameRate` +
  `level`; the P4-1 zero-invention oracle now feeds the parsed level back
  as explicit `major*10+minor` (all 21 artifacts stay byte-identical; the
  oracle still rejects a tier bit since no committed artifact has major >
  3).
- `Av1GpuCfg.level`/`max_width`/`max_height` are additive tail fields (ABI
  version string stays `0.4.0`); the layout is source-compatible, not
  binary-compatible with a pre-P4-2 caller. `max_width`/`max_height` above
  4096 or outside the single-tile area are refused at create (P4-4 owns
  tiles); `max_width`/`max_height` below width/height are refused.
- P4-4 tile config is still refused; P4-6 multi-frame/RPS and P4-12 rate
  control untouched; `level` is per session, not per frame; P4-10: level
  derivation is bit-depth independent.

Handoff: P4-3 reuses `--sps-max`/`--level` and `StreamConfig.frameRate`
(wired through `Av1GpuCfg.fps_*`, CLI takes the y4m `F` field), so `--level`
is optional. P4-4 owns tile inputs; P4-6 owns the frame loop; P4-12 wires
rate control.

### P4-3 generic keyframe SB-grid walk (`4d79008`, 2026-12-18 05:31:13 -0500)

Scope (coherent keyframe/multi-SB slice; the verbatim 671-nb
`write_modes_b`/`write_modes_sb` port is the named P4-3 tail): a generic
keyframe SB-grid walk in `src/l6_pipeline` over all-NONE 64x64 leaves on the
landed l7 writers (the composed keyframe arm), the trailing
`plane_mi_cols`/`plane_mi_rows` coefficient-context clamp in l7, the
`--recon`/ABI/CLI geometry surface, five additive multi-SB keyframe
artifacts with committed recon raws, and decoder verification on ffmpeg
8.0.1 libdav1d + libaom-av1. Existing 21 `.obu` + 10 raws stay
byte-identical; P4-2's artifact and both golden files are unchanged. Commit
stats: 23 files, +1,001/-39 lines; non-test src added 412 nb (l6 221 = cpp
198 + h 23; l7 32 = cpp 22 + h 10; l20 150 = cpp 135 + h 15; cli 9).

Files (LF lines / non-blank / bytes at `4d79008`; full table in
`docs/provenance.md`):

| file | lines / nb / bytes | P4-3 change | role |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.h` | 434 / 388 / 27,991 | +24 lines (+23 nb) | `encodeFrameKeyframeGridQ` declaration `:296` |
| `src/l6_pipeline/pipeline.cpp` | 3,492 / 3,264 / 185,682 | +199 lines (+198 nb) | walk design comment `:2524-2550`; `encodeFrameKeyframeGridQ` `:2551-2721` (raster SB loop `:2583-2719`; partition/skip `:2592-2601`; DC prediction `:2603-2625`; luma TX_64X64 `:2626-2662`; chroma U then V `:2668-2717`; `odEcStopEncode` `:2720`) |
| `src/l7_entropy/entropy.h` | 1,009 / 902 / 52,223 | +10/-2 lines (+10 nb / -2 nb) | trailing `plane_mi_cols`/`plane_mi_rows` on `writeBlockCoeffs` `:854-859` and `readBlockCoeffs` `:862-867`; reference-clamp comment `:847-853` |
| `src/l7_entropy/entropy.cpp` | 2,826 / 2,602 / 126,159 | +22/-4 lines (+22 nb / -4 nb) | write-side clamp `:2533-2542`; read-side clamp `:2573-2580` (reference `get_txb_ctx` `:258-261`; NA update full extent `:2551-2562`, `:2589-2594`) |
| `src/l20_api/av1_gpu_enc.cpp` | 476 / 451 / 20,281 | +138/-11 lines (+135 nb / -11 nb) | `genericGeometrySupported` `:71-98`; `runKeyframeGrid` `:205-275`; create geometry gate `:296-305`; `send_frame` routing `:421-429`; real recon dims `:453-472` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 132 / 114 / 6,092 | +15/-7 lines (+15 nb / -7 nb) | header surface comment `:9-27` (64x64 pinned vs generic walk; refusals); `Av1GpuCfg` `:56-74` (the `:57` `width, height` comment still says "64x64 only" - stale, recorded in `docs/provenance.md`) |
| `tools/cli/cli_main.cpp` | 336 / 316 / 12,747 | +9/-4 lines (+9 nb / -4 nb) | usage `:91-92` (geometry surface); `--version` line `:135-137` |
| `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` | 229 / 217 / 9,917 | new | 3 cases / 66,777 assertions: read-back helper `:98-186` (readPartition `:129`, readSkip `:133`, readKfLumaMode `:138`, readUvMode `:142`, readBlockCoeffs `:146`/`:160`, `ecFrameCdfsEqual` `:172`, full-tile `odEcDecTell` `:183-185`); cases `:190` (128x64, 128x128), `:202` (176x168, 192x128), `:224` (128x64 mono) |
| `tools/cli/tests/test_cli.cpp` | 908 / 869 / 40,921 | +144/-3 lines (+142 nb / -3 nb) | P4-3 case `:713` (five geometries CLI + ABI artifact/recon identical); geometry refusals `:861-885` (130x128, 1280x720, 176x144 -> exit 4) |
| `tools/conformance_matrix.ps1` | 379 / 362 / 22,965 | +25/-5 lines (+23 nb / -5 nb) | `Cli-CheckWH` `:65`; B-07/B-08 `:258-282`; B-09..B-13 `:284-296` |
| `docs/conformance_matrix_2026-12-18.md` | 66 / 56 / 12,955 | +7/-2 lines (+7 nb / -2 nb) | regenerated to 37 rows; sha256 `A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,511 / 1,381 / 128,079 at `4d79008` | +177 lines (+169 nb) | P4-3 execution notes |
| `src/l8_bitstream/tests/goldens/structural_keyframe_grid_*.obu` (5) + `keyframe_grid_*_recon.raw` (5) | - | 10 new binaries | below |

Artifacts (5 additive `.obu` + 5 recon raws; all 8-bit q100, single frame,
one tile, all-NONE forced tree, DC_PRED luma+UV, skip=0 real residual,
TX_64X64 luma + TX_32X32 chroma):

| artifact | bytes | sha256 | grid | recon raw | raw sha256 |
| --- | --- | --- | --- | --- | --- |
| `structural_keyframe_grid_128x64.obu` | 2,153 | `8D79C8BE8A4FAB74E63B27E8C5D780D07994E0356E3C100A3F71D3867B89C69D` | 2x1 = 2 SBs | `keyframe_grid_128x64_recon.raw` 12,288 B | `3BC641068CBE4ECDBB88DA798AA5FC375D79C31A9B9D4D584BCA711F20F43D70` |
| `structural_keyframe_grid_128x128.obu` | 4,269 | `1B81F225D0A258EB45F843E99D03DF3DDBFF29237DBF8439B92922E59D5AD3A4` | 2x2 = 4 SBs | `keyframe_grid_128x128_recon.raw` 24,576 B | `C2837AB816F2272D3635051918D5B479685E63F09CF261B94D96F89FD48F2F91` |
| `structural_keyframe_grid_192x128.obu` | 6,443 | `74D2458304A314148500FFBCCBE4EC40737DF98F24CD9A65A74A34430AC23A3A` | 3x2 = 6 SBs | `keyframe_grid_192x128_recon.raw` 36,864 B | `A6D187BBBE0AE3EB45DC388EA1F88756EB6712607F18EF403FBFE9F2B16ED4FB` |
| `structural_keyframe_grid_176x168.obu` | 9,594 | `A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47` | 3x3 = 9 SBs; partial right 48-px / bottom 40-px SBs | `keyframe_grid_176x168_recon.raw` 44,352 B | `40101DC5A85A3E09D71005CE2800A9F413F549A7237B4D54D4E2B0F9BF7B63D3` |
| `structural_keyframe_grid_128x64_mono.obu` | 785 | `351578D4E621AB9E02A19FE27D0944422E482D2481FD92450018968E9FE63AA8` | 2x1 = 2 SBs, mono | `keyframe_grid_128x64_mono_recon.raw` 8,192 B | `6EFD3CB83A99886C65419640925AE0AA4B0ABF1FBC1A367364C0441CF3E2C433` |

Total committed set at `4d79008`: 27 `.obu` + 15 recon raws (21 + 1 P4-2 + 5
P4-3; raws 10 + 5). The 21 `.obu` + 10 raws from `4ccbca6` are byte-identical
(`git diff 4ccbca6 4d79008 -- src/l8_bitstream/tests/goldens` is 11 added
binaries only).

Oracle (the alternative allowed by the P4-3 row, since no compiled-SVT
`write_modes_sb` symbol-stream oracle exists): `test_p4_3_keyframe_grid.cpp`
emits each geometry's tile through `encodeFrameKeyframeGridQ`, then reads it
back with an independent `AomReader` in the same SB order through the landed
l7 read twins (`readPartition`, `readSkip`, `readKfLumaMode`, `readUvMode`,
`readBlockCoeffs` with the same `plane_mi_cols`/`plane_mi_rows` clamp) and
compares partition NONE, skip 0, DC_PRED/UV_DC_PRED, eob and every quantized
coefficient against the encoder's outputs; it also checks
`ecFrameCdfsEqual(writerFc, readerFc) == 1`, full-tile consumption
(`odEcDecTell` within the tile size and the arithmetic coder's flush
padding - the commit message reports 3..39 flush bits measured against a
64-bit bound), non-zero residual eobs (luma and chroma energy) and visible
recon coverage (176x168 > half non-zero). Real cross-decoder proof:
`tools/conformance_matrix.ps1` B-09..B-13 decode each committed `.obu`
against its committed recon raw under ffmpeg 8.0.1 libdav1d AND libaom-av1:
decoded size == recon size, every plane 0 differing (`128x64` 12,288 B;
`128x128` 24,576 B; `192x128` 36,864 B; `176x168` 44,352 B; `128x64 mono`
8,192 B; matrix `PASS 37 FAIL 0 SKIP 0`, A 21 / B 13 / C 3). 176x168 is the
edge oracle: partial right SBs (48 px) and partial bottom SBs (40 px)
exercise the prediction reference counts and the coefficient-context clamp;
128x128/192x128 pin multi-SB partition/skip/mode/token context carrying over
4/6/9 SBs.

RED (measured before the slice landed; all reverted to GREEN):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | compile (new tests first): `pipeline.cpp(2645)`/`(2706): error C2664: entropy::writeBlockCoeffs ... cannot convert argument 14 from 'transforms::TxType' to 'entropy::TxType'`; `test_p4_3_keyframe_grid.cpp(147)`/`(162): error C2665: 'entropy::readBlockCoeffs': no overloaded function could convert all the argument types` | `writeBlockCoeffs`/`readBlockCoeffs` take `entropy::TxType`; the walk passes the entropy-domain enum |
| 2 | decode RED on the first all-NONE attempt at the requested 176x144 geometry: libaom-av1 `Failed to decode frame: Corrupt frame detected` / `Failed to decode tile data` (exit 0, 0 output bytes); libdav1d decoded 38,016 B with `diff=4198 first=22528` (22,528 = 176*128, luma row 128 = the bottom SB row); read-back `CHECK(1 == 0)` at `readPartition` for the 3 bottom-row SBs (decoded PARTITION_HORZ, not NONE). Root cause: a bottom-row 64x64 SB has `has_rows = 0`; the reference partition write collapses to the 2-symbol `partition_gather_vert_alike` alias where symbol 0 decodes as PARTITION_HORZ, so a 64x64 NONE leaf is not signalable; 176x144 has only 16 px in its bottom SB row | all-NONE requires `has_rows && has_cols` on every SB root; >= 32-px partial edges stay all-NONE (176x168); sub-32-px edges are refused (176x144, 1280x720 frame) and handed to the recursive-partition tail. The 21 existing artifacts and the 64x64 CLI gates are unaffected |
| 3 | mutation M1c: `entropy.cpp` write-side clamp loosened by +4 mi units; 176x168 decode `diff=15103 first=11392` (11,392 = 176*64 + 128 -> luma row 64 col 128 = the partial right-edge SB in SB row 1; row 0 is shielded by INVALID above); mutated `.obu` differs from the committed artifact; l6 P4-3 filter: 3 cases / 2 passed / 1 failed, 66,777 assertions / 58,956 passed / 7,821 failed (the exact-multiple cells and mono pass; only the 176x168 edge cell dies) | killed |

Two earlier mutation attempts (unused locals / constant-condition
warning-as-error C2220) did not compile and were discarded, not counted.

GREEN (measured): l6 P4-3 filter 3/3 cases / 66,777 assertions; l6 pipeline
full 428/428 cases / 634,023 assertions (was 425 cases; +3 P4-3 cases); cli
10/10 / 35,195 assertions (was 9 / 2,283); l7_entropy 108/108 / 98,240
(unchanged count; clamp defaults keep it green); full ctest 21/21 passed,
0 failed, 385.02 s (l4_intra 270.55 s, l5_motion 22.79 s). GATE 920,805 B /
442 lines diff 0; `golden_p4hdr` 13 rows / 1,261 B and `golden_p4lvl` 52
rows / 2,462 B unchanged; `golden_rdo` / `golden_p2search` / `golden_p3rd`
untouched; existing 21 `.obu` + 10 raws byte-identical (only additive golden
files). P4-3 non-test src added: 412 nb (l6 221, l7 32, l20 150, cli 9);
test/generator: l6 test 217 nb, test_cli +142 added nb / -3 deleted nb
(+144/-3 lines, the message's "+144 nb" is the added-line count), matrix
+23 nb / -5 nb.

Deviations / limits:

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
- 176x144 is refused: its bottom SB row has 16 px (< 32), which needs a
  partition split (the 2-symbol edge aliases only signal SPLIT/alias), and
  the recursive tree down to 16x16 leaves is the P4-3 tail. 1280x720 full
  frames are refused for the same reason and because `DcSignLevelCoeffNa`
  above/left are 64 mi units (need growing to 1024 for 4096-px rows). The
  1280x720 level-4.0 SPS stays covered by the P4-2 64x64-frame artifact.
- 64x64 frames keep the pinned decision walk (`encodeFrameChromaQ` /
  `encodeFrameAuto64x64Q`) so the committed 64x64 artifacts/CLI gates stay
  byte-identical; the generic walk is not used for 64x64 through the
  session (it is exercised at 64x64-scale leaves inside the grid cells).
- Supported geometry surface: W/H multiples of 8 (130x128 and 30x30/65x65
  refused), max(W,H) <= 256 (1280x720 refused), every SB root with
  has_rows && has_cols. Only `.obu` is decode-gated for the new geometries;
  `.ivf` carries the same TU for these dimensions (`ivf_writer` uses the y4m
  dims) but no new-geometry IVF row is in the matrix. ABI version string
  stays `0.4.0`.
- `Av1GpuCfg` geometry refusals are named at create
  (`av1_gpu_enc_last_create_error`); CLI maps them to exit 4. The
  `--sps-max 32x32` on a 64x64 frame is refused (`max_width`/`max_height`
  must be >= width/height).

Handoff: P4-3 tail (next) is the recursive partition tree for edge SBs
(SPLIT at has_rows/has_cols false until 16x16 leaves; gathered 2-symbol
partition aliases; filter-intra flag for <= 32x32 leaves; TX_16X16 luma /
TX_8X8 chroma chains; chroma 8x8 prediction at 4:2:0; edge-NA clamp for the
smaller TUs) -> unlocks 176x144 and 1280x720 frames; then the verbatim
`write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/`set_mi_row_col`
port and a compiled-SVT symbol oracle if desired. P4-3b (not reached):
full-RD carried-state emission (emit skip/TX/txType/EOB/coeff from
`ClBlk`/trace on the inter path, replacing fixed skip=0/DCT_DCT/TX_64X64-
32x32); F2 stays decodable; 9 keyframes + forced structural_inter_64*
unchanged. P4-4 tiles, P4-6 multi-frame/RPS/slot table, P4-9 lossless,
P4-10 10-bit, P4-12 rate control not started.

### P4-3 tail recursive keyframe partition tree (`fbd3866`, 2026-12-18 06:15:07 -0500)

Scope: the forced recursive keyframe partition tree for partial-edge
superblocks in `encodeFrameKeyframeGridQ` (reference `svt_aom_write_modes_sb`
`entropy_coding.c:5423-5551` + `encode_partition_av1` `:932-981`), the
full-frame partition-context arrays it needs, the wide coefficient NAs
(`DcSignLevelCoeffNaT<1024>`), the recursive geometry walk + CLI/ABI surface,
and two additive artifacts (`176x144` and `1280x720`) decoded 0 differing on
every plane under ffmpeg 8.0.1 libdav1d and `-c:v libaom-av1`. 15 files,
+1,121/-399 lines; non-test src +587 added / -256 superseded (net +331);
cumulative P4 non-test src added 2,833 nb (P4-1 490 + P4-8 1,042 + P4-2 302
+ P4-3 412 + P4-3 tail 587; P4-11 tools/docs only). No generator change and
no new golden rows: the six goldens stay `442 / 920,805 B`, `6,615 /
672,981 B`, `665 / 60,034 B`, `1,154 / 118,071 B`, `13 / 1,261 B`,
`52 / 2,462 B`, and the 27 old `.obu` + 15 old raws stay byte-identical (the
176x168 all-NONE cell included). Existing 29 `.obu` + 17 raws total.

Files at `fbd3866` (LF / non-blank / bytes; non-blank +/- measured against
`7065862`; the design doc row is lines added):

| file | blob | change | role |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.h` | 447 / 401 / 28,881 | +28/-15 | `keyframeGridGeometryValid` `:307`, `keyframeGridLeafCount` `:308`, recursive `encodeFrameKeyframeGridQ` signature `:309-319` (`DcSignLevelCoeffNaWide` NAs, per-leaf DFT-order coeff/eob indexing); tree/geometry comment `:284-306` |
| `src/l6_pipeline/pipeline.cpp` | 3,783 / 3,547 / 197,505 | +474/-183 (+466/-183 nb) | forced tree + leaf coding + geometry predicate (below); comments `:2524-2636`; `keyframeGridValidNode` `:2535-2562`; `keyframeGridGeometryValid` `:2564-2585`; `keyframeGridCountNode` `:2587-2602`; `keyframeGridLeafCount` `:2604-2612`; `KeyframeGridCtx` `:2637-2668` (`pAbove`/`pLeft` 1024, DFS `leafIdx` `:2987`); `encodeKeyframeGridLeaf64` `:2670-2790`; `encodeKeyframeGridLeaf16` `:2792-2912`; `encodeKeyframeGridNode` `:2914-2951`; `encodeFrameKeyframeGridQ` `:2953-3012` (SB loop `:3009-3010`, `odEcStopEncode` `:3011`) |
| `src/l7_entropy/entropy.h` | 1,032 / 925 / 53,730 | +28/-5 (+28/-5 nb) | `updatePartitionContextFull` `:677-678` (comment `:663-676`), old `updatePartitionContext` kept `:679-680`; `DcSignLevelCoeffNaT<N>` `:818-822`, `DcSignLevelCoeffNa = <64>` `:829`, `DcSignLevelCoeffNaWide = <1024>` `:830` (comment `:823-828`); `writeBlockCoeffs` `:875-881` / `readBlockCoeffs` `:884-890` templates over N (legacy `readBlockCoeffs` overload `:891-895` kept) |
| `src/l7_entropy/entropy.cpp` | 2,869 / 2,643 / 129,260 | +45/-2 (+43/-2 nb) | old `updatePartitionContext` `:2088-2094`; new `updatePartitionContextFull` `:2096-2104`; `writeBlockCoeffs` template `:2535-2575`; `readBlockCoeffs` template `:2576-2582` (signature; body follows); explicit instantiations `<64>`/`<1024>` `:2840-2867` (comment `:2838-2839`) |
| `src/l20_api/av1_gpu_enc.cpp` | 445 / 420 / 18,742 | +13/-44 (+13/-44 nb) | `genericGeometrySupported` delegates to `pipeline::keyframeGridGeometryValid` `:65-67`; `runKeyframeGrid` `:172-244` (leafCount `:178`; coeff/eob buffers `:191-194`; `DcSignLevelCoeffNaWide` `:201`; walk call `:206-209`; recon dims `:230-242`); `create` gates `!isPinned64` `:268-274`; `send_frame` routes pinned/generic `:390-399`; `recon` real dims `:422-440` |
| `tools/cli/cli_main.cpp` | 338 / 318 / 12,865 | +9/-7 (+9/-7 nb) | usage `:88-104` ("64x64 decision walk or the generic keyframe tree walk: multiples of 8, max 4096; 64x64 full SB roots + 16x16 partial-edge leaves"), version `:137-139`; `--qp 1..255`, `--level`, `--sps-max` unchanged |
| `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` | 392 / 372 / 17,031 | +259/-96 (+251/-96 nb) | recursive read-back oracle: 7 cases / 4,590 assertions (was 3 / 66,777; per-leaf coefficient compare aggregated into one `mismatch CHECK` per block - lower assertion count, same coverage) |
| `tools/cli/tests/test_cli.cpp` | 918 / 879 / 41,672 | +42/-32 (+42/-32 nb) | P4-3 CLI geometry case extended to 7 artifacts (`:715-811`, 176x144 `:735`, 1280x720 `:736`; ABI 176x144 `:772-810`); ABI geometry refusals `:493-503` (72x64 `:500`, 64x72 `:502`, non-multiples of 8); CLI 130x128 `:880-886`, 72x64 `:887-895`; 176x144/1280x720 now accepted; 10 cases / 281,462 assertions |
| `tools/conformance_matrix.ps1` | 382 / 365 / 24,050 | +11/-8 | B-14/B-15 rows: `$gridArtifacts` 176x144 `:293` (17 leaves) and 1280x720 `:294` (300 leaves, "220 64x64 + 80 16x16 edge leaves"), P4-3 tail comment `:284-286`; PASS 39 rows |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 | +9/-7 | generated matrix: B-14 `artifact_grid_176x144` and B-15 `artifact_grid_1280x720`; summary `PASS 39, FAIL 0, SKIP 0` (A 21, B 15, C 3) |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,714 / 1,577 / 141,649 | +203 lines (+196 nb) | "P4-3 tail" execution notes + P4-3b/P4-4/P4-6 handoff `:1513-1714` (at `4d79008`: 1,511 / 1,381 / 128,079) |
| 4 golden binaries | 7,315 / 38,016 / 241,216 / 1,382,400 B | +4 binary | 176x144 `.obu` + recon; 1280x720 `.obu` + recon (table below) |

Forced tree (`encodeKeyframeGridNode`, raster SB order, DFS child order
TL/TR/BL/BR, a child with `x >= W || y >= H` skipped):

| node | condition | emitted |
| --- | --- | --- |
| 64x64 | `PARTITION_NONE` iff `has_rows && has_cols` (`(py+32) < H && (px+32) < W`, reference `:941-943`); else `PARTITION_SPLIT`; a child with `x >= W` or `y >= H` skipped (`:5497-5499`) | both flags true: full 10-symbol CDF NONE; one flag false: gathered 2-symbol alias in `writePartition` (`!has_rows && has_cols` -> `partitionGatherVertAlike`, `has_rows && !has_cols` -> horz-alike; SPLIT = symbol 1); both false: symbol-less forced SPLIT (`:962-965`) |
| 32x32 | `PARTITION_SPLIT` always; only reached inside a partial SB | full 10-symbol CDF when both flags, gathered alias otherwise; SPLIT = symbol 1 |
| 16x16 | `PARTITION_NONE` through the full 10-symbol CDF | geometry guarantees both flags, so NONE is signalable |

Leaf coding (both leaf types start with `[partition NONE][skip=0][kf DC
luma][uv DC][chroma mode]`; anchor `pipeline.cpp:2670` 64 leaf, `:2792` 16
leaf):

| leaf | symbols | notes |
| --- | --- | --- |
| 64x64 | unchanged from P4-3: `[skip=0][kf DC luma][uv DC cfl=0]` then `TX_64X64` luma DCT_DCT (compacted 32x32 token domain) and `TX_32X32` chroma U then V DCT_DCT | no filter-intra flag (bsize > 32x32); reference visible edge counts for prediction, visible-only residual; mono skips UV |
| 16x16 | `[skip=0][kf DC luma][uv DC cfl=1][filter-intra flag 0][luma TX_16X16 DCT_DCT][U then V TX_8X8 DCT_DCT, chroma 8x8 UV_DC_PRED]` | cfl=1 (`entropy_coding.c:5032`); filter-intra allowed at DC_PRED/bsize <= 32x32 (`svt_aom_filter_intra_allowed` `:5047-5059`, SPS `filter_intra_level = 1`), never chosen so the symbol is 0; `is_chroma_reference` always true at 4:2:0 (`common_utils.h:315-320`); chroma edge counts `min(8, cw-uvX)` / `min(8, ch-uvY)`; luma `writeUvMode` cfl=1 `:2837`, filter-intra flag `:2842-2845`, luma `:2846-2849`, chroma pred `:2875-2900`, chroma U/V `:2902-2906` |

Partition context + wide NA findings:

- Full-frame partition context: the reference `partition_context_na` is
  per-mi over the frame (top `top_array + (org_x>>2)`, left `left_array +
  (org_y>>2)`, `neighbor_arrays.h:194-200`; writes in `ec_update_neighbors`
  `:4156-4179` at the leaf). New `updatePartitionContextFull`
  (`entropy.cpp:2096-2104`; `entropy.h:677-678`, comment `:663-676`) writes
  the full-height `left[mi_row+i]`; the pre-P4-3 `updatePartitionContext`
  (`entropy.cpp:2088-2094`) keeps its `&15` ring for pinned callers. The
  decoder keeps a `MAX_MIB_SIZE = 32` mi ring (`av1_common_int.h:1443-1453`
  / `:1541-1546`): in-row entries are identical, and at a row start the stale
  ring entry is the full-64 lookup 16 -> 0 in every live bsl bit, so both
  agree for the forced tree. Real bug fixed: a 64x64 SPLIT below a split row
  needs the left byte written by the preceding 16x16 leaf - e.g. the 32x32
  node at (32,64) read `left[16] = INVALID` -> ctx 8 instead of `left[32] =
  28` -> ctx 10; the decoder read ctx 10 and decoded HORZ instead of SPLIT
  (measured on decoders: 176x144 `diff=3439 first=22560` (row 128, x=32);
  1280x720 `diff=29798 first=901152` (row 704, x=32); both libaom "Corrupt
  frame detected / Failed to decode tile data", 0 B).
- Wide NA without stack growth: `DcSignLevelCoeffNa` becomes the template
  `DcSignLevelCoeffNaT<N>` (`entropy.h:818-830`). `DcSignLevelCoeffNa =
  <64>` stays exactly 128 B so every existing caller's/l19 stack frame is
  unchanged; `DcSignLevelCoeffNaWide = <1024>` covers 4096-px frames
  (1280x720 = 320 mi cols / 180 mi rows; the reference NA is allocated at
  picture dims + 2*64 px). `writeBlockCoeffs`/`readBlockCoeffs` are
  templates over N (`entropy.h:875-890`) with explicit `<64>`/`<1024>`
  instantiations (`entropy.cpp:2840-2867`). Growing the single struct to
  1024 B fields had overflowed the l19 stack (`test_forced_inter_driver.cpp:410`
  SIGSEGV - Stack overflow); the template split fixes it.
- Coeffs/eobs are indexed PER LEAF in DFS order; leaf slots hold up to 1024
  luma + 1024 chroma entries (16x16 leaves use the low 256 / 64);
  `reconY`/`reconU`/`reconV` hold the visible frame.

Geometry admission (`keyframeGridGeometryValid`/`keyframeGridLeafCount`
`pipeline.cpp:2564-2612`, `pipeline.h:307-308`; W/H multiples of 8, max
4096, every reached 16x16 leaf with both flags; CLI/ABI use the same
predicate via `genericGeometrySupported` `av1_gpu_enc.cpp:65-67`):

| geometry | admitted | forced-tree shape | evidence |
| --- | --- | --- | --- |
| 32x32 | yes | one SB; 64 has both flags false -> symbol-less SPLIT; 32 SPLIT with full CDF; four 16x16 leaves | l6 read-back `:369-375` (4 leaves) |
| 48x48 | yes | one SB; root has both flags (`32 < 48`) -> one 64x64 NONE leaf | predicate/CLI probe only; not in the read-back tests (see discrepancies) |
| 64x80 / 80x64 | yes (64x80) / yes (80x64) | one full 64 leaf + one partial SB: 16-px edge -> 64 alias SPLIT, 32 alias SPLIT -> 16x16 leaves (5 leaves); 64x80 mirrors 80x64 | 80x64 l6 read-back `:353-359` (5 leaves); 64x80 not in read-back tests |
| 64x96 | yes | two SBs; bottom 32-px SB -> 64 alias SPLIT (has_rows false), 32 full CDF, each 32 SPLIT -> eight 16x16 leaves (9 leaves) | l6 read-back `:361-367` (9 leaves) |
| 176x144 | yes | 3x3 SBs; bottom 16-px row: 64 alias SPLIT -> 32 alias SPLIT -> 16x16 NONE; 3+3 + 4+4+3 = 17 leaves | l6 read-back `:322-337` (17 leaves); artifact 7,315 B; ffmpeg 0 differing |
| 1280x720 | yes | 20x12 SBs = 220 64x64 leaves (rows 0..10) + 80 16x16 edge leaves (bottom 16-px row, 4 per SB) = 300 leaves | l6 read-back `:343-350` (300 leaves); artifact 241,216 B; ffmpeg 0 differing |
| 72x64 / 64x72 | no | 64 SPLIT -> 32 SPLIT -> 16x16 at (64,0)/(0,64) has `has_cols`/`has_rows` false (needs 8x8/4x4 leaves) | named refusal at `pipeline.cpp:2541-2550`; CLI/ABI exit 4 |

Read-back oracle at `fbd3866` (`test_p4_3_keyframe_grid.cpp` 392 / 372 /
17,031 B, 7 cases / 4,590 assertions): the recursive reader mirrors the
forced tree (`ReadCtx::node` `:210-246`, `readPartition` `:233`,
`ReadCtx::leaf` `:130-208` with `updatePartitionContextFull` `:141`,
`readSkip` `:142`, `readKfLumaMode` `:149`, `readUvMode` `:153`/`:163`,
16x16 `filterIntraAllowed` + filter-intra symbol 0 `:157-161`, luma
`readBlockCoeffs` `:169`/`:173` (`TX_64X64`/`TX_16X16`), chroma U/V `:197`
(`TX_32X32`/`TX_8X8`)), leaf-count `CHECK` `:271`, `ecFrameCdfsEqual` `:274`,
residual energy `:276-277`, full-tile `odEcDecTell` `:280-282`; cases
`:287` (128x64, 128x128), `:299` (176x168, 192x128), `:322` (176x144),
`:343` (1280x720), `:353` (80x64, 64x96, 32x32), `:379` (128x64 mono),
`:386` (80x64 mono). Per-leaf coeff/eob compare aggregated into one mismatch
CHECK per block (`:180-184`, `:203-206`); full-tile consumption still
bounded by `odEcDecTell`. CLI `test_cli.cpp` 10 cases / 281,462 assertions
(P4-3 case `:715-811` covers 7 committed geometries + ABI 176x144
`:772-810`; CLI geometry refusals `:877-895`); l6 pipeline full 432/432 /
571,836; l7 108/108 / 98,240; l8 51/51 / 7,774; l19 28/28 / 84,029.

Artifacts at `fbd3866` (2 additive `.obu` + 2 additive raws; totals 29 `.obu`
+ 17 raws; old 27 `.obu` + 15 raws byte-identical; `git diff 4d79008 fbd3866
-- src/l8_bitstream/tests/goldens` = 4 added binaries):

| file | size | sha256 | notes |
| --- | --- | --- | --- |
| `src/l8_bitstream/tests/goldens/structural_keyframe_176x144.obu` | 7,315 B | `193CE2320ED71250D5CBB599ACD2357FFF7FD660F8C89F72E6693B477145522C` | 17-leaf recursive tree (3x3 SBs; bottom row 16 px); ffmpeg 8.0.1 libdav1d + libaom-av1 decode 38,016 B, 0 differing |
| `src/l8_bitstream/tests/goldens/keyframe_176x144_recon.raw` | 38,016 B | `7B8A7EAD1A59FF8E9AF6B925AE024B3403791A7874160C82DFDD3DB279FDD090` | 176*144*3/2 |
| `src/l8_bitstream/tests/goldens/structural_keyframe_1280x720.obu` | 241,216 B | `506680727F5BC8CD305904396089AEA7B6A6C187E33CB31742364DB79FCE6377` | 300-leaf recursive tree (220 64x64 + 80 16x16); ffmpeg 8.0.1 libdav1d + libaom-av1 decode 1,382,400 B, 0 differing |
| `src/l8_bitstream/tests/goldens/keyframe_1280x720_recon.raw` | 1,382,400 B | `456EBF845835E5A2AA8837984B6B83B43AD8B66D3E014CA9DACF79C1F8EC4A88` | 1280*720*3/2 |

Note the two new artifacts do NOT carry the `structural_keyframe_grid_`
prefix: `structural_keyframe_176x144.obu`, `keyframe_176x144_recon.raw`,
`structural_keyframe_1280x720.obu`, `keyframe_1280x720_recon.raw`. CLI
regenerates both byte-for-byte (176x144 also through the C ABI: ABI test
`test_cli.cpp:772-810` reports real 176x144 recon dims). Matrix rows B-14
`artifact_grid_176x144` and B-15 `artifact_grid_1280x720`
(`tools/conformance_matrix.ps1` `:284-299`); matrix doc at `fbd3866` is 68 lines / 58 non-blank
/ 13,961 B sha256
`DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`; script
382 lines / 365 non-blank / 24,050 B sha256
`6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`; matrix
`PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3).

RED (measured, in order; commit message):

| # | RED state | resolution |
| --- | --- | --- |
| 1 | compile: `test_p4_3_keyframe_grid.cpp(62/63)`: error C2039 `keyframeGridGeometryValid` / `keyframeGridLeafCount`: is not a member of `pipeline` (C3861 too) | geometry predicate + leaf count land |
| 2 | semantic: updated recursive reader vs old all-NONE encoder on 176x144 read NONE, expected SPLIT, got alias symbol 0 -> HORZ; the 1280x720 case in the same run crashed the old `pAbove[64]` walk (SIGSEGV) | recursive encoder + 1024-mi arrays |
| 3 | real decoders, first recursive run with the `&15` partition-context write: 176x144 libdav1d `diff=3439 first=22560` (row 128, x=32), libaom "Corrupt frame detected / Failed to decode tile data" 0 B; 1280x720 libdav1d `diff=29798 first=901152` (row 704, x=32), libaom 0 B. Root cause first seen on the 64x80 probe at row 64 x=32: the 32x32 node at (32,64) read `left[16] = INVALID` -> ctx 8 instead of `left[32] = 28` -> ctx 10; the decoder read ctx 10 and decoded HORZ instead of SPLIT | `updatePartitionContextFull` writes the full-height left array |
| 4 | CLI/artifact gate: `REQUIRE(readFile(... structural_keyframe_176x144.obu, &artifact))` 32,298 -> 32,299 assertions with the artifacts absent | two `.obu` + two raws added |

Mutations (restored clean and rebuilt each; measured):

| mutation | measured failure | verdict |
| --- | --- | --- |
| M1 alias (`!has_rows && has_cols` writes symbol 0) | l6 P4-3 7 cases / 4 passed / 3 failed, 4,521/4,590 assertions (69 failed); CLI P4-3 29,709/30,625 (916 failed); 176x144 obu 7,315 B, dav1d `diff=4210 first=22528` | killed |
| M2 split (64 partial never splits) | l6 3 passed / 4 failed, 3,729/4,590 (861 failed); CLI P4-3 23,299/23,300 (1 failed); obu 9,007 B, dav1d `diff=4206 first=22528` | killed |
| M3 context clamp (`&15` on the full-frame left write) | l6 P4-3 stays green (writer and reader both use the helper); CLI P4-3 23,299/23,300 (1 failed, artifact 7,316 B vs 7,315); dav1d `diff=3439 first=22560` | killed |
| M4 prediction edge clamp (64x64 `nTopPx`/`nLeftPx` = 64) | l6 stays green (the read-back does not re-check prediction); CLI P4-3 12,900/12,901 (1 failed, 176x168 artifact mismatch first); 176x144 obu 7,316 B, dav1d `diff=3734 first=11392` | killed |

GREEN (measured at `fbd3866`): l6 pipeline 432/432 cases / 571,836
assertions (P4-3 subset 7/4,590; +3 cases, was 428/425); l7 108/108 /
98,240; l8 51/51 / 7,774; cli 10/10 / 281,462; l19 28/28 / 84,029; full
ctest 21/21 passed, 0 failed, 377.44 s (commit-message). GATE 920,805 B /
442 lines diff 0; `golden_rdo` 672,981 B / 6,615; `golden_p2search` 60,034 B
/ 665; `golden_p3rd` 118,071 B / 1,154; `golden_p4hdr` 1,261 B / 13;
`golden_p4lvl` 2,462 B / 52 - all diff 0. 27 old `.obu` + 15 old raws
unchanged.

Deviations / limits:

- Forced tree only: 64x64 leaves on full SBs and 16x16 leaves at partial
  edges; DC_PRED luma + UV; skip=0; DCT_DCT; cfl=1 for 16x16 (cfl=0 for
  64x64); filter-intra never chosen; 8-bit; 4:2:0 or mono; single frame,
  single tile, q 1..255.
- 32x32 / 48x48 / 64x80 / 80x64 / 64x96 are accepted by the walk/ABI (live
  CLI probe: 48x48 and 64x80 exit 0; 72x64 / 64x72 exit 4 with the named
  reason), but only 176x144 and 1280x720 have committed artifacts and decode
  rows. The read-back tests cover 80x64, 64x96, 32x32, 176x144, 1280x720
  and the mono cells; 48x48 and 64x80 are NOT in the read-back matrix (the
  commit message's "32x32/48x48/64x80/80x64/64x96 ... read-back-tested"
  grouping overstates it; recorded).
- The verbatim `write_modes_b`/`write_modes_sb`/`ec_update_neighbors`/
  `set_mi_row_col` port and a compiled-SVT symbol oracle are still not
  landed; the walk is the composed equivalent over l7 writers. Oracle is the
  recursive independent l7 read-back + `ecFrameCdfsEqual` + full-tile
  consumption + ffmpeg libdav1d/libaom decode-and-recon equality.
- No new-geometry `.ivf` row; ABI version stays `0.4.0`; `Av1GpuCfg` tail
  fields unchanged; tier always 0; `{9, 3}` -> 31 only via the pure P4-2
  oracle.
- `src/l20_api/include/cusv1/av1_gpu_enc.h:57` still says "coded dimensions;
  P4-8 keyframe walk: 64x64 only" (stale; header `:9-27`, `create`/
  `send_frame`/`recon` describe the P4-3/P4-3 tail geometry surface;
  recorded, not edited).
- No generator change: `expected_p4hdr.txt`/`expected_p4lvl.txt` and the
  four P2/P3/P4 goldens are untouched; `tools/verify_stream.ps1` unchanged
  (196 / 190 / 9,222 B).

Handoff: P4-3b full-RD carried-state emission NOT started. Needs
`txfm_partition_context` + `write_tx_size_vartx`/`txfm_partition_update`
(`entropy_coding.c:4486-4555`) and the tx-size symbol chain
(`write_selected_tx_size`, `av1_code_tx_size`, `code_tx_size`,
`get_tx_size_context`, `:4585-4750`); the inter frame headers must switch
`tx_mode_select` to 1 (`TX_MODE_SELECT`, carried by P4-1
`writeFrameHeaderObu`) and `write_modes_b` emits the tx-size symbols only
then (`:5369-5379`); carried state already in `ClBlk`/`inter_decision`
(P3-10): `block_mi.skip`, `block_mi.tx_depth`, `tx_type[]`/`tx_type_uv`,
`eob.y/u/v`, `*_has_coeff`, `cnt_nz_coeff`, `coeff_tmp_*`, `recon_tmp_*`.
dtrace9 facts: every chosen leaf of A..F2 has skip=0, so skip emission alone
moves nothing; txDepth=1 on B leaf 3, D leaves 2/3, D2 leaves 0/3, E leaves
0..3, E2 leaves 0..3, F1 leaf 3, F2 leaves 1/3 (A, C stay txDepth 0), so
emitting carried TX state moves artifacts B, D, D2, E, E2, F1, F2 and their
recons (named re-baseline like P3-10), updates dtrace9/l19/CLI/matrix rows;
9 keyframes + the two frozen forced streams (`structural_inter_64.obu`,
`structural_inter_64_g32.obu`) stay unchanged unless their forced path is
also wired. P4-4 multi-tile and P4-6 F0 4-frame all-intra not reached; plans
in the design doc P4-3 tail handoff (`:1677-1714`).

### P4-3b slice 1 tx-size / txfm-partition symbol writers (`c1d6ca4`, 2026-12-18 06:29:29 -0500)

Additive: no existing artifact, CLI, ABI or golden changes. `src/l7_entropy/
inter_symbols.{h,cpp}` gains the P4-3b reference writer surface and
`src/l7_entropy/tests/test_inter_symbols.cpp` gains an independent test-side
oracle + l7-reader roundtrip. The running CDF carrier is the existing
`InterFc` (its `txfm_partition_cdf[21][2]` and `tx_size_cdf[4][3][3]`
default rows already came from P3-7; no CDF data added). Commit 4 files
+961 lines, 0 deletions; non-test src +293 added nb (h 74 + cpp 219; numstat
+83/+237 lines); tests +540 added nb (+558 lines); design doc +83 lines
(+76 nb); cumulative P4 non-test src added 3,126 nb.

| file | lines / non-blank / bytes | delta | anchors |
| --- | --- | --- | --- |
| `src/l7_entropy/inter_symbols.h` | 608 / 538 / 31,818 | +83 lines (+74 nb) | P4-3b block `:517-598`; `TxfmCtx` `:542-547`; `maxBlockWide`/`High` `:550-551`; `txfmPartitionUpdate` `:556-557`; `txfmPartitionContext` `:561-562`; `writeTxSizeVartx` `:569-570`; `setTxfmCtxs` `:574-575`; `getTxSizeContext` `:581-583`; `writeSelectedTxSize` `:589-590`; `codeTxSizeInter` `:597-598` |
| `src/l7_entropy/inter_symbols.cpp` | 1,461 / 1,306 / 60,772 | +237 lines (+219 nb) | tables `kEbSubTxSizeMap` `:1234-1240`, `kBlockSizeToTxSize` `:1241-1264`; helpers `bsizeToTxSizeCat` `:1267`, `bsizeToMaxDepth` `:1278`, `getSqrTxSize` `:1289`, `txSizeToDepth` `:1306`; writers `maxBlockWide` `:1318`, `maxBlockHigh` `:1326`, `txfmPartitionUpdate` `:1333`, `txfmPartitionContext` `:1344`, `writeTxSizeVartx` `:1362`, `setTxfmCtxs` `:1394`, `getTxSizeContext` `:1406`, `writeSelectedTxSize` `:1430`, `codeTxSizeInter` `:1439`; file ends `:1461` |
| `src/l7_entropy/tests/test_inter_symbols.cpp` | 2,633 / 2,560 / 128,945 | +558 lines (+540 nb) | 2 new cases: `:2151` (`txfm_partition` context/update + `writeTxSizeVartx` roundtrip) and `:2374` (`setTxfmCtxs` + `getTxSizeContext` + selected/intra TX size + `codeTxSizeInter`); hand-derived case table `:2168-2193`; oracle walk `:2211-2263`; writer `:2274-2288`; read-back `:2290-2355`; exhaustive context sweep `:2357-2373`; `codeTxSizeInter` arms `:2510-2620`; l7 total 110 cases / 108,250 assertions |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,797 / 1,653 / 146,751 | +83 lines (+76 nb) | "P4-3b slice 1" execution notes `:1716-1797`; slice-2 handoff `:1783-1797` |

Ported (each a verbatim fold; reference citations in the header):
- `maxBlockWide`/`maxBlockHigh` (`entropy_coding.c:4427-4447`): block extent
  in mi units with the reference `mb_to_right_edge`/`mb_to_bottom_edge`
  clamp (`>> (3 + !!plane)`); `TxfmCtx` carries `above`/`left` origin
  pointers + the two edge fields (struct-free stand-in for the `MacroBlockD`
  txfm-context window).
- `txfmPartitionUpdate` (`:4449-4464`): writes `tx_size_wide/high` over the
  `txsize_to_bsize[txb_size]` mi extent into above/left.
- `txfmPartitionContext` (`:4486-4508`): `category * 3 + above + left` with
  `get_sqr_tx_size`, `txsize_sqr_up_map` and `TX_SIZES - 1 - max_tx_size`;
  `TX_4X4` returns the dummy 0.
- `writeTxSizeVartx` (`:4510-4553`): `depth`/`sub_txs` recursion via
  `eb_sub_tx_size_map`/`eb_tx_size_wide_unit`/`eb_tx_size_high_unit`; symbol
  0 at `tx_size == tx_depth_to_tx_size[txDepth][bsize]`, 1 at a split; the
  `MAX_VARTX_DEPTH` and `sub_txs == TX_4X4` arms only update contexts
  (`:4541-4544`).
- `setTxfmCtxs` (`:4555-4573`), `getTxSizeContext` (`:4585-4618`),
  `writeSelectedTxSize` (`:4620-4640`; `bsize_to_tx_size_cat`,
  `bsize_to_max_depth`, `tx_size_to_depth`), `codeTxSizeInter`
  (`:4663-4722`; inter arm of `av1_code_tx_size`; `txModeSelect` = the
  frame-header `TX_MODE_SELECT` gate, `bsize > BLOCK_4X4` = the
  `block_signals_txsize` gate, inter+skip emits no tx-size symbol and only
  `setTxfmCtxs` with the skip extent).
- The two reference tables l7 lacked: `eb_sub_tx_size_map`
  (common_utils.c:73-88) and `blocksize_to_txsize` (:214-237), copied
  verbatim in `inter_symbols.cpp`; l7 cannot link l6/l16 duplicates.
  `bsize_to_tx_size_cat`/`bsize_to_max_depth` follow inter_prediction.h:
  289-310.

Deviations: lossless segments (`svt_av1_is_lossless_segment`) are not wired
(P4-9), so the non-lossless gate is assumed; the intra arm is split into
`getTxSizeContext` + `writeSelectedTxSize` + `setTxfmCtxs` (caller threads
the context) rather than one `code_tx_size` entry. No mutation table was
recorded for this slice: RED was the compile failure plus a first-run
21-failed-assertion correction of three hand-derived expectations.

Tests (2 new cases / 10,010 assertions; l7 total 110 cases / 108,250, was
108 / 98,240): independent test-side oracle transcription of
`get_sqr_tx_size`/`txfm_partition_context`/`txfm_partition_update`/the
recursive walk; hand-derived context/symbol sequences - 64x64 d0 `{0}`, d1
`{0,3,3,3,3}`; 32x32 d0 `{6}`, d1 `{6,9,9,9,9}`, d2 `{6,9,10,10,11}` (the
depth-2 TX_8X8 grandchildren update the left 0..3 / above 0..7 context
bytes before the next sibling reads them; contexts 8 over 8x8 mi); 16x16 d1
`{12,15,15,15,15}`; 8x8 d0 `{18}`; 8x8 d1 ONE symbol at ctx 18 with
contexts 4 over 2x2 mi (the `sub_txs == TX_4X4` stop). Each symbol is read
back through `odEcReadSymbol` with the copied pre-write FC; whole-family CDF
adaptation lockstep checked. Exhaustive `txfmPartitionContext` over bsize
8x8..64x64 x all 19 tx sizes x 16 above/left byte pairs (ctx always in
0..20); `setTxfmCtxs` skip/no-skip; `getTxSizeContext` availability x
inter/intra x neighbour block-size cases; `writeSelectedTxSize` at bsize
16x16/32x32/64x64 for every depth (cat 1/2/3, alphabet 3) + the bsize 4x4
gate (0 symbols); `codeTxSizeInter` for txModeSelect 0, skip 1, bsize 4x4
(0 symbols + context extent), and txModeSelect 1 / txDepth 1 32x32 5-symbol
readback.

RED: compile against the pre-slice `inter_symbols.{h,cpp}`:
`test_inter_symbols.cpp(2270,18): error C2039: 'TxfmCtx': is not a member of
'entropy'` (also C2065/C2146 on `xd`) and `(2271,18): error C3861:
'writeTxSizeVartx': identifier not found`. After restoring the
implementation the first test run failed 21 assertions of the new cases:
three hand-derived expectations were wrong (a bogus
`txsize_sqr_up_map`-vs-block-width check; the 32x32 d2 sibling contexts,
which the reference walk moves to 10/10/11 via the depth-2 TX_8X8 context
updates; and 8x8 d1, where `sub_txs == TX_4X4` stops after one symbol). The
test-side reference transcription was kept as the oracle and the hand-derived
expectations corrected; all 108 older cases stayed green. GREEN: l7
110/110 / 108,250; ctest 21/21 @ 381.04 s; six goldens diff 0 (GATE 442 /
920,805 B sha `8F022E82...`); 29 `.obu` + 17 raws unchanged; matrix not
re-run (no artifact/CLI change). Design anchors: slice 1 section
`:1716-1797`, handoff to slice 2 `:1783-1797`.

### P4-3b slice 2 full-RD carried-state emission for artifact B (`03c417d`, 2026-12-18 06:57:22 -0500) + MD-predictor finding

Landed the first end-to-end carried-state `TX_MODE_SELECT` stream: artifact B
(the 2x2 searched grid) now emits the full-RD winner's skip / tx-depth /
tx-type / EOB / quantized coefficients, its V4 header carries
`tx_mode_select = 1`, and both decoders reproduce the committed frame-1 recon
byte-exactly. The other searched artifacts (A, C, C2, D, D2, E, E2, F1, F2)
are not yet wired. Commit 17 files +493/-45 lines; non-test src +317 added /
-41 deleted nb (net +276); tests +36 added / -3 deleted nb; design doc +134
lines (+125 nb); matrix doc +1/-1 line; cumulative P4 non-test src added
3,443 nb.

| file | lines / non-blank / bytes | delta (added/deleted nb) | anchors |
| --- | --- | --- | --- |
| `src/l6_pipeline/pipeline.cpp` | 3,900 / 3,663 / 204,774 | +136/-19 lines (+135/-19 nb) | `carriedState` `:3354-3361`; `plan.skip` `:3483-3486`; `writeSearchedInterGridLeaf` + tx-size calls `:3510-3521`; carried skip/coefficient chains `:3522-3556`; luma per-TU loop `:3536-3545`; chroma U/V `:3546-3555`; recon rebuild from carried dq `:3574-3614`; tile stop `:3628`; a +1 line at `:5` shifts every pre-slice anchor by one at `03c417d` |
| `src/l6_pipeline/inter_decision.h` | 422 / 399 / 20,975 | +39/-3 lines (+38/-3 nb) | `InterCarriedState` `:258-273` (`reconY/U/V`, `quantY/U/V`, `dqY/U/V`); `decideInterBlock64` carrier arg `:282-284`; `decideInterGrid2x2` carrier array `:332-337` |
| `src/l6_pipeline/inter_decision.cpp` | 3,485 / 3,319 / 157,388 | +37/-5 lines (+37/-5 nb) | `fillClBlk` `:2789-2910`; winner slot copy `:2880-2908` (memcpy recon/quant/dq at `:2885-2895`, `ClBlk` pointers `:2896-2907`); `decideInterBlock64` `:3145-3146`; `decideInterGrid2x2` `:3241-3242` |
| `src/l6_pipeline/inter_emission.h` | 193 / 184 / 12,020 | +16 (+16/-0 nb) | `writeSearchedInterLeafTxSize` `:49-55`; `writeSearchedInterGridLeafTxSize` `:56-60`; `InterSearchedLeafPlan.skip` `:107-110` |
| `src/l6_pipeline/inter_emission.cpp` | 884 / 825 / 43,008 | +38/-2 lines (+36/-2 nb) | txfm-context arrays `:55-58`; reset to 0xFF `:63-104`; `fillSearchedLeafCarriers` skip `:148-180` (`:177-179`); tx-size writers `:462-478`; skip context from neighbour grid `:511-516` (`av1_get_skip_context`; B leaf0 ctx 0, leaves 1/2/3 ctx 1) |
| `src/l6_pipeline/coding_loop_driver.h` | 1,048 / 972 / 45,589 | +6 (+6/-0 nb) | `ClBlk.dq_tmp_y/u/v` `:312-317` |
| `src/l8_bitstream/bitstream.h` | 326 / 291 / 18,714 | +11/-1 lines (+11/-1 nb) | `assembleTwoFrameTUv4` trailing `txModeSelect` decl `:232-239`; `InterFrameHeaderParams.txModeSelect` `:285-289` |
| `src/l8_bitstream/bitstream.cpp` | 855 / 797 / 47,330 | +24/-7 lines (+23/-7 nb) | `writeInterFrameHeaderParams` trailing arg `:468-479`; tx_mode map `:579-582`; `writeInterFrameHeaderV3`/`V4` `:617-625`; `writeInterFrameHeaderV4Tx` `:629-633`; V5/V6 pass `p.txModeSelect` `:635-650`; `assembleTwoFrameTUv4` `:783-804` |
| `src/l8_bitstream/stream_writer.h` | 154 / 141 / 8,096 | +4 (+4/-0 nb) | `FrameConfig.txModeSelect` `:97-100` |
| `src/l8_bitstream/stream_writer.cpp` | 368 / 349 / 16,882 | +3/-1 lines (+3/-1 nb) | `buildFramePcs` tx_mode `:246-248` |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,635 / 1,532 / 82,508 | +8/-3 lines (+8/-3 nb) | `encodeSearchedInterGrid2x2Frame` `:308`; heap carrier `std::vector<InterCarriedState> gridCarried(4)` `:379-383`; `encodeFrameInterQ` `:413-415`; `assembleTwoFrameTUv4(..., 64, 1)` `:421-423` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 598 / 566 / 27,244 | +34/-2 nb | artifact-B case `:410`; heap carrier `:511-514`; direct walk `:556-558`; independent TU assembly `:561-563`; artifact pin `REQUIRE(tuSize == artifact.size())` `:589-597`; `P4B_DUMP_B_RAW` dump `:575-587` |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,001 / 976 / 41,964 | +2/-1 lines (+2/-1 nb) | parser reads `tx_mode_select` into `FrameConfig.txModeSelect` `:365-368` (zero-invention oracle `:772`) |
| `docs/p4_p5_p6_design_2026-12-17.md` | 1,931 / 1,778 / 155,136 | +134 lines (+125 nb) | slice 2 `:1799-1931`; FINDING `:1850-1865`; ledger `:1867-1879`; RED `:1881-1893`; tests/gates `:1895-1900`; handoff `:1908-1931` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 | +1/-1 line | row A-13 `:26` 236 -> 209 only; sha `DE086373...85CBE7` -> `80BEAAD5...66B75D` |
| `tools/conformance_matrix.ps1` | 382 / 365 / 24,050 | unchanged | sha `6F0832B6...874F2C`; B-01..B-06 unchanged |

What landed:
- Header: `InterFrameHeaderParams.txModeSelect` (`bitstream.h:285-289`, `:232-239`
  for the v4 wrapper); private `writeInterFrameHeaderParams` trailing
  `txModeSelect` (`bitstream.cpp:468-479`); V5/V6 pass `p.txModeSelect`, V4
  gets the static `writeInterFrameHeaderV4Tx` arm (`:629-633`);
  `assembleTwoFrameTUv4` takes a trailing `txModeSelect = 0` (`:783-804`);
  `FrameConfig.txModeSelect` + `buildFramePcs` map to `HD_TX_MODE_SELECT`
  (`stream_writer.h:97-100`, `stream_writer.cpp:246-248`); the P4-1
  zero-invention oracle parses `tx_mode_select` into `FrameConfig` instead of
  rejecting non-zero (`test_p4_1_header_config.cpp:365-368`).
- Carrier: `InterCarriedState` additionally stores the winner's recon planes,
  quantized coefficients (`quantY/U/V`, flat per-TU natural order) and
  dequantized coefficients (`dqY/U/V`); `fillClBlk` copies them from
  `s.bf[s.candSlotOf[s.fullMdChosen]]` and points `ClBlk.recon_tmp_*`/
  `coeff_tmp_*`/`dq_tmp_*` into the carrier
  (`inter_decision.cpp:2880-2908`). `decideInterBlock64`/`decideInterGrid2x2`
  take an optional caller-owned carrier array; the l19 grid driver
  heap-allocates it (`4 x ~55 KB`; a stack array SIGSEGV'd the l19 test).
- Skip: `InterSearchedLeafPlan.skip` (`inter_emission.h:107-110`);
  `fillSearchedLeafCarriers` writes the l7 skip and the per-leaf skip grid;
  `writeSearchedInterGridLeaf` derives the skip context from the neighbour
  grid (`inter_emission.cpp:511-516`: B leaf0 ctx 0, leaves 1/2/3 ctx 1).
  Honored ONLY on the carried path (`pipeline.cpp:3483-3486`): the pre-P4-3b
  fixed-emission drivers keep `skip = 0`, so their artifacts stay
  byte-identical. Carried skip leaves emit the context-only tx-size arm
  (`setTxfmCtxs` with the skip extent) and no coefficient chains.
- TX-size / txfm partition: `writeSearchedInterLeafTxSize`/
  `writeSearchedInterGridLeafTxSize` emit `codeTxSizeInter` on the running
  `InterFc` at the leaf's mi origin with per-tile txfm-context arrays reset
  to 0xFF (`av1_code_tx_size` inter arm). B: leaf0/1 skip -> context only;
  leaf2 txDepth 0 -> one symbol 0; leaf3 txDepth 1 -> symbol 1 then four
  child 0 symbols over 8x8 mi.
- Coefficients: per-TU luma chains in `tx_org[BLOCK_32X32][1][txDepth][ti]`
  order (depth 1: TL, TR, BL, BR) with the carried per-TU eob/tx_type and
  flat quant/dq offsets (leaf3: eob 22/36/0/0), then chroma U then V
  TX_16X16 (eob 4/4); skip leaves emit none (`pipeline.cpp:3522-3556`).
- Recon: rebuilt from the emitted syntax - the walk's decoder-conformant
  prediction (l19 `interPredictAdapter`) + inverse transforms of the carried
  dq (TX_32X32 depth 0; 4 x TX_16X16 at the tx_org origins depth 1; chroma
  16x16; skipped TUs not transformed; skip leaves = prediction) - not copied
  from `cb.recon` (`pipeline.cpp:3574-3614`). This equals the decoder output.

FINDING (recorded, NOT fixed): the full-RD `cb.recon` (the dtrace9 recon
digests) is NOT the decode-side recon on fractional-MV right-column leaves.
After the syntax first decoded, decoded frame 1 differed from the full-RD
carried recon by 1,259/6,144 bytes: leaf0 0, leaf1 Y 512/1,024 + U 192/1,024,
leaf2 0, leaf3 Y 555/1,024 (all +/-1; carried leaf hashes match the dtrace9
digests). Leaf1 is skip=1 (recon = prediction), so the full-RD MD prediction
path (l17 `interPuPredictionAv1` -> `interPrediction` with `blk_org` origins)
disagrees with the decoder/l19-adapter predictor for a 32x32 block at x=32 at
half-pel MV (0,-36); the same MV at x=0 matches exactly. Latent since P3-10
(dtrace9 recon pins were measured on `cb.recon`, never decoder-verified).
Fixing the MD predictor moves full-RD recon/costs/decisions and the
dtrace9/dtrace2..8/artifact baselines, so it is its own slice. Carried skip/
txDepth/txType/EOB/quant are the full-RD winner's; committed B raw is the
decode-side recon (libdav1d and libaom agree byte-for-byte); leaf2's recon
still matches `cb.recon`.

Named re-baseline ledger (slice 2):

| item | at `fbd3866` | at `03c417d` | note |
| --- | --- | --- | --- |
| `structural_inter_search64_g32.obu` | 236 B sha256 `EFB41736FC863AB715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046` | 209 B sha256 `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26` | first diffs: byte 168 0x43 -> 0x28 (header/tile-size field), byte 178 0x00 -> 0x02 (`tx_mode_select`), then the rewritten tile payload from byte 180; OBU shrinks 27 B because carried skip leaves drop their coefficient chains |
| `inter_search64_g32_recon.raw` | 6,144 B sha256 `E5505760B49CF85A99947D28BD78D61BA05BBC10D20A601BD9DF0AAF8BF508FC` | 6,144 B sha256 `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7` | decode-side recon (both decoders identical), not the full-RD `cb.recon` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,961 B sha `DE086373...85CBE7` | 68 / 58 / 13,961 B sha `80BEAAD5...66B75D` | only A-13 `:26` 236 -> 209; same byte size |
| other artifacts | 28 other `.obu` + 16 other raws; 9 keyframes + forced `structural_inter_64*` | byte-identical | `git diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = the 2 B binaries only |
| six golden oracles | unchanged | unchanged, diff 0 | GATE 442 / 920,805 B; rdo 6,615 / 672,981 B; p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B |
| dtrace2..9, l19 decisions | P3-10/P2 baselines | do not move | decisions are unmoved; only B's syntax/recon changes |

RED: with the carrier wired but the emitter still on the old fixed chains,
the l19 artifact-B test failed its artifact pin
`REQUIRE( tuSize == (std::uint32_t)artifact.size() )` values
`REQUIRE( 209 == 236 )` (`208` before the tx-size/skip arm split). The first
fresh streams did not decode: libdav1d "Decoding error: Invalid data found
when processing input"; libaom "Failed to decode frame: Corrupt frame
detected / Additional information: Failed to decode tile data" (skip leaves
still emitted coefficient chains; then a swapped `writeSkip(ctx, skip)`
argument order). After the syntax decoded, decoded F1 vs the full-RD carried
recon was 1,259/6,144 bytes apart (the FINDING); rebuilding recon from
carried dq + emitter prediction gave 0/6,144 on both decoders. Isolation: a
syntax-only intermediate (old chains + tx-size symbols + tx_select bit)
decoded 12,288 B and matched the old recon 0 diffs, pinning the failure to
the carried chains/recon. No mutation table was recorded; the isolation
ladder plus the artifact pin are the discrimination record.

GREEN: l19 28/28 / 83,975 (was 28 / 84,029; -54 = the shorter B byte/raw
compare loops; commit-message, not re-confirmed from a `03c417d` exe - see
discrepancy 2); l8 51/51 / 7,774 (+0 assertions; the P4-1 oracle change
replaces a `fail()` with an assignment); l6 432/432 / 571,836 (unchanged);
l7 110/110 / 108,250 (unchanged); cli 10/10 / 281,462 (unchanged); ctest
21/21 @ 376.93 s; `verify_decode4 -InterSearch2 64` F0/F1 6/6 planes CONTENT
1:1 (committed ecs432 F0 + new g32 recon; libaom 12,288 B == libdav1d;
re-run live at this docs pass: 209-byte artifact, exit 0, all six planes
byte-exact); `-InterSearch 64` (A) unchanged; matrix PASS 39 FAIL 0 SKIP 0
(A 21, B 15, C 3). Guards: six goldens diff 0; 28 other `.obu` + 16 other
raws unchanged; dtrace2..8/9 rows do not move.

Deviations / handoff (design `:1908-1931`, commit message):
- D/D2/E/E2/F1/F2 (2x2 grids, V6 headers): same wiring per driver -
  caller-owned `InterCarriedState[4]` passed to `decideInterGrid2x2`,
  `InterFrameHeaderParams.txModeSelect = 1`, `assembleTwoFrameTUv6(...,
  hp)`; D/D2 exercise OBMC/WARPED; E/E2 all four leaves txDepth 1; F2 mixes
  0/1; each needs its own named re-baseline + decode/recon gate.
- C/C2 (3-frame V5): thread the carrier into the compound decision
  (`decideInterBlock64`/compound arm), set `txModeSelect` through
  `InterFrameHeaderParams`, and add carried skip/tx-size/per-TU chains to
  the multi-ref leaf writer (currently hardcoded skip=0 and fixed chains).
- A (single 64x64 leaf): carried single-leaf emission is blocked on the
  TX_64X64 full-loop layout (P3-10 deferred a3c6): the full-loop quantizer
  reads its 32x32 scan from a natural 64-stride transform buffer and the
  carried dq is natural 64x64; emitting valid TX_64X64 tokens with matching
  recon needs the emission-domain fix first.
- Depth-2 TX chains (16 TUs), rect TX sizes and the lossless-segment gate
  are not exercised by B; the per-TU loop is written generically over
  `txBlocksPerDepth`/`tx_org` but only depth 0 and 1 have measured evidence.
- The MD-predictor deviation above needs its own slice.

### P4-3b slice 3 carried-state emission for D, D2, E, E2, F1, F2 (`68a919d`, 2026-12-18 07:11:08 -0500)

All six remaining 2x2-grid searched artifacts now emit the full-RD winner's
carried TX state under a `TX_MODE_SELECT` header and decode byte-exactly to
the committed recon on libdav1d and libaom. No new emission code: the
slice-2 carried path (skip grid, per-tile txfm ctx, per-TU chains in tx_org
order, carried-dq recon rebuild, decoder-conformant prediction incl. the
OBMC / WARPED / GM / IFS / inter-intra arms) is generic over the grid
drivers. Commit 19 files +203/-42 lines (12 golden binaries, 4 l19 test
files, `forced_inter_driver.cpp`, design doc, matrix doc); non-test src +35
added / -6 deleted nb (net +29); tests +64 added / -20 deleted nb; design
doc +92/-5 lines (+83/-5 nb); matrix doc +8/-8 lines (+8/-8 nb); cumulative
P4 non-test src added 3,478 nb.

| file | lines / non-blank / bytes | delta (added/deleted nb) | anchors at `68a919d` |
| --- | --- | --- | --- |
| `src/l19_encoder/forced_inter_driver.cpp` | 1,664 / 1,561 / 84,254 | +35/-6 lines (+35/-6 nb) | per-driver wiring below; B driver unchanged `:308`/`:381-382`/`:422` |
| `src/l19_encoder/tests/test_p2_13_obmc_artifact.cpp` | 158 / 147 / 7,038 | +31/-8 lines (+30/-8 nb) | test `:79`; `dumpIfEnv("P2_DUMP_OBMC"...)` `:98`; built raw vector `:99-111` (`P2_DUMP_OBMC_RAW` `:109`); artifact read/pin `:113-115`; byte compare `:116` (M1 `CHECK(0 == 2)`); raw `CHECK` loop near end |
| `src/l19_encoder/tests/test_p2_13b_warped_artifact.cpp` | 168 / 157 / 7,318 | +30/-9 lines (+29/-8 nb) | test `:78`; `P2_DUMP_WARPED` `:96`; raw vector `:97-107` (`P2_DUMP_WARPED_RAW` `:107`); artifact pin `:111-113` |
| `src/l19_encoder/tests/test_p2_15_ifs_artifact.cpp` | 198 / 184 / 9,259 | +3/-2 lines (+3/-2 nb) | header pin `kHdr[11]` `:137-139` (`...6d 90 00 00 0a 00`); artifact pin `:128-130`; raw compare `:176-197` |
| `src/l19_encoder/tests/test_p2_15b_ii_artifact.cpp` | 209 / 195 / 9,999 | +2/-2 lines (+2/-2 nb) | header pin (new 11-byte V6 bytes `...43 64 00 00 02 80`); artifact pin `:126-128`; raw compare |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,018 / 1,856 / 160,439 | +92/-5 lines (+83/-5 nb) | slice 3 `:1908-2018`; RED `:1941-1948`; M1 `:1950-1956`; ledger `:1958-1984`; tests/gates `:1986-1993`; NB `:1995-1998`; handoff `:2000-2018` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,960 | +8/-8 lines (+8/-8 nb) | A-16..A-21 `:29-34` (225/261/962/1165/209/307); B-05/B-06 `:44-45`; sha `80BEAAD5...66B75D` -> `412BD12C...D9F274` (-1 B) |
| 12 goldens | binaries | 6 `.obu` + 6 raws replaced | ledger below |

Per-driver wiring (all six: heap `std::vector<pipeline::InterCarriedState>
gridCarried(4)` passed to `decideInterGrid2x2(in, &gd, gridCarried.data())`,
`hp.txModeSelect = 1`, existing `assembleTwoFrameTUv6(tu, keyTile, w0.pos,
interTile, w1.pos, hp, 64)`):
- D OBMC `encodeSearchedInterObmcFrame`: `:431`; carrier `:511-512`;
  `hp.txModeSelect = 1` `:559`; assemble `:562`.
- D2 WARPED `encodeSearchedInterWarpedFrame`: `:589`; carrier `:667-668`;
  `hp :720`; assemble `:723`.
- E GM `encodeSearchedInterGmFrame`: `:754`; carrier `:830-831`; `hp :885`;
  assemble `:890`.
- E2 GM ROTZOOM `encodeSearchedInterGmRotFrame`: `:912`; carrier `:991-992`;
  `hp :1052`; assemble `:1057`.
- F1 IFS `encodeSearchedInterIfsFrame`: `:1074`; carrier `:1151-1152`;
  `hp :1217`; assemble `:1220`.
- F2 inter-intra `encodeSearchedInterIiFrame`: `:1237`; carrier `:1317-1318`;
  `hp :1383`; assemble `:1386`.

Carried state exercised: D OBMC leaves 2/3 txDepth 1, leaves 0/1 skip=1; D2
WARPED leaves 0/3 txDepth 1 + OBMC leaf3, leaves 1/2 skip=1; E all four
leaves txDepth 1 (TL GLOBALMV TRANSLATION + 3 NEARESTMV); E2 all four
GLOBALMV ROTZOOM (warp predictor from the carried `blk.wm[0]` model), all
txDepth 1; F1 switchable IFS leaf3 txDepth 1, leaf2 txDepth 0, leaves 0/1
skip=1; F2 inter-intra leaf0 txDepth 0, leaf1 skip=1 txDepth 1, leaf2
txDepth 0, leaf3 txDepth 1. Rebuild recon = the emitter prediction over the
carried leaf grid + inverse transforms of the carried dq; every decoded F1
equals the emitted raw 0 differing on libdav1d and libaom (byte-identical to
each other, 12,288 B).

Tests: D/D2 artifact tests gain `dumpIfEnv` helpers (`P2_DUMP_OBMC` /
`P2_DUMP_OBMC_RAW`, `P2_DUMP_WARPED` / `P2_DUMP_WARPED_RAW`) and compare a
built 6,144 B raw vector instead of three inline loops (assertion count
unchanged; the dump happens before the artifact pin); E/E2/F1/F2 already had
write-golden dump hooks (`P2_DUMP_GM`/`GMR`/`IFS`/`II`), used here to
regenerate their goldens. F1/F2 pin the new 11-byte V6 header bytes (header
length unchanged; `tx_mode_select` bit added): F1 `...6d 90 00 00 02 00` ->
`...6d 90 00 00 0a 00` (`test_p2_15_ifs_artifact.cpp:137-139`); F2 `...43 64
00 00 00 80` -> `...43 64 00 00 02 80`.

RED: fresh carried TUs vs the old fixed-chain artifacts: E
`REQUIRE( tuSize == (std::uint32_t)artifact.size() )` values `REQUIRE( 962 ==
1630 )`; E2 `REQUIRE( 1165 == 1724 )`; F1 `REQUIRE( 209 == 234 )`; F2
`REQUIRE( 307 == 323 )`; D and D2 failed the same artifact-size pin (1
failed of 3 assertions each; fresh TU 225 B vs old golden 272 B, 261 B vs
old golden 301 B). All six fresh streams decoded 12,288 B immediately on
libdav1d with libaom identical and 0 differing vs the rebuilt raw; the only
follow-up was the F1/F2 pinned header-byte arrays (`tx_mode_select` bit).
MUTATION M1 (D driver): forcing `hp.txModeSelect = 0` keeps the 225 B TU
length, flips header byte 178 0x02 -> 0x00; the D artifact test fails
`CHECK( (unsigned)tu[i] == (unsigned)artifact[i] )` at
`test_p2_13_obmc_artifact.cpp:116` with `values: CHECK( 0 == 2 )` (1 failed /
6,414 assertions; oracle assertions all pass). The mutated stream still
decodes (libdav1d exit 0, 12,288 B) but F1 differs 2,422/6,144 vs the
committed OBMC raw. Reverted; l19 back to 28/28 / 82,620.

Named re-baseline ledger (slice 3; only these 12 golden files; old values
are the `03c417d`/P2 state and stay as history):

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

F0 of E/E2 is unchanged (12,288 B raw = F0 + F1); the six reseeded raws are
the decode-side carried recon. Unchanged: 23 other `.obu` + 11 other raws (9
keyframes, forced `structural_inter_64*`, A, B, C, C2, sps720p, grid
artifacts); six goldens diff 0 (GATE 920,805 B / 442 lines sha
`8F022E82...`; rdo 672,981 / 6,615; p2search 60,034 / 665; p3rd 118,071 /
1,154; p4hdr 1,261 / 13; p4lvl 2,462 / 52); dtrace2..9 unmoved (E oracle
pins fullCost 399,226,140 and 655,998,313 / 492,854,633 / 353,333,054 still
pass).

GREEN: l19 28/28 / 82,620 (was 28 / 83,975 at `03c417d`; -1,355 = shorter TU
byte loops for the six shrunken artifacts: D -47, D2 -40, E -668, E2 -559,
F1 -25, F2 -16; D/D2 test edits alone moved 83,975 -> 83,888, then
E/E2/F1/F2 -1,268); l6 432/432 / 571,836, l7 110/110 / 108,250, l8 51/51 /
7,774, cli 10/10 / 281,462 all unchanged; full ctest 21/21 @ 379.31 s;
`verify_decode4 -InterSearchO/W/G/G2/F/II 64` each exit 0 CONTENT 1:1
(F0/F1 planes; libaom 12,288 B == libdav1d; 0 differing vs committed raw);
matrix PASS 39 FAIL 0 SKIP 0; GATE expected 920,805 B == out.txt, 0 diff
lines. Matrix doc rows A-16..A-21 sizes 272->225, 301->261, 1630->962,
1724->1165, 234->209, 323->307 and B-05/B-06 234->209 / 323->307; doc
13,961 -> 13,960 B sha `412BD12C...`.

Handoff: C/C2 (3-frame V5: carrier into the compound decision, `txModeSelect`
through `InterFrameHeaderParams`, carried skip/tx-size/per-TU chains in the
multi-ref leaf writer); A (single 64x64 leaf, blocked on the TX_64X64
full-loop emission-domain layout a3c6); depth-2 TX chains (16 TUs), rect TX,
lossless gate not exercised; MD-predictor finding (full-RD `cb.recon` vs
decoder recon +/-1 on fractional-MV right-column leaves) stays a separate
slice. The next carried slice in flight takes A + C/C2 together: A and C
frame 1 share the single 64x64 leaf (NEWMV (4,-32), shared
`inter_search64_recon.raw`); C/C2 frame 2 is a single 64x64 compound leaf;
TX_64X64 carried quant lives in the compact 32x32 token domain
(`fwdTxfm2d64x64N2` + `handleTransform64x64N2N4` repack, `scan32x32`, dq
32x32 raster -> expand dq 32x32 to 64-stride + `invTxfm2dAdd64x64`, emit
quant via `scan32x32` + `writeBlockCoeffs(TX_64X64)`) - recorded as the next
slice; all facts above verified at `68a919d` blobs.

### P4-3b slice 4 carried-state emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline (`63f6f4f`, 2026-12-18 07:27:00 -0500)

All remaining searched artifacts now emit the full-RD winner's carried TX
state: all ten searched artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are
carried-state TX_MODE_SELECT streams. The single 64x64 leaf path (A, C
frame 1, C/C2 frame 2) was the old fixed residual recomputation; and,
contrary to the P3-10 handoff note, the full-loop TX_64X64 quant is ALREADY
in the compacted 32x32 token domain (`estimateTransformN2` ->
`handleTransform64x64N2N4` repacks rows 1..31 into the first 32x32 indices;
`defaultScan32x32` reads the 1024 token positions; quant and dq are 32x32
rasters), so NO emission-domain fix was needed: expand the carried 32x32 dq
into a 64-stride buffer for `invTxfm2dAdd64x64` and emit the carried 32x32
quant with `scan32x32` / `writeBlockCoeffs(TX_64X64)`. Commit 18 files
+431/-93 lines (6 goldens, 2 l19 test files, 6 l6 files, `forced_inter_driver.cpp`,
`main_rdo.c`, `expected_rdo.txt`, design doc, matrix doc); non-test src +187
added / -51 deleted nb (net +136); tests +67 added / -3 deleted nb;
`main_rdo.c` 15 changed lines (net 0); design +155/-19 lines (+144/-19 nb);
matrix doc +3/-3 lines/nb; cumulative P4 non-test src added 3,665 nb.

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

What landed:
- Decisions: `decideInterCompoundBlock64` gains an optional trailing
  `InterCarriedState* carried` (`inter_decision.h:291-293`, forwarded at
  `:3195-3199`); A/C frame 1 pass a heap `std::vector<InterCarriedState>(1)`
  to `decideInterBlock64` (`forced_inter_driver.cpp:270-271`; C/C2 shared
  body `:1516-1518`), C/C2 pass `gridCarried(2)` (frame 1 through
  `decideInterBlock64`, frame 2 through `decideInterCompoundBlock64`);
  `fillMultiRefPlan` (`:1403`) copies the decided blk's carried quant/dq
  pointers, eob y/u/v, skip and txDepth into `InterSearchedMultiRefPlan`
  (`:1425-1438`) because C/C2 emit through the multi-ref plan whose ClBlk
  is rebuilt from the plan.
- Single-leaf emission in `encodeFrameInterQ` (lumaB==64): carried state
  switches the branch from residual recomputation to symbol block with
  `carrySkip` (`pipeline.cpp:3322-3345`), then
  `writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0, carrySkip, 16, 16)`
  (`:3346`; one txfm_partition symbol 0 for d0/skip=0; context-only for
  skip=1), then carried chains unless skip=1 (`:3342-3360`): luma TX_64X64
  from `coeff_tmp_y`/`eob.y[0]`, chroma U then V TX_32X32 from
  `coeff_tmp_u/v`/`eob.u/v[0]`; outputs coeffsY/U/V and eobsY/U/V from the
  carried arrays (zeros for a skip leaf). Non-carried path (pre-P4-3b direct
  walks) untouched.
- Recon: prediction from the existing l19 wall call; carried skip leaf
  leaves recon = prediction; else luma `dq64[r*64+c] = dqTok[r*32+c]` +
  `invTxfm2dAdd64x64`, chroma `invTxfm2dAdd32x32` only when its eob > 0
  (`pipeline.cpp:3377-3395`). The old fixed chain always ran both inverses
  on its recomputed dq.
- Headers: A uses `assembleTwoFrameTUv4(..., 64, 1)` (V4 tx_mode_select=1);
  C/C2 set `h1.txModeSelect = h2.txModeSelect = 1` (V5); lengths unchanged,
  V5 header bytes move.
- Tests: A test carries the decision, dumps `P4B_DUMP_A` / `P4B_DUMP_A_RAW`,
  assembles with `txModeSelect=1`; C test direct-walk frame-1 decision
  carries the full-RD state (frame-2 source built from it); C/C2 tests gain
  `P2_DUMP_C`/`C_RAW` and `P2_DUMP_C2`/`C2_RAW`.

Carried state exercised:

| artifact / frame | leaf | mode / MV | skip | txDepth | eob y/u/v | notes |
| --- | --- | --- | --- | --- | --- | --- |
| A frame 1, C frame 1 (shared `inter_search64_recon.raw`) | single 64x64 | NEWMV mv (4,-32), pred (0,0), drl 0, LAST | 0 | 0 | 466 / 56 / 1 | cntNz 466 |
| C frame 2 | single 64x64 | NEAREST_NEARESTMV LAST+BWDREF AVERAGE (cand 2, full cost 440,606) | 1 | 0 | 0 / 0 / 0 | 50/50 average prediction exact |
| C2 frame 2 | single 64x64 | NEAREST_NEARESTMV LAST+BWDREF, comp_group_idx 1, COMPOUND_DIFFWTD, mask_type 0 (cand 3, full cost 545,849, fast cost 379,919) | 1 | 0 | 0 / 0 / 0 | DIFFWTD_38 masked-blend prediction exact |

C/C2 frame-2 chosen decisions unchanged (C candidate 2 full cost 440,606; C2
candidate 3 fast cost 379,919 / full cost 545,849 unchanged). FINDING
(confirmed, not fixed): the old fixed-chain raw was NOT the full-RD winner's
recon. A/C frame 1 new raw (decode-side recon) differs from the old raw in
1,999/6,144 bytes; the fresh stream decodes 12,288 B on libdav1d and libaom
(identical), decoded F1 == new raw 0/6,144; C/C2 F1 decoded == A F1 0
diffs; x=0 prediction parity holds; the slice-2 right-column +/-1
MD-predictor finding stands separately (task-69 / P4-3c).

G2 cmp 16/17 re-baseline (C2 frame-2 source = DIFFWTD_38 blend of the
carried F1 recon; C frame-2 source = average of the carried F1 recon;
`tools/golden_gen/main_rdo.c` hybrid fixture constants updated): C lumaFastDist
3,711,680 / 3,720,592 / 348,496 / 318,656 / 530,288 / 3,024,288 ->
3,679,088 / 3,708,368 / 344,528 / 310,144 / 511,664 / 2,982,720; C2
lumaFastDist 1,834,576 / 6,279,360 / 348,496 / 654,976 / 249,680 / 1,532,800
-> 1,823,280 / 6,243,184 / 344,528 / 655,696 / 258,288 / 1,559,856 and ME
candidate mv 0x00040000 (0,4) -> 0x00040008 (8,4) for candidates 4..6
(NEW_NEARESTMV/NEWMV; C's candidates 4..6 stay 0x00060008 (8,6)). Candidate
fields, rates, chosen index and chosen cost are unchanged. `golden_rdo`
regenerated `expected_rdo.txt`: 6,615 lines, 672,981 -> 672,983 B, sha
`53897685...3FDF0F` -> `CC0AE101...FB57E6`; exactly two rows changed: line
6518 (cmp 16: 6 lumaFastDist + 6 fastCost tokens) and line 6551 (cmp 17: 6
lumaFastDist + 3 mv + 6 fastCost + 3 fastLumaRate tokens: 8,193 -> 10,149,
9,785 -> 11,741, 4,513 -> 6,469; cand 3 fast cost 379,919 and chosen cost
545,849 unchanged); `golden_rdo` reproduces the committed file
byte-identically; all other goldens diff 0 (GATE 920,805/442; p2search
60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52); dtrace2..9
unmoved; 26 other `.obu` + 14 other raws unchanged.

RED: fresh TUs vs old goldens - A `REQUIRE( tuSize == (std::uint32_t)
artifact.size() )` values `REQUIRE( 194 == 201 )`; C `REQUIRE( 211 == 218 )`;
C2 `REQUIRE( 212 == 219 )`. First re-baseline run: C test 12 failed
assertions (6 lumaFastDist + 6 fastCost; candidate fields/chosen/rates
unchanged), C2 test 18 failed (6 lumaFastDist + 3 mv [262144 vs 262152] + 6
fastCost + 3 fastLumaRate [8193->10149, 9785->11741, 4513->6469]); root
cause = frame-2 source built from carried F1 recon while cmp 16/17 hybrid
constants were frozen on the old recon. All three fresh streams decoded
immediately: A/C F1 12,288 B, C/C2 18,432 B, libdav1d == libaom, 0 differing
vs rebuilt raw. MUTATION M1 (A driver): `assembleTwoFrameTUv4(..., 64, 0)`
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

GREEN: l19 28/28 / 82,592 (was 28 / 82,620 at `68a919d`: -28 = A -14 [the
artifact and re-assembly TU loops 201->194 twice], C -7, C2 -7; same 28
cases); l6 432/432 / 571,836, l7 110/110 / 108,250, l8 51/51 / 7,774, cli
10/10 / 281,462 unchanged; full ctest 21/21 @ 382.52 s;
`verify_decode4 -InterSearch 64` / `-InterSearchC 64` / `-InterSearchM 64`
/ `-InterSearch2 64` all exit 0 CONTENT 1:1 (F0/F1 or F0/F1/F2 planes;
libaom-av1 null decode exit 0 on every matrix row); matrix PASS 39 FAIL 0
SKIP 0; GATE expected 920,805 B == out.txt, 0 diff lines; golden_rdo ==
expected_rdo sha equal.

Handoff (remaining P4-3b scope): MD-predictor parity slice (task-69 / P4-3c
in flight: full-RD MD prediction vs decoder prediction on fractional-MV
right-column leaves, +/-1; dtrace9 recon digests are cb.recon, never
decoder-verified; fixing moves dtrace9/dtrace2..8 and likely
decisions/costs/artifacts); depth-2 TX chains (`txDepth 2`, 16 children on
a 64x64 leaf; the single-leaf carried path asserts txDepth 0), rect TX
sizes and the lossless-segment gate not exercised; then P4-4/P4-6/P4-5/
P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

### P4 summary at `4ccbca6` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6` (all 2026-12-18;
  design doc P4 execution notes in section 8). Cumulative P4 non-test src
  added: 1,532 nb (P4-1 490 + P4-8 1,042); P4-11 tools/docs only.
- Guards at `4ccbca6` (Lead-verified at the P4-11 commit; this docs pass
  re-measured `golden_p4hdr` live and re-ran the `cli`/`l7`/`l8` test exes):
  main GATE 442/442 lines / 920,805 B / sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B` diff 0;
  `golden_rdo` 6,615 lines / 672,981 B / sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F` diff 0;
  `golden_p2search` 665 rows / 60,034 B / sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959` diff 0;
  `golden_p3rd` 1,154 rows / 118,071 B / sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA` diff 0;
  `golden_p4hdr` 12 rows / 1,155 B / sha256
  `1D2A0A78EF4F9705B79F4F2E8A4D16EE2CBA3E10B2ADF9E130A5EF06590EC392` diff 0.
  21 `.obu` + 10 recon raws byte-identical (F2 323 B sha
  `5D47245B...36D013EE`); ctest 21/21 passed, 0 failed, 379.86 s at
  `4ccbca6` (P4-8 21/21 @ 379.94 s; P4-1 20/20 @ 377.67 s).
- Tests at `4ccbca6`: `cli` 8/8 / 1,916 (new target #21); `l7_entropy`
  105/105 / 97,701 (+2 cases / +25 assertions for P4-1); `l8_bitstream`
  49/49 / 7,723 (+6 cases / +477 assertions for P4-1); P4-1 filter 6/6 /
  477 with the zero-invention case 1/1 / 141. All three exes re-run live at
  this docs pass and match.
- State: P4-1/P4-8/P4-11 landed; still a 64x64-only single-frame keyframe
  encode path (other geometries -> encode error 4; multi-frame -> 4); q0 /
  10-bit / crf refused; level carried 2.0; no tiles; no inter in the CLI;
  21 artifacts + 5 goldens unchanged. Next: P4-2 level derivation -> P4-3
  generic SB walk + A5 keyframe/multi-SB emitters -> P4-3b full-RD
  carried-state emission -> P4-4 multi-tile -> P4-6 multi-frame -> P4-9
  lossless, P4-10 HBD, P4-12 RC -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against the `4ccbca6`
  blobs (sizes, LF/non-blank counts, sha256, line anchors); re-ran
  `golden_p4hdr` live -> 1,155 B / 12 rows / same sha256 / diff 0; re-ran
  `cli` (8/8 / 1,916), `l7_entropy` (105/105 / 97,701; P4-1 filter 2/2 / 25)
  and `l8_bitstream` (49/49 / 7,723; P4-1 filter 6/6 / 477) live; re-hashed
  the Lead smoke artifacts under `build/cli_smoke` (327 B obu / 371 B ivf /
  6,144 B recon; three 6,144 B decodes byte-equal to recon; ivf[44..370] ==
  obu). Not re-run at this docs pass: full ctest (commit-message 21/21 @
  379.86 s; Lead ran `ctest -R cli|l7_entropy|l8_bitstream` 3/3), the other
  four golden binaries (Lead verified all five diff 0 at `4ccbca6`), the
  21 decode gates and the 30-row matrix (commit-message 30/30; Lead
  verified). Discrepancies recorded: (1) `expected_p4hdr.txt` is 1,155 B at
  `56afbc2` and `4ccbca6`, while the P4-1 commit message and design note say
  1,143 B (measured blob and live `golden_p4hdr` win); (2)
  `tools/conformance_matrix.ps1` is 332 lines / 319 non-blank / 19,678 B at
  `4ccbca6`, while the P4-11 commit message, design note and `AGENTS.md`
  say 318 non-blank / 19,590 B (measured blob wins; no commit after
  `4ccbca6` touches the file); (3) `tools/verify_stream.ps1:188` prints a
  `PASS: ...` line before the `FAIL: ... content mismatch` line on a
  content-mismatch run (the verdict is the exit code, 6; ST-02 pins it);
  (4) the `C-01`/`C-02`/`C-03` source comments vs the emitted `ST-*` row
  names noted above; (5) the P4-1 commit message's "l7 97,701 / l8 7,723"
  and "+26/-2 nb" are added-non-blank conventions (net +24 non-blank; numstat
  l7 source +26/-2 = +22/-2 cpp +4 h).

### P4 summary at `4d79008` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`
  (2026-12-18 05:11:30 -0500), P4-3 `4d79008` (2026-12-18 05:31:13 -0500);
  design doc `docs/p4_p5_p6_design_2026-12-17.md` 1,511 lines / 1,381
  non-blank / 128,079 B at `4d79008` (1,216 / 1,101 / 109,468 at `4ccbca6`;
  P4-2 +118 lines / +111 nb, P4-3 +177 lines / +169 nb). Cumulative P4
  non-test src added: 2,246 nb (P4-1 490 + P4-8 1,042 + P4-2 302 + P4-3
  412; P4-11 tools/docs only).
- P4 slice table at `4d79008`:

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | level derivation (`does_level_match` + `set_bitstream_level_tier`), `frameRate`/`level`, `--level`/`--sps-max`, 1280x720 SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` +5 raws; matrix 37 rows |

- Tests at `4d79008` (T = commit-message measured; Lead/live where noted):
  l6_pipeline 428/428 / 634,023 (+3 P4-3 cases / +66,777; T, P4-3 filter
  3/3 / 66,777); cli 10/10 / 35,195 (was 9/2,283 at P4-2, 8/1,916 at
  P4-11; +1 P4-2 case / +367, +1 P4-3 case / +32,912; T); l7_entropy 108/108
  / 98,240 (was 105/97,701 at P4-11; +3 cases / +539 for P4-2; T, P4-2
  filter 3/3 / 539); l8_bitstream 51/51 / 7,774 (was 49/7,723 at P4-11; +2
  / +51 total = 47 in the two new P4-2 cases + 4 in the 13th P4-1 cell; T,
  P4-2 filter 2/2 / 47 live); ctest 21/21 passed, 0 failed,
  385.02 s at `4d79008` (T; P4-2 21/21 @ 386.87 s; P4-11 21/21 @ 379.86 s;
  Lead ran `ctest -R cli|l7_entropy|l8_bitstream` 3/3 at `4d79008`).
- Guards at `4d79008` (Lead-verified at the P4-3 commit; this docs pass
  re-ran `golden_p4hdr` live -> 1,261 B / 13 rows / same sha256 / diff 0 and
  `golden_p4lvl` live -> 2,462 B / 52 rows / same sha256 / diff 0, and
  re-hashed the committed blobs): six golden oracles diff 0 - main GATE
  442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 lines / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 rows / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 rows / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 rows / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 rows / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  27 `.obu` + 15 recon raws clean; the 21 `.obu` + 10 raws from `4ccbca6`
  byte-identical; P4-2 adds `structural_keyframe_sps720p.obu` (169 B, sha
  `B8B6FA94...B44946F8`); P4-3 adds five `.obu` (2,153 / 4,269 / 6,443 /
  9,594 / 785 B) + five raws (12,288 / 24,576 / 36,864 / 44,352 / 8,192 B).
  Matrix at `4d79008`: `PASS 37 FAIL 0 SKIP 0` (A 21, B 13, C 3; Lead
  re-ran at `4d79008`; not re-run at this docs pass); `conformance_matrix.ps1`
  is 379 lines / 362 non-blank / 22,965 B sha256
  `C0B716578BCE23D836447571286E68CE71B935FEBAF54DC0627812770F0FEECB`;
  `docs/conformance_matrix_2026-12-18.md` is 66 lines / 56 non-blank /
  12,955 B sha256
  `A3A5B4FE9986DDF4262FE83EA4A47C6933D0359229AB9AF390E9553F1F1BF547`
  (P4-11's 59 lines / 9,607 B / sha `2FA91435...55ECDE` is history).
- State: P4-1/P4-8/P4-11/P4-2/P4-3 landed. CLI/ABI surface: 64x64 keeps the
  pinned decision walks; generic all-NONE keyframe SB-grid walk for W/H
  multiples of 8, max(W,H) <= 256, every SB root with has_rows && has_cols
  (all-NONE 64x64 leaves, DC_PRED luma+UV, skip=0 real residual, TX_64X64
  luma + TX_32X32 chroma, 8-bit 4:2:0/mono, q 1..255, single frame, one
  tile, q100 decode-gated); level derivation via `--level`/`--sps-max`
  (tier always 0, `{9, 3}` only via the pure oracle); still no inter in
  the CLI, no multi-frame, no tiles, no full-RD carried-state emission,
  no lossless / 10-bit / rate control. Next: P4-3 tail (recursive partition
  tree for < 32-px edge SBs -> 176x144, 1280x720 full frames) -> P4-3b
  full-RD carried-state emission -> P4-4 tiles -> P4-6 multi-frame ->
  P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against the `4d79008`
  blobs: `expected_p4lvl.txt` 52 rows / 2,462 B / sha
  `5C281624...63A75E15`; `expected_p4hdr.txt` 13 rows / 1,261 B / sha
  `1AC9FC80...0C677A`; `expected_primitives.txt` 442 lines / 920,805 B;
  `expected_rdo.txt` 6,615 lines / 672,981 B; `expected_p2search.txt` 665
  rows / 60,034 B; `expected_p3rd.txt` 1,154 rows / 118,071 B; 27 `.obu` +
  15 raws; P4-2/P4-3 artifact shas; `git diff 4ccbca6 4d79008 -- ...
  goldens` = 11 added binaries only. Live re-runs: `golden_p4hdr` (1,261 B /
  13 rows / same sha / diff 0) and `golden_p4lvl` (2,462 B / 52 rows / same
  sha / diff 0). Not re-run at this docs pass: full ctest (`385.02 s` is
  commit-message; Lead ran the filtered 3/3), the `l6_pipeline` full exe
  (`428/428 / 634,023` commit-message), the 37-row matrix (Lead ran it;
  `-NoWrite` would be needed to avoid rewriting the generated doc), the
  five P4-3 decode gates and the 21 pre-existing ones (Lead/commit-message
  measured). Discrepancies recorded (measured blob wins): (1)
  `tools/conformance_matrix.ps1` grew 332 -> 379 lines (319 -> 362 nb,
  19,678 -> 22,965 B) across P4-2 (+30/-3 lines) and P4-3 (+25/-5); the
  P4-11 doc note's 318/19,590 was already superseded; (2) the P4-3
  message's "test_cli +144 nb" is the added-line count: non-blank is +142
  added / -3 deleted (+144/-3 lines, numstat); (3) P4-1 anchors shift at
  `4d79008`: `test_p4_1_header_config.cpp` zero-invention `:758` -> `:771`,
  replay `:886` -> `:899` (REQUIRE `:901`), cell table gains `:506`;
  `composition.c` walk `:8389-8636` / 12 cells -> `:8389-8648` / 13 cells;
  (4) `src/l20_api/include/cusv1/av1_gpu_enc.h:57` still carries the P4-8
  comment "coded dimensions; P4-8 keyframe walk: 64x64 only" while the
  file header `:9-27` and `create` describe the P4-3 generic geometry
  surface (stale comment in src, recorded not edited); (5) the P4-2
  message/design do not name rows 38-39 (`auto_6144x3456_30_6_0`,
  `auto_6150x3456_30_6_0`); they are present in `expected_p4lvl.txt` and
  in the 52-row table above; (6) matrix doc at P4-11 was 59 lines / 9,607
  B; the P4-11 README bullet says 59 lines / 9,607 B (the blob is 49
  non-blank at `4ccbca6`, 56 at `4d79008`); (7) the P4-2
  message's "l8 `test_p4_2_level.cpp` (2 cases / 51 assertions)" is the net
  l8 delta: live `-tc=*P4-2*` is 2 cases / 47 assertions and `-tc=*P4-1*`
  is 6 cases / 481 assertions (+4 for the 13th cell); 7,246 (the other 45
  cases) + 47 + 481 = 7,774 = the full l8 count; the new file's own count
  is 47.

### P4 summary at `fbd3866` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`
  (2026-12-18 05:11:30 -0500), P4-3 `4d79008` (2026-12-18 05:31:13 -0500),
  P4-3 tail `fbd3866` (2026-12-18 06:15:07 -0500); design doc
  `docs/p4_p5_p6_design_2026-12-17.md` 1,714 lines / 1,577 non-blank /
  141,649 B at `fbd3866` (1,511 / 1,381 / 128,079 at `4d79008`; P4-3 tail
  +203 lines / +196 non-blank). Cumulative P4 non-test src added: 2,833 nb
  (490 + 1,042 + 302 + 412 + 587; P4-11 tools/docs only).
- P4 slice table at `fbd3866`:

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 27 old `.obu` unchanged |
| P4-11 | `4ccbca6` | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |

- Tests at `fbd3866` (T = commit-message measured; live re-runs this pass
  where noted): l6_pipeline 432/432 / 571,836 (was 428/634,023 at `4d79008`;
  +4 cases - the P4-3 file goes 3 -> 7 - and -62,187 assertions because the
  old 3-case 66,777-assertion flat read-back is replaced by the 7-case
  4,590-assertion recursive oracle; live full exe 432/432 / 571,836,
  P4-3 filter 7/7 / 4,590); cli 10/10 / 281,462 (was 10/10 / 35,195; same
  10 cases, +246,267 assertions from the 7-artifact byte loops; live
  10/10 / 281,462, P4-3 filter 1/1 / 279,168); l7_entropy 108/108 / 98,240
  (live); l8_bitstream 51/51 / 7,774 (live); l19_encoder 28/28 / 84,029
  (live); ctest 21/21 passed, 0 failed, 377.44 s at `fbd3866` (T; 385.02 s
  at `4d79008`; 386.87 s at `b13fa88`; 379.86 s at `4ccbca6`; Lead ran
  `ctest -R cli|l7_entropy|l8_bitstream` 3/3 at `fbd3866`).
- Guards at `fbd3866` (Lead-verified at the P4-3 tail commit: six goldens
  diff 0, 29 `.obu` + 17 raws clean, ctest filtered 3/3, matrix PASS 39;
  this docs pass re-hashed the committed blobs and re-ran the l6/l7/l8/cli/
  l19 exes - counts match the commit message exactly; the six golden
  binaries, full ctest, matrix and the 28 decode gates were not re-run at
  this docs pass): six golden oracles diff 0 - main GATE 442/442 lines /
  920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  29 `.obu` + 17 recon raws at `fbd3866`: 27 old `.obu` + 15 old raws
  byte-identical (`git diff 4d79008 fbd3866 -- src/l8_bitstream/tests/goldens`
  = 4 added binaries); new `structural_keyframe_176x144.obu` 7,315 B sha
  `193CE232...7145522C` + `keyframe_176x144_recon.raw` 38,016 B sha
  `7B8A7EAD...79FDD090`; new `structural_keyframe_1280x720.obu` 241,216 B
  sha `50668072...9FCE6377` + `keyframe_1280x720_recon.raw` 1,382,400 B sha
  `456EBF84...F8EC4A88`. Matrix at `fbd3866`: `PASS 39 FAIL 0 SKIP 0`
  (A 21, B 15, C 3; new B-14 `artifact_grid_176x144`, B-15
  `artifact_grid_1280x720`; Lead re-ran PASS 39; not re-run at this docs
  pass); `tools/conformance_matrix.ps1` 382 lines / 365 non-blank /
  24,050 B sha256
  `6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`;
  `docs/conformance_matrix_2026-12-18.md` 68 lines / 58 non-blank / 13,961 B
  sha256
  `DE086373C5EE7A209536D3470BF16BCDCC76B95C62C422DD0B1B2FB46A85CBE7`
  (`4d79008`'s 379 / 362 / 22,965 B sha `C0B71657...0FEECB` and 66 / 56 /
  12,955 B sha `A3A5B4FE...F547` are history; the task brief quoted those
  4d79008 sizes as if current - see discrepancies).
- State at `fbd3866`: P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail landed; CLI/ABI
  surface is single-frame keyframe at ABI `0.4.0`: 64x64 keeps the pinned
  decision walks; other geometries run the forced recursive keyframe tree
  (`--sps-max`/`--level` carried); 16x16 leaves at partial edges so 176x144
  and 1280x720 full frames encode and decode byte-exactly; geometry admitted:
  multiples of 8, max 4096, reached 16x16 leaves full (32x32/48x48/64x80/
  80x64/64x96/176x144/1280x720; 72x64/64x72 refused); still no inter in the
  CLI, no multi-frame, no tiles, no full-RD carried-state emission, no
  lossless/10-bit/rate control. Next: P4-3b full-RD carried-state emission
  (handoff above) -> P4-4 tiles -> P4-6 multi-frame -> P4-9/P4-10/P4-12 ->
  P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against the `fbd3866`
  blobs (sizes, LF/non-blank counts, sha256, line anchors); re-hashed the
  six golden blobs, all 29 `.obu` + 17 raws, matrix script/doc; live re-runs
  in this pass: `l6_pipeline` 432/432 / 571,836 (P4-3 filter 7/7 / 4,590),
  `l7_entropy` 108/108 / 98,240, `l8_bitstream` 51/51 / 7,774, `cli` 10/10
  / 281,462 (P4-3 filter 1/1 / 279,168), `l19_encoder` 28/28 / 84,029; live
  CLI geometry probe: 48x48 and 64x80 exit 0, 72x64 / 64x72 exit 4 with the
  named 16x16-leaf refusal. Not re-run at this docs pass: full ctest
  (commit-message 21/21 @ 377.44 s; Lead ran filtered 3/3), the 28 decode
  gates, the matrix (37 rows at `4d79008`, 39 at `fbd3866`), and the six golden binaries (all
  commit-message/Lead measured; the six goldens are unchanged from
  `4d79008` and were re-hashed at `fbd3866` in this pass). The build-tree exes re-run
  here were timestamped 06:06-06:07 and their l6/l7/l8/cli/l19 counts match
  the `fbd3866` message exactly; the working tree turned dirty in
  `src/l7_entropy/inter_symbols.{cpp,h}` during this pass (concurrent P4-3b
  work), so every anchor here is the `git show fbd3866:<file>` blob.
  Discrepancies recorded: (1) the matrix script/doc at `fbd3866` are 382 /
  365 / 24,050 B sha `6F0832B6...` and 68 / 58 / 13,961 B sha
  `DE086373...`, not the 379 / 362 / 22,965 B and 66 / 56 / 12,955 B quoted
  in the task brief (those are the `4d79008` values; the P4-3 tail commit
  does touch both files, +11/-8 and +9/-7 lines); (2) the P4-3 tail message
  groups "32x32/48x48/64x80/80x64/64x96 accepted ... and read-back-tested",
  but the read-back tests cover 80x64, 64x96 and 32x32 (+176x144/1280x720,
  128x64/128x128/176x168/192x128, mono 128x64/80x64); 48x48 and 64x80 are
  admitted by the predicate/CLI probe but are NOT in the read-back matrix;
  (3) the P4-3 tail message's `test_p4_3_keyframe_grid.cpp +251/-96 (451
  nb, ...)` has no 451 match: measured added non-blank 251 / deleted 96 (net
  +155; file 217 -> 372 non-blank, 229 -> 392 lines) and 7 cases / 4,590
  assertions, which the live filter confirms; (4) the message's "l6 pipeline
  432/432 ... (P4-3 subset 7/4,590)" is right, but the "+3 P4-3 cases" line
  belongs to `4d79008` (here the P4-3 file adds +4 cases, 3 -> 7; the
  -62,187-assertion drop is the aggregated per-block coefficient compare);
  (5) `docs/conformance_matrix_2026-12-18.md` is in the P4-3 tail commit
  (the P4-3 commit did not touch it): 59/49/9,607 B at `4ccbca6` -> 66/56/
  12,955 B at `4d79008` -> 68/58/13,961 B at `fbd3866`; (6)
  `src/l20_api/include/cusv1/av1_gpu_enc.h:57` still says "coded dimensions;
  P4-8 keyframe walk: 64x64 only" (stale; header `:9-27` and `create`/
  `send_frame`/`recon` implement the P4-3/P4-3 tail surface; recorded, not
  edited); (7) `tools/verify_stream.ps1` unchanged (196 / 190 / 9,222 B);
  the 176x144/1280x720 artifacts deliberately drop the
  `structural_keyframe_grid_` prefix (`structural_keyframe_176x144.obu`,
  `structural_keyframe_1280x720.obu`), so matrix B-14/B-15 use explicit
  filenames.

### P4 summary at `03c417d` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4` (2026-12-18
  06:29:29 -0500), P4-3b slice 2 `03c417d` (2026-12-18 06:57:22 -0500);
  design doc `docs/p4_p5_p6_design_2026-12-17.md` 1,931 lines / 1,778
  non-blank / 155,136 B at `03c417d` (1,714 / 1,577 / 141,649 B at
  `fbd3866`; P4-3b +217 lines / +201 nb = slice 1 +83 / +76 nb, slice 2
  +134 / +125 nb). Cumulative P4 non-test src added: 3,443 nb (490 + 1,042
  + 302 + 412 + 587 + 293 + 317; P4-11 tools/docs only; slice 2 also
  deletes 41 nb, net +276 there).
- P4 slice table at `03c417d`:

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |
| P4-3b slice 1 | `c1d6ca4` | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 (l7 h 74 + cpp 219) | no golden/artifact/CLI change; l7 108/108 / 98,240 -> 110/110 / 108,250 (+2 / +10,010 assertions) |
| P4-3b slice 2 | `03c417d` | TX_MODE_SELECT header + carried-state emission for B (carrier recon/quant/dq, skip, per-leaf tx-size, per-TU chains, recon rebuild); MD-predictor finding | 317 added / -41 deleted (net +276) | six goldens diff 0; B 236 -> 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`; matrix 39 rows; dtrace2..9 unmoved |

- Tests at `03c417d` (T = commit-message measured; live re-runs this pass
  where noted): l6_pipeline 432/432 / 571,836 (unchanged; live full exe
  432/432 / 571,836); cli 10/10 / 281,462 (unchanged; live 10/10 / 281,462);
  l7_entropy 110/110 / 108,250 (was 108/108 / 98,240 at `fbd3866`; +2 cases /
  +10,010 assertions; live 110/110 / 108,250); l8_bitstream 51/51 / 7,774
  (unchanged; live 51/51 / 7,774); l19_encoder 28/28 / 83,975 (was 28 /
  84,029; -54 = the shorter B byte/raw compare loops; T - the worktree l19
  exe was rebuilt for concurrent D/D2 WIP and reports 28/28 / 83,888, not a
  `03c417d` oracle); ctest 21/21 passed, 0 failed, 376.93 s at `03c417d`
  (T; 381.04 s at `c1d6ca4`; Lead ran `ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder` 4/4 at `03c417d`).
- Guards at `03c417d` (Lead-verified at the commit: six golden oracles diff
  0, 29 `.obu` + 17 raws clean, ctest filtered 4/4, `-InterSearch2 64` exit
  0 CONTENT 1:1, matrix re-run PASS 39; this docs pass re-hashed the committed
  blobs, re-ran the l6/l7/l8/cli exes and the `-InterSearch2 64` decode gate
  live; the six golden binaries, full ctest, matrix and the decode gates are
  commit-message/Lead measured, not re-run at this docs pass): six golden
  oracles diff 0 - main GATE 442/442 lines / 920,805 B sha256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`;
  `golden_rdo` 6,615 / 672,981 B sha256
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`;
  `golden_p2search` 665 / 60,034 B sha256
  `1873FD26B4A90286FA4146E92F963B81411E8A8A3E9D8F6FE920E5AB72025959`;
  `golden_p3rd` 1,154 / 118,071 B sha256
  `E8D2572B8701B31286A978114BF90B75C4A48CE1938BFEC7AF2583B81BC510DA`;
  `golden_p4hdr` 13 / 1,261 B sha256
  `1AC9FC800A1007608E6956A28332138C9B9106389759FBEE0D23AFA9050C677A`;
  `golden_p4lvl` 52 / 2,462 B sha256
  `5C28162407E32E38D22392150653FCD4B75AAFE9F42433315688958163A75E15`.
  29 `.obu` + 17 raws at `03c417d` (same set/counts as `fbd3866`, artifact B
  re-baselined in place): new B `structural_inter_search64_g32.obu` 209 B
  sha `54E66FE7C347689CFAB407275E2F049CA94321ECF9625FF59FA44F801A9ACB26` +
  `inter_search64_g32_recon.raw` 6,144 B sha
  `30ABD04D022926DDBFCEE67630436CC46E7350B152A6094DFBEFCC4031561DD7`; old
  B 236 B sha `EFB41736...4F4046` + raw sha `E5505760...F508FC` are history.
  `git diff fbd3866 03c417d -- src/l8_bitstream/tests/goldens` = exactly
  those 2 modified binaries, so 28 other `.obu` + 16 other raws, the 9
  keyframes and the forced `structural_inter_64*` streams are byte-identical;
  dtrace2..8/9 rows and the l19 decision oracles do not move. Matrix at
  `03c417d`: `PASS 39 FAIL 0 SKIP 0` (A 21, B 15, C 3; A-13 209; Lead re-ran
  PASS 39; not re-run at this docs pass); `tools/conformance_matrix.ps1` 382
  / 365 / 24,050 B sha
  `6F0832B6AF47DFA5557168EC74EEC8944AED60A09C8799F64E6DD99FB2874F2C`
  (unchanged); `docs/conformance_matrix_2026-12-18.md` 68 lines / 58
  non-blank / 13,961 B sha
  `80BEAAD5EC4A204264F8E36964EC4B892DDB6CC7AF6CA6E16729ACD5FE66B75D` (was
  `DE086373...85CBE7`; only A-13 `:26` 236 -> 209, same byte size).
- State at `03c417d`: P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail/P4-3b slice 1 and
  2 landed. CLI/ABI are unchanged (still single-frame keyframe at ABI
  `0.4.0`; no inter, no y4m/IVF multi-frame). B is the first `TX_MODE_SELECT`
  + carried full-RD-state inter stream (decoder-verified); its committed
  recon is the decode-side recon while the full-RD `cb.recon` is known to
  differ on fractional-MV right-column leaves (MD-predictor slice open).
  Next: P4-3b D/D2 (in flight) -> E/E2/F1/F2 -> C/C2 -> A TX_64X64 layout
  fix -> MD-predictor slice -> P4-4 tiles -> P4-6 multi-frame ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against the `03c417d`
  blobs (sizes, LF/non-blank counts, sha256, line anchors, commit numstat and
  non-blank deltas); re-hashed the six golden blobs, the committed B
  old/new blobs, matrix script/doc and design doc; live re-runs in this pass:
  `l6_pipeline` 432/432 / 571,836, `l7_entropy` 110/110 / 108,250,
  `l8_bitstream` 51/51 / 7,774, `cli` 10/10 / 281,462, and
  `verify_decode4 -InterSearch2 64` (209-byte B; ffmpeg decode exit 0; F0/F1
  6/6 planes CONTENT 1:1; libaom == libdav1d). Not re-run at this docs pass:
  the l19 full exe at `03c417d` (commit-message 28/28 / 83,975; the build
  tree exe was rebuilt at 07:00:29 from concurrent D/D2 WIP and reports 28/28
  / 83,888), full ctest (commit-message 21/21 @ 376.93 s; 381.04 s at
  `c1d6ca4`; Lead ran filtered 4/4), matrix (Lead ran PASS 39), the decode
  gates and the six golden binaries. The working tree at pass start was
  clean at `03c417d` and turned dirty during the pass with concurrent D/D2
  edits (`src/l19_encoder/forced_inter_driver.cpp`, two l19 D/D2 tests, four
  D/D2 golden binaries) and Lead docs; every anchor here is the `git show
  03c417d:<file>` blob. Discrepancies recorded: (1) the slice 2 message says
  l8 51/51 / 7,774 "(+2 P4-1 oracle)", but the assertion total is 7,774 both
  at `fbd3866` and at `03c417d` (live-confirmed): the P4-1 diff
  (`test_p4_1_header_config.cpp:365-368`) replaces `if (r.bit() != 0)
  fail(...)` with `fc.txModeSelect = r.bit()`, adding no CHECK/REQUIRE
  (net +1 line; +2/-1 nb is added/deleted lines, not 2 new assertions);
  slice 1 left l8 untouched. (2) l19 83,975 is commit-message/Lead/AGENTS
  measured: the worktree exe (07:00:29, after D/D2 WIP touched l19 + its
  tests and 4 goldens) reports 28/28 / 83,888 (-87), so the `03c417d` l19
  count cannot be live-confirmed from this tree; -54 = 84,029 -> 83,975 is
  the B byte/raw compare-loop delta. (3) "non-test src +317" is added
  non-blank; deleted non-blank is -41 (net +276; per-file added counts match
  the message exactly: pipeline.cpp +135, inter_decision.h +38,
  inter_decision.cpp +37, inter_emission.cpp +36, inter_emission.h +16,
  bitstream.cpp +23, bitstream.h +11, coding_loop_driver.h +6, stream_writer.h
  +4, stream_writer.cpp +3, forced_inter_driver.cpp +8); tests +36 added /
  -3 deleted; cumulative added 3,443 nb. (4) Neither commit has a mutation
  table: slice 1 RED = compile C2039/C3861 + a first run with 21 failed
  assertions from three corrected hand-derived expectations; slice 2 RED =
  artifact pin 209==236, two decoder-failure experiments, and the isolation
  ladder (syntax-only intermediate -> 12,288 B, old recon 0 diffs; rebuilt
  recon from carried dq + emitter prediction -> 0/6,144; decoded F1 vs
  full-RD carried recon 1,259/6,144). (5) The matrix doc keeps its 13,961 B
  size but changes sha256 `DE086373...85CBE7` -> `80BEAAD5...66B75D`
  because A-13's "236" -> "209" is the same digit count. (6) B's first
  differing byte is offset 168 (0x43 -> 0x28), offset 178 is 0x00 -> 0x02
  (`tx_mode_select`), and the payload from 180 changes; the 236 -> 209 B
  shrink comes from the carried skip leaves dropping coefficient chains.
  (7) `src/l6_pipeline/pipeline.h:388-393` still says the "residual chains
  (luma TX_32X32 + U/V TX_16X16) are unchanged" without the carried-path
  caveat; true only for the non-carried path; recorded, not edited. (8)
  stale `av1_gpu_enc.h:57` "P4-8 keyframe walk: 64x64 only" remains
  (recorded earlier, still not edited).

### P4 summary at `68a919d` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4` (06:29:29
  -0500), slice 2 `03c417d` (06:57:22 -0500), slice 3 `68a919d` (07:11:08
  -0500); design doc `docs/p4_p5_p6_design_2026-12-17.md` 2,018 lines /
  1,856 non-blank / 160,439 B at `68a919d` (1,931 / 1,778 / 155,136 B at
  `03c417d`; slice 3 +87 lines / +78 nb; P4-3b total +304 lines / +279 nb).
  Cumulative P4 non-test src added: 3,478 nb (490 + 1,042 + 302 + 412 + 587
  + 293 + 317 + 35; P4-11 tools/docs only; slice 2 deletes 41 nb, slice 3
  deletes 6 nb -> net counts as added). Note the docs-only commit between
  slices 2 and 3 is `014da79` (07:01:30 -0500; Lead docs, not build input).
- P4 slice table at `68a919d`:

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | header parameterization + generic writers + mono arms | 490 (l7 26 + l8 464) | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 (l20 395 + cli 647) | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 (l7 181 + l8 31 + l20 50 + cli 40) | `golden_p4lvl` 52 rows / 2,462 B (new oracle); `golden_p4hdr` 12 -> 13 rows; +1 `.obu` (169 B); matrix 32 rows |
| P4-3 | `4d79008` | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 (l6 221 + l7 32 + l20 150 + cli 9) | no golden rows; +5 `.obu` + 5 raws; matrix 37 rows |
| P4-3 tail | `fbd3866` | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 (l6 494 + l7 71 + l20 13 + cli 9; -256 superseded) | no golden rows; +2 `.obu` + 2 raws (176x144 7,315 B, 1280x720 241,216 B); matrix 39 rows |
| P4-3b slice 1 | `c1d6ca4` | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 (l7 h 74 + cpp 219) | no golden/artifact/CLI change; l7 108/108 / 98,240 -> 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | TX_MODE_SELECT header + carried-state emission for B (carrier, skip, tx-size, chains, recon rebuild); MD-predictor finding | 317 added / -41 deleted (net +276) | six goldens diff 0; B 236 -> 209 B sha `54E66FE7...A9ACB26` + raw `30ABD04D...561DD7`; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | carried-state emission for D, D2, E, E2, F1, F2 (per-driver heap carrier, `txModeSelect=1`, `assembleTwoFrameTUv6`; no new emission code) | 35 added / -6 deleted (net +29) | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); 23 other `.obu` + 11 other raws unchanged; matrix 39 (13,960 B sha `412BD12C...`); dtrace2..9 unmoved |

- Tests at `68a919d` (T = commit-message measured; live re-runs this pass
  where noted): l19_encoder 28/28 / 82,620 (was 28 / 83,975 at `03c417d`;
  -1,355 = shorter TU byte loops for the six shrunken artifacts: D -47,
  D2 -40, E -668, E2 -559, F1 -25, F2 -16; D/D2 test edits alone moved
  83,975 -> 83,888, then E/E2/F1/F2 -1,268; same 28 cases, no new case; T -
  the worktree l19 exe was rebuilt for concurrent A + C/C2 WIP and is not a
  `68a919d` oracle); l6_pipeline 432/432 / 571,836, l7_entropy 110/110 /
  108,250, l8_bitstream 51/51 / 7,774, cli 10/10 / 281,462 all unchanged
  (T; l7/l8/cli live re-run this pass; l6 source/test unchanged from
  `03c417d` where its full exe ran live); full ctest 21/21 @ 379.31 s
  (T; 376.93 s at `03c417d`; 381.04 s at `c1d6ca4`; Lead ran `ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder` 4/4 at `68a919d`).
- Guards at `68a919d` (Lead-verified at the commit: six golden oracles diff
  0, 29 `.obu` + 17 raws clean, `-InterSearchO/W/G/G2/F/II 64` all exit 0
  CONTENT 1:1, matrix re-run PASS 39, ctest filtered 4/4; this docs pass
  re-hashed the committed blobs and re-ran the six decode gates live (all
  exit 0 CONTENT 1:1; libaom == libdav1d; 225/261/962/1165/209/307-byte
  artifacts) and the l7/l8/cli exes live; full ctest, matrix, six golden
  binaries and l19/full l6 are commit-message/Lead measured, re-hashed or
  unchanged-source): six golden oracles diff 0 (full shas as in the
  `03c417d` guard bullet above); 29 `.obu` + 17 raws at `68a919d` (same
  counts; D..F2 re-baselined in place): `structural_inter_search64_obmc.obu`
  225 B sha `477738F3...87CF74B`; `..._warped.obu` 261 B sha
  `DE381FFA...AFE8BF`; `..._gm.obu` 962 B sha `05F29FE3...061129`;
  `..._gm_rot.obu` 1,165 B sha `93282BCB...0D50B2`; `..._ifs.obu` 209 B
  sha `4221EFCC...A76CA`; `..._interintra.obu` 307 B sha
  `DCE37900...2ECFFE`; recon raws obmc `AC5561A2...`, warped `FCCACEE3...`,
  gm `6B672D56...`, gm_rot `6CD67F52...`, ifs `C561C2ED...`, interintra
  `8AC78D68...` (all full 64-hex in the slice 3 ledger below).
  `git diff 03c417d 68a919d -- src/l8_bitstream/tests/goldens` = those 12
  binaries only, so 23 other `.obu` + 11 other raws, 9 keyframes, forced
  `structural_inter_64*` and A/B/C/C2/grid artifacts are byte-identical;
  dtrace2..9 unmoved (E oracle pins fullCost 399,226,140 and 655,998,313 /
  492,854,633 / 353,333,054 still pass). Matrix at `68a919d`: `PASS 39 FAIL
  0 SKIP 0` (A 21, B 15, C 3; A-16..A-21 225/261/962/1165/209/307; Lead
  re-ran PASS 39; not re-run at this docs pass); script unchanged 382 / 365
  / 24,050 B sha `6F0832B6...874F2C`; matrix doc 68 / 58 / 13,960 B sha
  `412BD12CE66684C9B32B2EE8F56E9E491ECA2C4589FAAF9534B4FCD6BDD9F274` (was
  13,961 B / `80BEAAD5...66B75D`; rows A-16..A-21 `:29-34` and B-05/B-06
  `:44-45` only; 1 byte smaller because "1630" -> "962"). M1 (D
  `hp.txModeSelect = 0`): header byte 178 0x02 -> 0x00; D artifact test
  `CHECK( 0 == 2 )` at `test_p2_13_obmc_artifact.cpp:116` (1 failed / 6,414);
  mutated stream decodes (libdav1d exit 0) but F1 differs 2,422/6,144 vs the
  committed OBMC raw.
- State at `68a919d`: P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail/P4-3b slices 1-3
  landed. CLI/ABI unchanged (single-frame keyframe at ABI `0.4.0`); a
  keyframe path plus B, D, D2, E, E2, F1, F2 carried-state inter streams
  (all decoder-verified); A, C, C2 not yet carried (C/C2 need the compound
  carrier; A needs the TX_64X64 full-loop layout); MD-predictor finding
  still open. Next: A + C/C2 single-leaf carried slice (in flight; A and C
  frame 1 share the single 64x64 leaf NEWMV (4,-32) with shared
  `inter_search64_recon.raw`; C/C2 frame 2 is a single 64x64 compound leaf;
  TX_64X64 carried quant in the compact 32x32 token domain via
  `fwdTxfm2d64x64N2` + `handleTransform64x64N2N4` repack, `scan32x32`, dq
  32x32 raster -> expand dq to 64-stride + `invTxfm2dAdd64x64`, emit quant
  via `scan32x32` + `writeBlockCoeffs(TX_64X64)`) -> MD-predictor fix slice
  -> P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against `68a919d`
  blobs (sizes, LF/non-blank, sha256, anchors, numstat/non-blank deltas,
  old `03c417d` shas); live re-runs this pass: six `-InterSearchO/W/G/G2/F/
  II 64` decode gates (all exit 0 CONTENT 1:1; libaom == libdav1d),
  l7 110/110 / 108,250, l8 51/51 / 7,774, cli 10/10 / 281,462. Not re-run
  at this docs pass: l19/full l6 exes from a `68a919d` build (the worktree
  l6/l19 exes are being rebuilt for the in-flight A + C/C2 slice), full
  ctest (T 21/21 @ 379.31 s; Lead ran filtered 4/4), matrix (Lead PASS 39),
  six golden binaries (re-hashed). Working tree at pass start was dirty with
  concurrent A + C/C2 WIP (`src/l6_pipeline/inter_decision.{cpp,h}`,
  `inter_emission.{cpp,h}`, `src/l19_encoder/forced_inter_driver.cpp`) and
  Lead docs; all anchors here are `git show 68a919d:<file>` (slices 1+2:
  `git show 03c417d:<file>`) blobs. Discrepancies recorded: (1) `AGENTS.md`
  says l19 was "83,888 before the +732 from added F1/F2 checks -> 82,620";
  the commit message and the blobs show 28 cases unchanged, no new case and
  no +732: 83,975 -> 82,620 = -1,355 = D -47, D2 -40, E -668, E2 -559,
  F1 -25, F2 -16 (D/D2 edits alone -87 to 83,888; E/E2/F1/F2 -1,268); the
  Lead's "(+2 oracle? verify)" is answered NO (same 28 cases). (2) "tests
  +64" = added nb (+64 added / -20 deleted; 4 files); net +44. (3) The
  provenance reference table's F2 row was still at the P2-15b 333 B /
  `18A08D8E...` state (P3-10's 323 B / `5D47245B...` re-baseline had not
  been propagated there); this pass moved the row to 307 B / `DCE37900...`
  and recorded both earlier values as history. (4) The matrix doc shrinks
  13,961 -> 13,960 B because the A-18 row's "1630" becomes "962" (one
  fewer digit); sha `80BEAAD5...` -> `412BD12C...`. (5) Commit stat 19 files
  +203/-42 counts the two 1-line text diffs of `inter_search64_gm_recon.raw`
  and `inter_search64_gm_rot_recon.raw`; the other four raw/obu binaries are
  `- -` in numstat. (6) Handoff "D/D2/E/E2/F1/F2" in the slice-2 text is
  history: completed by slice 3; remaining P4-3b work is A + C/C2.

### P4-3c full-RD recon parity with the decode-side recon (`6f7fde0`, 2026-12-18)

The P3/P4 parity gap recorded at `03c417d` and `63f6f4f` is CLOSED for all
ten searched artifacts: every full-RD `cb.recon` is now the decoder-conformant
recon, and all 29 `dtrace9` recon digests (Y/U/V) independently equal the
committed decode-side raw region hashes (A, B, D, D2, E, E2, F1, F2; C/C2
frame-1 share A's TX_64X64 leaf; C/C2 frame-2 skip leaves are prediction).

Root cause - the prediction path was ALREADY decoder-conformant (MDS3
prediction == emitted/committed prediction 0/1024 for B leaf1/leaf3; mdpred
== committed raw for the skip leaf). Three defects were in what
`cb.recon` carried after the full loop, all in `src/l6_pipeline/md_core.cpp`
(reference `product_coding_loop.c:5148-5220`, `rd_cost.c:1349-1470`,
`inv_transforms.c:2615-2628`):
1. `updateTxCandBf` never copied recon from the depth-1/2 scratch; the port
   reads `cb.recon` as decode-side recon (`dtrace9` + carried
   `InterCarriedState`), so a txDepth1/2 winner kept the depth-0 trial recon.
   B leaf3 (BR NEWMV (-26,-32), txDepth1, non-skip): depth-0 residual in all
   four 16x16 quadrants vs decode raw top two only; Y 555/1024 apart.
2. `full_cost` skip/skip_mode adoption zeroes coeff/eob state but left recon
   at the non-skip reconstruction, while the decoder recon of that syntax is
   the prediction. B leaf1 (TR NEARESTMV (0,-36), skip=1, zero eob): depth-1
   trial had 3 coeffs in TU3 (`eob_y[0]=0`, cnt=3, `y_has_coeff=8`),
   full_cost adopted skip; Y 512/1024, U 192/1024 apart.
3. The TX_64X64 full-loop inverse did not expand the compacted 32x32 dq: the
   landed `invTxfm2dAdd64x64` is the 4096 full-raster form (FS5d gap); the
   reference facade compacts (`inv_transforms.c:2615-2628`).
   `invTransformReconWrapper` passed the compacted dq straight in (the same
   compact token domain as slice 4, now on the inverse side), so the single
   64x64 leaf (A and shared A/C/C2 frame-1) reconstructed Y wrong while U/V
   TX_32X32 matched; `ENC_MR spatialSseLevel=SSSE_MDS1` reads recon for
   spatial-SSE distortion, so A `fullDist`/`fullCost` were wrong too
   (row 6,587: Y `33a7bc95...` vs decode raw `0e64a5af...`; `fullDist`
   722,080 -> 680,224; `fullCost` 96,060,958 -> 90,703,390; candidate
   fullCosts 396,358,941 -> 366,837,406 and 96,060,958 -> 90,703,390;
   chosen/rate unchanged).

| file | lines / non-blank / bytes at `6f7fde0` | delta (added/deleted nb) | anchors at `6f7fde0` |
| --- | --- | --- | --- |
| `src/l6_pipeline/md_core.cpp` | 5,558 / 5,160 / 303,460 | +49/-1 nb (net +48) | `invTransformReconWrapper` `:3892`; TX_64X64 compacted-dq expansion `:3919-3934` before `invTxfmAddStagingHb:3935`; `updateTxCandBf` def `:4579`, chosen-depth luma recon copy `:4597-4605`; `fullLoopCore` def `:5339`, post-`flWriteBackCostCand` skip-adoption pred reset `:5448-5470` |
| `src/l19_encoder/tests/test_forced_inter_driver.cpp` | 695 / 661 / 31,271 | +67/-2 nb | A chosenCost pin `:340` (90,703,390); A 64x64 recon oracle `:426-449` (3 checks); B 12-check recon oracle `:662-692` |
| `tools/golden_gen/main_rdo.c` | 3,431 / 3,335 / 186,093 | +21/-21 lines/nb (net 0) | Section 19 `emit_p3_10_dtrace9:3368`; row0 `:3370`; rows `:3370-3398` (21 changed rows, net 0 lines) |
| `tools/golden_gen/expected_rdo.txt` | 6,615 / 6,615 / 672,983 | +21/-21 lines/nb | rows 6,587-6,615 (21 changed); sha `CC0AE101...FB57E6` -> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,298 / 2,114 / 177,722 | +144/-0 lines (+133/-0 nb) | P4-3c `:2156-2298`; root causes `:2169-2209`; fix `:2210-2219`; oracle `:2221-2229`; mutations `:2231-2239`; re-baseline `:2240-2268`; verification `:2270-2283`; deviations `:2284-2294`; NB `:2295-2298` |
| `docs/conformance_matrix_2026-12-18.md` | 68 / 58 / 13,960 | 0 (byte-identical) | `377D4ED3...DBDE4`; no row moved (all artifacts unchanged) |
| 29 `.obu` + 17 raws | binary | 0 (byte-identical to `63f6f4f`) | `git diff 63f6f4f 6f7fde0 -- src/l8_bitstream/tests/goldens` empty |

Fix (`src/l6_pipeline/md_core.cpp`, +49/-1 nb):
- `invTransformReconWrapper:3919`: for 8-bit TX_64X64 expand the compacted
  32x32 dq into a zeroed 64x64 raster (`r*64+c <- r*32+c`) before
  `invTxfmAddStagingHb`.
- `updateTxCandBf:4597`: after the existing pred copy, copy the chosen
  depth's luma recon rows into `cand_bf->recon` (named deviation: the
  reference leaves it stale; the port's recon contract is decode-side).
- `fullLoopCore:5448`: after `flWriteBackCostCand`, when an inter block has
  `block_has_coeff == 0` (natural zero, skip adoption or skip_mode adoption),
  reset recon Y (and U/V when `mds_do_chroma`) to pred.

RED: B oracle (`test_forced_inter_driver.cpp:662-692`, +12 checks; each leaf
`gridCarried[li].reconY/U/V == direct-walk decode-side raw`, which is
byte-exact with the emitted TU): 6,626 assertions / 3 failed - leaf1
lumaDiff 512, uDiff 192; leaf3 lumaDiff 555; x=0 control leaves 0; GREEN 0/0.
A oracle (`:426-449`, +3 checks, single 64x64 TX_64X64 leaf): RED before the
expansion chosenCost `CHECK(96060958 == 90703390)` plus lumaDiff 1,610;
GREEN 0; A pinned chosenCost refreshed to 90,703,390.
MUTATIONS (all killed, reverted): M1 drop depth-winner recon copy -> B
oracle lumaDiff `CHECK(555 == 0)` li3; M2 drop skip-adoption recon reset ->
B lumaDiff `CHECK(192 == 0)`, uDiff `CHECK(192 == 0)` li1; M3 drop TX_64X64
compacted-dq expansion -> A lumaDiff `CHECK(1610 == 0)`, chosenCost
`CHECK(96060958 == 90703390)`.

RE-BASELINE (only dtrace9 + expected_rdo; artifacts/raws/decisions unchanged):
`dtrace9` Section 19: 21 rows changed, net 0 lines. Row 6,587 (case 0 A):
Y `33a7bc95f4c90cea` -> `0e64a5afac14d6e4`; `fullDist` 722,080 -> 680,224;
`fullCost` 96,060,958 -> 90,703,390; candidate fullCosts 396,358,941 ->
366,837,406 and 96,060,958 -> 90,703,390 (chosen/rate unchanged). The 20
recon-hash rows: B leaf1 (row 6,589, case 2) Y `1e385727...` -> `32ac8378...`,
U `009f2ae6...` -> `375ab3d8...` (V unchanged); B leaf3 (row 6,591, case 4)
Y `3ea422a9...` -> `14055692...`; D cases 1/2/3 (rows 6,593-6,595); D2
leaf0/1/3 (rows 6,596/6,597/6,599); E leaf0..3 (rows 6,600-6,603; leaf2 also
U); E2 leaf0..3 (rows 6,604-6,607); F1 leaf1/3 (rows 6,609/6,611; leaf1 also
U, V); F2 leaf1/3 (rows 6,613/6,615). Unchanged dtrace9 rows: 1 B leaf0, 3
B leaf2, 5 D leaf0, 11 D2 leaf2, 21/23 F1 leaf0/leaf2, 25/27 F2
leaf0/leaf2. Row 6,587 = the `dtrace9 0 A` line; rows 6,588/6,590/6,592/6,598/6,608/6,610/6,612/6,614
are the unchanged interleaved rows. `expected_rdo.txt`: 6,615 lines /
672,983 B (unchanged size), sha `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`
-> `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`;
`golden_rdo` reproduces the committed file byte-identically. `dtrace2..8`
unchanged; all 29 `.obu` + 17 raws byte-identical to `63f6f4f`; the nine
keyframes and forced `structural_inter_64*` untouched; C/C2 frame-2 sources
unchanged; cmp 16/17 unchanged; GATE 920,805 B / 442 sha `8F022E82...` and
p2search 60,034/665, p3rd 118,071/1,154, p4hdr 1,261/13, p4lvl 2,462/52 all
diff 0; matrix doc byte-identical; matrix PASS 39 FAIL 0 SKIP 0.

GREEN: l19 28/28 / 82,607 (+15 oracle asserts: +12 B + 3 A; was 82,592; same
28 cases); l6 pipeline 432/432 / 571,836 (counts unchanged); l7 110/110 /
108,250, l8 51/51 / 7,774, cli 10/10 / 281,462 unchanged; full ctest 21/21 @
378.57 s; all ten decode gates `-InterSearch/-InterSearchC/-InterSearchM/
-InterSearch2/-InterSearchO/-InterSearchW/-InterSearchG/-InterSearchG2/
-InterSearchF/-InterSearchII 64` exit 0 CONTENT 1:1; matrix PASS 39 FAIL 0
SKIP 0. NB: non-test src +49 added / -1 deleted (md_core.cpp; net +48);
tests +67 added / -2 deleted (test_forced_inter_driver.cpp); generator
`main_rdo.c` 21 changed lines net 0; `expected_rdo.txt` 21 changed lines;
cumulative P4 non-test src added 3,665 + 49 = 3,714 nb.

DEVIATIONS / limitations: the TX_64X64 compacted-dq expansion is added in
the l6 full-loop 8-bit wrapper only (HBD TX_64X64 unchanged, 10-bit
unwired); port `cb.recon` for skip-adopted blocks is the decode-side
prediction (differs intentionally from the reference's internal non-skip
recon that it never reads as decoded output); the spatial-SSE cost change is
confined to the TX_64X64 leaf and no decision/rate/artifact byte moved.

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

### P4 summary at `63f6f4f` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4` (06:29:29),
  slice 2 `03c417d` (06:57:22), slice 3 `68a919d` (07:11:08), slice 4
  `63f6f4f` (2026-12-18 07:27:00 -0500). Design doc
  `docs/p4_p5_p6_design_2026-12-17.md` 2,154 lines / 1,981 non-blank /
  168,484 B at `63f6f4f` (2,018 / 1,856 / 160,439 B at `68a919d`; slice 4
  +136 lines / +125 nb; P4-3b total +440 lines / +404 nb). Cumulative P4
  non-test src added: 3,665 nb (3,478 + 187; slice 4 deletes 51 nb -> net
  +136). Docs-only commits `014da79` (07:01:30) and `5e4fab3` (07:26:58)
  sit between the code slices and are not build inputs.
- P4 slice table at `63f6f4f`:

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-1 | `56afbc2` | header parameterization + generic writers + mono arms | 490 | `golden_p4hdr` 12 rows; zero-invention 21/21 |
| P4-8 | `58afb59` | Av1GpuEnc C ABI + av1_gpu_cli + y4m/IVF + ctest `cli` #21 | 1,042 | first end-to-end 64x64 keyframe path; 21 `.obu` unchanged |
| P4-11 | `4ccbca6` | verify_stream.ps1 + conformance_matrix.ps1 + generated matrix | tools/docs only | matrix 30 rows; 0 build inputs |
| P4-2 | `b13fa88` | level derivation, `frameRate`/`level`, `--level`/`--sps-max`, 1280x720-SPS artifact | 302 | `golden_p4lvl` 52 rows / 2,462 B; `golden_p4hdr` 13 rows; +1 `.obu`; matrix 32 |
| P4-3 | `4d79008` | generic all-NONE keyframe SB-grid walk, trailing `plane_mi_cols`/`rows` clamp, geometry surface | 412 | no golden rows; +5 `.obu` + 5 raws; matrix 37 |
| P4-3 tail | `fbd3866` | forced recursive keyframe partition tree, full-frame partition context, wide coeff NA, 16x16 leaves, 176x144/1280x720 artifacts | 587 | no golden rows; +2 `.obu` + 2 raws; matrix 39 |
| P4-3b slice 1 | `c1d6ca4` | l7 tx-size / txfm-partition writers + independent oracle (additive) | 293 | no golden/artifact/CLI change; l7 110/110 / 108,250 |
| P4-3b slice 2 | `03c417d` | TX_MODE_SELECT header + carried-state emission for B; MD-predictor finding | 317 added / -41 deleted | six goldens diff 0; B 236 -> 209 B; matrix 39; dtrace2..9 unmoved |
| P4-3b slice 3 | `68a919d` | carried-state emission for D, D2, E, E2, F1, F2 (per-driver heap carrier, `txModeSelect=1`, `assembleTwoFrameTUv6`) | 35 added / -6 deleted | six goldens diff 0; D..F2 re-baselined (225/261/962/1,165/209/307 B; 6 raws); matrix 39; dtrace2..9 unmoved |
| P4-3b slice 4 | `63f6f4f` | carried-state emission for the single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline (all 10 searched artifacts TX_MODE_SELECT) | 187 added / -51 deleted (net +136) | rdo 672,981 -> 672,983 B (rows 6518/6551); six goldens diff 0; A/C/C2 re-baselined (194/211/212 B; 3 raws); 26 other `.obu` + 14 other raws unchanged; matrix 39; dtrace2..9 unmoved |

- Tests at `63f6f4f` (T = commit-message measured): l19_encoder 28/28 /
  82,592 (was 28 / 82,620 at `68a919d`; -28 = A -14 [artifact and
  re-assembly TU loops 201->194 twice], C -7, C2 -7; same 28 cases; T - the
  worktree l19 exe was rebuilt for concurrent P4-3c work and is not a
  `63f6f4f` oracle); l6_pipeline 432/432 / 571,836, l7_entropy 110/110 /
  108,250, l8_bitstream 51/51 / 7,774, cli 10/10 / 281,462 all unchanged;
  full ctest 21/21 @ 382.52 s (T; 379.31 s at `68a919d`; Lead ran filtered
  4/4 at `63f6f4f`).
- Guards at `63f6f4f` (Lead-verified at the commit: six goldens diff 0 with
  rdo 672,983 / 6,615 sha `CC0AE101...FB57E6`, 29 `.obu` + 17 raws clean,
  `-InterSearch 64` / `-InterSearchC 64` / `-InterSearchM 64` /
  `-InterSearch2 64` exit 0 CONTENT 1:1, matrix re-run PASS 39, ctest
  filtered 4/4; this docs pass re-hashed the committed blobs and ran the
  four decode gates live - exit 0 CONTENT 1:1, libaom == libdav1d - while
  golden_rdo, full ctest, matrix and l19 are commit-message/Lead measured):
  six golden oracles diff 0 - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`;
  rdo 6,615 / 672,983 B sha
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6`;
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B
  sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`;
  p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. 29 `.obu` + 17 raws at
  `63f6f4f`: A 194 B sha `32FA4A99...A15D7E8`; B 209 B sha
  `54E66FE7...A9ACB26`; C 211 B sha `9C2EE299...BE7859E`; C2 212 B sha
  `9A80DB6A...6FEC39C2`; D 225 B sha `477738F3...87CF74B`; D2 261 B sha
  `DE381FFA...AFE8BF`; E 962 B sha `05F29FE3...061129`; E2 1,165 B sha
  `93282BCB...0D50B2`; F1 209 B sha `4221EFCC...A76CA`; F2 307 B sha
  `DCE37900...2ECFFE`; raws A/C `B3101849...B8A3D70E`, B
  `30ABD04D...561DD7`, C `B63A201D...6D225766`, C2
  `A663B7F4...34D5AC8`, D `AC5561A2...`, D2 `FCCACEE3...`, E
  `6B672D56...`, E2 `6CD67F52...`, F1 `C561C2ED...`, F2 `8AC78D68...`
  (the full 64-hex values are in the slice 2/3/4 ledgers). `git diff
  68a919d 63f6f4f -- src/l8_bitstream/tests/goldens` = 6 binaries only;
  26 other `.obu` + 14 other raws, 9 keyframes and forced
  `structural_inter_64*` byte-identical; dtrace2..9 unmoved. Matrix doc 68
  / 58 / 13,960 B sha
  `377D4ED32E3542F0EF02A148FE563334966D6B6846FF98F5D812C5A96BDDBDE4` (was
  `412BD12C...D9F274`; rows A-12 `:25` 201->194, A-14 `:27` 218->211,
  A-15 `:28` 219->212); matrix PASS 39 FAIL 0 SKIP 0; script unchanged 382
  / 365 / 24,050 B sha `6F0832B6...874F2C`. `golden_rdo` reproduces
  expected_rdo byte-identically (T; not re-run at this docs pass).
- State at `63f6f4f`: P4-1/P4-8/P4-11/P4-2/P4-3/P4-3 tail/P4-3b slices 1-4
  landed. CLI/ABI unchanged (single-frame keyframe at ABI `0.4.0`); all ten
  searched artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are decoder-verified
  carried-state TX_MODE_SELECT streams; the old fixed-chain raw finding
  (1,999/6,144 bytes vs the full-RD winner's recon) is recorded, and the
  slice-2 right-column +/-1 MD-predictor finding is still open (P4-3c,
  task-69 in flight). Remaining P4-3b: MD-predictor parity, txDepth-2 chains,
  rect TX, lossless gate; then P4-4/P4-6/P4-5/P4-9/P4-10/P4-12 -> P5 -> P6
  -> P7.
- Docs-pass verification and discrepancies: verified against `63f6f4f`
  blobs (sizes, LF/non-blank, sha256, anchors, numstat/non-blank deltas,
  old `68a919d` blobs for the ledger, old `expected_rdo` 672,981 B);
  live re-runs this pass: the four `-InterSearch/-InterSearchC/-InterSearchM/
  -InterSearch2 64` decode gates (all exit 0 CONTENT 1:1; libaom ==
  libdav1d) - l19/full l6, full ctest, matrix and golden_rdo were not re-run
  from a `63f6f4f` build (worktree exes are being rebuilt for P4-3c).
  Working tree at pass start was clean on tracked files at `63f6f4f`;
  P4-3c WIP is expected later in the pass; anchors are `git show
  63f6f4f:<file>` (slices 1-3: `git show 03c417d:<file>` / `68a919d`).
  Discrepancies: (1) the task brief's CONTEXT listed
  `test_p2_13_obmc_artifact.cpp` as changed in slice 4; the commit stat and
  `git diff` show the two l19 test files are `test_forced_inter_driver.cpp`
  (+32/-2 nb) and `test_p2_12_compound_artifact.cpp` (+35/-1 nb); no
  `test_p2_13` change in `63f6f4f`. (2) "+187 non-test src" is added nb;
  deleted is -51 (net +136; per-file added matches: pipeline 131,
  forced_driver 27, inter_emission.h 18, inter_emission.cpp 6,
  inter_decision.h 3, inter_decision.cpp 2; deleted: pipeline 35,
  forced_driver 5, inter_emission.cpp 6, inter_emission.h 2,
  inter_decision.cpp 2, inter_decision.h 1); tests +67 added / -3 deleted;
  cumulative added 3,665 nb. (3) expected_rdo grows +2 bytes (672,981 ->
  672,983 B) with the same 6,615 lines: 2 rows changed, digit widths change
  (e.g. 3711680 -> 3679088, 3024288 -> 2982720, mv 0x00040000 ->
  0x00040008); the brief's old-sha prefix `53897685...4BAA` is wrong: the
  full old sha is
  `5389768533934BAA9A31CEF225807F6EC9A1C3E4B4824BED3A045236803FDF0F`
  (suffix 3FDF0F). (4) Design doc slice 4 delta measured +136 lines / +125
  nb (numstat +155/-19 lines; non-blank +144/-19 = +125); overall at
  `63f6f4f` 2,154 / 1,981 / 168,484 B. (5) `63f6f4f` stat 18 files
  +431/-93; the 6 golden binaries are `- -` in numstat while
  `expected_rdo.txt` is 2/2. (6) The slice-2/3 handoff note "TX_64X64
  blocked on emission-domain fix a3c6" was WRONG and is corrected by this
  slice (quant already in the compacted 32x32 token domain; no fix needed);
  the old handoff statements in the slice 2/3 subsections stay as history.

### P4 summary at `6f7fde0` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4` (06:29:29),
  slice 2 `03c417d` (06:57:22), slice 3 `68a919d` (07:11:08), slice 4
  `63f6f4f` (07:27:00), P4-3c `6f7fde0` (2026-12-18, full-RD recon parity).
  Design doc `docs/p4_p5_p6_design_2026-12-17.md` 2,298 lines / 2,114
  non-blank / 177,722 B at `6f7fde0` (2,154 / 1,981 / 168,484 B at
  `63f6f4f`; P4-3c +144 lines / +133 nb). Cumulative P4 non-test src added:
  3,714 nb (3,665 + 49; P4-3c +49 added / -1 deleted -> net +48). Docs-only
  commits: `014da79` (07:01:30), `5e4fab3` (07:26:58), `9d4a288` (slice 4
  docs; includes `5817486` Lead docs) - not build inputs.
- P4 slice table at `6f7fde0` (new/changed rows vs `63f6f4f`; the first ten
  rows are unchanged and listed in the `63f6f4f` summary above):

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-3c | `6f7fde0` | full-RD recon parity with the decode-side recon: three md_core.cpp defects fixed (depth-winner recon copy, skip/skip_mode adoption pred reset, TX_64X64 compacted 32x32 dq expansion in the 8-bit wrapper); two oracle additions | 49 added / -1 deleted (net +48) | artifacts unchanged: 29 `.obu` + 17 raws byte-identical to `63f6f4f`; dtrace9 21 rows changed net 0 lines; rdo 672,983 B / 6,615 sha `CC0AE101...FB57E6` -> `a1d5f09b...acd94885`; GATE + other 4 goldens diff 0; matrix doc byte-identical; matrix 39; dtrace2..8 unchanged |

- Tests at `6f7fde0` (T = commit-message measured): l19_encoder 28/28 /
  82,607 (was 28 / 82,592: +15 oracle asserts = +12 B oracle + 3 A oracle;
  same 28 cases); l6_pipeline 432/432 / 571,836 (counts unchanged);
  l7_entropy 110/110 / 108,250, l8_bitstream 51/51 / 7,774, cli 10/10 /
  281,462 unchanged; full ctest 21/21 @ 378.57 s (T; 382.52 s at `63f6f4f`).
- Guards at `6f7fde0` (Lead-verified at the commit: six goldens diff 0 with
  rdo new sha `a1d5f09b...acd94885`, 29 `.obu` + 17 raws clean, ten decode
  gates exit 0 CONTENT 1:1, matrix re-run PASS 39, matrix doc
  byte-identical; this docs pass re-hashed the blobs, compared all 29 `.obu`
  + 17 raws against `63f6f4f`, and ran four
  `-InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64` gates live -
  all exit 0 CONTENT 1:1, libaom == libdav1d - while golden_rdo, full ctest,
  matrix and l19 are commit-message/Lead measured): six golden oracles diff
  0 - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`;
  p2search 665 / 60,034 B sha `1873FD26...025959`; p3rd 1,154 / 118,071 B
  sha `E8D2572B...C510DA`; p4hdr 13 / 1,261 B sha `1AC9FC80...0C677A`;
  p4lvl 52 / 2,462 B sha `5C281624...63A75E15`. 29 `.obu` + 17 raws at
  `6f7fde0` = those at `63f6f4f` byte-for-byte (A 194 B / B 209 B / C 211 B
  / C2 212 B; D..F2 225/261/962/1,165/209/307 B; 9 keyframes + forced
  `structural_inter_64*`); `git diff 63f6f4f 6f7fde0 --
  src/l8_bitstream/tests/goldens` is empty. dtrace2..8 unchanged; dtrace9
  Section 19 21 rows changed, net 0 lines, and all 29 dtrace9 recon digests
  now independently equal the committed decode-side raw region hashes (ledger
  in the P4-3c section). Matrix doc 68 / 58 / 13,960 B sha
  `377D4ED3...DBDE4` (byte-identical to `63f6f4f`); script unchanged 382 /
  365 / 24,050 B; matrix PASS 39 FAIL 0 SKIP 0.
- State at `6f7fde0`: P4-3b is closed for A, B, C, C2, D, D2, E, E2, F1, F2
  (all ten searched artifacts carried-state TX_MODE_SELECT and
  decoder-verified); the P3-10/P4-3b full-RD recon parity gap is closed - all
  29 dtrace9 recon digests equal the committed decode-side raw hashes and no
  artifact/decision/rate byte moved. CLI/ABI unchanged (single-frame keyframe
  at ABI `0.4.0`). Remaining: P4-3b handoff items not exercised (txDepth-2
  chains, rect TX, lossless gate) and P4-6 F0 (4-frame all-intra session
  loop + slot table + RPS header + multi-frame stream/CLI, in flight;
  task-72) -> F1 low-delay P -> P4-4 multi-tile -> P4-7 RA -> P4-9 lossless
  -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against `6f7fde0` and
  `9d4a288` blobs (sizes, LF/non-blank, sha256, anchors, numstat + non-blank
  deltas, full old/new `expected_rdo`, 21 changed rows, old `main_rdo.c`
  rows, matrix doc, design doc, artifacts/raws diff vs `63f6f4f`, cited
  anchors against `git show 6f7fde0:<file>`). Live re-runs this pass: four
  decode gates (all exit 0 CONTENT 1:1; libaom == libdav1d), `cite_check`,
  table audit. Not re-run: golden_rdo, full ctest, matrix, l19/l6/l7/l8/cli
  exes from a `6f7fde0` build (commit-message/Lead measured; p3-m3k was
  concurrently starting P4-6 F0 in src/l20_api + tools/cli + src/l6_pipeline
  + src/l19_encoder, so the worktree may turn dirty; anchors are
  `git show 6f7fde0:<file>` blobs). Working tree at pass start was clean on
  tracked files at `6f7fde0` (only pre-existing untracked scratch).
  Discrepancies: (1) the task brief says md_core.cpp "+49/-1 nb" and
  cumulative "+49": measured non-blank added 49 / deleted 1 (net +48; file
  5,112 -> 5,160 nb, 5,510 -> 5,558 lines, 300,618 -> 303,460 B); cumulative
  added 3,714 nb counts added lines. (2) test file delta: numstat +69/-2
  lines, measured non-blank +67/-2 (file 596 -> 661 nb, 628 -> 695 lines,
  28,279 -> 31,271 B). (3) main_rdo.c 186,092 -> 186,093 B (+1 byte; 21/21
  lines changed; LF/nb unchanged at 3,431 / 3,335). (4) expected_rdo stays
  672,983 B / 6,615 lines (21/21 lines changed; sha
  `CC0AE101F11CF9D9EBE1C9E3B8244FABE27F72AFA72F6E9794A4BA6B88FB57E6` ->
  `a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885`); the
  task brief's short sha `a1d5f09b...` matches. (5) design doc P4-3c delta
  +144 lines / +133 nb (numstat +144/-0; 168,484 -> 177,722 B; 2,154 ->
  2,298 lines; 1,981 -> 2,114 nb). (6) `6f7fde0` stat 5 files +304/-45
  lines; the 6 golden binaries are `- -` in numstat (only expected_rdo
  21/21 and main_rdo.c 21/21 are text diffs). (7) The old dtrace9 case-0
  values (96,060,958 / 722,080 / `33a7bc95...`) in the P2-10b/P3-10
  histories are superseded by the P4-3c re-baseline; old values stay as
  history. (8) The observation "standalone golden_mdcore stdout differs from
  expected_mdcore.txt in 20 una rows (39,543,540 vs 441,492,212); replay
  checks only prc/nic0/mbd/essc and passes" is pre-existing, ungated and
  unchanged - recorded as observation only, left for the generator owner.
  Lead's full ctest run at `6f7fde0` under the concurrent P4-6 build
  measured 383.69 s (author's clean run 378.57 s).
- P4-6 F0 landed after this snapshot at `8e85786`; see the P4-6 F0 subsection
  and the P4 summary at `8e85786` below (new `golden_p4rps`, 30 `.obu` + 18
  raws, matrix 42, ctest 379.07 s; rdo and the other six goldens unchanged).

### P4-6 F0 4-frame all-intra multi-frame session (`8e85786`, 2026-12-18): `golden_p4rps` + F0 artifact + multi-frame CLI/session

First multi-frame milestone: a 4-frame all-intra stream through the real
session loop, RPS table, per-frame header state and CLI. Commit 23 files
+1,441/-160 lines. All 29 prior `.obu` + 17 prior raws are byte-identical;
new artifact `structural_f0_4frame.obu` 658 B + `f0_4frame_recon.raw` 24,576
B = 4 x 6,144 B (totals 30 `.obu` + 18 raws); `expected_primitives.txt`
untouched. Seven goldens diff 0: new `golden_p4rps` 6 rows / 233 B sha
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
| `tools/cli/cli_main.cpp` | 367 / 347 / 14,992 | +69/-40 nb | semantics `:18-26`; `:227-265` multi-frame path (`gop_size = multiFrame ? 0 : 1` `:241`) |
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
```text
sps 11 0a 09 00 00 00 02 af ff 98 30 21
fhdr 6 10 d9 00 00 00 40
rps 0 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0
rps 1 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0
rps 2 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0
rps 3 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0
```
The `sps`/`fhdr` rows come from the independent generic header walk
`svtd_p4_write_sps` + the `wb` bits probe on the F0 config (64x64 4:2:0 q100
30fps, level derived 2.0, `still_picture=0`, keyframe header with no
primary_ref/refresh_mask bits). The 4 `rps` rows are a PURE ORACLE from the
pinned reference RPS table: `static av1_generate_rps_info` is not extracted
as compiled SVT in this slice (named fallback; the reference's all-intra
result is refresh mask 0xFF, primary_ref NONE 7, ref lists 0, show_frame 1).
Replayed by `test_p4_6_rps.cpp` (80 asserts), l8 P4-6 SPS/header (22 asserts)
+ `assembleFrameTu` composition (12 00 + sps(11) + 32 08 + fhdr(6) + de ad =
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

### P4 summary at `8e85786` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4` (06:29:29),
  slice 2 `03c417d` (06:57:22), slice 3 `68a919d` (07:11:08), slice 4
  `63f6f4f` (07:27:00), P4-3c `6f7fde0`, P4-6 F0 `8e85786` (2026-12-18,
  first multi-frame session). Design doc
  `docs/p4_p5_p6_design_2026-12-17.md` 2,506 lines / 2,309 non-blank /
  190,606 B at `8e85786` (2,298 / 2,114 / 177,722 B at `6f7fde0`; P4-6 F0
  +208 lines / +195 nb; P4 total design additions +792 lines / +732 nb).
  Cumulative P4 non-test src added: 4,121 nb (3,714 + 407; CLI tool +69
  more; tests +473; generator +63; tools +146; CMake +4). Docs-only commits
  between code slices: `014da79`, `5e4fab3`, `9d4a288`, `75e6b4e`, `ab1a1b9`
  - not build inputs.
- P4 slice table at `8e85786` (new row vs `6f7fde0`; the first eleven rows
  are unchanged and listed in the `63f6f4f`/`6f7fde0` summaries above):

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-6 F0 | `8e85786` | 4-frame all-intra multi-frame session: l6 `RpsHeaderState`/`rpsHeaderState`; l8 `assembleFrameTu` (SPS repeated per KEY_FRAME); l19 `encodeF0FourFrame`; session `gop_size` 0/1 + flush/EOF; CLI N>1 multi-frame; new `golden_p4rps` + pure-oracle RPS rows | 407 added (API files also -80/-16 deleted; net: pd_driver.h +20, pd_driver.cpp +24, stream_writer.h +8, .cpp +23, forced_inter_driver.h +19, .cpp +116, av1_gpu_enc.cpp +82, av1_gpu_enc.h +18 = +310 net) + CLI tool +69 | new `golden_p4rps` 6 rows / 233 B sha `d553e50c...7dff`; new `structural_f0_4frame.obu` 658 B sha `ad6a430a...668915` + `f0_4frame_recon.raw` 24,576 B sha `e80e4642...ea3a39`; 30 `.obu` + 18 raws (29+17 prior byte-identical); other six goldens diff 0; matrix 42 (A 22 / B 17 / C 3; A-22 + B-04 + B-05; doc 15,845 B / 72 / 62 sha `0D8EFDFC...`); `-F0AllIntra 64` 12/12 planes CONTENT 1:1; l6/l8/l19/cli all grew; ctest 379.07 s |

- Tests at `8e85786` (T = commit-message measured): l6_pipeline 433/433 /
  571,916 (was 432 / 571,836; +80); l8_bitstream 53/53 / 7,823 (was 51 /
  7,774; +2 cases/+49); l19_encoder 29/29 / 107,953 (was 28 / 82,607; +1
  case/+25,346); cli 12/12 / 307,431 (was 10 / 281,462; +2/+25,969); l7
  110/110 / 108,250 unchanged; full ctest 21/21 @ 379.07 s (T; author's
  clean run; Lead full run 382.22 s; 378.57 s author clean at `6f7fde0`).
- Guards at `8e85786` (Lead-verified at the commit: seven goldens diff 0
  with `golden_p4rps` 6 rows / 233 B sha `d553e50c...7dff`; 30 `.obu` + 18
  raws clean, 29 prior `.obu` + 17 prior raws byte-identical,
  `expected_primitives.txt` untouched; `-F0AllIntra 64` exit 0, 12/12
  planes CONTENT 1:1, libdav1d 4 frames = 24,576 B; matrix re-run PASS 42
  FAIL 0 SKIP 0 and matrix doc not dirty after re-run; this docs pass
  re-hashed the blobs, re-ran `-F0AllIntra 64` live (exit 0 CONTENT 1:1,
  libaom == libdav1d), compared the 29+17 prior artifacts vs `6f7fde0`, and
  checked expected_p4rps rows/sha; full ctest/matrix/l6/l8/l19/cli/golden
  generators were not re-run from an `8e85786` build): seven golden oracles
  diff 0 - GATE 442 / 920,805 B sha `8F022E82...AB7C2B`; rdo 6,615 / 672,983
  B sha `a1d5f09b...acd94885`; p2search 665 / 60,034 B; p3rd 1,154 / 118,071
  B; p4hdr 13 / 1,261 B; p4lvl 52 / 2,462 B; new p4rps 6 / 233 B sha
  `d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf`.
  Artifacts 30 `.obu` + 18 raws: new `structural_f0_4frame.obu` 658 B
  `ad6a430a...668915` (TU sizes 165/171/157/165, tile 143/149/135/143) +
  `f0_4frame_recon.raw` 24,576 B `e80e4642...ea3a39`; prior 29 `.obu` + 17
  raws unchanged (`git diff 6f7fde0 8e85786 -- src/l8_bitstream/tests/goldens`
  = the two new binaries only). Matrix doc 72 lines / 62 nb / 15,845 B sha
  `0D8EFDFC...` (+18/-14; A-22 `:35` 658 B 4 frames; B-04 `:44` 658 B 4
  frames artifact-identical; B-05 `:45` 738 B 4 frames IVF; old B-04..B-15
  -> B-06..B-17); script 460 / 440 / 28,598 B; verify_decode4 1,238 / 1,189
  / 61,490 B; matrix PASS 42 FAIL 0 SKIP 0 (A 22, B 17, C 3). Decode:
  libdav1d 4 frames = 24,576 B 12/12 planes CONTENT 1:1 ("F0 CONTENT 1:1:
  frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"); libaom-av1 null decode
  exit 0 and content decode 24,576 B 0 differing; ffprobe nb_read_frames=4.
- State at `8e85786`: first multi-frame milestone landed - a 4-frame
  all-intra stream through the real session loop, RPS table, per-frame
  header state and CLI. All-intra KEY_FRAME only (trivial F0 slot table;
  `gop_size > 1` refused); only 64x64 4:2:0 F0 committed/gated; RPS rows are
  a pure oracle (named fallback); session/CLI multi-frame works for any
  supported geometry but uncommitted; CLI single-frame outputs remain
  byte-identical; ABI version stays `0.4.0` (additive); `expected_primitives`
  untouched; 30 `.obu` + 18 raws. Remaining/handoff: F1 low-delay P (in
  flight; task-74) -> P4-4 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10
  hbd -> P4-12 RC -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against `8e85786` and
  `ab1a1b9` blobs (sizes, LF/non-blank, sha256, anchors, numstat + non-blank
  deltas, all 23 changed files, expected_p4rps rows, F0 artifact/raw hashes,
  prior-artifact diff vs `6f7fde0`, matrix doc old/new, design doc, test
  counts). Live re-runs this pass: `verify_decode4 -F0AllIntra 64` (exit 0
  CONTENT 1:1, libaom == libdav1d), `cite_check`, table audit. Not re-run:
  full ctest (T 21/21 @ 379.07 s), matrix (T PASS 42), l6/l8/l19/cli/l7 exes
  from an `8e85786` build (T/Lead measured; p3-m3k was concurrently starting
  F1 low-delay P, so worktree may turn dirty), golden generators (T; new
  p4rps byte-identical), the other decode gates. Working tree at pass start
  was clean on tracked files at `8e85786` (only pre-existing untracked
  scratch). Discrepancies: (1) commit stat 23 files +1,441/-160; non-test
  src +407 is ADDED nb, with net +310 (API files delete 80 + 16 non-blank);
  cumulative 4,121 counts added lines (3,714 + 407); CLI tool +69 more.
  (2) tests +473 added nb across 4 files (test_p4_6_rps 81, test_p4_1 96,
  test_forced_inter_driver 122, test_cli 174/-2; numstat 91, 98, 127,
  183/-2); test_cli.cpp is 1,099 / 1,051 / 49,949 B (numstat +183/-2 lines).
  (3) design P4-6 F0 delta +208 lines / +195 nb (numstat +208/-0; 2,298 ->
  2,506 lines; 2,114 -> 2,309 nb; 177,722 -> 190,606 B; brief says "207
  lines" - measured 208 LF added, 13 of them blank). (4) matrix doc +18/-14
  lines, 68 -> 72 LF, 13,960 -> 15,845 B, sha `377D4ED3...` -> `0D8EFDFC...`;
  old B-04..B-15 renumber to B-06..B-17. (5) `verify_decode4.ps1` +66 nb
  (numstat +69/-1) and `conformance_matrix.ps1` +80 nb (numstat +83/-5);
  tools +146. (6) CMake +4 added nb (src/l6_pipeline CMakeLists +2/-1,
  tools/golden_gen CMakeLists +3 lines/+2 nb). (7) `expected_p4rps.txt` is
  6 lines / 233 B (not 233 B/6 rows only): rows are 1 `sps`, 1 `fhdr`, 4
  `rps`, all ASCII+LF. (8) `-F0AllIntra 64` is the current parameter name
  (`-F0` collides case-insensitively with `$f0` in PowerShell). (9) old
  `golden_mdcore` 20 "una" rows observation remains pre-existing, ungated,
  unchanged. (10) HEAD at pass end may advance or the tree may turn dirty
  from F1 (task-74) + Lead docs edits; anchors are `git show 8e85786:<file>`
  blobs.
- P4-6 F1 landed after this snapshot at `4c8d63b`; see the P4-6 F1 subsection
  and the P4 summary at `4c8d63b` below (new `golden_p4rps_f1` 11 rows /
  435 B, F1 artifact 267 B + raw 24,576 B, 31 `.obu` + 19 raws, matrix 45,
  ctest 381.63 s; F0 rdo and the other seven goldens unchanged).

### P4-6 F1 4-frame low-delay P multi-frame session (`4c8d63b`, 2026-12-18): `golden_p4rps_f1` + F1 artifact + CDF counter reset

First real inter multi-frame encode path: a 4-frame 64x64 4:2:0 8-bit q100
low-delay P chain (frame 0 KEY_FRAME + frames 1..3 P_SLICE single reference
LAST, `primary_ref_frame` 0, `refresh_frame_context` BACKWARD, LD-CQP RPS
refresh masks 0x02/0x04/0x01, carried adapted CDFs with symbol counters reset
between frames, full-RD searched single 64x64 leaf emitted as carried
TX_MODE_SELECT syntax). Commit 34 files (28 modified + 6 new: 2 tests, 2
goldens, `main_p4rps_f1.c` + `expected_p4rps_f1.txt`), +2,181/-67 lines. All
30 prior `.obu` + 18 prior raws are byte-identical; new
`structural_f1_4frame.obu` 267 B + `f1_4frame_recon.raw` 24,576 B (totals 31
`.obu` + 19 raws); `expected_primitives.txt` untouched. EIGHT goldens diff
0: new `golden_p4rps_f1` 11 rows / 435 B sha
`624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db`, plus
GATE 920,805/442, rdo 672,983/6,615 sha `a1d5f09b...`, p2search/p3rd/p4hdr/
p4lvl/p4rps unchanged.

| file | lines / non-blank / bytes at `4c8d63b` | delta (added/deleted nb) | anchors at `4c8d63b` |
| --- | --- | --- | --- |
| `src/l6_pipeline/pd_driver.h` | 717 / 627 / 31,559 | +15/-3 nb | `refresh_frame_context` `:474`; `rpsHeaderState(..., frameEndCdfUpdateMode = 0)` `:484`; comment `:459-467` |
| `src/l6_pipeline/pd_driver.cpp` | 3,110 / 2,818 / 147,234 | +10/-2 nb | `rpsHeaderState` def `:2733` (3rd arg); `:2745` primary 0 for non-intra when mode 1 (7 intra-only); `:2746` refresh BACKWARD / DISABLED |
| `src/l8_bitstream/stream_writer.h` | 174 / 160 / 9,512 | +14/-3 nb | `FrameConfig.primaryRefFrame` `:106` default 7; `refreshFrameContextBackward` `:107` default 0; `:33`/`:104` |
| `src/l8_bitstream/stream_writer.cpp` | 400 / 380 / 18,639 | +10/-2 nb | validation `:99-100`; `pcs->refresh_frame_context` `:225`; `fh.primary_ref_frame` `:248`; pre-F1 bytes unchanged |
| `src/l7_entropy/entropy.h` | 1,043 / 935 / 54,412 | +10/-0 nb | `resetEcFrameContextCounters` `:623` |
| `src/l7_entropy/entropy.cpp` | 2,948 / 2,720 / 132,457 | +77/-0 nb | `resetEcFrameContextCounters` def `:908` (zero `cdf[nsymbs]` counters, keep adapted probability values; `cabac_context_model.c:1948-2040`) |
| `src/l7_entropy/inter_symbols.h` | 616 / 545 / 32,292 | +7/-0 nb | `resetInterFcCounters` `:614` |
| `src/l7_entropy/inter_symbols.cpp` | 1,523 / 1,366 / 63,328 | +60/-0 nb | `resetInterFcCounters` def `:189` |
| `src/l6_pipeline/inter_emission.h` | 224 / 214 / 13,717 | +14/-0 nb | `interCdfResetForKeyFrame` `:25`; `interCdfBeginFrame` `:29`; `interCdfEndCarryFrame` `:30` |
| `src/l6_pipeline/inter_emission.cpp` | 913 / 850 / 43,936 | +26/-1 nb | `loadSavedInterFc` `:67`; load `:74-76`; `interCdfResetForKeyFrame` `:896`; `interCdfBeginFrame` `:902`; `interCdfEndCarryFrame` `:906` |
| `src/l6_pipeline/pipeline.h` | 448 / 402 / 28,931 | +2/-1 nb | `encodeFrameInterQ(..., keepCdfState = false)` `:378` |
| `src/l6_pipeline/pipeline.cpp` | 4,064 / 3,827 / 213,665 | +82/-14 nb | `encodeFrameInterQ` `:3036`; `keepCdfState` `:3070`; `!keepCdfState` init `:3075`; `interCdfBeginFrame` `:3078`; `interCdfEndCarryFrame` `:3792`; single-leaf txDepth 0/1/2 carried emission |
| `src/l19_encoder/forced_inter_driver.h` | 432 / 410 / 28,403 | +52/-0 nb | `F1FrameDecision` `:380`; `LowDelayPEncoder` `:406`; `lowDelayPCreate` `:407`; `lowDelayPDestroy` `:408`; `encodeF1FourFrame` |
| `src/l19_encoder/forced_inter_driver.cpp` | 2,079 / 1,957 / 102,938 | +258/-0 nb | `LowDelayPEncoder` `:1813`; `lowDelayPCreate` `:1866`; `lowDelayPDestroy` `:1871`; `lowDelayPEncodeFrame` `:1873`; `encodeF1FourFrame` `:2034` |
| `src/l20_api/av1_gpu_enc.cpp` | 637 / 608 / 27,924 | +112/-6 nb | low-delay state `:64`; `emitLowDelayPFrame` `:139`; create refusals `:387-414`; session `:465-482`; P send `:532`; destroy `:633` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 161 / 143 / 8,163 | +18/-7 nb | `gop_size > 1` F1 contract `:36-43` |
| `tools/cli/cli_main.cpp` | 393 / 373 / 16,679 | +30/-4 nb | `--gop` docs `:24-31`; usage `:105-111`; parse `:202-205`; `lowDelayP` `:256` |
| `tools/golden_gen/main_p4rps_f1.c` | 210 / 202 / 10,917 | +202/-0 nb | pure-oracle comments `:5-42`; `f1_key_header` `:61`; `f1_inter_header` `:93`; `primary_ref` `:105`; `refresh_mask` `:106`; `refresh_frame_context` `:114` |
| `tools/golden_gen/expected_p4rps_f1.txt` | 11 / 11 / 435 | new (11 rows) | sha `624b924b...28f5db`; rows below |
| `src/l6_pipeline/tests/test_p4_6_f1_rps.cpp` | 130 / 117 / 4,856 | +117/-0 nb (new) | F1 RPS test `:47`; `generateRpsInfo` `:93`; `rpsHeaderState(..., 1)` `:100`; header projection CHECKs `:103-110` |
| `src/l7_entropy/tests/test_inter_symbols.cpp` | 2,727 / 2,651 / 133,895 | +91/-0 nb | `resetEcFrameContextCounters` + `resetInterFcCounters` test `:2643` (CDFs kept, counters zeroed) |
| `src/l8_bitstream/tests/test_p4_1_header_config.cpp` | 1,290 / 1,256 / 54,855 | +184/-0 nb | F1 low-delay headers test `:1110` (independent walk, F0/A cross-checks) |
| `src/l19_encoder/tests/test_p4_6_f1_artifact.cpp` | 227 / 213 / 9,252 | +213/-0 nb (new) | F1 artifact test `:66`; `encodeF1FourFrame` `:101`; artifact `:134`; raw `:140`; decisions `:194-226` (`txDepth` 0/1/0) |
| `tools/cli/tests/test_cli.cpp` | 1,278 / 1,223 / 58,309 | +173/-1 nb | C ABI F1 session `:1108`; CLI `--gop 4` `:1185`; `--gop` usage/refusals `:1234` |
| `tools/verify_decode4.ps1` | 1,309 / 1,257 / 65,055 | +69/-1 nb | `-F1LowDelay 64` `:172`/`:184-186`; F1 CONTENT 1:1 `:238` |
| `tools/conformance_matrix.ps1` | 497 / 475 / 31,685 | +40/-5 nb | A-23 `:115`; B-06/B-07 `:312`/`:331`/`:344`; note `:488` |
| `docs/conformance_matrix_2026-12-18.md` | 76 / 66 / 18,054 | +18/-14 nb | A-23 `:36`; B-06 `:47`; B-07 `:48`; old B-06..B-17 -> B-08..B-19; sha `0D8EFDFC...` -> `BEE90BDB...` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,677 / 2,470 / 201,695 | +171/-0 lines (+161/-0 nb) | P4-6 F1 `:2508-2677`; What landed `:2515-2591`; Measured state `:2592-2638`; Deviations `:2639-2662`; NB `:2663-2673`; Handoff `:2675-2677` |
| new binaries | binary | 2 new | `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95`; `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70` |

PORT / FINDINGS:
- F1 session (`av1_gpu_enc.cpp` + header, CLI): `gop_size > 1` is the F1
  surface ONLY - 64x64, 4:2:0, 8-bit, qp 100, 30 fps, level 0 (auto), SPS max
  <= 64x64; other configs are refused at create (`:387-414`). Same queue/
  flush/EOF contract as `gop_size == 0`; low-delay state created/destroyed
  with the session (`:465-482`, `:633`). `--gop N` (2..255) selects it
  (`tools/cli/cli_main.cpp:202-205`); without `--gop` multi-frame stays F0 all-intra
  and single-frame stays legacy `still_picture=1`. Slot table is minimal for
  single-ref LD-CQP: LAST recon + carried CDF state + DPB picture numbers +
  PdCtx (slots 1..7 hold picture numbers only; refs prune to LAST); GM
  identity, single tile, no show_existing.
- `primary_ref` / `refresh_frame_context`: `RpsHeaderState` gains
  `refresh_frame_context` (`pd_driver.h:474`); `rpsHeaderState(..., frameEnd
  CdfUpdateMode)` (`:484`, impl `:2733`) with default 0 = pre-F1 (primary 7,
  refresh DISABLED, F0 bytes unchanged) and mode 1 = reference
  `frame_end_cdf_update_mode=1`: intra-only primary 7, non-intra primary 0
  (= ref_index 0 for P_SLICE), refresh BACKWARD for all (`:2745-2746`;
  refs `pic_manager_process.c:862-868`). `FrameConfig.primaryRefFrame`
  (default 7) + `refreshFrameContextBackward` (default 0) -> `buildFramePcs`
  (`stream_writer.h:106-107`, `.cpp:225`/`:248`); pre-F1 bytes unchanged.
- CDF counter reset MANDATORY: the reference resets the `cdf[nsymbs]`
  counters before saving a reference frame's FRAME_CONTEXT
  (`packetization_process.c:764`) and reloads that state for `primary_ref !=
  NONE` (`ec_process.c:104-111`); carrying adapted CDFs without resetting
  counters failed tile decode. Ported `resetEcFrameContextCounters`
  (`entropy.h:623`, `entropy.cpp:908`) and `resetInterFcCounters`
  (`inter_symbols.h:614`, `.cpp:189`), ports of
  `svt_av1_reset_cdf_symbol_counters` (`cabac_context_model.c:1948-2040`):
  zero `cdf[nsymbs]` counters, keep adapted probability values. `InterFc` is
  a separate carrier from `EcFrameContext`, so both are carried:
  `keepCdfState` (`pipeline.h:378`/`.cpp:3036`) keeps the carried
  `EcFrameContext` and carries `InterFc` via `interCdfResetForKeyFrame`
  (`inter_emission.h:25`/`.cpp:896`) / `interCdfBeginFrame(keep)`
  (`:29`/`:902`) / `interCdfEndCarryFrame` (`:30`/`:906`) with
  `loadSavedInterFc` (`inter_emission.cpp:67`, load `:74-76`). Non-carry
  frames explicitly clear `loadSavedInterFc` so same-process A..F2 rebuilds
  can never pick up a prior F1 frame's CDF state.
- Single-leaf carried emission extended to txDepth 0/1/2 (pre-F1 hardcoded
  depth 0, `assert(carryTxDepth == 0)`): frame 2 chose txDepth 1 (four 32x32
  luma TUs) on the single 64x64 leaf; prior artifacts unchanged. `LowDelayP
  Encoder` + `encodeF1FourFrame` (`forced_inter_driver.h:380`/`:406-408`;
  `.cpp:1813`/`:1866`/`:1871`/`:1873`/`:2034`): slot state = previous
  extended recon (128-px border-replicated), carried `EcFrameContext`/
  `InterFc`, DPB picture numbers, PdCtx; keyframe on `frameIndex % gopSize
  == 0` (pinned 64x64 keyframe walk, fresh default CDFs, refresh 0xFF,
  BACKWARD); P frames run `decideInterBlock64` over the previous recon then
  `encodeFrameInterQ(keep=true)` + real `interPredictAdapter`.
- Decisions (full-RD trace frozen in the l19 F1 test, `test_p4_6_f1_artifact.cpp:194-226`): f1 chosen 1 NEWMV mv(4,-32), fullCost 90,703,390,
  fullDist 680,224, totalRate 54,982, skip 0, txDepth 0 (= dtrace9 row 0,
  artifact-A cell); f2 chosen 1 NEWMV mv(-30,32), fullCost 43,329,824,
  fullDist 261,088, totalRate 149,916, skip 0, txDepth 1; f3 chosen 1 NEWMV
  mv(2,-32), fullCost 31,387,612, fullDist 220,992, totalRate 46,903, skip 0,
  txDepth 0 (moved from mv(6,-32)/80,103,752 once frame 2's recon became
  decoder-conformant).

ORACLE `golden_p4rps_f1` (`main_p4rps_f1.c` -> `expected_p4rps_f1.txt`, 11
rows / 435 B, sha `624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c81
30eb28f5db`):
```text
sps 11 0a 09 00 00 00 02 af ff 98 30 21
khdr_f0 6 10 d9 00 00 00 40
khdr 6 10 59 00 00 00 40
ihdr_a 11 30 e0 20 00 00 43 64 00 00 02 80
rps 0 0 0 255 1 0 0 1 0 0 7 1 0 0 0 0 0 0 0
rps 1 1 1 2 1 1 0 1 0 0 0 1 0 0 0 0 0 0 0
ihdr 1 11 30 00 40 00 00 41 64 00 00 02 80
rps 2 1 1 4 1 1 0 1 0 0 0 1 1 1 1 1 1 1 1
ihdr 2 11 30 00 84 92 49 41 64 00 00 02 80
rps 3 1 1 1 1 1 0 1 0 0 0 1 2 2 2 2 2 2 2
ihdr 3 11 30 00 29 24 92 41 64 00 00 02 80
```
`khdr_f0` = committed F0 frame-0 key header; `khdr` = F1 keyframe with
BACKWARD bit (`10 59...` vs `10 d9...`); `ihdr_a` = committed artifact A
inter header; `ihdr 1/2/3` = 11-byte P headers (primary 0, refresh masks
0x02/0x04/0x01, BACKWARD; the inline `rps` rows are the pure-oracle LD-CQP
table: keyframe refresh 0xFF then P refresh 0x02/0x04/0x01 with LAST
slots 0/1/2). The `sps`/`khdr`/`ihdr` rows come from the independent generic
header walk (`svtd_p4_write_sps` + `writeFrameHeaderObu` + `wb` bits); the
`rps` rows are a pure oracle from the pinned reference LD-CQP table (named
fallback: `static av1_generate_rps_info` not extracted as compiled SVT).
Replayed by `test_p4_6_f1_rps.cpp` (117 asserts), l8 F1 headers
(`test_p4_1_header_config.cpp:1110`, 184 nb added), l19 F1 artifact test and
the CLI F1 tests.

ARTIFACT: `structural_f1_4frame.obu` 267 B sha
`14fe323bec28c850b38e6016899a7e5ab66d72198540b3e7829f49f80e162d95`; TU0 165 =
TD + SPS + OBU_FRAME key hdr 6 + tile 143; TU1 29 = TD + OBU_FRAME inter hdr
11 + tile 14; TU2 48 = 11 + 33; TU3 25 = 11 + 10. `f1_4frame_recon.raw`
24,576 B = 4 x 6,144 B sha
`6cd601cedaff1f49b04fe0656e01d04cc991c832c501e77c86cd4021aa471a70`; frame 0
recon == F0 frame-0 recon; frame 1 recon == artifact A's committed raw.
`git diff 8e85786 4c8d63b -- src/l8_bitstream/tests/goldens` = ONLY those
two binaries; totals 31 `.obu` + 19 raws; all 30 prior `.obu` + 18 prior
raws byte-identical.

RED: l6 compile `C2660` (`rpsHeaderState` 3 args) + `C2039`
(`refresh_frame_context` is not a member of `RpsHeaderState`); l8 compile
`C2039` (`refreshFrameContextBackward` / `primaryRefFrame` not members of
`bitstream::FrameConfig`); l19 compile `C2039`/`C2065`/`C2146`
(`F1FrameDecision` / `encodeF1FourFrame`); runtime l19
`REQUIRE( readFileBytes(".../structural_f1_4frame.obu", &artifact) )` is NOT
correct (artifact installed only after the stream was decode-verified 1:1).
MUTATIONS (all killed, reverted): M1 `rpsHeaderState` primary always 7: l6
F1 3 failed `CHECK(7==0)`; l19 artifact differs. M2 drop carried CDF
(`keepCdfState=false`): mutated stream 268 B; l19 `REQUIRE(268==267)`;
libdav1d decodes 18,432 B (3 frames) with 8,389 differing bytes vs encoder
raw; libaom decodes 6,144 B then rejects. M3 drop between-frame counter
reset: mutated stream 268 B; both decoders decode only 6,144 B (frame 0)
then reject; l19 `REQUIRE(268==267)`. M4 force `carryTxDepth 0` on the
single leaf: mutated stream 252 B; libdav1d 24,576 B with 1,832 differing
bytes (frame 2 1,216, frame 3 616); l19 `REQUIRE(252==267)`.

GREEN: l6 434/434 / 571,999 (+1 case/+83 asserts); l7 111/111 / 108,338
(+1/+88); l8 54/54 / 7,947 (+1/+124); l19 30/30 / 145,210 (+1/+37,257);
cli 15/15 / 357,214 (+3/+49,783); full ctest 21/21 @ 381.63 s. Decode:
`verify_decode4 -F1LowDelay 64` exit 0, 13 CONTENT 1:1 checks, `"F1 CONTENT
1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"`; ffmpeg 8.0.1 libdav1d
24,576 B = 4 frames 0 differing on all 12 planes vs `f1_4frame_recon.raw`;
`-c:v libaom-av1` identical 24,576 B 0 differing; libaom-av1 null decode
exit 0; aomdec SKIP (absent); ffprobe `nb_read_frames=4`. Matrix: `PASS 45
FAIL 0 SKIP 0` (A 23, B 19, C 3); doc regenerated +18/-14 (72 -> 76 lines;
15,845 -> 18,054 B; sha `0D8EFDFC...` -> `BEE90BDB...`): Section A +A-23
(`:36`; 267 B, 4 frames); Section B +B-06 `cli_f1_4frame_obu` (`:47`; 267 B
artifact-identical) + B-07 `cli_f1_4frame_ivf` (`:48`; 347 B = 32 + 4x12 +
267, frameCount 4), inserted after B-05 so old B-06..B-17 are renumbered
B-08..B-19. (The commit message's "B rows renumbered B-08..B-21" is off by
two: the measured doc has B-01..B-19, 19 B cells, total 45 = 23 + 19 + 3;
recorded as a discrepancy, not copied.) Script 497 / 475 / 31,685 B;
`verify_decode4.ps1` 1,309 / 1,257 / 65,055 B; `golden_p4rps_f1` reproduces
expected_p4rps_f1 byte-identically (T); all prior goldens diff 0.

DEVIATIONS / limitations: `gop_size > 1` is the F1 surface only (64x64,
4:2:0, 8-bit, qp 100, 30 fps, level 0 auto, SPS max <= 64x64); other
qp/geometry/fps/level/max configs refused at create (keyframe walk q100;
full-RD lambda = q100 `full_lambda_md[0]` 33847). Slot table is minimal for
single-reference LD-CQP (LAST recon + carried CDF state + DPB picture
numbers + PdCtx; slots 1..7 picture numbers only; refs prune to LAST); GM
identity, single tile, no show_existing. Single-leaf carried tx-type
emission covers DCT_DCT on TX_64X64/TX_32X32 (x4)/TX_16X16 (x16) as
exercised; non-DCT ext-tx shapes not exercised; chroma TX_32X32 U then V
unchanged. Frame 2 is the only txDepth-1 F1 cell; frame 3's decision
depends on frame 2 recon; still 64x64 single-tile q100 CQP only.
`golden_mdcore` 20 "una" rows observation pre-existing/ungated/unchanged;
left for the generator owner. Handoff: P4-4 multi-tile (in flight; task-76)
-> P4-7 RA (B-slice primary ref = max temporal layer, non-LAST slot table) ->
P4-9 lossless -> P4-10 HBD -> P4-12 RC -> P5 -> P6 -> P7. Design anchors: P4-6 F1 `:2508-2677`; What landed
`:2515-2591`; Measured state `:2592-2638`; Deviations `:2639-2662`; NB
`:2663-2673`; Handoff `:2675-2677`.

### P4 summary at `4c8d63b` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4`, slice 2
  `03c417d`, slice 3 `68a919d`, slice 4 `63f6f4f`, P4-3c `6f7fde0`, P4-6 F0
  `8e85786`, P4-6 F1 `4c8d63b` (2026-12-18, first inter multi-frame
  session). Design doc `docs/p4_p5_p6_design_2026-12-17.md` 2,677 lines /
  2,470 non-blank / 201,695 B at `4c8d63b` (2,506 / 2,309 / 190,606 B at
  `8e85786`; P4-6 F1 +171 lines / +161 nb; P4 total design additions +963
  lines / +893 nb). Cumulative P4 non-test src added: 4,888 nb (4,121 +
  767; CLI tool +30 more, 99 total; tests +778; generator +202 + 11 rows;
  tools +109; CMake +6). Docs-only commits between code slices: `014da79`,
  `5e4fab3`, `9d4a288`, `75e6b4e`, `ab1a1b9`, `923429c`, `5efc874` - not
  build inputs.
- P4 slice table at `4c8d63b` (new row vs `8e85786`; the first twelve rows
  are unchanged and listed in the `63f6f4f`/`6f7fde0`/`8e85786` summaries):

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-6 F1 | `4c8d63b` | 4-frame low-delay P multi-frame session: F1 session surface (`gop_size > 1`, 64x64 4:2:0 q100 30fps level 0, `--gop N` 2..255); minimal single-ref LD-CQP slot table; `primary_ref` 0 + `refresh_frame_context` BACKWARD; mandatory CDF counter resets (`resetEcFrameContextCounters`/`resetInterFcCounters`, both carriers keepCdfState/interCdfBeginFrame/EndCarryFrame); single-leaf txDepth 0/1/2 carried emission; f2 txDepth 1; new `golden_p4rps_f1` + F1 artifact | 767 added (API/stream deletions -6 on av1_gpu_enc.cpp, -7 header, etc; net: pd_driver.h +12, pd_driver.cpp +8, inter_emission.h +14, inter_emission.cpp +25, pipeline.h +1, pipeline.cpp +68, entropy.h +10, entropy.cpp +77, inter_symbols.h +7, inter_symbols.cpp +60, stream_writer.h +11, stream_writer.cpp +8, forced_inter_driver.h +52, forced_inter_driver.cpp +258, av1_gpu_enc.cpp +106, av1_gpu_enc.h +11 = +728 net) + CLI tool +30 | new `golden_p4rps_f1` 11 rows / 435 B sha `624b924b...f5db`; new `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` + `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`; 31 `.obu` + 19 raws (30+18 prior byte-identical); other seven goldens diff 0; matrix 45 (A 23 / B 19 / C 3; A-23 + B-06/B-07; old B-06..B-17 -> B-08..B-19; doc 18,054 B / 76 / 66 sha `BEE90BDB...`); `-F1LowDelay 64` 13 CONTENT 1:1 checks; l6/l7/l8/l19/cli all grew; ctest 381.63 s |

- Tests at `4c8d63b` (T = commit-message measured): l6_pipeline 434/434 /
  571,999 (+1 case/+83 asserts, was 433/571,916); l7_entropy 111/111 /
  108,338 (+1/+88, was 110/108,250); l8_bitstream 54/54 / 7,947 (+1/+124,
  was 53/7,823); l19_encoder 30/30 / 145,210 (+1 case/+37,257 asserts, was
  29/107,953); cli 15/15 / 357,214 (+3 cases/+49,783 asserts, was
  12/307,431); full ctest 21/21 @ 381.63 s (T; author's clean run; Lead full
  run 382.57 s; 382.22 s Lead full run at `8e85786`, author clean 379.07 s).
- Guards at `4c8d63b` (Lead-verified at the commit: EIGHT goldens diff 0
  with `golden_p4rps_f1` 11 rows / 435 B sha `624b924b...f5db`; 31 `.obu` +
  19 raws clean, all 30 prior `.obu` + 18 prior raws byte-identical,
  `git diff 8e85786 4c8d63b -- src/l8_bitstream/tests/goldens` = ONLY
  `structural_f1_4frame.obu` 267 B sha `14fe323b...162d95` +
  `f1_4frame_recon.raw` 24,576 B sha `6cd601ce...471a70`; `-F1LowDelay 64`
  exit 0, libdav1d 4 frames = 24,576 B 13 CONTENT 1:1 checks, libaom same 0
  differing; matrix re-run PASS 45 FAIL 0 SKIP 0 and matrix doc clean after
  re-run; this docs pass re-hashed the blobs, re-ran `-F1LowDelay 64` live
  (exit 0 CONTENT 1:1, libaom == libdav1d), compared the 30+18 prior
  artifacts vs `8e85786`, and re-read expected_p4rps_f1; full ctest/matrix/
  l6/l7/l8/l19/cli/golden generators were not re-run from a `4c8d63b`
  build): eight golden oracles diff 0 - GATE 442 / 920,805 B sha
  `8F022E82...AB7C2B`; rdo 6,615 / 672,983 B sha `a1d5f09b...acd94885`;
  p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl
  52 / 2,462 B; p4rps 6 / 233 B sha `d553e50c...`; p4rps_f1 11 / 435 B sha
  `624b924b...f5db`.
- Artifacts at `4c8d63b`: 31 `.obu` + 19 raws - new `structural_f1_4frame.obu`
  267 B sha `14fe323bec28c850b38e6016899a7e5ab66d72198540b3e7829f49f80e162d95`
  (TU0 165 = TD + SPS + OBU_FRAME key hdr 6 + tile 143; TU1 29 = TD +
  OBU_FRAME inter hdr 11 + tile 14; TU2 48 = 11 + 33; TU3 25 = 11 + 10) +
  `f1_4frame_recon.raw` 24,576 B = 4 x 6,144 B sha
  `6cd601cedaff1f49b04fe0656e01d04cc991c832c501e77c86cd4021aa471a70`; frame 0
  recon == F0 frame-0 recon; frame 1 recon == artifact A's committed raw;
  all 30 prior `.obu` + 18 prior raws byte-identical; matrix doc 76 lines /
  66 nb / 18,054 B sha `BEE90BDB...` (+18/-14): A-23 `:36` 267 B 4 frames;
  B-06 `:47` 267 B artifact-identical; B-07 `:48` 347 B = 32+4x12+267
  frameCount 4; old B-06..B-17 -> B-08..B-19; script 497 / 475 / 31,685 B;
  verify_decode4 1,309 / 1,257 / 65,055 B; matrix PASS 45 FAIL 0 SKIP 0
  (A 23, B 19, C 3); `-F1LowDelay 64` exit 0 13 CONTENT 1:1 checks ("F1
  CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact"); libdav1d
  24,576 B = 4 frames 0 differing; libaom-av1 identical 24,576 B 0
  differing; libaom null exit 0; ffprobe nb_read_frames=4.
- State at `4c8d63b`: first real inter multi-frame encode path landed -
  4-frame low-delay P chain through the session loop and CLI, with carried
  adapted CDFs, mandatory counter reset, primary_ref 0 / BACKWARD, minimal
  LAST slot table, txDepth 0/1/2 single-leaf carried emission (f2 txDepth 1).
  Bounded F1 surface: 64x64 4:2:0 8-bit qp 100 30fps level 0 SPS max <=
  64x64 only (`gop_size > 1`; other configs refused); minimal slot table;
  GM identity; single tile; no show_existing; DCT_DCT carried tx types as
  exercised; frame 2 only txDepth-1 cell; frame 3 decision depends on frame
  2 recon. ABI version stays 0.4.0 (additive); `expected_primitives`
  untouched; 31 `.obu` + 19 raws. Handoff: P4-4 multi-tile (in flight;
  task-76) -> P4-7 RA (B-slice primary ref = max temporal layer, non-LAST
  slot table) -> P4-9 lossless -> P4-10 HBD -> P4-12 RC -> P5 -> P6 -> P7.
  P4-4 multi-tile landed after this pass at `5649b5a`; see the P4-4
  subsection and the P4 summary at `5649b5a` below (new `golden_p4tile` 8
  rows / 9,934 B, tiles2/tiles4 artifacts 4,278 / 8,643 B + raws 24,576 /
  49,152 B, 33 `.obu` + 21 raws, matrix 52, ctest 382.70 s; F1 and the other
  eight goldens unchanged).
- Docs-pass verification and discrepancies: verified against `4c8d63b` and
  `5efc874` blobs (23 changed text/binary files + 6 new, design/matrix doc
  old/new, expected_p4rps_f1 11 rows, F1 artifact/raw hashes, prior-artifact
  diff vs `8e85786`, matrix row renumbering, file sizes/LF/nb, numstat +
  non-blank deltas, anchors against `git show 4c8d63b:<file>`). Live re-runs
  this pass: `verify_decode4 -F1LowDelay 64` (exit 0 CONTENT 1:1, libaom ==
  libdav1d), `cite_check`, table audit. Not re-run: full ctest (T 21/21 @
  381.63 s), matrix (T PASS 45), l6/l7/l8/l19/cli exes from a `4c8d63b`
  build (T/Lead measured; p3-m3k concurrently starting P4-4 multi-tile),
  golden generators (T; new p4rps_f1 byte-identical), other decode gates.
  Working tree at pass start was clean on tracked files at `4c8d63b` (only
  pre-existing untracked scratch). Discrepancies: (1) commit stat 34 files
  +2,181/-67; non-test src +767 is ADDED nb (net +728; API/stream deletions
  -6/-7 etc); tools/cli +30 added (net +26); cumulative 4,888 counts added
  lines (4,121 + 767); CLI tool +30 more, 99 total. (2) tests +778 added nb
  across 5 files (test_p4_6_f1_rps 117, test_inter_symbols 91, test_p4_1 184,
  test_p4_6_f1_artifact 213, test_cli 173/-1); numstat 130 new, 94, 191, 227
  new, 181/-2. (3) design P4-6 F1 +171 lines / +161 nb (numstat +171/-0;
  2,506 -> 2,677 lines; 2,309 -> 2,470 nb; 190,606 -> 201,695 B). (4) matrix
  doc +18/-14 lines, 72 -> 76 LF, 62 -> 66 nb, 15,845 -> 18,054 B, sha
  `0D8EFDFC...` -> `BEE90BDB...`; actual B rows are B-01..B-19 (A 23 / B 19
  / C 3 = 45); old B-06..B-17 -> B-08..B-19, NOT "B-08..B-21" as the commit
  message says. (5) verify_decode4 +69 added nb (numstat +73/-1? measured
  +69/-1 nb; 61,490 -> 65,055 B), conformance_matrix +40 added nb (numstat
  +47/-?; 28,598 -> 31,685 B), tools +109. (6) CMake +6 added nb
  (src/l19_encoder 1/-1, src/l20_api 1/-1, src/l6_pipeline 2/-1,
  tools/golden_gen 2/0). (7) expected_p4rps_f1.txt 11 lines / 435 B (1 sps,
  1 khdr_f0, 1 khdr, 1 ihdr_a, 4 rps, 3 ihdr; ASCII+LF). (8) `-F1LowDelay 64`
  current parameter name. (9) golden_mdcore 20 "una" rows observation
  pre-existing, ungated, unchanged. (10) HEAD at pass end may advance or
  tree may turn dirty from P4-4 multi-tile (task-76) + Lead docs edits;
  anchors are `git show 4c8d63b:<file>` blobs.

### P4-4 multi-tile keyframes (`5649b5a`, 2026-12-18): tile config/validation, `tile_info` + tile-group OBU, per-tile CDF/context walk, tiles2/tiles4 artifacts + `golden_p4tile`

First decoder-verified multi-tile AV1 streams on the generic keyframe
surface: one uniform tile group per frame in a single OBU_FRAME following the
reference packetizer, 128x128 2-tile-column and 256x128 2x2-tile q100 4:2:0
keyframes. Commit 24 files (20 text + 4 new binaries: 2 tests, 2 goldens,
`main_p4tile.c` + `expected_p4tile.txt`; 3 CMake edits), +2,185/-65 lines.
All 31 prior `.obu` + 19 prior raws are byte-identical; new
`structural_keyframe_128x128_tiles2.obu` 4,278 B + `keyframe_128x128_tiles2_
recon.raw` 24,576 B and `structural_keyframe_256x128_tiles4.obu` 8,643 B +
`keyframe_256x128_tiles4_recon.raw` 49,152 B (totals 33 `.obu` + 21 raws);
`expected_primitives.txt` untouched. NINE goldens diff 0: new
`golden_p4tile` 8 rows / 9,934 B sha
`387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331`, plus
GATE 920,805/442, rdo 672,983/6,615 sha `a1d5f09b...`, p2search/p3rd/p4hdr/
p4lvl/p4rps/p4rps_f1 unchanged.

| file | lines / non-blank / bytes at `5649b5a` | delta (added/deleted nb) | anchors at `5649b5a` |
| --- | --- | --- | --- |
| `src/l8_bitstream/stream_writer.h` | 233 / 214 / 13,243 | +58/-4 nb | tile config `:83-89`; `FrameConfig` override `:122-125`; `validateTileConfig` decl `:145`; `effectiveTileLog2` `:149`; `assembleFrameTilesObu`/`Tu` decls `:205`/`:211` |
| `src/l8_bitstream/stream_writer.cpp` | 570 / 541 / 27,095 | +186/-25 nb | `tileSizeBytesMinus1` `:61`; `validateTileConfig` def `:146`; `effectiveTileLog2` `:192`; `tileCountFor` `:200`; `buildFramePcs` `:277`/`:305-313`; `assembleFrameTilesObu` `:436` (header `:454`, size bytes `:456`, tile group `:484`, LE prefix `:491`); `assembleFrameTilesTu` `:547` |
| `src/l8_bitstream/CMakeLists.txt` | 11 / 10 / 788 | +1/-1 nb | `test_p4_4_tiles` target |
| `src/l6_pipeline/pipeline.h` | 486 / 438 / 31,602 | +36/-0 nb | `keyframeUniformTiles` `:330`; `encodeFrameKeyframeTilesQ` `:346` |
| `src/l6_pipeline/pipeline.cpp` | 4,233 / 3,994 / 220,849 | +171/-4 nb | tile origin `:2673-2674`; `hasTop`/`hasLeft` `:2681-2682`, `:2802-2803`; `keyframeUniformTiles` `:2960`; `encodeFrameKeyframeTilesQ` `:3086`; tile loop `:3104-3106`, `:3147-3148`, `:3172-3173` |
| `src/l6_pipeline/CMakeLists.txt` | 42 / 41 / 2,739 | +2/-1 nb | `test_p4_4_tiles` target |
| `src/l20_api/av1_gpu_enc.cpp` | 818 / 787 / 37,141 | +194/-15 nb | cfg tile fields `:103-104`; assemble `:146`/`:148`; `encodeKeyframeTilesGrid` `:334`; `assembleLegacyTiles` `:435`; refusals `:589-617` |
| `src/l20_api/include/cusv1/av1_gpu_enc.h` | 178 / 160 / 9,336 | +18/-1 nb | P4-4 contract `:47-60`; tail fields `:108-113`; version `:75` |
| `tools/cli/cli_main.cpp` | 443 / 422 / 19,345 | +53/-4 nb | P4-4 docs `:35-41`; `parseTiles` `:116`; usage `:155-159`; `--tiles` option `:243-248`; session cfg `:304-326` |
| `tools/golden_gen/composition.c` | 8,876 / 8,493 / 462,540 | +223/-1 nb | `svtd_p4tile_sps_payload` `:8677`; `svtd_p4tile_frame_header` `:8693`; `svtd_p4tile_write_sps` `:8782`; `svtd_p4tile_frame_obu` `:8794`; `svtd_p4tile_drive` `:8842` (8 cells `:8844-8860`) |
| `tools/golden_gen/main_p4tile.c` | 21 / 20 / 1,046 | +20/-0 nb (new) | comments `:1-18`; `main` `:19-21` |
| `tools/golden_gen/expected_p4tile.txt` | 8 / 8 / 9,934 | new (8 rows) | sha `387accfb...f7a331`; rows below |
| `tools/golden_gen/CMakeLists.txt` | 144 / 127 / 7,558 | +2/-0 nb (numstat +3/-0) | `golden_p4tile` target |
| `src/l8_bitstream/tests/test_p4_4_tiles.cpp` | 242 / 227 / 10,625 | +227/-0 nb (new) | cells `:39-47`; `validateTileConfig` table `:79`; golden replay `:154`; override/refusals `:200` |
| `src/l6_pipeline/tests/test_p4_4_tiles.cpp` | 275 / 265 / 12,558 | +265/-0 nb (new) | geometry `:109`; tile independence `:177`; standalone compare `:238-251` |
| `tools/cli/tests/test_cli.cpp` | 1,525 / 1,462 / 70,421 | +239/-0 nb | CLI/C ABI tiles `:1286`; `--tiles` usage/refusals `:1423` |
| `tools/verify_decode4.ps1` | 1,404 / 1,349 / 69,659 | +93/-1 nb | `-Tiles2`/`-Tiles4` docs `:156-171`; params `:189-190`; branch `:262-289` |
| `tools/conformance_matrix.ps1` | 590 / 562 / 38,662 | +93/-6 nb | A-24/A-25 `:118-119`; tiles rows `:445-504`; P4-4 note `:581` |
| `docs/conformance_matrix_2026-12-18.md` | 84 / 74 / 22,058 | +10/-2 nb | A-24 `:37`; A-25 `:38`; B-20..B-24 `:63`..`:67`; sha `BEE90BDB...` -> `356F6563...` |
| `docs/p4_p5_p6_design_2026-12-17.md` | 2,892 / 2,672 / 215,188 | +215/-0 lines (+202/-0 nb) | P4-4 `:2679-2892`; What landed `:2682-2778`; New artifacts `:2780-2805`; RED/mutations `:2807-2827`; Deviations `:2829-2869`; NB `:2871-2879`; GREEN `:2881-2887`; Handoff `:2889-2892` |
| new binaries | binary | 4 new | `structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f...b3a2ce`; `keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46ef...b8b8c8f`; `structural_keyframe_256x128_tiles4.obu` 8,643 B sha `fde30fbb...c7a7ef`; `keyframe_256x128_tiles4_recon.raw` 49,152 B sha `85b9a83a...f17058` |

PORT / FINDINGS:
- Tile config surface: `StreamConfig.tileColsLog2`/`tileRowsLog2` (formerly
  reserved and refused) are accepted and validated; `FrameConfig` gains the
  same pair as a per-frame override (default -1 = StreamConfig; the tile
  layout is a frame-header-only property, the SPS is unaffected). `Av1GpuCfg`
  gains `tile_cols_log2`/`tile_rows_log2` at the tail (additive, ABI stays
  0.4.0; callers zero-init); `--tiles CxR` on the CLI (power-of-two counts;
  `--tiles 1x1` and no `--tiles` both stay on the single-tile path and are
  byte-identical to the committed single-tile artifacts). 0/0 emits no
  tile-id/tile-size fields; every pre-P4-4 stream is unchanged.
- Validation (`stream_writer.cpp:146` `validateTileConfig`): port of
  `svt_av1_get_tile_limits` (`entropy_coding.c:2450-2467`; constants
  `block_structures.h:24-25` MAX_TILE_WIDTH 4096 / MAX_TILE_AREA
  4096*2304, `definitions.h:72` MAX_TILE_CNTS 128, `:373` MAX_TILE_COLS 64,
  mirrored as `HD_MAX_TILE_*` at `header_symbols.h:50-57`), `calculate_tile_
  cols`/`calculate_tile_rows` uniform count (`:2469-2535`) and the
  `set_tile_info` log2 clamps (`:2537-2579`): 4096-px max tile width,
  2304-SB max tile area (min tile count), 64x64 max tile grid, 128 tile
  count; the requested log2 pair must be the effective unclamped pair and the
  uniform spacing must yield exactly `2^cols x 2^rows` tiles. Non-power-of-
  two layouts are refused rather than mis-signalled (192x128 at 4 columns ->
  3 tiles; 1280x720 at 3/4/8 column or 3 row logs -> 6/7/10 or 6 tiles). The
  unit table also exercises the min-tile-count arm directly at the
  out-of-surface 4096x4096 / 4096x2560 frames (one tile refused, two
  accepted).
- Frame header tile info (`stream_writer.cpp:277` `buildFramePcs`): the
  landed l7 C3 tile machinery (`header_symbols.cpp:568` `writeTileInfoMaxTile`,
  `:600` `writeTileInfo`, `:685` `writeTileGroupHeader`, called at `:1269`;
  no l7 source change) is driven with the effective log2 pair
  (`HdrPcs.log2_tile_cols`/`rows` `:305-313`) and per-tile entropy coder
  sizes (`HdrPcs.ec_writer_pos`, `:312-313`). Reference `write_tile_info`
  (`entropy_coding.c:2581-2614`): uniform spacing flag 1; `tile_cols_log2`
  unary ones + terminator 0 below the max; rows likewise; then for >1 tiles
  the tile id (`tile_cnt - 1` over `cols_log2 + rows_log2` bits) and the
  2-bit `tile_size_bytes_minus_1` from the maximum NON-LAST tile size
  (`:2598-2612`; 0/1/2/3 -> 1/2/3/4 size bytes; `tileSizeBytesMinus1`
  `stream_writer.cpp:61-70`).
- Tile group layout (`stream_writer.cpp:436` `assembleFrameTilesObu`, `:547`
  `assembleFrameTilesTu`): mirrors `svt_aom_write_frame_header_av1`
  (`entropy_coding.c:3843-3918`), ONE OBU_FRAME per frame: OBU header +
  uleb payload size + frame header + [1-byte tile group header when
  tile_cnt > 1 (`write_tile_group_header` `:3765-3782`,
  `tile_start_and_end_present_flag = 0`; byte 0x00)] + tile data in raster
  order: each non-last tile prefixed by `tile_size - 1` in
  `(tile_size_bytes_minus_1 + 1)` little-endian bytes (`mem_put_varsize`
  `:32-53`, `:490-496`), the last tile raw (`:497`). No separate
  OBU_TILE_GROUP (the reference uses OBU_FRAME with one tile group for
  uniform tiles). `assembleFrameObu`/`assembleFrameTu` are the 1-tile cases
  (`:430-434`, `:540-545`); a config whose effective tile count is not 1 is
  refused (`:442`, `:550`).
- Per-tile keyframe walk (`pipeline.cpp:2960` `keyframeUniformTiles`, `:3086`
  `encodeFrameKeyframeTilesQ`): full-SB tile surface (W/H multiples of 64,
  <= 4096), uniform spacing. Each tile is coded independently into its own
  entropy writer (od_ec/pos reset) with a fresh default `EcFrameContext`
  (keyframes have `primary_ref = PRIMARY_REF_NONE`; the reference resets
  each tile's frame context), tile-local partition contexts (`pAbove`/
  `pLeft` reset) and coefficient NA resets, and tile-relative prediction
  availability: `hasTop = py > tileY0`, `hasLeft = px > tileX0`
  (`:2673-2682`, `:2802-2803`; tile origin `:3147-3148`, `:3172-3173`),
  matching reference `up_available = mi_row > tile.mi_row_start` /
  `left_available = mi_col > tile.mi_col_start` (`entropy_coding.c:4687-4688`,
  `adaptive_mv_pred.c:1058-1059`). Leaf output runs tile raster order then
  DFS tree order; recon is the full frame. Forced all-NONE 64x64 / recursive
  16x16 tree, DC_PRED luma+UV, TX_64X64/TX_32X32 (and 16x16/8x8 on the
  partial-edge tree) are unchanged from P4-3.
- Session/CLI wiring (`av1_gpu_enc.cpp:334` `encodeKeyframeTilesGrid`, `:435`
  `assembleLegacyTiles`): a non-zero tile config routes the session through
  the multi-tile walk and `assembleFrameTilesTu`; single-tile paths
  (`encodeFrameKeyframeGridQ`, `assembleFrameGridQ`, F0/F1) are untouched.
  Multi-tile is single-frame still-picture keyframes only (`gop_size == 1`,
  W/H multiples of 64): multi-frame all-intra (`gop_size == 0`) and
  low-delay P (`gop_size > 1`) with tiles are refused at create (`:589-617`;
  CLI returns exit 4 at `tools/cli/cli_main.cpp:326`), and `--tiles` with a multi-frame
  y4m or `--gop` exits 4 (pinned `tools/cli/tests/test_cli.cpp:1443-1471`). `--tiles CxR`
  requires power-of-two counts (`3x1`, `0x1`, `2x2x1`, `2` are usage errors
  exit 2; `parseTiles` `tools/cli/cli_main.cpp:116-135`); invalid layouts for a frame
  (e.g. `4x1` on 128x128, `2x1` on 64x64 or 176x144) are create errors
  exit 4. C ABI tail fields are exercised at `tools/cli/tests/test_cli.cpp:1357-1380`.
- Oracle and tests: new independent spec-order walk
  `svtd_p4tile_*` (`composition.c:8677`/`:8693`/`:8782`/`:8794`/`:8842`) +
  `main_p4tile.c` -> `golden_p4tile` / `expected_p4tile.txt` (8 rows /
  9,934 B; complete TD + SPS + OBU_FRAME streams for synthetic tiles):

| cell | bytes | grid / arm | pins |
| --- | --- | --- | --- |
| `tiles_128x128_2x1_q100` | 31 | 2x1; sizes 4/3; 1-byte prefix (`3`) | 1-byte arm, cols_log2=1 unary |
| `tiles_128x128_2x1_big_q100` | 329 | 2x1; sizes 300/3; 2-byte prefix (`299`) | 2-byte arm |
| `tiles_128x128_1x2_q100` | 329 | 1x2; sizes 300/3; 2-byte prefix | rows_log2=1 unary, 2-byte arm |
| `tiles_192x128_2x1_q100` | 332 | 2x1; sizes 300/6; 2-byte prefix | odd-SB 128+64 px columns |
| `tiles_256x128_2x2_q100` | 998 | 2x2; sizes 300/260/400/7; 2-byte prefixes | 2x2 grid, 3 prefixes, max non-last 400 |
| `tiles_256x128_2x2_small_q100` | 53 | 2x2; sizes 5/6/7/8; 1-byte prefixes | 1-byte arm on 2x2 |
| `tiles_256x128_2x1_q100` | 582 | 2x1; sizes 256/300; 2-byte prefix (`255`) | max non-last 256 -> 2-byte arm, last 300 raw |
| `tiles_256x128_2x1_edge255_q100` | 580 | 2x1; sizes 255/300; 1-byte prefix (`254`) | 255/256 boundary: 255 stays 1-byte; last excluded from max |

  Replayed by `test_p4_4_tiles.cpp` (l8): `validateTileConfig` table
  (`:79`), golden replay (`:154`), `FrameConfig` override + tile-count /
  missing-size refusals (`:200`); 3 cases / 3,343 assertions. l6
  `test_p4_4_tiles.cpp`: `keyframeUniformTiles` geometry table (`:109`) and
  the tile-independence oracle (`:177`): for seven layouts (128x128
  2x1/2x2/1x2, 192x128 2x1, 256x128 2x2/4x1/2x1) every tile's entropy bytes
  and recon region equal a standalone single-tile keyframe encode of that
  tile region; 2 cases / 308,406 assertions. `test_cli.cpp`: CLI streams ==
  committed artifacts/raws, 1x1 identity, IVF container, C ABI tile fields,
  usage/create refusal matrix; +2 cases / +181,936 assertions.
  `verify_decode4.ps1` gains `-Tiles2 64`/`-Tiles4 64`; matrix gains A-24/A-25
  and five B rows.

ORACLE / ARTIFACTS:
- `structural_keyframe_128x128_tiles2.obu`: 4,278 B sha
  `50b51a9f06b71d052d4e66e2392feaa9e9a7da7c2db3ec8aff3f847d84b3a2ce`
  (128x128 4:2:0 q100, `still_picture=1`, uniform 2x1 tiles = two 64x128
  tiles (1 SB col x 2 SB rows); cols_log2=1/rows_log2=0; tile id 1 over 1
  bit; 2-byte `tile_size_bytes_minus_1`; one 2-byte LE size-1 prefix) +
  `keyframe_128x128_tiles2_recon.raw` 24,576 B = Y 16,384 + U 4,096 + V
  4,096 sha `292a46efcb6edcafd32e10064c5a6b5a3bc52dd42d2fe45302deffdc3b8b8c8f`.
- `structural_keyframe_256x128_tiles4.obu`: 8,643 B sha
  `fde30fbbf20f10e40482c4093db2db764699f9a55f3343ee289d6c4546c7a7ef`
  (256x128 4:2:0 q100, `still_picture=1`, uniform 2x2 tiles = four 128x64
  tiles (2 SB cols x 1 SB row); cols_log2=1/rows_log2=1; tile id 3 over 2
  bits; 2-byte `tile_size_bytes_minus_1`; three 2-byte LE size-1 prefixes,
  last tile raw) + `keyframe_256x128_tiles4_recon.raw` 49,152 B = Y 32,768 +
  U 8,192 + V 8,192 sha
  `85b9a83ac869d5ea744adce6ab577d117169d77c124d788bb76d40bd89f17058`.
- `git diff 4c8d63b 5649b5a -- src/l8_bitstream/tests/goldens` = ONLY those
  four binaries; all 31 prior `.obu` + 19 prior raws byte-identical; matrix
  doc A rows 25 (A-24 `:37` 4,278 B 1 frame; A-25 `:38` 8,643 B 1 frame),
  B rows 24 (new B-20 `cli_tiles2_128x128_obu` 4,278 B artifact-identical,
  B-21 `cli_tiles4_256x128_obu` 8,643 B artifact-identical, B-22
  `cli_tiles2_128x128_ivf` 4,322 B = 32+12+4,278, B-23 `artifact_tiles2_
  128x128`, B-24 `artifact_tiles4_256x128`; B-01..B-19 unchanged).

RED / MUTATIONS:
- RED: l8 compile `C2039`/`C3861` `validateTileConfig` +
  `assembleFrameTilesTu` absent; l6 compile `C2039`/`C3861`
  `keyframeUniformTiles` absent; runtime l8 replay
  `REQUIRE(expected_p4tile.txt present)` before the oracle/golden existed.
- M1 (assembler writes the tile size-1 prefix big-endian): l8 replay 12
  assertions failed across the 2-byte-prefix rows (e.g. `CHECK(143==1)` on
  `tiles_256x128_2x2_q100`, `CHECK(0==255)` on `tiles_256x128_2x1_q100`);
  the mutated 128x128 2x1 CLI stream is still 4,278 B and BOTH real decoders
  drop the frame: libdav1d "Invalid data found when processing input", 0 B,
  exit 69; libaom-av1 "Invalid data found", 0 B, exit 69. Reverted.
- M2 (leaf64 `hasLeft = px > 0`, full-frame cross-tile prediction): l6 tile
  independence fails at tile 1 of 128x128 2x1 (`REQUIRE(2367==2365)`); the
  mutated stream decodes (24,576 B) but decoded recon differs from encoder
  recon in 12,040/24,576 bytes, first at offset 64 (= x=64, tile column
  boundary). Reverted.
- The l8 validate table and l6 geometry/oracle tests are the enumerated
  coverage for the reference limits and uniform spacing; the golden replay
  is discriminating by M1, the tile-independence oracle by M2.

GREEN / DECODE / MATRIX:
- l8 57/57 / 11,290 (+3 cases/+3,343 asserts, was 54/54 / 7,947); l6 436/436
  / 880,405 (+2 cases/+308,406 asserts, was 434/434 / 571,999); cli 17/17 /
  539,150 (+2 cases/+181,936 asserts, was 15/15 / 357,214);
  l7 111/111 / 108,338 and l19 30/30 / 145,210 unchanged; full ctest 21/21 @
  382.70 s (T; author clean; Lead full run 381.10 s); nine goldens diff
  0; `golden_mdcore` 20 "una" rows pre-existing/ungated/unchanged;
  `expected_primitives.txt` untouched.
- Decode: `verify_decode4 -Tiles2 64` and `-Tiles4 64` exit 0, 3 CONTENT 1:1
  checks each ("TILES2 CONTENT 1:1: 128x128 2 tile columns (2 tiles) (Y, U, V)
  all byte-exact"; "TILES4 CONTENT 1:1: 256x128 2x2 tiles (4 tiles) (Y, U, V)
  all byte-exact"); ffmpeg 8.0.1 libdav1d 24,576 / 49,152 B = 1 frame yuv420p
  0 differing bytes on all planes vs the committed raws; `-c:v libaom-av1`
  identical (same sizes, 0 differing); libaom null decode exit 0; aomdec
  SKIP (absent); ffprobe av1 128x128 / 256x128 yuv420p 1 frame.
- Matrix: PASS 52 FAIL 0 SKIP 0 (A 25, B 24, ST 3); doc 76 -> 84 lines, 66 ->
  74 nb, 18,054 -> 22,058 B, sha `BEE90BDB...` -> `356F6563...` (+10/-2:
  A-24 `:37`, A-25 `:38`; B-20..B-24 appended `:63`..`:67`; no renumbering of
  B-01..B-19). Script 590 / 562 / 38,662 B; `verify_decode4.ps1` 1,404 /
  1,349 / 69,659 B.

NB: non-test src +663 added nb (stream_writer.h 58, stream_writer.cpp 186,
pipeline.h 36, pipeline.cpp 171, av1_gpu_enc.h 18, av1_gpu_enc.cpp 194) +
CMake +5 + tools/cli 53 = 721; tests +731 (l6 265, l8 227, test_cli 239);
generator +251 (composition.c 223, main_p4tile.c 20, expected_p4tile.txt 8) +
8 rows; tools +186 (verify_decode4.ps1 93, conformance_matrix.ps1 93); matrix
doc +10/-2; design doc +215 lines / +202 nb; cumulative P4 non-test src
4,888 + 663 = 5,551 nb (CLI tool adds 99 + 53 = 152 more). Commit numstat
+2,185/-65 lines across 24 files (20 text + 4 binaries).

DEVIATIONS / LIMITATIONS:
- Multi-tile keyframes only: full-SB tile surface (W/H multiples of 64,
  <= 4096), uniform power-of-two tile counts, single still picture
  (`gop_size == 1`), 8-bit, 4:2:0 or mono, q1..255, existing all-NONE 64x64
  / recursive 16x16 forced keyframe tree (DC_PRED luma+UV). F0/F1 with tiles
  refused at create; F0/F1/single-tile behavior with 0/0 tiles
  byte-identical.
- No separate OBU_TILE_GROUP, no multiple tile groups, no non-uniform
  spacing (`uniform_tile_spacing_flag = 0`), no
  `tile_start_and_end_present_flag = 1`, `large_scale_tile` stays 0; the
  reference packetizer's OBU_FRAME single-tile-group layout is what is
  ported; the 1-byte tile group header appears only for >1 tiles.
- Non-power-of-two uniform layouts refused (192x128 4 cols, 1280x720 3/4/8
  col or 3 row logs); partial-edge frames (176x144, 1280x720) stay
  single-tile only; the 4096x4096 / 4096x2560 min-tile-count arm is
  unit-tested on `validateTileConfig` directly (validateStream keeps the
  SPS max area <= 2304 SB bound), so those frames are not encodable.
- `tile_size_bytes_minus_1` arms 0/1 (1-/2-byte prefixes) exercised by
  golden cells and committed artifacts; arms 2/3 (tiles >= 64 KiB) ported
  but not exercised; 255/256 boundary and last-tile exclusion pinned by
  `tiles_256x128_2x1_q100` / `_edge255_q100`.
- FrameConfig override tested in l8; session/CLI uses StreamConfig. `--tiles`
  counts must be powers of two (`3x1` usage error); 1x1 is single-tile. l6
  tile-independence depends on full-SB tiles and the per-leaf clamp being
  inactive at tile boundaries (why full-SB-only is part of the surface).
  ABI 0.4.0 additive tail fields; `golden_mdcore` observation unchanged.

HANDOFF: P4-9 lossless (in flight; task-78) -> P4-10 HBD -> P4-7 RA
(B-slice primary ref = max temporal layer, slot table for non-LAST refs) ->
P4-12 RC -> P5 -> P6 -> P7. Multi-tile beyond P4-4 (non-uniform spacing,
multiple tile groups, inter / multi-frame tiles, partial-edge tiles) remains
open.

### P4-9 keyframe lossless (`7f88cd6`, 2026-12-18; generator UB fixup `e0c4edc`): coded_lossless q0 header, ONLY_4X4 4x4 WHT walk, per-TU 4x4 intra prediction, lossless64/128/F0 artifacts + `golden_p4lossless`

First keyframe lossless path: qp 0 / `--lossless` = `coded_lossless` /
`all_lossless` q0 header + `ONLY_4X4` 4x4 WHT keyframe walk over the forced
recursive tree. 64x64 CS4 and 128x128 grid 4:2:0 keyframes + F0 2-frame
all-intra lossless committed; 64x64 mono walked. Lossless low-delay P
(`--gop`), lossless multi-tile and non-multiple-of-64 lossless are refused at
create; `--lossless` + non-zero `--qp` is a usage error (exit 2). Code commit
`7f88cd6` 24 files +1,577/-35; fixup `e0c4edc` (2 files +27/-4: composition.c
+3/-4 and the design note +24) makes the committed `golden_p4lossless`
reproducible. Union 24 files +1,604/-39 (18 text + 6 new binaries; 3 CMake
edits; `7f88cd6` 24 files +1,577/-35, `e0c4edc` 2 files +27/-4).

IMPORTANT FIXUP STORY (not hidden): the `golden_p4lossless` committed at
`7f88cd6` was UB/nondeterministic and did NOT reproduce committed
`expected_p4lossless.txt` on Lead's clean rebuild. Both WHT eob loops in
`svtd_p4lossless_drive` did `lv[q] = buf[q] / 4; if (lv[scan[q]] != 0) eob =
q + 1;` in one loop; `lv` is raster order and `scan[q]` maps scan position
to raster index, so whenever `scan[q] > q` the read hit an unwritten `lv`
slot (e.g. q=2, scan[2]=4 reads lv[4]). The author's zero-stack run hid it;
Lead's clean rebuild produced 2,429 B / 4 Compare-Object diffs
(`wht4x4_0` eob 10 then 11 across runs; `wht4x4_1` src[0]=130 vs 129 and
levels {1,0,0,0,1,...} vs {1,0,...}). A scratch stack-dirtying harness
(not committed) against the committed source reproduced the symptom
exactly; the committed expected file was already correct. `e0c4edc` fixes
both loops (+3/-4): populate all 16 `lv` entries first, then compute eob
over the initialized levels (`dq` stays `lv*4`). No change to
`expected_p4lossless.txt` (still 2,428 B / 14 rows sha
`9338ef8d...d22e11`), no change to l6/l8 tests. Verified: clean rebuild
6 consecutive runs byte-identical (6/6), stack-dirtying harness with 0xA5
and 0x5A fills byte-identical, all ten goldens diff 0, full ctest 21/21 @
379.78 s author. The earlier "ten goldens diff 0" claim at `7f88cd6` is
SUPERSEDED for the generator; `e0c4edc` is the reproducible state. Only
these two P4-9 WHT loops use `lv[scan[q]]`; the P4-4 additions have no
scan/level arrays. Design note records the fixup (`:3010-3033`).

FILE TABLE (sizes at `e0c4edc`; old at `5649b5a`): `src/l6_pipeline/pipeline.h`
511 / 463 / 33,344 B (+26/-1 lines, +26/-1 nb; old 486/438/31,602);
`pipeline.cpp` 4,397 / 4,154 / 229,288 B (+165/-1 lines, +161/-1 nb; old
4,233/3,994/220,849); `src/l20_api/include/cusv1/av1_gpu_enc.h` 181 / 163 /
9,532 B (+5/-2 nb; old 178/160/9,336); `av1_gpu_enc.cpp` 835 / 804 / 38,086 B
(+24/-7 nb; old 818/787/37,141); `tools/cli/cli_main.cpp` 452 / 432 / 19,973 B
(+20/-11 lines, +20/-10 nb; old 443/422/19,345); `src/l6_pipeline/CMakeLists.txt`
43 / 42 / 2,772 B (+2/-1 nb; old 42/41/2,739); `src/l8_bitstream/CMakeLists.txt`
12 / 11 / 832 B (+2/-1 nb; old 11/10/788); `tools/golden_gen/CMakeLists.txt`
147 / 129 / 7,693 B (+3/-0 lines, +2/-0 nb; old 144/127/7,558);
`src/l8_bitstream/tests/test_p4_9_lossless.cpp` 157 / 147 / 5,909 B (new);
`src/l6_pipeline/tests/test_p4_9_lossless.cpp` 193 / 181 / 7,317 B (new);
`tools/cli/tests/test_cli.cpp` 1,830 / 1,754 / 84,667 B (+308/-3 lines,
+295/-3 nb; old 1,525/1,462/70,421); `tools/golden_gen/composition.c`
9,145 / 8,754 / 472,967 B (+270/-0 then fixup +3/-4; net +269 lines,
cumulative nb +261: old 8,493 -> 8,754; P4-9 commit added 262 nb, fixup
+3/-4);
`main_p4lossless.c` 16 / 15 / 775 B (new); `expected_p4lossless.txt`
14 / 14 / 2,428 B (new); `tools/verify_decode4.ps1` 1,544 / 1,485 / 76,255 B
(+141/-1 lines, +137/-1 nb; old 1,404/1,349/69,659);
`tools/conformance_matrix.ps1` 675 / 645 / 46,438 B (+90/-5 lines, +88/-5 nb;
old 590/562/38,662); `docs/conformance_matrix_2026-12-18.md` 94 / 84 /
26,993 B (+12/-2; old 84/74/22,058); `docs/p4_p5_p6_design_2026-12-17.md`
3,045 / 2,813 / 224,570 B (+129/+118 P4-9, then +24/+23 fixup = +153/+141;
old 2,892/2,672/215,188); 6 new binaries (below). `src/l8_bitstream/
stream_writer.{h,cpp}` and `src/l7_entropy/*` are UNCHANGED (no l7 header
source change).

PORT / FINDINGS:
- Header (no source change): the existing quantization / uncompressed-header
  path already writes at qindex 0: `base_q_idx` 0, zero `delta_q` bits,
  `using_qmatrix` 0, segmentation 0, no `delta_q_present` / loopfilter /
  cdef / restoration / tx_mode bit, `reduced_tx_set` 1. l8 header cells pin
  `base_q_idx 0` + no tx_mode bit + nb-na == 3 bytes
  (`test_p4_9_lossless.cpp:124`); 6 `ll_hdr_*` cells replay through
  `bitstream::assembleStream` (`:106`) at q0 and differ from q100.
- WHT (`pipeline.cpp:2693` `losslessTx4x4`, `pipeline.h:322`): faithful 4x4
  WHT (`transforms.c:3369-3421` `fwht4x4` + `:3440-3451` `estimate_transform`
  lossless branch): UNIT_QUANT_FACTOR `/4` and transposed output; scan EOB;
  q0 dequant is 4 so `levels = fwht^T / 4` and the decoder inverse WHT
  (`>>2` on dq = 4*level) reconstructs the residual exactly. `losslessRecon4x4`
  (`pipeline.cpp:2710`, `pipeline.h:326`): eob 1 -> `iwht4x4_1`
  (`inv_transforms.c:2844-2873`), eob >= 2 -> `iwht4x4_16`
  (`:2783-2842`), eob 0 -> prediction only.
- KEY FINDING: lossless `ONLY_4X4` intra prediction runs PER 4x4 TU from the
  current reconstructed neighbours (including earlier TUs of the same 64x64
  block), with TU-relative availability; chroma same, U then V.
  `emitLossless4x4TU` (`pipeline.cpp:2740`) builds the 4x4 DC/UV_DC
  prediction at each TU from recon above/left/aboveLeft in place. Encoder
  recon remains byte-exact source.
- Walk (`pipeline.cpp:2781` `encodeKeyframeGridLeaf64`, lossless branch
  `:2810-2848`): partition NONE, skip 0, kf DC, uv DC cfl 0; luma 256 4x4
  TUs raster, then all U 64 TUs, then all V 64 TUs (dav1d `recon_b_intra`
  pl = 0 then pl = 1); `writeBlockCoeffs` TX_4X4, BLOCK_64X64 luma /
  BLOCK_32X32 chroma, base_q_idx 0, no tx-size/tx-type symbols. Chroma
  interleaving U/V per TU was WRONG and failed decoders (below). Geometry
  gate `keyframeLosslessGeometryValid` (`pipeline.cpp:2618`,
  `pipeline.h:318`): full-SB multiples of 64 only (64..4096; 176x144, 64x96,
  72x64, 48x48, 0x64, 4160x64 refused).
- Session/CLI: `encodeFrameKeyframeGridQ` (`pipeline.cpp:3181`) trailing
  int `lossless = 0` (`pipeline.h:328-339`); `g.lossless` guard at `:3238`
  (geometry + qindex 0); `encodeFrameKeyframeTilesQ` `:3248`. `av1_gpu_enc`
  qp 0 uses the generic grid walk (`av1_gpu_enc.cpp:726-728`: `pinned =
  isPinned64(W,H) && qp != 0`, so the pinned 64x64 walk stays qp != 0);
  refusals `:502` (qp range message), `:505-520`: lossless low-delay P
  (`gop_size > 1`), lossless multi-tile, non-multiple-of-64 geometry.
  `Av1GpuCfg.qp` doc `av1_gpu_enc.h:98` (0 = lossless), header docs `:20-23`.
  ABI stays 0.4.0 (no new fields). CLI: `--lossless` and `--qp 0` are the
  same (`--lossless` + `--qp N != 0` usage exit 2 at `tools/cli/cli_main.cpp:281-283`;
  `--lossless` sets qp 0 `:285`); `--qp` range 0..255 `:277-279`; usage
  `:139-154`, docs `:16-18`; `.obu` = TU stream (one frame, or 2-frame F0),
  `.ivf` one frame/TU (F0 two frames). P4-8 bad-cfg/qp0 expectations
  updated: qp 0 is now a valid 64x64 keyframe, -1/256 remain create errors
  (`tools/cli/tests/test_cli.cpp:483`, `:832-834`).
- Oracle: `svtd_p4lossless_drive` (`composition.c:9038`; helpers `:8902`
  `ll_fwht4x4`, `:8954` `ll_iwht4x4_16`, `:9000` `ll_iwht4x4_1`) + 6
  `ll_hdr_*` complete TD+SPS+OBU_FRAME cells (`:9047-9058`: 64x64 4:2:0 and
  mono, 128x128 4:2:0 and mono, 176x144 4:2:0 (header-only cell), superres
  12 all_lossless 0) + 8 `wht4x4_*` rows: 16 src + 16 pred + 16 levels + 1
  eob + 16 recon ints; `_0` eob 0 (zero residual), `_1` eob 1 (`iwht4x4_1`
  arm), `_2.._7` eob 16 (negative/full-range blocks; 15/16 nonzero levels on
  _2/_6, 16/16 on _3/_4/_5/_7). `expected_p4lossless.txt` 14 lines / 2,428 B
  ASCII+LF sha `9338ef8d...d22e11`; `main_p4lossless.c` 16 lines / 15 nb.
  Tests: l8 `test_p4_9_lossless.cpp` 2 cases / 156 assertions (header replay
  `:68`; coded_lossless q0 header `:124`); l6 `test_p4_9_lossless.cpp`
  3 cases / 430 assertions (WHT replay `:102`; 64/128/mono walk recon ==
  source `:160`; geometry gate `:181`). `verify_decode4.ps1` params
  `:191-193` `-Lossless64` / `-Lossless128` / `-LosslessF0`, branch
  `:265-305`/`:345-396`; matrix A-26..A-28 (`conformance_matrix.ps1:123-125`),
  B-25..B-30 (`:512-588`).

GOLDEN `golden_p4lossless` (14 rows / 2,428 B, ASCII+LF): 6 `ll_hdr_*` +
8 `wht4x4_*`; row contents: `ll_hdr_64x64_420_q0` 20 B, `ll_hdr_64x64_mono_q0`
19 B, `ll_hdr_128x128_420_q0` 23 B, `ll_hdr_128x128_mono_q0` 20 B,
`ll_hdr_176x144_420_q0` 22 B, `ll_hdr_128x128_sr12_q0` 21 B; WHT rows as
above. Replay only; expected file correct before and after fixup.

ARTIFACTS / DECODE / MATRIX:
- `structural_keyframe_lossless_64.obu` 601 B sha
  `1c3c04664d8d4ad0b6d271c5624b99541e062f5fe8ea007c8dac29cbafb0364a` +
  `keyframe_lossless_64_recon.raw` 6,144 B sha
  `5a2b2f658642ac57bc08843e2cf92c1643cc90eeaf34c8f87217f439580a22f7`
  (64x64 CS4 4:2:0; `--lossless` == `--qp 0`; recon == source).
- `structural_keyframe_lossless_128.obu` 9,884 B sha
  `815e9e3a0236079130cdf9d1f13981abf0ba49c008b3c9d8c0788e797013d860` +
  `keyframe_lossless_128_recon.raw` 24,576 B sha
  `efc717cd00f39909c9bb9bbfa09d908884599056873ed0290077c4979d51f9ec`
  (128x128 grid 4:2:0; `--qp 0`; recon == source).
- `structural_f0_lossless_2frame.obu` 3,134 B sha
  `ebc30cc909ded0ea04e9713cb6f49c8f60ba8528b4737f8fa9ed34f28d378615` +
  `f0_lossless_2frame_recon.raw` 12,288 B sha
  `c8e23c742566300c42f9634ed2d31629274189abcdbcf16272a28e78679ffc08`
  (F0 2-frame all-intra: frame 0 CS4 64x64, frame 1 grid 64x64; both q0
  lossless keyframes, `still_picture=0`; recon == 2 source frames).
- Totals 36 `.obu` + 24 raws; `git diff 5649b5a e0c4edc --
  src/l8_bitstream/tests/goldens` = ONLY the 6 new binaries; all 33 prior
  `.obu` + 21 prior raws byte-identical; `expected_primitives.txt` untouched.
- Decode: ffmpeg 8.0.1 libdav1d AND libaom-av1 exit 0, 0 differing bytes vs
  source/recon on every plane/frame (64: 6,144 B; 128: 24,576 B; F0: 12,288
  B); `verify_decode4 -Lossless64 64` / `-Lossless128 128` / `-LosslessF0 64`
  exit 0, 3 plane CONTENT 1:1 + 1 group line each for 64/128 ("LOSSLESS64
  CONTENT 1:1: 64x64 lossless keyframe (q0, ONLY_4X4 WHT; Y/U/V == source)
  (Y, U, V) all byte-exact"; "LOSSLESS128 CONTENT 1:1: 128x128 lossless
  keyframe (q0, ONLY_4X4 WHT; Y/U/V == source) (Y, U, V) all byte-exact");
  F0: 6 plane CONTENT 1:1 + 1 group line ("F0 LOSSLESS CONTENT 1:1: frames 0
  and 1 (Y, U, V) all byte-exact (== source)"); matrix rows count 4 / 4 / 7
  CONTENT 1:1 checks accordingly. ffprobe yuv420p.
- Matrix: PASS 61 FAIL 0 SKIP 0 (A 28 / B 30 / ST 3); doc 84 -> 94 lines,
  74 -> 84 nb, 22,058 -> 26,993 B, sha `356F6563...` -> `DB6C42E4...`
  (+12/-2): A-26 `:39` 601 B 1 frame, A-27 `:40` 9,884 B 1 frame, A-28 `:41`
  3,134 B 2 frames; B-25 `:71` cli_lossless_64_obu 601 B artifact-identical,
  B-26 `:72` cli_lossless_128_obu 9,884 B artifact-identical, B-27 `:73`
  artifact_lossless_64, B-28 `:74` artifact_lossless_128, B-29 `:75`
  cli_f0_lossless_2frame_obu 3,134 B artifact-identical, B-30 `:76`
  artifact_f0_lossless_2frame; B-01..B-24 unchanged (appended, no
  renumbering); P4-9 note `:93`; no B IVF row for the F0 lossless cell
  (test_cli checks IVF exit 0). Script 675 / 645 / 46,438 B; verify_decode4
  1,544 / 1,485 / 76,255 B.

RED / MUTATIONS (P4-9):
- compile RED: `C2660 encodeFrameKeyframeGridQ` 20 args (new trailing
  `lossless`), `C2039` `losslessTx4x4` / `losslessRecon4x4` /
  `keyframeLosslessGeometryValid` before the helpers landed.
- decoder, first complete lossless encoder (chroma interleaved U/V per TU;
  reference lossless driver order is `av1_encode_tx_coef_y` then
  `av1_encode_tx_coef_uv` per block; decoders read pl = 0 then pl = 1):
  libdav1d 64x64 diff 4,064/6,144 first at 4; libaom-av1 "Corrupt frame
  detected" / "Failed to decode tile data", exit 69, 0 B.
- decoder, after U-then-V chroma ordering: both decoders exit 0 with
  6,144/24,576 B but libdav1d diff 64 = 3,024/6,144, 128 = 24,407/24,576,
  first at 4; libdav1d and libaom agree (entropy stream valid; predicted
  content diverged). Isolated TU probes (llt0/llt1/llt16/llt88/llt60)
  showed reconstructed gradients after an isolated nonzero TU, proving
  per-TU intra prediction from current recon; per-TU `emitLossless4x4TU`
  then gave 0 differing bytes on both decoders.
- mutations: M1 (l7 `coded_lossless` tx_mode gate removed -> extra bit)
  kills l8 P4-9 replay `REQUIRE(gotN == n)` 21 == 20 and header delta 2 vs 3
  (2 failed); M2 (l6 WHT `/4` removed) kills l6 P4-9 2 failed cases / 131
  assertions (golden levels + recon diffs up to 4,066/4,096 bytes); both
  reverted before GREEN.

FIXUP RED / VERIFICATION (`e0c4edc`):
- RED (before fix, committed `7f88cd6` source): Lead clean rebuild stdout
  2,429 B / 14 lines vs expected 2,428 B; Compare-Object 4 diffs on
  `wht4x4_0` and `wht4x4_1`; two runs gave `wht4x4_0` eob 10 then 11;
  `wht4x4_1` src[0]=130 vs 129, levels {1,0,0,0,1,0,0,0,1,0,0,0,1,0,0,0}
  vs {1,0,...,0}. Scratch stack-dirtying harness reproduced 2,429 B, eob 11
  and the `wht4x4_1` row; expected file was already correct.
- FIX: both loops populate all 16 `lv` first then compute eob (+3/-4).
- VERIFY: clean rebuild 6/6 runs byte-identical to expected; 0xA5 and 0x5A
  dirty-stack harness now byte-identical (symptom gone, not hidden); ten
  goldens diff 0; l8 59/59 / 11,446, l6 439/439 / 880,835, cli 20/20 /
  684,419 unchanged; full ctest 21/21 @ 379.78 s author; pattern scan only
  these two loops use `lv[scan[q]]`; no expected file regenerated.

GREEN at `7f88cd6` (and unchanged at `e0c4edc`): l8 59/59 / 11,446 (+2 cases
/+156 assertions, was 57/57 / 11,290); l6 439/439 / 880,835 (+3/+430, was
436/436 / 880,405); cli 20/20 / 684,419 (+3 cases/+145,269, was 17/17 /
539,150); l7 111/111 / 108,338 and l19 30/30 / 145,210 unchanged; full ctest
21/21 @ 378.26 s author clean / 382.29 s Lead full run at `7f88cd6`; fixup
`e0c4edc` ctest 21/21 @ 379.78 s author; ten goldens diff 0.

NB: non-test src added nb 216 (l20 29 = av1_gpu_enc.cpp 24 + header 5; l6 187
= pipeline.cpp 161 + pipeline.h 26); CMake added nb 6 / deleted 2 (net 4:
l6 2/1, l8 2/1, golden_gen 2/0); tools/cli added 20 / deleted 10 (net 10);
216 + 6 + 20 = 242 added nb. Tests added nb 623 (l8 147, l6 181, test_cli
295) / deleted 3. Generator added nb 290 (composition.c cumulative 261,
main_p4lossless.c 15, expected_p4lossless.txt 14) + 14 rows; the fixup's
+3/-4 is inside the cumulative composition 261 (P4-9 commit alone 262).
Tools +225 added nb (verify_decode4 137, conformance matrix 88) / deleted
6; matrix doc +12/-2; design +153 lines / +141 nb (P4-9 +129/+118, fixup
+24/+23, +9,382 B). Slice total added nb 1,533 = 216 + 6 + 20 + 623 + 290
+ 225 + 12 + 141; added lines 1,604 = 1,533 nb + 71 blank; deleted lines
39 (33 non-blank + 6 blank); `7f88cd6` 24 files +1,577/-35, `e0c4edc` 2
files +27/-4; union 24 files +1,604/-39. Cumulative P4 non-test src
5,551 + 216 = 5,767 nb (or 5,793 with CMake added 6 + CLI added 20; the
7f88cd6 message's +244 / 5,795 double-counts the CMake net 4 inside "l6
pipeline 191" and counts CMake as net 4 instead of added 6; see
discrepancies below).

DEVIATIONS / limitations: full-RD lossless inter (`--gop`) NOT wired
(low-delay P create refuses qp 0; F0 multi-frame lossless keyframes work);
lossless multi-tile refused; lossless restricted to full-SB multiple-of-64
keyframes (no partial-edge lossless, no 16x16/8x8 lossless leaf partitions,
no committed lossless mono artifact - 64x64 mono walked only); qindex 0 and
8-bit only; HBD lossless, RC lossless, lossless film-grain/restoration open
(P4-10/P4-12/P5/P6/P7); `--lossless` == `--qp 0`; encoded streams are
decoder-conformant but use our forced tree; `expected_primitives` untouched;
36 `.obu` + 24 raws. Handoff: P4-10a 10-bit keyframe (task-80, in flight) ->
P4-10b -> P4-7 RA (B-slice primary ref = max temporal layer, non-LAST slot
table) -> P4-12 RC -> P5 -> P6 -> P7. Design anchors: P4-9 `:2894-3045`;
Scope/header/WHT `:2896-2924`; Walk `:2925-2951`; Artifacts `:2952-2971`;
Tools/tests `:2972-2980`; RED `:2981-3002`; GREEN `:3003-3008`; Fixup
`:3010-3033`; Deviations `:3034-3041`; Design notes `:3042-3045`.

### P4 summary at `5649b5a` (docs pass; 2026-12-18)

- Slices: P4-1 `56afbc2`, P4-8 `58afb59`, P4-11 `4ccbca6`, P4-2 `b13fa88`,
  P4-3 `4d79008`, P4-3 tail `fbd3866`, P4-3b slice 1 `c1d6ca4`, slice 2
  `03c417d`, slice 3 `68a919d`, slice 4 `63f6f4f`, P4-3c `6f7fde0`, P4-6 F0
  `8e85786`, P4-6 F1 `4c8d63b`, P4-4 multi-tile `5649b5a` (2026-12-18, first
  multi-tile keyframe streams). Design doc
  `docs/p4_p5_p6_design_2026-12-17.md` 2,892 lines / 2,672 non-blank /
  215,188 B at `5649b5a` (2,677 / 2,470 / 201,695 B at `4c8d63b`; P4-4
  +215 lines / +202 nb; P4 total design additions +1,178 lines / +1,095 nb).
  Cumulative P4 non-test src added: 5,551 nb (4,888 + 663; CLI tool +53 more,
  152 total; tests +1,509; generator +251 + 8 rows on top of +202 + 11 rows;
  tools +186 on top of +109; CMake +5 on top of +6). Docs-only commits
  between P4-6 F1 and P4-4: `94563a9`, `00f0455` - not build inputs.
- P4 slice table at `5649b5a` (new row vs `4c8d63b`; the first thirteen rows
  are unchanged and listed in the `63f6f4f`/`6f7fde0`/`8e85786`/`4c8d63b`
  summaries):

| slice | commit | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- |
| P4-4 | `5649b5a` | multi-tile keyframes: `StreamConfig`/`FrameConfig` tile log2 pair + `Av1GpuCfg` tail fields + CLI `--tiles CxR`; `validateTileConfig` port (`get_tile_limits` + `set_tile_info` clamps + uniform count); `write_tile_info` bits + `HdrPcs.ec_writer_pos`; single-OBU_FRAME tile group with 1-byte 0x00 group header and LE size-1 prefixes for non-last tiles; per-tile fresh CDFs + tile-local partition/NA contexts + tile-relative prediction availability; `encodeKeyframeTilesGrid`/`assembleLegacyTiles`; new `golden_p4tile` 8 rows + tiles2/tiles4 artifacts | 663 added (stream_writer.h +58, stream_writer.cpp +186, pipeline.h +36, pipeline.cpp +171, av1_gpu_enc.h +18, av1_gpu_enc.cpp +194; CMake +5; tools/cli +53 = 721 incl. CMake/CLI) | new `golden_p4tile` 8 rows / 9,934 B sha `387accfb...f7a331`; new `structural_keyframe_128x128_tiles2.obu` 4,278 B sha `50b51a9f...b3a2ce` + `keyframe_128x128_tiles2_recon.raw` 24,576 B sha `292a46ef...b8b8c8f`; new `structural_keyframe_256x128_tiles4.obu` 8,643 B sha `fde30fbb...c7a7ef` + `keyframe_256x128_tiles4_recon.raw` 49,152 B sha `85b9a83a...f17058`; 33 `.obu` + 21 raws (31+19 prior byte-identical); other eight goldens diff 0; matrix 52 (A 25 / B 24 / ST 3; A-24/A-25 + B-20..B-24; doc 84 / 74 / 22,058 B sha `356F6563...`); `-Tiles2 64`/`-Tiles4 64` 3 CONTENT 1:1 checks each; l6/l8/cli grew; ctest 382.70 s |

- Tests at `5649b5a` (T = commit-message measured): l6_pipeline 436/436 /
  880,405 (+2 cases/+308,406 asserts, was 434/571,999); l8_bitstream 57/57 /
  11,290 (+3/+3,343, was 54/7,947); cli 17/17 / 539,150 (+2/+181,936, was
  15/357,214); l7_entropy 111/111 / 108,338 and l19_encoder 30/30 / 145,210
  unchanged; full ctest 21/21 @ 382.70 s (T; author clean; Lead
  full run 381.10 s).
- Guards at `5649b5a` (Lead-verified at the commit: NINE goldens diff 0 with
  `golden_p4tile` 8 rows / 9,934 B sha `387accfb...f7a331`; 33 `.obu` + 21
  raws clean, all 31 prior `.obu` + 19 prior raws byte-identical,
  `git diff 4c8d63b 5649b5a -- src/l8_bitstream/tests/goldens` = ONLY the
  four new binaries; `-Tiles2 64`/`-Tiles4 64` exit 0, 3 CONTENT 1:1 checks
  each, libdav1d 24,576 / 49,152 B = 1 frame 0 differing, libaom same 0
  differing; matrix re-run PASS 52 FAIL 0 SKIP 0 and matrix doc clean after
  re-run; this docs pass re-hashed the blobs, re-ran `-Tiles2 64` and
  `-Tiles4 64` live (both exit 0 CONTENT 1:1, libaom == libdav1d), compared
  the 31+19 prior artifacts vs `4c8d63b`, and re-read expected_p4tile; full
  ctest/matrix/l6/l8/cli/golden generators were not re-run from a `5649b5a`
  build): `golden_p4tile` 8 rows / 9,934 B sha
  `387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331` (cells
  in the P4-4 subsection above). Other eight goldens diff 0: GATE 442 /
  920,805 B sha `8F022E82...`; rdo 6,615 / 672,983 B sha `a1d5f09b...`;
  p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 / 1,261 B; p4lvl
  52 / 2,462 B; p4rps 6 / 233 B sha `d553e50c...`; p4rps_f1 11 / 435 B sha
  `624b924b...`.
- Artifacts at `5649b5a`: 33 `.obu` + 21 raws - new
  `structural_keyframe_128x128_tiles2.obu` 4,278 B sha
  `50b51a9f06b71d052d4e66e2392feaa9e9a7da7c2db3ec8aff3f847d84b3a2ce` +
  `keyframe_128x128_tiles2_recon.raw` 24,576 B sha
  `292a46efcb6edcafd32e10064c5a6b5a3bc52dd42d2fe45302deffdc3b8b8c8f`; new
  `structural_keyframe_256x128_tiles4.obu` 8,643 B sha
  `fde30fbbf20f10e40482c4093db2db764699f9a55f3343ee289d6c4546c7a7ef` +
  `keyframe_256x128_tiles4_recon.raw` 49,152 B sha
  `85b9a83ac869d5ea744adce6ab577d117169d77c124d788bb76d40bd89f17058`; all 31
  prior `.obu` + 19 prior raws byte-identical; matrix doc 84 lines / 74 nb /
  22,058 B sha `356F6563...` (+10/-2): A-24 `:37` 4,278 B 1 frame, A-25 `:38`
  8,643 B 1 frame; B-20 `:63` 4,278 B artifact-identical, B-21 `:64` 8,643 B
  artifact-identical, B-22 `:65` 4,322 B = 32+12+4,278, B-23 `:66`, B-24
  `:67`; B-01..B-19 unchanged; script 590 / 562 / 38,662 B; verify_decode4
  1,404 / 1,349 / 69,659 B; matrix PASS 52 FAIL 0 SKIP 0 (A 25, B 24, ST 3);
  `-Tiles2 64`/`-Tiles4 64` exit 0 3 CONTENT 1:1 checks each; libdav1d
  24,576 / 49,152 B = 1 frame 0 differing; libaom-av1 identical 0 differing;
  libaom null exit 0; ffprobe av1 128x128 / 256x128 yuv420p 1 frame.
- State at `5649b5a`: first decoder-verified multi-tile AV1 streams landed -
  uniform power-of-two tiles on the generic full-SB keyframe surface, one
  OBU_FRAME tile group with LE size-1 prefixes for non-last tiles, per-tile
  fresh CDFs and tile-local contexts/prediction availability, through the
  session and CLI (`--tiles`). Bounded surface: keyframes only, full-SB
  (W/H multiples of 64, <= 4096), uniform power-of-two, single still picture
  (`gop_size == 1`), 8-bit, 4:2:0/mono, q1..255, existing forced tree; F0/F1
  with tiles refused; no separate OBU_TILE_GROUP / multiple tile groups /
  non-uniform spacing; non-pow2 layouts refused; partial-edge frames stay
  single-tile; prefix arms 2/3 ported not exercised; 4096x4096/4096x2560
  unit-tested only. ABI stays 0.4.0 additive; `expected_primitives`
  untouched; 33 `.obu` + 21 raws. Handoff: P4-9 lossless (in flight;
  task-78) -> P4-10 HBD -> P4-7 RA (B-slice primary ref = max temporal
  layer, non-LAST slot table) -> P4-12 RC -> P5 -> P6 -> P7; multi-tile
  beyond P4-4 open.
- Docs-pass verification and discrepancies: verified against `5649b5a` and
  `00f0455` blobs (24 changed files incl. 4 new binaries; sizes/LF/nb,
  sha256, anchors against `git show 5649b5a:<file>`, numstat + non-blank
  deltas, expected_p4tile rows/cells, new artifact/raw hashes, prior-artifact
  diff vs `4c8d63b`, matrix row layout, design doc range). Live re-runs this
  pass: `verify_decode4 -Tiles2 64` and `-Tiles4 64` (both exit 0 CONTENT 1:1,
  libaom == libdav1d), `cite_check`, table audit. Not re-run: full ctest
  (T 21/21 @ 382.70 s author clean; Lead full run 381.10 s), matrix (T PASS 52; Lead re-ran PASS 52), l6/l8/cli
  exes from a `5649b5a` build, golden generators (T; new p4tile
  byte-identical), other decode gates. Working tree at pass start was clean
  on tracked files at `5649b5a` (only pre-existing untracked scratch; p3-m3k
  concurrently starting P4-9 lossless in src/ + tools/ + design doc).
  Discrepancies: (1) commit stat 24 files +2,185/-65 lines; non-test src +663
  is ADDED nb (stream_writer.h 58, stream_writer.cpp 186, pipeline.h 36,
  pipeline.cpp 171, av1_gpu_enc.h 18, av1_gpu_enc.cpp 194); CMake +5 added nb
  (l6 +2/-1, l8 +1/-1, golden_gen +2/-0; numstat +6/-2, one blank added line
  in golden_gen CMakeLists); tools/cli +53 added nb (numstat +54/-4); 721 =
  663 + 5 + 53; cumulative 5,551 counts added lines (4,888 + 663); CLI tool
  +53 more, 152 total. (2) tests +731 added nb across 3 files (l6 265, l8
  227, test_cli 239); numstat added 275/242/247 lines. (3) design P4-4 +215
  lines / +202 nb (numstat +215/-0; 2,677 -> 2,892 lines; 2,470 -> 2,672 nb;
  201,695 -> 215,188 B) - brief/design NB line says "+201"; measured +202.
  (4) matrix doc +10/-2, 76 -> 84 LF, 66 -> 74 nb, 18,054 -> 22,058 B, sha
  `BEE90BDB...` -> `356F6563...`; A-24/A-25 + B-20..B-24 appended, no
  renumbering of B-01..B-19. (5) verify_decode4 +93 added nb (numstat
  +96/-1; 65,055 -> 69,659 B), conformance_matrix +93 added nb (numstat
  +99/-6; 31,685 -> 38,662 B), tools +186. (6) generator +251 added nb
  (composition.c 223, main_p4tile.c 20, expected_p4tile.txt 8; numstat
  +229/-1, +21/0, +8/0; +8 rows); composition.c +229 numstat / +223 nb.
  (7) expected_p4tile.txt 8 lines / 9,934 B ASCII+LF, 8 cells; row byte
  fields 31/329/329/332/998/53/582/580. (8) `-Tiles2 64`/`-Tiles4 64` current
  parameter names. (9) `golden_mdcore` 20 "una" rows observation
  pre-existing, ungated, unchanged. (10) slice total added nb 2,101 (663 +
  5 + 53 + 731 + 251 + 186 + 10 + 202) vs design NB "+2,100" (off by one, the
  design +201 vs +202); deleted nb 65 matches numstat -65; numstat +2,185 =
  2,101 nb + 84 blank added lines. (11) HEAD at pass end may advance or tree
  may turn dirty from P4-9 lossless (task-78) + Lead docs edits; anchors are
  `git show 5649b5a:<file>` blobs.

### P4 summary at `e0c4edc` (P4-9 lossless `7f88cd6` + generator UB fixup; docs pass 2026-12-18)

- Slices: the fourteen `5649b5a` slices (see the P4 summary at `5649b5a`) plus
  P4-9 keyframe lossless `7f88cd6` (2026-12-18) and the generator UB fixup
  `e0c4edc` (composition.c `svtd_p4lossless_drive` WHT eob + design note).
  Design doc `docs/p4_p5_p6_design_2026-12-17.md` 3,045 lines / 2,813
  non-blank / 224,570 B at `e0c4edc` (3,021 / 2,790 / 223,026 B at `7f88cd6`;
  2,892 / 2,672 / 215,188 B at `5649b5a`; P4-9 +129 lines / +118 nb, fixup
  +24 lines / +23 nb, +9,382 B; P4 total design additions +1,331 lines /
  +1,236 nb). Cumulative P4 non-test src added: 5,767 nb (5,551 + 216; l20
  29 + l6 187; CLI tool +20 more = 172 total; tests +623; generator +290 +
  14 rows on top of +251 + 8 rows; tools +225 on top of +186; CMake added 6
  / deleted 2 on top of +5). Docs-only commits between P4-4 and P4-9:
  `023de87` (P4-4 provenance; docs-p4b) - not a build input.
- P4 slice table rows added since `5649b5a`:

| slice | commit | timestamp | scope | non-test nb | oracle / artifact delta |
| --- | --- | --- | --- | --- | --- |
| P4-9 | `7f88cd6` | 2026-12-18 10:05:24 -0500 | keyframe lossless: coded_lossless q0 header (no l7 source change), ONLY_4X4 4x4 WHT walk over the forced tree, per-TU 4x4 intra prediction (from current recon, U then V), 64x64/128x128 keyframes + F0 2-frame; lossless P / multi-tile / non-multiple-of-64 refused; `--lossless` == `--qp 0` | 216 added (l20 29, l6 187; CMake +6 added / -2 deleted; tools/cli +20 added / -10 deleted) | new `golden_p4lossless` 14 rows / 2,428 B sha `9338ef8d...d22e11` (fixup `e0c4edc` makes it reproducible); new lossless64 601 B + raw 6,144 B, lossless128 9,884 B + raw 24,576 B, F0 lossless 3,134 B + raw 12,288 B; 36 `.obu` + 24 raws; matrix 61 (A 28 / B 30 / ST 3; doc 94 / 84 / 26,993 B sha `DB6C42E4...`); `-Lossless64 64`/`-Lossless128 128`/`-LosslessF0 64` exit 0 |
| P4-9 fixup | `e0c4edc` | 2026-12-18 10:15:56 -0500 | deterministic WHT eob in `golden_p4lossless` (uninitialized `lv[scan[q]]` reads in both loops); design note +24 records the superseded diff-0 claim | generator only (+3/-4 composition.c; no src/test/tools) | expected_p4lossless.txt unchanged (2,428 B / 14 rows sha `9338ef8d...d22e11`); clean rebuild 6/6 byte-identical, 0xA5/0x5A dirty-stack harness byte-identical; ten goldens diff 0; ctest 21/21 @ 379.78 s author |

- Tests at `7f88cd6` (T = commit-message measured; unchanged at `e0c4edc`):
  l8_bitstream 59/59 / 11,446 (+2 cases/+156 assertions, was 57/57 / 11,290);
  l6_pipeline 439/439 / 880,835 (+3/+430, was 436/436 / 880,405); cli 20/20
  / 684,419 (+3 cases/+145,269, was 17/17 / 539,150); l7_entropy 111/111 /
  108,338 and l19_encoder 30/30 / 145,210 unchanged; full ctest 21/21 @
  378.26 s author clean / 382.29 s Lead full run at `7f88cd6`; fixup at
  `e0c4edc` 21/21 @ 379.78 s author (only generator + design changed).
- Guards at `e0c4edc` (Lead-verified at the fixup: TEN goldens diff 0 with
  new `golden_p4lossless` 14 rows / 2,428 B sha
  `9338ef8dab6b7b74223b0618a1a53c6a209129880a4cad41226c900c76d22e11`,
  reproducible on clean rebuild (6/6) and both dirty-stack fills; GATE 442 /
  920,805 B sha `8F022E82...` untouched; rdo 6,615 / 672,983 B sha
  `a1d5f09b...`; p2search 665 / 60,034 B; p3rd 1,154 / 118,071 B; p4hdr 13 /
  1,261 B; p4lvl 52 / 2,462 B; p4rps 6 / 233 B sha `d553e50c...`; p4rps_f1 11
  / 435 B sha `624b924b...`; p4tile 8 / 9,934 B sha `387accfb...`; 36 `.obu`
  + 24 raws clean; `git diff 5649b5a e0c4edc -- src/l8_bitstream/tests/
  goldens` = ONLY the 6 new binaries; all 33 prior `.obu` + 21 prior raws
  byte-identical; expected_primitives untouched; matrix PASS 61 FAIL 0 SKIP 0
  (A 28 / B 30 / ST 3) and matrix doc clean after re-run; this docs pass
  re-hashed the blobs, re-ran `-Lossless64 64` / `-Lossless128 128` /
  `-LosslessF0 64` live (all exit 0, 3 plane CONTENT 1:1 + group line for
  64/128; 6 plane + group for F0; libaom == libdav1d), compared the 33+21
  prior artifacts vs `5649b5a`, and re-read expected_p4lossless; full
  ctest/matrix/l6/l8/cli/golden generators were not re-run from an
  `e0c4edc` build): `golden_p4lossless` 14 rows / 2,428 B sha
  `9338ef8d...d22e11` (rows in the P4-9 subsection above). Fixup RED: Lead
  clean rebuild 2,429 B / 14 lines vs expected 2,428 B, Compare-Object 4
  diffs on `wht4x4_0` (eob 10 then 11) and `wht4x4_1` (src[0]=130 vs 129);
  author zero-stack run had hidden it; 0xA5/0x5A harness reproduced; fixed
  loops now 6/6 + harness byte-identical.
- Artifacts at `e0c4edc`: 36 `.obu` + 24 raws - new
  `structural_keyframe_lossless_64.obu` 601 B sha
  `1c3c04664d8d4ad0b6d271c5624b99541e062f5fe8ea007c8dac29cbafb0364a` +
  `keyframe_lossless_64_recon.raw` 6,144 B sha
  `5a2b2f658642ac57bc08843e2cf92c1643cc90eeaf34c8f87217f439580a22f7`; new
  `structural_keyframe_lossless_128.obu` 9,884 B sha
  `815e9e3a0236079130cdf9d1f13981abf0ba49c008b3c9d8c0788e797013d860` +
  `keyframe_lossless_128_recon.raw` 24,576 B sha
  `efc717cd00f39909c9bb9bbfa09d908884599056873ed0290077c4979d51f9ec`; new
  `structural_f0_lossless_2frame.obu` 3,134 B sha
  `ebc30cc909ded0ea04e9713cb6f49c8f60ba8528b4737f8fa9ed34f28d378615` +
  `f0_lossless_2frame_recon.raw` 12,288 B sha
  `c8e23c742566300c42f9634ed2d31629274189abcdbcf16272a28e78679ffc08`; all 33
  prior `.obu` + 21 prior raws byte-identical; matrix doc 94 lines / 84 nb /
  26,993 B sha `DB6C42E4...` (+12/-2): A-26 `:39` 601 B 1 frame, A-27 `:40`
  9,884 B 1 frame, A-28 `:41` 3,134 B 2 frames; B-25 `:71` 601 B
  artifact-identical, B-26 `:72` 9,884 B artifact-identical, B-27 `:73`,
  B-28 `:74`, B-29 `:75` 3,134 B artifact-identical, B-30 `:76`; B-01..B-24
  unchanged; P4-9 note `:93`; script 675 / 645 / 46,438 B; verify_decode4
  1,544 / 1,485 / 76,255 B; matrix PASS 61 FAIL 0 SKIP 0 (A 28, B 30, ST 3);
  `-Lossless64 64`/`-Lossless128 128`/`-LosslessF0 64` exit 0; libdav1d AND
  libaom-av1 0 differing on every plane/frame (6,144 / 24,576 / 12,288 B);
  libaom null decode exit 0; aomdec SKIP; ffprobe yuv420p.
- State at `e0c4edc`: keyframe lossless landed and reproducible - qp 0 /
  `--lossless` coded_lossless/all_lossless q0 header (existing l7 path, no
  header source change) + ONLY_4X4 4x4 WHT walk over the forced recursive
  tree, per-TU 4x4 intra prediction from current recon (U then V), 64x64 CS4
  + 128x128 grid 4:2:0 keyframes + F0 2-frame all-intra; 64x64 mono walked
  (no committed mono lossless artifact); lossless low-delay P (`--gop`),
  lossless multi-tile and non-multiple-of-64 refused at create; `--lossless`
  + non-zero `--qp` exit 2; `--qp 0` now a valid 64x64 keyframe (P4-8
  expectations updated); ABI stays 0.4.0; `expected_primitives` untouched;
  36 `.obu` + 24 raws. FIXUP: the `7f88cd6` generator's `golden_p4lossless`
  was UB/nondeterministic (uninitialized `lv[scan[q]]` reads in both WHT eob
  loops); committed expected file was correct; `e0c4edc` fixes both loops
  (+3/-4) and makes it reproducible (6/6 clean runs, dirty-stack harness
  byte-identical); the earlier "ten goldens diff 0" claim at `7f88cd6` is
  superseded for the generator; design note `:3010-3033` records it.
  Handoff: P4-10a 10-bit keyframe (task-80, in flight) -> P4-10b -> P4-7 RA
  (B-slice primary ref = max temporal layer, non-LAST slot table) -> P4-12
  RC -> P5 -> P6 -> P7.
- Docs-pass verification and discrepancies: verified against `e0c4edc` and
  `023de87` blobs (24-file union for P4-9+fixup:
  18 text files + 6 new binaries; sizes/LF/nb, sha256, anchors against
  `git show e0c4edc:<file>` with `git show 7f88cd6:<file>` for unchanged
  files, numstat + non-blank deltas, expected_p4lossless rows/eobs, new
  artifact/raw hashes, prior-artifact diff vs `5649b5a`, matrix row layout,
  design doc range, fixup diff +3/-4). Live re-runs this pass:
  `verify_decode4 -Lossless64 64`, `-Lossless128 128` and `-LosslessF0 64`
  (all exit 0, CONTENT 1:1, libaom == libdav1d), `cite_check`, table audit.
  Not re-run: full ctest (T 21/21 @ 378.26 s author clean; Lead full run
  382.29 s at `7f88cd6`; fixup author 379.78 s), matrix (T PASS 61; Lead
  verified PASS 61), l6/l8/cli exes from a `7f88cd6`/`e0c4edc` build, golden
  generators (T; clean rebuild 6/6 byte-identical after fixup), other decode
  gates. Working tree at pass start was clean on tracked files at `e0c4edc`
  (only pre-existing untracked scratch; p3-m3k concurrently starting P4-10a
  10-bit keyframe in src/ + tools/ + design doc). Discrepancies: (1) commit
  stats `7f88cd6` 24 files +1,577/-35 (18 text + 6 new binaries; 3 CMake
  edits), `e0c4edc` 2 files +27/-4 (composition.c +3/-4, design +24); union
  24 files +1,604/-39. (2) non-test src added nb = 216 (l20 24+5=29, l6
  161+26=187); CMake added nb 6 / deleted 2 (l6 2/1, l8 2/1, golden_gen 2/0;
  net 4); tools/cli added 20 / deleted 10 (net 10); 216+6+20 = 242 added
  nb; the `7f88cd6` message's "non-test src +244 (l20 29, l6 pipeline 191,
  CMake 4, cli_main 20)" double-counts the CMake net 4 inside "l6 pipeline
  191" (= 187+4) and then adds CMake 4 again; cumulative P4 non-test src =
  5,551 + 216 = 5,767 nb (non-test-src-only convention), or 5,793 with CMake
  added 6 + CLI added 20, or 5,795 only under the message's +244. (3) tests
  added nb 623 (l8 147, l6 181, test_cli 295) / deleted 3; the message's
  "+661 added (l8 157, l6 193, cli 311)" uses numstat added LINES for l8/l6
  and overstates cli by 3 (numstat +308/-3; 157+193+308 = 658 added lines,
  147+181+295 = 623 added nb). (4) generator added nb 290 (composition.c
  cumulative 261, main_p4lossless.c 15, expected_p4lossless.txt 14) + 14
  rows; P4-9 commit alone composition.c +262 nb, fixup +3/-4 -> cumulative
  +261 (numstat final +269/-0 lines: 8,876/8,493/462,540 -> 9,145/8,754/
  472,967 B). (5) design P4-9 +129 lines / +118 nb then fixup +24/+23 ->
  +153/+141 (2,892/2,672/215,188 -> 3,045/2,813/224,570 B); the 7f88cd6
  message says "design doc +129" lines only. (6) matrix doc +12/-2, 84 -> 94
  LF, 74 -> 84 nb, 22,058 -> 26,993 B, sha `356F6563...` -> `DB6C42E4...`;
  A-26..A-28 + B-25..B-30 appended, no renumbering of B-01..B-24; matrix doc
  says rows PASS 61 (A 28 / B 30 / C 3 = ST-01..ST-03). (7) verify_decode4
  +137 added nb / -1 deleted (numstat +141/-1; 69,659 -> 76,255 B),
  conformance_matrix +88 added nb / -5 deleted (numstat +90/-5; 38,662 ->
  46,438 B), tools +225. (8) expected_p4lossless.txt 14 lines / 2,428 B
  ASCII+LF: 6 `ll_hdr_*` (20/19/23/20/22/21 B) + 8 `wht4x4_*` rows with 65
  ints each (16 src + 16 pred + 16 levels + 1 eob + 16 recon); eob 0 / 1 /
  16..16; sha unchanged by fixup. (9) `-Lossless64 64`/`-Lossless128 128`/
  `-LosslessF0 64` current parameter names; matrix rows count 4 / 4 / 7
  CONTENT 1:1 checks (plane lines + group line), the brief's "3 CONTENT 1:1
  each" counts group lines only. (10) no B IVF row for F0 lossless (test_cli
  checks IVF exit 0); B-25/B-26/B-29 artifacts 601 / 9,884 / 3,134 B.
  (11) `golden_mdcore` 20 "una" rows observation pre-existing, ungated,
  unchanged. (12) ctest: Lead full run 382.29 s at `7f88cd6`, author clean
  378.26 s at `7f88cd6`, fixup author 379.78 s; AGENTS current state matches.
  (13) HEAD at pass end may advance or tree may turn dirty from P4-10a
  10-bit keyframe (task-80) + Lead docs edits; anchors are `git show
  e0c4edc:<file>` blobs (`7f88cd6` where unchanged by the fixup).

## EC3 scope statement

The EC3 symbol surface is the key-frame (intra-only) luma syntax, chosen to
match what l6_pipeline (intra-only luma, 4x4..64x64, D2-chosen modes) and the
l4 FI machinery actually produce and can decode:

- IN scope: kf luma-mode symbol (13 symbols, kf_y_cdf[top_ctx][left_ctx],
  entropy_coding.c:1030, contexts from svt_aom_get_kf_y_mode_ctx :1004-1021 +
  intra_mode_context, DC_PRED on unavailable neighbors); angle-delta symbol
  (7 symbols, only when bsize >= BLOCK_8X8 and the mode is directional,
  :1032-1037); filter-intra flag (2 symbols) + filter-intra-mode symbol (5
  symbols) gated by svt_aom_filter_intra_allowed (:5047-5060,
  mode_decision.c:108-119 - DC_PRED only, palette 0, bsize <= 32x32).
- IN scope (TS-series additions): tx-type symbol (writeTxType/readTxType,
  entropy_coding.c:317-353 intra path + the aom decodetxb.c reader mirror;
  DCT_DCT through eset 2, reduced_tx_set intra, 5 symbols, gated by
  getExtTxTypes > 1 AND base_q_idx > 0); the LUMA DCT_DCT token chain
  (TS1/TS2: writeTxbCoeffs/readTxbCoeffs txb_skip -> eob_pt -> base/br ->
  signs -> golomb, getTxbCtx + the DcSignLevelCoeffNa NA model, per-block
  writeBlockCoeffs/readBlockCoeffs, whole-block TUs txb_count = 1, token
  CDF slices at q_ctx = 0).
- Landed (CS1/CS4): the chroma uv_mode/uv-delta symbols and the
  per-component token chains (U and V). DEFERRED (named): the CFL alphas
  (UV_CFL_PRED is not a D2 candidate), the nonkey y-mode path, palette,
  intrabc; od_ec_dec_bits raw bits (declared-undefined in the pinned
  tree, EC0 deviation).

The frame-policy golden (`golden_frame.exe`) is captured for D3.

Q0 deviation note: this SVT tree has no `av1_quantize_dc` - dc/ac handling is
unified inside the quantize helpers via `dequant_ptr[rc != 0]` /
`quant_ptr[rc != 0]` indexing (full_loop.c:239, :246). The "dc path" is table
index 0 of the extracted helpers.

REFERENCE PINNING note: every extract targets the vendored snapshot in
`third_party/SVT-AV1/` (upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15; CHANGELOG 4.2.0 dated
2026-07-14; NOT byte-identical to the official v4.2.0 tag). The pinned tree
is the sole 1:1 reference; updating it would invalidate every golden line
above.
