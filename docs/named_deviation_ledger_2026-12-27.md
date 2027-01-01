# Named-deviation ledger inventory (2026-12-27)

Read-only source audit for DoD checkpoint 4 ("resolve every named deviation or
record a court-ratified trigger"). No source behavior was changed in this
audit.

## Bounded set of explicit markers

Scanning non-test `src/**/*.{cpp,h,cu}` for the exact uppercase marker
`NAMED DEVIATION` finds **28 occurrences in 15 files**. Separate counts for
the broader lowercase vocabulary are: `named deviation` 316 occurrences, `PARKED`
116, `parked` 170. Those broader comments include historical notes and
parked-path descriptions and are not yet itemized one-by-one.

The 28 explicit markers are:

| Location | Documented deviation (source comment summary) | Category |
|---|---|---|
| `src/l15_rc/rc_arith.h:1237` | Mutable two-pass stats buffer instead of casting away const on `twopass->stats_in`. | carrier/API shape |
| `src/l16_rdo/mode_config.cpp:269` | `CONFIG_ENABLE_GLOBAL_MOTION` threaded as runtime parameter (pinned build resolves to 1). | config plumbing |
| `src/l16_rdo/mode_config.cpp:391` | `MeModeCfg` carrier replaces `PictureParentControlSet`/SCS wall for HME controls. | carrier/API shape |
| `src/l16_rdo/mode_config.cpp:880` | SCS/PCS walls folded into `MeModeCfg` for `svt_aom_sig_deriv_me`. | carrier/API shape |
| `src/l16_rdo/mode_config.cpp:1876` | `EbErrorType` return dropped for `deriveInputResolution`; always `EB_ErrorNone`. | API return shape |
| `src/l16_rdo/mode_config.h:186` | Declaration of the `MeModeCfg` GM-controls carrier. | carrier/API shape |
| `src/l16_rdo/mode_config.h:515` | Declaration of the return-dropped `deriveInputResolution`. | API return shape |
| `src/l16_rdo/rate_est.cpp:1028` | Guard for the reference's one-past `br_rate[BR_CDF_SIZE]` write; MSVC `/GS` behavior differs. | reference-boundary guard |
| `src/l16_rdo/rate_est.cpp:1271` | Guard for the reference's one-past `[CFL_JOINT_SIGNS]` write. | reference-boundary guard |
| `src/l16_rdo/rate_est.h:504` | No `nmv` fields in this struct; avoids terminator landing on `initialized`. | carrier/API shape |
| `src/l17_inter/blend.h:39` | Highbd blend takes `uint16_t` planes directly; `bd` only feeds reference assert. | type/shape |
| `src/l17_inter/enc_prediction.cpp:1579` | OBMC grid carrier has no `use_intrabc` flag; intrabc neighbors not representable in the grid. | functional scope limit (ratified limitation) |
| `src/l17_inter/enc_prediction.h:228` | Dropped local `above_mbmi` backup when reads are identical. | equivalent implementation |
| `src/l17_inter/enc_prediction.h:292` | Highbd V-mask blend takes `uint16_t` planes directly. | type/shape |
| `src/l17_inter/enc_prediction.h:395` | Scaled predicate read unconditionally because the predicate is total. | equivalent implementation |
| `src/l17_inter/enc_prediction.h:657` | `CONFIG_ENABLE_INTER_INTRA` kept live; precomputed-ii context stays caller-provided (`nullptr` is the wall). | functional scope limit (ratified limitation) |
| `src/l17_inter/enc_prediction.h:737` | `getSvtPsyFullDist` hbd branch returns 0 under pinned `CONFIG_ENABLE_HIGH_BIT_DEPTH=0`; hbd psy listed as P4. | functional scope limit (ratified limitation) |
| `src/l17_inter/enc_prediction.h:762` | Dequant table pointer is caller-side; 8-bit arm pinned without EncodeContext. | carrier/API shape |
| `src/l17_inter/enc_prediction.h:807` | Frame interpolation filter and switchable-rate row passed through the inter carrier. | carrier/API shape |
| `src/l17_inter/inter_prediction.cpp:2567` | `eb_num_pels_log2_lookup[bsize]` threaded as `numPelsLog2`. | equivalent call shape |
| `src/l17_inter/inter_prediction.h:222` | `svt_aom_pack2d_src` threaded as injectable `Pack2dFn` because it is a parked dispatch. | parked dependency |
| `src/l17_inter/inter_prediction.h:752` | `svt_aom_convolve` function-pointer table calls direct functions; compound jnt slots follow reference CONFIG strip. | carrier/API shape |
| `src/l17_inter/inter_prediction.h:782` | Duplicate declaration note for `modelRdFromSse` `numPelsLog2` argument. | equivalent call shape |
| `src/l17_inter/ransac.cpp:367` | Allocation-failure flag can never be true because `std::vector` throws instead of returning null. | non-equivalent OOM exception behavior (ratified) |
| `src/l16_rdo/coding_loop_helpers.cpp:1040` | Reference `shape_block_cnt` table has no `PART_S` entry and would read out of bounds; port guards that case. | reference-defect guard |
| `src/l16_rdo/pd_helpers.h:197` | Reference `DpbEntry` array replaced by flat consumed `picture_number` column. | carrier/API shape |
| `src/l12_convolve/picops.h:129` | `Yv12BufferConfig` fields become scalar args; highbd branch becomes flag. | carrier/API shape |
| `src/l14_utility/src_ops.h:123` | Grid carrier plus scalar args for `TplModelUpdateBArgs`. | carrier/API shape |

## Owner ratification (2026-12-28)

The owner ratified **all 28 exact uppercase `NAMED DEVIATION` markers**
individually, subject to the qualifications below. This ratification covers
only these 28 markers. It does **not** ratify the separate lowercase
`named deviation` or `PARKED`/`parked` inventory described later in this
document.

Ratified categories:
- **21 accepted ABI/carrier/equivalent-shape adaptations** - items 1-7,
  10-11, 13-15, 18-23 and 26-28.
- **3 accepted reference-boundary/reference-defect guards** - items 8, 9 and
  25.
- **3 accepted functional scope limitations** - items 12, 16 and 17. These
  are accepted only as limitations of the currently supported configuration,
  not as permanent parity claims.
- **1 explicitly accepted but non-equivalent OOM exception behavior** - item
  24.

The three functional limits and item 24 are carved out explicitly. This
accounts for all 28 markers (21 + 3 + 3 + 1).

### Per-marker owner ratification

1. `src/l15_rc/rc_arith.h:1237` - **RATIFIED: accepted ABI/carrier/equivalent
   shape.** Mutable two-pass stats buffer; same per-layer/total arithmetic.
2. `src/l16_rdo/mode_config.cpp:269` - **RATIFIED: accepted config/carrier
   shape, scoped to equivalence with the pinned production configuration
   (`CONFIG_ENABLE_GLOBAL_MOTION=1`).** The runtime-selectable `0` arm is the
   separately carried RTC+MINIMAL arm and is not claimed equivalent to the
   pinned production build. The reference `assert(0)` default remains an
   uncertainty/missing-test note.
3. `src/l16_rdo/mode_config.cpp:391` - **RATIFIED: accepted ABI/carrier/
   equivalent shape.** `MeModeCfg` matches the consumed SCS/PCS fields; no
   field-level mutation test.
4. `src/l16_rdo/mode_config.cpp:880` - **RATIFIED: accepted ABI/carrier/
   equivalent shape.** `frameIsBoosted` and consumed SCS/PCS fields threaded;
   no mutation test for carrier population.
5. `src/l16_rdo/mode_config.cpp:1876` - **RATIFIED: accepted ABI/carrier/
   equivalent shape.** `EbErrorType` always `EB_ErrorNone` dropped; threshold
   ladder unchanged.
6. `src/l16_rdo/mode_config.h:186` - **RATIFIED: accepted ABI/carrier/
   equivalent shape.** Declaration duplicate of item 2; same pinned-production
   scope and uncertainties.
7. `src/l16_rdo/mode_config.h:515` - **RATIFIED: accepted ABI/carrier/
   equivalent shape.** Declaration duplicate of item 5; same behavior.
8. `src/l16_rdo/rate_est.cpp:1028` - **RATIFIED: accepted reference-boundary
   guard.** `br_rate[BR_CDF_SIZE+1]` absorbs the reference one-past terminator
   write; used costs unchanged.
9. `src/l16_rdo/rate_est.cpp:1271` - **RATIFIED: accepted reference-boundary
   guard.** `sign_fac_bits[CFL_JOINT_SIGNS+1]` absorbs the reference
   one-past write; used values unchanged.
10. `src/l16_rdo/rate_est.h:504` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `onePastGuard` absorbs the motion-mode terminator row;
    no dedicated mutation test.
11. `src/l17_inter/blend.h:39` - **RATIFIED: accepted ABI/carrier/equivalent
    shape.** `uint16_t` planes used directly; `bd` assert-only difference; no
    dedicated pointer-type mutation test.
12. `src/l17_inter/enc_prediction.cpp:1579` - **RATIFIED: accepted functional
    scope limitation only for the currently supported configuration, not a
    permanent parity claim.** OBMC grid neighbors cannot represent
    `use_intrabc`; no test establishes intrabc-neighbor parity.
13. `src/l17_inter/enc_prediction.h:228` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Local backup copy dropped because reads are identical.
14. `src/l17_inter/enc_prediction.h:292` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `uint16_t` highbd blend planes used directly. The HBD
    verification limitation is retained: current encode evidence is 8-bit;
    highbd OBMC is not runtime-verified by this ratification.
15. `src/l17_inter/enc_prediction.h:395` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Total scale predicate evaluated unconditionally; no
    dedicated guard-removal mutation test.
16. `src/l17_inter/enc_prediction.h:657` - **RATIFIED: accepted functional
    scope limitation only for the currently supported configuration, not a
    permanent parity claim.** Precomputed luma inter-intra context remains
    caller-provided/`nullptr`; no coverage for a caller expecting precomputed
    inter-intra.
17. `src/l17_inter/enc_prediction.h:737` - **RATIFIED: accepted functional
    scope limitation only for the currently supported configuration, not a
    permanent parity claim.** HBD psy returns 0 under pinned
    `CONFIG_ENABLE_HIGH_BIT_DEPTH=0`; HBD psy parity is untested.
18. `src/l17_inter/enc_prediction.h:762` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Caller supplies the dequant table pointer; caller/
    `base_q_idx` synchronization is an untested integration detail.
19. `src/l17_inter/enc_prediction.h:807` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Interpolation filter and switchable-rate row moved to
    carrier fields; no dedicated mutation for the field move.
20. `src/l17_inter/inter_prediction.cpp:2567` - **RATIFIED: accepted ABI/
    carrier/equivalent shape.** `numPelsLog2` passed by caller instead of
    table lookup.
21. `src/l17_inter/inter_prediction.h:222` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `pack2d` is an injectable `Pack2dFn` because the A6
    dispatch is parked; the parked dispatch itself is not ported by this
    ratification.
22. `src/l17_inter/inter_prediction.h:752` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Direct convolve calls replace the parked function-
    pointer table; compound jnt remains parked and is not claimed newly
    verified.
23. `src/l17_inter/inter_prediction.h:782` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** Declaration duplicate of item 20.
24. `src/l17_inter/ransac.cpp:367` - **RATIFIED: explicitly accepted
    non-equivalent OOM exception behavior.** Normal path carves the same
    buffers; on allocation failure `std::vector` throws instead of reporting
    the reference's null flag. The OOM path is not claimed bit-equivalent and
    remains untested as a behavioral path.
25. `src/l16_rdo/coding_loop_helpers.cpp:1040` - **RATIFIED: accepted reference-
    defect guard.** Caller provides `shape_block_cnt`; the reference's
    out-of-bounds `shape_block_cnt[PART_S]` read is avoided. Invalid
    `shape_block_cnt` handling is not newly tested.
26. `src/l16_rdo/pd_helpers.h:197` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `DpbEntry` array replaced by the consumed flat
    `picture_number` column.
27. `src/l6_pipeline/picops.h:129` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `Yv12BufferConfig` fields flattened to scalars,
    highbd flag and `std::memcpy`; no dedicated field-layout mutation test.
28. `src/l6_pipeline/src_ops.h:123` - **RATIFIED: accepted ABI/carrier/
    equivalent shape.** `TplModelUpdateBArgs` uses a flat grid carrier and
    scalar dimensions; no dedicated mutation for the flattening.

## Known resolved behavioral named deviations

These are recorded elsewhere in the project records and should not be reopened by
this inventory:

- FS5d 64x64 dual-domain unification: resolved by `c3e352a`.
- P5-3f chroma deblock junction-corner divergence: resolved by `4333bcf`;
  regression `src/l10_filters/tests/test_p5_3f_junction.cpp` passes.
- Low-delay P-frame loop restoration: restored by `27c58e5`.
- fdct32N2 stage-2 loop-schedule parity: fixed in this work session
  (uncommitted working-tree change, verified against compiled vendor; see
  `docs/project_status.md`).
- Low-delay P CDEF fidelity (2026-12-31): the 8-bit low-delay P path now excludes skipped 64x64 blocks from its CDEF list (per-64x64 skip grid from the emitted tile decisions) and P frames use the reference inter CDEF strength formulas (svt_pick_cdef_from_qp, enc_cdef.c:835). Before the fix, fully skipped tiles were filtered by the encoder while decoders skipped them, failing decoder equality at high qindex (mono qp193+, 420_8 qp220+); the same strength-pick gap was present on 10-bit P frames and is fixed by the trailing isKeyFrame on applyCdefToRecon10.

## Known open behavior limits still relevant to checkpoint 4

- Low-delay P on 4:2:0/monochrome (10-bit and 12-bit) is supported on 64x64 tile grids up to 128 tiles through the HBD inter leaf path; deblock, CDEF and restoration are supported (CDEF-4d R4b-10). NAMED DEVIATION (2026-12-31): the P decision re-ranks the injected simple single-reference candidates on the real high-bit-depth planes. For lossy qindex > 0 each candidate is scored on the real fixed-emission HBD chain (HBD transform, quantizeFpHb with the live bit-depth quant tables, inverse reconstruction SSE over luma+chroma, txbEstimateCoeffBits coefficient bits, full_lambda_md[1]); for lossless qindex == 0 the scoring is the real-plane 4x4 WHT coefficient-bit estimate with exact recon (SSE 0) and rate = fastLumaRate + WHT bits (slice 4, 2026-12-31; earlier slices kept prediction SSE with the 8-bit full-RD total rate). SLICE 1 (2026-12-31): the HBD 4:2:0/mono re-rank now also decides skip on the HBD planes (RDCOST compare of the coded residual against the prediction-SSE skip option, ties prefer skip), the HBD inter leaf emits skip=1 blocks (no residual TX/coefficients; recon = prediction), and the 10-bit deblock/CDEF skip grids follow the signalled skip; 4:4:4/4:2:2 HBD and lossless keep skip=0. SLICE 2 (2026-12-31): the HBD 4:2:0/mono re-rank searches TX depth 0 (one TX_64X64 luma TU) and depth 1 (four TX_32X32 luma TUs), the two depths ENC_MR TXS admits for a 64x64 inter block (getEndTxDepth 2 capped by interClassMaxDepthSq 1), and the HBD leaf emits the chosen depth (TX_MODE_SELECT tx-size symbol and per-depth luma TU chain), with the 10-bit deblock mi-grid carrying the signalled txDepth. SLICE 3 (2026-12-31): the lossy HBD rate model now matches svt_aom_full_cost for the emitted fixed chain: fastLumaRate + fastChromaRate + coefficient bits + getTxSizeBits (zero-context 64x64 cell, TX_MODE_SELECT) + skipFacBits[0][0] for a coded residual; fastLumaRate + fastChromaRate + skipFacBits[0][1] with skip=1 for the zero-coefficient arm; and the skipSearch skip option uses the skip rate with strict-< comparison. SLICE 4 (2026-12-31): the HBD 4:4:4/4:2:2 low-delay P leaf now also uses the HBD skip decision (skipSearch + skip-aware encodeFrameInterZeroMvChromaHbd10Q emission; lossless and the 8-bit 4:4:4/4:2:2 leaf keep skip=0), and its 10-bit deblock/CDEF skip grids follow the signalled skip; TX depth stays 0 on that leaf and its candidate set still comes from the 8-bit-downshifted 4:2:0-proxy decision. SLICE 5 (2026-12-31): the 8-bit 4:4:4/4:2:2 low-delay P leaf now also decides skip and uses the fullCost-aligned lossy rate (fastLumaRate + fastChromaRate + coeffBits + getTxSizeBits + skipFacBits[0][0]; no-coeff/skip arms; strict-< skip; skipSearch + candSkip/candCoeffBits) and emits skip=1 blocks through encodeFrameInterZeroMvChromaQ (lossless keeps skip=0); luma TX depth stays 0 on that leaf and its candidate set still comes from the 8-bit 4:2:0-proxy decision. SLICE 6 (2026-12-31): the HBD 4:4:4/4:2:2 low-delay P leaf now also runs the TX-depth search and emits TX depth 0/1 (skipSearch + txSearch + candHbdTxDepth; depth 0 = one TX_64X64 luma TU, depth 1 = four TX_32X32 luma TUs; depth-1 HBD luma TU chain in encodeFrameInterZeroMvChromaHbd10Q; chroma TX_32X32 TUs unchanged), and its 10-bit deblock txDepth grid follows the signalled block; lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep TX depth 0. SLICE 7 (2026-12-31): the 8-bit 4:4:4/4:2:2 low-delay P leaf now also runs the TX-depth search and emits TX depth 0/1 (InterRerankInput.txSearch + InterRerankResult.candTxDepth; evaluateLossy8 depth 1 = four TX_32X32 luma TUs; chooseInterCandidate loops 0..(txSearch?1:0) with cellTxSizeBits at the chosen depth and keeps the cheaper RDCOST option; driver sets rrIn.txSearch=1 and copies candTxDepth to blk.block_mi.tx_depth/F1FrameDecision.txDepth; depth-1 8-bit luma TU chain in encodeFrameInterZeroMvChromaQ; chroma TX_32X32 TUs unchanged), and its 8-bit deblock txDepth grid follows the signalled block; lossless qindex == 0 keeps TX depth 0. SLICE 8 (2026-12-31): lossless qindex == 0 low-delay P now decides skip on the real planes with the reference fullCost lossless arms (coded residual: fastLumaRate + fastChromaRate + WHT coefficient bits + skipFacBits[0][0], skip=0; zero-coefficient block: fastLumaRate + fastChromaRate + skipFacBits[0][1], skip=1; TX-size bits are 0 at lossless; the lossless-segment gate forbids skipping a coded residual) and the lossless emitters honour it (encodeFrameInterQ no longer forces carrySkip=0 at qindex 0; encodeHbd10InterLeaf / encodeFrameInterZeroMvChromaQ / encodeFrameInterZeroMvChromaHbd10Q write skip=1 and skip their WHT loops, recon = prediction; lossless TX depth stays 0). SLICE 9 (2026-12-31): one-pass CBR (--bitrate, min/max QP) now covers 10-bit and 12-bit sessions as well as 8-bit: the 8-bit-only create refusal is removed, the l15 pick entries already take the session bit depth, and the HBD low-delay P 8-bit-downshifted proxy keeps the fixed-qp proxy lambda lowDelayPFullLambda(frameQIdx) (the 8-bit path consumes the pick's MD lambda), so an HBD CBR stream equals the fixed-qp stream at the picked qindex (byte-identical for keyframes and low-delay P at 1 Mbps where the pick is the qindex-16 floor; 10-bit 4:2:0 keyframe at 50 kbps equals --qp 93). CLI help text updated. P4-12e remains the CRF design label; CRF stays refused and two-pass (P4-12f) stays deferred. SLICE 10 (2026-12-31): one-pass CBR low-delay P now carries a stateful RC session across frames (l15_rc::CbrSession: rc_init once with the resolved CBR defaults under/over_shoot_pct 25 and 600/600/1000 ms buffers; per-frame pick reads the carried buffer level; cbrSessionPostEncode runs the reference postencodeUpdate + updateRcCounts with the frame's actual coded bits, out.size()*8); the stateless per-frame pick (each frame rebuilt rc state; low-delay P CBR equaled the fixed-qp stream at the picked q) is retired for low-delay P. Keyframe/all-intra CBR keeps the single stateless pick; keyframe CBR streams are byte-identical old vs new. Named deviation: actual bits are the emitted OBU bytes rather than ppcs->total_num_bits, no recode loop, forced single-reference LAST LD-CQP chain (no hierarchical mini-GoP). Fix-forwards in the same slice: CRF refusal message restored to the P4-12e design label; CLI help corrected for the 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframe and low-delay P surface, the searched low-delay P leaf, full filter coverage and tile grids. SLICE 11 (2026-12-31): the reference CBR tuning knobs (undershoot-pct / overshoot-pct / max-intra-bitrate-pct / max-inter-bitrate-pct) are wired through Av1GpuCfg (new undershoot_pct/overshoot_pct/max_intra_bitrate_pct/max_inter_bitrate_pct; 0 = unset -> reference defaults 25/25/300/0; CBR-only, ranges validated), l15 rc_wiring (trailing parameters on pickKeyframeQindexCbr / pickPframeQindexCbr / pickPframeQindexAndLambdaCbr and cbrSessionInit storing them in the carried RcConfig) and the CLI (--undershoot-pct/--overshoot-pct/--max-intra-bitrate-pct/--max-inter-bitrate-pct; usage 2 out of range / non-integer / without --bitrate). Defaults reproduce the P4-12h baseline sizes and explicit reference-default values are byte-identical. Named deviation: 0 is the unset sentinel, so the reference's explicit zero shoot percentage / zero max-intra disable cannot be expressed; tuning without --bitrate is refused rather than ignored. SLICE 12 (2026-12-31): frame-level global motion (reference ENC_MR gm_level 2, enc_mode_config.c:2555-2572: CORNERS correspondence, TRANSLATION..ROTZOOM) is wired into the production 8-bit 4:2:0/mono low-delay P multi-tile path on the square 2x2/4x4 tile grids (128x128, 256x256): setGmControlsLevel2; estimateGlobalMotion CORNERS correspondence/inlier buffers sized by num_frm_corners (reference global_me.c:344-353, 371); InterDecisionInput.gmPresetWmtype/gmPresetWmmat seeds the GLOBALMV injection and wm[0] carrier; FrameConfig.refGmWmtype/refGmWmmat feeds pcs->ref_global_motion so the header delta is written against the reference picture's stored model; LowDelayPEncoder keeps prevSrcY (the reference source) and prevGm*; corners buffer on the heap (Release executables keep the default 1 MB stack). Named deviation: GM applies only on the 128x128/256x256 square grids; the 64x64 single-tile path, 4:4:4/4:2:2, HBD and non-square/non-power-of-two grids (192x128, 128x256) keep the identity model (the latter two measured GLOBALMV tile-prediction mismatches undiagnosed); the ME-SAD level gate uses the zero-motion frame SAD proxy. SLICE 13 (2026-12-31): fix-forward of P4-12j. The per-frame GM is accepted only when gr.field.wmtype == TRANSLATION (constant GLOBALMV MV; aom av1/common/mv.h gm_get_motion_vector lines 245-272) and only on the verified tile grids 2x2, 4x4, 4x2, 2x1 (128x128, 256x256, 256x128, 128x64); ROTZOOM/AFFINE results (decoder derives the MV/warp from the block's frame position, aom av1/common/mv.h gm_get_motion_vector lines 275-296, while tile decisions run at local origin: rotated 128x128 decoded wrong on 34,259 bytes) and the other grids (192x128, 128x256, 64x128, 320x192, 384x256: measured tile mismatches) keep the identity model. 256x128 and 128x64 now carry translation GM. SLICE 14 (2026-12-31): the restoration pass-2 low-delay P re-decision now sets the same frame-level GM preset as pass 1 (F1FrameDecision gains pass2GmApplied/pass2Mode; pre-fix pass 2 re-decided under identity GM and chose mode 16 vs GLOBALMV 15). Extending GM to the 8-bit 4:4:4/4:2:2 searched leaf was explored and reverted at P4-12l (both decoders rejected the changed streams); P4-12m diagnosed it (a GM header makes the decoder fill empty nearest/near MV slots with the global MV, aom mvref_common.c lines 776-784, while the encoder gridAmvp stack was identity), seeds gmParams[LAST] from the explicit frame-level preset in gridAmvp, enables the 8-bit 4:4:4/4:2:2 proxy preset and verified-grid GM block, and reports gmApplied/gmWmtype/gmWmmat for 4:4:4/4:2:2. Both decoders accept all 16 probe_ldp_gm_444 cases. P4-12n extends frame-level TRANSLATION GM to HBD (10/12-bit) low-delay P on the verified grids for 4:2:0/mono and 4:4:4/4:2:2: the model is estimated on the downshifted 8-bit luma of the current vs previous source, preset into both 8-bit proxy decisions, written in the HBD header with the refGm delta chain, reported on F1FrameDecision and kept in prevSrcY/prevGm* at end of frame; the HBD re-rank keeps the trace candidate at the global MV. Both decoders accept all 23 probe_ldp_gm_hbd cases (10/12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4/4:2:2, restoration variants; static, rotated and 192x128 unchanged). HBD GM was limited to the verified grids at P4-12n. P4-12o removes the gmGridVerified restriction in both lowDelayPEncodeMultiTile (8-bit) and lowDelayPEncodeFrame10 (HBD): the earlier out-of-scope grid mismatches were the P4-12m ref-MV stack bug, so every 64x64 tile grid (1x1 through 6x4, including 192x128 3x2, 128x256 2x4, 64x128 1x2, 320x192 5x3, 384x256 6x4) now carries TRANSLATION GM for 8-bit and HBD 4:2:0/mono/4:4:4/4:2:2; both decoders accept all expanded probe cases (14 8-bit 420, 22 4:4:4/4:2:2, 30 HBD, 5 restoration) and static/rotated/ROTZOOM stay identity. ROTZOOM/AFFINE remained identity until P4-12p. P4-12p accepts ROTZOOM on the 8-bit 4:2:0/mono low-delay P multi-tile path when the warped footprint of every 64x64 tile stays inside the tile's 128-px padded reference window: each tile decision gets a TRANSLATION preset at the tile-centre global MV (the decoder's GLOBALMV MV for the block position, gm_get_motion_vector_enc formula), every leaf is coded GLOBALMV, and the emission predicts through the warp with the frame ROTZOOM model in the tile window's coordinates (encodeFrameInterQ trailing gmBorder: window-base reference pointers, block origin 128, 320x320 frame dims, destination-origin override with the recon base unchanged); the frame header carries the frame-coordinate model (gmWmtype 2) quantized to the transmitted precision (translation >> 10, alpha >> 1) and spells out the identity reference model {0,0,1<<16,0,0,1<<16} for the header delta (zeros desynced the ROTZOOM header). AFFINE is not produced by the gm_level 2 estimator; 4:4:4/4:2:2 kept identity for nontranslational estimates until P4-12q. P4-12q extends ROTZOOM to the 8-bit 4:4:4/4:2:2 low-delay P leaf: the 4:2:0 proxy decision keeps the TRANSLATION preset at the tile-centre global MV, every leaf is emitted GLOBALMV with the window model, and the emission predicts through the warp on the real 4:4:4/4:2:2 planes via pipeline::predictGmWarpWindowQ8 (src/l6_pipeline/gm_warp_window.cpp/.h: l17 av1WarpPlane on Y/U/V with the window base pointers, window model and real subsampling; the adapter warp arm is 4:2:0-only), bypassing the real-plane candidate re-rank on ROTZOOM frames (skip=0, tx_depth=0 emitted). The large EcFrameContext frame-start snapshot and per-tile working contexts in both low-delay P multi-tile paths now live in heap vectors (the extra locals tipped the Release 1 MB stack; Debug ASan passed and Release l19 aborted with stack overflow; the heap fix restored both and the 4:2:0/HBD probe bytes are unchanged). P4-12r extends ROTZOOM to the 10/12-bit low-delay P multi-tile path (4:2:0, mono, 4:4:4 and 4:2:2): acceptance and header quantization mirror the 8-bit path (ldpGmRotzoomFits, translation >> 10, alpha >> 1, signed subexp bounds, gmBorder = kF1Border = 128), the 8-bit downshifted proxy decision keeps the TRANSLATION preset at the tile-centre global MV, the HBD real-plane re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0 emitted), every leaf is GLOBALMV at the tile-centre MV with the window model, and pass-1/restoration pass-2 emission pass gmBorder. The warp runs on the real uint16 planes through pipeline::predictGmWarpWindowHbd and the new l17 native 16-bit twin highbdWarpPlane16 (src/l17_inter/warped_motion.h/.cpp: same arithmetic and ROTZOOM expansion/shear terms as highbdWarpPlane but over plain uint16 reference planes; NAMED DEVIATION - the reference highbd warp reads the packed 8+2-bit form, which only holds 10-bit samples, so the twin is what enables 12-bit ROTZOOM). inter_rate_bridge's buildDefaultInterRateTables now zeroes the heap InterRateTables in place with std::memset(out, 0, sizeof(*out)); the old `*out = InterRateTables{}` materialized an ~850 KB stack temporary (measured frame 849,728 B) that tripped the Release 1 MB stack in the HBD re-rank chain once the driver frame grew (the frame is now below 2 KB; emitted bits unchanged). P4-12s removes the forced skip=0/tx_depth=0 on ROTZOOM leaves: the real-plane re-rank now predicts the single eligible GLOBALMV single-reference candidate through the windowed warp on the real planes (8-bit: new pipeline::predictGmWarpWindowQ8Raw; HBD: pipeline::predictGmWarpWindowHbd) and runs the existing skip option / luma TX-depth 0/1 / lossless WHT scoring on that prediction, so ROTZOOM leaves decide skip and TX depth on the real planes like translation frames. InterRerankInput/InterHbdRerankInput gained gmBorder/gmWmtype/gmWmmat[6]; evaluateCandidate8/evaluateHbdCandidate restrict the gmBorder > 0 path to the GLOBALMV single-reference candidate (mode 15, refFrame[0] == LAST, no compound/motion-mode) and keep the adapter path for every other caller; the driver's three ROTZOOM re-rank sites pass ldpGmRotzoomWindowModel and keep the leaf GLOBALMV at the tile-centre MV with the window model after the winner is copied (no-GLOBALMV fallback keeps the old forced skip=0/tx_depth=0); restoration pass-2 re-emits tileDecisions with the chosen skip/tx. Rotated streams are larger than the forced P4-12q/P4-12r output because the skipped real-plane search had suppressed the TX-depth/skip options (8-bit 4:4:4 8,007 -> 28,421 B at 128x128; HBD 10-bit 4:2:0 25,169 -> 45,662 B) and remain below the identity-GM baselines (31,299 B; 50,620 B). The estimated-GM 2x2 artifact grid driver keeps its pre-P4-12m stack behaviour (committed dtrace5 golden). Still open: TX types stay DCT_DCT only (reduced TX set; txtLevel 0), TX depth 2 is outside the ENC_MR inter class cap, both 4:4:4/4:2:2 leaves' candidate sets still come from the 8-bit-downshifted 4:2:0-proxy decision, and the candidate set, ME/injection and trace-producing 8-bit full-RD stage still run 8-bit, so the full reference-shaped HBD/full-RD decision remains open.
- P4-12u (2026-12-31) wires switchable interpolation filter search (IFS_MDS0) into the production 8-bit 4:2:0/mono low-delay P multi-tile leaf (pass-1 and restoration pass-2). The reference ENC_MR arm sets interpolation_filter = SWITCHABLE and IFS level 2; this port now signals the switchable P-frame header when frame-level GM is off (gmBorder == 0) and writes the per-block switchable filter symbol via the existing l7 writeMbInterpFilter after the mode/MV suffix (identity GM default; isInterpNeeded drops the symbol for nontranslation GLOBALMV leaves). ROTZOOM frames (gmBorder > 0) keep interpolation_filter = 0: their windowed warp prediction does not read the interpolation filter; 4:4:4/4:2:2 and 10/12-bit low-delay P leaves and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR and emit no filter symbol. enable_dual_filter stays 0 (the decided pack is used in both directions). Still open: IFS on ROTZOOM, 4:4:4/4:2:2, HBD and the legacy 64x64 path; TX types stay DCT_DCT only (multi-type TXT search not wired).
- P4-12v (2026-12-31) extends switchable interpolation filter search (IFS_MDS0) to the real 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit multi-tile P header now signals interpolation_filter = SWITCHABLE whenever frame-level GM is off (gmBorder == 0), for 4:2:0/mono and 4:4:4/4:2:2. For 4:4:4/4:2:2 the proxy decision enables IFS on the real 64x64 luma plus the 4:2:0 chroma proxy (named deviation: the decision chroma geometry is the 4:2:0 proxy); the real-plane re-rank (chooseInterCandidate) predicts each candidate with its decided pack through the real-format adapter and scores skip/TX depth on the real planes; encodeFrameInterZeroMvChromaQ writes the per-leaf write_mb_interp_filter symbol on both pass-1 and restoration pass-2 (identity GM default; isInterpNeeded drops the symbol for nontranslation GLOBALMV leaves). ROTZOOM frames (gmBorder > 0), 10/12-bit low-delay P and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR and write no filter symbol. enable_dual_filter stays 0. With IFS on, the P4-12m 4:2:2 real-plane re-rank picks NEWMV at MV (30,16) with EIGHTTAP_SMOOTH (pack 0x10001) instead of the global-MV candidate while the frame-level GM model is still applied (gmApplied 1, gmWmtype 1); 4:4:4 keeps NEARESTMV at (32,16) with pack 0. Still open: IFS on ROTZOOM, HBD and the legacy 64x64 path; full-resolution 4:4:4/4:2:2 chroma decision; TX types stay DCT_DCT only.
- P4-12w (2026-12-31) extends switchable interpolation filter search (IFS_MDS0) to the HBD (10/12-bit) low-delay P multi-tile leaf for 4:2:0/mono and 4:4:4/4:2:2. Both HBD proxy decisions (8-bit downshifted 4:2:0/mono; real luma + 4:2:0 chroma proxy for 4:4:4/4:2:2) enable IFS when gmBorder == 0. The HBD re-rank (evaluateHbdCandidate) already predicts each candidate with its decided pack through the 16-bit adapter (highbd convolve with the filter pack) and scores it on the real HBD planes; the HBD frame header signals interpolation_filter = SWITCHABLE (4) when gmBorder == 0; encodeHbd10InterLeaf (4:2:0/mono) and encodeFrameInterZeroMvChromaHbd10Q (4:4:4/4:2:2), on both pass-1 and restoration pass-2, now pass the SWITCHABLE mode, the decided pack and the LAST-slot GM model to writeSearchedInterLeafSymbols. ROTZOOM frames (gmBorder > 0) and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR and write no filter symbol. Named deviation unchanged: the HBD IFS search runs on the 8-bit downshifted proxy (4:2:0 proxy chroma geometry for 4:4:4/4:2:2); the real HBD re-rank scores each candidate with its decided pack. enable_dual_filter stays 0. Still open: IFS on ROTZOOM and the legacy 64x64 plain path; full reference-shaped HBD full-RD decision; TX types stay DCT_DCT only.
- P3-6d (2026-12-31) wires multi-type transform search (TXT) into the production 8-bit 4:2:0/mono low-delay P multi-tile leaf (pass-1 decision and restoration pass-2 re-decision). The P3-6b DCT-only fold is replaced by the full `tx_type_search` port in `src/l6_pipeline/md_core.cpp` (`getTxTypeGroup`, `kTxTypeGroup`, `txTypeSearch`, per-tx-type scratch via `copyTxtData`); the ENC_MR cell's `reduced_tx_set = 1` inter ext-tx set for TX_32X32 is DCT_IDTX, so the TX_32X32 TUs (depth 1; the inter TX-depth class caps 64x64 at depth 1) evaluate DCT_DCT and IDTX per TU under the TXT rate-cost threshold (`txtRateCostTh = 250`: the tx-type symbol RDCOST x 1000 must not exceed 250x the DCT_DCT cost), the 15% inter SATD early exit and the coefficient/distortion early-exit thresholds; TX_64X64 (depth 0) remains DCT_DCT. `InterDecisionInput::enableTxt` (default 0) gates the search; keyframes/intra, the pinned legacy 64x64 path, the 8/10/12-bit 4:4:4/4:2:2 leaves, the HBD 4:2:0/mono leaf and every other caller keep the DCT_DCT-only fold. For inter blocks the decoder derives the chroma transform type from the luma TU0 type (`av1_get_tx_type`); the decision carries it as `blk.tx_type_uv` and the carried emission (writeBlockCoeffs chroma) and recon (invTxfm2dAdd32x32 chroma) use it; luma TUs write their own tx-type symbol per coded TU. Named limits/deviation: TXT is wired only on this leaf; non-reduced tx sets (DTT9/ALL16 and the V/H 1D DCT types), intra TXT, the ac_bias/psy and tune_ssim arms and `update_skip_ctx_dc_sign_ctx` stay parked/documented no-ops in the pinned build; the forward transform in the MD is the landed N2 estimate (`estimateTransformN2`) for all TX types, including IDTX. Still open: TXT on the other low-delay P leaves, keyframes/intra, and the full non-reduced-set surface.
- P3-6e (2026-12-31) extends multi-type transform search (TXT) to the 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf. The proxy decision keeps its DCT-only fold; the real-plane 8-bit re-rank (`evaluateLossy8` in `src/l6_pipeline/inter_decision.cpp`) now searches DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls: the tx-type symbol rate gate (`transformTypeRateEstimation`; RDCOST(lambda, tx_type_rate, 0) * 1000 must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit ((satd - best_satd) * 100 > best_satd * 15), rejection of a non-DCT type with eob 0, and a strict RDCOST comparison in which the IDTX symbol rate joins the non-skip rate (`txTypeBits`); the distortion is the re-rank's raw reconstruction SSE and the lambda is the re-rank's `fullLambda` (the re-rank's own scaling; the full-RD `SSE << 4` scaling is not used here - named deviation). `InterRerankInput::txtSearch` gates the search and `InterRerankResult::candTxType` reports the chosen luma types in txOrg raster order; the driver copies them to `blk.tx_type[0..3]` and `blk.tx_type_uv` (chroma TU0 = luma TU0 type). `encodeFrameInterZeroMvChromaQ` (`src/l6_pipeline/pipeline.cpp`) now forward-transforms, quantizes, writes (per-TU tx-type symbol) and inverse-transforms each depth-1 luma TU with `searchedDecision->tx_type[ti]`; TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the pinned legacy 64x64 path, the HBD leaves and the proxy decision remain DCT_DCT. Inter chroma follows the luma transform type at the chroma TU's origin (`av1_get_tx_type`: luma tx_type_map at the subsampled origin): 4:4:4 chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to luma TU0..TU3; in 4:2:2 the chroma TU at (0,32) maps to luma TU2 at (0,32). This per-chroma-TU mapping is decoder-faithful and is a named refinement over the single luma-TU0 `transform_type_uv` of the full-RD path; the decoder probe's chroma-mapping mutation shows it is load-bearing (forcing luma TU0 for every chroma TU breaks exactly the three mixed-TU streams). Restoration pass-2 for 4:4:4/4:2:2 reuses the pass-1 decided block, so it emits the same TXT types the restoration drive filtered. Named limits: TXT runs only under reduced_tx_set = 1 on the two 8-bit low-delay P leaves (4:2:0/mono full-RD; 4:4:4/4:2:2 real-plane re-rank) and on TX_32X32 depth-1 TUs; TX_64X64, HBD leaves, keyframes/intra and the legacy 64x64 path stay DCT_DCT; non-reduced tx sets, intra TXT and the ssim/ac_bias/update_skip_ctx arms remain parked/documented no-ops.
- P3-6f (2026-12-31) extends multi-type transform search (TXT) to the HBD (10/12-bit) 4:2:0/mono low-delay P multi-tile leaf. The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`evaluateHbdLossy` in `src/l6_pipeline/inter_decision.cpp`) now searches DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls: the tx-type symbol rate gate (`transformTypeRateEstimation`; RDCOST(lambda, tx_type_rate, 0) * 1000 must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit ((satd - best_satd) * 100 > best_satd * 15), rejection of a non-DCT type with eob 0, and a strict RDCOST comparison in which the IDTX symbol rate joins the non-skip rate (`txTypeBits`); the HBD transform chain is `highbdFwdTxfmHb` / `quantizeFpHb` (default 32x32 scan, shared by DCT_DCT and IDTX) / `invTxfm2dAddHb32x32`, the distortion is the HBD raw reconstruction SSE and the lambda is the HBD re-rank's `fullLambdaHbd` (the re-rank's own scaling; the full-RD `SSE << 4` scaling is not used - named deviation). `InterHbdRerankInput::txtSearch` gates the search; only the HBD 4:2:0/mono leaf sets it (the HBD 4:4:4/4:2:2 re-rank and emitter stay DCT_DCT and byte-identical). `InterHbdRerankResult::candHbdTxType` reports the chosen luma types in txOrg raster order; the driver copies them into `blk.tx_type[0..3]` and `blk.tx_type_uv` (the single 4:2:0 chroma TU at (0,0) follows luma TU0; mono sets tx_type_uv 0). `encodeHbd10InterLeaf` (`src/l6_pipeline/pipeline.cpp`) forward-transforms, quantizes, writes (per-TU tx-type symbol) and inverse-transforms each depth-1 luma TU with `blk.tx_type[ti]` and each 4:2:0 chroma TU with `blk.tx_type_uv`; TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path and the proxy decision remain DCT_DCT. Restoration pass-2 reuses the pass-1 decided block, so it emits the same TXT types the restoration drive filtered. Named limits: TXT runs only under reduced_tx_set = 1 on depth-1 TX_32X32 TUs; the HBD 4:4:4/4:2:2 leaves, keyframes/intra and the legacy 64x64 path stay DCT_DCT; non-reduced tx sets, intra TXT and the ssim/ac_bias/update_skip_ctx arms remain parked/documented no-ops.
- P3-6g (2026-12-31) extends multi-type transform search (TXT) to the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`evaluateHbdLossy` in `src/l6_pipeline/inter_decision.cpp`, shared with P3-6f) searches DCT_DCT and IDTX for each lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls (tx-type symbol rate gate 250, 15% inter SATD early exit, non-DCT eob 0 rejected, strict RDCOST with the IDTX symbol rate in the non-skip rate); the transform chain is `highbdFwdTxfmHb` / `quantizeFpHb` / `invTxfm2dAddHb32x32`, the distortion is the HBD raw reconstruction SSE and the lambda is the HBD re-rank's `fullLambdaHbd` (the re-rank's own scaling; not the full-RD `SSE << 4` scaling - named deviation). `InterHbdRerankInput::txtSearch` is now set on both HBD re-rank leaves (4:2:0/mono and 4:4:4/4:2:2). The driver copies `InterHbdRerankResult::candHbdTxType` into `blk.tx_type[0..3]` and `blk.tx_type_uv` and reports `txTypeY`/`txTypeUv` plus `txTypeYTu[4]`/`txTypeUvTu[4]` (4:4:4 per-TU 1:1; 4:2:2 UvTu[0] = luma TU0 and UvTu[1] = luma TU2). `encodeFrameInterZeroMvChromaHbd10Q` (`src/l6_pipeline/pipeline.cpp`) uses `searchedDecision->tx_type[ti]` for each depth-1 luma TU's `TxfmParamHb.txType`, `writeBlockCoeffs` (per-TU tx-type symbol) and `invTxfm2dAddHb32x32`, and the luma type at the chroma TU origin for each chroma TU (av1_get_tx_type: 4:4:4 chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to luma TU0..TU3; 4:2:2 chroma TU0 (0,0) maps to luma TU0 and chroma TU1 (0,32) maps to luma TU2 at (0,32)). TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path and the non-searched path remain DCT_DCT. Restoration pass-2 reuses the pass-1 decided block, so it emits the same TXT types the restoration drive filtered. Named limits: TXT runs only under reduced_tx_set = 1 on depth-1 TX_32X32 TUs; keyframes/intra and the legacy 64x64 path stay DCT_DCT; non-reduced tx sets, intra TXT and the ssim/ac_bias/update_skip_ctx arms remain parked/documented no-ops.
- P3-7a (2026-12-31) adds intra multi-type transform search (TXT) on the 8-bit keyframe 16x16 and 8x8 lossy luma leaves. `encodeKeyframeGridLeaf16` (TX_16X16) and `encodeKeyframeGridLeaf8` (TX_8X8) call `chooseIntraLumaTxt<B>` (`src/l6_pipeline/pipeline.cpp`) instead of fixed DCT_DCT; the search mirrors the reference `tx_type_search` for `reduced_tx_set = 1`, `is_inter = 0` and allintra ENC_MR `txt_level = 2`: the DTT4_IDTX set `{DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX}` in reference group order, `satd_early_exit_th_intra = 20` with `satd_th_q_weight = 1` and the qp scaling off at ENC_MR, `txt_rate_cost_th = 250` against `dct_dct_cost`, rejection of a non-DCT type with eob 0, the early distortion prune and strict RDCOST (ties keep DCT_DCT). MD stage 3 has spatial SSE on for all-intra (`spatial_sse_full_loop_level = 3`), so the distortion is the TU reconstruction SSE `<< 4`; the rate is `txbEstimateCoeffBits` over the frame-start default keyframe tables built by `buildDefaultInterRateTables` (`mds_fast_coeff_est_level = 1`, subres step 0) and includes the tx-type estimate; the pre-transform gate uses `transformTypeRateEstimation`; the full lambda is `rdliteLambda` (the reference 8-bit KEY_FRAME RD multiplier: 29,748 at qindex 100). The reference's tx-type table is used as-is: the TX_8X8 reduced DTT4_IDTX rate row is not populated (`use_intra_ext_tx_for_txsize[2][TX_8X8] = 0`), so its tx-type estimate is 0 as in the reference. The chosen type drives `writeBlockCoeffs` (per-luma-TU tx-type symbol; `is_inter = 0` selects the intra tx-type CDF row), the inverse transform and the reconstruction. `KeyframeGridCtx` carries the `txtTables`/`txtLambda` state and `initKeyframeTxt` runs in both `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` (single-tile, multi-tile and all-intra multi-frame keyframes). Keyframe chroma stays DCT_DCT (UV_DC_PRED derives DCT_DCT and chroma emits no tx-type symbol); 64x64 leaves (TX_64X64 DCTONLY), lossless qindex 0, HBD keyframe leaves, the low-delay P leaves and the legacy 64x64 path are unchanged. TDD: 4 new l6 tests in `test_p4_3_keyframe_grid.cpp` (128x96 4:2:0 leaf16 corner-impulse IDTX and smooth-cosine DCT; 72x72 mono leaf8 corner-impulse IDTX and smooth-cosine DCT). RED 4 cases / 880 assertions, 2 passed / 2 failed, 878 passed / 2 failed assertions (the two corner-impulse tests: `types[2]` 0 vs 9 at leaf16 and `types[1]` 0 vs 9 at leaf8; both smooth controls passed); GREEN 4 cases / 880 assertions; full l6 586/586, 1,500,371 (was 582/582, 1,499,137); all-DCT candidate mutation fails exactly the two impulse tests (2 passed / 2 failed, 878/880). probe_p3_7a.py 19/19 decoder-verified cases (128x96 C420/C444/C422/Cmono 102/101/100/95 -> 74/72/72/66 B; 72x72 C420/C444/C422/Cmono 91/89/89/83 -> 76/74/74/69 B; 2x1 tile 114 -> 86 B and 113 -> 85 B; full filters 114 -> 87 B; smooth, 128x128 and HBD controls byte-identical). Named limits: TXT runs only under reduced_tx_set = 1 on the 8-bit keyframe TX_16X16/TX_8X8 lossy luma leaves; keyframe 64x64 leaves, HBD keyframe leaves, keyframe chroma and the legacy 64x64 path stay DCT_DCT; non-reduced tx sets, keyframe intra mode search and the ssim/ac_bias/update_skip_ctx arms remain parked/documented no-ops.
- P3-7b (2026-12-31) extends intra multi-type transform search (TXT) to the HBD (10/12-bit) keyframe 16x16 and 8x8 lossy luma leaves. `encodeFrameKeyframeGridHbd10Q` (`src/l6_pipeline/pipeline.cpp`) builds the frame-start default keyframe rate tables and the HBD keyframe full lambda once (`keyframeHbdLambda`, the reference `full_lambda_md[1]`: 10-bit KEY_FRAME RD multiplier times 16; `lambda_weight` 0 and `lambda_scale_factor[KF]` 128 at allintra ENC_MR, temporal layer 0), and its `leaf16` (TX_16X16) and `leaf8` (TX_8X8) lossy luma paths call `chooseIntraLumaTxtHb<16/8>` instead of fixed DCT_DCT. The search follows the P3-7a reference controls: allintra ENC_MR `txt_level = 2`, DTT4_IDTX set `{DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX}` in reference group order, rate gate 250 against `dct_dct_cost`, fixed 20% intra SATD early exit (`satd_th_q_weight = 1`, qp scaling off at ENC_MR), non-DCT eob 0 rejected, early distortion prune, strict RDCOST. On the HBD chain the forward transform is `highbdFwdTxfmHb` with the chosen type (`TxfmParamHb` TX_16X16/TX_8X8, bd, isHbd 1), quantization is `quantizeFpHb` (log scale 0), the inverse is `invTxfm2dAddHb` and the distortion is the HBD reconstruction SSE `<< 4`; the rate is `txbEstimateCoeffBits` over the same default keyframe tables and the pre-transform gate uses `transformTypeRateEstimation`; the reference TX_8X8 reduced DTT4_IDTX rate row is 0. The chosen type drives the luma `writeBlockCoeffs` tx-type symbol, the inverse HBD transform and the reconstruction. Keyframe chroma stays DCT_DCT (UV_DC_PRED derives DCT_DCT); 64x64 leaves (TX_64X64 DCTONLY, HBD included), lossless q0, the 8-bit keyframe leaves, the low-delay P leaves and the legacy 64x64 path are unchanged. TDD: 4 new l6 tests in `test_p4_10_hbd.cpp` (16x16 4:2:0 and 8x8 mono, corner-impulse IDTX plus smooth-cosine DCT controls; a compact read-back of the forced partition chain, luma tx-type symbol and 16x16 4:2:0 chroma, with CDF equality and tile consumption checks). RED 4 cases / 66 assertions, 2 passed / 2 failed, 64 passed / 2 failed assertions (the two corner-impulse tests fail on tx type 0 vs 9; both smooth controls pass); GREEN 4 cases / 66 assertions; full l6 590/590, 1,500,437 (was 586/586, 1,500,371); all-DCT HBD candidate mutation fails exactly the two impulse tests (2 passed / 2 failed, 64/66). probe_p3_7b.py 26/26 decoder-verified cases (128x96 leaf16 C420p10 102 -> 74 B, SSE 66,293 -> 361; C420p12 102 -> 74 B, SSE 1,011,742 -> 6,889; C444p10 101 -> 72 B; C444p12 103 -> 74 B; C422p10 102 -> 74 B; C422p12 102 -> 74 B; Cmono10 95 -> 66 B; Cmono12 95 -> 66 B; 72x72 leaf8 C420p10 92 -> 76 B, SSE 19,275 -> 361; C420p12 92 -> 76 B, SSE 296,102 -> 7,056; C444p10 90 -> 74 B; C444p12 92 -> 76 B; C422p10 92 -> 76 B; C422p12 92 -> 76 B; Cmono10 84 -> 69 B; Cmono12 84 -> 69 B; 2x1 tile C420p10 114 -> 86 B, C444p12 115 -> 87 B; full filters C420p10 116 -> 87 B, C444p12 116 -> 88 B; smooth, 128x128 and 8-bit controls byte-identical). Named limits: TXT runs only under reduced_tx_set = 1 on the 8-bit and HBD keyframe TX_16X16/TX_8X8 lossy luma leaves; keyframe 64x64 leaves (HBD included), keyframe chroma and the legacy 64x64 path stay DCT_DCT; non-reduced tx sets, keyframe intra mode search and the ssim/ac_bias/update_skip_ctx arms remain parked/documented no-ops.
- P3-8a (2026-12-31) adds intra luma mode search to the 8-bit keyframe 8x8 lossy leaves. `encodeKeyframeGridLeaf8` (`src/l6_pipeline/pipeline.cpp`) now calls `chooseIntraLumaMode8` instead of fixed DC_PRED: the 13 luma modes (DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED, D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED) with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED at BLOCK_8X8). Each candidate builds the predictor from the reconstructed neighbours and their decided modes (`intra::NeighborContext` above/left), runs the P3-7a TXT search on the luma TU through `chooseIntraLumaTxt<8>` with `lumaMode = candidate` (the tx-type rate row and symbol CDF follow the candidate mode; optional coeff-bits/SSE outputs), and is scored with `RDCOST(keyframe lambda, me.yModeFacBits[topCtx][leftCtx][mode] + me.angleDeltaFacBits[mode - V_PRED][delta + 3] for directional modes + filterIntraCost8 for DC + coefficient/tx-type bits, reconstruction SSE << 4)`. `initKeyframeTxt` computes `filterIntraCost8` from the default `filter_intra_cdfs[BLOCK_8X8]`; `KeyframeGridCtx` carries per-mi `modeAbove`/`modeLeft` arrays (reset per tile) and leaf64/leaf16 read the actual neighbour modes for their predictor context and `getKfYModeCtx` while recording DC. The chosen mode and angle drive `writeKfLumaMode`, the predictor and reconstruction, the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row (`writeUvMode(..., luma_mode, UV_DC_PRED)`), the filter-intra flag (written only for DC_PRED) and the neighbour mode state for later leaves. Only geometries with 8x8 leaves (dimension residues 8 or 24 mod 64) change; no committed artifact has 8x8 leaves; HBD 72x72 and keyframe 16x16/64x64 leaves keep DC_PRED. TDD: 2 new l6 tests in `test_p4_3_keyframe_grid.cpp` (72x72 mono V-copy and H-copy patterns at leaf 17 (64,64), with the 64x64/8x8 neighbour contrast making PAETH/DC wrong), read-back oracle extended for mode/angle, neighbour mode contexts, mode-indexed UV CDF row and conditional filter-intra flag: RED 2 cases, 244 assertions, 240 passed / 4 failed - modes 0 vs V_PRED (1) and angle 0 vs 3, modes 0 vs H_PRED (2) and angle 0 vs 3; the leaf 0 DC checks pass; GREEN 2 cases / 212 assertions; full l6 592/592, 1,500,318 (was 590/590, 1,500,437); DC-only mode-loop mutation fails exactly the two tests (0 passed / 2 failed, 240/244). probe_p3_8a.py 12/12 decoder-verified cases (72x72 V/H patterns Cmono 98 -> 83 B, C420 106 -> 92 B, C444/C422 104 -> 90 B, reconstruction unchanged; 72x72 C420 cosine 78 B changed mode with the same recon; 128x96 leaf16, 128x128 and HBD 72x72 leaf8 controls byte-identical). No committed artifact changed; conformance matrix PASS 72 / FAIL 0 / SKIP 0. Named limits: mode search runs only on the 8-bit keyframe 8x8 lossy leaves; keyframe 16x16/64x64 leaves and HBD keyframe leaves stay DC_PRED; non-reduced tx sets, keyframe chroma modes (UV_DC_PRED), ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops.
- P3-8b (2026-12-31) extends intra luma mode search to the 8-bit keyframe 16x16 lossy leaves. `encodeKeyframeGridLeaf16` now calls `chooseIntraLumaMode<16>` (the P3-8a 8x8 search templated over B) instead of fixed DC_PRED: the 13 luma modes with the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED at BLOCK_16X16), each candidate predicting from the reconstructed above/left edges, above-left corner and decided neighbour modes, running `chooseIntraLumaTxt<16>` with `lumaMode = candidate`, and scored with `RDCOST(keyframe lambda, yModeFacBits + angleDeltaFacBits + filterIntraCost16 (DC only) + coefficient/tx-type bits, SSE << 4)`. `KeyframeGridCtx` gains `filterIntraCost16` (from default `filter_intra_cdfs[BLOCK_16X16]`) and `tileX1`/`tileY1`; `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` mirror the reference `svt_aom_intra_has_top_right`/`svt_aom_intra_has_bottom_left` tables and the 8x8/16x16 leaves pass nTopRightPx/nBottomLeftPx and gather the extra reference pixels, fixing the directional predictors' above-right edge (a first probe of 176x144 showed 2,610 luma byte mismatches vs the decoders in the 16x16 leaf row; fixed: 17/17 PROBE_OK). The chosen mode/angle drive `writeKfLumaMode(BLOCK_16X16)`, predictor/reconstruction, luma `writeBlockCoeffs` `intra_dir`, UV mode CDF row (`writeUvMode(..., luma_mode, UV_DC_PRED)`) and filter-intra flag; per-mi mode contexts cover the 4x4 mi span. Bitstream change: 8-bit keyframes with 16x16 leaves (dimension residues 16/48 mod 64); committed artifacts `structural_keyframe_176x144.obu` (7309 -> 7120 B) and `structural_keyframe_1280x720.obu` (241198 -> 239449 B) plus their recon raws re-baselined from the committed CLI grid fixture; other committed artifacts unchanged. TDD: 2 new l6 tests (128x96 4:2:0 V/H-copy at leaf 3 (16,64)): RED 2 cases failed (modes/angles), GREEN full l6 594/594, 1,500,186; DC-only mutation fails exactly the two tests; probe_p3_8b.py 17/17; conformance matrix PASS 72 / FAIL 0 / SKIP 0; 16 legacy probes ALL_OK; Release CTest 25/25 in 285.07 s, Debug ASan CTest 25/25 in 1202.61 s; GATE unchanged; FATE PASS 32 / FAIL 0. Limits: mode search on the 8-bit keyframe 16x16 and 8x8 lossy leaves only; keyframe 64x64 leaves, HBD keyframe leaves, keyframe chroma (UV_DC_PRED), lossless leaves and the legacy 64x64 path stay DC_PRED; non-reduced tx sets, filter-intra/CFL search, ssim/ac_bias and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops.
- Low-delay P supports grids of 64x64 tiles up to 128 tiles (8-bit 4:2:0 or monochrome; e.g.
128x128, 128x64, 64x128), level 0..63, SPS max within single-tile limits; as of 2026-12-29 qp 0..255 and any positive fps are accepted (P-frame lambda derives from qp; at q100 it remains 33,847).
- Loop restoration is supported on single-frame keyframes, all-intra multi-frame and explicit multi-tile keyframes/all-intra grids, and on low-delay P, for 8-bit and 10-bit 4:2:0 or monochrome (2026-12-30); lossless frames accept the flag and bypass restoration (CDEF-4d R4b-11).
10-bit/12-bit restoration runs a full high-bit-depth search on the real bit-depth planes (highbd Wiener stats, highbd projection error, highbd SSE walker and highbd trial filtering, matching the reference's CONFIG_ENABLE_HIGH_BIT_DEPTH=1 build) and applies the selected coefficients through production highbd restoration filtering.
For monochrome, `encodeRestorationMode` writes one plane (`av1_num_planes(cm) == 1`), matching AV1 spec section 5.9.20 and the dav1d/libaom decoders; the pinned SVT reference hardcodes 3 because its restoration path does not support monochrome.
- Deblock and CDEF support 8-bit and 10-bit 4:2:0 or monochrome single-frame keyframes, all-intra multi-frame and low-delay P (low-delay P uses its 64x64 tile grid), single-tile and explicit multi-tile, including the full deblock -> CDEF -> restoration chain (2026-12-30; 10-bit low-delay P wired by CDEF-4d R4b-10); lossless frames accept the flags and bypass deblock/CDEF/restoration (CDEF-4d R4b-11).
- 8-bit and 10-bit 4:4:4 lossless and lossy single-tile and multi-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported, with deblock, CDEF and restoration wired for lossy 4:4:4 keyframes; both bit depths additionally support the generic partial-edge keyframe grid, with deblock wired there and CDEF/restoration still restricted to 64-multiple dimensions (4:4:4 slices 1-12, 2026-12-30). 8-bit and 10-bit 4:2:2 lossless and lossy keyframes cover the generic grid as single-tile and multi-tile keyframes (lossless BLOCK_8X16 chroma; lossy 64x64 leaves with two TX_32X32 chroma TUs and 16x16 leaves with one TX_8X16 chroma TU; deblock, CDEF and restoration wired on partial-edge lossy) and single/multi-tile keyframes at 64-multiple dims (deblock, CDEF and restoration wired there) (4:2:2 slices 1-10, 2026-12-30; PROFESSIONAL profile 2, subsampling 1/0, BLOCK_32X64/BLOCK_8X16 chroma blocks). CDEF and restoration are also wired on the generic partial-edge keyframe grid for 8/10-bit 4:2:0 and 4:4:4, and multi-tile keyframes cover the generic partial-edge grid for all three chroma formats at both bit depths (partial-edge CDEF, restoration and multi-tile slices, 2026-12-30). Keyframes accept 8x8 partial-edge leaves (lossless 8x8-leaf slice and 8x8 lossy-leaf slice, 2026-12-30): every width/height multiple of 8 up to 4096 is covered at both bit depths for 4:2:0, 4:4:4 and 4:2:2, single-tile and multi-tile. Lossless uses 4x4 WHT TUs with CFL allowed only for a 4x4 chroma block; lossy uses TX_8X8 luma and TX_4X4/TX_8X8/TX_4X8 chroma DCT_DCT, with the loop-filter mi-grid emitting BLOCK_8X8. HBD 4:2:0 4x4 chroma uses the N2 4x4 forward core with the live bit depth because the pinned highbd forward dispatcher no-ops TX_4X4, matching the reference default estimate path that routes 4x4 through svt_av1_fwd_txfm2d_4x4. 8-bit low-delay P for 4:4:4 and 4:2:2 now uses a searched P leaf (2026-12-31): the 64x64 inter decision (decideInterBlock64) runs on the real luma tile and a 4:2:0 chroma proxy downsampled from the real 4:4:4/4:2:2 chroma, and the searched mode/MV drives real-format prediction (l19 interPredictAdapter with subsampling 0,0 / 1,0) and searched inter leaf symbols with carried CDFs on 64x64 grids, single/multi-tile; lossless uses 4x4 WHT residual TUs and lossy TX_64X64 luma / TX_32X32 chroma DCT_DCT TUs with the full deblock/CDEF/restoration chain. For 8-bit the 4:2:0-proxy candidate set is re-ranked on the real planes (2026-12-31: 8-bit prediction at the real subsampling; lossless qindex == 0 exact recon (SSE 0) with rate = fastLumaRate + real-plane 4x4 WHT coefficient bits over the real luma and chroma planes (slice 4, 2026-12-31; earlier slices kept prediction SSE with the trace candidate's totalRate); lossy qindex > 0 fixed-emission 8-bit chain with per-TX_32X32-TU chroma reconstruction SSE and txbEstimateCoeffBits; cost RDCOST(full_lambda_md[0], rate, dist)), and the winner drives real-format prediction/symbols/residual at the winning mode/MV. NAMED DEVIATION: the candidate set still comes from the 4:2:0 proxy decision (not full-resolution 4:4:4/4:2:2 ME/injection/full-RD geometry), so this is a searched P path with a real-plane re-rank over proxy-decision candidates, not the 4:2:0 full-RD search ported to 4:4:4/4:2:2. 10-bit 4:4:4/4:2:2 low-delay P uses the searched leaf (2026-12-31) with an 8-bit downshifted 4:2:0-proxy candidate set re-ranked on the real HBD planes (2026-12-31: HBD prediction with real subsampling, per-TU chroma reconstruction SSE + coefficient bits for lossy qindex > 0, prediction SSE + 8-bit full-RD total rate for lossless), real-format HBD prediction/symbols at the winning mode/MV, HBD WHT4x4 (lossless) or HBD TX_64X64/TX_32X32 (lossy) residual and the full filter chain (named deviation: candidate set from the 8-bit downshifted proxy decision and lossless scoring proxy; low-delay HBD chroma slice 2026-12-30; searched leaf 2026-12-31; HBD 4:4:4/4:2:2 re-rank 2026-12-31); 12-bit 4:4:4 and 4:2:2 keyframes are wired lossless and lossy on the generic grid (single/multi-tile, PROFESSIONAL profile; 12-bit keyframe slice, 2026-12-30); 12-bit deblock, CDEF and restoration are wired for those lossy keyframes with bit-depth-threaded deblock/CDEF/restoration paths (12-bit deblock, CDEF and restoration slices, 2026-12-30; 12-bit restoration runs the full high-bit-depth search); 12-bit low-delay P is wired for 4:4:4/4:2:2 with the searched leaf and real-plane HBD re-rank (8-bit downshifted 4:2:0-proxy candidate set; HBD prediction and per-TU chroma reconstruction/coefficient-bit scoring at the winning mode/MV; HBD WHT4x4 or TX_64X64/TX_32X32 residual; deblock/CDEF/restoration chain) (12-bit low-delay P slice 2026-12-30; searched leaf 2026-12-31; HBD 4:4:4/4:2:2 re-rank 2026-12-31); 12-bit 4:2:0 keyframes are wired lossless and lossy on the generic grid with the deblock/CDEF/restoration chain (12-bit 4:2:0 slice, 2026-12-30); 12-bit 4:2:0 low-delay P is wired on the named 8-bit-downshifted P decision with the HBD 4:2:0 inter leaf at bd=12 (12-bit 4:2:0 low-delay P slice, 2026-12-30); 12-bit monochrome is wired as PROFESSIONAL-profile keyframes and low-delay P through the HBD 4:2:0/mono paths with the filter chain (12-bit monochrome slice, 2026-12-30). The full reference-shaped HBD full-RD low-delay P decision for 4:2:0/mono remains open (the HBD candidate re-rank with HBD reconstruction/coefficient-bit scoring is wired). The 4:4:4 CDEF dispatch and the gated chroma restoration unit-size bit are CuSV1 extensions of the pinned 4:2:0-only SVT CDEF/restoration code, matching libaom/spec decoder behavior.
- `AV_PIX_FMT_CUDA` frames are copied to host with `av_hwframe_transfer_data`
  in `tools/ffmpeg_plugin/av1_gpuenc.c`; zero-copy device-buffer ABI does not
  exist.
- Highbd loop-filter/restoration paths and other parked surfaces remain
  documented as refused or parked in encoder create checks and source comments.

## Checkpoint-4 disposition

- Source/test/gate evidence is green: 25/25 GPU CTest, GATE byte-identical,
  TD0 rungs a-g byte-exact.
- The 28 explicit uppercase markers are now **individually owner-ratified**
  (2026-12-28) under the qualifications above: 21 ABI/carrier/equivalent
  shape, 3 reference guards, 3 functional scope limitations, and 1
  non-equivalent OOM exception behavior.
- The separate broader inventory remains **not ratified**: 316 lowercase
  `named deviation` occurrences in 94 files, 116 `PARKED` in 50 files, and
  170 `parked` in 59 files (plus 8 `named follow-up` in 7 files; re-measured 2026-12-29, the earlier note said 60 files).
- Therefore checkpoint 4 remains **PARTIAL** until the broader parked/named
  inventory is separately itemized and either ruled out of scope or ratified.
  Ratification of the 28 markers does not ratify that broader set.
  **Superseded 2026-12-29:** the owner formally ratified the remaining inventory
  as accepted scope limits/no-action below; Checkpoint 4 is **MET**.

## Owner ratification of remaining Checkpoint 4 inventory (2026-12-29)

On 2026-12-29 the owner formally ratified every remaining item in the
Checkpoint 4 closure inventory as an accepted scope limit or as no action.
No production fix was requested for the subpel-binding divergence or the
inter-intra top-left-only neighbour limitation.
The 28 uppercase markers above are unchanged in meaning.

Inventory source: `build/n2_ref_probe/checkpoint4_inventory.md` (107,948 bytes,
931 lines, SHA-256
`E3AB83F9EE920543FBA78D73494AA823F98575587A58C4C0B8C978190F34E207`).
Re-measured scope: non-test `src/**/*.{c,cpp,h,cu}` (234 files), excluding the
28 ratified uppercase markers: **610 occurrences on 608 lines** across
**41 grouped items** (`named deviation` 316 in 94 files, `PARKED` 116 in 50
files, `parked` 170 in 59 files, `named follow-up` 8 in 7 files).

### Accepted scope limits

- **INV-01 - Subpel-binding divergence**: `subpelTreeBinding` always calls the
  pruned tree even when mode-config derives `kSubpelTree`; `min_blk_sz` is not
  consumed by the real `readRefineMeMvs` path, and `mvp_th`/`hp_mv_th` are not
  copied into that path.
Accepted as a scope limit.
- **INV-20 - Inter-intra top-left-only neighbours**: real inter-intra
  injection is restricted to the top-left 32x32 leaf; the other three leaves
  emit the session flag 0.
Accepted as a scope limit.
- **INV-02 - HBD 10/12-bit twins**: deblock 10/12-bit tables, grain highbd,
  restoration highbd, inter/convolve highbd, l9 highbd analysis/noise, and
  `pad_hbd_pictures` remain parked/not ported.
Accepted as an 8-bit supported-configuration scope limit.
- **INV-03 - Mono 4:0:0 CDEF/deblock**: CDEF and deblock apply remain
  4:2:0-only.
Accepted as scope limit.
- **INV-04 - Partial-edge CDEF geometry**: CDEF apply remains limited to
  64-aligned/full 64x64 filter blocks; partial-edge geometry is a named
  follow-up.
Accepted as scope limit.
- **INV-05 - CDEF MSE/search family**: `cdef_filter_fb` and the
  `enc_cdef.c` MSE/search family remain parked.
Accepted as a filter-scope limit.
- **INV-07 - Superres/resize selection**: RC superres/resize selection remains
  parked at this rung.
Accepted as scope limit.
- **INV-08 - Mode-decision configuration shells**: context ctor/dctor and
  `kernel_iter`/`kernel` shells remain excluded.
Accepted as coverage-only scope.
- **INV-09 - MD inject overlappable-neighbour / WM-samples walls**: parked.
Accepted as full-MD coverage scope limit.
- **INV-10 - MD slices compound/warped-motion alpha/beta/gamma/delta tails**:
  parked.
Accepted as full-MD scope limit.
- **INV-14 - Precomputed luma inter-intra path**: parked until wired.
Accepted
  as scope limit.
- **INV-16 - MI-map mutation quartet**: `update_mi_map_enc_dec`,
  `copy_mi_map_grid_c`, `get_mbmi`, and `update_mi_map` walls remain parked.
Accepted as full-MD scope limit.
- **INV-17 - Global-motion `GM_DOWN16` arms**: quarter/sixteenth downsampled
  arms remain parked.
Accepted as scope limit.
- **INV-19 - Source-ops `mefn` table**: only the sizes used by the ported
  caller are wired; the rest remain parked.
Accepted as scope limit.
- **INV-21 - UV CFL combine**: `UV_CFL_PRED` and the CFL alpha AC-from-luma
  combine remain out of scope.
Accepted as scope limit.
- **INV-22 - UV palette writer**: UV-colour writer and the `uv modev=1`
  continuation remain parked.
Accepted as scope limit.
- **INV-24 - Packetization lifecycle/error shells**: callback halt and
  `SVT_ERROR`/release shells remain parked; standard C++ ownership is kept.
Accepted as scope limit.
- **INV-25 - Analysis GPU twins**: host-only analysis; GPU twins are parked/not
  built.
Accepted as scope limit under the correctness-first strategy.
- **INV-26 - Temporal-filter TME/inter prediction walls**: ME step and A3 MC
  driver remain parked.
Accepted as scope limit.
- **INV-28 - Threading/FIFO/mutex/object-lifecycle/allocation scaffolding**:
  parked or replaced by the single-thread/process and callers-own-buffers model.
Accepted as scope limit.
- **INV-38 - OS clock shell `svt_av1_get_time`**: parked.
Accepted as scope
  limit.
- **INV-39 - Rate-control parked sites/OOM/static ratio**: parked optional RC
  statistics and OOM returns; static ratio approximated from frame rate.
Accepted as scope limit.
- **INV-40 - Unwired driver/glue shells**: `resize_frame`, palette RD/search,
  segmentation ROI, `Av1Common`, kernel dispatcher/thread glue, picops
  dispatchers, and `rest_process` ctor/kernel loop remain parked.
Accepted as
  scope limits.
- **INV-41 - Full-RD design follow-ups**: `rd_cost.h` follow-ups including
  `svt_aom_product_full_mode_decision`, `full_loop_core`/TX search, and
  default tx-size/tx-fm partition CDF fill remain unported in the product path.
Accepted as RD-lite/LightPd1 scope limits.

### Retired as no action (wording / equivalent / pinned-build / duplicate / stale)

The owner also retires the remaining wording and equivalent-implementation
markers as no action:
INV-11, INV-12, INV-13, INV-15, INV-18, INV-27, INV-29, INV-30, INV-31,
INV-32, INV-33, INV-34, INV-35, INV-36, INV-37.
These cover testability exports, scalar/carrier adaptations, type/const/void
equivalences, standard C++ ownership and OOM semantics, dropped debug/logging
text, pinned `CONFIG_ENABLE_HIGH_BIT_DEPTH=0` folds, uniform non-carried RDLite
CDFs, fixed-inter/intrabc/palette parked families, a stale angleDelta comment,
and lowercase duplicates of the 28 already ratified markers.

### Result

- INV-06 and INV-23 were fixed in commits `86107b2` and `245ab75` and are no
  longer open.
- The remaining Checkpoint 4 inventory is either covered by the existing 28
  ratifications (INV-37), accepted as a scope limit, or retired as no action;
  **zero non-ratified deviation items remain**.
- **Checkpoint 4 is MET.** Supporting measured evidence: Release CTest 25/25 in
  213.97 s; Debug ASan CTest 25/25 in 792.28 s; GATE 920,796 bytes / 442 lines
  SHA-256
  `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`;
  FATE PASS 32 / FAIL 0; TD0 ladder rungs a-g all PASS byte-exact with
  `FIRST DIVERGENT RUNG: none (all rungs byte-exact)`.
