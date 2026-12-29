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

## Known open behavior limits still relevant to checkpoint 4

- 10-bit low-delay P is refused (`src/l20_api/av1_gpu_enc.cpp:915` current
  working tree).
- Low-delay P is limited to 64x64, 8-bit, 30 fps, qp 100.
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
  170 `parked` in 60 files (plus 8 `named follow-up` in 7 files).
- Therefore checkpoint 4 remains **PARTIAL** until the broader parked/named
  inventory is separately itemized and either ruled out of scope or ratified.
  Ratification of the 28 markers does not ratify that broader set.
