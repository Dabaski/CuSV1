# Decoder conformance - status and investigation record

The project's bar is: a reference decoder accepts what we emit. This
doc records what is proven, what is measured, and what is still open
in the TD-series investigation. Provenance for every port artifact is
in `docs/provenance.md`; the bitstream construction in
`docs/bitstream.md`.

## Status summary

- The v1 lossless keyframe TU (23 bytes) is decoder-ACCEPTED: attested
full decode (libdav1d silent, exit 0; ffprobe av1/32x32/gray/pc).
- The v2 lossy TU (47 bytes, real token streams) DECODES with the
content 1:1: all 1024 decoded pixels equal the generator's recon
(byte-diffs 0/1024; the fingerprint: the first pixels `05 08 0c 11`
- the ecfrm_recon row-0 values 5 8 12 17). Measured by
`tools/verify_decode4.ps1` (ffmpeg on PATH / libdav1d, exit 0; see the
ffmpeg-version correction note in the inter-artifact section below).
- Per-geometry content 1:1 CLOSED (FS-series): all five committed
artifacts decode with ffmpeg exit 0 AND the decoded picture equals the
generator's recon line per geometry:

| Geometry | Artifact | Decoded | Match vs |
| --- | --- | --- | --- |
| d4 (8x8 frame, four 4x4 TUs) | structural_keyframe_d4.obu (33 B) | 64/64 | fs5g4_recon |
| d8 | structural_keyframe_d8.obu (30 B) | 64/64 | fs28_recon |
| d16 | structural_keyframe_d16.obu (43 B) | 256/256 | fs216_recon |
| d32 | structural_keyframe.obu (66 B) | 1024/1024 | ecfrm_recon |
| d64 | structural_keyframe_d64.obu (440 B) | 4096/4096 | fs264_recon |

These establish content equality for the five committed fixtures, not
every possible encoder input or full SVT encoder behavior.
Mode-decision/composition remain project-defined policy.
- **Color (CS-series + CS7 + RT21): full-plane conformance CLOSED 4/4.**
    All four color artifacts decode with ALL THREE planes content 1:1.
    color16 and color32 were 1:1 from CS5; color8 joined at the CS7 fix
    (`5ce0224`, the chroma bottom-left Z-order gate); color4 was the last
    divergent one - **V carrying 43 divergent bytes of 1024, first at 647,
    across UV leaves 41/42/48/56** - until the RT21 fix (`927e697`) closed
    it: the chroma above-right gather had no Z-order availability check,
    and leaf 41's owner block walks one step later (zpos 36 vs 35), so the
    gather read zeros from the zero-initialised cabove[65] and the decided
    D45 predicted 0 where the reference reconstructs 255. The RT21 regen
    moved exactly those 43 bytes, all to 255, plus the b41 V eob 16 -> 0.
    The V-only row and the partial-leaf analysis that predated the fix are
    retained below as the record of the defect the RT21 slice closed. Full
    record and the per-plane matrix below.
- **Inter 2-frame stream (M1-a4b, 2026-12-17): content 1:1, 6/6 planes.**
    `structural_inter_64.obu` (198 B: TD + SPS_multi + keyframe OBU +
    TD + forced inter OBU; 64x64 4:2:0 q100, frame 1 = LAST/NEARESTMV/MV=0/
    skip=0, TX_64X64 luma + TX_32X32 chroma) decodes under ffmpeg 8.1.2
    (libdav1d) to 12,288 B = 2 x 6,144: frame 0 Y/U/V match
    `ecs432_recon_y/u/v` (0/4096, 0/1024, 0/1024) and frame 1 Y/U/V match
    `inter64_recon_y/u/v` (0/4096, 0/1024, 0/1024). Gates:
    `tools/verify_decode4.ps1 -Inter 64`; the inter tile is 18 B
    (`inter64_tile`), `inter64_eobs` = 467 1 1, and the generator's
    independent walk, the l6/l19 port and ffmpeg agree on the 198-byte TU
    and all six planes. The three-way identity is pinned in
    `test_bitstream.cpp` and `test_forced_inter_driver.cpp`. This is the
    first multi-frame and first inter artifact; it establishes the forced
    decision cell only (no searched ME, no multi-block contexts yet).
- **Inter 2x2 32x32 stream (M1-a4c, 2026-12-17): content 1:1, 6/6 planes.**
    `structural_inter_64_g32.obu` (167 B: TD + SPS_multi + frame-0 OBU +
    TD + forced inter OBU; 64x64 4:2:0 q100; frame 0 = the ecs416 c16
    keyframe walk (lumaB=32), frame 1 = 2x2 of 32x32 leaves with root PARTITION_SPLIT
    ctx 12 and four PARTITION_NONE ctx 8; luma TX_32X32 + chroma TX_16X16;
    LAST/NEARESTMV/MV=0/skip=0) decodes under ffmpeg 8.1.2 to 12,288 B:
    frame 0 Y/U/V match `ecs416_recon_y/u/v` and frame 1 Y/U/V match
    `inter2x2_recon_y/u/v` (all 4096/1024/1024 bytes 0 differing). This cell
    exercises the neighbor contexts the decoder derives (single_ref
    P1/P3/P4 = 1/1/1 TL then 2/2/2 TR/BL/BR; mode_ctx 0/51/51/85 ->
    newmv/zeromv/refmv rows 0/3/5) and the luma inter tx-type symbol
    (DCT_DCT = 1 on `inter_ext_tx_cdf[3][TX_32X32] = AOM_CDF2(748)`; emitted
    at TL/TR where eob>0, legally skipped at BL/BR where eob=0; luma eobs
    (36,16,0,0), chroma eobs TL (104,107), TR (11,0), BL (0,1), BR (0,0)).
    Gate: `tools/verify_decode4.ps1 -Inter2 64`; generator hand-rolled walk,
    l6 walk and l8/l19 assembled TU are byte-identical; the a4b `-Inter 64`
    cell and all nine keyframe artifacts are unchanged.
- **Inter searched stream, artifact A (P2-10b, 2026-12-17): content 1:1,
    6/6 planes.** `structural_inter_search64.obu` (194 B at P4-3b 63f6f4f, was 201 B, sha 32FA4A99...: TD + SPS_multi (11 B)
    + frame-0 OBU (v4 keyframe header) + TD + searched-inter OBU (v4 header,
    allow-high-precision bit set); 64x64 4:2:0 q100; frame 0 = the ecs432 c32
    keyframe walk, frame 1 = the searched decision for the single top-left
    64x64 leaf: ME + AMVP/injections + mdStage0 + fastLoopCore + strict-<
    argmin over the compiled fast-cost primitives, injecting NEARESTMV (MV 0)
    and NEWMV with subpel-refined MV (4,-32) - the chosen mode is NEWMV; the
    emission writes refs, inter mode, drl and `encodeMv`). Decodes under
    ffmpeg 8.1.2 to 12,288 B (2 x 6,144): frame 0 Y/U/V match
    `ecs432_recon_y/u/v`, frame 1 Y/U/V match the committed
    `inter_search64_recon.raw` (6,144 B; 4096/1024/1024 bytes 0 differing).
    Gate: `tools/verify_decode4.ps1 -InterSearch 64`. The `-Inter 64` and
    `-Inter2 64` cells and the nine keyframe artifacts are unchanged.
- **Inter searched 2x2 grid stream, artifact B (P2-11b, 2026-12-17;
    re-baselined at P4-3b 03c417d): content 1:1, 6/6 planes.**
    `structural_inter_search64_g32.obu` (209 B at 03c417d, sha
    `54E66FE7...A9ACB26`; was 236 B sha `EFB41736...4F4046`: four searched 32x32
    TD + SPS_multi + frame-0 v4 keyframe OBU + TD + searched 2x2 OBU; 64x64
    4:2:0 q100; frame 0 = ecs432 c32 keyframe walk; frame 1 = four searched
    32x32 leaves in a 2x2 grid with root PARTITION_SPLIT and neighbor-derived
    AMVP/DRL/mode_ctx/ref contexts: TL NEWMV mv (0,-36) pred (0,0) drl 0;
    TR NEARESTMV mv (0,-36) (neighbour-derived, no MV syntax); BL NEWMV mv
    (-18,-32) pred (0,-36) drl 0; BR NEWMV mv (-26,-32) pred (-18,-32) drl 1
    (drlCtx {0,-1}); TX_32X32 luma inter tx-type + TX_16X16 chroma).
    Decodes under ffmpeg to 12,288 B (2 x 6,144): frame 0 Y/U/V match
    `ecs432_recon_y/u/v`; frame 1 Y/U/V match the committed
    `inter_search64_g32_recon.raw` (6,144 B; 4096/1024/1024 bytes 0
    differing); libaom-av1 cross-decode gives the same 0/6,144 diff. Gate:
    `tools/verify_decode4.ps1 -InterSearch2 64`. The `-Inter 64`, `-Inter2 64`
    and `-InterSearch 64` cells and the nine keyframe artifacts are
    unchanged.
- **Inter searched 3-frame multi-reference + compound stream, artifact C
    (P2-12b, 2026-12-17): content 1:1, 9/9 planes.**
    `structural_inter_search64_compound.obu` (211 B at P4-3b 63f6f4f, was 218 B, sha 9C2EE299...: TD + SPS_multi
    (enable_masked_compound=1, jnt comp off, order hints off) + frame-0 v5
    keyframe OBU + TD + v5 inter OBU (frame 1) + TD + v5 inter OBU (frame 2);
    64x64 4:2:0 q100; frame 0 = CS4 c32 keyframe walk (slot 0); frame 1 = CS4
    shifted down 4 rows, searched single-ref LAST (artifact-A cell: NEWMV mv
    (4,-32) pred (0,0) drl 0), reference_mode=SELECT, refresh 0x02 (slot 1);
    frame 2 = source 50/50 average of f0/r1 recons, multi-ref decision over
    {LAST=r1 slot1, BWDREF=f0 slot0, LAST+BWDREF}, chosen candidate 2 =
    NEAREST_NEARESTMV compound AVERAGE, LAST+BWDREF, MV (0,0)/(0,0), dist 0,
    cost 274676; header ref_dpb LAST=1 / BWDREF=0, refresh 0x04). Decodes
    under ffmpeg to 18,432 B = 3 frames: F0 matches `ecs432_recon_y/u/v`, F1
    matches `inter_search64_recon.raw`, F2 matches the committed
    `inter_search64_compound_recon.raw` (6,144 B); 9/9 planes 0 differing;
    libaom-av1 cross-decode 18,432 B with 0 differing bytes. Gate:
    `tools/verify_decode4.ps1 -InterSearchC 64`. The four older inter gates
    and the nine keyframe artifacts are unchanged.
- **Inter searched 3-frame masked-compound stream, artifact C2 (P2-12d,
    2026-12-17): content 1:1, 9/9 planes.**
    `structural_inter_search64_masked.obu` (212 B at P4-3b 63f6f4f, was 219 B, sha 9A80DB6A...: 3 frames; F0/F1 identical
    to artifact C; 64x64 4:2:0 q100; F2 = 64x64 single leaf
    NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0), comp_group_idx=1,
    COMPOUND_DIFFWTD type 3, mask_type 0 = DIFFWTD_38 blend of r1/f0, lumaDist
    0; candidate 2 average lumaDist 348496; chosen fast cost 379919 vs avg
    44882164). Decodes under ffmpeg to 18,432 B = 3 frames: F0 vs
    `ecs432_recon_y/u/v`, F1 vs `inter_search64_recon.raw`, F2 vs the
    committed `inter_search64_masked_recon.raw` (6,144 B); 9/9 planes 0
    differing; libaom-av1 cross-decode 18,432 B with 0 differing bytes.
    Decoded F2 Y equals the DIFFWTD_38 blend(r1, f0) plus residual exactly
    (diff 0; inverse-mask blend differs 1,997/4,096), proving the decoder
    read comp_group_idx=1 and mask_type 0. Mask-symbol mutation on the
    committed tail: byte 217 bit 4 -> F2 differs Y 1,677/4,096, U 504/1,024,
    V 162/1,024 (libaom-av1 rejects frame 2); bytes 218 bit 7 / 216 bit 0 ->
    both decoders drop frame 2. Gate: `tools/verify_decode4.ps1
    -InterSearchM 64`. The five older inter gates and the nine keyframe
    artifacts are unchanged.
- **Inter searched OBMC motion-mode stream, artifact D (P2-13a, 2026-12-17):
    content 1:1, 6/6 planes.**
    `structural_inter_search64_obmc.obu` (225 B at P4-3b 68a919d, was 272 B, sha 477738F3...: 2 frames; F0 = CS4 S=32
    keyframe; F1 = split-36/18 fixture searched with `enableObmc=1`; 64x64
    4:2:0 q100; decisions TL NEWMV (0,-36), TR NEARESTMV (0,-36) SIMPLE, BL
    NEWMV (64,-64) OBMC drl 0, BR NEWMV (72,-64) OBMC drl 1, overlappable
    0/1/1/2; v6 88-bit inter header, `is_motion_mode_switchable=1` (byte 5
    0x43 -> 0x47), hp=1, SPS unchanged). Decodes under ffmpeg to 12,288 B =
    2 frames: F0 vs `ecs432_recon_y/u/v`, F1 vs the committed
    `inter_search64_obmc_recon.raw` (6,144 B), 3/3 planes 0 differing each;
    libaom-av1 cross-decode 12,288 B, F1 0/6,144 differing. Gate:
    `tools/verify_decode4.ps1 -InterSearchO 64`. The six older inter gates
    and the nine keyframe artifacts are unchanged.
- **Inter searched WARPED stream, artifact D2 (P2-13b, 2026-12-17): content
    1:1, 6/6 planes.**
    `structural_inter_search64_warped.obu` (261 B at P4-3b 68a919d, was 301 B, sha DE381FFA...: 2 frames; F0 = CS4 S=32
    keyframe; F1 source = CS4 rotated 6 degrees about (32,32) (chroma
    (16,16)) bilinearly resampled; decisions TL NEWMV (-14,10) SIMPLE, TR
    NEWMV (-14,-12) WARPED npr 1, BL NEARESTMV (-14,10) WARPED npr 2, BR
    NEWMV (-15,-21) OBMC drl 1 npr 3; v6 89-bit/12-byte inter header
    `is_motion_mode_switchable=1`, `allow_warped_motion=1`, SPS
    `enable_warped_motion=1`, hp=1). Decodes under ffmpeg to 12,288 B = 2
    frames: F0 vs `ecs432_recon_y/u/v`, F1 vs the committed
    `inter_search64_warped_recon.raw` (6,144 B), 3/3 planes 0 differing
    each; libaom-av1 cross-decode 12,288 B, F1 0/6,144 differing. Gate:
    `tools/verify_decode4.ps1 -InterSearchW 64`. Mutations: motion_mode
    WARPED->OBMC -> F1 1,298/6,144 differ; wmmat[0] += 4096 -> decoded F1
    448/6,144 differ; allow_warped_motion=0 -> libdav1d error, frame 1
    dropped. The seven older inter gates and the nine keyframe artifacts
    are unchanged.
- **Inter searched GLOBALMV stream, artifact E (P2-14a, 2026-12-17): content
    1:1, 6/6 planes.**
    `structural_inter_search64_gm.obu` (962 B at P4-3b 68a919d, was 1,630 B, sha 05F29FE3...: 2 frames; F0 = hash-block
    keyframe; F1 = source shifted right 4 / down 2 luma px (2/1 chroma);
    header flags 0 + GM LAST TRANSLATION wmmat (-131072,-262144,65536,0,0,
    65536) from estimate (-4,-2 px); GLOBALMV MV (-32,-16) packed -983072,
    64 correspondences, refSad 153960; TL GLOBALMV chosen, TR/BL/BR
    NEARESTMV (-32,-16) inheriting TL's global MV). Decodes under ffmpeg to
    12,288 B = 2 frames: 6/6 planes 0 differing vs the committed
    `inter_search64_gm_recon.raw` (12,288 B = F0 hash keyframe + F1 inter
    Y/U/V); libaom-av1 cross-decode 12,288 B, 0/12,288 differing. Gate:
    `tools/verify_decode4.ps1 -InterSearchG 64`. GM-header byte mutations
    (F0 always 0): byte 938^0x40 -> F1 3,536/6,144 differ, 938^0x20 ->
    5,792, 939^0x10 -> 5,984, 939^0x40 -> 4,156, 937^0x10 (wmtype
    translation bit) -> frame 1 dropped (libaom "zero_bit out of range"),
    937^0x04 -> 6,096. The eight older inter gates and the nine keyframe
    artifacts are unchanged.
- **Inter searched ROTZOOM GM + shear-quad GLOBALMV stream, artifact E2
    (P2-14b, 2026-12-17): content 1:1, 6/6 planes.**
    `structural_inter_search64_gm_rot.obu` (1,165 B at P4-3b 68a919d, was 1,724 B, sha 93282BCB...: 2 frames; F0 = hash
    keyframe; F1 source = hash source rotated 6 degrees about (32,32)
    bilinear; ROTZOOM model wmmat (-221184,228352,65418,6908,-6908,65418),
    est == field (wmmat[0]/[1] swap is TRANSLATION-only); all four leaves
    mode 15 GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index
    2, 3 candidates, motionMode 0; 19-byte V6 GM header bytes 30 e0 20 00
    00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80). Decodes under ffmpeg to
    12,288 B = 2 frames: 6/6 planes 0 differing vs the committed
    `inter_search64_gm_rot_recon.raw` (12,288 B); libaom-av1 cross-decode
    12,288 B, 0/12,288 differing. Gate: `tools/verify_decode4.ps1
    -InterSearchG2 64`. Byte mutations: 937^0x40 (ROTZOOM wmtype read as
    TRANSLATION) -> ffmpeg only frame 0, libaom rejects frame 1 (zero_bit
    out of range); 939^0x04 -> frame 1 dropped; 943^0x10 -> frame 1
    dropped; 940^0x20 -> both decoders 12,288 B, F1 4,881/6,144 differ. The
    nine older inter gates and the nine keyframe artifacts are unchanged.
- **Inter searched IFS switchable-filter stream, artifact F1 (P2-15a,
    2026-12-17): content 1:1, 6/6 planes.**
    `structural_inter_search64_ifs.obu` (209 B at P4-3b 68a919d, was 234 B, sha 4221EFCC...: 2 frames; F0 = CS4 keyframe;
    F1 = CS4-shift fixture with `enableIfs=1`; TD + multi SPS `...98 30 21`
    + CS4 key OBU 149 B payload + TD + inter OBU `0x41` = 65 B = 11-byte
    switchable header `30 e0 20 00 00 6d 90 00 00 02 00` + 54-byte tile;
    chosen packs EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH 65537 on all four leaves; 4
    dtrace7 rows / 7 candidates). Decodes under ffmpeg to 12,288 B = 2
    frames: 6/6 planes 0 differing vs the committed `inter_search64_ifs_
    recon.raw` (12,288 B); libaom-av1 cross-decode 12,288 B, 0/12,288
    differing. Gate: `tools/verify_decode4.ps1 -InterSearchF 64`. Mutations:
    omit `writeMbInterpFilter` -> l19 REQUIRE 233 != 234, both decoders drop
    F1; header filter forced 0 -> both decoders drop F1; emit symbol 0 while
    predicting SMOOTH -> F1 1,297/6,144 differ (F0 0/6,144); SPS/inter
    header flag bits pinned by l8. The ten older inter gates and the nine
    keyframe artifacts are unchanged.
- **Inter searched inter-intra stream, artifact F2 (P2-15b, 2026-12-17;
    re-baselined at P3-10 `8a5fcc3`, 2026-12-18):
    content 1:1, 6/6 planes.**
    `structural_inter_search64_interintra.obu` (307 B at P4-3b 68a919d, was 323 B at 8a5fcc3, sha256
    `5d47245b...f36d013ee`; re-baselined from the P2-15b 333 B stream sha256
    `18A08D8E...F520896`: 2 frames; F0 = CS4 keyframe; F1 source =
    `(CS4 shift + 128 + 1) >> 1`; SPS payload
    `00 00 00 02 af ff 9c 30 21` (enable_interintra_compound=1); 11-byte V6
    header `30 e0 20 00 00 43 64 00 00 00 80`; TL 32x32 leaf is inter-intra
    (candidate 3 NEWMV mv (26,-4) packed -262118, predmv (0,0), drl 0,
    is_interintra_used 1, interintra_mode DC 0, non-wedge, refs
    LAST/INTRA); TR NEWMV (36,-6) pred (26,-4); BL/BR now NEWMV (16,-28)
    drl 0/1 under the P3-10 full-RD decision (the P2-15b stream had BL/BR
    NEARESTMV (26,-4)); 4 dtrace8 rows / 10 candidates; P3-10: only dtrace8
    row3 (BR) changed, because the full-RD BL winner (16,-28) feeds BR's
    AMVP stack - meSad 146,532 -> 146,314, refMvCount 2 -> 3, weights
    {692,688,0,0} -> {688,688,4,0}, fast costs 254,376,308/324,473,532 ->
    254,095,732/324,089,713, fast argmin 0, full-RD winner 1). Decodes under
    ffmpeg 8.0.1 to 12,288 B = 2 frames: 6/6 planes 0 differing vs the
    committed `inter_search64_interintra_recon.raw` (12,288 B at 8a5fcc3,
    sha256 `4b27786b...550120f3d`; old `e2daa337...DBE2AA`); libaom-av1
    cross-decode 12,288 B, 0/12,288 differing. Gate:
    `tools/verify_decode4.ps1 -InterSearchII 64`. P3-10 re-baseline: 21/21
    decode gates exit 0 content 1:1 under ffmpeg 8.0.1; only F2 changed
    (9 keyframes + forced + 10 other searched artifacts unchanged). Mutations:
    M1 force is_interintra_used 0 -> l19 TU
    mismatch (332 B), ffmpeg F1 1,536/12,288 differ; M2 SPS
    enable_interintra_compound=0 -> TU mismatch, libdav1d rejects (output
    6,144 B = F0 only); M3 intrapred 128 -> value change -> l6 dtrace8 fails
    (TL II luma 13,872 vs 13,808); M4 adapter II blend arm disabled -> l19 TU
    mismatch (350 B), F1 1,536/12,288 differ. The eleven older inter gates
    and the nine keyframe artifacts are unchanged.
- **P4-9 keyframe lossless (2026-12-18, `7f88cd6`; generator fixup
    `e0c4edc`).** qp 0 / `--lossless` = `coded_lossless`/`all_lossless` q0
    header + `ONLY_4X4` 4x4 WHT walk over the forced tree. **KEY FINDING:**
    lossless `ONLY_4X4` intra prediction runs **per 4x4 TU from the current
    reconstructed neighbours** (including earlier TUs of the same 64x64
    block), TU-relative availability; chroma likewise. Encoder recon stays
    byte-exact source. Artifacts: **`structural_keyframe_lossless_64.obu`**
    601 B (64x64 CS4 4:2:0, recon `keyframe_lossless_64_recon.raw` 6,144 B),
    **`structural_keyframe_lossless_128.obu`** 9,884 B (128x128 grid 4:2:0,
    recon 24,576 B) and **`structural_f0_lossless_2frame.obu`** 3,134 B (F0
    2-frame all-intra: f0 CS4 64x64, f1 grid 64x64, `still_picture=0`, recon
    12,288 B), all recon == source. Decodes under ffmpeg 8.0.1 **libdav1d**
    AND **libaom-av1** exit 0 with 0 differing bytes on every plane/frame;
    gates `-Lossless64 64` / `-Lossless128 128` / `-LosslessF0 64` exit 0, 3
    CONTENT 1:1 each ("Y/U/V == source"); matrix **61/61 PASS** (A 28, B 30,
    C 3; new A-26..A-28 + B-25..B-30); artifacts total **36 `.obu` + 24
    raws**. New `golden_p4lossless` (14 rows / 2,428 B, sha `9338ef8d...`:
    q0 header cells + 8 WHT rows); **Lead-found generator UB at `7f88cd6`**:
    both WHT eob loops read uninitialized `lv[scan[q]]` (`scan[q] > q`),
    producing 2,429 B / nondeterministic eob (10 then 11) on a clean rebuild;
    fixed in `e0c4edc` by populating all levels before computing eob, expected
    not regenerated; 6 runs + dirty-stack harness reproduce expected 2,428 B.
    Refused: lossless low-delay P (`--gop`), lossless multi-tile,
    non-multiple-of-64; full-RD lossless inter not wired.
- **P4-4 multi-tile (2026-12-18, `5649b5a`).** Uniform multi-tile
    keyframes: **`structural_keyframe_128x128_tiles2.obu`** (4,278 B; 128x128
    4:2:0 q100, 2x1 tiles = two 64x128 tiles; cols_log2=1/rows_log2=0; tile id
    1; 2-byte minus1; one 2-byte LE prefix; recon
    `keyframe_128x128_tiles2_recon.raw` 24,576 B) and
    **`structural_keyframe_256x128_tiles4.obu`** (8,643 B; 256x128 4:2:0
    q100, 2x2 tiles = four 128x64 tiles; cols_log2=1/rows_log2=1; tile id 3;
    three 2-byte LE prefixes; recon `keyframe_256x128_tiles4_recon.raw`
    49,152 B). Tile config: `StreamConfig`/`FrameConfig`
    `tileColsLog2`/`tileRowsLog2`, `Av1GpuCfg` tail `tile_cols_log2`/
    `tile_rows_log2`, CLI `--tiles CxR` (power-of-two; 1x1 == single-tile
    path); `validateTileConfig` port of `get_tile_limits` (:2450-2467):
    4096-px tile width, 2304-SB tile area/min-tiles, 64x64 grid, 128 tiles;
    non-pow2 uniform layouts refused. Header: `tile_info` uniform flag,
    cols/rows unary, tile id, 2-bit `tile_size_bytes_minus_1` from max
    NON-LAST tile size. OBU: reference packetizer `OBU_FRAME` single tile
    group (`svt_aom_write_frame_header_av1` :3843-3918): frame header +
    [1-byte tile group header 0x00 when >1 tile] + raster tiles, non-last
    size-1 LE prefixes, last raw; no separate `OBU_TILE_GROUP`. l6
    `keyframeUniformTiles` + `encodeFrameKeyframeTilesQ`: per-tile writer,
    fresh default `EcFrameContext`, tile-local pAbove/pLeft + NA resets,
    tile-relative prediction availability. Multi-tile is single-frame
    still-picture only (`gop_size==1`, W/H multiples 64; F0/F1 with tiles
    refused; `--tiles` with multi-frame exits 4). New `golden_p4tile`
    (8 rows / 9,934 B, sha `387accfb...`; 1-byte vs 2-byte prefix arms,
    255/256 boundary, last-tile exclusion, 1x2/2x1/2x2, 192x128 odd-SB).
    Decodes under ffmpeg 8.0.1 **libdav1d** as 1 frame yuv420p 0 differing and
    **libaom-av1** identical 0 differing; gates `-Tiles2 64` / `-Tiles4 64`
    exit 0, 3 CONTENT 1:1 each; matrix **52/52 PASS** (A 25, B 24, ST 3; new
    A-24/A-25 + 5 B rows); artifacts total **33 `.obu` + 21 raws**. RED/M1-M2:
    compile C2039/C3861 + golden-missing runtime; big-endian size prefix ->
    l8 12 failed, libdav1d AND libaom drop frame exit 69 ("Invalid data
    found"); hasLeft=px>0 -> l6 tile1 REQUIRE(2367==2365), decoded recon
    differs 12,040/24,576 first at tile boundary offset 64. GREEN: l8 57/57 /
    11,290; l6 436/436 / 880,405; cli 17/17 / 539,150.
- **P4-6 F1 (2026-12-18, `4c8d63b`).** First decoder-verified **low-delay P**
    multi-frame stream: `structural_f1_4frame.obu` (267 B; keyframe + 3 searched
    full-RD inter frames; TU0 165, TU1 29, TU2 48, TU3 25) +
    `f1_4frame_recon.raw` (24,576 B = 4 x 6,144 B; frame 0 == F0 frame-0
    recon, frame 1 == artifact A's committed raw). Decisions: f1 NEWMV (4,-32)
    fullCost 90,703,390 / lumaDist 680,224 / rate 54,982 txDepth 0 (== dtrace9
    A row 0); f2 NEWMV (-30,32) 43,329,824 / 261,088 / 149,916 **txDepth 1**
    (four 32x32 luma TUs on the single 64x64 leaf); f3 NEWMV (2,-32)
    31,387,612 / 220,992 / 46,903 txDepth 0. **CDF parity finding**: the
    reference resets CDF counters before saving a reference frame's
    FRAME_CONTEXT (packetization_process.c:764) and reloads that state for
    primary_ref != NONE (ec_process.c:104-111); carrying adapted CDFs without
    resetting counters failed tile decode. Ported
    `resetEcFrameContextCounters` + `resetInterFcCounters`; both carriers
    (EcFrameContext and InterFc) are carried. Single-leaf carried emission
    extended to txDepth 0/1/2. Decodes under ffmpeg 8.0.1 **libdav1d** as 4
    frames = 24,576 B with 0 differing on all 12 planes, and **libaom-av1**
    identical 0 differing; gate `tools/verify_decode4.ps1 -F1LowDelay 64`
    (exit 0, 13 CONTENT 1:1 checks); new `golden_p4rps_f1` (435 B / 11 rows,
    pure-oracle RPS rows for the P sequence). Session/CLI: `--gop N` (2..255)
    / `gop_size > 1`, surface 64x64 4:2:0 8-bit qp100 30 fps level 0 SPS max
    <= 64x64; minimal single-ref slot table (LAST recon + carried CDF + DPB
    pocs + PdCtx), GM identity. Matrix **45/45 PASS** (A 23, B 19, C 3; new
    A-23, B-06/B-07 F1 CLI .obu/.ivf; old B-06..B-17 renumbered B-08..B-21);
    artifacts total **31 `.obu` + 19 raws**; RED/M1-M4: primary_ref forced 7 ->
    l6 3 failed; drop carried CDF -> 268 B, libdav1d diff 8,389, libaom
    rejects; drop counter reset -> both decoders reject after 6,144 B; force
    txDepth 0 -> 252 B, libdav1d diff 1,832 (f2 1,216, f3 616).
- **P4-6 F0 (2026-12-18, `8e85786`).** First multi-frame stream:
    **4-frame all-intra** `structural_f0_4frame.obu` (658 B; 4 KEY_FRAME TUs,
    each TD + SPS + OBU_FRAME, SPS repeated per KEY_FRAME, still_picture=0,
    refresh_frame_mask 0xFF, primary_ref PRIMARY_REF_NONE, fresh default CDFs
    per frame) + `f0_4frame_recon.raw` (24,576 B = 4 x 6,144 B), decoded by
    ffmpeg 8.0.1 **libdav1d** as 4 frames = 24,576 B with 12/12 planes 0
    differing and by **libaom-av1** with 0 differing; ffprobe
    nb_read_frames=4. New `golden_p4rps` oracle (233 B / 6 rows, pure-oracle
    reference RPS rows for the all-intra sequence; SPS `0a 09 00 00 00 02 af
    ff 98 30 21`, fhdr `10 d9 00 00 00 40`). Session/CLI: `gop_size 0`
    multi-frame all-intra, `gop_size 1` legacy single-frame byte-identical;
    N>1 y4m -> multi-frame `.obu` (TUs concatenated) / `.ivf` (738 B =
    32+4x12+658, frameCount 4); matrix **42/42 PASS** (A 22, B 17, C 3; new
    A-22, B-04, B-05); artifacts total **30 `.obu` + 18 raws**; gate
    `tools/verify_decode4.ps1 -F0AllIntra 64` (renamed from -F0: PowerShell
    `$f0` collides case-insensitively with frame-0 plane arrays).
- **P4-3 tail (2026-12-18, `fbd3866`).** Recursive forced keyframe
    partition tree + full-frame partition context unlocked two more
    artifacts, both decoded byte-exactly by ffmpeg 8.0.1 **libdav1d and
    libaom-av1** and regenerated byte-for-byte by the CLI: **176x144**
    7,315 B (17 leaves: 64x64/32x32 full SBs + 16x16 bottom row; recon
    38,016 B) and **1280x720** 241,216 B (300 leaves; recon 1,382,400 B).
    Matrix now **39/39 PASS** (A 21, B 15, C 3; new B-14/B-15); artifacts
    total 29 `.obu` + 17 raws. RED: with the old `&15` ring context clamp
    176x144 libdav1d diff=3439 first=22560 (row128,x32) and libaom
    "Corrupt frame detected" 0 B; 1280x720 libdav1d diff=29798 first=901152
    (row704,x32); mutations M1 alias->0, M2 no edge split, M3 &15 clamp,
    M4 64-edge pred clamp all killed by decode/CLI gates.
- **P4-2/P4-3 additions (2026-12-18, `b13fa88`/`4d79008`).**
    `structural_keyframe_sps720p.obu` (169 B; 1280x720 max, seq_level_idx 8 =
    level 4.0, tier 0, coded 64x64 fso=1) decodes under ffmpeg 8.0.1
    libdav1d and libaom-av1 to 6,144 B with F0.Y/U/V 0 differing vs CS4
    recon (matrix B-07/B-08). Five new multi-SB keyframe artifacts decode
    under both decoders with 0 differing bytes vs their committed recons
    (matrix B-09..B-13): 128x64 2,153 B, 128x128 4,269 B, 192x128 6,443 B,
    176x168 9,594 B (3x3 SBs, partial 48-px right / 40-px bottom edges),
    128x64 mono 785 B. 176x144 and 1280x720 full frames are refused: a
    bottom SB row with `has_rows=0`/`has_cols=0` makes a 64x64 NONE leaf
    unsignalable (the reference 2-symbol `partition_gather_vert_alike`
    alias decodes symbol 0 as PARTITION_HORZ) until the P4-3 tail recursive
    split lands. Matrix now **37/37 PASS** (A 21, B 13, C 3); 27 .obu + 15
    raw committed, all killed mutations recorded in the commits.
- **P4-11 decode conformance matrix harness (2026-12-18, `4ccbca6`).**
    `tools/verify_stream.ps1` + `tools/conformance_matrix.ps1` now run the
    full matrix: **30/30 rows PASS, 0 FAIL, 0 SKIP** (Section A: 21
    committed artifacts via `verify_decode4` content 1:1; Section B: 6
    libaom-av1 null-decode rows; Section C: 3 synthetic/known-bad rows
    ST-01/02/03 rejected with exit 3/6/6), generated as
    [conformance_matrix_2026-12-18.md](conformance_matrix_2026-12-18.md).
    The P4-1 zero-invention header oracle (21/21 SPS + 21/21 full streams
    byte-identical via the generic `StreamConfig`/`FrameConfig` writer)
    and the P4-8 CLI/ABI gates (64x64 q100 CLI `.obu` == committed
    `structural_keyframe_color32.obu` 165 B; `--recon` == CS4 F0 raw;
    ffmpeg libdav1d + libaom-av1 decode `.obu`/`.ivf` to the recon
    byte-for-byte) are recorded in the same commit family; the 21 committed
    artifacts are unchanged.
- **ffmpeg version correction (2026-12-17, measured at `36d760e`).** The
    ffmpeg on PATH on this machine is **8.0.1-full_build-www.gyan.dev**
    (libdav1d default decoder), not the 8.1.2 that earlier entries in this
    file (and AGENTS.md / the todo) named. All four decode gates (`-Inter 64`,
    `-Inter2 64`, `-InterSearch 64`, `-InterSearch2 64`) were re-run at
    `36d760e` under 8.0.1 and all exit 0 with six planes content-1:1; the
    content comparison is against committed generator recon bytes and is
    decoder-version independent for these streams. Artifact B additionally
    cross-decoded with `-c:v libaom-av1` (12,288 B, F1 0/6,144 diff); the
    P2-12b `-InterSearchC 64` gate also ran under 8.0.1 (18,432 B, 9/9
    planes). Older
    "ffmpeg 8.1.2" lines below are historical measurements and should be read
    as "the ffmpeg on PATH at that time".
- Our writer <-> aom-entdec roundtrip is EXACT on every TD probe rung
(adaptation on): the arithmetic, the CDF evolution and the defaults
are internally consistent with aom's own decoder primitives.
- CLOSED (TD-series resolved): every q100 rung of the bisect ladder
conforms bit-exact in the real libdav1d - 7/7 rungs PASS (the conformance
gate). Root cause named and fixed: the coefficient-CDF qindex bucket
(TD5a/TD5b, the resolution below).

## Tooling

- `tools/decode_handoff.ps1` - runs dav1d / aomdec / ffmpeg against
  the committed artifact and writes a dated report
  (`decode_handoff_results.txt`, untracked).
- `tools/td0_ladder.ps1` - the bisect ladder driver (TD0).
- Local decoder-side oracles: `third_party/aom/` and
  `third_party/dav1d/` are cloned in place and GITIGNORED - never
  built or committed by this repo (REFERENCE PINNING for
  `third_party/SVT-AV1/` is unchanged). They serve as the
  decode-side oracle and audit source. The available conformant
  oracle on this machine is ffmpeg's libdav1d/libaom; both agree on
  every rung measured.

## TD0 - the bisect ladder

Minimal 16x16 one-block streams, each isolating one tile-wire surface
(the SPS walk is parameterized by max_dim = 16 for the rungs; 32
verbatim for the artifacts). Every rung publishes `td0_rungX_tu` +
`td0_rungX_pic` (the generator's expected recon) as gate lines; the
read-back arm decodes each tile with OUR reader (the vendored aom
entdec verbatim, adaptation ON) and proves the symbols round-trip.

| Rung | Isolates | Measured result |
| --- | --- | --- |
| a | q0 header, skip=1, DC_PRED + FI flag (partition/skip/kf-mode/mode-ctx) | PASS 256/256 byte-exact |
| e | V_PRED + angle-delta symbol (127-flat V pred discriminates the mode VALUE) | PASS 256/256 |
| b | q100 header, skip=0, eob=0 TU (txb_skip only; no tx-type via the early return) | ffmpeg exit 69 (libdav1d AND libaom: "Failed to decode tile data") |
| f | b + eob=1 chain (tx-type + eob_pt + base_eob + dc sign) | ffmpeg exit 69 |
| g | f + eob=2 (a br symbol + sweep + raw sign bit) | decodes, DIVERGES 240/256 first@0 (134 vs 129) - AC coefficients lost |
| c | eob=5 base/br/sign/eob_extra surface | decodes, DIVERGES 250/256 first@0 (142 vs 129) |
| d | c + golomb (DC 20 >= MAX_BASE_BR_RANGE 15) + D203 mode | decodes, DIVERGES 250/256 first@0 (130 vs 128) |

Control: rung b with 2 zero bytes appended (uleb fixed) still fails -
not a tail/overread artifact.

Verdict: EVERY skip=1 rung is bit-exact; EVERY skip=0 TU desyncs -
the divergence class is the TU symbol stream, entered at or before
the txb_skip symbol.

## Static-arm audit (fresh aom master + dav1d cdf.c)

Every tile write site was audited symbol-for-symbol against
av1/decoder/{decodetxb.c, decodemv.c, decodeframe.c}: chain order,
eob group_start/offset_bits tables, base_eob +1s, the br loop
(BR_CDF_SIZE 4, idx += 3, COEFF_BASE_RANGE 12), the golomb threshold
(MAX_BASE_BR_RANGE 15) and read_golomb shape, dc_sign_cdf vs raw sign
bits, the nz-map is_eob position-only branch (verbatim in the vendored
SVT), the tx-type eset 2 / 5-symbol / ind-1 mapping, the FI predicate
(DC_PRED-only in BOTH trees), the CDF defaults (kf/txb_skip/eob/
tx-type rows byte-equal to dav1d's raw values), the ICDF inversion
conventions (SVT's macro omits the terminal ICDF(CDF_PROB_TOP) but
the array zero-fill makes them identical), the update_cdf formulas
(SVT's count-warmup rate == aom's 3 + (count>15) + (count>31) +
nsymbs2speed derivation - targets identical), the bool-vs-cdf
2-symbol route (f = icdf[0] = P(sym1), verified both directions), and
the dequant tables (dc_q(100) = 93 measured - matches the decoder's
observed +1-per-level behavior). ALL CLEAN.

## TD1 - writer-state trace + the aom-encoder isolation

Instrument: every tile symbol in the generator's rung path emits a
state line (W rung:symbol val/rng/low/cnt, the od_ec encoder state
AFTER the encode). The full encoder state evolution is now printable
per symbol for any rung.

Findings (measured):

(a) The fresh-aom-entenc-vs-our-writer comparison CANNOT separate:
the aom encode of the same symbol sequence produces DIFFERENT bytes
(e.g. rung f: writer 3 bytes vs aom 5 bytes for the same alphabet)
but BOTH decode identically under the aom entdec - od_ec's tail
freedom.

(b) The decisive isolation: aom's OWN entenc output for the f-sequence
fed to the DECODER still fails (exit 69) - the tile bytes are
exonerated.

(c) The cheap OBU/header variants are clean: the 9-byte tile already
had valid CDF structure, and the tile walk states match the
aom-entdec primitive-for-primitive at every symbol (verified against
the writer trace, state-for-state).

One measured boundary datum: dav1d msac MIN-term vs aom/SVT
MIN*(nsyms - ret) differs by exactly EC_MIN_PROB per boundary -
TD1-measured 62304 vs 62320 rng drift.

## TD2 - the context-equality gate (exhaustive instrument)

`golden_primitives` links the l7 twins (extern-C value/byte shims) and
enumerates the ENTIRE reachable context domain per size (TX_4X4/8x8/
16x16, TX_CLASS_2D): get_lower_levels_ctx_eob over scan_idx [0, n);
get_br_ctx_eob over pos [0, n); get_nz_map_ctx_from_stats over
(pos, stats) with stats [0, 31] (reachable clipped domain [0, 15] +
unreachable belt); get_nz_mag + get_lower_levels_ctx over the full
clipped-reachable cell space {0..3}^5 per pos (1024 combos) + clip3
belts; get_br_ctx over the raw-sum sweep {0..4}^3 per pos (sums
0..12) + saturation belts; txb_init_levels full-buffer TX_PAD_2D
state over a 16-value sweep with 0xA5 poison (stride/padding/END
participate).

Measured (this machine): ectx4 35504 / ectx8 177472 / ectx16 745296
assertions, fnv-pinned, ok - 958,272 assertions, ZERO mismatches. The
golomb gate (ectxg 131076): writeGolomb bytes == SVT write_golomb
bytes for EVERY g in [0, 65535], and our readGolomb roundtrips the
SVT-written stream for EVERY g. Raw-sign gate: 4 patterns, 0
mismatches.

Verdict: the context surface (lower_levels/nz_map from_stats + the
full nz-map offset LUT consumption/br_ctx/eob variants/txb_init_levels
buffer state) and the reverse-pass surface (golomb + signs) are
EXONERATED for the TD tile divergence.

Harness finding (named): the first shim design cast generator structs
onto l7 types and crashed (0xC0000005) - the l7 `AomReader` = {ec,
allow_update_cdf} vs the vendored bitreader.h aom_reader = {buffer,
buffer_end, ec, allow_update_cdf}: structurally different, ec at
different offsets. Harmless in l7's self-consistent use; the gate now
exchanges bytes/values only. The crash was the harness's, not the
codec's.

## Remaining hypothesis space (CLOSED by TD4/TD5)

After the exoneration, the named suspects:

1. `od_ec_enc_done` tail semantics for tiles ending on short symbols
   (the writer's final-byte flush freedom interacting with the
   decoder's end-of-buffer refill).
2. The decode-side boundary semantics: dav1d's msac MIN-term vs
   aom/SVT's MIN*(nsyms - ret) - differs by exactly EC_MIN_PROB per
   boundary (TD1-measured 62304 vs 62320 rng drift). Our reads follow
   aom/SVT; dav1d is the oracle that desyncs - this is the leading
   suspect.
3. A symbol-surface element only present in the real decoders' walk
   that our roundtrip does not model.

Next decisive instrument (per the TD0 plan): rung 8 - construct a
skip=0 tile whose eob_pt symbol uses a state-traced
(2811/30016)-pair through aom's OD_EC in isolation, tracing at the rng
level.

**Resolution (2026-09-21, TD4/TD5).** None of the three suspects was
the bug. The TD4 spec arm fetched the normative text and the real
dav1d instrument (1.5.4, throwaway build, trace-patched at
`dav1d_msac_decode_symbol_adapt_c` and `ctx_norm`) exposed the actual
divergence: at the first coefficient symbol (txb_skip) the real
decoder uses a DIFFERENT cdf row than our writer. The spec's
`init_coeff_cdfs` (07.bitstream.semantics.md:1800-1820) mandates
selecting the token tables by the frame's base_q_idx (the verbatim
get_q_ctx, cabac_context_model.c:1907-1918: q<=20 -> bucket 0,
<=60 -> 1, <=120 -> 2, else 3). The writer used the idx-0 bucket for
every frame; q100 streams require idx 2. The measured row the real
dav1d used ({3089, 3920, 6038, 9460, 14266, 19881, 25766, 29176} =
aom token_cdfs.h:861, the idx-2 EobPt256 row) confirmed it. The TD5
fix (generator `ts1_init(fc, base_qindex)` mirroring
svt_av1_default_coef_probs :1919-1938; the l7 mirror
`initDefaultEcFrameContext(fc, base_q_idx)` with mechanically
extracted 4-bucket tables) restored conformance. Both named formulas
(spec / aom entdec / dav1d msac) are identical once the
n_symbols-vs-boundary-count indexing convention is resolved (dav1d's
n_symbols = the boundary count; aom's nsymbs = the symbol count) -
the TD1 "dav1d deviates by MIN" reading was an artifact of that
convention, not a bug in either decoder.

Measured close-out (this machine): the 7-rung ladder is 7/7 PASS
(byte-exact against the expected pics AND ffmpeg exit 0, tools/
td0_ladder.ps1); the 47-byte artifact decodes exit 0 with the content
1:1 (all 1024 pixels equal the generator's recon, byte-diffs 0/1024,
the fingerprint 05 08 0c 11; tools/verify_decode4.ps1). The rung-b
exit-69 observed with ffmpeg's libdav1d (1.5.3-62) does NOT reproduce
in the real dav1d 1.5.4 (it decodes rung b cleanly) - a decoder-
version artifact, not a defect in our stream; the v2 header field
walk was verified against dav1d's own parse (reduced_txtp_set=1,
base_q_idx=100, txfm_mode=LARGEST) during TD4.

Discipline: TD0-TD4 made NO production-code change (the instruments
are committed as standing artifacts); TD5a/TD5b made the ratified
bucket-selection change (the generator + the l7 mirror) with the
ladder as the conformance gate. The TS-series closes with
decoder-acceptance AND content-1:1.

## RT8 - the c8/c4 luma content residual (CLOSED: 9649fbc)

**Status.** CLOSED. The luma residual is eliminated at both depths. The
parse layer is conformant at every SB depth; all four color artifacts
decode; c4 and c8 luma are now CONTENT 1:1 (0/4096 each) alongside c16
and c32. Two commits carry the arc: **7fb280d** is the measurement
(diagnosis only, no fix) and **9649fbc** is the fix. The chroma residual
at c4/c8 was a SEPARATE open item, since RESOLVED (CS7 `5ce0224`, then
RT21 `927e697`) - see the chroma residual section at the end.

**Two falsified hypotheses, recorded so they are not re-run.**

1. *Top-right availability gating* (FALSIFIED, 60f161f). The planned
   "gate nTopRightPx on zpos" is wrong. dav1d's rule is purely
   structural: recon_b_intra is called per block with the block's own
   t->bx/t->by plus the frame dimensions (dav1d decode.c:708, :1214),
   so inside recon_tmpl.c the y > init_y test is never true and the
   sb_has_tr ternary reduces to clearing only for blocks reaching the
   frame's right edge; with ipred_prepare_tmpl.c:176-188 the net rule
   is "available iff have_top && the block does not reach the tile's
   right edge". That is already what our gather implements, so the zpos
   gate would have REMOVED top-right edges the decoder still has.
2. *A compounding recon cascade* (FALSIFIED by measurement, 60f161f).
   At c8 the damage is exactly the top-right 32x32 quadrant, the other
   three quadrants are byte-exact, and bidx 10/11 match even though
   their direct top neighbours bidx 6/7 are 256/256 divergent. A
   cascade through reconstructed edges cannot produce that.

**The first divergent leaf is bidx 2 in BOTH geometries** - not the
bidx 3 that the first-divergent byte offset suggests (62 at c8, 29 at
c4 land in bidx 3, but the first differing leaf is one earlier).
tools/rt8_divergence_map.ps1 buckets every divergent byte by leaf
index; its totals (794, 3674) cross-check verify_decode4.ps1 exactly.
bidx 2 sits in the TOP ROW, so it has no above edge and no top-right
extension - which is the data-side confirmation of falsification (1).

**A distinction to preserve: top-right vs bottom-left are different in
kind, and the falsification of (1) does NOT carry over.**

- *Top-right*: dav1d's flag is structural - it never consults decode
  order. There is no decode-order dependence on this axis at all.
- *Bottom-left*: dav1d's have_bottomleft (the EDGE_I444_LEFT_HAS_BOTTOM
  flag) is derived from the PARTITION structure at decode time; the
  flag encodes whether the below-left block is part of the structure.
  The decode-order dependency enters through WHICH PIXELS populate the
  footprint, not through the flag.

Both live in the same edge-prep call, so the two must not be reasoned
about as one.

**The candidate, as it stood before measurement.** The CS4 luma path
passed `n_bottomleft = 0` unconditionally (a literal 0 argument where
the Z-order gate now reads composition.c:6287; the comment at
composition.c:6283-6285 is the code's own record of the pre-fix
state). In build_intra_predictors a directional mode
with p_angle > 180 sets need_bottom (svt_gen.c:9222) and needs
`num_left_pixels_needed = txhpx + txwpx` = 32 at 16px (:9224); with
n_bottomleft_px == 0 the bottom-left extension is skipped and
left_col[16..31] is filled by `memset(&left_col[i], left_col[i-1], ...)`
- a REPEATED last real pixel, not reconstructed data. The left edge
filter then smooths `n_px = n_left_px + ab_le + txwpx` = 33 pixels
from left_col[-1] (:9313-9317), so 17 of the 33 are corner plus
repetition-fill on our side. For c8/bidx 2 (mode 7, p_angle ~ 203) the
below-left neighbour is bidx 5 at Z-order position 3, versus bidx 2's
4 - already reconstructed. bidx 1's below-left is bidx 2 at zpos 4 > 1,
genuinely not yet decoded. So the first block where a REAL bottom-left
becomes available is exactly where the divergence starts, and a
lower-left-localized prediction error is the right shape for a PARTIAL
79/256 rather than whole-block divergence.

**The four source-pinned links (no derived steps).** p_angle =
`mode_to_angle_map[mode] + angle_delta * ANGLE_STEP` (:9183), and mode 7
is the oblique directional slot (D203/D207 - the one slot whose two
trees disagree on naming), so `is_dr_mode` is true (:9179) and p_angle
falls in (180, 270). The effective predicate is
**`is_dr_mode && p_angle > 180`** (:9222), not "any directional": the
filter's own guard at :9303 (`p_angle != 90 && p_angle != 180`) skips
filtering entirely for the 90/180 cardinals, so those are a distinct
third case.

**The predicate is THREE SEQUENTIAL MUTATIONS of one variable, not two
alternative routes** (corrected after the source read; an earlier draft
of this section, and the 7fb280d instrument, described them as
alternatives): svt_gen.c:9217 seeds need_bottom from
`extend_modes[mode] & NEED_BOTTOMLEFT`; :9218-9220 force it to 0 when
use_filter_intra; :9221-9222 OVERWRITE it with `is_dr_mode ?
p_angle > 180`. The effective value is the LAST WRITE. Our D2 never
picks filter-intra, but the sequence is recorded because a caller that
re-derives any of it is re-deriving reference logic (see the design
policy below).

**The mechanical link (the cleanest single citation).** The actual
gathers are gated on the pixel counts being non-zero: the bottom-left
gather on `n_bottomleft_px > 0` (:9230) and the top-right gather on
`n_topright_px > 0` (:9261). Our CS4 luma path passed
`n_bottomleft = 0` as a literal, so **no gather happened at all** - the
extension was not merely "wrong data", it was never read, and the
footprint was filled by the `memset` repetition at :9237 instead. That
was the direct causal chain from the hardcoded 0 to the divergence, and
it is the single link step 2 checked first.

### RT10 step 2 - the measurement (7fb280d, diagnosis only)

Instrumented the THROWAWAY dav1d 1.5.4 build at **%TEMP%\dav1d_td4**
(an extracted source tree with NO .git - a SEPARATE copy from the
in-repo gitignored arbiter at third_party/dav1d, which was never
patched) and the generator's CS4 luma gather, for c8's bidx 2 only.

**dav1d dump** (leaf bidx 2, reported as `bx=8 by=0` because t->bx is in
4-PIXEL units; mode 7, 16x16 luma): `angle = 203` (so p_angle is
measured, not assumed), `intra_edge_filter = 1`, `edge_flags = 0x9` with
`EDGE_I444_LEFT_HAS_BOTTOM` SET carried structurally by `sb_has_bl = 8`,
`filter_strength = 2`, `upsample_left = 0`. The window it was handed:
`bottom_left[16] = 63 62 61 60 59 58 56 55 54 53 53 51 51 51 51 51`,
`left_col[16] = 45 44 44 43 42 41 41 40 39 38 36 36 35 35 34 34`,
corner `34`.

**Our dump** (same leaf): `mode=7 p_angle=203 is_dr_mode=1 n_top=0
n_topright=0 n_left=16 n_bottomleft=0`, `num_left_pixels_needed=32`,
**`gather_happens=NO`**, giving `left_col[16..31] = 45` repeated 16
times.

**The diff - 16 of 16 positions differ:**

| pos | dav1d bottom-left | ours (memset fill) |
|----|-------------------|--------------------|
| 0-3 | 63 62 61 60      | 45 45 45 45        |
| 4-7 | 59 58 56 55      | 45 45 45 45        |
| 8-11| 54 53 53 51      | 45 45 45 45        |
| 12-15| 51 51 51 51     | 45 45 45 45        |

dav1d: 11 distinct values, range 51..63 - a smooth ramp, real
reconstructed data from bidx 5. Ours: 1 distinct value. The two sides
AGREE on the 16 gathered left-edge pixels (ours `34 34 35 ... 45` is
dav1d's `45 ... 34 34` reversed - the same ramp, opposite indexing);
only the extension we never gathered diverges. That asymmetry is what
identifies the block beyond doubt.

**The Z-order availability asymmetry, measured:** `LEFT_HAS_BOTTOM = 0`
at bidx 1 (`bx=4 by=0`, also mode 7) and `= 1` at bidx 2 (`bx=8 by=0`).
The below-left really is unavailable at bidx 1 and available at bidx 2 -
the first block where the extension should have been gathered, exactly
as the candidate predicted.

**Three ways the measurement could have been misread, all resolved by
measurement rather than assumption:**
1. *Which need_bottom route fired* - resolved as the p_angle branch
   (203 > 180, is_dr_mode true), not the extend_modes seed.
2. *The cardinals as a third case* - not conflated: mode 7 gives
   angle 203 and the filter fired (`filter_strength = 2`), so it is not
   on the :9303 skip path.
3. *That no gather happens at all* - confirmed directly as
   `gather_happens=NO`, the strongest form of the causal chain.

**Reconciled byte counts** (the cross-check discipline, against
verify_decode4.ps1): c8 luma 794/4096, c4 luma 3674/**4096** (the
denominator 4094 in 7fb280d's commit message is a typo; the 3674 count
is correct). Both identical to 60f161f's figures, confirming the
instrumentation changed nothing.

**Two defects in the instrument itself, which is the class's THIRD
instance of asserting from reading instead of from the output:**
- The instrument reported the two need_bottom sources as an OR
  (`need_bottom_dr || need_bottom_nondr`), which misstated the
  reference's sequential overwrite; the instrument now prints the
  sequence and the last write.
- Its first trace gate was `t->bx == 2` and produced NOTHING, because
  t->bx/t->by are in 4-pixel units and the recon loop steps by the TILE
  size, not the block size (bidx 2 is bx=8). The gate was opened to all
  16 calls and the units read off the data rather than converted by
  hand - which also confirmed the call order is the Z-order walk.
  (The earlier two instances: the D203 LUT row reported from a handoff
  transcription while the source was on screen, and the `[int]`-rounding
  bucket sum in the divergence map.)

### RT10b - the fix (9649fbc)

Two sites together, as the b2ec0b7 lesson demands: the generator's CS4
luma edge gather (composition.c) AND the l6 encodeFrameChromaQ mirror
(pipeline.cpp - the four decideBlockMode* calls plus
buildIntraPredictors). Both previously passed the literal 0.

- **Availability gate:** `zpos[bl] < zpos[bidx]`, the below-left leaf
  being (by+1, bx-1). On this axis, unlike the top-right,
  availability IS decode-order dependent - the top-right case is
  structural (falsification 1 above), the bottom-left is not.
- **Gather:** the extension continues the left column downward,
  `left[lumaB + j] = recon(px-1, py + lumaB + j)` for j in [0, B),
  passed through the EXISTING `n_bottomleft_px` argument so the
  builder's gather and the :9237 memset needed no change.
- **num_left_pixels_needed = txhpx + txwpx = 32** at 16px (:9224).

**GATE at closure, measured in the 9649fbc run (not from a report):
GATE diff-0, 421/421 lines, 884980 B.** The pre-RT10b value was 884961 B
(202381b), so the +19 B is this slice's regen. Suite 9/9 Release
(full ctest, 277.91 s), and the CS4 walk test is 592/592 - up from 588 -
so the l6 mirror reproduces the generator's bytes including the new
gather. Traces: `-S 8` MATCH 554 = 554, `-S 4` MATCH 999 = 999, both at
offset 0 (a content-only slice must not move the parse). The
divergence map reconciles at 0 of 16 divergent leaves (c8) and 0 of 64
(c4), matching the verifier's 0/4096 on both.

**DESIGN POLICY, stated so the next agent inherits the rule and not
just the diff: the caller supplies AVAILABILITY (pixels); the verbatim
extract OWNS USE. No second copy of reference logic in a caller.** The
caller does not evaluate `is_dr_mode && p_angle > 180` - the extract
already owns that sequence (svt_gen.c:9216-9224). The OR-vs-overwrite
defect existed precisely because the instrument reached for a second
copy; removing the duplication removed the failure mode.

### Conformance matrix (honest, per-scope - do NOT average these)

Re-measured 2026-11-01 at `927e697` (the RT21 fix); each row's status was
changed by the commit named in the last column. Instruments: the libdav1d
route `tools/verify_decode4.ps1 -Color N` (exit 0 on all four) plus the
explicit both-decoder walk (ffmpeg `-c:v libaom-av1` and `-c:v libdav1d`,
the decoder flag BEFORE -i) - 0 divergent bytes on all twelve planes,
re-measured 2026-11-01.

| artifact | Y | U | V | full-plane | last change |
|---|---|---|---|---|---|
| c16 | 1:1 (0/4096) | 1:1 (0/1024) | 1:1 (0/1024) | **1:1** | CS5 (CS5b/CS5c) |
| c32 | 1:1 (0/4096) | 1:1 (0/1024) | 1:1 (0/1024) | **1:1** | CS5 (CS5b/CS5c) |
| c8  | 1:1 (0/4096) | 1:1 (0/1024) | 1:1 (0/1024) | **1:1** | CS7 (`5ce0224`) |
| c4  | 1:1 (0/4096) | 1:1 (0/1024) | 1:1 (0/1024) | **1:1** | RT21 (`927e697`) |

The five grayscale artifacts are content-1:1 per geometry (the table at
the top of this file), so the committed artifact set is TWENTY-ONE .obu files
(nine keyframes + `structural_inter_64.obu` + `structural_inter_64_g32.obu`,
the two forced-inter 2-frame streams, + `structural_inter_search64.obu`,
the P2-10b searched-decision 2-frame stream, + `structural_inter_search64_g32.obu`,
the P2-11b searched 2x2 grid 2-frame stream, + `structural_inter_search64_compound.obu`,
the P2-12b 3-frame multi-reference + compound stream, +
`structural_inter_search64_masked.obu`, the P2-12d 3-frame masked-compound
stream, + `structural_inter_search64_obmc.obu`, the P2-13a 2-frame OBMC
motion-mode stream, + `structural_inter_search64_warped.obu`, the P2-13b
2-frame WARPED stream, + `structural_inter_search64_gm.obu`, the P2-14a
2-frame GLOBALMV stream, + `structural_inter_search64_gm_rot.obu`, the
P2-14b 2-frame ROTZOOM GM stream, + `structural_inter_search64_ifs.obu`,
the P2-15a 2-frame IFS switchable-filter stream, + `structural_inter_
search64_interintra.obu`, the P2-15b 2-frame inter-intra stream; plus their
committed recons
`inter_search64_recon.raw`, `inter_search64_g32_recon.raw`,
`inter_search64_compound_recon.raw`, `inter_search64_masked_recon.raw`,
`inter_search64_obmc_recon.raw` and `inter_search64_warped_recon.raw`
(6,144 B each) and `inter_search64_gm_recon.raw` / `inter_search64_gm_rot_
recon.raw` / `inter_search64_ifs_recon.raw` / `inter_search64_interintra_
recon.raw` (12,288 B = keyframe + inter Y/U/V recons; the two GM raws use a
hash keyframe)),
all content-1:1 on every plane/frame.

**Full-plane color conformance is 4/4, CLOSED at `927e697`.** c8 went from
`U 165/1024, V 205/1024` to exact on all three planes at CS7. c4 went from
`U 244/1024, V 287/1024` to Y and U exact at CS7, and its remaining
V-only defect - 43 of 1024 bytes, first at 647 - was the chroma
above-right Z-order gap, closed by RT21. The defect, kept as the record of
what the RT21 slice closed:

    c4 V plane, 43 of 1024 bytes, first differing byte at offset 647,
    across exactly four 4x4 UV leaves:
      leaf 41 (row 5, col 1)   8 bytes
      leaf 42 (row 5, col 2)  16 bytes
      leaf 48 (row 6, col 0)   3 bytes
      leaf 56 (row 7, col 0)  16 bytes

**The per-leaf counts are 8, 16, 3, 16 - three of the four were PARTIAL.**
That was the most diagnostic fact in the row and it is what pointed at the
gather's EXTENT or the Z-order predicate rather than at a block being
predicted wrong outright - and it was the Z-order predicate: the
above-right gather was structural-only, and leaf 41's owner block walks at
zpos 36, one step after the leaf's 35, so the gather read zeros from the
zero-initialised cabove[65] and the decided D45 predicted 0 where the
reference reconstructs 255. The RT21 regen moved exactly those 43 bytes,
every one to 255, plus the b41[2] eob 16 -> 0 (b48[2]/b49[2] 1 -> 0
cascade). While the defect stood it was deliberately NOT rounded to
"3 of 4 conform"; the same discipline applies to the closed state - the
commit that changed each row is named in the table, not averaged away.

**The pins held, and held for a derived reason.** ecs416_*, ecs432_*,
tu_color16 (133 B) and tu_color32 (165 B) are byte-identical. That was never
a prediction - the bottom-left rule provably does not fire at grid <= 2, so
those two artifacts could not change. They are the evidence that the gate is
right rather than merely inert. The CS7 regen moved 13 gate lines and every
one was chroma-side: `ecs4{4,8}_{bytes,modes,eobs,coeffs,recon_u,recon_v}`,
with `ecs44_recon_y` and `ecs48_recon_y` changing in **0** lines. The RT21
regen moved 5 gate lines, also all chroma-side, and the luma lines changed
in **0** lines again - the luma top-right twin is measured live and PARKED
(docs/todo.md section 9, the RT21 entry), because consuming it would
change emitted luma content.

### The chroma residuals (RESOLVED: CS7 `5ce0224`, then RT21 `927e697`)

The text below is the pre-CS7 record of why the chroma side needed its own
measurement slice before any fix; both residuals have since landed and
closed - see the matrix above and the RT19/RT20/RT21 entry in
docs/todo.md section 9.

c8 U 165/1024 and c4 U 244/1024 remain, and they need their own
MEASUREMENT slice (the chroma analogue of RT10 step 2) before any fix.
A confirmed luma mechanism implies NOTHING about them: the chroma
chains run buildIntraPredictorsUv, a different builder with its own
edge setup and its own n_bottomleft call sites, and dav1d's U/V edge
availability comes from a SEPARATE dav1d_prepare_intra_edges call
handed LUMA coordinates (recon_tmpl.c:1455-1478) - so the flags are not
even the same variables. enable_intra_edge_filter = 1 is already
correct in the v3 header (generator :2544) and was confirmed set on the
decoder side too - the FOOTPRINT is the suspect, never the flag.
