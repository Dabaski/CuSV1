# Project status

## At a glance

**What this is.** CuSV1 is an experimental, correctness-first port of selected
SVT-AV1 encoder building blocks to CUDA 12.2 for NVIDIA Pascal (`sm_61`)
GPUs. The host reference implementations are ported from the pinned SVT-AV1
snapshot in `third_party/SVT-AV1/` (upstream commit
`fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15); CUDA kernels are
JIT-compiled with NVRTC. In plain terms: this is a work in progress toward a
real software AV1 encoder for CUDA hardware the codec vendors never gave
software-encode support. Correctness comes first; speed is a later phase.

**Current Checkpoint 4 disposition (2026-12-29): MET.** The owner formally ratified all remaining Checkpoint 4 inventory items as accepted scope limits or no-action on 2026-12-29; the 28 existing uppercase `NAMED DEVIATION` ratifications are unchanged.
The separately named items are INV-01 (subpel binding: pruned tree always used; `min_blk_sz`/`mvp_th`/`hp_mv_th` not consumed in real `readRefineMeMvs`) and INV-20 (inter-intra top-left-only neighbours), both accepted scope limits, plus the parked/not-ported groups recorded in `docs/named_deviation_ledger_2026-12-27.md`.
Measured evidence: Release CTest **25/25** in **213.97 s**; Debug ASan CTest **25/25** in **792.28 s**; GATE **920,796 bytes / 442 lines**, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`; FATE **PASS 32 / FAIL 0**; TD0 ladder rungs **a-g all PASS byte-exact**, `FIRST DIVERGENT RUNG: none (all rungs byte-exact)`.
Earlier dated PARTIAL statements below are historical.
Checkpoint 1 remains PARTIAL (the full HBD full-RD low-delay P decision for 4:2:0/mono - the HBD candidate re-rank with HBD skip and TX-depth 0/1 decisions landed 2026-12-31, while the candidate set/ME and full-RD stage remain 8-bit - the proxy-candidate-set deviation of the 8-bit and HBD 4:4:4/4:2:2 low-delay P re-rank, and exhaustive proof beyond the bounded matrix remain); FFmpeg B3 remains open (B2 landed 2026-12-29; B5/B6 measured 2026-12-29).
- Checkpoint 1 geometry proof (2026-12-29): added an exhaustive test of `keyframeGridGeometryValid` over all 262,144 pairs of 8-bit dimensions 8..4096 step 8 (234 files scope), pinning the independently derived residue rule: accepted iff both dimensions are in split-safe residues {0,16,32,48} mod 64 or both are 64x64-leaf residues {0,40,48,56} mod 64 (114,688 accepted pairs), plus boundary-grid walk round-trips for 16x16, 40x48, 48x48, 1024x1024 and 16x16 mono (2,917 assertions) plus all 28 accepted residue-class minimum geometries (1,226 assertions).
Full `av1_l6_pipeline_tests` is now 570/570 cases, 1,142,371/1,142,371 assertions; full Release CTest 25/25 in 211.06 s; GATE 920,796 B / 442 lines SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C.
Checkpoint 1 remains PARTIAL because the 4:4:4/4:2:2 low-delay P re-rank still takes its candidate set from a 4:2:0 chroma proxy decision (8-bit and HBD) and the full HBD full-RD decision remains open.
- Checkpoint 1 public-API proof extension (2026-12-29): added two av1_cli_tests cases in tools/cli/tests/test_cli.cpp: (1) "Checkpoint 1: C ABI keyframes cover every accepted residue class" encodes all 28 accepted residue-class minimum geometries through av1_gpu_enc_create/send/receive/recon; (2) "Checkpoint 1: lossless mono single and two-frame keyframes reconstruct exactly" proves lossless mono 64x64 single-frame and 2-frame all-intra recon equals source.
Focused --test-case="Checkpoint 1:*" passed 2 cases / 250 assertions in Release and Debug ASan; full av1_cli_tests passed 41/41 cases, 948,745 assertions; full Release CTest passed 25/25 in 225.48 s; GATE remained byte-identical.
- Checkpoint 1 FFmpeg acceptance proof extension (2026-12-29): tools/ffmpeg_acceptance.ps1 encodes and decodes a 25fps 4-frame low-delay P stream with qp50, level40, SPS max 128x64; a 10-bit 128x128 2-frame all-intra stream; and all 28 accepted 8-bit residue-class minimum geometries; the 10-bit family additionally covers 64x64 single, 64x64 2-frame, 128x64 single, 256x128 single, and 256x128 2-frame.
The script now covers both the minimum geometry and a multi-SB representative (plus 64 px in each dimension) for every accepted 8-bit residue class, plus lossless 64x64 mono and lossless 2-frame 64x64 all-intra.
Direct script run exited 0 (75 output lines): ffmpeg/libdav1d decoded accept.obu, accept.ivf, ldp25_qp50.obu, ten10_2f.obu, ten_64x64_1f.obu, ten_64x64_2f.obu, ten_128x64_1f.obu, ten_256x128_1f.obu, ten_256x128_2f.obu, ll_mono64.obu, ll_2f.obu and all 56 res_*.obu files; CTest ffmpeg_acceptance_selftest and ffmpeg_acceptance passed in Release and Debug ASan; full Release CTest passed 25/25 in 223.24 s; GATE remained byte-identical.
- Checkpoint 1 low-delay P config expansion (2026-12-29): P-frame lambda is now derived from qp (`lowDelayPFullLambda`; q100 still yields 33,847), inter decision `DecisionState` carries the requested qindex instead of hardcoded 100, and `lowDelayPEncodeFrame` accepts the configured frame rate instead of hardcoding 30.0; `lowDelayPEncodeFrame` also threads SPS max width/height and explicit level, and create accepts level 0..63 and SPS max within the single-tile limits.
`av1_gpu_enc_create` now accepts qp 1..255 and any positive fps for low-delay P; the obsolete qp50/60fps refusal test entries were replaced by the positive test `P4-6 F1: low-delay P accepts non-30 fps and non-100 qp`.
Measured: new test 1 case / 12 assertions; full CLI 39/39 cases, 948,495 assertions; P4-6 focused 4 cases, 49,789 assertions; full l6 569/569 cases, 1,141,145 assertions; full Release CTest 25/25 in 216.98 s; full Debug ASan CTest 25/25 in 802.88 s.
An externally decoded qp50/25fps 4-frame low-delay P OBU decoded as 4 frames with ffmpeg/libdav1d exit 0; a level40/SPS-max128x64 25fps 4-frame OBU also decoded as 4 frames with libdav1d exit 0.
- Checkpoint 1 partial-edge lossless keyframes (2026-12-29): `keyframeLosslessGeometryValid` now uses the generic keyframe grid predicate; the 64x64 lossless leaf loops are bounded to the visible extent and the 16x16 leaf has a lossless branch (4x4 WHT TUs for luma 16x16 / chroma 8x8; lossless CFL uses the decoder rule cbw4==1&&cbh4==1 so 16x16 writes cfl_allowed=0).
RED: the new test failed at `test_p4_9_lossless.cpp:208` (`REQUIRE(keyframeLosslessGeometryValid(16,16))` = false).
GREEN: `P4-9:*` 4 cases / 467 assertions; 176x144 lossless CLI stream decoded byte-identically to source (38,016 bytes) and 16x16/48x48/176x144 mono also matched; FFmpeg acceptance includes `ll_partial176x144.obu`; full Release CTest 25/25 in 221.86 s; full Debug ASan CTest 25/25 in 826.89 s.
- Checkpoint 1 lossless low-delay P (2026-12-29): q0 low-delay P now encodes on the 64x64 4:2:0 fixture.
The keyframe arm uses the generic lossless keyframe walk (`encodeFrameKeyframeGridQ`), and `encodeFrameInterQ` has a lossless branch that applies 4x4 WHT TUs after real inter prediction (luma 64x64, chroma 32x32) with proper `odEcStopEncode`/`interCdfEndCarryFrame` cleanup.
RED: `P4-6 F1: lossless low-delay P session reconstructs exactly` failed at test_cli.cpp(1760) with `REQUIRE(enc != nullptr)` before the refusal was lifted; an intermediate build returned `-4` because the early lossless return skipped writer cleanup, which was fixed.
GREEN: new test 1 case / 41 assertions; q0 4-frame low-delay P CLI stream (16,715 bytes) decoded by libdav1d byte-identically to source (24,576 bytes, 0 error bytes); full av1_cli_tests 42/42 cases, 948,783 assertions; full av1_l6_pipeline_tests 571/571 cases, 1,142,408 assertions; full Release CTest 25/25 in 221.33 s.
- Checkpoint 1 partial-edge 10-bit keyframes (2026-12-29): `keyframeHbdGeometryValid` now uses the generic keyframe grid predicate; `encodeFrameKeyframeGridHbd10Q` uses the recursive 64x64/16x16 leaf walk with visible-extent loops and correct partition-context update order `(mi_row, mi_col)`.
The existing 128x128 10-bit artifact remains byte-identical.
RED/GREEN: the initial mixed-tree implementation failed external decode because the recursive node passed `(px/4, py/4)` instead of `(py/4, px/4)` to `updatePartitionContextFull`; after the fix all probed 10-bit sizes decode.
Measured: `P4-10:*` 4 cases / 155,675 assertions; CLI 10-bit 128x96, 176x144, 128x32, 48x48, 80x64 etc.
encode exit 0 and ffmpeg/libdav1d decode exit 0; decoded raw equals encoder recon for 128x80, 176x144 and 192x96; full `av1_l6_pipeline_tests` 572/572 cases, 1,180,427 assertions; full Release CTest 25/25 in 224.16 s; full Debug ASan CTest 25/25 in 834.62 s.
- Checkpoint 1 multi-tile low-delay P (2026-12-29): `LowDelayPEncoder` now stores the frame width/height and encodes a power-of-two 2D grid of 64x64 tiles (up to 128 tiles, 8-bit 4:2:0).
Each tile is encoded independently with its own tile bitstream; new `pipeline::interCdfSnapshot`/`interCdfRestore` preserve AV1 multi-tile CDF carry.
All tiles start from the reference frame context and the last tile's EcFrameContext/InterFc is saved for the next frame, matching `writeTileInfo`'s `context_update_tile_id = tile_count - 1`.
Restoration for multi-tile low-delay P was later enabled (see below).
Measured: new test `P4-6 F1: low-delay P supports multi-tile 64x64 grids` 1 case / 51 assertions passed; 128x128 4-frame CLI decode raw equals encoder recon for moving luma/chroma (98,304 bytes); full av1_cli_tests 43/43 cases, 948,838 assertions; full av1_l6_pipeline_tests 572/572 cases, 1,180,427 assertions; FFmpeg acceptance includes 128x128 low-delay P; full Release CTest 25/25 in 223.88 s; full Debug ASan CTest 25/25 in 830.13 s.
- Checkpoint 1 10-bit lossless keyframes (2026-12-29): `encodeFrameKeyframeGridHbd10Q` now accepts qindex 0 and codes 4x4 HBD WHT TUs through `emitHbdLossless4x4TU`; 64x64 and 16x16 HBD leaves use the visible extents, and lossless leaf16 uses `cfl_allowed=0` per the decoder lossless CFL rule.
The create refusal for `bit_depth==10 && qp==0` was removed.
RED: the new test failed at `test_p4_10_hbd.cpp:239` with `REQUIRE(w.pos > 0)` = `0 > 0` for 64x64 because the function returned early on qindex<=0.
GREEN: 10-bit lossless test covers 64x64, 128x64 and 176x144 and passes 56,451 assertions; CLI 10-bit lossless 64x64/128x64/176x144 decode via libdav1d byte-identically to source (12,288 / 24,576 / 76,032 bytes) with 0 error bytes; acceptance includes `ten10_lossless64.obu`; full av1_cli_tests 44/44 cases, 948,864 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,878 assertions; full Release CTest 25/25 in 222.95 s; full Debug ASan CTest 25/25 in 832.10 s.
- Checkpoint 1 mono low-delay P (2026-12-29): `encodeFrameInterQ` gained a `monochrome` flag that skips chroma coefficient emission and inverse; `LowDelayPEncoder` carries a monochrome flag; low-delay keyframes use the generic mono keyframe walk; the frame header writes `monochrome=1`; and `av1_gpu_enc_create` accepts `AV1_GPU_CHROMA_MONO` for low-delay P.
New test `P4-6 F1: mono low-delay P session encodes` passes 1 case / 37 assertions; mono 64x64 and 128x128 4-frame CLI streams decode via libdav1d and equal encoder recon (16,384 / 65,536 bytes); full av1_cli_tests 45/45 cases, 948,899 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,878 assertions; full Release CTest 25/25 in 224.42 s; full Debug ASan CTest 25/25 in 842.08 s.
- Checkpoint 1 multi-tile all-intra multi-frame (2026-12-29): `av1_gpu_enc_create` now allows explicit `tile_cols_log2`/`tile_rows_log2` with `gop_size == 0` (all-intra multi-frame); low-delay P with explicit tiles remains refused because low-delay P uses its internal per-64x64-tile grid.
The existing multi-tile keyframe assembly path is reused per frame.
New test `P4-6 F0: multi-tile all-intra multi-frame session encodes` passes 1 case / 9 assertions; CLI 2-frame 128x128 `--tiles 2x1` decoded by libdav1d equals encoder recon (49,152 bytes); FFmpeg acceptance includes `mt_f0_2f.obu`; full av1_cli_tests 46/46 cases, 948,903 assertions; full Release CTest 25/25 in 225.01 s; full Debug ASan CTest 25/25 in 836.58 s.
- Checkpoint 1 lossless multi-tile keyframes (2026-12-29): `encodeFrameKeyframeTilesQ` gained a lossless parameter; `encodeKeyframeTilesGrid` passes `effQ == 0`.
The lossless multi-tile create refusal was removed, supporting lossless multi-tile keyframes for both single-frame and all-intra multi-frame sessions.
New test `P4-9: lossless multi-tile all-intra multi-frame reconstructs exactly` passes 1 case / 21 assertions (128x128, 2 frames, 2x1 tiles, recon equals source).
FFmpeg acceptance includes `ll_mt_f0_2f.obu`; full av1_cli_tests 47/47 cases, 948,921 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,878 assertions; full Release CTest 25/25 in 225.68 s; full Debug ASan CTest 25/25 in 837.31 s.
- Checkpoint 1 10-bit multi-tile keyframes (2026-12-29): added `encodeKeyframeTilesGrid10` in `src/l20_api/av1_gpu_enc.cpp`, which splits a 10-bit keyframe into uniform tiles and encodes each tile with `encodeFrameKeyframeGridHbd10Q` into tile-local writers/CDFs; `av1_gpu_enc_create` now allows 10-bit multi-tile on full-SB multiples of 64 and `send_frame` routes the HBD tile vector through `assembleFrameTilesTu`.
New test `P4-10: C ABI 10-bit multi-tile keyframes encode` passes 1 case / 24 assertions over 2x1, 1x2 and 2x2 tile configurations at 128x128; CLI 2-frame 128x128 `--tiles 2x1` decoded raw equals encoder recon (98,304 bytes); FFmpeg acceptance includes `ten10_2f_tiles.obu`; full av1_cli_tests 48/48 cases, 948,941 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,878 assertions; full Release CTest 25/25 in 223.87 s; full Debug ASan CTest 25/25 in 833.93 s.
- Checkpoint 1 cross-feature lossless proof (2026-12-29): external probes and permanent tests now cover the lossless combinations: 10-bit lossless multi-tile 128x128 2-frame (decoded raw == source, 98,304 bytes), 10-bit lossless partial-edge 176x144 (76,032 bytes), mono lossless low-delay P 64x64 (16,384 bytes), 8-bit lossless multi-tile low-delay P 128x128 (98,304 bytes), and mono lossless multi-tile keyframes (32,768 bytes).
New av1_cli_tests cases `P4-9: lossless multi-tile low-delay P reconstructs exactly` and `P4-9: mono lossless low-delay P reconstructs exactly` pass 2 cases / 82 assertions in Release and Debug ASan; full av1_cli_tests 50/50 cases, 949,023 assertions; FFmpeg acceptance includes `ldp128_lossless.obu`, `ldp_mono_lossless.obu` and `ten10_lossless_tiles.obu`; full Release CTest 25/25 in 223.24 s.
- Checkpoint 1 low-delay P explicit tile grid (2026-12-29): `av1_gpu_enc_create` now accepts explicit `tile_cols_log2`/`tile_rows_log2` values for low-delay P when they match its internal 64x64 tile grid; 0/0 keeps using the internal grid and mismatched values are refused.
The multi-tile test now also covers an explicit 2x2 128x128 configuration and a 256x128 (4x2 tile) frame: focused `P4-6 F1: low-delay P supports multi-tile*` passed 1 case / 85 assertions; full av1_cli_tests 50/50 cases, 949,057 assertions; full Release CTest 25/25 in 224.93 s; full Debug ASan CTest 25/25 in 842.71 s.
- Checkpoint 1 10-bit lossless multi-tile proof (2026-12-29): added av1_cli_tests case `P4-10: C ABI 10-bit lossless multi-tile keyframes reconstruct exactly` (128x128, 2 frames, 2x2 tiles, recon equals source on Y/U/V).
Focused run passed 1 case / 27 assertions; full av1_cli_tests passed 51/51 cases, 949,084 assertions; full Release CTest passed 25/25 in 224.10 s; GATE remained byte-identical.
- Checkpoint 1 10-bit monochrome keyframes (2026-12-29): the HBD keyframe walk now supports monochrome (skips UV mode and chroma loops), 10-bit create accepts `AV1_GPU_CHROMA_MONO`, the stream validator allows 10-bit mono, y4m accepts `Cmono10`, and 10-bit recon returns null chroma pointers for mono.
New C ABI test `P4-10: C ABI 10-bit mono keyframes encode and lossless reconstructs` passes 1 case / 23 assertions over qp0 and qp100; CLI 64x64 `Cmono10` lossless encodes and libdav1d decodes to gray10le byte-identically to source (8,192 bytes); FFmpeg acceptance includes `ten10_mono_lossless64.obu`; full av1_cli_tests 52/52 cases, 949,110 assertions; full av1_l8_bitstream_tests 68/68 cases, 11,585 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,878 assertions; full Release CTest 25/25 in 225.18 s; full Debug ASan CTest 25/25 in 842.28 s.
- Checkpoint 1 10-bit mono multi-tile lossless proof (2026-12-29): added av1_cli_tests case `P4-10: C ABI 10-bit mono multi-tile lossless keyframes reconstruct exactly` (128x128, 2 frames, 2x1 tiles, qp0; recon equals source on Y, null chroma). Focused run passed 1 case / 23 assertions; full av1_cli_tests passed 53/53 cases, 949,133 assertions; full Release CTest passed 25/25 in 225.02 s; GATE remained byte-identical.
- Checkpoint 1 non-power-of-two low-delay P grids (2026-12-29): stream_writer validateTileConfig/tileCountFor/buildFramePcs and pipeline::keyframeUniformTiles now use the actual uniform-spacing tile counts instead of requiring exact powers of two.
Low-delay create accepts any 64x64-multiple frame up to 128 tiles and derives ceil(log2) tile logs, yielding 64x64 tiles for non-power-of-two SB counts (e.g., 192x128).
The multi-tile test covers 192x128 with both default and explicit tile logs (tile_cols_log2=2, tile_rows_log2=1) and 256x128; focused passed 1 case / 119 assertions in Release and Debug ASan; CLI 192x128 4-frame decode equals encoder recon (147,456 bytes); full av1_cli_tests 53/53 cases, 949,167 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,880 assertions; full av1_l8_bitstream_tests 68/68 cases, 11,585 assertions; full Release CTest 25/25 in 224.14 s; full Debug ASan CTest 25/25 in 848.85 s.
- Restoration drive multi-unit foundation (2026-12-29): `l10_filters::restoration_pick::restorationDriveFrame` now derives `unitsCols=width/64`, `unitsRows=height/64`, sizes its per-plane `RestUnitSearchInfo`/`RestorationUnitInfo` arrays for all units, and copies out plane-major `3*units` unit infos with each `rsi[p].unitInfo` rebound to caller storage.
Existing 64x64 callers remain single-unit (byte-identical).
New test `CDEF-4b restorationDriveFrame supports multiple 64x64 units per plane` passes 13 assertions; full l10 suite 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 209.59 s; GATE unchanged.
This foundation is consumed by the multi-tile low-delay restoration wiring below.
- Checkpoint 1 multi-tile low-delay P restoration (2026-12-29): after the multi-unit `restorationDriveFrame` foundation, `lowDelayPEncodeMultiTile` now runs a full-frame restoration drive after pass 1, copies the filtered recon, sets frame restoration type/unit size, and re-encodes each tile with absolute `miRow`/`miCol` and full-frame `SaverCm`/rsi/unit info through `KeyframeRestorationState`.
The multi-tile test includes a 128x128 restoration cell; CLI 128x128 4-frame `--gop 4 --restoration` decoded raw equals encoder recon (98,304 bytes); full av1_cli_tests 53/53 cases, 949,188 assertions; full Release CTest 25/25 in 211.16 s; full Debug ASan CTest 25/25 in 805.10 s.
- Checkpoint 1 all-intra multi-frame restoration (2026-12-29): `emitAllIntraFrame` now copies the restoration type/unit-size header fields, the generic keyframe restoration path converts all `3*units` unit infos from the multi-unit `restorationDriveFrame` and constructs `KeyframeRestorationState` directly, and the gop_size==0 restoration create refusal was removed.
This also fixes single-frame restoration frames larger than 64x64.
New test `P4-6 F0: all-intra multi-frame restoration encodes` passes 1 case / 9 assertions; CLI 128x128 single-frame restoration decoded raw equals recon (24,576 bytes) and 4-frame all-intra restoration decoded raw equals recon (98,304 bytes); full av1_cli_tests 54/54 cases, 949,198 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,880 assertions; full av1_l10_filters_tests 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 208.61 s; full Debug ASan CTest 25/25 in 811.20 s.
- Checkpoint 1 10-bit low-delay P (2026-12-29): added `lowDelayPEncodeFrame10` and `pipeline::encodeFrameInterHbd10Q`.
The HBD path performs inter prediction through the existing `interPredictAdapter` with `is_16bit=1`/bit depth 10, HBD TX_64X64 luma and TX_32X32 chroma residual coding, and a lossless HBD 4x4 WHT branch; 16-bit reference planes carry the prior reconstruction.
`av1_gpu_enc_create` accepts 10-bit low-delay P at 64x64, and `emitLowDelayFrame` loads LE 10-bit input and returns 16-bit recon.
P mode/MV selection currently runs the existing 8-bit decision on downshifted planes (named limitation; HBD full-RD decision remains open).
New test `P4-10: C ABI 10-bit low-delay P session encodes` passes 1 case / 95 assertions for qp0 and qp100; CLI 64x64 4-frame qp100 and lossless streams decode byte-identically to encoder recon/source; FFmpeg acceptance includes `ten10_ldp64_4f.obu` and `ten10_ldp64_4f_lossless.obu`; full av1_cli_tests 55/55 cases, 949,293 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,880 assertions; full Release CTest 25/25 in 210.80 s; full Debug ASan CTest 25/25 in 811.35 s.
- Checkpoint 1 multi-tile 10-bit low-delay P (2026-12-30): `lowDelayPEncodeFrame10` now encodes arbitrary grids of 64x64 tiles (up to 128 tiles).
Each P tile restores its InterFc from the reference context (`pipeline::interCdfRestore(baseInter)`), and the last tile's EcFrameContext/InterFc is carried forward, matching `context_update_tile_id`.
The C ABI 10-bit low-delay test loops 64x64, 128x128 and 192x128 at qp0 and qp100: focused run passed 1 case / 282 assertions.
CLI 128x128 4-frame lossy and lossless streams decoded raw equal encoder recon/source; FFmpeg acceptance includes `ten10_ldp128_2f.obu`.
Full av1_cli_tests 55/55 cases, 949,479 assertions; full av1_l6_pipeline_tests 573/573 cases, 1,236,880 assertions; full av1_l8_bitstream_tests 68/68 cases, 11,585 assertions; full Release CTest 25/25 in 211.60 s; full Debug ASan CTest 25/25 in 811.67 s.
P mode/MV selection still uses 8-bit downshifted planes (named limitation; full HBD decision remains open).
- Checkpoint 1 explicit multi-tile keyframe restoration (CDEF-4d R4b-3, 2026-12-30): `encodeFrameKeyframeTilesQ` now accepts optional restoration state plus per-tile `entropy::RestorationRunningRefs`, and `encodeKeyframeTilesGrid` runs pass 1, the full-frame multi-unit `restorationDriveFrame`, builds full-frame restoration unit info, resets per-tile writers/CDFs, and runs pass 2 with per-tile restoration coefficient emission. Each tile starts from default restoration refs (matching the decoder's per-tile `lr_ref` reset), and `assembleLegacyTiles` copies the restoration type/unit-size header fields. The `av1_gpu_enc_create` refusal for restoration with explicit tile logs was removed. RED evidence: before this slice the existing restoration test asserted `--restoration --tiles 2x1` exits 4 and create returned `restoration multi-tile is not wired (CDEF-4d R4b-2 single tile)`. GREEN: new test `CDEF-4d R4b-3: C ABI multi-tile keyframe restoration encodes` passes 1 case / 23 assertions; extended `CDEF-4d R4b-2: CLI --restoration changes the stream + recon; refusals` passes 45 assertions and verifies 128x128 2x1 and 2x2 restoration streams/recons differ from the same-tiles baseline plus all-intra multi-frame and low-delay P multi-tile restoration encode. External probe over 128x128 2x1/2x2/1x2, 192x128 2x1 and 256x128 2x1: all streams and recons differ from the baseline and FFmpeg decoded raw equals encoder recon; 128x128 2-frame all-intra and 4-frame low-delay P multi-tile restoration also decode equal to recon. FFmpeg acceptance includes `rst_mt_f0_2f.obu`. Full `av1_cli_tests` 56/56 cases, 949,521 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 229.40 s; full Debug ASan CTest 25/25 in 839.18 s.
- Checkpoint 1 monochrome loop restoration (CDEF-4d R4b-4, 2026-12-30): `restorationDriveFrame` gained a monochrome mode (searches/filters plane 0 only, reports chroma `RESTORE_NONE`); `encodeRestorationMode` now writes `av1_num_planes(cm)` planes (1 for monochrome, matching AV1 spec 5.9.20 and dav1d/libaom; the pinned SVT reference hardcodes 3 because its restoration path does not support mono). `av1_gpu_enc_create` accepts `AV1_GPU_CHROMA_MONO` with restoration. Tile-local `encodeFrameKeyframeGridQ` restoration emission now adds the state's tile origin (`g.rst->miRow`/`miCol`) to the SB coordinates, fixing low-delay multi-tile mono restoration; 64x64 mono restoration routes through the generalized low-delay helper. RED evidence: the updated CLI test failed at `tools/cli/tests/test_cli.cpp:3773` with `REQUIRE_EQ(4, 0)` and create returned `restoration requires 4:2:0 chroma (CDEF-4d R4b-2 mono not wired)`. GREEN: focused `CDEF-4d R4b-2: CLI --restoration changes the stream + recon; refusals` passes 1 case / 65 assertions (single-tile and 2x1 multi-tile noisy mono: stream and recon differ from baseline; 64x64 mono, mono all-intra multi-frame, and mono low-delay P multi-tile encode). External probe over mono 64x64, 128x128 and 192x128 single-frame (`recon_diff` 1311/941/1161), 128x128 and 192x128 2x1 multi-tile (944/1161), 2-frame 128x128 2x1 all-intra (2051), 4-frame 64x64 low-delay P (12110), and 4-frame 128x128 2x2 low-delay P (22300): every restoration stream and recon differs from baseline and FFmpeg/libdav1d decoded raw equals encoder recon; libaom-av1 also decoded the 128x128 4-frame low-delay mono restoration stream equal to recon (0 diff). FFmpeg acceptance includes `rst_mono_128.obu`. Full `av1_cli_tests` 56/56 cases, 949,541 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 237.62 s; full Debug ASan CTest 25/25 in 868.65 s.
- Checkpoint 1 multi-tile and all-intra multi-frame deblock/CDEF (2026-12-30): `encodeKeyframeTilesGrid` now runs the keyframe in-loop filter chain (deblock, CDEF, restoration) after pass 1; it snapshots the deblocked recon before CDEF for restoration internal stripe boundaries, feeds the filtered recon into restoration pass 2, and keeps filtered recon when restoration is off. `assembleLegacyTiles` and `emitAllIntraFrame` carry deblock levels and CDEF parameters in the frame header. `av1_gpu_enc_create` accepts deblock/CDEF with explicit tile logs and with all-intra multi-frame sessions (`gop_size == 0`); low-delay P remains refused. RED evidence: `--cdef --tiles 2x1` failed at `tools/cli/tests/test_cli.cpp:3565` with `REQUIRE_EQ(4, 0)` and create returned `CDEF multi-tile is not wired (P5 CDEF-1b single tile)`; the multi-tile full-chain test failed at `tools/cli/tests/test_cli.cpp:3735` with `REQUIRE_EQ(4, 0)` and create returned `deblock multi-tile is not wired (P5-3b single tile)`. GREEN: focused CDEF test 1 case / 36 assertions; focused restoration test 1 case / 75 assertions; external probe over 128x128 2x1 and 2x2 single-frame deblock/CDEF/deblock+CDEF/full chain, 192x128 2x1 full chain, and 128x128 2-frame all-intra 2x1 deblock/CDEF/deblock+CDEF/full chain plus single-tile full chain: all 14 cases enc/dec exit 0, stream and recon differ from baseline, and FFmpeg/libdav1d decoded raw equals encoder recon; libaom-av1 also decoded single-frame 2x1 and 2-frame 2x1 full-chain outputs equal to recon (0 diff). FFmpeg acceptance includes `full_mt_f0_2f.obu`. Full `av1_cli_tests` 56/56 cases, 949,562 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 227.68 s; full Debug ASan CTest 25/25 in 866.11 s.
- Checkpoint 1 10-bit keyframe restoration (CDEF-4d R4b-5, 2026-12-30): added production `convolve::wienerConvolveAddSrcHighbd` (port of SVT convolve.c:200-243), `restorationDriveFrameHighbd` (searches on 8-bit downshifted planes, applies the chosen coefficients to the real uint16 recon through the landed highbd restoration filters and boundary savers), and optional restoration emission in `encodeFrameKeyframeGridHbd10Q`. `encodeKeyframeTileGrid10` and `encodeKeyframeTilesGrid10` now run the two-pass restoration orchestration for single-frame and all-intra multi-frame 10-bit keyframes, single-tile and multi-tile, 4:2:0 and monochrome. 10-bit low-delay P restoration remains refused. RED evidence: before this slice the existing test required `--restoration` on a 10-bit frame to exit 4; create returned `10-bit restoration is not wired (CDEF-4d R4b-2 8-bit only)`. GREEN: focused restoration CLI test passes 1 case / 90 assertions (128x128 10-bit restoration stream/recon differ from baseline; 2x1 multi-tile; 2-frame all-intra; 10-bit low-delay restoration refused). External probe over 10-bit 64x64, 128x128, 192x128 single-frame; 128x128 2x1/2x2 and 192x128 2x1 multi-tile; 2-frame 128x128 all-intra single-tile/2x1; plus 10-bit monochrome 64x64, 128x128, 2x1, 192x128 2x1, 2-frame 128x128 single-tile/2x1: all 14 cases enc/dec exit 0, restoration stream and recon differ from baseline, and FFmpeg/libdav1d decoded raw equals encoder recon. libaom-av1 also decoded 64x64, 128x128, multi-tile and mono 128x128 10-bit restoration streams equal to recon (0 diff). FFmpeg acceptance includes `ten10_2f_tiles_rest.obu`. Full `av1_cli_tests` 56/56 cases, 949,577 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 231.05 s; full Debug ASan CTest 25/25 in 874.27 s.
- Checkpoint 1 10-bit low-delay P restoration (CDEF-4d R4b-6, 2026-12-30): `encodeFrameInterHbd10Q`/`encodeHbd10InterLeaf` gained an optional restoration state and emit restoration before the inter symbol block; `lowDelayPEncodeFrame10` now runs two-pass restoration (pass 1, `restorationDriveFrameHighbd`, pass 2 with per-tile restoration refs and saved per-tile P decisions), writes `sc.enableRestoration` and per-frame restoration type/unit size, and `av1_gpu_enc_create` no longer refuses 10-bit low-delay P restoration. RED evidence: before this slice the 10-bit restoration test required `--restoration --gop 4` to exit 4 and create returned `10-bit restoration low-delay P is not wired (keyframes only)`. GREEN: focused restoration CLI test 1 case / 98 assertions; external probe 20 cases including 10-bit low-delay 64x64 4-frame (recon_diff 23049), 128x128 2x2 4-frame (58280), 192x128 3x2 4-frame (71995), mono 64x64 4-frame (15193) and mono 128x128 2x2 4-frame (28436): all enc/dec exit 0, restoration stream/recon differ from baseline, and FFmpeg/libdav1d decoded raw equals recon. libaom-av1 also decoded the 128x128 2x2 and mono 128x128 2x2 10-bit low-delay restoration outputs equal to recon (0 diff). Additional 8-frame (two keyframes) 128x128 2x2 probes: 4:2:0 recon_len 393216 recon_diff 114366; mono recon_len 262144 recon_diff 54701; both decode equal to recon. FFmpeg acceptance includes `ten10_ldp128_2f_rest.obu`. Full `av1_cli_tests` 56/56 cases, 949,585 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 229.30 s; full Debug ASan CTest 25/25 in 875.60 s.
- Checkpoint 1 monochrome deblock and CDEF (CDEF-4d R4b-7, 2026-12-30): deblock glue keeps chroma scratch zero and copies only luma for monochrome; `applyCdefToRecon8` gained a trailing monochrome flag (default false) and filters too only plane 0 (`numPlanes = 1`); `encodeLoopfilter` and `encodeCdef` omit chroma levels / UV strength for monochrome, matching AV1 spec and dav1d/libaom; create accepts `AV1_GPU_CHROMA_MONO` with deblock/CDEF on keyframes (single-frame and all-intra multi-frame, single/multi-tile, including the full deblock -> CDEF -> restoration chain). RED evidence: pre-slice CLI mono `--cdef` exited 4 with `CDEF requires 4:2:0 chroma (P5 CDEF-1b mono not wired)` and `--deblock` exited 4 with `deblock requires 4:2.0 chroma (P5-3b mono not wired)`; the updated CDEF test failed at `tools/cli/tests/test_cli.cpp:3661` with `REQUIRE_EQ(4, 0)`. GREEN: focused CDEF test passes 1 case / 56 assertions (noisy mono: deblock and CDEF streams/recons differ from baseline; 2x1 multi-tile encode); external probe 9 cases over noisy mono: 128x128 2x1 deblock (recon_diff 36), CDEF (3296), deblock+CDEF (3311), CDEF+restoration (4057), deblock+restoration (975), full chain (4071); 64x64 full chain (1952); 192x128 2x1 full chain (6208); 2-frame 128x128 2x1 full chain (8257): all enc/dec exit 0, streams/recons differ from baseline and FFmpeg/libdav1d decoded raw equals recon. libaom-av1 also decoded the 128x128 mono CDEF, full-chain and 2-frame full-chain outputs equal to recon (0 diff). FFmpeg acceptance includes `full_mono_128.obu`. Full `av1_cli_tests` 56/56 cases, 949,605 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 226.94 s; full Debug ASan CTest 25/25 in 884.30 s.
- Checkpoint 1 low-delay P deblock/CDEF (CDEF-4d R4b-8, 2026-12-30): `LowDelayPEncoder` now carries the deblock/CDEF flags from `av1_gpu_enc_create`. `lowDelayPEncodeMultiTile` applies deblock then CDEF after pass 1, snapshots the pre-CDEF recon for restoration boundaries, writes the picked deblock levels and CDEF strength into the frame header, and keeps the filtered recon when restoration is off; 64x64 sessions with deblock/CDEF route through this generalized helper. `applyDeblockToRecon8` gained an optional per-64x64-tile `DeblockBlockInfo` override (mode, refFrame0, txDepth, skip) so P-frame deblocking uses the decided tx depth; this fixed the P-frame deblock mismatch. RED evidence: pre-slice low-delay `--deblock` and `--cdef` exited 4 with `deblock low-delay P is not wired (P5-3b keyframes only)` and `CDEF low-delay P is not wired (P5 CDEF-1b keyframes only)`; the new `CDEF-4d R4b-8` test failed at `tools/cli/tests/test_cli.cpp:4096` with `REQUIRE_EQ(4, 0)` before implementation. An initial implementation left P-frame deblock mismatched by 29 pixels because the mi-grid used txDepth 0; the `DeblockBlockInfo` override fixed it. GREEN: new test `CDEF-4d R4b-8: CLI low-delay P deblock/CDEF changes recon` passes 1 case / 26 assertions for 128x128 2x2 and 64x64 2-frame sessions (deblock, CDEF and full chain differ from baseline). External probe 12 cases all enc/dec exit 0, streams/recons differ from baseline, and FFmpeg/libdav1d decoded raw equals recon: 128x128 2-frame 2x2 deblock (recon_diff 4531), CDEF (19909), deblock+CDEF (19838), full chain (24076); 128x128 4-frame 2x2 full chain (65955); 64x64 4-frame deblock (4588), CDEF (14567), full chain (18466); 192x128 4-frame 3x2 full chain (96634); mono 128x128 2-frame 2x2 deblock (4574), CDEF (15289), full chain (16531). 8-frame (two keyframes) 128x128 2x2 full chain: recon_len 196608, recon_diff 130915, decode equals recon. libaom-av1 also decoded the 128x128 2-frame 2x2 4:2:0 and mono full-chain outputs equal to recon (0 diff). FFmpeg acceptance includes `ldp128_full.obu` and `ldp_mono_full_4f.obu`. Full `av1_cli_tests` 57/57 cases, 949,631 assertions; full `av1_l6_pipeline_tests` 573/573 cases, 1,236,880 assertions; full `av1_l8_bitstream_tests` 68/68 cases, 11,585 assertions; full `av1_l10_filters_tests` 533/533 cases, 144,604 assertions; full Release CTest 25/25 in 232.51 s; full Debug ASan CTest 25/25 in 864.91 s.
- Checkpoint 1 10-bit keyframe deblock and CDEF (CDEF-4d R4b-9, 2026-12-30): added `pipeline::applyDeblockToRecon10` and `pipeline::applyCdefToRecon10` (uint16 planes and strides), highbd `keyframeDeblock10`/`keyframeCdef10` glue in av1_gpu_enc.cpp, and optional pre-CDEF context planes in `restorationDriveFrameHighbd`; both 10-bit keyframe encoders now run deblock, CDEF and restoration in reference order, and the assemblers carry the picked header parameters. 10-bit keyframes support deblock, CDEF, restoration and their full chain, single-tile and multi-tile, all-intra multi-frame, 4:2:0 and monochrome. 10-bit low-delay P deblock/CDEF remains refused; 10-bit low-delay P restoration remains supported. RED evidence: before this slice 10-bit `--deblock` returned exit 4 `10-bit deblock is not wired (P5-3b 8-bit only)` and the new `CDEF-4d R4b-9` test failed at `tools/cli/tests/test_cli.cpp:4134` with `REQUIRE_EQ(4, 0)`; the existing 10-bit CDEF refusal expectation also failed as `CHECK_EQ(0, 4)` once implemented. GREEN: new test `CDEF-4d R4b-9: CLI 10-bit keyframe deblock/CDEF and restoration` passes 1 case / 21 assertions. External probe over 13 cases, all enc/dec exit 0, stream and recon differ from baseline, FFmpeg/libdav1d decoded raw equals recon: 10-bit 128x128 single-frame deblock (recon_diff 177), CDEF (13950), deblock+CDEF (13996), full chain (16644); 128x128 2x1 full (16614); 128x128 2x2 full (16580); 192x128 2x1 full (23840); 2-frame all-intra 128x128 2x1 full (33321); 10-bit mono 128x128 deblock (161), CDEF (10513), full (11049), 2x1 full (11070), 2-frame 2x1 full (22218). libaom-av1 also decoded 10-bit 128x128 deblock, CDEF and full, mono full, and 2-frame multi-tile full outputs equal to recon (0 diff each). FFmpeg acceptance includes ten10_2f_tiles_full.obu. Full av1_cli_tests 58/58 cases, 949,653 assertions; av1_l6_pipeline_tests 573/573 cases, 1,236,880 assertions; av1_l8_bitstream_tests 68/68 cases, 11,585 assertions; av1_l10_filters_tests 533/533 cases, 144,604 assertions; Release CTest 25/25 in 227.90 s; Debug ASan CTest 25/25 in 882.82 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 10-bit low-delay P deblock and CDEF (CDEF-4d R4b-10, 2026-12-30): `lowDelayPEncodeFrame10` now runs deblock then CDEF after pass 1, snapshots the deblocked recon before CDEF for restoration boundaries, feeds the filtered recon into the highbd two-pass restoration drive, and writes the picked deblock levels and CDEF strength into the frame header. `applyDeblockToRecon10` gained the optional per-64x64-tile `DeblockBlockInfo` override; the 10-bit P deblock grid uses the signalled single-ref LAST, skip=0, tx_depth=0 HBD leaf state with the decided prediction mode. The `av1_gpu_enc_create` refusals for 10-bit low-delay P deblock/CDEF were removed. RED evidence: the new `CDEF-4d R4b-10: CLI 10-bit low-delay deblock/CDEF changes recon` test failed at `tools/cli/tests/test_cli.cpp:4201` (then line 4200 before the `requireDeblockDiff` test edit) with `REQUIRE_EQ(encode({"--deblock"}, recGot), 0)` values `4, 0` and CLI error `10-bit deblock low-delay P is not wired (keyframes only)`; the updated `CDEF-4d R4b-9` refusal checks failed at lines 4163 and 4168 with `CHECK_EQ(4, 0)` for `--deblock` and `--cdef` on a 2-frame 128x128 10-bit low-delay session. GREEN: focused R4b-10 test passes 1 case / 32 assertions (128x128 2x2 and 64x64 sessions: deblock, CDEF and full chain recon differs from baseline, with 64x64 deblock equal as in the 8-bit R4b-8 cell); focused R4b-9 test passes 1 case / 23 assertions. External probe over 12 low-delay cases (4:2:0 and monochrome; 64x64 single-tile 4-frame, 128x128 2x2 2/4/8-frame, 192x128 3x2 4-frame; deblock, CDEF, deblock+CDEF and full chain): all enc/dec exit 0, streams/recons differ from baseline, FFmpeg/libdav1d decoded raw equals recon, and libaom-av1 also equals recon on the 2-frame 128x128 4:2:0/mono and 64x64 mono cases. Measured recon_diffs: 128 2f 2x2 deblock 16467, CDEF 36677, deblock+CDEF 36758, full 39742; 128 4f full 87765; 128 8f full 175389; 64x64 4f full 23398; 192x128 4f full 130576; mono 128 2f deblock 12772, CDEF 25576, full 26374; mono 64 4f full 15631. An intermediate implementation left the P frame luma mismatched (144 bytes) because the deblock grid used the downshifted decision's tx_depth/skip while `encodeHbd10InterLeaf` signals skip=0/tx_depth=0; the corrected block state fixed it. The FFmpeg acceptance script includes `ten10_ldp128_2f_full.obu`. Full `av1_cli_tests` 59/59 cases, 949,687 assertions; full Release CTest 25/25 in 259.96 s; full Debug ASan CTest 25/25 in 905.61 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 lossless filter combinations (CDEF-4d R4b-11, 2026-12-30): lossless frames now accept the deblock, CDEF and restoration flags and bypass the filters, matching the reference (md_config_process.c:1035-1048 clears dlf_ctrls/cdef_level when coded_lossless and enable_restoration when all_lossless; the header writer omits the loop-filter/CDEF/restoration syntax in those cases). The create refusals for qp 0 with these flags were removed, the cdef/restoration 64-alignment check now applies only to lossy frames, and every encode path guards filter application with qp != 0: `encodeKeyframeTileGrid`, `encodeKeyframeTileGrid10`, `encodeKeyframeTilesGrid`, `encodeKeyframeTilesGrid10`, `lowDelayPEncodeMultiTile`, `lowDelayPEncodeFrame` (keyframe and P restoration arms) and `lowDelayPEncodeFrame10`. RED evidence: the new `CDEF-4d R4b-11: lossless bypasses deblock/CDEF/restoration flags` test failed at `tools/cli/tests/test_cli.cpp:4249` with `REQUIRE_EQ(encode({"--deblock", "--cdef", "--restoration"}, outGot, recGot), 0)` values `4, 0` and CLI error `deblock lossless is not wired (P5-3b qindex 1..255)`; the updated `P5 CDEF-1b` and `CDEF-4d R4b-2` lossless refusal checks were changed to expect success. GREEN: R4b-11 test passes 1 case / 82 assertions (8-bit 128x128 keyframe single/multi-tile, 8-bit and 10-bit 176x144 partial-edge keyframes, 128x128 10-bit keyframe, 8-bit 64x64 2-frame low-delay P and 10-bit 64x64 2-frame low-delay P: flagged lossless recon equals baseline lossless recon); focused `P5 CDEF-1b` 1 case / 82 assertions; focused `CDEF-4d R4b-2` 1 case / 99 assertions. External probe over 17 lossless cases (8/10-bit keyframe and low-delay P, 4:2:0 and monochrome, single/multi-tile, partial-edge 176x144, full chain and single-flag/restoration-only arms): all enc/dec exit 0, recon equals source, decoded raw equals recon and source with FFmpeg/libdav1d and libaom-av1. The FFmpeg acceptance script includes `ldp128_lossless_filters.obu` and `ten10_ldp128_2f_lossless_filters.obu`. Full `av1_cli_tests` 60/60 cases, 949,747 assertions; full Release CTest 25/25 in 242.95 s; full Debug ASan CTest 25/25 in 882.35 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit 4:4:4 lossless keyframes (4:4:4 slice 1, 2026-12-30): added `AV1_GPU_CHROMA_444`, C444 y4m parsing, HIGH-profile SPS color config (profile 1, subsampling 0/0) through a `StreamConfig.chroma444` field, and a `chroma444` option on `pipeline::encodeFrameKeyframeGridQ`. The lossless keyframe walk now uses full-size chroma planes with chroma block size equal to luma (the 64x64 leaf emits 4x4 WHT TUs for U then V at luma coordinates), and `av1_gpu_enc`/CLI return and write full-size U/V recon. Supported surface: 8-bit 4:4:4 lossless single-tile keyframes at width/height multiples of 64, single-frame and all-intra multi-frame; 4:4:4 lossy, 10-bit 4:4:4, 4:4:4 low-delay P/multi-tile and 4:2:2 are refused at create for later slices. RED evidence: the new `Checkpoint 1: 8-bit 4:4:4 lossless keyframes` test failed at `tools/cli/tests/test_cli.cpp:4364` (doctest reported line 4366) with `REQUIRE_EQ(runCli({... "--lossless" ...}), 0)` values `3, 0` and CLI error `y4m chroma 444 is not supported (420/mono only)`; the y4m header test failed at `tools/cli/tests/test_cli.cpp:318` on `C444`. GREEN: focused 4:4:4 test passes 1 case / 17 assertions; focused `P4-8: y4m header parse grid` 1 case / 155 assertions; full `av1_cli_tests` 61/61 cases, 949,792 assertions. External probe over 6 cases (64x64 1f, 128x128 1f, 192x128 1f, 256x128 1f, 128x128 2f, and 128x128 2f with the bypassed lossless filter flags): all enc/dec exit 0, recon equals source, and FFmpeg/libdav1d and libaom-av1 decoded raw equals the 4:4:4 source bytes. FFmpeg acceptance includes `y444_lossless_128_2f.obu`. Full Release CTest 25/25 in 229.57 s; full Debug ASan CTest 25/25 in 877.58 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit 4:4:4 lossy keyframes (4:4:4 slice 2, 2026-12-30): the 4:4:4 lossless-only create refusal was removed; 8-bit 4:4:4 lossy single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) now encode. Each 64x64 chroma block is a DC_PRED block at luma coordinates coded as four TX_32X32 DCT_DCT TUs per plane with per-TU prediction from the current reconstruction (AV1 caps chroma transforms at TX_32X32 via av1_get_adjusted_tx_size(TX_64X64)); chroma coefficient buffers hold 4x1024 entries per leaf. 4:4:4 in-loop filters are refused for lossy frames (lossless frames bypass the flags), and 4:4:4 low-delay P/multi-tile remain refused. RED evidence: the extended `Checkpoint 1: 8-bit 4:4:4 keyframes` test failed at `tools/cli/tests/test_cli.cpp:4383` (doctest reported line 4385) with `REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0)` values `4, 0` and CLI error `4:4:4 lossy keyframes are not wired yet (lossless only)`. An intermediate implementation used one TX_64X64 chroma TU and failed decoder conformance (libaom rejected, libdav1d differed); the four-TX_32X32 per-TU prediction form fixed it. GREEN: focused across both 4:4:4 slices 1 case / 31 assertions; full `av1_cli_tests` 61/61 cases, 949,806 assertions. External probe over 6 lossy cases (64x64 1f q100, 128x128 1f q100/q50, 192x128 1f q100, 256x128 1f q100, 128x128 2f q100): all enc/dec exit 0, recon differs from source, and FFmpeg/libdav1d and libaom-av1 decoded raw equals encoder recon. FFmpeg acceptance includes `y444_lossy_128_2f.obu`. Full Release CTest 25/25 in 232.07 s; full Debug ASan CTest 25/25 in 880.51 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit 4:4:4 multi-tile keyframes (4:4:4 slice 3, 2026-12-30): the 4:4:4 multi-tile create refusal was removed; 8-bit 4:4:4 lossless and lossy keyframes now encode with explicit tile logs (2x1/2x2 and other accepted uniform grids; single-frame and all-intra multi-frame) at width/height multiples of 64. `encodeFrameKeyframeTilesQ` gained a trailing `chroma444` flag, the multi-tile grid geometry uses full-size chroma planes (cw=W, ch=H) for 4:4:4, and `encodeKeyframeTilesGrid` allocates 4x1024 chroma coefficient slots per leaf and passes the flag through; the per-tile 64x64 leaf chroma paths are the same four-TX_32X32 lossy / 4x4 WHT lossless branches as slices 1-2. 4:4:4 in-loop filters are still refused for lossy frames; 4:4:4 low-delay P, 10-bit 4:4:4 and all 4:2:2 remain open. RED evidence: the extended `Checkpoint 1: 8-bit 4:4:4 keyframes` test failed at `tools/cli/tests/test_cli.cpp:4409` (doctest reported line 4411) with `REQUIRE_EQ(runCli({... "--lossless", "--tiles", "2x1", "--recon" ...}), 0)` values `4, 0` and CLI error `4:4:4 multi-tile is not wired`. GREEN: focused 4:4:4 test 1 case / 38 assertions; full `av1_cli_tests` 61/61 cases, 949,813 assertions. External probe over 8 multi-tile cases (lossless and qp100 for 128x128 1f 2x1, 128x128 2f 2x2, 192x128 1f 2x1, 256x128 2f 2x2): all enc/dec exit 0, lossless recon equals source, lossy recon differs from source (diffs 44,515 / 89,009 / 66,645 / 178,497), and FFmpeg/libdav1d and libaom-av1 decoded raw equals encoder recon. FFmpeg acceptance includes `y444_mt_lossless_128_2f.obu` and `y444_mt_lossy_128_2f.obu`. Full Release CTest 25/25 in 229.20 s; full Debug ASan CTest 25/25 in 882.12 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:4:4 lossless keyframes (4:4:4 slice 4, 2026-12-30): 10-bit C444p10 y4m input, HIGH-profile 10-bit SPS and full-size chroma planes are wired for lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame). `encodeFrameKeyframeGridHbd10Q` gained a trailing `chroma444` flag: the guard requires non-monochrome lossless 64-multiple frames, cw/ch become width/height, and the leaf64 lossless chroma walk emits 4x4 WHT TUs over full-size U/V planes with BLOCK_64X64 chroma blocks; `encodeKeyframeTileGrid10` sizes/loads/recons full-size chroma and passes the flag; `validateStream` admits HIGH-profile 10-bit 4:4:4; CLI default U/V strides for 10-bit 4:4:4 are width*2 bytes. 10-bit 4:4:4 lossy/multi-tile and all 4:4:4 low-delay P remain refused; 4:4:4 in-loop filters remain refused for 8-bit lossy frames. RED evidence: the new `Checkpoint 1: 10-bit 4:4:4 lossless keyframes` test failed at `tools/cli/tests/test_cli.cpp:4483` (doctest reported line 4485) with `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `3, 0` and CLI error `y4m chroma 444p10 is not supported (8-bit 420/mono/444 only)`; the C444p10 row of `P4-8: y4m header parse grid` failed at `test_cli.cpp:349` (`REQUIRE(r.ok())` false). GREEN: focused 10-bit 4:4:4 + y4m header tests 2 cases / 177 assertions; full `av1_cli_tests` 62/62 cases, 949,835 assertions. External probe over 5 lossless cases (64x64 1f, 128x128 1f, 128x128 2f, 192x128 1f, 256x128 1f): all enc/dec exit 0, recon == source, and FFmpeg/libdav1d and libaom-av1 decoded raw (yuv444p10le) equals encoder recon/source. FFmpeg acceptance includes `y444p10_lossless_64_2f.obu`. Full Release CTest 25/25 in 252.98 s; full Debug ASan CTest 25/25 in 886.77 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:4:4 lossy keyframes (4:4:4 slice 5, 2026-12-30): 10-bit 4:4:4 lossy single-tile keyframes at width/height multiples of 64 now encode (single-frame and all-intra multi-frame); each 64x64 chroma block is a DC_PRED block at luma coordinates coded as four TX_32X32 DCT_DCT TUs per plane with per-TU DC prediction from the current reconstruction in raster order, emitted as BLOCK_64X64 chroma blocks with full-size U/V recon (HBD transform/quant/recon). 10-bit 4:4:4 multi-tile remains refused, and 4:4:4 in-loop filters are refused for all lossy frames (8-bit and 10-bit; lossless frames keep the bypass). RED evidence: the new `Checkpoint 1: 10-bit 4:4:4 lossy keyframes` test failed at `tools/cli/tests/test_cli.cpp:4531` with `REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0)` values `4, 0` and CLI error `10-bit 4:4:4 lossy keyframes are not wired yet (lossless only)`; the lossless test's lossy-refusal check was removed and the stale P4-10a `10-bit chroma 2 (4:2:2)` bad-config entry (enum value 2 is now supported 4:4:4) became `10-bit chroma 3 (invalid)`. GREEN: focused 10-bit 4:4:4 tests (lossless + lossy) 2 cases / 33 assertions; full `av1_cli_tests` 63/63 cases, 949,853 assertions. External probe over 6 lossy cases (64x64 1f q100, 128x128 1f q100/q50, 128x128 2f q100, 192x128 1f q100, 256x128 1f q100): all enc/dec exit 0, recon differs from source (10,922 / 44,677 / 43,830 / 89,455 / 67,892 / 90,479 bytes), and FFmpeg/libdav1d and libaom-av1 decoded raw yuv444p10le equals encoder recon. FFmpeg acceptance includes `y444p10_lossy_64_2f.obu`. Full Release CTest 25/25 in 252.24 s; full Debug ASan CTest 25/25 in 886.48 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:4:4 multi-tile keyframes (4:4:4 slice 6, 2026-12-30): 10-bit 4:4:4 lossless and lossy keyframes now encode with explicit tile logs (2x1/2x2 and other accepted uniform grids; single-frame and all-intra multi-frame) at width/height multiples of 64. `encodeKeyframeTilesGrid10` derives full-size chroma geometry for 4:4:4 (cw/ch = W/H), copies full-size source tiles and writes full-size recon tiles, sizes per-tile U/V buffers to the tile dimensions, and passes the trailing `chroma444` flag to every per-tile HBD walk; the create refusal for 10-bit 4:4:4 multi-tile was removed. 4:4:4 in-loop filters remain refused for lossy frames (8-bit and 10-bit), so multi-tile 4:4:4 runs the unfiltered keyframe paths; 4:4:4 low-delay P and all 4:2:2 remain open. RED evidence: the extended 10-bit 4:4:4 tests failed at `tools/cli/tests/test_cli.cpp:4512` (lossless) and `tools/cli/tests/test_cli.cpp:4563` (lossy), both `REQUIRE_EQ(runCli({... "--tiles", "2x1", "--recon" ...}), 0)` values `4, 0` with CLI error `10-bit 4:4:4 multi-tile is not wired yet (single-tile keyframes only)`; the old refusal checks in both tests became positive multi-tile recon checks. GREEN: focused 10-bit 4:4:4 tests (lossless + lossy) 2 cases / 40 assertions; full `av1_cli_tests` 63/63 cases, 949,860 assertions. External probe over 8 multi-tile cases (lossless and qp100 for 128x128 1f 2x1, 128x128 2f 2x2, 192x128 1f 2x1, 256x128 2f 2x2): all enc/dec exit 0, lossless recon equals source (recon_diff=0), lossy recon differs from source (44,684 / 89,581 / 67,869 / 181,406 bytes), and FFmpeg/libdav1d and libaom-av1 decoded raw yuv444p10le equals encoder recon. FFmpeg acceptance includes `y444p10_mt_lossless_128_2f.obu` and `y444p10_mt_lossy_128_2f.obu`. Full Release CTest 25/25 in 228.21 s; full Debug ASan CTest 25/25 in 875.41 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 4:4:4 deblock (4:4:4 slice 7, 2026-12-30): deblocking is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame). `DeblockContext` gained `chromaSubsamplingX/Y` (default 1/1 so every 4:2:0 path is unchanged); `loopFilterSb` takes chroma plane subsampling from the context and `setupDstPlanes` derives chroma dims/strides from the plane subsampling, so with 0/0 the existing chroma tx-size (TX_32X32 inside a 64x64 block) and PU-edge logic filters internal 32px chroma edges as well as coding-block edges. `applyDeblockToRecon8/10` gained a trailing `chroma444` flag (cStride >= full chroma width); `deblockEncRecon` and `keyframeDeblock10` size/copy full-size chroma scratch. Create now refuses only CDEF/restoration on 4:4:4 lossy frames (`4:4:4 CDEF/restoration are not wired yet (deblock only; lossless frames bypass the flags)`). RED evidence: the 8-bit 4:4:4 test failed at `tools/cli/tests/test_cli.cpp:4465` and the 10-bit 4:4:4 lossy test at `tools/cli/tests/test_cli.cpp:4598`, both `REQUIRE_EQ(runCli({... "--qp", "100", "--deblock", "--recon" ...}), 0)` values `4, 0` with CLI error `4:4:4 in-loop filters are not wired yet (lossless frames bypass the flags)`. The 8-bit positive check uses `--qp 200` because at qp 100 the 8-bit chroma filter level is zero and a single 64x64 SB has no internal luma edge (recon would match the unfiltered baseline). GREEN: focused 4:4:4 tests (8-bit + 10-bit) 3 cases / 92 assertions; full `av1_cli_tests` 63/63 cases, 949,874 assertions. External probe over 6 deblock cases (8-bit 64x64 1f q200, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100; 10-bit 64x64 1f q100, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100): all enc/dec exit 0, stream and recon differ from the unfiltered baseline (recon diffs vs baseline 82 / 64 / 50 and 453 / 4,969 / 3,669 bytes), and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg acceptance includes `y444_deblock_128_2f.obu` and `y444p10_deblock_128_2f.obu`. Full Release CTest 25/25 in 228.90 s; full Debug ASan CTest 25/25 in 875.30 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 4:4:4 CDEF (4:4:4 slice 8, 2026-12-30): CDEF is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame), including the `--deblock --cdef` chain. `CdefFrameCtx` gained trailing `chromaSubsamplingX/Y` (default 1/1) and `cdefFrame` derives xdec/ydec from it; the 8-bit `cdefFilterFbLbd` dispatch sends 4:4:4 chroma (xdec=ydec=0, pli!=0) directly to `cdefFilterFbLbdImpl` with BLOCK_8X8, pli=1 and isLuma=0 so chroma strength/damping semantics apply with the luma-derived 8x8 direction reused, matching libaom `av1_cdef_filter_fb` (the pinned SVT enc_cdef.c hardcodes 4:2:0); the 16-bit `cdefFilterFb` already handled xdec=ydec=0 with pli=1. `applyCdefToRecon8/10` gained a trailing `bool chroma444 = false` (cStride >= full chroma width, full-size padded chroma, ctx subsampling 0/0), and the l20 `cdefApplyEnc`/`keyframeCdef10` glue pass the full-size chroma stride and flag. Create now refuses only restoration on 4:4:4 lossy frames (`4:4:4 restoration is not wired yet (deblock/CDEF only; lossless frames bypass the flags)`). RED evidence: the 8-bit 4:4:4 test failed at `tools/cli/tests/test_cli.cpp:4485` and the 10-bit 4:4:4 lossy test at `tools/cli/tests/test_cli.cpp:4633`, both `REQUIRE_EQ(runCli({... "--qp", "100", "--cdef", "--recon" ...}), 0)` values `4, 0` with CLI error `4:4:4 CDEF/restoration are not wired yet (deblock only; lossless frames bypass the flags)`. GREEN: focused 4:4:4 tests 3 cases / 106 assertions; full `av1_cli_tests` 63/63 cases, 949,888 assertions. External probe over 8 CDEF/chain cases (8-bit 64x64 1f q100, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100 with --cdef and 128x128 2f 2x1 q100 with --deblock --cdef; 10-bit same): all enc/dec exit 0, stream and recon differ from the unfiltered baseline (recon diffs vs baseline 852 / 7,279 / 5,467 / 7,326 and 781 / 20,597 / 20,549 / 23,971 bytes), and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg acceptance includes `y444_cdef_128_2f.obu`, `y444_full_128_2f.obu`, `y444p10_cdef_128_2f.obu` and `y444p10_full_128_2f.obu`. Full Release CTest 25/25 in 229.57 s; full Debug ASan CTest 25/25 in 880.92 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 4:4:4 restoration (4:4:4 slice 9, 2026-12-30): restoration is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame), alone and in the full `--deblock --cdef --restoration` chain. `restorationDriveFrame`/`restorationDriveFrameHighbd` gained a trailing `chroma444` flag (full-size chroma dims, `RestCm`/`SaverCm` subsampling 0/0, Highbd forwards it to the 8-bit search drive); the l20 keyframe glue passes full-size chroma strides and the flag, sets SaverCm subsampling 0/0, and the 8-bit single-tile pass-1 walk and multi-tile pass-2 tile walk carry chroma444. `encodeRestorationMode` now writes the chroma restoration unit-size bit only when `min(subsampling_x, subsampling_y) != 0` (AV1 spec 5.9.20 / libaom `read_restoration_mode`); for 4:4:4 the decoder derives chroma unit size from the luma size without reading a bit. The first probe run caught this: libdav1d rejected the streams with `zero_bit out of range: 1, but must be in [0,0]` in av1_frame_merge; gating the bit fixed it. Create now refuses only low-delay P on 4:4:4 frames; lossless frames keep the filter bypass. RED evidence: the 8-bit 4:4:4 test failed at `tools/cli/tests/test_cli.cpp:4503` and the 10-bit 4:4:4 lossy test at `tools/cli/tests/test_cli.cpp:4671`, both `REQUIRE_EQ(runCli({... "--qp", "100", "--restoration", "--recon" ...}), 0)` values `4, 0` with CLI error `4:4:4 restoration is not wired yet (deblock/CDEF only; lossless frames bypass the flags)`. GREEN: focused 4:4:4 tests 3 cases / 126 assertions; full `av1_cli_tests` 63/63 cases, 949,908 assertions. External probe over 8 restoration/full-chain cases (8-bit 64x64 1f q100, 128x128 2f 2x1 q100, 192x128 1f 2x1 q100 with --restoration and 128x128 2f 2x1 q100 with --deblock --cdef --restoration; 10-bit same): all enc/dec exit 0, stream and recon differ from the unfiltered baseline (recon diffs vs baseline 1,722 / 2,863 / 1,247 / 9,997 and 4,113 / 6,432 / 3,616 / 27,455 bytes), and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. FFmpeg acceptance includes `y444_restoration_128_2f.obu`, `y444_restoration_full_128_2f.obu`, `y444p10_restoration_128_2f.obu` and `y444p10_restoration_full_128_2f.obu`. Full Release CTest 25/25 in 229.31 s; full Debug ASan CTest 25/25 in 886.50 s; FATE PASS 32 / FAIL 0. The l7 restoration-header fixture `c2Pcs` now declares 4:2:0 subsampling explicitly and `encodeRestorationMode type grid + unit bits vs oracle` gained a 4:4:4 case asserting 7 bits (no chroma unit-size bit); full `av1_l7_entropy_tests` 155/155 cases, 108,960 assertions.

- Checkpoint 1 8-bit 4:4:4 partial-edge keyframes (4:4:4 slice 10, 2026-12-30): 8-bit 4:4:4 lossless and lossy single-tile keyframes now encode on the generic keyframe-grid geometry (partial-edge 16x16 leaves and clipped 64x64 leaves; 176x144, 40x48 and 16x16 tested). `encodeKeyframeGridLeaf16` gained 4:4:4 branches: lossless full-size 4x4 WHT chroma TUs over 16x16 with BLOCK_16X16 chroma blocks; lossy a 16x16 DC_PRED chroma block at luma coordinates coded as one TX_16X16 DCT_DCT TU per plane. `encodeFrameKeyframeGridQ` no longer requires 64-multiple dims for chroma444 (only refuses monochrome), and create accepts 8-bit 4:4:4 on the generic grid. 10-bit 4:4:4 still requires 64-multiple dims; multi-tile still requires 64-multiple dims; partial-edge 4:4:4 is unfiltered (deblock refused explicitly, CDEF/restoration keep their 64-multiple refusals). RED evidence: the new `Checkpoint 1: 8-bit 4:4:4 partial-edge keyframes` test failed at `tools/cli/tests/test_cli.cpp:4562` with `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `4, 0` and CLI error `4:4:4 keyframes require width/height multiples of 64` (176x144 first). GREEN: focused partial-edge test 1 case / 27 assertions; full `av1_cli_tests` 64/64 cases, 949,935 assertions. External probe over 6 cases (176x144, 40x48, 16x16; lossless and qp100): lossless recon_diff=0 with decoded raw == recon == source; lossy recon_diff 68,579 / 5,168 / 656 bytes with decoded raw == encoder recon; FFmpeg/libdav1d and libaom-av1 both match. FFmpeg acceptance includes `y444_pe_lossless_176x144.obu` and `y444_pe_lossy_176x144.obu`. Full Release CTest 25/25 in 231.95 s; full Debug ASan CTest 25/25 in 887.78 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:4:4 partial-edge keyframes (4:4:4 slice 11, 2026-12-30): 10-bit 4:4:4 lossless and lossy single-tile keyframes now encode on the generic keyframe-grid geometry (176x144, 40x48 and 16x16 tested; partial-edge 16x16 leaves and clipped 64x64 leaves). The HBD leaf16 gained 4:4:4 branches: lossless full-size 4x4 WHT chroma TUs over 16x16 with BLOCK_16X16 chroma blocks; lossy a 16x16 DC_PRED chroma block at luma coordinates coded as one TX_16X16 HBD DCT_DCT TU per plane (`highbdFwdTxfmHb`, `quantizeFpHb` logScale 0, `writeBlockCoeffs` TX_16X16/BLOCK_16X16, `invTxfm2dAddHb` TX_16X16). `encodeFrameKeyframeGridHbd10Q` no longer requires 64-multiple dims for chroma444 (only refuses monochrome), and create accepts 10-bit 4:4:4 on the generic grid. Multi-tile still requires 64-multiple dims and partial-edge 4:4:4 remains unfiltered (deblock refused explicitly; CDEF/restoration keep their 64-multiple refusals). RED evidence: the new `Checkpoint 1: 10-bit 4:4:4 partial-edge keyframes` test failed at `tools/cli/tests/test_cli.cpp:4782` with `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `4, 0` and CLI error `10-bit 4:4:4 keyframes require width/height multiples of 64` (176x144 first). GREEN: focused partial-edge test 1 case / 41 assertions; full `av1_cli_tests` 65/65 cases, 949,976 assertions. External probe over 6 cases (176x144, 40x48, 16x16; lossless and qp100, decoded as yuv444p10le): lossless recon_diff=0 with decoded raw == recon == source; lossy recon_diff 69,671 / 5,368 / 698 bytes with decoded raw == encoder recon; FFmpeg/libdav1d and libaom-av1 both match. FFmpeg acceptance includes `y444p10_pe_lossless_176x144.obu` and `y444p10_pe_lossy_176x144.obu`. Full Release CTest 25/25 in 232.45 s; full Debug ASan CTest 25/25 in 889.88 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 4:4:4 deblock on partial-edge keyframes (4:4:4 slice 12, 2026-12-30): deblocking is wired for lossy 8-bit and 10-bit 4:4:4 keyframes on the generic partial-edge keyframe grid (176x144, 40x48; 16x16 has no deblockable edge). The explicit partial-edge 4:4:4 deblock create refusal was removed; the existing deblock driver already handles generic mi grids (`keyframeTreeMiBsize`) and per-plane chroma subsampling (0/0 for 4:4:4), and the l20 deblock glue uses full-size chroma scratch, so no further driver change was needed. CDEF and restoration remain restricted to 64-multiple dimensions (general partial-edge follow-up for every chroma format); 4:4:4 low-delay P and all 4:2:2 remain open. RED evidence: the 8-bit partial-edge test failed at `tools/cli/tests/test_cli.cpp:4594` and the 10-bit partial-edge test at `tools/cli/tests/test_cli.cpp:4833`, both `REQUIRE_EQ(runCli({... "--qp", "100", "--deblock", "--recon" ...}), 0)` values `4, 0` with CLI error `4:4:4 deblock requires width/height multiples of 64 (partial-edge 4:4:4 is unfiltered for now)`. GREEN: focused partial-edge tests (8-bit + 10-bit) 2 cases / 84 assertions; full `av1_cli_tests` 65/65 cases, 949,992 assertions. External probe over 6 deblock cases (8-bit 176x144 q100, 40x48 q200, 16x16 q100; 10-bit same at q100): all enc/dec exit 0; recon differs from unfiltered baseline where edges exist (diff vs baseline 137 / 181 and 5,431 / 312 bytes; 0 for the 16x16 single-leaf frame); FFmpeg/libdav1d and libaom-av1 decode raw yuv444p/yuv444p10le to encoder recon. FFmpeg acceptance includes `y444_pe_deblock_176x144.obu` and `y444p10_pe_deblock_176x144.obu`. Full Release CTest 25/25 in 231.84 s; full Debug ASan CTest 25/25 in 891.04 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit 4:2:2 lossless keyframes (4:2:2 slice 1, 2026-12-30): added `AV1_GPU_CHROMA_422` (=3), C422 y4m input (chroma=3, chroma plane size (w/2)*h), CLI chroma mapping and 4:2:2 recon output sizing, `StreamConfig.chroma422` with PROFESSIONAL profile (2) and subsampling 1/0, and `validateStream` admission of 8-bit profile-2 4:2:2. The 8-bit keyframe grid walk gained `KeyframeGridCtx.chroma422` (cw=W/2, ch=H): the lossless leaf64 chroma walk uses full-height chroma (uvY=py, uvH=vh, tileY0 full) and BLOCK_32X64 chroma blocks with 4x4 WHT TUs. Create accepts 8-bit 4:2:2 lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame); 10-bit, lossy, multi-tile, non-64-multiple and low-delay P 4:2:2 are refused. The full CLI initially crashed in `P4-9: lossless multi-tile all-intra multi-frame reconstructs exactly` (SIGSEGV) because `KeyframeGridCtx::chroma422` was uninitialized in the multi-tile walk; fixed by default-initializing `chroma444`/`chroma422` and setting `g.chroma422 = 0` in `encodeFrameKeyframeTilesQ`. RED evidence: the new `Checkpoint 1: 8-bit 4:2:2 lossless keyframes` test failed at `tools/cli/tests/test_cli.cpp:4896` with `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `3, 0` and CLI input error `y4m chroma 422 is not supported (8/10-bit 420/mono and 444 only)`; the y4m header grid gained the C422 good row (chroma 3, 8-bit) and lost the C422 unsupported row; invalid chroma enum tests moved to chroma=4 (8-bit) and 10-bit chroma=3 (4:2:2 not wired). GREEN: focused 4:2:2 test 1 case / 18 assertions; full `av1_cli_tests` 66/66 cases, 950,014 assertions. External probe over 4 lossless cases (64x64 1f, 128x128 1f, 128x128 2f, 192x128 1f): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p equal to recon/source. FFmpeg acceptance includes `y422_lossless_128_2f.obu`. Full Release CTest 25/25 in 231.97 s; full Debug ASan CTest 25/25 in 895.32 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:2:2 lossless keyframes (4:2:2 slice 2, 2026-12-30): added C422p10 y4m input (chroma=3, 10-bit, 2-byte little-endian samples, chroma plane (w/2)*h*2); `validateStream` admits 10-bit PROFESSIONAL profile (2) 4:2:2 (the SPS writer emits the profile-2 10-bit depth bits and derives subsampling 1/0). `encodeFrameKeyframeGridHbd10Q` gained a trailing `chroma422` flag: cw=W/2, ch=H; the lossless leaf64 chroma walk uses full-height chroma and BLOCK_32X64 chroma blocks with HBD 4x4 WHT TUs. `encodeKeyframeTileGrid10` derives cw/ch for chroma422 and passes the flag; `encodeKeyframeTilesGrid10` refuses 4:2:2 defensively. Create accepts 10-bit 4:2:2 lossless single-tile keyframes at 64-multiple dims (single-frame and all-intra multi-frame); lossy, multi-tile, non-64-multiple and low-delay P 4:2:2 remain refused. RED evidence: the new `Checkpoint 1: 10-bit 4:2:2 lossless keyframes` test failed at `tools/cli/tests/test_cli.cpp:4975` with `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `3, 0` and CLI input error `y4m chroma 422p10 is not supported (8/10-bit 420/mono, 8-bit 444 and 8-bit 422 only)`; the y4m header grid gained the C422p10 good row (chroma 3, 10-bit). GREEN: focused 4:2:2 10-bit test 1 case / 18 assertions; full `av1_cli_tests` 67/67 cases, 950,039 assertions. External probe over 4 lossless cases (64x64 1f, 128x128 1f, 128x128 2f, 192x128 1f): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p10le equal to recon/source. FFmpeg acceptance includes `y422p10_lossless_128_2f.obu`. Full Release CTest 25/25 in 232.23 s; full Debug ASan CTest 25/25 in 893.33 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit 4:2:2 lossless multi-tile keyframes (4:2:2 slice 3, 2026-12-30): `encodeFrameKeyframeTilesQ` gained a trailing `chroma422` flag (guard: non-monochrome lossless 64-multiple; cw=W/2, ch=H; g.chroma422 set per tile so the lossless leaf64 full-height BLOCK_32X64 chroma path runs per tile). The 8-bit `encodeKeyframeTilesGrid` derives cw/ch and passes the flag; the 10-bit `encodeKeyframeTilesGrid10` derives cw/ch and per-tile tcw/tch, copies full-height chroma tiles and writes full-height chroma recon, and passes the flag to every per-tile HBD walk. Create no longer refuses multi-tile 4:2:2; lossy and low-delay P 4:2:2 remain refused. RED evidence: the 8-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:4917` and the 10-bit 4:2:2 test at `tools/cli/tests/test_cli.cpp:5002`, both `REQUIRE_EQ(runCli({... "--lossless", "--tiles", "2x1", "--recon" ...}), 0)` values `4, 0` with CLI error `4:2:2 multi-tile is not wired yet (single-tile keyframes only)`. GREEN: focused 4:2:2 tests 2 cases / 42 assertions; full `av1_cli_tests` 67/67 cases, 950,045 assertions. External probe over 6 multi-tile cases (8-bit and 10-bit for 128x128 2f 2x1, 192x128 1f 2x1, 256x128 2f 2x2): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to recon/source. FFmpeg acceptance includes `y422_mt_lossless_128_2f.obu` and `y422p10_mt_lossless_128_2f.obu`. Full Release CTest 25/25 in 233.54 s; full Debug ASan CTest 25/25 in 895.69 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit 4:2:2 lossless partial-edge keyframes (4:2:2 slice 4, 2026-12-30): the 8-bit `encodeKeyframeGridLeaf16` lossless chroma walk and the HBD `leaf16` lambda generalize to 4:2:2 (uvX=px/2, uvY=py, 8x16 chroma, BLOCK_8X16, full-height chroma tile origin); the `chroma422` guards in `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeGridHbd10Q` require only non-monochrome lossless frames, and create drops the 4:2:2 non-64 refusal. 4:2:2 lossless single-tile keyframes now cover the generic partial-edge keyframe grid; multi-tile 4:2:2 stays on the 64-multiple tile surface and lossy/low-delay P 4:2:2 remain refused. RED evidence: the extended 8-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:4932` and the 10-bit test at `tools/cli/tests/test_cli.cpp:5044`, `REQUIRE_EQ(runCli({... "--lossless", "--recon" ...}), 0)` values `4, 0` with CLI errors `4:2:2 keyframes require width/height multiples of 64` and `keyframe walk/assembly failed (rc=-4)`. GREEN: focused 4:2:2 tests 2 cases / 66 assertions; full `av1_cli_tests` 67/67 cases, 950,069 assertions; external probe over 10 partial-edge cases (8/10-bit for 176x144 1f/2f, 64x80 1f, 96x64 1f, 40x48 2f): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to recon/source; FFmpeg acceptance includes `y422_pe_lossless_176x144.obu` and `y422p10_pe_lossless_176x144.obu`; full Release CTest 25/25 in 234.03 s; full Debug ASan CTest 25/25 in 896.54 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit 4:2:2 lossy keyframes (4:2:2 slice 5, 2026-12-30): a 64x64 luma leaf maps to a 32x64 chroma block coded as two TX_32X32 DCT_DCT TUs per plane (AV1 4:2:2 chroma tx for a 64x64 luma block is TX_32X32, not TX_32X64; an initial TX_32X64 attempt was rejected by both decoders). The `encodeKeyframeGridLeaf64` chroma422 lossy branch runs at luma coordinates (uvX=px/2, uvY=py), predicts each 32x32 TU from the current chroma recon, and emits with bsize BLOCK_32X64; both single-tile and multi-tile coefficient allocations reserve two 1024-coefficient chroma TUs per leaf (the multi-tile allocation was the cause of an encoder crash in the first 2x2/2x1 probe run). Create accepts 8-bit 4:2:2 lossy single/multi-tile keyframes at 64-multiple dims and refuses 10-bit lossy, lossy partial-edge, 4:2:2 in-loop filters on lossy frames and low-delay P. RED evidence: the extended 8-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:4933`, REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 lossy keyframes are not wired yet (lossless only)`. GREEN: focused 8-bit 4:2:2 test 1 case / 54 assertions; full `av1_cli_tests` 67/67 cases, 950,090 assertions; external probe over 6 lossy cases (64x64 1f q100; 128x128 1f q100; 128x128 2f q100; 192x128 1f q100; 256x128 2f q100 2x2; 128x128 2f q200 2x1): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p equal to encoder recon; FFmpeg acceptance includes `y422_lossy_128_2f.obu` and `y422_mt_lossy_128_2f.obu`; full Release CTest 25/25 in 234.18 s; full Debug ASan CTest 25/25 in 898.70 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 10-bit 4:2:2 lossy keyframes (4:2:2 slice 6, 2026-12-30): the HBD `leaf64` lambda in `encodeFrameKeyframeGridHbd10Q` gained a `chroma422` lossy branch mirroring the 8-bit slice (uvX=px/2, uvY=py, uvw<=32, uvh<=64; two TX_32X32 DCT_DCT TUs per plane, each with per-TU DC prediction from current chroma recon, highbdFwdTxfmHb at TX_32X32, quantizeFpHb log_scale 1, writeBlockCoeffs TX_32X32 / bsize BLOCK_32X64, invTxfm2dAddHb32x32); the HBD chroma422 grid guard now allows lossy 4:2:2 at 64-multiple dims. Create drops the 10-bit lossy 4:2:2 refusal and keeps the lossy partial-edge, lossy in-loop filter and low-delay P refusals. The full CLI run caught the stale P4-8 bad10 entry "10-bit chroma 3 (4:2:2 not wired)" at `tools/cli/tests/test_cli.cpp:846` and `:847`; it is now "10-bit chroma 4 (invalid)". RED evidence: the extended 10-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:5120`, REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0) values 4, 0 with CLI error `10-bit 4:2:2 lossy keyframes are not wired yet (8-bit only)`. GREEN: focused 10-bit 4:2:2 test 1 case / 54 assertions; full `av1_cli_tests` 67/67 cases, 950,111 assertions; external probe over 6 lossy cases (64x64 1f q100; 128x128 1f/2f q100; 192x128 1f q100; 256x128 2f q100 2x2; 128x128 2f q200 2x1): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p10le equal to encoder recon; FFmpeg acceptance includes `y422p10_lossy_128_2f.obu` and `y422p10_mt_lossy_128_2f.obu`; full Release CTest 25/25 in 234.24 s; full Debug ASan CTest 25/25 in 898.33 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit 4:2:2 deblock on lossy keyframes (4:2:2 slice 7, 2026-12-30): `applyDeblockToRecon8` / `applyDeblockToRecon10` gained a trailing `chroma422` flag and set `ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1`; the deblock driver already parameterized chroma planes through its subsampling fields, so no driver change was needed. `deblockEncRecon` (8-bit) and `keyframeDeblock10` (10-bit) derive full-height chroma for 4:2:2 (`ch = (chroma444 || chroma422) ? H : H/2`) and pass the flag; single-tile and multi-tile lossy paths both call these helpers. Create allows `--deblock` for lossy 4:2:2 at 64-multiple dims and refuses only CDEF/restoration ("4:2:2 CDEF/restoration are not wired yet (lossy 4:2:2 keyframes: deblock only)"). RED evidence: the extended 8-bit test failed at `tools/cli/tests/test_cli.cpp:4962` and the 10-bit test at `tools/cli/tests/test_cli.cpp:5175`, REQUIRE_EQ(runCli({... "--qp", "200", "--deblock", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 in-loop filters are not wired yet (lossy 4:2:2 keyframes only)`. GREEN: focused 4:2:2 tests 2 cases / 122 assertions; full `av1_cli_tests` 67/67 cases, 950,125 assertions; external probe over 10 deblock cases (8/10-bit for 64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100, 256x128 2f q200 2x2): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to deblocked encoder recon; FFmpeg acceptance includes `y422_deblock_128_2f.obu` and `y422p10_deblock_128_2f.obu`; full Release CTest 25/25 in 235.22 s; full Debug ASan CTest 25/25 in 901.20 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit 4:2:2 CDEF on lossy keyframes (4:2:2 slice 8, 2026-12-30): `applyCdefToRecon8` / `applyCdefToRecon10` gained a trailing `chroma422` flag: full-height half-width chroma (`chh = (chroma444 || chroma422) ? height : height/2`) with `ctx.chromaSubsamplingX = chroma444 ? 0 : 1`, `ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1`. The CDEF driver already derives chroma filter-block extents from xdec/ydec, so no driver change was needed. `cdefApplyEnc` (8-bit) and `keyframeCdef10` (10-bit) pass the flag; single-tile and multi-tile lossy paths both call these helpers. Create allows `--cdef` for lossy 4:2:2 at 64-multiple dims and refuses only restoration ("4:2:2 restoration is not wired yet (lossy 4:2:2 keyframes: deblock and CDEF only)"). RED evidence: the extended 8-bit test failed at `tools/cli/tests/test_cli.cpp:5012` and the 10-bit test at `tools/cli/tests/test_cli.cpp:5211`, REQUIRE_EQ(runCli({... "--qp", "100", "--cdef", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 CDEF/restoration are not wired yet (lossy 4:2:2 keyframes: deblock only)`. GREEN: focused 4:2:2 tests 2 cases / 136 assertions; full `av1_cli_tests` 67/67 cases, 950,139 assertions; external probe over 10 CDEF cases (8/10-bit for 64x64 1f q100, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100, 256x128 2f q200 2x2): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to CDEF-filtered encoder recon; FFmpeg acceptance includes `y422_cdef_128_2f.obu` and `y422p10_cdef_128_2f.obu`; full Release CTest 25/25 in 235.33 s; full Debug ASan CTest 25/25 in 901.84 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit 4:2:2 restoration on lossy keyframes (4:2:2 slice 9, 2026-12-30): `restorationDriveFrame` and `restorationDriveFrameHighbd` gained a trailing `chroma422` flag (cw=width/2, ch=height; cm.subsamplingX=1, cm.subsamplingY=0 on the drive and SaverCm; HBD forwards the flag to its 8-bit-downshifted search); the restoration core and pick driver already parameterize stripe/unit geometry by independent ss_x/ss_y. The four encoder call sites (single/multi-tile, 8-bit/HBD) pass the flag and set their emission SaverCm subsamplingY to 0; the header chroma unit-size bit stays gated on min(subsamplingX, subsamplingY) != 0. Create accepts all three in-loop filters for lossy 4:2:2 keyframes at 64-multiple dims; low-delay P and lossy partial-edge refusals are unchanged. RED evidence: the extended 8-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:5030` and the 10-bit test at `tools/cli/tests/test_cli.cpp:5244`, REQUIRE_EQ(runCli({... "--qp", "100", "--restoration", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 restoration is not wired yet (lossy 4:2:2 keyframes: deblock and CDEF only)`. GREEN: focused 4:2:2 tests 2 cases / 150 assertions; full `av1_cli_tests` 67/67 cases, 950,153 assertions; external probe over 10 restoration cases (8/10-bit for 64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100, 256x128 2f q200 2x2) and 8 combined --deblock --cdef --restoration cases: enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to encoder recon; FFmpeg acceptance includes `y422_restoration_128_2f.obu`, `y422_filters_128_2f.obu`, `y422p10_restoration_128_2f.obu` and `y422p10_filters_128_2f.obu`; full Release CTest 25/25 in 235.65 s; full Debug ASan CTest 25/25 in 905.74 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 CDEF on partial-edge keyframes (2026-12-30): `applyCdefToRecon8` / `applyCdefToRecon10` accept any positive multiple-of-4 geometry, use ceil filter-block counts and build the mi-grid from `keyframeTreeMiBsize` (64x64 roots plus 16x16 leaves; identical to the uniform grid at 64-multiple dims); the CDEF driver computes per-block lists from the per-MI bsize and clamps filter blocks at the frame edge, so no driver change was needed. Create no longer refuses `--cdef` on non-64-multiple lossy frames; CDEF is now wired on partial-edge 8/10-bit 4:2:0 and 4:4:4 keyframes (4:2:2 lossy remains 64-multiple only by its own lossy partial-edge refusal; restoration remains 64-multiple only on partial-edge geometries). RED evidence: l6 unit test `P5 CDEF-1: applyCdefToRecon8 accepts partial-edge / 64x64 and refuses null` failed at `src/l6_pipeline/tests/test_p5_cdef_apply.cpp:83` CHECK false; CLI tests failed at `tools/cli/tests/test_cli.cpp:3699` (4:2:0 176x144 CDEF), `:4622` (8-bit 4:4:4 176x144 CDEF) and `:4865` (10-bit 4:4:4 176x144 CDEF) with REQUIRE_EQ(4, 0) and `CDEF requires width/height multiples of 64 (... partial-edge geometries are a named follow-up)`. GREEN: focused l6 1 case / 4 assertions; focused CLI 3 cases / 155 assertions; full `av1_cli_tests` 67/67 cases, 950,166 assertions; external probe over 12 partial-edge CDEF cases (4:4:4 and 4:2:0, 8/10-bit; 176x144 q100, 40x48 q200, 128x96 q100) and 12 combined --deblock --cdef cases: enc=0 dec=0 aom=0, CDEF recon differs from the unfiltered qp recon, and FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon; FFmpeg acceptance includes `y444_pe_cdef_176x144.obu`, `y444p10_pe_cdef_176x144.obu` and `y420_pe_cdef_176x144.obu`; full Release CTest 25/25 in 235.93 s; full Debug ASan CTest 25/25 in 910.96 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 8-bit and 10-bit lossy partial-edge 4:2:2 keyframes (4:2:2 slice 10, 2026-12-30): a 16x16 luma partial-edge leaf maps to an 8x16 chroma block coded as one TX_8X16 DCT_DCT TU per plane. The transforms library gained `defaultScan8x16` (SVT init_iscan default tall-block scan at W=8/H=16) and `quantizeFp8x16` (quantizeFpN at 128 coefficients, log_scale 0); `encodeKeyframeGridLeaf16` (8-bit) and the HBD `leaf16` lambda gained chroma422 lossy branches (per-plane 8x16 DC prediction, TX_8X16 fwd/quant/emission/inverse, visible 8x16 recon write); `KeyframeGridCtx.uscan8x16` is initialized in both grid walks and the HBD walk initializes its local scan8x16. The chroma422 grid guards reject only monochrome; create drops the 4:2:2 lossy non-64 refusal, so partial-edge lossy 4:2:2 allows deblock and CDEF while restoration stays 64-multiple only. Multi-tile 4:2:2 remains on the 64-multiple tile surface. RED evidence: transforms tests failed to compile with `defaultScan8x16`/`quantizeFp8x16` not members (test_txshapes.cpp:1637, :1653, :1662); the extended 8-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:5069` and the 10-bit test at `tools/cli/tests/test_cli.cpp:5308`, REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 lossy keyframes require width/height multiples of 64 (lossless covers the partial-edge grid)`. GREEN: focused l3 tests 2 cases / 133 assertions; focused 4:2:2 CLI tests 2 cases / 176 assertions; full `av1_cli_tests` 67/67 cases, 950,192 assertions; external probe over 16 lossy partial-edge 4:2:2 cases (8/10-bit; 176x144 1f/2f, 64x80 1f, 96x64 1f, 40x48 2f, 128x96 1f, plus --deblock --cdef for 176x144 2f and 128x96 1f): enc=0 dec=0 aom=0, recon differs from source, and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to encoder recon; FFmpeg acceptance includes `y422_pe_lossy_176x144.obu`, `y422_pe_filters_176x144.obu`, `y422p10_pe_lossy_176x144.obu` and `y422p10_pe_filters_176x144.obu`; full Release CTest 25/25 in 236.11 s; full Debug ASan CTest 25/25 in 912.50 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 restoration on partial-edge keyframes (2026-12-30): `restorationDriveFrame` / `restorationDriveFrameHighbd` accept non-64 dimensions with ceil unit counts (`(width+63)/64`, `(height+63)/64`) and the four encoder `restUnits` calculations match; create drops the restoration non-64 refusal. The drive now runs one search segment (`restSegmentsColumnCount = 1`, `restSegmentsRowCount = 1`, SVT PARALLEL_LEVEL_1) instead of `unitsCols x unitsRows` with only segment 0 executed; the old segmentation left later units unsearched and crashed ASan in `searchNorestoreSeg` (`src/l10_filters/restoration_pick.cpp:2685`, heap-buffer-overflow at 4:2:0 128x96 full filter chain, 16 bytes before the RestUnitSearchInfo array) because the segment-0 y-loop ran past the plane tile height. The full deblock -> CDEF -> restoration chain is now wired on partial-edge 4:2:0, 4:4:4 and 4:2:2 keyframes at both bit depths. RED evidence: 4:2:0 test failed at `tools/cli/tests/test_cli.cpp:3987`; 8-bit 4:4:4 partial-edge test at `:4665`; 10-bit 4:4:4 at `:4911`; 8-bit 4:2:2 at `:5145`; 10-bit 4:2:2 at `:5394`, all REQUIRE_EQ(4, 0) with `restoration requires width/height multiples of 64 (... partial-edge geometries are a named follow-up)`. GREEN: focused CLI tests 5 cases / 386 assertions; full `av1_cli_tests` 67/67 cases, 950,211 assertions; external probe `probe_pe_restoration.py` over 24 cases (4:2:0/4:4:4/4:2:2, 8/10-bit; 176x144 1f restoration, 176x144 2f full chain, 40x48 2f restoration, 128x96 1f full chain): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon; existing 64-multiple `probe_422_restoration.py` (10 cases), `probe_422_filters.py` (8 cases) and `probe_444_restoration.py` still pass; ASan CLI re-run of the formerly crashing 4:2:0 128x96 case exits 0; FFmpeg acceptance includes `y420_pe_restoration_176x144.obu`, `y444_pe_restoration_176x144.obu`, `y444p10_pe_restoration_176x144.obu`, `y422_pe_restoration_176x144.obu` and `y422p10_pe_restoration_176x144.obu`; full Release CTest 25/25 in 239.74 s; full Debug ASan CTest 25/25 in 942.32 s; FATE PASS 32 / FAIL 0.

- Checkpoint 1 multi-tile keyframes on the partial-edge grid (2026-12-30): `keyframeUniformTiles` accepts multiples of 8 with ceil SB counts and clamps the last tile column/row at W/H (176x144 2x2 => 128+48 wide, 128+16 high); 8-bit `encodeFrameKeyframeTilesQ` fixes its per-tile SB loop bounds to ceil and its 4:4:4 guard rejects only monochrome; 10-bit `encodeKeyframeTilesGrid10` drops its top-level 64-multiple guard and per-tile multiple-of-64 refusal; create drops the 10-bit and generic multi-tile 64-multiple refusals. The full deblock -> CDEF -> restoration chain is wired on partial-edge multi-tile lossy keyframes for 4:2:0, 4:4:4 and 4:2:2 at both bit depths. RED evidence (captured against the pre-implementation tree): P4-4 176x144 --tiles 2x1 failed at `tools/cli/tests/test_cli.cpp:3041` (`CHECK_EQ(4, 0)`) and `:3042`; 8-bit 4:4:4 PE full-chain 2x1 at `:4674`; 10-bit 4:4:4 PE 2x1 at `:4928`; 8-bit 4:2:2 176x144 2x2 lossless at `:5084`; 10-bit 4:2:2 176x144 2x2 lossless at `:5303`, all REQUIRE_EQ(4, 0) with `multi-tile keyframe walk requires width/height multiples of 64` / `10-bit multi-tile keyframes require width/height multiples of 64`; P4-4 BadCfg entries `176x144 tiles` and `1280x720 tiles` became `72x64 tiles` (invalid grid geometry). The stale l6 unit test `P4-4: keyframeUniformTiles enumerates the uniform tile geometry` failed the first full CTest at `src/l6_pipeline/tests/test_p4_4_tiles.cpp:174` and `:175` (`2 == 0` for 1280x720 and 256x176); it now asserts the partial tile geometry and keeps the log2/grid refusals. GREEN: focused l6 1 case / 79 assertions; focused CLI tests 5 cases / 351 assertions; full `av1_cli_tests` 67/67 cases, 950,238 assertions; external probe `probe_pe_mt.py` over 24 cases (4:2:0/4:4:4/4:2:2, 8/10-bit; 176x144 lossless 2x2; 176x144 qp100 full-chain 2x2/2x1; 128x96 2f qp100 full-chain 2x1): enc=0 dec=0 aom=0 and FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon; FFmpeg acceptance includes `y420_pe_tiles_176x144.obu`, `y444_pe_tiles_176x144.obu`, `y444p10_pe_tiles_176x144.obu`, `y422_pe_tiles_176x144.obu` and `y422p10_pe_tiles_176x144.obu`; full Release CTest 25/25 in 239.97 s; full Debug ASan CTest 25/25 in 954.06 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 lossless 8x8 partial-edge leaves (2026-12-30): an incomplete 16x16 node now splits into 8x8 leaves for lossless keyframes, so every width/height multiple of 8 up to 4096 is covered for 8-bit and 10-bit 4:2:0, 4:4:4 and 4:2:2, single-tile and multi-tile (e.g. 72x64, 88x64, 24x24, 72x72 2x2 tiles). Lossless CFL is written only for the 4x4 chroma block (4:2:0 8x8 luma leaf). Lossy frames still require complete 16x16 leaves and refuse 8x8-leaf geometries. RED: P4-9 72x64 `--lossless` failed at `tools/cli/tests/test_cli.cpp:3293` `REQUIRE_EQ(4, 0)`; new lossless 8x8 test failed at `:3464`; l6 geometry test failed at `src/l6_pipeline/tests/test_p4_9_lossless.cpp:191`..`:195`. GREEN: focused l6 1 case/18 assertions; focused CLI 2 cases/158 assertions; full `av1_cli_tests` 68/68 cases, 950,386 assertions; probe_ll_8x8.py 36 cases (all formats, 8/10-bit, single/multi-tile, 2f) enc=0 dec=0 aom=0 with FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `ll_8x8_72x64.obu`, `y444_ll_8x8_72x64.obu` and `y422_ll_8x8_72x64.obu`; full Release CTest 25/25 in 242.11 s; full Debug ASan CTest 25/25 in 965.21 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 8x8 lossy partial-edge leaves (2026-12-30): lossy keyframes use the same 8x8 leaves: 8x8 luma TX_8X8 DCT_DCT; chroma TX_4X4 (4:2:0), TX_8X8 (4:4:4) or TX_4X8 (4:2:2); transforms gain defaultScan4x8 and quantizeFp4x8; HBD 4:2:0 4x4 chroma uses the N2 core with the live bit depth; keyframeTreeMiBsize/keyframeTreeWalk emit BLOCK_8X8 so deblock, CDEF and restoration run on the full chain. RED: l3 compile failed at `src/l3_transforms/tests/test_txshapes.cpp:1672`/`:1688`/`:1697`; CLI 8x8 test failed at `tools/cli/tests/test_cli.cpp:3483` `REQUIRE_EQ(4, 0)`; l6 geometry failed at `test_p4_10_hbd.cpp:104`/`:105` and `test_p4_9_lossless.cpp:197`/`:198`. GREEN: focused l3 2/37; focused l6 2/29; focused CLI 1/278; full l3 256/256 581,896 assertions; full l6 573/573 1,499,054 assertions; full CLI 68/68 950,533 assertions; probe_8x8_lossy.py 42 cases (all formats, 8/10-bit, full filter chain, tiles, 2f) enc=0 dec=0 aom=0 with decoded raw == encoder recon; FFmpeg acceptance adds `l8_8x8_72x64_full.obu`, `y444_l8_8x8_72x64_full.obu` and `y422_l8_8x8_72x64_full.obu`; full Release CTest 25/25 in 243.23 s; full Debug ASan CTest 25/25 in 967.49 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit lossless low-delay P for 4:4:4 and 4:2:2 (2026-12-30): P frames use zero-MV single-reference LAST prediction with forced inter leaf symbols and ONLY_4X4 WHT residual TUs (luma 64x64; chroma 64x64 for 4:4:4 or 32x64 for 4:2:2); keyframes at GOP boundaries use the lossless keyframe tree per 64x64 tile; carried CDFs and 64x64 multi-tile grids work; StreamConfig carries HIGH/PROFESSIONAL profile and chroma format; lossless bypasses filters. Lossy and 10-bit 4:4:4/4:2:2 low-delay P are still refused. RED: the new test failed at `tools/cli/tests/test_cli.cpp:3714` `REQUIRE_EQ(4, 0)` with `4:4:4 low-delay P is not wired (keyframes only)`. GREEN: focused CLI 1 case/68 assertions; full `av1_cli_tests` 69/69 cases, 950,604 assertions; probe_ldp_ll_chroma.py 10 cases (4:4:4/4:2:2; 4f/6f/8f, gop 4/3, 64x64/128x128/192x128 3x2 tiles) enc=0 dec=0 aom=0 with FFmpeg/libdav1d and libaom-av1 decoded raw == recon == source; FFmpeg acceptance adds `ldp444_lossless_4f.obu` and `ldp422_lossless_4f.obu`; full Release CTest 25/25 in 250.75 s; full Debug ASan CTest 25/25 in 971.82 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit lossy low-delay P for 4:4:4 and 4:2:2 (2026-12-30): the zero-MV LAST P leaf now codes lossy residual with a TX_MODE_SELECT tx-size symbol, TX_64X64 DCT_DCT luma (compacted token domain) and TX_32X32 DCT_DCT chroma TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane); keyframes, restoration pass-2 emission, deblock/CDEF chroma flags and carried CDFs work on 64x64 multi-tile grids. Fixed during the slice: 4:4:4 keyframe chroma coefficient buffers enlarged to 4096 per plane, and the missing tx-size symbol (first probe decoded prediction-only). 10-bit 4:4:4/4:2:2 low-delay P remains refused. RED: extended test failed at `tools/cli/tests/test_cli.cpp:3742` `REQUIRE_EQ(4, 0)`; GREEN: focused CLI 1 case/126 assertions; full `av1_cli_tests` 69/69 cases, 950,670 assertions; probe_ldp_lossy_chroma.py 12 cases (4:4:4/4:2:2, 8-bit; plain/full chain, 3x2 tiles, 6f/8f) enc=0 dec=0 aom=0 with decoded raw == encoder recon; lossless probe re-run ALL_OK; FFmpeg acceptance adds `ldp444_lossy_full_4f.obu` and `ldp422_lossy_full_4f.obu`; full Release CTest 25/25 in 244.35 s; full Debug ASan CTest 25/25 in 980.40 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 10-bit low-delay P for 4:4:4 and 4:2:2 (2026-12-30): encodeFrameInterZeroMvChromaHbd10Q codes one 64x64 tile with zero-MV LAST prediction, the TX_MODE_SELECT tx-size symbol and HBD residual: lossless WHT4x4 or lossy TX_64X64 luma / TX_32X32 chroma TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane), with optional rst. lowDelayPEncodeFrame10 generalizes tile/plane chroma geometry, keyframe and pass-2 restoration paths, deblock/CDEF/restoration chroma flags and StreamConfig HIGH/PROFESSIONAL profile fields; emitLowDelayFrame builds cw/ch 16-bit planes/recon; create admits 10-bit 4:4:4/4:2:2 low-delay P. Fixed during the slice: copyReconToPrev16 used W/2,H/2 dimensions and stride for prevU16/prevV16, misplacing the 10-bit chroma reference for 4:4:4/4:2:2 P frames. RED: extended test failed at `tools/cli/tests/test_cli.cpp:3719` `REQUIRE_EQ(4, 0)` with `4:4:4 low-delay P is wired only for 8-bit (zero-MV)`. GREEN: focused CLI 1 case/188 assertions; full `av1_cli_tests` 69/69 cases, 950,736 assertions; probe_ldp_hbd_chroma.py 14 cases (4:4:4/4:2:2, 10-bit; lossless/plain/full, 3x2 tiles, 6f/8f) enc=0 dec=0 aom=0 with decoded raw == encoder recon; FFmpeg acceptance adds `ldp444p10_lossless_4f.obu`, `ldp444p10_lossy_full_4f.obu`, `ldp422p10_lossless_4f.obu` and `ldp422p10_lossy_full_4f.obu`; full Release CTest 25/25 in 247.97 s; full Debug ASan CTest 25/25 in 996.20 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit 4:4:4 and 4:2:2 keyframes (2026-12-30): y4m accepts 444p12/422p12; HBD keyframe walk and emitHbdLossless4x4TU take a bit-depth parameter (bd=12); stream writer admits PROFESSIONAL profile 12-bit 4:4:4 (0/0) and 4:2:2 (1/0); bit_depth 12 admitted for 4:4:4/4:2:2 keyframes only, lossless and lossy, generic grid with 16x16/8x8 leaves, single/multi-tile; 12-bit low-delay P, in-loop filters and 4:2:0/mono are refused. RED: new test failed at `tools/cli/tests/test_cli.cpp:3939` `REQUIRE_EQ(3, 0)` with `y4m chroma 444p12 is not supported`. GREEN: focused CLI 1 case/136 assertions; full `av1_cli_tests` 70/70 cases, 950,872 assertions; probe_12bit_keyframes.py 20 cases (4:4:4/4:2:2; 64/128/192x128/176x144/40x48/72x64, lossless and q100) enc=0 dec=0 aom=0 with FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `y444p12_64x64_lossless.obu`, `y444p12_64x64_q100.obu`, `y422p12_64x64_lossless.obu` and `y422p12_64x64_q100.obu`; full Release CTest 25/25 in 246.38 s; full Debug ASan CTest 25/25 in 997.66 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit deblock on 4:4:4 and 4:2:2 keyframes (2026-12-30): applyDeblockToRecon10 and keyframeDeblock10 thread the live bit depth (default 10) into the filter-level quant (l15_rc::acQuantQtx(qindex, 0, bitDepth)), PickQParams, ctx.encoderBitDepth and loopFilterFrame; the HBD kernels and filter-level formula already carried 12-bit arms. Create admits --deblock for 12-bit keyframes and still refuses --cdef/--restoration ("12-bit CDEF/restoration are not wired yet (12-bit keyframes: deblock only)"). RED: extended 12-bit test failed at `tools/cli/tests/test_cli.cpp:3940` `REQUIRE_EQ(4, 0)` with `12-bit in-loop filters are not wired yet`. GREEN: focused CLI 1 case/167 assertions; full `av1_cli_tests` 70/70 cases, 950,903 assertions; probe_12bit_deblock.py 12 cases (4:4:4/4:2:2; 64x64 1f q200, 128x128 2f q100, 192x128 2x2 q200, 176x144 q100, 40x48 q200, 72x64 q100) enc=0 base=0 dec=0 aom=0 with filtered recon differing from unfiltered recon and FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `y444p12_deblock_64x64_q100.obu` and `y422p12_deblock_64x64_q100.obu`; full Release CTest 25/25 in 247.70 s; full Debug ASan CTest 25/25 in 1001.05 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit CDEF on 4:4:4 and 4:2:2 keyframes (2026-12-30): applyCdefToRecon10 and keyframeCdef10 thread the live bit depth (default 10) into PickQpParams.bitDepth and ctx.encoderBitDepth; cdef_driver derives coeffShift = encoderBitDepth - 8 (4 at 12-bit) and the CDEF quant table is 12-bit-aware through l15_rc::acQuantQtx. Create admits --cdef and --deblock --cdef for 12-bit keyframes and still refuses --restoration ("12-bit restoration is not wired yet (12-bit keyframes: deblock and CDEF only)"). RED: extended 12-bit test failed at `tools/cli/tests/test_cli.cpp:4024` `REQUIRE_EQ(4, 0)` with `12-bit CDEF/restoration are not wired yet (12-bit keyframes: deblock only)`. GREEN: focused CLI 1 case/182 assertions; full `av1_cli_tests` 70/70 cases, 950,918 assertions; probe_12bit_cdef.py 12 cases (4:4:4/4:2:2; CDEF and CDEF+deblock; 64x64 1f q100, 128x128 2f q100, 192x128 2x2 q200, 176x144 q100, 40x48 q200, 72x64 q100) enc=0 base=0 dec=0 aom=0 with filtered recon differing from unfiltered recon and FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `y444p12_cdef_64x64_q100.obu` and `y422p12_cdef_64x64_q100.obu`; full Release CTest 25/25 in 247.88 s; full Debug ASan CTest 25/25 in 1001.15 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit restoration on 4:4:4 and 4:2:2 keyframes (2026-12-30): restorationDriveFrameHighbd takes a trailing bitDepth (default 10) used for the 8-bit search downshift (>> bitDepth - 8: 2 at 10-bit, 4 at 12-bit), cm.bitDepth and saverCm.bitDepth; the highbd restore/search path (clipPixelHighbd, computeStatsHighbd 12-bit divider, wiener/sgr highbd apply) already had 12-bit arms. Create admits --restoration and the full --deblock --cdef --restoration chain for 12-bit keyframes; only 12-bit low-delay P remains refused. RED: extended 12-bit test failed at `tools/cli/tests/test_cli.cpp:4026` `REQUIRE_EQ(4, 0)` with `12-bit restoration is not wired yet (12-bit keyframes: deblock and CDEF only)`. GREEN: focused CLI 1 case/195 assertions; full `av1_cli_tests` 70/70 cases, 950,931 assertions; probe_12bit_restoration.py 12 cases (4:4:4/4:2:2; restoration and full chain; 64x64 1f q100, 128x128 2f q100, 192x128 2x2 q200, 176x144 q100, 40x48 q200, 72x64 q100) enc=0 base=0 dec=0 aom=0 with filtered recon differing from unfiltered recon and FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `y444p12_restoration_64x64_q100.obu`, `y444p12_full_64x64_q100.obu`, `y422p12_restoration_64x64_q100.obu` and `y422p12_full_64x64_q100.obu`; full Release CTest 25/25 in 248.43 s; full Debug ASan CTest 25/25 in 1005.44 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit low-delay P for 4:4:4 and 4:2:2 (2026-12-30): emitHbdLosslessInter4x4TU takes a trailing bd; encodeFrameInterZeroMvChromaHbd10Q takes a trailing bitDepth used for quant tables, highbd forward/inverse transforms and lossless WHT; LowDelayPEncoder carries bitDepth and lowDelayPEncodeFrame10 passes it to the keyframe walk, zero-MV P leaf, deblock, CDEF, restoration and pass-2 calls; the 10-bit StreamConfig block sets encoderBitDepth = enc->bitDepth and PROFESSIONAL profile for 12-bit 4:4:4. emitLowDelayFrame routes bit_depth >= 10 to the 16-bit session and create admits gop_size > 1 for 12-bit 4:4:4/4:2:2. RED: new test failed at `tools/cli/tests/test_cli.cpp:4108` `REQUIRE_EQ(4, 0)` with `12-bit low-delay P is not wired yet`. GREEN: focused CLI 1 case/112 assertions; full `av1_cli_tests` 71/71 cases, 951,040 assertions; probe_12bit_ldp.py 16 cases (4:4:4/4:2:2; 4f/6f, gop 4/3, 64x64/128x128/192x128 3x2, lossless and q100 full chain) enc=0 dec=0 aom=0 with lossless recon == source, lossy recon != source and FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon (after the probe caught the 10-bit StreamConfig hardcode); FFmpeg acceptance adds `ldp444p12_lossless_4f.obu`, `ldp444p12_lossy_full_4f.obu`, `ldp422p12_lossless_4f.obu` and `ldp422p12_lossy_full_4f.obu`; full Release CTest 25/25 in 249.59 s; full Debug ASan CTest 25/25 in 1022.30 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit 4:2:0 keyframes (2026-12-30): y4m accepts 420p12; validateStream and makeStreamConfig use PROFESSIONAL profile for 12-bit 4:2:0; create admits 12-bit 4:2:0 keyframes (lossless/lossy, single-frame and all-intra multi-frame, single/multi-tile, generic grid) with deblock/CDEF/restoration, and refuses 12-bit 4:2:0 low-delay P and 12-bit monochrome. The create bit-depth validation is tightened to exactly 8, 10 or 12 (11/13-bit were admitted after hbd10 became >=10; caught by the ABI bad-config test). RED: new test failed at `tools/cli/tests/test_cli.cpp:4102` `REQUIRE_EQ(3, 0)` with `y4m bit depth (420p12) is not supported`. GREEN: focused CLI 1 case/73 assertions; full `av1_cli_tests` 72/72 cases, 951,119 assertions; probe_12bit_420.py 16 cases (4:2:0; 64/128/192x128 2x2/176x144/40x48/72x64, lossless and q100, deblock/CDEF/restoration and full chain) enc=0 base=0 dec=0 aom=0, filtered recon differs from unfiltered, FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `y420p12_64x64_lossless.obu`, `y420p12_64x64_q100.obu` and `y420p12_full_64x64_q100.obu`; full Release CTest 25/25 in 250.75 s; full Debug ASan CTest 25/25 in 1023.57 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit 4:2:0 low-delay P (2026-12-30): encodeHbd10InterLeaf and encodeFrameInterHbd10Q take a trailing bitDepth used for the inter prediction carrier bit depth, quant tables, HBD forward/inverse transforms and lossless WHT; the 4:2:0 branch of lowDelayPEncodeFrame10 shifts to 8-bit decision planes by >> (bitDepth - 8) and passes enc->bitDepth to the HBD inter calls; the low-delay P driver StreamConfig uses PROFESSIONAL profile for 12-bit 4:2:0 (a MAIN-profile SPS made frame assembly fail with rc=-4). P keeps the 8-bit-downshifted decision. create admits 12-bit 4:2:0 low-delay P; 12-bit monochrome remains refused. RED: new test failed at `tools/cli/tests/test_cli.cpp:4192` `REQUIRE_EQ(4, 0)` with `12-bit 4:2:0 low-delay P is not wired yet (12-bit 4:2:0 keyframes only)`. GREEN: focused CLI 1 case/42 assertions; full `av1_cli_tests` 73/73 cases, 951,158 assertions; probe_12bit_420_ldp.py 7 cases (4:2:0; 4f/6f/8f gop 4/3; 64x64/128x128/192x128 3x2; lossless and q100 full chain) enc=0 dec=0 aom=0, lossless recon == source, lossy recon != source, FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `ldp420p12_lossless_4f.obu` and `ldp420p12_lossy_full_4f.obu`; full Release CTest 25/25 in 252.04 s; full Debug ASan CTest 25/25 in 1032.15 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 12-bit monochrome keyframes and low-delay P (2026-12-30): y4m accepts mono12; validateStream and create admit 12-bit monochrome under PROFESSIONAL profile (makeStreamConfig already selected profile 2 for 12-bit); the HBD 4:2:0/mono walker and low-delay P branch already handled the monochrome plane count, so admission was the only production change. RED: new test failed at `tools/cli/tests/test_cli.cpp:4265` `REQUIRE_EQ(3, 0)` with `y4m bit depth (mono12) is not supported`. GREEN: focused CLI 1 case/105 assertions; full `av1_cli_tests` 74/74 cases, 951,267 assertions; probe_mono12.py 18 cases (mono 64x64 1f lossless/q100, 128x128 2f q100, 192x128 2x2 q100, 176x144 lossless/q100, 40x48/72x64 lossless, deblock/CDEF/restoration and full chain, and 4f/6f/8f gop 4/3 low-delay P lossless and q100 full chain) enc=0 base=0 dec=0 aom=0, lossless recon == source, lossy recon != source, filtered recon differs from unfiltered, FFmpeg/libdav1d and libaom-av1 decoded raw == encoder recon; FFmpeg acceptance adds `ymono12_64x64_lossless.obu`, `ymono12_full_64x64_q100.obu`, `ldpmono12_lossless_4f.obu` and `ldpmono12_lossy_full_4f.obu`; full Release CTest 25/25 in 252.31 s; full Debug ASan CTest 25/25 in 1037.91 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 bounded size-matrix proof, part 2 (2026-12-30): the same instrument (extended with `--mindim` and `--filter-set`) verified 5,136 more cases with 0 failures: full-chain filtered keyframes for all 64 16-multiple shapes up to 128 x all 12 formats x lossless/q100 (1,536); single filters deblock/CDEF/restoration on 64x64, 128x128, 176x144, 192x128 x all 12 formats (96 each, 288); exhaustive shapes 136..256 (256 shapes) x 6 formats x lossless/q100 (3,072); all-intra 4 frames (96); low-delay P 8 frames gop4 full chain on 4 shapes x all 12 formats (96); 8 frames gop3 full chain on 64x64/128x128 x all 12 formats (48). Cumulative bounded matrix: 13,680 cases, 0 failures (details and updated boundaries in `docs/checkpoint1_evidence_2026-12-29.md`). full Release CTest 25/25 in 253.70 s; full Debug ASan CTest 25/25 in 1042.66 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 bounded size-matrix proof (2026-12-30): committed instrument `tools/probe_size_matrix.py` encoded and verified with FFmpeg/libdav1d and libaom-av1 8,544 cases with 0 failures: keyframes for every (w,h) multiple of 8 up to 128 (256 shapes) x all 12 format/depth combinations x lossless/q100 (6,144); all-intra 2-frame for every 16-multiple shape up to 128 (1,536); low-delay P 4f gop4 full chain for 14 64-multiple shapes (336); multi-tile 2x2 (168) and 3x2 (72); thin/4096-extent shapes 8x8..4096x16 (168); large shapes 64x4096/4096x64/1024x64/64x1024/1024x576/1280x720 (120). Every case required decoded raw == encoder recon (lossless recon == source, lossy recon != source). Coverage boundaries: keyframe matrices are unfiltered, shapes above 128 are sampled, 4096x4096 is not run, and exhaustive proof over every shape 129..4096 and every filter/frame combination remains open (details in `docs/checkpoint1_evidence_2026-12-29.md`). full Release CTest 25/25 in 253.72 s; full Debug ASan CTest 25/25 in 1041.62 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 full high-bit-depth restoration search for 10-bit and 12-bit (2026-12-30): the pinned reference's normal build has CONFIG_ENABLE_HIGH_BIT_DEPTH=1, so the port now wires the highbd search branches that earlier slices left unwired: getPixelProjError -> highbdPixelProjError, searchWienerSeg -> computeStatsHighbd(..., bitDepth), searchSgrprojSeg highbd uint16 element offsets, driveSsePartHighbd, the highbd convolve wall in tryRestorationUnitSeg, and restorationDriveFrameHighbd running restorationSearchFrameHbd on the real bit-depth planes (no 8-bit downshift; the 8-bit restorationDriveFrame path is unchanged). RED: two new l10 tests failed on the pre-implementation tree (`getPixelProjError` CHECK got==hi 7849895 vs 416 and got!=lo 7849895==7849895; `restorationDriveFrameHighbd` CHECK differs false). GREEN: focused l10 2 cases/7 assertions; 12-bit restoration probe 12/12 and all re-run highbd restoration/filter probes ALL_OK with decoded raw == encoder recon; old-vs-new 12-bit streams differ. Full Release CTest 25/25 in 252.41 s; full Debug ASan CTest 25/25 in 1054.74 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 high-bit-depth low-delay P decision, slice 1: HBD candidate re-rank for 4:2:0/mono (2026-12-31): chooseInterHbdCandidate (src/l6_pipeline/inter_decision.h/.cpp) re-evaluates every injected simple single-reference candidate on the real high-bit-depth planes: HBD prediction through the landed wall (l19_encoder::interPredictAdapter) with the encodeHbd10InterLeaf carrier geometry (64x64 luma / 32x32 4:2:0 chroma, widened bit depth, EIGHTAP_REGULAR), real uint16 SSE over luma plus both chroma planes (luma only for mono), cost RDCOST(full_lambda_md[1], 8-bit full-RD total rate, hbdSse), strict-< argmin in injection order. interDecisionLambdas exposes the av1LambdaAssignMd pair (q100: full_lambda_md[0]=33,847, full_lambda_md[1]=511,088); configureFullRd shares the extracted makeDecisionMdCfgOut/assignDecisionLambdas helpers. lowDelayPEncodeFrame10's 4:2:0/mono branch re-ranks the trace with the live enc->bitDepth and replaces the emitted ClBlk's mode/MV/ref/predmv/drl with the winner (tileDecisions updated, so pass-2 uses it). NAMED DEVIATION: the full-RD stage (MDS1..MDS3/productFullModeDecision, quant/tx) and the ME/injection front-end remain 8-bit, and the rate term is the 8-bit full-RD total rate. RED: four new tests in test_forced_inter_driver.cpp failed to compile on the pre-implementation tree (C2039/C3861: InterHbdRerankInput, chooseInterHbdCandidate, interDecisionLambdas not members of pipeline; build/n2_ref_probe/red_hbd_rerank_build.log). GREEN: focused l19 4 cases/22 assertions; full l19 37/37 cases, 145,236 assertions; probe_hbd_rerank_diff.py 12 cases (10/12-bit 4:2:0/mono, 64x64/128x128, 4/8 frames, plain and full chain) decode exactly to recon old and new, 8 cases differ old-vs-new; probe_hbd_ldp_filters.py, probe_12bit_420_ldp.py, probe_mono12.py, probe_ldp_hbd_chroma.py, probe_12bit_420.py, probe_hbd_rest.py, probe_hbd_rest_long.py, probe_mono_rest.py ALL_OK and 10-bit/mono batch dec == recon. Full Release CTest 25/25 in 265.25 s; full Debug ASan CTest 25/25 in 1071.18 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 high-bit-depth low-delay P decision, slice 2: lossy HBD reconstruction distortion and coefficient-bit scoring (2026-12-31): for lossy qindex > 0, chooseInterHbdCandidate now scores each injected simple single-reference candidate on the real fixed-emission HBD chain (evaluateHbdLossy): highbdFwdTxfmHb (TX_64X64 DCT_DCT luma compacted to the 32x32 token domain, TX_32X32 chroma), quantizeFpHb with buildQuantTablesBd(qindex, bitDepth) and the default 32x32 scan, inverse transform on the prediction for the reconstruction SSE over luma and both chroma planes, and txbEstimateCoeffBits over the default inter rate tables; cost = RDCOST(full_lambda_md[1], fastLumaRate + coeffBits, reconSse). InterHbdRerankInput gains qindex and allowHighPrecisionMv, InterHbdRerankResult gains candHbdRate; qindex == 0 keeps slice-1 prediction-SSE scoring with the 8-bit full-RD total rate (named deviation). lowDelayPEncodeFrame10 passes baseQIdx and allowHighPrecisionMv = 1. NAMED DEVIATION remaining: candidate set/ME/injection and the trace-producing 8-bit full-RD stage remain 8-bit; the HBD scoring evaluates the fixed emission TX (no MDS1..MDS3 TX-mode search); lossless keeps prediction-SSE scoring. RED: new oracle test failed to compile on the pre-implementation tree (C2039: qindex/allowHighPrecisionMv not members of InterHbdRerankInput, candHbdRate not member of InterHbdRerankResult; build/n2_ref_probe/red_hbd_rerank_rate_build.log). GREEN: focused l19 5 cases/38 assertions; full l19 38/38 cases, 145,252 assertions; slice-1-vs-slice-2 probe 12 cases all dec == recon with 6 stream differences (10-bit 128 checker full chain and all five 12-bit cases); qp50/qp100/qp200 10/12-bit 4:2:0/mono probes dec == recon; HBD probes ALL_OK. Found during gates: the in-process CLI restoration test hit a 1 MB stack overflow on its 10-bit low-delay P multi-tile restoration encode with the re-rank scratch on the stack; moving the prediction planes, scan and lossy scratch into heap HbdRerankScratch (~75 KB) fixed it, and the gates were re-run on the fixed code. Full Release CTest 25/25 in 267.77 s; full Debug ASan CTest 25/25 in 1071.02 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 searched 4:4:4/4:2:2 low-delay P leaf (steering item 3, slice 1) (2026-12-31): the zero-MV LAST leaf is replaced by a searched P leaf for 8-bit and HBD (10/12-bit). inter_prediction_adapter.cpp predicts chroma at the format's real subsampling (4:4:4 0/0, 4:2:2 1/0; 4:2:0 unchanged) using ROUND_UV(origin) >> ssX/ssY. pipeline.cpp/.h add predictInterSearchedChroma and trailing searchedDecision + interPredictionFn (plus HBD ref plane strides) to encodeFrameInterZeroMvChromaQ / encodeFrameInterZeroMvChromaHbd10Q: searched mode/MV prediction on the real 4:4:4/4:2:2 planes, searched inter leaf symbols, residual chain unchanged. forced_inter_driver.cpp runs decideInterBlock64 for 8-bit on the real luma tile plus a 4:2:0 chroma proxy downsampled from the real 4:4:4/4:2:2 chroma, and for HBD on an 8-bit downshifted luma + proxy decision, then emits the searched leaf with real-format prediction/residual; restoration pass-2 uses the stored searched decisions. NAMED DEVIATION: the decision's chroma geometry is the 4:2:0 proxy (8-bit) and HBD's decision is 8-bit downshifted; prediction/symbols/residual use the real formats at the searched MV. RED: adapter test failed on the pre-implementation adapter with 8,155/20,480 assertions failing for 4:4:4 chroma (values 46 == 49 etc.; build/n2_ref_probe/red_chroma_pred.log). GREEN: focused l19 2 cases/40,962 assertions; full l19 40/40 cases, 186,214 assertions; probe_ldp_chroma_search.py 12 old-vs-new cases (8-bit 4:4:4/4:2:2 lossless/lossy/full/3x2 + 10/12-bit 4:4:4/4:2:2) all dec == recon and all 12 streams differ; probe_ldp_hbd_chroma.py and probe_12bit_ldp.py ALL_OK; CLI 'Checkpoint 1: low-delay P 4:4:4 and 4:2:2 (8-bit and 10-bit)' 1 case/188 assertions. Full Release CTest 25/25 in 269.99 s; full Debug ASan CTest 25/25 in 1091.29 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD 4:4:4/4:2:2 low-delay P re-rank on the real planes (steering item 3, slice 2) (2026-12-31): InterHbdRerankInput gains chroma444/chroma422. evaluateHbdCandidate builds prediction args with the real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1) and chroma dims (64x64/32x64/32x32), measuring prediction SSE over every real chroma sample. evaluateHbdLossy scores each chroma TX_32X32 DCT_DCT TU (four per 4:4:4 plane, two per 4:2:2 plane, one per 4:2:0): forward transform, quantizeFpHb, inverse recon SSE, txbEstimateCoeffBits per TU. The 10/12-bit 4:4:4/4:2:2 driver branch calls chooseInterHbdCandidate on the real uint16 planes after the proxy decision (full_lambda_md[1], qindex=baseQIdx, allowHighPrecisionMv=1), replacing the emitted ClBlk's mode/MV/ref/predmv/DRL with the winner; tileDecisions updated so restoration pass-2 uses it. Lossy qindex>0 uses HBD recon SSE + coefficient bits; lossless qindex==0 keeps prediction SSE + 8-bit full-RD total rate (named deviation). NAMED DEVIATION remaining: candidate set from the 8-bit downshifted 4:2:0-proxy decision; 8-bit 4:4:4/4:2:2 still uses the proxy decision only. RED: two new tests failed to compile on the pre-implementation header (C2039: chroma444/chroma422 not members of InterHbdRerankInput; build/n2_ref_probe/red_hbd_chroma_rerank_build.log). GREEN: focused HBD re-rank 6 cases/76 assertions; full l19 42/42 cases, 186,254 assertions; probe_hbd_chroma_rerank.py 8 old-vs-new cases all dec == recon with 4 stream differences (10-bit 4:4:4 128 full chain; 12-bit 4:4:4 128 full chain; 12-bit 4:2:2 64 and 128 full chain); probe_ldp_hbd_chroma.py and probe_12bit_ldp.py ALL_OK. Full Release CTest 25/25 in 268.95 s; full Debug ASan CTest 25/25 in 1091.71 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit 4:4:4/4:2:2 low-delay P re-rank on the real planes (steering item 3, slice 3) (2026-12-31): InterRerankInput/InterRerankResult and chooseInterCandidate re-evaluate each simple single-reference candidate on the real 8-bit planes: prediction through the l19 adapter at the real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1); lossless qindex == 0 scores the real-plane prediction SSE with the trace candidate's totalRate; lossy qindex > 0 scores the fixed-emission 8-bit chain (TX_64X64 luma DCT_DCT compacted to the 32x32 token domain with quantizeFp64x64Token, per-TX_32X32-TU chroma with quantizeFp32x32: four TUs per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane; inverse transform on the prediction for the reconstruction SSE; txbEstimateCoeffBits coefficient bits; rate = fastLumaRate + coeff bits) with RDCOST(full_lambda_md[0], rate, dist). The 8-bit driver branch calls chooseInterCandidate on the real luma/chroma planes after decideInterBlock64 and replaces the emitted ClBlk's mode/MV/ref/predmv/DRL with the winner (tileDecisions updated so restoration pass-2 uses it). NAMED DEVIATION remaining: the candidate set comes from the 4:2:0-proxy decision, and the lossless re-rank keeps the trace totalRate (proxy chroma rate); full-resolution decision geometry remains open. RED: two new tests failed to compile on the pre-implementation header (C2039: InterRerankInput is not a member of pipeline; build/n2_ref_probe/red_8bit_chroma_rerank_build.log). GREEN: focused 8-bit re-rank 2 cases/28 assertions; full l19 44/44 cases, 186,282 assertions; probe_8bit_chroma_rerank.py 10 old-vs-new cases all dec == recon with 6 stream differences (low-move 4:4:4/4:2:2 at 64x64, 128x128 full chain and 192x128 full chain); HBD cases unchanged vs 6a6fd23; probe_ldp_hbd_chroma.py and probe_12bit_ldp.py ALL_OK. Full Release CTest 25/25 in 269.70 s; full Debug ASan CTest 25/25 in 1090.10 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 bounded size-matrix proof, part 3: searched low-delay P surface (2026-12-31): the committed instrument tools/probe_size_matrix.py (extended with --pattern ramp|checker|noise; default ramp byte-identical) re-baselined the searched low-delay P code over all 12 format/depth combinations with FFmpeg/libdav1d and libaom-av1: 20 64-multiple shapes up to 384x384 at lossless + q100 full chain, 4 frames gop 4 (480 cases); --qp 50 and --qp 180 on 4 shapes (96 each: 48 lossy + 48 repeated lossless); 8 frames gop 4 (96) and gop 3 (48); 4 frames gop 8 (48); multi-tile --tiles 2x2/3x2/4x4 (24 each); checker and noise patterns (96 each) - 1,128 new cases, 0 failures, 543.1 s; cumulative bounded matrix 13,680 + 1,128 = 14,808 cases, 0 failures. No encoder/CLI code changed in this slice.
- Checkpoint 1 lossless 4:4:4/4:2:2 low-delay P re-rank on real-plane WHT coefficient bits (steering item 3, slice 4) (2026-12-31): the lossless qindex == 0 re-rank no longer scores prediction SSE with the trace's totalRate. Lossless recon is exact (candidate distortion 0), so chooseInterCandidate / chooseInterHbdCandidate now estimate each real-plane 4x4 TU's coefficient bits: the same WHT levels the lossless inter TU emitter codes (fwht4x4, reference transpose, /4) over the real luma and chroma planes (4:4:4 64x64, 4:2:2 32x64; HBD 10/12-bit residual), estimated with txbEstimateCoeffBits over buildDefaultInterRateTables(qindex 0, allowHighPrecisionMv 1) at TX_4X4; rate = fastLumaRate + WHT coefficient bits and cost = RDCOST(fullLambda, rate, 0). NAMED DEVIATION remaining for the 4:4:4/4:2:2 re-rank: the candidate set still comes from the 4:2:0-proxy decision (the trace totalRate is no longer read by the re-rank). RED: new lossless WHT oracle tests failed on the pre-implementation scoring (HBD candHbdSse 387072 != 0, candHbdRate 2000 != 7339880 etc.; build/n2_ref_probe/red_lossless_rate_test.log, 26 failed assertions); GREEN: focused lossless 3 cases/68 assertions (plus the 3 older HBD lossless tests updated to the new contract); full l19 46/46 cases, 186,338 assertions; probe_lossless_rerank.py 24 old-vs-new lossless cases all src == recon == decode with 1 stream difference (ll_C422p12_tiny_move_64_4f); probe_8bit_chroma_rerank.py and probe_ldp_hbd_chroma.py and probe_12bit_ldp.py ALL_OK. Full Release CTest 25/25 in 259.86 s; full Debug ASan CTest 25/25 in 1079.64 s; FATE PASS 32 / FAIL 0.
- Checkpoint 1 bounded size-matrix proof part 4 + 8-bit low-delay P CDEF fidelity fix (2026-12-31): the committed instrument `tools/probe_size_matrix.py` verified 1,392 new low-delay P cases with 0 failures (exhaustive 64-multiple shapes 64..384 (36 shapes) x all 12 formats x lossless+q100 full chain, 4 frames gop 4: 864; single-filter P matrices `--filter-set deblock`/`cdef`/`restoration` on 64x64, 128x128, 192x128, 256x256 x all 12 formats: 96 each; `--qp 20` and `--qp 220` full chain on the same 4 shapes: 96 each; 16-frame gop 4 full chain on 64x64/128x128 x all 12 formats: 48; 760.5 s), cumulative bounded matrix 14,808 + 1,392 = 16,200 cases. The `--qp 220` run exposed a real 8-bit low-delay P CDEF bug: on fully skipped 64x64 tiles the encoder applied CDEF while decoders exclude skipped blocks from the CDEF list, so 5 cases failed decoder equality (420_8 192x128, 420_8 256x256, mono_8 128x128, mono_8 192x128, mono_8 256x256). `applyCdefToRecon8` now takes a per-64x64 `blockSkip` grid built from the driver's emitted tile decisions and marks those 16x16 mi cells skip so `computeCdefList` drops the same units as the decoder; P frames also now use the reference inter strength formulas (`svt_pick_cdef_from_qp`) via a trailing `isKeyFrame` on `applyCdefToRecon8`/`applyCdefToRecon10` (keyframe callers default true; the low-delay P driver passes its frame-type flag). Pre-fix CDEF-only mismatch: 420_8 192x128 qp220 = 21,551 bytes, mono_8 128x128 qp220 = 31,705 bytes, absent for keyframes and 10-bit, first at mono qp193 (2,912 bytes); decoder output on a diverging block equaled the pre-CDEF recon exactly. RED: new tests failed to compile on the pre-implementation signature (C2660: applyCdefToRecon8 does not take 14/13 arguments; build/n2_ref_probe/red_cdef_skip_build.log) and the pre-fix `--qp 220` matrix failed 5/96. GREEN: focused l6 CDEF tests 6 cases/39 assertions; full l6 576/576 cases, 1,499,070 assertions; full l19 46/46 cases, 186,338 assertions; full CLI 74/74 cases, 951,267 assertions; `size4_p_q220` rerun 96 cases 0 failures; `q220_sweep_after_fix.py` 30 cases 0 failures (qp 20..255, keyframes, 8/10-bit 4:4:4/4:2:2); part-4 full rerun 1,392 cases 0 failures; part-3 rerun 936 cases 0 failures; `probe_8bit_chroma_rerank.py` 10 cases ALL_OK (10 stream differences), `probe_hbd_chroma_rerank.py` 8 cases ALL_OK (3 differences), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`, `probe_lossless_rerank.py` ALL_OK. Full Release CTest 25/25 in 280.17 s; full Debug ASan CTest 25/25 in 1091.18 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD low-delay P decision, slice 1: HBD skip decision and skip-aware HBD inter leaf (2026-12-31): the HBD 4:2:0/mono re-rank now also decides `skip` on the real high-bit-depth planes. `InterHbdRerankInput` gains `int skipSearch` and `InterHbdRerankResult` gains `candHbdSkip`: for lossy qindex > 0 each candidate compares the coded-residual HBD RDCOST (`fullLambdaHbd`, `fastLumaRate + coeffBits`, `reconSse`) with the skip RDCOST (`fullLambdaHbd`, `fastLumaRate`, prediction SSE); skip wins on a tie and the result carries the chosen option's cost/rate/SSE. The driver normalizes the proxy `skip`/`tx_depth` to 0, enables `skipSearch` on the 4:2:0/mono branch, and copies the winning skip flag to `ClBlk`, `tileDecisions` and `F1FrameDecision`; `encodeHbd10InterLeaf` now honors it (writes skip and the TX_MODE_SELECT tx-size with the skip context, skips the luma/chroma TX/quant/coefficient/recon blocks when skip=1; lossless and 4:4:4/4:2:2 keep skip=0), and the 10-bit deblock mi-grid plus the new 10-bit `applyCdefToRecon10` trailing `blockSkip` grid follow the signalled skip (shared `markSkippedBlocks`). RED: `applyCdefToRecon10` C2660 (15 arguments); `candHbdSkip`/`skipSearch` C2039 (build/n2_ref_probe/red_hbd_skip_l6_build.log, red_hbd_skip_l19_build.log). GREEN: focused l6 CDEF tests 7 cases/43 assertions; l19 skip test 1 case/20 assertions; full l6 577/577 cases, 1,499,074 assertions; full l19 47/47 cases, 186,358 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_skip.py` 32 cases ALL_OK (25 HBD streams changed; 420_10 128x128 full chain 10,043 -> 4,033 bytes at q100, 1,124 -> 693 at q220; 8-bit, 4:4:4/4:2:2 controls and lossless byte-identical); 9 existing probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run with isolated output directories, 0 failures. Full Release CTest 25/25 in 271.57 s; full Debug ASan CTest 25/25 in 1095.11 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD low-delay P decision, slice 2: HBD TX-depth decision and depth-1 HBD leaf (2026-12-31): the HBD 4:2:0/mono re-rank now searches TX depth 0 (one TX_64X64 luma TU, log_scale 2) and depth 1 (four TX_32X32 luma TUs, log_scale 1), the two depths the ENC_MR TXS inter class admits for a 64x64 block (getEndTxDepth 2 capped by interClassMaxDepthSq 1). `InterHbdRerankInput` gains `int txSearch`, `InterHbdRerankResult` gains `candHbdTxDepth`; `evaluateHbdLossy` takes `txDepth`, and `chooseInterHbdCandidate` evaluates both depths (with the skip option per depth) and picks the lowest HBD RDCOST; `encodeHbd10InterLeaf` honors `tx_depth` 0/1 (depth 1 writes tx-size symbol 1 and four TX_32X32 luma TUs in txOrg order through the HBD forward/quant/inverse chain); the driver sets `hrIn.txSearch = 1`, copies the winning depth to `ClBlk`/`tileDecisions`/`F1FrameDecision`, and the 10-bit deblock mi-grid now carries the signalled `txDepth`. RED: `candHbdTxDepth` C2039 (lines 1445, 1451) and `txSearch` C2039 (line 1447) in `red_hbd_tx_build.log`. GREEN: focused l19 TX-search test 1 case/16 assertions; full l19 48/48 cases, 186,374 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_tx.py` 36 cases ALL_OK (14 high-frequency HBD streams changed where depth 1 wins, e.g. 420_10 checker q40 2,398 -> 5,968 bytes, 420_10 noise q100 20,121 -> 36,179; ramp, qp180/qp220 checker, lossless, 8-bit and 4:4:4/4:2:2 controls byte-identical); 10 probes ALL_OK; proof-matrix part 3 (936 cases, 496.2 s) and part 4 (1,392 cases, 734.6 s) re-run with isolated output directories, 0 failures. Full Release CTest 25/25 in 277.71 s; full Debug ASan CTest 25/25 in 1071.77 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD low-delay P decision, slice 3: lossy re-rank rate aligned to reference svt_aom_full_cost (2026-12-31): the lossy HBD 4:2:0/mono re-rank now sizes each candidate the way `svt_aom_full_cost` does (rd_cost.c:1349-1470): coded residual rate = fastLumaRate + fastChromaRate + coefficient bits + `getTxSizeBits` for the chosen TX depth (new `hbdTxSizeBits` with the 64x64 decision cell's zero neighbor TX context and TX_MODE_SELECT) + `skipFacBits[0][0]`; the zero-coefficient arm uses fastLumaRate + fastChromaRate + `skipFacBits[0][1]` and emits skip=1; the skipSearch option uses fastLumaRate + fastChromaRate + `skipFacBits[0][1]` (no TX-size bits for an inter skip) and is chosen only when strictly cheaper (reference `<`); `InterHbdRerankResult` gains `candHbdCoeffBits` and `evaluateHbdLossy` reports `blockHasCoeff`. RED: C2039 `candHbdCoeffBits` (lines 1370, 1477, 1480; red_hbd_cost_build.log). GREEN: focused HBD cost tests 5 cases/124 assertions; full l19 49/49 cases, 186,410 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_cost.py` 68 cases ALL_OK (7 twelve-bit streams changed where the cost components flip marginal decisions; all 10-bit, 8-bit, 4:4:4/4:2:2 controls and lossless byte-identical); 11 probes ALL_OK; proof-matrix part 3 (936 cases, 490.4 s) and part 4 (1,392 cases, 730.5 s) re-run with 0 failures. Full Release CTest 25/25 in 264.25 s; full Debug ASan CTest 25/25 in 1067.32 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD 4:4:4/4:2:2 low-delay P skip decision (steering item 1/3, slice 4) (2026-12-31): the HBD 4:4:4/4:2:2 low-delay P leaf now uses the HBD skip decision from `chooseInterHbdCandidate`. The driver's HBD 4:4:4/4:2:2 branch sets `hrIn.skipSearch = 1`, copies `hr.candHbdSkip[hbdChosen]` to `blk.block_mi.skip` and reports it in `F1FrameDecision.skip`; `encodeFrameInterZeroMvChromaHbd10Q` honors it (skip flag via `writeSearchedInterLeafSymbols`, TX_MODE_SELECT tx-size with the skip context, luma TX_64X64 + chroma TX_32X32 residual chains skipped when skip=1 so recon stays the prediction; lossless and the 8-bit leaf unchanged); the 10-bit deblock mi-grid and CDEF blockSkip grid already follow `tileDecisions[t].block_mi.skip`. RED: `test_forced_inter_driver.cpp(1625): CHECK( d1.skip == 1u )` values `CHECK( 0 == 1 )` for all four 10/12-bit 4:4:4/4:2:2 cases (`red_hbd_skip_444.log`). GREEN: new l19 test `HBD 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip` 1 case/20 assertions; full l19 50/50 cases, 186,430 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_skip444.py` 74 cases ALL_OK (39 HBD 4:4:4/4:2:2 streams changed and mostly shrank, e.g. 422_10 ramp 128x128 q100 17,731 -> 5,155 bytes, 444_10 checker 128x128 q100 6,640 -> 3,638; 8-bit 4:4:4/4:2:2, 4:2:0/mono HBD and lossless controls byte-identical); 13 probes ALL_OK; proof-matrix part 3 (936 cases, 500.5 s) and part 4 (1,392 cases, 753.9 s) re-run with 0 failures. Full Release CTest 25/25 in 267.56 s; full Debug ASan CTest 25/25 in 1076.46 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit 4:4:4/4:2:2 low-delay P fullCost-aligned re-rank, skip decision and skip-aware leaf (steering item 3, slice 5) (2026-12-31): the 8-bit 4:4:4/4:2:2 low-delay P re-rank now follows `svt_aom_full_cost` for lossy candidates: coded residual rate = fastLumaRate + fastChromaRate + coefficient bits + `getTxSizeBits` (shared `cellTxSizeBits` at the 64x64 cell's zero TX context, TX_MODE_SELECT) + `skipFacBits[0][0]`; zero-coefficient blocks use the no-coeff arm (fastLumaRate + fastChromaRate + `skipFacBits[0][1]`, skip=1); skipSearch compares the skip option (same skip rate, no TX-size bits) with strict `<`. `InterRerankInput` gains `skipSearch`; `InterRerankResult` gains `candCoeffBits` and `candSkip`; `evaluateLossy8` reports `blockHasCoeff`. The driver's 8-bit 4:4:4/4:2:2 branch normalizes the proxy skip/tx_depth, sets `rrIn.skipSearch = 1` and copies `rr.candSkip[chosen8]` to `blk.block_mi.skip`/`F1FrameDecision.skip`; `encodeFrameInterZeroMvChromaQ` honors skip (skip flag + TX_MODE_SELECT tx-size with the skip context, luma TX_64X64 + chroma TX_32X32 residual chains skipped when skip=1; lossless unchanged); the 8-bit deblock/CDEF skip grids already follow tileDecisions. RED: behavioral `CHECK( d1.skip == 1u )` values `CHECK( 0 == 1 )` for both 8-bit 4:4:4/4:2:2 cases (`red_8bit_skip_444.log`); C2039 `candSkip`/`candCoeffBits`/`skipSearch` (`red_8bit_cost_build.log`). GREEN: focused 8-bit cost/skip tests 5 cases/98 assertions; full l19 53/53 cases, 186,498 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_8bit_cost.py` 38 cases ALL_OK (17 eight-bit 4:4:4/4:2:2 streams changed and shrank, e.g. 444_8 ramp q180 6,060 -> 1,523 bytes, 422_8 checker 128x128 q100 12,739 -> 4,126; HBD, 8-bit 4:2:0/mono and lossless controls byte-identical); 14 probes ALL_OK; proof-matrix part 3 (936 cases, 490.6 s) and part 4 (1,392 cases, 732.0 s) re-run with 0 failures. Full Release CTest 25/25 in 267.94 s; full Debug ASan CTest 25/25 in 1078.77 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 HBD 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 HBD zero-MV chroma leaf (steering item 1/3, slice 6) (2026-12-31): the HBD 4:4:4/4:2:2 low-delay P leaf now enables `hrIn.txSearch = 1` (chooseInterHbdCandidate already scores depth 0 = one TX_64X64 luma TU vs depth 1 = four TX_32X32 luma TUs for any chroma geometry), copies `hr.candHbdTxDepth[hbdChosen]` to `blk.block_mi.tx_depth` and reports `F1FrameDecision.txDepth`; `encodeFrameInterZeroMvChromaHbd10Q` signals the chosen depth and at depth 1 codes four TX_32X32 DCT_DCT luma TUs (HBD forward transform, quantizeFpHb log_scale 1, per-TU writeBlockCoeffs at oy/4, ox/4, invTxfm2dAddHb32x32) instead of the TX_64X64 compacted token chain; chroma TX_32X32 TUs, lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep TX depth 0; the 10-bit deblock txDepth grid follows the signalled block. RED: new l19 `HBD 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual` failed on the pre-slice code: CHECK(d1.skip == 0u) values 1==0 and CHECK(d1.txDepth == 1u) values 0==1 for all four 10/12-bit 4:4:4/4:2:2 cases (red_hbd_tx_444.log). GREEN: focused 2 cases/40 assertions; full l19 54/54/186,518; l6 577/577/1,499,074; CLI 74/74/951,267; probe_hbd_tx444.py 72 cases ALL_OK (28 HBD 4:4:4/4:2:2 streams changed, e.g. 444_10 checker q40 5,325 -> 3,284 bytes, 444_10 ramp q100 7,429 -> 5,617, 444_10 noise q40 24,683 -> 31,145; 8-bit 4:4:4/4:2:2, HBD 4:2:0/mono and lossless controls byte-identical); 15 probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 269.48 s; Debug ASan CTest 25/25 in 1075.56 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 8-bit 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 8-bit zero-MV chroma leaf (steering item 3, slice 7) (2026-12-31): the 8-bit 4:4:4/4:2:2 low-delay P leaf now also runs the TX-depth search and emits TX depth 1, mirroring the HBD leaf. `InterRerankInput` gains `txSearch`; `InterRerankResult` gains `candTxDepth`; `evaluateLossy8` takes `txDepth` and at depth 1 scores four TX_32X32 DCT_DCT luma TUs (raster order, fwdTxfm2d32x32, quantizeFp32x32, invTxfm2dAdd32x32, per-TU txbEstimateCoeffBits with cleared level/context buffers) beside the depth-0 TX_64X64 compacted chain; chroma TX_32X32 TUs unchanged. `chooseInterCandidate` loops depths 0..(txSearch ? 1 : 0), uses cellTxSizeBits at the chosen depth and keeps the cheaper RDCOST option (skip reports depth 0). The driver's 8-bit 4:4:4/4:2:2 branch sets `rrIn.txSearch = 1`, copies `rr.candTxDepth[chosen8]` to `blk.block_mi.tx_depth`, and `F1FrameDecision.txDepth` reports it; `tileDecisions` stores the signalled block so the 8-bit deblock txDepth grid follows it; `encodeFrameInterZeroMvChromaQ` signals the chosen depth and at depth 1 codes four TX_32X32 DCT_DCT luma TUs (fwdTxfm2d32x32, quantizeFp32x32, per-TU writeBlockCoeffs at oy/4, ox/4, invTxfm2dAdd32x32) instead of the TX_64X64 compacted token chain; lossless qindex == 0 and depth 0 keep the existing chains. RED: new l19 `8-bit 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual` failed on the pre-slice code: CHECK(d1.skip == 0u) values 1==0 and CHECK(d1.txDepth == 1u) values 0==1 for both 8-bit formats, and the 8-bit re-rank TX-search unit test failed on candTxDepth (0==1), SSE, depth-1 rate equality and cost (red_8bit_tx_behavior.log; compile RED red_8bit_tx_build.log). GREEN: focused 3 cases/42 assertions; full l19 56/56/186,550; l6 577/577/1,499,074; CLI 74/74/951,267; probe_8bit_tx.py 38 cases ALL_OK (18 eight-bit 4:4:4/4:2:2 streams changed, e.g. 444_8 checker q100 6,962 -> 4,069 bytes, 444_8 checker 128x128 q100 25,069 -> 15,787, 422_8 checker 128x128 q100 4,126 -> 12,960, 444_8 noise q40 21,959 -> 27,970, 422_8 noise q40 12,259 -> 18,429; HBD, 8-bit 4:2:0/mono and lossless controls byte-identical); 16 probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 268.75 s; Debug ASan CTest 25/25 in 1078.63 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 lossless low-delay P skip decision and fullCost lossless rate arms (steering item 3, slice 8) (2026-12-31): the low-delay P leaves now decide skip at lossless qindex == 0 on the real planes and follow the reference fullCost lossless arms. `estimateLosslessBits8` / `estimateLosslessBitsHbd` report `blockHasCoeff`; `chooseInterCandidate` / `chooseInterHbdCandidate` price a coded residual at fastLumaRate + fastChromaRate + WHT coefficient bits + `skipFacBits[0][0]` (skip=0) and a zero-coefficient block at fastLumaRate + fastChromaRate + `skipFacBits[0][1]` (skip=1; coefficient bits dropped; TX-size bits are 0 at lossless). Lossless emitters honour skip=1: `encodeFrameInterQ` no longer forces `carrySkip = 0` at qindex 0 and skips its WHT loops when the carried skip is set; `encodeHbd10InterLeaf`, `encodeFrameInterZeroMvChromaQ` and `encodeFrameInterZeroMvChromaHbd10Q` write skip=1 and skip their 4x4 WHT loops, leaving recon = prediction (a zero-residual lossless P frame is signalled skip=1 with recon == source). RED: new l19 `lossless low-delay P: zero-residual P frame is coded as skip` failed on the pre-slice code: CHECK(d1.skip == 1u) values 0==1 for the 8-bit 4:4:4/4:2:2 cases, the 10/12-bit 4:4:4/4:2:2 cases and the 10/12-bit 4:2:0/mono cases (10 failures; 8-bit 4:2:0/mono already decided skip=1 in the 8-bit full-RD path but its emitter forced skip=0) (red_lossless_skip_behavior.log). GREEN: full l19 57/57/186,646; l6 577/577/1,499,074; CLI 74/74/951,267; probe_lossless_skip.py 22 static lossless cases ALL_OK (both decoders, recon == source; all 22 streams changed, P-frame bytes 18 -> 15 for HBD and 8-bit 4:4:4/4:2:2 and 16 -> 15 for 8-bit 4:2:0/mono, e.g. 444_8 checker 8,701 -> 8,698, 420_10 ramp 2,820 -> 2,817, mono_8 checker 3,377 -> 3,376) plus 6 moving lossless controls byte-identical; 17 probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 268.40 s; Debug ASan CTest 25/25 in 1075.07 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 one-pass CBR rate control for 10-bit and 12-bit sessions (P4-12g) (2026-12-31): `av1_gpu_enc_create` no longer refuses `bitrate != 0` when `bit_depth != 8`; the l15 picks (`pickKeyframeQindexCbr`, `pickPframeQindexAndLambdaCbr`) already take the session bit depth through their carriers and `lambdaAssign` (8/10/12-bit SAD lambda tables and rd-mult). In `emitLowDelayFrame` the HBD low-delay P 8-bit-downshifted proxy keeps the fixed-qp proxy lambda `lowDelayPFullLambda(frameQIdx)` (the pick's MD lambda is consumed on the 8-bit path only), so an HBD CBR stream is byte-identical to the fixed-qp stream at the picked qindex. CLI `--bitrate` help updated to 8/10/12-bit single-frame, all-intra multi-frame and low-delay P; P4-12e remains the CRF design label (crf still refused). RED: new CLI tests `P4-12g: CLI --bitrate one-pass CBR 10-bit and 12-bit keyframe == --qp picked-q stream` and `P4-12g: CLI --bitrate low-delay P 10-bit produces an RC-regulated stream` (written P4-12e, renamed P4-12g before commit) failed on the pre-slice code: REQUIRE_EQ(runCli({... "--bitrate" ...}), 0) values 4 vs 0 for both; stderr `av1_gpu_cli: encode error: bitrate rate control is 8-bit only (P4-12b)` (2 cases, 6 assertions, 2 failed; red_hbd_cbr_behavior.log). GREEN: focused 4 cases / 48,470 assertions; full CLI 76/76/958,142; l19 57/57/186,646; l6 577/577/1,499,074; probe_hbd_cbr.py 46 cases ALL_OK (24 keyframes across 8 HBD formats x 1/50/20 kbps; 18 low-delay P 4-frame cases; 4 all-intra multi-frame; both FFmpeg/libdav1d and libaom-av1 decode to the encoder recon; every 1 Mbps stream byte-identical to --qp 16; 10-bit 4:2:0 keyframe at 50 kbps byte-identical to the picked --qp 93 stream; 50 kbps low-delay P streams differ from --qp 16 and --qp 100); 17 probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 270.44 s; Debug ASan CTest 25/25 in 1099.47 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 stateful one-pass CBR buffer feedback for low-delay P (P4-12h) (2026-12-31): the per-call CBR picks rebuilt the RC state every frame, so at 1 Mbps the low-delay P stream equaled the fixed `--qp 16` stream (8-frame 8-bit ramp 44,022 B, 8-frame 10-bit noise 150,930 B). `l15_rc::CbrSession` now carries the reference RATE_CONTROL / rc_cfg / ppcs state across frames: `cbrSessionInit` runs the reference rc_init once with the resolved CBR defaults (under/over_shoot_pct 25, enc_handle.c:4539-4549; buffer 600/600/1000 ms, enc_settings.c:981-983); `cbrSessionPickKeyframe` / `cbrSessionPickPframe` pick over the carried state (the P-frame target reads the carried `rc.bufferLevel`); `cbrSessionPostEncode` runs the reference `postencodeUpdate` + `updateRcCounts` with the frame's actual coded bits. `av1_gpu_enc.cpp` seeds the session for low-delay P + bitrate at create and updates it after every emitted frame; keyframe-only/all-intra CBR keeps the stateless single pick (keyframe streams measured byte-identical old vs new). Fix-forwards in the same slice: the CRF create refusal message is restored to the P4-12e design label (the P4-12g cleanup had renamed it; regression test `P4-12e: CRF create refusal names the P4-12e design label`), and the CLI help text is corrected for the landed 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframe and low-delay P surface, the searched 4:4:4/4:2:2 and HBD low-delay P leaves, full filter coverage, power-of-two tile grids and the stateful CBR session. RED: l15 build C2039 `CbrSession` is not a member of `l15_rc` (red_cbr_state_l15_build.log); the CRF label test failed (`P4-12e` absent, `P4-12g` at offset 35); the CLI stateful test `CHECK( bw != q16 )` failed with 65,590 vs 65,590 B (10-bit noise) and 21,998 vs 21,998 B (8-bit ramp); the final 8-frame fixtures on the old CLI measured CBR == --qp 16 (red_cbr_state_behavior.log). GREEN: focused 2 cases / 20 assertions; all rate-control CLI tests 6 cases / 48,490 assertions; full l15 311/311/31,606; full CLI 78/78/958,162; l19 57/57/186,646; l6 577/577/1,499,074; probe_cbr_state.py 47 cases ALL_OK (12 keyframes byte-identical old vs new; 27 low-delay P format x bitrate cases; 8 larger/noise cases; both FFmpeg/libdav1d and libaom-av1 decode to the encoder recon; e.g. 420_8 300k 20,384 -> 16,976 B = 1,223.0 -> 1,018.6 kbps, 10-bit noise 1M 75,250 -> 55,232 B = 4,515.0 -> 3,313.9 kbps); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 279.17 s; Debug ASan CTest 25/25 in 1114.19 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 CBR tuning knobs exposed through the C ABI and CLI (P4-12i) (2026-12-31): `Av1GpuCfg` gains `undershoot_pct`, `overshoot_pct`, `max_intra_bitrate_pct`, `max_inter_bitrate_pct` (0 = unset -> reference defaults 25 / 25 / 300 / 0; enc_handle.c:4539-4549, enc_settings.c:978-979); ranges under/overshoot 0..100, max-intra 0..1000, max-inter 0..100; refused when bitrate == 0 (CBR-only reference options). The knobs thread through rc_wiring (`pickKeyframeQindexCbr` / `pickPframeQindexCbr` / `pickPframeQindexAndLambdaCbr` four trailing parameters; `cbrSessionInit` stores them in the carried RcConfig) and the API resolves them into the stateless picks and the stateful session. CLI adds `--undershoot-pct`, `--overshoot-pct`, `--max-intra-bitrate-pct`, `--max-inter-bitrate-pct` (usage 2 out of range / non-integer / without --bitrate) and documents them; defaults reproduce the P4-12h baseline sizes and explicit reference-default values are byte-identical to the default runs. RED: l15 build C2660 `pickKeyframeQindexCbr` does not take 12 arguments (267/272) and `pickPframeQindexAndLambdaCbr` does not take 14 (279) (red_cbr_tuning_l15_build.log); CLI P4-12i test `runCli(... --max-intra-bitrate-pct 100)` returned 2 (unknown argument) (red_cbr_tuning_behavior.log). GREEN: focused P4-12i 1 case / 27 assertions; full l15 312/312/31,611; full CLI 79/79/958,189; l19 57/57/186,646; l6 577/577/1,499,074; probe_cbr_tuning.py 8 cases ALL_OK (both decoders match recon; keyframe 10-bit 1M default 6,654 B, maxIntra100 6,525 B; 50k default 3,164 B, maxIntra100 1,517 B; ldp 420_10 ramp 300k default 13,418 B / under100 13,393 B / inter50 11,287 B; 50k 6,840 / 6,101 / 4,369 B; 8f 10-bit noise 1M 78,137 / 75,226 / 58,564 B; 420_8 300k 16,976 B, 50k 6,972 B); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 279.09 s; Debug ASan CTest 25/25 in 1111.27 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 frame-level global motion for 8-bit 4:2:0/mono low-delay P (P4-12j) (2026-12-31): the production low-delay P multi-tile path now runs the reference ENC_MR gm_level 2 CORNERS estimation (TRANSLATION..ROTZOOM; enc_mode_config.c:2555-2572) over the current source vs the previous source and feeds the model to every tile decision as a preset (`InterDecisionInput.gmPresetWmtype/gmPresetWmmat`; GLOBALMV injection and wm[0] carrier); the frame header carries the model for LAST and the reference picture's model as the delta predictor (`FrameConfig.refGmWmtype/refGmWmmat` -> `pcs->ref_global_motion`). Fixes in the same slice: `estimateGlobalMotion` sizes the CORNERS correspondence/inlier buffers by `num_frm_corners` (reference global_me.c:344-353, 371; the old 64*b64TotalCount sizing overflowed); the corners buffer is heap-allocated (Release executables keep the default 1 MB stack; a 32 KB stack array overflowed the restoration P path). Scope: square 2x2 and 4x4 tile grids (128x128, 256x256); 64x64 single-tile, 4:4:4/4:2:2, HBD and non-square/non-power-of-two grids keep the identity model; ME-SAD level gate uses the zero-motion frame SAD proxy. RED: l6 C2039 `setGmControlsLevel2` not a member of pipeline; l19 C2039 `gmPresetWmtype`/`gmPresetWmmat` not members of InterDecisionInput and `gmApplied`/`gmWmtype` not members of F1FrameDecision. GREEN: focused l6 1 case/18 assertions, l19 2 cases/9 assertions; full l6 578/578/1,499,092; full l19 59/59/186,655; l15 312/312/31,611; CLI 79/79/958,189; probe_ldp_gm.py 8 cases ALL_OK (old = c518858 CLI: 128x128 translated 7,043 -> 6,527 B, 256x256 28,058 -> 25,901 B, mono 7,025 -> 6,506 B changed and both decoders match recon; static 2,486 B, 4:4:4 25,748 B, 10-bit 18,230 B, 192x128 10,536 B, 128x256 14,119 B unchanged and decode); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 276.40 s; Debug ASan CTest 25/25 in 1115.11 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 global-motion fix-forward: TRANSLATION-only models on the verified tile grids (P4-12k) (2026-12-31): P4-12j's GM could decode wrong on rotated content (ROTZOOM model: tile-local decisions at origin (0,0) vs the decoder's frame-position GLOBALMV derivation, 34,259 byte diffs on rotated 128x128) and on several tile grids. The per-frame GM is now accepted only for TRANSLATION models (`gr.field.wmtype == 1`) and only on `gmGridVerified` = 2x2, 4x4, 4x2, 2x1 tiles (128x128, 256x256, 256x128, 128x64); ROTZOOM/AFFINE and all other grids keep the identity GM. This supersedes the P4-12j scope: 256x128 and 128x64 now carry translation GM. RED on 8b1cb49 (new l19 `P4-12k: production GM accepts TRANSLATION on the verified 4x2 grid and rejects ROTZOOM`): 256x128 translated gmApplied 0 vs 1 / gmWmtype 0 vs 1; rotated 128x128 gmApplied 1 vs 0 / gmWmtype 2 vs 0 (red_gm_fix_behavior.log; 1 case, 11 assertions, 4 failed). GREEN: focused 3 cases/20 assertions; full l19 60/60/186,666; l6 578/578/1,499,092; l15 312/312/31,611; CLI 79/79/958,189; probe_ldp_gm.py 14 cases ALL_OK (rotated 128x128 10,202 B byte-identical and decodes; 256x128 translated 14,005 -> 12,920 B, 128x64 3,546 -> 3,287 B changed and decode; 128x128 7,043 -> 6,527 B, 256x256 28,058 -> 25,901 B, mono 7,025 -> 6,506 B; static/4:4:4/10-bit/192x128/128x256/64x128/320x192/384x256 identity and decode); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 280.87 s; Debug ASan CTest 25/25 in 1121.21 s; GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
- Checkpoint 1 restoration pass-2 low-delay P re-decision honours the frame-level GM model (P4-12l) (2026-12-31): the restoration pass-2 re-decision (`blk2`) now sets the same `gmPresetWmtype/gmPresetWmmat` as pass 1 (previously it re-decided under identity GM and could pick a different mode than pass 1: measured mode 16 vs GLOBALMV 15); `F1FrameDecision` gains `pass2GmApplied`/`pass2Mode`. RED (pre-fix pass-2 preset removed): l19 `P4-12l` test `CHECK( d1.pass2Mode == 15 )` values 16 vs 15 (red_gm_p2_behavior.log). GREEN: focused 4 cases/27 assertions; full l19 61/61/186,673; l6 578/578/1,499,092; l15 312/312/31,611; CLI 79/79/958,189; probe_ldp_gm.py 14 cases ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK (restoration translated 128x128 7,205 -> 6,638 B, 256x256 28,452 -> 26,342 B, deblock+CDEF+restoration 7,221 -> 6,656 B, all changed and decode; static 4,660 B unchanged and decodes); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 281.15 s; Debug ASan CTest 25/25 in 1121.39 s; GATE unchanged; FATE PASS 32 / FAIL 0. at P4-12l 8-bit 4:4:4/4:2:2 GM was explored and reverted (decoders rejected the changed streams); P4-12m below enables it on the 8-bit verified grids; P4-12n below adds HBD 10/12-bit GM on the same verified grids.
- Checkpoint 1 frame-level global motion for the 8-bit 4:4:4/4:2:2 low-delay P searched leaf on the verified tile grids (128x128, 256x256, 256x128, 128x64) and the encoder ref-MV stack global-MV default (P4-12m) (2026-12-31): the earlier 4:4:4/4:2:2 GM decode failure was diagnosed: with a non-identity GM frame header a per-tile 64x64 block at tile origin has no neighbours, so the decoder fills the empty nearest/near MV slots with the global MV (aom mvref_common.c lines 776-784); the encoder's gridAmvp stack was built under the identity model, a rerank winner carried NEARESTMV mv (0,0), and both decoders rejected the stream. gridAmvp now takes gmWmtype/gmWmmat for LAST_FRAME and seeds gmParams[1]; buildAmvp passes the explicit frame-level preset; the driver's GM block and 4:4:4/4:2:2 proxy decision carry the TRANSLATION model; F1FrameDecision reports gmApplied/gmWmtype/gmWmmat for 4:4:4/4:2:2. RED: l6 compile error C2039 gmWmtype is not a member of GridAmvpInput; l19 gmApplied 0 vs 1, gmWmtype 0 vs 1, mode not 15/13, mvX 30 vs 32, mvY 14 vs 16 (16 assertions, 8 failed). GREEN: focused l6 1 case/6 assertions, l19 P4-12l:*,P4-12m:* 2 cases/23 assertions; full l6 579/579, 1,499,098; l19 62/62, 186,689; l15 312/312, 31,611; CLI 79/79, 958,189; probe_ldp_gm_444.py 16 cases ALL_OK (4:4:4 128x128 85,526 -> 31,632 B, 256x256 364,474 -> 126,357 B, 256x128 163,796 -> 63,289 B, 128x64 27,814 -> 15,860 B; 4:2:2 128x128 55,925 -> 21,355 B, 256x256 236,747 -> 85,296 B, 256x128 106,805 -> 42,810 B, 128x64 18,080 -> 10,741 B; restoration 4:4:4 85,420 -> 31,692 B, 4:2:2 55,958 -> 21,403 B; static, rotated and 192x128 unchanged; all 16 new streams decode with both FFmpeg/libdav1d and libaom-av1 to the encoder recon); probe_ldp_gm.py 14 cases ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK; fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 281.61 s; Debug ASan CTest 25/25 in 1123.53 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Checkpoint 1 frame-level global motion for HBD (10/12-bit) low-delay P on the verified tile grids (P4-12n) (2026-12-31): the HBD low-delay P path now estimates the frame-level TRANSLATION model from the downshifted 8-bit luma of the current source vs the previous source (CORNERS, gm_level 2 controls), presets it into the 8-bit downshifted proxy decision for 4:2:0/mono and 4:4:4/4:2:2, carries it in the HBD frame header (gmWmtype/gmWmmat LAST and the refGm delta chain) and reports gmApplied/gmWmtype/gmWmmat on F1FrameDecision; the HBD re-rank uses the same trace candidates, so NEARESTMV/GLOBALMV agree with the decoder's global-MV default. RED: l19 P4-12n gmApplied 0 vs 1 and gmWmtype 0 vs 1 for all four configurations, mode not 15/13, mvX 30 vs 32, mvY 16/18 vs 16; 1 case, 32 assertions, 16 failed. GREEN: focused l19 P4-12n 1 case/32 assertions; full l19 63/63, 186,721; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_hbd.py 23 cases ALL_OK: 10-bit 4:2:0 128x128 43,720 -> 16,341 B, 256x256 175,897 -> 65,153 B, 256x128 84,264 -> 32,635 B, 128x64 20,082 -> 8,200 B, restoration 43,817 -> 16,394 B; 12-bit 4:2:0 43,907 -> 16,313 B, restoration 43,979 -> 16,382 B; 10-bit mono 28,167 -> 11,079 B; 10-bit 4:4:4 92,719 -> 31,752 B, 256x128 179,171 -> 63,575 B, restoration 92,838 -> 31,843 B; 10-bit 4:2:2 60,030 -> 21,489 B, 256x128 116,428 -> 42,956 B, restoration 60,138 -> 21,556 B; static, rotated and 192x128 unchanged; every new stream decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder recon. probe_ldp_gm.py 14 cases ALL_OK (10-bit 4:2:0 case now changed 18,230 -> 8,195 B); probe_ldp_gm_444.py 16 cases ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK; fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 282.00 s; Debug ASan CTest 25/25 in 1127.85 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Checkpoint 1 TRANSLATION global motion on every low-delay P tile grid (P4-12o) (2026-12-31): with the P4-12m ref-MV stack fill in place the earlier out-of-scope grid mismatches were the same NEARESTMV-vs-global-MV default bug; the gmGridVerified restriction is removed in both lowDelayPEncodeMultiTile (8-bit) and lowDelayPEncodeFrame10 (HBD), so every 64x64 tile grid (1x1 through 6x4, including non-power-of-two 192x128 3x2, 128x256 2x4, 64x128 1x2, 320x192 5x3, 384x256 6x4) carries frame-level TRANSLATION GM for 4:2:0/mono/4:4:4/4:2:2 at 8/10/12-bit; ROTZOOM/AFFINE stay rejected (identity model). Test: new l19 P4-12o 192x128 3x2 translated noise for 8-bit 4:2:0, 10-bit 4:2:0 and 8-bit 4:4:4 (gmApplied 1, gmWmtype 1, mode 15/13, mv 32,16). RED on a0b701a: gmApplied 0 vs 1, gmWmtype 0 vs 1, mode not 15/13 for all three kinds; mvY 18 vs 16 (kind 0) and 14 vs 16 (kinds 1 and 2); 1 case, 24 assertions, 12 failed. GREEN: focused P4-12o,12n,12m,12l,12k,12j 7 cases/99 assertions; full l19 64/64, 186,745; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm.py 14 cases ALL_OK: previously out-of-scope 8-bit 4:2:0 shapes now change and decode: 192x128 10,536 -> 9,792 B, 128x256 14,119 -> 13,091 B, 64x128 3,617 -> 3,376 B, 320x192 26,319 -> 24,284 B, 384x256 42,031 -> 38,924 B; verified-grid values 128x128 7,043 -> 6,524 B, 256x256 28,058 -> 25,886 B, 256x128 14,005 -> 12,916 B, 128x64 3,546 -> 3,286 B, mono 7,025 -> 6,503 B, 4:4:4 25,748 -> 11,035 B, 10-bit 4:2:0 18,230 -> 8,195 B; static and rotated unchanged. probe_ldp_gm_444.py 22 cases ALL_OK (new: 4:4:4 192x128 142,773 -> 47,416 B, 128x256 170,361 -> 63,183 B, 64x128 35,010 -> 15,863 B, restoration 192x128 142,864 -> 47,496 B; 4:2:2 192x128 92,649 -> 32,005 B, 128x256 108,798 -> 42,689 B, 64x128 22,536 -> 10,761 B, restoration 192x128 92,747 -> 32,079 B). probe_ldp_gm_hbd.py 30 cases ALL_OK (new: 10-bit 4:2:0 192x128 67,609 -> 24,440 B, 128x256 80,182 -> 32,536 B, 64x128 16,294 -> 8,204 B, restoration 192x128 67,721 -> 24,522 B; 10-bit 4:4:4 192x128 143,430 -> 47,681 B, 128x256 171,314 -> 63,462 B, restoration 192x128 143,552 -> 47,799 B; 10-bit 4:2:2 192x128 93,052 -> 32,210 B, 128x256 110,408 -> 42,902 B, restoration 192x128 93,203 -> 32,313 B). probe_ldp_gm_rest.py 5 cases ALL_OK (4:2:0 restoration 192x128 10,709 -> 9,963 B); fixed-qp probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 282.00 s; Debug ASan CTest 25/25 in 1131.93 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Checkpoint 1 ROTZOOM global motion on the 8-bit 4:2:0/mono low-delay P path (P4-12p) (2026-12-31): the gm_level 2 CORNERS estimator recovers ROTZOOM on rotated content; P4-12p accepts it on the 8-bit 4:2:0/mono multi-tile path when the warped footprint of every 64x64 tile stays inside the tile's 128-px padded reference window. Each tile decision keeps a TRANSLATION preset at the tile-centre global MV (the decoder's GLOBALMV MV at the block position), every leaf is coded GLOBALMV, and the emission predicts through the warp with the frame model in the tile window's coordinates (encodeFrameInterQ trailing gmBorder: window base refs, block origin/frame dims 128/320, destination-origin override (recon base unchanged)); the header carries the frame-coordinate ROTZOOM model (gmWmtype 2) and spells out the identity reference model for the header delta. AFFINE (not produced), 4:4:4/4:2:2 and HBD stay TRANSLATION-only. Test: new l19 P4-12p 128x128 rotated 4 deg (gmApplied 1, gmWmtype 2, mode 15 GLOBALMV); P4-12k rotated block updated. RED on ae9db9f: gmApplied 0 vs 1, gmWmtype 0 vs 2, mode not 15; 1 case, 7 assertions, 3 failed. GREEN: focused P4-12p..12j 8 cases/107 assertions; full l19 65/65, 186,753; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm.py 22 cases ALL_OK: rotated 128x128 10,202 -> 10,526 B, 192x128 15,306 -> 15,828 B, 128x256 20,453 -> 21,256 B, 256x256 40,748 -> 43,036 B, 128x64 5,104 -> 5,320 B, mono 10,178 -> 10,497 B, textured chroma 18,015 -> 18,657 B, restoration 10,260 -> 9,852 B; rotated static 2,970 B unchanged; translated values unchanged; probe_ldp_gm_444.py 22 cases ALL_OK; probe_ldp_gm_hbd.py 30 cases ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; 16 legacy probes ALL_OK. part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 282.90 s; Debug ASan CTest 25/25 in 1133.66 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: ROTZOOM warp is emitted on the 8-bit 4:2:0/mono multi-tile path only; the tile decisions still cost GLOBALMV translationally at the tile-centre MV and every ROTZOOM leaf is forced to GLOBALMV (no per-tile RD of warp modes); AFFINE is not produced by the gm_level 2 estimator; 4:4:4/4:2:2 and HBD keep identity for nontranslational estimates; rotated streams can be slightly larger than the identity-GM streams (+3.1% to +5.6% measured on the non-restoration probes; the rotated restoration probe is 4.0% smaller) because the warp residual is coded at GLOBALMV.
- Checkpoint 1 ROTZOOM global motion on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P4-12q) (2026-12-31): the 8-bit 4:4:4/4:2:2 leaf now accepts the frame-level ROTZOOM model; the 4:2:0 proxy decision keeps its TRANSLATION preset at the tile-centre global MV and every leaf is emitted GLOBALMV with the window model. The emission predicts through the warp on the real 4:4:4/4:2:2 planes: new pipeline::predictGmWarpWindowQ8 (src/l6_pipeline/gm_warp_window.cpp/.h) drives l17 av1WarpPlane on Y/U/V with the window base pointers, the window model and the real subsampling (4:4:4 borders 128/128, 4:2:2 borders 64/128), bypassing the 4:2:0-only adapter warp arm; the 4:4:4/4:2:2 real-plane re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0 emitted). The large EcFrameContext frame-start snapshot and per-tile working contexts in both low-delay P multi-tile paths moved to the heap after the extra locals tipped the Release 1 MB stack (Debug ASan passed, Release l19 aborted with stack overflow; the heap fix restored both). Test: new l19 P4-12q 128x128 rotated 4 deg for 8-bit 4:4:4 and 4:2:2 (gmApplied 1, gmWmtype 2, mode 15 GLOBALMV). RED on a20d41e: gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15 for both kinds; 1 case, 14 assertions, 6 failed. GREEN: full l19 66/66, 186,767; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_444.py 30 cases ALL_OK: rotated 4:4:4 128x128 31,299 -> 8,007 B, 192x128 46,906 -> 11,973 B, 128x256 62,722 -> 15,915 B, restoration 31,352 -> 8,075 B; 4:2:2 128x128 31,297 -> 8,006 B, 192x128 46,903 -> 11,971 B, 128x256 62,719 -> 15,912 B, restoration 31,350 -> 8,073 B; rotated static unchanged; probe_ldp_gm.py 22 cases ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; probe_ldp_gm_hbd.py 30 cases ALL_OK; 16 legacy probes ALL_OK. part-3 (936) and part-4 (1,392) matrix reruns 0 failures with isolated output dirs. Release CTest 25/25 in 281.73 s; Debug ASan CTest 25/25 in 1128.65 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: ROTZOOM is still 8-bit only (HBD keeps identity for nontranslational estimates); the 4:4:4/4:2:2 ROTZOOM leaf skips the real-plane re-rank (proxy skip/tx normalized to 0/0, always GLOBALMV); AFFINE is not produced.
- Checkpoint 1 HBD ROTZOOM global motion on the 10/12-bit low-delay P leaf (P4-12r) (2026-12-31): the 10/12-bit low-delay P multi-tile path (4:2:0, mono, 4:4:4 and 4:2:2) now accepts the frame-level ROTZOOM model. Acceptance and header-precision quantization mirror the 8-bit path (ldpGmRotzoomFits, translation >> 10, alpha >> 1, signed subexp bounds, gmBorder = kF1Border = 128); the 8-bit downshifted proxy decision keeps a TRANSLATION preset at the tile-centre global MV, the HBD real-plane re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0 emitted), every leaf is forced to GLOBALMV at the tile-centre MV with the window model, and pass-1/restoration pass-2 emission pass gmBorder. The emission runs on the real uint16 planes: new pipeline::predictGmWarpWindowHbd (src/l6_pipeline/gm_warp_window.cpp/.h) drives the new l17 native 16-bit warp highbdWarpPlane16 (src/l17_inter/warped_motion.h/.cpp: same integer arithmetic and ROTZOOM expansion/shear terms as highbdWarpPlane but over plain uint16 reference planes, so 10-bit and 12-bit share one path; named deviation - the reference highbd warp reads the packed 8+2-bit form limited to 10-bit samples). encodeFrameInterZeroMvChromaHbd10Q and encodeFrameInterHbd10Q gained trailing gmBorder (default 0). Release stack finding fixed in the same slice: *out = InterRateTables{} in buildDefaultInterRateTables materialized an ~850 KB stack temporary (measured frame 849,728 B) and the HBD re-rank chain tripped the Release 1 MB stack once the driver frame grew; the table is now zeroed in place with std::memset(out, 0, sizeof(*out)) (frame below 2 KB, emitted bits unchanged). Tests: new l19 P4-12r (10-bit 4:2:0, 12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2 rotated 4 deg, textured chroma) and new l17 P4-12r (highbdWarpPlane16 equals packed highbdWarpPlane on 10-bit planes: translation + two ROTZOOM models, luma and chroma, cropped block; 12 assertions). RED on 9bd58a4: gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15 for all five configs; 1 case, 35 assertions, 15 failed. GREEN: full l17 205/205, 167,885; l19 67/67, 186,802; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_hbd.py 42 cases ALL_OK: rotated 10-bit 4:2:0 50,620 -> 25,169 B, 12-bit 4:2:0 50,611 -> 25,168 B, 10-bit 4:2:0 restoration 50,696 -> 25,258 B, 12-bit 4:2:0 restoration 50,678 -> 25,247 B, mono 10-bit 31,392 -> 8,019 B, 4:4:4 108,461 -> 76,228 B, 4:2:2 70,233 -> 47,531 B, 4:4:4 restoration 108,580 -> 76,355 B, 4:2:2 restoration 70,326 -> 47,635 B, 4:4:4 3x2 162,651 -> 114,140 B, 4:2:2 2x4 140,836 -> 95,000 B, rotated static 4:2:0 15,752 B and 4:4:4 30,209 B unchanged; both decoders match encoder recon; probe_ldp_gm.py 22 cases ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; probe_ldp_gm_444.py 30 cases ALL_OK; 16 legacy probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures in isolated output dirs; Release CTest 25/25 in 282.02 s; Debug ASan CTest 25/25 in 1133.55 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: on HBD ROTZOOM frames the proxy decision stays translational at the tile-centre global MV, the HBD real-plane re-rank is skipped (proxy skip/tx normalized to 0/0, always GLOBALMV); AFFINE is not produced.
- Checkpoint 1 ROTZOOM leaves run the real-plane skip/TX-depth decision (P4-12s) (2026-12-31): the ROTZOOM leaves on the 8-bit 4:4:4/4:2:2 and HBD low-delay P paths no longer emit the proxy's forced skip=0/tx_depth=0. The real-plane candidate re-rank now predicts the single eligible GLOBALMV single-reference candidate through the windowed warp on the real planes (8-bit: new pipeline::predictGmWarpWindowQ8Raw; HBD: pipeline::predictGmWarpWindowHbd) and runs the existing lossy/lossless scoring on that prediction, so the skip option, the no-coefficient arm and luma TX depth 0/1 are decided on the real planes like translation frames. InterRerankInput/InterHbdRerankInput gained gmBorder/gmWmtype/gmWmmat[6]; evaluateCandidate8/evaluateHbdCandidate restrict the gmBorder > 0 path to the GLOBALMV single-reference candidate and keep the adapter path for every other caller. The driver's three ROTZOOM re-rank sites (8-bit 4:4:4/4:2:2 pass-1, HBD 4:4:4/4:2:2, HBD 4:2:0/mono) pass the window model and keep the leaf GLOBALMV at the tile-centre MV with the window model after the winner is copied; restoration pass-2 re-emits tileDecisions with the chosen skip/tx and the same warp. Tests: new l19 P4-12s (five configs at qindex 255 with the qindex-derived 8-bit lambda: gmApplied 1, gmWmtype 2, mode 15, skip 1) and two warp-exact oracle tests (HBD 4:2:0 mono; 8-bit 4:4:4/4:2:2; SSE 0, skip 1, tx_depth 0). RED on 1d1d517: behavioral 40 assertions, 5 failed (skip 0 vs 1 for all five configs; captured before the 8-bit lambda was switched to the qindex-derived value) and oracle compile RED C2039. GREEN: P4-12s 3 cases, 58 assertions; full l19 70/70, 186,860; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_444.py 30 cases ALL_OK: rotated 8-bit 4:4:4 128x128 31,299 -> 28,421 B, 192x128 46,906 -> 42,503 B, 128x256 62,722 -> 56,506 B, restoration 31,352 -> 28,474 B; 8-bit 4:2:2 31,297 -> 28,420 B, 46,903 -> 42,501 B, 62,719 -> 56,503 B, restoration 31,350 -> 28,472 B; rotated static unchanged (the forced P4-12q output was 8,007 B because the skipped re-rank suppressed TX-depth/skip options); probe_ldp_gm_hbd.py 42 cases ALL_OK: rotated 10-bit 4:2:0 50,620 -> 45,662 B, 12-bit 4:2:0 50,611 -> 45,658 B, 10-bit 4:2:0 restoration 50,696 -> 45,732 B, 12-bit 4:2:0 restoration 50,678 -> 45,711 B, mono 10-bit 31,392 -> 28,514 B, 4:4:4 108,461 -> 96,726 B, 4:2:2 70,233 -> 68,030 B, 4:4:4 restoration 108,580 -> 96,830 B, 4:2:2 restoration 70,326 -> 68,112 B, 4:4:4 3x2 162,651 -> 144,804 B, 4:2:2 2x4 140,836 -> 135,741 B, rotated static unchanged; both decoders match encoder recon; probe_ldp_gm.py 22 cases ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; 16 legacy probes ALL_OK; part-3 (936) and part-4 (1,392) matrix reruns 0 failures in isolated output dirs; Release CTest 25/25 in 283.17 s; Debug ASan CTest 25/25 in 1117.64 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: ROTZOOM remains 8-bit 4:2:0/mono/4:4:4/4:2:2 and HBD 4:2:0/mono/4:4:4/4:2:2 low-delay P multi-tile only; the proxy decision stays translational at the tile-centre MV, the ROTZOOM re-rank scores only the GLOBALMV candidate, and AFFINE is not produced.
- Checkpoint 1 public C ABI contract and CLI diagnostics refresh (P4-12t) (2026-12-31): documentation/diagnostic slice, no stream or decision change. The `av1_gpu_enc.h` top contract block, `Av1GpuCfg` field comments (width/height, bitrate, crf, qp, chroma, bit_depth, deblock, cdef, restoration) and the create/send_frame/recon docs now match the shipped 2026-12-31 surface: 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframes and low-delay P; generic keyframe grid DC_PRED/UV_DC_PRED leaves (named limitation; pinned 64x64 8-bit 4:2:0 qp != 0 walk keeps the searched intra decision); 8-bit 4:2:0/mono full-RD leaf, 10/12-bit 4:2:0/mono proxy + HBD re-rank, 8/10/12-bit 4:4:4/4:2:2 searched P leaf with real-plane re-rank and skip/TX-depth decisions; TRANSLATION + ROTZOOM GM (AFFINE not produced); deblock/CDEF/restoration on all formats; one-pass CBR on 8/10/12-bit single-frame, all-intra multi-frame and low-delay P (stateful low-delay P session); crf/preset reserved, two-pass/one-pass VBR not wired. The CLI maintainer header, usage text (--qp/--lossless/--recon) and --version banner were refreshed; the y4m unsupported-bit-depth diagnostic now reports "8/10/12-bit 420/422/444/mono only; 9/14/16-bit rejected" instead of the stale P4-10a 4:2:0 subset; stale internal contract comments in av1_gpu_enc.cpp corrected; README updated to 12-bit and low-delay-P filters. TDD: new CLI assertions in `P4-8: y4m frame reader` RED on 706035e (2 failed: message lacked the shipped set and contained P4-10a) and GREEN after the message fix; full CLI 79/79 cases, 958,191 assertions (was 958,189); full Release CTest 25/25 in 259.21 s; full Debug ASan CTest 25/25 in 1094.30 s; GATE unchanged; FATE PASS 32 / FAIL 0 (probes/matrices not re-run: no encoder path changed).

- Checkpoint 1 switchable interpolation filter search on the 8-bit 4:2:0/mono low-delay P leaf (P4-12u) (2026-12-31): the landed P2-15 IFS machinery (IFS_MDS0; the reference ENC_MR arm sets the switchable header) is now wired into the production 8-bit 4:2:0/mono low-delay P multi-tile leaf. When frame-level global motion is off (gmBorder == 0) the P-frame header signals interpolation_filter = SWITCHABLE (4) and each searched 64x64 inter leaf writes the per-block switchable filter symbol for the decided pack (the reference ENC_MR arm sets the same switchable header). ROTZOOM frames (gmBorder > 0), 4:4:4/4:2:2, 10/12-bit and the pinned legacy 64x64 plain path are unchanged (EIGHTTAP_REGULAR header, IFS off, no filter symbol). TDD: new l19 test `P4-12u: 8-bit low-delay P 4:2:0 selects switchable interpolation filters` (128x128 4:2:0, 3 frames, 8x8 smooth bilinear blobs translated half a luma pixel per frame, qp 100): reporting-only step RED (3 of 8 assertions failed: d[1].ifs 0 vs 1, d[2].ifs 0 vs 1, d[1].interpFilters 0 vs 65537), GREEN after wiring driver/header/emission (1 case, 8 assertions). Full l19 71/71 cases, 186,868 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191. Decoder validation: 9 synthetic IFS-enabled 8-bit 4:2:0 streams (128x128, 4 frames, qp 100, smooth blobs and sinusoids) all rc=0 with FFmpeg/libdav1d raw and libaom-av1 raw equal to --recon. Probes: probe_ldp_gm.py 22 ALL_OK, probe_ldp_gm_rest.py 5 ALL_OK, probe_ldp_gm_444.py 30 ALL_OK, probe_ldp_gm_hbd.py 42 ALL_OK, 16 legacy probes ALL_OK; static 8-bit 4:2:0 streams now legitimately change bytes (same size) and their expectation flag moved False->True. Proof-matrix part 3 and part 4 re-run: 0 failures; full Release CTest 25/25 in 273.11 s; full Debug ASan CTest 25/25 in 1110.37 s; GATE unchanged; FATE PASS 32 / FAIL 0.

- Checkpoint 1 switchable interpolation filter search on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P4-12v) (2026-12-31): the P4-12u IFS wiring is extended to the real 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit multi-tile P header now signals interpolation_filter = SWITCHABLE (4) whenever frame-level GM is off (gmBorder == 0) for every format on that path; the 4:4:4/4:2:2 proxy decision enables IFS on the real 64x64 luma and the 4:2:0 chroma proxy, the real-plane re-rank scores each candidate with its decided pack through the real-format prediction adapter, and encodeFrameInterZeroMvChromaQ writes the per-leaf switchable filter symbol on both pass-1 and restoration pass-2. ROTZOOM frames (gmBorder > 0), 10/12-bit and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR. TDD: new l19 test `P4-12v: 8-bit low-delay P 4:4:4/4:2:2 selects switchable interpolation filters` (128x128 4:4:4 and 4:2:2, 3 frames, smooth blobs, chroma flat 128, qp 100; keyframe ifs 0, both P frames ifs 1, frame 1 pack 0x10001 = EIGHTTAP_SMOOTH both directions): RED 16 assertions, 10 passed / 6 failed (both formats: d[1].ifs 0 vs 1, d[2].ifs 0 vs 1, d[1].interpFilters 0 vs 65537); GREEN 16/16. Existing P4-12m expectation updated: with IFS on, 4:2:2 picks NEWMV (30,16) with pack 0x10001 in the real-plane re-rank instead of the global-MV candidate; the frame-level GM model is still applied (gmApplied 1, gmWmtype 1); 4:4:4 keeps NEARESTMV (32,16) pack 0. Full l19 72/72 cases, 186,888 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191. Decoder validation: 6 synthetic 4:4:4/4:2:2 IFS streams (128x128, 4 frames, qp 100, blobs and sinusoids, with and without restoration) all rc=0 with FFmpeg/libdav1d raw and libaom-av1 raw equal to --recon. Probes: probe_ldp_gm_444.py 30 ALL_OK (static 4:4:4/4:2:2 streams now legitimately change bytes at unchanged size: 30,245 / 20,506 / 10,787 / 10,784 B; expectation flags False->True), probe_ldp_gm.py 22 ALL_OK, probe_ldp_gm_rest.py 5 ALL_OK, probe_ldp_gm_hbd.py 42 ALL_OK, 16 legacy probes ALL_OK. Proof-matrix part 3 and part 4 re-run: 0 failures; full Release CTest 25/25 in 270.04 s; full Debug ASan CTest 25/25 in 1112.05 s; GATE unchanged; FATE PASS 32 / FAIL 0.

- Checkpoint 1 switchable interpolation filter search on the HBD (10/12-bit) low-delay P leaf (P4-12w) (2026-12-31): the P4-12u/P4-12v IFS wiring is extended to the 10/12-bit low-delay P multi-tile leaf for 4:2:0/mono and 4:4:4/4:2:2. Both HBD proxy decisions (8-bit downshifted 4:2:0/mono; real luma + 4:2:0 chroma proxy for 4:4:4/4:2:2) enable IFS when gmBorder == 0; the HBD re-rank already predicts each candidate with its decided pack through the 16-bit adapter and scores it on the real HBD planes; the HBD frame header signals interpolation_filter = SWITCHABLE (4) when gmBorder == 0; and the HBD 4:2:0/mono and 4:4:4/4:2:2 leaf writers (pass-1 and restoration pass-2) emit the per-leaf filter symbol via writeMbInterpFilter. ROTZOOM frames (gmBorder > 0) and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR. TDD: new l19 test `P4-12w: HBD low-delay P 10/12-bit selects switchable interpolation filters` over 5 configs (10/12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2): RED 40 assertions, 25 passed / 15 failed (every config: d[1].ifs 0 vs 1, d[2].ifs 0 vs 1, d[1].interpFilters 0 vs 65537); after wiring, per-format content was chosen so the reported tile-0 pack is a non-regular filter for both groups (4:2:0/mono sine -> 0x20002 MULTITAP_SHARP; 4:4:4/4:2:2 smooth blobs -> 0x10001 EIGHTTAP_SMOOTH; P frame 2 packs remain legal/direction-equal) and all 50 assertions pass. Full l19 73/73 cases, 186,938 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191. Decoder validation: 9 synthetic HBD IFS streams (10/12-bit 4:2:0/mono/4:4:4/4:2:2 at 128x128, 4 frames, qp 100, sine/blob content, two with restoration pass-2) all rc=0 with FFmpeg/libdav1d raw and libaom-av1 raw equal to --recon. Probes: probe_ldp_gm_hbd.py 42 ALL_OK (7 static HBD streams now legitimately change at unchanged/1-byte-larger size; expectation flags False->True), probe_ldp_gm.py 22 ALL_OK, probe_ldp_gm_rest.py 5 ALL_OK, probe_ldp_gm_444.py 30 ALL_OK, 16 legacy probes ALL_OK. Proof-matrix part 3 and part 4 re-run: 0 failures; full Release CTest 25/25 in 268.94 s; full Debug ASan CTest 25/25 in 1113.57 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 multi-type transform search (TXT) on the 8-bit 4:2:0/mono low-delay P leaf (P3-6d) (2026-12-31): the P3-6b DCT-only TXT fold is replaced by the full `tx_type_search` port and enabled on the production 8-bit 4:2:0/mono low-delay P multi-tile leaf (pass-1 decision and restoration pass-2 re-decision). Under the ENC_MR `reduced_tx_set = 1` inter set the TX_32X32 TUs (depth 1; 64x64 blocks are capped at inter TX-depth class 1) evaluate DCT_DCT and IDTX per TU under the TXT rate-cost threshold (`txtRateCostTh = 250`: the tx-type symbol RDCOST x 1000 must not exceed 250x the DCT_DCT cost), the 15% inter SATD early exit and the coefficient/distortion early-exit thresholds; the TX_64X64 depth-0 arm stays DCT_DCT. `InterDecisionInput::enableTxt` gates the search per call, so keyframes/intra, the pinned legacy 64x64 path, the 4:4:4/4:2:2 and HBD leaves and every other caller stay byte-identical. For inter blocks the chroma transform type follows the luma TU0 type (`av1_get_tx_type`; carried as `blk.tx_type_uv`) and the carried emission and recon chains use it. TDD: 3 new l6 tests (IDTX RD selection, SATD early exit, rate-cost threshold; RED 3 cases failing, GREEN 3 cases / 29 assertions) and 3 new l19 tests (IDTX selection, DCT SATD control, restoration pass-2 carry; RED pass2TxTypeY/pass2TxTypeUv 0 vs 9 -> GREEN 3 cases / 35 assertions; the enableTxt=0 mutation fails the IDTX test on txTypeY/txTypeUv/fullDist/totalRate/chosenCost while the DCT control passes). Decode probe `probe_p3_6d.py` 12/12 cases (IDTX streams 113 -> 74 B with frame-1 luma SSE 21,919 -> 976 = 15,616/16; restoration+IDTX 125 -> 88 B; 4:4:4/flat/step-3 controls unchanged; both FFmpeg/libdav1d and libaom-av1 equal recon). 16 legacy probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 262.15 s; full Debug ASan CTest 25/25 in 1115.09 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 multi-type transform search (TXT) on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P3-6e) (2026-12-31): the P3-6d TXT search is extended to the real 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf. The proxy decision keeps its DCT-only fold; the real-plane re-rank (`chooseInterCandidate`/`evaluateLossy8`) now evaluates DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls - the tx-type symbol rate-cost threshold (250: the IDTX symbol RDCOST x 1000 must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit, no non-DCT type with eob 0 and a strict RDCOST comparison with the IDTX symbol rate in the non-skip rate - and the emitter `encodeFrameInterZeroMvChromaQ` transforms/quantizes/writes/inverse-transforms each luma TU with the chosen type. Inter chroma follows the luma transform type at the chroma TU's origin (`av1_get_tx_type`): 4:4:4 chroma TUs map 1:1 to luma TU0..TU3; the 4:2:2 chroma TU at (0,32) maps to luma TU2. `InterRerankInput::txtSearch` gates the search, `InterRerankResult::candTxType` carries the per-TU types into `blk.tx_type[0..3]`/`blk.tx_type_uv`, and the same leaf path (restoration pass-2 reuses the pass-1 decided block) emits them; TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path, the HBD leaves and the proxy decision stay DCT_DCT and byte-identical. TDD: 3 new l19 tests (corner-TU0 IDTX on 4:4:4 and 4:2:2; chroma-follows-luma mixed-TU mapping on both formats; DCT control on a smooth localized ramp): RED compile (`txTypeYTu`/`txTypeUvTu` missing) then behavioral RED 3 cases, 88 assertions, 64 passed / 24 failed (skip 1 vs 0, txDepth 0 vs 1, txTypeY 0 vs 9, txTypeUv 0 vs 9 and per-TU 0 vs 9); GREEN 3 cases / 88 assertions; full l19 79/79 cases, 187,061 assertions (was 76/76, 186,973). Mutation `rrIn.txtSearch = 0` fails both IDTX tests (3 cases, 1 passed / 2 failed, 68/88 assertions: skip 1 vs 0, txDepth 0 vs 1, txType 0 vs 9) while the DCT control passes. Decode probe `probe_p3_6e.py` 14/14 cases (old = P3-6d CLI, new = P3-6e CLI): 4:4:4/4:2:2 corner-TU0 IDTX 57 -> 74 B with frame-1 luma SSE 230,400 -> 556; mixed-TU bottom-right 4:4:4 and left-middle 4:2:2 57 -> 106 B / SSE 556; stride-3 57 -> 89 B / SSE 556; ramp/flat/noise controls unchanged; restoration+deblock+CDEF cases 66 -> 87 B (SSE 244) and 66 -> 126 B (SSE 217); FFmpeg/libdav1d and libaom-av1 equal recon in every case. Chroma-mapping mutation (emitter uses luma TU0 for every chroma TU) fails exactly the three mixed-TU streams (`mix444_tu3_128`, `mix422_tu2_128`, `mix422_full_128`, new_ok=False with both decoders == each other != recon) and passes the other 11. 16 legacy probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 261.09 s; full Debug ASan CTest 25/25 in 1134.13 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 multi-type transform search (TXT) on the HBD (10/12-bit) 4:2:0/mono low-delay P leaf (P3-6f) (2026-12-31): the P3-6e TXT search is extended to the HBD 4:2:0/mono low-delay P multi-tile leaf. The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`chooseInterHbdCandidate` / `evaluateHbdLossy`) now evaluates DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls - the tx-type symbol rate-cost threshold (250), the 15% inter SATD early exit, no non-DCT type with eob 0 and a strict RDCOST comparison with the IDTX symbol rate in the non-skip rate, using the HBD forward transform (`highbdFwdTxfmHb`), `quantizeFpHb`, `invTxfm2dAddHb32x32` and the HBD re-rank's raw reconstruction SSE with `fullLambdaHbd` - and `encodeHbd10InterLeaf` transforms/quantizes/writes/inverse-transforms each luma TU with the chosen type. The single 4:2:0 chroma TU at (0,0) follows luma TU0 (`av1_get_tx_type`); mono has no chroma. `InterHbdRerankInput::txtSearch` gates the search (only the 4:2:0/mono leaf sets it), `InterHbdRerankResult::candHbdTxType` carries the per-TU types into `blk.tx_type[0..3]` and `blk.tx_type_uv`, and restoration pass-2 (which reuses the pass-1 decided block) emits the same types the restoration drive filtered. TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path, the HBD 4:4:4/4:2:2 leaves (both re-rank and `encodeFrameInterZeroMvChromaHbd10Q`) and the proxy decision stay DCT_DCT and byte-identical. TDD: 2 new l19 tests (10/12-bit 4:2:0 and 10-bit mono corner-TU0 IDTX; 10-bit smooth-ramp DCT control): RED 2 cases, 72 assertions, 62 passed / 10 failed (txTypeY 0 vs 9, txTypeYTu[0] 0 vs 9; non-mono txTypeUv 0 vs 9, txTypeUvTu[0] 0 vs 9); GREEN 2 cases / 72 assertions; full l19 81/81 cases, 187,133 assertions (was 79/79, 187,061). Mutation `hrIn.txtSearch = 0` fails the corner test (2 cases, 1 passed / 1 failed, 62/72 assertions) while the ramp control passes. Decode probe `probe_p3_6f.py` 15/15 cases (old = P3-6e CLI, new = P3-6f CLI): 10-bit 4:2:0 corner 161 -> 75 B (frame-1 luma SSE 134,433 -> 4,201), 12-bit 4:2:0 corner 161 -> 75 B (SSE 2,146,145 -> 57,516), 10-bit mono 160 -> 74 B (SSE 4,201); 4:2:0 with chroma TU0 residual 58 -> 107 B; stride-3 58 -> 90 B (4:2:0) / 57 -> 89 B (mono); ramp/flat/noise and the HBD 4:4:4/4:2:2 controls unchanged; restoration+deblock+CDEF 67 -> 127 B (4:2:0 luma+chroma, SSE 2,253), 167 -> 80 B (mono, SSE 2,253), 174 -> 88 B (12-bit, SSE 29,113); FFmpeg/libdav1d and libaom-av1 equal recon in every case. HBD chroma emission mutation (always DCT_DCT) fails exactly `corner_lc_C420p10` (58 -> 278 B) and `corner_lc_full_C420p10` (67 -> 296 B) with the other 13 passing. 16 legacy probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 277.50 s; full Debug ASan CTest 25/25 in 1158.30 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 multi-type transform search (TXT) on the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P leaf (P3-6g) (2026-12-31): the P3-6f HBD TXT search is extended to the HBD 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`chooseInterHbdCandidate` / `evaluateHbdLossy`) now evaluates DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the same ENC_MR level-3 TXT controls - the tx-type symbol rate-cost threshold (250), the 15% inter SATD early exit, no non-DCT type with eob 0 and a strict RDCOST comparison with the IDTX symbol rate in the non-skip rate, using the HBD forward transform (`highbdFwdTxfmHb`), `quantizeFpHb`, `invTxfm2dAddHb32x32` and the HBD re-rank's raw reconstruction SSE with `fullLambdaHbd` - and `encodeFrameInterZeroMvChromaHbd10Q` transforms/quantizes/writes/inverse-transforms each depth-1 luma TU with `searchedDecision->tx_type[ti]`. Inter chroma follows the luma transform type at the chroma TU's origin (`av1_get_tx_type`): 4:4:4 chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to luma TU0..TU3; 4:2:2 chroma TU0 (0,0) maps to luma TU0 and chroma TU1 (0,32) maps to luma TU2 at (0,32). `hrIn.txtSearch = 1` is set on the HBD 4:4:4/4:2:2 real-plane re-rank; `InterHbdRerankResult::candHbdTxType` is carried into `blk.tx_type[0..3]`/`blk.tx_type_uv` and the tile-0 report gains `txTypeY`/`txTypeUv` plus `txTypeYTu[4]`/`txTypeUvTu[4]` (4:4:4 per-TU 1:1; 4:2:2 UvTu[0]=luma TU0, UvTu[1]=luma TU2). Restoration pass-2 (which reuses the pass-1 decided block) emits the same types the restoration drive filtered. TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path, the proxy decision and the HBD 4:2:0/mono leaf (unchanged) stay as before. TDD: 3 new l19 tests (10/12-bit 4:4:4 and 10-bit 4:2:2 corner-TU0 IDTX; 4:4:4/4:2:2 chroma-follows-luma mapping; smooth-ramp DCT control): RED 3 cases / 111 assertions, 87 passed / 24 failed; GREEN 3 cases / 111 assertions; full l19 84/84 cases, 187,244 assertions (was 81/81, 187,133). Mutation `hrIn.txtSearch = 0` fails the corner and mapping tests (3 cases, 1 passed / 2 failed, 87/111) while the ramp control passes. Decode probe `probe_p3_6g.py` 20/20 cases (old = P3-6f CLI, new = P3-6g CLI): 10-bit 4:4:4 corner 57 -> 74 B (frame-1 luma SSE 3,686,400 -> 4,201), 12-bit 4:4:4 corner 161 -> 75 B (SSE 2,146,145 -> 57,516), 10-bit 4:2:2 corner 58 -> 75 B (SSE 4,201), 12-bit 4:2:2 corner 161 -> 75 B (SSE 57,516); 4:4:4/4:2:2 luma+chroma TU0 residual 57 -> 107 B / 58 -> 108 B; chroma mapping 57 -> 106 B / 58 -> 107 B; stride-3 57 -> 89 B / 58 -> 90 B; ramp/flat/noise controls unchanged; restoration+deblock+CDEF 66 -> 127 B (SSE 1,768 / 2,253) and 67 -> 128 B (SSE 1,812); 4:2:0/mono controls byte-identical to P3-6f; FFmpeg/libdav1d and libaom-av1 equal recon in every case. HBD 4:4:4/4:2:2 chroma emission mutation (always DCT_DCT) fails exactly the 7 chroma-residual cases with the other 13 passing. 16 legacy probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 264.14 s; full Debug ASan CTest 25/25 in 1123.98 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 intra multi-type transform search (TXT) on the 8-bit keyframe 16x16/8x8 lossy luma leaves (P3-7a) (2026-12-31): the keyframe grid emitters `encodeKeyframeGridLeaf16` (TX_16X16) and `encodeKeyframeGridLeaf8` (TX_8X8) now run the reference intra `tx_type_search` on luma instead of fixed DCT_DCT. Allintra ENC_MR selects `txt_level = 2` (enc_mode_config.c:10058-10069; ENC_MR = -1 <= ENC_M3): TXT enabled, all intra groups MAX_TX_TYPE_GROUP, `satd_early_exit_th_intra = 20`, `satd_th_q_weight = 1` (the qp-based threshold scaling is off at ENC_MR, enc_handle.c:3768-3781, so the intra SATD early exit is the fixed 20%) and `txt_rate_cost_th = 250`. Under `reduced_tx_set = 1` and `is_inter = 0` the intra DTT4_IDTX set is `{DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX}`, walked in the reference group order DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX. MD stage 3 has spatial SSE enabled for all-intra (`spatial_sse_full_loop_level = 3`, enc_mode_config.c:10108), so the reference takes the reconstruction-SSE arm: distortion is the TU reconstruction SSE `<< 4`, the rate is `txbEstimateCoeffBits` over the frame-start default keyframe rate tables (`buildDefaultInterRateTables`; `mds_fast_coeff_est_level = 1`, subres step 0), the pre-transform gate uses the separate `transformTypeRateEstimation` tx-type estimate (`RDCOST(lambda, rate, 0) * 1000` must not exceed 250x the DCT_DCT TU cost), a non-DCT type with eob 0 is rejected, the early distortion prune and strict RDCOST apply, and the keyframe full lambda is `rdliteLambda` (the reference 8-bit KEY_FRAME RD multiplier: 29,748 at qindex 100). The reference's tx-type table is used as-is: for TX_8X8 under reduced_tx_set = 1 the DTT4_IDTX row is not populated (`use_intra_ext_tx_for_txsize[2][TX_8X8] = 0`, md_rate_estimation.h:145-149), so its tx-type estimate is 0 exactly as in the reference. The chosen type drives `writeBlockCoeffs` (per-luma-TU tx-type symbol), the inverse transform and the reconstruction for both leaves; the keyframe chroma stays DCT_DCT (UV_DC_PRED derives DCT_DCT). `KeyframeGridCtx` gains the `txtTables`/`txtLambda` state and `initKeyframeTxt` runs in both `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ`. TX depth 0 (64x64 leaves), lossless qindex 0, keyframe chroma, the HBD keyframe leaves, the low-delay P leaves and the legacy 64x64 path stay as before. TDD: 4 new l6 tests (128x96 4:2:0 leaf16 corner-impulse IDTX and smooth-cosine DCT control; 72x72 mono leaf8 corner-impulse IDTX and smooth-cosine DCT control): RED 4 cases / 880 assertions, 2 passed / 2 failed, 878 passed / 2 failed assertions (the two corner-impulse tests: `types[2]` 0 vs 9 at leaf16 and `types[1]` 0 vs 9 at leaf8; both smooth controls passed); GREEN 4 cases / 880 assertions; full l6 586/586 cases, 1,500,371 assertions (was 582/582, 1,499,137). Mutation forcing only DCT_DCT candidates fails exactly the two corner-impulse tests (4 cases, 2 passed / 2 failed, 878/880; types 0 vs 9 at leaf16 index 2 and leaf8 index 1) while both smooth controls pass. Decode probe `probe_p3_7a.py` 19/19 cases (old = P3-6g CLI, new = P3-7a CLI; FFmpeg/libdav1d raw == libaom-av1 raw == `--recon` in every case): 128x96 leaf16 corner impulse C420 102 -> 74 B (frame-1 luma SSE 4,071 -> 16), C444 101 -> 72 B, C422 100 -> 72 B, Cmono 95 -> 66 B; 72x72 leaf8 corner impulse C420 91 -> 76 B (SSE 1,116 -> 16), C444 89 -> 74 B, C422 89 -> 74 B, Cmono 83 -> 69 B; multi-tile 128x96 C420 2x1 114 -> 86 B and C444 2x1 113 -> 85 B; full deblock+CDEF+restoration 114 -> 87 B (SSE 2,175 -> 7); all-intra 2-frame 102 -> 74 B. Controls byte-identical to P3-6g: leaf16/leaf8 smooth cosine 77/77 and 78/78 B, 128x128 64x64-leaf impulse C420/C444/C422/Cmono 50/48/48/48 B, HBD 128x96 C420p10 102 B. Named artifact re-baseline (both regenerated from the committed CLI grid fixture; the P3-6g CLI reproduces the old committed artifacts byte-for-byte): `structural_keyframe_176x144.obu` 7,315 -> 7,309 B and `keyframe_176x144_recon.raw` sha 7B8A7EAD... -> C359C202...; `structural_keyframe_1280x720.obu` 241,216 -> 241,198 B and `keyframe_1280x720_recon.raw` sha 456EBF84... -> 3E28B1A0...; conformance matrix PASS 72 / FAIL 0 / SKIP 0 with `docs/conformance_matrix_2026-12-18.md` refreshed by `tools/conformance_matrix.ps1`. 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 279.32 s; full Debug ASan CTest 25/25 in 1156.79 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 intra multi-type transform search (TXT) on the HBD (10/12-bit) keyframe 16x16/8x8 luma leaves (P3-7b) (2026-12-31): the P3-7a intra TXT search is extended to the HBD keyframe grid walk. `encodeFrameKeyframeGridHbd10Q` builds the frame-start default keyframe rate tables and the HBD keyframe full lambda once, and its `leaf16` (TX_16X16) and `leaf8` (TX_8X8) lossy luma paths now call `chooseIntraLumaTxtHb<16/8>` instead of fixed DCT_DCT. The reference controls are the same as P3-7a (allintra ENC_MR `txt_level = 2`: TXT enabled, all intra groups, `satd_early_exit_th_intra = 20`, `satd_th_q_weight = 1` with qp scaling off at ENC_MR, `txt_rate_cost_th = 250`; the DTT4_IDTX set `{DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX}` in reference group order; rate gate 250 against `dct_dct_cost`; non-DCT eob 0 rejected; early distortion prune; strict RDCOST), but on the high-bit-depth chain: `highbdFwdTxfmHb` with the chosen tx type, `quantizeFpHb`, `invTxfm2dAddHb` for the HBD reconstruction SSE `<< 4`, `txbEstimateCoeffBits` over the same frame-start default keyframe tables, and the HBD full lambda `full_lambda_md[1]` (the 10-bit KEY_FRAME RD multiplier times 16, via `keyframeHbdLambda`; the 8-bit keyframe lambda is not used for HBD). The reference TX_8X8 reduced DTT4_IDTX rate row is still 0, as in P3-7a. The chosen type drives the luma `writeBlockCoeffs` tx-type symbol, the inverse HBD transform and the reconstruction; keyframe chroma, 64x64 leaves (TX_64X64 DCTONLY; now including HBD 64x64 leaves), lossless q0, the 8-bit keyframe leaves, the low-delay P leaves and the legacy 64x64 path are unchanged. TDD: 4 new l6 tests in `test_p4_10_hbd.cpp` (16x16 4:2:0 corner-impulse IDTX and smooth-cosine DCT control; 8x8 mono corner-impulse IDTX and smooth-cosine DCT control), with a compact partition/luma-tx-type/chroma stream read-back and CDF-equality check: RED 4 cases / 66 assertions, 2 passed / 2 failed, 64 passed / 2 failed assertions (the two corner-impulse tests fail on tx type 0 vs 9; both smooth controls pass); GREEN 4 cases / 66 assertions; full l6 590/590 cases, 1,500,437 assertions (was 586/586, 1,500,371). Mutation forcing the HBD candidate list to DCT_DCT only fails exactly the two corner-impulse tests (4 cases, 2 passed / 2 failed, 64/66; types 0 vs 9 on both) while both smooth controls pass. Decode probe `probe_p3_7b.py` 26/26 cases (old = P3-7a CLI, new = P3-7b CLI; FFmpeg/libdav1d raw == libaom-av1 raw == `--recon` in every case): 128x96 leaf16 corner impulse C420p10 102 -> 74 B (frame-1 luma SSE 66,293 -> 361), C420p12 102 -> 74 B (SSE 1,011,742 -> 6,889), C444p10 101 -> 72 B, C444p12 103 -> 74 B, C422p10 102 -> 74 B, C422p12 102 -> 74 B, Cmono10 95 -> 66 B, Cmono12 95 -> 66 B; 72x72 leaf8 corner impulse C420p10 92 -> 76 B (SSE 19,275 -> 361), C420p12 92 -> 76 B (SSE 296,102 -> 7,056), C444p10 90 -> 74 B, C444p12 92 -> 76 B, C422p10 92 -> 76 B, C422p12 92 -> 76 B, Cmono10 84 -> 69 B, Cmono12 84 -> 69 B; 2x1 tiles C420p10 114 -> 86 B (SSE 64,245 -> 361), C444p12 115 -> 87 B (SSE 1,006,622 -> 6,889); full deblock+CDEF+restoration C420p10 116 -> 87 B (SSE 35,440 -> 105), C444p12 116 -> 88 B (SSE 531,927 -> 1,185). Controls byte-identical to P3-7a: HBD leaf16/leaf8 smooth cosine 77/77 and 78/78 B, 128x128 C420p10/C444p10/C422p12 50/48/50 B, 8-bit 128x96 C420 74 B. No committed artifact changed; conformance matrix PASS 72 / FAIL 0 / SKIP 0; 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 286.19 s; full Debug ASan CTest 25/25 in 1160.61 s; GATE unchanged; FATE PASS 32 / FAIL 0.


- Checkpoint 1 intra luma mode search on the 8-bit keyframe 8x8 lossy leaves (P3-8a) (2026-12-31): the P3-7a/P3-7b keyframe grid walk fixed luma mode DC_PRED on every leaf; the 8-bit 8x8 lossy leaf (`encodeKeyframeGridLeaf8`) now searches the 13 intra luma modes (DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED, D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED) and, for the directional modes (V_PRED..D67_PRED, 7 deltas -3..+3 at BLOCK_8X8), the angle delta. Each candidate builds the predictor from the reconstructed neighbours and their decided modes (`intra::NeighborContext` above/left modes), runs the P3-7a TXT search on the luma TU (with `lumaMode = candidate`, so the tx-type rate row and symbol CDF use the candidate luma mode), and is scored with the reference-shaped luma RD cost `RDCOST(keyframe lambda, mode symbol + angle-delta symbol + filter-intra flag estimate (DC only) + coefficient/tx-type bits, reconstruction SSE << 4)`. Mode costs come from the frame-start default keyframe rate tables (`me.yModeFacBits[topCtx][leftCtx][mode]`, `me.angleDeltaFacBits[mode - V_PRED][delta + 3]`); the filter-intra flag 0 cost is computed from the default `filter_intra_cdfs[BLOCK_8X8]`. Ties keep the first candidate in mode/delta order (strict `<`). The chosen mode and angle drive `writeKfLumaMode` (mode symbol and, for directional modes, the angle-delta symbol), the predictor and reconstruction, the luma `writeBlockCoeffs` `intra_dir` (tx-type CDF row), the UV mode CDF row (`writeUvMode(..., luma_mode, UV_DC_PRED)`), the filter-intra flag (only allowed for DC_PRED) and the neighbour mode context for later leaves. `KeyframeGridCtx` gains per-mi `modeAbove`/`modeLeft` arrays (reset per tile; leaf64/leaf16 keep DC_PRED and record DC, reading the actual neighbour modes for their predictor context and `getKfYModeCtx`). Only geometries with 8x8 leaves (dimension residues 8 or 24 mod 64, e.g. 72x72, 88x72) change; no committed artifact has 8x8 leaves; leaf16/leaf64 keyframes, HBD keyframes (HBD mode search not wired yet), keyframe chroma and the legacy 64x64 path keep DC_PRED. TDD: 2 new l6 tests in `test_p4_3_keyframe_grid.cpp` (`P3-8a: ... selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 72x72 mono, the 64x64/8x8 neighbour contrast makes PAETH/DC deliberately wrong while V_PRED/H_PRED copy the true edge), with the read-back oracle extended to decode the mode and angle symbol, maintain above/left mode contexts, pass the decoded luma mode into `readUvMode`/`readBlockCoeffs` and read the filter-intra flag only when the decoded mode allows it: RED 2 cases, 244 assertions, 240 passed / 4 failed - modes 0 vs V_PRED (1) and angle 0 vs 3, modes 0 vs H_PRED (2) and angle 0 vs 3; the leaf 0 DC checks pass; GREEN 2 cases / 212 assertions; full l6 592/592 cases, 1,500,318 assertions (was 590/590, 1,500,437; +2 cases; the read-back skips the filter-intra flag on non-DC 8x8 leaves and the P3-7a 72x72 patterns now take the searched mode). Mutation restricting the 8x8 mode loop to DC_PRED: 2 cases, 0 passed / 2 failed, 244 assertions, 240 passed / 4 failed (modes 0 vs V_PRED/H_PRED, angles 0 vs 3). Decode probe `probe_p3_8a.py` 12/12 cases (old = P3-7b CLI, new = P3-8a CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): 72x72 V/H patterns Cmono 98 -> 83 B, C420 106 -> 92 B, C444/C422 104 -> 90 B, reconstruction unchanged (SSE 0 both); 72x72 C420 cosine control changes mode with the same size/recon (78 B, SSE 32); controls byte-identical to P3-7b: 128x96 leaf16 C420 74 B / C444 72 B, 128x128 C420 50 B / C444 48 B, HBD 72x72 leaf8 C420p10 76 B (SSE 361). No committed artifact changed; conformance matrix PASS 72 / FAIL 0 / SKIP 0; 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run: 0 failures; full Release CTest 25/25 in 278.01 s; full Debug ASan CTest 25/25 in 1180.65 s; GATE unchanged; FATE PASS 32 / FAIL 0.

- Checkpoint 1 intra luma mode search on the 8-bit keyframe 16x16 lossy leaves (P3-8b) (2026-12-31): the P3-8a 8x8 mode search is generalized (`chooseIntraLumaMode<B>`, `IntraModeChoice<B>`) and `encodeKeyframeGridLeaf16` now searches the same 13 intra luma modes and 7 angle deltas for the directional modes (V_PRED..D67_PRED at BLOCK_16X16) on its lossy luma TU. Each candidate builds the 16x16 predictor from the reconstructed above/left edges, the above-left corner and the decided neighbour modes (`intra::NeighborContext`), runs the P3-7a TXT search (`chooseIntraLumaTxt<16>` with `lumaMode = candidate`, so the tx-type rate row and symbol CDF follow the candidate mode), and is scored with the reference-shaped luma RD cost `RDCOST(keyframe lambda, mode symbol + angle-delta symbol + filter-intra flag estimate (DC only) + coefficient/tx-type bits, reconstruction SSE << 4)`; the filter-intra 0 cost comes from the default `filter_intra_cdfs[BLOCK_16X16]` (`filterIntraCost16`). The chosen mode/angle drive `writeKfLumaMode(BLOCK_16X16)`, the predictor/reconstruction, the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row (`writeUvMode(..., luma_mode, UV_DC_PRED)`) and the filter-intra flag (only allowed for DC_PRED); `modeAbove`/`modeLeft` are updated over the 4x4 mi span of the leaf. The directional predictors now receive the reference above-right and bottom-left edge availability: `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` mirror `svt_aom_intra_has_top_right`/`svt_aom_intra_has_bottom_left` (intra_prediction.c:705-761, 967-1035) for sb_size 64, PARTITION_NONE, one BxB transform, row_off = col_off = 0, tile-relative top/left and the has_tr/has_bl Z-order tables, and the 8x8/16x16 leaves gather the extra reference pixels into `above[B..]`/`left[B..]` for `buildIntraPredictors` (this also repairs the latent above-right gap in the P3-8a 8x8 directional candidates; no committed artifact has 8x8 leaves). Bitstream change for 8-bit keyframes with 16x16 leaves (dimension residues 16 or 48 mod 64): the two committed partial-edge artifacts were re-baselined from the committed CLI grid fixture (Y = (3c + 5r + 11) & 0xff, U = (7c + 3r + 29) & 0xff, V = 255 - U, --qp 100; the P3-8a CLI reproduces the prior committed bytes exactly): `structural_keyframe_176x144.obu` 7309 -> 7120 B and `keyframe_176x144_recon.raw` (38016 B) changed; `structural_keyframe_1280x720.obu` 241198 -> 239449 B and `keyframe_1280x720_recon.raw` (1382400 B) changed; all other committed artifacts (64x64-only, 8x8-leaf, HBD, lossless, tiles, inter/low-delay P) are unchanged. Keyframe 64x64 leaves, HBD keyframe leaves, keyframe chroma, lossless 8x8 leaves and the legacy 64x64 path keep DC_PRED. TDD: 2 new l6 tests in `test_p4_3_keyframe_grid.cpp` (`P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 128x96 4:2:0, leaf 3 at (16,64) with 16x16 neighbour contrast) with the read-back oracle accepting a searched mode on 16x16 leaves: RED 2 cases failed, 4 failed assertions - modes[3] 0 vs V_PRED (1) and angle 0 vs 3, modes[3] 0 vs H_PRED (2) and angle 0 vs 3; doctest filter run 8 cases, 469 assertions, 465 passed / 4 failed; GREEN the same filter run 8 cases, 451 assertions passed; full l6 594/594 cases, 1,500,186 assertions (was 592/592, 1,500,318; +2 cases); DC-only mode-loop mutation fails exactly the two tests (4 failed assertions of 469). A first probe run on the un-fixed directory showed `grid176x144` luma mismatches against both decoders (2,610 bytes in the bottom 16x16 leaf row, chroma clean); after adding the reference edge availability the probe is 17/17 PROBE_OK. Decode probe `probe_p3_8b.py` 17/17 cases (old = P3-8a CLI, new = P3-8b CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): 128x96 16x16-leaf V/H patterns Cmono 87 -> 83 B / 195 -> 191 B, C420 95 -> 92 B / 203 -> 200 B, C444/C422 93/201 -> 90/198 B; 176x144 two-frame grid 14656 -> 14271 B, last-frame luma SSE 5,426,240 -> 5,425,680; P3-7a 128x96 impulse/cosine controls byte-identical (74/77 B; full-filter 87 B; 2x1 tiles 86 B); controls byte-identical to P3-8a: 72x72 8x8-leaf mode patterns (92 B C420, 83 B Cmono), 128x128 C420/C444 (50/48 B), HBD 72x72 leaf8 (76 B) and HBD 128x96 leaf16 (74 B). Conformance matrix re-run: PASS 72 / FAIL 0 / SKIP 0 (`docs/conformance_matrix_2026-12-18.md` refreshed); 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases, 525.4 s) and part 4 (1,392 cases, 780.6 s) re-run: 0 failures; full Release CTest 25/25 in 285.07 s; full Debug ASan CTest 25/25 in 1202.61 s; GATE unchanged (920,796 B / 442 lines); FATE PASS 32 / FAIL 0; `av1_cli_tests` 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611).

- Checkpoint 1 intra luma mode search on the HBD (10/12-bit) keyframe 8x8 lossy leaves (P3-8c) (2026-12-31): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`) now runs the same 13-mode search on its 8x8 lossy luma leaves. `chooseIntraLumaTxtHb<B>` gains `lumaMode`/`coeffBitsOut`/`sseOut` (the existing leaf16/leaf64 calls keep the DC default) so the tx-type rate row and symbol CDF follow the candidate mode; new `IntraModeChoiceHb<B>`/`chooseIntraLumaModeHb<B>` build the HBD predictor via `intra::buildIntraPredictorsHigh` from the reconstructed above/left edges, the above-left corner and the decided neighbour modes (with the reference above-right/bottom-left counts from `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx`, single-tile bounds), run the HBD TXT search, and score `RDCOST(HBD keyframe full lambda, mode symbol + angle-delta symbol + filter-intra flag estimate (DC only, filter_intra_cdfs[BLOCK_8X8]) + coefficient/tx-type bits, reconstruction SSE << 4)`. The chosen mode/angle drive `writeKfLumaMode(BLOCK_8X8)`, the HBD predictor/reconstruction (`invTxfm2dAddHb`), the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row (`writeUvMode(..., luma_mode, UV_DC_PRED)`), the filter-intra flag (only allowed for DC) and the per-mi `modeAbove`/`modeLeft` contexts (reset at frame start; HBD leaf64/leaf16 read the actual neighbour modes for `getKfYModeCtx` and their predictor context and record DC_PRED). No committed artifact has HBD 8x8 leaves, so committed artifacts, the conformance matrix doc and `tests/goldens` are unchanged. TDD: 2 new l6 tests in `test_p4_10_hbd.cpp` (`P3-8c: HBD keyframe 8x8 leaf luma mode search selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 72x72 10-bit mono, leaf 17 at (64,64), values 720/240/512) with a new full-tile read-back oracle (`readHbdModeTile72Mono`, all 18 leaves, mode/angle, contexts, filter-intra flag, coeffs with decoded mode, CDF equality), and the two P3-7b full-frame 8x8 TXT tests moved onto the 72x72 tile oracle (a no-neighbour full-frame 8x8 leaf now legitimately picks SMOOTH_PRED over DC+filter-intra flag; the TXT expectations IDTX/DCT_DCT are unchanged): RED 2 cases, 162 assertions, 158 passed / 4 failed - modes[17] 0 vs V_PRED (1) and angle 0 vs 3, modes[17] 0 vs H_PRED (2) and angle 0 vs 3; GREEN `*P3-7b*,*P3-8c*` 6 cases / 290 assertions, full l6 596/596 cases, 1,500,410 assertions (was 594/594, 1,500,186; +2 cases); HBD-only DC mutation fails exactly the two P3-8c tests (4 failed of 162). Decode probe `probe_p3_8c.py` 14/14 (old = P3-8b CLI, new = P3-8c CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): HBD 72x72 V/H patterns C420p10 106 -> 92 B (last-frame luma SSE 1,472 -> 1,152), Cmono10 98 -> 83 B (SSE 1,472 -> 1,152); HBD 88x72 two-frame grid 1,328 -> 1,284 B (SSE 1,231,181 -> 1,212,903); HBD 72x72 impulse/cosine controls change mode with unchanged SSE (76 -> 77 B, 78 -> 78 B, full filters 89 -> 89 B); HBD 128x96 leaf16 impulse/cosine (74/77 B), HBD 128x128 (50 B), HBD 176x144 (5,321 B) and 8-bit 72x72/128x128 controls byte-identical to P3-8b. Conformance matrix PASS 72 / FAIL 0 / SKIP 0, doc unchanged; 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases, 515.5 s) and part 4 (1,392 cases, 767.9 s) re-run: 0 failures; full Release CTest 25/25 in 288.19 s; full Debug ASan CTest 25/25 in 1201.99 s; GATE unchanged; FATE PASS 32 / FAIL 0; `av1_cli_tests` 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611).

- Checkpoint 1 intra luma mode search on the HBD (10/12-bit) keyframe 16x16 lossy leaves (P3-8d) (2026-12-31): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`) now runs the same 13-mode search on its 16x16 lossy luma leaves. It reuses the P3-8c `IntraModeChoiceHb<16>`/`chooseIntraLumaModeHb<16>` (templated on B) with the new `filterIntraCost16` from the frame-start default `filter_intra_cdfs[BLOCK_16X16]`; per-mi `modeAbove`/`modeLeft` cover the 4x4 mi span, the chosen mode/angle drives `writeKfLumaMode(BLOCK_16X16)`, the HBD predictor/reconstruction (`invTxfm2dAddHb`, TX_16X16), the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row (`cflAllowed=1`, chosen luma mode, `UV_DC_PRED`) and the conditional filter-intra flag; the q0/no-TXT-tables path keeps the DC + DCT_DCT fallback. No committed artifact has HBD 16x16 leaves (the only committed HBD artifact is the 128x128 64x64-leaf keyframe), so committed artifacts, the conformance matrix doc and `tests/goldens` are unchanged. TDD: 2 new l6 tests in `test_p4_10_hbd.cpp` (`P3-8d: HBD keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 80x80 10-bit mono, leaf 9 the 16x16 at (64,64), 16x16 blocks at (64,48) and (48,64) as the neighbour strips, values 720/240/512, aboveLeft 720) with the full-tile read-back oracle generalized to `readHbdModeTileMono(tile, leaves)` (72x72 = 18 leaves, 80x80 = 10 leaves, per-tile mi dims W/4 x H/4). RED 2 cases, 96 assertions, 92 passed / 4 failed - modes[9] 0 vs V_PRED (1) and angle 0 vs 3, modes[9] 0 vs H_PRED (2) and angle 0 vs 3; GREEN `*P3-7b*,*P3-8c*,*P3-8d*` 8 cases / 374 assertions, full l6 598/598 cases, 1,500,494 assertions (was 596/596, 1,500,410; +2 cases); HBD mode-loop DC mutation fails exactly the four mode-search tests (P3-8c + P3-8d; 8 failed of 451 assertions, P3-7b still green). Decode probe `probe_p3_8d.py` 19/19 (old = P3-8c CLI, new = P3-8d CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): HBD 80x80 16x16-leaf V/H patterns C420p10 88 -> 79 B (last-frame luma SSE 3,840 -> 2,560), Cmono10 82 -> 72 B, C444p10 86 -> 78 B, C422p10 88 -> 80 B (same SSE 3,840 -> 2,560); HBD grids 80x80 1,425 -> 1,290 B (SSE 1,275,079 -> 1,180,702), 128x96 2,713 -> 2,468 B (SSE 2,739,437 -> 2,548,026), 176x144 5,321 -> 5,144 B (SSE 6,844,158 -> 6,770,142), 88x72 1,284 -> 1,208 B (SSE 1,212,903 -> 1,156,248); HBD 128x128 (50 B), 64x64 (44 B), 72x72 8x8 mode V/H (92/83 B), 72x72 8x8 grid (1,031 B), 128x96 16x16 impulse/cosine (74/77 B) and 8-bit 72x72/128x128 controls byte-identical to P3-8c. Conformance matrix PASS 72 / FAIL 0 / SKIP 0, doc unchanged; 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases, 514.2 s) and part 4 (1,392 cases, 767.7 s) re-run: 0 failures; full Release CTest 25/25 in 288.02 s; full Debug ASan CTest 25/25 in 1218.68 s; GATE unchanged; FATE PASS 32 / FAIL 0; `av1_cli_tests` 79/79 cases, 956,034 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611).

- Checkpoint 1 intra luma mode search on the HBD (10/12-bit) keyframe 64x64 lossy leaves (P3-8e) (2026-12-31): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`) now runs the 13-mode search on its 64x64 lossy luma leaves through a new `IntraModeChoiceHb64`/`chooseIntraLumaModeHb64` (the P3-8c/P3-8d helper is templated on B but is TX_8X8/TX_16X16-specific, so the 64x64 search is explicit). At BLOCK_64X64 the luma transform is the single `TX_64X64` DCT_DCT (`getExtTxTypes == 1` -> no tx-type symbol and no TXT search), filter-intra is not allowed (`filter_intra_allowed_bsize` <= 32x32 -> no flag and no cost), bottom-left reference pixels are never available at sb 64, and above-right pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile (`svt_aom_intra_has_top_right` at sb 64: row_off 0, blk_row_in_sb 0 -> `have_top && right_available`). Per candidate: HBD predictor from the reconstructed above/left edges, aboveLeft and the decided neighbour modes (`intra::buildIntraPredictorsHigh`; partial leaves vw/vh 33..63 use nTop = hasTop ? vw : 0, nLeft = hasLeft ? vh : 0, topRight = 0), visible-region residual -> `highbdFwdTxfmHb` TX_64X64 -> top-left 32x32 compacted in raster order -> `quantizeFpHb(scan32, logScale 2)` -> SSE by expanding dq back to 64x64 and `invTxfm2dAddHb64x64`; coefficient bits from `l16_rdo::txbEstimateCoeffBits` (lumaMode = candidate, filterIntraMode = 5, reducedTxSet = true, TX_64X64, DCT_DCT) and rate = `me.yModeFacBits[topCtx][leftCtx][mode] + out.y + angleDeltaFacBits` for directional modes; cost `RDCOST(txtLambda, rate, sse << 4)`, strict `<` ties keep the first. The chosen mode/angle drive `writeKfLumaMode(BLOCK_64X64)`, the 16x16 mi span of `modeAbove`/`modeLeft`, the HBD predictor/reconstruction, the luma `writeBlockCoeffs` `intra_dir` and the UV mode CDF row (`cflAllowed=0`, `UV_DC_PRED`); the lossless leaf64 branch, the q0/no-TXT-tables DC fallback and chroma are unchanged. Bitstream change for HBD keyframes with 64x64 leaves: the single committed HBD artifact (128x128 4:2:0 10-bit q100, four 64x64 leaves) is re-baselined - `structural_keyframe_10bit_128.obu` 2,973 -> 2,898 B (sha `CD76FB7DA5B7BF64CFD4D2F86143B974D620D494BE404E53C27191F91E89283D` -> `D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15`), `keyframe_10bit_128_recon.raw` (49,152 B) sha `56A84FFBE89E7F8501A4CF9E6B81F8D4EAB4E4FD421E751672A1E605187A8B90` -> `F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C`; the P3-8d CLI reproduced the pre-change artifact byte-for-byte from the exact matrix fixture (`build/n2_ref_probe/p3_8e_artifacts/hbd_128x128_10bit.y4m`, sha `38CD3FD61CAD2FAF87A3485EEC2F38778AB801A60C9B64D58CF76E1A1B5A1D4C`). TDD: 2 new l6 tests in `test_p4_10_hbd.cpp` (`P3-8e: HBD keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 128x128 10-bit mono, four 64x64 leaves, leaf 3 (64,64) the target, strips 720/240 with aboveLeft 720) using the existing `readHbdModeTileMono(r, 4)` oracle. RED 2 cases, 38 assertions, 34 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angle 0 vs 3, modes[3] 0 vs H_PRED (2) and angle 0 vs 3; GREEN `*P3-7b*,*P3-8c*,*P3-8d*,*P3-8e*,*P4-10*` 15 cases / 212,464 assertions after the re-baseline, full l6 600/600 cases, 1,500,457 assertions (was 598/598, 1,500,494; +2 cases / +38 assertions, minus 75 tile-byte comparisons in the artifact test because the tile shrank 2,973 -> 2,898 B); forcing the new 64x64 candidate loop to DC-only (`mode <= DC_PRED` in `chooseIntraLumaModeHb64`) fails 3 of 15 - the two P3-8e tests plus the artifact recon comparison - while P3-7b/8c/8d stay green (212,539 assertions, 11,694 failed). Decode probe `probe_p3_8e.py` 24/24 (old = P3-8d CLI, new = P3-8e CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): HBD 128x128 64x64-leaf V/H patterns C420p10 59 -> 57 B, Cmono10 57 -> 55 B (V) / 57 -> 54 B (H), C444p10 57 -> 55 B, C422p10 59 -> 57 B, last-frame luma SSE 20,480 -> 16,384 for all; HBD grids 128x128 3,003 -> 2,867 B (SSE 4,537,619 -> 4,482,658), 128x64 1,512 -> 1,423 B, 192x128 4,542 -> 4,285 B, 176x144 5,144 -> 4,862 B, 64x176 2,281 -> 2,302 B, 128x96 2,468 -> 2,384 B, 80x80 1,290 B, 72x72 1,031 -> 1,034 B, all SSE down; 12-bit 4:2:0 128x128 grid 8,658 -> 8,508 B (SSE 961,596,283 -> 958,100,106) and 12-bit 64x64-leaf V pattern 59 -> 61 B (SSE 1,904,640 -> 1,402,415); controls byte-identical: HBD 128x128 lossless (20,210 B), HBD 32x32 grid, HBD 128x128 flat+impulse and cosine bump, HBD 72x72 8x8 V pattern, HBD 80x80 16x16 V pattern and 8-bit 72x72/128x128. Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated: A-29/B-31/B-32 and the P4-10a note now 2,898 B / intra mode search walk); 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases, 586.0 s) and part 4 (1,392 cases, 873.8 s) re-run: 0 failures; full Release CTest 25/25 in 300.79 s; full Debug ASan CTest 25/25 in 1509.28 s; GATE unchanged; FATE PASS 32 / FAIL 0; `av1_cli_tests` 79/79 cases, 955,958 assertions; l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611).

- Checkpoint 1 intra luma mode search on the 8-bit keyframe 64x64 lossy leaves (P3-8f) (2027-01-01): the 8-bit keyframe grid walk (`encodeKeyframeGridLeaf64`) now runs the 13-mode search on its 64x64 lossy luma leaves through a new `IntraModeChoice64`/`chooseIntraLumaMode64`; the P3-8a/P3-8b helper is templated on B but is TX_8X8/TX_16X16-specific, so the 64x64 search is explicit. At BLOCK_64X64 the luma transform is the single `TX_64X64` DCT_DCT (DCTONLY -> no tx-type symbol and no TXT search), filter-intra is not allowed (`filter_intra_allowed_bsize` <= 32x32 -> no flag and no cost), bottom-left reference pixels are never available at sb 64, and above-right pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile (`topRightPx = (hasTop && px + 64 < tileX1) ? min(64, tileX1 - (px + 64)) : 0`). Per candidate: 8-bit predictor from the reconstructed above/left edges (`above[128]`, `left[64]`), aboveLeft and the decided neighbour modes (`intra::buildIntraPredictors`), visible-region residual (`vw = min(64, W - px)`, `vh = min(64, H - py)`; partial leaves exist on 176x168 (48x64, 64x40, 48x40) and 176x144 (48x64)) -> `fwdTxfm2d64x64` -> top-left 32x32 compacted in raster order -> `quantizeFp64x64Token(cbTok, qt, lscan32, qc, dq, &eob)` -> SSE by expanding dq back to 64x64 and `invTxfm2dAdd64x64(dq64, blk, 64, DCT_DCT)` over vw x vh (predictor-vs-source over vw x vh when eob == 0); coefficient bits from `l16_rdo::txbEstimateCoeffBits` (lumaMode = candidate, filterIntraMode = 5, reducedTxSet = true, TX_64X64, DCT_DCT) and rate = `me.yModeFacBits[topCtx][leftCtx][mode] + out.y + angleDeltaFacBits[mode - V_PRED][delta + 3]` for directional modes; cost `RDCOST(g.txtLambda, rate, sse << 4)`, strict `<` ties keep the first. The chosen mode/angle drive `writeKfLumaMode(BLOCK_64X64)`, the 16x16 mi span of `modeAbove`/`modeLeft`, the predictor/reconstruction, the luma `writeBlockCoeffs` `intra_dir` and the UV mode CDF row (`cflAllowed=0`, `UV_DC_PRED`); the lossless leaf64 branch, the q0/no-TXT-tables DC fallback and chroma are unchanged. A partial-leaf determinism bug was caught and fixed before the re-baseline: scoring the full 64x64 on partial leaves read `srcY` out of frame and made 176x168 nondeterministic (9986/9880/9661 B and 9582/9590/9877/9591 B across runs); scoring only the visible vw x vh region makes repeated runs byte-identical (176x168 9488 B, sha `FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658`; 176x144 7010 B). Bitstream change for 8-bit keyframes with 64x64 leaves: nine committed OBU+recon pairs are re-baselined and one fixture pair (the 64x64 all-intra F0 stream, legacy path) is unchanged: `structural_keyframe_grid_128x64.obu` 2,153 -> 2,085 B, `grid_128x128` 4,269 -> 4,206 B, `grid_192x128` 6,443 -> 6,289 B, `grid_176x168` 9,594 -> 9,488 B, `grid_128x64_mono` 785 -> 716 B, `keyframe_176x144` 7,120 -> 7,010 B, `keyframe_1280x720` 239,449 -> 230,706 B, `128x128_tiles2` 4,278 -> 4,289 B, `256x128_tiles4` 8,643 -> 8,512 B, each with its recon raw; the P3-8e CLI reproduced every pre-change artifact byte-for-byte from the exact matrix fixtures. TDD: 2 new l6 tests in `test_p4_3_keyframe_grid.cpp` (`P3-8f: 8-bit keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy`, `... selects H_PRED for a horizontal copy`; 128x128 8-bit mono, four 64x64 leaves, leaf 3 (64,64) the target, strips 180/60 with aboveLeft 180) with the existing `readBack` oracle (its hardcoded 64x64 DC_PRED/angle 0 check removed); the existing P3-8b H test's leaf 0 (its top-left 64x64 bottom row carries the stripe at cols 16..31) now expects V_PRED with raw angle 3. RED 2 cases, 60 assertions, 56 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angle 0 vs 3, modes[3] 0 vs H_PRED (2) and angle 0 vs 3; GREEN `*P3-8f*,*P4-3*` 12 cases / 269,585 assertions and `*P3-8*` 26 cases / 2,950 assertions; full l6 602/602 cases, 1,499,118 assertions; forcing `chooseIntraLumaMode64` to DC-only fails 3 cases / 6 assertions (the two P3-8f tests plus the P3-8b H leaf-0 expectation; 602 cases, 1,499,442 assertions, 1,499,436 passed / 6 failed). Decode probe `probe_p3_8f.py` 20 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8e CLI, new = P3-8f CLI; FFmpeg/libdav1d == libaom-av1 == `--recon`): 8-bit textured 128x128 64x64-leaf V/H patterns C420 101 -> 107 B (V) / 101 -> 83 B (H), Cmono 99 -> 105 / 98 -> 80 B, C444 99 -> 105 B (V), C422 99 -> 81 B (H), last-frame luma SSE 280,448 -> 279,296 (V) / 275,520 -> 273,536 (H); 8-bit grids 128x128 8,559 -> 8,393 B, 128x64 4,272 -> 4,139 B, 192x128 12,893 -> 12,595 B (SSE 5,749,190 -> 5,747,651), 176x144 14,271 -> 13,991 B (SSE 5,425,680 -> 5,404,833), 64x176 6,428 -> 6,464 B (SSE 2,622,030 -> 2,588,463), 176x168 19,140 -> 18,926 B (SSE 7,167,474 -> 7,095,947), C444 24,659 -> 24,493 B, C422 13,922 -> 13,756 B (the 128x128/128x64 grids are RD-optimal: SSE +433 / +41; C444/C422 luma is the same as C420); controls byte-identical: 8-bit 32x32 grid, 8-bit 128x128 lossless, 8-bit 72x72 8x8 V pattern, 8-bit 64x64 2-frame legacy stream, 10-bit 128x128 grid, 64x64 4-frame `--gop 4`. Conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated: A-24 4,289 B, A-25 8,512 B; B-13..B-19 2,085/4,206/6,289/9,488/716/7,010/230,706 B with the mode-search note; B-20/B-21 and B-23/B-24 4,289/8,512 B; P4-4 note 4,289/8,512 B; 14 lines changed); 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; proof-matrix part 3 (936 cases, 609.4 s) and part 4 (1,392 cases, 907.9 s) re-run: 0 failures; full Release CTest 25/25 in 322.37 s; full Debug ASan CTest 25/25 in 2001.03 s; GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0; `av1_cli_tests` 79/79 cases, 947,129 assertions (was 955,958: the per-byte loops over the re-baselined streams shrink with them); l19 84/84 (187,244), l17 205/205 (167,885), l15 312/312 (31,611), l8 68/68 (11,585).

- Checkpoint 1 filter-intra mode search on the 8-bit keyframe 8x8/16x16 lossy leaves (P3-8g) (2027-01-01): the 8-bit keyframe grid walk (`encodeKeyframeGridLeaf8`/`encodeKeyframeGridLeaf16`) now appends the five filter-intra candidates to the luma search. The reference injects them after the regular intra candidates (`inject_filter_intra_candidates`, mode_decision.c:3298-3345): allintra ENC_MR sets filter_intra_level = 1 (enc_mode_config.c:8871-8882), `set_filter_intra_ctrls` (:6305-6324) admits FILTER_DC_PRED..FILTER_PAETH_PRED, and the SPS carries filter_intra_level = 1. Each candidate keeps luma mode DC_PRED and angle 0, builds the FI predictor from the same reconstructed above/left edges (`intra::buildIntraPredictors(..., filterIntraMode=f)`), and runs the same TXT search (`chooseIntraLumaTxt<B>` gained a `filterIntraMode` argument): the tx-type rate row and the `TxbEstimateCtx.filterIntraMode` use the mapped intra direction `fimodeToIntradir[f]` (common_utils.c:33) while the luma mode symbol stays DC_PRED. Rate = `me.yModeFacBits[topCtx][leftCtx][DC_PRED]` + coefficient/tx-type bits + `filterIntraFacBits[bsize][1]` (flag=1) + `filterIntraModeFacBits[f]`; the FI costs come from the frame-start default CDFs (`filterIntraOnCost8/16` and `filterIntraModeCost[5]` in `initKeyframeTxt`); regular DC keeps its flag=0 cost. Cost = `RDCOST(g.txtLambda, rate, sse << 4)`, strict `<`, regular candidates first then FI modes 0..4 in reference order. `IntraModeChoice<B>` gained `filterIntra` (0..4, 5 = FILTER_INTRA_MODES). Emission: the leaf writes the filter_intra pair with `writeFilterIntra` (entropy_coding.c:5047-5059: flag, then mode when set); `writeBlockCoeffs` receives the mapped intra direction for FI candidates; `modeAbove`/`modeLeft` and the UV mode CDF row follow the DC_PRED luma symbol; chroma stays UV_DC_PRED. Also fixed `l16_rdo::fimodeToIntradir[4]`: the port had PAETH_PRED (12), while the pinned reference (common_utils.c:33) and libaom (`av1/common/blockd.h`) map FILTER_PAETH_PRED to DC_PRED (0) for the tx-type CDF row; the l16 oracle and a new unit test now pin the reference table. The HBD 8x8/16x16 FI candidates, lossless leaves, the legacy 64x64 path and all 64x64 leaves (FI is not allowed above 32x32) are unchanged. TDD: 3 new l6 tests in `test_p4_3_keyframe_grid.cpp` (`P3-8g: 8-bit keyframe 8x8 leaf luma search selects every filter-intra mode`, `... 16x16 leaf ... every filter-intra mode`, `P3-8g: coded filter-intra residual uses the mapped tx-type context`) using the `readBack` oracle extended with `readFilterIntra`, FI-mode recording and the mapped intra direction for the luma coefficient chain; the fixtures rebuild the target leaf source as an exact FI prediction of the first pass's reconstructed neighbour edges (target leaf coded after its neighbours, so the edges stay fixed), 72x72 mono 8x8 leaf 17 at (64,64) and 128x96 4:2:0 16x16 leaf 3 at (16,64), plus a FILTER_PAETH target with a +96 corner delta for a coded residual. l16: new `l16_rdo fimodeToIntradir matches the reference mapping` test and the tx-type oracle table corrected to {DC, V, H, D157, DC}. RED: l6 3 cases, 1,654 assertions, 1,615 passed / 39 failed (modes[target] not DC_PRED, fi[target] 5 vs f, eobsY[target] != 0); l16 2 cases, 21,893 assertions, 21,398 passed / 495 failed (fimodeToIntradir[4] 12 vs 0 and the enumerated transformTypeRateEstimation rows). GREEN: focused l6 3 cases / 1,726 assertions, focused l16 2 cases / 21,893 assertions; full l6 605/605 cases, 1,500,955 assertions (was 602/602, 1,499,118); full l16 458/458, 7,402,982; l8 68/68 (11,585); l19 84/84 (187,244); l17 205/205 (167,885); l15 312/312 (31,611); CLI 79/79 (947,129). No committed artifact changed: the P3-8f CLI reproduced every committed grid/keyframe artifact byte-for-byte and the CLI golden tests pass with the committed bytes, so no re-baseline was needed; the 8-bit 8x8/16x16 search still selects FI on generic content (72x72 mono grid 1,087 -> 1,086 B) and on the new FI fixtures. Decode probe `probe_p3_8g.py` 24 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8f CLI, new = P3-8g CLI; FFmpeg/libdav1d == libaom-av1 == `--recon` on every case): all five FI modes selected on 8x8 (72x72 mono and C420) and 16x16 (128x96 C420; C444/C422/Cmono spot checks) with target luma SSE dropping to 0 (8x8 old 143-266, 16x16 old 1,142-2,740); OBU 8x8 Cmono 527/526/526/527/528 -> 525 B, C420 1,305 -> 1,303 B and 1,307 -> 1,304 B; 16x16 C420 3,056/3,046/3,031/3,059/3,046 -> 3,005 B, C444 8,783 -> 8,743 B, C422 4,754 -> 4,701 B, Cmono 1,295 -> 1,255 B; frame luma SSE drops on the isolated last-leaf 16x16 cases. Controls byte-identical: 8-bit 128x128/128x64/176x144/128x96 grids, 128x128 lossless, 10-bit 128x128/176x144 grids, 64x64 4-frame `--gop 4`. Gates: Release CTest 25/25 in 323.24 s; Debug ASan CTest 25/25 in 1994.75 s; GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (no artifact changed; the regenerated doc refreshes 9 rows - B-20/B-21/B-22, B-33..B-36 and B-39/B-40 - whose committed sizes lagged the P3-8f/P3-8g fixture outputs); proof-matrix part 3 (936 cases, 590.3 s) and part 4 (1,392 cases, 881.7 s) 0 failures; 16 legacy probes ALL_OK; low-delay P GM/IFS probes 42/30/22/5 ALL_OK; l16 full suite 458/458, 7,402,982.

- Checkpoint 1 filter-intra mode search on the HBD (10/12-bit) keyframe 8x8/16x16 lossy leaves (P3-8h) (2027-01-01): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`'s `leaf16`/`leaf8`) now mirrors P3-8g on the high-bit-depth chain. After the regular 13 luma modes and their angle deltas, `chooseIntraLumaModeHb<B>` appends the five reference filter-intra candidates FILTER_DC..FILTER_PAETH (inject_filter_intra_candidates, mode_decision.c:3298-3345; allintra ENC_MR filter_intra_level = 1, max_filter_intra_mode FILTER_PAETH_PRED), each with luma mode DC_PRED and angle 0. The predictor is built with `intra::buildIntraPredictorsHigh(pred, B, DC_PRED, 0, B, B, aboveLeft, above, hasTop ? B : 0, topRightPx, left, hasLeft ? B : 0, bottomLeftPx, nctx, fi, false, bd)` (which dispatches to `hbdFilterIntraPredictor` at bit depth bd) from the same reconstructed edges; the same HBD TXT search runs through `chooseIntraLumaTxtHb<B>`, which gained `filterIntraMode`: the tx-type rate row and `TxbEstimateCtx.filterIntraMode` use the mapped direction `fimodeToIntradir[fi]` (common_utils.c:33) while the luma mode symbol stays DC_PRED. Costs: `fic8[1]`/`fic16[1]` give flag=1 costs and `filter_intra_mode_cdf` gives the five mode-symbol costs in `encodeFrameKeyframeGridHbd10Q`; rate = DC luma mode symbol + coefficient/tx-type bits + flag=1 + filter mode symbol, regular DC keeps flag=0. Cost = `RDCOST(txtLambda, rate, sse << 4)` with the HBD keyframe full lambda, strict `<`, regular candidates first then FI 0..4. `IntraModeChoiceHb<B>` gained `filterIntra` (0..4, 5 = FILTER_INTRA_MODES). Emission in the lossy HBD leaf16/leaf8 replaces the hardcoded flag-0 symbol with `writeFilterIntra(bsize, choice.filterIntra)` and passes the mapped intra direction to `writeBlockCoeffs`; modeAbove/modeLeft and the UV mode CDF row follow DC_PRED; chroma stays UV_DC_PRED. HBD lossless branches, the HBD 64x64 leaf and all 8-bit paths are unchanged. TDD: 4 new l6 tests in `test_p4_10_hbd.cpp` (10-bit 8x8 all five FI modes on 72x72 mono leaf 17; 10-bit 16x16 all five modes on 80x80 mono leaf 9; 12-bit 8x8 f=4 on 72x72 mono; coded FILTER_PAETH residual with a +384 corner delta, eob>0), all built from exact FI predictions of the first pass's reconstructed neighbour edges; `runTxt` gained a bd parameter, `ModeTileRead` records FI modes and eobs, and `readHbdModeTileMono`/`readTxtTile16x16` read `readFilterIntra` and pass the mapped intra direction to the luma coefficient chain. RED: 4 cases, 699 assertions, 649 passed / 50 failed (modes not DC_PRED, fi 5 vs f, eobs != 0, target recon diff); GREEN focus 4 cases / 735 assertions; full l6 609/609, 1,501,801 (was 605/605, 1,500,955); l16 458/458, 7,402,982; l8 68/68, 11,585; l19 84/84, 187,244; l17 205/205, 167,885; l15 312/312, 31,611; CLI 79/79, 947,129. No committed artifact changed: the CLI golden tests pass with the committed bytes and the HBD 128x128 artifact has only 64x64 leaves. Probe `probe_p3_8h.py` 27 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8g CLI, new = P3-8h CLI; FFmpeg/libdav1d == libaom-av1 == `--recon` on every case): all five FI modes selected on 10-bit 8x8 (72x72 mono), 10-bit 16x16 (80x80 C420) and 12-bit 8x8 (72x72 mono), plus 10-bit 16x16 C444/C422 and 12-bit 16x16 C420/C444 spot checks; target luma SSE -> 0. 10-bit 8x8 OBU 542/541/541/541/541 -> 541 B; 10-bit 16x16 C420 1,614/1,615/1,612/1,613/1,618 -> 1,609 B; 12-bit 8x8 592/594/593/592/591 -> 589/590/590/589/590 B; 10-bit 16x16 C444 4,624 -> 4,615 B, C422 2,531 -> 2,528 B; 12-bit 16x16 C420 1,638 -> 1,632 B, C444 4,642 -> 4,640 B. Controls byte-identical: 10-bit 128x128/128x64 grids, 12-bit 128x128 grid, 10-bit 128x128 lossless, 8-bit 128x128 grid, 64x64 `--gop 4`; the HBD 176x144 and 80x80 linear-ramp grids are also unchanged (FI not selected there). Gates: Release CTest 25/25 in 315.82 s; Debug ASan CTest 25/25 in 1989.95 s; GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases, 609.5 s) and part 4 (1,392 cases, 915.0 s) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Also fixed the leftover ASan placeholder in the P3-8g project_status/dod_tally/named_deviation_ledger sentences forward to 1994.75 s.


- Checkpoint 1 independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8 lossy leaves (P3-8i) (2027-01-01): `encodeKeyframeGridLeaf8`'s 4:2:0 lossy chroma now runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) on the 8x8 leaf's 4x4 chroma block instead of fixed UV_DC_PRED. Candidate set: the 13 UV modes (UV_DC_PRED..UV_PAETH_PRED) with the 7 angle deltas for the directional ones (allintra ENC_MR angular_pred_level = 1, `av1_use_angle_delta(BLOCK_8X8)` = true; 8 * 7 + 5 = 61 candidates). Fast loop: chroma variance (`analysis::variance4x4` summed over Cb/Cr) and the reference stable selection sort (strict <). Full loop: the 16 lowest-SAD candidates plus UV_DC_PRED when it is not among them (uv_mode_nfl_count = 16 at allintra uv_level 1, uv_nic_scaling_num = 16; the reference appends DC and re-clamps to 17). Per candidate: chroma predictor via `intra::buildIntraPredictorsUv` from the reconstructed chroma edges, the decided chroma neighbour UV modes (new per-chroma-mi `uvModeAbove`/`uvModeLeft`, default UV_DC_PRED, updated by the chosen UV mode) and the reference top-right/bottom-left availability for the 4x4 chroma block (`keyframeChroma420TopRight`/`keyframeChroma420BottomLeft`: svt_aom_intra_has_top_right/_bottom_left with chroma bsize BLOCK_4X4, TX_4X4, ss_x = ss_y = 1, PARTITION_NONE, and the `has_tr_4x4`/`has_bl_4x4` bitmaps verbatim from intra_prediction.c:502-509 and :766-772); the UV-derived tx type `getIntraUvTxType(uvMode, TX_4X4, 1)` (DCT_DCT for UV_DC/UV_D45; ADST_DCT for UV_V/UV_D113/UV_D67/UV_SMOOTH_V; DCT_ADST for UV_H/UV_D157/UV_D203/UV_SMOOTH_H; ADST_ADST for UV_D135/UV_SMOOTH/UV_PAETH); `fwdTxfm2d4x4` -> `quantizeFp4x4` (lscan4) -> `invTxfm2dAdd4x4` on Cb and Cr; reconstruction chroma SSE << 4; cb/cr coefficient bits from `txbEstimateCoeffBits` (component chroma, TX_4X4, txTypeUv; frame-start default rate tables, zero skip/dc-sign contexts as in the luma search); UV fast rate `getIntraUvFastRate` at luma row = the emitted luma mode (DC_PRED for filter-intra candidates, matching the reference final `best_uv_mode[mode]` selection when CFL does not win); `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict < in full-loop order. Emission: `writeUvMode(cfl_allowed = 1, choice.mode, chosen UV mode)`, `writeUvAngleDelta(BLOCK_8X8, uvMode, angle)` when directional, chroma `writeBlockCoeffs` with the UV-derived tx type, and the reconstructed chroma from the inverse transform. 16x16/64x64 leaves, 8-bit 4:4:4/4:2:2 and monochrome, HBD leaves and lossless stay UV_DC_PRED; CFL is not searched (the reference tests UV_CFL_PRED in the full loop and emits it when it wins). No committed artifact changed (176x168 stays byte-identical: its 8x8-leaf chroma search picks UV_DC_PRED). TDD: 6 new P3-8i tests in `test_p4_3_keyframe_grid.cpp` (UV_V_PRED vertical copy, UV_H_PRED horizontal copy, UV_PAETH_PRED copy, UV_V_PRED angle delta -3, a coded chroma residual under a non-DC mode, and the 16x16/64x64 UV_DC_PRED control); the read-back oracle records UV modes/angles and reads the 8x8 leaf's TX_4X4 chroma chain. RED (`red_p3_8i_l6.log`): 6 cases, 1,121 assertions, 1,107 passed / 14 failed (UV mode 0 instead of V/H/PAETH/angle; target eobs nonzero); GREEN focus 6 cases / 1,122 assertions; full l6 615/615 cases, 1,501,776 assertions; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79. `probe_p3_8i.py` 16 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8h CLI, new = P3-8i CLI; both decoders == recon on every case; target chroma SSE old 108/40/110 -> 0 for V/H/PAETH; 8-bit 4:2:0 72x72/80x72 grids change; controls byte-identical: 80x80/128x128/176x144/176x168, 4:4:4, 4:2:2, mono, lossless, 10-bit, 12-bit, 64x64 gop 4). Release CTest 25/25 in 323.39 s; Debug ASan CTest 25/25 in 2010.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 588.7 s, part 4 1,392 cases / 876.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.
- Checkpoint 1 independent chroma UV mode search on the 8-bit 4:2:0 keyframe 16x16 lossy leaves (P3-8j) (2027-01-01): the P3-8i 4:2:0 chroma search is generalized from the 8x8 leaf to the 16x16 leaf (8x8 chroma block, TX_8X8). `chooseKeyframeChroma420<DB>` is templated on the chroma block size: same 61 candidates (13 UV modes, 7 angle deltas for the directional ones), fast loop with `variancePair8x8` (two-buffer VAR(8,8) over Cb/Cr, C_DEFAULT/variance.c:141-158/:184-190) and the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17), `intra::buildIntraPredictorsUv` 8x8 predictor from the reconstructed chroma edges and neighbour UV modes, UV-derived tx type `getIntraUvTxType(uv, TX_8X8, 1)`, `fwdTxfm2d8x8` -> `quantizeFp8x8` (uscan8) -> `invTxfm2dAdd8x8`, chroma reconstruction SSE << 4, `txbEstimateCoeffBits` cb/cr bits at TX_8X8, `getIntraUvFastRate` at luma bsize BLOCK_16X16/bwidth 16/bheight 16 and the mapped luma row, `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict <. `encodeKeyframeGridLeaf16` runs the search before emission, writes the chosen UV mode and `writeUvAngleDelta(BLOCK_16X16, uvMode, angle)`, writes the chroma coefficients with the UV-derived tx type and rebuilds chroma from the inverse transform, updating `uvModeAbove`/`uvModeLeft` over the 2x2 chroma mi. Two fix-forwards: (1) chroma top-right/bottom-left availability now reuses the luma 8x8/16x16 helpers, because `svt_aom_scale_chroma_bsize` (intra_prediction.c:2492-2544) leaves BLOCK_8X8/BLOCK_16X16 unchanged so the tables are `has_tr_8x8`/`has_tr_16x16`/`has_bl_8x8`/`has_bl_16x16`; P3-8i's 4x4-chroma-bsize port is removed (72x72 had every 8x8 leaf on an edge and never exercised a non-trivial table index); (2) a filter-intra luma winner uses the UV fast-rate row `fimode_to_intramode[fi]` = {DC_PRED, V_PRED, H_PRED, D157_PRED, PAETH_PRED} (definitions.h:1304, mode_decision.c:3323-3327) instead of the DC_PRED luma symbol. Named re-baseline: the two committed 16x16-leaf artifacts change and are regenerated from the committed grid fixture: structural_keyframe_176x144.obu 7,010 -> 6,936 B, keyframe_176x144_recon.raw unchanged size, structural_keyframe_1280x720.obu 230,706 -> 230,366 B, keyframe_1280x720_recon.raw unchanged size; both libdav1d == libaom == recon; conformance matrix PASS 72 / FAIL 0 / SKIP 0 and the matrix doc refreshed. 64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED; CFL is not searched. TDD: 6 new P3-8j test cases (16x16 V_PRED with a custom chroma base, H_PRED, PAETH_PRED, UV_V_PRED angle delta -3, coded TX_8X8 chroma residual, 64x64 UV_DC_PRED control) plus the FI row test; `chromaTarget420` is generalized to 8x8/16x16 leaves with the reference luma-based availability and the actual neighbour UV-mode context. RED (`red_p3_8j_l6.log`): 5 failed cases / 14 failed assertions of 11 cases (16x16 leaves emitted UV mode 0); FI row RED (`red_p3_8j_firow.log`): 1 failed assertion (UV_SMOOTH_V_PRED 11 vs UV_V_PRED 1). GREEN focus 12 cases / 4,028 assertions; full l6 621/621 cases, 1,504,682 assertions; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79, 946,641. `probe_p3_8j.py` 25 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8i CLI, new = P3-8j CLI; both decoders == recon on every case; chrH16/chrPAETH16 target chroma SSE 336/740 -> 0; 16x16-leaf grids change; 64x64-only, 4:4:4/4:2:2, mono, lossless, HBD and gop 4 controls byte-identical). Release CTest 25/25 in 329.03 s; Debug ASan CTest 25/25 in 2006.48 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 936 cases / 589.8 s, part 4 1,392 cases / 875.1 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.
- Checkpoint 1 independent chroma UV mode search on the 8-bit 4:2:0 keyframe 64x64 lossy leaves (P3-8k) (2027-01-01): the P3-8i/P3-8j chroma search is generalized from the 8x8 and 16x16 leaves to the 64x64 leaf (32x32 chroma block, TX_32X32). The reference call site admits every sq_size < 128 block (product_coding_loop.c:9326, :9547; search_best_independent_uv_mode :7466-7734), so the 64x64 leaf runs the same independent search: 61 candidates (13 UV modes, 7 angle deltas for the directional ones), fast loop with `variancePair32x32Rect` (two-buffer VAR(32,32) over Cb/Cr, the visible chroma region only) and the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17), `intra::buildIntraPredictorsUv` 32x32 predictor from the reconstructed chroma edges and neighbour UV modes, `getIntraUvTxType(uv, TX_32X32, 1)` (TX_32X32 is DCTONLY so DCT_DCT), `fwdTxfm2d32x32` -> `quantizeFp32x32` (uscan32) -> `invTxfm2dAdd32x32`, chroma reconstruction SSE << 4, `txbEstimateCoeffBits` cb/cr bits at TX_32X32, `getIntraUvFastRate` at luma bsize BLOCK_64X64/bwidth 64/bheight 64 and the mapped luma row, `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict <. Chroma availability: cfl_allowed is 0 for 64x64 (rd_cost.c:483), the UV mode symbol is read at uv_mode_cdf[0][lumaRow], the UV angle delta uses BLOCK_64X64 (av1_use_angle_delta is true), and the chroma top-right count is tile-limited like the luma 64x64 search: haveTR = hasTop && (px + 64) < tileX1, nTR = min(32, (tileX1 - (px + 64)) / 2), no bottom-left (the reference BLOCK_32X32 chroma availability table for a 64-aligned leaf). Partial edge 64x64 leaves score only their visible chroma region (P3-8f luma-64 convention: zero residual outside the visible region, full 32x32 transform, SSE over visible only, recon written only visible). `encodeKeyframeGridLeaf64` runs the search after the luma choice, writes `writeUvMode(cfl_allowed = 0, choice.mode, chosen mode)` and `writeUvAngleDelta(BLOCK_64X64, uvMode, angle)`, writes chroma coefficients with `writeBlockCoeffs(TX_32X32, BLOCK_32X32)` at the UV-derived direction, rebuilds chroma from the inverse transform over the visible region and updates `uvModeAbove`/`uvModeLeft` over the 8x8 chroma mi. Named re-baseline: seven committed 4:2:0 grid pairs change: structural_keyframe_grid_128x128.obu 4,206 -> 4,107 B, grid_192x128 6,289 -> 6,128 B, grid_176x168 9,488 -> 9,043 B, keyframe_176x144 6,936 -> 6,802 B, keyframe_1280x720 230,366 -> 218,908 B, keyframe_128x128_tiles2 4,289 -> 4,201 B, keyframe_256x128_tiles4 8,512 -> 8,513 B; recon raws unchanged in size; both libdav1d and libaom decode each committed artifact byte-identically to its recon raw; grid_128x64 is byte-identical old vs new (2,085 B) and stays unchanged; grid_128x64_mono, the 64x64 F0 4-frame pair, 4:4:4/4:2:2, mono, lossless, HBD and gop 4 controls unchanged; conformance matrix PASS 72 / FAIL 0 / SKIP 0 and the matrix doc refreshed. 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless chroma stay UV_DC_PRED; CFL is not searched; 64x64-frame artifacts use the pinned legacy path unchanged. TDD: the P3-8j 64x64 UV_DC_PRED control is replaced by 7 P3-8k cases (64x64 V_PRED, H_PRED and PAETH_PRED copies, UV_V_PRED angle delta -3, a coded TX_32X32 chroma residual under a non-DC UV mode, UV_D45_PRED top-right count on a non-rightmost leaf, flat-chroma UV_DC_PRED control); `chromaTarget420` is generalized to lumaB 64 (32x32 chroma arrays, DB 32) and the read-back oracle reads UV mode and angle on every non-monochrome 8x8/16x16/64x64 leaf (cfl_allowed 0 at 64x64) with the `uv2y(uvMode)` chroma direction. RED (`red_p3_8k_l6.log`): 7 cases, 1 passed / 6 failed, 758 assertions, 740 passed / 18 failed (64x64 leaves emitted UV_DC_PRED mode 0). GREEN focus 7/7 cases, 758 assertions; full l6 627/627 cases, 1,504,396 assertions; l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,092). `probe_p3_8k.py` 31 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8j CLI, new = P3-8k CLI; both decoders == recon on every case; chrV64/chrH64/chrPAETH64 target chroma SSE 1,120/1,504/31,027 -> 0; 64x64-leaf grids change; 8x8/16x16 targets and 4:4:4/4:2:2, mono, lossless, HBD and gop 4 controls byte-identical). Release CTest 25/25 in 313.49 s; Debug ASan CTest 25/25 in 2056.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 936 cases / 574.1 s, part 4 1,392 cases / 857.4 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.
- Checkpoint 1 CFL chroma search on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves (P3-8l) (2027-01-01): the 8-bit 4:2:0 keyframe grid chroma search now also competes the reference CFL candidate (UV_CFL_PRED) against the independent winner on the 8x8 and 16x16 leaves (cfl_allowed = 1; allintra ENC_MR cfl_level 1 -> itr_th = 2, enc_mode_config.c:6469-6472; full-loop call product_coding_loop.c:6879-6885). New entropy pair `writeCflAlphas`/`readCflAlphas` (entropy_coding.c:1060-1072; aom decodemv.c:150-176, called at :826-828 only when UV_CFL_PRED is decoded) with `cfl_sign_cdf` (8 symbols) and `cfl_alpha_cdf` (6 contexts x 16 symbols): defaults cabac_context_model.c:335-346, COPY_CDF :790-791, counter reset :2057-2058; the CFL_* macros (definitions.h:1112-1135) carry the same token sequences as the l16 rate_est.h copies. `chooseKeyframeChroma420<DB>` (DB 4/8 only) derives the CFL AC component from the leaf's luma reconstruction (`mdc::cflLumaSubsampling420Lbd`, `mdc::subtractAverage`), predicts over the leaf's DC predictor with `mdc::cflPredictLbd`, transforms/quantizes/inverse-transforms DCT_DCT at TX_4X4/TX_8X8 (`fwdTxfm2d4x4`/`8x8`, `quantizeFp4x4`/`8x8`, `invTxfm2dAdd4x4`/`8x8`), scores reconstruction SSE << 4 and `txbEstimateCoeffBits` cb/cr bits with fresh zeroed level/context buffers, then runs the md_cfl_rd_pick_alpha search (:3500-3631) over both planes, both nonzero signs and c = 0..15 with the itr_th = 2 early exit using `me.cflAlphaFacBits`; the final cost is `RDCOST(g.txtLambda, cflBits + uvRateCfl, cflDist << 4)` with `getIntraUvFastRate` at UV_CFL_PRED, and check_best_indepedant_cfl (:3850-3958) keeps the independent leaf only when strictly cheaper (ties select CFL). `encodeKeyframeGridLeaf16`/`8` reconstruct the luma leaf before the chroma search and emit `writeCflAlphas` after `writeUvMode` when the winner is UV_CFL_PRED; writeUvAngleDelta folds UV_CFL_PRED to DC_PRED (no angle symbol) and the chroma coefficients use the existing uv2y(UV_CFL_PRED) = DC_PRED direction. The 64x64 leaf (DB 32, cfl_allowed = 0), 8-bit 4:4:4/4:2:2, monochrome, HBD, lossless and the legacy 64x64 path are unchanged. Named re-baseline: only 2 of the 8 committed 4:2:0 grid pairs change: structural_keyframe_176x144.obu 6,802 -> 6,802 B (sha 367EE3C5... -> 642BC861...; recon 38,016 B 753BE886... -> 992654C1...), structural_keyframe_1280x720.obu 218,908 -> 218,892 B (75EA4F00... -> D5104516...; recon 1,382,400 B 9EAB6897... -> 46CAB8F9...); grid_128x64 (2,085 B), grid_128x128 (4,107 B), grid_192x128 (6,128 B), grid_176x168 (9,043 B), keyframe_128x128_tiles2 (4,201 B) and keyframe_256x128_tiles4 (8,513 B) are byte-identical old vs new; both libdav1d and libaom decode each committed artifact byte-identically to its recon raw; conformance matrix PASS 72 / FAIL 0 / SKIP 0 and the matrix doc refreshed. TDD: 6 new P3-8l cases (16x16 CFL with searched alphas U +4/V -3 -> joint sign 6, index 0x32; 16x16 zero-sign U plane -> sign 1, index 0x03 with the U magnitude symbol omitted; 8x8 CFL U +3/V +2 -> sign 7, index 0x21; 16x16 coded residual under CFL with DCT_DCT chroma transforms; flat chroma with luma AC keeping the independent UV_DC_PRED winner; 64x64 leaf never selecting CFL), a `CflTarget420`/`cflTarget420` oracle and `readCflAlphas` in the read-back; the P3-8j filter-intra fixture now selects UV_CFL_PRED (CFL cost 2,421,575 < independent 2,969,699) so its assertion changes from UV_V_PRED to UV_CFL_PRED and it no longer discriminates the mapped UV row (simulating the old DC row gives the same CFL winner). RED (`red_p3_8l_l6.log`): 6 cases, 2 passed / 4 failed, 922 assertions, 828 passed / 94 failed (old pipeline emitted UV_DC_PRED mode 0 on the 8x8/16x16 leaves); entropy RED compile error (`red_p3_8l_entropy_build.log`: cfl_alpha_cdf/cfl_sign_cdf not members of EcFrameContext). GREEN focus 6/6 cases, 1,217 assertions; full l6 633/633 cases, 1,505,617 assertions; l7 156/156 (109,012); l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,076). `probe_p3_8l.py` 28 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8k CLI, new = P3-8l CLI; both decoders == recon on every case; cfl16_31/cfl16_zeroU/cfl8_31 target chroma SSE 72/41/8 -> 0/0/0; cfl64, 4:4:4/4:2:2, mono, lossless, HBD and gop 4 controls byte-identical; 7 natural fixtures change, 5 unchanged including grid176x168). Release CTest 25/25 in 334.32 s; Debug ASan CTest 25/25 in 2070.39 s; GATE unchanged; FATE PASS 32 / FAIL 0; proof part 3 936 cases / 572.6 s, part 4 1,392 cases / 850.7 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.
- Checkpoint 1 independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 16x16 lossy leaves (P3-8m) (2027-01-01): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16`) now mirrors P3-8j on the high-bit-depth chain: 4:2:0 lossy chroma on a 16x16 leaf (8x8 chroma block, TX_8X8) runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) instead of fixed UV_DC_PRED. New helper `chooseKeyframeChroma420Hb` + `KeyframeChromaChoiceHb` (in `src/l6_pipeline/pipeline.cpp`, next to `keyframeHbdGeometryValid`). Candidate set: the 13 UV modes (UV_DC_PRED..UV_PAETH_PRED) with the 7 angle deltas for the directional ones (UV_V_PRED..UV_D67_PRED; 8*7+5 = 61 candidates). Fast loop: `analysis::temporal::highbd10Var8x8` (the `fn_ptr->vf_hbd_10` target, svt_aom_highbd_10_variance8x8_c, svt_psnr.c:146-163: sse = (sseLong+8)>>4, sum = (sumLong+2)>>2, var = sse - sum*sum/64, clamp >= 0) summed over Cb and Cr, then the reference stable selection sort (strict <). Full loop: the 16 lowest-SAD candidates plus UV_DC_PRED when it is absent (17). Per candidate: HBD chroma predictor via `intra::buildIntraPredictorsHigh(pred, 8, uv2y(uv), angle, 8, 8, al, above, nTop, nTR, left, nLeft, nBL, nctx, -1, false, bd)` from the reconstructed chroma edges, the decided chroma neighbour UV modes (new per-chroma-mi `uvModeAbove`/`uvModeLeft`, default UV_DC_PRED, updated over the 2x2 chroma mi by the chosen mode and reset to UV_DC_PRED in the 420 DC fallback) mapped through uv2y, and the reference luma-based top-right/bottom-left availability (`keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, 16, 0, 0, width, height)`; P3-8m omitted the reference frame-edge clamp on these counts and P3-8n adds it); the UV-derived tx type `l16_rdo::getIntraUvTxType(uv, TX_8X8, 1)`; `transforms::highbdFwdTxfmHb` (TxfmParamHb: txType tt, TX_8X8, bd, isHbd 1) -> `quantizeFpHb(cb, qt, scan8, 64, 0, qc, dq, &eob)` -> `invTxfm2dAddHb(dq, blk, 8, TX_8X8, tt, bd)` on Cb and Cr; reconstruction chroma SSE << 4; cb/cr coefficient bits from `l16_rdo::txbEstimateCoeffBits` (component chroma, TX_8X8, txTypeUv, reducedTxSet = true, zero skip/dc-sign contexts, frame-start default rate tables); `l16_rdo::getIntraUvFastRate(&me, f, BLOCK_16X16, 16, 16, px, py, false, 0, 0)` at luma row = the reference best_uv_mode row (emitted luma mode for a regular candidate, fimode_to_intramode[fi] for a filter-intra candidate; the P3-8m code passed the FI symbol DC row and P3-8n fixes that forward); `RDCOST(txtLambda, cb+cr+uvRate, chromaSSE << 4)` with the HBD keyframe full lambda (`keyframeHbdLambda(qindex)`), strict <. Emission: `writeUvMode(cfl_allowed = 1, choice.mode, chromaChosen ? uvMode : UV_DC_PRED)` and `writeUvAngleDelta(BLOCK_16X16, uvMode, angle)` when chosen; the 4:2:0 chroma coefficients are written with `writeBlockCoeffs(cna, qc, scan8, TX_8X8, BLOCK_8X8, eob, uvmiRow, uvmiCol, 1, uv2y(uvMode), COMPONENT_CHROMA, txType, qindex, 0, chromaMiCols, chromaMiRows)` and chroma recon comes from the inverse transform; the DC fallback stays. Unchanged: HBD 64x64 and 8x8 4:2:0 chroma (UV_DC_PRED), HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths and the legacy 64x64 path; CFL is not searched on HBD (no HBD CFL kernels; UV_CFL_PRED is not a candidate and no CFL alphas are emitted). No committed artifact changed (the only committed HBD artifact is 128x128 with four 64x64 leaves: CLI .obu byte-identical to structural_keyframe_10bit_128.obu 2,898 B and recon raw 49,152 B). TDD: 8 new l6 tests in `test_p4_10_hbd.cpp` (10-bit V_PRED with a custom chroma base, H_PRED, PAETH_PRED, UV_V_PRED angle +3, coded TX_8X8 chroma residual with a +192 corner delta, flat-chroma UV_DC_PRED control, 64x64 UV_DC_PRED control with recon == committed keyframe_10bit_128_recon.raw, 12-bit V_PRED with the scaled custom base); the new independent l7 read-back `readHbdChromaTile` reads every leaf's partition/skip/luma mode+angle/UV mode (+CFL alphas)/UV angle/filter-intra/luma coefficient/TX_8X8 chroma coefficient chain and checks the full CDF state and tell bound; `hbdChromaTarget420` builds the exact HBD independent predictor from a first walk's reconstructed chroma edges and base UV modes; `hbdChromaVBase` is the 10/12-bit scaled P3-8j vertical fixture; `Run` now carries `fc` so the 64x64 artifact control can read back the full CDF state. RED (`red_p3_8m_l6.log`): 8 cases, 2 passed / 6 failed, 734 assertions, 716 passed / 18 failed (old pipeline emitted UV mode 0 / angle 0 with nonzero target eobs; the two passing cases are the flat and 64x64 controls); GREEN focus 8 cases / 734 assertions; full l6 641/641 cases, 1,506,351 assertions (was 633/633, 1,505,617); l7 156/156 (109,012); l8 68/68 (11,585); l15 312/312 (31,611); l16 458/458 (7,402,982); l17 205/205 (167,885); l19 84/84 (187,244); CLI 79/79 (927,076). `probe_p3_8m.py` 18 cases plus 3 determinism re-checks, PROBE_OK (old = P3-8l CLI `av1_gpu_cli_p3_8l.exe`, new = P3-8m CLI `av1_gpu_cli_p3_8m.exe`; both libdav1d and libaom decode == recon on every case): chrH16_C420p10 OBU 3,077 -> 2,993 B target chroma SSE 5,960 -> 0; chrPAETH16_C420p10 3,078 -> 2,993 B SSE 11,582 -> 0; chrH16_C420p12 3,154 -> 3,088 B SSE 61,952 -> 0; natural fixtures change: grid128x96_C420p10 6,160 -> 5,995 B, grid80x72_C420p10 2,824 -> 2,805 B, grid80x80_C420p10 3,225 -> 3,153 B, grid176x144_C420p10 14,047 -> 13,896 B, grid128x96_C420p12 6,291 -> 6,219 B, luma SSE unchanged in every case; controls byte-identical: 128x128 10-bit (8,442 B), 128x128 12-bit (8,498 B), 128x64 10-bit (4,183 B), 72x72 10-bit (2,602 B), 72x72 12-bit (2,698 B), 128x96 10-bit 4:4:4 (17,685 B) / 4:2:2 (9,576 B) / mono (2,660 B), 128x96 lossless 10-bit (24,244 B), 8-bit 128x96 (5,956 B). Gates: Release CTest 25/25 in 312.13 s; Debug ASan CTest 25/25 in 2040.99 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 598.9 s and part 4 1,392 cases / 890.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Note on the angle fixture: at 10-bit the angle -3 target did not win (zero distortion but angle symbol rate 11,700 vs 8,619 for angle -1, RD cost 11,990,306 vs 10,946,395); probing target angles -3..+3 selects +3 (UV_V_PRED, angle 3, eobs 0/0), so the fixture is set to +3.
- Checkpoint 1 independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 8x8 lossy leaves (P3-8n) (2027-01-01): the HBD keyframe grid walk (`encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8`) now mirrors P3-8i on the high-bit-depth chain: 4:2:0 lossy chroma on an 8x8 leaf (4x4 chroma block, TX_4X4) runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) instead of fixed UV_DC_PRED. New l9 primitive `analysis::temporal::highbd10Var4x4` (the `fn_ptr->vf_hbd_10` target, svt_aom_highbd_10_variance4x4_c, svt_psnr.c:180 top-level HIGHBD_VAR(4, 4) instance; same `highbd10VarCore` accumulation and (sseLong+8)>>4 / (sumLong+2)>>2 shifts; var = sse - sum*sum/16 clamped >= 0), 1 new l9 case / 8 assertions. New helper `chooseKeyframeChroma420Hb4` + `KeyframeChromaChoiceHb4` (in `src/l6_pipeline/pipeline.cpp`, after `chooseKeyframeChroma420Hb`): the same 61 candidates (13 UV modes, 7 angle deltas for UV_V_PRED..UV_D67_PRED); fast loop `highbd10Var4x4` over Cb and Cr (4x4, stride 4) with the reference stable selection sort (strict <); full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17). Per candidate: `intra::buildIntraPredictorsHigh(pred, 4, uv2y(uv), angle, 4, 4, al, above, nTop, nTR, left, nLeft, nBL, nctx, -1, false, bd)` from the reconstructed chroma edges and neighbour UV modes (`uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`, mapped through uv2y), luma 8x8 availability via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, 8, 0, 0, width, height)` clamped to the frame edge (`nTR = min(4, cw - (uvX + 4))`, `nBL = min(4, ch - (uvY + 4))`); the UV-derived tx type `getIntraUvTxType(uv, TX_4X4, 1)`; `transforms::fwdTxfm2d4x4N2(res, cb, 4, tt, bd)` -> `quantizeFpHb(cb, qt, scan4, 16, 0, qc, dq, &eob)` -> `invTxfm2dAddHb(dq, blk, 4, TX_4X4, tt, bd)` on Cb and Cr; chroma recon SSE << 4; cb/cr coefficient bits from `txbEstimateCoeffBits` (component chroma, TX_4X4, txTypeUv, reducedTxSet true, zero skip/dc-sign contexts, frame-start default rate tables); `getIntraUvFastRate(&me, f, BLOCK_8X8, 8, 8, px, py, false, 0, 0)` with `f.mode` = the reference best_uv_mode row (emitted luma mode for a regular candidate, `fimodeToIntraMode[fi]` for a filter-intra candidate), `f.uvMode = uv`, `f.angleDelta = {0, angle}`; `RDCOST(txtLambda, cb+cr+uvRate, chromaSSE << 4)` with the HBD keyframe full lambda (`keyframeHbdLambda(qindex)`), strict <. Emission: `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` computes the choice before emission when `!monochrome && !chroma444 && !chroma422 && txtTables`, writes `writeUvMode(cfl_allowed = 1, choice.mode, chromaChosen ? uvMode : UV_DC_PRED)` and `writeUvAngleDelta(BLOCK_8X8, uvMode, angle)` when chosen; the 4:2:0 chroma branch of a chosen winner updates `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`, writes `writeBlockCoeffs(cna, qc, scan4, TX_4X4, BLOCK_4X4, eob, uvmiRow, uvmiCol, 1, uv2y(uvMode), COMPONENT_CHROMA, txType, qindex, 0, chromaMiCols, chromaMiRows)` and recon from `chroma.predU/V` and returns; the DC fallback resets the two arrays to UV_DC_PRED. Fix-forwards (found by decoder validation of this slice; P3-8m corrections): (1) the P3-8m 16x16-leaf helper `chooseKeyframeChroma420Hb` used `nTR = nBL = 8` whenever the luma table said available and never clamped to the frame edge; on partial right-edge superblock columns (width not a multiple of 16: 88x72, 72x88) fewer than 8 chroma reference pixels exist, so the search read past the above row. The reference is `n_topright_px = clamp(xr, 0, txwpx)`, `n_bottomleft_px = clamp(yd, 0, txhpx)` with `xr = cw - (uvX + 8)`, `yd = ch - (uvY + 8)` (reconintra.c:1739-1754, :1804-1820). P3-8n clamps both helpers (the 4x4 one defensively) and the test oracle `hbdChromaTarget420`; the old P3-8m CLI 88x72 recon disagreed with libdav1d/libaom in 827 of 19,008 16-bit samples (first at chroma U (40,12); the old 72x88 recon matched at 0 differences), while before the clamp the new P3-8n CLI itself disagreed in 733 of 19,008 on 88x72 (first at chroma U (39,15), the bottom-right pixel of leaf 4) and 66 of 19,008 on 72x88 (first at chroma U (32,37)); after the clamp the P3-8n CLI recon == libdav1d == libaom on both 88x72 and 72x88 (0 differences of 19,008 each). (2) P3-8m passed `choice.mode` (the FI symbol DC_PRED) to `chooseKeyframeChroma420Hb`; the reference luma row is `fimode_to_intramode[fi]` for a filter-intra candidate. P3-8n passes the mapped row; output-neutral on every probe fixture. Unchanged: HBD 64x64 4:2:0, HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths (code untouched), the legacy 64x64 path; CFL is not searched on HBD (no HBD CFL kernels; UV_CFL_PRED is not a candidate and no CFL alphas are emitted). No committed artifact changed (the only committed HBD artifact is 128x128 with four 64x64 leaves: CLI .obu byte-identical old vs new 8,442 B; committed structural_keyframe_10bit_128.obu / keyframe_10bit_128_recon.raw unchanged). TDD: 1 new l9 case (`l9 temporal highbd10Var4x4 instance`: mixed, zero and constant-offset cases with stride-8 poison, 8 assertions) and 9 new l6 tests in `test_p4_10_hbd.cpp` (10-bit V_PRED/H_PRED/PAETH_PRED 8x8-leaf targets on 72x72 leaf 17 with a custom V-base, angle +3 zero residual, coded residual under non-DC (`UV_SMOOTH_V_PRED` with eobsU/V > 0, read-back validates TX_4X4 + CDFs + tell), flat-chroma UV_DC_PRED control, 12-bit V_PRED, 80x72 mixed geometry with leaf 0 64x64 DC and leaf 6 8x8 V_PRED, 88x72 16x16 leaf 4 D45 target requiring the clamped top-right count of 4); new `hbdChromaVBaseAt(cw, ch, uvX, uvY, bd, bu, bv)` generalizes `hbdChromaVBase` (existing (56,40) call unchanged); `hbdChromaTarget420` mirrors the clamp. RED: l9 compile error `'highbd10Var4x4': is not a member of 'analysis::temporal'` (`red_p3_8n_l9_build.log`); l6 `red_p3_8n_l6.log`: 7 cases, 1 passed / 6 failed, 907 assertions, 889 passed / 18 failed (old pipeline emitted UV mode 0 / angle 0 with nonzero target eobs and recon diffs 12/24; only the flat-chroma control passed; the 7 cases were the initial set before the V-base/angle/88x72 fixtures were added). GREEN: `green_p3_8n_l9_focus.log` 1 case / 8 assertions; `green_p3_8n_focus.log` (P3-8m*+P3-8n*) 17 cases / 1,955 assertions; l7 156/156 (109,012); l8 68/68 (11,585); l15 312/312 (31,611); l16 458/458 (7,402,982); l17 205/205 (167,885); l19 84/84 (187,244); full l9 378/378 (292,340; was 377/377, 292,332); CLI 79/79 (927,076); full l6 650/650 cases, 1,507,572 assertions (was 641/641, 1,506,351). `probe_p3_8n.py` 23 cases plus 4 determinism re-checks, `cases=23 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8m CLI `av1_gpu_cli_p3_8m.exe`, new = P3-8n CLI `av1_gpu_cli_p3_8n.exe`; both libdav1d and libaom-av1 decode == recon on every new-CLI case; the old P3-8m CLI's 88x72 recon disagrees with both decoders and is recorded as old_ok=False in that one baseline row): 8x8-leaf HBD chroma targets chrH8_C420p10 OBU 1,304 -> 1,289 B target chroma SSE 876 -> 0; chrPAETH8_C420p10 1,306 -> 1,289 B SSE 1,116 -> 0; chrPAETH8_C420p12 1,353 -> 1,348 B SSE 400 -> 0; HBD 4:2:0 grids with 8x8 leaves change: grid72x72_C420p10 2,602 -> 2,575 B, grid72x72_C420p12 2,698 -> 2,685 B, grid80x72_C420p10 2,805 -> 2,775 B, grid88x72_C420p10 2,904 -> 2,872 B (old 88x72 recon mismatched both decoders in 827 of 19,008 16-bit samples; new recon == both), grid72x88_C420p10 3,098 -> 3,072 B, grid72x64_C420p10 2,403 -> 2,390 B, grid64x72_C420p10 2,373 -> 2,345 B; luma SSE unchanged in every case; controls byte-identical old vs new: grid128x96_C420p10 5,995 B, grid128x96_C420p12 6,219 B, grid80x80_C420p10 3,153 B, grid176x144_C420p10 13,896 B, grid128x128_C420p10 8,442 B, grid128x128_C420p12 8,498 B, grid128x64_C420p10 4,183 B, grid128x96_C444p10 17,685 B, grid128x96_C422p10 9,576 B, grid128x96_Cmono10 2,660 B, lossless 128x96_C420p10 24,244 B, 8-bit grid128x96_C420 5,956 B, 8-bit grid72x72_C420 2,589 B; determinism re-checks: chrH8_C420p10 1,289 B, chrPAETH8_C420p10 1,289 B, grid72x72_C420p10 2,575 B, grid80x72_C420p10 2,775 B. The committed 128x128 10-bit artifact stays byte-identical (four 64x64 leaves only; CLI .obu unchanged 8,442 B and the l6 64x64 control recon == committed keyframe_10bit_128_recon.raw; no committed artifact changed). Gates: Release CTest 25/25 in 312.27 s; Debug ASan CTest 25/25 in 2064.37 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 579.4 s and part 4 1,392 cases / 863.5 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Fixture finding: with the default smooth chroma gradient a V_PRED target that PAETH matches up to rounding selects UV_PAETH_PRED (PAETH has no angle-delta symbol), so the V fixtures use `hbdChromaVBaseAt`; the coded-residual fixture uses a vertical ramp offset (row r: +64*r in U, -64*r in V) so a non-DC mode wins with coded TX_4X4 coefficients. Named remaining gap at P3-8n: the 8-bit `chooseKeyframeChroma420<8>` helper (P3-8j..P3-8l) still had the same unclamped top-right count; the 8-bit 88x72 CLI recon disagreed with libdav1d/libaom (512 differing bytes of 19,008); fixed forward by P3-8o (see the P3-8o bullet).
- Checkpoint 1 frame-edge clamp on the 8-bit 4:2:0 keyframe 16x16-leaf chroma search (P3-8o) (2027-01-01): fixes forward the P3-8j..P3-8l independent chroma search, which ignored the reference frame-edge clamp and read zero plane padding past partial right/bottom superblock edges. `chooseKeyframeChroma420<DB>` now clamps the top-right and bottom-left chroma reference counts to the frame edge (`nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0`, `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0`; reference `n_topright_px = clamp(xr, 0, txwpx)`, `n_bottomleft_px = clamp(yd, 0, txhpx)` with `xr = cw - (uvX + DB)`, `yd = ch - (uvY + DB)`, reconintra.c:1739-1754, :1804-1820). The DB=8 (16x16 leaf, 8x8 chroma) instantiation was the defect; the DB=4 (8x8 leaf) form is defensive and the DB=32 (64x64 leaf) branch already used the tile/frame-limited count (P3-8k). The test oracle `chromaTarget420` mirrors the clamp. 2 new P3-8o tests in `test_p4_3_keyframe_grid.cpp`: 88x72 leaf 4 at (64,16) D45 target (requires clamped `nTR = 4`) and 72x88 leaf 15 at (32,64) UV_D203_PRED target (requires clamped `nBL = 4`; only `p_angle > 180` consumes bottom-left pixels). RED `red_p3_8o_l6.log`: 2 cases, 0 passed / 2 failed, 922 assertions, 917 passed / 5 failed (88x72 old emitted UV mode 13 with eobs 13/13 and recon diff 105; 72x88 old selected UV_D203_PRED with eobs 0/0 but 1 recon pixel differed). GREEN `green_p3_8o_focus.log` (P3-8i..P3-8o) 26 cases / 6,731 assertions; full l6 652/652, 1,508,494 (was 650/650, 1,507,572); l7 156/156 (109,012); l8 68/68 (11,585); l15 312/312 (31,611); l16 458/458 (7,402,982); l17 205/205 (167,885); l19 84/84 (187,244); full l9 378/378 (292,340); CLI 79/79 (927,076). `probe_p3_8o.py` 42 cases plus 4 determinism re-checks, `cases=42 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8n CLI `av1_gpu_cli_p3_8n.exe`, new = P3-8o CLI `av1_gpu_cli_p3_8o.exe`; both libdav1d and libaom-av1 decode == recon on every new-CLI case; the 13 old-baseline rows whose old 8-bit recon disagreed with both decoders are recorded as old_ok=False while the old encoder exit code is still 0): the 13 previously mismatching 8-bit 4:2:0 shapes now agree with both decoders: 88x72 512 differing bytes of 19,008 -> 0; 88x88 976 of 23,232 -> 0; 88x64 340 of 16,896 -> 0; 88x80 728 of 21,120 -> 0; 104x88 40 of 27,456 -> 0; 88x104 1,481 of 27,456 -> 0; 88x120 2,111 of 31,680 -> 0; 152x72 499 of 32,832 -> 0; 88x40 45 of 10,560 -> 0; 40x88 20 of 10,560 -> 0; 24x88 133 of 6,336 -> 0; 88x56 147 of 14,784 -> 0; 56x88 86 of 14,784 -> 0 (old mismatch = recon vs libdav1d and vs libaom; libdav1d == libaom on every scan case); 15 streams change: those 13 plus grid72x88_C420 3,092 -> 3,093 B and grid72x80_C420 2,952 -> 2,953 B (old recon matched the decoders on those two; the clamped candidate costs change the UV selection); OBU sizes of the 13: grid88x72_C420 2,873 -> 2,871 B, grid88x88_C420 3,373 -> 3,372 B, grid88x64_C420 2,646 -> 2,643 B, grid88x80_C420 3,229 -> 3,229 B, grid104x88_C420 4,008 -> 4,008 B, grid88x104_C420 4,718 -> 4,718 B, grid88x120_C420 5,066 -> 5,055 B, grid152x72_C420 5,118 -> 5,108 B, grid88x40_C420 2,400 -> 2,400 B, grid40x88_C420 1,633 -> 1,632 B, grid24x88_C420 662 -> 664 B, grid88x56_C420 2,581 -> 2,580 B, grid56x88_C420 2,759 -> 2,764 B; luma SSE unchanged in every case; controls byte-identical old vs new: 21 8-bit 4:2:0 geometries (72x72, 104x72, 120x72, 72x104, 72x136, 136x72, 96x72, 80x72, 104x64, 64x104, 64x88, 88x24, 64x72, 72x64, 128x96 5,956 B, 176x144 13,581 B, 176x168 18,056 B, 128x128 8,197 B, 192x128 12,271 B, 256x128 16,417 B, 128x64 4,141 B), 88x72 4:4:4 8,643 B / 4:2:2 4,686 B / mono 1,307 B / lossless 7,963 B / 10-bit 4:2:0 2,872 B, and 72x88 10-bit 4:2:0 3,072 B; determinism re-checks: grid88x72_C420 2,871 B, grid72x88_C420 3,093 B, grid88x88_C420 3,372 B, grid72x80_C420 2,953 B. No committed artifact changed: `av1_cli_tests` 79/79 pass (the committed grid pairs and the structural keyframe artifacts are unchanged) and the probe's committed-geometry controls are byte-identical old vs new. Gates: Release CTest 25/25 in 312.73 s; Debug ASan CTest 25/25 in 2019.83 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 585.4 s and part 4 1,392 cases / 868.3 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Affected 8-bit 4:2:0 geometry: W or H with mod 16 == 8 and mod 64 in {24, 40, 56} (a 16x16 leaf with only 8 luma / 4 chroma pixels remaining to the frame edge); 8-bit 72x88 and 72x80 also re-code (valid before and after) because the clamped candidate costs change the UV selection. Named remaining gaps at P3-8o: independent chroma UV search stays UV_DC_PRED on 8-bit 4:4:4/4:2:2 and on HBD 4:4:4/4:2:2/64x64 (the HBD 4:2:0 64x64 part is fixed forward by P3-8p); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms and the full reference-shaped HBD full-RD low-delay P decision remain open.
- Checkpoint 1 independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 64x64 lossy leaves (P3-8p) (2027-01-01): `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf64` 4:2:0 chroma now runs the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) on the 32x32 chroma block (TX_32X32, cfl_allowed 0), the HBD analog of P3-8k. New `chooseKeyframeChroma420Hb32` searches 61 candidates with visible-region highbd10Var32x32Rect, reference stable sort, 16+DC full loop, buildIntraPredictorsHigh, HBD forward/quantizeFpHb(logScale 1)/inverse, txbEstimateCoeffBits, getIntraUvFastRate at BLOCK_64X64, RDCOST with the HBD keyframe lambda and chroma SSE << 4; writeUvMode(0), writeUvAngleDelta(BLOCK_64X64), TX_32X32 chroma coefficients and recon at uv2y(uvMode) are emitted, and uvModeAbove/Left are updated over the 8x8 chroma mi. Named re-baseline of the single committed HBD artifact: structural_keyframe_10bit_128.obu 2,898 -> 2,831 B (sha D57C0BA4... -> 23F029C1...) and keyframe_10bit_128_recon.raw (sha F454D881... -> 39193726...), old CLI reproduces the old pair, new CLI decoders == new recon. Tests: 9 new P3-8p cases in `test_p4_10_hbd.cpp`; the P3-8m 64x64 DC/artifact control is replaced by the flat 128x128 DC control, the P3-8n 80x72 mixed case now expects the searched 64x64 leaf 0 to select UV_H_PRED angle 0, and the P3-8m 16x16 angle/coded-residual fixtures are retargeted. RED `red_p3_8p_l6.log`: 9 cases, 2 passed / 7 failed, 463 assertions, 440 passed / 23 failed (old DC-only code: UV mode 0 instead of V/H/PAETH/D45, eobs 497/528/382/201, V/H/12-bit recon diffs 448/512/704). GREEN `focus_p3_8mnp_l6.log` (P3-8m/P3-8n/P3-8p) 25 cases / 2,392 assertions; full l6 660/660, 1,508,864 (was 652/652, 1,508,494); l7 156/156 (109,012); l8 68/68 (11,585); l15 312/312 (31,611); l16 458/458 (7,402,982); l17 205/205 (167,885); l19 84/84 (187,244); l9 378/378 (292,340); CLI 79/79 (926,841). Named re-baseline (`regen_p3_8p_artifacts.py`, `regen_p3_8p_artifacts.log`): the old P3-8o CLI reproduces the committed pair byte-for-byte (`structural_keyframe_10bit_128.obu` 2,898 B sha D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15; `keyframe_10bit_128_recon.raw` 49,152 B sha F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C); the new P3-8p CLI writes `structural_keyframe_10bit_128.obu` 2,831 B sha 23F029C1521F43071CD84672DE522A7EFE3C3DF6ECDC1A20902B5FC51ACCE515 and `keyframe_10bit_128_recon.raw` 49,152 B sha 39193726A512F6F2D031F09EF5C00AC09CE9BDF4681FBEFC24C81565968E084C, and both libdav1d and libaom-av1 decode the new OBU to exactly the new recon (49,152 B). `av1_cli_tests` 79/79 (the hardcoded artifact size check is now 2,831 B). `probe_p3_8p.py` 32 cases plus 4 determinism re-checks, `cases=32 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8o CLI `av1_gpu_cli_p3_8o.exe`, new = P3-8p CLI `av1_gpu_cli_p3_8p.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 13 changed streams are artifact128x128_C420p10 2,898 -> 2,831 B, target64V_C420p10 3,616 -> 3,464 B, target64H_C420p10 3,558 -> 3,463 B, target64PAETH_C420p10 3,897 -> 3,464 B (the target block of each is the angle-0 V/H/PAETH predictor of the reconstructed 64x64-leaf chroma edges, so the new search selects the non-DC UV mode there), grid104x72_C420p10 3,464 -> 3,444 B, grid72x104_C420p10 4,612 -> 4,396 B, grid104x104_C420p10 7,512 -> 7,263 B, grid128x128_C420p10 8,442 -> 8,240 B, grid192x128_C420p10 12,643 -> 12,309 B, grid64x128_C420p10 4,393 -> 4,310 B, grid128x128_C420p12 8,498 -> 8,453 B, grid104x72_C420p12 3,506 -> 3,506 B, grid192x128_C420p12 12,701 -> 12,551 B; luma SSE unchanged in every case. Controls byte-identical old vs new (19): 8-bit 128x128/88x72/72x88/72x72 C420; 8-bit 128x128 4:4:4/4:2:2/mono; HBD 128x128 4:4:4/4:2:2/mono; lossless 128x128 C420, 128x128 C420p10 and 64x64 C420p10; and the HBD 4:2:0 natural shapes 64x64, 72x72, 80x72, 88x72, 96x72 and 128x96 where the 64x64-leaf search still selects UV_DC_PRED (DC wins the RD on those grid sources). Determinism bytes: grid128x128_C420p10 8,240; grid104x104_C420p10 7,263; grid192x128_C420p12 12,551; grid104x72_C420p10 3,444. Gates: Release CTest 25/25 in 315.80 s; Debug ASan CTest 25/25 in 2060.22 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated: 10-bit artifact rows 2,898 -> 2,831 B and the P4-10a note updated); proof part 3 936 cases / 596.1 s and part 4 1,392 cases / 886.3 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Named remaining gaps at P3-8p: independent chroma UV search stays UV_DC_PRED on 8-bit 4:4:4/4:2:2 and on HBD 4:4:4/4:2:2; CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.
- Checkpoint 1 independent chroma UV mode search on the 8-bit 4:4:4 keyframe 8x8 lossy leaves (P3-8q) (2027-01-02): `encodeKeyframeGridLeaf8`'s 4:4:4 lossy chroma now runs the shared independent chroma search `chooseKeyframeChroma420<8>` (new trailing `bool chroma444 = false`) mapped to AV1-spec 4:4:4 geometry: an 8x8 chroma block at luma coordinates (uvX = px, uvY = py), TX_8X8, the luma 8x8 availability tables with the P3-8o frame-edge clamp, 61 candidates, variancePair8x8 fast loop, reference stable sort, 16+DC full loop, buildIntraPredictorsUv 8x8 from the reconstructed chroma edges and above/left UV modes via uv2y, the UV-derived tx type, fwdTxfm2d8x8/quantizeFp8x8(uscan8)/invTxfm2dAdd8x8, chroma SSE << 4, txbEstimateCoeffBits at TX_8X8, getIntraUvFastRate at BLOCK_8X8 under the leaf's luma mode (filter-intra winners map through fimodeToIntraMode), the keyframe lambda and strict '<'. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (enc_intra_prediction.c:442-443, product_coding_loop.c:7466-7734), so this is the same search mapped to 4:4:4, not a verbatim SVT 4:4:4 path; CFL is not searched on 4:4:4 yet (lumaRecon stays nullptr and the CFL block is gated off). Emission: writeUvMode(cfl_allowed = 1, luma mode, chosenUv), writeUvAngleDelta(BLOCK_8X8, chosenUv, chosenAngle), chroma writeBlockCoeffs at TX_8X8/BLOCK_8X8 with g.uscan8 and uv2y(uvMode) as the intra direction, recon from predU/predV, uvModeAbove/Left updates, then return before the 4:4:4 DC fallback (now only the no-txtTables case). Fix-forward: the 4:4:4 16x16/8x8 leaves (and the leaf-8 fallback) now write chroma coefficients at the 4-slot stride (idx*4096) matching the leaf-64 layout, and pipeline.h documents the per-leafs chroma stride. Tests: 8 new P3-8q cases in test_p4_3_keyframe_grid.cpp plus the ChromaTarget444 oracle (72x72 leaf 17 V/H/PAETH copies, angle -3, +48 coded residual under a non-DC mode, flat DC control; 88x72 leaf 21 D45 with nTR = 8; 72x72 leaf 3 D203 with nBL = 8). RED red_p3_8q_l6_final_behavior.log (pre-slice pipeline with the store stride fixed forward, search absent): 8 cases, 1 passed / 7 failed, 2,924 assertions, 2,902 passed / 22 failed (old code emitted UV mode 0 on the targets; eobs 29/29, 3/3, 8/8, 15/7, 40/40, 3/3; D45/D203 recon diffs 113/97); on the unmodified HEAD pipeline the same tests first exposed the pre-existing 4:4:4 chroma output-slot collision (red_p3_8q_l6_final.log: 2,320 passed / 604 failed, 582 of them bad == 0 coefficient-slot mismatches), fixed forward to idx*4096. GREEN green_p3_8q_l6.log (P3-8q focus) 8/8, 2,924 assertions; full l6 668/668, 1,511,788 (was 660/660, 1,508,864); l7 156/156 (109,012); l8 68/68 (11,585); l15 312/312 (31,611); l16 458/458 (7,402,982); l17 205/205 (167,885); l19 84/84 (187,244); l9 378/378 (292,340); CLI 79/79 (926,841). probe_p3_8q.py 30 cases plus 4 determinism re-checks, cases=30 failed=0 ALL_OK=True, PROBE_OK=True (old = P3-8p CLI av1_gpu_cli_p3_8p.exe, new = P3-8q CLI av1_gpu_cli_p3_8q.exe; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 10 changed streams are grid72x72_C444 7,319 -> 7,182 B, grid88x72_C444 8,643 -> 8,437 B, grid72x88_C444 8,663 -> 8,524 B, grid96x72_C444 9,818 -> 9,669 B, grid104x72_C444 11,958 -> 11,801 B, grid72x104_C444 12,702 -> 12,561 B, grid88x88_C444 10,248 -> 10,078 B, target8V_C444 3,658 -> 3,584 B, target8H_C444 3,658 -> 3,584 B, target8PAETH_C444 3,660 -> 3,584 B; luma SSE unchanged in every case. Controls byte-identical old vs new (20): C444 128x128/64x64/64x128/128x64 and 104x104 (64x64 leaves only; not searched in this slice), C444 80x80 (64x64 + 16x16 leaves; 4:4:4 16x16 is not searched in this slice), C420 128x128/72x72/88x72/72x88, C422 128x128/72x72/88x72/72x88, Cmono 128x128, C444p10/C422p10/C420p10 128x128, lossless 72x72 and 128x128 C444. Determinism bytes: grid72x72_C444 7,182; grid88x72_C444 8,437; grid72x88_C444 8,524; grid88x88_C444 10,078. No committed artifact changed. Gates: Release CTest 25/25 in 331.37 s; Debug ASan CTest 25/25 in 2064.46 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 582.4 s and part 4 1,392 cases / 855.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Named remaining gaps at P3-8q: independent chroma UV search stays UV_DC_PRED on 8-bit 4:4:4 16x16/64x64 leaves and on 8-bit 4:2:2 and HBD 4:4:4/4:2:2; on 4:4:4 the CFL candidate is not searched; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.
- Checkpoint 1 independent chroma UV mode search on the HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves (P3-8r) (2027-01-02): `src/l6_pipeline/pipeline.cpp`: `chooseKeyframeChroma420Hb` gains a trailing `bool chroma444 = false`; for 4:4:4 the 8x8 HBD luma leaf's chroma block is 8x8 at luma coordinates (`uvX = px`, `uvY = py`), so the existing HBD 8x8-chroma search runs on the HBD 4:4:4 chain: 61 candidates (13 UV modes; 7 angle deltas -3..+3 for the directional modes), `analysis::temporal::highbd10Var8x8` fast loop over Cb/Cr with the reference stable selection sort, full loop over the 16 lowest candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsHigh` 8x8 from the reconstructed 4:4:4 edges and the above/left UV neighbour modes mapped through `uv2y`, `getIntraUvTxType(c.uv, TX_8X8)` tx type, `quantizeFpHb` -> `invTxfm2dAddHb`, chroma SSE << 4, `txbEstimateCoeffBits` at TX_8X8, `getIntraUvFastRate` at BLOCK_8X8/bwidth 8/bheight 8 under the leaf's luma mode (a filter-intra winner maps to `fimodeToIntraMode[fi]`), RDCOST with the HBD keyframe lambda and strict '<'. Availability: the luma 8x8 tables via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 8 and the P3-8o frame-edge clamp `nTR = haveTR ? min(8, cw - (uvX + 8)) : 0`, `nBL = haveBL ? min(8, ch - (uvY + 8)) : 0`. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling in its intra chroma predictor and independent-mode search (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:4:4 geometry, not a verbatim SVT 4:4:4 path; CFL is not searched on the HBD path (no HBD CFL kernels). `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` runs the search when `!monochrome && chroma444 && txtTables != nullptr`, emits `writeUvMode(cfl_allowed = 0, luma mode, chosenUv)`, `writeUvAngleDelta(BLOCK_8X8, chosenUv, chosenAngle)` when `chroma444Chosen`, per-plane chroma `writeBlockCoeffs` at TX_8X8/BLOCK_8X8 with `scan8`, `uv2y(uvMode)` as the intra direction and the chosen tx type, writes the recon from `crec` into `crecon` at (uvX, uvY), updates `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`, and returns before the 4:4:4 DC fallback, which now covers only the no-txtTables case. `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: 9 new P3-8r cases plus the `HbdChromaTarget444` oracle (`hbdChromaTarget444` + `fillChroma444Hbd`); `runTxt` and `readHbdChromaTile` take a trailing `chroma444` flag (chroma W/H, 4:4:4 UV mode/angle delta after the luma mode, leaf-8 TX_8X8 chroma back at luma coordinates). Cases: 72x72 leaf 17 at (64,64) V_PRED copy (steep base `u = (x*100 + y*28 + 116) & 1023`), H_PRED, PAETH, UV angle -3 on V_PRED, coded residual under a non-DC mode (+192 corner delta, asserts mode != DC and eobs > 0), flat DC control, 88x72 leaf 21 at (64,64) D45 with nTR = 8, 72x72 leaf 3 at (64,16) D203 with nBL = 8, and a 12-bit V copy. RED (`red_p3_8r_l6.log`, unmodified HEAD pipeline + final tests): 9 cases, 1 passed / 8 failed, 1,214 assertions, 1,184 passed / 30 failed; old HBD 4:4:4 leaf 8 emitted UV mode 0 (DC): V 0 vs 1 with eobs 29/29 and recon diff 120; H 0 vs 2, eobs 3/3, diff 128; PAETH 0 vs 12, eobs 8/8, diff 121; angle 0 vs 1 and 0 vs -3, eobs 15/15, diff 118; coded residual mode 0 vs != DC; D45 0 vs 3, eobs 35/35, diff 123; D203 0 vs 7, eobs 10/10, diff 124; 12-bit V 0 vs 1, eobs 29/29, diff 128. GREEN (`green_p3_8r_l6.log`): 9/9 cases, 1,214 assertions. Full l6 (`green_p3_8r_l6_full.log`): 677/677 cases, 1,513,002 assertions (was 668/668, 1,511,788). `probe_p3_8r.py`: 40 cases plus 4 determinism re-checks, `cases=40 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8q CLI `av1_gpu_cli_p3_8q.exe`, new = P3-8r CLI `av1_gpu_cli_p3_8r.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case): 13 changed HBD 4:4:4 streams: grid72x72_C444p10 7,386 -> 7,256 B, grid88x72_C444p10 8,722 -> 8,504 B, grid72x88_C444p10 8,727 -> 8,599 B, grid96x72_C444p10 9,921 -> 9,761 B, grid104x72_C444p10 12,065 -> 11,920 B, grid72x104_C444p10 12,829 -> 12,694 B, grid88x88_C444p10 10,328 -> 10,157 B, grid72x72_C444p12 7,485 -> 7,419 B, grid88x72_C444p12 8,799 -> 8,724 B, grid72x88_C444p12 8,840 -> 8,768 B, target8V_C444p10 3,700 -> 3,634 B, target8H_C444p10 3,701 -> 3,634 B, target8PAETH_C444p10 3,704 -> 3,634 B; luma SSE unchanged in every case. Controls byte-identical old vs new (27): HBD C444p10 192x128 (64x64 leaves only), 128x128, 64x64, 64x128, 128x64, 80x80, 104x104; C444p12 128x128; 8-bit C444 128x128, 72x72, 88x72, 72x88; C420 128x128, 72x72; C422 128x128; C420p10 128x128, 72x72, 88x72, 80x72; C422p10 128x128, 72x72; Cmono10 128x128; C420p12 128x128, 72x72; lossless 72x72 C444p10, 128x128 C444p10, 72x72 C444. Determinism bytes: grid72x72_C444p10 7,256; grid88x72_C444p10 8,504; grid72x72_C444p12 7,419; target8V_C444p10 3,634. No committed artifact changed. Gates: Release CTest 25/25 in 314.72 s; Debug ASan CTest 25/25 in 2098.74 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 566.5 s and part 4 1,392 cases / 846.5 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Named remaining gaps at P3-8r: independent chroma UV search stays UV_DC_PRED on the HBD 4:4:4 16x16/64x64 leaves, the HBD 4:2:2 leaves, the 8-bit 4:4:4 16x16/64x64 leaves, the 8-bit 4:2:2 leaves, monochrome, lossless and the legacy path; on 4:4:4 the CFL candidate is not searched; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.
- Checkpoint 1 independent chroma UV mode search on the 8-bit 4:4:4 keyframe 16x16 lossy leaves (P3-8s) (2027-01-02): `src/l6_pipeline/pipeline.cpp`: new local `variancePair16x16` (two-buffer VAR(16,16) via `analysis::varianceCore(a, 16, b, 16, 16, 16, sse, &sum)`, same rounding as `variancePair8x8`), the 16x16 fast-loop metric; `chooseKeyframeChroma420<DB>` is extended to DB = 16: `fastCost[i] = variancePair16x16(pred[0], srcBuf[0], &sse) + variancePair16x16(pred[1], srcBuf[1], &sse)`, `txSizeInt = TX_16X16`, full-loop `fwdTxfm2d16x16(res, cb, 16, tt)` -> `quantizeFp16x16(cb, g.qt, g.lscan16, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAdd16x16(dq[comp], blk, 16, tt)`; the shared search body runs 61 candidates (13 UV modes; 7 angle deltas -3..+3 for the directional modes), the reference stable selection sort, the 16 lowest candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsUv` 16x16 from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes mapped through `uv2y`, `getIntraUvTxType(c.uv, TX_16X16)` tx type, chroma SSE << 4, `txbEstimateCoeffBits` at TX_16X16, `getIntraUvFastRate` at BLOCK_16X16/bwidth 16/bheight 16 under the leaf's luma mode (a filter-intra winner maps to `fimodeToIntraMode[fi]`), RDCOST with the keyframe lambda and strict '<'. For 4:4:4 the chroma block is 16x16 at luma coordinates (`uvX = px`, `uvY = py`), the availability is the luma 16x16 table (`keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 16) with the P3-8o frame-edge clamp `nTR = haveTR ? min(16, cw - (uvX + 16)) : 0`, `nBL = haveBL ? min(16, ch - (uvY + 16)) : 0`, and the CFL block stays gated to DB = 4/8. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling in its intra chroma predictor and independent-mode search (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:4:4 geometry, not a verbatim SVT 4:4:4 path; CFL is not searched on 4:4:4 (lumaRecon stays nullptr and the CFL block is gated off). `encodeKeyframeGridLeaf16` runs the search when `!monochrome && chroma444 && txtTables != nullptr`, with `uvRow = (filterIntra != FILTER_INTRA_MODES) ? fimodeToIntraMode[filterIntra] : choice.mode`; the UV symbol uses `chosenUv = chromaChosen ? chroma.uvMode : (chroma444Chosen ? chroma444Choice.uvMode : UV_DC_PRED)` and `chosenAngle` likewise, emits `writeUvMode(cflAllowed = 1, choice.mode, chosenUv)`, `writeUvAngleDelta(BLOCK_16X16, chosenUv, chosenAngle)` when `chromaChosen || chroma444Chosen`, and the `if (g.chroma444)` branch first handles `chroma444Chosen`: updates `uvModeAbove[uvmiCol+cc]`/`uvModeLeft[uvmiRow+rr]` for the 4x4 chroma mi, derives `uvDir = uv2y(chroma444Choice.uvMode)`, per plane stores the 256 quantized coefficients at `(size_t)idx * 4096` and `eobs[idx]`, writes `writeBlockCoeffs` at TX_16X16/BLOCK_16X16 with `g.lscan16`, `uvDir`, `COMPONENT_CHROMA`, the chosen tx type, `g.qindex`, 0, `g.chromaMiCols`, `g.chromaMiRows`, copies `crec[y*16+x]` to `crecon[(uvY+y)*cw+uvX+x]`, and returns; the no-txtTables DC fallback is a 16x16 DC_PRED block coded as one TX_16X16 DCT_DCT TU per plane. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: `chromaTarget444` generalized to db = lumaB (8 or 16; log2 2 for 16; kTr16 = {255,85,119,85,127,85,119,85}, kBl16 = {84,16,84,0,84,16,84,0}; above/left[2][32], pred[2][256]); `readBack` reads the 4:4:4 leaf-16 TX_16X16 chroma with `uvDir` (was `entropy::DC_PRED`) and accumulates chromaEnergy. 10 new P3-8s cases: 80x80 leaf 9 at (64,64): (1) V_PRED copy on the steep base `u = (x*25 + y*7 + 29) & 0xff`, `v = 255 - u`; (2) H_PRED copy; (3) PAETH copy; (4) UV angle -3 on V_PRED; (5) coded residual under a non-DC mode (4x4 +160 patch, asserts mode != UV_DC_PRED and eobs U/V > 0; a single +48 corner quantized to zero at qindex 100); (6) flat chroma with cosine-bump luma (`cflLumaTile420(W,H,64,64,16)`, leaf 9 luma mode DC): UV_DC_PRED, angle 0, eobs 0/0, recon diff 0; (7) flat chroma under the default H_PRED luma: UV_H_PRED, angle 0, eobs 0/0, recon 128 diff 0, matching the reference UV rate term (product_coding_loop.c:7710-7727; measured rates DC 1,348 bits vs H angle 0 1,182 bits); (8) D45 with full nTR = 16 on 96x80 leaf 5 at (64,32); (9) D203 with full nBL = 16 on the same leaf; (10) D45 with the partial nTR = 8 frame-edge clamp on 88x80 leaf 17 at (64,64). RED (`red_p3_8s_l6.log`, unmodified HEAD pipeline + final tests): 10 cases, 1 passed / 9 failed, 2,296 assertions, 2,267 passed / 29 failed; old 8-bit 4:4:4 leaf 16 emitted UV mode 0 (DC): V 0 vs 1 with eobs 121/121 and recon diff 256; H 0 vs 2, eobs 21/21, diff 16; PAETH 0 vs 12, eobs 122/122; angle 0 vs 1 and 0 vs -3, eobs 153/153; coded residual mode 0 != DC; flat-under-H_PRED 0 vs 2; D45 96x80 0 vs 3, eobs 100/100, diff 454; D203 96x80 0 vs 7, eobs 34/34, diff 378; D45 88x80 0 vs 3, eobs 225/225, diff 458. GREEN (`green_p3_8s_l6.log`): 10/10 cases, 2,296 assertions. Full l6 (`green_p3_8s_l6_full.log`): 687/687 cases, 1,515,298 assertions (was 677/677, 1,513,002). `probe_p3_8s.py`: 58 cases plus 4 determinism re-checks, `cases=58 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8r CLI `av1_gpu_cli_p3_8r.exe`, new = P3-8s CLI `av1_gpu_cli_p3_8s.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case): 15 changed 8-bit 4:4:4 streams: grid80x80_C444 9,160 -> 8,932 B, grid96x80_C444 10,852 -> 10,436 B, grid72x80_C444 8,123 -> 7,969 B, grid88x80_C444 9,671 -> 9,359 B, grid80x96_C444 10,815 -> 10,461 B, grid96x96_C444 12,613 -> 12,059 B, grid128x96_C444 17,543 -> 17,004 B, grid88x72_C444 8,437 -> 8,319 B, grid72x88_C444 8,524 -> 8,379 B, grid96x72_C444 9,669 -> 9,442 B, grid88x88_C444 10,078 -> 9,774 B, grid104x88_C444 13,501 -> 13,275 B, target16V_C444 6,132 -> 5,970 B, target16H_C444 4,349 -> 4,248 B, target16PAETH_C444 4,387 -> 4,248 B; luma SSE unchanged in every case. Controls byte-identical old vs new (43): 8-bit C444 128x128, 64x64, 64x128, 128x64, 72x72, 104x72, 72x104, 104x104, 192x128; 8-bit C420 128x128, 72x72, 88x72, 72x88; 8-bit C422 128x128, 72x72, 88x72, 72x88; Cmono 128x128; C444p10 128x128, 80x80, 96x80, 128x96, 72x72; C444p12 128x128, 80x80, 72x72; C420p10 128x128, 80x80, 72x72, 88x72; C422p10 128x128, 72x72; Cmono10 128x128; C420p12 128x128, 80x80, 72x72; lossless 72x72 C444, 80x80 C444, 128x128 C444, 80x80 C444p10; HBD 4:4:4 8x8 targets target8V/H/PAETH_C444p10. Determinism bytes: grid80x80_C444 8,932; grid96x80_C444 10,436; grid128x96_C444 17,004; target16V_C444 5,970. No committed artifact changed. Gates: Release CTest 25/25 in 320.63 s; Debug ASan CTest 25/25 in 2117.63 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 588.3 s and part 4 1,392 cases / 883.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK. Named remaining gaps at P3-8s: independent chroma UV search stays UV_DC_PRED on the 8-bit 4:4:4 64x64 leaves, the 8-bit 4:2:2 leaves, the HBD 4:4:4 16x16/64x64 leaves, the HBD 4:2:2 leaves, monochrome, lossless and the legacy path; on 4:4:4 the CFL candidate is not searched; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

Remaining Checkpoint 1 limits: 10-bit/12-bit low-delay P on 4:2:0/mono re-ranks the injected candidates on the real high-bit-depth planes; for lossy qindex > 0 each candidate is scored on the fixed-emission HBD chain (HBD transform, quantizeFpHb with live bit-depth tables, inverse reconstruction SSE over luma+chroma, txbEstimateCoeffBits coefficient bits, full_lambda_md[1]) while lossless qindex == 0 now scores the real-plane 4x4 WHT coefficient bits with exact recon (SSE 0) and the fullCost lossless rate arms (slice 4 and slice 8, 2026-12-31; slices 1-2 kept prediction SSE with the 8-bit full-RD total rate); the HBD 4:2:0/mono re-rank now decides skip on the HBD planes, searches TX depth 0 vs 1 and sizes the lossy cost with the reference svt_aom_full_cost components (fastLuma/fastChroma, coefficient bits, TX-size symbol bits at the cell's zero TX context, skip-factor bits, strict-< skip; slices 1-3, 2026-12-31), and the HBD 4:4:4/4:2:2 low-delay P leaf now also decides skip on the HBD planes and emits skip=1 blocks (slice 4, 2026-12-31); the 8-bit 4:4:4/4:2:2 low-delay P leaf now decides skip on the real 8-bit planes with the fullCost-aligned lossy rate and emits skip=1 blocks (slice 5, 2026-12-31); the HBD 4:4:4/4:2:2 leaf now also decides and emits luma TX depth 0/1 (slice 6, 2026-12-31); the HBD and 8-bit 4:4:4/4:2:2 leaves emit skip=1 blocks and the chosen luma TX depth 0/1 (on 4:2:0/mono, HBD 4:4:4/4:2:2 and 8-bit 4:4:4/4:2:2), with deblock/CDEF skip and txDepth grids following the signalled state, and all low-delay P leaves now decide skip at lossless qindex == 0 with the reference fullCost lossless arms (fastLumaRate + fastChromaRate + WHT coefficient bits + skipFacBits[0][0] for a coded residual with skip=0; fastLumaRate + fastChromaRate + skipFacBits[0][1] for a zero-coefficient block with skip=1 and no WHT coefficients emitted; slice 8, 2026-12-31), while the candidate set/ME/injection and trace-producing 8-bit full-RD stage remain 8-bit (both 4:4:4/4:2:2 leaves also take their candidate set from the 8-bit-downshifted 4:2:0-proxy decision) and the multi-type TXT search now runs on the 8-bit 4:2:0/mono low-delay P leaf (full-RD DCT_DCT/IDTX per TX_32X32 TU under reduced_tx_set = 1), on the 8-bit 4:4:4/4:2:2 low-delay P leaf (DCT_DCT/IDTX per TX_32X32 TU in the real-plane re-rank, per-TU types carried to the emitter, inter chroma following the luma TU at its origin), on the HBD (10/12-bit) 4:2:0/mono low-delay P leaf (DCT_DCT/IDTX per TX_32X32 TU in the HBD real-plane re-rank, per-TU types carried to the HBD emitter, the single 4:2:0 chroma TU following luma TU0), on the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P leaf (DCT_DCT/IDTX per TX_32X32 TU in the HBD real-plane re-rank, per-TU types carried to encodeFrameInterZeroMvChromaHbd10Q, inter chroma following the luma TU at its origin: 4:4:4 1:1, 4:2:2 chroma (0,32) -> luma TU2) and on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves (full-RD DTT4_IDTX intra TXT at allintra ENC_MR txt_level 2: DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST or IDTX per luma TU); the 8-bit keyframe 16x16 and 8x8 lossy luma leaves also search the 13 intra luma modes with the 7 angle deltas for directional modes (mode + angle symbol rate, coefficient/tx-type bits, reconstruction-SSE RD, keyframe lambda; chosen mode/angle emitted and reconstructed, neighbour mode context and UV mode CDF row updated; directional predictors use the reference above-right/bottom-left edge availability; single-tile and multi-tile) and then the five filter-intra candidates FILTER_DC..FILTER_PAETH (luma mode DC_PRED, angle 0, the FI predictor from the same reconstructed edges, the same TXT search with the mapped tx-type CDF row, rate = DC luma mode + coefficient/tx-type bits + filter flag=1 + filter mode symbol; the filter-intra pair is emitted and the mapped intra direction is passed to coefficient emission; chroma stays UV_DC_PRED and its UV rate is omitted from the FI luma choice), and the 8-bit keyframe 64x64 lossy luma leaves also search the 13 intra luma modes with the 7 angle deltas for directional modes (8-bit predictor with above-right availability `hasTop && px + 64 < tileX1` at sb 64 and no bottom-left, the single TX_64X64 DCT_DCT with no TXT/tx-type symbol or filter-intra, keyframe lambda, reconstruction SSE << 4; single-tile and multi-tile; partial-edge leaves score only the visible vw x vh region), and the HBD (10/12-bit) keyframe 8x8 lossy luma leaves also search the 13 intra luma modes with the 7 angle deltas for directional modes (HBD predictor with the same reference above-right/bottom-left availability, mode-aware HBD TXT search, HBD keyframe full lambda, reconstruction SSE << 4; single-tile) and the HBD keyframe 16x16 lossy luma leaves also search the 13 intra luma modes with the 7 angle deltas for directional modes (HBD predictor with the same reference above-right/bottom-left availability, mode-aware HBD TXT search, HBD keyframe full lambda, filter_intra_cdfs[BLOCK_16X16] filter-intra estimate, reconstruction SSE << 4; single-tile) and the HBD keyframe 64x64 lossy luma leaves also search the 13 intra luma modes with the 7 angle deltas for directional modes (HBD predictor with above-right availability `have_top && right_available` at sb 64 and no bottom-left, the single TX_64X64 DCT_DCT with no TXT/tx-type symbol or filter-intra, HBD keyframe full lambda, reconstruction SSE << 4; single-tile); the 8-bit keyframe 64x64 leaves share the single TX_64X64 DCT_DCT (DCTONLY, no tx-type symbol), while the lossless leaves, keyframe chroma outside the 8-bit 4:2:0 8x8/16x16 lossy leaves (CFL) and the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 plus HBD 4:4:4 8x8 independent chroma search, and the legacy 64x64 path stay DC_PRED/DCT_DCT only (the 64x64 leaf keeps independent chroma only, cfl_allowed 0); non-reduced tx sets, the remaining keyframe chroma search (CFL on the 8-bit 64x64, 4:4:4/4:2:2, HBD and lossless leaves, independent search on the 8-bit 4:4:4 64x64 leaves, 8-bit 4:2:2 and on the HBD 4:4:4 16x16/64x64 and HBD 4:2:2 leaves (the HBD 4:2:0 64x64 leaf landed in P3-8p, the 8-bit 4:4:4 8x8 leaf in P3-8q, the HBD 4:4:4 8x8 leaf in P3-8r and the 8-bit 4:4:4 16x16 leaf in P3-8s); the 8-bit 16x16-leaf chroma top-right/bottom-left reference counts are clamped to the frame edge (P3-8o, fixing the P3-8j..P3-8l read of zero plane padding on partial right/bottom superblock columns)) and the ssim/ac_bias/update_skip_ctx arms remain open), so the full reference-shaped HBD full-RD decision remains open; rate control is fixed-qp or one-pass CBR (8/10/12-bit keyframes, all-intra multi-frame and low-delay P; HBD CBR wired by P4-12g, 2026-12-31; low-delay P now carries one stateful RC session across frames with the reference rc_init defaults and post-encode buffer update, so P-frame targets follow the actual coded bits, P4-12h, 2026-12-31; before P4-12h each frame rebuilt the RC state and the low-delay P CBR stream equaled the fixed-qp stream at the per-frame picked qindex), while CRF needs the TPL r0 state and stays refused (P4-12e) and two-pass stays deferred (P4-12f); keyframes cover every width/height multiple of 8 up to 4096 at 8-bit and 10-bit for 4:2:0, 4:4:4 and 4:2:2 (incomplete 16x16 nodes split into 8x8 partial-edge leaves, single-tile and multi-tile), lossless with 4x4 WHT TUs and lossy with TX_8X8 luma and TX_4X4/TX_8X8/TX_4X8 chroma, and deblock/CDEF/restoration wired on the 8x8 leaves through the BLOCK_8X8 mi-grid; 12-bit 4:2:0 (keyframes), 4:4:4 and 4:2:2 keyframes cover the generic grid lossless and lossy, single/multi-tile (PROFESSIONAL profile), while 12-bit deblock, CDEF and restoration are wired for lossy 12-bit 4:2:0/4:2:2/4:4:4 keyframes and low-delay P is wired for 12-bit 4:2:0 (HBD candidate re-rank with lossy HBD reconstruction/coefficient-bit scoring; candidate set/ME and trace-producing full-RD stage still 8-bit) and a searched P leaf for 12-bit 4:4:4/4:2:2 (8-bit downshifted 4:2:0-proxy candidate set + real-plane HBD re-rank with HBD reconstruction/coefficient-bit scoring; real-format prediction/symbols/residual at the winning MV; restoration search on the real bit-depth planes; lossless qindex == 0 scores real-plane WHT coefficient bits with exact recon); 8-bit and 10-bit low-delay P covers 4:4:4 and 4:2:2 with a searched P leaf (real 64x64 inter decision on luma + a 4:2:0 chroma proxy; the proxy candidate set is re-ranked on the real planes: 8-bit real-plane lossless WHT coefficient-bit scoring (exact recon, SSE 0) and 8-bit reconstruction/coefficient-bit scoring for lossy qindex > 0, HBD prediction with real-plane lossless WHT coefficient-bit scoring and HBD reconstruction/coefficient-bit scoring for lossy qindex > 0 (10-bit); searched mode/MV prediction and symbols on the real 4:4:4/4:2:2 planes; carried CDFs on 64x64 grids, single/multi-tile): lossless with 4x4 WHT residual TUs, lossy with TX_64X64 luma / TX_32X32 chroma TUs and the full deblock/CDEF/restoration chain; 8-bit and 10-bit 4:4:4 lossless and lossy single-tile and multi-tile keyframes at 64-multiple dimensions are supported, with deblock, CDEF and restoration wired for lossy 4:4:4 keyframes; both bit depths additionally support single-tile and multi-tile keyframes on the generic partial-edge keyframe grid, with deblock, CDEF and restoration wired there (4:4:4 slices 1-12; partial-edge CDEF, restoration and multi-tile slices); frame-level ROTZOOM GM is wired on the low-delay P multi-tile path for 8-bit 4:2:0/mono and 4:4:4/4:2:2 and for 10/12-bit 4:2:0/mono/4:4:4/4:2:2 through the tile's padded reference window, and its leaves now decide skip and luma TX depth on the real planes through the windowed warp (P4-12p/P4-12q/P4-12r/P4-12s; AFFINE is not produced by the gm_level 2 estimator); the full reference-shaped HBD full-RD low-delay P decision for 4:2:0/mono remains open (the HBD candidate re-rank, the HBD skip decision, the HBD TX depth 0/1 decision with matching leaf emission, and a fullCost-aligned lossy rate model are wired; the candidate set/ME and 8-bit full-RD front-end remain 8-bit; TX types are DCT_DCT/IDTX on the 8-bit 4:2:0/mono low-delay P leaf (full-RD TXT) and on the 8-bit 4:4:4/4:2:2, HBD 4:2:0/mono and HBD 4:4:4/4:2:2 low-delay P leaves (real-plane re-rank TXT), DCT_DCT/ADST_ADST/ADST_DCT/DCT_ADST/IDTX on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves (intra TXT, single-tile and multi-tile), and DCT_DCT only on keyframe 64x64 leaves and keyframe chroma); the 8-bit keyframe 16x16, 8x8 and 64x64 leaves and the HBD keyframe 16x16, 8x8 and 64x64 leaves also search the 13 intra luma modes with the 7 angle deltas for the directional modes (every keyframe luma leaf size now searches), the 8-bit and HBD (10/12-bit) keyframe 8x8 and 16x16 lossy leaves also search the five filter-intra modes after the regular modes, and the 8-bit 4:2:0 keyframe 8x8 and 16x16 lossy leaves also compete the CFL candidate UV_CFL_PRED (md_cfl AC-from-luma prediction, searched CFL alphas, writeCflAlphas/readCflAlphas CDFs and check_best_indepedant_cfl against the independent winner; P3-8l) and the 8x8, 16x16 and 64x64 lossy leaves also run the independent chroma UV mode search (13 UV modes, 7 angle deltas for the directional ones, 61 candidates, SAD top-16 plus DC full loop, UV-derived tx type, chroma reconstruction SSE and coefficient bits, UV fast rate at the mapped luma row; P3-8i for the 8x8 leaves, P3-8j for the 16x16 leaves plus the luma-based chroma top-right/bottom-left availability and the fimode_to_intramode UV-row fix-forwards, P3-8k for the 64x64 leaves with a 32x32 chroma block, TX_32X32, cfl_allowed 0 and the tile-limited chroma top-right count, P3-8m for the HBD (10/12-bit) 4:2:0 16x16 leaves with highbd10Var8x8 fast-loop variance, HBD buildIntraPredictorsHigh prediction, TX_8X8 HBD transform/quantize/inverse and the HBD keyframe lambda, and P3-8n for the HBD (10/12-bit) 4:2:0 8x8 leaves with highbd10Var4x4 fast-loop variance, TX_4X4 HBD transform/quantize/inverse and the reference best_uv_mode UV row, plus P3-8n's reference frame-edge clamp on the HBD chroma top-right/bottom-left counts and mapped-row fix-forward for the P3-8m 16x16 helper, P3-8o clamps the 8-bit 16x16-leaf chroma top-right/bottom-left reference counts to the frame edge, P3-8p adds independent chroma search on the HBD 4:2:0 64x64 lossy leaves, and P3-8q adds it on the 8-bit 4:4:4 8x8 lossy leaves at luma coordinates with TX_8X8 and the luma 8x8 availability tables, and P3-8s adds it on the 8-bit 4:4:4 16x16 lossy leaves at luma coordinates with TX_16X16 and the luma 16x16 availability tables), while keyframe chroma stays UV_DC_PRED on 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4/4:2:2 and lossless, and CFL is searched nowhere else; 8-bit and 10-bit 4:2:2 lossless and lossy keyframes cover the generic grid as single-tile and multi-tile keyframes (lossless BLOCK_8X16 chroma; lossy 64x64 leaves with two TX_32X32 chroma TUs and 16x16 leaves with one TX_8X16 chroma TU; deblock, CDEF and restoration wired on partial-edge lossy) and single/multi-tile keyframes at 64-multiple dims (deblock, CDEF and restoration wired there) (4:2:2 slices 1-10; partial-edge restoration and multi-tile slices); deblock/CDEF support 8-bit and 10-bit 4:2:0 and monochrome keyframes, all-intra multi-frame and low-delay P, with lossless frames accepting the flags and bypassing the filters (CDEF-4d R4b-11); restoration supports 8-bit, 10-bit and 12-bit keyframes and low-delay P (4:2:0, monochrome, 4:4:4 and 4:2:2), with a full high-bit-depth search for 10/12-bit (highbd stats, projection error and SSE; the 8-bit path is unchanged), with lossless frames bypassing restoration; the bounded size-matrix proof covers every width/height multiple of 8 up to 128 for all 12 format/depth combinations and 136..256 for 6 formats (both decoders), filtered keyframes (full chain all 16-multiple shapes; single filters on 4 shapes), multi-tile, thin/4096-extent, large-shape, 2/4/8-frame all-intra and low-delay P matrices plus the part-3 searched-low-delay-P surface (all 12 formats x 20 shapes up to 384x384 lossless/q100, qp 50/180, gop 3/4/8, multi-tile 2x2/3x2/4x4, checker/noise content patterns) and the part-4 exhaustive low-delay P shape grid 64..384, single-filter P chains, qp 20/220 extremes and 16-frame P (cumulative 16,200 cases, 0 failures on the 345f9c3 code and part 3/part 4 re-verified on the HBD skip code), while an exhaustive proof over all shapes beyond the bounded matrices and all filter/frame combinations remains open; switchable interpolation filter search (IFS_MDS0) is now wired on the low-delay P multi-tile leaf for 8-bit and 10/12-bit 4:2:0/mono/4:4:4/4:2:2 (P4-12u/P4-12v/P4-12w; pass-1 and restoration pass-2; frame-header SWITCHABLE and per-block filter symbol), while ROTZOOM frames and the legacy 64x64 plain path keep EIGHTTAP_REGULAR; Checkpoint 1 remains PARTIAL.


**Active goal (direction of 2026-12-17):** a full-parity, bit-exact,
production-ready encoder (every mode, tool and setting); FFmpeg integration
after production readiness. The plan and truthful baseline are in the
[production program](production_program_2026-12-17.md). The earlier 2026-12-10
"goal achieved under interpretation (a)" statement described the coverage
campaign at its ratified wall ceiling; it is withdrawn as a completion claim.

**How far along is it?** The coverage number is the share of the reference
encoder's source lines that have been ported and verified. As of 2026-12-17 it
stands at **74.4%** (111,418 of 149,812 non-blank reference lines; the
pre-ruler equivalent is 111,418/157,718 = 70.6% - the two denominators differ
by the four generated `*_rtcd.*` dispatch files the coverage tool excludes).
It was re-measured that day by
`powershell -NoProfile -ExecutionPolicy Bypass -File tools\coverage.ps1`
after two honest resets: A2 pass-3 (A2 0.9195 -> 0.80017; covered 3,198 ->
2,783; total -415) and A5/A7 pass-4 (A5 0.9239 -> 0.77411, 7,816 -> 6,549;
A7 0.6929 -> 0.53412, 995 -> 767; total -1,495 - over-credit that the live
tree does not support); see
[coverage rebaseline](coverage_rebaseline_2026-12-17.md) and
[coverage reset 2](coverage_reset2_2026-12-17.md).

**Read the number correctly.** 74.4% is wall-inclusive reference-line coverage
and is **not** a completion or production-readiness measure. Of the 38,394
lines that remain uncovered: 14,399 are identified unported (2,164 non-portable
wall + **12,235 portable, parity-required**: A4 full-RD 8,595, A3 searched-ME
2,003, A5 emission drivers 1,637), 5,337 are accounting/header residual, and
18,658 are other itemized wall/park story ([gap itemization](gap_itemization_2026-12-17.md)).
The "all portable C ported 1:1" parity claim is not independently reproducible
(no wall-excluded denominator exists in the tool). Two companion numbers put
it in context: **WIRED SHARE 44.2%** (49,240 / 111,418 covered lines are in
areas actually wired into the emission - the rest are ported but not yet used
by an encode path), and **INDEPENDENCE 19 of 114** test files carry a
golden/committed oracle (mutation-audited 114/114; estimated line-share
independence 52.5% as of the 2026-11-15 remediation).

**How to read the rest of this file.** "Verified milestones" below is the
dated evidence record (measured values, commit hashes, per-slice results);
"Implemented areas" and "Important scope boundaries" summarize what exists and
what it deliberately does not cover yet. The 2026-11-15 external review and
its remediation are recorded in
[external review](external_review_2026-11-15.md) and
[remediation](remediation_2026-11-15.md); the historical coverage campaign is
recorded in [campaign decomposition](campaign_100_decomposition.md),
[todo](todo.md), and [campaign handoff](campaign_handoff_2026-12-09.md).

**2026-12-22 addendum (this session).** Three slices landed and are verified
green: loop-restoration emission for the P-frame arm of the low-delay P GOP
(`1a2572f`: the l6 inter walk's `encodeFrameInterQ` now emits the restoration
block before the partition symbol when given a state, mirroring the keyframe
walk; the l19 P-frame arm does the same two-pass restoration the keyframe arm
does; l6 `test_inter_restoration.cpp` pins the hook, l19 pins the exact 29 B -
> 42 B P-frame TU growth; RED via two mutations); the `tools/bench_matrix`
configuration-matrix benchmark tool (`c946997`; `--selftest` 72/72); and a
stale-claims sweep of the readable docs (`effa763`, `9c6e05e`; matrix headline
70 -> 72, ffmpeg_integration/project_status/README corrections). Verified
fresh at HEAD `9c6e05e`: ctest 21/21 (404.41 s), GATE 920,805 B / 442 lines
diff 0, live conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated
byte-identical), l19 33/33, l6 453/453, cite_check 4,066 / 4,046 resolved /
0 out-of-range, parity_gap `-Docs` 2,642 fns / 1,551 matched (58.7%) / 1,091
unmatched (18 content / 191 parked / 882 unclassified) at 9c6e05e. The 2026-12-25
fresh `-Docs` run reports **1,618 matched (61.2%) / 1,024 unmatched (17 content /
855 unclassified)** (see the 2026-12-25 addendum below). The Definition-of-Done
still reads 0 of 6 checkpoints (5 partial, 1 not met - checkpoint 4's
"zero named deviations unresolved" clause is false at HEAD: FS5d and P5-3f
are open), so the FFmpeg integration gate remains blocked.

**2026-12-23 addendum (this pass).** ffcb59a landed the FFmpeg Phase 0.5
acceptance line (`ffmpeg_acceptance_selftest`, `ffmpeg_acceptance`), so the
tree now registers **23** test targets (`ctest -N`, 2026-12-23), not 21.
The numbers above (ctest 21/21 at 9c6e05e) are the 2026-12-22 measurement and
are dated. The full suite WAS re-run at HEAD (5a9498c + in-flight WIP) on
2026-12-23: **22/23** in 404.08 s, the single red target being `l19_encoder`
(the P-frame restoration-descope WIP; the two-pass restoration emission is
deliberately removed pending a reference-side trace - do not revert).
**2026-12-25 addendum (restoration-descope verification, this pass; SUPERSEDED
by the correction immediately below at 31df94a).** The
restoration-descope WIP was re-verified against the real decoder
(ffmpeg 8.0.1 libdav1d) on a two-frame `--restoration --gop 2` stream:

- KEYFRAME (two-pass emission, `encodeFrameChromaQ`): decodes 1:1 - frame 0
  == the restoration-filtered recon (0 diffs).
- P FRAME: does NOT decode in EITHER the committed two-pass emission
  (`1a2572f`, 42 B TU) OR the unfiltered descope (43 B TU) - ffmpeg stops
  after frame 0 ("Invalid data found when processing input"; only the 6,144 B
  keyframe decoded, frame 1 never decoded). The baseline `--gop 2` stream
  (no restoration) decodes both frames 1:1 (12,288 B), so the P-frame failure
  is restoration-specific, not a P-frame walk defect.
- A CDF-state fix to the two-pass P-frame pass 2 (thread the carried
  `enc->cdf` with `keepCdfState=true` instead of a fresh `fc2`) was tried:
  it changed the P-frame TU 42 -> 56 B but the P frame STILL does not decode,
  so it is NOT the root cause and was reverted. The restoration-SPS gate
  (`sc.enableRestoration=1`) is set for the whole session; the P-frame
  header carries the restoration span while the tile carries no restoration
  coefficients, which the decoder cannot satisfy.

**2026-12-25 correction (HEAD 31df94a, this pass).** The earlier addendum above
recorded that the P frame did not decode and that a CDF-state fix had been
reverted. Both statements are superseded by `31df94a` ("Encoder: carry
restoration CDF into next P frame (fix R10 crash)"): the fix is
`enc->cdf = fc2` in the KEYFRAME two-pass restoration branch, which carries the
restoration-bearing CDF into the next P frame (distinct from the previously
reverted P-frame pass-2 threading attempt). Re-verified 2026-12-25 with ffmpeg
8.0.1 `libdav1d` and `libaom-av1` on the two-frame `--restoration --gop 2`
stream (`r10_fixed_res.obu`, 208 B): both decode the full 12,288 B recon with
0 diffs per frame; the no-restoration baseline (`r10_fixed_no.obu`, 197 B)
also decodes both frames with 0 diffs; the R6b chain
(`full_chain_fixed.obu`, 1,294 B, `--restoration --deblock --cdef`) decodes
6,144 B with 0 diffs. At 31df94a, R10 probe 1/1 (11/11 assertions), Debug ASan
CLI 33/33, Release CLI 33/33, Release l4_intra 1/1 (265.94 s) and Debug ASan
l4_intra 1/1 (150/150 cases, 699/699 assertions, 1352.25 s) were green.

Named deviation (unresolved, do not revert): loop-restoration emission remains
keyframe-only in the low-delay P session. `frameRestApplied` is set only in
the keyframe arm, so the P frame declares no frame-level restoration span and
carries no per-SB restoration coefficients; it predicts from the restored
keyframe reference without an additional restoration filter. The reference
applies loop restoration to all frames. The R10 CDF carry makes the P frame
decode, but the stream is not bit-exact with the reference. The
restoration-enabled single-frame keyframe remains the only full
restoration-emission stream (conformance matrix row B-39); `l19_encoder`
remains red WIP at 31df94a (the full 23-target suite was not re-run).

**2026-12-25 verification addendum (HEAD ecfe550, this pass).** The full
23-target Release suite was re-run: **22/23 passed** in 382.08 s, with the
sole failure the intentionally red `l19_encoder` P-frame restoration test
(`test_restore_low_delay.cpp:110`, `CHECK(onP1.size() == 42)` observed 32,
reflecting the named keyframe-only emission deviation). Debug ASan was
re-verified at this HEAD: `l2_gpurt` 1/1 Passed (7/7 cases, 19/19 assertions,
2.83 s) and `l6_pipeline` 1/1 Passed (387.06 s; the 561-case / 1,009,144
assertion fixture set is unchanged from the twelfth batch). GATE at ecfe550:
442 lines, 920,805 B, diff 0, SHA-256
8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B. ASan
coverage now excludes only the intentionally red `l19_encoder` target; the
encoder remains not production-ready and the Definition of Done still reads
0 of 6.

**2026-12-25 addendum (this pass).** The A4 full-RD family is now fully
wired (no named assert(0)/assert(false) gates or wall callbacks remain in
the encoder path; every product_coding_loop span is a real function) and
the A3 global-motion family is substantially wired (fast9 detector ported,
correspondence_from_corners landed + CORNERS fork in gmComputeCorrespondence,
gm_pre_processor control-field fill + detection half (GM_FULL arm), mi-map
quartet port). The 1,578-matched / 1,064-unmatched (58.7%.../59.7%) parity_gap
figures above are STALE; the fresh 2026-12-25 `-Docs` run reports
**1,618 matched (61.2%) / 1,024 unmatched (17 content-evidenced / 855
unclassified)** over 2,642 reference functions in 124 files / 250 surface
files, src index 493 files / 4,833 function-like identifiers / 5,376 constant
literals, elapsed ~52 s. Coverage re-measured 2026-12-23
(`tools/coverage.ps1`, identical to the 2026-12-17 value): 74.4% = 111,418 /
149,812 non-blank lines, WIRED SHARE 44.2% (49,240 / 111,418), INDEPENDENCE
19 of 114 test files.

**2026-12-26 addendum (fdct32N2 parity fix; supersedes older open-deviation entries).**

- `fdct32N2` in `src/l3_transforms/transform.cpp` now runs the two stage-2
  output-range loops separately, matching `svt_av1_fdct32_new_N2` in the
  pinned vendored `transforms.c`. The previous fused loop differed on the
  middle output lanes.
- New compiled-vendor oracle `golden_fdct32_n2` in `tools/golden_gen` and
  regression test `src/l3_transforms/tests/test_fdct32_n2_ref.cpp`. The
  oracle includes the pinned vendor source directly and emits one vector at
  `cos_bit` 11, 12 and 13. RED before the production edit: the test returned
  odd outputs beginning `678 -1625 833 ...` instead of vendor
  `-576 -688 1253 ...`. GREEN after the edit: 1 test, 81 assertions passed.
- Ported the previously parked highbd warp pair using the CuPort-generated
  references: `l17_inter::highbdWarpAffineC` (from
  `build/cuport/needed/reference/svt_av1_highbd_warp_affine_c__719.c`),
  `l17_inter::highbdWarpPlane` (from
  `build/cuport/needed_extra/reference/highbd_warp_plane__829.c`), and
  `l17_inter::av1WarpPlane` (from
  `build/cuport/needed_extra/reference/svt_av1_warp_plane__868.c`) in
  `src/l17_inter/warped_motion.h` / `warped_motion.cpp`. Extended the
  compiled-vendor A3W golden with 18 rows (`hbwarp` x6, `hbwarpc` x1,
  `hbwarp_comp` x3, `hbwplane` x6, `hwplane` x2) from
  `tools/golden_gen/main_a3w.c`; the first 519 expected lines are
  byte-identical and the file is now 537 lines / 15,499 B, SHA-256
  `05104B70D337C4BA6568A5B1A914B3966143DAF96EDAC7653C267933B156DA13`.
  New golden test `golden hbwarp/hbwarpc/hbwarp_comp` (plus highbd plane and
  dispatcher rows): 1 case / 636 assertions passed; full `l17_inter`: 202/202
  cases, 166,757 assertions passed. RED without the declarations:
  C2039/C3861 at the highbd call sites. The highbd warp arm is now wired
  into `makeMaskedWarpInterPredictor` and `encMakeInterPredictor` in
  `src/l17_inter/enc_prediction.cpp` (the old `assert(!is16bit)` park is
  gone; lowbd still routes through `av1WarpPlane(..., 0, ...)`).
  New tests in `src/l17_inter/tests/test_enc_prediction.cpp` cover the
  highbd route arm and 10-bit masked-warp staging + blend. RED before wiring:
  `dst16` mismatches at the route test and 192 failed masked assertions;
  GREEN: full `l17_inter` 203/203 cases, 167,271 assertions passed. The CLI
  still refuses 10-bit inter, so this completes the primitive/helper route,
  not an end-to-end 10-bit inter feature.
- Borrowed the next generated reference: `svt_av1_add_film_grain`
  (`Codec/enc_dec_process.c:349-415`) is now `l10_filters::grain::addFilmGrain`
  in `src/l10_filters/grain.h` / `grain.cpp`, with a minimal
  `FilmGrainPicture` carrier and the exact copy-then-grain composition.
  New compiled-vendor target `golden_grain` compiles pinned
  `grainSynthesis.c` plus the verbatim extracted wrapper; `expected_grain.txt`
  is 42 B / 1 line (`grainwrap 1480618065 645328287 4151669123`, SHA-256
  `A047F7C37D0858CB8BDF21BF3223AD933C012D75B72BE1B4525594CCF99D3D29`).
  Regression test `l10 film grain wrapper matches the compiled vendor golden`:
  1 case / 6 assertions passed. RED without the declaration: C2039/C3861.
  `parity_gap` now recognizes `svt_av1_add_film_grain`; the highbd branch of
  `addFilmGrainRun` and end-to-end film-grain signalling remain parked.
- FFmpeg Phase 1 context adoption is now exposed through the C ABI:
  `Av1GpuCfg` gained optional `cuda_context` and `cuda_stream` (`void*`, no
  cuda.h in the public header). Adoption is scoped per encoder operation on
  the calling thread (FFmpeg may init/encode/close on different threads; a
  handle-lifetime thread-local adoption crashed at close). Create validates
  the supplied context with a scoped `gpurt::GpuContext`, and
  `av1_gpu_enc_send_frame` adopts it for that call. A non-NULL stream without
  a context is refused at create, and the caller keeps ownership of the
  context. Test
  `FFmpeg Phase 1: Av1GpuEnc adopts an external CUcontext and optional CUstream`
  passed 181 assertions: create ran on the main thread, send/receive/destroy
  ran on a worker thread, and the keyframe was byte-equal to
  `structural_keyframe_color32.obu`.
A process-level NVRTC PTX cache is now
  implemented in `gpurt::compileToPtx` (keyed by architecture + source; tested
  in `l2_gpurt`: 8/8 cases, 24/24 assertions).
On 2026-12-29, `av1_gpu_enc_create`
  gained per-session precompile: for GPU64-eligible sessions
  (`AV1_ENABLE_GPU_64X64` compiled in, device present, 64x64 mono 8-bit qp != 0,
  no restoration/tiles), `precompileGpuIntra64()` warms the five GPU64 kernel
  sources in the process PTX cache; new tests `B2:*` pass 2 cases / 457
  assertions.
The GPU64 encode path routes its five kernels through
  `Kernel::launchAsync` with explicit `gpurt::synchronize()` at stage boundaries,
  and a new test encodes through an adopted external CUstream matching
  `structural_keyframe_d64.obu`; module/workspace creation remains thread-local
  per context at first encode.
- Added the optional FFmpeg-backed probe
  `tools/cli/tests/ffmpeg_hwctx_test.cpp`, built by setting
  `-DAV1_FFMPEG_SHARED_DIR=<premade shared build>` (no default-build
  dependency). It creates a CUDA hwdevice context with FFmpeg 7.1
  `av_hwdevice_ctx_create(AV_HWDEVICE_TYPE_CUDA)`, passes
  `AVCUDAContext.cuda_ctx`/`stream` to `Av1GpuEnc`, confirms the adopted
  context, and encodes a keyframe. Observed:
  `ffmpeg_hwcontext cuda_ctx=0000027054A97FD0 stream=0000000000000000`,
  `adopted=per-operation send=0 recv=0 packet_bytes=254`, final PASS exit 0. This proves
  the chosen FFmpeg build's hwcontext is accepted by the public ABI; it does
  not install a native FFmpeg encoder.
- Landed the first native FFmpeg 7.1 `FFCodec` adapter at
  `tools/ffmpeg_plugin/av1_gpuenc.c` and built it in the sibling checkout
  `ffmpeg-cusv1` (FFmpeg commit `adcf20da26a0ef6a2cfe1b735d933d8ac10a7562`).
  The sibling tree has the adapter plus the `allcodecs.c` extern and
  `Makefile` object rule; it was configured with MSVC `/MD`, `--disable-x86asm`
  and `--enable-encoder=av1_gpu`, then built to `ffmpeg.exe`; a later ffnvcodec
  rebuild added `--enable-ffnvcodec` with nv-codec-headers `sdk/12.2`
  (`f8339c06648fb6642aac1261d76e4158dc0b5401`). Measured:
  `ffmpeg -encoders` lists `V....D av1_gpu  CuSV1 AV1 GPU encoder (codec av1)`;
  `-h encoder=av1_gpu` lists hardware devices `cuda cuda`, pixel formats
  `yuv420p yuv420p10le gray cuda`, and options `qp`, reserved `crf`/`preset`,
  `deblock`, `cdef`, `restoration`. 8-bit software encode produced an
  110-byte IVF with a 66-byte packet byte-identical to `av1_gpu_cli --qp 100`;
  premade FFmpeg 7.1 decoded 6,144 bytes equal to the CuSV1 recon raw (SHA-256
  `F1077E428CB788BE2AA73887CFA49C3FB8574A3AB958005F456582154B1AB419`).
  10-bit encode produced a 137-byte IVF with a 93-byte packet byte-identical
  to `av1_gpu_cli --qp 100`; decoded 49,152 bytes equal to recon raw (SHA-256
  `514CA84F21C3589A9BA16038808BFD93E9BB99A3DE5BE11C0235CB1409C07A6F`).
  A `AV_PIX_FMT_CUDA` path via `-init_hw_device cuda=cu:0 -vf
  "format=yuv420p,hwupload_cuda"` also encoded successfully (exit 0): the
  110-byte IVF / 66-byte payload is byte-identical to the software native
  output and to `av1_gpu_cli --qp 100`; independent decode matched the 6,144-byte
  recon raw 1:1. The CUDA-frame path uses `av_hwframe_transfer_data` to host
  (not zero-copy). The adapter is not registered in the premade `ffmpeg.exe`;
  see `tools/ffmpeg_plugin/README.md`.
- Made the FFmpeg-side integration reproducible with
  `tools/ffmpeg_plugin/apply_to_ffmpeg.ps1` (idempotent): copies the adapter,
  patches `libavcodec/allcodecs.c`, `libavcodec/Makefile`, and `configure`.
  The `configure` patch adds `--enable-av1-gpu` / `--disable-av1-gpu` and
  disables `av1_gpu_encoder` by default. Measured 2026-12-27: configure without
  the flag wrote `#define CONFIG_AV1_GPU_ENCODER 0`; configure with
  `--enable-av1-gpu` wrote `#define CONFIG_AV1_GPU_ENCODER 1`; rebuilt
  `ffmpeg -encoders` still lists `av1_gpu` and a 64x64 encode exited 0.
- Explicit Phase 2 option surface (B4): `-qp` maps to `Av1GpuCfg.qp`
  (0..255, default 100); `-g` maps to `gop_size` (`0` all-intra multi-frame,
  `1` single still, `>1` low-delay P where supported); `-b:v` maps to
  `Av1GpuCfg.bitrate` (one-pass CBR where the C ABI supports it; 0 = fixed QP);
  `-deblock`/`-cdef`/`-restoration` map to their flags. `-crf` and `-preset`
  are declared as reserved and values >= 0 are refused: measured `-crf 30` ->
  exit -22 with `av1_gpu: crf is not supported by this C ABI; use qp or
  bitrate`; `-preset 5` -> exit -22 with `av1_gpu: preset is reserved and not
  supported by this C ABI`; `-b:v 1000000` -> exit 0, 6,070-byte IVF.
- Phase 6 FFmpeg benchmark pass (B6): ran the rebuilt native `ffmpeg.exe`
  with `-benchmark` on complete normalized FATE sequences (`-f null` output,
  encode only). All exited 0:
  - h264-ba3, 33 frames 176x144 all-intra: `bench: utime=0.078s
    stime=0.000s rtime=0.074s` (445.9 fps derived; speed 17.3x).
  - hevc-multislice, 32 frames 800x192 all-intra: `rtime=0.308s`
    (103.9 fps derived; speed 4.03x).
  - av1-8bit, 20 frames 1280x720 all-intra: FFmpeg `fps=17`, `rtime=1.170s`
    (17.1 fps derived; speed 0.542x).
  - h264-b-reorder-64x64-gop4, 20 frames low-delay P: `rtime=0.061s`
    (327.9 fps derived; speed 10.5x).
  No new GPU kernel was added, so `ptxas -v` register/spill reporting is not
  applicable. Details: `docs/ffmpeg_benchmarks_2026-12-27.md`.
- C0 (`av1_bench` GPU composite verification) is now closed. ASan in
  `build-asan-dbg` localized a heap-buffer-overflow in the benchmark's 64x64
  host reference allocation: `modes64L`/`modes64Q` held only 4 entries while
  the 4x4 grid of 64x64 blocks writes 16 (`tools/bench/bench.cpp`). Fixed.
  Also fixed missing per-block uploads of the chosen intra angle delta and
  derived luma `TxType`, and updated the bench's 64x64 q100 path to use the
  production 1024-position token-domain quant kernel. After the fixes:
  - Release `av1_bench.exe` exited 0 and all 10 GPU composite cases
    (`4x4`/`8x8`/`16x16`/`32x32`/`64x64`, lossless and q100) verified and
    reported timings (2026-12-27, RTX 3090 driver 591.86, clocks 210/405 MHz).
  - 64x64 q100: host median 12.445 ms, GPU composite median 44.334 ms;
    64x64 lossless: host 12.378 ms, GPU 41.471 ms.
  - Debug ASan `av1_bench.exe` exited 0 with no ASan report.
  - Added CTest `av1_bench_verify` (`tools/bench/verify_bench.ps1`):
    `1/1 Test #25: av1_bench_verify ... Passed 73.10 sec`.
  - Because the measured synchronous GPU composite is still slower than the
    host at every geometry, no GPU-first-wave speedup is claimed; checkpoint 3
    is MET only through the quantified gap accepted by the owner on
    2026-12-27 (see the plan and C2 design record).
- Native adapter multi-frame behavior: `-g 0` maps to CuSV1 `gop_size == 0`
  (all-intra multi-frame), `-g > 1` maps to low-delay P, and
  `AV_CODEC_CAP_DELAY` plus the `frame == NULL` callback flush/drain the C ABI
  session. Complete-sequence smoke tests on official FATE samples passed:
  `h264-b-reorder` 20, `h264-ba3` 33, `hevc-multislice` 32, `vp9-66x66` 10,
  `vp9-422` 10, `vp9-444` 10, `av1-8bit` 20 frames all encoded with exit 0,
  IVF header/packet counts = N, PTS `0..N-1`, flush logged, and both
  independent decoders produced identical raw output. A derived 64x64
  20-frame `-g 4` low-delay P run at 30 fps also matched. Lossy decoded frames
  intentionally differ from the normalized source raw; this is not an
  SVT-AV1 bit-exact parity claim. 10-bit all-intra multi-frame is now
  enabled in the C ABI and native adapter: six 10-bit FATE sequences
  (2-20 frames, `yuv420p10le`, 128x128) passed with exact frame counts, PTS
  `0..N-1`, flush logs, and identical default/libaom decoder output. 10-bit
  low-delay P is supported on 64x64 tile grids up to 128 tiles (2026-12-30).
- Implemented the FATE regression harness:
  `tools/fate/fate_matrix.json` plus `tools/fate/run_fate_matrix.ps1`.
  It caches only selected official samples under gitignored scratch, checks
  byte size and SHA-256, normalizes with FFmpeg, encodes through native
  `av1_gpu`, and independently decodes with FFmpeg's default decoder and
  `libaom-av1`. Measured: full run PASS 32 FAIL 0 (18 single-frame + 14
  complete-sequence multi-frame); fresh-cache multi-frame download run PASS 14 FAIL 0; the
  built-in timestamp probes passed with PTS `100..103` at the row timebase
  and timebase `1/1000` with PTS `250,290,330,370`. With `-CudaFrames`, all
  16 `yuv420p` rows also encoded through `hwupload_cuda` with exit 0 and
  byte-identical IVF output to the software-frame encodes (10-bit/gray
  hwupload probes were rejected with unsupported pixel format 117). With
  `-ReferenceEncoders`, all 96 comparison records passed (32 CuSV1 + 32
  `libaom-av1` + 32 `libsvtav1`); PSNR/SSIM and bytes are recorded as
  informational comparisons at unmatched rate-control settings, not parity
  claims.
  The harness is explicitly `fate_regression`, separate from AV1
  specification conformance. New C ABI test
  `FFmpeg Phase 1: multi-frame C ABI queues sends before receives in PTS order`
  verified queued sends/draining and PTS order. No FATE sample is committed;
  no SVT-AV1 parity is claimed from successful encode/decode.
- The premade LGPL FFmpeg 7.1 static build
  (`n7.1.4-7-gadcf20da26-20260531`) was used as the decoder for the full
  conformance matrix: **PASS 72 / FAIL 0 / SKIP 0**, exit 0 (with
  `TEMP`/`TMP` pointed at a workspace scratch directory because this
  environment denied that executable writes under the user-profile temp
  directory). This validates the chosen FFmpeg build against the current
  artifacts; it does not add the native `av1_gpuenc.c` encoder.
- Staged standalone decoders in gitignored `build/ucrt64/` from MSYS2 packages:
  `dav1d` 1.5.3-1 and `aom` 3.14.1-1 (plus UCRT runtime DLLs). Re-ran the
  conformance matrix with `aomdec` present: **PASS 72 / FAIL 0 / SKIP 0**,
  with all 29 Section A rows reporting `aomdec --summary exit 0` and no
  `aomdec: SKIP` rows. Separately, standalone `dav1d.exe` decoded all
  **37/37** committed `.obu` artifacts with exit 0, and its raw output was
  byte-identical to FFmpeg libdav1d for every artifact. Details:
  `docs/decoder_evidence_2026-12-27.md`.
- Fresh differential checks: the 7,020-case forward N2 2D matrix is
  byte-identical to the compiled vendor (both SHA-256
  `2BC29D7E93865D37DAD0A6FB7BAF630ACB6174300563B78F6C1E406B626FEF51`);
  the 7,020-case base forward matrix is also equal.
  A 729-case highbd inverse 2D differential probe over all 19 shapes (bd 8/10/12,
  every port-supported TxType, including the 64x64 full-raster facade)
  matched the compiled vendor byte-for-byte (both outputs SHA-256
  `2ADBF50E7F7611E56E7B6BD3C4C51375283A9C526AEDA503F4A88C77FF94F962`).
  `tools/cuport/audit.ps1` exits 0 on the live ledger: 2,642 rows,
  16 verified / 17 failed / 2,609 untested, honesty invariant OK; every one
  of the 16 verified reference function names was found in `src/`, and no
  unverified CUDA/hybrid candidate was promoted.
  `tools/fuzz_configs.ps1` with deblock re-enabled: PASS 12 FAIL 0 (seed
  12345). The fuzzer now also has `-IncludeMono`, `-IncludeGop` and
  `-IncludeTenBit`; the 24-iteration mixed run (seed 20261226) reported PASS
  24 FAIL 0, the 120-iteration mixed run (seed 20261227) reported PASS 120
  FAIL 0, and the 300-iteration mixed run (seed 20261228) reported PASS 300
  FAIL 0 across 8-bit 4:2:0, mono, low-delay P and 10-bit keyframe streams.
  The fuzzer now keeps running when a CLI refuses under Windows PowerShell
  5.1: a scratch CLI failing with exit 7 was reported as two FAIL rows
  (`enc=7 vs=0`) with script exit 1 instead of aborting the sweep.
- Derived measured pins were rebaselined: 22 of 29 `dtrace9` rows in
  `tools/golden_gen/main_rdo.c` / `expected_rdo.txt`, nine `.obu` artifacts
  and their reconstruction raws under `src/l8_bitstream/tests/goldens`, and
  the affected encoder/pipeline pins. All ten affected `verify_decode4.ps1`
  modes exited 0 with `CONTENT 1:1` checks.
- Regenerated `docs/conformance_matrix_2026-12-18.md` after the artifact
  rebaseline: PASS 72 / FAIL 0 / SKIP 0. The table now carries the nine new
  artifact sizes, F1 267 -> 268 B (TU1 29 -> 30 B), IVF 347 -> 348 B, and
  B-37 5,494 -> 5,466 B; all rows remain PASS. The script's F1 prose and
  hash were updated to the current artifact. (The script was run under
  Windows PowerShell 5.1 because the harness denies pwsh 7 named-pipe process
  launch; ST-01 records exit 1 instead of the older exit 3, still expected
  nonzero.)
- Fresh measurements on this working tree: Release CTest **23/23 passed,
  0 failed, 430.09 s**; GATE **920,805 B / 442 lines**, SHA-256
  `8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B`, equal
  to `expected_primitives.txt`; `tools/cite_check.ps1` exit 0, 3,930
  citations, 3,911 resolved in-tree, 0 out-of-range, 19 external
  unresolved.
- Final-state re-run after the tooling, highbd warp and record edits: Release
  CTest **23/23 passed, 0 failed, 387.12 s**; GATE again 920,805 B / 442
  lines with the same SHA-256, byte-identical to `expected_primitives.txt`.
- Latest final-state re-run after adding the no-driver test, 10-bit
  all-intra multi-frame support and the NVRTC PTX cache: Release CTest
**25/25 passed, 0 failed, 197.87 s**; GATE again 920,805 B / 442 lines with the same SHA-256,
  byte-identical to `expected_primitives.txt`.
- `tools/td0_ladder.ps1` now invokes the current build-tree generator at
  `build/tools/golden_gen/Release/golden_primitives.exe` instead of a stale
  duplicate under `build/golden_gen/Release`. Fresh run: rungs a-g all PASS
  (byte-exact, ffmpeg exit 0), `FIRST DIVERGENT RUNG: none (all rungs
  byte-exact)`, exit 0. The script now returns exit 1 when a rung diverges or
  ffmpeg fails; a scratch failing ffmpeg (exit 9) produced `ffmpeg FAILED`
  for a-g, `FIRST DIVERGENT RUNG: a`, exit 1.
- Re-checked the packaging tree: `cmake --install build --prefix
  build/install_verify` exited 0 and installed 1 CLI binary (`bin`), 19 static
  libraries (`lib`) and 1 public header (`include/cusv1/av1_gpu_enc.h`). The
  installed `av1_gpu_cli --version` printed `av1_gpu_cli 0.4.0` and
  `av1_gpu_enc ABI 0.4.0`. The CPU-only hosted CI workflow is now demonstrated
  green (below). Added a basic ZIP CPack package configuration: `cpack -G ZIP`
  produced `build/CuSV1-0.4.0-win64.zip` (3,073,150 bytes on the current
  regeneration, 25 archive entries
  including directories: `bin/av1_gpu_cli.exe`, `include/cusv1/av1_gpu_enc.h`,
  19 `lib/*.lib`); extracting it and running the packaged CLI printed
  `av1_gpu_cli 0.4.0` / `av1_gpu_enc ABI 0.4.0`. A separate clean external
  CMake consumer project built against only the extracted package plus CUDA
  12.2, linked all 19 packaged libraries, and ran: `version=0.4.0`,
  `send=0 recv=0 bytes=1012 pts=0`, exit 0. Checkpoint 6 is MET within this
  documented scope; GPU-hosted CI remains unconfigured and overall project
  ship-readiness is not claimed.
- Added `.github/workflows/windows-ci.yml`: a `windows-2022` CPU-only workflow
  that installs CUDA 12.2.2 via `Jimver/cuda-toolkit@v0.2.36`, configures and
  builds Release, runs CTest, and checks the primitive GATE byte-for-byte.
  To let binaries start on a runner without the NVIDIA display driver,
  `av1_gpurt` now delay-loads `nvcuda.dll` and `gpurt::deviceCount()` returns
  0 after a `LoadLibraryW(L"nvcuda.dll")` probe fails (with `context()`
  throwing a clear error if called without a driver). Verified locally with
  `dumpbin /dependents` reporting `nvcuda.dll` under delay-load
  dependencies, and all GPU tests still pass on the RTX 3090. Actual GitHub
  Actions run `52136694814` on branch `ci-audit-20261227`, commit
  `c99b330a1e04cdeb30b5fd6a053a2e8e0407d5d5`: **completed / success**.
  The run installed CUDA 12.2.2, built Release, passed `24/24` CTest tests
  in 32.60 s, and passed the primitive GATE step. Record and raw log reference:
  `docs/ci_github_actions_2026-12-27.md` and
  `build/n2_ref_probe/gh_actions_run_52136694814.log`.
- Fresh advisory measurements on this working tree: `tools/parity_gap.ps1
  -Docs` exited 0 in 46.0 s with 2,642 reference functions, 1,929
  name-matched and 713 unmatched (11 content-evidenced, 122
  documented-parked, 580 unclassified). This follows the 2026-12-26 prefix
  variant fix in the locator: stripping `svt_av1_` and `av1_` in addition to
  the prior prefixes moved the measurement from 1,620/1,022 (and 1,618/1,024
  before the warp symbols were renamed) to 1,928/714, and the landed
  `addFilmGrain` wrapper made it 1,929/713. The newly matched
  names include already-ported functions such as `filterIntraPredictor`,
  `highbdWarpAffineC`, `kMeans`, and `calcIndices`; the tool remains a
  name-based locator, not a parity proof. `tools/coverage.ps1` exited 0 with
  PORTABLE-C COVERAGE 74.4% (111,418 / 149,812), WIRED SHARE 44.2% (49,240 /
  111,418), INDEPENDENCE 19 of 114 test files. These are progress instruments,
  not completion evidence.
- Added `tools/ffmpeg_plugin/verify_adapter.ps1` as an explicit end-to-end
  adapter verification script. Measured 2026-12-28:
  `adapter_verify: PASS 15 FAIL 0`, exit 0, covering encoder/help/options,
  reserved option refusals, bitrate, software color/mono/10-bit packet and
  recon equality vs the native C ABI CLI, CUDA-frame vs software IVF equality,
  and all-intra multi-frame count/PTS/flush/decoder agreement.
- Added the test-only Slice B0 compiled-SVT oracle `golden_intra_fast_cost`
  under `tools/golden_gen`:
  `main_intra_fast_cost.cpp`, `intra_fast_cost_bridge.c`,
  `svt_intra_fast_cost_gen.c`, `intra_fast_cost_stubs.c`, and
  `expected_intra_fast_cost.txt` (5,430 lines, 252,855 bytes, SHA-256
  `36126D85C78BD39E5CE8687C403EBB737619EAD7627F74F8FA6DBE6AE2AA3B61`).
  The bridge compiles pinned vendor `rd_cost.c` directly with pinned CDF tables
  and helper extracts; it emits 5,429 candidate rows over all 85 CS4 blocks
  (B=8/16/32/64) plus 4 zero-residual flat blocks, with rate, distortion, cost
  and winner. Replay test in
  `src/l6_pipeline/tests/test_intra_fast_cost_golden.cpp` passed
  **54,804/54,804 assertions** in Release and in Debug ASan. Release full
  pipeline is now **564/564 cases, 1,091,906 assertions**; full Release CTest
  is **24/25 passed** (only `l8_bitstream` 66/68 fails).
- Slice B1 (prediction portion) added `golden_intra_prediction`:
  `tools/golden_gen/main_intra_prediction.cpp`,
  `intra_prediction_bridge.c`, `svt_intra_prediction_tables.c`, and
  `expected_intra_prediction.txt` (90 lines, 69,220 bytes, SHA-256
  `EFFB49D21B4AF4D6976E2C52A9A55C21F7F6933A824D16C30021B74307E2C1B1`).
  It compiles the existing verbatim vendor intra predictor extract and emits
  all 85 CS4 walk blocks at their chosen luma mode/angle delta plus 4 flat
  zero-residual blocks; every predicted byte and hash matched the port in
  `src/l6_pipeline/tests/test_intra_prediction_cs4_golden.cpp`
  (**44,724/44,724 assertions** in Release and Debug ASan).
  After adding and correcting the B1 stage oracle below, full l6 suite is
  **566/566 cases and 1,138,164/1,138,164 assertions**.
  Full Release CTest is **24/25 passed** in 212.53 s (only `l8_bitstream`
  fails).
- Slice B1 transform/quant/dequant/inverse/coefficient-cost oracle added as
  `golden_intra_stage` (`main_intra_stage.cpp`, `intra_stage_bridge.c`,
  `intra_stage_rtcd.c`, `svt_intra_stage_tables.c`, `intra_stage_stubs.c`,
  `expected_intra_stage.txt`: 86 lines, 7,198 bytes, SHA-256
  `CACCD566913374A752FA3E6D084FE096141BFCD1A1BD73B85C0C899FC6DDB7C9`).
  The bridge compiles pinned vendor `rd_cost.c`, `transforms.c`,
  `inv_transforms.c`, `full_loop.c`, `md_config_process.c`, `coefficients.c`,
  `md_rate_estimation.c`, `cabac_context_model.c`, and
  `C_DEFAULT/encode_txb_ref_c.c` without `svt_p3rd_gen`. Replay test
  `golden intra_stage: CS4 chosen blocks match compiled SVT C` passes
  **1,534/1,534 assertions** in Release and Debug ASan across all 85 CS4
  blocks.
  The initial oracle configuration was wrong in four test-only respects:
  it called vendor `svt_aom_quantize_inv_quantize` (the non-RDOQ `_b` path)
  instead of the vendor FP quantizer used by `composition.c:6778-6793` and
  `pipeline.cpp`; it omitted `svt_aom_init_mode_probs` and
  `svt_aom_estimate_syntax_rate`, leaving the vendor transform-type cost
  table unfilled; it called `svt_av1_cost_coeffs_txb` for `eob == 0` instead
  of `av1_cost_skip_txb`; and it hashed the post-`svt_handle_transform64x64`
  compacted 64x64 buffer against the port's pre-compaction forward output.
  After correcting the oracle only under `tools/golden_gen`, vendor
  `svt_av1_quantize_fp_facade` matches the production FP path and all
  eob/qcoeff/dqcoeff/recon/coefficient-bit and forward-hash checks pass.
  Per authorization, production code, `composition.c`,
  `expected_primitives.txt`, `ecs5_gate.inc`, and `.obu` artifacts were not
  modified.
- Full Debug ASan CTest with the corrected B1 stage oracle: **24/25 tests
  passed** in **781.46 s**; only `l8_bitstream` failed (68 cases: 66 passed,
  2 failed; 9,299 assertions: 9,297 passed, 2 failed; the two
  `REQUIRE(rd == tuSize)` failures are at
  `src/l8_bitstream/tests/test_bitstream.cpp:733` and `:897`).
  Full Release CTest remains **24/25 passed** in **212.53 s**, only
  `l8_bitstream`.
- Borrowed SVT transform/quantize unit tests built out-of-source at
  `build/svt_unit` with `BUILD_TESTING=ON`, `COMPILE_C_ONLY=OFF`,
  `CMAKE_BUILD_TYPE=Release`, `CMAKE_OUTPUT_DIRECTORY=build/svt_unit/bin` and
  NASM `C:/msys64/usr/bin/nasm.exe` (NASM 2.16.03): SvtAv1UnitTests build
  succeeded; `third_party/SVT-AV1/Bin` was not created and the vendor tree
  stayed clean.
  GTest filter
  `*Quantize*:*FwdTxfm1d*:*FwdTxfm2d*:*InvTxfm1d*:*InvTxfm2d*:*ForwardTransform*:*Fwht*:*AdaptiveScan*:*EncodeTxb*`
  ran **1,936 tests from 38 suites, 1,936 passed, 0 failed, 342 disabled**, in
  **111.933 s**; a separate `*ComputeCulLevelTest*` run passed **1/1**.
  `ForwardtransformTests` (`AVX512_ForwardTransformTest`) ran 0 tests because
  SVT's test main excludes `AVX512` when the host CPU does not advertise
  AVX512F/AVX512ICL.
  First configure without NASM failed at `CMakeLists.txt:113`
  (`enable_language(ASM_NASM)`), and `COMPILE_C_ONLY=ON` failed during generate
  because `test/CMakeLists.txt` still references `ASM_SSE4_1`/`ASM_AVX2`/
  `ASM_AVX512`; the NASM-configured build succeeded.
- Borrowed compiled-vendor fixture oracle added under `tools/golden_gen`:
  `main_svt_tx_quant.cpp`, `svt_tx_quant_bridge.c`,
  `svt_tx_quant_patterns.h`, `expected_svt_tx_quant.txt`, and
  `replay_svt_tx_quant.cpp`, with CMake targets `golden_svt_tx_quant` and
  `replay_svt_tx_quant` (neither registered with CTest).
  Expected file: `svt_tx_quant_vendor_v1` + **2,660 rows** (2,661 lines,
  **114,133 bytes**, SHA-256
  `65D6AB0C43E58FF4BB7189FAB38A3E9F0D12CB167E1F00A9405EE344713EE251`).
  Rows: `fwd2d` 486, `fwd2d_n2` 162, `fwd2d_n4` 162, `inv2d` 597,
  `quant` 975, `fwd1d` 36, `inv1d` 36, `fwht` 23, `scan` 162,
  `default_scan` 4, `token_scan64` 1, `levels` 16.
  Replay through production port functions: **rows=2660, assertions=7857,
  passed=7857, failed=0, unsupported=5**.
  The 5 unsupported rows are TX_64X64 IDTX (`fwd2d` 3, `fwd2d_n2` 1,
  `fwd2d_n4` 1): `transforms::fwdTxfmSupported` rejects non-DCT types at
  width/height >= 64, so these SVT-allowed rows were not executed and remain
  a named coverage gap.
  No production code was changed in this slice, and the new oracle is outside
  gating CTest.
- Slice B2a (S=4 luma-only compiled-vendor full walk) added
  `tools/golden_gen/main_svt_b2a_s4.cpp`, `svt_b2a_s4_bridge.c`,
  `svt_b2a_s4_pred_rtcd.c`, `svt_b2a_s4_stubs.c`, `svt_b2a_s4_vendor.txt`,
  and `replay_svt_b2a_s4.cpp`, with CMake targets `golden_svt_b2a_s4` and
  `replay_svt_b2a_s4` (neither registered with CTest).
The generator compiles
  real vendor `entropy_coding.c` and `enc_intra_prediction.c` into the bridge
  and links real vendor `transforms.c`, `inv_transforms.c`, `full_loop.c`,
  `md_config_process.c`, `coefficients.c`, `C_DEFAULT/encode_txb_ref_c.c`,
  `C_DEFAULT/filterintra_c.c`, `C_DEFAULT/variance.c`,
  `C_DEFAULT/intra_prediction_c.c`, `intra_prediction.c`, `rd_cost.c`,
  `md_rate_estimation.c`, `cabac_context_model.c`, `convolve.c`,
  `bitstream_unit.c`, `common_utils.c`, and `svt_log.c`.
It builds a real
  `PictureControlSet`/`mi_grid_base`, a 64-leaf MI grid, per-leaf
  `ModeDecisionContext`/`BlkStruct`/`EcBlkStruct`, luma coefficient and
  partition neighbor arrays, and a live `FRAME_CONTEXT` updated in Z-order.
  Golden file `svt_b2a_s4_vendor.txt`: 195 lines, 34,505 bytes, SHA-256
  `4366CF4B8161DBF66EF427CA713248D5AAE1C3FFBE2682387D26D80106A860EC`.
  Replay through production port luma-only functions: **rows=64,
  assertions=25,668, passed=25,668, failed=0**, including **12,416/12,416**
  vendor-vs-committed-`ecs44_*`-gate assertions.
Final luma-only port state:
  `bitstream_len=102 bitstream_hash=678561305 cdf_hash=3936177724
  na_hash=2681817753`.
No mismatch was found between the compiled-vendor walk, the
  committed S=4 gate, and the production port luma-only walk.
- TX_64X64 IDTX classification (no production change): SVT's test-only
  `is_txfm_allowed` permits `TX_64X64` + `IDTX`, and the raw low-bit-depth
  vendor forward kernels contain an IDTX path, but AV1 production ext-tx sets
  force `EXT_TX_SET_DCTONLY` for `txsize_sqr_up > TX_32X32`
  (`common_utils.h:get_ext_tx_set_type`), `av1_ext_tx_used` row 0 permits only
  `DCT_DCT`, and the vendor inverse 64x64 facade asserts `DCT_DCT`.
The
  port's `transforms::fwdTxfmSupported` rejects non-`DCT_DCT` at
  width/height >= 64, so the 5 unsupported rows are a port predicate/coverage
  gap at an SVT-test-matrix-only combination, not a production-signalable path
  and not a missing kernel.
- Owner-accepted stale color-artifact refresh (2026-12-29): only
  `src/l8_bitstream/tests/goldens/structural_keyframe_color4.obu` and
  `structural_keyframe_color8.obu` were updated mechanically from the
  already-updated `src/l8_bitstream/tests/ecs5_gate.inc` arrays, which equal
  the `expected_primitives.txt` `tu_color4` / `tu_color8` gate lines.
The
  old bytes were preserved under
  `build/n2_ref_probe/b2_audit_old_artifacts/`:
  - color4: old 214 bytes, SHA-256
    `18CCCA9F8F5265984002DB86942035471CFF919E7E0CE9529262D99260AE0816`;
    new 209 bytes, SHA-256
    `B622F54DD5FA83AAC1A2B90A5B5A597FA4106A40A964489F7D2C691B84F8B9E2`.
- color8: old 161 bytes, SHA-256
    `42C1C57BC59B4859277B4F6BC698F571D2703A6550CB8E00CE8AB9A6E3F0CBA3`;
    new 161 bytes, SHA-256
    `DBC0CC242B9C26918D77044E3242897F2E19CF6468AA2ECCF4FDD0FBA376577E`.
- Final verification after that update:
  - `av1_l8_bitstream_tests.exe`: **68/68 cases, 11,585/11,585
    assertions, 0 failed**.
The former 9,301-assertion count was an
    aborted run in which two `REQUIRE` failures stopped their test cases
    early; with both passing, all following CHECKs execute.
- full Release CTest: **25/25 passed** in **200.03 s**
- full Debug ASan CTest: **25/25 passed** in **768.42 s**
- byte-safe GATE: **920,796 bytes / 442 lines**, SHA-256
    `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`,
    equal to `tools/golden_gen/expected_primitives.txt`
- FATE (`tools/fate/run_fate_matrix.ps1 -CacheDir build/fate_samples
    -OutDir build/fate_results -NoDownload`): **PASS 32 / FAIL 0**
- Local commit series before push: **10 local commits** from `8ff8a02` through
  `8dd593e` (`8ff8a02`, `6a99455`, `3617eb2`, `d74ff81`, `d87f148`,
  `1f6c4ba`, `b4d7352`, `a877832`, `9bfc44c`, `8dd593e`), all on local
  `master` without pushing; this docs-only follow-up commit records the final
  status and changes no code.
- Checkpoint 4 is **MET** after the owner's 2026-12-29 ratification (see `named_deviation_ledger_2026-12-27.md`).
Accepted scope limits include `subpelTreeBinding` always using the pruned tree, unconsumed `min_blk_sz`/`mvp_th`/`hp_mv_th` in the real `readRefineMeMvs` path, unstarted chroma/B3 work, and the broader lowercase `/PARKED` inventory.
- INV-06 and INV-23 fixes (2026-12-29):
  - INV-06: `src/l6_pipeline/deblock_apply.cpp` no longer hardcodes
    `pq.doY = true`.
The new optional `DlfWalls*` overload calls the landed
    vendor-faithful `l10_filters::deblock::meBasedDlfSkip(*walls, 0, &doY,
    &doUv)` before `pickFilterLevelByQ`; the default null path uses an I-slice
    wall (vendor early return true/true).
New compiled-vendor oracle
    `golden_deblock_me_skip` emits `deblock_me_skip_vendor.txt`: 7 lines,
    326 bytes, SHA-256
    `5762BFA5AB095A4EAA286EF687A16DBD9E4D20D77FF629FB182BBDAD62241406`.
  - INV-06 RED: `test_p5_3_deblock_apply.cpp:309`, `:330`, `:364` failed to
    compile with C2660 before the overload existed; the focused test then
    exposed a compound-assertion harness issue and a harmless no-change case,
    both corrected in the test.
GREEN: `INV-06:*` 1 case, 62/62 assertions.
  - INV-23: `AomReadBitBuffer` and `AomReader` carry the vendor error-handler
    fields; `rbReadBit` invokes the handler on out-of-buffer reads; corrupt
    `readSegmentId` values report through the handler and return -1 without
    updating the map.
RED: `test_entropy.cpp:2472`, `:2473`, `:2483`, `:2484`,
    `:2509`, `:2510` failed to compile because the handler fields were absent;
    GREEN: `INV-23:*` 2 cases, 8/8 assertions.
  - Final verification after both fixes: l6 567/567 (1,138,226 assertions),
    l7 155/155 (108,952 assertions), Release CTest 25/25 in 215.21 s, Debug
    ASan CTest 25/25 in 779.51 s, GATE 920,796 B / 442 lines SHA-256
    `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`,
    FATE PASS 32 / FAIL 0.
Checkpoint 4 is MET after the 2026-12-29 owner ratification.
- Approved six-checkpoint Definition-of-Done baseline (2026-12-27):
  checkpoints **2, 3 and 6 are MET within their documented scopes**
  (checkpoint 2: standalone decoder matrix/SKIP-free aomdec plus standalone
  dav1d; checkpoint 3: owner-accepted quantified C1 performance gap, no GPU
  speedup claimed; checkpoint 6: green CPU-only GitHub Actions run
  `52136694814` plus verified ZIP CPack). Checkpoint **1 remains
  PARTIAL**; Checkpoint 4 was subsequently closed by the 2026-12-29 owner ratification (Checkpoint 5 is MET). These scoped MET results are not proof the entire project is
  ship-ready; see `docs/dod_tally_2026-12-27.md`.
- Approved priority order for remaining work: formal deviation-ledger closure,
  final ASan declarations, clean-machine package verification, and FFmpeg
  adapter correctness before larger architectural work. All
  implementation-dependent tasks remain separately gated behind explicit
  authorization.
- Formal deviation-ledger inventory added at
  `docs/named_deviation_ledger_2026-12-27.md`: 28 explicit uppercase
  `NAMED DEVIATION` markers across 15 non-test source/header files, plus known
  resolved behavioral deviations and open behavior limits. On 2026-12-28 the
  owner individually ratified all 28 exact uppercase markers with qualifications:
  21 ABI/carrier/equivalent-shape adaptations, 3 reference-boundary guards,
  3 functional scope limitations (accepted only for the currently supported
  configuration), and 1 explicitly accepted non-equivalent OOM exception
  behavior (`ransac.cpp:367`). Item 2 is scoped to the pinned production
  configuration; item 14 retains the HBD verification limitation; all original
  uncertainty and missing-test notes remain. This does **not** ratify the
  separate broader lowercase `named deviation` / `PARKED` inventory;
  that separate review was completed by owner ratification on 2026-12-29 and Checkpoint 4 is now MET.
- Final Debug ASan declaration (2026-12-28): full Debug ASan CTest **25/25
  passed, 0 failed**, 750.39 s. Two ASan-only test issues were fixed: the
  Phase 1 test destroyed its CUDA context before its stream (now stream then
  context), and the ASan-instrumented `l19_encoder` test needed a test-only
  32 MiB stack reservation for the large 64x64 artifact fixture. Release
  behavior and assertions were not weakened.
- Authorized G1/G2 parity work (working tree, 2026-12-28): G1 replaced the
  production `rdliteLambda` qindex approximation with
  `l15_rc::computeRdMult` using the 8-bit KEY_FRAME production carrier
  (`frameType=KEY_FRAME`, `updateType=KF`, non-RTC, no stats-based modulation);
  `golden_gen/composition.c` was updated to mirror it and
  `expected_primitives.txt` regenerated: 920,796 B / 442 lines, SHA-256
  `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`.
  Focused G1 tests: 2/2 cases, 261 assertions passed against
  `l15_rc::computeRdMult` plus existing compiled-SVT `golden_rc` coverage.
  G2 removed hardcoded `makeSubpelCtrls()` and derives controls from
  `deriveMdCfgDefault(...).meSubpelLevel` via `setMdSubpelMeCtrls`; new
  `golden_subpel_controls` compiles vendor `md_subpel_me_controls` for levels
  0-10 (12-row golden) and G2 test passed 461 assertions. G4: existing compiled
  golden covered only the DIFFWTD `pick_interinter_seg` arm (`pi_seg` x10);
  added `golden_wedge` (`tools/golden_gen/main_wedge.c` includes pinned vendor
  `inter_prediction.c` and `enc_inter_prediction.c` directly) emitting 36 WEDGE
  rows (9 block sizes x 2 fixtures x useRate 0/1) plus 18 fixed-sign rows;
  replay test `golden wedge: pickInterinterMask WEDGE branch matches compiled
  SVT C` passed 602/602 assertions with no production compound-search change.
  A lead review found `s.subpelCtrls` was assigned only in
  `configureFullRd` (called from `runStage0` after `refineLeafMe`); fixed by
  deriving/assigning the full ENC_MR controls in `prepareDecisionState` before
  ME refinement. RED confirmed zero controls (`obs.enabled==0`, `meSad
  4294967295`), GREEN confirmed both `decideInterBlock64` (P2-10 340/340) and
  `decideInterGrid2x2` (P2-11 672/672) receive all 13 derived fields in
  `refineLeafMe`. The per-field audit corrected an earlier overstatement: the
  production `readRefineMeMvs` path consumes enabled, max_precision,
  iters_per_step, subpel_search_type, pred_variance_th, abs_th_mult,
  round_dev_th, skip_diag_refinement and bias_fp; `min_blk_sz` is consumed only
  by `readRefineMeMvsLightPd1` (not this path), `mvp_th`/`hp_mv_th` are not
  copied into its `FlCtx`, and `subpelTreeBinding` always calls the pruned tree
  even when mode-config derives `kSubpelTree`. The method/mvp/hp gaps remain a
  named reference divergence requiring separate authorization. After the fix:
  full `av1_l6_pipeline_tests` 563/563
  (1,037,102 assertions), `l19_encoder` 33/33, `cli` 36/36; full Release CTest
  **24/25 passed** in 208.95 s (only `l8_bitstream` 66/68 fails), full Debug
ASan CTest **24/25 passed** in 751.55 s (only `l8_bitstream` fails; includes B0/B1 prediction oracles). The two
  remaining l8 failures are unresolved stale color4/color8 keyframe artifacts
  awaiting independent compiled-SVT evidence. Feasibility check: the pinned
  vendor full encoder was configured and built out-of-source under
  `build/svt_ref` (MSVC x64 C-only);
  `SvtAv1EncApp.exe` ran on the exact 64x64 CS4 fixture at qp25/preset8
  (126-byte payload) and qp25/preset-1 (87-byte payload), but its full-RD
  preset/tune/partition policy has no direct configuration mapping to the
  custom CS4/CS5 D2 RD-lite S=4..32 fixtures, and no same-input compiled-SVT
  oracle for `ecs44/ecs48` or `tu_color4/8` was achieved; the two `.obu`
  artifacts stay untouched. GATE passes at 920,796 B / 442 lines,
  SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`;
  FATE harness after G1/G2 is 32/32 PASS with 16 CUDA probes, 96 reference
  records and 2 timestamp probes PASS. Checkpoint 4 remains PARTIAL at that historical point; it was subsequently closed by the 2026-12-29 owner ratification.
No commit was made for that earlier check.
- Per owner direction, wrote the GPU first-wave investigation plan at
  `docs/gpu_first_wave_plan_2026-12-27.md`: kernel-selection criteria, ranked
  candidates, dependency analysis, correctness strategy, measurable benchmark
  criteria and execution order. After plan approval, implemented the narrow
  C1 64x64 monochrome all-intra GPU path behind CMake
  `AV1_ENABLE_GPU_64X64` (default OFF) and runtime
  `Av1GpuCfg.use_gpu_64x64` / FFmpeg `-gpu` (default false). Bit-exact test
  passed 27,472 assertions across qindex 0/50/100. Performance rejected:
  five measured runs gave median host full 0.7485 ms vs GPU full 1.2928 ms
  (-72.7%, required +10%); upload0.1992, download0.2086, kernel/sync0.2126 ms.
  Host decision alone was0.5311 ms. Owner accepted the quantified C1 gap on
  2026-12-27 and directed C2 profiling/design without committing to a larger
  GPU rewrite. C2 clean bench data and architecture candidates E1-E4 are in
  `docs/gpu_wave2_profile_design_2026-12-27.md`; default remains host. First C2
  measurements: N=256 async launches cost 4.529 us/launch vs 40.405 us sync;
  16x4 KiB uploads 0.624 ms vs one 64 KiB upload 0.043 ms; host decision
  medians B4/B8/B16/B32/B64 = 1.5/13.4/36.6/129/472 us plus ~44 us init.
  E3 batched five-kernel 64x64 chain (no transfers): 90.5 us/block at N=1,
  69.6 at N=4, 61.1 at N=16 and 59.4 at N=64; Candidate B is the measured
  next direction for any further authorization, not yet implemented.
- Older open-deviation pointers are superseded by landed commits: FS5d was
  closed by `c3e352a` (TX_64X64 unified on the 1024-position token domain,
  including the GPU token kernel); P5-3f was closed by `4333bcf`
  (chroma deblock junction order restored, regression test
  `test_p5_3f_junction.cpp` passes); low-delay P-frame loop restoration was
  restored by `27c58e5`. The historical entries below remain as history.
  These corrections do not by themselves establish that all six DoD
  checkpoints are met; the project goal remains active.

## Verified milestones

- The project has **23 CTest targets** (`ctest -N` at HEAD, 2026-12-23; ffcb59a added
  `ffmpeg_acceptance_selftest` and `ffmpeg_acceptance` - the 22nd and 23rd
  targets). The full Release suite last measured **21/21 passing at 9c6e05e
  (404.41 s)** on 2026-12-22, before the acceptance line landed; on 2026-12-17
  it measured 20/20 passing at 8ffa80f (382.98 s; earlier runs that day
  399.2 s at b702e2e, 380.36 s at d30b405, 386.81 s at fb556f1, 387.69 s at
  0759629, 398.47 s at 1a8579e, 397.36 s at 791343c, 398.00 s at bd6bc12,
  388.65 s at 87ab7cf, 373.21 s at 5b0cf6a, 374.30 s at 35a6133, 373.74 s at
  7f1d768, 377.10 s at 4e82b00, 373.15 s at b84c009, 377.26 s at 9e16193,
  374.82 s at 36d760e, 373.08 s at 6257c43, 376.80 s at 440d4ce, 373.76 s
  at fe87e45, 373.60 s at c19fbc4, 376.90 s at 092d933, 373.26 s at 3c74270,
  373.93 s at 2fe6b64, 374.82 s at b19692f, 375.10 s at 47a36bb, 373.93 s
  at 51e0ab7, 373.69 s at e75d75b, 380.17 s at 6bbd2f3 (P3-1);
  l4_intra 273-287 s, pipeline
  ~73 s, l5_motion ~23 s, l3_transforms ~15 s; the rest <= 1.2 s). The 20th target,
  `l19_encoder`, was added by the 2026-12-10..14 M1 seam commits; docs quoting
  19/19 are pre-M1 and stale; docs quoting 21/21 are stale since the ffmpeg
  acceptance line landed (21 -> 23 targets). The full suite WAS re-run at
  HEAD (5a9498c + in-flight WIP, 2026-12-23): 22/23 in 404.08 s (l19_encoder
  red = the P-frame restoration-descope WIP).
- The golden primitive gate last measured **442/442 lines with a zero diff on
  2026-12-22** (920,805 B at 9c6e05e, confirmed there; originally on 2026-12-17;
  M1-a4c b1f3bf7 appended 7 lines: +17,641 B / +7
  lines = inter2x2_tile 16 B, inter2x2_eobs, inter2x2_recon_y/u/v,
  frame_obu_v3_inter_g32 29 B, tu_inter64_g32 167 B; the existing 435 lines
  are byte-identical, ecs4_gate.inc 0 diff; the a4b file was 903,164 B / 435
  lines, a4a 886,881 B / 430, and 885,347 B / 427 before that).
- 37 committed structural AV1 artifacts (+ 25 raws): nine single-frame q100 keyframes
  (five grayscale geometries + four 4:2:0 color geometries) and one two-frame
  forced-decision inter stream (`structural_inter_64.obu`, 198 B, 64x64 4:2:0
  q100, frame 1 = LAST/NEARESTMV/MV=0/skip=0, TX_64X64 luma + TX_32X32
  chroma; ffmpeg 8.1.2 decodes 12,288 B and all 6 planes are content-1:1
  against `ecs432_recon_y/u/v` and `inter64_recon_y/u/v`; new
  `tools/verify_decode4.ps1 -Inter 64`), and one two-frame 2x2 32x32 inter
  stream (`structural_inter_64_g32.obu`, 167 B: frame 0 = ecs416 c16 keyframe walk (lumaB=32),
  frame 1 = 2x2 of 32x32 leaves with neighbor contexts and the luma inter
  tx-type; ffmpeg 8.1.2 -> 12,288 B, F0 vs `ecs416_recon_y/u/v`, F1 vs
  `inter2x2_recon_y/u/v`, 6/6 planes 0 differing; new
  `tools/verify_decode4.ps1 -Inter2 64`), and the first searched-decision
  two-frame stream (`structural_inter_search64.obu`, 194 B at P4-3b 63f6f4f, was 201 B: frame 0 =
  ecs432 c32 keyframe walk, frame 1 = searched decision for the single
  top-left 64x64 leaf - ME + AMVP/injections + mdStage0 + fastLoopCore +
  strict-< argmin, chosen NEWMV with subpel MV (4,-32); v4 headers; ffmpeg
  8.1.2 -> 12,288 B, F0 vs `ecs432_recon_y/u/v`, F1 vs committed
  `inter_search64_recon.raw` (6,144 B), 6/6 planes 0 differing; new
  `tools/verify_decode4.ps1 -InterSearch 64`), and the first searched 2x2
  grid stream (`structural_inter_search64_g32.obu`, 236 B at P2-11b, now
  209 B at P4-3b 03c417d: four searched
  32x32 leaves with neighbour-derived AMVP/DRL/mode/ref contexts; ffmpeg ->
  12,288 B, F0 vs `ecs432_recon_y/u/v`, F1 vs committed
  `inter_search64_g32_recon.raw` (6,144 B), 6/6 planes 0 differing; libaom
  cross-decode 0/6,144; new `tools/verify_decode4.ps1 -InterSearch2 64`),
  and the 3-frame multi-reference + compound stream
  (`structural_inter_search64_compound.obu`, 211 B at P4-3b 63f6f4f, was 218 B: frame 0 = CS4 c32
  keyframe slot 0; frame 1 = CS4 shifted down 4 rows, searched single-ref
  LAST NEWMV mv (4,-32), refresh 0x02 slot 1; frame 2 = 50/50 average of
  f0/r1 recons, chosen compound NEAREST_NEARESTMV AVERAGE LAST+BWDREF,
  refresh 0x04; v5 header, enable_masked_compound=1; ffmpeg -> 18,432 B = 3
  frames, F0 vs `ecs432_recon_y/u/v`, F1 vs `inter_search64_recon.raw`, F2
  vs `inter_search64_compound_recon.raw`, 9/9 planes 0 differing; libaom
  cross-decode 0 differing; new `tools/verify_decode4.ps1 -InterSearchC 64`).
  Also the decoded group-1 masked-compound stream
  (`structural_inter_search64_masked.obu`, 212 B at P4-3b 63f6f4f, was 219 B: F0/F1 as artifact C; F2 =
  64x64 single leaf NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0),
  comp_group_idx=1, COMPOUND_DIFFWTD type 3, mask_type 0 (DIFFWTD_38 blend);
  ffmpeg -> 18,432 B, 9/9 planes vs `ecs432_recon_y/u/v`,
  `inter_search64_recon.raw`, `inter_search64_masked_recon.raw`; libaom
  cross-decode 0 differing; new `tools/verify_decode4.ps1 -InterSearchM 64`).
  Also the decoded OBMC motion-mode stream (`structural_inter_search64_obmc.obu`,
  272 B: F0 CS4 S=32 keyframe; F1 split-36/18 searched with enableObmc=1, TL
  NEWMV (0,-36), TR NEARESTMV (0,-36) SIMPLE, BL NEWMV (64,-64) OBMC drl 0,
  BR NEWMV (72,-64) OBMC drl 1, overlappable 0/1/1/2; v6 88-bit header byte 5
  0x43 -> 0x47 is_motion_mode_switchable=1; ffmpeg -> 12,288 B = 2 frames,
  F0 3/3 planes vs `ecs432_recon_y/u/v`, F1 3/3 vs
  `inter_search64_obmc_recon.raw`; libaom cross-decode 12,288 B F1 0/6,144;
  new `tools/verify_decode4.ps1 -InterSearchO 64`).
  Also the decoded WARPED stream (`structural_inter_search64_warped.obu`,
  301 B: F1 = CS4 rotated 6 deg about (32,32); TL SIMPLE, TR WARPED npr 1,
  BL WARPED npr 2, BR OBMC drl 1 npr 3; v6 89-bit/12-byte header
  allow_warped_motion=1; ffmpeg -> 12,288 B = 2 frames, 6/6 planes vs
  `ecs432_recon_y/u/v` and `inter_search64_warped_recon.raw`; libaom F1
  0/6,144; new `tools/verify_decode4.ps1 -InterSearchW 64`), and the decoded
  GLOBALMV stream (`structural_inter_search64_gm.obu`, 1,630 B: hash
  keyframe + F1 shifted right 4/down 2 luma px, GM LAST TRANSLATION wmmat
  (-131072,-262144,65536,0,0,65536), TL GLOBALMV MV (-32,-16), TR/BL/BR
  NEARESTMV; ffmpeg -> 12,288 B = 2 frames, 6/6 planes vs 12,288 B
  `inter_search64_gm_recon.raw`; libaom 0/12,288; new
  `tools/verify_decode4.ps1 -InterSearchG 64`).
  Also the decoded ROTZOOM GM + shear-quad GLOBALMV stream
  (`structural_inter_search64_gm_rot.obu`, 1,724 B: hash keyframe + F1
  rotated 6 deg about (32,32); ROTZOOM wmmat
  (-221184,228352,65418,6908,-6908,65418); all four leaves mode 15 GLOBALMV
  at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2; 19-byte V6 header;
  ffmpeg -> 12,288 B = 2 frames, 6/6 planes vs
  `inter_search64_gm_rot_recon.raw`; libaom 0/12,288; new
  `tools/verify_decode4.ps1 -InterSearchG2 64`).
  Also the decoded IFS switchable-filter stream
  (`structural_inter_search64_ifs.obu`, 234 B: CS4 keyframe + CS4-shift
  F1, switchable filter header 11 bytes, dtrace7 4 rows / 7 candidates,
  chosen packs 65537; ffmpeg -> 12,288 B = 2 frames, 6/6 planes vs
  `inter_search64_ifs_recon.raw`; libaom 0/12,288; new
  `tools/verify_decode4.ps1 -InterSearchF 64`).
  ffmpeg on PATH measured 8.0.1-full_build-www.gyan.dev (not the 8.1.2 named
  in earlier entries; all four decode gates re-ran green under 8.0.1). Their
  decoder acceptance and
  reconstruction comparisons are recorded per artifact and plane in
  [decoder conformance](decode_conformance.md). Lossless artifacts do not
  exist; all are one tile.
- The host and GPU frame paths are verified against each other at the five
  square geometries for the configurations recorded in the layer and
  conformance docs.
- **M1 encoder seam (2026-12-10..14, four commits):** `src/l19_encoder`
  (target #20) holds `interPredictAdapter` (0be4bd0, forced-MV single-ref
  prediction via `encMakeInterPredictor`), `estimateTransformAdapter`
  (213a890, zero-residual TX_64X64 tested), `quantizeInvQuantizeAdapter`
  (92c20d6, l3 quantizer, TX_16X16 only, single qindex, no QM/rdoq/shave) and
  the a3 chroma ref-copy dispatch at MV=0 (b702e2e, same ref plane, luma
  origin, no ROUND_UV). These adapters are referenced only from
  `src/l19_encoder` and its tests: no production encode path calls them yet.
- **M1-a3b (d30b405, 2026-12-17):** the predictor origin contract is fixed
  and a driver-level test now drives `performInterCodingLoop` through the
  three real adapters: a luma 16x16 block at (16,16) in a 64x64 frame at
  MV=0 lands at its block coordinates (ref-copy) while the frame origin and
  outside cells stay sentinel; RED was 1019 failing assertions (the adapter
  wrote the prediction at the recon origin); l19_encoder 5/5 cases / 8901
  assertions; full ctest 20/20 @ 380.36 s; GATE diff 0. Deferrals named:
  zero-residual only, chroma origin, 16-bit, 64x64/SB-64 constants, MV=0
  single reference.
- **M1-a4a (fb556f1, 2026-12-17):** inter frame header + multi-frame SPS +
  2-frame TU assembly against an independent generator gate. The 88-bit
  (11-byte) forced inter header is `30 e0 20 00 00 03 64 00 00 00 80`;
  `sps_obu_v3_multi` = 11 B with `still_picture=0`; `frame_obu_v3_inter` =
  157 B; `tu_inter64` = 324 B. l8 gained `writeSequenceHeaderObuV3(dst,
  maxDim, stillPicture=1)`, `writeInterFrameHeaderV3` and
  `assembleTwoFrameTUv3`; keyframe v3 bytes are unchanged. The previously
  unexercised l7 inter header branches matched the independent walk
  byte-for-byte (no l7 defect). New test 820 assertions; l8 35/35 cases /
  5717 assertions; ctest 20/20 @ 386.81 s; GATE 886,881 B / 430 lines /
  diff 0. The a4a inter OBU carries the CS4 keyframe tile for the assembly
  gate; the inter emission walk and 2-frame decode gate are a4b.
- **M1-a3c (five commits, 2026-12-17):** the l19/l6 inter seam is completed
  for the forced-decision slice. `d35d913` a3c2 TX_8X8+TX_4X4 quantize
  dispatch; `4797b5a` a3c3 cul_level DC-sign semantics via l3
  `computeCulLevel` (fixed the a2b inline cul that omitted DC-sign bits:
  131 vs 3 for TX_16X16 coeff[0]=3,[1]=-6); `22f6096` a3c1 geometry contract
  (additive U/V refs+strides, frame dims, superblock size, mb edges,
  subsampling; `cl::buildInterPredictionArgs` factored for a4b) + the
  fractional-MV luma oracle (clamp anchor mv (163,0): HEAD predicted the
  col-35 copy with 251/256 cells differing; independent Python oracle matched
  the port on every cell); `2f71fdc` a3c4 4:2:0 chroma U/V refs + ROUND_UV
  origin/dst with the guarded legacy arm for the a3 fixture (M4 legacy=false
  crashes the a3 chroma test - no silent luma fallback); `0759629` a3c5
  TX_32X32 dispatch. l19 16/16 cases / 39,796 assertions; l6 358/358 /
  531,450 assertions; ctest 20/20 @ 387.69 s; GATE 886,881 B / 430 lines /
  diff 0. a3c6 TX_64X64 emission-domain and a3c7 residual-MV are deferred
  (a4b's l6 emission chain does not need a3c6).
- **M1-a4b (three commits, 2026-12-17):** the first decoder-verified
  multi-frame inter stream. `98773b6` a4b-A: the golden_gen forced-inter
  drive (independent decoder-order walk, 5 inter default-CDF extracts, real
  inter64_tile replacing the a4a placeholder; GATE +5 lines and 2 rewritten
  lines); `8306e01` a4b-B: `pipeline::encodeFrameInterQ` (the forced 64x64
  inter emission walk: partition NONE, skip 0, is_inter 1, single-ref LAST
  0/0/0 ctx 1, NEARESTMV newmv 1/zeromv 1/refmv 0, luma TX_64X64 compacted,
  U then V TX_32X32, prediction via `cl::InterPredictionFn`, recon, no
  inter tx-type since TX_64X64 is DCTONLY; l6 359 cases / 537,656
  assertions; `inter_emission.cpp` is the only l6 TU including
  inter_symbols.h because l16_rdo macros collide with l7's InterpFilter
  enum); `1a8579e` a4b-C: l19 `encodeForcedInterFrame` (frame 0 =
  encodeFrameChromaQ c32, frame 1 = encodeFrameInterQ with the real a1
  adapter, `assembleTwoFrameTUv3`), committed
  `src/l8_bitstream/tests/goldens/structural_inter_64.obu` (198 B),
  three-way identity in l8/l19 tests, and `tools/verify_decode4.ps1 -Inter
  64` (ffmpeg 8.1.2, 12,288 B, all 6 planes 0 differing). GATE 903,164 B /
  435 lines / diff 0; ctest 20/20 @ 398.47 s; l8 36/36 / 5,914; l19 17/17 /
  40,197. Generator, port and ffmpeg agree on the 198-byte TU and all six
  planes. Deferrals: a4c multi-block contexts + inter tx-type, searched ME
  (P2), l18 picmgmt, CLI/ABI.
- **M1-a4c (six commits, 2026-12-17):** the 2x2 32x32 inter cell and the
  inter tx-type surface. `da45cb1` a4c1 `inter_ext_tx_cdf` default table +
  init/equality in l7 (`inter_ext_tx_cdfs_default.inc`, EXT_TX_SETS_INTER=4);
  `710267f` a4c2 `writeTxType`/`readTxType` inter branch (DCT_IDTX / eset 3);
  `404e668` a4c3 `is_inter` through the coefficient chain
  (`writeTxbCoeffs`/`readTxbCoeffs`/`writeBlockCoeffs`/`readBlockCoeffs`,
  trailing default 0 so keyframe/intra bytes are unchanged); `b1f3bf7` a4c4
  generator 2x2 walk + neighbor-context grid in l6 + GATE 435 -> 442
  (`inter2x2_tile` 16 B, `inter2x2_eobs` `36 104 107 16 11 0 0 1 0 0 0 0`,
  `inter2x2_recon_y/u/v`, `frame_obu_v3_inter_g32` 29 B, `tu_inter64_g32`
  167 B); `e4e503d` a4c5 l19 2x2 driver + `structural_inter_64_g32.obu`
  (167 B, sha256 E56C8CFC1ED10A14...) + `verify_decode4.ps1 -Inter2 64`
  (exit 0, 6/6 planes: F0 vs ecs416_recon_*, F1 vs inter2x2_recon_*);
  `791343c` a4c6 refactor (one forced leaf walk) + mutation sweep.
  Decoder-confirmed contexts: root SPLIT ctx 12, leaf NONE ctx 8,
  single_ref 1/1/1 TL then 2/2/2 TR/BL/BR, mode_ctx 0/51/51/85
  (newmv/zeromv/refmv rows 0/3/5), tx-type symbol 1 on
  `inter_ext_tx_cdf[3][TX_32X32] = AOM_CDF2(748)` (emitted at TL/TR where
  eob>0, legally skipped at BL/BR where eob=0). Mutations killed: M1
  mode_ctx, M2 single_ref ctx, M3c chroma txb_skip ctx (7), M4 intra
  tx-type path, M5 dropped is_inter thread, M6 chroma intraUvTxType, M7
  sparse-origin grid; M3a/M3b (luma/chroma dc_sign ctx hardcoded 0) are
  EQUIVALENCE findings for this fixture (luma DC coeff 0 at TL/TR; all
  nonzero-eob chroma TUs have DC 0; the one derived ctx-1 BR U has eob 0)
  - recorded, to be discriminated by an a4d fixture with a nonzero DC
  residual at a nonzero-eob leaf. l7 98/98 cases / 97,521 assertions; l5
  202/202 / 67,041; l6 360/360 / 550,151; l8 37/37 / 6,566; l19 18/18 /
  40,536; ctest 20/20 @ 397.36 s; GATE 920,805 B / 442 lines / diff 0.
- **M1 forced-decision spine CLOSED (a5 close executed 2026-12-17):** exit
  criteria met - keyframe + forced inter frames decode in ffmpeg/libdav1d;
  content 1:1 vs encoder recon per plane; two committed inter fixtures
  (`structural_inter_64.obu`, `structural_inter_64_g32.obu`); suite/GATE
  green. Deferred beyond M1: a4d (16x16/8x8 leaves, more tx types, q0
  lossless), a3c6 TX_64X64 emission-domain, a3c7 residual-MV, searched ME
  (P2), l18 picmgmt, CLI/ABI.
- The M1 forced-decision inter frame is the first artifact of the production
  program: driver integration + origin contract (a3b LANDED), fractional-MV
  oracle / chroma-contract / tx coverage (a3c LANDED), header + multi SPS + 2-frame
  TU assembly (a4a LANDED), inter emission walk + 2-frame decode gate (a4b
  LANDED), 2x2 32x32 neighbor contexts + inter tx-type (a4c LANDED), close
  (a5 done in docs). P2/M2 searched ME started: P2-1..P2-4 LANDED
  (4b15189 G4c/G4d `golden_p2search` generator: 665 rows / 60,034 B of
  verbatim SVT mcomp/av1me search bodies + injected shims; 4d36ac7 mcomp
  subpel helpers in `src/l5_motion/subpel_tree.*`; bbf1b00 both subpel
  trees + l6 `mdSubpelSearch`/`readRefineMeMvs` bound through the real
  pruned tree; bd6bc12 OBMC subpel tree + `search_step_table`; l5 217/217
  cases / 100,800 assertions; pipeline 362/362 / 551,583; ctest 20/20 @
  398.00 s; main GATE untouched 920,805 B / 442 lines). P2-5 57d1dd9
  (`motionEstimationB64`, `performGmDetection`; 13 mutations killed;
  transcription oracle) and P2-6 87ab7cf (rdo fork flip + inter rate fill:
  `expected_rdo.txt` 371,537 -> 579,777 B / 5,111 -> 5,311 lines, +200
  is_i_slice=false rows, all 5,111 pre-existing lines byte-identical; 4
  exempt layout-terminator cells pinned divergent). P2-7 scoped at ~950+ nb
  (ERRATA 3: pred-context family + carriers). P2-7a 44f9823 (inter_ctx
  pred-context family + carriers; G2 ic_ctx 361 cases x 29 + ic_cidx 12) and
  P2-7b 5b0cf6a (inter_cost fast-cost family + pcs predicates; G2 icf_cost
  99, icf_reftype 112, icf_swrate 240, icf_comprate 320) LANDED:
  `expected_rdo.txt` 579,777 -> 605,734 -> 648,468 B / 5,311 -> 5,684 ->
  6,455 lines (+373/+771 rows), prefixes byte-identical; l16_rdo 354/354
  cases / 7,066,098 assertions; 13/13 mutations killed; ctest 20/20 @
  373.21 s at 5b0cf6a; main GATE untouched 920,805 B / 442 lines. P2-8a
  05d4f99 (l17 calcTargetWeightedPred, pickInterintraWedge,
  modelRdForSbWithCurvfit; G2 mrc_curv 18 rows) and P2-8b 35a6133 (l16
  interIntraSearch, wmMotionRefinement, obmcMotionRefinement,
  singleMotionSearch with the OBMC arm, real InjNsDrivers) LANDED:
  expected_rdo 648,468 -> 650,057 B / 6,455 -> 6,473 lines (+18 rows,
  prefix identical); l17 180/180 / 164,619 assertions; l16_rdo 361/361 /
  7,066,251; 8/8 mutations killed; ctest 20/20 @ 374.30 s. P2-9a 826738b
  (l17 model_rd_for_sb + psy/full-dist chain + switchable rate/
  isInterpNeededMd; G2 mrd_sb 18 rows) and P2-9b 7f1d768 (l17
  interpolation_filter_search + interPuPredictionAv1 dispatcher; IFS
  fixture; six-stage routing) LANDED: expected_rdo 650,057 -> 651,517 B /
  6,473 -> 6,491 lines (+18 rows, prefix identical); l17_inter 197/197 /
  165,639 assertions; ctest 20/20 @ 373.74 s at 7f1d768. Flagged
  pre-existing defect: enc_prediction.h:538 kPredGlobalGlobalMv = 24
  should be 23 (GLOBAL_GLOBALMV); P2-9c 4e82b00 fixed it (24 -> 23;
  isGlobalMvBlock exported and pinned by tests/test_p2_9c_global_mv.cpp;
  +1 case; l17_inter 198/198 / 165,666 assertions; ctest 20/20 @ 377.10 s;
  GATE unchanged). P2-10a abda317 (searched inter decision driver + dtrace
  golden, 6 G2 rows; l6 366/366) and P2-10b b84c009 (searched emission +
  artifact A `structural_inter_search64.obu` 201 B + v4 header +
  `-InterSearch 64` 6/6 planes; recon raw 6,144 B) LANDED: expected_rdo
  651,517 -> 652,196 -> 652,194 B / 6,497 lines (prefix identical); l19
  19/19 / 47,123; ctest 20/20 @ 373.15 s at b84c009; GATE unchanged; 12
  committed .obu. Flagged pre-existing lambda defect (computeRdMult/
  av1LambdaAssignMd bit_depth 0/1 vs dcQuantQtx kEbEightBit=8; floor 3;
  existing test pins buggy behaviour); P2-10c 9e16193 fixed it: l6 lambda
  chain uses the reference bit-depth convention 8/10/12 and reference
  SvtAv1FrameUpdateType ordinals (KF 0, LF 1, GF 2, ARF 3, OVERLAY 4,
  INTNL_OVERLAY 5, INTNL_ARF 6); computeRdMult reproduces 28,883 / fixture
  lambda 33,847; filtered lambda/ordinal tests 10/10 / 333 assertions; ctest
  20/20 @ 377.26 s; GATE/expected_rdo/p2search/12 .obu unchanged. P2-11a
  efc5168 (per-leaf searched 2x2 driver + neighbour contexts; G2 dtrace2 4
  rows) and P2-11b 36d760e (searched 2x2 emission + artifact B
  structural_inter_search64_g32.obu 236 B + -InterSearch2 64 gate +
  libaom cross-decode) LANDED: expected_rdo 652,194 -> 652,752 B / 6,501
  lines (prefix identical); l19 20/20 / 53,791; l6 filtered 8/8 / 13,347;
  ctest 20/20 @ 374.82 s at 36d760e; 13 committed .obu. P2-12a a288161
  (compound writers/CDF defaults + v5 inter header + 3-frame TU + masked
  SPS + G2 12 refs/4 cmp rows) and P2-12b 6257c43 (multi-ref/compound
  decision/emission + artifact C 218 B + -InterSearchC 64 gate + l17 64x64
  diffwtd mask overflow fix + heap aggregates) LANDED: expected_rdo 652,752
  -> 657,717 -> 658,222 B / 6,518 lines (prefix identical); l19 21/21 /
  60,310; l7 101/97,587; l8 40/6,924; ctest 20/20 @ 373.08 s at 6257c43;
  GATE/expected_p2search unchanged; 14 committed .obu. Flagged pre-existing
  UNIDIR_COMP_REFS 2 vs reference 4 defect (rate_est.h:226, rdo_shims.h:334;
  ~567 rows re-baseline). P2-12c 440d4ce fixed it (UNIDIR_COMP_REFS 2 -> 4;
  expected_rdo re-baselined 658,222 -> 659,338 B / 6,518 -> 6,550 lines, 567
  changed / 32 appended); P2-12d fe87e45 added decoded masked-compound
  artifact C2 219 B + cmp 17 + -InterSearchM 64 (9/9 planes; expected_rdo
  659,841 B / 6,551 lines); P2-12c mask row c19fbc4 added the compiled-SVT
  DIFFWTD mask_type oracle (G2 Section 18 pi_seg 10 rows; expected_rdo
  660,376 B / 6,561 lines; l17 replay test_p2_12c_mask_golden.cpp). l19
  22/22 / 66,829; ctest 20/20 @ 373.60 s at c19fbc4; GATE 920,805 B / 442
  lines; expected_p2search 60,034 B; 15 committed .obu. Flagged pre-existing
  l18 cdfavg.h UNIDIR_COMP_REFS = 9 defect (fix P2-12e); mask G2 row is
  DIFFWTD-arm only (wedge arm blocked: wedge-mask family not extracted).
  P2-12e 092d933 fixed the l18 cdfavg.h defect: UNIDIR_COMP_REFS 9 -> 4,
  uni_comp_ref_cdf [3][3][3] (144 -> 54 B); RED test_encdec 9==4 / 9==4 /
  144==54 + touchedCount 8084==8129; l18 151/151 / 1,411,203; ctest 20/20 @
  376.90 s; GATE/expected_rdo/p2search/15 .obu unchanged. Audit finding:
  the l17 mask golden case (test_p2_12c_mask_golden.cpp) was omitted from
  the built av1_l17_inter_tests.vcxproj at c19fbc4, so the reported l17
  198/198 / 165,666 is a stale-exe count; derived true 199 / 165,818;
  reconfigure+rebuild+re-run assigned to the P2-13 agent (l6 cmp row 17
  adds ~139 assertions -> 553,119 derived).
  P2-13a 3c74270 LANDED (OBMC motion mode + artifact D; reconfigure
  confirmed l17 199/199 / 165,818 and l6 376/376 / 553,351; l8 41/41 /
  7,123; l19 23/23 / 73,290; expected_rdo 661,202 B / 6,565 lines with
  prefix identical; ctest 20/20 @ 373.26 s; GATE 920,805 B / 442 lines;
  16 committed .obu + 5 recon raws; libaom cross-decode; wiring defects:
  USE_8_TAPS 2 -> 3, single-ref ref_frame[1] -1 preserved, l6->l17 mask
  translation, 16-px reference edge extension, bsf3FrameObuV6). Warped
  (P2-13b) not landed: header/SPS primitives pinned; injection, 3-way
  motion_mode emission, warped prediction, warped artifact pending.
  P2-13b 2fe6b64 landed warped motion (artifact D2 301 B + 4 dtrace4 rows;
  expected_rdo 661,202 -> 662,336 B / 6,565 -> 6,569 lines, prefix
  identical); P2-14a b19692f landed GM + GLOBALMV (artifact E 1,630 B +
  12,288 B raw + 4 dtrace5 rows; expected_rdo 662,336 -> 663,011 B / 6,573
  lines, prefix identical; l5 221/221 / 102,080; l6 380/380 / 554,090; l19
  25/25 / 81,509; ctest 20/20 @ 374.82 s; 9 inter decode gates + libaom
  cross-decode; GM-header byte mutations; 18 committed .obu + 7 raws).
  Deviations: GLOBALMV at TL only, translation GM only in artifact E
  (ROTZOOM/AFFINE shear gate unexercised; P2-14b), MV_8x8 gm_level 4 only.
  P2-14b 47a36bb landed ROTZOOM GM + shear-quad GLOBALMV (gmGetParamsCost
  fixed verbatim: ROTZOOM 31,232 / AFFINE 40,960 / TRANSLATION 8,192;
  artifact E2 1,724 B + 12,288 B raw; 19-byte V6 header scrub[256] fix;
  5 dt6 rows / 12 candidates; expected_rdo 663,011 -> 663,938 B / 6,573 ->
  6,578 lines; l17 201/201 / 165,833; pipeline 382/382 / 554,466; l8 42/42
  / 7,169; l19 26/26 / 83,322; ctest 20/20 @ 375.10 s; ten inter decode
  gates + libaom; byte mutations + M5/M6; 19 .obu + 8 raws). Deviations:
  ROTZOOM only (AFFINE/CORNERS/fast9 not wired); GLOBALMV + ROTZOOM only.
  P2-15a 51e0ab7 landed IFS + artifact F1 (20 files; l8 flags
  enable_interintra_compound/enable_dual_filter + 11-byte switchable V6
  header; l6 enableIfs + SWITCHABLE(4) IFS_MDS0 + interpolation_filter_search
  + y_dequant_qtx rows + current cell mi slot; emission writeMbInterpFilter
  after motion-mode; l19 encodeSearchedInterIfsFrame; artifact F1 234 B +
  recon 12,288 B; -InterSearchF 64 6/6 planes + libaom; 4 dtrace7 rows / 7
  candidates; expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines;
  l6 384/384 / 554,731; l8 43/43 / 7,246; l19 27/27 / 83,614; ctest 20/20 @
  373.93 s; 20 .obu + 9 raws; M1-M8). P2-15b inter-intra NOT landed:
  inter-intra is only signalable for bsize 8x8..32x32, so F2 must be a
  top-left 32x32 leaf (not 64x64); is_interintra_wedge_used(BLOCK_32X32)
  true -> wedge_interintra flag 0 still emitted; blueprint recorded.
  P2-15b e75d75b landed inter-intra on the top-left 32x32 leaf + artifact
  F2 (27 files; l7 3 extracts + writeInterIntraBlock; l6 enableInterintra +
  real unavailable-edge intra predictors DC 128 / V 127 / H 129 / SMOOTH
  127/129/128 via intra::buildIntraPredictors + emission after MV suffix
  before motion-mode; l19 adapter II blend arm; artifact F2 333 B sha256
  18A08D8E...F520896 + recon 12,288 B sha256 E2DAA337...DBE2AA; -InterSearchII
  64 6/6 planes + libaom 0/12,288; dtrace8 4 rows / 10 candidates;
  expected_rdo 664,574 -> 665,380 B / 6,582 -> 6,586 lines; l6 386/386 /
  555,030; l7 103/103 / 97,676; l19 28/28 / 84,027; ctest 20/20 @ 373.69 s;
  21 .obu + 10 raws; M1-M4). P2-16 CLOSED: deliverable
  docs/p2_close_2026-12-17.md (mode/setting matrix, P2 measurements, P3
  handoff); P2-1..P2-16 = 56 commits cd0e086..e75d75b; 21 decode gates.
  P3 full-RD design + additive RD-cost slices in flight.
  P3-1 6bbd2f3 landed full-RD cost surface (new l16_rdo/rd_cost.{h,cpp}: 7
  rd_cost.c functions = 278 nb; fixed W25 TX-domain defects TX_SIZES
  4 -> 5, MAX_TX_CATS 3 -> 4, TXFM_PARTITION_CONTEXTS 15 -> 21,
  txfmPartitionContext formula, txsizeToBsize identity -> reference
  BlockSize map; new oracle golden_p3rd separate from G2, expected_p3rd 59
  rows / 9,981 B; RED C1083 rd_cost.h; P3-1 7/7 / 8,338; l16 370/370 /
  7,074,686; ctest 20/20 @ 380.17 s; 11/11 mutations). P3-2 8ffa80f landed
  per-quadrant source-to-recon distortion (new l6_pipeline/rd_dist.{h,cpp}:
  calc_scr_to_recon_dist_per_quadrant 50 nb; rd_quad 12 rows; expected_p3rd
  71 rows / 10,701 B; RED C1083 rd_dist.h; P3-2 2/2 / 106; l6 388/388 /
  555,136; ctest 20/20 @ 382.98 s; 10/10 mutations). Clean stop at 8ffa80f:
  GATE 920,805/442, golden_rdo 665,380 / 6,586, golden_p2search 60,034/665,
  golden_p3rd 10,701 / 71, 21 .obu + 10 raws all diff 0/clean. Resume:
  P3-2b -> P3-3 -> P3-4 -> P3-5 -> P3-6 -> P3-7 -> P3-8 -> P3-9 -> P3-10
  switch-over + re-baseline.
  P4/P5/P6 design 332032b: docs/p4_p5_p6_design_2026-12-17.md (84,413 B /
  805 lines) - measured remaining-gap inventory + ordered P4-1..P4-12,
  P5-1..P5-8, P6/P7 plan. A5 genuine portable gap 1,637 nb; P3 remainder
  ~7,679 nb; hbd is a port fold (reference non-RTC HIGH_BIT_DEPTH = 1) and
  lands P4-10a/b/c; aomdec/dav1d are not on PATH (only ffmpeg 8.0.1
  libdav1d + libaom-av1); DoD six checkpoints 0/6; P7 = FFmpeg phases 0-6.
  P3-2b e65830b + P3-3 ecbf2b6 landed: coefficient-cost chain
  (txbEstimateCoeffBitsPd0/_coeffBits 108 nb; golden_p3rd Sections 6-9
  184 rows; two latent defects fixed: FcTokenCdfs/coeffFacBits
  TX_SIZES 4 -> L16_TX_SIZES 5 and estimateCoefficientsRate TX_32X32 clamp;
  P3-2b 6/6 / 875, l6 394/394 / 556,011, l16 370/370 / 7,076,629, ctest
  20/20 @ 377.99 s, 16/16 mutations) and coding-loop context generation
  (codingLoopContextGeneration 19 nb + productCodingLoopInitFastLoop 6 nb +
  4 inter_ctx getters + intraModeContext; golden_p3rd Section 10 ctxgen
  24 rows; P3-3 2/2 / 401, l6 396/396 / 556,413, l16 370/370 / 7,076,630,
  ctest 20/20 @ 375.64 s, 21/21 mutations). 1caa85a docs P3-4 state/plan.
  At 1caa85a (Lead-verified): GATE 920,805/442, golden_rdo 665,380/6,586,
  golden_p2search 60,034/665, golden_p3rd 24,183/279 sha b0b16575... (10,701
  prefix vs 8ffa80f identical), 21 .obu + 10 raws clean. P3-4 in flight;
  resume P3-4 -> P3-5 -> P3-6 -> P3-7 -> P3-8 -> P3-9 -> P3-10.
  P3-4 2ef76a3 + P3-5 5d2778d landed: full_loop_core single-DCT path
  (recon*/perform_dct_dct_tx/full_loop_core/full_loop_uv 834 nb; golden_p3rd
  Section 11 30 rows; caught blk_y_has_coeff uint8->uint16 + tx_org init;
  11/11 mutations; l6 406/558,139, l16 370/7,076,636, ctest 20/20 @
  376.34 s) and product_full_mode_decision + signal commit
  (full_mode_decision.{h,cpp} 213 nb + CMake 2; golden_p3rd Section 12 31
  rows; 24/24 mutations; ctest 20/20 @ 388.93 s). At 5d2778d
  (Lead-verified): GATE 920,805/442, golden_rdo 665,380/6,586, p2search
  60,034/665, golden_p3rd 34,388/340 sha 880F37EA... (24,183 prefix vs
  1caa85a identical), 21 .obu + 10 raws clean. Cumulative P3 1,508 nb of
  >= 9,619 nb A4; remainder >= 8,111 nb. P3-6 TX search in flight; resume
  P3-6 -> P3-7 -> P3-8 -> P3-9 -> P3-10.
  P3-6 27fa48a + P3-7a 964107d landed: DCT-only TX search (getEndTxDepth,
  searchDctDctOnly, getStartEndTxDepth all arms, init/updateTxCandBf,
  txTypeSearchDctOnly, performTxPartitioning, fullLoopCore dispatch, shared
  flFullCostCtx; 552 nb; golden_p3rd Section 13 = 68 rows; expected_p3rd
  340->408 rows / 34,388->44,492 B sha C6722D8A...; 10/10 mutations; ctest
  20/20 @ 376.92 s; flagged pre-existing P3-1 n8_w/n8_h >>3 vs reference
  >>2 defect -> fix at P3-10 re-baseline; P3-6b intra TXS + multi-type TXT
  named gate) and real default tx_size_cdf/txfm_partition_cdf (InterFc +
  two inc extracts from cabac_context_model.c:587-592, 666-671; bridge
  copyFamily + static_asserts; derived facility bits; 78 nb; golden_p3rd
  Section 14 = 4 tx_cdf rows; expected_p3rd 408->412 rows / 44,492->44,628
  B sha 2B97AB04...; 6/6 mutations; ctest 20/20 @ 376.93 s). At 964107d
  (Lead-verified): GATE 920,805/442, golden_rdo 665,380/6,586, p2search
  60,034/665, golden_p3rd 44,628/412 (34,388/44,492/44,628 prefix chain
  identical), 21 .obu + 10 raws clean. Cumulative P3 2,138 added non-test
  src lines; remainder >= 7,481 nb. P3-7b/P3-8/P3-9 in flight; resume
  P3-7b -> P3-8 -> P3-9 -> P3-10 switch-over + deliberate re-baseline.
  P3-7b fae3c5d + P3-8a 7fc81f1 landed: default mode-decision-config
  composition + coeff-level derivation (src/l16_rdo/mode_config.{h,cpp} 758
  nb: deriveMdCfgDefault 118x42 -> 61 outputs, deriveIntraCoeffLevel/
  deriveInterCoeffLevel 36 rows; golden_p3rd Section 15 mode_cfg 118 +
  coeff_lvl 36; expected_p3rd 44,628/412 -> 72,782/566 sha 992BEB09...;
  16/16 mutations; ctest 20/20 @ 375.93 s; update_stats parked to P3-7c)
  and CFL kernels + cost/alpha (new src/l6_pipeline/md_cfl.{h,cpp} 385 nb +
  md_core.h 10: cflIdxToAlpha/cflPredictLbd/cflLumaSubsampling420Lbd/
  subtractAverage/computeCflAcComponents/av1CostCalcCfl/mdCflRdPickAlpha;
  golden_p3rd Section 16 = 455 rows; expected_p3rd 72,782/566 -> 91,495 B
  /1,021 rows sha 4656DB8B...; 16 mutations killed; CFL not on P3-10
  inter-grid critical path -> driver P3-8b deferred; pre-existing l6
  encodeB heap OOB fixed; ctest 20/20 @ 375.71 s). At 7fc81f1
  (Lead-verified): GATE 920,805/442, golden_rdo 665,380/6,586, p2search
  60,034/665, golden_p3rd 91,495/1,021 (44,628 and 72,782 prefixes
  identical), 21 .obu + 10 raws clean. Cumulative P3 3,291 added non-test
  src lines; remainder >= 6,328 nb. P3-9 partition search in flight; resume
  P3-9 -> P3-10 switch-over + deliberate re-baseline.
  P3-9a 66765be landed: partition search foundations (new
  src/l6_pipeline/md_partition.{h,cpp} + test_p3_9_partition.cpp, +353 nb;
  updatePartNeighs + testDepth verbatim with PartCallbacks walls;
  golden_p3rd Section 17 = 91 rows: part_ctx 10, part_rate 47, part_depth
  34; expected_p3rd 91,495/1,021 -> 100,566/1,112 sha 001F1E0D...; RED
  LNK2019 x2 + 2 hand-written part_rate pins wrong; GREEN 4/4 / 958, l6
  423/423 / 562,290, ctest 20/20 @ 375.19 s, 26/26 mutations; deviations:
  deterministic partition fixtures, record-only NSQ/sig callbacks, folded
  blk_geom_mds, doMdRecon re-derivation, SliceType ordinal, 8x8 boundary
  unexercised, tie semantics). At 66765be (Lead-verified): GATE 920,805/442,
  golden_rdo 665,380/6,586, p2search 60,034/665, golden_p3rd 100,566/1,112
  (91,495 prefix vs 7fc81f1 identical), 21 .obu + 10 raws clean. Cumulative
  P3 3,644 added non-test src lines; remainder >= 5,975 nb. P3-9b scope:
  full-MD test_split_partition + pick_partition + tree recursion + real
  NSQ/neighbour wiring (PD0/LPD1 -> P4). P3-10 switch-over in flight; resume
  P3-10 -> P3-9b -> P4.
  P3-10 8a5fcc3 landed 2026-12-18: full-RD inter switch-over + n8 >>2 fix +
  deliberate re-baseline (inter_decision runStage0: MDS0 fast pass then
  MDS1..MDS3 + productFullModeDecision; configureFullRd; bindRealFullLoopLeaves;
  av1LambdaAssignMd lambda 33,847; TXS on/TX_MODE_SELECT; buildTxOrg bring-up
  fix; n8 >>2 in rd_cost.cpp + main_p3rd.c; +854 nb; cumulative P3 4,498).
  Re-baseline: expected_p3rd 100,566 -> 100,578 B (21 changed rows, 0
  appended, sha 93F41E0E...); expected_rdo 665,380 -> 672,981 B / 6,586 ->
  6,615 lines (first 6,585 rows byte-identical; 1 changed = dtrace8 row3;
  +29 dtrace9 rows Section 19, sha 53897685...); F2 changed 333 -> 323 B sha
  5d47245b... + raw 12,288 B sha 4b27786b...; 20 other artifacts unchanged;
  21/21 decode gates exit 0 content 1:1 under ffmpeg 8.0.1 + libaom F2
  0/12,288; GATE 920,805/442, p2search 60,034/665 unchanged; RED quoted;
  GREEN l6 423/423 / 564,447, l19 28/28 / 84,029, l16 P3-1 8/8 / 8,432,
  ctest 20/20 @ 376.43 s; M1-M7 mutations. Handoff: emitter fixed skip=0/
  DCT_DCT/TX_64X64-32x32 syntax (carried full-RD state not emitted -> P4-3);
  TXT/stats/lossless folds; IFS MDS0-only; C/C2 pinned via l19+cmp. P3-9b
  in flight; resume P3-9b -> P3 close -> P4.
  P3-9b 016b5d7 landed 2026-12-18: recursive partition tree (pick_partition
  / test_split_partition) + Section 18 part_tree x42 over deterministic
  3-level tree; +304 nb; expected_p3rd 100,578/1,112 -> 118,071 B/1,154 rows
  (first 1,112 byte-identical) sha E8D2572B...; RED REQUIRE(rows.size()==39)
  0==39 at :303/:434 then 42 rows; GREEN P3-9b 2/2 / 2,797, l6 425/425 /
  567,246, l16 374/374 / 7,084,320, ctest 20/20 @ 376.53 s; 20/20
  mutations + 3 equivalent survivors; GATE 920,805/442, golden_rdo
  672,981/6,615, p2search 60,034/665, 21 .obu + 10 raws unchanged.
  Cumulative P3 4,802 non-blank added non-test src lines; remainder >=
  4,817 nb. P3 partition-search arm closed; P4-1 header parameterization +
  P4-8 C ABI/CLI in flight; resume P4-1 -> P4-8 -> P4-11/P4-2 -> P4-3 ->
  P4-4.. -> P5 -> P6 -> P7.
  P4 STARTED 2026-12-18; first end-to-end encode path landed. P4-1 56afbc2
  header parameterization (StreamConfig/FrameConfig -> HdrSeqHeader/HdrPcs,
  header_symbols/stream_writer, zero-invention oracle 21/21 SPS + 21/21
  streams byte-identical, golden_p4hdr 12 cells / 1,155 B; +490 nb; l8
  49/49, l7 105/105, ctest 20/20 @ 377.67 s). P4-8 58afb59 Av1GpuEnc C ABI
  (src/l20_api) + av1_gpu_cli (tools/cli: y4m -> .obu/.ivf, --qp/--recon/
  --bench/--version) over the 64x64 keyframe walk (+1,042 nb; cli 8/1,916;
  ctest 21/21 @ 379.94 s); CLI 64x64 4:2:0 q100 == structural_keyframe_
  color32.obu 165 B, mono == structural_keyframe_d64.obu 440 B, --recon ==
  CS4 F0 raw, .ivf 209 B = 32+12+TU; ffmpeg libdav1d + libaom-av1 exit 0,
  decoded == recon; Lead independent CLI smoke: 327 B obu / 371 B ivf /
  6,144 B recon, 0 differing. P4-11 4ccbca6 verify_stream.ps1 +
  conformance_matrix.ps1 + docs/conformance_matrix_2026-12-18.md; matrix
  PASS 30 FAIL 0 SKIP 0 (A 21, B 6, C 3); ctest 21/21 @ 379.86 s. All five
  goldens diff 0; 37 .obu + 25 raws clean. Cumulative P4 1,532 nb. Still
  64x64-only single-frame keyframe path; next P4-2 -> P4-3 generic SB walk
  + emitters -> P4-3b full-RD carried-state emission -> P4-4.. -> P5 ->
  P6 -> P7.
  P4-2 b13fa88 + P4-3 4d79008 landed 2026-12-18. P4-2: level derivation
  (doesLevelMatch + setBitstreamLevelTier; HdrLevelScs/HdrBitstreamLevel;
  StreamConfig frameRate+level -> level_*/seq_tier; --level/--sps-max;
  +302 nb; golden_p4lvl 52 rows / 2,462 B; golden_p4hdr 13 rows / 1,261 B;
  structural_keyframe_sps720p.obu 169 B level 4.0; RED C2039 x3; M1/M2
  mutations; ctest 21/21 @ 386.87 s; matrix 32). P4-3: generic keyframe
  SB-grid walk all-NONE 64x64 leaves (encodeFrameKeyframeGridQ; DC_PRED;
  skip=0 real residual; TX_64X64/TX_32X32; edge prediction counts +
  visible-only residual; mono; trailing plane_mi_cols/rows clamp; CLI/ABI
  geometry surface; +412 nb); 5 new artifacts + raws (128x64 2,153 B,
  128x128 4,269 B, 192x128 6,443 B, 176x168 9,594 B, 128x64_mono 785 B);
  total 27 .obu + 15 raws; RED compile C2664/C2665 + 176x144 libaom
  'Corrupt frame detected' (has_rows/has_cols=0 bottom SB row; 2-symbol
  partition_gather_vert_alike alias decodes symbol 0 as PARTITION_HORZ ->
  all-NONE requires has_rows && has_cols; >=32-px partial edges ok 176x168;
  <32-px refused); M1c clamp mutation killed; GREEN l6 428/428 / 634,023,
  cli 10/10 / 35,195, ctest 21/21 @ 385.02 s; matrix PASS 37 (A21 B13 C3);
  all five goldens diff 0; cumulative P4 2,246 nb. Not landed: 176x144 /
  1280x720 full frames, P4-3b full-RD carried-state emission, P4-6
  multi-frame. P4-3 tail + P4-3b in flight; resume P4-3 tail -> P4-3b ->
  P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3 tail fbd3866 landed 2026-12-18: recursive forced keyframe partition
  tree + 176x144 / 1280x720 artifacts + full-frame partition context + decode
  gates (+587 added/-256 superseded nb; cumulative P4 non-test src 2,833 nb).
  64x64 NONE iff has_rows&&has_cols else SPLIT, 32x32 SPLIT, 16x16 NONE full
  CDF; updatePartitionContextFull fixes &15 ring bug; DcSignLevelCoeffNaT<64>
  /<1024>; keyframeGridGeometryValid (32x32/48x48/64x80/80x64/64x96/176x144/
  1280x720, multiples of 8, max 4096); recursive read-back oracle 7/4,590.
  New artifacts: 176x144 7,315 B + recon 38,016 B; 1280x720 241,216 B +
  recon 1,382,400 B; 29 .obu + 17 raws; both decode libdav1d + libaom-av1
  diff 0; CLI byte-for-byte; matrix PASS 39 (A21 B15 C3). RED compile C2039,
  alias 0->HORZ, pAbove[64] SIGSEGV, &15 clamp diff 3439/22560 + libaom 0 B,
  1280x720 diff 29798/901152; M1-M4 killed. GREEN l6 432/432 / 571,836, cli
  10/10 / 281,462, l19 28/28 / 84,029, ctest 21/21 @ 377.44 s; six goldens
  diff 0; 27 old .obu + 15 old raws unchanged. P4-3b (full-RD carried-state
  emission) in flight; P4-4/P4-6 not reached. Resume P4-3b -> P4-4/P4-6 ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3b slice 1 c1d6ca4 + slice 2 03c417d landed 2026-12-18 (2026-12-18): l7
  tx-size/txfm-partition writers (maxBlockWide/High, txfmPartitionUpdate/
  Context, writeTxSizeVartx, setTxfmCtxs, getTxSizeContext,
  writeSelectedTxSize, codeTxSizeInter; entropy_coding.c:4427-4762; 2 cases
  / 10,010 assertions; +293 nb; l7 110/110 / 108,250; RED C2039 'TxfmCtx' +
  C3861 'writeTxSizeVartx') + full-RD carried-state emission for artifact B
  (TX_MODE_SELECT header, InterCarriedState carrier, carried skip/txDepth/
  txType/EOB/coeffs, recon rebuilt from emitted syntax + carried dq;
  +317 nb; RED REQUIRE(209 == 236), libdav1d 'Invalid data found', libaom
  'Corrupt frame detected', decoded F1 vs full-RD cb.recon 1,259/6,144
  apart, rebuilt -> 0/6,144). RE-BASELINE: B structural_inter_search64_g32
  .obu 236 B sha EFB41736... -> 209 B sha 54E66FE7...A9ACB26; recon raw
  E5505760... -> 30ABD04D...561DD7; matrix doc B row 236 -> 209; 28 other
  .obu + 16 other raws + 9 keyframes + forced structural_inter_64* + six
  goldens unchanged; dtrace2..9 do not move. GREEN l19 28/28 / 83,975, l8
  51/51 / 7,774, l6 432/432 / 571,836, l7 110/110 / 108,250, cli 10/10 /
  281,462, ctest 21/21 @ 376.93 s; -InterSearch2 64 CONTENT 1:1; matrix
  PASS 39 FAIL 0 SKIP 0. Lead-verified at 03c417d: six goldens diff 0; 29
  .obu + 17 raws clean; B 209 B sha 54E66FE7...; raw 30ABD04D...; ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder 4/4; -InterSearch2 64 exit 0;
  matrix re-run PASS 39. Cumulative P4 non-test src added 2,833 + 293 +
  317 = 3,443 nb. FINDING (recorded, NOT fixed): full-RD cb.recon (dtrace9
  recon pins) != decoder recon on fractional-MV right-column leaves (B
  leaf1 Y 512/1024 + U 192/1024, leaf3 Y 555/1024, all +/-1; leaf1 skip=1
  -> full-RD MD prediction path disagrees with decoder/l19 predictor for a
  32x32 block at x=32 with half-pel MV (0,-36); same MV at x=0 matches).
  Latent since P3-10; own slice (moves recon/costs/decisions + dtrace9/
  dtrace2..8 + artifacts). Committed B raw is decode-side recon; carried
  skip/txDepth/txType/eob/quant are full-RD winner's. HANDOFF: D/D2/E/E2/
  F1/F2 (2x2 V6: heap InterCarriedState[4] -> decideInterGrid2x2,
  txModeSelect=1, assembleTwoFrameTUv6(..., hp); each own re-baseline +
  decode gate); C/C2 (3-frame V5: carrier into compound decision +
  txModeSelect + carried chains); A blocked on TX_64X64 emission-domain fix
  (a3c6 quant 32x32 scan mis-indexed from 64-stride buffer). Not exercised:
  txDepth2 (16 TUs), rect TX, lossless gate. NEXT: D/D2 (in flight) ->
  E/E2/F1/F2 -> C/C2 -> A -> MD-predictor fix -> P4-4/P4-6 ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3b slice 3 68a919d landed 2026-12-18: carried-state emission for the
  remaining 2x2 grid artifacts D, D2, E, E2, F1, F2 with named re-baseline
  (no new emission code: per-driver heap InterCarriedState[4] ->
  decideInterGrid2x2, hp.txModeSelect=1, existing assembleTwoFrameTUv6; +35
  non-test src nb; cumulative P4 3,478 nb). All six fresh streams decoded
  12,288 B on libdav1d and libaom (identical), 0 differing vs rebuilt raw;
  verify_decode4 -InterSearchO/W/G/G2/F/II 64 all exit 0 CONTENT 1:1; matrix
  re-run PASS 39 FAIL 0 SKIP 0 (A-16..A-21 sizes updated); GATE 920,805 B
  diff 0; six goldens diff 0; 23 other .obu + 11 other raws unchanged;
  dtrace2..9 unchanged. RE-BASELINE: obmc 272 B 16CAA0FA... -> 225 B
  477738F3...; warped 301 B 118EB42B... -> 261 B DE381FFA...; gm 1,630 B
  840E1244... -> 962 B 05F29FE3...; gm_rot 1,724 B EC6C177E... -> 1,165 B
  93282BCB...; ifs 234 B 86FAF15F... -> 209 B 4221EFCC...; interintra 323 B
  5D47245B... -> 307 B DCE37900...; recon raws (same lengths): obmc
  AC5561A2...; warped FCCACEE3...; gm 6B672D56...; gm_rot 6CD67F52...; ifs
  C561C2ED...; interintra 8AC78D68...; matrix doc rows A-16..A-21 sizes
  272->225, 301->261, 1630->962, 1724->1165, 234->209, 323->307. RED: E
  962==1630, E2 1165==1724, F1 209==234, F2 307==323; D/D2 same-size pin
  (225 vs 272, 261 vs 301); mutation M1 (D txModeSelect forced 0): D test
  fails CHECK( 0 == 2 ) at test_p2_13_obmc_artifact.cpp:116 (1 failed/6,414),
  mutated stream decodes but F1 differs 2,422/6,144 -> reverted. GREEN: l19
  28/28 / 82,620; full ctest 21/21 @ 379.31 s. Lead-verified at 68a919d: six
  goldens diff 0; 29 .obu + 17 raws clean; new D/D2/E/E2/F1/F2 sizes/shas;
  -InterSearchO/W/G/G2/F/II 64 exit 0 CONTENT 1:1; matrix re-run PASS 39;
  ctest -R cli|l7_entropy|l8_bitstream|l19_encoder 4/4. NEXT: A + C/C2
  single-leaf carried slice (in flight; A and C frame 1 share the single
  64x64 leaf NEWMV (4,-32); C/C2 frame 2 single 64x64 compound leaf;
  TX_64X64 carried quant is in the compact 32x32 token domain: fwdTxfm2d64x64N2
  + handleTransform64x64N2N4 repack, scan32x32, dq 32x32 raster -> expand
  dq 32x32 to 64-stride + invTxfm2dAdd64x64; emit quant via scan32x32 +
  writeBlockCoeffs(TX_64X64)) -> MD-predictor fix slice -> P4-4/P4-6 ->
  P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.
  P4-3b slice 4 63f6f4f (2026-12-18): carried-state emission for the
  single-leaf artifacts A, C, C2 + G2 cmp 16/17 re-baseline. All TEN searched
  artifacts (A, B, C, C2, D, D2, E, E2, F1, F2) are now carried-state
  TX_MODE_SELECT streams. KEY CORRECTION to the P3-10 handoff note: the
  full-loop TX_64X64 quant is ALREADY in the compacted 32x32 token domain
  (estimateTransformN2 -> handleTransform64x64N2N4 repacks rows 1..31 into
  the first 32x32 indices; defaultScan32x32 reads the 1024 token positions;
  quant/dq are 32x32 rasters), so NO emission-domain fix was needed: expand
  the carried 32x32 dq into a 64-stride buffer for invTxfm2dAdd64x64 and
  emit the carried 32x32 quant with scan32x32 / writeBlockCoeffs(TX_64X64).
  LANDED: decideInterCompoundBlock64 optional trailing InterCarriedState*
  carried (forwarded to decideInterBlock64); A/C frame 1 heap
  InterCarriedState(1) -> decideInterBlock64; C/C2 gridCarried(2) (frame 1
  single-ref, frame 2 compound); fillMultiRefPlan copies decided blk's
  carried quant/dq pointers, eob y/u/v, skip, txDepth into
  InterSearchedMultiRefPlan (C/C2 emit through multi-ref plan whose ClBlk
  is rebuilt from the plan); A assembles with assembleTwoFrameTUv4(...,
  64, 1); C/C2 set h1/h2.txModeSelect = 1; writeSearchedInterLeafSymbols /
  writeSearchedInterMultiRefLeafSymbols take trailing int skip = 0
  (pre-P4-3b direct walks keep 0); pipeline.cpp single-leaf branch
  (lumaB==64): carried state switches from fixed recomputation to symbol
  block with carrySkip, writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0,
  carrySkip, 16, 16) (one txfm_partition symbol 0 for d0/skip=0;
  context-only for skip=1), carried chains unless skip=1, luma TX_64X64
  from coeff_tmp_y/eob.y[0], chroma U then V TX_32X32, recon = wall
  prediction + expanded carried dq inv64/inv32 only where eob > 0; carried
  skip leaf recon = prediction; non-carried path untouched. Tests: A test
  carries decision, dumps P4B_DUMP_A / P4B_DUMP_A_RAW, assembles with
  txModeSelect=1; C test direct-walk frame-1 decision carries full-RD state;
  C/C2 tests gain P2_DUMP_C/C_RAW and P2_DUMP_C2/C2_RAW. CARRIED STATE: A
  and C frame 1 are the same single 64x64 leaf (NEWMV mv(4,-32), pred
  (0,0), drl 0, LAST; shared inter_search64_recon.raw): skip=0, txDepth=0,
  eob y/u/v 466/56/1, cntNz 466. C frame 2: skip=1, txDepth=0, eob 0/0/0
  (50/50 average prediction exact). C2 frame 2: skip=1, txDepth=0, eob
  0/0/0 (DIFFWTD_38 masked-blend prediction exact). C/C2 frame 2 chosen
  decisions unchanged: C candidate 2 (NEAREST_NEARESTMV LAST+BWDREF AVERAGE,
  full cost 440,606); C2 candidate 3 (same mode, comp_group_idx 1,
  COMPOUND_DIFFWTD, mask_type 0, full cost 545,849, fast cost 379,919
  unchanged). FINDING (confirmed, not fixed): old fixed-chain raw was NOT
  the full-RD winner's recon; A/C frame 1 new raw (decode-side recon)
  differs from old raw in 1,999/6,144 bytes; fresh stream decodes 12,288 B
  on libdav1d and libaom (identical), decoded F1 == new raw 0/6,144; C/C2
  F1 decoded == A F1 0 diffs; x=0 prediction parity holds; slice-2
  right-column +/-1 MD-predictor finding stands separately (task-69). G2
  RE-BASELINE (C2 frame-2 source = DIFFWTD_38 blend of carried F1 recon;
  C frame-2 source = average of carried F1 recon): main_rdo.c hybrid
  fixture constants cmp 16/17: C lumaFastDist 3711680/3720592/348496/
  318656/530288/3024288 -> 3679088/3708368/344528/310144/511664/2982720;
  C2 1834576/6279360/348496/654976/249680/1532800 -> 1823280/6243184/
  344528/655696/258288/1559856 and ME candidate mv 0x00040000 (0,4) ->
  0x00040008 (8,4) for candidates 4..6 (NEW_NEARESTMV/NEWMV);
  golden_rdo regenerated expected_rdo.txt: 6,615 lines, 672,981 -> 672,983
  B, sha 53897685...3FDF0F -> CC0AE101...FB57E6; exactly 2 rows changed:
  line 6518 (cmp 16: 6 lumaFastDist + 6 fastCost tokens) and line 6551
  (cmp 17: 6 lumaFastDist + 3 mv + 6 fastCost + 3 fastLumaRate tokens;
  cand 3 fast cost 379,919 and chosen cost 545,849 unchanged); golden_rdo
  reproduces committed file byte-identically; all other goldens diff 0
  (GATE 920,805/442; p2search 60,034/665; p3rd 118,071/1,154; p4hdr
  1,261/13; p4lvl 2,462/52); dtrace2..9 unchanged; 26 other .obu + 14 other
  raws unchanged. RED: fresh TUs vs old goldens A REQUIRE( tuSize ==
  artifact.size() ) values REQUIRE( 194 == 201 ); C REQUIRE( 211 == 218 );
  C2 REQUIRE( 212 == 219 ); first rebaseline run: C test 12 failed
  assertions (6 lumaFastDist + 6 fastCost), C2 test 18 failed (6
  lumaFastDist + 3 mv [262144 vs 262152] + 6 fastCost + 3 fastLumaRate
  [8193->10149, 9785->11741, 4513->6469]); root cause frame-2 source
  built from carried F1 recon while cmp 16/17 hybrid constants frozen on
  old recon; all three fresh streams decoded immediately: A/C F1 12,288 B,
  C/C2 18,432 B, libdav1d == libaom, 0 differing vs rebuilt raw. MUTATION M1
  (A driver): assembleTwoFrameTUv4(..., 64, 0) keeps 194 B TU length; A
  test fails CHECK( (unsigned)tu[i] == (unsigned)artifact[i] ) at
  test_forced_inter_driver.cpp:268 with values CHECK( 0 == 2 ) and
  direct-walk re-assembly CHECK at :395 with values CHECK( 2 == 0 ) (2
  failed / 6,574 assertions); mutated stream decodes (libdav1d exit 0,
  12,288 B) with F1 differing 4,446/6,144 vs committed raw -> reverted.
  RE-BASELINE LEDGER: A obu 201 B E734EBFB...5AC62A5F -> 194 B
  32FA4A99F3BF477E9118F213A34364CA07C57CE83D3CCB809552268BAA15D7E8;
  C 218 B 5EA64EAC...6C82E413 -> 211 B 9C2EE299087A116FFE7144F3A67F825801D06A4C03D8D41A301FE6A93BE7859E;
  C2 219 B 7B137ACD...EB810509 -> 212 B 9A80DB6A80FCBD1611DC67359AD24BF0858AD8399489338C11A7F5926FEC39C2;
  inter_search64_recon.raw 6,144 B B3291E2A...644BBABF ->
  B310184900D2B37039D833E99727F369B04F299D9484245606A27B31B8A3D70E;
  inter_search64_compound_recon.raw F1B7E76B...F64E1D54 ->
  B63A201D23C38A44590C7E0EFF2BC24252BDF98FC38026FE1EE8C96A6D225766;
  inter_search64_masked_recon.raw 1F0D56A4...4A3276A0 ->
  A663B7F4AB74DBB623257209D8AEB718392D8C58322C88916F07811DB1345AC8;
  matrix doc rows A-12 201->194, A-14 218->211, A-15 219->212. GREEN: l19
  28/28 / 82,592 (was 82,620: -28 = A -14 [both TU loops 201->194], C -7,
  C2 -7); l6/l7/l8/cli unchanged; full ctest 21/21 @ 382.52 s;
  verify_decode4 -InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64
  all exit 0 CONTENT 1:1; libaom null decode exit 0 every matrix row; GATE
  920,805 B == out.txt 0 diff; golden_rdo == expected_rdo sha equal.
  Lead-verified at 63f6f4f: six goldens diff 0; 29 .obu + 17 raws clean;
  A 194 B 32FA4A99..., C 211 B 9C2EE299..., C2 212 B 9A80DB6A...;
  raws B3101849.../B63A201D.../A663B7F4...;
  -InterSearch/-InterSearchC/-InterSearchM/-InterSearch2 64 exit 0
  CONTENT 1:1; matrix re-run PASS 39 FAIL 0 SKIP 0; ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder 4/4. NB: non-test src +187 added
  (pipeline.cpp +131, forced_inter_driver.cpp +27, inter_emission.h +18,
  inter_emission.cpp +6, inter_decision.h +3, inter_decision.cpp +2); tests
  +67; main_rdo.c 15 changed lines (net 0); cumulative P4 non-test src
  added 3,478 + 187 = 3,665 nb. HANDOFF: P4-3b remaining = MD-predictor
  parity slice (task-69: full-RD cb.recon vs decoder recon on
  fractional-MV right-column leaves; moves dtrace9/dtrace2..8 + likely
  decisions/costs/artifacts), txDepth-2 chains, rect TX, lossless gate;
  then P4-4/P4-6/P4-5/P4-9/P4-10/P4-12 -> P5 -> P6 -> P7.

P4-3c 6f7fde0 (2026-12-18): full-RD recon parity with decode-side recon
  (task-69). The P3/P4 parity gap from 63f6f4f is CLOSED for all ten
  searched artifacts: all 29 dtrace9 recon digests (Y/U/V) now independently
  equal the committed decode-side raw region hashes. ROOT CAUSE: the
  prediction path was ALREADY decoder-conformant (MDS3 prediction ==
  emitted/committed prediction 0/1024 for B leaf1/leaf3; mdpred == committed
  raw for the skip leaf); the bug was what cb.recon carried after the full
  loop - three defects in src/l6_pipeline/md_core.cpp. (1) updateTxCandBf
  (reference product_coding_loop.c:5148-5220) never copies recon from the
  depth-1/2 scratch; the port reads cb.recon as decode-side recon (dtrace9 +
  carried InterCarriedState), so txDepth1/2 winners kept the depth-0 trial
  recon: B leaf3 (BR NEWMV (-26,-32), txDepth1, non-skip) depth-0 residual
  in all four 16x16 quadrants vs decode raw top two only, Y 555/1024 apart.
  (2) full_cost skip/skip_mode adoption (rd_cost.c:1349-1470) zeroes
  coeff/eob state but leaves recon at the non-skip reconstruction, while the
  decoder recon of that syntax is the prediction: B leaf1 (TR NEARESTMV
  (0,-36), skip=1) depth-1 trial had 3 coeffs in TU3 (eob_y[0]=0, cnt=3,
  y_has_coeff=8), full_cost adopted skip; Y 512/1024, U 192/1024 apart.
  (3) TX_64X64 full-loop inverse did not expand the compacted 32x32 dq: the
  landed invTxfm2dAdd64x64 is the 4096 full-raster form (FS5d gap); the
  reference facade inv_transforms.c:2615-2628 compacts; invTransformRecon
  Wrapper passed the compacted dq straight in (same compact token domain as
  P4-3b slice 4, now on the inverse side), so the single 64x64 leaf (A and
  the shared A/C/C2 frame-1) reconstructed Y wrong while U/V TX_32X32
  matched; ENC_MR spatialSseLevel=SSSE_MDS1 reads recon for spatial-SSE
  distortion, so A fullDist/fullCost were wrong too. FIX (md_core.cpp +49/-1
  nb): invTransformReconWrapper:3919 (8-bit TX_64X64 expand compact 32x32 dq
  into a zeroed 64x64 raster before invTxfmAddStagingHb); updateTxCandBf:4597
  (copy chosen depth luma recon into cand_bf->recon; named deviation vs
  reference); fullLoopCore:5448 (after flWriteBackCostCand, reset inter
  recon Y/U/V to pred when block_has_coeff==0; chroma only when
  mds_do_chroma). RED: B oracle (test_forced_inter_driver.cpp, +12 checks;
  each leaf gridCarried[li].reconY/U/V == direct-walk decode-side raw):
  6,626 asserts / 3 failed (leaf1 lumaDiff 512, uDiff 192; leaf3 lumaDiff
  555; x0 leaves 0), GREEN 0/0. A oracle (+3 checks, 64x64 TX_64X64 leaf):
  RED before expansion chosenCost CHECK(96060958 == 90703390) + lumaDiff
  1,610; GREEN 0; A pinned chosenCost refreshed to 90,703,390. MUTATIONS
  killed: M1 drop depth recon copy -> B lumaDiff CHECK(555==0) li3; M2 drop
  skip reset -> B lumaDiff CHECK(192==0), uDiff CHECK(192==0) li1; M3 drop
  64x64 expansion -> A lumaDiff CHECK(1610==0), chosenCost CHECK(96060958 ==
  90703390). RE-BASELINE: dtrace9 Section 19 21 rows changed, net 0 lines
  (row0 A + 20 recon-hash rows: B leaf1 Y 1e385727...->32ac8378..., U
  009f2ae6...->375ab3d8...; B leaf3 Y 3ea422a9...->14055692...; D 6-8; D2
  9/10/12; E 13-16 (leaf2 also U); E2 17-20; F1 22/24 (leaf1 also U,V); F2
  26/28); row0 A: Y 33a7bc95...->0e64a5af..., fullDist 722,080->680,224,
  fullCost 96,060,958->90,703,390, candidate fullCosts 396,358,941->
  366,837,406 and 96,060,958->90,703,390 (chosen/rate unchanged);
  expected_rdo.txt 6,615 lines / 672,983 B, sha CC0AE101...FB57E6 ->
  a1d5f09b6b8d8f2a6481c938bab2bf76bbf76df27e859edd08df0d19acd94885 (21
  changed lines; golden_rdo reproduces committed file byte-identically).
  ALL 29 .obu + 17 raws BYTE-IDENTICAL to 63f6f4f (9 keyframes + forced
  structural_inter_64* untouched; C/C2 F2 sources unchanged; cmp 16/17
  unchanged); dtrace2..8 unchanged; golden_primitives 920,805/442 sha
  8F022E82... diff 0; p2search 60,034/665; p3rd 118,071/1,154; p4hdr
  1,261/13; p4lvl 2,462/52. GREEN: l19 28/28 / 82,607 (+15 oracle asserts,
  was 82,592); l6 pipeline 432/432 / 571,836 (counts unchanged); full
  ctest 21/21 @ 378.57 s (Lead full run 21/21 @ 383.69 s under concurrent
  P4-6 build); verify_decode4 -InterSearch/-InterSearchC/
  -InterSearchM/-InterSearch2/-InterSearchO/-InterSearchW/-InterSearchG/
  -InterSearchG2/-InterSearchF/-InterSearchII 64 all 10 exit 0 CONTENT
  1:1; matrix PASS 39 FAIL 0 SKIP 0 (matrix doc byte-identical). Lead-
  verified at 6f7fde0: six goldens diff 0 (rdo new sha a1d5f09b...); 29
  .obu + 17 raws clean; ten decode gates exit 0 CONTENT 1:1; matrix re-run
  PASS 39. NB: non-test src +49 (md_core.cpp); tests +67 (one file);
  generator main_rdo.c 21 changed lines net 0; expected_rdo 21 changed
  lines; cumulative P4 non-test src added 3,665 + 49 = 3,714 nb.
  DEVIATIONS: 64x64 expansion in the l6 8-bit wrapper only (HBD TX_64X64
  unchanged, 10-bit unwired; rect 64-dim facades already compacting); port
  cb.recon for skip-adopted blocks is decode-side pred (differs
  intentionally from the reference's internal non-skip recon it never reads
  as decoded output); spatial-SSE cost move confined to the TX_64X64 leaf,
  no decision/rate/artifact byte moved. Pre-existing ungated observation:
  standalone golden_mdcore stdout (binary from 2026-11-15, deterministic)
  differs from expected_mdcore.txt in 20 "una" pool-index rows
  (39543540 vs 441492212); the replay test only checks prc/nic0/mbd/essc
  and passes; left for the generator owner. HANDOFF: next = P4-6 F0 4-frame
  all-intra session loop + slot table + RPS header + multi-frame stream/CLI
  (in flight; task-72) -> F1 low-delay P -> P4-4 multi-tile -> P4-7 RA ->
  P4-9 lossless -> P4-10 hbd -> P4-12 RC -> P5 -> P6 -> P7.
    P4-4 5649b5a (2026-12-18): uniform multi-tile keyframes + tile config
  validation + tile_info/tile-group OBU walk (task-76; on 00f0455 docs-p4b,
  anchored on 4c8d63b code). 24 files +2,185/-65. NEW artifacts:
  structural_keyframe_128x128_tiles2.obu 4,278 B sha
  50b51a9f06b71d052d4e66e2392feaa9e9a7da7c2db3ec8aff3f847d84b3a2ce (128x128
  4:2:0 q100, 2x1 tiles = two 64x128 tiles; cols_log2=1/rows_log2=0; tile id
  1; 2-byte minus1; one 2-byte LE prefix) + keyframe_128x128_tiles2_recon.raw
  24,576 B sha 292a46efcb6edcafd32e10064c5a6b5a3bc52dd42d2fe45302deffdc3b8b8c8f;
  structural_keyframe_256x128_tiles4.obu 8,643 B sha
  fde30fbbf20f10e40482c4093db2db764699f9a55f3343ee289d6c4546c7a7ef (256x128
  4:2:0 q100, 2x2 tiles = four 128x64 tiles; cols_log2=1/rows_log2=1; tile id
  3; 2-byte minus1; three 2-byte LE prefixes) +
  keyframe_256x128_tiles4_recon.raw 49,152 B sha
  85b9a83ac869d5ea744adce6ab577d117169d77c124d788bb76d40bd89f17058; totals
  33 .obu + 21 raws; git diff 4c8d63b 5649b5a -- goldens = ONLY the 4 new
  binaries (all 31 prior .obu + 19 prior raws byte-identical);
  expected_primitives.txt untouched. BUILD: StreamConfig.tileColsLog2/
  tileRowsLog2 + FrameConfig same pair as per-frame override (-1 = cfg) +
  Av1GpuCfg tail tile_cols_log2/tile_rows_log2 (additive, ABI 0.4.0) +
  CLI --tiles CxR (power-of-two; 1x1 == single-tile path; 0/0 unchanged).
  validateTileConfig port of get_tile_limits (:2450-2467) + set_tile_info
  clamps + uniform count: 4096-px tile width, 2304-SB tile area/min-tiles,
  64x64 grid, 128 tiles; requested pair must equal effective; non-pow2
  uniform layouts refused. l7 C3 tiles driven with effective log2 + per-tile
  sizes; write_tile_info bits: uniform flag, cols/rows unary, tile id (cnt-1
  over cols+rows bits), 2-bit tile_size_bytes_minus_1 from max NON-LAST tile
  size. OBU reference packetizer OBU_FRAME single tile group
  (svt_aom_write_frame_header_av1 :3843-3918): frame header + [1-byte tile
  group header 0x00 when >1 tile, flag 0] + raster tiles, non-last size-1 LE
  prefixes in (minus1+1) bytes, last raw; no separate OBU_TILE_GROUP; the
  1-tile assembleFrameObu/Tu cases refuse effective tile count != 1. l6
  keyframeUniformTiles + encodeFrameKeyframeTilesQ: full-SB tile surface W/H
  multiples 64 <= 4096; per-tile writer, fresh default EcFrameContext,
  tile-local pAbove/pLeft + NA resets, tile-relative prediction availability
  (hasTop/hasLeft vs tile origin). Session/CLI encodeKeyframeTilesGrid +
  assembleLegacyTiles: multi-tile is single-frame still-picture only
  (gop_size==1, W/H multiples 64); F0/F1 with tiles refused at create;
  --tiles with multi-frame y4m/--gop exits 4. New golden_p4tile
  expected_p4tile.txt 8 rows / 9,934 B sha
  387accfbe01fd2d1a1b98735465e17eae3915bf3938dbfaacfa993dbbbf7a331 (1-byte vs
  2-byte prefix arms, 255/256 boundary, last-tile exclusion, 1x2/2x1/2x2,
  192x128 odd-SB). RED: compile C2039/C3861 (validateTileConfig/
  assembleFrameTilesTu; keyframeUniformTiles) + l8 golden-missing runtime
  RED. MUTATIONS: M1 big-endian tile-size prefix -> l8 replay 12 failed
  (CHECK(143==1) etc); mutated CLI stream still 4,278 B, libdav1d AND
  libaom both drop frame 0 B exit 69 ("Invalid data found"); M2 leaf64
  hasLeft=px>0 -> l6 tile 1 REQUIRE(2367==2365); mutated stream decodes
  24,576 B but decoded recon differs 12,040/24,576 bytes, first at offset 64
  (tile boundary). GREEN: l8 57/57 / 11,290 (was 54/54/7,947); l6 436/436 /
  880,405 (was 434/434/571,999); cli 17/17 / 539,150 (was 15/15/357,214);
  full ctest 21/21 @ 382.70 s. DECODE: -Tiles2 64 / -Tiles4 64 exit 0, 3
  CONTENT 1:1 each ("TILES2 CONTENT 1:1: 128x128 2 tile columns (2 tiles)
  (Y, U, V) all byte-exact"; "TILES4 CONTENT 1:1: 256x128 2x2 tiles (4
  tiles) (Y, U, V) all byte-exact"); ffmpeg 8.0.1 libdav1d 24,576/49,152 B =
  1 frame yuv420p 0 differing; libaom-av1 identical 0 differing; ffprobe av1
  128x128/256x128 yuv420p 1 frame; matrix PASS 52 FAIL 0 SKIP 0 (A 25 /
  B 24 / ST 3; new A-24/A-25 + 5 B rows); matrix doc regenerated;
  golden_mdcore unchanged pre-existing 20-row ungated mismatch. GOLDENS:
  NINE diff 0 - primitives 920,805/442 sha 8F022E82...; rdo 672,983/6,615
  sha a1d5f09b...; p2search 60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13;
  p4lvl 2,462/52; p4rps 233/6 d553e50c...; p4rps_f1 435/11 624b924b...; NEW
  p4tile 8 rows / 9,934 B sha 387accfb.... Lead-verified at 5649b5a: nine
  goldens diff 0; 33 .obu + 21 raws clean; new obu/raws sizes/shas;
  -Tiles2 64 / -Tiles4 64 exit 0 3 CONTENT 1:1 each; matrix re-run PASS 52
  FAIL 0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 381.10 s (Lead full run; author's clean run 382.70 s). NB: non-test
  src +663 + CMake +5 + tools/cli 53 = 721; tests +731; generator +251;
  tools +186; matrix doc +10/-2; design doc +201; total +2,185/-65;
  cumulative P4 non-test src 4,888 + 663 = 5,551 nb. DEVIATIONS:
  multi-tile keyframes only (full-SB, uniform power-of-two, single still
  picture, existing forced all-NONE/recursive keyframe tree, 8-bit,
  420/mono, q1..255); F0/F1 with tiles refused; no separate OBU_TILE_GROUP,
  no multiple/non-uniform tile groups, large_scale_tile 0; non-pow2 layouts
  refused (192x128 4 cols, 1280x720 3/4/8 col or 3 row logs); partial-edge
  frames stay single-tile; prefix arms 2/3 ported but not exercised (1/2 +
  255/256 boundary + last-tile exclusion pinned); 4096x4096/4096x2560 only
  validateTileConfig unit-tested. HANDOFF: P4-9 lossless (task-78 in flight)
  -> P4-10 HBD -> P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7.
    P4-9 7f88cd6 (2026-12-18): keyframe lossless - coded_lossless q0 header +
  ONLY_4X4 4x4 WHT walk + per-TU 4x4 intra prediction (task-78). Plus
  Lead-found generator UB fixup e0c4edc (composition.c +3/-4; design +24).
  NEW artifacts: structural_keyframe_lossless_64.obu 601 B sha
  1c3c04664d8d4ad0b6d271c5624b99541e062f5fe8ea007c8dac29cbafb0364a +
  keyframe_lossless_64_recon.raw 6,144 B sha
  5a2b2f658642ac57bc08843e2cf92c1643cc90eeaf34c8f87217f439580a22f7 (64x64
  CS4 4:2:0; recon == source); structural_keyframe_lossless_128.obu 9,884 B
  sha 815e9e3a0236079130cdf9d1f13981abf0ba49c008b3c9d8c0788e797013d860 +
  keyframe_lossless_128_recon.raw 24,576 B sha
  efc717cd00f39909c9bb9bbfa09d908884599056873ed0290077c4979d51f9ec (128x128
  grid 4:2:0, --qp 0; recon == source); structural_f0_lossless_2frame.obu
  3,134 B sha ebc30cc909ded0ea04e9713cb6f49c8f60ba8528b4737f8fa9ed34f28d378615
  + f0_lossless_2frame_recon.raw 12,288 B sha
  c8e23c742566300c42f9634ed2d31629274189abcdbcf16272a28e78679ffc08 (F0 2-frame
  all-intra: f0 CS4 64x64, f1 grid 64x64; still_picture=0; recon == 2 source
  frames); totals 36 .obu + 24 raws; git diff 5649b5a e0c4edc -- goldens =
  ONLY the 6 new binaries (all 33 prior .obu + 21 prior raws byte-identical);
  expected_primitives.txt untouched. BUILD: qp 0 / --lossless = coded_lossless
  + all_lossless q0 header + ONLY_4X4 4x4 WHT keyframe walk over the forced
  tree; 64x64 CS4 and 128x128 grid keyframes + F0 2-frame all-intra; 64x64
  mono walked; refused: lossless low-delay P (--gop), lossless multi-tile,
  non-multiple-of-64; --lossless + --qp N!=0 exit 2. No l7 header source
  change (existing quantization/uncompressed-header path already writes
  base_q_idx 0, zero delta_q bits, qm 0, segmentation 0, no
  delta_q_present/loopfilter/cdef/restoration/tx_mode bit, reduced_tx_set 1).
  l6: losslessTx4x4 = reference 4x4 WHT (transforms.c:3385-3421, UNIT_QUANT_
  FACTOR /4, transposed out) + scan EOB; q0 dequant 4 -> levels = fwht^T/4;
  losslessRecon4x4 eob 1/16/0 paths; encodeKeyframeGridLeaf64 lossless
  branch: partition NONE, skip 0, kf DC, uv DC cfl 0; luma 256 4x4 TUs
  raster, then all U 64, then all V 64 (dav1d recon_b_intra pl=0 then 1);
  writeBlockCoeffs TX_4X4, BLOCK_64X64 luma / BLOCK_32X32 chroma,
  base_q_idx 0, no tx-size/tx-type symbols; encodeFrameKeyframeGridQ
  trailing int lossless=0 default; av1_gpu_enc qp0 uses generic grid walk
  (pinned walk qp!=0). KEY FINDING: lossless ONLY_4X4 intra prediction runs
  PER 4x4 TU from CURRENT reconstructed neighbours (incl. earlier TUs of the
  same 64x64 block), TU-relative availability; chroma same; emitLossless4x4TU
  builds 4x4 DC/UV_DC pred at each TU from recon above/left/aboveLeft in
  place; encoder recon stays byte-exact source. New golden_p4lossless
  expected_p4lossless.txt 2,428 B / 14 rows = 6 q0 header cells + 8 WHT rows
  (wht4x4_0..7: 16 src, 16 pred, 16 levels, eob, 16 recon) sha
  9338ef8dab6b7b74223b0618a1a53c6a209129880a4cad41226c900c76d22e11. RED:
  compile C2660 encodeFrameKeyframeGridQ 20 args; C2039 losslessTx4x4/
  losslessRecon4x4/keyframeLosslessGeometryValid; runtime first interleaved
  U/V per-TU encoder: libdav1d 64 diff 4,064/6,144 first 4, libaom "Corrupt
  frame detected"/"Failed to decode tile data" exit 69 0 B; U-then-V order:
  both exit 0, libdav1d diff 3,024/6,144 and 24,407/24,576 first 4 (both
  decoders agree; predicted content diverged); isolated TU probes
  (llt0/llt1/llt16/llt88/llt60) exposed per-TU intra prediction; per-TU pred
  fix -> 0 diff. MUTATIONS: M1 (l7 coded_lossless tx_mode gate removed ->
  extra header bit): l8 P4-9 REQUIRE(gotN == n) 21 == 20, delta 2 vs 3 (2
  failed); M2 (l6 WHT /4 removed): l6 P4-9 2 failed cases / 131 assertions
  (golden levels + recon diffs up to 4,066/4,096 B). GREEN: l8 59/59 /
  11,446; l6 439/439 / 880,835; cli 20/20 / 684,419; full ctest 21/21 @
  378.26 s (author clean); decode gates -Lossless64 64 / -Lossless128 128 /
  -LosslessF0 64 exit 0, 3 CONTENT 1:1 each ("Y/U/V == source"); ffmpeg
  8.0.1 libdav1d AND libaom-av1 exit 0, 0 differing bytes on every
  plane/frame (64: 6,144 B; 128: 24,576 B; F0: 12,288 B); matrix PASS 61 FAIL
  0 SKIP 0 (A 28 / B 30 / C 3; new A-26..A-28, B-25..B-30 appended; matrix
  doc 94 lines / 26,993 B sha db6c42e4...; F1 45 -> P4-4 52 -> P4-9 61).
  (Forward note 2026-12-22: re-measured by the At a glance section and the
  README, current value PASS 72 (A 29 / B 40 / C 3); this milestone record
  keeps the 61 that was true at P4-9 time.)
  P4-8 stale test_cli qp0 expectations updated in 7f88cd6 (qp0 64x64 now
  exit 0; -1/256 create errors). GOLDENS: TEN diff 0 at e0c4edc - primitives
  920,805/442 sha 8F022E82...; rdo 672,983/6,615 sha a1d5f09b...; p2search
  60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps
  233/6 d553e50c...; p4rps_f1 435/11 624b924b...; p4tile 9,934/8 387accfb...;
  NEW p4lossless 2,428/14 sha 9338ef8d.... Lead-verified at e0c4edc: ten
  goldens diff 0 after clean rebuild; 36 .obu + 24 raws clean; new
  artifacts/shas; -Lossless64 64 / -Lossless128 128 / -LosslessF0 64 exit 0
  3 CONTENT 1:1 each; libdav1d/libaom 0 differing; matrix re-run PASS 61
  FAIL 0 SKIP 0 (matrix doc clean). (Forward note 2026-12-22: current value
  PASS 72 (A 29 / B 40 / C 3); this record keeps the 61 that was true then.)
  full ctest 21/21 @ 382.29 s at 7f88cd6
  (Lead full run). GENERATOR UB FIXUP (Lead-found; must stay recorded):
  committed golden_p4lossless at 7f88cd6 was nondeterministic / UB - both
  WHT eob loops in composition.c svtd_p4lossless_drive did lv[q] = buf[q]/4;
  if (lv[scan[q]] != 0) eob = q+1; with lv raster-ordered and scan[q] a
  raster index, so scan[q] > q read uninitialized lv[scan[q]] (e.g. q=2,
  scan[2]=4 reads lv[4]). Author's run got zero stack and saw diff 0;
  Lead's clean rebuild produced 2,429 B / 4 Compare-Object diffs (wht4x4_0
  eob 10 then 11 across runs; wht4x4_1 src[0]=130 vs 129,
  lv={1,0,0,0,1,0,0,0,1,0,0,0,1,0,0,0} vs {1,0,...,0}). e0c4edc (+3/-4)
  populates all 16 lv entries first then computes eob over initialized
  levels (both loops); expected_p4lossless.txt NOT regenerated (sha
  9338ef8d...). Verified: clean rebuild, 6 consecutive runs byte-identical
  to expected; scratch dirty-stack harness (build/p4tmp/red_p4lossless.c,
  not committed) with 0xA5 and 0x5A fills byte-identical after fix; all ten
  goldens diff 0; ctest 21/21 @ 379.78 s; pattern scan: only these two loops
  use lv[scan[q]]; design note +24 records fixup and supersedes the earlier
  "ten goldens diff 0" claim in the task-78 report. NB (corrected forward from docs-p4b measured pass;
  supersedes the 5,795 figure): non-test src +216 added (l20 29, l6 187) +
  CMake +6 + CLI +20 = 242; tests +623; generator +290 + fixup +3/-4; tools
  +225; matrix doc +12/-2; design +153/+141; cumulative P4 non-test src
  5,551 + 216 = 5,767 nb (5,793 incl CMake+CLI; the earlier 5,795
  double-counted +244). DEVIATIONS:
  full-RD lossless inter (--gop) NOT wired (low-delay P qp0 refused; F0
  multi-frame lossless works); lossless multi-tile refused; lossless
  restricted to full-SB multiple-of-64 keyframes (no lossless partial edges,
  no 16x16/8x8 lossless leaf partition, no committed lossless mono
  artifact); qindex 0 + 8-bit only; HBD lossless, RC lossless, lossless
  film-grain remains open (restoration landed 2026-12-22: 99f7ac9 + f868304 + 9809404 + cd19b3b, B-39/B-40 decode-gated). HANDOFF:
  P4-10a 10-bit keyframe (task-80 in flight) -> P4-10b 10-bit inter ->
  P4-7 RA -> P4-12 RC -> P5 -> P6 -> P7.

  P4-6 F1 4c8d63b (2026-12-18): 4-frame low-delay P multi-frame session
  (task-74; first inter frames through the session/CLI). 34 files (28
  modified + 6 new: 2 tests, 2 goldens, main_p4rps_f1.c +
  expected_p4rps_f1.txt). NEW artifact structural_f1_4frame.obu 267 B sha
  14fe323bec28c850b38e6016899a7e5ab66d72198540b3e7829f49f80e162d95 (TU0
  165 = TD+SPS+OBU_FRAME key hdr 6 + tile 143; TU1 29; TU2 48; TU3 25) +
  f1_4frame_recon.raw 24,576 B = 4x6,144 B sha
  6cd601cedaff1f49b04fe0656e01d04cc991c832c501e77c86cd4021aa471a70 (frame 0
  recon == F0 frame-0 recon; frame 1 recon == artifact A's committed raw);
  totals 31 .obu + 19 raws; git diff 8e85786 4c8d63b -- goldens = ONLY the
  two new F1 binaries (all 30 prior .obu + 18 prior raws byte-identical).
  DECISIONS: f1 NEWMV (4,-32) fullCost 90,703,390 / lumaDist 680,224 / rate
  54,982 txDepth 0 (== dtrace9 A row 0); f2 NEWMV (-30,32) 43,329,824 /
  261,088 / 149,916 txDepth 1; f3 NEWMV (2,-32) 31,387,612 / 220,992 /
  46,903 txDepth 0. FINDINGS/BUILD: (1) CDF counter reset mandatory: the
  reference resets cdf[nsymbs] counters before saving a reference frame's
  FRAME_CONTEXT (packetization_process.c:764) and reloads that state for
  primary_ref != NONE (ec_process.c:104-111); carrying adapted CDFs without
  resetting counters failed tile decode. Ported resetEcFrameContextCounters
  (l7 entropy) and resetInterFcCounters (l7 inter symbols) - InterFc is a
  separate carrier from EcFrameContext, so both are carried (keepCdfState +
  interCdfBeginFrame/EndCarryFrame); non-carry frames explicitly clear
  loadSavedInterFc so same-process A..F2 rebuilds never pick up a prior F1
  frame's CDF state. (2) Frame 2 chose txDepth 1 (four 32x32 luma TUs) on
  the single 64x64 leaf; pre-F1 emission hardcoded depth 0
  (assert(carryTxDepth == 0)); single-leaf carried emission extended to
  txDepth 0/1/2; prior artifacts unchanged. (3) F1 session surface ONLY:
  gop_size > 1 (64x64, 4:2:0, 8-bit, qp 100, 30 fps, level 0, SPS max <=
  64x64; other configs refused at create); --gop N (2..255); without --gop
  multi-frame stays F0 and single-frame stays legacy; slot table minimal for
  single-ref LD-CQP (LAST recon + carried CDF + DPB pocs + PdCtx); GM
  identity, single tile, no show_existing. RED: l6 compile C2660/C2039; l8
  compile C2039; l19 compile C2039/C2065/C2146; runtime l19
  artifact-missing REQUIRE. MUTATIONS: M1 primary_ref always 7 -> l6 3
  failed (CHECK(7==0)), l19 artifact differs; M2 drop carried CDF -> 268 B
  stream, libdav1d 18,432 B / diff 8,389, libaom 6,144 B then rejects, l19
  REQUIRE(268==267); M3 drop counter reset -> 268 B stream, both decoders
  6,144 B then reject, l19 REQUIRE(268==267); M4 force carryTxDepth 0 -> 252
  B stream, libdav1d 24,576 B / diff 1,832 (f2 1,216, f3 616), l19
  REQUIRE(252==267). GREEN: l6 434/434 / 571,999; l7 111/111 / 108,338; l8
  54/54 / 7,947; l19 30/30 / 145,210; cli 15/15 / 357,214; full ctest 21/21
  @ 381.63 s (Lead full run 21/21 @ 382.57 s). DECODE: verify_decode4 -F1LowDelay 64 exit 0, 13 CONTENT 1:1
  checks, "F1 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all byte-exact";
  ffmpeg libdav1d 24,576 B = 4 frames 0 differing on all 12 planes vs
  f1_4frame_recon.raw; -c:v libaom-av1 identical 24,576 B 0 differing;
  libaom null-decode exit 0; ffprobe 4 frames; matrix PASS 45 FAIL 0 SKIP 0
  (A-23; B-06/B-07 F1 CLI .obu/.ivf; old B-06..B-17 renumbered B-08..B-19; matrix has B-01..B-19);
  matrix doc regenerated. GOLDENS: EIGHT diff 0 - primitives 920,805/442 sha
  8F022E82...; rdo 672,983/6,615 sha a1d5f09b...; p2search 60,034/665; p3rd
  118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps 233 B/6 rows sha
  d553e50c...; NEW golden_p4rps_f1 expected_p4rps_f1.txt 435 B / 11 rows sha
  624b924bd77b860ef3a44f6d87bb2a6db958e08f24a7d6c3306c8130eb28f5db.
  Lead-verified at 4c8d63b: eight goldens diff 0; 31 .obu + 19 raws clean
  (goldens diff vs 8e85786 = only the two new F1 binaries); F1 obu 267 B
  14fe323b..., raw 24,576 B 6cd601ce...; -F1LowDelay 64 exit 0 13 CONTENT
  1:1; matrix re-run PASS 45 FAIL 0 SKIP 0 (matrix doc clean). NB: non-test
  src +767 + tools/cli 30 = 797; tests +778; generator +202; tools +109;
  CMake +6; matrix doc +18/-14; design doc +171; cumulative P4 non-test src
  4,121 -> 4,888 nb. DEVIATIONS: F1 surface bounded as above; slot table
  minimal; GM identity; single tile; no show_existing; golden_mdcore 20-row
  observation pre-existing/ungated/unchanged. HANDOFF: next = P4-4
  multi-tile (in flight; task-76) -> P4-7 RA -> P4-9 lossless -> P4-10 hbd
  -> P4-12 RC -> P5 -> P6 -> P7.

  P4-6 F0 8e85786 (2026-12-18): 4-frame all-intra multi-frame session
  (task-72; first real multi-frame encode path). 23 files +1,441/-160.
  NEW artifact structural_f0_4frame.obu 658 B sha
  ad6a430a6ac5497d3d126bdf7d2d17008ef7407e603c796b61718cfe25668915 (4
  all-intra KEY_FRAME TUs, each TD + SPS + OBU_FRAME with the SPS repeated
  per KEY_FRAME; TU sizes f0 165/tile 143, f1 171/149, f2 157/135, f3
  165/143) + f0_4frame_recon.raw 24,576 B = 4x6,144 B sha
  e80e464293a7f5d149dedc9a996cd7fe86eab0b66a9476a41cf20e8c32ea3a39; totals
  now 30 .obu + 18 raws; all 29 prior .obu + 17 prior raws byte-identical;
  expected_primitives.txt untouched. PORT: l6 RpsHeaderState + rpsHeaderState
  (pd_driver.h:459/:472, pd_driver.cpp:2733) projects RPS output -> header
  state (allintra KEY_FRAME: refresh 0xFF, is_ref 0, ref lists 0, show_frame
  1 / has_show_existing 0, primary_ref PRIMARY_REF_NONE 7, ref_dpb_index 0);
  l8 assembleFrameTu (stream_writer.h:160, stream_writer.cpp:373) = TD +
  [SPS on KEY_FRAME] + OBU_FRAME; assembleStream untouched (P4-1 cells +
  legacy single-frame byte-identical); l19 f0FourFrameSources +
  encodeF0FourFrame (forced_inter_driver.h:371/:373, .cpp:1692/:1723): 4
  CS4-derived frames (base, down, right, down+right), pinned 64x64 keyframe
  walk, fresh default CDFs per KEY_FRAME, per-frame RPS -> FrameConfig -> TU;
  session/ABI (av1_gpu_enc.cpp + header): gop_size==1 legacy single-frame
  still_picture=1 unchanged; gop_size==0 multi-frame all-intra (send queues
  one TU, receive one TU/frame with pts then AGAIN until flush
  send_frame(NULL,NULL,NULL,NULL,0) then EOF; send after flush = STATE; recon
  = last sent frame; version stays 0.4.0); gop_size>1 refused until F1;
  CLI: N>1 y4m -> multi-frame (was exit 4), single-frame path unchanged
  byte-identical, .obu concat TUs, .ivf one frame/TU frameCount N (738 B =
  32+4x12+658), --recon per-frame concat. ORACLE: new golden_p4rps
  (tools/golden_gen/main_p4rps.c) -> expected_p4rps.txt 233 B / 6 rows sha
  d553e50c105d90aedfd2cc54f08843f07630e6004ebd5549ce6f710903437ddf: sps 0a
  09 00 00 00 02 af ff 98 30 21 (still_picture=0, level derived 2.0), fhdr
  10 d9 00 00 00 40 (no primary_ref/refresh_mask bits), 4 rps rows
  "rps f 0 0 255 0 0 0 1 0 0 7 0 0 0 0 0 0 0". RPS rows are a PURE ORACLE
  from the pinned reference table (named fallback; static
  av1_generate_rps_info not extracted as compiled SVT). Replayed by
  test_p4_6_rps.cpp (80 asserts), l8 P4-6 SPS/header (22) + assembleFrameTu
  composition (12 00+sps+32 08+fhdr+de ad), l19 F0 (25,346 asserts:
  TU==artifact, recon==raw, 4 TUs structurally parsed), CLI C ABI + 4-frame
  y4m. RED: compile C2039 'RpsHeaderState', C3861 'rpsHeaderState'; C2039
  'assembleFrameTu'; l19 REQUIRE(readFileBytes("...structural_f0_4frame.obu"))
  -> false (5 asserts: 4 passed/1 failed); prior tree rejected two-frame y4m
  with exit 4. MUTATIONS: M1 refresh mask 0xFF->0x01 l6 8 failed/80
  (CHECK(1 == 255) x4 frames x2 sites); M2 SPS still_picture forced 1 l8
  CHECK(16 == 0); M3 no SPS on KEY_FRAME l8 REQUIRE(12 == 23); M4 gop_size 0
  refused cli 2 cases fail (enc nullptr, 4 != 0); M5 CLI forces gop_size 0
  for single-frame existing CLI 64x64 gate fails CHECK_EQ(0,16) obu byte 2 +
  IVF byte 44+i (2/386); all reverted. GREEN: l6 433/433 / 571,916 (+80); l8
  53/53 / 7,823 (+2 cases/+49); l19 29/29 / 107,953 (+1/+25,346); cli 12/12
  / 307,431 (+2/+25,969); full ctest 21/21 @ 379.07 s. DECODE:
  verify_decode4 -F0AllIntra 64 (renamed from -F0: PowerShell $f0 collides
  case-insensitively with frame-0 plane arrays; first attempt broke 6 inter
  rows and was fixed) -> ffmpeg libdav1d 4 frames = 24,576 B, 12/12 planes
  CONTENT 1:1, "F0 CONTENT 1:1: frames 0, 1, 2 and 3 (Y, U, V) all
  byte-exact", exit 0; libaom-av1 null decode exit 0 (A-22) + content decode
  0 differing; ffprobe nb_read_frames=4; matrix PASS 42 FAIL 0 SKIP 0 (A 22
  / B 17 / C 3; A-22 + B-04 cli_f0_4frame_obu artifact-identical + B-05
  cli_f0_4frame_ivf); matrix doc regenerated +18/-14. Lead-verified at
  8e85786: seven goldens diff 0 (incl. p4rps 233 B/6 rows sha d553e50c...);
  30 .obu + 18 raws clean; F0 obu 658 B ad6a430a..., raw 24,576 B e80e4642...;
  -F0AllIntra 64 exit 0 12/12 planes CONTENT 1:1; matrix re-run PASS 42 FAIL
  0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 382.22 s. NB: non-test src
  +407 (pd_driver.h 20, pd_driver.cpp 25, stream_writer.h 8, .cpp 23,
  forced_inter_driver.h 19, .cpp 116, av1_gpu_enc.cpp 162, header 34);
  tools/cli +69; tests +473; generator +63 +6 rows; tools +146 (verify_decode4
  66, matrix 80); CMake +4; matrix doc +18/-14; cumulative P4 non-test src
  3,714 + 407 = 4,121 nb (CLI +69 more); design section +207 lines.
  DEVIATIONS: pure-oracle RPS (named fallback); only 64x64 4:2:0 F0
  committed (session/CLI work for any supported geometry, uncommitted);
  all-intra only, every frame KEY_FRAME (no INTRA_ONLY mode, no inter; F0
  slot table trivial since each keyframe refreshes all 8 slots/resets
  ref-mgmt - no cross-frame DPB reuse exercised); inter primary-ref selection
  is P4-5/F1; RPS recomputed per frame with fresh PdCtx; CLI bad-input
  two-frame expectation 4->0; gop_size 4 still refused. HANDOFF: next = F1
  low-delay P (4-frame P with refresh mask, inter RPS/slot wiring,
  primary-ref from frame context, searched inter through session/CLI; in
  flight; task-74) -> P4-4 multi-tile -> P4-7 RA -> P4-9 lossless -> P4-10
  hbd -> P4-12 RC -> P5 -> P6 -> P7.
  See
  [todo](todo.md) USER DIRECTION (2026-12-17) and
  [M1 a4 design](m1_a4_design_2026-12-17.md).

These fixtures and milestones establish the behavior they exercise. They do
not establish full SVT-AV1 encoder behavior, production readiness, or
conformance for every possible input.

## Implemented areas

The current stack includes shared types and pixel planes, a CUDA driver/NVRTC
runtime, transforms and quantization, intra prediction, motion primitives,
adaptive-MV-prediction candidates, the motion-search surface including the
OBMC / full-pixel / intrabc-hash drivers and the mi-grid utilities, the
warped-motion/RANSAC surfaces, inter-prediction compound/dist-weighted/
scaled prediction, frame composition (project RD-lite mode decision; chroma
SAD), entropy coding, structural bitstream assembly (keyframe structural TUs
only), content analysis, post-filter kernels, resize and convolution kernels,
palette and segmentation utilities, general utilities, rate-control tables
and arithmetic, the coding-loop helpers, the inter symbol and frame-header
writer surfaces, the packetizer helpers, the picture-management
layout/thread/resource-coordination primitives, the temporal-filtering
drivers, the mode-config, mode-decision and rd_cost tx-size surfaces of the
RDO layer, and the `l19_encoder` wiring seam (three wall-backend adapters;
not yet wired to an encode path).

The detailed layer-by-layer inventory and boundaries are in
[the layer stack](layers.md). Emission order is in [emission walks](emission.md),
the bitstream path in [bitstream](bitstream.md), and the 4:2:0 implementation
in [color and chroma](color.md).

## Important scope boundaries

- CuSV1 is not a production-ready encoder, and the current build is slow by
  design (correctness first; speed is a later phase). An end-to-end CLI path
  exists (`av1_gpu_cli` / the `Av1GpuEnc` C ABI - y4m -> .obu/.ivf, --recon/
  --bench/--version). It is not production-ready: keyframe paths (64x64 + the
  generic keyframe grid walk), all-intra clips (P4-6 F0), low-delay P GOPs
  (P4-6 F1, `--gop N`), uniform multi-tile keyframes (P4-4), lossless keyframes
  (P4-9) and 10-bit keyframes (P4-10), one-pass CBR rate control (P4-12,
  `--bitrate`) - each decoder-verified. The low-delay P surface is bounded to
  64x64 4:2:0 8-bit qp100/30fps; the keyframe surface is bounded to specific
  geometries; P-frame rate control is wired but the full reference rate-control
  loop is not.
- Inter/motion compensation is wired end-to-end in the searched-decision
  path (ME + full RD decision parity landed), the partition tree is a fixed
  uniform grid (no searched partition), in-loop deblock/CDEF/restoration are
  applied and decode-gated (B-39/B-40); film-grain remains open. The partition
  search itself is not yet landed.
- The mode-decision policy is project-defined (luma RD-lite; chroma SAD;
  CFL excluded), not SVT's full RD. The 2026-12-17 direction adopts SVT's
  full-RD decision loop as the RD-parity target and accepts the golden/
  artifact re-baseline at that phase; full RD is wired only for the searched
  inter decision path, not for the keyframe path.
- Full-parity (every mode, tool and setting, bit-exact) is not achieved.
  Per-area coverage ceilings, the itemized gap (12,235 portable parity-required
  lines still unported) and the pass-4 reset are recorded in
  [coverage rebaseline](coverage_rebaseline_2026-12-17.md),
  [gap itemization](gap_itemization_2026-12-17.md) and
  [coverage reset 2](coverage_reset2_2026-12-17.md).
- The current GPU frame path makes decisions and gathers edges on the host and
  performs per-block GPU work synchronously; `l2_gpurt` still creates its own
  `CUcontext` and synchronizes per launch, so FFmpeg context adoption does
  not exist. See [development and tools](development.md) for benchmark
  details.
- The [FFmpeg integration blueprint](ffmpeg_integration.md) is a target for
  after production readiness: the six-checkpoint Definition of Done in
  [todo](todo.md) section 8 is not met (none of the six is satisfied).
