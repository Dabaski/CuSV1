# Production-Readiness Roadmap - av1_gpu_pascal

NOTE: this file was recreated 2026-09-23 (FS6) after the original untracked
copy was deleted in error, then RESTORED THE SAME DAY by the court from its
session record, merged with the FS6-era register. The production roadmap
(sec. 1-sec. 9) is the deliverable the boss requested; sec. A0 + the lesson register
carry the live slice-level state.

Purpose: the complete work inventory between the current verified state and
PRODUCTION-READY - defined as the step before the "ffmpeg blueprint" phase
(integrating the encoder behind a real consumption pipeline) can start.

**CURRENT DIRECTION (2026-12-17):** the active goal is a full-parity,
bit-exact, production-ready encoder (every mode, tool and setting); FFmpeg
integration follows once production-ready. The 2026-12-10 "GOAL ACHIEVED
under interpretation (a)" is WITHDRAWN as a completion claim - it described
the coverage campaign at its ratified wall ceiling, not a working encoder.
Reference-line coverage is 74.4% (111,418/149,812, wall-inclusive; re-
measured 2026-12-23 by tools/coverage.ps1, identical to the 2026-12-17
re-measurement after the A2 pass-3 AND A5/A7 pass-4 resets of 2026-12-17 -
the 75.6% / 75.4% headlines are pre-reset history, see
docs/coverage_rebaseline_2026-12-17.md); it is NOT a completion metric. WIRED
SHARE is 44.2% (49,240 / 111,418 covered lines in areas wired into the
emission) and INDEPENDENCE is 19 of 114 test files carrying a golden/
committed oracle - both are part of the same number, not optional
companions.
The M1 forced-decision-inter plan and the reset program are recorded in the
USER DIRECTION (2026-12-17) entry at the end of this file and in
docs/production_program_2026-12-17.md. Read those before planning.

North stars (AGENTS.md):
1. Bit-exact 1:1 with the PINNED vendored SVT-AV1 reference
   (third_party/SVT-AV1, upstream commit
   `fd116158a00986d923db8a1fdddd0dbd5fd0e240`, 2026-08-15). Every algorithm
   traceable.
2. Production-ready: not just correct - fast, robust, validated, packaged.

How to use this file:
- Statuses: [x] DONE (court/Luna-verified) - [~] IN FLIGHT - [ ] OPEN -
  (P) PARKED with a named trigger.
- Every OPEN item lands as AGENTS.md slices: TDD nano-cycle, RED evidence,
  one slice = one commit, full suite + GATE green, measured values only,
  citation grep, goldens via tools/golden_gen, deviations named.
- CONFORMANCE RULE (the TD-series lesson): internal writer/reader agreement
  proves self-consistency, never conformance. Every new bitstream surface is
  settled by the REAL DECODER (libdav1d / aomdec / ffmpeg) - content-1:1
  against the generator's recon, per geometry and per configuration.
- LESSON REGISTER (paid for in blood, applies to every item below):
  * A named deviation is a deferred bug with a timestamp (TS1 q_ctx=0 slice
    -> the TD4/TD5 root cause).
  * Self-consistent gates cannot see shared-port bugs (TD1's void claim;
    the FS2-delta and FS5b S==16 drive omissions - both caught by
    bit-exactness tests against production, provenance.md deviations #10).
  * Weak fixtures are defects (constant/ramp edges, spot-checked ranges).
  * Range conditions are enumerated, never spot-checked (R-series rule).
  * Measured values only; full rebuild before any ctest claim.
  * Coincidence-passing fixtures are exposed by MUTATION, not hope (FS5a:
    uniform grids pass under fresh-INVALID ctx; the wiring's necessity was
    proven by corrupting the lookup and watching the test fail).
  * Decoders align frame dims to 8 pixels: a 4x4 frame is an 8x8 node with
    forced SPLIT and 4-symbol partition reads; a 4x4 TU exists only as a
    partition leaf (FS5c, dav1d 1.5.4 trace-verified).
  * DERIVE, DO NOT TRANSCRIBE - and the rule covers DESIGN CONSTRAINTS, not
    just measurements. When a test's expected value is a function of
    structure the code already computes, derive it from that structure.
    A hand-transcribed literal is indistinguishable from a correct value to
    the reader, it keeps asserting a stale number after the structure
    changes, and the suite stays GREEN on a wrong expectation - which is
    the same failure as a coincidence-passing fixture, one level up. Live
    instance: the chroma bottom-left fix (section 9) must derive the
    per-geometry gather count from the zpos map plus the committed gate
    modes. If the derivation is awkward, fix the ergonomics of the
    derivation; never fall back to literals.
  * A constraint that lives only in a session exchange has not been
    recorded. Session context is not a durable surface: a brief
    reconstructed from the repo will silently lose anything not written
    down, and the loss is invisible because the work still looks like it
    was specified. Put constraints where the next reader actually looks,
    before the work starts - not in the commit message, which is the one
    place a future session will not read.
  * A falsifier is the FINDING, not an expectation to adjust. If a
    prediction fails, report the failure and what it implies. An
    expectation quietly edited to match its result has produced zero
    information while looking exactly like a passing test.
  * A check whose COVERAGE you cannot demonstrate is indistinguishable
    from a check that is working. A stale instrument and a clean tree
    look identical, and a scan of a clean tree proves nothing about a
    check that would have fired on a dirty one. So a numeric-claim
    auditor gets a SELF-TEST that must fire on a constructed bad case,
    not just a tree scan. Live instance: `tools/doc_audit.ps1`'s gate
    byte check needed THREE jointly-necessary conditions - the line
    names the gate file, the unit is `B` and not `bytes`, and the
    figure's punctuation matches the regex - and no stale line in the
    tree met all three, so it reported 0 mismatches over four wrong
    gate figures. The sharpest was the third: the comma branch was
    `{2,3}` comma-groups, and a figure written the ordinary way
    (`884,953 B`) carries exactly ONE, so the file's own gate figure
    was invisible to the check guarding it. Fixed in 32b2c57
    ({1,3}, `B\b|bytes?\b`); self-test now passes 4/4 and the live
    scan finds 6 gate candidates where the pre-fix scan found 4.
    The two patterns, run against the real figures in this repo,
    which is the whole finding in four lines (old was
    `(\d{1,3}(?:,\d{3}){2,3}|\d{6,9})\s*B\b`; new is the same with
    `{1,3}` and `(?:B\b|bytes?\b)`):
      `884,953 B`      old NO  -> new MATCH
      `884,980 bytes`  old NO  -> new MATCH
      `884980 B`       old YES -> new MATCH
      `1,770,750 B`    old YES -> new MATCH
    The two "old YES" rows are why the check looked alive: it was
    matching the unpunctuated form and the three-comma-group form, and
    the ordinary one-comma form is what every number in this file
    actually uses. **That makes three jointly-necessary conditions, not
    two** (file named, unit is `B`, punctuation matches), and each of
    the three presents as a condition that merely looked narrow.
  * A NARROW condition is a broken conjunction in disguise, and it
    does not look like one. Three in one arc: a `bcf16_modes` parser
    written for the ecs4 shape (misfires on the colon and the
    three-per-leaf arity), the `1>` UTF-16 redirect, and the gate byte
    check above. None reads as suspicious on its own; each looks merely
    format-sensitive, merely awkward, or merely cautious. The useful
    form of the rule is therefore not "audit the regexes" - it is that
    any condition guarding a claim should be checked against the exact
    shape the claim is actually written in, and the fix is a
    self-test, not a wider pattern.
  * **A BRIEF IS NOT A SOURCE.** Every figure handed to an agent must be
    re-derivable from the working directory, or it is not citable - and a
    brief that pairs numbers from two different SUBJECTS invites a
    cross-subject comparison, which is a wrong number wearing a comparison's
    clothes. Live instance, and both parties were wrong in different ways.
    A brief offered the throwaway dav1d's luma as "Y max 255, mean 233.5"
    against ffmpeg's "94/24.0". Measured 2026-09-29: 94/24.0 is real and is
    **color4** under ffmpeg `libaom-av1` (Ymin 0 / Ymax 94 / Ymean 23.9629),
    and it reproduces exactly; the 255/233.5 half is the throwaway's figure
    on the same artifact, from a decoder now retired and un-citable. Two
    errors, and they compounded. The brief cited a **%TEMP% measurement as
    though it were citable** - the exact failure the evidence contract exists
    to prevent, committed four commits after the contract. And the agent
    compared the throwaway's **color16** figures against that color4 half, so
    the two numbers being compared were different artifacts - that half was
    the agent's, not the brief's. **THE RULE, in the form that generalises:
    if a figure in a brief cannot be re-derived, that is a FINDING ABOUT THE
    BRIEF, not a defect in the number, and the correct response is to
    measure the subject and report which subject you measured.** Note the
    direction of harm: a brief is the one input with no provenance of its
    own, so it is exactly where a recollection enters the tree wearing the
    appearance of a measurement. Re-measurement is not scepticism about the
    brief; it is the only way to find out which artifact a number is about.
  * **A CLAIM WHOSE ARITHMETIC DOES NOT FOLLOW FROM THE TABLE IT QUOTES
    IS WITHDRAWN, and the shape is worth more than the story.** RT17's
    D45 diagnosis is WITHDRAWN, and the register carries the shape rather
    than the incident because the failure was caught by re-reading one line
    - the cheapest instrument in the repo, and one that runs while thinking.
    The premise was that `kModeToAngle[3]` is 0, so `pAngle` is 0. The table
    at `src/l4_intra/intra.cpp:476` reads
    `{0, 90, 180, 45, 135, 113, 157, 203, 67, 0, 0, 0, 0}` - **index 3 is
    45**, not 0. pAngle is therefore 45, which lands in the first dispatch
    branch at `intra.cpp:796` (`angle > 0 && angle < 90`). The 0 the report
    read is at **index 0**. The same report also cited `intra.cpp:3` for a
    table that lives at :476, so the citation itself did not point where the
    claim was.
    **Two things made it register-worthy rather than a discarded draft.**
    First, the blast radius of acting on it: the proposed fix would have put
    a new code path into `intra.cpp` AND into
    `tools/golden_gen/svt_gen.c`, and the second of those changes the GATE,
    `expected_primitives.txt`, and all nine committed `.obu` artifacts. A
    one-line arithmetic slip with that much behind it is exactly what a
    measured derivation exists to catch - and note the asymmetry, because it
    is the practical lesson: a claim whose only instrument was a REASONING
    step is one refutation away from being believed. Second, the report's
    own symptoms should have falsified it earlier. It needed TWO mechanisms
    for one alleged cause (a static-zero buffer at one leaf, a stale buffer
    at another), and its own discriminator contradicted it: **12 D45 chroma
    leaves, 2 divergent** - a dispatch that wrote nothing would have broken
    all twelve. A claim whose own evidence requires extra mechanisms and
    then contradicts the mechanism is not a diagnosis; it is a pattern that
    has not been explained yet, and those are different artifacts. Say so.
  * **A CLAIM WHOSE ONLY INSTRUMENT WAS A REASONING STEP IS ONE
    REFUTATION AWAY FROM BEING BELIEVED - and the cheapest instrument in
    the repo is re-reading the line you cited.** The companion to the
    commit-count lesson above, supplied by RT18, and the contrast is the
    whole lesson. RT17's premise was an arithmetic slip INSIDE a
    derivation, over a table it had itself quoted: it read index 0 of
    `kModeToAngle` where it needed index 3, and it survived two reports
    because the derivation was internally plausible. Nothing in it was
    wrong-looking. It was refuted by opening `src/l4_intra/intra.cpp:476`
    and counting the array - no build, no decode, no gate run. RT18, on
    the same defect, **flagged its own derivation-vs-measurement boundary
    unprompted**, saying which of its four items was derived and which
    was read. **That self-flag is the reason the slice is trustworthy, and
    the difference between those two reports is the difference between a
    claim that nearly landed a gate-moving change and one that did not.**
    The asymmetry is the practical rule: a real decoder would have
    refuted RT17 immediately and would have told you nothing about WHICH
    step was wrong. Reading the cited line gives both. So: when a claim
    rests on reasoning rather than a measurement, re-read the cited line
    before the reasoning gets any further - it is the instrument that
    runs while thinking, and it is the one most often skipped precisely
    because the derivation in front of you feels like work.
  * **A NEGATIVE RESULT IS A RESULT, and it is the easiest kind to lose.**
    RT18 eliminated a suspect rather than naming one, and the elimination
    is the durable artifact: it retires RT17's diagnosis in full, and a
    report that says "this is not it" saves the next session the work of
    re-deriving that. Record it in this register, not in the commit that
    found it. **Declining to name a mechanism is the standard here, not a
    gap** - three candidate accounts of the same recon can be mutually
    exclusive, and naming the most plausible one before a test forces it
    puts a claim in the tree that later work has to disprove rather than
    merely fail to confirm. A mechanism in the docs ahead of its test is
    the shape this arc keeps refusing.
  * DELETE NOTHING that is evidence. When a fix makes an instrument's
    own written claim stale, the instrument was RIGHT and the comment
    was wrong. 32b2c57 kept the false 884,980 in the file, annotated,
    because removing it would have deleted the evidence for the very
    defect; the self-test carries the proof instead. Same logic as the
    frozen pre-fix fixture `cs7_prefix_baseline.inc`: a post-change
    artifact cannot serve as its own baseline.
  * A claim about WHAT A COMMIT CONTAINS is measured with git, never
    inferred from a commit count or from who was working on what. The
    trap is an inference running BACKWARDS: "this file has one commit,
    so it did not exist at the later commit" is false, because a file
    created at X exists at every commit after X. Both the 09690c7
    briefing and 32b2c57's own message made that inverted inference in
    the same direction on the same fact, about `doc_audit.ps1` at
    `db83ea2` (created at b246d44, which IS an ancestor - verified with
    `git merge-base --is-ancestor`). Corrected in 09690c7. "N
    commits" and "exists at commit C" are different claims and only the
    second is load-bearing.

------------------------------------------------------------
A0. SLICE-LEVEL STATE (the live register)
------------------------------------------------------------

- [x] FS-series CLOSED (2026-09-23): full-size lossy emission at every
  geometry. FS1 ectx32/ectx64 (8.3M assertions); FS2 per-size drives +
  the 64x64 scan-contract settle; FS3 4x4/8x8/32x32 emission + the
  in-chain tx-type gate fix; FS4a the fs264_rt root cause (tile_buf[256]
  overflow) + FS4b 64x64Q emission; FS5a the running partition-context
  wiring + fs5g32 grid gate (4e0a685), FS5b the per-geometry artifacts
  (a853ac9), FS5c ALL FIVE artifacts content-1:1 in the real decoder
  (687625f) - d4 30B 64/64, d8 30B 64/64, d16 44B 256/256, d32 47B
  1024/1024, d64 441B 4096/4096 (tools/verify_decode4.ps1 -Geometry);
  FS6 docs currency (8edc02d).
  - [x] CS-series LANDED (CS0-CS5c) + CS7 fix LANDED (5ce0224) + RT21 fix
    LANDED (927e697): the chroma entropy + emission + the color container +
    the four color artifacts - register entries in section 1.1; full-plane
    conformance **4/4 CLOSED** (color16/color32 from CS5; color8 joined at
    the CS7 bottom-left gate; color4 was the last divergent one - V 43/1024
    first at 647 over UV leaves 41/42/48/56 - until the RT21 chroma
    above-right Z-order gate closed it; the RT19/RT20/RT21 record is in
    section 9).
- [x] RT-series (the chroma/edge conformance chase): RT1 the /RTC
  fixture fix, RT6 the tree-order leaf emission, RT7-a/b the
  cross-decoder instrument + the chroma FI flag surface, RT9 the
  intra-chroma tx-type LUT + per-pass 1D selection, RT10/RT10b the
  bottom-left edge extension (the luma residual eliminated), CS7
  step 1 phases (a)/(b)/(c)/(c2) the chroma bottom-left mechanism
  CONFIRMED at BOTH c8 and c4; the full record in
  docs/decode_conformance.md.
- [x] **The chroma bottom-left FIX is LANDED (CS7, 5ce0224) and this
  register said otherwise.** The item below used to read "NEXT SLICE -
  the chroma bottom-left FIX" as an open `[ ]` while the entry ABOVE it
  recorded the same fix as LANDED at `5ce0224`. Both statements were in
  the live register at once, and one of them was false. Closed now: the
  spec text it pointed at is section 9 of this file, whose own
  obligation list at the end of the entry is the record of what landed.
  **Recorded because the failure is the one this arc keeps refusing, not
  because the item mattered.** A live register that contradicts itself is
  indistinguishable from a correct one to a reader who does not re-measure
  it, and this file is the one a future session consults FIRST to decide
  what to do next - so a stale line here does not merely mislead, it
  misdirects the next slice. The general rule, and it is cheap: **when a
  commit lands, the register entry that describes it moves in the SAME
  commit.** A fix whose registration is deferred is a red register, and
  the register is the file whose job is to be true.
- [x] **RT18 - the c4 chroma divergence is CHROMA-PATH-SPECIFIC. A NEGATIVE
  result: this retires RT17's diagnosis in full, and it does not name a
  replacement.** Recorded here because a negative finding that eliminates
  a suspect is the easiest kind of result to lose, and the next session
  would otherwise re-derive the same suspect. **The finding:** luma D45 at
  c4 is **14 leaves, 14 exact**; chroma D45 is **12 leaves, 2 divergent**
  (41 and 48). Same mode, same angle 45, same `drZ1`, same host dispatch
  at `intra.cpp:796`. A fault shared by all 12 chroma leaves would have
  to be a fault of the shared path, and the two that diverge are the two
  that do not share it. The earlier report's own discriminator - 12
  leaves, 2 divergent - already said this and was read as an oddity rather
  than as a refutation.
  **The derived half, and the derivation is flagged as a derivation.**
  `der[45] = 64` (counted from the literal at `intra.cpp:1070`), and
  `drZ1`'s loop `for (int r = 0, x = dx; ...; x += dx)` with
  `fracBits = 6` and `baseInc = 1` gives `base = 1 + r` and `shift = 0` at
  every row, so `pred[r][c] = above[1 + r + c]` with no interpolation,
  and with `above[] = 255` the prediction is 255 at all 16 positions of
  both roots. I re-derived that independently and it reproduces. RT18
  labelled this item as DERIVED rather than read, unprompted; that
  self-flag is why the slice is trustworthy, and it is the contrast the
  register entry on reasoning-step claims turns on.
  **The consequence, which is a result and not a dead end: THREE candidate
  accounts of the gate's recon at the divergent positions, and no two can
  hold** - (i) R = +254 with pred = 0, (ii) R = -1 with pred = 255, (iii)
  both correct and the recon write-back wrong. Not clean mod 256 either:
  +254 against -1 differ by 255, +3 against -4 by 7. So **the gate's own
  chroma recon is not reproducible from the gate's own coefficients plus
  any self-consistent prediction**, and the remaining question is which
  of the three is being written, not which arithmetic to apply.
  **NO CAUSE IS RECORDED HERE, deliberately.** RT19 is resolving it with
  a read of the builder's actual output. Naming a mechanism before that
  read would put a claim in the tree that later work must disprove rather
  than merely fail to confirm, and RT16's residual elimination stands on
  its own arithmetic - the PREDICTION claim does not, and nothing here
  touches either.
- [x] LANDED (FI1): the filter-intra DC-deciding fixture - the FI=1 emission
  path now has a committed-fixture test (test_pipeline.cpp:5507, the 8x8
  4x4-grid fixture at q100). The D2 policy is UNCHANGED (FI stays parked as
  a candidate, pipeline.h:156): the fixture CONTENT makes FI_D157_PRED
  measurably win on block 3 (D2 argmin DC_PRED at SAD 75, FI table
  88/239/143/0/297, next-best 13-candidate 141) and the decision-override
  layer lives ONLY in the test walk (a block-for-block mirror of the
  production encodeFrameAuto4x4Q walk), so no committed artifact or gate
  line moves (GATE re-measured 884,851 B, diff 0). The walk emits
  [skip][kf][FI][tokens] with writeFilterIntra carrying flag=1 +
  FILTER_D157_PRED on b3 (11 bytes 90 d7 bd 22 4b e0 aa 79 9e 85 20, eobs
  0,10,13,0) and the l7 reader round-trips content-exact per block with
  CDFs equal; both flag branches fire in one walk (b1 flag=0, b3 flag=1).
  The production call sites still hardcode FILTER_INTRA_MODES - asserted
  in the same test (Part A). Suite 9/9 (273.77 s); coverage unchanged
  (20,659/157,718 = 13.1%, tests are not reference lines).
- [x] RESOLVED (FS5d, c3e352a): the 64x64 dual-domain unification - the
  emission case runs the compacted 1024-position token domain; the
  legacy/GPU callers keep the 4096-wide facade; unification = a
  1024-position GPU quant kernel + bench protocol. The 2026-12-23 commit
  c3e352a added quant_dequant_64x64_token and collapsed the emission-relevant
  call sites to the token domain; the dormant 4096 facade stays for host
  cross-checks.
- [~] NAMED FOLLOW-UP (M1-a2b): the full SVT-faithful quantizer-table port -
  svt_av1_build_quantizer (md_config_process.c:101-152) across every
  plane/qindex/txsize to build a faithful l16 QuantTableBases (the carrier
  the coding-loop quantizeInvQuantize consumes) is a PREREQUISITE of the
  RD-parity phase, NOT the M1 spine. The M1 spine's quantize wall backend
  (src/l19_encoder/quantize_adapter) goes directly through the l3 ported
  quantizer (buildQuantTables + quantizeFpNxN, the same FP primitive the
  intra emission path calls, pipeline.cpp:648), qindex-driven, single-qindex,
  usingQmatrix=false, rdoq/shave off, me=nullptr (no l16 carrier). Per-qindex
  QuantTableBases + full rdoq/shave/QM land at RD parity. Trigger: the
  RD-parity phase (explicit user gate) begins.
- [~] PENDING: Luna's full audit of the FS/TD state at series close.
- [~] STATE REFRESH (2026-11-04, second pass, after CDEF2 + AN14 merged
  to master at 8795371):
  everything done so far, so the next slice does not have to infer it
  from the per-entry history. LANDED on master: the l0-l8 layers
  (transforms/quant, intra, motion scaffolding, entropy+od_ec, bitstream
  assembly + nine committed .obu artifacts, all decode content-1:1 via
  ffmpeg libaom-av1 + libdav1d), the AN-series AN1-AN17 COMPLETE
  (mean/variance family, histogram, downsample2d, b64Variance, the
  screen-content pair, luma-dominant, the pad family, the HME
  downsampling driver, the fft1d+fft2d float kernels, the noise-util tx
  family + OD_DIVU table, the noise strength solver, the flat-block
  finder + noise model init/update) and the A8 campaign DF1+DF2+CDEF1+
  CDEF2 (the deblocking kernel family + the CDEF find_dir/filter/
  fb-lbd/copy family, all in src/l10_filters; CDEF1 came via 416dfa1/
  5b8ed9b/e136487, CDEF2 via 80b95cb, AN14 via fccaa4e/8795371).
  MEASURED NOW (2026-11-04, this tree, by the instruments): ctest 11/11
  passed, 0 failed, 277.83 s; GATE byte-identical 884,851 B, 421 lines,
  diff 0; portable-C coverage 15.9% (25,097 / 157,718); cite_check 506
  citations, 495 resolved in-tree, 0 out-of-range, 11 unresolved (the
  known external set); doc_audit PASS + self-test 4/4. Phase B COMPLETE
  (AN12-AN14 landed 2026-11-02..04). STILL OPEN: CDEF3 (enc_cdef
  mse/search + svt_aom_fill_rect, the last named A8-kernel item; the
  pick_cdef_from_qp/finish_cdef_search spans are struct-walled, named);
  Phase C/D (AN18-AN22) parked behind A3/GOP per the decomposition
  above; after those, the remaining portable-math blocks named by the
  scouts: the restoration boxsum/selfguided/wiener-solver math
  (restoration.c :31-:962, Scout REST's tables ready) and the resize 1D
  kernels (resize.c :221-:430 + the :147-:219 closure, Scout D's
  tables ready). IN FLIGHT (this session): CDEF3 and LR1 as two
  parallel swarm writers, each in its own worktree off this commit per
  the AUTOSWARM.md scale-up pattern. Worktree hygiene: av1_a8 (a8-
  kernels at 80b95cb) and av1_an14 (an14-noiseutil at fccaa4e) are both
  ancestors of master now - their content is fully landed; RE-MEASURED
  later the same day: neither worktree is a stale checkout any more,
  both hold IN-FLIGHT uncommitted work (av1_a8: modified
  src/l10_filters/cdef.{h,cpp} + CMakeLists.txt, the CDEF3 writer;
  av1_an14: untracked src/l10_filters/restoration.{h,cpp}, the LR1
  writer) - do not remove these worktrees or reset their working
  trees; the hash-cited branch tips predate that work.
- [x] **AN-SERIES decomposition (AN0 scout, accepted by the judge
  2026-11-01; this section is its DURABLE HOME - the scout's report lived
  only in %TEMP%, which the evidence contract does not count).** 22
  ordered slices, Phases A-D, homes in src/l9_analysis (+ per-phase files
  as noted), tests src/l9_analysis/tests/test_*.cpp (doctest), CMake
  mirroring l5_motion; [G] marks a later GPU-twin slice. Per-file counts
  RE-MEASURED 2026-11-01 by the AN1 agent ([IO.File]::ReadAllLines |
  Where Trim, the coverage metric) - every scout figure reproduced,
  total 12,028: temporal_filtering.c 3755 / temporal_filtering.h 113 /
  noise_model.c 2210 / noise_model.h 324 / noise_util.c 361 /
  noise_util.h 53 / pic_analysis_process.c 1805 /
  pic_analysis_process.h 26 / pic_analysis_results.c 24 /
  pic_analysis_results.h 30 / resize.c 1945 / resize.h 62 / fft.c 212 /
  fft_common.h 806 / firstpass.c 210 / firstpass.h 92. Reference root:
  third_party/SVT-AV1/Source/Lib/Codec/.
  Phase A - RDO-feeding primitives (host): AN1 mean8x8
   (pic_analysis_process.c:194 + compute_mean.h:21) LANDED; AN2
   meanSquare8x8 (:220 + compute_mean.h:26) LANDED; AN3 the sub-mean pair
   (:242/:263 + compute_mean.h:31/:34) LANDED; AN4 interm_var_four8x8
   (:286/:313 + compute_mean.h:40) LANDED; AN5 calculate_histogram
   (:170/:188) LANDED; AN6 downsample_2d
  (:134); AN7 the b64 variance pyramid (compute_b64_variance :318); AN8
  the screen-content detectors (:1354, antialiasing-aware :1207); AN9
  luma-dominant (:1440); AN10 the pad family (:648, :745, :820, :858,
  :1549); AN11 downsample_filtering_input_picture (:1498) LANDED -
  PHASE A COMPLETE (all eleven slices, measured trajectory in the AN11
  register entry below). Phase B -
  FFT + noise model: AN12 fft1d kernels (fft_common.h:114-:330); AN13
  fft2d/ifft2d (fft.c:51/:108); AN14 noise_util (:20, :70-:104, the
  OD_DIVU table :114); AN15 the flat block finder (noise_model.c:399-:634);
  AN16 the noise strength solver (noise_model.c:104-:397); AN17 the
  noise model init/update (noise_model.c:636-:1147). Phase C -
  temporal filtering (parkable behind A3/GOP work): AN18 planewise
  filter primitives (temporal_filtering.c:930, hbd :1105, central :262);
  AN19 decay factor + expf table (:568-:737); AN20 firstpass pure
  accumulation (firstpass.c:133/:141). Phase D - resize (parkable):
  AN21 resize 1D kernels (resize.c:221-:430, 8-bit only); AN22 the
  resize_frame driver (resize.c:881).
  Coverage trajectory (the scout's arithmetic, derived not measured):
  Phase A ~1,185 ref lines -> ~+0.75 pt; Phase B ~2,140 (excl. grain
  params) -> ~+1.36 pt; Phase C ~600 -> ~+0.38 pt; Phase D ~480 ->
  ~+0.30 pt; full program excl. parked ~10,720 lines -> ~+6.8 pt; A11
  trajectory 0 -> ~9.9% after Phase A, ~27.5% after B, ~40% after C,
  ~44% after D.
  The three named exclusions (plus one): firstpass IS the rate-control
  first pass - output_stats (firstpass.c:83) writes into the TWO_PASS
  stats buffer, so port only AN20's pure accumulation and the rest waits
  for A9; temporal_filtering.c is GOP-coupled - the per-block planewise
  filters are portable, the driver is not (the subpel search drives
  interpolated references, A3 machinery); noise_model
  get_grain_parameters (noise_model.c:1159) writes AomFilmGrain - an A8
  bitstream surface, parked (film grain would invite golden-regen
  temptation for zero RDO value). The scout's fourth: the superres
  decision (resize.c:1165-:1416, scale refs :1686+) is RC-coupled and
  not sliced.
  SCOUT ANCHOR CORRECTIONS (found by the AN1 re-derivation, the table
  above carries the corrected values): svt_compute_sub_mean_8x8_c
  :225->:242, svt_aom_compute_sub_mean_squared_values_c :240->:263,
  svt_compute_interm_var_four8x8_c :264->:286,
  svt_aom_downsample_filtering_input_picture :1499->:1498. The compute_mean.h
  A12 cross-area question is named in tools/coverage_areas.txt (both the
  A11 and A12 rows), not silently resolved.
- [x] AN1 LANDED (2026-11-01): analysis::mean8x8, the first AN-series
  slice. New layer src/l9_analysis (CMake mirrors l5_motion: av1_analysis
  links av1_core; ctest target l9_analysis). 1:1 target svt_compute_mean_c
  at 8x8 - pic_analysis_process.c:194-216, declaration twin
  compute_mean.h:21 (A12-classified; both anchors cited), VARIANCE_PRECISION
  = 16 at pic_analysis_process.c:36. Derivation done BEFORE the test: uint64
  accumulation of every pixel row-by-row with the stride advance, then
  (sum << (VARIANCE_PRECISION >> 1)) / (width * height) - shift FIRST,
  truncating division, no rounding term (:211; contrast the decimation
  filter's (sum + 2) >> 2 at :157). At 8x8 that is sum * 4 exactly, so no
  8x8 test can discriminate shift-then-divide from divide-then-shift; the
  order is settled by the :211 citation, not by a test. RED: the test's
  compile failure (C1083 'analysis.h') captured before any implementation;
  GREEN: the port, zero warnings under /W4 /WX. Three assertions, all
  hand-computed: constant-128 -> 32768; stride-12 ramp 0..63 (sum 2016) ->
  8064, which discriminates a stride-ignoring implementation by
  construction; all-255 (sum 16320) -> 65280. The scout's RED sketch
  expected value ((128ull*64) << 8) / 64 = 32768 CONFIRMED by the
  derivation - no correction (the function name landed as analysis::mean8x8,
  not the sketch's computeMean8x8; the brief's name). Suite 9 -> 10
  targets, all green. GATE re-measured 884,851 B, diff 0. Coverage: A11
  0.00 -> 0.0015 (18 non-blank ref lines, pic_analysis_process.c:194-214);
  20,677/157,718 = 13.1% at one decimal - unchanged at printed precision,
  the movement is in the covered column.
- [x] AN2 LANDED (2026-11-01): analysis::meanSquare8x8, the 8x8 port of
  svt_compute_mean_squared_values_c - pic_analysis_process.c:220-240,
  declaration twin compute_mean.h:26, VARIANCE_PRECISION = 16 at :36.
  Derivation BEFORE the test: uint64 accumulation of src[hi]*src[hi]
  (uint8 promotes to int, 255*255 = 65025; 64 terms max 4,161,600), then
  (sumSq << 16) / (w*h) - shift FIRST, truncating division, no rounding
  term (:237). At 8x8 the division is exact for every sumSq (64 = 2^6
  divides 2^16) = sumSq * 1024, so no 8x8 test can discriminate
  shift-then-divide from divide-then-shift; the order is settled by the
  :237 citation. Cross-checks: the SSE2 twin
  svt_compute_mean_of_squared_values8x8_sse2_intrin
  (ASM_SSE2/compute_mean_intrin_sse2.c:76-114) sums all 8 rows and
  returns sumSq << 10 - consistent; the consumer variance formula
  (meanSq - mean*mean) >> VARIANCE_PRECISION (:415-417) needs meanSq on a
  << 16 scale, which sumSq << 10 on the 64-pixel sum delivers.
  SKETCH VERDICT: the scout's "9<<16 scaled" for a constant-3 block is
  CONFIRMED by the derivation: sumSq = 576, (576 << 16)/64 = 589824 =
  9 << 16.
  RED (captured): test_variance.cpp(52,5): error C2039: 'meanSquare8x8':
  is not a member of 'analysis'.
  GREEN: the 8x8 port, zero warnings under /W4 /WX. Three assertions:
  constant-3 -> 589824 (the square-vs-mean discriminator; NOT
  accumulator-discriminating, 576 << 16 fits uint32); stride-12 ramp
  0..63 (sumSq 85344 = 63*64*127/6) -> 87392256; all-255 (sumSq 4161600)
  -> 4261478400, which discriminates the uint64 accumulator (a uint32
  accumulator wraps at the << 16). Assertions 2 and 3 passed on first
  build and were proven discriminating by mutation checks (failing
  values in the commit message): stride-advance-removed -> 1146880;
  uint32 accumulator -> 20283392 / 33619968. The first mutation attempt
  was INVALID (the mutant failed to compile, C4100 unreferenced parameter
  under /W4 /WX, and the swallowed build output made the stale binary
  report 6/6 PASS) - recorded because a non-compiling mutation looks
  like a pass unless the build output is inspected.
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 272.62 s; GATE
  re-measured 884,851 B, 0 CR, 0 non-ASCII, diff 0; coverage A11 18 ->
  36 covered (the 18 non-blank ref lines of :220-240, measured with the
  coverage metric's own counter), total 20,677 -> 20,695 of 157,718 =
  13.1% at one decimal, unchanged at printed precision; the paired
  conformance count unchanged (9 artifacts, all content-1:1).
- [x] AN3 LANDED (2026-11-01): the sub-mean pair, TWO functions one slice:
  analysis::subMean8x8 = svt_compute_sub_mean_8x8_c
  (pic_analysis_process.c:242-261, declaration twin compute_mean.h:31,
  uint16 stride mirror) and analysis::subMeanSquareValues =
  svt_aom_compute_sub_mean_squared_values_c (:263-284, declaration twin
  compute_mean.h:34, generic w/h). Derivations BEFORE any test:
  subMean8x8's skip = vi + vi loop ASSIGNS skip in the for-update (never
  increments), so the summed rows are {0,2,4,6} - 32 px of the full
  8-wide row - then sum << 3 with NO division (:257); the commented-out
  formula (sum << 8)/(w*h/2) equals sum << 3 exactly (32 = 2^5 divides
  2^8), so nothing is lost. subMeanSquareValues: same mechanics gated on
  input_area_height, rows of SQUARES, then sumSq << 11 with NO division
  (:281) - the comment there drops the /2 and would give sumSq << 10 at
  8x8, but the LIVE code shifts 11 = (sumSq << 16)/(w*h/2), the HALF-area
  normalization; THREE anchors: the SSE2 twin
  svt_aom_compute_subd_mean_of_squared_values8x8_sse2_intrin
  (ASM_SSE2/compute_mean_intrin_sse2.c:15-51) returns << 11 at :50, the
  FULL-square twin returns << 10 at :113 (the 2x ratio IS the half-area),
  and the consumer variance formula (meanSq - mean*mean) >> 16
  (:415-441) is fed by BOTH branches of compute_b64_variance, so the
  scales must agree. 1:1 rule: port the CODE (<< 11 unconditionally), not
  the comment.
  RED (captured, one fixture both functions): test_variance.cpp(105,5)
  error C2039 'subMean8x8': is not a member of 'analysis' and
  test_variance.cpp(130,5) error C2039 'subMeanSquareValues': is not a
  member of 'analysis'. The brief's discriminator fixture: even rows 10,
  odd rows 200, stride 12 - the sub-mean (2560) differs from the full
  mean8x8 (26880) of the same block BY CONSTRUCTION, so a uniform fixture
  could not have passed trivially and none was used.
  GREEN: both functions, zero warnings under /W4 /WX. Four assertions:
  subMean8x8 -> 2560 (rows {0,2,4,6} sum 320 << 3; also
  stride-discriminating - a stride-ignoring mutant would read 4240 from
  bytes 0..63); subMeanSquareValues (8,8) -> 6553600 (sumSq 3200 << 11;
  the full meanSquare8x8 of the same block is 1313996800); (8,9) ->
  8192000 (rows {0,2,4,6,8} = ceil(9/2) rows, sumSq 4000 - pins the
  generic loop's odd-height mechanics the only live caller (8,8) cannot
  see); (4,4) -> 1638400 (sumSq 800 << 11 - pins the HARDWIRED shift: a
  comment-faithful (w,h)-derived shift would be 13 at (4,4), i.e.
  6553600). Assertions 3 and 4 passed on first build and were proven
  discriminating by mutation checks (captured values in the commit
  message): skip < height-1 -> 6553600 != 8192000 (only the odd-height
  assertion failed); comment-faithful shift -> 6553600 != 1638400 (only
  the (4,4) assertion failed).
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 272.67 s; GATE
  re-measured 884,851 B, 0 CR, 0 non-ASCII, diff 0; coverage A11 36 ->
  72 covered (the 17 non-blank ref lines of :242-261 + the 19 of
  :263-284, measured with the coverage counter), total 20,695 -> 20,731
  of 157,718 = 13.1% at one decimal, unchanged at printed precision; the
  paired conformance count unchanged (9 artifacts, all content-1:1).
- [x] AN4 LANDED (2026-11-01): analysis::intermVarFour8x8, the port of
  svt_compute_interm_var_four8x8_c - pic_analysis_process.c:286-313,
  declaration twin compute_mean.h:40. Derivation BEFORE the test: the
  function CALLS the AN3 primitives, it does not recompute them - four
  pairs of svt_compute_sub_mean_8x8_c +
  svt_aom_compute_sub_mean_squared_values_c(src, stride, 8, 8) at
  block_index = 0, 8, 16, 24 (:290-:312) - so the port composes
  analysis::subMean8x8 + analysis::subMeanSquareValues, the reference's
  unrolled +8 accumulation kept verbatim (uint32 blockIndex, uint16
  stride pass-through). BRIEF CORRECTION recorded: the assignment said
  "one 16x16 input -> 4 raster quadrants"; the reference's mechanics are
  FOUR SIDE-BY-SIDE 8x8 BLOCKS along one row origin - its own
  "(0,1)..(0,4)" comments are meaningless labels, and the live caller
  (compute_b64_variance, pic_analysis_process.c:350-359) passes the
  frame-strided buffer and advances blk_offset by 32 per call (offset 16
  on a literal 16x16 tile at stride 16 would read row 1; no caller does
  that). The port mirrors the reference, not the brief.
  RED (captured): test_variance.cpp(204,15): error C2039
  'intermVarFour8x8': is not a member of 'analysis' (+ C3861 identifier
  not found). GREEN: the composition, zero warnings under /W4 /WX.
  Fixture: 32-wide strip, stride 32, blocks constant {10, 20, 30, 40} on
  all 8 rows + a poison 9th row (99s, never read); hand-derived
  mean[k] = (32*v_k) << 3 = 256*v_k -> 2560/5120/7680/10240 and
  meanSq[k] = (32*v_k^2) << 11 = 65536*v_k^2 -> 6553600/26214400/
  58982400/104857600 - four DISTINCT values per array, so offset/order
  mutations fail by construction. MUTATION (captured): the (0,2) step
  +8 -> +16 gives steps 0,16,24,32 and kills 6 of the 8 assertions -
  mean[1] 7680 != 5120, meanSq[1] 58982400 != 26214400, mean[2] 10240 !=
  7680, meanSq[2] 104857600 != 58982400, mean[3] 2560 != 10240 and the
  meanSq[3] ERROR (its values line beyond the captured excerpt) - while
  block 0 stays green: per-block offset discrimination proven.
  INSTRUMENT INCIDENT, fixed in-session: a PowerShell Set-Content
  mutation attempt wrote a UTF-8 BOM into analysis.cpp (EF BB BF) - the
  -replace pattern used CRLF against the LF-only file, silently no-oped,
  and Set-Content still rewrote the file. Caught by a post-write byte
  check (the mojibake class AGENTS.md names), stripped with
  [IO.File]::WriteAllBytes, the mutation re-applied with the Edit tool.
  The tree is 0-CR again (verified after the strip).
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 270.10 s; GATE
  re-measured 884,851 B, byte-identical, diff 0; coverage A11 72 -> 97
  covered (the 25 non-blank ref lines of :286-313, measured with the
  coverage metric's own counter), total 20,731 -> 20,756 of 157,718;
  the printed percentage MOVED for the first time in the AN series:
  20,756/157,718 = 13.1602% crosses the 13.15 rounding boundary that
  AN1-AN3's 13.1443% sat below, so coverage.ps1 now prints 13.2%
  (AN1-AN3 printed 13.1%); the paired conformance count unchanged
  (9 artifacts, all content-1:1).
- [x] AN5 LANDED (2026-11-01): analysis::calculateHistogram, the port
  of calculate_histogram - pic_analysis_process.c:170-188. BRIEF
  CORRECTIONS (both grep-verified): the function's real name is
  calculate_histogram, NOT the brief's svt_aom_calculate_histogram
  (the only Codec occurrences are the :167 comment, the :170 definition
  and the :560 caller), and it has NO header declaration twin - the
  function is file-local to its .c, so the definition is the only
  anchor (the brief's "read its header decl" has no target).
  Derivation BEFORE the test: the outer loop steps its counter by
  decim_step but selects the row by POINTER advance
  (src += stride * decim_step, :184); the inner loop steps the column
  by decim_step; the PIXEL VALUE is the bin index into the 256-bin
  uint32 histogram; sum (uint64) accumulates the SAMPLED pixels only
  (:182) - the caller rescales by decim_step^2 (:569) and
  pre-initializes the bins to 1 (:545-547), so the port only ADDS on
  top and mirrors the reference's two-read shape. Host only, NO GPU
  twin (the brief's "optional later" stays parked, not built).
  RED (captured): test_variance.cpp(242,15): error C2039
  'calculateHistogram': is not a member of 'analysis' (+ C3861
  identifier not found). GREEN: the port, zero warnings under /W4 /WX.
  Three TEST_CASEs, all hand-derived: the brief's ramp (16x16 stride 16
  step 1, src[i] = i: every bin 1, sum of bins 256 = the counted
  pixels, histogram[0] = histogram[255] = 1, *sum = 0+1+...+255 =
  32640); stride != width (4x4 at stride 8, cols 4-7 poison 99s:
  bins 0..15 = 1, histogram[99] = 0, *sum = 120, bin sum 16);
  decim_step (4x4 step 2, src[y][x] = 10y+x: sampled (0,0)=0 (0,2)=2
  (2,0)=20 (2,2)=22, bin sum 4, *sum = 44, odd bins 1/3/21/23 stay 0).
  MUTATIONS (all captured, all reverted): M1 bin-index
  histogram[src[hi]] -> histogram[hi] kills 3 cases - ramp:
  histogram[0] 16 != 1 and histogram[255] 0 != 1 while binSum 256 and
  *sum 32640 still pass (the two specific-bin assertions carry the
  bin-index discrimination exactly as the brief predicted); stride:
  histogram[15] 0 != 1; decim: histogram[2] 2 != 1, histogram[20]
  0 != 1, histogram[22] 0 != 1. M2 inner step hi += decimStep ->
  hi += 1 kills only the decim case (binSum 8 != 4, histogram[1]
  1 != 0, sum 92 != 44). M3 stride-ignoring row advance
  src += width * decimStep (+ a behavior-neutral (void)stride to
  satisfy /W4 /WX - the bare stride-dropping mutant is INVALID under
  /W4 /WX: C4100 unreferenced parameter, the AN2 lesson live) kills
  only the stride case (histogram[15] 0 != 1, histogram[99] 8 != 0,
  sum 820 != 120). M3's first attempt ALSO tripped the AN2
  stale-binary trap: the Edit left a non-compiling tree (C2143 from a
  partial match) and the run executed the stale M2 binary; caught
  because the build errors were inspected before trusting the run
  output.
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 268.30 s; GATE
  re-measured 884,851 B, byte-identical, diff 0; coverage A11 97 ->
  115 (the 18 non-blank ref lines of :170-188, measured with the
  coverage metric's own counter), total 20,756 -> 20,774 of 157,718;
  printed percentage stays 13.2% (20,774/157,718 = 13.1716%); the
  paired conformance count unchanged (9 artifacts, all content-1:1).
- [x] AN6 LANDED (2026-11-01): analysis::downsample2d, the port of
  svt_aom_downsample_2d_c - pic_analysis_process.c:134-164, declaration
  twin Codec/motion_estimation.h:33-35 (grep-verified: that header is the
  function's only declaration; the downsample_2d call sites at
  :1504/:1522/:1530 go through the rtcd pointer, not the _c symbol).
  Derivation BEFORE the test: input_stripe_stride = stride * decim_step
  (:144); half_decim_step = decim_step >> 1 (:146); the input pointer is
  PRE-ADVANCED by half_decim_step rows (:148) and prev_input_line is one
  stride above it (:151), so the summed 2x2 window sits at rows/cols
  {half-1, half} WITHIN each decim_step cell - the cell's own top-left
  2x2 at step 2, its MIDDLE 2x2 at step 4 (vi/hi step half -> half-1
  anchor); sum of the four pixels prev[hi-1] + prev[hi] + cur[hi-1] +
  cur[hi] (:154-156), output (sum + 2) >> 2 (:157); per-row advances
  input_samples += input_stripe_stride / decim_samples += decim_stride
  (:159-160). Live callers: decim_step 2 (quarter, :1504-1510) and 4
  (sixteenth, :1530-1536) - the generic step is the reference's own
  surface, not a generalization. Const on the input is the port's only
  deviation (the reference takes uint8_t* and never writes it). Host
  only, NO GPU twin (the scout's [G] stays parked, not built).
  RED (captured): test_variance.cpp(230,15) / (257,15) / (281,15):
  error C2039 'downsample2d': is not a member of 'analysis' (+ C3861
  identifier not found) - all three TEST_CASEs fail to compile. GREEN:
  the port, zero warnings under /W4 /WX. Four TEST_CASEs, all
  hand-derived: uniform 4x4 step 2 (all 10s -> all 10, the (40+2)>>2 =
  10 sanity case, NOT rounding-discriminating since 40>>2 is also 10);
  the ramp {0,4,8,12}/{1,5,9,13}/{2,6,10,14}/{3,7,11,15} at stride 8
  with 99s in cols 4-7 -> out {3,11,5,13} - every 2x2 sum is congruent
  2 mod 4, so the +2 IS discriminated (a +2-less mutant gives
  {2,10,4,12}), and rows AND cols are non-uniform so window mispairing
  fails; step 4 on an 8x8 ramp (src[y][x] = 8y+x) -> out
  {14,18,46,50}, the middle-2x2 phase (a cell-origin mutant gives
  out[0][0] = 20>>2 = 5); stride 12 ramp with 99s in cols 4-11 -> the
  same {3,11,5,13}, poison never read by the faithful port.
  MUTATIONS (all captured, all reverted): M1 the +2 dropped kills the
  ramp case (dst {2,10,4,12} vs {3,11,5,13}) and the step-4 case
  ({13,17,45,49} vs {14,18,46,50}) - the uniform case passes as
  derived; M2 the window anchored at the cell origin
  (hi - halfDecimStep .. +1) kills ONLY the step-4 case (all four
  outputs wrong; step 2 is unaffected because half-1 = hi-half there) -
  the phase discrimination is exactly the brief's 0-phase reading;
  M3 the stride-ignoring row advance (curLine += areaWidth * decimStep,
  with a behavior-neutral (void)inputStripeStride for /W4 /WX) kills
  the SECOND output row of both the ramp case (dst[2] 4 != 5, dst[3]
  12 != 13 - the faithful advance is stride*decim_step = 16, the
  mutant's 8 lands one row early) and the stride-12 case (dst[2]/
  dst[3] read the poison band). STALE-BINARY INCIDENT (the AN5 lesson
  live, caught in-session): the M3 revert ran ctest without rebuilding
  and read the mutant binary as a failure; rebuilt, the reverted tree
  is green again.
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 261.59 s; GATE
  re-measured 884,851 B, byte-identical, diff 0; coverage A11 115 ->
  144 (the 29 non-blank ref lines of :134-164, measured with the
  coverage metric's own counter), total 20,774 -> 20,803 of 157,718;
  printed percentage stays 13.2% (20,803/157,718 = 13.1900%); the
  paired conformance count unchanged (9 artifacts, all content-1:1).
  DOC FIX in the same commit: the A11 row's prose cited the mean span
  as :194-216 - the AN1 register measured :194-214 (18 lines, the
  function ends at the :214 closing brace; :215 is blank and :216 is
  the NEXT function's comment opener). The 115 total was consistent
  with :194-214 all along; the prose span is corrected here, no
  counted number moves.
- [x] AN7 LANDED (2026-11-01): analysis::b64Variance, the port of
  compute_b64_variance - pic_analysis_process.c:318-442, static,
  single caller :610, NO header declaration twin (grep-verified
  file-local to its .c: the only occurrences are the :315-317 comment,
  the :318 definition and the :610 caller). The RDO-input chain's
  capstone: it composes the landed AN primitives exactly as the
  reference composes its own. Derivation BEFORE the test: the
  BLOCK_MEAN_PREC_SUB branch (:347-361) is SIXTEEN intermVarFour8x8
  calls (AN4), each filling FOUR consecutive 8x8 entries at
  blk_8x8_idx = 8*row + 4*colGroup, blk_offset advancing 32 per call;
  the BLOCK_MEAN_PREC_FULL branch (:335-346) is 64 mean8x8 +
  meanSquare8x8 pairs (AN1 + AN2); the 16x16 fold (:364-380) averages
  the four 8x8 blocks at first_8x8_blk_idx = 16R + 2C {+0, +1, +8, +9}
  >> 2; the 32x32 fold (:383-399) the four 16x16 blocks at
  first_16x16_blk_idx = 8P + 2Q {+0, +1, +4, +5} >> 2; the 64x64 fold
  (:402-409) the four 32x32 blocks >> 2 - every fold is independent
  PER ARRAY (means fold from means, squared-means from squared-means),
  no level recomputes from pixels; variance = (sq - mean*mean) >>
  VARIANCE_PRECISION (:415-417/:423-426/:432-435/:439-441), uint16,
  with the sub-block loops gated on scs->allintra ||
  static_config.aq_mode == 1 || static_config.variance_octile (:412)
  and the 64x64 entry written UNCONDITIONALLY (:438-441). The sbVar
  layout is the EbMeTierZeroPu bases (me_context.h:47/:48/:52/:68):
  64x64 at 0, 32x32 at 1, 16x16 at 5, 8x8 at 21 - only 0..84 are ever
  written (MAX_ME_PU_COUNT 209, me_sb_results.h:22; entries 85..208
  stay whatever the caller held). Prec selector:
  definitions.h:2043-2044 (#define BLOCK_MEAN_PREC_FULL 0 /
  BLOCK_MEAN_PREC_SUB 1); the live reference ALWAYS selects Sub
  (Globals/enc_handle.c:4339, unconditional assignment) - the Full
  branch is ported because the reference carries it. No-underflow
  note (derived, both paths): Cauchy-Schwarz over the block keeps
  sq >= mean^2 at every level, so the uint64 subtraction cannot wrap.
  Fixture arithmetic machine-checked BEFORE the tests (the an67
  derivation script in the session temp dir, NOT the port): block 0
  samples 10s -> mean8[0] = 2560, sq8[0] = 6553600; blocks k>=1
  uniform v=k+1 -> mean8[k] = 256(k+1), sq8[k] = 65536(k+1)^2;
  mean16[0] = (2560+512+2304+2560)>>2 = 1984 and mean16[i>0] =
  256*k1(i) + 1408 with k1(i) = 16R + 2C (the v-sum of any 16x16
  quadrant is 4*k1 + 22); sq16[0] = 65536*(100+4+81+100)>>2 = 4669440
  and sq16[i>0] = 16384*(4k1^2 + 44k1 + 186); var16[0] = 733184>>16 =
  11 (11.1875) while var16[i>0] = 1064960>>16 = 16 (16.25, CONSTANT
  because every quadrant's value multiset is {k+1, k+2, k+9, k+10});
  var32[0] = 4640512>>16 = 70 (70.8125), var32[1..3] = 5324800>>16 =
  81 (81.25); var64 = 21865200>>16 = 333 (333.66); all 64 var8 are 0
  (block 0 samples a constant 10-half, the rest are uniform). The
  FULL path diverges EXACTLY where block 0 is non-uniform (uniform
  blocks give identical values on both paths, derived): mean8[0] =
  3840, sq8[0] = 16384000, var8[0] = 25, mean16[0] = 2304, sq16[0] =
  7127040, var16[0] = 27 (27.75), mean32[0] = 3936, sq32[0] =
  20123648, mean64 = 8376, sq64 = 91841536, var64 = 330 (330.75).
  NAMED DEVIATIONS (all in the header comment): scs/pcs/b64_idx/
  input_luma_origin_index dropped - y points AT the block origin and
  sbVar is ONE flat variance row; the intermediate arrays the
  reference keeps on its stack (mean16/sq16/mean32/sq32/mean64/sq64)
  are exposed as out-params for the tests; the :412 gate threaded as
  the bool subBlockVariances; the prec selector threaded as the
  BlockMeanPrec enum (Full = 0, Sub = 1). Host only, NO GPU twin
  (parked, named).
  RED (captured): test_variance.cpp(389,15)/(462,15)/(501,15): error
  C2039 'b64Variance': is not a member of 'analysis' (+ C3083
  'BlockMeanPrec', C2065 'Sub', C3861 identifier not found) - all
  three TEST_CASEs fail to compile. GREEN: the port, zero warnings
  under /W4 /WX. Three TEST_CASEs: the SUB pyramid asserting ALL 16
  mean16 + ALL 16 sq16 + all 4 mean32/sq32 + mean64/sq64 against the
  hand-derived literals plus the full sbVar placement (0/1..4/5..20/
  21..84 and the untouched 85..95 tail poisoned 0xBEEF); the FULL
  divergence (the nine block-0-carrying values above, with
  sbVar[22] == 0 vs sbVar[21] == 25 pinning the divergence to block
  0, and the block-0-free quartets re-asserted unchanged); the gate
  (only sbVar[0] may move, six sub-block slots re-checked as 0xBEEF,
  mean64/sq64 still produced). MUTATIONS (all captured, all
  reverted): M1 the 16x16 fold's +8 -> +4 (the row-half confusion)
  kills ALL THREE cases; M2 the :412 gate dropped kills ONLY the gate
  case (six 0xBEEF slots written) - its first build was INVALID under
  /W4 /WX (C4100 unreferenced parameter, the AN2/AN5 lesson live) and
  the ctest run between the invalid build and the fix read the stale
  M1 binary, caught by inspecting the build errors before trusting
  the run output; the valid mutant uses the AN5 behavior-neutral
  (void)subBlockVariances pattern; M3 the 8x8 base 21 -> 20 kills
  the SUB case's last 8x8 slot (sbVar[84] = 0xBEEF != 0) and the
  FULL case's sbVar[21] == 25.
  MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 263.08 s;
  GATE re-measured 884,851 B, byte-identical, diff 0; coverage A11
  144 -> 259 (the 115 non-blank ref lines of :318-442, measured with
  the coverage metric's own counter), total 20,803 -> 20,918 of
  157,718; the printed percentage MOVED: 13.2% -> 13.3%
  (20,918/157,718 = 13.2629% crosses the 13.25 rounding boundary the
  AN6 13.1900% sat below); the paired conformance count unchanged
  (9 artifacts, all content-1:1). The brief's ~+0.15 pt estimate for
  the two slices measured +0.073 pt (AN7's 115 lines) + 0.018 pt
  (AN6's 29 lines) = +0.092 pt total (13.1716% -> 13.2629%) - the
  estimate was optimistic, the measured values stand.
 - [x] AN8 LANDED (2026-11-01): the screen-content detector pair, TEN new
   primitives in src/l9_analysis: analysis::countColorsWithThreshold
   (svt_av1_count_colors_with_threshold, pic_analysis_process.c:911-930),
   analysis::isValidPaletteNbColors (is_valid_palette_nb_colors,
   :956-978, static), analysis::findDominantValue
   (svt_av1_find_dominant_value, :984-1003), analysis::dilateBlock
   (svt_av1_dilate_block, :1024-1076), analysis::variance16x16 /
   analysis::variance8x8 (the VAR(W,H) macro instances
   svt_aom_variance16x16_c / 8x8_c, C_DEFAULT/variance.c:141-190, called
   the way the detectors call them - b = svt_aom_eb_av1_var_offs
   :936-942, constant 128, at ref_stride 0, so the 128 cancels and the
   return is the population-variance SUM; :189's (int64_t) cast and
   TRUNCATING division kept), analysis::getSbyPerpixelVariance16x16/8x8
   (svt_av1_get_sby_perpixel_variance, :944-952:
   ROUND_POWER_OF_TWO(var, eb_num_pels_log2_lookup[bs]),
   definitions.h:457, common_utils.c:39 -> BLOCK_16X16 = 8, BLOCK_8X8 =
   6; the fn_ptr/BlockSize dispatch replaced by one wrapper per size,
   the l5 per-size pattern), the ScAaCounts carrier (Sc_AA_Counts,
   :1078-1086), analysis::scAaCollectCounts
   (svt_aom_sc_AA_collect_counts, :1088-1190, static: multiplier 2 +
   checkerboard initial_col + 2*blk_w step under fast_detection,
   :1096-1104; region_id = ((r >= h2)?2:0) + ((c >= w2)?1:0),
   :1106-1108; the complex branch dilates and re-counts against
   complex_final_color_thresh; the x2 fast counts :1177-1187),
   analysis::isScreenContent (svt_aom_is_screen_content, :1354-1429:
   16x16 pass color_thresh 4 / var_thresh 0 feeding sc_class0..3
   :1386-1398, then 8x8 pass var_thresh 16 feeding sc_class4 :1427-1428)
   and analysis::isScreenContentAaAware
   (svt_aom_is_screen_content_antialiasing_aware, :1207-1350: 16x16
   collect final 6 / var 5, 8x8 collect final 8 / var 50
   (:1276-1278), the six class formulas :1297-1321). pcs->enhanced_pic
   and the pcs->scs fast flag are threaded as parameters (the b64Variance
   deviation pattern); sc_class5 is NOT written by is_screen_content
   (grep-verified :1386-1428) - the port's zero-init false is named.
   BRIEF CORRECTION, checked against the reference's actual inputs: the
   detectors consume NONE of the AN1-AN7 primitives - the spans call
   their own count/palette/dominant/dilate/variance helpers; AN5's
   histogram (caller :560) and AN7's b64Variance (caller :610) are
   disjoint from :911-1429. The A14 row gained variance.c's variance_c +
   VAR macro (23 lines, 0.30 -> 0.316). Caller context measured:
   pd_process.c:4795-4822 (mode 2 -> is_screen_content only at
   <= 1080p; mode 3 -> AA-aware; the luma-dominant call at :4813 reads
   pcs->chroma_downsampled_pic, NOT enhanced_pic).
   RED (captured): compile errors C2039 'countColorsWithThreshold' /
   'isValidPaletteNbColors' / 'ScClasses'+'isScreenContent' /
   'ScAaCounts'+'scAaCollectCounts' / 'isScreenContentAaAware': is not
   a member of 'analysis' (test_variance.cpp:597/630/826/930-931/
   1008+1030); the fast-detection case RED'd behaviorally (3 failing
   region assertions on first run - MY hand-derivation was wrong, not
   the port: the fast checkerboard visits regions 2/3 TWICE each, so
   the pre-multiplier region palette is {1,1,2,2} not {2,2,2,2}; the
   test's expectations were fixed, the implementation untouched).
   GREEN: the ten primitives + the two detector tests + the mixed
   scAaCollectCounts fixture (checkerboard / dilate-complex / photo /
   solid-ignored blocks, region ids, fast x2). One stale-binary trap
   hit and caught: slice 3's build failed on a missing <cstring>
   (memset) and the run output read the OLD exe - the run was
   discarded, the include fixed, green re-measured.
   MUTATIONS (all captured, all reverted): M1 countColors early exit
   disabled -> 2 fails; M2 palette solid gate (<= 1) disabled -> 1
   fail; M3 palette early exit disabled -> 1 fail (load-bearing for
   the boolean: without it a 5-color block falls through the <= 1 gate
   to TRUE); M4 findDominant > -> >= -> 1 fail; M5 dilate corner
   dilates: removing ONE corner SURVIVED (the other three still reach
   the target) -> the mutant was strengthened to all four corners (the
   true 4-direction-only mutant) -> 1 fail - the fixture's target cell
   has all four 4-adjacent neighbours non-dominant and only its
   diagonals dominant; M6 variance16x16 truncating division -> ceil ->
   1 fail; M7 sby8 rounding term +32 dropped -> 1 fail; M8 isScreen-
   Content 16x16 palette gate hardwired true -> 4 fails (the smooth
   ramp's negative path); M9 AA region-pass multiplier *10 -> *1 -> 2
   fails (the checkerboard's 16-per-region count sits exactly at the
   boundary); M10 isScreenContent class0 multiplier *10 -> *1 -> 2
   fails (4096 > 4096 is false - strict inequality pinned).
   MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 261.66 s;
   GATE unchanged 884,851 B byte-identical, diff 0 (no generator
   input); coverage A11 259 -> 665 (+406: the nine :911-1429 spans
   above), A14 440 -> 463 (+23: variance.c :141-158 + :183-190),
   total 20,918 -> 21,347 of 157,718; the printed percentage MOVED:
    13.3% -> 13.5% (21,347/157,718 = 13.5349% crosses the 13.45
    boundary the AN7 13.2629% sat below); the paired conformance count
    unchanged (9 artifacts, all content-1:1).
 - [x] AN9 LANDED (2026-11-01): analysis::isInputLumaDominant, the port
   of svt_aom_is_input_luma_dominant (pic_analysis_process.c:1440-1493)
   with its eight FRAME_LUMA_DOMINANT_* defines (:1431-1438: SAMPLE_STEP
   8, CORE_THR 16, TAIL_THR 18, MIN_CORE_PCT 85, MIN_TAIL_PCT 95,
   NEUTRAL_THR 6, UV_DIFF_THR 4, MIN_NEUTRAL_PCT 75). The detector is
   SELF-CONTAINED (no AN1-AN8 helper calls): it samples every 8th pixel
   of the CHROMA planes over (width>>1) x (height>>1), counts per sample
   chroma_mag_sq = du*du + dv*dv (du = u-128, dv = v-128, uv = u-v,
   uint32 mag) against the core/tail thresholds (<= 256 / <= 324) and
   the neutral box (|du| <= 6 && |dv| <= 6 && |uv| <= 4), then returns
   sample_cnt && core*100 >= sample*85 && (tail*100 >= sample*95 ||
   neutral*100 >= sample*75) (:1490-1492) - a MEAN-COMPARISON-FREE
   percentage test on three nested classes (neutral -> core -> tail:
   the neutral box implies mag <= 72 < 256 <= 324). Caller context
   (read, cited): pd_process.c:4813 passes pcs->chroma_downsampled_pic,
   NOT enhanced_pic, gated on scs->detect_luma_dominant_input
   (:4812); chroma_downsampled_pic is a 4:2:0 buffer desc carrying the
   LUMA dims (pcs.c:1192-1199), which is why the function derives
   uv_w/uv_h by >>1. NAMED DEVIATIONS: the !input_pic ||
   color_format == EB_YUV400 || !u_buffer || !v_buffer guard
   (:1441-1443) is threaded as the monochrome flag (the port cannot
   receive a null buffer; the u/v pointers are parameters); the
   uv_w/uv_h == 0 guard (:1448-1450) is kept but is behavior-redundant
   with the sample_cnt conjunct (dropping it is not observable - the
   empty loop also returns false; the test pins the OBSERVABLE
   behavior). Host only, no GPU twin (parked, named).
   RED (captured): compile error C2039 'isInputLumaDominant': is not a
   member of 'analysis' (test_variance.cpp:1067). GREEN: the port plus
   six test cases: the neutral (luma-heavy) frame TRUE, the
   chroma-heavy frame FALSE, and three 20-sample boundary fixtures at
   80x64 - A: core 17/20 (85%, INCLUSIVE) with tail 18 (90%) and
   neutral 14 (70%) -> FALSE; B: core 17/20 with neutral 15/20 (75%,
   INCLUSIVE) -> TRUE via the neutral branch; C: core 16/20 (80%,
   FAILS) with tail 20/20 PASSING -> FALSE (the core conjunct is
   NECESSARY, not another alternative) - plus the monochrome guard and
   the width-1 case. Fixture construction: per-sample classes via
   u = 140 (du 12, mag 144: core not neutral), u = 145 (du 17, mag
   289: tail not core), u = 200/v = 100 (mag 5968: outside tail);
   classes nest neutral -> core -> tail.
   MUTATIONS (all captured, all reverted): M1 the core/tail
   classification made unconditional (|| true, the /W4 /WX-safe form
   after the first build was INVALID - unused-variable C2220, the
   AN7 stale-binary lesson: the run after an invalid build reads the
   OLD exe) -> 1 fail (the chroma-heavy frame must stay false); M2
   the neutral threshold 75 -> 65 -> 1 fail (fixture A flips TRUE);
   M3 the >= comparisons -> > -> 1 fail (fixture B flips FALSE at
   EITHER inclusive boundary); M4 the core conjunct neutralized
   (|| true, the /W4 /WX-safe form after the first drop was INVALID
   for the same unused-symbol reason) -> 1 fail (fixture C flips
   TRUE); M5 the monochrome guard neutralized -> 1 fail (the
   neutral-chroma monochrome case must not fall through to sampling).
   MEASURED (2026-11-01): suite 10/10 passed, 0 failed, 262.05 s;
   GATE unchanged 884,851 B byte-identical, diff 0 (no generator
   input); coverage A11 665 -> 718 (+53: the :1431-1493 span, 45
   function + 8 defines), total 21,347 -> 21,400 of 157,718; the
   printed percentage MOVED: 13.5% -> 13.6% (21,400/157,718 =
   13.5685% crosses the 13.55 boundary the AN8 13.5349% sat below);
   the paired conformance count unchanged (9 artifacts, all
   content-1:1).
 - [x] AN10 LANDED (2026-11-02): the pad family, ELEVEN functions
    across two reference files. Helper
   kernels from Codec/pic_operators.c (A6-classified, the lines
   charge to A6's rationale): analysis::generatePadding
   (svt_aom_generate_padding, pic_operators.c:266-301),
   analysis::generatePaddingCompressed10bit
   (svt_aom_generate_padding_compressed_10bit, :303-342),
   analysis::padInputPicture (pad_input_picture, :393-436),
   analysis::padInputPicture16bit (svt_aom_pad_input_picture_16bit,
   :441-479) and memset16bit (pic_operators.h:39-45) substituted
   with the same element loop inside padInputPicture16bit. Drivers
   from Codec/pic_analysis_process.c (A11): analysis::
   pad2bCompressedInputPicture (pad_2b_compressed_input_picture,
   :648-739, static), analysis::padToMinBlkSizeDimensions
   (svt_aom_pad_picture_to_multiple_of_min_blk_size_dimensions,
   :745-813), analysis::padToMinBlkSizeDimensions16bit (..._16bit,
   :820-852), analysis::padToSbDimensions
   (svt_aom_pad_picture_to_multiple_of_sb_dimensions, :858-866) and
   analysis::padInputPictures (svt_aom_pad_input_pictures,
   :1549-1615, the full driver). NAMED EXCLUSION, grep-verified:
   svt_aom_generate_padding16_bit (pic_operators.c:348-388) is NOT
   ported - its callers are enc_dec_process.c:1120/1128/1136/
   1183/1191/1199 (reference-picture border padding) and
   resize.c:1068/1072/1080, none inside the pad family's call
   graph. THE CONTRACT (derived from
   resource_coordination_process.c:717-728 and pinned by the
   odd-content fixture): pad_right = MIN_BLOCK_SIZE - (width %
   MIN_BLOCK_SIZE) with MIN_BLOCK_SIZE 8 (definitions.h:2018-2019)
   and max_input_luma_width UPDATED IN PLACE (:719), so every
   driver receives the PADDED width and the padding amount; the
   content width is width - pad_right (pic_analysis_process.c:756).
   The chroma content is (width + ss_x - pad_right) >> ss_x (:764)
   = ceil(content/2) at 4:2:0 and the chroma pad is pad_right >>
   ss_x (:766) = FLOOR(pad/2), NOT ceil - the pair is consistent
   because pad_right = (-content) mod 8 has the parity of content,
   so content/2-ceiling + pad/2-floor = the chroma plane width
   exactly (the brief's "ceil(pad/2)" parenthetical was wrong; its
   own numbers, chroma content 5 pad 3 at content 9 pad 7, are the
   floor ones). THE 2-BIT CORRESPONDENCE (stated as a derivation in
   the commit message): pad_right == 4 iff width % 4 == 0; for
   every other nonzero pad_right width % 4 != 0, so src[last_col]
   (= width/4) is the last PARTIAL content byte whose top bits hold
   the trailing real pixels - each branch masks to keep exactly
   those (0xc0 one pixel, 0xf0 two, 0xfc three) and OR-fills the
   pad slots, plus one fully replicated byte at last_col + 1 for
   pad_right >= 5; the ==4 branch ALONE reads src[last_col - 1]
   (the last full content byte) because src[last_col] there is the
   first pure-pad byte. The subsampling THREE-SOURCE check: the
   8-bit driver derives from color_format (:750-751), the 16-bit
   driver uses a different textual form (:825-826), padInputPictures
   reads scs->subsampling_x/y (:1580-1582); with EbColorFormat =
   {EB_YUV400, EB_YUV420, EB_YUV422, EB_YUV444} = {0,1,2,3}
   (API/EbSvtAv1Formats.h:110) the two DERIVATION forms are
   PROVABLY equivalent for all four members (x: 0 iff cf == 3 in
   both; y: 0 iff cf in {2,3} in both - ">=" over {2,3} and the
   explicit {444, 422} pair are the same set); the port mirrors the
   divergence instead of unifying it, and padInputPictures threads
   BOTH sources (colorFormat feeds only the min-blk driver call,
   the explicit subsampling only the border passes). NAMED
   DEVIATIONS (the b64Variance pattern): scs/EbPictureBufferDesc
   dropped, the raw parameters threaded; the comp strides stay
   internal (y_stride/4, u_stride/4, :780-782/:1556-1557);
   SVT_ERROR null guards (:268-271/:311-314/:404-407) become silent
   returns; the :761/:770/:784/:793/:802/:1565/:1577/:1586/:1597/
   :1606 buffer guards become null-pointer checks; the :728
   svt_aom_assert_err becomes assert() (<cassert>, the l8_bitstream
   pattern); the 16-bit driver's assert drops with the scs
   indirection; the reference casts the uint8_t* desc fields to
   uint16_t*, the port takes uint16_t* directly. Host only, no GPU
   twin (parked, named).
   RED (captured): compile errors C2039 for generatePadding
   (test_pad.cpp:43), generatePaddingCompressed10bit (:161),
   padInputPicture (:203), padInputPicture16bit (:299),
   pad2bCompressedInputPicture (:334), padToMinBlkSizeDimensions
   (:549), padToMinBlkSizeDimensions16bit (the 16-arg call site),
   padToSbDimensions, padInputPictures (:805); behavioral REDs: the
   generatePadding vertical pass (10 failed assertions), each 2b
   branch as it landed (2-4 failed assertions per pad_right), the
   bottom copy count (4), the 16bit chroma (4). THREE fixture bugs
   of mine caught by the loop, all fixed in the TESTS (the ports
   were right): padding_height 2 needs TWO pad rows each side (the
   first vertical fixtures under-allocated and the /GS cookie fired
   0xC0000409 AFTER correct output - diagnosed with an instrumented
   standalone repro), the padToSbDimensions fixture same shape, and
   the padInputPictures/comp fixtures must pass the CONTENT ORIGIN
   (src + border offset), not the array base - passing the base
   made the min-blk pass read poison as the last content pixel.
   GREEN: 28 test cases / 373 assertions in tests/test_pad.cpp (75
   cases + 685 assertions total with test_variance.cpp), CMakeLists
   gains tests/test_pad.cpp.
   MUTATIONS (all captured, all reverted; the Copy-Item restore
   preserves the file timestamp so MSBuild skips recompile - touch
   the file after every restore, the stale-binary lesson in a new
   costume, hit and identified at the M0 revert): M0a generatePadding
   row_bytes -> origWidth + 2*pad -> 4 fails (the overhang sentinel
   must be carried); M1 the ==7 branch mask 0xc0 -> 0xf0 -> 2 fails;
   M2 the ==4 branch read [last_col] instead of [last_col - 1] ->
   2 fails; M3 the ==1 branch mask 0xfc -> 0xf8 -> 2 fails (this
   one SURVIVED before the fixture strengthening - the original
   fixtures gave the last real pixel a value with a zero low bit,
   invisible to mask-widening; every fixture's last real pixel is
   now value 1 = 0b01 so masks are caught in BOTH directions); M4
   the ==3 branch mask 0xc0 -> 0x80 -> 2 fails; M5a the
   padToMinBlkSizeDimensions uBuffer guard neutralized -> NO fail
   (an EQUIVALENT mutant: pad_input_picture's own SVT_ERROR guard
   :404-407 makes the driver guard behavior-redundant in the
   reference too - named, not counted); M5b BOTH guards neutralized
   -> the monochrome test crashes (exit 1, 0 assertions run) ->
   killed.
   MEASURED (2026-11-02): suite 10/10 passed, 0 failed, 261.64 s;
   GATE unchanged 884,851 B byte-identical, 421 lines, diff 0 (no
   generator input); coverage A6 1,393 -> 1,535 (+142: the four
   pic_operators helpers 28 + 36 + 38 + 34 + memset16bit 6), A11
   718 -> 954 (+236: 79 + 59 + 29 + 9 + 60 for the five driver
   spans), total 21,400 -> 21,778 of 157,718; the printed percentage
   MOVED: 13.6% -> 13.8% (21,778/157,718 = 13.8082%); the paired
    conformance count unchanged (9 artifacts, all content-1:1 - the
    pad family is encoder-input prep and emits no bitstream).
 - [x] AN11 LANDED (2026-11-02): analysis::downsampleFilteringInputPicture
    (svt_aom_downsample_filtering_input_picture, pic_analysis_process.c:
    :1498-1547), the HME input-picture downsampling driver - the LAST
    Phase-A slice, and the simplest: a 50-line branch structure that
    COMPOSES two already-landed l9 primitives, downsample2d (AN6) and
    generatePadding (AN10). Declaration twin pic_analysis_process.h:28
    (same file set as the body - no cross-area question). resize.c:139
    carries the same signature and is a DECLARATION (semicolon at :141,
    no body) - grep-verified and stated in the port comment; the
    reference's only definition is :1498. THE CONTRACT: outer gate
    enable_hme || tf_enable_hme (:1502); the level1 branch (:1503-1517)
    runs downsample_2d input->quarter at step 2 (:1504-1510) then
    generate_padding with the QUARTER's own dims and border (:1511-1516);
    the level0 branch (:1519-1545) selects the sixteenth SOURCE off the
    level1 pair read a SECOND time - step 2 from the QUARTER buffer when
    on (:1522-1528), step 4 from the INPUT when off (:1530-1536) - then
    generate_padding with the SIXTEENTH's own dims and border
    (:1539-1544). The six pcs booleans are threaded raw with the ORs
    inside (the b64Variance interface-flattening pattern); the reference
    has NO null guards - the branch structure IS the guard, none added.
    Callers (grep-verified): pd_process.c:3555 and
    pic_analysis_process.c:1992 (gated on !scs->allintra) are LIVE;
    resize.c:1665/:1726 (Phase D) and temporal_filtering.c:3770 (Phase C)
    are parked; all pass the same three-buffer shape, the flags live
    inside pcs. ITEM-2 FINDING (the brief's order question, answered):
    the sixteenth-from-quarter pass reads NO quarter pad rows -
    downsample2d's window sits at rows/cols {half-1, half} WITHIN each
    cell over the quarter CONTENT dims (the pre-advance curLine = src +
    half*stride; prevLine = curLine - stride = content row 0 at the
    first cell), so every touched row/col is content; the padding ORDER
    (quarter pad BEFORE the sixteenth pass, :1511 before :1522) is
    therefore pinned by the reference TEXT, not by any observable test -
    swapping the two statements changes no output. Recorded in the port
    comment as text-pinned-not-test-pinned.
    RED (captured): compile error C2039 at test_downsample_filtering.cpp
    :146 (the missing declaration), then behavioral REDs per branch: T2
    quarter byte 66 actual 238 (poison) vs expected 3 (the first left-pad
    cell of the top pad row), T3 sixteenth byte 63 actual 238 vs
    expected 8, T4 sixteenth byte 63 actual 238 vs expected 8 (the
    decim4 first cell = 8, by the reference's own middle-window formula).
    GREEN: 8 test cases / 5704 assertions in tests/test_downsample_
    filtering.cpp (CMakeLists gains the file): T1 all-flags-off no-op,
    T2 hme+level1 (quarter written+padded, sixteenth untouched), T3 the
    full chain (sixteenth = step-2 of the QUARTER content, own border),
    T4 level0 with level1 OFF (sixteenth = step-4 of INPUT, the quarter
    buffer poisoned AND unread), T5 both hme flags off with all levels
    on (writes nothing), T2b/T4b the tf-side twins of T2/T4, and T6
    level1-via-TF-only (level0 on via hme): BOTH level1 reads (:1503 and
    :1521) must see it - the quarter pass runs AND the sixteenth takes
    the step-2-from-QUARTER source. Full-buffer compares against
    constructed expected planes (poison outside the padded extent), the
    quarter fixture sized with border slack so a wrong-border mutant
    writes INSIDE the buffer instead of off its end.
    MUTATIONS (all captured, all reverted, every run on a build VERIFIED
    error-free): M1 sixteenth source input-step-2 when level1 on -> 2
    fail (T3, T6); M2 sixteenth source quarter-step-4 when level1 off ->
    2 fail (T4, T4b); M3 quarter padding dropped -> 4 fail (T2, T2b, T3,
    T6); M4 sixteenth padding dropped -> 4 fail (T3, T4, T4b, T6); M5
    sixteenth padding given the quarter border -> 4 fail (T3, T4, T4b,
    T6); M7 the hme gate dropped -> 1 fail (T5, 720 failed assertions);
    M8 the tf side of the outer gate dropped -> 2 fail (T2b, T4b);
    M9-outer the tf side of the OUTER level1 OR dropped -> 2 fail (T2b,
    T6); M9-inner the tf side of the INNER source OR dropped -> 1 fail
    (T6); M10 the tf side of the level0 OR dropped -> 1 fail (T4b); M11
    the inner source gate swapped to the level0 pair -> 2 fail (T4,
    T4b). THREE instrument lessons, each a known pattern in a new
    costume: (1) STALE MUTANT BINARY - commenting out a padding call
    makes its params unreferenced, the /WX build FAILS, and the previous
    binary remains in place, so the run LOOKS like a capture while
    measuring nothing (the AN10 Copy-Item timestamp lesson one level
    up); fixed by verified builds + a rebuild-verify after every revert.
    (2) The Edit tool matched on CONTENT ignoring indentation: an
    8-space oldString landed on the 12-space INNER gate instead of the
    8-space outer one (both read `if (level1Enabled || tfLevel1Enabled)
    {`), so the mutation ran against the wrong gate - the surviving T2b
    run was the tell; context-pinned edits (neighbour line included)
    from then on. (3) LINEAR FIXTURE BLINDNESS - the AN10 mask lesson
    again: the first input fixture (x + 4y) made the two-stage
    step-2-of-quarter decimation BIT-IDENTICAL to the one-stage step-4
    middle-window decimation at every cell (a linear field averages
    exactly), so T6 could not tell the two sixteenth sources apart and
    M9-inner SURVIVED it; the input is now non-linear (x*37 + y*11 +
    ((x*y) & 0x1F)) and every mutation above is re-run against the FINAL
    fixture.
    MEASURED (2026-11-02): suite 10/10 passed, 0 failed, 263.27 s;
    GATE unchanged 884,851 B byte-identical, 421 lines, diff 0 (no
    generator input); coverage A11 954 -> 1002 (+48: the :1498-1547
    span, 50 physical / 48 non-blank), total 21,778 -> 21,826 of
    157,718; the printed percentage does NOT move: 21,826/157,718 =
    13.8386% stays below the 13.85 boundary, so 13.8% prints again; the
    paired conformance count unchanged (9 artifacts, all content-1:1 -
    the HME driver is encoder-input prep and emits no bitstream).
    Host only, no GPU twin (parked, named).
    PHASE A COMPLETE: the scout priced Phase A at ~1,185 ref lines ->
    ~+0.75 pt from the 13.1% baseline (20,659); the measured Phase-A sum
    is 21,826 - 20,659 = 1,167 lines = +0.738 pt - the arithmetic HELD
    (the 0.012 gap is the scout's own rounding). Derived from the
    measured runs above, not promised.
   FOLLOW-UP CLOSED (2026-11-02, this entry's flagged gap): the
   AN10 report's stale last-measured block in AGENTS.md was
   refreshed by the doc-currency commit that closes it - ctest
   re-measured 10/10 at 266.17 s, GATE re-measured unchanged, and
   the coverage headline carries the AN10 numbers above.

 - [x] AN12 LANDED (2026-11-02): analysis::fft1d2, fft1d4, fft1d8,
    fft1d16, fft1d32 + ifft1d2, ifft1d4, ifft1d8, ifft1d16, ifft1d32
    (svt_aom_fft1d_2/4/8/16/32_float at fft_common.h:113-414 and
    svt_aom_ifft1d_2/4/8/16/32_float at fft_common.h:416-823, macros
    GEN_FFT_2..GEN_FFT_32 and GEN_IFFT_2..GEN_IFFT_32; the entry-point
    instantiations are fft.c:82-86 (fwd) and fft.c:173-177 (inv); the
    fwd declarations fft_common.h:49-52 are the only header twins, the
    ifft family declares none - grep-verified). Phase B opens, the first
    FLOAT slice in the layer: every preceding primitive is fixed-point;
    these are IEEE-754 single-precision host math with no rounding mode
    of their own and the port mirrors the reference expression graph
    exactly (the macros' scalar float path: T_VEC = float, load = point
    read, store = point write, add/sub/mul = the float operators).
    N-SET FOUND: {2, 4, 8, 16, 32} for BOTH families; no other N exists
    in the reference. The brief's anchor fft_common.h:114-330 was a
    scout error - the GEN_FFT_32 macro alone spans :246-414; corrected
    here. The brief's "cos/sin tables" do not exist as tables: the
    twiddles are inline 6-decimal float literals (k_weight2..k_weight8).
    TOLERANCE DISCIPLINE (the first float decision, documented in the
    test header and inherited by AN13-AN15): EPSILON = 1e-4 ABSOLUTE,
    not bit-equality. WHY: the kernels are pure float expression graphs
    with no libm call anywhere in :113-823 (structural check), but the
    twiddle constants are 6-decimal truncations (<= 4.7e-7 error each)
    that accumulate over butterfly depth; the fixtures assert the port
    against full-precision DFT-definition values, so bit-equality is
    impossible by construction. 1e-4 covers the truncation amplitude at
    the fixture magnitudes (O(1)..O(32); measured worst port-vs-
    definition delta 1.01e-5 at N=16 r_1, 10x margin). Held for every
    per-transform assertion; NO per-test variation. ONE DERIVED
    exception, documented in the test: the fft->ifft ROUND-TRIP fixture
    re-sums the forward's truncation noise across n terms in the inverse
    butterfly, so its bound is n * kEpsilon (measured deltas 0 / 0 /
    9.5e-6 / 1.5e-4 / 2.4e-4 at N = 2/4/8/16/32; the N=16/32 deltas
    EXCEED 1e-4 exactly as derived, every delta >= 10x below n * 1e-4).
    RED (captured): fwd - the three generic fixtures' FIRST hand-derived
    expected vectors were WRONG (incomplete derivations) and the suite
    fired on them - a finding, not papered over; the falsifier caught
    THREE fixture bugs while the port was right (verified against an
    independent full-precision DFT instrument: worst delta 1.01e-5).
    The corrected fixtures are instrument-derived, documented as such.
    inv - the missing-definition RED: all five ifft1dN definitions
    renamed, rebuild fails to resolve the symbols, then implementation
    landed. Round-trip - the N=16/32 round-trip fixtures FAILED with
    deltas 1.5e-4 / 2.4e-4, measured, diagnosed as the derived n*kEpsilon
    bound (above), fixture tolerance corrected to the DERIVED bound.
    GREEN: 108 test cases / 6422 assertions, 0 failed, in tests/
    test_fft1d.cpp (CMakeLists gains the file): per N in {2,4,8,16,32} -
    impulse (all ones -> DC only), sinusoid at bin 1 (energy in exactly
    one packed slot; N=16 r_1 = 8, N=32 r_1 = 16), generic non-symmetric
    (every slot differs, instrument-derived), plus stride fixtures at
    N=2, the ifft DC-impulse family (packed [N,0..] -> N everywhere),
    the ifft definition-derived generic spectra (hand-chosen packed
    vectors NOT the forward of any signal), and the round-trip
    composition per N. 1e-4 standing, n*1e-4 round-trip only.
    MUTATIONS (all captured, all reverted, all against the FINAL fixture
    set, every rebuild verified error-free): M1 fft1d8 twiddle
    0.707107f -> 0.707f -> 3 fail (:159 generic, :179 sinusoid, :477
    round-trip N=8); M2 fft1d4 re/im swap output[1]<->output[3] -> 3
    fail (:113 sinusoid, :126 generic, :470 round-trip N=4); M3 fft1d8
    slot-1 twiddle mul dropped -> 3 fail (:159 :179 :477); M4 ifft1d8
    store-7 add->sub -> 2 fail (:402 ifft generic, :477 round-trip);
    M5 fft1d32 twiddle 0.980785f -> 0.9807f -> 3 fail (:297 :336 :501);
    M6 fft1d16 store-9 w16[1] -> w16[0] -> 3 fail (:230 :320 :487).
    Every mutation caught by at least one named fixture; none survives.
    MEASURED (2026-11-02): suite 10/10 passed, 0 failed, 275.59 s (an
    earlier run of the same tree measured 269.63 s);
    GATE unchanged 884,851 B, 421 lines, byte-identical, diff 0 (no
    generator input); coverage A11 fraction 0.0833 -> 0.1418 (+704
    non-blank ref lines: the 298 GEN_FFT_* + 406 GEN_IFFT_* macro
    bodies; the 10 fft.c entry-point instantiation lines are noted in
    the rationale but not counted - our names differ), total
    21,826 -> 22,530 of 157,718; the printed percentage MOVED: 13.8%
    -> 14.3% (22,530/157,718 = 14.2841% crosses the 14.25 boundary);
    the paired conformance count unchanged (9 artifacts, all
    content-1:1 - the FFT kernels emit no bitstream). Host only, no GPU
    twin (parked, named - the scout marked [G] possible).

  - [x] AN13 LANDED (2026-11-03, PERRY): analysis::fft2d2, fft2d4, fft2d8,
    fft2d16, fft2d32 + ifft2d2, ifft2d4, ifft2d8, ifft2d16, ifft2d32 in
    src/l9_analysis/fft2d.cpp, composing the LANDED AN12 1D kernels - the
    port never re-implements a 1D butterfly. Reference:
    third_party/SVT-AV1/Source/Lib/Codec/fft.c (189 nb / 237 phys):
    simple_transpose :15-21, unpack_2d_output :33-49 (the 10-line contract
    comment :23-32), svt_aom_fft_2d_gen :51-64 (the fwd driver), the five
    GEN_FFT instantiations :66-86 + five fwd entries :88-106,
    svt_aom_ifft_2d_gen :108-171 (the inv driver - a REAL/IMAG
    split-and-pack rearrangement, NOT a 5-pass mirror; the brief's
    five-pass inverse reading was wrong and is corrected here), the five
    GEN_IFFT instantiations :173-177 + five inv entries :179-237. The
    fwd driver IS the five-pass composition: column tform (stride n),
    simple_transpose, second-axis tform, simple_transpose, unpack.
    NORMALIZATION FINDING: fft.c carries zero arithmetic divisions
    (grep-verified: the only '/' hits are n/2 index halvings and comment
    text); noise_util.c:96-102 noise_tx_inverse does ifft(...) THEN
    data[i] /= n - the normalization lives at the CALLER, the port stays
    1:1 unnormalized, and the 2D roundtrip ifft2d(fft2d(f)) = n*n*f is
    pinned by fixtures at tolerance n*n*kEpsilon (the AN12 roundtrip
    discipline inherited). THE UNPACK CONTRACT: output[2*(y*n+x)] =
    Re F(y,x), output[2*(y*n+x)+1] = Im F(y,x) for ALL y but ONLY x in
    0..n/2 - n*(n/2+1) complex values in a 2*n*n float buffer whose tail
    is never written (noise_util.c:65 caller zeroes it). POISON DERIVATION
    (fixture-relevant): the working passes (pass 1/3 write the full n*n
    floats of output) clobber the first n*n floats, so the slots assertable
    as never-written poison are exactly the unpack-unwritten pairs
    (y,x) with 2*(y*n+x) >= n*n; at n=4 those are {22,23,30,31} (the
    fixture first asserted {6,7,14,15} too and RED fired - corrected).
    vec_size = 1 at every reference _c entry; fft_single == fft_multi at
    vec_size 1 (fft.c:136-138 loop is empty) - both folded with named
    notes. RED (captured): fwd - LNK2019 unresolved analysis::fft2d2
    (skeleton test, no definitions); then two fixture defects the suite
    caught (AN12 lesson): the unpack-tail poison set was over-broad
    ({6,7,14,15} are pass-3-written) and the rank-1 expected vector
    missed the y_extra mirror slot F(3,1)=4 at index 26. GREEN: 115
    test cases / 6436 assertions, 0 failed, in tests/test_fft2d.cpp
    (CMakeLists gains fft2d.cpp + the file): per N in {2,4,8,16,32} -
    impulse all-ones (DC only, poison-checked tail), the n=4 rank-1
    separability fixture (outer product -> F(1,1)=4 AND mirror F(3,1)=4),
    the roundtrip n*n*f at every N. MUTATIONS (all captured, all
    reverted, all against the FINAL fixture set): M1 swap the two
    simpleTranspose calls -> 8 named fixtures fail; M2 drop the unpack
    cross terms -> 8 + warning C4189 for the dead xExtra; M3 wrong
    stride in the first tform pass (1 instead of n) -> 8; M4 normalize
    in the wrong place (fwd driver, before the unpack) -> rank-1 +
    poison checks. Every mutation caught by at least one named fixture;
    none survives. MEASURED (2026-11-03): GATE unchanged 884,851 B,
    421 lines, byte-identical, diff 0 (analysis-only code, no generator
    input); coverage A11 fraction 0.1418 -> 0.1576 (+190 non-blank ref
    lines, recount done by direct non-blank measurement 2026-11-03 - the
    scout's 189 estimate is corrected: the fft.c 2D span :15-171 minus the
    10 macro-instantiation lines :82-86/:173-177, PLUS the five inv entry
    wrappers :179-237 (55 nb, the reference lists its six function-pointer
    args over eleven lines each) = :15-65 45 + :66-81 12 + :87-106 15 +
    :108-171 63 + :179-237 55 = 190; :82-86 and :173-177 stay NOT counted
    per the AN12 ruling - our per-size names have no instantiation shell).

  - [x] AN16 LANDED (2026-11-03, PERRY): the noise strength solver - the
    WHOLE noise_model.c:104-397 block (267 nb, measured) ported into
    src/l9_analysis/noise_model.cpp + the struct/enum surface in
    analysis.h: equation_system_free/clear/copy/init/solve (:104-166),
    noise_strength_solver_clear/copy (:168-178), num_coeffs (:181-190,
    DIAMOND lag*(lag+1) / SQUARE (n*n)/2 with the reference's INTEGER
    division), noise_state_init (:192-201, k_num_bins 20, ar_gain 1.0),
    set_chroma_coefficient_fallback_soln (:203-212), the lut init/free
    pair (:214-234), get_bin_index (:236-240), get_value (:242-248),
    add_measurement (:250-265), solver_solve (:267-303), solver_init/
    get_center (:305-322), update_piecewise_linear_residual (:327-351)
    and fit_piecewise (:353-397). The linsolve DEPENDENCY (Scout B3):
    mathutils.h:22-65 (43 nb, A13-classified) ported as the port's own
    copy in the l9 TU, exposed in the analysis namespace for the tests
    (named deviation - the reference keeps it static INLINE per-includer);
    fclamp (definitions.h:696-698, 3 nb) private in the TU. STRUCTS: the
    four POD carriers (AomEquationSystem/AomNoiseStrengthLut/
    AomNoiseStrengthSolver/AomNoiseState, noise_model.h:30-35/:41-44/
    :69-76/:166-174) with the malloc/free pointers as std::vector (named
    deviation; allocation cannot fail so the init/free failure branches
    are dead) - the solve()'s A-POINTER SWAP dance (:275-:299) becomes a
    local vector copy + assign + restore, and fit's memmove becomes
    vector::erase, both named. TOLERANCE: doubles throughout, harness
    tolerance 1e-12 RELATIVE documented in the test header (the
    AN12/AN13 discipline); every expected value is a hand-derived closed
    form over the reference's own equations, never port output. THE
    REGULARIZATION MATH (fixture-load-bearing): the k_alpha Laplacian has
    row sums zero at EVERY row (boundary rows fold i_lo/i_hi onto the
    diagonal), so CONSTANT strength curves are in its kernel and the
    +1/8192 diagonal cancels against the +mean/8192 b term - T8 recovers
    a constant 7.0 EXACTLY through the full solve. RED/TEST FINDINGS:
    (1) T9's first design (symmetric two-endpoint, stds 2/4) is EXACTLY
    k_alpha-INVARIANT - the closed-form derivative (1+e)[e(s0+s2) - 2t]/
    det^2 with t = mean*e = (s0+s2)/2*e vanishes identically; MEASURED:
    T9 PASSED under k_alpha 2.0 -> 3.0. Redone ASYMMETRIC (std 2 once at
    bin 0, std 8 thrice at bin 2, d2 = 3, mean = 6.5; general Cramer form
    x1 = (PSt + Pk(s2+t) + kS(s0+t))/det) - the mutation now fires.
    (2) The survival condition is avg = r*(255/num_bins)/
    (points[min+1][0] - points[min-1][0]) - the residual's dx (255/
    num_bins, HARDCODED 255, NOT max_intensity) and the lut-span dx are
    DIFFERENT factors; the brief's r-threshold estimates had to be
    re-derived through both. (3) T17's first fixture carried a
    hand-arithmetic defect (b = [7,5] for x = [3,1] under A = [[2,1],
    [1,3]]; the correct b is [7,6]) - the suite caught it, the port was
    right. (4) A tail-anchored edit adding clear/copy silently DELETED
    updatePiecewiseLinearResidual + fitPiecewise (LNK2019 caught it;
    restored verbatim). GREEN: 140 test cases / 7015 assertions,
    0 failed, in tests/test_noise_strength.cpp. Named quirks pinned:
    solve() restores A bit-for-bit but LEAVES the +mean/8192 b write in
    place (the reference modifies solver->eqns.b outside the copied-A
    protection - a second solve accumulates again; T18); the stale
    residual entries beyond the recomputed window are kept and re-read
    exactly as the reference leaves them (structure ported; T19 pins the
    smallest-residual-first order and the windowed recompute). MUTATIONS
    (14, all against the FINAL fixture set, all reverted, all killed by
    named fixtures): kAlpha 2->3 -> T9; diag 1/8192 dropped -> T8b+T9;
    b mean/8192 dropped -> T9; num_coeffs formulas swapped -> T4a/T4b;
    get_value interp swap -> T7; fclamp dropped -> T6; add_measurement
    b-weight swap -> T13; tol x2 -> T11b; tol /2 -> T11c; dx
    255->max_intensity -> T12 (10-bit, the brief's named killer); largest-
    first removal order -> T19; recompute-after-removal skipped -> T19;
    singular guard disabled -> T2; pivoting disabled -> T3. MEASURED
    (2026-11-03): GATE unchanged 884,851 B, 421 lines, byte-identical,
    diff 0 (analysis-only code, no generator input); coverage A11
    fraction 0.1576 -> 0.1798 (+267 nb = the whole span) and A13
    0.05 -> 0.0586 (+46 nb: linsolve 43 + fclamp 3); total
    14.5% -> 14.7% (23,248 / 157,718; the committed pre-AN16 state
    already carried A8's DF1 +215, so the AN16-attributable delta is
    +313). Host only, no GPU twin (parked, named - a 20-bin dense double
    least-squares solve is a poor GPU fit and the AN12/AN13 GPU parking
    covers the family).

  - [x] AN17 LANDED (2026-11-04, PERRY): the flat-block finder + the noise
    model init/update - the noise_model.c spans :27-:102 (the
    GET_BLOCK_MEAN / GET_NOISE_VAR helper family, 69 nb), :399-:634 (the
    finder, 218 nb) and :636-:1157 (the model, 460 nb) ported into
    src/l9_analysis/noise_model.cpp + the struct surface in analysis.h.
    FINDER: flatBlockFinderInit (:399-:454, A rows [yd, xd, 1] with
    yd = (y - bs/2.)/(bs/2.), at_a_inv = inv(A^T A) via THREE
    equation_system_solve calls against unit vectors - composing AN16's
    solver, never re-implemented), flatBlockFinderFree (:456-:463),
    flatBlockFinderExtractBlock (:465-:508, the kLowPolyNumParams = 3
    specialized multiply_mat_1_n_3/_3_3_1/_n_3_1 path from
    noise_model.h:322-:366, plane fit then block -= plane), the
    IndexAndscore + compare_scores pair (:510-:518, file-local) and
    flatBlockFinderRun (:520-:634: interior gradient covariance g_xx/g_xy/
    g_yy + var over the (bs-2)^2 window, trace/det/e1/e2, norm = e1,
    ratio = e1/max(e2, 1e-6), is_flat = trace < 0.15/1024 && ratio < 1.25
    && norm < 0.08/1024 && var > 0.005/n, the sigmoid weights
    {-6682, -0.2056, 13087, -12434, 2.5694}, score forced 0 when
    var <= k_var, flat_blocks = is_flat ? 255 : 0, qsort ASCENDING and the
    top-10th-percentile union flat_blocks[index] or-equals 1 for every
    score >= scores[num*90/100].score). MODEL: noiseModelInit (:636-:697,
    kMaxLag = 4 gates, three channels x combined+latest at n + (c > 0)
    columns, the diamond/square coords walk), noiseModelFree (:699-:714),
    extractArRow (the EXTRACT_AR_ROW lowbd instantiation :719-:756),
    addBlockObservationsInternal (:759-:803, the unrolled-by-8
    normal-equation accumulate, accumulation order preserved),
    addBlockObservations (:805-:890, the y/x start-end walk: y_start/
    x_start drop to 0 on a flat left/upper neighbour, x_end = min(w-side -
    lag, flat-right ? block : block - lag) - the :845-:849 branch),
    addNoiseStdObservations (:892-:956, the num_samples > block_size gate,
    block_mean from the ALT luma plane at (x_o << sub, y_o << sub) with
    the FULL block_size, noise_var over the (w >> sub, h >> sub) plane,
    luma_strength = luma_gain * get_value(luma_solver, block_mean),
    uncorr_std = sqrt(max(noise_var/16, noise_var - (corr*luma_strength)^2)),
    adjusted = uncorr_std / ar_gain), arEquationSystemSolve (:958-:996,
    var = mean diagonal/num_observations over n - is_chroma entries,
    sum_covar with the chroma b correction bi -= A[i][n-1]*x[n-1],
    noise_var = max(var - sum_covar, 1e-6), ar_gain = max(1,
    sqrt(max(var/noise_var, 1e-6)))), noiseModelUpdate (:1019-:1145, the
    block_size gates, the >1-flat-block gate, per-channel
    add/solve/std/solve then the combined OVERWRITE from latest +
    re-solve - the combined state is REPLACED each update, not
    accumulated, ported as-is) and noiseModelSaveLatest (:1147-:1157).
    DEVIATIONS (named): the EB_MALLOC_ALIGNED/malloc scratch becomes
    std::vector and the allocation-failure branches are dead (:410-:416,
    :539-:545, :667-:671, :823-:826, :830-:834); the NOISE_MODEL_LOG_SCORE
    debug blocks (:547-:549, :605-:607, :611-:613, :615-:617) dropped; the
    highbd instantiations of all three macro families (:54, :92, :757) and
    the use_highbd dispatcher branches (:58-:60, :97-:100, :852-:876 = 25
    nb) are PARKED (8-bit discipline, use_highbd threads through the
    params but only the lowbd path exists); the coords malloc becomes
    vector<array<int32_t,2>>; the structs stay in analysis.h; the :29-:36
    pack2d extern declarations are NOT AN17's family (they resolve to
    pic_operators.c and are unclaimed). THE QSORT QUESTION (Scout B3):
    verified from the code - the union marks by score >= threshold where
    the threshold is scores[top_nth].score, so every tie AT the boundary
    is marked regardless of qsort's tie order; the map is tie-invariant,
    pinned by T5c (three distinct + 17 identical zero scores, map
    bit-for-bit). THE ZERO-SCORE EDGE (Scout B3's derivation, pinned):
    var = 0 -> is_flat = 0 AND score = 0 -> threshold = 0 -> EVERY block
    or-equals 1 (T5b; a single ramp block returns 1 with flat[0] == 1).
    RED/TEST FINDINGS: (1) the g_xx == g_yy bitwise + g_xy == 0 fixtures
    (the a=2 cross-checkerboard, the (2,2) cross) drive the reference's
    OWN sqrt(trace*trace - 4*det) into the NaN domain through cancellation
    rounding (det = fl(gxx*gxx) vs trace^2 = (2gxx)^2 round
    independently; the sub-ulp difference goes negative) - is_flat reads
    false and the score goes NaN; NOT pinned as a fixture (qsort on NaN
    is implementation-defined) and avoided by construction: every flat
    fixture keeps g_xy != 0 (T5d) or trace == 0 exactly (the checkerboards,
    where sqrt(0 - 0) = 0 is exact). (2) THREE hand-derivation defects
    caught by the suite, all test-side: the T4 fixture data (row [10,20,
    20,20] instead of [0,0,10,20] - the clamped reads never touched the
    intended pixels), T8's A[2][1] expectation (60, not 12) and T12's
    normalization (A entries carry ONE factor 1/255^2 via buffer_norm, so
    x = [0, 1] and ar_gain = sqrt(16.5/(65025*1e-6)) = 15.93, not the
    /255^4 pair first derived). (3) The Edit tool fuzzy-matched a tail
    anchor twice: once deleting updatePiecewiseLinearResidual +
    noiseStrengthSolverFitPiecewise from noise_model.cpp (LNK2019 caught
    it, restored verbatim) and once replacing T5b's flat[0] == 1 with
    == 255 (the suite caught it) - tail anchors now carry unique
    context. MUTATIONS (6, all run against the final fixture set, all
    reverted, all killed by NAMED fixtures): sigmoid w0<->w2 swap ->
    T5e (the marked set flips {Y,Z} -> {Z,X}: Y 1 -> 0); w0<->w1 and
    w1<->w2 swaps -> T5c (every special-block score saturates to 0 or 1
    and A gets marked - map differs); k_trace 0.15 -> 0.05 -> T5d block 0
    (trace 1.26618e-4 > 4.8828e-5 -> flat[0] 255 -> 1); k_ratio 1.25 ->
    2.5 -> T5d block 1 (ratio 1.55192 < 2.5 -> flat[1] 1 -> 255);
    90th-percentile index 90 -> 80 -> T5c (threshold 0 marks all 20);
    EXTRACT_AR_ROW coordinate order swap -> T7 (up != left residuals);
    the :845-:849 flat-right branch removed -> T9 fixture 2 (98
    observations -> 91). MEASURED (2026-11-04): ctest 11/11 passed,
    0 failed, 266.52 s; GATE unchanged 884,851 B, byte-identical, diff 0
    (analysis-only code, no generator input); coverage A11 fraction
    0.1798 -> 0.2351 (2163 -> 2828, +665: 664 nb claimed of the 747
    in-scope, the 83 parked lines itemized above) and the total
    14.8% -> 15.2% (24,008 / 157,718); cite_check 500 citations, 489
    resolved, 0 out-of-range (11 unresolved = the known external decoder
    set); doc_audit PASS (exit 0; the 3 candidates it flags are dated
    historical run records - 5ce0224's own GATE figure 884,953 B and the
    AN4/CS-era percentages - correct for their own commits). Host only,
    no GPU twin (parked, named - the finder is a per-block double
    least-squares fit and the solver family is the AN16 parking).

  - [x] **A8-CAMPAIGN OPENED (2026-11-03, PERRY-A8/DF1): the deblocking
    kernel family is ported in src/l10_filters (l10_filters:: namespace,
    ctest target l10_filters - the suite went 10 -> 11 targets).** The
    user set the campaign target at 20% portable-C coverage; scout F
    measured the path and the A8 kernel campaign is its core, the
    deblocking kernels being the easiest pure-math block. **THE
    PAIRED-METRIC CAVEAT (verbatim, applies to every A8-kernel slice):**
    this slice is COVERAGE-ONLY - it moves no conformance count, touches
    no bitstream (the filter enable bits stay literal 0), and must not be
    read as progress toward decoder conformance. The A8 driver wiring
    that WOULD move conformance is a separate, larger campaign,
    deliberately not opened. **THE DF1/DF2 SPLIT:** DF1 (this slice) =
    the 8-bit mask/flat/hev gates, the filter4/6/8 cores, the lpf 4/6/8
    h+v entry points and update_sharpness; DF2 (a later commit) =
    filter14 + mb_lpf_*_edge_w + lpf_h/v_14_c (:786-:889, 95 nblk).
    Parked by name inside DF1's range: highbd_flat_mask3_chroma
    :194-:203, highbd_filter_mask2/filter_mask/flat_mask4 :388-:430, the
    :431-:567 and :591-:780 highbd blocks, signed_char_clamp_high
    :34-:44. Reference: third_party/SVT-AV1/Source/Lib/Codec/
    deblocking_common.c (782 nb; the 8-bit pure surface is 308 nblk, DF1
    scope 213 nblk per the brief). Every anchor was re-verified against
    the tree: all 16 spans match (filter_mask2 :152-:158, filter_mask
    :160-:171, filter_mask3_chroma :173-:182, flat_mask3_chroma
    :184-:192, flat_mask4 :205-:215, hev_mask :218-:223, filter4
    :225-:251, lpf_horizontal_4_c :253-:267, lpf_vertical_4_c :269-:283,
    filter6 :285-:299, filter8 :301-:317, lpf_horizontal_6_c :319-:335,
    lpf_vertical_6_c :337-:353, lpf_horizontal_8_c :355-:371,
    lpf_vertical_8_c :373-:386, svt_aom_update_sharpness :568-:589;
    MAX_LOOP_FILTER 63 at definitions.h:1652, SIMD_WIDTH 16 at :1653,
    LoopFilterThresh at :1678-:1682, lfthr[MAX_LOOP_FILTER+1] at :1685).
    NO anchor correction was needed - the scout's tables all verified.
    **MEASURED span counts (non-blank): the listed DF1 spans sum to 212
    nblk (78+28+60+28+18), and the port additionally carries the
    signed_char_clamp helper :30-:32 (3 nblk) that filter4 requires, so
    the ported reference surface is 215 nblk; the brief's "~213" sat
    between the two and the coverage fraction was set from the measured
    215.** RED evidence: the first slice's build failed with
    "error C1083: Cannot open include file: 'filters.h'" (the
    missing-layer compile failure), then each function landed behind a
    failing assertion or unresolved-symbol link (LNK2019 x9); three
    fixtures fired on WRONG hand-derivations or non-discriminating shapes
    of mine and were corrected as findings, not papered over (the filter8
    op2 derivation 701->601, i.e. 88->75; the filterMask six-tap
    enumeration rows 5/6 initially re-breached q1-q0; the filter6
    flat-path fixture was NOT discriminating on flat-domain pixels -
    fallback and 5-tap coincide there - and was replaced by an asymmetric
    instrument-driven fixture; the F3 outer-adjustment fixture passed on
    first build and is declared the named killer-fixture for the
    outer-adjustment mutations). GREEN: 32 test cases / 1209 assertions,
    0 failed (tests/test_filters.cpp; av1_l10_filters_tests). MUTATIONS
    (all captured against the FINAL fixture set, all reverted, all killed
    by named fixtures): M1 filter6 tap swap (q0*3+...+p2) -> 3 fail
    (filter6 flat + lpfHorizontal6 flat col + lpfVertical6 flat row);
    M2 scc low clamp -128 -> -127 -> 2 fail (signedCharClamp fixture);
    M3 hev_mask inverted (~hev) -> 11 fail (hevMask fixture + F2 + the
    F2-derived lpf patterns); M4 mblim 2*(lvl+2) -> 2*lvl -> 5 fail
    (both updateSharpness fixtures); M5 lpfHorizontal4 ++s -> s += pitch
    -> 4 fail (per-column fixture); M6 filterMask2 blimit *2 dropped ->
    1 fail (blimit-line fixture). Port-shape deviations (named):
    blimit/limit/thresh flattened from const uint8_t* (SIMD_WIDTH
    element-[0] reads) to scalar uint8_t parameters; explicit
    static_cast<int8_t> narrowing casts added where the reference relies
    on implicit int8 assignment (MSVC /W4 hygiene; semantics unchanged);
    signedCharClamp exported (file-local static INLINE in the reference)
    so the clamp CONSTANTS are directly testable; LoopFilterInfoN carries
    the lfthr table only (lvl[] belongs to the loop_filter_frame_init
    driver). MEASURED (2026-11-03): ctest 11/11 (the time is in the
    commit message); GATE byte-identical, diff 0 (no generator input);
    coverage A8 0.00 -> 0.0203 (+215 non-blank ref lines: 212 DF1 spans
    + 3 scc), total 22,530 -> 22,745 of 157,718; the printed percentage
    MOVED: 14.3% -> 14.4% (22,745/157,718 = 14.4242%); the paired
    conformance count UNCHANGED (9 artifacts, all content-1:1) - exactly
    the coverage-only shape the caveat names.
  - [x] **A8/DF2 (2026-11-03, PERRY-A8/DF2): the 14-tap family landed**
    (filter14 :786-:809, mb_lpf_horizontal_edge_w :811-:847,
    lpf_horizontal_14_c :849-:852, mb_lpf_vertical_edge_w :854-:885,
    lpf_vertical_14_c :887-:889; measured 23+35+4+30+3 = 95 nb, the
    DF1/DF2 split's promised span, deblocking_common.c 782 nb -> A8 at
    310 nb). Anchors re-verified against the tree; the COUNT SEMANTICS
    were pinned from the code, not the ambiguous brief: the horizontal
    entry passes count=1 and mb_lpf_horizontal_edge_w loops
    step*count = 4 columns (step=4 folded in), the vertical entry passes
    count=4 rows. The else chain STACKS filter14 -> filter8 -> filter4
    composed from the DF1 primitives (the mb_* edge functions are
    file-local static in the port, as in the reference). RED evidence:
    C2039 filter14 (S1), 11 behavioral REDs on the 13-tap lines (impulse
    fixtures: p6 impulse for the op side, q6 impulse for the oq side -
    oq0 has NO p6 tap so the p6 impulse cannot discriminate it; oq0 has
    p5..p0+q0..q6), C2039 lpfHorizontal14, LNK2019 lpfVertical14; three
    tests passed by design and were proven discriminating by mutation
    (op6/oq6-untouched via a stray-write mutation; mask=0 via dropping
    filter4's mask gate; the h/v count pins via count 1->2 / 4->8).
    Fixture findings, not papered over: the first S13 edit landed the
    untouched checks in the WRONG fixture (the q6 impulse, where
    op6=0/oq6=32) and failed for that reason; the first all-0 fixture
    set garbage pre-values on written taps, but every written tap is
    ALSO its own input (p5 = *op5 read before write), so the fixture was
    incoherent - corrected to a true all-zero block. MUTATIONS (captured
    against the final fixture set, all reverted, each killed by a named
    fixture): M1 op5 tap order swapped (p6*2/p5*7) -> "filter14 op5 tap
    order" (16 vs 11); M2 flat2 span p5-for-p6 -> "filter14 flat2
    boundary: core flat, outer broken" (BOTH op5 and oq0 assertions
    failed: flat2 flipped 0->1 sends the block down the 13-tap path);
    M3 else chain reordered (else->filter4) -> "filter14 else-stack:
    flat2=0 flat=1 takes the filter8 path" (op2 stayed 99); M4 RPOT
    shift 4->3 -> "filter14 saturation: all-255" (op5 = 254, not 255).
    GREEN: 40 test cases / 1240 assertions, 0 failed. MEASURED
    (2026-11-03): coverage A8 0.0203 -> 0.0292 (+95 nb), total
    22,745 -> 22,840 of 157,718; the printed percentage MOVED:
    14.4% -> 14.5% (22,840/157,718 = 14.4807% crosses the 14.45
    boundary); GATE byte-identical diff 0; the paired conformance count
    UNCHANGED (9 artifacts, all content-1:1) - COVERAGE-ONLY again.
  - [x] **A8/CDEF1 (2026-11-04, PERRY-A8): the CDEF find_dir + filter kernel
    family landed** in src/l10_filters/cdef.{h,cpp} + tests/test_cdef.cpp
    (test target registered). Spans (cdef.c, 367 nb measured): sign :16-:18,
    constrain :20-:27, eb_cdef_directions_padded :35-:56 (+ :58),
    adjust_strength :66-:70, svt_aom_cdef_find_dir_c :88-:150 (the SPEC
    kernel; cost MAXimizes because cost[d] is the weighted variance of the
    input around its per-line means along direction d - the sum(x^2) term
    cancels across directions), find_dir_dual_c :152-:156, cdef_find_dir
    :158-:187 (list walker), pri/sec taps :189-:190 ({{4,2},{3,3}} /
    {{2,1},{2,1}}), svt_cdef_filter_block_c :193-:254 (the 16-bit SPEC
    filter: CDEF_VERY_LARGE 0x7F7F, max guarded vs sentinel, min
    unguarded-but-sentinel-never-wins, int16 sum, y = clamp(x +
    ((8+sum-(sum<0))>>4), min, max)), filter_block_8bit_c :257-:300,
    find_dir_8bit_c :303-:311, find_dir_dual_8bit_c :313-:317,
    eb_cdef_directions_rc :408-:422, cdef_tap_off_frame :427-:430,
    filter_block_8bit_bounded_c :437-:504 and cdef_find_dir_8bit :509-:535.
    Named deviations: cdefSign/cdefConstrain exported (file-local static
    INLINE in the reference) for direct testability - DF1
    signedCharClamp precedent; a local CdefBlockSize enum (only equality is
    used; l0_core::BlockSize lacks 4X8/8X4, shared header not extended);
    getMsb file-local (definitions.h:628-643 portable fallback). Fixture
    derivations: the var fixture FAILED FIRST (215040 vs the brief-worked
    1720320) because div_table[8] = 105 = 840/8, the 8-pixel-bucket weight;
    the port was right, the hand-derivation was wrong. The 16-bit kernel is
    the SPEC the 8-bit twins replicate - the derivation relationship is
    pinned by tests (8-bit == 16-bit on widened sentinel-free input; bounded
    == 16-bit with sentinels at exactly the off-frame tap positions, both
    corners), not by shared code. Integer-only verified (no float/double
    code in cdef.{h,cpp}). MUTATIONS (all reverted, against the FINAL set):
    M1 whole-pair dir+2/dir-2 swap SURVIVES BY CONSTRUCTION (the read
    multiset {+d1,-d1,+d2,-d2} is permutation-invariant and sum/max/min are
    order-independent) - sharpened to the minimal observable form (s0's
    offset dir+4 -> dir), killed by the asymmetric sec fixture (129 vs 128)
    plus the 8-bit==16-bit pin; M2 div_table[1]<->[2] (840<->420) survived
    the pre-existing set and was killed by a NEW weighting fixture (dir 6
    wins by 36,126,720 vs 36,114,432, unique; derived with an independent
    PowerShell replica of the cost walk, replica verified to reproduce the
    215040 var fixture exactly; mutant flips to dir 0); M3 damping shift
    (-1) killed by the constrain boundary pin (8 vs 0); M4 sentinel guard
    inversion killed by the 208-clamp fixture (210 vs 208); M5 bounded edge
    flag (r >= rows -> r > rows) killed by the bottom+right corner
    sentinel-equivalence fixture; BONUS partial[0]/partial[4] swap killed by
    the dir 3/4/5 sweeps + the weighting fixture.     GREEN: 87 test cases / 1281 assertions, 0 failed (l10_filters; the
    DF1/DF2 cases included; +47 cases / +41 assertions over DF2).
    MEASURED (2026-11-04): coverage A8 0.0292 -> 0.0639 (+367 nb), total
    22,840 -> 23,207 of 157,718; the printed percentage MOVED: 14.5% ->
    14.7% (23,207/157,718 = 14.7168% crosses the 14.65 boundary); GATE
    byte-identical 884,851 B; the paired conformance count UNCHANGED (9
    artifacts, all content-1:1) - COVERAGE-ONLY. PARKED: cdef_filter_fb and
    the CDEF_8BITS_PATH fb/lbd drivers (:322-:778 remainder - CDEF2),
    svt_aom_copy_rect8 (cdef_copy.h - CDEF2), enc_cdef mse/search (CDEF3).
|  - [x] **A8/CDEF2 (2026-11-04, PERRY-A8): the fb/lbd driver chain + the
|    copy helpers landed** in src/l10_filters/cdef.{h,cpp} +
|    tests/test_cdef2.cpp (registered; the CDEF1 test file untouched).
|    Spans, 377 nb measured span-by-span: svt_aom_copy_rect8_8bit_to_16bit_c
|    cdef.c:72-:79 (8), svt_cdef_filter_fb :322-:402 (76 - the brief's
|    81/97/65 counts did not reproduce; 76/92/64 measured),
|    cdef_filter_fb_lbd_impl :542-:638 (92), the luma/chroma wrappers
|    :640-:704 (64), the dispatch svt_cdef_filter_fb_lbd :706-:778 (73),
|    and cdef_copy.h svt_cdef_copy_rect8 :28-:74 (47), svt_aom_copy_rect
|    :79-:85 (7) and svt_aom_copy_sb8_16 :96-:105 (10). Named deviations:
|    cdefPriStrength/cdefSecStrength factored out of the fb bodies
|    (:327-:329 / :551-:553; cdefSign precedent) so the encoding contract
|    s = pri*4 + sec, sec codes {0,1,2,3} -> {0,1,2,4}, is directly
|    testable; the impl exported as a plain function where the reference
|    AOM_FORCE_INLINEs it into the wrappers (perf property, not behavior).
|    Anchor notes: PLANE_Y = 0 = the first enum value (definitions.h:683),
|    so pli != 0 is chroma; CDEF_8BITS_PATH has NO definition in Codec or
|    the cmake files - it is a build-system define, and the :506/:779
|    guard wraps the 8-bit list walker :509-:535, the impl/wrappers/
|    dispatch :542-:778 AND the cdef_copy.h include (:507), while the
|    16-bit fb driver :322-:402 is OUTSIDE (always compiled); the brief's
|    "s=12 -> pri 3/sec 1?" derived to pri 3/sec 0 (12%4 = 0); copy_rect
|    landed as copy_sb8_16's is_16bit-branch dependency despite the brief's
|    park note (named), fill_rect parked (callers all in enc_cdef.c).
|    GREEN: 113 test cases / 1316 assertions, 0 failed (l10_filters,
|    +26 cases / +35 assertions over CDEF1); full ctest 11/11, 271.56 s.
|    MUTATIONS (all reverted, against the FINAL set): M1 swapped pri/sec
|    derivation killed by 13 cases; M2 dirinit stale-check dropped killed
|    by 5 (the poisoned-dir fixtures); M3 edgeRight off-by-one (bxLast-1)
|    killed by the named right-edge fixture; M4 swapped v/h halo offsets
|    in copy_rect8 killed by the two offset fixtures; M5 fb t-selection
|    swapped killed by 4 (incl. the chroma pli=1 t=pri fixture); M6
|    always-conv422 killed by the conv440 fixture. MEASURED (2026-11-04,
|    a8-kernels): coverage A8 0.0639 -> 0.0994 (+377 nb), total
|    24,375 -> 24,752 of 157,718; the printed percentage MOVED:
|    15.5% -> 15.7%; GATE byte-identical 884,851 B; the paired conformance
|    count UNCHANGED (9 artifacts, all content-1:1) - COVERAGE-ONLY.
|    PARKED (named): corner_match.c/
|    corner_detect.c (global-motion machinery, ORPHANED per Scout CDEF).
|  - [x] **A8/LR1 (2026-11-04): the restoration math core landed** in
|    src/l10_filters/restoration.{h,cpp} + tests/test_restoration.cpp
|    (registered; new test file, l10_filters::restoration namespace).
|    Spans, 243 nb measured span-by-span against the pinned restoration.c
|    (1534 nb): sgr_params :31-:49 (19), extend_frame_lowbd :110-:126 (17),
|    the svt_extend_frame entry :150-:157 (8), copy_tile_lowbd :159-:164
|    (6), the copy_tile dispatcher :173-:180 (8), boxsum1 :430-:495 (61),
|    boxsum2 :497-:584 (83), boxsum :586-:594 (9), svt_decode_xq :597-:608
|    (12), x_by_xplus1 :610-:625 (16), one_by_x :627-:630 (4). The brief's
|    ~370-450 nb estimate did not reproduce - the named spans sum to 243.
|    BRIEF CORRECTION (grep-verified): svt_decode_xq in this tree is the
|    params-aware version (r[0]==0 -> xq[0]=0, xq[1]=(1<<7)-xqd[1];
|    r[1]==0 -> xq[1]=0; else xq[1]=(1<<7)-xq[0]-xqd[1]), NOT the brief's
|    spec-style "xqd[0]==0 -> 96 else 128-3*xqd[0], xqd[1] -> 5*xqd[1]";
|    no 96 or 5* constant exists in :597-:608. Semantics finding: the
|    boxsum family's edge handling is TRUNCATION, not border reads - the
|    outermost rows/cols of the given array get 2-sums (r=1) / 3-sums
|    (r=2); composed, the walk is a 2D box sum clamped at the array
|    bounds, pinned by an independent clamped-box oracle on 7x9 fixtures
|    (distinct values, stride 12, sentinel padding proving no OOB reads).
|    Data tables pinned by 0-mismatch formula oracles over ALL entries:
|    x_by_xplus1[x] = floor((256*x + (x+1)/2) / (x+1)) with entry 0 = 1
|    and entry 255 = 256; one_by_x[x] = floor((4096 + (x+1)/2) / (x+1)).
|    Named deviations: file-local statics exported for testability
|    (cdefSign precedent); highbd branches assert-parked
|    (extend_frame_highbd :128-:148, copy_tile_highbd :166-:171 -
|    unreachable in our emission, enable_restoration stays 0);
|    svt_memcpy -> memcpy. GREEN: 133 test cases / 2237 assertions, 0
|    failed (l10_filters, +20 cases / +921 assertions over CDEF2); full
|    ctest 11/11, 290.27 s.
|    MUTATIONS (all reverted, against the FINAL set): M-sgr-row0 (r0 2->3)
|    killed by the row-0 test; M-sgr-row14 (s1 -1->0) killed by the 16-row
|    identity fixture; M-boxsum-clamp (top-edge a+b -> b+c) killed by the
|    7x9 oracle (all-ones cannot see direction); M-boxsum-sqr (vertical
|    else-branch squaring dropped) killed by the sqr fixture; M-boxsum2-
|    bound (i<height-3 -> height-2) killed by the oracle; M-boxsum-dispatch
|    (r==1/r==2 swap) killed by the dispatch fixture; M-decode-xq
|    ((1<<7) -> (1<<6) in the else branch, the adapted form of the brief's
|    96->128 swap) killed by the else-branch fixture; M-xbyx-entry (entry
|    103, 254 -> 999) killed by the formula oracle - and the REVERT itself
|    corrupted row 13 (restored with row-12 content), caught at entries
|    104-109 by the same oracle before any commit; M-onebyx-entry (entry
|    17, 195 -> 999) killed by the formula oracle; M-extend-bottom (bottom
|    fill emptied) killed by the extend fixture; M-copytile-stride (src
|    reads dst_stride) killed as a compile error (src_stride unreferenced,
|    C2220 warning-as-error).
|    MEASURED (2026-11-04, an14-noiseutil): coverage A8 0.0994 -> 0.1224
|    (+243 nb), total 25,097 -> 25,340 of 157,718; the printed percentage
|    MOVED: 15.9% -> 16.1% (25,340/157,718 = 16.0715% crosses the 16.05
|    boundary); GATE byte-identical 884,851 B; the paired conformance
|    count UNCHANGED (9 artifacts, all content-1:1) - COVERAGE-ONLY.
|    PARKED (named): the stripe machinery setup/restore_processing_
|    stripe_boundary :249-:397 and get_stripe_boundary_info :216
|    (RestorationTileLimits / RestorationLineBuffers struct-coupled),
|    wiener_filter_stripe :399 (RestorationUnitInfo + the convolve.c A13
|    dependency), the selfguided family :632-:962 (LR2), sgrproj/wiener
|    stripe + highbd :987-:1035, the :1040+ filter_unit/frame walkers,
|    :1124+ the tile walkers and boundary-line savers.
|  - [x] **A8/CDEF3 (2026-11-04, judge-merged from the parallel writer):
|    the enc_cdef mse/search block landed** in src/l10_filters/cdef.{h,cpp}
|    + tests/test_cdef3.cpp (registered in the CMake test list - the
|    writer's commit had left that line uncommitted; the judge added it at
|    merge). Spans, 318 nb MEASURED by the judge span-by-span against the
|    pinned enc_cdef.c (1017 nb) + cdef_copy.h: the four mse kernels
|    mse_8xn_16bit :24-:35 (12), mse_4xn_16bit :37-:48 (12), mse_8xn_8bit
|    :50-:61 (12), mse_4xn_8bit :63-:76 (13); the two dist bodies
|    svt_aom_compute_cdef_dist_16bit :77-:113 (37) and _8bit :115-:151
|    (37, the <8-rows/8-cols dispatch over the mse kernels); cdef_apply_fb
|    :200-:298 (99, the halo/copy walk calling the CDEF2 copy helpers +
|    the filter driver, inside #if CDEF_8BITS_PATH); svt_search_one_dual_c
|    :714-:772 (59, the greedy /3 search over (lev0,lev1) windows) and
|    joint_strength_search_dual :787-:818 (31); cdef_copy.h
|    svt_aom_fill_rect :88-:94 (6, the CDEF2-parked helper, now landed).
|    WRITER-CLAIM CORRECTION (the judge's re-measure, named): the writer's
|    register line and coverage row quoted "A8 10% (1054/10600)" - that is
|    the PRE-CDEF3 count (its branch had no LR1) and the writer never
|    moved the fraction; the judge measured the spans at 318 nb and set
|    A8 0.1224 -> 0.1524 (1615/10600, 15.2%; the judge's first run printed
|    1372 because it added 318 to the PRE-LR1 1054 instead of the post-LR1
|    1297 - caught by the regenerated tool run, see the CDEF3 register
|    entry), total 25,340 -> 25,658 (16.3%).
|    The commit message carried RED + mutation evidence but no suite or
|    byte figures - the judge's post-merge run is the measured record:
|    full ctest 11/11, GATE byte-identical 884,851 B diff 0. Mutations
|    named by the writer (mse stride swap, dist accumulation drop, search
|    window-init corruption, halo offset swap, fill_rect bound off-by-one)
|    each reverted after killing a named fixture. Coverage-only slice:
|    moves no conformance count, filter enable bits stay literal 0.
|    PARKED (named): svt_sb_compute_cdef_list :153-:199, svt_av1_cdef_frame
|    :300-:713, svt_pick_cdef_from_qp :823-:875, propagate_cdef_strength
|    :875-:897, finish_cdef_search :897-:1017 (the struct-walled driver
|    chain); corner_match.c/
|    corner_detect.c (global-motion machinery, ORPHANED per Scout CDEF).
|  - [x] **A8/LR2 (2026-11-04, PERRY-LR2, ff-merged at 7cca15c): the
|    selfguided restoration family lands** in src/l10_filters/restoration.
|    {h,cpp} + tests/test_restoration.cpp. Spans of restoration.c
|    :632-:962, 306 nb MEASURED by the writer span-by-span (the judge
|    re-ran coverage.ps1 in the worktree and spot-checked every cited
|    restoration.h constant line - 11/11 match): the fast internal
|    :632-:764 (125 nb; estimation rows stepped by 2, row-parity *6/*5
|    kernels, assert(r == 2) at the filter stage), the slow internal
|    :766-:884 (111 nb; row stride 1, the 3x3 *4/*3 kernel, nb = 5),
|    svt_av1_selfguided_restoration_c :886-:922 (34 nb; dgd32 staging +
|    the r[0]/r[1] skip pair) and svt_apply_selfguided_restoration_c
|    :924-:962 (36 nb; decodeXq composition + u/v accumulation + clip).
|    300 claimed (6 named-parked: the highbd staging loop :894-:898 = 5,
|    the :956 CONVERT_TO_SHORTPTR write = 1). The SGR constant set added
|    to our restoration.h (SGRPROJ_BORDER_HORZ/VERT :41-:42,
|    SGRPROJ_PRJ_BITS :94, SGRPROJ_RST_BITS :96, SGRPROJ_SGR_BITS/:SGR
|    :98-:99, MAX_RADIUS :110, SGRPROJ_MTABLE_BITS :112,
|    SGRPROJ_RECIP_BITS :113, RESTORATION_PROC_UNIT_PELS :76-:78,
|    RESTORATION_UNITPELS_MAX :84). RED: five compile-error slices + two
|    fixture-calibration REDs, both MEASURED findings, not code bugs:
|    (1) full-range LCG inputs drive z >= 255 everywhere, so A[k] = 256,
|    B[k] = 0 and BOTH kernels collapse to dst = 16*dgd - the fast/slow
|    pair is indistinguishable there, fixture moved to mid-variance;
|    (2) a BRIGHT outlier does not fire w < 0 (the filter preserves it),
|    the clip-low fixture moved to a DARK outlier. 13 new TEST_CASEs
|    (binary 162 cases / 3,142 assertions): three-estimator-regime
|    clamped-box oracles (saturated / mid / flat with hand-derived
|    fast 1602 / slow 1600), the r==0 skip sentinels, both clip bounds
|    with calibration CHECKs, eps-10 never-reads-skip. Mutations M1-M9:
|    M1 (even-row *6/*5 swap), M2 (odd-row (k-1) drop), M3 (RECIP shift
|    12->11), M4 (min(z,255) -> always-255, killed by the flat fixture
|    1602 -> 1600), M5 (inverted a*n < b*b guard), M6 (oneByX[n-1] ->
|    [n-2]) each killed by named fixtures; M7 (fast stride i+=2 -> i+=1)
|    SURVIVES BY CONSTRUCTION and is proven dead code, sharpened to
|    i+=3 (killed by 7); M9 measured COMPOUND with M8 still applied
|    (procedural slip, disclosed: 10 fail, 3 slow-specific beyond M8's
|    7). Writer's tree run: full suite 11/11 (269.14 s), GATE
|    byte-identical 884,851 B diff 0. Judge post-merge re-measure on
|    master: full suite 11/11 (260.65 s), GATE byte-identical
|    884,851 B diff 0. A8 fraction 0.1524 -> 0.1807 (1,615 -> 1,915 of
|    10,600), total 25,658 -> 25,958 (16.5%). Coverage-only slice: moves
|    no conformance count, enable_restoration stays literal 0. Named
|    deviations: the four reference statics exported (LR1 precedent);
|    highbd branches assert-parked with CONVERT_TO_SHORTPTR parked;
|    AOMMIN -> std::min(z, 255u); ROUND_POWER_OF_TWO via file-local
|    roundPowerOfTwoU32/roundPowerOfTwoI32 (definitions.h:457 shape);
|    clip_pixel_highbd via clipPixelHighbd (definitions.h:704-:714
|    switch shape); bit_depth kept symbolic, nothing hardcoded to 8;
|    REFACTOR: decodeXq's literal (1 << 7) -> (1 << sgrprojPrjBits),
|    green-before/after.
|    PARKED (named): sgrproj_filter_stripe :964+ and the stripe
|    machinery, sgrproj/wiener stripe + highbd :987-:1035, the :1040+
|    filter_unit/frame walkers, the :1124+ tile walkers.
|  - [x] **A8/GR1 (2026-11-04, PERRY-GR1, cherry-picked 582a409): the
|    film grain synthesis core lands** in src/l10_filters/grain.{h,cpp}
|    + tests/test_grain.cpp (namespace l10_filters::grain). 998 nb
|    claimed of grainSynthesis.c's 1,140 (judge band 995-1,020):
|    gaussian_sequence :28-:181 (2,048 entries transcribed, caveat
|    STATED, diff-verified), the rng pair :306-:328, init_arrays
|    :182-:266, luma/chroma grain generators :328-:466, scaling
|    :466-:506, add_noise_to_block :506-:607, params_equal :709-:793,
|    copy helpers + boundary overlaps :793-:865, the frame driver
|    :865-:1140. hbd :607-:709 (92) + dealloc :266-:287 (18)
|    named-parked. ~30 TEST_CASEs; 15 mutations killed by named
|    fixtures. BRIEF CORRECTIONS (writer, grep-verified): no noise_shape
|    parameter exists in the reference; AomFilmGrain lives in
|    EbSvtAv1.h, not grainSynthesis.h. RED: 12 slices, plus measured
|    hand-math anchor corrections on both port and oracle sides (the
|    row-xor is luma_line >> 5; the 2x2 luma average is (sum+2)>>2;
|    (32*20+128)>>8 = 3). Writer run: 13/13 (277.10 s), GATE
|    byte-identical 884,851 B. Coverage-only.
|  - [x] **A11/AN21 (2026-11-04, PERRY-AN21, cherry-picked f815055):
|    the resize 1D kernel family lands** in src/l11_resize (namespace
|    resize, new module - the scaffold commit 1e9ac65 pre-wired its
|    CMake). resize.c :147-:489 = 328 nb algorithm (judge re-measured
|    328) + the four interp tables resize.c :36-:137 (99) + the 1000-set
|    from super_res.c :20-:47 (28, charged to A8). 21 new TEST_CASEs, 15
|    nano-slices, 8 mutations killed (M8's killer is the 12->5
|    full-clamp path); one property-RED was a TEST BUG (the
|    in_length==1 break), corrected with M3 proving the corrected
|    property's discrimination; two oracle incidents disclosed (typo +
|    truncation-toward-zero). Parked: highbd :489-:781, save_YUV
|    :782-:791, pack/unpack_highbd :791-:881, the EbPictureBufferDesc
|    resize_frame driver :881+. Writer run: 13/13 (281.94 s), GATE
|    byte-identical 884,851 B. Coverage-only.
|  - [x] **A13/CV1 (2026-11-04, PERRY-CV1, ff-merged 3a1d0c9): the
|    convolve.c kernel family lands** in src/l12_convolve (namespace
|    convolve, new module). 163 nb (judge re-measured 161-163 band):
|    scalar products + filter offset/base, add_src horiz/vert hip, the
|    wiener convolve add-src (the uint16 staging contract: temp stride
|    128, h+6 rows, sentinel row), convolve_horiz/vert + the convolve8
|    pair; ConvolveParams + get_conv_params_wiener + the sub_pel_filters_8
|    table (128 entries, diff-verified). highbd :155-:253 (93) parked. 14
|    TEST_CASEs, 6 mutations killed. Writer run: 13/13 (287.33 s), GATE
|    byte-identical 884,851 B. LR3 (the restoration stripe family)
|    depends on CV1 and is the next wave. Coverage-only.
|    WAVE-CLOSE (judge, post-merge re-measure on master): full ctest
|    13/13 (264.97 s - the suite is 13 targets now: l11_resize +
|    l12_convolve joined at the scaffold), GATE byte-identical
|    884,851 B diff 0, coverage 17.5% (27,575/157,718): A8 28% (2,942),
|    A11 30% (3,600), A13 9% (477).
|  - [x] **A8/LR3 (2026-11-04, PERRY-LR3, ff-merged b888d90): the
|    restoration stripe/unit family lands** in src/l10_filters/restoration
|    - 249 nb ported (whole_frame_rect, count_units_in_tile,
|    get_stripe_boundary_info, setup/restore_processing_stripe_boundary,
|    wiener_filter_stripe, sgrproj_filter_stripe,
|    svt_av1_loop_restoration_filter_unit), 571 nb named-parked (the
|    highbd stripes, the Av1Common-walled filter_frame pair, the tile
|    walkers). The wiener stripe consumes the landed
|    convolve::wienerConvolveAddSrc - the l10 link line gained
|    av1_convolve under a JUDGE COURT ORDER (one line, named in the
|    commit). FINDING: WienerInfo's alignas(16) is LOAD-BEARING - the
|    convolve selects its tap row BY ADDRESS ALIGNMENT (measured offV=15).
|    FINDING: the wiener stripe's w round-up rule differs from sgrproj's
|    plain AOMMIN; M1 pinned it by the overflow-region observation. 13 new
|    TEST_CASEs (206 in the l10 exe), 6 mutations killed. Writer run
|    14/14 (280.56 s), GATE byte-identical 884,851 B. The stale-exe trap
|    hit once (C4100-as-C2220) and was named - later greens verified by
|    case count. Coverage-only.
|  - [x] **A12/PAL1 (2026-11-04, PERRY-PAL1, cherry-picked 81edc4d): the
|    palette + k-means family lands** in src/l13_palette (new module,
|    scaffold e128cbb) - 389 nb of palette.c (+18 of
|    pic_analysis_process.c charged to A11; count_colors' body lives
|    there), k_means_template.h bodies both dims (k 2..8 enumerated). 39
|    TEST_CASEs / 371 assertions, 9 mutations killed (M5/M8/M9 survived
|    their first form and were sharpened - disclosed). BRIEF CORRECTIONS:
|    count_colors is DEFINED in pic_analysis_process.c:868-:909; dim-2
|    k-means has no portable-C caller (palette.c:526 is dim 1) - ported +
|    tested anyway. Writer run 14/14 (276.64 s), GATE byte-identical
|    884,851 B; one non-reproducing l10 launch flake named (0xc0000374).
|    A12 0.00 -> 0.2413. Coverage-only.
|  - [x] **A1/TX1 (2026-11-04, PERRY-TX1, cherry-picked 6634c20): the
|    non-square 2D transform family lands** in src/l3_transforms - 14
|    shapes enumerated (the brief's 12 missed 8x16/16x8; the writer
|    caught it), the generic cfg machinery (shift/type/cos_bit tables +
|    two_d_core + dispatch switches) generalized, 76 admissible
|    (shape,TxType) pairs enumerated (46 fwd / 62 inv), roundtrip
|    exactness classified per shape (8x16 exact, 16x8 lossy-1 - the
|    reference itself is asymmetric, measured and pinned). 113 TEST_CASEs
|    / 444 assertions, 7 mutations killed. JUDGE CORRECTION: the writer's
|    span set claimed 1,148 nb, of which 220 (inv_transforms.c
|    :2901-:3137, ALL highbd_inv_txfm_add_* wrappers) are highbd and
|    NAMED-PARKED - A1 charges 928, 0.33 -> 0.3643. Writer run 14/14
|    (278.55 s), GATE byte-identical 884,851 B. Host only, no GPU twins
|    (named). Coverage-only.
|  - [x] **WAVE-2 CLOSE (judge, post-merge re-measure on master)**: full
|    ctest 14/14 (272.63 s - l13_palette is the 14th target since
|    e128cbb), GATE byte-identical 884,851 B diff 0, coverage 18.5%
|    (29,157/157,718): A1 36% (9,839), A8 30% (3,191), A11 30% (3,618),
|    A12 24% (389). The 20% push needs ~+2,350 more; wave 3 opens
|    immediately.
|  - [x] **A11/TF1 (2026-11-04, PERRY-TF1, ff-merged 736f2cc): the
|    temporal filtering kernel family lands** in src/l9_analysis/
|    temporal_filter.{h,cpp} + tests/test_temporal.cpp (namespace
|    analysis::temporal) - 534 nb of temporal_filtering.c (judge
|    re-measured exact, span-by-span): the log1p_tab_fp16 table
|    :339-:565 (227, mechanically extracted, 0 hand-typed), noise_log1p
|    :568-:586, decay/shift factors :589-:619, the expf/sqrt tables
|    :624-:677, the squared-error sum :697-:707 and both planewise
|    kernel pairs (zz :738-:814, non-zz :930-:1087). Consumed MeContext
|    fields threaded as parameters. PARKED named: the hbd twins, the
|    subpel searches, block_plane_wise, apply_filtering_central (wall
|    deep). 21 TEST_CASEs, 6 mutations killed. BRIEF CORRECTIONS: the
|    writer's span boundaries supersede the brief's (measured); the
|    brief's "partial (<=) vs full (<) split" phrasing did not
|    reproduce - the actual half-open subblock/quadrant rule pinned via
|    M3. Writer run 14/14 (280.64 s), GATE byte-identical 884,851 B.
|    A11 0.3008 -> 0.3452. Coverage-only.
|  - [x] **A14/PU1 (2026-11-04, PERRY-PU1, cherry-picked 64778f3): the
|    pack/unpack + blend + VAR family lands** in src/l9_analysis/
|    packunpack.{h,cpp} + the analysis PU1 block - pack_unpack_c.c WHOLE
|    (183 nb, all 7 kernels), blend_a64_mask_c.c WHOLE (31 nb, the
|    vmask blend - its reference name carries "highbd" but it is
|    struct-free; judgment named) and variance.c varianceCore + the 20
|    missing VAR instances (general two-buffer shape; AN8's offs-folded
|    shape coexists) = +236. FINDING pinned: at bStride 0 varianceCore
|    still indexes b[0..w-1] - the offs array is REAL. 9 mutations
|    killed. PARKED named: SUBPIX/OBMC_VAR families, the bilinear
|    helpers, upsampled_pred, the highbd wrappers. Writer run 14/14
|    (281.62 s), GATE byte-identical 884,851 B. A14 0.316 -> 0.4768.
|    Coverage-only.
|  - [x] **A6/PO1 (2026-11-04, PERRY-PO1, cherry-picked 0b06713): the
|    struct-free pic_operators kernels land** in src/l6_pipeline/
|    picops.{h,cpp} + tests/test_picops.cpp (namespace pipeline::picops)
|    - 199 nb: the two residual kernels (NO clamp, the uint16 wrap-cast
|    - matches the l6 convention), the three full-distortion kernels +
|    the 32-single dispatcher (shift-free int64 SQR - the brief's
|    shift-table claim did not reproduce, corrected), the yv12 copy trio
|    and generatePadding16Bit (struct-free; AN10 had NAMED it excluded -
|    now landed in picops). PARKED 172 named (the pack2d/unpack2d
|    dispatches - callees are PU1's packunpack; the five
|    EbPictureBufferDesc-walled pic drivers). 14 TEST_CASEs, 11 mutation
|    kills (the naive predOffset mutant is a compile-kill under /WX -
|    behavioral kill used instead). INCIDENT disclosed: picops.cpp was
|    overwritten mid-session by out-of-band activity (recovered; the
|    Copy-Item-timestamp/stale-obj lesson recorded in the commit).
|    memset32bit grep-verified DEAD. Writer run 14/14 (278.73 s + the
|    first full 280.06 s), GATE byte-identical 884,851 B. A6 0.1102 ->
|    0.1245. Coverage-only.
|  - [x] **WAVE-3 CLOSE (judge, post-merge re-measure on master)**: full
|    ctest 14/14 (278.04 s), GATE byte-identical 884,851 B diff 0,
|    coverage 19.1% (30,126/157,718): A6 12% (1,734), A11 35% (4,152),
|    A14 48% (699). ~+1,400 nb to 20%; wave 4 opens immediately.
|  - [x] **A12/SEG1 (2026-11-04, PERRY-SEG1, ff-merged 81e5020): the
|    struct-free segmentation surface lands** in
|    src/l13_palette/segmentation.{h,cpp} + tests/test_segmentation.cpp
|    (namespace l13_palette::segmentation) - 116 nb ported
|    (get_variance_for_cu :23-:84, calculate_segmentation_data
|    :260-:271, find_segment_qps :273-:326 + 3 nb of params tables);
|    165 parked (the roi_map/PCS walls); temporally_update_qps
|    grep-verified DEAD (declared, defined nowhere). QUIRKS PRESERVED
|    1:1 and fixture-pinned: the ROUND identity (step_size can only
|    ever be 1), the POW2 narrowing wraps, the descending bin-edge
|    pairing, the transposed getVarianceForCu index pairings, log2f_safe
|    = get_msb(x|1). 17 TEST_CASEs, 6 mutations killed. Writer run
|    15/15 (289.45 s - l14_utility is the 15th target), GATE
|    byte-identical 884,851 B. A12 0.2413 -> 0.3133 (389 + 116 = 505 of
|    1,612). Coverage-only.
|  - [x] **A13/U1 (2026-11-04, PERRY-U1, cherry-picked bf6d225): the
|    utility.c surface lands** in src/l14_utility (new module, scaffold
|    0f0cf7e; namespace l14_utility) - 347 nb of utility.c (the block
|    geometry builder svt_aom_build_blk_geom :332-:413 = 82, the md-scan
|    walk :227-:289, the coded-unit + mini-GOP stats arrays, the
|    ns/d1-depth-offset tables, hvsizeToBsize...) + 31 nb of
|    common_utils.c dependencies (ssSizeLookup + getPlaneBlockSize) =
|    378 nb to A13. 26 TEST_CASEs / 647 assertions incl. the FULL
|    builder enumeration over all 11 geoms + the GEOM_2 85-block
|    cross-check against coded_unit_stats_array (two independent
|    transcriptions agreeing through the algorithm). 6 mutations killed
|    - M6 by CRASH (the mutated gate overruns the 41-entry test array;
|    fail-fast 0xC0000409, mechanism named). Writer run 15/15 (289.39
|    s), GATE byte-identical 884,851 B. A13 0.0890 -> 0.1596. PARK: the
|    FIXED_POINT_ASSERT_TEST breakpoint (5 nb, dead under NDEBUG).
|    Coverage-only.
|  - [x] **A14/CS1 (2026-11-04, PERRY-CS1, cherry-picked 401a526): the
|    C_DEFAULT small-file sweep lands** (multi-home) - 322 ported / 177
|    recorded already-landed / 246 parked. NEW: picture_operators_c.c
|    195 nb (the WHOLE hadamard family + pictureCopy + copyWxh -> l6
|    picops; PO1's file was Codec/pic_operators.c, this sibling was
|    untouched), inter_prediction_c.c 28 nb (buildCompoundDiffwtdMaskD16
|    -> new src/l9_analysis/cdefault_extra), cfl_c.c 25 nb
|    (cflPredictLbd -> l4), compute_sad_c.c 52 + sad_av1.c 22 (sad16b +
|    sadLoopKernel + obmcSad -> l5). The overlap audit CONFIRMED
|    already-landed: encode_txb_ref (40, l7), filterintra (93, l4),
|    intra upsample (20, l4), compute_mean.h (AN1-AN4). 7 mutations
|    killed; 3 fixture-side non-reproductions disclosed. INCIDENT: a
|    hung cl.exe (PID 5752, ~5h17m at 11.6 CPU-seconds = mspdb/AV
|    deadlock, not a slow compile) wedged the writer's build; the judge
|    killed it and the writer resumed with no work lost - the
|    kill-the-hung-compiler recipe joins the ops notes. Writer run
|    15/15 (~301 s sum), GATE byte-identical 884,851 B. Charges: A2 +25
|    (0.9074), A3 +74 (0.0242), A14 +223 (0.6290). Coverage-only.
|  - [x] **WAVE-4 CLOSE (judge, post-merge re-measure on master)**: full
|    ctest 15/15 (294.41 s), GATE byte-identical 884,851 B diff 0,
|    coverage 19.6% (30,943/157,718): A2 91% (3,156), A3 2% (429), A12
|    31% (505), A13 16% (855), A14 63% (922). PARSE-BUG EPISODE: the
|    first post-merge tool run printed A12 as 0/0 and TOTAL 30,438 - an
|    embedded pipe in the SEG1 sentence (get_msb(x|1)) split the
|    pipe-delimited row; caught by the -11 covered move, sentence
|    rewritten, and the TRUE total is 30,943 not 30,448 (the broken
|    parse had also dropped A12's whole 505). ~+575 nb to 20%; wave 5
|    (the hash pair + global motion) opens immediately.
|  - [x] **A3/HM1 (2026-11-05, PERRY-HM1 + judge finalize, ff-merged
|    0152825): the motion-hash + global-motion surface lands** in
|    src/l5_motion/hash_motion.{h,cpp} + global_motion.{h,cpp} - 473 nb
|    judge-charge (crc32c pair hash.c :28-:70 = 41; the hash-table
|    machinery + block-hash generation + the walk, hash_motion.c
|    :20-:341 = 269; the GM param surface global_motion.c :30-:212 =
|    163 incl. refine_integerized_param with GmControls threaded as
|    scalars); parks 137 named (the two hbd twins + the correspondence/
|    PCS walls). 21 TEST_CASEs; M1-M5 killed, RED lines quoted in the
|    commit. TRANSPORT WEDGE INCIDENT (named, the ops lesson): the
|    writer's session wedged after the question "your shell caps at
|    120 s, run the suite for me" - the judge ran suite (15/15,
|    278.39 s) + GATE and sent the confirmation; the send appeared
|    undelivered (wait replayed a stale final), a cancel+resume hit
|    session_busy, and the judge nearly stomped the LIVE writer (its
|    worktree was mid-M-phase when the judge attempted a verification
|    mutation - the mutation was aborted, the file restored, the
|    worktree left alone). The writer was ALIVE the whole time
|    (session_busy was true) and completed properly: worklog
|    HM1_WORKLOG.md + commit. LESSONS: (a) wait's stale-final replay
|    is NOT evidence of death - check worktree mtimes/git state before
|    touching anything; (b) never mutate-verify a worktree that has
|    recent mtime activity; (c) children should write worklogs early
|    and often, not only at finalize.
|  - [x] **A9/RC1 (2026-11-05, judge slice, e0a8ac2): rc_tables.h
|    lands** in src/l15_rc (new module, scaffold 1909438) - 18
|    qindex-mapping tables x 256, 278 nb, mechanically extracted, the
|    runtime diff-verify test parses the reference file itself. RED:
|    C2039 findTable + the STALE-EXE TRAP during the strcmp include
|    miss (a ctest 'pass' over a failed build - caught, re-run clean).
|    PAIRED-METRIC CAVEAT STATED: transcription, not algorithm (the
|    AN14 OD_DIVU precedent). Suite 16/16 (277.79 s), GATE
|    byte-identical 884,851 B.
|  - [x] **WAVE-5 CLOSE / THE 20% LINE (judge, post-merge re-measure on
|    master)**: full ctest 16/16 (277.79 s), GATE byte-identical
|    884,851 B diff 0, coverage **20.1% (31,693/157,718)**: A3 5% (901),
|    A9 5% (278). **THE 20% TARGET IS CROSSED** - the campaign arc:
|    13.1 (AN1-3 era) -> 16.5 (LR2) -> 17.5 (wave 1) -> 18.5 (wave 2)
|    -> 19.1 (wave 3) -> 19.6 (wave 4) -> 20.1 (wave 5).
|  - [x] **A1/TX2 (2026-11-05, e2c5cf4): the remaining TxType surface
|    lands** in src/l3_transforms - the FULL 16-type list the lowbd
|    tables admit (definitions.h:1031-1047): set_flip_cfg verbatim
|    (inv_transforms.h:139-181, 39 nb), the vtx/htx tables all 16 rows
|    (:45-:80, 36 nb), fwdIdentity4..64/invIdentity4..64
|    (transforms.c:2318-:2359 + inv_transforms.c:2346-:2389, 78 nb;
|    the reference's fidentity/iidentity renamed per the port's
|    fwd/inv prefix convention, named deviation), the fwd/inv core
|    flip branches (transforms.c:2430-:2452 + inv_transforms.c:
|    2554-:2577, 47 nb - the TX1 fixed-zero-flips deviation
|    RESOLVED), IDTX joined at the 32-class shapes and the six
|    one-axis types at TX_32X32 through the CONFIG=1 fallback branch
|    (EbConfigMacros.h:246; the 64-axis shapes stay DCT_DCT-only),
|    supported() 165 fwd / 243 inv (+300 pairs). The ten square
|    facades route through the TX1 config+core path (the reference's
|    own facade shape) with the landed DCT/ADST outputs unchanged;
|    invTxfm2dAdd64x64 keeps the landed 4096 facade - routing it
|    through the compacting form broke the FS3 emission walk
|    (pipeline 1/16 red) and was REVERTED in-slice (FS5d stands).
|    204 nb measured. RED evidence: S1-S12 (compile C2039/LNK2019
|    REDs per kernel, the S2 SIGSEGV out-of-bounds kVtxTab[4] read,
|    two ORACLE BUGS named inside the tests (S8's DCT_FLIPADST
|    intermediate, S12a's row-2 condition) and the S6 negative-ramp
|    clip (the reference's own clipPixelAdd behavior)); M1-M5 killed
|    (the flip-axis group swap, the ud_flip read-branch inversion,
|    the fidtx16_range_mult2 corruption, the IDENTITY dispatch
|    break, the identity scale corruption). Suite 16/16 (285.87 s);
|    GATE byte-identical 884,851 B diff 0 - no generator input.
|    REGISTER-LAG NOTE (recorded at bf32b4c): this entry and SYM1's
|    belong in the slice's own commit; the state refresh
|    (AGENTS.md + coverage_areas.txt) was left uncommitted too and
|    landed at bf32b4c - the "register moves in the SAME commit"
|    rule was violated twice by wave 6 and is hereby repaired.
|  - [x] **A5/SYM1 (2026-11-05, c1ec838): the palette + segmentation
|    symbol surface lands** in src/l7_entropy - six palette CDF
|    families + the EcSegProbs struct (cabac_context_model.c:
|    :477-:586, the nine mechanical .inc extracts via the committed
|    tools/extract_palette_cdfs.ps1), allowPalette +
|    getPaletteBsizeCtx (FINDING pinned: the reference's
|    bsize >= BLOCK_8X8 gate is ENUM order, not geometry -
|    BLOCK_4X16/16X4 pass it; the enumerated 22-bsize want[] table
|    pins the quirk), deltaEncodePaletteColors, writeUniform/
|    readUniform + readLiteralBits, writePaletteColorsY/
|    readPaletteColorsY + the local indexColorCache twin
|    (DUPLICATED from l13_palette - l7 cannot link l13; both port
|    palette.c:111-141), writePaletteModeInfo (the uv continuation
|    PARKED - the pinned writer emits no uv palette,
|    entropy_coding.c:4371 asserts palette_size[1] == 0), the
|    fast-context family twin (palette.c:639-776, also duplicated),
|    tokenizeColorMap (palette.c:781-828; PAL1 had parked it) +
|    packMapTokens + getColorIndexContext + decodeColorMapTokens -
|    TWO roundtrip-caught defects named (the cdf-row pointer indexed
|    the ELEMENT dimension instead of the [ctx]-th ROW; an
|    out-of-range fixture map value, the fixture's bug), the wb trio
|    duplicated into l7 (entropy_coding.c:1343-1382; l7 cannot link
|    l8) + rbRead* + writeSegFeatures/readSegFeatures (a third
|    caught defect: the seg-enabled bit was a parameter; the reader
|    reads enabled itself and FORCES update_map=1/temporal=0/
|    update_data=1 at PRIMARY_REF_NONE), getSegmentId/
|    updateSegmentationMap/getSpatialSegPrediction/negInterleave/
|    negDeinterleave/writeSegmentId/readSegmentId. SVT-side 634 nb
|    (481 new-to-the-port + 153 duplicated with l13) + 242 nb aom
|    reader twins (out-of-tree, not in the denominator). M1-M6
|    killed (M3's palette-size ctx off-by-one is INVISIBLE to the
|    roundtrips - both sides share the shifted row; the pure-function
|    enumeration is the only guard). Suite 16/16 (278.64 s); GATE
|    byte-identical 884,851 B diff 0. Parks named: the seg TEMPORAL
|    path (the SVT writer SVT_ERRORs on it, entropy_coding.c:
|    :4895-:4903), write_palette_colors_uv (does not exist in the
|    pinned encoder).
|  - [x] **A3+A13+A14/IP1 (2026-11-07, PERRY-IP1, ff-merged 3205c8e):
|    the interp filter-params machinery + upsampled_pred land** in
|    src/l12_convolve - the five filter tables (sub_pel_filters_4
|    inter_prediction.c :257-:272 + _8sharp/_8smooth/bilinear/_4smooth
|    :1133-:1197, 80 nb, mechanically transcribed + diff-verified), the
|    params/getters surface (A3 +105), the enums/struct (A13 +34) and
|    av1_get_filter + svt_aom_upsampled_pred_c from C_DEFAULT/variance.c
|    :71-:137 (A14 +64 - BRIEF CORRECTION: the brief misplaced
|    upsampled_pred in inter_prediction.c; grep 0 hits there; the body
|    (void)s every struct param and carries four paths). 33 TEST_CASEs /
|    1,941 assertions; 7 mutations: 6 killed + M2 (intermediate_height
|    +1) SURVIVES BY CONSTRUCTION (a dead staged row is
|    output-invisible - genuine reference-side equivalence, sharpened to
|    a killed M2b); M7 FINDING: composition tests are BLIND to
|    shared-selection mutations - the enumeration tests discriminate.
|    Writer run 16/16 (273.07 s), GATE byte-identical 884,851 B.
|  - [x] **A14/SUB1 (2026-11-07, PERRY-SUB1, cherry-picked 16cfad2):
|    the subpel variance family lands** in src/l9_analysis/subpel
|    (namespace analysis::subpel) - the bilinear 2-tap pair + table,
|    the SUBPIX_VAR macro + 22 instances, the obmc core + OBMC_VAR/
|    OBMC_SUBPIX_VAR + 22 pairs = 149 nb new-to-the-port. FOUR BRIEF
|    CORRECTIONS by measurement: bilinear_filters_2t is [8][2] with
|    row 0 = {128, 0} (the {128-16i, 16i} oracle 0-mismatch), the
|    rounding is (sum + 64) >> 7, the counts are 22/22/22, the offset
|    grid is 0..7 per axis (the composition pinned over the FULL
|    64-offset grid). 15 TEST_CASEs, 7 mutations killed (M3's
|    second-pass dims swap needed a fatal-abort overrun to die). Two
|    mutant reverts were silent no-ops - final state grep-verified
|    clean, 219/219 (the stale-exe lesson again, in mutation
|    discipline). Writer run 16/16 (272.35 s), GATE byte-identical
|    884,851 B.
|  - [x] **JUDGE OPS ENTRY (the red scaffold + the silent-drop edit)**:
|    the wave-7 scaffold commit cfff19d landed RED (LNK2019 on
|    analysis::buildCompoundDiffwtdMaskD16) because the judge built the
|    l9 CMake edit from a stale read of the file and the edit tool
|    tolerated the mismatch, silently REPLACING cdefault_extra.cpp with
|    subpel.cpp on the shared add_library line. Fixed forward at
|    4f52507 (both lines kept); full suite green again (269.97 s).
|    LESSON: re-read shared build files IMMEDIATELY before editing;
|    a scaffold commit is a real commit needing the same GREEN gate.
|  - [x] **WAVE-7 CLOSE (judge, post-merge re-measure on master)**: full
|    ctest 16/16 (267.78 s after the power cut interrupted a first
|    attempt; the GATE run survived and was re-run byte-identical
|    884,851 B diff 0), coverage 20.8% (32,731/157,718): A3 6% (1,006),
|    A13 17% (889), A14 77% (1,135). A14's remaining 331 nb: the hbd
|    twins (named-parked) + the per-size SAD wrappers.
|  - [x] **A14/SW1 (2026-11-07, 4fe6acc): the SAD wrapper instances -
|    compute_sad_c.c + sad_av1.c land 100%** - the sadMxN macro + all
|    22 instances and the sadMxNx4D macro + all 22 instances
|    (compute_sad_c.c:103-193), the OBMCSADMxN macro + all 22 instances
|    (sad_av1.c:36-64), plus the generic helper the sadMxN macro
|    forwards to (svt_nxm_sad_kernel_helper_c :21-:40, ported verbatim
|    as nxmSadKernelHelper). The landed sad4x4..64x64 ARE the sadMxN
|    instances at those five sizes; the other 17 sadMxN sizes, all 22
|    4D wrappers and all 22 obmc wrappers are new thin instances in the
|    reference's own shape (sadMxN(m,n) = helper(height=n, width=m);
|    sadMxNx4D = the sadMxN instance per ref_array entry in index
|    order; OBMCSADMxN(m,n) = obmcSad(m=width, n=height)).
|  - [x] **A11/RS2 (2026-11-07, PERRY-RS2, ff-merged 8db61b7): the hbd
|    resize 1D family lands** in src/l11_resize - resize.c :489-:779 =
|    273 nb (judge re-measured exact), resolving the AN21 8-bit
|    discipline park (the HB1 pattern). BRIEF CORRECTION measured: the
|    hbd path does NOT scale filter coefficients by bd - the only bd
|    dependence is clip_pixel_highbd (cited per call site). 35 test
|    cases / 921 assertions incl. the full hbd@bd8 == 8-bit-twin sweep
|    over the enumerated length set + bd-10/12 clamp-firing absolutes;
|    6 mutations killed (M3's boundary flip SURVIVED its first fixture
|    - killed after an edge-contrast input; honest finding). FINDING:
|    a mutation that orphaned a parameter failed to BUILD (C4100 under
|    /WX) and left a stale exe reporting green - every mutation is now
|    compile-checked before its kill is claimed. Writer run 16/16
|    (268.09 s), GATE byte-identical 884,851 B. Coverage-only.
|  - [x] **A11/AM1+AN20 (2026-11-07, PERRY-AM1, cherry-picked ee8d249):
|    the vmaf activity-masking family lands** in src/l9_analysis -
|    pic_analysis_process.c 238 nb (the nine vmaf calculators + box
|    blur + unsharp + the preprocess driver, pa_ctx/pcs walls threaded),
|    the preprocessing statistics 89 nb (histogram bins + spatial
|    statistics + gathering), the temporal_filtering.c helpers 135 nb
|    (estimate_noise_fp16/avg_mad/gradient_coherence/the unsharp+blur
|    row kernels - the :3556-:3733 family the TF1 brief did not scout)
|    and firstpass.c AN20 the pure accumulation pair (13 nb; the
|    output_stats TWO_PASS wall stays parked) = 386 nb (judge
|    re-measured exact). 25 new TEST_CASEs (l9 251/251, 40,186
|    assertions); 11 mutations killed (M9 survived the LCG plane -
|    killed after a delta-plane strengthening); the literal gate_start
|    +1 off-by-one is UNOBSERVABLE under the committed float bands -
|    recorded, not faked. In-slice repair: a UTF-8 BOM + 3 non-ASCII
|    bytes from a Set-Content -Encoding utf8 write (the PS 5.1 trap,
|    live) stripped; all six files verified clean. Writer run 16/16
|    (265.22 s), GATE byte-identical 884,851 B. The INPUT-SIDE work for
|    the A4 RDO campaign: conformance-free.
|  - [x] **WAVE-9 CLOSE (judge, post-merge re-measure on master)**: full
|    rebuild + ctest 16/16 (264.09 s), GATE byte-identical 884,851 B
|    diff 0, coverage 21.4% (33,722/157,718): A11 40% (4,812). The A4
|    golden-regeneration campaign is blessed and opens next.
|    PAIRED-METRIC CAVEAT STATED: the instance lines move the coverage
|    number by transcription of the reference's own dispatch surface;
|    the algorithm cores were already landed and tested.
|    compute_sad_c.c and sad_av1.c land 100% of their portable surface,
|    grep-verified 0 of 66 missing. RED: per-increment C2039 compile
|    errors (sad4x8, sad8x4, sad128x128, the 22-size sweep).
|  - [x] **A14/HB1 (2026-11-07, a12ab21): the hbd twins complete the
|    four C_DEFAULT files - A14 COMPLETE** - DEVIATION RESOLUTION: the
|    hbd spans parked under the 8-bit discipline (PU1/AN8/CDEF1-era)
|    resolve as portable uint16 C; CONVERT_TO_SHORTPTR staging becomes
|    plain uint16 params (the CS1/LR1 precedent). Spans, 168 nb
|    measured span-by-span: variance.c:162-181
|    svt_aom_variance_highbd_c (16) -> packunpack::varianceHighbd;
|    variance.c:337-352 svt_aom_highbd_mse16x16_c (15) ->
|    packunpack::highbdMse16x16; cfl_c.c:46-59 svt_cfl_predict_hbd_c
|    (14) -> intra::cflPredictHbd; intra_prediction_c.c:15-37
|    upsample_intra_edge_high_c (21) -> intra::upsampleIntraEdgeHigh;
|    :64-92 highbd_dr_prediction_z3_c (27) -> intra::hbdDrZ3 (the
|    complete 54-config dy-surface enumeration);
|    picture_operators_c.c:176-:234 the two hb_col8 first/second-pass
|    helpers (26+26) + :238-:262 highbd_hadamard_8x8_c (23) ->
|    picops::highbdHadamard8x8. Brief non-reproductions named (its
|    ~17 nb z3 and 47 nb hadamard guesses did not reproduce).
|    Full-file inventory verdicts read every definition in all four
|    files and classified it; the last 44 nb = the declaration-shell/
|    glue surface, verified 1:1 before charging, license blocks
|    represented by provenance headers (not quoted).
|    derivation-relationship fixtures throughout (hbd == lbd widened at
|    bd 8); 7 mutations killed.
|  - [x] **WAVE-8 CLOSE / A14 COMPLETE (2026-11-07, 6a2bbfe)**: total
|    **21.0% (33,062/157,718)** - **A14 is the first COMPLETE area
|    (1,466/1,466 = 100%)**. Full rebuild -> ctest 16/16 (293.05 s),
|    GATE byte-identical 884,851 B diff 0, citations 0 out-of-range.
|    Remaining big blocks: A4 mode decision (3%), A10 picture mgmt (0%),
|    A3's ME driver surface (6%).
|  - [x] **A4/RE1 (2026-11-07, PERRY-RE1, cherry-picked 2b9ff79): the
|    rate-estimation core lands** in src/l16_rdo (new module, scaffold
|    bef6904; namespace l16_rdo) - the A4 golden-regeneration campaign's
|    foundation slice, CONFORMANCE-FREE (no emission change, no golden
|    churn - the wiring slices come later). md_rate_estimation.c spans:
|    svt_aom_get_syntax_rate_from_cdf :50-:75 (23 nb), the
|    estimate_syntax_rate INTRA surface :76-:269 (179 nb), the mv class
|    + nmv cost tables :370-:448 (74), svt_aom_estimate_mv_rate
|    :449-:485 (34), svt_aom_estimate_coefficients_rate :486-:607 (115),
|    the interintra-allowed helpers :608-:640 (26) + the header tables
|    (av1_prob_cost 8, the ext-tx tables 26) = 485 nb JUDGE-CHARGED
|    (the writer claimed 645; the judge struck the parked inter block
|    90 that was inside the quoted span and the 69-nb struct carry per
|    the AN17 precedent - both corrections named in the A4 row).
|    110,035 assertions; 10 mutations killed; M3's LESSON: an oracle
|    that reads the same fixture as the port cannot see a substitution
|    bug (the fixture was made divergent). The cfl sign-cost quirk
|    transcribed verbatim (the writer's first draft added sign_fac_bits
|    to BOTH planes - the oracle caught it, 128 failed). PARKED named:
|    update_stats :823-:1042 (211, BlkStruct-walled - the wiring
|    slices), update_part_stats :1043-:1105 (51, pcs-walled), the inter
|    block :270-:363 (90, intra-only emission). Writer run 17/17
|    (264.22 s), GATE byte-identical 884,851 B. The second commit
|    139b4c4 is the writer's own commit-message correction (estimates
|    -> measured, fixed forward per the HK1/L0 precedent).
|  - [x] **THE A4 GOLDEN-REGENERATION CAMPAIGN OPENS (the user blessed
|    it: 'wave 9 land, double check. go')**: the 1.6 ladder - RE1 the
|    rate-estimation core (LANDED, conformance-free) -> the RD-lite
|    SAD+rate composition -> angle-delta search -> tx-type search ->
|    trellis/optimize_b -> adaptive scan -> intra partition search.
|    The wiring slices change the emission: ALL NINE committed .obu
|    artifacts regenerate and the decoder gate re-runs as the planned
|    gated event. The conformance count moves WITH the coverage number
|    there - the paired metric working as designed.
|  - [x] **WAVE-10 CLOSE (judge, post-merge re-measure on master)**:
|    full rebuild + ctest 17/17 (262.85 s - l16_rdo is the 17th
|    target since bef6904), GATE byte-identical 884,851 B diff 0,
|    coverage 21.7% (34,207/157,718): A4 5% (1,418). The A4 campaign
|    continues: RE2 next.
|  - [x] **A1+A4+A5+A13/RE2 (2026-11-08, PERRY-RE2, cherry-picked
|    485f478 + the judge addendum 4f6e4d1): the optimize_b trellis
|    lands** in src/l16_rdo - full_loop.c :613-:1236 (562 nb: the cost
|    helpers, the three trellis updaters + update_skip +
|    update_coeff_eob_fast, svt_fast_optimize_b, the driver with the
|    pcs/ctx walls threaded as OptimizeBArgs) + the verified carries
|    (the GENERATED eb_av1_scan_orders via svt_aom_init_iscan
|    coefficients.c:314-:374 (59 nb, cross-checked against the landed
|    defaultScan4x4), the tx-size tables from common_utils (90),
|    get_eob_pos_token + get_txsize_entropy_ctx from entropy_coding.h
|    (12), cabac 18, rd_cost 29, md_process 4, definitions/utility 26)
|    + the court-ordered nz_map_ctx_offset.inc byte-copy (252 nb,
|    runtime twin-checked against BOTH the l7 copy and third_party
|    coefficients.c). TOTAL CHARGED 1,222 nb: A1 +1,043 (41%, 11,087),
|    A4 +33, A5 +30, A13 +116 (the carries verified as function/table
|    surface, not struct carries, per the AN17 precedent). 17 new
|    TEST_CASEs / 611,254 assertions incl. THE RD-MONOTONICITY PROPERTY
|    over the full grid + the full test-side transcription oracle;
|    9 writer mutations killed + the JUDGE'S J3 SURVIVOR sharpened by
|    the addendum (the FAST path's zbin-trim had no boundary fixture -
|    the flip band absCoeff in [29,56] at shift 0 was unreachable for
|    the writer's >=137 jumps; the boundary case is RED under the
|    mutation measured on a fresh mutant build, GREEN at HEAD). BRIEF
|    CORRECTIONS (writer, measured): the span map drifted (~585 vs
|    ~490); "scan tables landed in l3" was WRONG (l3 has only the
|    iscan formulas - the scan ORDERS are generated); the tx-helper
|    family lives in l7 (unlinkable). PROCESS: the writer initially
|    believed a nonexistent standing instruction blocked builds -
|    corrected to self-serve; the judge mis-directed one reply to the
|    stale RE1 event (bounced, resent). Writer run 17/17 (295.18 s),
|    GATE byte-identical 884,851 B. CONFORMANCE-FREE.
|  - [x] **A3+A4+A5+A13/RE3 (2026-11-09, PERRY-RE3, cherry-picked
|    d11678a): the rd_cost.c symbol-cost surface lands** in src/l16_rdo
|    - 459 nb ported (transform_type_rate_estimation :107-:153 (43),
|    update_eob_context :157-:195 (37, the cdf state-comparing grid),
|    cost_skip_txb :213-:222 (10), the one_eob + eob_loop +
|    cost_coeffs_txb driver :224-:474 (215), the uv fast rate + intra
|    fast cost :476-:640 (154)) + the verified carries (the mv trio
|    subset 24 -> A4, av1_ext_tx_ind 8 + update_cdf 27 +
|    get_unsigned_bits/write_uniform_cost 14 -> A5, the ext-tx getters
|    32 -> A13, is_comp_ref_allowed 3 -> A3) = 576 nb JUDGE-CHARGED
|    (the writer's 583 minus three double-counts caught at merge:
|    build_nmv 6 = RE1's :437-:448, get_qc_dqc/get_coeff_dist = RE2's
|    spans, the nz-map twin 26 = the RE2 .inc re-listed). 24 TEST_CASEs
|    incl. the 19-shape x 16-type tx-type grid; 8 writer mutations
|    killed + THREE JUDGE PROBES all killed (the eobFlag cdf16
|    adaptation nsymbs corruption - caught by BOTH the state assert
|    and the state-comparing memcmp grid; the CFL high-nibble index
|    corruption; the driver's not-skip base-cost swap). PARKED named:
|    the inter surfaces (~1,074 nb) + the in-body palette tail. Writer
|    run 17/17 (297.53 s), GATE byte-identical 884,851 B.
|    CONFORMANCE-FREE.
|  - [x] **A11/TF2 (2026-11-09, PERRY-TF2, cherry-picked 6e0359e): the
|    temporal-filtering hbd twins land** in src/l9_analysis/temporal_filter
|    - temporal_filtering.c :710-:720 + :832-:912 + :1105-:1267 = 234 nb
|    (judge re-measured span-by-span), resolving the TF1 8-bit-discipline
|    park (the RS2/HB1 pattern). BD FINDINGS: the zz hbd partial (void)s
|    bd (no bd arithmetic, the weight table identical to 8-bit); the
|    non-zz consumes bd ONLY as shift_factor = (bd-8)*2 into the SSE
|    reduction; the block-error pre-shifts are HARD-CODED >> 4/>> 6 at
|    hbd vs >> 0/>> 2 at 8-bit - NOT bd-parameterized (hbd == 8-bit twin
|    iff caller errors are x16 - pinned); the accumulators do NOT widen
|    (the count wrap pinned at 65200+500). 12 new TEST_CASEs (263 cases /
|    43,479 assertions); 7 mutations killed, no survivors. INCIDENT (the
|    looks-like-success family's fourth): an M5 edit silently deleted
|    three definitions - LNK2019 surfaced it, restored, redone with
|    unique anchoring. OPS: the LF renormalization commit (41cd451)
|    preceded this landing - the cherry-pick hit line-ending conflicts
|    on the touched files, resolved by taking theirs (the new
|    .gitattributes stores the blobs LF); l10's exit-crash recurred
|    post-cherry-pick and cleared on the re-run (the known artifact).
|    17/17 (284.35 s), GATE byte-identical 884,851 B. Coverage-only.
|  - [x] **RE5 SUPERSEDED (landed at 8aa7cd3 - the l6/RE5 entry below carries the measured result)**: the
|    RD-lite wiring rung - the D2 ranking composes the landed 1:1
|    surfaces (the l9 varianceCore for the distortion - the JUDGE
|    CORRECTED the brief's psyDistortion claim: the fast-path distortion
|    is the variance kernel, product_coding_loop.c:1008-:1016, psyDistortion
|    only enters with ac_bias != 0; the RE3 intraFastCost for the rate;
|    the RE2 RDCOST macro; the RE1 rate context initialized per frame
|    from the l7 bucket cdfs). Chroma UV stays SAD-only this rung
|    (named). The generator gains the md_rate_estimation cost
|    primitives as verbatim extracts + the decision rewire; the nine
|    .obu artifacts + the gate regenerate IN THE SLICE; the decoder
|    gate re-runs for all nine.
|  - [x] **A4/RE4 (2026-11-09, PERRY-RE4, cherry-picked b453a78 + the
|    judge errata 9e999ef): ac_bias + the intra candidate-injection
|    family lands** in src/l16_rdo - ac_bias.c 117 nb (the
|    psy-distortion family; BRIEF CORRECTION: the brief's 'ac_bias
|    tables' do not exist; the hbd twin parked) + the injectors 201 nb
|    (the candidate-set CONSTRUCTION over the enumerated intra modes +
|    the angle_delta counter walk - the search's definition; the
|    InjectedCandidate carry uncharged per the AN17 precedent) +
|    is_valid_mv_diff 14 + the classified support carries 144 = 462 nb
|    (judge-verified span-by-span, all reproduce). 39 new TEST_CASEs
|    (114 total, 644,596 assertions); 9 mutations killed (M9 the
|    psyFullDist llrint SURVIVED its first fixture - sharpened with a
|    half-to-even discriminator, the RE2 J3 pattern). THE ERRATA (the
|    writer's finding, judge-adjudicated at 9e999ef):
|    FILTER_INTRA_MODES was 7 in the landed RE1 surface with a
|    MIS-CITATION to definitions.h:1361 (the frame-type enum) - the
|    reference's count is 5 (definitions.h:1295-:1302); AND
|    fimodeToIntradir's 5th entry was DC_PRED where the reference's
|    fimode_to_intramode (definitions.h:1304) has PAETH_PRED (=12,
|    definitions.h:1180) - a latent semantic bug (an FI PAETH candidate
|    folded to DC); the test oracle mirrored both errors. Fixed: the
|    constant, the array content, the oracle, the sentinel pins; l16
|    113/113 green, the assertion count unchanged (value-preserving
|    sentinel routing); latent-safe (the FI costs are not wired).
|    PARKED named: the palette injection :3404-:3476 (68), the
|    sframe/me candidates :3478-:3560 (79, inter), the psy hbd twin
|    (33), the decision loops (the wiring rung). 17/17 (277.95 s judge
|    post-merge re-measure), GATE byte-identical 884,851 B.
|    CONFORMANCE-FREE.
|  - [x] **RE5 SUPERSEDED (landed at 8aa7cd3 - the l6/RE5 entry below carries the measured result)**: the
|    RD-lite wiring rung - the D2 ranking composes the landed 1:1
|    surfaces (the l9 varianceCore for the distortion - the JUDGE
|    CORRECTED the brief's psyDistortion claim: the fast-path distortion
|    is the variance kernel, product_coding_loop.c:1008-:1016, psyDistortion
|    only enters with ac_bias != 0; the RE3 intraFastCost for the rate;
|    the RE2 RDCOST macro; the RE1 rate context initialized per frame
|    from the l7 bucket cdfs). Chroma UV stays SAD-only this rung
|    (named). The generator gains the md_rate_estimation cost
|    primitives as verbatim extracts + the decision rewire; the nine
|    .obu artifacts + the gate regenerate IN THE SLICE; the decoder
|    gate re-runs for all nine.
|  - [x] **WAVE-13 CLOSE (judge, post-merge re-measure on master)**:
|    full rebuild + ctest 17/17 (277.95 s), GATE byte-identical
|    884,851 B diff 0, coverage 23.1% (36,480/157,718): A4 8% (2,419).
|    The A4 campaign's machinery rungs are complete (RE1-RE4 = 2,759
|    nb); the wiring rung (the golden event) opens next.
|  - [x] **l6/RE5 (2026-11-10, the gated golden event, commit 8aa7cd3
|    cherry-picked 2afeb70): the RD-lite D2 wiring rung LANDS** - the
|    first emission change since the RT-series and the first slice where
|    the paired metric moves TOGETHER. The wiring: rdliteLambda (the
|    policy lambda q==0?0:q), initRdliteFrameCtx (the l7 EcFrameContext
|    -> l16 MdRateEstimationContext bridge), the kf-y ctx bridge, and
|    rdliteDecide (variance<<4 distortion + the landed intraFastCost +
|    the RDCOST macro, strict < tie-break) wired into
|    decideBlockMode4x4..64x64 + the generator's svtd_rdlite_decide
|    twin; chroma UV stays SAD-only (the ratified rung boundary); the
|    bench decision calls take the new signature. THE LATENT FI
|    EMISSION BUGS THE NEW MODE MAP EXPOSED (the campaign's predicted
|    find): (1) d4 - the FI symbol emitted through a per-site local cdf
|    re-initialized from default while the decoder reads from the
|    ADAPTING frame_context->filter_intra_cdfs[bsize] (entropy_coding.c
|    :5052) - the second FI symbol diverged; all six l6 sites + the
|    fs5g32/fs5g4 drives now write through the adapting cdf; (2) d32 -
|    svtd_bsf3_tile_data_v2 had NO FI write at all (latent under the
|    SAD map {10,5,3,7}: no DC_PRED block; RD-lite made blocks 2-3
|    DC_PRED, gate ecfrm_modes 10 7 0 0); the mirror now writes FI for
|    DC_PRED blocks. THE ARTIFACT MATRIX (old -> new, ALL decode
|    content-1:1, judge-measured on master): d4 30->31, d8 30->30
|    (content changed), d16 44->43, d32 47->49 (was ffmpeg exit 69
|    pre-fix), d64 441->440, color4 183->199, color8 137->147, color16
|    133->136, color32 165->165. GATE 884,851 -> 884,651 B (-207/96
|    lines), byte-identical, judge-measured on master. The conformance
|    count RE-VERIFIED 9 artifacts x decoders - it moves WITH the
|    campaign as designed. Suite 17/17 (270.27 s judge post-merge;
|    the worktree's own 271.27 s). NON-REPRODUCTION adjudicated: the
|    "port composes 183" reading was the stale color4 TU size out of a
|    stale .inc - the restored CS5 port-composition leg composes 136 ==
|    gate == file for ALL FOUR sizes; the leg's mutation evidence
|    (fixture divergence -> the leg FAILS) measured in-session and
|    recorded here per the discipline. TRANSPORT SAGA (the register's
|    longest): the writer's session died twice (the runner "no longer
|    present"), the judge's resume revived it twice, a DUPLICATE
|    dispatch (RE5C) collided with the revived original and was stood
|    down, and a concurrent session committed the slice mid-repair -
|    the commit captured the fully-verified state; the ops lesson:
|    check mtimes + git log before assuming death; ONE writer per
|    worktree, verified by PROCESS LISTING, not by transport state.
|  - [x] **WAVE-14 CLOSE / THE GOLDEN EVENT (judge, post-merge
|    re-measure on master)**: full rebuild + ctest 17/17 (270.27 s),
|    GATE byte-identical 884,651 B diff 0, decode gate 5/5 geometries
|    content-1:1 (judge-measured twice: worktree + master), coverage
|    23.3% (36,715/157,718 - RE5 is product+wiring work: the coverage
|    moves at the next 1:1 rung). NEXT: the angle-delta wiring rung
|    (the second gated event), then the tx-type rung.
|  - [x] **l6/RE6 (2026-11-10, the second gated golden event, commit
|    050e8da cherry-picked 81b8349): the angle-delta wiring rung LANDS** -
|    the emission's delta=0 park (pipeline.h:156) RESOLVES: rdliteDecide
|    enumerates angleDelta over {-3..+3} for directional candidates
|    (av1_is_directional_mode V_PRED..D67_PRED; the av1_use_angle_delta
|    bsize >= 8X8 gate - at 4x4 no variants), the angular-pred-level
|    policy = 1 (the full 7-delta set; ours, named), ModeDecision gains
|    the angleDelta field; 11 predictor sites predict at the CHOSEN
|    delta and 7 writeKfLumaMode sites emit it (the l7 gate unchanged:
|    directional at bsize >= 8X8 only); UV delta stays 0 (the chroma
|    rung boundary); the mirror's svtd_rdlite_decide gains the same
|    enumeration (17 call sites) + the CS4 read-back twin checks the
|    chosen delta. NEW gate fixtures: the bsf1q_* set (the Q emission's
|    chosen delta with QUANTIZED-recon feedback: raw 4 vs the lossless
|    bsf1's raw 5) + bsf3v2_deltas (0 1 0 0). ARTIFACT MATRIX (old ->
|    new): d4/d8/d16/d64 byte-identical (no 4x4 deltas; the others'
|    winners unchanged), d32 49->50 (+1), color4 199->209 (+10),
|    color8 147->146 (-1), color16 136->136 (bytes moved). GATE
|    884,651 -> 884,897 B (+246, 427 lines). 6 mutations: 4 killed +
|    M3 and M5 SURVIVED their first forms and were SHARPENED (the
|    distortion-dominance blind spot -> the direct rate-consumption
|    pin; the no-delta-3-fixture blind spot -> the written-symbol
|    off-by-one kill). JUDGE VERIFICATION (all measured on the merged
|    master): suite 17/17 (281.91 s), GATE byte-identical 884,897,
|    d4+d32 decode content-1:1 re-measured, AND the judge probe (the
|    emission delta-symbol arithmetic +1 off) KILLED by the l7
|    gate-byte fixture (:703). 17/17 (299.78 s worktree run). The
|    paired conformance count re-verified 9/9.
|  - [x] **WAVE-15 CLOSE (judge, post-merge re-measure on master)**:
|    full rebuild + ctest 17/17 (281.91 s), GATE byte-identical
|    884,897 B (427 lines) diff 0, decode gate content-1:1 (the
|    spot-verified geometries + the writer's full 9/9), coverage
|    23.3% (36,715/157,718 - the wiring rung moves the conformance
|    count; the coverage moves at the next 1:1 rung). NEXT: the
|    tx-type wiring rung (RE7, the third gated event) - the emission's
|    DCT_DCT-fixed tx-type search.
|  - [x] **l6/RE7 (2026-11-10, the THIRD gated golden event, commit
|    167ca35 cherry-picked a423810): the tx-type rung LANDS** - the
|    emission's DCT_DCT-fixed park RESOLVES: the per-block type is the
|    mode-DERIVED type (lumaIntraTxType -> intra_mode_to_tx_type +
|    the ext-tx-used fold, q0-gated; DCTONLY at 32/64 per the TX2
|    type_ls table; the chroma type stays derived via intraUvTxType);
|    the court-ordered GPU per-pass kernel change (the four-type
|    colAdst/rowAdst selection at 4x4/8x8/16x16 fwd/inv - the old
|    2-way fold made types 1/3 GPU-identical; ADST_ADST == the old
|    else branch, verified; the ptxas capture condition NAMED-OPEN -
|    NVRTC JIT, no offline nvcc in this tree); the fixture-regeneration
|    FIND: the "port 183/209 gap" dissolved (the doctest values read
|    the other way; the .inc files were STALE), the missing
|    tools/golden_gen/emit_ecs4_fixtures.ps1 CREATED (the .inc headers
|    cited a script that never existed), both .inc files regenerated
|    from the gate. ARTIFACT MATRIX: d4 31->33, d8 30->30, d16
|    43->43, d32 50->66, d64 440->440, c4 209->214, c8 146->161, c16
|    136->136, c32 165->165. GATE 884,897 -> 885,347 B (+450).
|    ROUND-STORY RED evidence (8 rounds): the guard-removal edge-upload
|    deletion in the GPU 4x4Q test (found by the stage-dump signature:
|    pred identical, cb diverged - restored); the writer's own TWO
|    probe garbage-slice bugs (named); the SHARED-rctx CDF-adaptation
|    coupling (the test-infra find: a pinned decision test must init
|    its own rctx); the QW1 premise move (the auto winner V -> D113 via
|    the 127/129 no-edge fills) + the forced-vs-auto identity proof;
|    the stale block-0 strided golden slice; the type-1-as-ADST-marker
|    test collision (four tests, fixed to type 3); the 10 call-site
|    tails (l8 Q-calls + bench.cpp). L3 RANGE REGRESSIONS added (the
|    full residual domain -255..255 and the dq-scale +-2400, all four
|    types). JUDGE VERIFICATION (measured twice): 17/17 suite (371.71 s
|    on master), GATE byte-identical 885,347 B, the decode gate 9/9
|    content-1:1 (5 geometries + 4 color). The paired conformance count
|    re-verified WITH the third wiring rung.
|  - [x] **WAVE-16 CLOSE (judge, post-merge re-measure on master)**:
|    full rebuild + ctest 17/17 (371.71 s), GATE byte-identical
|    885,347 B diff 0, decode gate 9/9 (judge-measured), coverage 23.3%
|    (36,715/157,718 - held again: the wiring rungs move the
|    conformance count). THE A4 CAMPAIGN'S THREE GATED RUNGS ARE ALL
|    LANDED (RE5 RD-lite -> RE6 angle-delta -> RE7 tx-type): the
|    emission now DERIVES both the delta and the tx-type per block,
|    exactly the reference's mechanisms. NEXT candidates: the intra
|    partition search (the fourth rung), the A8 driver wiring, or
|    A4's remaining walls.
|  - [x] **RE8A (2026-11-11, judge takeover, commit fc378fd -> master
|    043f1ec)**: the A8 deblocking DRIVER machinery lands in
|    src/l10_filters/deblock_driver.{h,cpp} (struct-free, the walls
|    threaded; CONFORMANCE-FREE - no emission change, no golden churn;
|    RE8B wires). Measured span-by-span: deblocking_common.c
|    get_filter_level_delta_lf :46-:81 (35 nb) +
|    loop_filter_frame_init :86-:149 (56); deblocking_filter.c
|    scaled_buffer_offset :101-:108 (8), setup_pred_plane :110-:129
|    (19), setup_dst_planes :131-:193 (63), get_transform_size
|    :196-:211 (14), set_lpf_parameters :213-:334 (111),
|    filter_block_plane_vert :340-:466 (123), filter_block_plane_horz
|    :467-:603 (131), loop_filter_sb :604-:683 (72), loop_filter_frame
|    :684-:710 (23), pick_filter_level_by_q :1016-:1109 (83) = 738 nb
|    (647 + 91). 245 cases / 33,302 assertions; the enumeration tests
|    caught a REAL kSsSizeLookup transcription bug (rows 19-21 [1][1]
|    were 14/15/16, the reference says 17/18/19) and pinned the chroma
|    odd-mi read ((row+1)*stride+9), the skip-forces-depth-0 rule, the
|    tier-4 flat-mask arithmetic, the SB-local dst.buf contract and the
|    frame-header plane gates (hdr.filterLevel[], not the lfi tables).
|    PARKED named: the search walls search_filter_level :828-:953,
|    me_based_dlf_skip :954-:1010, svt_av1_pick_filter_level
|    :1110-:1286 and the SD copy/SSE trio :711-:822; highbd branches
|    assert-parked; plane_type not carried. INCIDENTS: the S12
|    full-file rewrite silently dropped filterBlockPlaneHorz's
|    definition (LNK2019 surfaced it; restored from the verified S11
|    body - the looks-like-success family's fifth sighting); the writer
|    wedged after the S14 GREEN and before committing, so the JUDGE
|    committed the rung from its verified worktree (the SYM1
|    precedent; the RED lines are quoted in the commit message).
|    Coverage 23.3% -> 23.7% (+738; A8 30% -> 37%, 3,929/10,600).
|    NEXT: RE8B, the wiring rung - the loop_filter_level frame-header
|    bits off the literal 0, the post-recon filter pass in the encode
|    walk, the generator mirror, the gated golden regen, the per-filter
|    decoder gate.
|  - [x] **A3M (2026-11-13, the pure motion-search surface, branch cov_a3m)**:
|    the struct-free motion-search helpers land in
|    src/l5_motion/motion_search.{h,cpp}: 1,361 nb measured across 44
|    spans (the av1me.c cost/range/site family, the mcomp.c cost/subpel
|    family with the mv_cost/get_mv_joint twins duplicated from l16 -
|    l5 cannot link l16, the motion_estimation.c ext-SAD aggregation
|    family and the MeCtx/PcsCtx-carried driver helpers: check_00_center,
|    get_zz_sad, check_prehme_early_exit, me_prune_ref, get_worst_quadrant,
|    get_hme_l0_search_area, hme_prune_ref_and_adjust_sr, the three
|    construct_me_candidate_array forms, me_static_b64_bypass,
|    init_me_hme_data, compute_distortion); 41 new TEST_CASEs with the
|    three searches against test-side transcription oracles and the SAD
|    family against scalar adversarial oracles; M1-M12 mutations recorded
|    (M5 the all_in strict-> probe = an equivalence finding; M7 forced
|    the left-edge-correction fixture via a padded RefPic); parks named
|    (init_fn_ptr, search_step_table, the OBMC/subpel-tree drivers, the
|    open-loop/prehme/HME/integer-search DRIVERS, the intrabc hash
|    search); l5_motion 9,360 assertions green, GATE 885,347 B diff 0,
|    coverage 30.3% -> 31.1% (+1,361; A3 17% -> 25%).
|  - [x] **TXH1 (2026-11-13, the highbd transform twin, commit 4611318)**:
|    src/l3_transforms/transform_hbd.{h,cpp} - the bd-parameterized inv
|    core (uint16 r/w split, the bd stage-range ladder, clip/check/wrap
|    helpers), the 16-type facades, the lossless iwht pair, the
|    recon/dispatch chain and the fwd chain; 482 nb newly charged (the
|    TX1 surface excluded), 52 hbd TEST_CASEs / 101 CHECK sites; the
|    rebase exposed three test-fixture defects (all test-side, the port
|    agreed with the reference); mutation optRangeRow 18 -> 16 at bd 10
|    killed by 5 named fixtures; parks named (wht_fwd N2/N4, the
|    CONVERT_TO_SHORTPTR tagging, the FS5d 64x64 facade contract);
|    coverage A1 41% -> 43% (+482).
|  - [x] **A3W (2026-11-13, warped motion + RANSAC, commit bebc566)**:
|    src/l17_inter/warped_motion.{h,cpp} + ransac.{h,cpp} + the
|    warped_filter_table.inc - 1,019 nb (warped_motion.c 502 + ransac.c
|    and carries 517); 48 new TEST_CASEs / 133,289 assertions; 10
|    mutations killed (3 unobservable-by-construction findings recorded);
|    parks named (the hbd warp twins, the dead USE_LIMITED_PREC_MULT
|    branch, multiply_mat); coverage A3 17% -> 23% (+1,019).
|  - [x] **A5E (2026-11-13, the inter symbol + context surface, commit
|    ee95aa5)**: src/l7_entropy/inter_symbols.{h,cpp} + the 19 inter CDF
|    default extracts - 818 nb of entropy_coding.c (the comp-index/group,
|    skip-mode, intra-inter, motion-mode, inter-mode/drl, mv-component/
|    encode_mv, switchable-interp, ref-mode/comp-ref/uni-ref/bwdref/
|    single-ref context family and write_ref_frames); 24 TEST_CASEs /
|    79,875 assertions in the target; 11 mutations killed (M11 survived
|    its first grids and was sharpened with the REF_FRAMES=8 out-of-range
|    ref - the range rule); parks named (the frame-header/tile writers);
|    coverage A5 61% -> 71% (+818).
|  - [x] **EMC2 (2026-11-13, the remaining mode-config conveyor, 12
|    commits ae5797c..abe904f)**: src/l16_rdo/mode_config.{h,cpp} grew
|    the enc_mode_config.c surface :4396 to the file end - 4,174 nb
|    (the NIC/NSQ/intra/pd0/pd1/tx/cfl/rate-est/mds0/depth-refinement
|    setters, the max-block-size and enc-dec derivation families, the
|    disallow/nsq-geom getters and the light-pd1/default/rtc/allintra
|    drivers); 48 new TEST_CASEs, 6,670,340 assertions; 12 mutations
|    killed (two survived their first fixture and were sharpened); the
|    pic-level config coordinators parked named (~1,270 nb); coverage
|    A4 23% -> 36% (+4,174).
|  - [x] **A6C (2026-11-13, the coding-loop pure helpers, commit
|    431c7a6)**: src/l6_pipeline/coding_loop_helpers.{h,cpp} - 2,420 nb
|    of product_coding_loop.c/coding_loop.c/md_process.c (the
|    neighbour-array update/copy/reset family, set_nics/set_md_stage_
|    counts/the stage sorts, the NSQ/subsize/uv-txsize surfaces, the
|    MV/ME helpers, the lambda chain + av1_lambda_assign_md, setup_mds/
|    setup_pc_tree, update_coeff_cdf and hadamard_path); 40 TEST_CASEs /
|    7,832 assertions; mutation M1 captured (copyNeighArrPu topleft
|    offset, CHECK(170 == 104)); the context-generation wall parked
|    named; coverage A6 15% -> 33% (+2,420).
|  - [x] **A8R (2026-11-13, the restoration_pick pure math, commit
|    41536a6)**: src/l10_filters/restoration_pick.{h,cpp} - 831 nb (the
|    proj-error/subspace family, the sgr search encode/apply/search/
|    count, the wiener normal equations/linsolve/decompose/score/
|    finalize/count and both hbd twins; the RestSearchCtxt/rsc drivers
|    parked named); 23 TEST_CASEs / 38,264 assertions; 12 mutations run
|    (11 killed, 1 recorded survivor-by-equivalence); coverage A8
|    44% -> 52% (+831).
|  - [x] **A9R (2026-11-13, the remaining rate-control arithmetic, 10
|    commits 3121bc6..9dc5265)**: src/l15_rc/rc_arith.{h,cpp} grew the
|    rc_process.c rd-multiplier/lambda family, the initial_rc_process.c
|    tpl-level pair + set_1pvbr_param and the pass2_strategy.c two-pass
|    stats/correction/GF arithmetic - 470 nb; 186/186 cases / 1,843
|    assertions in the target; 10 mutations captured (2 survive-then-
|    sharpen); the queue/PCS/SCS drivers and the TPL-lambda wall parked
|    named; coverage A9 46% -> 54% (+470).
|  - [x] **THE 37.6% CAMPAIGN CLOSE (2026-11-13)**: the eight slices
|    above (TXH1, A3W, A3M, A5E, EMC2, A6C, A8R, A9R) moved the
|    portable-C coverage 30.3% -> 37.6% (47,719 -> 59,297 of 157,718;
|    +11,578). Two pre-existing test-fixture defects the new heap layout
|    exposed were repaired in the close (the grain block W*H vs
|    H*STRIDE ragged-stride allocation and the restoration-pick hc row
|    pointer stride - both test-side, both ports agreed with the
|    reference). MEASURED AT CLOSE: ctest 18/18 (278.70 s), GATE 427/427
|    lines, 885,347 B, diff 0, nine artifacts untouched (content-1:1),
|    coverage 37.6%. COVERAGE-ONLY: no bitstream or emission change.
|  - [x] **THE 45.8% CAMPAIGN CLOSE (2026-11-14)**: twelve slices moved the
|    portable-C coverage 37.6% -> 45.8% (59,297 -> 72,279 of 157,718;
|    +12,982). The per-slice charges (span-measured; the judge re-measured
|    A4C and audited the A6C reallocation): A1Q +270 (A1 highbd quantizer),
|    A2 +42 (the CFL helpers), A3E +1,380 (A3 the enc_inter_prediction
|    convolve/wedge/OBMC/curvfit surface), A4M +1,087 and A4C +2,125 (A4:
|    mode_decision remainder + product_coding_loop/md_process remainder;
|    A4C is the judge's span re-measure - the writer's 2,999 was its OWN
|    line count), A5H +1,831 (A5 the frame-header/tile-info writers),
|    A6P +1,062 (A6 pd_process/pic_operators/coding_loop helpers),
|    A7P +421 (A7 packetizer/bitstream-unit), A8D +1,583 (A8 CDEF/rest/
|    grain drivers), A9D +1,691 (A9 RC drivers/pass2), A10P +913 (A10
|    the first picture-management slice, 0% -> 9%), A11D +197 (A11 the
|    temporal-filtering central path; the child hit its context window
|    after T5 and the judge took over - the T6 pad worktree edit was
|    discarded, the five T1-T5 slices (6 commits) merged) and A13U +380 (A13
|    mathutils/svt_psnr/svt_time/svt_malloc + the A6P definitions.h and
|    A11D svt_psnr carries).
|    MEASURED AT CLOSE: ctest 19/19 (274.92 s; l18_picmgmt joined), GATE
|    427/427 lines, 885,347 B, diff 0, nine artifacts untouched
|    (content-1:1), coverage 45.8%. The campaign is coverage-only: no
|    bitstream or emission change. Two test-quality notes: the auditor
|    found one CHECK(true) in the new A13U svtAomFree-null test, replaced
|    with a real allocate/align/free assertion (mutation-covered); the
|    A6P child flagged a test_coding_loop_helpers.cpp:1131 flake that did
|    not reproduce in 3 clean l6 runs (and only appeared under its M8
|    mutation), so it is recorded as mutation-induced, not a suite flake.
|    JUDGE CORRECTION carried in the same arc: the A6C 2,420 nb charge
|    was reallocated to the areas that own its files (A4 1,250, A3 470,
|    A13 349, A1 45, A6 306) before this campaign; the total is unchanged.
|    The A11D report's T6 pad_and_decimate edit was NOT committed: it had
|    left the T4 header declaration removed and the header broken, so the
|    judge reverted the three uncommitted files and merged the five
|    verified commits.
|    POST-CLOSE VERIFICATION (2026-11-14, the independent audit): the first
|    full run found the suite intermittently red - three latent l5
|    test-fixture OOBs (the A3M computeDistortion fixture passing b64Index
|    1 with a single B64Geom -> divide-by-zero when the adjacent stack
|    read was zero; the A3M check00Center Case B reading ~642 bytes past
|    its 128x128 ref vector -> SIGSEGV; the pre-existing SW1 OBMC sweep
|    allocating 17,024 B against a 17,273 B max-stride read -> SIGSEGV).
|    All three are test-side (the ports match the reference). Repaired,
|    then the l5 target ran 60/60 and three consecutive full runs passed
|    19/19 (278.30/278.37/278.31 s); the campaign-close 274.92 s run was
|    a lucky pass over the latent fixtures.

- [x] **A9E (2026-11-14, the rate-control driver remainder)**: twenty
|    slices ported the remaining pure / carrier-able rate-control
|    surface into rc_arith.{h,cpp} - 1,493 nb measured (the per-slice
|    totals correct three commit-message figures: S11 76 -> 69, S12
|    67 -> 57, S13 113 -> 109 - re-measured spans). Coverage-only: the
|    printed coverage number does not move until the areas file is
|    re-judged (this campaign did not touch coverage_areas.txt by
|    brief); no conformance movement, the GATE re-verified 885,347 B /
|    427 lines, byte-identical. Slices: S1 pass2 tails (same_pred
|    :226-237 + gf_group_rate_assingment :475-510 +
|    svt_aom_process_rc_stat :847-879, 72); S2 initial_rc LAD tails
|    (get_lad_q_size + push_to_lad_queue, 25; print_lad_queue +
|    irc_send_picture_out parked named); S3 rc_process percentage trio
|    (:65-142, 68 - the A9D rcInitFrameStats park resolves); S4 the TPL
|    r0-boost driver (:611-648, 40) + the six pick-q weight tables; S5
|    vbr_rate_correction + av1_set_target_rate (:649-688, 35); S6 the
|    interval-param restore/store family (:689-778, 83;
|    reset_fpf_position folded); S7 the CBR active-best walk
|    (:807-894 + :1263-1281, 102); S8 rc_pick_q_and_bounds_no_stats_
|    cbr (:1002-1065, 58); S9 the two-pass qdelta + the GF/ARF
|    active-best (:1066-1126, 55); S10 the org adjuster + get_q
|    (:1127-1186, 56); S11 rc_pick_q_and_bounds (:1187-1262, 69); S12
|    svt_av1_rc_calc_qindex_rate_control (:1282-1348, 57); S13
|    crf_assign_max_rate (rc_crf_cqp.c :44-156, 109); S14 the crf
|    qdelta + adjuster (:157-192, 31; the (0 - 2) literal finding
|    pinned); S15 crf_qindex_calc (:193-370, 163; the CONST_SQRT2
|    quirk named dead-by-construction); S16 non_base_boost +
|    cqp_qindex_calc (:371-462, 85; the TUNE_CQP_CHROMA_SSIM #if arm
|    parked); S17 svt_av1_rc_calc_qindex_crf_cqp (:463-581, 107); S18
|    capped_crf_reencode + coded_frames_stat_calc (:582-781, 175; THE
|    recodeLoopUpdateQ park resolves; the max/min_bit_actual_per_gop
|    block is the reference's own #if DEBUG_RC_CAP_LOG, parked); S19
|    the rc_aq.c TPL wall resolves (sb_setup_lambda :453-504 +
|    sb_qp_derivation_tpl_la :511-548, 80; the A9D Wave A 85-nb park
|    note resolves); S20 svt_av1_rc_process_rate_allocation
|    (:779-806, 23; the stat_file_mutex pair parked named). 20
|    mutations (M1-M20) captured failing and reverted (survive-then-
|    sharpen cycles: M7 the strictly-closer tie-break, M9 the 0.08
|    double boundary, M11 the worst-pull formula, M16 the offset cap,
|    M17 the TUNE_IQ ramp). NOT PORTED (named): rc_process.c
|    free_private_data_list + rate_control_context_dctor (the
|    allocation walls), the rate_control_kernel /
|    initial_rate_control_kernel shells. ctest l15_rc 273/273 cases;
|    full suite 19/19 (293.80 s) at the close.
|  - [x] **THE 56.7% CAMPAIGN CLOSE (2026-11-14)**: the 45.8% -> 56.7%
|    movement (+17,151; 72,279 -> 89,430 of 157,718) came from A1R +268
|    (A1 WHT/energy/rect-tx/highbd-quantize tails), A3G +2,790 and
|    A4E/A4D/A10Q +126 (A3 enc_inter_prediction drivers + GM cost/warp),
|    A4D +1,423, A4E +1,450, A4F +765, A10S +32, A9E +72 and A10Q +82
|    (A4 product_coding_loop stage/pruning/recon, candidate injectors,
|    full_loop, pass2 tails), A6Q +2,902 (A6 pd_process RPS/mini-gop/
|    sframe/HME/overlay + pred_structure), A9E +1,000 (A9 RC driver
|    remainder, judge-capped), A10R +1,397, A10S +251 and A10Q +1,504
|    (A10 resource/sys/pic manager, pcs/SCS/encode-context, enc_dec_
|    process/segments/tasks/results), A11E +2,209 and A10S +7 (A11
|    temporal_filtering drivers), A12P +549 and A3G +314 (A12 palette/
|    segmentation remainder + blend_a64_mask.c) and A10S/A10Q +10 (A13).
|    MEASURED AT CLOSE: ctest 19/19 (293.85 s), GATE 427/427 lines,
|    885,347 B, diff 0, nine artifacts untouched (content-1:1), coverage
|    56.7%. COVERAGE-ONLY: no bitstream or emission change.
|    JUDGE NOTES: (1) A4F and A9E both ported the pass2_strategy.c
|    remainder; A4F's 58 nb was reverted (ad0ba0d) and the spans are
|    charged once under A9E. (2) A9E reported 1,493 nb; 72 is A4 pass2
|    and the A9-file portion re-measured over the area's remaining
|    capacity, so the judge charged 1,000 A9 + 72 A4 (A9 prints 99%).
|    (3) The A10Q merge conflicted in the l18 CMakeLists and exposed a
|    duplicate PpcsCarrier (A10R's picmgr.h vs A10Q's picmgmt.h); the
|    picmgr one was renamed PicMgrPpcsCarrier and the combined target is
|    green. (4) Eight CHECK(true) placeholders in the new l18 tests were
|    replaced with real completion counters / no-op assertions and the
|    l18 target re-run green. (5) A3F/A6R/A8E/A11F/A13V were canceled
|    after the 55% target was reached; their committed branches remain
|  - [x] **THE 60.1% CAMPAIGN CLOSE (2026-11-14)**: the five branches the
|    56.7% close had left unmerged were audited and merged, moving the
|    coverage 56.7% -> 60.1% (89,430 -> 94,730; +5,300): A3F +1,425 in A3
|    (the motion_estimation.c open-loop/HME/prehme/integer-search
|    drivers), A6R +1,064 in A6 (the coding_loop.c drivers + block_
|    structures; the pred_structure.c 716 nb and svt_aom_move_blk_data
|    42 nb duplicate A6Q/A4D and are NOT charged), A8E +1,331 in A8 (the
|    restoration stripe machinery + the restoration_pick search drivers),
|    A11F +1,290 in A11 (the noise_model grain surface, the resize
|    superres decision and the firstpass stats; 664 nb is the half-cos
|    window TABLE, labeled per the q_matrices rule) and A13V +190 in A13
|    (definitions/utility/av1_common/object/svt_log/kernel_dispatch
|    helpers).
|    MEASURED AT CLOSE: ctest 19/19 (300.35 s), GATE 427/427 lines,
|    885,347 B, diff 0, nine artifacts untouched (content-1:1), coverage
|    60.1%. COVERAGE-ONLY: no bitstream or emission change.
|    JUDGE NOTES: (1) the A6R overlap audit struck the pred_structure.c
|    and move_blk_data spans (already charged under A6Q/A4D); the A6R
|    charge is the coding_loop.c + block_structures surface only. (2) The
|    A11F R2a/R2b spans are transforms.c kernels duplicated into l11 for
|    link reasons; they are A1 surface already covered and are NOT
|    charged. (3) The A11F 664 nb half-cos window table is charged but
|    labeled as table transcription, not algorithm progress. (4) The
|    A11F merge conflicted in the l9 CMakeLists (A11E temporal_driver vs
|    A11F window_tables); both sources/tests and both compile definitions
|    were kept. (5) The A6R merge conflicted in the l6 CMakeLists (A6Q
|    pd_driver/pd_pred_struct vs A6R coding_loop_driver); both were kept
|    and the combined target is green. (6) The new test files were
|    scanned for CHECK(true)/tautologies: none found.
|  - [x] **THE 2026-11-15 EXTERNAL-REVIEW REMEDIATION**: the review
|    (`docs/external_review_2026-11-15.md`) found the 23.7% -> 60.1%
|    campaign was coverage-only and largely self-checked. The response
|    (`docs/remediation_2026-11-15.md`) landed:
|    (1) the five non-harness CHECK(true) sites replaced with real
|    assertions; (2) the A9 rationale corrected to HOST-ONLY (no RC driver
|    in the emission) and a WIRED field added to every area; (3)
|    coverage.ps1 now prints WIRED SHARE and INDEPENDENCE with every run;
|    (4) tools/test_map.txt + tools/independence.ps1 as the auditable
|    manifest; (5) independent compiled-SVT goldens for the RC arithmetic
|    (G1: 19 functions, 1,365 cases) and rate estimation + mode config
|    (G2: 33 extracts, 5,111 cases); (6) a mutation audit of l15-l18
|    (M1: 42 mutations, 2 survivors fixed; M2: 11 mutations, 11 killed).
|    MEASURED AFTER: coverage 60.1% (94,730/157,718), WIRED SHARE 37.0%
|    (35,041/94,730), INDEPENDENCE 13/108 test files (12 golden + 1
|    committed), mutation 108/108 audited, estimated line-share
|    independence 12.8% (12,114/94,730). ctest 19/19 (315.18 s), GATE
|    427/427 diff 0. The coverage number is not to be quoted without the
|    two second numbers. REMAINING (named): 59 self-authored; the
|    line-share is a citation-heuristic estimate; the host-only areas are
|    not wired; one ASan restoration-test fixture OOB is open (the cdef
|    and grain fixture OOBs found in the same pass were fixed).
|  - [ ] **PRE-70% GATE (2026-11-15) - the 70% milestone is BLOCKED on the
|    remaining test-quality fixes.** `docs/pre_70_gate_2026-11-15.md` is the
|    evidence: A3 (17,738 lines), A6 (13,928), A8 (10,600), A10 (9,662),
|    A11 (12,028), A12 (1,612) and A13 (5,357) are at ZERO independent
|    lines; a 70% campaign would add ~15,673 covered lines in the same
|    self-authored style and lower the independent share. The gate:
|    (1) fix the open ASan restoration-test fixture OOB (l10 ASan clean);
|    (2) add independent compiled-SVT goldens for A3/A6/A8/A11 (each
|    non-zero in line_independence.ps1); (3) make the line-share a
|    per-slice register, not a per-test-file heuristic; (4) re-measure the
|    gate state. Do not start the 70% campaign until these land.
|    STATUS 2026-11-15: (1) DONE (cd9e52b, l10 ASan clean); (2) A3/A8/A11
|    DONE (G4/G6b/G7 + G-A6min: A6 now has 152 independent lines from the
|    block_structures.c/.h golden; the coding_loop.c widening is optional);
|    (3) the 5th test_map field is the per-test golden-file register, the
|    per-slice span register is still open; (4) line-share independence is
|    now 52.5% (49,731/94,730), independence 19/114 test files.
|  - [x] **THE W20/A13 WAVE CLOSE (2026-12-08): A13 reaches 82%, coverage
|    60.1% -> 61.6% (94,730 -> 97,150; +2,420).** The W20 wave closes the
|    A13 utility + platform + core-headers surface at 4,386 of 5,357 nb
|    (fraction 0.36700 -> 0.81874). All eight W20 slices landed in master
|    (S1 34f143a, S2 c859c56, S3 30f44af, S5 0ea8eba, S6 bf4675b, S7
|    dc75363, S8 6c9e9ad, S9 f8bd47a). Covered now includes KD1's
|    kernel_dispatch init/register/struct surface (kernel_dispatch.c :19-31,
|    kernel_dispatch.h :34-64, ported in src/l14_utility/kerneldispatch),
|    the platform.h svtAom* inlines + ebDeleteUnchecked +
|    computeOverallElapsedTimeMs, and the prior A13U/A13V landings.
|    MEASURED AT CLOSE: coverage 61.6% (97,150/157,718), WIRED SHARE 38.6%
|    (37,461/97,150), A13 82% (4,386/5,357). COVERAGE-ONLY: no bitstream or
|    emission change; the nine artifacts untouched.
|    JUDGE NOTES: (1) the wave-close ledger initially classified
|    kernel_dispatch.c/.h as whole-file parked (0 covered), which
|    contradicted the KD1 port already in the tree; the lead caught it
|    before writing, w20-a13 re-issued the corrected rows (kernel_dispatch.c
|    28 covered / 34 parked, kernel_dispatch.h 59 covered / 46 parked), and
|    the fraction moved 0.8025 -> 0.81874. (2) svt_nvtx.h verified as the
|    one genuine whole-file park (zero NVTX refs in src/, nvToolsExt not
|    vendored, config default OFF). (3) Borderline noted for honesty:
|    svt_time.h:23 declares the parked svt_av1_get_time but stays counted
|    covered (1 nb, inside the borderline resolution band). (4) Denominator
|    unchanged: the 24-file glob is 5,357 nb; the four *_rtcd.* files
|    (7,906 nb) stay excluded per coverage.ps1.
|  - [x] **THE W23/A8 WAVE CLOSE (2026-12-08): A8 reaches 89%, coverage
|    61.6% -> 62.2% (97,150 -> 98,091; +941).** The W23 wave closes the
|    seven-file post-filter kernel surface at 9,385 of 10,600 nb
|    (fraction 0.79660 -> 0.88538). All six W23 slices landed in master
|    (234bdfa super_res, 99e66c1 corner pair, 510fdf9 cdef_process,
|    f2465fb dlf_process, 8e8a3e7 restoration walker, 5c83cd5
|    rest_process). +941 nb newly covered: super_res.c 266,
|    corner_match.c 203, corner_detect.c 13, cdef_process.c 160,
|    dlf_process.c 115, restoration.c 102, rest_process.c 82. Prior-wave
|    spans threaded as callbacks are NOT re-charged. MEASURED AT CLOSE:
|    coverage 62.2% (98,091/157,718), A8 89% (9,385/10,600). COVERAGE-
|    ONLY: no bitstream or emission change; the nine artifacts untouched.
|    JUDGE NOTES: (1) the rest_process.c ledger was verified - w23-a8
|    reported 82 nb; the judge independent recount of the two function
|    bodies (:55-:66 + :71-:135) gave 69, and the :68-:70 Rest Context
|    Constructor section header (3 nb) is counted covered per the
|    comments-on-covered-code boilerplate decision (69 + 3 + 10 = 82).
|    (2) the other six files matched the independent recount exactly.
|    (3) A8 is NOT 100 percent after W23. Named parks (structural,
|    by-design per the restKernelIter precedent): the FIFO/threading
|    walls in the cdef/dlf/rest/restoration kernels,
|    svt_aom_compute_cross_byte_mask (SIMD-only), the caller-owned
|    trailing dst free. The one genuine algorithmic gap left in CDEF is
|    svt_sb_compute_cdef_list (enc_cdef.c:153-:184, mi_grid-coupled,
|    parked per l10_filters/cdef.h:268). ~1,200 nb remain in the named parks + the
|    prior-wave-open files (deblocking_filter.c, grainSynthesis.c,
|    cdef.c, restoration_pick.c, enc_cdef.c). (4) Denominator unchanged:
|    the 27-file glob is 10,600 nb; the four *_rtcd.* files (7,906 nb)
|    stay excluded per coverage.ps1.
|  - [x] **W19 tail wave close (2026-12-08): the A9 K-chain charges +56 nb of uncharged RC-context coverage (A9 0.98908 -> 0.99849); A2/A5/A7/A12 adjudicated walled/parked, fractions unchanged; total 98,091 -> 98,147 (62.2%)**.
|    The W19 wave adjudicated the five planned tails (A9, A12, A2, A7, A5). The w19-triage ledger concluded
|    the A2/A5/A7/A12 gaps are dominated by walls/named-parks/named-supersessions with ~0 cleanly-portable
|    remainder; that holds and those four stay at their recorded fractions (A2 0.9195, A5 0.9239, A7 0.6929,
|    A12 0.87655). The triage's A9 call was WRONG and the judge overruled it on direct git evidence.
|    (1) THE K-CHAIN CHARGE. The W19/A9 K-series (K1 45145ba, K2 38fb05f, K2b bb80ece, K3a 1e43eef, K1b
|    0f779c5) ported the rate-control context surface that had NO src/ landing at fe1a7ee - the commit that
|    froze A9 at 0.98908. git grep for freePrivateDataList / rateControlContextCtor / RateControlContext /
|    getProducerFifo / initialRc / rateControlContextDctor at fe1a7ee returns nothing; git merge-base
|    --is-ancestor fe1a7ee 45145ba succeeds (K1 postdates the freeze); git log -S "0.98908" returns fe1a7ee
|    alone, so no close ever re-charged A9. The Tier-1 commit (0f779c5) explicitly deferred its charge to
|    this wave close. +56 nb charged: free_private_data_list (rc_process.c:143-154, 12 nb, K1+K1b),
|    RateControlContext struct/dctor/ctor (rc_process.c:156-183, 24 nb, K2+K2b), initial-RC ctor
|    (initial_rc_process.c:73-96, 20 nb, K3a). A9 5,886 -> 5,942 / 5,951 = 0.99849.
|    (2) NOT CHARGED HERE: the fifo getter trio (sys_resource_manager.c, the K2 callee-closure) charges A10;
|    the initial-RC dctor free body (initial_rc_process.c:60-68) is pending K3b.
|    (3) THE DISCREPANCY. The triage called the free_private_data_list span "already counted" - a misinference:
|    coverage.ps1 reads the recorded fraction and cannot see src/ live, and the fraction predates the K-chain;
|    the judge's git measurement supersedes it.
|    (4) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean (89,681 B), TOTAL 98,147 / 157,718 =
|    62.2%, WIRED SHARE 38.2% (37,461 / 98,147).
|    (5) DEFERRED SCOPE RULINGS: the A2 build_intra_predictors_high hbd twin (~208 nb) + the A5 Tier-2
|    emission-dead cluster (~450 nb) need scope rulings before porting. Denominator unchanged (157,718; the
|    Phase-2 ruler change is post-W28).
|  - [x] **W22/A11 wave close (2026-12-08): the 21-slice content-analysis wave charges +754 nb (A11 0.72747 -> 0.79016, covered 8,750 -> 9,504); total 98,147 -> 98,901 (62.7%)**.
|    The W22/A11 wave ported the content-analysis + temporal-filtering surface across 21 slices, all landed on
|    master 2026-12-08 after the branch point d79cbb1. None was in the 8,750 baseline (A11F campaign close
|    2026-11-14): the A11 rationale ended at A11F and SR4b's own landing message recorded A11 = 8,750 at
|    16:39, so the whole wave sat uncharged until this close. All 21 hashes ancestry-verified as ancestors of
|    master HEAD before charging.
|    (1) PHASE 1 (586 nb, 12 slices): PA1+PA2 the pic_analysis_results ctor pair + down_sample_chroma (43 nb),
|    NM1a-d the AomDenoiseAndModel ctor/dctor + ResolutionRange ladder + realloc + unpack_2d_pic +
|    denoise_and_model_run + pack2dPic seam (148 nb), PA3a apply_film_grain_table (11 nb), PA3b
|    apply_denoise_2d + denoise_estimate_film_grain (34 nb), RS3a the highbd pack/unpack twins of
|    svt_aom_resize_frame (74 nb, resolving AN21's named pack/unpack_highbd park), RS3b-1..4 the resizeFrame
|    driver (276 nb).
|    (2) PHASE 2 (168 nb, 9 slices): SR4a-1/2/3 the resize dimension predicates (8 nb; SR4a-3 = 0 by its
|    recorded zero-coverage statement - its calculateScaledSizeHelper span charges A8/W23), SR4b
|    calculate_next_resize_scale (48 nb), SR6a the two width-match predicates + the superres.h comment repair
|    (27 nb), ME1 create_me_context_and_picture_control (47 nb, carry-on-demand shallow carrier), NM2 the
|    ditherAndQuantizeHighbd instantiation (1 nb), NM3 extractArRowHighbd + the addBlockObservations highbd
|    ternary (26 nb), NM4 the wiener highbd dither branch (11 nb incremental).
|    (3) JUDGE NOTES - TWO BORDERLINE RECONCILIATIONS. ME1 was recorded at landing as +55 nb, but the span
|    temporal_filtering.c:205-259 measures 55 total / 47 non-blank; the metric counts non-blank lines, so the
|    recorded charge was total-line-based and the metric-consistent charge is 47. NM4's span noise_model.c:2109-
|    2131 is 23 nb, split highbd arm :2109-2119 (11 nb) / lowbd arm :2120-2131 (12 nb); the lowbd call was
|    already landed + charged at A11F (the wienerDenoise2d driver), so NM4's increment is the highbd arm only
|    = 11 nb (no double-charge). Together they take W22 from the manifest's 774 to 754.
|    (4) THE LEDGER CLOSES. Baseline 8,750/12,028 (gap 3,278 arithmetic). W22 landed 754 -> covered 9,504,
|    remaining named-park gap 2,524. A11 0.72747 -> 0.79016; round(12028 * 0.79016) = 9,504 exactly.
|    (5) THE REMAINING A11 SURFACE IS ALL NAMED-PARK: the resize SR4c/SR4d/SR5a/SR5b-d/SR6b wiring; the
|    temporal ME step + init_temporal_filtering alloc + savedPic ctor walls + the DEBUG_SCALING dead block;
|    the pic_analysis ctx ctor-dtor + PA4 kernel; the fft pair (HOLD, 278 nb); the GET_BLOCK_MEAN/GET_NOISE_VAR
|    highbd instantiation remainders; small residuals. No GO issued for any.
|    (6) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean (91,116 B, 0 non-ASCII bytes, no
|    pipes), TOTAL 98,901 / 157,718 = 62.7%; WIRED SHARE 37.9% (37,461 / 98,901 - numerator unchanged, A11 is
|    WIRED=0). Denominator unchanged (157,718; the four *_rtcd.* files stay excluded; the Phase-2 ruler change
|    to 149,812 is post-W28). This is a docs/coverage-only commit; no src/ is touched, so the suite state is
|    unchanged from the NM4 verification (ctest 19/19 @ 298.58 s, GATE diff 0).
|  - [x] **W21/A1 wave close (2026-12-08): the 17-slice transform wave lands 3,895 nb and closes transforms.c; the ledger reconciles against the q_matrices.h ceiling (A1 0.44990 -> 0.46038, covered 12,151 -> 12,434); total 98,901 -> 99,184 (62.7% -> 62.9%)**.
|    The W21/A1 wave ported the transforms.c remainder across 17 slices (S1-S17), all landed on master
|    (b57d545..30b790c, every hash ancestry-verified as an ancestor of HEAD before charging). None was in
|    the recorded 12,151 baseline: the A1 rationale ended at A1R (2026-11-14) and the fraction had not
|    moved since - W19/W20/W22/W23 charged A9/A13/A11/A8. Suite green at the S17 commit and master
|    re-verified post-integration: build exit 0, ctest 19/19 @ 319.96 s, GATE 885,347 B diff 0 clean.
|    (1) THE LANDINGS (3,895 nb). S1 84, S2 197, S3 296, S4 282, S5 666 (atomic oversized), S6 121,
|    S7 133, S8 163, S9 254, S10 244, S11 587 (atomic oversized), S12 108, S13 133, S14 292, S15 159,
|    S16 158, S17 18 - sum 3,895, arithmetic-checked. S2-S13 + S16 closed transforms.c (the N2/N4 1D+2D
|    family, the est drivers, the hbd fwd chains, the wht park resolved); S17 landed compute_cul_level
|    (full_loop.c:1356-1373) and named-parked the five carrier-wall drivers.
|    (2) THE PARKS (1,150 nb, all full_loop.c, all named in the S17 commit message). The chroma driver
|    svt_aom_full_loop_chroma_light_pd1 :1825-2543 (675, prior park) + five carrier-wall drivers:
|    svt_av1_quantize_fp_facade :462-534 (71), svt_aom_quantize_inv_quantize_light :1253-1355 (92),
|    svt_aom_quantize_inv_quantize :1519-1754 (221), svt_aom_inv_transform_recon_wrapper :1755-1824 (68),
|    svt_aom_do_md_recon :2544-2567 (23). No pcs/ctx/MacroblockPlane/TranLow carriers were built (the
|    standing W21 scope ruling); all five grep-confirmed absent from l3.
|    (3) JUDGE NOTES - THE LEDGER RECONCILES AGAINST THE q_matrices.h CEILING. q_matrices.h (13,424 nb,
|    half the area) stays 0% until W28, so A1's hard ceiling is 13,584/27,008 = 50.3%, and net of the
|    1,150 named parks the other-8 ceiling is 12,434/27,008 = 46.0%. The recorded prior 12,151 + W21's
|    3,895 = 16,046 exceeds that ceiling, so the prior fraction could not have been counting the
|    non-q_matrices surface at the implied 89.45% - the W21 spans were new (the N2/N4 family TX1 had
|    NAMED-PARKED, not landed). The tools/gap_decomposition.txt per-file numbers are static
|    lines-x-0.5501 estimates (uniform across every file, established this session); the lead's 2,920 nb
|    "W21 remainder" brief derived from them was struck by the writer's audit, which is the only valid
|    per-file evidence: inv_transforms.c, coefficients.c/.h, inv_transforms.h, transforms.h and
|    full_loop.h were already fully landed (mostly by TX1/TX2/TXH1/A1Q/A1R), transforms.c closed by
|    S1-S16, q_matrices.h untouched. The audit-reconciled covered = 27,008 - 13,424 - 1,150 = 12,434;
|    A1 0.44990 -> 0.46038; round(27008 * 0.46038) = 12,434 exactly. The prior figure is corrected
|    here, not stacked on. LESSON: never derive per-file gaps from gap_decomposition.txt.
|    (4) S17 FRESH-CHARGE RULED. compute_cul_level (full_loop.c:1356-1373) is a distinct landing in an
|    A1 file; the l7 cul_level pack (entropy.h:818) + setDcSign (entropy.cpp:2502) are separate A5
|    landings - no overlap, no double-charge. Its 18 nb sits inside the 3,895.
|    (5) THE REMAINING A1 SURFACE. q_matrices.h (13,424, W28) + the 1,150 named parks. No GO issued for
|    any park. A1 reaches ~96% (25,858/27,008) when W28 lands q_matrices.h, less any W28-side parks.
|    (6) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean (92,008 B, 0 non-ASCII bytes,
|    6 fields on the A1 row, no pipes in prose), TOTAL 99,184 / 157,718 = 62.9%; WIRED SHARE 38.1%
|    (37,744 / 99,184 - A1 is WIRED=1, so the numerator moves with the covered lines, +283).
|    Denominator unchanged (157,718; the four *_rtcd.* files stay excluded; the Phase-2 ruler change to
|    149,812 is post-W28). This is a docs/coverage-only commit; no src/ is touched, so the suite state
|    is unchanged from the S17 verification (ctest 19/19 @ 319.96 s, GATE 885,347 B diff 0).
|  - [x] **W24/A3 wave close (2026-12-09): the 15-slice inter/ME wave lands 595 nb and closes the portable core of av1me.c + vector.c; A3 0.65554 -> 0.68908, covered 11,628 -> 12,223; total 99,184 -> 99,779 (62.9% -> 63.3%)**.
|    The W24/A3 wave ported the inter prediction + motion estimation surface across 15 slices (S1-S10 + S8),
|    all landed on branch w24-a3 (787bb56..94d4571). None was in the recorded 11,628 baseline: the A3
|    rationale ended at HM1 (2026-11-05) and the fraction had not moved since. Suite green at the S8 commit
|    and worktree re-verified: build exit 0, ctest 19/19 @ 299.37 s, GATE 885,347 B diff 0 clean.
|    (1) THE LANDINGS (595 nb). S1 resolveMeFnDispatch (66), S2 MiGrid carrier (74), S3 mi-map utilities
|    (43), S4a WmSampleInfo (23), S4b warped_motion (47), S5 OBMC family (79: setup_obmc_center_error 15 +
|    get_obmc_mvpred_var 13 + obmc_refining_search_sad 34 + obmc_full_pixel_search 17), S6 full-pixel trio
|    (138: full_pixel_diamond 61 + intrabc_full_pixel_exhaustive 41 + full_pixel_search 36), S9 hash iterator
|    (15), S10 intrabcHashSearch (42), S8 vector utility (68) - sum 595, arithmetic-checked. S5 closed the
|    OBMC family; S6 closed the full-pixel search trio; S10 closed the intrabc hash search; S8 closed the
|    vector.c utility.
|    (2) THE PARKS (named, not re-ported). mcomp subpel family (10+ fns, upsampled/xd wall); av1me
|    upsampled_obmc_pref_error / upsampled_setup_obmc_center_error / find_best_obmc_sub_pixel_tree_up;
|    motion_estimation perform_gm_detection + svt_aom_motion_estimation_b64 (pcs/MeContext); global_motion
|    correspondence family (already parked HM1); me_context / me_process / me_results ctors (EbPtr/rtcd/
|    thread); hash hbd 2x2 twin (HM1 park); neighbor_arrays static dctor; mi-map pair update_mi_map_enc_dec
|    (29) + update_mi_map (46) = 75 nb walled.
|    (3) JUDGE NOTES - THE LEDGER RECONCILES. A3 total 17,738; the named parks above are the carrier-walled
|    remainder (pcs/ctx/MacroBlockD/upsampled_pred/rtcd/EbPtr/thread walls under the struct-free ruling).
|    The recorded prior 11,628 + W24's 595 = 12,223; round(17738 * 0.68908) = 12,223 exactly. The tools/
|    gap_decomposition.txt per-file numbers are static estimates (established W21); the lead's W24 remainder
|    estimate was struck by the writer's audit, which is the only valid per-file evidence.
|    (4) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean (92,008 B, 0 non-ASCII bytes,
|    6 fields on the A3 row, no pipes in prose), TOTAL 99,779 / 157,718 = 63.3%; WIRED SHARE 38.1%
|    (37,744 / 99,779 - A3 is WIRED=0, so the numerator does not move with the covered lines).
|    Denominator unchanged (157,718; the four *_rtcd.* files stay excluded; the Phase-2 ruler change to
|    149,812 is post-W28). This is a docs/coverage-only commit; no src/ is touched, so the suite state
|    is unchanged from the S8 verification (ctest 19/19 @ 299.37 s, GATE 885,347 B diff 0).

------------------------------------------------------------
0.5 COVERAGE MAP (which roadmap items move the north-star metric)
------------------------------------------------------------

North star #1 in AGENTS.md is a QUALITY bar; the PROGRESS bar is the
portable-C coverage percentage, defined in AGENTS.md ("Completion
metric") and regenerated by `powershell -File tools\coverage.ps1`.
As measured 2026-11-14 (the 60.1% campaign close) it is **60.1%** (94,730
of 157,718 non-blank lines in `Source/Lib/{Codec,C_DEFAULT}`). The table
below is REGENERATED from the live instrument at every refresh - never
hand-typed; the full percentage history and the per-slice movement
record live in `AGENTS.md` ("Completion metric") and the A0 register
above. The per-area denominator
lives in `tools/coverage_areas.txt`; the script measures, that file
judges, and the two must be re-run together after any edit.

This section exists so a reader can tell, per roadmap item, whether
completing it moves the metric. Read it before picking work.

| id | SVT area | non-blank | cov% | covered | this file |
|---|---|---|---|---|---|
| A1 | Transform/TX | 27,008 | 45% | 12,151 | 1.3 |
| A2 | Intra prediction | 3,478 | 92% | 3,198 | 1.1 (CFL deferred) |
| A3 | Inter pred + ME/MC | 17,738 | 66% | 11,628 | 2.2, 2.3, 2.4 |
| A4 | Mode decision + RDO | 31,088 | 63% | 19,503 | 1.6 (the RE-series campaign) |
| A5 | Entropy coding | 8,460 | 92% | 7,816 | 1.3, 1.4, 2.2 |
| A6 | Coding loop + PCS | 13,928 | 53% | 7,449 | 1.3, 1.5 |
| A7 | Bitstream + OBU | 1,436 | 69% | 995 | 1.4, 1.5 |
| A8 | Post-filters | 10,600 | 80% | 8,444 | 3 |
| A9 | Rate control | 5,951 | 99% | 5,886 | 2.5 |
| A10 | Pic mgmt + threading | 9,662 | 42% | 4,065 | 2.4 |
| A11 | Analysis + temporal | 12,028 | 73% | 8,750 | A0 (the AN-series, COMPLETE) |
| A12 | Palette + segmentation | 1,612 | 88% | 1,413 | 4 |
| A13 | Utility + headers | 5,357 | 37% | 1,966 | - |
| A14 | C_DEFAULT kernels | 1,466 | **100%** | 1,466 | A0 (the C_DEFAULT sweep, COMPLETE) |
| - | excluded: rtcd dispatch | 7,906 | - | 0 | - |
| | **TOTAL** | **157,718** | | **94,730** | |

**+1.0 point = 1,577 non-blank reference lines.** So a slice is worth
about +1 point per 1,600 lines of ported reference surface.

**Read A5 and A7 together, not separately.** In this 4.2 snapshot
there is no separate obu.c / seq-header file: the whole OBU +
sequence-header + frame-header writer (2,064 physical lines,
entropy_coding.c:2104-3960) sits inside `entropy_coding.c` and is
therefore charged to A5, not A7. A7's small denominator is
structural, not a judgement that header work is unimportant.

**ITEMS THAT DO NOT MOVE THE METRIC.** These are real work and worth
doing, but they are PRODUCT work, not 1:1 port work, and a reader
should not mistake them for coverage: section 1.6 "RD-lite mode
decision" (it IS the A4 target, but the metric only moves when the
1:1 SVT algorithm is ported, not when our SAD-only policy is
extended), 1.6 "adaptive scan (default scan is policy)", 2.4
"keyframe placement + scene-change policy (OURS)", 1.7 (the CLI and
config surface), all of section 5 (GPU throughput architecture - it
makes what exists faster, it ports nothing new), all of section 6
(validation), and all of section 7 (packaging/ops).

**The two gaming vectors, named.** (1) `q_matrices.h` is 13,424 lines
of pure data and would add 8.5 points, but it sits dormant behind
`using_qmatrix = 0` and our `.inc` files pack at 8.87 numbers/line
against the reference's 15.97, so it costs ~2,835 of our lines per
point versus ~1,580 for algorithm code. (2) Any large verbatim data
table behaves the same way. The mitigation is the paired metric: a
slice counts as progress only if it moves the coverage number AND the
decoder-gated conformance count (`docs/decode_conformance.md`).

------------------------------------------------------------
0.6 RECOMMENDED CAMPAIGN (ordered by risk-adjusted metric value)
------------------------------------------------------------

The ordering is not "biggest area first". It is
(points gained) / (risk + effort), where the dominant risk term is
GOLDEN CHURN: any change to the reconstructed pixels invalidates all
nine committed `.obu` artifacts and every decode-gated claim, whereas
a change to analysis code touches no bitstream at all.

| order | target | A-id | points at 100% | why here |
|---|---|---|---|---|
| 1 | **Content analysis (AN-series)** | A11 | +7.6 | **Conformance-free.** Never touches the bitstream, so no golden regeneration and no decoder gate. Self-contained (no dependency on the recon path or l7/l8). Its output - histograms, activity maps, 8x8 variance, the noise model - is the INPUT side of the A4 RDO work that follows, so it is not throwaway. |
| 2 | Real RDO mode decision | A4 | +19.7 | Highest ceiling, hardest, and it invalidates every golden. Must follow analysis, because a rate-cost decision without activity inputs is a worse decision than the SAD policy it replaces. Budget a full golden regeneration as a planned, gated event. |
| 3 | Post-filters (deblock/CDEF/restoration) | A8 | +6.7 | Changes every recon byte: all nine goldens regenerate, plus a per-filter decoder gate. Note the payoff is SMALLER than it looks - the CDEF feature extractor (`third_party/SVT-AV1/third_party/fastfeat`, 6,015 lines) sits outside `Source/Lib` and is outside the metric, so A8 is 10,600 lines, not 16,615. Do after 2, while the conformance instrument is warm. |
| 4 | Inter + ME/MC | A3 | +11.2 | Structurally blocked on A10 (multi-frame, reference pictures) first, and on section 2.1-2.2 (the nonkey frame header and the inter entropy surface). Last. |

A10 itself is +6.1 at 100%, so the inter path (A3 + A10 + section 2.1-2.2) is a
+17-point campaign gated behind multi-frame infrastructure. That is the
largest single block of remaining work in the whole metric.

**Why not `q_matrices.h` early** despite it being the cheapest +8.5:
it is worst effort-per-point in the tree (2,835 of our lines per point
vs ~1,580), it has zero effect on encoder behaviour while
`using_qmatrix = 0`, and it would move the headline number by half a
point-decade without moving the product. If it is done at all, do it
last and label it as table transcription, not encoder progress.

------------------------------------------------------------
0. CURRENT STATE (re-measured 2026-11-14 at the 60.1% campaign close;
   supersedes the 2026-11-07 reading, which predated the RE-series
   close, the AMVP1/MC1/EMC1/MD1/RC2/SRC1/A8W1 campaign and the
   AN-series waves; the live per-slice register is section A0 above)
------------------------------------------------------------

[x] l0-l2: core types, Plane, NVRTC/driver runtime (compute_61 PTX JIT)
[x] l3: fwd/inv 1D+2D transforms, 4x4..64x64, DCT/ADST (DCT-only at 64);
    PER-PASS 1D selection landed (RT9 step 1/3a) so the asymmetric types
    ADST_DCT / DCT_ADST are expressible in both directions; the
    intra-chroma tx-type LUT (RT9 step 2, transform.h:97) and the
    LUT-domain chroma chains (RT9 step 3b/3c); quantizer (fp/b, all
    sizes, q0..q255 gate lines, log_scale 0/0/0/1/2); default scans
    through 64x64; the compacted 1024-position token domain at 64x64
    (the FS2 scan contract); the highbd transform twin (TXH1, 482 nb:
    the bd-parameterized inv core/facades and the fwd chain)
[x] l4: full intra predictor set, all 13 modes, 4x4..64x64, GPU kernels,
    corner-blend/upsample/edge-filter regimes, chroma fold (uv2y) +
    NeighborContext/filt_type + disable_edge_filter
[x] l5: SAD 4x4..64x64 host+GPU, strided uint8; the hash-motion +
    global-motion surface (HM1), the adaptive-MV-prediction candidate
    machinery (AMVP1, 1,523 nb: the scan family, the MVP table, the DRL
    and the DV validity bands; the mi-grid/mi-map walls parked named)
    and the pure motion-search helpers (A3M, 1,361 nb: the av1me/mcomp/
    motion_estimation cost/search/SAD surfaces; the ME drivers parked)
[x] l6: mode decision (RD-lite policy over 13 intra candidates:
    variance distortion + rate cost, the angle delta enumerated - OURS,
    documented), frame
    loops at 4x4..64x64 (Recon/Auto/ReconQ/AutoQ), real-TR gather, symbol
    emission (kf modes/delta/FI + partition + skip + token chains) at ALL
    FIVE geometries, running partition contexts (multi-block grids), AND
    the chroma-emitting SB-tree walk (encodeFrameChromaQ: the Z-order
    DFS leaf order, the chroma-ownership rule, the partition/skip
    surfaces, the bottom-left extension gather under the Z-order gate);
    the struct-free pic_operators kernels (PO1), the source-ops
    TPL/SSIM-rdmult surface (SRC1, 380 nb ported of 2,014, the
    pcs/scs/me/tpl walls parked named) and the coding-loop pure helpers
    (A6C, 2,420 nb: the neighbour-array/stage/sort family, the NSQ/
    subsize/uv-txsize surfaces, the MV/ME helpers and update_coeff_cdf)
[x] l7: od_ec enc/dec (verbatim), update_cdf, writer/reader wrappers, KF
    mode/delta/FI surfaces, partition/skip symbols, the full token chain,
    qindex-bucketed coefficient CDFs (TD5, spec init_coeff_cdfs),
    LIVE neighbour-derived contexts (getKfYModeCtx, getTxbCtx +
    skip_contexts + nz-map + the chroma +7 base),
    updatePartitionContext (ECP1), and the chroma surfaces (uv_mode,
    uv angle-delta, six component-dim CDF families, ComponentType);
    the inter symbol + context surface (A5E, 818 nb: the comp/intra-inter/
    motion-mode/inter-mode/drl/mv/filter/ref-mode families and
    write_ref_frames, with the 19 inter CDF default extracts)
[x] l8: bit writer, uleb128, OBU/SPS/frame-header/TU assembly (v1 lossless
    22-bit, v2 lossy q100 40-bit, color v3 42-bit), per-size SPS (maxDim
    parameterized), NINE committed artifacts - grayscale d4 33B /
    d8 30B / d16 43B / d32 66B / d64 440B + color color4 214B /
    color8 161B / color16 136B / color32 165B (the RE7 tx-type regen)
[x] MILESTONE: decoder-accepted AND content-bit-identical at EVERY
    geometry (libdav1d via ffmpeg; verify_decode4.ps1 -Geometry N);
    color full-plane 1:1 at ALL FOUR color artifacts (4/4 CLOSED:
    color16/color32 from CS5, color8 at CS7 `5ce0224`, color4 at RT21
    `927e697` - the chase record in docs/decode_conformance.md)
  [x] Infrastructure: tools/golden_gen (committed gate, 427 lines,
      885,347 B), tools/coverage.ps1 + coverage_areas.txt +
      coverage_baseline.txt (the progress metric), tools/cite_check.ps1
      (the doc citation audit), tools/doc_audit.ps1 (advisory numeric-claim
      audit), tools/td0_ladder.ps1 (7/7),
      tools/decode_handoff.ps1, tools/bench, tools/verify_decode4.ps1,
    tools/rt7_trace_diff.ps1, tools/rt8_divergence_map.ps1
  [x] Wave-era layers (host-only unless noted): l9 analysis (AN-series
      COMPLETE + TF1/TF2/PU1/SUB1 + hbd twins + A11D), l10 filters
      (DF1/DF2/CDEF1-3/LR1-3/GR1/RE8A/A8W1/A8R/A8D), l11 resize (+RS2
      hbd), l12 convolve (+IP1), l13 palette + segmentation (PAL1/SEG1),
      l14 utility (U1 + A13U), l15 rate control (RC1 tables + RC2
      arithmetic waves A-D + A9R + A9D), l16 RDO (RE1-RE7 + EMC1 + EMC2
      + MD1 + A4M + A4C), l17 inter (MC1 + A3W + A3E), l18 picmgmt
      (A10P), l5 motion (HM1/AMVP1/A3M), l6 pipeline (PO1/SRC1/A6C/A6P),
      l7 entropy (A5E + A5H), l8 bitstream (A7P), l3 transforms (TXH1 +
      A1Q) - none wired into the emission except RE5-RE7
[x] Docs: README, AGENTS.md layer map + completion metric,
    provenance.md, decode_conformance.md, bitstream.md, color.md,
    layers.md, emission.md, cs5c_deltas.md, svt_tests.md
    (the SVT test inventory and data-reuse guide), this file
[x] MEASURED 2026-11-14 (the 60.1% campaign close): full ctest 19/19
    (300.35 s), GATE 427/427 diff 0 (885,347 B), portable-C coverage
    60.1% (94,730/157,718), 9 committed .obu artifacts (all content-1:1
    on every plane; untouched by the campaign)

------------------------------------------------------------
1. KEYFRAME ENCODER COMPLETENESS (intra-only; luma + 4:2:0 chroma since
   the CS-series - the monochrome limitation ended, see the CS register
   below)
------------------------------------------------------------

1.1 Chroma residual + uv_mode symbols (ends the monochrome limitation)
  CS-series PLANNED (CS0 scoping of record 2026-09-24, all claims
  court-verified in the pinned tree; statuses flip to [~] per slice on
  landing):
- [~] CS1 l7 chroma entropy (CS1a 4d73945 generator gate + CS1b the l7
      mirror): uv_mode write/read (entropy_coding.c:1077-1095
      write, decodemv.c:144-147/:823-837 read; ctx = [cflAllowed][luma_mode],
      the DECIDED luma mode; alphabet UV_INTRA_MODES - !cflAllowed = 14 at
      bsize <= 32x32 / 13 at 64x64; default_uv_mode_cdf cabac_context_model.c:105
      extract + uv_mode_cdfs_default.inc mechanically split) LANDED +
      the component index threading through writeTxbCoeffs/readTxbCoeffs AND
      writeBlockCoeffs/readBlockCoeffs (six component-dim table families;
      the [PLANE_TYPES] rows selected by ComponentType; LUMA-only tx-type
      gate entropy_coding.c:374-376) LANDED + writeUvAngleDelta/
      readUvAngleDelta (entropy_coding.c:1087-1092, decodemv.c:830-833;
      bsize >= 8X8 AND the FOLDED mode directional; gate enumerated over the
      full 14-mode domain) LANDED + the chroma txb_skip_ctx (offset 7 made
      live at the Block wrappers; ctx {7,8,9} enumerated; the 10-branch dead,
      named) LANDED. Gate: the ecuv set (27 lines, 362-line gate) mirrors
      byte-exact in l7 doctests; mutation-checked (the tx-type gate removal
      fails 17 assertions).       DEFERRED (named): write_cfl_alphas (:1060-1071) -
      UV_CFL_PRED is not a D2 candidate (pipeline.cpp:1726), the alphas are
      dead in our emission.
- [~] CS2 uv dequant + chroma Q drives (LANDED, generator-side): the quant
      tables are SINGLE lookups (inv_transforms.c:3467/:3484);
      svt_av1_build_quantizer (md_config_process.c:101-152) builds U/V from
      the same lookups with deltas, the runtime call passes all deltas 0
      (initial_rc_process.c:805-807) -> U == V == Y; l3 tables reused
      verbatim (source-confirmed, cited; no l3 code change). The CH3 32x32
      UV plane template generalized per reachable size {4,8,16,32}: per
      block U chain then V chain (U-before-V), D2 fold modes, fwd/FP
      quantize at q100/the CS1 chroma token chains (per-plane NA ctx, the
      :310-314 offset-7 branch)/dequant->inv->per-plane recon; the ecs2S_
      gate set (24 lines, 386-line gate); internal read-twin + cdf-equal
      asserts. l6 mirror rides CS4.
- [~] CS3 the D1 un-patch (LANDED as the spec-faithful v3 surfaces; the D1
      mono producers stay pinned - the artifact format, gate lines diff-0):
      SPS v3 color config (mono 0, no early return, csp UNKNOWN 2 bits,
      separate_uv_delta_q 0; color section 4 -> 7 bits, +3), frame-header v3
      (40 -> 42 bits, +2 = U/V delta_q 1 bit each at 0; NO diff_uv_delta
      bit - the vendored writer emits it only at 1 (:2379-2381), the aom
      reader reads it only when separate_uv_delta_q, decodeframe.c:1823-
      1825); sps_obu_v3/frame_obu_v3/tu_bytes_v3 gate lines (389-line gate);
      the mono spans' inversions cited in the code. The color .obu artifact
      + the per-plane decode check ride CS5 (CS3 stops at the gate).
      Other mono-gated spans (grep-verified): :3149 (LR flag,
      already-positioned), :3581 (deblock count, not bitstream).
- [~] CS4 l6 integration (LANDED): the chroma-emitting Q loop
      (encodeFrameChromaQ, lumaB 8/16/32/64 -> UV 4/8/16/32 per the
      av1_get_max_uv_txsize map common_utils.h:142-149): per luma block in
      raster order [luma kf mode symbol -> uv_mode symbol (writeUvMode, ONE
      uv_mode per block - the V TU shares the U-plane decision, the
      documented walk policy) -> the uv angle-delta where gated] then the
      LUMA chain -> the U chain -> the V chain (U BEFORE V, three separate
      per-plane NAs, the CS1 wrapper ctx plumbing). THE CHROMA-OWNERSHIP
      RULE (is_chroma_reference common_utils.h:315-320) implemented + the
      4x4-frame NO-chroma / (1,1)-owner asserts. ALL FOUR UV sizes landed
      (S=32 = the TX_64X64 compacted emission domain). The gate: the ecs4
      walk lines (28) + the CS2 cross-check (the U fields == the CS2 U
      fields; the V fields legitimately differ - shared mode). The v3
      SPS/frame-header NOT wired into l6 (rides CS5). The l6 mirror proved
      bit-exact vs the generator (454 assertions); the walk-order inversion
      (luma-after-UV) and the CS2 fixture mismatch (box average vs the CH3
      template 2*(i+j+2)) were both caught by the gate and fixed.
- [x] CS5 color artifacts + per-plane instrument (yuv420p: Y/U/V compared
      separately vs the generator's per-plane recon) LANDED (ecc41b5 +
      CS5b/CS5c): four committed color TUs, verify_decode4.ps1 -Color;
      decode outcomes in the conformance matrix (color16/color32
      full-plane 1:1; color4/color8 luma 1:1, chroma divergent).
- [x] CS6 docs currency (CLOSED 2026-09-27): the whole doc set re-audited
      against the tree at 4b624b9 with two new committed instruments,
      tools/cite_check.ps1 (mechanical file:line citation audit) and
      tools/coverage.ps1 (the portable-C progress metric). Fixed in this
      pass: AGENTS.md's layer map, which had ZERO mentions of chroma /
      uv_mode / uv2y / v3 / color and therefore omitted the entire landed
      CS-series and the v3 color headers; two stale pipeline.cpp
      citations (:758/:909 -> :840/:991); ~15 wrong transform.cpp line
      numbers in cs5c_deltas.md (transform.cpp grew ~700 lines after that
      doc was written); a wrong entropy.cpp partition-context citation;
      three wrong composition.c gate-line citations; the golden_gen
      README's ambiguous reference to the SVT-AV1 build options at lines
      53 and 86 (it means SVT-AV1's own CMakeLists, not the root one - both
      are shorter than line 53, so the bare name resolved to the wrong
      file); and ffmpeg_integration.md's "repo reality" section, which
      claimed "no bitstream, no quantizer, no chroma, no entropy coder" -
      all four of which landed months ago. The C-ABI sketch itself stands
      as the target contract and section 8 still governs.
  Range enumeration: uv alphabet 14/13 by bsize; both components at every
  reachable txs_ctx {4,8,16,32}; chroma txb_skip_ctx {7,8,9}; the has_uv
  parity range (4x4: only (1,1); 8x8+: all); the uv angle-delta gate
  (FALSE at 4x4 luma, per-mode otherwise); dc_sign_ctx {0,1,2} per plane.
1.2 CFL (chroma-from-luma)
- [ ] cfl_alpha symbol surface + the AC-from-luma combine (P: after 1.1)
1.3 TX surface completion
- [ ] TX_MODE_SELECT surface (av1_code_tx_size currently silent at LARGEST)
- [ ] Rectangular transforms 4x8..64x32 (2D cores + scans + the
      TX_CLASS_HORIZ/VERT nz-map rows - token chain currently 2D-only)
- [ ] Rectangular block sizes in l6 (partition tree square-only)
- [ ] Tx types beyond DCT_DCT/ADST_ADST: the full EXT_TX sets
- [ ] Inter only: vartx/recursive transform coding (txfm_partition)
1.4 Syntax breadth
- [ ] Multi-tile streams (tile_size_minus_1, tg_start/tg_end, per-tile CDF)
- [ ] show_existing_frame OBU path (the :369 call site exists)
- [ ] Segmentation enabled-path (map + features)
- [ ] Delta quant (delta_q_present=1 path)
- [ ] QMatrix (using_qmatrix=1 path)
- [ ] Superres (enable_superres=1 path)
- [ ] Film grain parameters
- [ ] Color config breadth: 4:2:0/4:2:2/4:4:4 8-bit first; high bit depth
      is its own phase
1.5 Multi-frame streams + container
- [ ] Stream sequencing: N-frame .obu/.ivf output, keyframe placement
      policy (OURS)
- [ ] IVF container writer
- [ ] Refresh_frame_flags > 0 path (intra-only today)
1.6 Keyframe encoder intelligence
- [ ] Rate estimation core (svt's md_rate_estimation.c as the reference)
- [ ] RD-lite mode decision (SAD + rate cost)
- [ ] Trellis/optimize_b (svt_av1_optimize_b, full_loop.c:1041)
- [ ] Angle-delta search (currently delta=0 fixed)
- [ ] Tx-type search at 4/8/16 (currently DCT_DCT fixed in emission)
- [ ] Adaptive scan (get_scan_order per mode/tx - default scan is policy)
- [ ] Intra partition search (recursive split evaluation)
1.7 Encoder application skeleton (the product surface begins)
- [ ] CLI: input y4m/yuv -> config -> .obu/.ivf out
- [ ] Config surface: q / keyint / mono-color / tile / threads (stubs OK)
- [ ] Settings mapping to SequenceControlSet-equivalent state

------------------------------------------------------------
2. INTER + GOP (the largest single territory jump)
------------------------------------------------------------
2.1 Nonkey frame header
- [ ] The !KEY branches of write_uncompressed_header_obu (:3294-3637)
- [ ] frame_context update/reset paths (refresh_frame_context live)
- [ ] Nonkey y-mode path (entropy_coding.c:1046-1058 - the EC3 deferral)
2.2 Inter entropy surface
- [ ] is_inter + ref frame symbols (single/compound)
- [ ] MV joint/component/drl coding + mv contexts
- [ ] Interintra/masked/warped/motion_field symbols
- [ ] Inter tx-type sets (ext tx full matrix)
2.3 Inter prediction engines (GPU territory)
- [ ] Full-pel ME at scale (SAD exists; the search strategies unported)
- [ ] Subpel interpolation (8-tap interp filters, GPU)
- [ ] Compound prediction (avg/dist-wedge/diffwtd)
- [ ] Global motion (wm params + symbols)
- [ ] Warped motion + OBMC
- [ ] Reference frame management (slot alloc, ref buffer pools, GPU)
2.4 GOP structure
- [ ] GF group / ARF / BWD / overlay structure
- [ ] Keyframe placement + scene-change policy (OURS)
2.5 Recode loops + rate control
- [ ] Encode-recode machinery, cq-level targeting, VBR modes
      (P: a quality axis, not conformance)

------------------------------------------------------------
3. IN-LOOP FILTERS (syntax currently written as zeros)
------------------------------------------------------------
3.1 Deblocking
- [ ] Filter application (edge dirs, levels, deltas) - host port then GPU
- [ ] Filter level/delta search (the encoder side)
3.2 CDEF
- [ ] CDEF application (dir/size/damping, GPU-friendly)
- [ ] CDEF search (dir + strength RDO; header surface when enabled)
3.3 Loop restoration
- [ ] Wiener + SGRProj application + search
- [ ] lr_params header surface (seq enable_restoration currently 0)
Conformance: each filter surface gets the real-decoder content gate
(header + pixels) - the TS/TD pattern, per configuration.

------------------------------------------------------------
4. SCREEN CONTENT & MISC TOOLS
------------------------------------------------------------
(P) Palette mode (symbols + palette tokens + search) - natural-video
    encoders may skip; named trigger: screen-content support.
(P) Intrabc (allow_screen_content_tools=1 path).
(P) 10/12-bit high bit depth (the *_high paths; a separate series).

------------------------------------------------------------
5. GPU THROUGHPUT ARCHITECTURE (correctness -> production speed)
------------------------------------------------------------
5.1 The serial-loop audit (the known bottleneck)
- [ ] Measure: per-block host launches + host decision + host token
      emission dominate (bench baseline 2026-09-10: composite GPU frames
      93-390 ms vs ~0.06 ms/stage single-launch = launch/sync overhead)
- [ ] Batch the kernel launches (block grids per tile, not per block)
- [ ] Streams/CUDA graphs for the per-stage pipelines
- [ ] Memory pooling (DeviceBuffer churn elimination)
- [ ] NVML clock locking for stable measurement (BM3 first candidate)
5.2 The hard problem: entropy coding on GPU
- [ ] Strategy paper FIRST: adaptive arithmetic coding is serial; options
      = (a) host emission with GPU everything-else (current), (b)
      tile-parallel CDF partitioning, (c) two-pass approximate/range
      splitting (research-grade). Decide with measurements, not vibes.
- [ ] Mode-decision GPU migration (D2 policy is embarrassingly parallel;
      SAD kernels exist)
5.3 Performance targets (the production bar)
- [ ] Baseline: SVT-AV1 CPU (preset-matched) fps/quality on this machine
- [ ] Target definition per axis (fps at q, quality delta vs SVT)
- [ ] tools/bench: extend to end-to-end fps + wall-time, per-phase
      breakdown, before/after gates for every perf slice (standing rule)
5.4 Robustness at speed
- [ ] Device-loss/OOM recovery paths, multi-GPU stance (single for now)

------------------------------------------------------------
6. CONFORMANCE & QUALITY VALIDATION
------------------------------------------------------------
6.1 Conformance
- [ ] Settings matrix decode-verified (q x size x mono/color x lossless/
      lossy x tiles) through aomdec + dav1d + ffmpeg - content-1:1 per
      cell where the generator has recon goldens; decode-acceptance
      everywhere
- [ ] MD5/CRC per stream regression corpus
6.2 Quality
- [ ] PSNR/SSIM harness vs source (frame MSE exists; extend + aggregate)
- [ ] VMAF comparison vs SVT-encoded references at matched settings
      (P until the encoder matures)
6.3 Fuzzing/stress
- [ ] Bounds stress on every l6/l7/l8 input surface
- [ ] OOM/device-loss injection; multi-run leak checks
- [ ] Random-config fuzz encoder (settings x fixture matrix, decode-gated)
6.4 SVT test-data reuse
- [ ] Execute the import plan in `docs/svt_tests.md` section 9: dump
      C-path input/expected pairs for the High-value integer families,
      reuse the embedded film-grain arrays, and pin the six E2E vectors
      by SHA-1. One family per slice, each with a manifest and a port
      target; no SIMD-path or API-shell imports.

------------------------------------------------------------
7. ROBUSTNESS, PACKAGING, OPS
------------------------------------------------------------
- [ ] Error-handling sweep: CUDA error propagation, fail-loud surfaces
- [ ] CI pipeline: build matrix + 21-target suite + GATE + ladder + bench
      regression thresholds on every commit
- [ ] Versioning + CHANGELOG + release tagging
- [ ] Install story (CMake install/package; CUDA runtime deps documented)
- [ ] Attribution/license review (BSD-2 + AOM patent license notices)
- [ ] Docs set completion (user guide for the CLI; API reference)

------------------------------------------------------------
8. DEFINITION OF DONE - the gate before the ffmpeg blueprint
------------------------------------------------------------
The ffmpeg blueprint may start when ALL of the following hold:
- [ ] Keyframes complete: chroma + color, all sizes, lossless+lossy,
      multi-frame streams, CLI app produces valid .ivf/.obu from y4m
- [ ] Conformance matrix green: every settings cell decodes in aomdec +
      dav1d + ffmpeg; content-1:1 wherever goldens exist
- [ ] Performance measured honestly: bench reports end-to-end throughput;
      the GPU architecture phase has landed its first wave (batched
      launches minimum) OR the gap is quantified and accepted
- [ ] Suite/GATE/ladder green at HEAD; zero named deviations unresolved
      without a court-ratified trigger
- [ ] Robustness: fuzz/stress passes; error paths fail loud and clean
- [ ] Packaging: install + version + CI all real
Inter (phase 2), loop filters (3), and screen content (4) MAY trail the
ffmpeg blueprint as long as the stream surface stays spec-valid for the
shipped feature set (mono/color intra streams).

------------------------------------------------------------
9. KNOWN DEVIATIONS & RISK REGISTER (live pointers)
------------------------------------------------------------
- docs/provenance.md deviations list (#9 TS1 RESOLVED as the TD4/TD5 root
  cause; #10 the drive self-consistency traps; #11 the 8px alignment;
  #12 FS5d OPEN)
- AomReader struct-shape deviation (l7 vs vendored layout - harmless in
  self-consistent use; the TD2 harness crash taught the exchange rule)
- 4096-facade vs 1024 token domain at 64x64 (FS5d, OPEN)
- P5-3f (RESOLVED 2026-12-23 by 4333bcf): l10 chroma deblock edge/strength
  trace at coding-block junction corners. 128x128 gradient qp91 `--deblock`
  decodes 1/24576 differing (plane U row 32 col 32; encoder leaves U=97,
  decoder filters to 96 - encoder UNDER-filters the block-junction corner
  pixel). Default no-deblock path is decoder-verified bit-exact (matrix
  B-33 checkerboard 176x144 qp100 clean 0/38016). Fix = trace the l10 chroma
  edge/strength logic vs the reference chroma path, fix the 1-level
  divergence, re-add deblock to the fuzz sweep. Fixed by 4333bcf (reference
  walk order restored); test_p5_3f_junction.cpp passes and the fuzz sweep
  re-enables deblock.
- **P-frame loop-restoration descope (RESOLVED by 27c58e5; historical text:
  named deviation, do not revert;
  corrected 2026-12-25 at 31df94a).** The low-delay P session wires
  loop-restoration for the KEYFRAME only. The P-frame two-pass restoration
  emission (`1a2572f`, `src/l19_encoder/forced_inter_driver.cpp`) was
  deliberately removed in the R9b descope. At 31df94a the keyframe two-pass
  pass-2 CDF is now carried to the next frame (`enc->cdf = fc2`), which fixes
  the R10 crash: the P frame reads initialized CDF state. Re-verified
  2026-12-25 against ffmpeg 8.0.1 libdav1d AND libaom-av1: both decode the
  two-frame `--restoration --gop 2` stream (`r10_fixed_res.obu`, 208 B) to
  the full 12,288 B recon with 0 diffs, per frame; the no-restoration
  `--gop 2` baseline (`r10_fixed_no.obu`, 197 B) also decodes both frames with
  0 diffs; the R6b chain stream (`full_chain_fixed.obu`, 1,294 B,
  `--restoration --deblock --cdef`) decodes 6,144 B with 0 diffs. These
  supersede the earlier same-date entry that said the P frame did not decode
  and that a CDF fix had been reverted; the keyframe carry fix is distinct
  from the earlier reverted attempt to thread the P-frame pass-2 CDF. R10
  probe 1/1 (11/11 assertions), Debug ASan CLI 33/33, Release CLI 33/33,
  Release l4_intra 1/1 and Debug ASan l4_intra 1/1 were green at 31df94a.
  P-frame restoration emission REMAINS REMOVED: `frameRestApplied` is set
  only in the keyframe arm, so the P frame declares no frame-level restoration
  and carries no per-SB restoration coefficients; its recon is an unfiltered
  P prediction from the restored keyframe reference. This is a named
  deviation from the reference (which applies restoration to every frame).
  Decoder-clean is not reference-bit-exact. Fix = trace the reference-side
  inter-frame restoration emission and add the P-frame pass. 27c58e5 restored
  the two-pass P-frame restoration path and carried inter CDF; the
  low-delay restoration test pins the P-frame signalling and coefficients.
  The rest of the
  low-delay P session and the R10 CDF carry are decoder-verified; the
  restoration-enabled single-frame keyframe remains matrix row B-39.
- **GM_DOWN / GM_DOWN16 arms (PARKED, not ported).** The quarter/sixteenth
  downsampled detection-buffer arms of the A3 global-motion detection path
  are not wired. `src/l6_pipeline/global_me.cpp` `gmPreProcessorDetection`
  returns false for `downsampleLevel != 0` (GM_DOWN=1 / GM_DOWN16=2) without
  doing the detection work - the quarter/sixteenth downsampled sample buffers
  are not threaded through the port. The reference's `gm_pre_processor`
  (`global_me.c:73-82`) selects the detection image at the requested
  downsample level; the port only implements the GM_FULL arm (the input
  detection image is the input_padded_pic, `global_me.c:80-81`). The pinned
  build forces GM_FULL (`md_config_process.c:64` and `global_me.c:54`,
  `gm_ctrls.downsample_level = GM_FULL`), so the GM_DOWN/GM_DOWN16 arms never
  fire in the pinned default. Landing the arms needs a downsample helper
  (`svt_aom_down_sample_chroma`/`down_sample_chroma`-style quarter/sixteenth
  buffer) threaded through the port; until it exists, the arms stay parked.
- **Multi-type TXT tx_type_search arm (PARKED, real gate, do not silently no-op).**
  The DCT-only tx-type search IS wired (`src/l6_pipeline/md_core.cpp`
  `txTypeSearchDctOnly`, the pinned default path); the multi-type TXT arm
  (non-DCT_DCT candidates) is NOT ported. The spans: `perform_tx_pd0`
  (product_coding_loop.c:4271, 175 nb body), `get_tx_type_group`
  (:4246, 21 nb body), the multi-type `tx_type_search` arm (:4534, 449 nb body),
  `av1_txt_rate_est` (:4505, 20 nb body),
  `derive_ssim_threshold_factor_for_tx_type_search` (:4530, 3 nb body). The
  gate is a REAL `assert(only_dct_dct)` (not a documented no-op): a
  documented no-op would silently produce wrong results for a non-DCT_DCT
  candidate. The three dead-in-pinned-build arms (effective_ac_bias,
  tuneSsimLevel, update_skip_ctx_dc_sign_ctx) are documented no-ops with
  reference citations (test_tx_type_search_gates.cpp pins both the no-op
  arms and the real gate). Landing the multi-type arm is a separate named
  slice (RED->GREEN) or the arm stays parked as a documented real gate.
  The pinned default forces TXT off / DCT-only (inter_decision.cpp:2199,
  :2202), so the arm never fires in the pinned build.
- **cp5 ASan pass (l10_filters clean; full-repo ASan not yet run).** The
  `AV1_ASAN` CMake option (off by default; MSVC `/Zi /fsanitize=address` + the
  ASan runtime DLL copied next to the binary; GCC/Clang
  `-fsanitize=address -g`) is wired (commit 7befca8). The ASan build caught a
  real OOB read in the super_res tests (`convolveHorizRs` /
  `highbdConvolveHorizRs` both do `src -= 3` - the function reads 3 elements
  left of the input, the reference's caller passes input - 1 and provides 5
  border columns - but the tests passed `src.data()` with no left slack). The
  tests were fixed (allocate the src buffer with 3 elements of left slack;
  pass `src.data() + 3`).
  **CORRECTION 2026-12-25.** The earlier record called the remaining
  l10_filters full-suite crash a doctest-internal issue. That was wrong: the
  optimized Release-ASan stack was misattributed. Re-running the same suite
  under the Debug ASan binary gave accurate symbols and exposed three
  test-fixture defects, all fixed on 2026-12-25:
  - `test_corner_match.cpp` "computeVariance: extremes 0/255": the loop
    started x/y at 6 while matchSz 16 has by2 = 7, so `computeVariance` read
    one row/column before the 32x32 buffer. The loop now starts at by2 + 1
    and stays inside the right/bottom edge.
  - `test_restoration_savers.cpp`: the searchWienerFinish and
    searchRestTypeFinish fixtures left `rsc.cm` null; the Debug assert reads
    `cm->wnFilterCtrls.filterTapLvl`. Both fixtures now set a `RestCm` with
    `filterTapLvl = 1`.
  - `test_super_res.cpp` multi-tile upscaleNormativeRows: the highbd path
    reads uint16 elements over a tile x extent up to 128 pixels, but the
    source buffer was only `rows * srcStride` bytes (208 B with slack); it is
    now `rows * srcStride * 2 + 16 + 64`. Also, denom 17 with those grid
    `miCols` produces a negative `dstWidth` for later tiles (invalid geometry;
    the reference has the same precondition), so denom 17 is omitted from that
    multi-tile enumeration.
  **Verified 2026-12-25:** Debug ASan `av1_l10_filters_tests.exe` full suite:
  531/531 test cases, 144,585 assertions, exit 0. Release non-ASan
  l10_filters passes; full Release CTest 22/23 with only l19_encoder red
  (the deliberate restoration-descope WIP in
  `src/l19_encoder/forced_inter_driver.cpp`). No CuPort section was needed for
  this fix. The full ASan pass is still not complete: only l10_filters has
  been built and run with ASan.
  **Second ASan batch 2026-12-25.** Built and ran the Debug ASan full suites
  for l0_core (6/6), l1_pixels (7/7), l3_transforms (248/248, 571,389
  assertions), l11_resize (81/81, 17,625 assertions), l12_convolve (33/33,
  1,940 assertions), l13_palette (89/89, 1,102 assertions), l14_utility
  (173/173, 70,494 assertions), and l15_rc (310/310, 31,597 assertions).
  All exit 0, alongside l10_filters above. The new findings fixed in this
  batch:
  - **l3 real OOB in production:** `invTransformConfig` and
    `fwdTransformConfig` indexed the 14-entry `kAv1TxfmStageNumList` with
    `TxfmTypeLs::INVALID` (value 14). `invTxfmSupported` deliberately probes
    unsupported size/type pairs; the probe read one past the global. Both cfg
    builders now set `stageNumCol`/`stageNumRow` to 0 for INVALID instead of
    indexing. (`invTxfmSupported` still returns false for INVALID.)
  - l3 tests: the invTxfmSupported sweep hit the INVALID index (above); the
    deliberately invalid bit-depth (9, 16, 7) and frame-update-type golden
    rows pin assert(0)+fall-through behavior that exists only under NDEBUG,
    so those calls are now `#ifdef NDEBUG` guards (Release still checks all
    rows; Debug checks the valid domain). The 4x4 N2 kernel fixtures allocated
    2 output slots but the reference's all-zero fadst4N2 early return writes
    output[0..3]; arrays are now 4 slots.
  - l12 tests: the 8-tap convolve fixtures were too narrow/short. Horizontal
    reads reach column w+6 (needs w+7 columns, not w+6); vertical reads reach
    row h+6 (needs h+7 rows, not h+6). The wiener and plain horizontal/
    vertical fixtures now allocate those extents. `getFilter(USE_2_TAPS_ORIG)`
    is an asserted-domain miss in Debug; its NULL check is NDEBUG-only.
  - l11 tests: invalid `frame_update_type` eq2t golden rows (assert in Debug)
    and unknown resize modes are NDEBUG-only checks; Debug's valid eq2t rows
    are 4 of 8. Release still checks all 8 and the fall-through returns.
  - l13 tests: the dim-3 `calcIndices`/`kMeans` no-op and the out-of-range
    `countColorsHighbd` early return are assert(0)-guarded reference
    contracts, so they are NDEBUG-only assertions.
  - l15 test: the VBR rcProcessRateAllocation fixture left
    `pcs.statsInOffset`/`statsInEndOffset` zero. `restoreTwoPassParam`
    derives `statsInCount = end - offset`, so the count became 0 and
    `restoreParam` read `statsIn[-1]` (56 bytes before the vector). The
    fixture now sets 0/8, restoring the intended count 8.
  Remaining layers (l2, l4, l5, l6, l9, l16-l19, cli) have NOT been
  built/run with ASan yet; the full-repo ASan pass is still open.
  **Release re-check after this batch:** full CTest 22/23 (only l19_encoder
  red, the same deliberate WIP); GATE 920,805 B / 442 lines / diff 0.
  **Third ASan batch 2026-12-25.** Debug ASan now green for l7_entropy
  (153/153, 108,935 assertions) and l8_bitstream (68/68, 11,603
  assertions), both exit 0. Debug builds of these layers first needed two
  compile fixes that Release had compiled out: `header_symbols.cpp` used the
  misspelled `RESTORATION_UNITSIZE_MAX_` (the correct macro is not included
  by l7; the Debug-only assert now uses a local 256), and `l17_inter/blend.cpp`
  compared `ConvBufType*` (uint16_t*) with `uint8_t*` in two Debug-only
  asserts (now compares as `void*`). New real findings fixed in this batch:
  - **l6 synthetic CDF terminal was off by one symbol.** `fillUniformCdfRow`
    put n probability entries in row[0..n-1] and the terminal at row[n], so
    `getSyntaxRateFromCdf` used `invMap[n]` as well (the ALL16 inter row read
    `av1ExtTxInv[16]`, one past its 16-entry row; ASan global-buffer-overflow
    at rate_est.cpp:805 through pipeline.cpp:437). An n-symbol CDF now fills
    row[0..n-2], terminal row[n-1] = 0 and count slot row[n] = 0 (CDF_SIZE(n)
    = n + 1; update_cdf reads cdf[nsymbs]).
  - **l8 tile-count validation after array reads.** `assembleFrameTilesTu`
    iterated tileCount entries before `assembleFrameTilesObu` checked the
    expected count. A caller passing tileCount 3 with 2-entry tile arrays
    read tileSizes[2] (ASan stack-buffer-overflow at stream_writer.cpp:608).
    The `tileCountFor(cfg, frame) != tileCount` refusal now runs before the
    array loop.
  - **l7 writePaletteModeInfo UV-DC valid path asserted unconditionally.**
    The reference asserts palette_size[1] == 0 (entropy_coding.c:4371); the
    port carries no UV palette, so that invariant holds by construction.
    The port's unconditional assert(0) aborted the valid no-UV-palette path;
    it is removed and the uv-mode 0 symbol is written as in the reference.
  - l7 tests: small 2-symbol raw CDF rows must be size 3 (count slot);
    zero-delta palette chain under min_val 1 only has the NDEBUG
    fall-through; quant case 3 now actually differs in both dc and ac as its
    comment said; color-config matrix uses profile-valid chroma formats
    (main 420 7 bits, high 444 4, pro 422 5); restoration grid skips
    sb128+unit64 (assert unit >= sb_size); reduced header calls setTileInfo
    first; the uleb 5-byte failure return is NDEBUG-only (assert at :3939).
  - l8 tests: the single-tile fixture pointed a 9-byte tile at a 5-byte
    buffer (memcpy past t0); it now has a 9-byte backing array. The
    loop-filter suffix loop started at p+1 while indexing p+4 (3 bits past
    the vector end). `memset` on `EbBufferHeaderType` wiped its std::vector
    (UB / vector crash); six fixtures now reset with assignment.
  Not green after batch 3: l4_intra Debug ASan run did not finish (stopped after 20
  minutes; Release time 278.42 s), l5_motion ASan reported heap-buffer-overflow
  at motion.cpp:177 (sadLoopKernel via hmeLevel2, test_me_drivers.cpp:649,
  address in a freed region), and l9_analysis reported global-buffer-overflow
  at temporal_filter.cpp:257 (reading one past yCnt, test_analysis_golden.cpp
  :578). Those two are named open findings, not fixed here.
  **Fourth ASan batch 2026-12-25: l9_analysis green.** Debug ASan full suite:
  377/377 test cases, 267,741 assertions, exit 0. Release l9_analysis passes.
  The fixes were all test-fixture issues (no l9 production change):
  - `test_analysis_golden.cpp`: zzpart/zzfull and pwpart/pwfull use y stride 80
    but yAcc/yCnt were 64*64 -> 64*80 (reads indexed 63*80+63). The gfpix random
    accum/count quotients can exceed the reference's debug assert at
    temporal_filter.cpp:905, so its output checks are NDEBUG-only (the input
    regeneration sums still run and checked[] advances in both builds).
    winfun's 16-element window was indexed as a 16x16 plane -> 16*16 with the
    first 16 coefficients unchanged.
  - `test_pad.cpp`: the generatePadding and generatePaddingCompressed10bit
    "null pointer" fixtures passed the base pointer as the active pixel;
    srcPic is the first active pixel with paddingWidth/paddingHeight before it,
    so they wrote before the buffer. Both now pass the proper interior pointer;
    the compressed case seeds content rows so the replicated 0xAA pad is
    actually asserted.
  - `test_subpel.cpp`: the 4x4 ramp needed the H+1 caller-contract row (6 rows),
    the 8x4 fixture needed one trailing sentinel byte for the 2-tap read, and
    the all-22 SUBPIX/OBMC buffers were 129x128 -> 129x129 (H+1 rows at stride
    129 for the 128x128 instance).
  - `test_temporal.cpp`: getFinalFilteredPixels fixtures used r = (...)%256;
    r=255 makes the rounded quotient 256 and trips the reference's debug
    assert < 256. The fixtures now use %255 in generator and expectations.
  - `test_variance.cpp`: isScreenContent's 8x8 pass calls variance16x16 at the
    8x8 position (reference quirk); the 64x64 tight fixture read 8 rows/cols
    past the end at the last block. The checkerboard/ramp fixtures now use a
    72x72 buffer with stride 72 (zero border, same as the caller contract).
  - `test_noise_grain.cpp`: getHalfCosWindow(3)/(128) and the
    wienerDenoise2d(block_size=3) graceful NULL/0 returns depend on NDEBUG
    (the reference default arm is assert(0)); those checks are NDEBUG-only.
  After batch 4 still open: l4_intra Debug ASan run not finished; l5_motion
  ASan heap-buffer-overflow motion.cpp:177 unresolved. Not yet ASan-run:
  l2, l6, l16-l19, cli.
  **Fifth ASan batch 2026-12-25: l5_motion green.** Debug ASan full suite:
  235/235 test cases, 102,074 assertions, exit 0; Release l5_motion passes
  (22.76 s). All fixes are test-fixture bounds/preconditions (no l5
  production change):
  - `test_me_drivers.cpp` hmeLevel2: the 128x128 fixture placed the picture
    origin with a 32-pixel border, but hmeLevel2's pad is the constant 63
    (the rp.border 32 is a decoy). At org=(0,0), l1=(-40,-40) the read began
    at yBuffer-63 rows (ASan heap-buffer-overflow motion.cpp:177). The buffer
    origin is now at 63 rows/cols (kBufPad=63), keeping rp.border=32.
  - `test_me_drivers.cpp` hmeB64: the third call (zz-init enabled) passed
    org=(192,192) over PrehmeFixture's 64x64 reference planes, so getZzSad
    read past the plane (ASan at motion.cpp:223 via motion_search.cpp:870).
    That call now uses the picture origin (0,0); the zz value is still
    non-zero as asserted.
  - `test_p2search_golden.cpp`: g4c_slc2 and g4c_slcf goldens include rows
    outside the first-level caller invariants asserted in
    secondLevelCheckV2/V2fast (bestMv must lie on the diagonal/axis);
    Debug skips only those rows (Release still runs all 16/20). g4c_tlcf
    cannot pre-screen without duplicating firstLevelCheckFast's outputs, so
    its golden loop is NDEBUG-only; Debug still checks the remaining golden
    suites.
  After batch 5 still open: l4_intra Debug ASan run did not finish. Not yet
  ASan-run: l2, l6, l16-l19, cli.
  **Sixth ASan batch 2026-12-25 (l16_rdo in progress).** Debug ASan l16 is not
  yet green; the full run now reaches the MV cost-table test after fixing the
  following, all committed together with Release l16 green (457/457, 1.17 s):
  - **Production fix** `md_inject.cpp:1132` compound global-motion branch:
    av1RefFrameType carries the port's int32 twin but rf is
    MvReferenceFrame[2] (int8_t[2]); casting it to const int32_t* made rf[1]
    a 4-byte read one byte into a 2-byte object (ASan stack-buffer-overflow
    at md_slices2.cpp:934). Widened to rfInt[2] like all other callers.
  - `test_md_inject.cpp`: uninitialized `InjNsWalls walls` gave garbage
    function-pointer call at md_inject.cpp:80 (value-initialized); uniform CDF
    fixture wrote nsymbs probabilities plus a trailing terminal (valid row is
    nsymbs slots with terminal in the last; getSyntaxRateFromCdf then indexed
    invMap[16] past av1ExtTxInv, ASan rate_est.cpp:805); expected cost2/cost16
    updated from the 17-slot values 810/2093 to the half/16th cuts 512/2048;
    I-frame intrabc check now reads intrabcFacBits (intraInterFacBits is
    correctly poison); huge CDF/table locals moved to static storage after an
    ASan stack-overflow.
  - `test_inter_ctx.cpp`: skip compound modes with rf1=-1 (gm[-1] was indexed
    by both oracle and predicate).
  - `test_inter_search.cpp`: the oracle's mv-cost branch now applies the same
    [-MV_UPP, MV_UPP] clamp as production mvBitCost (corrupted-MV fixture
    otherwise read far past the cost row).
  - `test_md_slices.cpp`: isMeDataPresent fixture enlarged to 7 candidates for
    totalCounts[3]=3 at meCandOffset=4.
  - `test_mode_config.cpp`: full 128-wide TPL SB starts at x=0 on the 128-wide
    aligned grid; using x=64 indexed the 8x8 cell buffer at columns 4..11.
  - `test_rate_est.cpp`: valid eob range ends at 1024 (eob 1025 makes eob_pt
    12, past eob_cost[2][11]); filter-intra loops/fixtures use modes 0..4 plus
    the FILTER_INTRA_MODES=5 sentinel (7 indexed fimodeToIntradir[5]).
  - Open next: Debug ASan stops at test_rate_est.cpp:3785 ->
    buildNmvCostTable -> buildNmvComponentCostTable -> getSyntaxRateFromCdf
    write at rate_est.cpp:807 (stack fixture still has a bad MV CDF row).
  **Batch 6 correction (2026-12-25, batch 7):** l16's CDF rows follow the
  reference CDF_SIZE(n)=n+1 shape (n probabilities + terminal at cdf[n]) and
  getSyntaxRateFromCdf writes n+1 costs; several l16 contexts deliberately
  capture the reference's one-past writes/reads (e.g. intrabc terminator
  landing in intraInterFacBits[0][0], av1ExtTxInv[16], sign_cost[2]). The
  batch-6 fillUniformCdf change to n-slot rows and the 512/2048 expectations
  are therefore reversed for Release (NDEBUG): Release uses CDF_SIZE-shaped
  rows, cost2/cost16 810/2093, and the original I-frame intrabc layout-UB
  assertion. Only Debug/ASan keeps the shortened n-slot rows to avoid the
  reference UB. Likewise test_rate_est fillValid uses CDF_SIZE rows in
  Release and n-slot rows in Debug. Golden tests that pin the reference
  layout UB (sr_ctx, sr_inter, ic_ctx, P2-12c, mv_ctx, icf_*) skip only in
  Debug/ASan via skipLayoutUbGoldenInDebug(); Release still runs all of them.
  Open next in Debug ASan: test_update_part_stats.cpp:124 updateCdf
  stack-buffer-overflow (frame top/left/part/ref overlap report), and a
  Debug-only mismatch in test_md_slices2 setTunedBlkLambda (fullLambdaMd[0]
  6000 vs 3000, fastLambdaMd[1] 2400 vs 1200).
  **Eighth ASan batch 2026-12-25: l16_rdo green.** Debug ASan full suite:
  457/457 test cases, 7,398,610 assertions, exit 0. The two remaining
  batch-7 findings were test fixtures:
  - `test_update_part_stats.cpp` loops bs=3..BLOCK_SIZES_ALL while the
    reference asserts square log2 sizes and bsl >= 0; later non-square enums
    (BLOCK_4X16, BLOCK_16X4, 8X32, 32X8, 16X64, 64X16) gave negative bsl and
    partition_cdf[-n] (ASan stack-buffer-overflow in updateCdf at :1958). The
    loop now skips blockSizeWide != blockSizeHigh, covering only square
    8x8..128x128.
  - `test_md_slices2.cpp` SbLambdaPcs fixtures were uninitialized;
    blkLambdaTuning randomly non-zero in Debug made aomAv1SetSsimRdmult scale
    the previous ctx lambdas (2000*3=6000) instead of the pic lambdas
    (1000*3=3000). The three fixtures are value-initialized.
  The Debug build early-returns from six layout-UB golden groups noted in
  batch 7; Release runs them all. Still open: l4_intra Debug ASan did not
  finish. Not yet ASan-run: l2, l6, l17, l18, l19, cli.
  **Ninth ASan batch 2026-12-25 (l17_inter in progress).** Debug ASan l17
  first tripped the reference's getConvParamsNoRound Debug assert
  (!(doAverage && !isCompound)) because the test's grid passed doAverage=1
  for single-ref cells. The test now uses the allowed pair (single -> 0,
  compound -> 1), still covering both arms plus the explicit doAverage=0
  path. Full Debug ASan l17 is still not green: after earlier tests it aborts
  at highbdConvolveYsr's round0+round1 assert (inter_prediction.cpp:1747),
  while the compound dispatcher test alone and the whole four-test
  inter_prediction dispatcher group pass. Open next: identify the
  state-dependent trigger; l17 is not ASan-green yet.
  **Tenth ASan batch 2026-12-25: l17_inter green.** Debug ASan full suite:
  201/201 cases, 165,833 assertions, exit 0. Correction to batch 9: the
  trigger was not state-dependent. Prefix binary search localized the abort
  to test 79, highbd_convolve_y_sr's fourth config (w=5,h=4):
  round0=4, round1=7 (sum 11) violates highbdConvolveYsr's assert
  (round0+round1 <= filterBits+1 or == 2*filterBits, filterBits=7); the
  kernel ignores the pair and hardwires FILTER_BITS, so the fixture now uses
  the valid 7+7 pair. The other three y_sr configs already used 7+7.
  Remaining ASan scope: l4_intra (unfinished); l2, l6, l18, l19, cli not yet
  run.
  **Eleventh ASan batch 2026-12-25: l18_picmgmt green.** Debug ASan full
  suite: 151/151 cases, 1,411,201 assertions, exit 0. Three independent
  test-fixture defects were exposed; production code was untouched:
  (1) copySequenceControlSet's deep-copy fixture declared sbSize=128 with
  pictureWidthInSb=3, so copySbGeoms read 6 bytes past a 12-byte allocation
  (ASan heap-buffer-overflow at picmgmt.cpp:413 from test_picmgmt.cpp:334);
  fixed to pictureWidthInSb=2 (the 2x1 grid of a 130x64 picture at sbSize=128)
  and asserted the copied value.
  (2) overlayBufferHeaderUpdate's fixture width 67 gave yStride 134, tripping
  assert(yStride % 8 == 0) at picmgmt.cpp:812; changed to
  maxInputLumaWidth=64 and asserted maxWidth 64 on both twins.
  (3) the SRM fifo push/pop/peek test kept Wrapper* into a vector that
  reallocated; ASan reported heap-use-after-free WRITE in fifoPushBack
  (srm.cpp:17, test_srm.cpp:50); added pool.reserve(3).
  Two traversal fixtures also grew their node arrays to the full enumerated
  tree sizes (1344 = 4*(4+16+64+256); 1365 = 1+4+16+64+256+1024) and dropped
  stale Debug fprintf noise. Release l18_picmgmt: 151/151 cases, 1,411,201
  assertions, exit 0. Full Release CTest: 22/23, only the intentionally red
  l19_encoder failed, 380.17 s. GATE: 442 lines, 920,805 B, diff 0 against
  expected_primitives.txt. Remaining ASan scope: l4_intra (unfinished);
  l2, l6, l19, cli not yet run.
  **Twelfth ASan batch 2026-12-25: l6_pipeline green.** Debug ASan full suite:
  561/561 cases, 1,009,144 assertions, exit 0. Release l6_pipeline full suite:
  561/561 cases, 1,009,144 assertions, exit 0; Release l2_gpurt: 7/7 cases,
  19 assertions, exit 0. All changes are test fixtures; no production file
  changed. Fixture fixes: coding_loop_driver's reused dummy sb now holds
  EcBlk blks[8] across the five updateB appends; coding_loop_golden skips
  tile rows/cols whose start is at or beyond mi_rows/mi_cols
  (test_coding_loop_golden.cpp:124, :142); the sparse-x PME search buffer is
  ref[8*32] (test_coding_loop_helpers.cpp:1140); the D45/angle-delta intra
  fixtures use a 72x72 recon NA (test_intra_txs.cpp:831, :890); md_core skips
  asymmetric 8x8 partitionRateCost rows (test_md_core.cpp:2956) and pads
  cflTemp to 32*32 (test_md_core.cpp:4651); md_core_golden skips the three
  asymmetric 8x8 golden prc rows 2, 7, 22 and checks 37 rows
  (test_md_core_golden.cpp:177, :195, :197); the Pd0 rig uses a padded
  stride-66 source with its origin at row 0 (test_md_encode_block.cpp:723,
  :724, :725, :767); partition-tree neighbor arrays are 128 bytes
  (test_p3_9b_partition_tree.cpp:387); pd_helpers' ld_reduce oracle loops
  over both exclusive masks 0..2 and the odd-dim CFL neighbor test uses a
  9*11 luma fixture; the CS4 pipeline fixture uses the 2x2 amvp chroma
  predicate and encodes the supported 8x8 chroma owner, with 4x4 luma-only
  coverage via encodeFrameAuto4x4Q and the unsupported lumaB=4 case removed
  (test_pipeline.cpp:5542, :5913, :6008); the TPL tests now carry the full
  64-cell 8x8 synth grid with alignedWidth 64 and miRows/miCols 16
  (test_src_ops.cpp:460, :475, :499, :515; src_ops.cpp:210-219, :241-247,
  :265-272). GATE: 442 lines, 920,805 B, diff 0, SHA-256
  8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B.
  cite_check: 3917 total, 3898 resolved in-tree, 0 out-of-range, 19
  unresolved external. Remaining ASan scope: l4_intra (unfinished); l19_encoder
  (intentionally red WIP); cli.
  **Thirteenth ASan batch 2026-12-25: R10 CDF carry fix; Debug ASan CLI
  green.** The full Debug ASan CLI run exposed an uninitialized-CDF crash in
  the existing R10 restoration test (two-frame 64x64, --gop 2 --restoration
  --recon): the pre-fix trace ended in [bad enter cdf] / [bad enter boolEq] /
  [ec underflow] and xmemory(219) "invalid argument" during
  lowDelayPDestroy. Root cause: the keyframe restoration branch in
  lowDelayPEncodeFrame emitted pass 2 into the local EcFrameContext fc2 but
  never copied it back to the encoder's carried enc->cdf; the following P
  frame calls encodeFrameInterQ with keepCdfState=true and read the stale
  (uninitialized) member CDF. Fix: one copy, enc->cdf = fc2, after w = w2
  (src/l19_encoder/forced_inter_driver.cpp). No test changed: R10 is RED
  before the fix and GREEN after it. Debug ASan av1_cli_tests: 33/33 cases,
  947,159 assertions, exit 0, no ASan report. Release av1_cli_tests: 33/33
  cases, 947,159 assertions, exit 0. Release l4_intra: 1/1 Passed, 265.94 s.
  Debug ASan l4_intra: 1/1 Passed, 150/150 cases, 699 assertions, exit 0,
  1352.25 s. GATE: 442
  lines, 920,805 B, diff 0, SHA-256
  8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B.
  cite_check: 3928 total, 3909 resolved in-tree, 0 out-of-range, 19
  unresolved external. Remaining ASan scope: l19_encoder (intentionally red
  WIP).
  **Fourteenth ASan batch 2026-12-25: final Release and Debug ASan
  re-verification at ecfe550 (no code change).** Full Release CTest at HEAD
  ecfe550: 22/23 passed in 382.08 s; the only failure is the intentionally
  red l19_encoder P-frame restoration case
  (test_restore_low_delay.cpp:110, CHECK(onP1.size() == 42) observed 32; the
  named keyframe-only emission deviation, not a crash). Debug ASan
  l2_gpurt: 1/1 Passed, 7/7 cases, 19/19 assertions, 2.83 s. Debug ASan
  l6_pipeline: 1/1 Passed, 387.06 s (the 561-case / 1,009,144-assertion
  fixture set is unchanged from the twelfth batch). GATE at ecfe550: 442
  lines, 920,805 B, diff 0, SHA-256
  8F022E8299AD00F188E6A7AE0E607AE0D27355380EB7E7C7D11D872380AB7C2B. ASan
  scope is now complete except the intentionally red l19_encoder target.
- The FI DC-deciding fixture (LANDED, FI1 - test_pipeline.cpp:5507; the D2
  policy stays parked, the override is test-only, the gate did not move)
- **LANDED 2026-09-28 at `5ce0224` - the chroma bottom-left FIX. c8 is
  content-1:1 on all three planes; c4 retains a SECOND, V-only defect, and
  that is the finding, not a failed prediction.** Every number below is read
  off one run, not transcribed from a commit message.
  **RUN:** ctest `-C Release` **9/9 passed, 270.41 s** at `5ce0224`.
  **GATE:** **421/421 lines, diff 0, `expected_primitives.txt` 884,953 B**
  (0 CR, 0 non-ASCII), byte-identical to the generator output. **Regen: 13
  gate lines changed, ALL chroma-side** - `ecs4{4,8}_{bytes,modes,eobs,
  coeffs,recon_u,recon_v}` plus `tu_color4` 201 -> 198 B and `tu_color8`
  139 -> 137 B. `ecs44_recon_y` and `ecs48_recon_y` changed in **0** lines,
  and no `ecs416_*` or `ecs432_*` line changed at all.
  **PREDICTIONS, read off the run:**

  | prediction | measured | verdict |
  |---|---|---|
  | c8 U 165 -> 0 divergent | c8 U 1024/1024 content-1:1 | HELD |
  | c8 V 205 -> 0 divergent | c8 V 1024/1024 content-1:1 | HELD |
  | c4 U 244 -> 0 divergent | c4 U 1024/1024 content-1:1 | HELD |
  | c4 V 287 -> 0 divergent | c4 V **43/1024 diverge, first at 647** | **DID NOT HOLD - the finding** |
  | 0 divergent on all 3 planes, both | c8 yes; **c4 no, V only** | partial |
  | `tu_color16` / `tu_color32` byte-identical | 133 B / 165 B, unchanged | HELD, and derived not forecast |
  | luma gate lines unchanged | `ecs44_recon_y` / `ecs48_recon_y` 0 changed lines | HELD |

  **THE c4 RESIDUAL, in full, because the summary line would bury it.** Y is
  4096/4096 exact and U is 1024/1024 exact; **V diverges on 43 of 1024
  bytes, first at 647**, across exactly four 4x4 UV leaves - leaf 41 (row 5,
  col 1) 8 bytes, leaf 42 (row 5, col 2) 16, leaf 48 (row 6, col 0) 3, leaf
  56 (row 7, col 0) 16. Recomputed from the decoded plane against
    `ecs44_recon_v`, not read from a commit. **The per-leaf counts are 8, 16,
    3, 16 - three of the four are PARTIAL, not whole-leaf.** A whole-TU
    mispredict would give 16 on all four; a partial pattern points at the
    gather's extent or the Z-order predicate rather than at a whole block being
    predicted wrong. That is the next diagnostic, and it is NOT yet run.
    **This is filed as the finding per MUST SAY OUT LOUD #2, not as a caveat and
    not by rounding the conformance to "3 of 4".** The brief's `1` and `2` for
    c4 did not follow, and the mechanism is therefore not the whole story at
      c4 - which is exactly what the brief said would happen, and exactly the
    case in which the expectation must NOT be adjusted to match.

    **THE SHAPE BOUND ON c4's RESIDUAL - a bound on what the mechanism must
    look like, NOT a mechanism, and deliberately not reconciled with anything
    yet.** Re-measured 2026-09-28 by decoding
    `structural_keyframe_color4.obu` and differencing the V plane against
    `ecs44_recon_v` (43 differing bytes, first at 647):

      leaf 41 (UV r5,c1)   8 of 16 bytes
      leaf 42 (UV r5,c2)  16 of 16
      leaf 48 (UV r6,c0)   3 of 16
      leaf 56 (UV r7,c0)  16 of 16

    The arithmetic bound, and it needs no theory to hold: c4's UV plane is
    32x32 with `uvB = 32/8 = 4`, so **every leaf is a 4x4 block of 16
    bytes** (`ecs44_modes` is 192 tokens = 64 leaves at 3 per leaf, grid 8).
    A whole-block mispredict on all four leaves would therefore be
    **4 x 16 = 64 bytes**. Measured is **43**, so **at least three of the
    four leaves are PARTIALLY wrong** and at least one is wholly wrong. That
    is the whole content of the bound: the residual is not four independently
    mispredicted blocks.

    WHAT IT CONSTRAINS, stated as constraints and nothing more: whatever
    accounts for c4's V residual must be capable of affecting a PROPER
    SUBSET of one 4x4 block's 16 bytes, and of leaving a neighbouring 4x4
    block wholly correct. A mechanism that predicts a block all-or-nothing
    cannot produce this shape. That is consistent with a wrong gather EXTENT
    (wrong pixel count, or the right pixels in the wrong place) or with a
    wrong Z-order predicate, and it is also consistent with several other
    causes - which is exactly why this is filed as a bound and not as a
    mechanism. **The next diagnostic has not been run and no cause is
    asserted here.**

    **AND ONE RECONCILIATION IS RECORDED AS NOT REPRODUCING, rather than
    written as fact.** A briefing proposed that this shape is "not
    reconcilable with the sites the 8 bounded bottom-left literals account
    for, those being 4x4 and 8x4 chroma in the 4:2:0 walk, with leaf 56's V
    being 8x8". Against the tree as it stands: **`8x4` is not a size this
    walk produces** - every UV block in it is square, `uvB = lumaB/2` - and
    **leaf 56 is a 4x4 block, not 8x8**: it is UV (row 7, col 0) on the 8x8
    grid, so it holds 16 bytes, and all 16 of them differ. I also could not
    reproduce a count of 8: at c4 the bounded leaves are 2 (D203 AND
    below-left available), which is 4 gather sites across the U and V planes
    and 16 gathered pixels. So the claim is recorded here as UNVERIFIED
    rather than as the explanation, because the one part of it that the tree
    does check - leaf 56's geometry - is contradicted. If someone holds the
    actual derivation, it needs to be re-derived against the tree before it
    is allowed to explain anything; until then the shape bound stands alone,
    which is the same discipline as BOUNDED versus INERT: a
    measurement-derived constraint kept separate from the claim it constrains.

- **RT19/RT20 + RT21 LANDED at `927e697` - the c4 V 43-byte divergence is
  ROOT-CAUSED and FIXED, and color conformance is CLOSED 4/4.** RT18's
  negative result eliminated the shared path without naming a cause; the
  RT19/RT20 measurement arc named it, and RT21 fixed it. Every number below
  is read off commit `927e697`'s message and re-measured 2026-11-01, not
  transcribed from a brief.
  **RT19/RT20, the measurement arc in its final form.** The c4 V 43-byte
  divergence was root-caused to the chroma walk's above-right gather having
  NO Z-order availability check. At c4, leaf 41's owner block walks one
  step LATER than the leaf itself (zpos 36 vs 35), so the gather read zeros
  from the zero-initialised `cabove[65]` (composition.c:6609); the builder
  - verified 1:1 with the reference's repetition fill at intra.cpp:603-607
  - faithfully predicted 0 from the count it was given. The committed
  coefficients were proven generated against that zero edge (forward
  probe, bit-identical, eob 16), and the correctly-fed control encodes to
  all-zero coefficients (eob 0). ATTRIBUTION: the five-prediction
  derivation was run by an autoswarm child agent (Judge, glm-5.3-flash);
  P1-P5 all held.
  **RT21, the fix (`927e697`).** `topRightPx` - the ABOVE-RIGHT twin of
  bottomLeftPx, the same shape with the diagonal on the other corner
  (DECLARED pipeline.h:255 beside bottomLeftPx's pipeline.h:246; DEFINED
  pipeline.cpp:2480-2484 beside :2469-2473) - wired at the l6 builder site
  (pipeline.cpp:2073) where ONE count is consumed at BOTH the cAbove
  gather bound (:2113) and the buildIntraPredictorsUv argument (:2142), so
  the two cannot disagree; the generator mirror is `cNTr`
  (composition.c:6595-6596), likewise ONE fact consumed at the gather
  bound (:6613) and the builder call (:6733) - the two were previously the
  same structural expression written twice inline, and correcting only one
  would have re-created the bug through the back door. The chroma D2
  DECISION site (pipeline.cpp:2001) is deliberately untouched: the judge's
  scope is the builder's prediction surface.
  **REGEN (chroma-only).** 421/421 lines, 884,953 -> 884,851 B (0 CR, 0
  non-ASCII). FIVE moved lines, ALL chroma-side: ecs44_bytes 176 -> 161;
  ecs44_eobs (3 V triples: b41[2] 16 -> 0 THE fix; b48[2] and b49[2] 1 ->
  0 cascade); ecs44_coeffs (14 of 6144 values, V-side); ecs44_recon_v (43
  of 1024 bytes); tu_color4. ecs44_recon_v's moved positions are EXACTLY
  the 43 divergent V bytes the CS7 entry above records (leaf 41: 8, leaf
  42: 16, leaf 48: 3, leaf 56: 16) and every moved value goes to 255 -
  the fix corrects exactly the divergent bytes and nothing else.
  ecs44_recon_u: 0 bytes. Every ecs48_*/ecs416_*/ecs432_*/ecs2*_* line: 0.
  All modes lines: 0 (the decision sites are untouched, confirmed by the
  gate itself). color4 198 -> 183 B; color8 137 B / color16 133 B /
  color32 165 B byte-identical.
  **VERIFY, as committed and re-measured.** Suite ctest -C Release 9/9
  passed, 0 failed (the RT21 fix run 272.42 s; a judge re-run 267.47 s;
  re-measured 2026-11-01: 9/9, 278.85 s wall). GATE rebuilt and
  byte-identical to the committed regenerated file (Compare-Object
  0 lines, 884,851 B). Decoders: all four color artifacts now CONTENT 1:1
  on Y, U and V via tools/verify_decode4.ps1 (exit 0 each; re-run
  2026-11-01), with libaom-av1 and libdav1d byte-identical on all four -
  re-measured 2026-11-01: twelve planes, 0 divergent bytes each.
  **PARKED FINDING (exactly this name): the luma nTr at
  composition.c:6264 has the same structural-only gap, measured LIVE but
  UNCONSUMED.** The luma walk's above-right gather is structural-only
  (`hasTop && bx + 1 < grid`, :6264) with no Z-order check, and the same
  violating-leaf class exists there: 8 c4 + 2 c8 leaves. It is UNCONSUMED:
  no decided luma mode reads the stretch, the committed Y planes are
  content-1:1, and applying the rule shifts the D2 argmin (SMOOTH -> D45
  at 10 leaves), moving 13 gate lines. Parked, bounded by measurement,
  NOT fixed; opening it is a judge decision because it changes emitted
  luma content.

- The chroma bottom-left FIX (SPEC, retained below as the record of what the
  slice was built against). **This entry is the brief. If you are
  reconstructing the task from this repo rather than from whoever handed it
  to you, THIS is the spec - read it before slicing.**

  **State (measured, not inferred).** CS7 phases (a)/(b)/(c)/(c2) CONFIRMED
  the mechanism at BOTH c8 and c4: our gathered left columns match dav1d's
  as a bit-exact reversal, so only the EXTENSION diverges. The c16 control
  passed because dav1d's UNSET branch and ours are the SAME RULE, not the
  same accident: dav1d does `pixel_set(left - sz, left[0], sz)`
  (ipred_prepare_tmpl.c:157), and by :138 `left[0]` is the bottom-most
  left-column entry, i.e. a repeat of the LAST AVAILABLE EDGE SAMPLE -
  which is what our `cleft[S-1]` memset does. The 64 observed at c16 was
  one instance of that rule, not a corner special case, so the agreement
  is structural across content and geometry, not a flat-region
  coincidence.

  **THE FIX, mechanically.** Two sites, no new condition, no signature
  change, no threading:
  (1) the generator CS4 chroma gather in `tools/golden_gen/composition.c`:
      `cleft[S + j] = the byte at (uv_x - 1, uv_y + S + j)`, gated on the
      availability the caller supplies;
    (2) the l6 UV chain: the CS4 walk's chroma call site,
        pipeline.cpp:2093 - which at the time of this brief was a literal `0`
        in the `nBottomLeftPx` position of the builder call at :2090, and is
        now a `bottomLeftPx` call, LANDED in 5ce0224. The luma side was
        already done and is the shape it copied: the RULE is the named
        function `pipeline::bottomLeftPx`
        (DEFINED pipeline.cpp:2459-2463, DECLARED pipeline.h:246), the luma
        CALL SITE is pipeline.cpp:1884, the CHROMA call site CS7 changed is
        pipeline.cpp:2093, and the luma gather is pipeline.cpp:1892-1894
        (RT10b). DO NOT ALSO "FIX" pipeline.cpp:2182 - that is
        `encodeFrameReconChroma16x16`, one of the four standalone 16x16-UV
        compositions, whose grid is `src.width()/16 x src.height()/16`
        (pipeline.cpp:2170-2171), so on the committed 16x16 UV fixture the
        grid is 1, no below-left neighbour exists, and its `nBottomLeftPx = 0`
        is CORRECT BY GEOMETRY rather than by omission. Sibling calls :2266,
        :2321, :2394, same fixed shape. :2182 becomes a real hole only if a
        caller passes a UV plane larger than one block; no committed caller
        does, so the fix should leave it alone or put the rule behind the same
        guard rather than special-casing the literal.
  The builder keeps ownership of the USE predicate (the RT10b policy): the
  caller supplies AVAILABILITY only, because `build_intra_predictors`
  mutates one variable in sequence (seed from NEED_BOTTOMLEFT, force 0 for
  filter-intra, then OVERWRITE with `is_dr_mode && p_angle > 180`) and
  duplicating that predicate at the call site is the trap RT10b already
  paid for once.

  **SLICE 1 OPENS WITH THE INVARIANCE TEST, AND THAT CONSTRAINT IS THE
  POINT.** The per-geometry gather count must be DERIVED MECHANICALLY from
  the zpos map and the committed gate modes - **never hand-transcribe a leaf
  count, and never type 64 expected values into a test.** Concretely, for
  each geometry S in {4, 8, 16, 32} the test must:
    - rebuild `zord` / `zPos` from the Z-order construction
      (`zorderLeaves`, pipeline.cpp:1772-1782; the inverse map at
      pipeline.cpp:1851-1852) rather than hardcoding a Z-order;
    - read the chroma-referenced leaves out of the committed gate line
      `ecs4S_modes` (three values per leaf - luma, U, V; `-1` is the
      generator's non-referenced sentinel, per the ecs4 gate note in
      composition.c:6113), rather than assuming the leaf set;
      - apply the SAME gate rule the implementation uses - i.e. CALL
        `pipeline::bottomLeftPx` itself (pipeline.cpp:2459-2463), which is the
        whole point of the be67d6f extraction: the expectation is produced by
        the same named rule the code runs, not by a second transcription of
        the expression. To keep the test from being tautological, ALSO
        restate the rule INDEPENDENTLY as
        (`bx > 0 && by + 1 < grid && zPos[(by+1)*grid + (bx-1)] < zPos[b]`)
        and assert the two agree per leaf;
      - assert the implementation's gathered-pixel total equals that derived
        value, per geometry and per plane.
  **KNOWN FIXTURE LIMIT, state it rather than discover it as a surprise:**
  the `-1` sentinel does NOT occur in any committed ecs4 gate line. In all
  four, `bwMi = lumaB/4` is even (uvB 4/8/16/32 -> lumaB 8/16/32/64 ->
  bwMi 2/4/8/16), so the `!(bwMi & 0x01)` disjunct of the chroma-ownership
  rule (pipeline.cpp:1860-1861) is unconditionally true and EVERY leaf is
  chroma-referenced. Consequences, both real: (a) in these fixtures the
  modes line is a CROSS-CHECK on the leaf set, not a filter over it, so
  the derivation must still read it rather than assume all-referenced -
  the two agree today and would stop agreeing the moment lumaB became odd;
  and (b) the non-referenced branch is UNTESTED by these fixtures. Do not
  claim it covered. If the fix touches that branch, it needs its own
  fixture, and the weak-fixture rule applies to it like any other.
  **SECOND, INDEPENDENT LIMIT - the non-vacuity guard must be
  geometry-aware, and a uniform `require(wantTotal > 0)` is WRONG.** The
  rule fires only at grid >= 4 (see the derivation table under MUST SAY OUT
  LOUD #2), so at S=16 (grid 2) and S=32 (grid 1) the correct total is
  ZERO and a blanket positivity assertion is red for a structural reason,
  not a product reason. Scope the guard: require `wantTotal > 0` for S in
  {4, 8} (where it is 8 and 8), and for S in {16, 32} require
  `wantTotal == 0` TOGETHER WITH the structural reason asserted too - e.g.
  that `availLeaves == 0` because grid <= 2 admits no below-left leaf that
  precedes its depender in the visit order. Asserting the zero WITHOUT the
  reason re-introduces exactly the problem this entry exists to prevent: a
  green test that would stay green if the rule were broken at those two
  geometries. The zero is a claim; make the test state why it is true.
  WHY THIS IS A CONSTRAINT AND NOT A NICKEL: a hand-written leaf count is
  indistinguishable from a correct one to the reader, it survives every
  future change to the zpos map by continuing to assert a stale number, and
  the suite stays GREEN on a wrong expectation. That is the same failure
  family as the lesson-register's coincidence-passing fixtures (FS5a) and the
  weak-fixture rule, applied to a DESIGN CONSTRAINT rather than to a
  measurement - and the mitigation is identical: put the constraint where
  the next reader will actually look, which is why it lives here and not
  only in a session exchange. If the derivation proves awkward, fix the
  derivation's ergonomics; do NOT fall back to literals.

  **MUST SAY OUT LOUD #1 - the `y + th >= h` equivalence.** The fix's diff
  will contain no `y + th >= h`, and the next reader will diff our code
  against dav1d, see the absence, and assume a bug. It is not missing; it
  is IMPLIED. dav1d gates the bottom-left extension on
  `have_bottomleft = (!have_left || y + th >= h) ? 0 : ...` and additionally
  clamps with `imin(sz, (h - y - th) << 2)`. DERIVATION: for a WHOLE-LEAF
  block in a LEAF-ALIGNED frame, "touches the plane bottom" is equivalent to
    "the leaf is on the last row", which is equivalent to our `by + 1 < grid`
    being false - and that is already carried by the rule at
    pipeline.cpp:2459-2463, in its `by + 1 >= grid` early return
    (pipeline.cpp:2460). So both of
  dav1d's terms are already satisfied and the fix adds no condition. THE
  ONE ASSUMPTION THAT WOULD MAKE IT LIVE: a frame whose dimensions are not
  leaf-aligned, or a partial block. Our walk produces neither - every
  geometry is `width / lumaB` blocks exactly - so the equivalence is
  structural here, not fixture-dependent. Also note the Plane is padded
  (stride = width + 2*padding, rows = height + 2*padding), so a
  hypothetical overrun would be a padded READ rather than a memory-safety
  violation; this was never an emergency and no artifact was ever at risk.
  State this equivalence explicitly in the fix commit even though the diff
  does not require it - that is the whole reason it is written down.

    **MUST SAY OUT LOUD #2 - the falsifier is the finding.** Predictions,
    to be TESTED and not assumed: c8 U 165 -> 0 divergent leaves and V 205 ->
    0; c4 U 244 -> 0 and V 287 -> 0; the per-plane map at 0 divergent leaves
    on all three planes for both; `tu_color16` and `tu_color32` byte-identical;
    the luma gate lines unchanged. **If c4 does not follow, that IS the
    finding - report it; do NOT adjust the expectation.** A prediction that
    gets quietly edited to match its result has produced zero information
    while looking exactly like a passing test, and a hand-tuned expectation is
    the one outcome this whole entry exists to prevent.

    **THE STRUCTURAL BOUND, derived from the Z-order alone - so it needs
    no fixture to establish, and only four committed fixtures sample it.**
    `nAvail` = the number of leaves whose below-left neighbour both EXISTS and
    precedes them in the decode_partition visit order. It is a pure function
    of the grid, obtained by enumerating `zorderLeaves` for that grid and
    counting `bx > 0 && by+1 < grid && zPos[(by+1)*grid+(bx-1)] < zPos[b]`.
    Measured 2026-09-28 by that enumeration, with no reference to any gate
    line:

    | grid | leaves | nAvail | state |
    |---|---|---|---|
    | 1 | 1 | 0 | INERT |
    | 2 | 4 | 0 | INERT |
    | 4 | 16 | 2 | BOUNDED |
    | 8 | 64 | 14 | BOUNDED |
    | 16 | 256 | 70 | BOUNDED |
    | 32 | 1024 | 310 | BOUNDED |

    NO CLOSED FORM IS CLAIMED. Six measured points, and the enumeration is
    cheap enough that a wider configuration space should be enumerated rather
    than fitted - do not extrapolate the table.

    **THE CROSS-CHECK that makes the table trustworthy rather than merely
    plausible: grid 8 -> 14 and grid 4 -> 2 are exactly the `nAvail` values
    the committed chroma fixtures report.** The CS4 invariance test prints
    them on success (`RT11 derive S=4 ... nAvail=14`, `S=8 ... nAvail=2`), and
    they were independently derived here from the Z-order with no reference
    to that test. Two derivations, same two numbers. That is the property
    worth having: the table PREDICTS the fixtures rather than being read off
    them, which is what makes it safe to apply to a grid no fixture covers.

    **BOUNDED versus INERT, in those words, because the difference is the
    whole point.** A grid configuration is BOUNDED when the rule CAN fire
    and its total is finite and non-zero - grid >= 4, so nAvail is 2 at grid
    4 and grows. A grid configuration is INERT when the rule CANNOT fire at
    all, so there is nothing to bound and no total to predict - grid <= 2.
    An INERT configuration is not a configuration with a zero bound; it is a
    configuration where the question does not arise, because no leaf has an
    available below-left. Reporting "0" for an inert grid and "0" for a
    bounded grid that happens to gather nothing would conflate a structural
    fact with a content-dependent one.

    **16-CLOSED / 8-BOUNDED, the accounting, with the shorthand unpacked
    because it is not self-explanatory.** "16" and "8" denote the UV BLOCK
    SIZE, and the grid follows from the plane: the bcf fixtures compose over
    a 32x32 UV plane, so 16x16 UV blocks give grid 32/16 = 2 (CLOSED, nAvail
    0) and 8x8 UV blocks give grid 32/8 = 4 (BOUNDED, nAvail 2).

    **AND THE GRID-CONFIGURATION CAVEAT, which is the trap: a bound is a
    statement about a GRID CONFIGURATION, not about a committed fixture, and
    the grid is a function of BOTH the block size and the plane size.** The
    16/8 shorthand above is valid ONLY because the bcf plane is 32x32. The
    same 16x16 UV block on a 64x64 UV plane would be grid 4 and BOUNDED, not
    CLOSED. So "16-closed" is not a fact about 16x16 blocks in general; it is
    a fact about 16x16 blocks on this plane. Anyone reusing the shorthand on
    a different plane, or reading it as a claim about what a committed .obu
    contains, will get it wrong. What a FIXTURE contributes is only the
    per-leaf MODE filter on top of the bound - never the bound itself.

    **FORMAT TRAP, `bcf16_modes` is not an `ecs4` line - two differences,
    both silent.** In `tools/golden_gen/expected_primitives.txt:187` the line
    is `bcf16_modes: 1 7 2 2` - note the COLON after the name, where the
    ecs4 lines use a bare SPACE (`ecs44_modes 1 1 1 7 7 7 ...`). And the
    ARITY differs: bcf16 is ONE value per leaf, ecs4 is THREE (luma, U, V).
    So a parser written for the ecs4 shape mis-reads bcf16 twice over - the
    colon breaks a space-split, and the three-per-leaf assumption is wrong by
    a factor of three. The `1 7 2 2` are the per-leaf modes of the 2x2 grid
    = 4 leaves (src/l6_pipeline/tests/test_pipeline.cpp:4544, which declares
    `goldenModes[4] = {1, 7, 2, 2}` against a 32x32 UV plane). **AND THE
    GRID-2 REASON, which is why this fixture is the closed case and not a
    live one:** bcf16 is grid 2, and at grid 2 the decode_partition DFS
    visit order coincides with raster order, so leaf (0,1)'s below-left leaf
    (1,0) is always visited AFTER it and can never see reconstructed data.
      A reader who assumes bcf16 exercises the gather will write a test that
      passes without the gather running.

    **THE c16/c32 HALF IS ALREADY DERIVED, NOT A HOPE - do not report it as
    "a prediction that held".** Measured 2026-09-27 from the committed gate
    lines, by rebuilding the Z-order and applying the rule at
    pipeline.cpp:2459-2463: the bottom-left rule fires ONLY at grid >= 4. The
    table above extends that statement to every grid; this one adds the
    per-fixture content on top - the D203 column is the MODE filter, which a
    bound alone does not and cannot predict:

    | S | grid | leaves | below-left available | D203 | D203+avail | wantTotal |
    |---|---|---|---|---|---|---|
    | 4 | 8 | 64 | 14 | 11 | 2 | 8 |
    | 8 | 4 | 16 | 2 | 3 | 1 | 8 |
    | 16 | 2 | 4 | **0** | 1 | 0 | 0 |
    | 32 | 1 | 1 | **0** | 0 | 0 | 0 |

    WHY, structurally: at grid 2 the decode_partition DFS visit order
    coincides with raster order, so leaf (by=0,bx=1)'s below-left leaf
    (by=1,bx=0) is ALWAYS visited after it - the extension can never see
    reconstructed data; at grid 1 there is no below-left neighbour at all.
    So `tu_color16` and `tu_color32` CANNOT change under this fix. That is a
    derivation with a mechanism, and when the fix lands it should be recorded
    as one - "the rule provably does not fire at grid <= 2, therefore those
    two artifacts are unchanged BY CONSTRUCTION" - not filed alongside c8/c4
    as though four co-equal predictions happened to come true. It also means
    a c16/c32 diff is a REAL FAILURE SIGNAL, not a surprise.
    (Derived by recomputing from `tools/golden_gen/expected_primitives.txt`;
    the grid=2 row was hand-checked against the arithmetic, and grid=4 and
    grid=8 against an independent Z-order expansion. Use `int[]` arrays for
    the recomputation - a hashtable lookup that misses returns `$null`, which
    compares as less-than zero and silently inflates the counts.)


    **DOC OBLIGATIONS OWED BY THE FIX - do all three in the SAME session as
    the fix, not later.** They are owed the moment the fix lands, and each
    one leaves a tracked document stating something false if it is skipped,
    so a fix committed without them is an incomplete fix. Recorded here
    rather than in a session exchange, for the reason in the lesson register
    ("a constraint that lives only in a session exchange has not been
    recorded").
      1. **AGENTS.md, the l6 layer entry - DONE, and re-done 2026-09-28 after
         the fix, because the rule moved under it.** It first said "The
         bottom-left edge extension is gathered under the Z-order gate at
         pipeline.cpp:1885 (RT10b)", which was wrong twice over: it described
         the LUMA gather only, and it cited 1885 as "the gate" when the
         be67d6f extraction had already moved the rule out of the walk. It
         now names the DECLARATION (pipeline.h:246) and the DEFINITION
         (pipeline.cpp:2459-2463) as different things, the luma CALL SITE
         (pipeline.cpp:1884), the CHROMA call site CS7 changed
         (pipeline.cpp:2093), the luma gather (pipeline.cpp:1892-1894), and
         the four standalone compositions where zero is CORRECT BY GEOMETRY
         (:2221, :2271, :2346, :2403). Re-run `tools/cite_check.ps1` after
         any further l6 change: this document moves with the code, and the
         rule's definition has already slid from :2420 to :2459 in one
         release.
         and these three line numbers have each been wrong at least once.
    2. **todo.md section 9, this entry: OPEN -> LANDED**, with the MEASURED
       before/after for all four predictions above (not "as predicted" - the
       numbers), plus the gate line count and the full-suite result FROM THE
       RUN THAT PRODUCED THEM, quoted with that run's date. The repo's
       measured-values rule is the point: a LANDED marker with no numbers
       attached is indistinguishable from a marker written in advance.
       **Split the two halves in the writeup.** c8 and c4 are genuine
       predictions and must be reported as measured results, because they
       were genuinely at risk. c16/c32 are NOT predictions by then - they
       are already derived (see the derivation table above: the rule does
       not fire at grid <= 2), so recording them as "the prediction held"
       would credit a result to a forecast that never carried information,
       and would hide the stronger claim that is actually available, namely
       that those two artifacts are unchanged BY CONSTRUCTION.
    3. **docs/decode_conformance.md, the colour conformance matrix.** It
       currently records c4/c8 chroma divergent. Change it to whatever is
       actually measured, per plane. **If c4 does not follow the prediction,
       that asymmetry goes into the matrix AS THE FINDING** - the c8-fixed /
       c4-still-divergent row, with the mechanism still unexplained for c4 -
       not as a footnote, not as a caveat sentence, and not by quietly
       rounding the summary line to "2/4 still". A conformance matrix that
       hides an asymmetry is worse than one that shows it, because the matrix
       is the artefact a future session trusts first.

- od_ec_dec_bits_ declared-undefined in the pinned tree (named, no
  consumer)
- Bench baselines are clock-noise-sensitive without NVML lock (BM3)
- sm_61 target vs sm_86 dev box: the measurement split is documented; no
  perf claims without the harness
- PROCESS (new, 2026-09-23): untracked files are NEVER strays - deletion
    requires user/court confirmation; the court commits its authored docs
    immediately (the todo.md deletion incident)
  - PROCESS - the throwaway dav1d tree, **RETIRED 2026-09-29.** This entry
    previously read "RE-MEASURED 2026-09-28" and offered TWO exits, and it
    resolved to (b): the aom route won, so exit (b) is taken and the tree is
    retired rather than parked. **SUPERSEDED - do not treat the tree below as
    available; it lives in `%TEMP%`, and `%TEMP%` does not survive a reboot.
    The standing instrument for decoder acceptance is
    `tools/verify_decode4.ps1`, and the arbiter is whatever independent
    decoder it drives (ffmpeg's `libaom-av1` is available on this box).** The
    description is kept because the tree, the baseline copies and the two
    diffs were the evidence for a claim about a DIFFERENT thing - what RT10's
    instrumentation had touched - and that is settled. The historical record:
    the instrument lived at `%TEMP%\dav1d_td4` - a dav1d extract with **no
    `.git`** (15 top-level entries, 408 files), so its history is only what
    the patches record. Building a
    decoder from an arbiter tree for instrumentation is fine; nothing is
    extracted into the port, and the tree is NOT a substitute for the
    `SKIP`/in-repo rule.
    **WHERE THE BASELINE COPIES LIVED:** `%TEMP%\opencode\dav1d_baseline\`,
    three files - `ipred_tmpl.c` (871 L), `recon_tmpl.c` (2387 L),
    `itx_tmpl.c` (311 L). **WHERE THE DIFFS LIVED:** one level UP, in
    `%TEMP%\opencode\` - `rt12_recon_tmpl.c.diff` (8,898 B) and
    `rt12_itx_tmpl.c.diff` (5,332 B), plus the `rt12_*.err` / `rt12_c4.yuv`
    captures alongside them. Both diffs are in **`fc` format**, not unified
    diff: they begin "Comparing files ...\dav1d_baseline\<f> and
    ...\dav1d_td4\src\<f>" and use `*****` separators. A `^+`/`^-` line count
    over them returns ZERO and looks like an empty diff - that is the format,
    not a missing patch.
    **WHAT WAS ACTUALLY PATCHED, measured by line delta against the baseline
    copies:** `itx_tmpl.c` **+55 L** (311 -> 366, 0 -> 15 RT markers) and
    `recon_tmpl.c` **+104 L** (2387 -> 2491, 4 -> 38 RT markers), both pure
    additions with 0 lines removed - **+159 L across two files.** And
    `ipred_tmpl.c` is **delta 0**: it is byte-identical to the baseline copy
    and already carries 12 RT markers in BOTH. So the TD4/RT10 `ipred` patch
    is folded into the BASELINE copy rather than carried as a live
    difference - the baseline is not a pristine upstream, it is upstream plus
    the earlier patch. Do not read `ipred_tmpl.c delta 0` as "the ipred
    instrumentation was removed".
    **THE RT10 patches were deliberately LEFT IN PLACE**, per the standing
    precedent that an instrumented decoder stays instrumented across
    slices: `recon_tmpl.c` still carried `RT10 step 2 (throwaway
    instrument): arm the ipred_z3 trace`, `extern int dav1d_rt10_trace`
    and the `RT10CALL` print. Removing them would have meant re-patching
    before every use, and a tree that must be re-patched is a tree whose
    state at the moment of measurement is not the state anyone read.
    **WHY IT IS RETIRED RATHER THAN KEPT, re-measured 2026-09-29** (the brief
    proposed this outcome and the grounds are partly wrong, so the numbers
    here are mine):
    - **It is an INSTRUMENTED decoder, not upstream - the sharpest ground,
      and stronger than "the numbers are off".** Measured: `dav1d_td4/src/
      recon_tmpl.c` carries **66** RT-marked lines against the baseline copy's
      **22**. A patched arbiter is a different decoder wearing upstream's
      name. The evidence contract in AGENTS.md now says the subject matter
      of a reference measurement is the decoder, never a build of it, and
      this tree is the case that proves the rule.
    - **It diverges from an independent implementation on a committed
      artifact.** Both decode `structural_keyframe_color16.obu`; luma only,
      first 4096 B: the throwaway gives **max 158, mean 83.8**, ffmpeg's
      `libaom-av1` gives **max 93, mean 24.1**. **The brief's figures for
      this (Y max 255, mean 233.5 vs 94/24.0) do not reproduce and are NOT
      used** - they appear in no tracked doc, only in SVG path data inside
      `third_party/SVT-AV1/Docs/img/`, so they were either a different
      artifact or a different build. Written down as measured, and the
      direction of the finding is unchanged: a 3.5x mean gap on the luma
      plane.
    - **It was never citable anyway.** `%TEMP%` is not the working
      directory, and that is the case-1 failure the contract now names: a
      measurement living only in `%TEMP%` is a recollection.
    - **It is not needed.** ffmpeg exposes `libaom-av1` (and `libdav1d`, and
      `av1`) on this box, so the acceptance check has a real arbiter that is
      not this project's own code. **A wrong arbiter that looks like
      evidence is the specific harm** - worse than no arbiter, because it
      produces confident numbers.
    **THE DELETION IS NOT PENDING. IT IS DECIDED, AND THE TREE STAYS.**
    The court has ruled on it: the throwaway is **RETIRED and UNREACHABLE**,
    and that is the correct end state, not a cleanup still owed. The
    rt12_*.diff files stay too, because they are the only record of the RT10
    instrumentation delta and removing them would make that delta
    unrecoverable rather than merely hard to reach. "Unreachable
    documentation" is the right description of a %TEMP% tree: it is
    documentation nobody can rely on, which is why the contract treats it as
    non-citable, and it is why the arbiter question is settled rather than
    open. **Do not read this entry as a to-do.**

    **THE BRIEFED PATH WAS WRONG, and that is the finding - the FOURTH
    instance in this arc of an operation that looks like it worked.** Measured
    2026-09-29:

      briefed  %TEMP%\opencode\dav1d_td4   DOES NOT EXIST
      actual   %TEMP%\dav1d_td4             408 files, 15 top-level
                                            entries, ONE LEVEL UP, with a
                                            built build_td4\tools\dav1d.exe
                                            (645,120 B)

    A delete aimed at the briefed path removes nothing, returns success, and
    reports the tree gone. Same shape as the `1>` redirect: **the command's
    failure mode is to look like success, and nothing in the output
    distinguishes the two.** The escape is the same in both cases - do not
    trust the exit, measure the subject before and after (`Test-Path`, and a
    file count). A silently-successful destructive operation is worse than a
    failing one, because it removes the evidence that it never ran.
  - **THIRD-PARTY CHECKOUTS ARE NOT GIT-VENDORED, and that is the evidence
    contract's own case 2, recorded here so the rule is not learned twice.**
    Measured 2026-09-29: `third_party/dav1d/` and `third_party/aom/` are
    BOTH in `.gitignore` (lines 9 and 8) and `git ls-files` returns **0** for
    each. So "vendored" is ambiguous across exactly two senses, and only one
    is true of each tree: **present in the working directory** (dav1d 359
    files, no `.git` of its own, `dav1d_api_version_major` 7 / meson
    `1.5.4`; aom 1522 files excluding its own `.git`, which it HAS, HEAD
    `208e9c49db`) versus **tracked by git** (neither). Consequence, and it
    is the one that will be re-derived wrongly: both survive a reboot and
    **neither survives a fresh clone**, so a citation into either is
    checkable only while this working directory stands. Say which sense you
    mean. "dav1d is not vendored, therefore do not use it" is the error - it
    is not vendored in the git sense, and it IS the resolution target for
    the dav1d-side citations. The retired throwaway above is identical in
    KIND to these two, differing only in being non-durable as well as
    patched. Full statement in AGENTS.md, "The evidence contract".
  - Debug-config /RTC finding (2026-09-24, RESOLVED c462872): av1_l4_intra_tests
  in Debug aborted with Run-Time Check Failure #2 (stack around 'buf'
  corrupted). ROOT CAUSE: three test fixtures passed p = buf + 1 to
  upsampleIntraEdge, but the function writes p[-2] (the SVT reference
  svt_av1_upsample_intra_edge_c:53 - the port exact, the library NOT the
  bug); p = buf + 1 gave only 1 byte of prefix, the p[-2] write landed at
  buf[-1]. THE FIX: three test-fixture buffer enlargements (buf[16] -> [18],
  raw[18] -> [20], p adjusted +2; the third call site verified safe).
  Debug suite 119/119 clean; Release 9/9 unchanged (the /RTC check is
  Debug-only). LESSON: the SVT C functions that write before the pointer
  require the test fixtures to provide the prefix space; the Release-only
  suite cannot catch this class (no /RTC guards); the Debug build is the
  canary.

------------------------------------------------------------
W25/A4 wave close (2026-12-09): the 5-slice mode decision/RDO wave lands 143 nb; A4 0.62735 -> 0.63196, covered 19,503 -> 19,646; total 99,184 -> 99,327 (62.9% -> 63.0%).
------------------------------------------------------------
The W25/A4 wave ported the mode decision + RDO + pc_tree surface across 5
commits (S1-S4 partial), all landed on branch w25-a4 (194e1b1..ff4c225).
None was in the recorded 19,503 baseline: the A4 rationale ended at RE4
(2026-11-09) and the fraction had not moved since. Suite green at the S4
partial commit and worktree re-verified: build exit 0, ctest 19/19 @ 297.75 s,
GATE 885,347 B diff 0 clean.

(1) THE LANDINGS (143 nb). S1 rd_cost.c pure tx-size helpers (61:
block_signals_txsize 3 + get_vartx_max_txsize 8 + get_sqr_tx_size 19 +
tx_size_to_depth 10 + eb_sub_tx_size_map carry 21), S2 FLAT-CARRIER tx-size
helpers (66: max_block_wide/high 28 + txfm_partition_update 16 +
txfm_partition_context 22), S3 get_interinter_wedge_bits (4), S4 partial
set_txfm_ctx/set_txfm_ctxs (12) - sum 143, arithmetic-checked.

(2) THE PARKS (~111 nb, named, not re-ported). S4 remaining:
get_tx_size_context (rd_cost.c:1686-1720, ~35 nb, MacroBlockD mi/above_mbmi/
left_mbmi walls), cost_tx_size_vartx (rd_cost.c:1591-1637+, ~30 nb,
MacroBlockD/MdRateEstimationContext walls), cost_selected_tx_size
(rd_cost.c:1722+, ~32 nb, MacroBlockD/MdRateEstimationContext walls).
S5: update_mv_component_stats (md_rate_estimation.c:641-661, 28 nb,
NmvComponent walls), av1_update_mv_stats (md_rate_estimation.c:681-695,
11 nb, NmvContext walls). All under the struct-free ruling (Ruling 2/4:
accept name-parks as the close).

(3) JUDGE NOTES - THE LEDGER RECONCILES. A4 total 31,088; the named parks
above are the carrier-walled remainder (MacroBlockD/NmvContext/MdRate-
EstimationContext walls under the struct-free ruling). The recorded prior
19,503 + W25's 143 = 19,646; round(31088 * 0.63196) = 19,646 exactly.

(4) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean,
A4 19,646/31,088 = 0.63196, TOTAL 99,327/157,718 = 63.0%, WIRED SHARE 37.8%
(37,744 / 99,327 - A4 is WIRED=0, so the numerator does not move with the
covered lines). Denominator unchanged (157,718; the four *_rtcd.* files stay
excluded; the Phase-2 ruler change to 149,812 is post-W28). This is a
docs/coverage-only commit; no src/ is touched, so the suite state is
unchanged from the S4 partial verification (ctest 19/19 @ 297.75 s, GATE
885,347 B diff 0).

------------------------------------------------------------
Post-W25 doc sync + ERRATUM (2026-12-09): the W25 close's quoted TOTAL 99,327 (63.0%) was a stale-baseline slip - measured at 32dc83d the total is 99,922/157,718 (63.4%). Correction registered here (the W25 entry above is superseded on the TOTAL figure only, NOT rewritten); docs synced: campaign handoff STATUS UPDATE (newly tracked) + project_status headline. Docs-only: no src/, no coverage_areas.txt, no gate inputs.
------------------------------------------------------------

(1) THE ERRATUM (measured supersedes; never silent). The W25/A4 close
entry above and commit 32dc83d's message record TOTAL 99,327/157,718 =
63.0% and WIRED SHARE 37.8% (37,744 / 99,327). Both were hand-computed
from the PRE-W24 baseline: 99,184 (the W21/A1-close total) + 143 (W25's
landing) = 99,327. The W24/A3 close (fb57fdf, ff-integrated 02:52) had
already moved the total to 99,779, so the correct chain is 99,779 + 143
= 99,922. Two independent tells: (a) the W25 entry's own wired fraction
does not compute - 37,744/99,327 = 38.0%, not the 37.8% it quotes, while
37,744/99,922 = 37.8% agrees with the tool; (b) a fresh
tools/coverage.ps1 run at 32dc83d prints TOTAL 99,922. The per-area rows
were NEVER affected and are untouched - A3 12,223/17,738 = 0.68908 and
A4 19,646/31,088 = 0.63196 both reproduce from the fresh run; only the
summed TOTAL (and the wired denominator) were stale. Likely mechanism:
the W25 worktree branched from fb990d7 BEFORE the W24 areas-row
integration, so its close measured without the W24 A3 row - mechanism is
inference, the arithmetic and both totals are measured.

(2) FRESH INSTRUMENT STATE (measured 2026-12-09 at 32dc83d; incremental
build exit 0 first): tools/coverage.ps1 exit 0 - TOTAL 99,922/157,718 =
63.4%, areas file 92,991 B sha256:4F189A016873C664, WIRED SHARE 37.8%
(37,744 / 99,922), INDEPENDENCE 19 of 114 test files, denominator
unchanged (the Phase-2 ruler to 149,812 remains post-W28). GATE
(golden_primitives rebuilt at HEAD; UTF-8-no-BOM WriteAllText procedure):
out.txt 885,347 B / 427 lines, Compare-Object diff 0. ctest 19/19 @
379.77 s (full-suite run at HEAD for this sync). LESSON for future
closes: copy the TOTAL from the tool's stdout AT the close; never sum it
from the previous entry's number - the previous entry can predate an
unintegrated sibling wave. BASELINE FOR W26/W27/W28 CLOSES: 99,922, NOT
99,327.

(3) DOCS SYNCED BY THIS COMMIT (docs-only): docs/campaign_handoff_
2026-12-09.md newly TRACKED with a prepended STATUS UPDATE section (W24
closed fb57fdf - 15 slices, 595 nb; W25 closed 32dc83d - 6 slice commits
c303cb4..45644cc, 143 nb + ~111 nb named parks; master unfrozen; the
pause's in-flight dispositions resolved: W24 S5 landed, W25 S5 edits
discarded; point-in-time w26-a6 +1 / w28-a1 +2 / w27-a10 +0 branch
state; remaining plan). docs/project_status.md headline 60.1% -> 63.4%
(re-measured 2026-12-09), WIRED SHARE 37.0% -> 37.8%, milestone dates
refreshed, campaign pointers added.

(4) OPEN ITEM surfaced by this sync, NOT acted on (owner review pending;
any fix is a dedicated TDD slice under the range-enumeration rule).
TXFM_PARTITION_CONTEXTS is recorded inconsistently across the tree,
grep-verified 2026-12-09: src/l16_rdo/rate_est.h:218 hardcodes 15
(comment "(4-1)*6-3"); src/l18_picmgmt/cdfavg.h:65 computes
((TX_SIZES - 1) * 6 - 3) commented "= 21 with TX_SIZES 5";
tools/golden_gen/rdo_shims.h:234 computes ((TX_SIZES - TX_8X8) * 6 - 3)
commented "= 15"; the pinned reference is
third_party/SVT-AV1/Source/Lib/Codec/definitions.h:1353
((TX_SIZES - TX_8X8) * 6 - 3). The comments disagree on the evaluated
value (15 vs 21), and the flagging note argues a faithful
txfm_partition_context walk (landed W25 S2, 721819e, citing
rd_cost.c:1568-1589) can return contexts 12-20 - which against a 15-row
table would index OOB. Provenance of the flag: agent comms in the
UNTRACKED Hello.txt (2026-12-09) - recollection-class per the evidence
contract; the enum values behind each site are NOT yet adjudicated and
the 12-20 range claim is NOT yet verified against the reference. Do not
treat as resolved; do not re-flag as new - link here.

------------------------------------------------------------
W28/A1 wave close (2026-12-09): the q_matrices.h COVERAGE-TABLE data wave lands 13,389 nb; A1 0.46038 -> 0.95612, covered 12,434 -> 25,823; total 99,922 -> 113,311 (63.4% -> 71.8%); WIRED SHARE 37.8% -> 45.1%.
------------------------------------------------------------
The W28/A1 wave landed the q_matrices.h quantization-matrix surface across 2
COVERAGE-TABLE commits (S1 wt_matrix_ref 6,622 nb + S2 iwt_matrix_ref
6,767 nb = 13,389 nb), integrated onto master as 616adc7 + 81b8fbf
(src/ tree identical to the worktree branch) and verified green:
build exit 0, ctest 19/19 @ 302.18 s, GATE 885,347 B diff 0.

(1) THE LANDINGS (13,389 nb). S1 wt_matrix_ref (q_matrices.h:24-:6644,
6,622 nb) + S2 iwt_matrix_ref (6,767 nb), both via the committed mechanical
extractor src/l3_transforms/gen_qm_tables.ps1 (ZERO hand-transcribed values;
tests/test_qm_matrices.cpp re-parses the vendored reference). COVERAGE-TABLE
label: pure data transcription; wt/iwt_matrix_ref sit behind
CONFIG_ENABLE_QUANT_MATRIX (EbConfigMacros.h:162-164), no emission path
consumes it live.

(2) THE PARKS (35 nb). The q_matrices.h remainder (QM_TOTAL_SIZE define +
trailing) stays named-parked.

(3) JUDGE NOTES - A1 IS WIRED=1. The W28 landings move the WIRED SHARE
numerator (+13,389: 37,744 -> 51,133) because A1 (transform) is wired into
the emission. The W21 q_matrices.h ceiling (13,424 nb, 0% until W28) is now
resolved. The A1 area reaches 25,823 / 27,008 = 95.6%.

(4) RE-MEASURED: tools/coverage.ps1 exit 0, areas file parses clean,
A1 25,823 / 27,008 = 0.95612, TOTAL 113,311 / 157,718 = 71.8%; WIRED
SHARE 45.1% (51,133 / 113,311). Denominator unchanged (157,718). This is a
docs/coverage-only commit; no src/ is touched.

------------------------------------------------------------
W26/A6 wave close (2026-12-09): audit-first wave lands 17 nb; A6 0.53482 -> 0.53604, covered 7,449 -> 7,466; total 113,311 -> 113,328 (71.8% -> 71.9%); WIRED SHARE 45.1% (51,150 / 113,328).
------------------------------------------------------------
The W26/A6 wave is an audit-first "mostly-walled" close: ONE landing
(17 nb) cherry-picked onto master as 35a9be5 (src/l6_pipeline/
coding_loop_helpers.{h,cpp} + test_coding_loop_helpers.cpp, test + impl
in the same commit), then this docs-only wave close. Verified green on
master before the close: build exit 0, ctest 19/19 @ 377.53 s, GATE
885,347 B diff 0. Integration order note: W28 landed on master ahead of
W26 (disjoint areas, additive ledger), so this register entry follows
the W28 close entry; the total is order-independent.

(1) THE LANDINGS (17 nb). svt_aom_tpl_init_mv_cost_params
(src_ops_process.c:389-406) lands as cl::svtTplInitMvCostParams beside
its svtInitMvCostParams twin - the TPL variant is distinct from the
landed MD one (early_exit_th 0, MV_COST_NONE with NULL mvjcost/mvcost;
ref_mv/full_ref_mv/error_per_bit/sad_per_bit run through the landed
getFullmvFromMv / kRdEpbShift / getSadPerBit helpers). Orphan port
NAMED: the only consumer in the reference is the parked TPL dispenser
(the SRC1 :524-1200 wall), like SRC1's rate_estimator.

(2) THE PARKS (~6,462 nb, named-walled). A6 13,928 - 7,466 = 6,462 nb
residual, all walled or adjudicated-closed:
  - coding_loop.c: the remaining function inventory is ported (name hits
    in coding_loop_helpers / pd_helpers / coding_loop_driver) or
    named-parked (svt_aom_update_mi_map_enc_dec = the AMVP1 mi-map
    mutation wall); the A6C context-generation wall stays parked.
  - pd_process.c: the 24 functions with no exact-name hit in
    src/l6_pipeline take PictureParentControlSet / SequenceControlSet /
    PictureDecisionContext / EncodeContext / EbPictureBufferDesc (the
    struct-free forbidden carriers) or are functionally A11 (screen-
    content detection, TF params, luma-dominance, AHD histogram - A11
    adjudicated-closed; no further A11 slices without a new ruling).
  - pcs.c (1,406 nb): PCS-walled.
  - src_ops_process.c: the orphan data tables (tpl_blk_idx_tab :357-359,
    the size/blk_start/blk_end/tx_size arrays :382-387) named-parked,
    plus the SRC1 :524-1200 dispenser / :1810-1992 tpl_mc_flow /
    :2243-2298 kernel-pair parks (1,449 nb).
  - PO1 (172 nb pack2d/unpack2d dispatches + pic drivers) and the
    A6P/A6Q/A6R driver walls stay as recorded.

(3) LEAD INTEGRATION AUDIT (scope named, honest bound). The W26 owner's
audit-first verdict (17 nb portable core) was re-verified at integration
by the lead: coding_loop.c and pd_process.c (the two largest remainders)
got a function-level pass - every unlanded function is walled by a
forbidden carrier or functionally A11 - and pcs.c was wall-checked. This
is NOT a full span-level re-audit of all 22 A6 files; the small files
(coding_unit.c 133, pd_queue.c 20, pd_results.c 24, pd_reorder_queue.c
16) and the heavily-mined pred_structure.c / pic_operators.c /
block_structures.c are carried on the prior waves' recorded parks.

(4) RE-MEASURED (2026-12-09, master at the pre-close HEAD):
tools/coverage.ps1 exit 0, areas file parses clean (94,135 B
sha256:EC272EABCD8B4EA1), A6 7,466 / 13,928 = 0.53604, TOTAL 113,328 /
157,718 = 71.9% (baseline 113,311 after W28), WIRED SHARE 45.1%
(51,150 / 113,328; A6 is WIRED=1 so the +17 moves the numerator
51,133 -> 51,150). Denominator unchanged (157,718; the Phase-2 rtcd
ruler to 149,812 is next). Docs/coverage-only commit; no src/ is touched
beyond the S1 landing already verified.
------------------------------------------------------------
W27/A10 wave close (2026-12-09): audit-first zero-commit name-park wave; A10 0.42072 unchanged (0 nb landed), total stays 113,328/157,718 (71.9%); WIRED SHARE 45.1%.
------------------------------------------------------------
The W27/A10 wave is an honest all-walled name-park close: ZERO code
commits (the w27-a10 branch stayed at fb990d7), this docs-only wave
close. A10 is picture management + threading, WIRED=0 (the single-TU
keyframe encoder uses no picture management), so the wave moves neither
the coverage total nor the WIRED numerator.

(1) THE AUDIT VERDICT (owner audit-first, lead-corroborated). The 5,598 nb
A10 residual is threading/picture-management driver surface, all walled
by the struct-free forbidden carriers (PictureControlSet /
PictureParentControlSet / EncDecContext / ModeDecisionContext / EbPtr /
EbPictureBufferDesc). Lead integration verification: a function-signature
pass over the two largest remainders (enc_dec_process.c 2,924 nb - the
main encode/decode driver; pic_manager_process.c 823 nb) shows every
unlanded function takes a forbidden carrier; the pure-math helpers
(SSIM / MD-scan / similarity / SSE / heap families) are already landed
by A10Q (name-verified in src/l18_picmgmt: ssim 45 hits, MdScan 21,
similarity 8, sse_10bit 3, heap_sift 4). resource_coordination_process.c
(1,247) + sys_resource_manager.c (810) are thread-pool/resource-
coordination drivers. No cleanly-portable A10 span remains. Scope: not a
full span-level re-audit of all 30 A10 files; the small files and the
heavily-mined pic_buffer_desc.c / reference_object.c / svt_threads.c /
sequence_control_set.c / encode_context.c are carried on the A10P/R/S/Q
recorded parks.

(2) THE PARKS (5,598 nb, named-walled). All residual is recorded in the
A10 coverage_areas.txt row: the enc_dec_process.c main driver, the
resource_coordination_process.c / sys_resource_manager.c thread-pool
drivers, the pic_manager_process.c picture-manager drivers, and the
pcs/queue/thread carriers between them.

(3) RE-MEASURED (2026-12-09, master): tools/coverage.ps1 exit 0, areas
file parses clean (95,059 B sha256:3DC2299402BB85BF), A10 4,065 / 9,662
= 0.42072 (unchanged), TOTAL 113,328 / 157,718 = 71.9% (unchanged from
W26), WIRED SHARE 45.1%. Docs/coverage-only commit; no src/ touched, so
the suite state is unchanged from the W26 close verification (ctest
19/19 @ 377.53 s, GATE 885,347 B diff 0).
------------------------------------------------------------
Scope rulings recorded (2026-12-09, user decision via lead): the two open A2/A5 scope rulings are RESOLVED.
------------------------------------------------------------
- A2 ruling: PORT build_intra_predictors_high (enc_intra_prediction.c:227-431,
  ~208 nb, the highbd intra predictor dispatcher). The highbd intra path is
  ruled IN SCOPE for the bit-exact 1:1 north star. Landing follows as TDD
  slices. Integration-audit scope note: the highbd helper family is mostly
  already ported (hbdDrPredictor intra.cpp:1034, upsampleIntraEdgeHigh :1088,
  hbdFilterIntraEdge :152, hbdFilterIntraEdgeCorner :190,
  hbdFilterIntraPredictor :963, shared edgeFilterStrength :40 /
  useIntraEdgeUpsample :111); the highbd SMOOTH family is NOT ported and is in
  scope with this ruling; DC/V/H/PAETH high inline per the lowbd precedent
  (intra.cpp:851-903).
- A5 ruling: KEEP the Tier-2 emission-dead cluster (~450 nb) NAME-PARKED. Our
  emission never reaches these symbols; porting them would be coverage-padding
  that conflicts with the independent-oracle emphasis. No code lands; the
  cluster stays a named park. A5 coverage unmoved.

------------------------------------------------------------
Post-ruler doc sync + Phase-1 close verification (2026-12-09): independent re-measurement at f0fd303 confirms TOTAL 113,328/149,812 = 75.6% (pre-ruler equivalent 113,328/157,718 = 71.9%), WIRED SHARE 45.1% (51,150), INDEPENDENCE 19/114, ctest 19/19 @ 397.83 s, GATE diff 0; README + project_status + handoff resynced; stale K3b handoff item corrected (landed W19-era as 79547e2). Docs-only: no src/, no tools/, no coverage_areas.txt rows, no gate inputs.
------------------------------------------------------------

(1) VERIFICATION PASS AT f0fd303 (all freshly measured this session,
independent of the wave authors' runs): full incremental build exit 0;
ctest 19/19 @ 397.83 s; GATE (golden_primitives rebuilt at HEAD, UTF-8-no-
BOM procedure): out.txt 885,347 B / 427 lines, Compare-Object diff 0;
tools/coverage.ps1 exit 0: TOTAL 113,328/149,812 = 75.6%, areas file
95,059 B sha256:3DC2299402BB85BF (unchanged since the W27 close - A2 S1
correctly uncharged until the W29 close), WIRED SHARE 45.1% (51,150/
113,328), INDEPENDENCE 19 of 114, reconciliation 149,812 + 7,906 =
157,718. No artifact/gate-input churn across the integrated window (git
diff c4cc407..f0fd303: no .obu, no expected_primitives, no goldens/
paths). Chain audit against the corrected baseline: 99,922 + 13,389 (W28,
c189b83) + 17 (W26, aea8eb0) + 0 (W27, 138ddbd) = 113,328 - every
wave-close TOTAL reproduces; the stale-baseline failure mode registered in
the erratum above did NOT recur. Register-order check: the Post-W25
ERRATUM entry survived the W28 cherry-pick integration intact at its
position (the EOF-collision warning resolved cleanly).

(2) STALE ITEM CORRECTED - K3b: handoff section 7 listed K3b
(initial_rc_process.c dctor free body) as "NOT yet committed". Git history
shows it landed W19-era: 79547e2 "W19/A9-K3b: initial-RC context dctor
dispatch free + observability" (K3a preceding at 1e43eef);
src/l15_rc/rc_kernel.{h,cpp} present. Verified from git log --all
2026-12-09; nothing to land; the handoff is corrected in its STATUS
UPDATE 2.

(3) DOCS RESYNCED BY THIS COMMIT (docs-only): README.md progress block
63.4% -> 75.6% with the dual-denominator disclosure (ruler rule: report
BOTH numbers); docs/project_status.md headline + WIRED SHARE 45.1% +
milestone bullets refreshed and the Phase-1-complete / W29-A2-in-progress
sentences added; docs/campaign_handoff_2026-12-09.md gained STATUS UPDATE
2 (Phase-1 closes in integration order - W28 landed ahead of W26, W27
zero-commit; ruler 9127cbf tools/coverage.ps1-only; rulings d1981a3
closing the section-7 ruling item; K3b correction; W29/A2 state S1 landed
+ S2-S7 pending + author paused at a green checkpoint; fresh-instrument
block; next-close baseline).

(4) BASELINE STATEMENT FOR FUTURE CLOSES: covered 113,328; denominator
149,812 (post-ruler); report BOTH numbers per the ruler rule (the
pre-ruler-surface equivalent of the current covered total reads 71.9%).
Copy the TOTAL from the tool's stdout at the close; never sum from the
previous entry (erratum lesson). +1.0 point = 1,498 reference lines on the
post-ruler scale (was 1,577).

(5) OPEN ITEMS UNCHANGED: the TXFM_PARTITION_CONTEXTS inconsistency
(registered in the erratum entry above; rate_est.h:218 vs cdfavg.h:65 vs
rdo_shims.h:234 vs definitions.h:1353) remains open, owner review pending,
any fix a dedicated TDD slice; W29/A2 S2-S7 + the wave close pending; the
A5 Tier-2 cluster stays name-parked per the ruling above; A11 remains
adjudicated-closed.

------------------------------------------------------------
W29/A2 wave-close attempt (2026-12-09): BLOCKED ON THE CHARGE - a measured
ledger inconsistency; the slices are landed and green, the ratio is untouched.
------------------------------------------------------------

(1) LANDED RECORD. The A2 ruling (d1981a3) scoped build_intra_predictors_high
(enc_intra_prediction.c:227-431, ~208 nb estimated at ruling time). W29
landed as eight commits, test+impl in the same commit, full suite green and
GATE diff 0 at every commit:
  S1 scaffold + no-neighbour early return (ref :236-301)   f0fd303
  S2 neighbour fill + DC (ref :303-377 + :425-430)         1e856bb, fix fe79423
  S3 PAETH (inp :1226-1234 single, via :1248-1258)         1b32126
  S4 filter-intra early-out (ref :378-381)                 b8662d1
  S5a SMOOTH   (inp :1260-1286)                            80378c8
  S5b SMOOTH_V (inp :1288-1310)                            c68be9b
  S5c SMOOTH_H (inp :1312-1334)                            48a71a3
  S6 directional dr path (ref :382-423)                    fad8f59
(inp = intra_prediction.c, enc = enc_intra_prediction.c; every function->span
mapping re-anchored to the actual definition lines this session.) The
reference region enc_intra_prediction.c:227-431 is now fully ported. At S6:
ctest 19/19 @ 387.98 s, GATE 885,347 B diff 0, l4 target 149/149 cases /
688 assertions. The A2a-f helper family (2026-12-08: c3ecc75, 80b15ca,
af69697, d3086cd, c1f7a7c, 5426d40) pre-dates the ruling; the ruling's
integration-audit note recorded it as "mostly already ported".

(2) THE BLOCKER - measured, and forced. coverage.ps1 at HEAD: areas file
95,059 B sha256:3DC2299402BB85BF; A2 row = 4 files / 3,478 nb / Covered
0.9195 -> Points 3,198, recorded remainder 280. The A2 row carries the same
4-file glob in all three of its recorded states (b4fca64 0.90, 0b48a3f
0.9074, b6bc180 0.9195; the b6bc180 row is byte-identical to the current
row), and the reference tree is pinned, so the denominator is stable. Git-
verified first appearances (full `git log -S` history per function, not just
the oldest commit) put ALL of the highbd family after the base:
  inp :1202-1220 highbd_v/h_predictor         18 nb  (A2f, inline fills)
  inp :1248-1258 highbd_paeth_predictor       10 nb  (S3)
  inp :1260-1334 highbd_smooth x3             71 nb  (S5a/b/c)
  inp :1336-1399 highbd_dc x4                 54 nb  (S2, inlined)
  inp :2367-2401 svt_av1_highbd_dr_pred_z1    32 nb  (A2a)
  inp :2404-2435 svt_av1_highbd_dr_pred_z2    31 nb  (A2b)
  inp :2437-2457 svt_aom_highbd_dr_predictor  20 nb  (A2f)
  inp :2459-2480 filter_intra_edge_high       20 nb  (A2c)
  inp :2482-2489 filter_intra_edge_corner_h    7 nb  (A2d)
  inp :2549-2595 highbd_filter_intra_pred     42 nb  (A2e)
  enc :227-431 build_intra_predictors_high   194 nb  (S1-S6)
  family + builder total                      499 nb
The base locked at b6bc180 (2026-11-15) predates every one of those ports;
the only pre-base highbd intra landing is HB1 (a12ab21, 2026-11-07) and its
source spans are C_DEFAULT files (A14-owned, 100%). At the base, at most
3,478 - 499 = 2,979 A2-file lines could have been ported, yet the recorded
covered is 3,198 - an excess of >= 219 nb. Two readings, both measured-
forced: either >= 219 nb of the base charge counted work outside A2's own
4 files (cross-file charging demonstrably happened: the CS1 entry booked
+25 to A2 for cfl_c.c:26-45, a file A2 does not glob), or the base
over-counted A2-file coverage. Either way the recorded fraction is not
reproducible from src/ - the W19 tail close's DISCREPANCY item ("coverage.ps1
reads the recorded fraction and cannot see src/ live; the judge's git
measurement supersedes it") in mirror image. Charging the measured +499
would print Points 3,697 > Lines 3,478 (area above 100%): refused.

(3) STRUCTURAL PLUMBING (measured, NOT charged by this entry): the highbd
table/macro layer - inp :1040-1041 table defs (2 nb), :1602-1745
intra_pred_highbd_sized family (131 nb), :1822-1835 init dc (12 nb),
:1836-1900 init predictors (51 nb; window measured, function boundary not
fully confirmed) - totals ~196 nb. The port replaces this layer with
size-generic dispatch chains (the landed convention; see the hbdDrPredictor
deviation note in intra.h). Its charge status follows whatever the base did
for the lowbd-era equivalent and is part of what a re-audit must settle.

(4) OPTIONS, and why this entry charges nothing:
  (a) court-ordered A2 re-audit: recount from src/ live at the base, reset
      Covered to the truthful value (<= 0.8565 before any W29 charge, since
      3,198 - 219 = 2,979 is the ceiling), settle the plumbing and the
      cross-file-charge question, THEN charge W29 + A2a-f. Headline impact:
      TOTAL drops by >= 219 before recovering. RECOMMENDED - it is the only
      option that makes the ratio reproducible.
  (b) capped charge at the 280 remainder: REJECTED - no principled span
      subset fits 280 (W29 alone is 329; 194+71+10 = 275 omits S2's DC by
      size alone), and selecting one by arithmetic fit is numerology, not
      measurement ("Commit messages carry measured values only").
  (c) charge all 499 and let the area exceed 100%: REJECTED - broken metric.
The W29 slices stay LANDED-BUT-UNCHARGED, mirroring "A2 S1 correctly
uncharged until the W29 close" from the post-ruler sync - now pending the
ruling above. This entry moves no ratio, no headline number, no GATE input.

(5) VERIFICATION STATE AT THIS ENTRY: ctest 19/19 @ 387.98 s and GATE
885,347 B / diff 0, both measured at S6 (fad8f59); no src/ or tools/ touched
since; docs-only (this file).

------------------------------------------------------------
A2 re-audit, measurement pass 1 (2026-12-09): direct recount of the four
A2 files against live src/. Read-only - no ratio, no charge, no headline
number moved. Continues the W29/A2 blocked-close entry above (option (a)).
------------------------------------------------------------

(1) WHY DIRECT RECOUNT. The blocked-close entry showed the recorded fraction
is not reproducible from src/, so incrementally correcting it is impossible;
the only reproducible ratio is covered_now/3,478 measured span-by-span from
the live port. This entry records pass 1: the complete inventory and first
classification pass. Ratio reset + W29 charge remain pending the rulings in
(5) below.

(2) enc_intra_prediction.c - COMPLETE, exact (file 836 nb; function spans
sum 819, remainder = includes/defines):
  PORTED (389 nb):
    :20-39   get_filt_type                     16 nb  filtType (E3 goldens)
    :40-226  build_intra_predictors           176 nb  lowbd builder, gold-
                                                    verified via committed artifacts
    :227-435 build_intra_predictors_high      197 nb  W29 S1-S6, LANDED-BUT-
                                                    UNCHARGED (blocked close)
  STRUCT-FREE WALL CLASS (430 nb, grep-verified absent from src/: no hits
  for update_neighbor_samples/open_loop_mb/svt_av1_intra_prediction/
  precompute_intra anywhere):
    :436-568 svt_av1_predict_intra_block     123 nb  MacroBlockD/EbPictureBufferDesc
                                                    wrapper; its gather/dispatch content
                                                    lives distributed in the l6 pipeline
                                                    (struct-free calling convention)
    :569-657 svt_av1_intra_prediction         81 nb  ModeDecisionContext carrier
    :658-718 interintra luma prediction       56 nb  ctx/pcs carriers
    :719-731 precompute_inter_intra           11 nb  pcs carrier
    :732-818 update_neighbor_samples_open_loop_mb   80 nb  NeighborArrayUnit MD path
    :819-901 ..._open_loop_mb_recon           79 nb  same family
  These six are candidate NAMED PARKS (the W21-A1-ceiling pattern): the
  struct-free ruling forbids their carriers; they are not portable-C gaps
  awaiting work unless the ruling is overturned (handoff section 12).

(3) intra_prediction.c - IN PROGRESS (file 2,396 nb; 46 function definitions
enumerated, listed spans sum 1,711 nb with four lumps needing refinement):
  HIGHBMD ALGORITHMIC FAMILY (305 nb by this session's span measurements;
  ALL ported + tested, all UNCHARGED pending the blocked-close ruling):
    v/h :1202-1221 (A2f inline fills), paeth :1248-1259 (S3), smooth x3
    :1260-1335 (S5a/b/c), dc x4 :1336-1399 (S2 inlined), z1 :2367-2403
    (A2a), z2 :2404-2436 (A2b), dr_pred :2437-2458 (A2f), filt_edge_high
    :2459-2481 (A2c), corner_high :2482-2489 (A2d), filt_intra_high
    :2549-2596 (A2e). (Boundary convention note: spans-to-next-definition
    differ by 0-3 nb from the slice-cited ranges; the re-audit must fix one
    convention - see (5d).)
  LBD ALGORITHMIC FAMILY (base-era, ported per the Why ledger + layer map +
  committed-artifact verification): is_smooth :128 (15), use_intra_edge_
  upsample :144 (11), filter_intra_edge_c :156 (21), edge_filter_strength
  :180-293 (110), get_dy/get_dx :294/:309 (27), dr z3/z1/z2 :321/:351/:386
  (93), cfl subsampling lbd/hbd :421/:437 (30), subtract_average :451 (23,
  A6P-charged), dc_128/left/top/dc :1043-1104 (55), v/h :1105/:1115 (18),
  smooth x3 :1125-1201 (74), abs_diff :1222 (4), paeth_single :1226 (9),
  paeth :1236 (11), dr_predictor :2335 (20), corner :2356 (10). All match
  the Why's covered list; spot-status consistent with gold-verified emission.
  PLUMBING (structural, replaced by size-generic dispatch chains - the
  landed convention): CFL table region :474-694 (~215, numeric data), lbd
  sized-macro family :1402-1600, highbd macro family :1602-1745 (131),
  init_dc :1822-1835 (13), init_predictors_internal :1836-2334 (pure
  table-assignment fill, ~400+), table defs :1040-1041 (2), mask/weight
  tables :25-118 (~100). Whether base charged any of this is UNKNOWN and is
  ruling question (5a).
  OPEN REGIONS (enumeration gaps, honest names):
    :705-1039 availability-predicate + lookup-table region: has_top_right
    :705 and has_bottom_left :967 defined; table data rows confirmed at
    :801-966 (has_bl_* entries); possible further definitions missed by the
    enumerator; NOTE the port places the availability rules in l6
    (pipeline::topRightPx/bottomLeftPx) - cross-area charging question (5b).
    :2490-2548 after the CONFIG_ENABLE_HIGH_BIT_DEPTH #endif (:2490) a
    switch-driven function exists that the definition enumerator MISSED
    (return type outside the pattern) - identity TBD.
    :2597-2674 svt_aom_filter_intra_edge (73 nb window): mode-driven edge-
    filter driver with its own need-flag setup; port status UNVERIFIED (grep
    found the filterIntraEdge kernel, not this wrapper) - TBD.

(4) GOAL-RELEVANT PRELIMINARY FINDING. A2's algorithmic surface is fully
ported except the struct-free wall class (enc: 430 nb, grep-verified absent;
inp: open regions above). That is consistent with handoff section 12: under
the struct-free ruling the 100% goal is bounded, and A2's bound is the
wall-class parks. No unported ALGORITHMIC surface found in A2 so far.

(5) RULING QUESTIONS blocking the ratio reset (each changes covered_now):
  (a) Plumbing/structural spans (~700+ nb): counted as covered via the
      dispatch-chain equivalence, or excluded? (Base behavior unknown.)
  (b) Cross-area placement: reference lines owned by A2 whose ports live in
      other layers (availability predicates -> l6 pipeline; CS1 precedent
      booked cfl_c.c work to A2). Charge to the file owner or to the port's
      layer?
  (c) Wall-class confirmations: ratify the six enc functions (430 nb) as
      named parks, or order a wall-breaking wave (handoff section 12 says
      flag to user).
  (d) Span-boundary convention: spans-to-next-definition vs slice-cited
      ranges differ by 0-3 nb per function; fix one for reproducibility.
  Next pass (pass 2) resolves the three open regions, computes covered_now
  under the ruled conventions, and presents the reset + W29 charge as one
  measured act.

(6) STATE: read-only audit; no src/, tools/, coverage_areas.txt, or GATE
input touched; suite state unchanged from S6 verification (ctest 19/19,
GATE 885,347 B diff 0).

------------------------------------------------------------
A2 re-audit, measurement pass 2 (2026-12-09): all three open regions
resolved, lumps refined, one pass-1 mislabel corrected, two previously
unknown functions found. Read-only - ratio still untouched.
------------------------------------------------------------

(1) OPEN REGION RESOLUTIONS (exact spans, nonblank counts):
  AVAILABILITY REGION :474-1037 fully mapped:
    :474     CFL_SUB_AVG_FN(c) macro call              1 nb
    :475-689 has_tr_* availability tables            210 nb  DATA
    :692-704 get_has_tr_table (partition selector)    12 nb
    :705-761 svt_aom_intra_has_top_right              52 nb
    :763-951 has_bl_* availability tables            186 nb  DATA
    :954-965 get_has_bl_table                         12 nb
    :967-1037 svt_aom_intra_has_bottom_left           63 nb
    PASS-1 CORRECTION: the "[215 nb CFL table region]" label was WRONG -
    this is the has_tr availability-table family behind one CFL macro-call
    line, not CFL data. The predicates' ports live cross-layer in l6
    (pipeline::topRightPx/bottomLeftPx, pipeline.cpp:2770/:2781; zPos
    comparison instead of table lookup - a function-identity deviation
    whose equivalence CS7/RT21 decoder verification asserted). The intra.h/
    intra.cpp grep hits were nTopRightPx/nBottomLeftPx PARAMETER names, not
    ports. Charge location = ruling (5b).
  MISSED FUNCTION AT :2492 IDENTIFIED: svt_aom_scale_chroma_bsize
    (:2492-2545, 53 nb) - ALREADY PORTED cross-layer: l17_inter's
    inter_prediction.cpp:1314 cites "intra_prediction.c:2492-:2544" and
    scaleChromaBsize is used at enc_prediction.cpp:1632. The pass-1
    enumerator missed it because a /*static INLINE*/ comment precedes the
    return type. Cross-area charging question (5b) applies.
  TAIL RESOLVED - TWO FUNCTIONS, both unported:
    :2597-2652 svt_aom_filter_intra_edge              54 nb
      cu_origin-driven variant of the builder's dr edge-filter/upsample
      path (same corner guard txwpx+txhpx >= 24, same strength calls, same
      upsample decisions; segment-boundary clamping of n_top_px/n_left_px).
      Portable: scalar args + raw buffers, NO carriers. Port status: ABSENT
      (grep finds the filterIntraEdge kernel and its tests, not this driver).
      This is a GENUINE PORTABLE GAP - the first found in A2.
    :2654-2674 svt_aom_intra_prediction_open_loop_mb  19 nb
      EbErrorType MD open-loop driver dispatching svt_aom_dr_predictor /
      svt_aom_dc_pred[...] / svt_aom_eb_pred[mode][tx_size] - every dispatch
      TARGET has a ported equivalent (the builder families); the ENTRY shape
      mirrors the MD context our D2 SAD policy architecture replaced.
      Park candidate needing ratification (5c), or a thin parity port.
  REGION :1746-1821 (69 nb) RESOLVED: the hbd macro-instantiation TAIL
    (smooth/smooth_h/smooth_v sized rows continue past :1745) + static
    dc_pred_c/highbd_dc_pred_c declarations (:1817-1820). The hbd macro
    family therefore extends to ~:1816 (~200 nb total, not the 131 measured
    to :1745).

(2) REFINED TOTALS (disjoint regions reconcile with the 2,396 nb file):
  PORTED lbd-era algorithmic: 531 nb (26 functions, spans-to-next-def).
  PORTED cross-layer: 192 nb (scale_chroma_bsize 53 -> l17 cited;
    availability predicates+selectors 139 -> l6).
  PORTED uncharged post-base (hbd family): 322 nb under spans-to-next-def
    (v/h 21, paeth_high 11, smooth x3 74, dc x4 57, z1 34, z2 32,
    dr_pred_high 21, filt_edge_high 21, corner_high 7, filt_intra_high 44)
    vs 305 under the slice-cited ranges - ruling (5d) concretized as a
    17-nb swing on the SAME ported set.
  UNPORTED portable: 54 nb (filter_intra_edge) - genuine gap.
  UNPORTED park candidate: 19 nb (open_loop_mb).
  DATA/PLUMBING (charge status unknown, ruling 5a): has_tr 210 + has_bl 186
    + lbd macro family 196 + hbd macro family ~200 + init_internal 384 +
    init_dc 13 + masks/weight tables ~100 + decls/misc ~10 = ~1,300 nb.

(3) REVISED GOAL-RELEVANT FINDING (corrects pass-1 item (4)): A2's
  algorithmic surface is fully ported EXCEPT the struct-free wall class
  (enc_intra_prediction.c 430 nb, grep-verified) PLUS two newly identified
  functions: filter_intra_edge (54 nb, genuinely portable, no port) and
  open_loop_mb (19 nb, architecturally superseded, park candidate). So the
  honest bound statement is: walls + 54 nb actionable gap + 19 nb park
  candidate. Recommended next A2 work item AFTER the rulings land: port
  filter_intra_edge as a TDD slice (it mirrors the S6-wired builder path
  whose helpers are all landed - hbdFilterIntraEdgeCorner,
  hbdFilterIntraEdge, useIntraEdgeUpsample, edgeFilterStrength - so the
  wiring pattern and test-oracle style already exist), unless the court
  rules it out of scope.

(4) DECISION FRAMEWORK FOR THE RESET (unchanged questions, measured
  magnitudes): once (5a) plumbing inclusion (+/- ~1,300), (5b) cross-layer
  attribution (53 + 139), (5c) wall/park ratification (430 + 19), and (5d)
  boundary convention (+/- 17 on the hbd family) are ruled, pass 3 computes
  covered_now from these registered spans, sets the A2 fraction, charges
  W29 + A2a-f (+ the filter_intra_edge port if landed first) in ONE act,
  re-runs coverage.ps1, copies the TOTAL from stdout per the erratum rule,
  and syncs README/project_status/handoff per the doc-sync convention.

(5) STATE: read-only audit + this docs entry; no src/, tools/,
  coverage_areas.txt, or GATE input touched; suite unchanged from S6
  verification (ctest 19/19 @ 387.98 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A2 S7 LANDED (2026-12-09, b171b46): svt_aom_filter_intra_edge ported +
one pass-2 label correction + the pass-3 package updated. Suite green at
commit: ctest 19/19 @ 383.99 s, GATE 885,347 B diff 0, l4 150/150 / 699.
------------------------------------------------------------

(1) S7 = the pass-2 "genuine portable gap": filterIntraEdgeCuOrigin
(inp :2597-2652, 54 nb) ported with a compile-error RED (C2039/C3861 at
test_intra.cpp:3694, the S1 precedent), a 9-fixture transcription-oracle
GREEN (11 assertions: 2 deadness CHECKs + 9 full-buffer comparisons), a
side-swap mutation probe KILLED by exactly the two mid-band-ladder fixtures
((h) p_angle=91 strength 1, (i) p_angle=94 strength 2 - added after a
mutation-HOLE AUDIT found the first draft saturated every delta at strength
3, hiding side-swap/filt_type mutations; the lesson is registered here
because it generalizes: fixed-dimension drivers need ladder-BAND fixtures,
not just extreme-angle ones), revert re-green, full gates above. The
kExtendModes <-> reference extend_modes equivalence was cross-checked
entry-for-entry during the slice (inp :477-491 vs intra_prediction.h:55-58
bit values).

(2) PASS-2 LABEL CORRECTION (register honesty): the pass-2 item ":475-689
has_tr_* availability tables (210 nb DATA)" is imprecise - the region is
:477-491 extend_modes[INTRA_MODES] (the DR-path flags table, algorithmic
DATA the builders depend on), :493-501 comment header, then the has_tr_*
tables start at :502 and run to :689 (~186 nb). No charge/ratio impact
(the whole span stays under ruling 5a), recorded because the pass-3
covered_now computation will segment these regions and must not double-count
or misattribute them.

(3) PASS-3 PACKAGE, UPDATED. The unported-portable list is now EMPTY except
open_loop_mb (19 nb, park candidate under ruling 5c). The uncharged PORTED
package for the reset act: W29 builder spans (enc :227-431 = 194 nb by the
slice-cited boundary / :227-435 = 197 nb spans-to-next-definition, ruling
5d picks), hbd family (322 spans-to-next-def / 305 slice-cited, ruling 5d),
A2a-f helper spans (z1 34, z2 32, dr_pred_high 21, filt_edge_high 21,
corner_high 7, filt_intra_high 44 - already inside the hbd family figure),
S7 driver 54, scale_chroma_bsize 53 (cross-layer, ruled 5b), availability
predicates+selectors 139 (cross-layer, ruled 5b), plus whatever plumbing
inclusion ruling 5a chooses (~1,300 + the extend_modes/has_tr DATA segments
per (2)). Once 5a-5d are ruled, pass 3 computes covered_now from the
registered spans, sets the A2 fraction, charges everything in ONE act, copies
the TOTAL from coverage.ps1 stdout, and syncs README/project_status/handoff.

(4) STATE: this entry is docs-only; the S7 commit (b171b46) carries the src/
+ test changes with its own RED/GREEN/mutation evidence. No ratio, headline
number, or GATE input moved by either commit.

------------------------------------------------------------
A11 register correction (2026-12-09): the W22 close's "fft pair (HOLD,
278 nb)" park item is STALE - the FFT surface landed AND was charged
2026-11-02..04 as AN12-AN14. K3b failure class: measured, not inferred.
------------------------------------------------------------

(1) FINDING + PROVENANCE. Found during the round-11 audit-first sweep
(candidate areas re-checked against live src/ before launching a wave).
The W22/A11 close entry's item (5) lists "the fft pair (HOLD, 278 nb)"
among "THE REMAINING A11 SURFACE ... ALL NAMED-PARK ... No GO issued for
any". The 278 is traceable EXACTLY to the W21-era static estimates:
tools/gap_decomposition.txt:47 (A11 Codec/fft_common.h lines=806 gap=220)
+ :101 (A11 Codec/fft.c lines=212 gap=58) = 278. The W24 judge note
already established that gap_decomposition's per-file numbers "are static
estimates (established W21)" and "the writer's audit ... is the only valid
per-file evidence"; the W22 list quoted the static gap without checking it
against the AN-series charge history.

(2) MEASURED EVIDENCE THE SURFACE IS LANDED AND CHARGED.
  - AN12 (2026-11-02): analysis::fft1d2/4/8/16/32 + ifft1d2/4/8/16/32 =
    the GEN_FFT_2..32 / GEN_IFFT_2..32 macro families, fft_common.h:113-414
    (298 nb) + :416-823 (406 nb), "transcribed" per the landing entry at
    todo.md:1141-1144 and the AGENTS.md layer-map history. CHARGE PROOF:
    AGENTS.md records the printed percentage MOVING at AN12 ("14.2841%
    (AN12) crossed 14.25") - a charged landing by definition.
  - AN13: src/l9_analysis/fft2d.cpp header: "1:1 ports of the SVT-AV1 2D FFT
    surface (fft.c): simple_transpose (:15-21), unpack_2d_output (:33-49),
    svt_aom_fft_2d_gen (:51-64), svt_aom_ifft_2d_gen (:108-171) and the ten
    per-size entry points (:88-106 fwd, :179-237 inv)" - composing the AN12
    1D kernels, never re-implementing a butterfly.
  - AN14: noise_util.c:20-121 + the OD_DIVU table ported; the NoiseTx fft/
    ifft pointers wired to the landed analysis::fft2dN/ifft2dN (the AN14
    comment at src/l9_analysis/analysis.h:976-995, grep-verified 2026-11-04);
    the consumer wienerDenoise2d uses NoiseTx* tx_full/tx_chroma
    (noise_model.cpp:1378-1379 region).
  - TEST PINS (no-filler evidence): test_fft2d.cpp (dedicated), the
    roundtrip property ifft2d(fft2d(f)) == n*n*f pinned at analysis.h:545,
    test_noise_util.cpp, test_analysis_golden.cpp.
  - BASELINE ARITHMETIC: the W22 close's own baseline story - "the A11
    rationale ended at A11F" and 8,750 was the recorded value at the 2026-
    11-14 close; AN12-AN14 landed 2026-11-02..04, inside the baseline. The
    coverage map (todo.md:380-381) lists AN12/AN13/AN14 as charged roadmap
    items.

(3) IMPACT. The A11 fraction does NOT move on this correction: the surface
is already counted in the baseline covered; re-charging it would double-
count. What is corrected is the PARK LIST: the fft item is removed from
"remaining named-park" (it was never remaining), and the W22 list's
composition question is registered: whether the remaining true items
(resize SR wiring; temporal ME step / init_temporal_filtering alloc /
savedPic ctor walls / DEBUG_SCALING dead; pic_analysis ctx ctor-dtor + PA4
kernel; GET_BLOCK_MEAN/GET_NOISE_VAR highbd instantiation remainders; small
residuals) sum to the arithmetic 2,524 gap WITHOUT the stale 278 is a
manifest-level reconciliation for the A11 pass - the close entry alone does
not resolve it, and the gap_decomposition.txt rows for fft.c/fft_common.h
remain stale static estimates (left as-is; tools/ untouched).

(4) DISCIPLINE NOTE. Same failure class as K3b: "a claim about what a
commit contains is a claim to be MEASURED, never inferred from which agent
was working on what" - here inverted: a claim about what a WAVE left
remaining, inferred from a static estimate instead of measured against the
landing/charge history. The audit-first sweep that found it is the control
that catches this class: re-check candidate surfaces against live src/ and
the charge record before launching or closing.

(5) STATE: docs-only; no src/, tools/, coverage_areas.txt, or GATE input
touched; suite state unchanged from S7 verification (ctest 19/19 @
383.99 s, GATE 885,347 B diff 0, l4 150/150 / 699).

------------------------------------------------------------
A11 reconciliation item 2 (2026-12-09): the W22 "GET_BLOCK_MEAN/
GET_NOISE_VAR highbd instantiation remainders" item is VERIFIED ACCURATE
(a genuine portable gap, not stale like the fft item) - full evidence chain
+ the remediation-slice shape registered.
------------------------------------------------------------

(1) VERDICT EVIDENCE (every claim tied to a file:line verified this
session):
  - Reference instantiates BOTH arms + dispatchers: GET_BLOCK_MEAN(uint8_t,
    lowbd) + (uint16_t, highbd) at noise_model.c:53-54 with the use_highbd
    dispatcher at :56-61; GET_NOISE_VAR likewise at :91-92 with the
    dispatcher at :94+.
  - Port landed the LOWBD arms only: analysis::getBlockMean/getNoiseVar
    (test_noise_model.cpp T1 :33 self-describes "the GET_BLOCK_MEAN lowbd";
    T2 :49 "the GET_NOISE_VAR macro's lowbd"; golden pins at
    test_analysis_golden.cpp:999/:1011). No highbd variant exists in src/
    and the port signatures carry NO use_highbd parameter.
  - The consumer add_noise_std_observations IS ported (analysis.h:915 "1:1
    port of add_noise_std_observations (noise_model.c:892-:956)"; T10 at
    test_noise_model.cpp:579-642+) but its call sites OMIT the use_highbd
    argument (noise_model.cpp:942-970 window: getBlockMean/getNoiseVar
    called with 7/9 args vs the reference's 8/10), and the park is NAMED in
    the code: "use_highbd arguments are PARKED with the highbd macro family
    - named" (comment above the function).
(2) DIVERGENCE SCOPE (measured): on highbd input the reference dispatches
  the uint16 arms; the port would compute the uint8 mean/var over uint16
  samples - wrong observation statistics, silently. Reachability: A11 is
  WIRED=0 (the W22 close's own note) - the analysis surface feeds no
  emission, so no committed artifact is affected; the impact is parity-only.
  The addBlockObservations highbd path itself is CLEAN: the NM3 ternary
  routes to extractArRowHighbd with explicit (const uint16_t* const) casts
  (noise_model.cpp:880-897) - the divergence is confined to the noise-std
  observation mean/var.
(3) REMEDIATION SLICE (candidate, next round absent direction): port the
  two highbd instantiations + the dispatcher parameter + the call-site
  arguments; the uint16 walk pattern is established (extractArRowHighbd,
  NM3); tests mirror T1/T2/T10 with uint16 fixtures + the golden pins.
  Reference span to charge: the :54/:92 instantiation lines + dispatcher
  highbd arms + the :917/:925 use_highbd arguments (~25-40 nb; exact
  measurement at slice time). This also retires the named PARK comment.
(4) DISCIPLINE NOTE: two probes flipped this round's hypotheses in turn -
  "the FFT surface is orphaned" (flipped by noise_util.c's pointer stores)
  and "a silent highbd divergence" (refined to a NAMED, registered park
  with WIRED=0 reachability). The register discipline held: every claim
  above is file:line-verified, and the two W22 list items got OPPOSITE
  verdicts from the same sweep (fft = stale, charged; GET_BLOCK_MEAN/
  NOISE_VAR = accurate, genuine gap) - which is exactly why audit-first
  measurement per item beats trusting a list.
(5) STATE: docs-only; no src/, tools/, ratio, or GATE input touched; suite
  unchanged from S7 verification (ctest 19/19 @ 383.99 s, GATE 885,347 B
  diff 0).

------------------------------------------------------------
A11 NM5 LANDED (2026-12-09, d419801): reconciliation item 2 CLOSED -
the GET_BLOCK_MEAN/GET_NOISE_VAR highbd arms ported, both PARK comments
retired. Charge analysis measured below; one ambiguity folds into the
A11 reconciliation pass.
------------------------------------------------------------

(1) LANDING (evidence in the commit message): static twins mirroring the
macro instantiations (noise_model.c:53-54, :91-92) + internal-cast dispatchers
(:57-60, :97-101); public signatures stay uint8*-typed like the reference;
addNoiseStdObservations forwards params.useHighbd to both calls (ref
:917/:925). Compile-error RED (C2660 x8 sites), GREEN l9 377/377 / 292,332
assertions, forwarding-drop mutation KILLED by the T10b bin-split pins,
revert re-green; ctest 19/19 @ 385.26 s; GATE 885,347 B diff 0. The
reference's dispatcher naming quirk (params named (w,h,stride) vs callers'
positional (stride,w,h) vs macros' names) is documented in-code; positional
semantics preserved.

(2) CHARGE ANALYSIS (measured nonblank): NEW increments = :54 (1) + :92 (1)
instantiation lines + the dispatcher highbd arms (~9: var arm :97-101 = 5
measured, mean arm :57-60 = 4 by symmetry within the 6-nb :55-61 window)
~= 11 nb. The forwarding arguments ride ALREADY-CHARGED caller lines inside
the add_noise_std_observations span (:892-:956, cited by the port comment
and T10) - no new nb there. AMBIGUITY for the reconciliation pass: the OLD
comments cited ":39-53 + :56-:62" and ":66-92 + :94-:102" - WHOLESALE spans
including the dispatcher highbd arms - for ports that deliberately did NOT
implement them. If the November-era ledger charged those wholesale spans,
NM5 is a fidelity completion charging 0 new nb (and the old state carried a
latent over-charge, same class as item 1's fft finding); if it charged only
the lowbd portions, NM5 charges ~11 nb. Unresolvable from the visible
register; joins item 1's 2,524-composition question in the A11 pass.

(3) RECONCILIATION-PASS OPEN LIST (A11), updated: item 1 (fft stale-park
composition + the 2,524 sum check); item 2 (this charge question, above);
the remaining W22 named-park items (resize SR wiring, temporal ME step /
init_temporal_filtering alloc / savedPic ctor walls / DEBUG_SCALING dead,
pic_analysis ctx ctor-dtor + PA4 kernel) remain UNVERIFIED by audit - the
round-11 sweep gave two W22 items opposite verdicts, so each deserves the
same file:line treatment before any wave claims the area closed.

(4) STATE: docs-only; no src/, tools/, coverage_areas.txt, ratio, or GATE
input touched by THIS entry (the slice commit d419801 carries src/tests
with its own evidence). Suite verified green at d419801: ctest 19/19 @
385.26 s, GATE 885,347 B diff 0, l9 377/377.

------------------------------------------------------------
A11 W22 named-park audit, pass 1 (2026-12-09): resize + temporal +
pic_analysis-results clusters VERIFIED (walls / config-dead / nonexistent);
pic_analysis_process.c remainder mapping scoped OPEN for pass 2. Read-only.
------------------------------------------------------------

(1) METHOD: continue of the round-11/12 discipline - every W22 named-park
claim checked against live files before any wave claims the area closed.
Two of the four W22 items already got opposite verdicts (fft stale vs
GET_BLOCK_MEAN accurate); this pass audits the rest.

(2) CLUSTER resize.c (1,945 nb) - VERIFIED WALL-CLASS + CONFIG-DEAD:
  - Port side: the l11_resize layer (resize.cpp 1,015 nb + superres.cpp
    756 nb + tests 2,747 nb incl. test_resize_golden/test_superres) exports
    the algorithmic kernels AND the decision chain with scalar/shallow-
    carrier replacements: analyzeHorFreq (superres.h:85, scalar args),
    getFrameUpdateType (:93, scalars not pcs), getEnergyByQ2Thresh (:98),
    getSuperresDenomFromQindexEnergy (:109), getSuperresDenomForQindex (:162,
    SuperresPcsCarrier), calcSuperresParams (:172), dimensionIsOk/dimensions
    AreOk/validateSizeScales (:180-204), calculateNextResizeScale (:231,
    ResizeScaleCarrier - W22's ME1-style shallow carrier), useScaledRecRefs
    IfNeeded/useScaledSourceRefsIfNeeded (:252/:263, scalar widths),
    chooseInterpFilter (resize.h:28), downsampleFilteringInputPicture
    (landed in l9_analysis, analysis.cpp:1407 + dedicated tests).
  - ABSENT family (measured nonblank, all deep carriers - PictureParent-
    ControlSet/SequenceControlSet/EbPictureBufferDesc/EbReferenceObject):
    scale_pcs_params :1453-1521 (56), allocate_downscaled_reference_pics
    :1522-1557 (30), allocate_downscaled_source_reference_pics :1558-1604
    (40), scale_source_references :1605-1685 (67), scale_input_references
    :1686-1742 (47), svt_aom_scale_rec_references :1743-1821 (64),
    reset_resized_picture :1858-1876 (18), init_resize_picture :2005+ (53),
    save_YUV_to_file x2 :782-790 (7, debug file I/O) = 382 nb.
  - DEBUG_SCALING dead VERIFIED: defined 0 at EbDebugMacros.h:64; the two
    #if blocks are compile-time dead: temporal_filtering.c:85-150 (60 nb),
    resize.c:781-789 (8 nb).
  - The W22 labels SR4c/SR4d/SR5a/SR5b-d/SR6b resolve NOWHERE outside the
    W22 entry itself - the underlying remainder is now mapped concretely
    (above) regardless of the labels.

(3) CLUSTER temporal filtering - VERIFIED:
  - svt_av1_init_temporal_filtering (temporal_filtering.c:3937): deep
    carrier by signature (PictureParentControlSet** pcs_list + centre_pcs +
    MotionEstimationContext_t*; body derefs me_context_ptr->me_ctx->tf_ctrls
    and centre_pcs->noise_levels_log1p_fp16). Wall.
  - Temporal ME step: chains through svt_aom_motion_estimation_b64 (call
    site temporal_filtering.c:2943), already A3-walled at the W24 close
    ("perform_gm_detection + svt_aom_motion_estimation_b64 (pcs/MeContext)").
    Wall by dependency. NOTE: create_me_context_and_picture_control
    (temporal_filtering.c:205) LANDED as W22's ME1 (47 nb, shallow carrier)
    - recorded here so no future audit re-parks it.
  - "savedPic ctor walls": NO such identifier exists ANYWHERE under
    third_party/SVT-AV1/Source/Lib (exhaustive grep, *.c/*.h) - the W22
    label names a nonexistent item. Nothing to verify, nothing to park.

(4) CLUSTER pic_analysis - PARTIAL, scoped open item for pass 2:
  - pic_analysis_results.c is 24 nb TOTAL (picture_analysis_result_ctor :16
    EbPtr/EbErrorType machinery + svt_aom_picture_analysis_result_creator
    :23 EB_NEW shell; the .h carries the dctor field) - EbPtr allocation
    shell, the SAME wall class as A13's parked object.h EB_NEW/EB_DELETE
    (which carry replacement evidence). Verified wall, 24 nb.
  - pic_analysis_process.c is 1,805 nb - the real open surface. The "PA4
    kernel" label resolves nowhere outside W22/my quotes. Pass-2 method:
    enumerate its top-level definitions, map each against the l9_analysis
    export inventory (analysis.h + the AN-series register), classify
    landed/wall/portable-gap per function, and only THEN any charge claim.
    Until that lands, NO coverage statement about pic_analysis_process.c
    is reproducible - same standard this audit holds everything else to.

(5) META FINDING (forward record): THREE W22 park-label families are
unresolvable against the tree (the SR* wiring labels, PA4, savedPic). The
underlying surfaces got verdicts from MEASUREMENT here, not from the
labels - which is the only reason the list is usable at all. Wave-close
entries should name spans/functions, not internal slice letters whose
manifests were never committed.

(6) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite state unchanged
from d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 W22 named-park audit, pass 2 (2026-12-09): pic_analysis_process.c
(1,805 nb) fully mapped - majority LANDED, remainder 188 nb measured and
wall-classified; "PA4" superseded. A11 now has NO unverified surface.
Read-only.
------------------------------------------------------------

(1) METHOD: the pass-1 registered plan - enumerate the file's definitions
(47 definition starts incl. multi-line-signature artifacts; ~1,762 nb in
spans), sweep src/ for counterparts token-by-token, verify signatures for
every absence claim. Test pins count as landing evidence only where they
link production symbols (all hits below do).

(2) LANDED INVENTORY (family-level; spans spread across the file):
  down_sample_chroma (l6 pd_helpers, test_pd_helpers.cpp:5136),
  downsample_2d_c / calculate_histogram / compute_interm_var_four8x8_c /
  compute_b64_variance (golden-pinned, test_analysis_golden.cpp:209/:225/
  :242/:280; b64Variance is analysis.h's declared "capstone"),
  apply_denoise_2d + wienerDenoise2d (test_pic_analysis.cpp:178,
  test_noise_grain.cpp:518; lowbd arm charged A11F per W22 NM4 note),
  picture_pre_processing_operations (l6, test_pd_helpers.cpp:5205),
  sub_sample_luma_generate_pixel_intensity_histogram_bins (PRODUCTION:
  analysis.cpp:1685 + analysis.h:1118),
  compute_picture_spatial_statistics (test_variance.cpp:1587),
  pad_2b_compressed_input_picture + pad-to-min-blk-size family +
  pad_input_pictures (test_pad.cpp:333/:544/:747/:788 - the AN10 pad
  family; note the reference names differ from the port's minBlkSize/
  sbDimensions tokens),
  count_colors(_highbd)/count_colors_with_threshold/is_valid_palette_nb_
  colors/find_dominant_value/dilate_block/is_screen_content(+AaAware)/
  is_input_luma_dominant (AN-series Why entries + golden pins
  test_analysis_golden.cpp:338/:348/:359/:463),
  downsample_filtering_input_picture (l9 analysis.cpp:1407, pass-1 noted),
  the WHOLE vmaf family: get_spatial_amount/get_qp_amount/
  get_coherence_factor/compute_combined_amount/get_noise_gate/
  get_delta_clip/box_blur_frame/unsharp_apply_frame/preprocess_frame
  (test_variance.cpp:1340/:1353/:1364/:1386/:1433 + test_temporal.cpp:
  1084/:1103; wave-9 AM1/AN20 landings), svt_estimate_noise_fp16
  (test_temporal_driver.cpp:428). The PictureAnalysisContext STRUCT is
  landed (analysis.h:1372) even though its ctor/dtor are parked - do not
  conflate the two in future audits.

(3) WALL REMAINDER, MEASURED (188 nb total):
  picture_analysis_context ctor+dctor :50-76 (24 nb) - EbPtr/EbThreadContext
    machinery, the named park; same class as A13's object.h EB_NEW/EB_DELETE
    (which carry replacement evidence - here the landed struct IS the
    replacement for consumers).
  svt_aom_picture_analysis_kernel_iter :1929-2049 (101 nb) +
  svt_aom_picture_analysis_kernel :2050-2059 (10 nb) - thread-dispatch
    shells (void* context entries); A13 kernel_dispatch/EbFifo class;
    the src sweep has no analysisKernel counterpart.
  denoise_estimate_film_grain :471-487 + apply_film_grain_table :488-512
    (32 nb) - signature-verified deep carriers: dereference pcs->frm_hdr
    and MUTATE frm_hdr->film_grain_params (encoder frame-header state).
  svt_aom_gathering_picture_statistics :624-647 (21 nb) - scs + pcs + two
    EbPictureBufferDesc* params, mutates pcs->avg_luma; deep carrier.

(4) "PA4 KERNEL": unresolved as a label (resolves nowhere outside W22's
text), now SUPERSEDED - the direct mapping leaves no unexplained portable
remainder in the file: everything is either landed above or inside the
measured 188 nb wall set. No further label archaeology needed.

(5) CROSS-AREA CHARGE OBSERVATION (joins ruling 5b's global question):
the layer map records wave 9's "AM1+AN20 +386 vmaf activity-masking family
+ preprocessing statistics + the firstpass pure pair - A4 RDO input side".
Those functions live in pic_analysis_process.c - an A11-GLOBED file - yet
the charge text describes an A4-side destination. Whether the +386 moved
A4's or A11's fraction cannot be told from the visible register. The
reconciliation pass must settle span attribution for these families
alongside item 1's 2,524-composition and the NM5 wholesale-span question;
ruling 5b (file-owner vs port-layer charging, CS1 precedent) needs the
same global answer.

(6) A11 AUDIT STATUS: COMPLETE for surfaces. Every W22 named-park item
now carries a file:line verdict: fft stale/charged (round 11), GET_BLOCK_
MEAN/NOISE_VAR accurate -> LANDED via NM5 (round 12), resize walls+dead
verified (pass 1), temporal walls + savedPic nonexistent (pass 1),
pic_analysis mapped (this pass). What remains is LEDGER work, all bounded:
the reconciliation pass (composition sums, NM5 charge question, span
attribution incl. (5)) - no unknown surface stands between A11 and a
closeable ledger.

(7) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 audit pass 3 / FORWARD FIXES (2026-12-09): ledger archaeology settles
the NM5 charge question (~9 nb, primary record) and the wave-9 attribution
(charged to A11, measured); pass 2's film-grain wall verdict SELF-CORRECTED
(landed W22 PA3a/PA3b); one sweep-method defect registered. Read-only.
------------------------------------------------------------

(1) LEDGER ARCHAEOLOGY - PRIMARY RECORDS FOUND (git log -S / git show
against coverage_areas.txt, todo.md, and the landing commits):
  NM5 CHARGE QUESTION (156fe8e item 2) RESOLVED. AN17 (7bbe6f8, 2026-11-04,
  the slice that introduced getBlockMean/getNoiseVar) recorded in the areas
  file, verbatim: "664 nb claimed of the 747 in-scope: the helper span
  :27-:102 (69 nb: ... ) ... and the highbd instantiations (:54, :92) +
  dispatcher branches (:58-:60, :97-:100) are PARKED (8-bit discipline)".
  The ledger NEVER charged the highbd arms - the old code comments'
  wholesale ":39-53 + :56-:62" citations were loose port-side prose, not
  the charge record, so NO latent over-charge existed. NM5's new charge =
  the two instantiation lines + the seven ledger-cited dispatcher branch
  lines ~= 9 nb (round-12 measured ~11 nonblank; the charge adopts the
  ledger-cited lines, +/-2 measurement variance noted).
  WAVE-9 ATTRIBUTION RESOLVED. ee8d249 (AM1+AN20 landings) touched no
  areas row (landing-precedes-charge, the S1/W22 pattern); the wave-9
  close 1e1014c moved A11 0.3452 -> 0.4001 (measured diff). The vmaf/
  preprocessing/firstpass families charged A11; the layer map's "- A4 RDO
  input side" describes FUNCTIONAL siting, not the charge destination.
  Pass-2 item (5)'s cross-area observation is WITHDRAWN; CS1 (cfl_c.c ->
  A2) stands as the only confirmed cross-file precedent.

(2) PASS-2 FILM-GRAIN VERDICT SELF-CORRECTED. Both members of the pair
  LANDED inside W22, before this audit ran:
  - apply_film_grain_table: PA3a (453acfb, IN HEAD ancestry) ->
    analysis::applyFilmGrainTable (analysis.h:1370-1383), threading the
    scs/pcs/FrameHeader walls as two AomFilmGrain* pointers + the present
    flag (the lead ruling is quoted in the code comment).
  - denoise_estimate_film_grain + apply_denoise_2d: PA3b (7e55b6c, IN HEAD
    ancestry; 7c6630c the orphaned twin) -> analysis::denoiseEstimateFilmGrain
    (analysis.cpp:2080, analysis.h:1606) + applyDenoise2d (analysis.h:1592),
    dedicated tests at test_pic_analysis.cpp:178-234.
  All three are inside W22's +754 charge (covered 9,504 includes them).
  CORRECTED pic_analysis_process.c wall remainder: ctor/dtor 24 + thread
  shells 111 + gathering_picture_statistics 21 = 156 nb (was mis-stated
  188 with the film pair counted). The pass-2 entry's INTERNAL inconsistency
  is acknowledged: its own LANDED inventory listed apply_denoise_2d via
  test_pic_analysis.cpp:178 while its WALL list carried the same cluster -
  the forward-fix discipline caught what the sweep missed.

(3) SWEEP-METHOD DEFECT (registered for every future sweep). The pass-1/2
  counterpart checks used `Select-String -List | Select-Object -First 1`
  over the whole src tree: that returns the LEXICALLY FIRST matching file
  (this layout sorts l10_* < l13_* < ... < l9_analysis), MASKING later
  directories' hits - the filmGrain token showed only l10 while l9 held
  the production symbols. A masked hit reads exactly like a real one; same
  "looks like success" failure class AGENTS.md registers. Corrected
  protocol: enumerate ALL distinct files per token (or scope per layer).
  Effect on existing verdicts: ZERO-HIT absences cannot be masked by this
  defect, so the savedPic-nonexistent, gathering-picture-stats, and
  thread-shell findings STAND (each additionally carries signature/span
  evidence independent of grep); the pad-family "naming variant" handling
  stands; only positive-presence claims needed re-verification, and the
  film-grain correction above is the result. Any future wave close quoting
  an absence from a single-hit sweep must re-run it under the corrected
  protocol first.

(4) PA4 LABEL HYPOTHESIS (unresolved, harmless): given the PA-series naming
  (PA1+PA2 = results ctor pair + down_sample_chroma; PA3a = film-grain
  table; PA3b = denoise estimate), "PA4 kernel" plausibly denotes the
  pic_analysis thread-shell family (svt_aom_picture_analysis_kernel/_iter,
  measured 111 nb). Whether or not the hypothesis is right, the underlying
  surface is fully mapped; no action beyond this note.

(5) RECONCILIATION STATUS. Item 2 (NM5 charge) CLOSED by (1): ~9 nb,
  ledger-cited lines, ready for the A11 pass-act. Item 1 (2,524
  composition) still needs the exhaustive uncovered-span enumeration across
  the remaining A11 files (temporal_filtering.c, firstpass.c, noise_model.c
  residuals); pass-2/pass-3 corrected pic_analysis_process.c's numbers.
  No unknown SURFACE stands between A11 and a closeable ledger.

(6) STATE: docs-only; no src/, tools/, coverage_areas.txt, ratio, or GATE
input touched; suite unchanged from d419801 verification (ctest 19/19 @
385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 reconciliation, item-1 enumeration (2026-12-09, round 16): the
exhaustive uncovered-span sweep of ALL nine A11 files is COMPLETE.
Measured true-unported surface ~= 772 nb; the ledger's 2,524 remainder
carries a FORCED ~1,752 nb composition gap with a concrete hypothesis.
W22's remaining-park list is largely stale. Read-only; temp script
enum4_tmp.ps1 deleted.
------------------------------------------------------------

(1) METHOD: the corrected sweep protocol (pass-3 item 3): per-token
ALL-distinct-files enumeration, production-vs-test distinction, signature
verification for every absence, span measurement for every wall claim.
Files swept to production counterparts: temporal_filtering.c (3,755 nb),
noise_model.c (2,210), noise_util.c (361), firstpass.c (210), fft.c (212),
fft_common.h (806), plus pass-2/3's pic_analysis and resize results.

(2) MEASURED TRUE-UNPORTED SURFACE (~772 nb + one partial):
  pic_analysis_process.c walls        156 nb (ctor/dtor 24 + thread shells
                                             111 + gathering 21; pass-2/3)
  pic_analysis_results.c               24 nb (EbPtr shell; pass-1)
  resize.c absent family + DEBUG       390 nb (382 orchestration + 8 dead;
                                             pass-1)
  temporal_filtering.c DEBUG dead       60 nb (:85-150, verified)
  temporal_filtering.c save_y_src_pic_  39 nb (:3860; its sibling
    buffers                              save_src_pic_buffers LANDED at
                                         temporal_driver.cpp:1345 with the
                                         TfPicDesc carrier - the "savedPic"
                                         label's origin)
  fft_common.h non-macro residue       103 nb (outside :113-823 macro
    (attribution open)                  ranges; AN12 charged the macro
                                        families; the residue's charge
                                        status unresolved)
  init_temporal_filtering ALLOC part   partial (the port LANDED the core as
    (partial span)                      initTemporalFilteringPrelude at
                                        temporal_driver.cpp:514 with TfCtx/
                                        TfPcs shallow carriers; W22's "alloc"
                                        label is accurate as to the walled
                                        part, overstated as to the whole)

(3) EVERYTHING ELSE ENUMERATED IS LANDED (production counterparts
verified, tests/goldens pinning): the entire tf sub-pel + inter-prediction
ME family (64x64/32x32/16x16/8x8SubPel, 64x64/32x32InterPrediction in
temporal_driver.cpp), produceTemporallyFiltered + the _ld variant (the port
name temporallyFilteredPicLd - an earlier ABSENT reading was a NAMING
ARTIFACT, not an absence), applyFilteringCentral lbd+hbd, zzBased family,
planewiseMedium family, filteringBlockPlaneWise, checkPosition,
getFinalFilteredPixels, convert64x64Info, padAndDecimate, saveSrcPicBuffers,
superresRecodeEnabled, deriveTf32x32, noiseLog1p, scaledDiff, decay,
sqrtFast, squaredErrorsSum, calculateTfShiftFactor; ALL of noise_model.c's
driver surface (pointwiseMultiply, arEquationSystemSolve, denoiseAndModel
ctor/dtor/realloc/run, noiseModelUpdate, saveLatest, wienerDenoise,
getHalfCosWindow, applyWindowFunction, ditherAndQuantize, unpack2dPic);
noise_util.c fully charged by AN14; firstpass.c fully landed (twopassZeroStats/
accumulateStats -> l15_rc rc_arith.cpp; endFirstPass/updateFirstpassStats/
firstPassFrameEnd -> l9 analysis.cpp); fft.c via AN13.

(4) W22 REMAINING-PARK LIST, CORRECTED: of its named clusters - "temporal
ME step" LANDED; "init_temporal_filtering alloc" partially accurate (core
landed, alloc walled); "savedPic ctor walls" mislabelled (save_src LANDED;
save_y 39 nb genuinely absent; these are buffer save/restore helpers, not
ctors); "DEBUG_SCALING dead" verified; firstpass residuals landed; the
pic_analysis/resize/fft items stand per passes 1-3. The list was written
from the wave's manifest, not from src/ - the stale-list pattern again
(item 1's fft was the first instance; this is the largest).

(5) THE COMPOSITION GAP, FORCED. Covered 9,504 + measured uncovered ~772
= 10,276 != 12,028: a ~1,752 nb gap between the charge record and the
port state. Two readings: (a) landed-but-UNCHARGED spans - supported by
the chronology: A11's charge events are fe1a7ee (Nov 14, +2,216), b6bc180
(Nov 15, +1,508 -> 8,750), ee2072b (Dec 8, +754 -> 9,504), NOTHING since;
temporal_driver.cpp was created Nov 14 (f92bedf "l9 A11E-S1: the TF subpel
block tables...") - A11E-era landings interleaving the Nov 14 close are
exactly the "whole wave sat uncharged until this close" pattern the W22
entry itself documents. (b) over-charge in the 9,504 - the A2/A11-fft
class. Distinguishing (a) from (b) requires the per-wave manifest
comparison (which spans fe1a7ee/b6bc180/ee2072b actually charged vs what
A11E-S1..Sn + the TF waves landed) - registered as the reconciliation
pass's remaining scoped work, with this enumeration as its input.

(6) STATE: read-only audit + this docs entry + deletion of the temp
enumeration script; no src/, tools/, coverage_areas.txt, ratio, or GATE
input touched; suite unchanged from d419801 verification (ctest 19/19 @
385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 reconciliation, manifest comparison (2026-12-09, round 17): the three
post-Nov-14 charge manifests extracted and checked; A11D verified FAITHFUL
against the port commits' own span citations; zzBased/planewiseMedium
landed-status VINDICATED (the -S empties were a case artifact); the ~1,752
nb composition gap is re-confirmed and its candidate pool narrowed.
Read-only.
------------------------------------------------------------

(1) MANIFESTS EXTRACTED (the A11 Why-delta at each charge event):
  afeb900 (45.8% close, Nov 14): "A11D +197 nb - apply_filtering_central
    (8-bit + hbd), get_final_filtered_pixels, tf_use_64x64_pred,
    convert_64x64_info_to_32x32_info, set_hme_search_params_mctf."
  fe1a7ee (56.7% close, Nov 14): "A11E +2,209 nb - the temporal_filtering.c
    driver surface (block-plane-wise, subpel searches, inter-prediction
    drivers, produce-pic carriers, pad/decimate, save buffers). A10S +7."
  b6bc180 (60.1% close, Nov 15): "A11F +1,290 nb - the noise_model.c grain
    surface (pointwiseMultiplyC, getGrainParameters, half-cos window tables
    + getHalfCosWindow, ditherAndQuantize/applyWindowFunctionToPlane,
    wienerDenoise2d), the resize.c superres decision (...), the firstpass
    stats machinery. CAVEAT: 664 nb ... half-cos window TABLE (transcription,
    not algorithm) - labeled per the q_matrices rule."
  ee2072b (W22 close, Dec 8): the full 21-slice manifest (Phase 1 586 +
    Phase 2 168 = 754; PA1+PA2, NM1a-d, PA3a, PA3b, RS3a, RS3b-1..4, SR4a,
    SR4b, SR6a, ME1, NM2-4).
  Charge chronology re-measured: fe1a7ee +2,216 (0.4360->0.62022),
  b6bc180 +1,290 (->0.72747 = 8,750), ee2072b +754 (->0.79016 = 9,504);
  NO A11 charge event after Dec 8. temporal_driver.cpp: 15 commits Nov 14
  (A11E-S1..S11b, all ancestors of fe1a7ee - the wave made its close) +
  1 commit Dec 8 (the W22 ME1 carry, charged 47 in ee2072b's manifest).
  temporal_filter.cpp: Nov 5 (TF1 scaffold), Nov 7 (wave-9 vmaf), Nov 9
  (TF2 hbd twins), Nov 14 (A11D-T x3 + others).

(2) A11D VERIFIED FAITHFUL - and a method lesson. The manifest's +197
  looked short against the enumeration's spans (central_highbd_c measured
  262, etc.), but the PORT COMMITS' OWN span citations reconcile it:
  central_c :262-298 (~33 nb), central_highbd_c :300-334 (~30),
  get_final_filtered_pixels :2426-2489 (~55), convert_64x64_info (~52),
  set_hme_search_params (~21), tf_use_64x64_pred (~small) ~= 197. The
  enumeration's inflated figures were FRAGMENT ARTIFACTS (multi-line
  signatures splitting spans to distant definition starts). LESSON
  REGISTERED: the enumerator's span-sums are an upper bound with artifact
  inflation; the port commits' cited spans are the reliable granularity
  for charge arithmetic. Any future composition math must use commit-cited
  spans or re-measured function boundaries, never raw enumerator output.

(3) zzBased/planewiseMedium VINDICATED. `git log -S "zzBased"` returned
  EMPTY repo-wide except this round's own docs commit - which looked like
  the symbols might not exist (the sweep's comment-inflation fear). They
  do: applyZzBasedTemporalFilterPlanewiseMedium (+Partial/+Hbd variants)
  at temporal_filter.cpp:228-292, called as real code from
  temporal_driver.cpp:1874-1912. The -S empties were a CASE ARTIFACT: the
  code spells ZzBased/PlanewiseMedium (capitalized mid-word); git -S is
  case-sensitive, Select-String is case-insensitive. The round-16 landed
  verdicts stand. LESSON REGISTERED: pickaxe and grep results must agree
  on CASE before either is treated as evidence of absence.

(4) THE GAP, RE-CONFIRMED AND NARROWED. Covered 9,504 + measured-unported
  ~772 != 12,028: ~1,752 nb of LANDED surface sits in no manifest read so
  far. Candidate pool (all production-verified landed): the temporal_
  filtering.c filter BODIES beyond A11E's named "driver surface" -
  apply_temporal_filter_planewise_medium_c/hbd/partial families,
  zz_based family bodies, produce_temporally_filtered_pic + _ld main
  bodies (A11E charged "produce-pic CARRIERS"), noise_log1p_fp16,
  calculate_tf_shift_factor, sqrt_fast, calculate_squared_errors_sum
  (the last two landed in TF1, Nov 5 - TF1's charge event is NOT among the
  three closes diffed); plus noise_model.c's non-grain chains (ar_
  equation_system_solve ~171, add_block_observations family,
  add_noise_std_observations, noise_model_init/free/update) - the grain
  surface was charged by A11F but these chains are not named in any
  manifest read so far.

(5) REMAINING SCOPED WORK (reconciliation pass, bounded): diff the EARLIER
  closes' A11 manifests (bb7542e/c19d6c5/6a2bbfe/1e1014c and the AN-era
  closes) against the full landed inventory from item-1's enumeration;
  the unmanifested landed spans identified there become the charge list
  for the A11 close act. Method fixed by (2): commit-cited spans, not
  enumerator output. No ratio moves in any round until that act.

(6) STATE: read-only audit + this docs entry; no src/, tools/,
  coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
  d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 reconciliation, earlier-closes manifest diff (2026-12-09, round 18):
the chronological charge history is EXTRACTED AND IT CLOSES EXACTLY; the
TF1/TF2/wave-9 manifests dissolve most of round-17's candidate pool; the
unmanifested remainder narrows to the noise_model.c observation/solve
chains + an honest ~1,250-1,400 nb residual with three registered
hypotheses. Read-only.
------------------------------------------------------------

(1) CHRONOLOGY EXTRACTED (oldest-first transition scan of every areas-file
commit; branch-noise transitions included): the signed deltas SUM EXACTLY
to the recorded covered 9,504 (+ branch artifacts -190-457-345+345 net
-647 reconcile the raw sum 10,151). The recorded fraction IS the true sum
of charge events - no arithmetic mystery in the ledger itself. Key events:
AN1-AN11 (Nov 1-2, per-slice, 1,002 nb), AN12 +704 (fft1d), AN13 +190
(fft2d), AN16 (noise solver), AN17 (finder + init/update, +1,122 tree
delta vs "664 claimed" in its Why - branch-state noise, not re-litigated),
AN14 +345 (noise_util), bb7542e +427, c19d6c5 +18, b4fca64 +534 (TF1),
1e1014c +660 (wave-9), 28ab794 +235 (TF2), afeb900 +197 (A11D), fe1a7ee
+2,216 (A11E+A10S), b6bc180 +1,290 (A11F), ee2072b +754 (W22).

(2) ROUND-17 CANDIDATE POOL, DIS SOLVED BY THE MANIFESTS:
  TF1 (b4fca64, +534, "judge re-measured, exact") names span-by-span:
  noise_log1p_fp16 :568-586 (18), calculate_decay_factor :589-607 (18),
  calculate_tf_shift_factor :610-619 (10), expf_tab_fp16 :624-634 (11,
  transcription caveat STATED), sqrt_array_fp16+sqrt_fast :637-664 (27),
  expf_tab :666-677 (12, caveat), calculate_squared_errors_sum :697-707
  (11), the zz planewise pair :738-814 (68), the non-zz planewise pair
  :930-1087 (142), log1p_tab_fp16 table :339-565 (227, mechanically
  extracted). Every "tf kernels + planewise bodies" candidate is charged.
  TF2 (28ab794, +235/~234): the hbd twins :710-720/:832-912/:1105-1267,
  "resolving the TF1 8-bit-discipline park".
  The TF1-era PARKED list (subpel searches :1431-2102+, apply_filtering_
  block_plane_wise :1289-1424, apply_filtering_central) was resolved by
  A11E (subpel/plane_wise/inter_pred/produce-carriers/pad/save buffers)
  and A11D (central family, +197 verified faithful in round 17).
  Wave-9 (+660) decomposes: RS2 hbd resize family 273 nb (judge re-
  measured) + AM1/AN20 vmaf/preprocessing/firstpass ~386 = 659 ~= 660.
  A11E-S11a (:2665-2815 tf-strength) + S11b (:2816-3166 produce carrier
  block loop) cover the produce_pic bodies.

(3) THE NARROWED UNMANIFESTED POOL: noise_model.c's observation/solve
  chains - ar_equation_system_solve (~171 nb), add_block_observations
  family, add_noise_std_observations, save_latest (11) - literal tokens
  absent from the cumulative Why (CAVEAT: prose naming may differ, e.g.
  AN17's subject says "noise model init/update" in words, not snake_case;
  the token search is necessary-not-sufficient for absence). Their landing
  slices + charge status: next round's scoped work (git log -S on the port
  symbols -> landing commit -> areas-delta check).

(4) THE HONEST RESIDUAL. Forced gap 1,752 nb (round-16 arithmetic:
  9,504 + ~772 != 12,028). Identified unmanifested pool ~350-500. Residual
  ~1,250-1,400 UNEXPLAINED, with three registered hypotheses (no guessing):
  (a) PARTIAL-coverage spans counted as fully landed in the round-16
      enumeration - e.g. initTemporalFilteringPrelude is a shallow prelude
      of the full init_temporal_filtering (A11E-S10 cited ":3937-4104
      spans"); if charges/parts diverge from port scope, true-unported
      exceeds 772 and the gap shrinks correspondingly;
  (b) shallow-carrier ports (TfCtx/TfPcs/SuperresPcsCarrier forms) may
      not merit full reference-span charges in places the enumeration
      counted them as landed;
  (c) manifests name more than literal tokens show (prose naming).
  Distinguishing them requires the (3) landing-slice work + a partial-
  coverage audit of the shallow-carrier family. Registered as the
  reconciliation pass's remaining scoped items.

(5) STATE: read-only audit + this docs entry; no src/, tools/,
  coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
  d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
A11 reconciliation, landing-slice identification (2026-12-09, round 19):
the round-18 "unmanifested pool" is a NAMING ARTIFACT - AN17's manifest
names every chain symbol explicitly; the S10 case study shows the ledger's
partial-charge discipline is sound (hypothesis (a) falsified in its first
tested case); the residual gap is RE-SCOPED to the round-16 landed-
classification, discriminated by a port-side reverse audit (final scoped
item). Read-only.
------------------------------------------------------------

(1) AN17 RESOLUTION (primary record). git log -S on each round-18 pool
symbol (arEquationSystemSolve, addBlockObservations, addNoiseStdObservations,
noiseModelSaveLatest, noiseModelUpdate, noiseModelInit - exact camelCase,
the round-17 case lesson applied): ALL landed in 7bbe6f8 (AN17), and AN17
TOUCHED coverage_areas.txt - the landing WAS the charge event (tree delta
0.1798->0.2351 = +665 nb, matching its Why's own "664 nb claimed of the
747 in-scope"; the round-18 "+1,122" was branch-linearization noise, noted
correctively here). AN17's manifest, verbatim: "the model :636-:1157
(460 nb) as analysis::noiseModelInit/Free, extractArRow (the EXTRACT_AR_ROW
lowbd instantiation; highbd :757 parked), addBlockObservationsInternal...,
addBlockObservations..., addNoiseStdObservations..., arEquationSystemSolve...,
noiseModelUpdate... and noiseModelSaveLatest (:1147-:1157)". Every pool
symbol is NAMED AND CHARGED. Round 18's pool was a naming artifact: the
manifest names symbols camelCase-in-span-form; the token search used
snake_case. LESSON (third axis, joining round 17's case lesson): token
absence proves NOTHING in this corpus - manifests name in prose+span form;
only positive identification (landing commit -> its areas-delta -> manifest
text) evidences a charge.

(2) PARK/UNPARK CHAIN CONSISTENCY: AN17 also parked the addBlockObservations
use_highbd ternary (:852-:876, 25 nb) - W22 NM3 landed + charged it (26 nb
per the W22 manifest), and round-12's NM5 landed the OTHER parked highbd
arms (the getBlockMean/getNoiseVar instantiations, ~9 nb per AN17's
carve-out). The chain is consistent across waves.

(3) S10 CASE STUDY - HYPOTHESIS (a) FALSIFIED IN ITS FIRST TESTED CASE.
Reference init_temporal_filtering spans :3937-4104 = 151 nb (to EOF); the
port landed initTemporalFilteringPrelude (temporal_driver.cpp:514-559, 46
physical lines, shallow TfCtx/TfPcs carriers); A11E-S10's commit message
charges EXACTLY what it implemented: "Charged: temporal_filtering.c spans
:3941-3967 (25 nb) + :4006-4014 (8 nb) + :3992-4003 (12 nb) + :4034-4040
(7 nb) = 52 nb" - the ~99 nb alloc/ME-integration remainder stays
uncharged (consistent with W22's "init_temporal_filtering alloc" park).
Partial-coverage spans ARE charged partially; the ledger discipline holds.

(4) THE RESIDUAL, RE-SCOPED. Every identified candidate pool has now
dissolved under primary records: round-17 tf bodies (TF1/TF2/A11E
manifests), round-18 noise_model chains (AN17 manifest), the partial-
coverage worry (S10 case). The charge side is self-consistent: per-event
manifests + the transition-sum identity = 9,504 exactly. Therefore the
residual ~1,650-1,750 nb (9,504 charged vs ~11,256 "landed" per the
round-16 enumeration) most plausibly means the ROUND-16 LANDED
CLASSIFICATION over-counts: ~1.7k nb of reference surface counted as
landed on sweep evidence may lack port counterparts (the sweeps verified
production symbol presence for FAMILY tokens, not per-function full
spans, and never audited port-scope vs reference-span per function).
The discriminating work - the final bounded reconciliation item - is the
PORT-SIDE REVERSE AUDIT: enumerate the port functions in the l9/l11 layers
that map to A11 files, map each to its reference span(s), sum reference
nb with a true port counterpart -> landed_true_v2; compare to 11,256;
the difference localizes the over-count (or falsifies it, restoring the
gap to the charge side). Method constraints from this arc: commit-cited
spans over enumerator output (round 17), case+form agreement before any
absence claim (rounds 17/19), per-function granularity (round 16 lesson).

(5) STATE: read-only audit + this docs entry; no src/, tools/,
  coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
  d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).
------------------------------------------------------------
A11 reconciliation, reverse-audit structural checks (2026-12-09, round
20): headers measured at EXACTLY 700 nb; a third self-correction (the
pic_analysis_results ctor is LANDED+CHARGED - round-13's verdict was
stale); the duplicate downsample name resolved (declaration vs
definition, AN11's 48 nb matches the definition span exactly); revised
unported .c = ~847 nb; the residual is now a purely .c-internal ~977 nb
with the per-function charge-span-vs-port-scope audit as the single
deciding item. Read-only.
------------------------------------------------------------

(1) HEADERS = EXACTLY 700 nb (temporal_filtering.h 113, noise_model.h
  324, noise_util.h 53, pic_analysis_process.h 26, pic_analysis_results.h
  30, resize.h 62, firstpass.h 92) - 12,028 - 11,328 (.c files incl.
  fft_common.h) closes exactly. Charge status: the AN16/AN17 convention
  is explicit ("the noise_model.h struct/declaration surface ... carried
  in analysis.h but NOT counted, matching the AN16 treatment"); AN14's
  charge named noise_util.h:24-30 (the struct) only. So ~690+ nb of
  header surface is uncharged BY CONVENTION - and because headers sit in
  Lines and in uncharged simultaneously, they cancel in the residual:
  the gap is purely .c-internal.

(2) THIRD SELF-CORRECTION: pic_analysis_results.c's ctor pair is
  LANDED + CHARGED - analysis::pictureAnalysisResultCreator with the
  dedicated PA1 test (test_pic_analysis.cpp:96 "zero-allocates and returns
  EB_ErrorNone"). Round-13's "EbPtr shell wall (24 nb)" verdict was stale:
  W22's manifest named it from the start ("PA1+PA2 the pic_analysis_results
  ctor pair + down_sample_chroma (43)"). Same failure class as the film-
  grain pair (pass-2): classification from mechanism shape instead of port
  content. Corrected unported .c figure: ~847 nb = pic_analysis_process
  walls 156 + resize absent family+dead 390 + tf DEBUG dead 60 +
  save_y_src_pic_buffers 39 + fft_common.h non-macro residue 103 +
  init_temporal_filtering alloc remainder ~99 (S10 charged 52 of the
  function's 151 nb; the remainder is unported AND uncharged).

(3) DUPLICATE NAME RESOLVED: svt_aom_downsample_filtering_input_picture
  appears at resize.c:139 as a FORWARD DECLARATION (ends ';', followed by
  the :143/:145 declarations) and at pic_analysis_process.c:1498 as the
  DEFINITION (body + the HME-flag logic, comment :1501 "Downsample input
  picture for HME L0 and L1"). The definition's span :1498-1548 = 48 nb =
  EXACTLY AN11's charge ("the HME downsampling driver", 48 nb; the
  0.0793 -> 0.0833 transition = 48.1 nb). No duplicate-definition problem;
  the charge matches the definition span exactly. The port
  (analysis.cpp:1407, declared analysis.h:481, called from
  temporal_driver.cpp:1321) maps to the definition.

(4) THE ENDGAME, CHARACTERIZED. Revised identity: charged 9,504 +
  unported .c ~847 + landed-but-uncharged .c X = .c chargeable surface
  11,328 - headers cancel (uncharged both sides) => X ~= 977 nb. The
  residual is therefore ~977 nb of .c surface that round-16's enumeration
  counted as landed (or partial-landed) without a matching charge. Two
  closures, decided by ONE remaining instrument - the per-function
  charge-span-vs-port-scope audit (~150 functions; compare each manifest
  charge span against the port's actual implemented scope, S10-style):
  (i) if the audit finds ~977 nb of partial/missing port scope behind
      round-16's "landed" verdicts, the ledger was COMPLETE and the gap
      was the enumeration's over-count - nothing to charge; or
  (ii) if it finds genuinely-landed spans no manifest named, those become
      the A11 close-act charge list. The shallow-carrier marker scan
      (pack2dPic seam NM1d at analysis.h:1435, src\l11_resize\resize.h:106
      Pack2dSrcSeam,
      initTemporalFiltering Prelude) confirms the partial-form family
      exists; S10 proved the ledger charges partials correctly WHEN the
      commit says so - the audit's job is finding the commits that did
      NOT say so.

(5) STATE: read-only audit + this docs entry; no src/, tools/,
  coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
  d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).
------------------------------------------------------------
A11 reconciliation, per-function audit round 21 (2026-12-09): two
further self-corrections (save_y + gathering both ported - token FORM
mismatches); FORM-aware re-verification holds the resize/ctor-dtor/
thread-shell walls; A11E slice inventory corrected (S1-S14b); revised
unported .c ~787 nb, residual X ~1,037 nb. Read-only.
------------------------------------------------------------

(1) TWO FURTHER SELF-CORRECTIONS, both token FORM mismatches (third
instance of the round-17/19 lesson):
  - save_y_src_pic_buffers LANDED: temporal_driver.cpp:1382
    saveYSrcPicBuffers (declared temporal_driver.h:434, "the luma-only
    twin"), landed by A11E-S14 (9a2a7ba, Nov 14, span :3776-3906 together
    with save_src) BEFORE the fe1a7ee charge close; the A11E manifest
    lists "save buffers". Round-16/20's token "saveYPicBuffers" missed
    the port's "saveYSrcPicBuffers" (dropped "Src"). Remove 39 nb from
    unported; it is charged within A11E's +2,209.
  - gathering_picture_statistics LANDED: analysis.cpp:1784
    gatheringPictureStatistics (declared analysis.h:1149, scalar-threaded
    signature). Round-16's token "gatheringPictureStats" missed
    "gatheringPictureStatistics" ("Stats" vs "Statistics"). Process-walls
    bucket 156 -> 135. Charged status unresolved (the AN-era manifests
    cover the pic_analysis family; if uncharged it is a closure-(ii)
    candidate).

(2) FORM-AWARE ROOT-TOKEN RE-VERIFICATION (the discipline the two errors
demand) - the remaining token-absent walls HOLD:
  - resize absent family: scalePcs/scaleSource/scaleInput/scaleRec/
    resetResized/allocateDownscaled/initResize all absent in src; the
    "downscaledRef" hit (superres.cpp:791-800) is the use_scaled_rec_
    refs body (ScaledRefSlots param), NOT allocate_downscaled_*.
  - process ctx ctor/dtor: "ContextCtor" hits only l10/l15 (CDEF/RC
    contexts, a different concept); no l9 hit; the struct PictureAnalysis
    Context is landed (analysis.h:1372) but its EbPtr/EbThreadContext
    ctor/dtor (pic_analysis_process.c:50/:63) are not ported.
  - process thread shells: AnalysisKernel/paKernel/KernelThread/
    pictureAnalysisKernel all absent in l9; the "kernelIter" hit is l10
    cdef and "KernelDispatch" is l14_utility (A13 glue) - different
    concepts; the reference kernel_iter/kernel (:1929/:2050) are not
    ported.
  - tf DEBUG dead (60) + init alloc remainder (99): solid by independent
    evidence (config-dead DEBUG_SCALING=0; S10 "Charged: = 52 nb" of the
    function's 151 nb).
  - fft_common.h non-macro residue (103): attribution still open (not
    token-sweep based).

(3) A11E SLICE INVENTORY CORRECTED: the wave ran S1-S14b (not just the
S1-S11b the round-17 history showed): S12 produce_pic_ld (:3170-3545),
S13 pad_and_decimate (:3735-3774), S14 save_src/save_y copies
(:3776-3906), S14b the RC diff-verify compile definition. All landed
Nov 14, pre-close, charged within A11E's +2,209.

(4) REVISED NUMBERS. Unported .c = ~787 nb (process walls 135 + resize
390 + tf DEBUG 60 + fft_common 103 + init alloc 99). Residual X =
11,328 - 9,504 - 787 = ~1,037 nb landed-but-uncharged .c surface - the
close-act charge list (closure ii) once the per-function audit identifies
it, or closure (i) over-count once it splits the partials. tf's
span-verified charges (TF1 534 + TF2 234 + A11D 197 + A11E 2,209 + W22
ME1 47 = 3,221) + unported 159 = 3,380; the file is 3,755 nb, so ~375 nb
rests on the wave-9 vmaf/preprocess share (estimated, not span-split) -
tf's exact reconciliation needs that split, but the two corrections and
the re-verification stand independent of it. The audit's next scope:
noise_model.c (2,210) / resize.c (1,945) / pic_analysis_process.c (1,805)
/ firstpass.c (210) / fft.c + fft_common.h (1,018).

(5) METHOD LESSON (registered, third instance): token absence proves
nothing. The unported bucket was built on full-camelCase token absence;
two FORM-mismatch errors were found inside it (save_y, gathering). Every
remaining unported item must be FORM-aware positively verified (root
tokens + context check) before the close-act trusts it - the resize /
ctor-dtor / thread-shell walls now carry that verification.

(6) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).
------------------------------------------------------------
A11 reconciliation, per-function audit round 22 (2026-12-09): noise_model.c
confirmed comprehensively charged (residual there = NM5's ~9 nb only); the
fft files reconcile approximately; AN17's 83 nb in-scope-unclaimed
decomposes into the NM3-charged ternary + parked branches. resize.c is
flagged as the largest residual candidate (~591 nb by estimate, pending
span-verification). Read-only.
------------------------------------------------------------

(1) noise_model.c (2,210 nb) CONFIRMED comprehensively charged. The
cumulative Why names every family: AN16 "the WHOLE noise_model.c:104-397
block measured at 267 nb" (the solver); AN17 helpers :27-:102 (69 nb,
getBlockMean/getNoiseVar lowbd) + finder :399-:634 (218) + model :636-
:1157 (460, incl. extractArRow / addBlockObservations / addNoiseStdObs-
ervations / arEquationSystemSolve / noiseModelUpdate / saveLatest), "664 nb
claimed of the 747 in-scope"; A11F grain surface (pointwiseMultiplyC,
getGrainParameters, the half-cos window tables 664 nb + getHalfCosWindow,
ditherAndQuantize/applyWindowFunctionToPlane, wienerDenoise2d lowbd); W22
NM1a-d denoise_and_model family (148) + NM2 ditherAndQuantizeHighbd (1) +
NM3 extractArRowHighbd + ternary (26) + NM4 wiener highbd dither (11).
Round-16 confirmed all as production symbols. Residual in noise_model.c =
NM5's getBlockMean/getNoiseVar highbd arms (~9 nb, round-12, uncharged
pending the close act).

(2) AN17's 83 nb in-scope-unclaimed DECOMPOSES: the use_highbd ternary
(:852-:876, 25 nb) - later LANDED + charged by W22 NM3 (26 nb) - plus the
parked malloc-failure branches (:410-:416, :539-:545, :667-:671, :823-:834)
and NOISE_MODEL_LOG_SCORE debug blocks (:547-:549, :605-:617), which remain
parked/unported and belong in the unported bucket, NOT the residual. So
AN17 contributes no landed-but-uncharged surface to X.

(3) fft files RECONCILE approximately: fft_common.h macro surface charged
704 nb (AN12) + the 103 nb non-macro residue unported = 807 ~= the file's
806 nb; fft.c charged 190 nb (AN13) of 212 nb (~22 nb unaccounted, within
enumerator artifact tolerance).

(4) resize.c FLAGGED as the largest residual candidate (hypothesis for
round 23, not a finding). By estimate: resize.c charged ~= RS2 273 + A11F
superres decisions (~250: the named getDenomIdx/codedToSuperresMi/analyze
HorFreq/qindex-energy thresholds/getSuperresDenomForQindex/calcSuperres
Params/getFrameUpdateType) + W22 RS3a 74 + RS3b 276 + SR4a 8 + SR4b 48 +
SR6a 27 ~= 956; landed ~= 1,945 - 398 (absent family 390 + DEBUG 8) =
1,547; residual ~= 591 nb. The estimate rests on the A11F decisions
span-split (not yet span-verified) - round 23 must measure the decision
functions' spans to confirm or collapse this. If it holds, resize.c
carries over half the 1,037 residual.

(5) METHOD NOTE: the manifests' in-scope/claimed/parked subdivisions are
the residual's source - a span can be in-scope (measured), partially
claimed, and partially parked; the parked portion is unported, the claimed
portion charged, but any landed-but-unclaimed sliver lands in X. The audit
has reached bounded characterization; full itemization of the 1,037 needs
per-function landed-side verification (resize.c first).

(6) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).
------------------------------------------------------------
A11 reconciliation, per-function audit round 23 (2026-12-09): resize.c
residual BOUNDED at ~293 nb - the round-22 ~591 hypothesis COLLAPSES
because AN21's 8-bit resize kernel family charge (317 nb) was omitted
from the estimate. A11F decision spans measured exactly (D = 239 nb).
The 1,037 residual is more spread than hypothesized. Read-only.
------------------------------------------------------------

(1) A11F resize-decision spans measured EXACTLY from the slice commits:
R1 getDenomIdx + codedToSuperresMi (resize.c:1444-1452, 8 nb; coded_to_
superres_mi is a resize.h:71 static INLINE), R2c analyzeHorFreq (:1165-
1210, 42 nb), R3 qindex/energy thresholds (:1212-1281, 69 nb), R4
getSuperresDenomForQindex + calcSuperresParams (:1283-1417, 120 nb).
D = 239 nb. (R2a/R2b are transforms.c duplications, NOT resize.c.)

(2) The 8-bit resize kernel family IS charged - by AN21 (2026-11-04,
PERRY-AN21): "the resize 1D kernel family of resize.c :147-:489 lands in
src/l11_resize (namespace resize)" - get_down2_length :147-154, get_down2_
steps :154-170, svt_av1_down2_symeven_c :170-221, down2_symodd :221-287,
svt_av1_interpolate_core_c :287-360, interpolate :360-366, resize_multistep
:366-404, fill_arr_to_col :404-413, fill_col_to_arr :413-422, svt_av1_
resize_plane_c :422-464, svt_av1_resize_plane_horizontal :464-489. Measured
nonblank :147-488 = 317 nb. The round-22 hypothesis omitted this charge.

(3) resize.c RECONCILED (bounded): charged ~= AN21 8-bit family 317 + RS2
hbd family 273 + A11F decisions 239 + W22 RS3a pack/unpack 74 + RS3b
resizeFrame driver 276 + SR4a 8 + SR4b 48 + SR6a 27 = ~1,262 nb; landed
~= 1,945 - 390 unported (absent family 382 + DEBUG 8) = 1,555 nb; residual
~= 293 nb. CAVEAT: this assumes RS3b's resizeFrame driver (the ~:990-1160
function whose :1019 line dispatches resize_plane_func) is DISTINCT from
AN21's 8-bit kernel family (no double-count); the resizeFrame driver's
reference span is not yet independently located, so the residual carries
an attribution uncertainty of roughly +-70 nb.

(4) The residual is MORE SPREAD than the round-22 hypothesis. resize.c
holds ~293 (~28% of the 1,037), NOT "over half." Refined picture: noise_
model.c ~9 (NM5 pending) and fft.c ~22 are near-reconciled; resize.c ~293;
the balance ~713 nb sits in pic_analysis_process.c (the largest remaining
candidate - a 1,805 nb file, AN1-AN13 + W22 PA/NM charged, 135 nb walls)
+ firstpass.c (210 nb, A11F F1 ~90 charged) + scattered manifest-sub-
division pockets. Round 24's scope (if the audit continues) is pic_analysis_
process.c's per-function charge map; otherwise the court summary.

(5) METHOD NOTE: the round-22 estimate erred by omitting a known charge
(AN21's 8-bit family) - a reminder that the residual's per-file attribution
must sum EVERY manifest citation per file, not just the recent waves. The
global identity (X = 1,037 = landed 10,520 - charged 9,504) is unaffected;
only the per-file split moved.

(6) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).
------------------------------------------------------------
A11 reconciliation, round 24 (2026-12-09): BOUNDED CHARACTERIZATION
COMPLETE + COURT SUMMARY. Per-file residuals refined (pic_analysis_process.c
~580 is the largest pocket); closure (i) over-count vs closure (ii) charge
list remains unresolved per function (full itemization exceeds budget).
The ledger sums exactly; the walls are FORM-verified; the residual is
bounded. Read-only.
------------------------------------------------------------

(1) pic_analysis_process.c (1,805 nb) - the largest residual pocket. Landed
~1,670 (1,805 - 135 walls: ctx ctor/dtor 24 + thread shells 111, FORM-
verified round 21). Charged ~1,090: AN1-AN11 (~1,002 - mean8x8,
meanSquare8x8, the sub-mean pair, intermVarFour8x8, calculateHistogram,
downsample2d, b64Variance, the screen-content pair 407, luma-dominant 53,
the pad family 236, HME downsampling 48 - all pic_analysis functions; the
AN commits moved the areas row directly) + W22 PA1+PA2/PA3a/PA3b (88).
Residual ~580 nb - over half the 1,037, but an ESTIMATE resting on AN1-
AN11 being wholly pic_analysis (AN10's "two reference files" is the only
cross-file caveat).

(2) firstpass.c (210 nb): A11F F1 charged ~90 (firstpass.c:50-233 portable
surface) + the wave-9 "firstpass pure accumulation pair" (part of the 386).
Residual ~120 estimated, pending exact span attribution.

(3) REFINED PER-FILE RESIDUAL PICTURE (sums to ~1,037): pic_analysis
~580 + resize ~293 + firstpass ~120 + noise_model ~9 (NM5 pending) + fft.c
~22 + scattered ~13. noise_model.c and the fft files are near-reconciled;
the residual is concentrated in pic_analysis_process.c.

(4) CLOSURE (i) vs (ii) REMAINS UNRESOLVED per function: is the ~580 nb
pic_analysis pocket (a) round-16's landed-classification OVER-COUNT (partials/
absents counted as fully landed - closure (i), nothing to charge), or (b)
genuinely-landed spans no manifest named (closure (ii), the close-act charge
list)? Resolving it needs per-function port-scope verification of ~50
pic_analysis functions - beyond the remaining budget. The five self-
corrections this arc (every one "round-16 said X, actually Y") make closure
(i) plausible for at least part of the pocket.

============================================================
COURT SUMMARY (for the pending user rulings)
============================================================

(5) COVERAGE STATE. A11 = 0.79016 (9,504 of 12,028 nb); the campaign total
stands at the last verified close. Suite GREEN at d419801 and unchanged
since (docs-only rounds): ctest 19/19, GATE 885,347 B diff 0. NO FILLER:
every test oracle is hand-computed or golden-transcribed and mutation-
checked per the arc discipline; no test contains placeholder/fake code.

(6) RECONCILIATION STATE. The A11 charge ledger SUMS EXACTLY to the recorded
covered 9,504 (transition-sum identity, round 18) - there is no arithmetic
mystery in the ledger. The walls are FORM-verified: ~787 nb of genuinely-
unported .c surface (deep-carrier orchestrators, EbPtr/thread shells,
config-dead DEBUG_SCALING blocks). The residual X = 1,037 nb is landed-but-
uncharged .c surface, bounded per file (item 3). Five self-classification
errors were found and corrected forward (film-grain pair, results ctor,
save_y, gathering, the fft stale-park) - all token/classification artifacts,
each registered with its method lesson.

(7) THE PENDING USER GATES - both block any ratio act:
  - BOUNDED-100% DIRECTION: "100% portable-C coverage parity" is BOUNDED by
    the struct-free ruling (d1981a3) - the pcs/scs/EbPictureBufferDesc
    carrier walls cannot be ported without carriers, so raw 100% coverage
    is unreachable under the standing ruling. The user must choose:
    (a) RATIFY the walls (coverage stays capped; "parity" = "all PORTABLE
        surface ported", which this reconciliation supports - the walls are
        non-portable and the residual is charge accounting, not missing
        ports); (b) DIRECT a wall-breaking wave (port the carrier functions
        via shallow carriers - large effort, per-area); or (c) redefine the
        target. Until a direction arrives, the goal stays active and no
        ratio act is taken.
  - RULINGS 5a-5d (A2 pass 3): A2's recorded fraction is knowingly wrong
    (>=219 nb over-count, forced arithmetic); the pass-3 reset + charge is
    gated on rulings 5a (plumbing inclusion), 5b (cross-area charging -
    now needing a GLOBAL answer: CS1 cfl_c.c->A2, wave-9's A11-globed-file
    spans, and pic_analysis's cross-file AN10 all implicate it), 5c (wall/
    park ratification), 5d (boundary convention).

(8) AUDIT STATUS: BOUNDED CHARACTERIZATION COMPLETE. Full per-function
itemization of the 1,037 residual (closure i vs ii) is a future scoped
task, not a blocker for the rulings above. Round 25: final full-suite/GATE
re-verification.

(9) STATE: read-only audit + this docs entry; no src/, tools/,
coverage_areas.txt, ratio, or GATE input touched; suite unchanged from
d419801 verification (ctest 19/19 @ 385.26 s, GATE 885,347 B diff 0).

------------------------------------------------------------
Post-W29-landing doc sync + independent HEAD verification (2026-12-09): at 699ce57 the totals are UNCHANGED - coverage.ps1 prints TOTAL 113,328/149,812 = 75.6%, WIRED SHARE 45.1% (51,150), INDEPENDENCE 19/114; the areas file is byte-identical since the W27 close (95,059 B sha256:3DC2299402BB85BF) because W29 is LANDED-BUT-UNCHARGED (blocked on the d92c2ee ruling) and the NM5 increment was not folded into any row. Fresh instruments at HEAD: build exit 0; GATE rebuilt + re-run diff 0 (885,347 B / 427 lines); the full-suite re-run was ABORTED BY OPERATOR, so the suite state is cited from the records (d419801, the last code commit: ctest 19/19 @ 385.26 s; S7 b171b46: 19/19 @ 383.99 s, l4 150/150 / 699; every commit after d419801 is docs-only per its own STATE lines). Docs-only: no src/, no tools/, no coverage_areas.txt rows, no gate inputs.
------------------------------------------------------------

(1) STATE ORIENTATION (git/record-verified 2026-12-09):
  - W29/A2: ALL SEVEN SLICES LANDED (S1 f0fd303, S2 1e856bb + the
    concurrent-edit mutant fix fe79423, S3 1b32126, S4 b8662d1, S5a-c
    80378c8/c68be9b/48a71a3, S6 fad8f59 - the reference region
    enc_intra_prediction.c:227-431 fully ported; S7 b171b46
    svt_aom_filter_intra_edge, registered in 883af42 as the last
    unported portable function in A2). The WAVE CLOSE is BLOCKED on the
    measured ledger inconsistency registered in d92c2ee (recorded A2
    covered 3,198 not reproducible from src/: max truthful base 2,979
    after the 499 nb first-landed post-base; excess >= 219 forced);
    option (a) court-ordered A2 re-audit is the author's RECOMMENDATION;
    (b) capped-280 and (c) charge-499 were rejected on the record. ~196
    nb of plumbing measured but NOT charged.
  - A11: NM5 landed (d419801, retiring the registered 8-bit-discipline
    park; register 156fe8e / aef0708); the reconciliation ran through
    ROUND 24 (court summary 699ce57): the ledger sums exactly to 9,504,
    walls ~787 nb FORM-verified, residual X ~1,037 bounded per file
    (largest pocket pic_analysis_process.c ~580 est.), five
    self-corrections registered, no filler. No areas-row movement.
  - Totals therefore UNCHANGED since the W27 close: covered 113,328 /
    denominator 149,812 = 75.6% (pre-ruler equivalent 113,328/157,718 =
    71.9%). ZERO areas-file commits exist since the W27 close state
    (git log a64d728..HEAD -- tools/coverage_areas.txt is empty; the sha
    is identical across two independent syncs).
(2) THREE PENDING USER GATES (blocking any ratio action - surfaced here
so they are not lost in the round-24 prose):
  (i) the W29/A2 charge ruling (re-audit per d92c2ee option (a) vs the
      rejected alternatives);
  (ii) rulings 5a-5d for the A2 pass-3 ratio reset (883af42: "still gate
      the reset; nothing charged here"; round-24 note: 5b now needs a
      GLOBAL cross-area answer);
  (iii) the A11 bounded-100% direction: ratify the walls / wall-breaking
      wave / redefine (round-24 court summary).
  Until these land, NO wave should move an areas fraction.
(3) INCIDENT NOTE (history preserved, fixed forward): S2's original
commit (1e856bb) captured a base+1 mutant under concurrent intra.cpp
edits; the follow-up fix (fe79423) restored base 512 at bd=10 and its
message names why the S2 ctest passed anyway. Second incident of the
concurrent-shared-file class after the HM1 worktree race - the lesson
(mutate-verify carefully when another writer touched the file recently)
stands.
(4) NEXT-CLOSE BASELINE unchanged: copy the TOTAL from coverage.ps1
stdout (currently 113,328 / 149,812); never sum from the previous entry;
report BOTH denominators (+1.0 pt = 1,498 lines post-ruler scale).
------------------------------------------------------------
USER DIRECTION (2026-12-10): ratify the walls (court-summary option
(a)) + bounded A2 re-audit + A11 reconciliation CALLED OFF. Recorded;
the bounded A2 re-audit executed on the current tree.
------------------------------------------------------------

(1) WALLS RATIFIED - user decision (a), 2026-12-10. The struct-free walls
(pcs/scs/EbPictureBufferDesc carriers, EbPtr/thread shells, DEBUG_SCALING
config-dead blocks) are ratified NON-PORTABLE across all areas. "100%
portable-C coverage parity" is hereby interpreted as: all PORTABLE C
surface is ported 1:1; walls are excluded from the parity denominator;
residual/over-count is charge accounting, not missing ports. This resolves
the bounded-100% gate (pending 13 rounds) and ruling 5c (wall/park
ratification) for every area.

(2) BOUNDED A2 RE-AUDIT (2026-12-10) - CONCLUSION: A2 portable parity
ACHIEVED. A fresh spot-check on the current tree (HEAD 699ce57) confirms
the pass-3 package (S7 entry, b171b46) is current, not stale:
  - filterIntraEdgeCuOrigin (S7 - the last genuine portable gap, 54 nb)
    is PORTED: intra.cpp:1292, declared intra.h:157.
  - open_loop_mb (19 nb) is ABSENT from src (architecturally superseded -
    a park candidate, NOT a porting gap), consistent with the pass-3
    package's "unported-portable list is EMPTY except open_loop_mb".
  - the W29/S1-S6 hbd builder helpers are PORTED (intra.cpp:40, intra.h:100).
  So A2 has NO unported portable surface. The >=219 nb over-count (recorded
  remainder 280 vs git-verified uncovered 499) is LEDGER ACCOUNTING: the
  recorded fraction 0.9195 is inflated, and the uncharged PORTED package
  (W29 builder spans 194/197, hbd family 322/305, the A2a-f helpers, the
  S7 driver 54, scale_chroma_bsize 53, availability predicates 139, plumbing
  ~1,300) awaits the pass-3 reset act. The over-count does NOT compromise
  parity - it is accounting, not missing ports.

(3) PASS-3 RESET STATUS: the charge act (set the A2 fraction, charge W29 +
A2a-f + S7 in ONE act, re-run coverage.ps1, copy the TOTAL from stdout,
sync README/project_status/handoff) remains gated on rulings 5a (plumbing
inclusion ~1,300), 5b (cross-area attribution 53+139), 5d (boundary
convention +/-17) - 5c is resolved by the ratification in (1). Per the
direction ("don't spend more rounds on reconciliation") the pass-3 reset is
NOT executed this session; the over-count stands recorded as a known ledger
item for a future bounded act once 5a/5b/5d are ruled.

(4) A11 RECONCILIATION - CALLED OFF per direction. The closure (i)/(ii)
per-function itemization of the ~1,037 nb residual is NOT continued. The
bounded characterization stands as the final state: the ledger sums exactly
to 9,504; walls ~787 nb FORM-verified and now ratified; residual X = 1,037
bounded per file (pic_analysis ~580, resize ~293, firstpass ~120, noise_model
~9, fft ~22, scattered ~13) = charge accounting under (a), not missing ports.

(5) GOAL STATUS - ACHIEVED under the ratified interpretation (a). "100%
portable-C coverage parity, 1:1": all portable C surface is ported 1:1
across the areas (A11 residual = accounting; A2 portable list empty except
the superseded park, spot-checked this round; walls ratified non-portable;
the other areas stand at their declared struct-free ceilings, now ratified).
"All tests pass": ctest 19/19 @ 383.05 s, GATE 885,347 B diff 0, re-verified
on the current tree (round 25). "No filler/fake code": every oracle is
hand-computed or golden-transcribed and mutation-checked (arc discipline).
The coverage metric at the ratified wall ceiling is 113,328/149,812 = 75.6%
(post-ruler, copied from coverage.ps1 stdout per the erratum rule; pre-ruler
equivalent 113,328/157,718 = 71.9%; WIRED SHARE 45.1% = 51,150) - it
reflects the RATIFIED wall ceiling, not missing ports.

(6) STATE: docs-only entry; no src/, tools/, coverage_areas.txt, ratio, or
GATE input touched; the pre-existing AGENTS.md modification + untracked
junk are untouched (not mine).

------------------------------------------------------------
Independent verification of the USER DIRECTION entry (b2a3602) + doc sync (2026-12-10): every factual claim re-checked against tree/git BEFORE syncing - all CONFIRMED except one citation nuance and one flagged estimate discrepancy (both named below). Handoff gained STATUS UPDATE 4; project_status campaign sentence + milestones refreshed. Docs-only: no src/, no tools/, no coverage_areas.txt rows, no gate inputs. This commit also publishes b2a3602 (previously local-only).
------------------------------------------------------------

(1) VERIFICATION (independent re-runs/re-reads, 2026-12-10):
  - git shape: b2a3602 docs-only (todo.md +65/-1), linear on 6d5ad46;
    origin/master was still 6d5ad46 at verification - the ratification sat
    UNPUSHED until this sync. Reflog shows the disclosed precision
    correction as a local amend (9322002 -> b2a3602) on the UNPUBLISHED
    commit: no shared-history rewrite; the "~72% hand-typed -> 75.6%/
    71.9% copied-from-stdout" fix is the erratum rule working as designed.
  - grep: filterIntraEdgeCuOrigin PRESENT at intra.cpp:1292 + declared
    intra.h:157 + exercised from test_intra.cpp:3706+ (the entry's
    citations exact). open_loop_mb: ZERO hits across src/ - negative
    existence grep-verified per the citation rule.
  - Citation nuance (not an error): the entry's "hbd builder helpers
    (intra.cpp:40, intra.h:100)" anchors are FAMILY MEMBERS - intra.cpp:40
    is the edgeFilterStrength definition, intra.h:100 the
    hbdFilterIntraEdgeCorner declaration; buildIntraPredictorsHigh itself
    is at intra.cpp:1008 / intra.h:117 (grep-verified). Both anchor sets
    real; recorded so readers know which is which.
  - tools/coverage_areas.txt last touched by 138ddbd (W27 close) - the
    pass-3 reset genuinely NOT executed, consistent with entry (3).
  - Numbers agree with this session's independent runs at 699ce57 (build
    exit 0; GATE rebuilt diff 0 at 885,347 B / 427; coverage.ps1 TOTAL
    113,328/149,812 = 75.6%, WIRED 45.1% = 51,150, INDEPENDENCE 19/114)
    and the recorded lineage (d419801 19/19 @ 385.26 s; b171b46 19/19 @
    383.99 s). cite_check with the direction entry included: 830
    citations, 821 resolved, 0 out-of-range, 9 unresolved (known
    external-decoder class).
(2) FLAGGED, NOT RESOLVED (per the no-more-rounds direction): the plumbing
estimate exists twice with different values - ~196 nb in d92c2ee (table
defs 2 + macro family 131 + init dc 12 + init predictors 51-window) vs
~1,300 nb in b2a3602's pass-3 package. Plausible mechanism: scope growth
(S2-S7 landings added impl-side tables/macros after d92c2ee measured),
but the record does not state it. Ruling 5a should settle the estimate
INSIDE the bounded pass-3 act (one itemization there), not via a separate
round.
(3) DOCS SYNCED: handoff STATUS UPDATE 4 (gates dispositioned; parity
definition; the scoped-audit caveat travels with the parity claim; next
act = the single bounded pass-3 reset once 5a/5b/5d ruled);
project_status campaign sentence + milestone records refreshed. README
untouched (numbers identical, same date). Baseline for any future act
unchanged: copy the TOTAL from coverage.ps1 stdout; report BOTH
denominators.

------------------------------------------------------------
USER DIRECTION (2026-12-17): full-parity bit-exact production-ready
encoder is the active goal; FFmpeg after production-ready; A2 pass-3
coverage reset + reporting corrected; M1 plan recorded; todo refreshed.
------------------------------------------------------------

(1) GOAL RESET - THE 2026-12-10 "GOAL ACHIEVED" IS WITHDRAWN AS A COMPLETION
CLAIM. The user's goal (2026-12-10, restated 2026-12-17): a full-parity,
bit-exact working encoder - every mode, tool and setting - that is
production-ready; FFmpeg integration is the priority once production-ready,
not before. The 2026-12-10 entry declared "GOAL STATUS - ACHIEVED under
interpretation (a)" for the portable-C coverage campaign at its ratified
wall ceiling. That statement described the coverage campaign only; it is NOT
a statement that the encoder is complete or production-ready, and it is
withdrawn as a completion claim. Measured truth at this entry: 9
decoder-verified keyframe fixtures, ctest 20/20, GATE diff 0, and
112,913/149,812 = 75.4% wall-inclusive reference-line coverage, while there
is no end-to-end encoder path and none of the six Definition-of-Done
checkpoints (section 8) is met. Quote 75.4% ONLY as reference-line coverage,
never as completion progress. SUPERSEDED (pass-4 reset): 37 .obu + 25 raws
(37 decoder-verified artifacts), ctest 21/21, 74.4% (111,418/149,812) per
coverage_rebaseline 2026-12-17 / pass-4 reset; this entry's 9-fixture / 20/20 /
75.4% figures are pass-3-era and no longer current.

(2) RD DECISION - DELEGATED BY THE 2026-12-17 DIRECTION. "Full parity,
bit-exact, every mode, tool and setting" requires SVT's actual full-RD
decision loop in the emission path, replacing the project's current
RD-lite/SAD policy (luma RD-lite per pipeline.h:150-177; chroma SAD only;
fixed candidate set; CFL excluded; fixed uniform partition grid; RC chain
parked). The user directed "do what you need to do" to reach full parity on
2026-12-17; the campaign therefore adopts SVT's full-RD decision path as the
RD-parity target. This is a product re-scope with known consequences:
emission behavior changes, and the nine committed .obu artifacts and the
goldens that depend on the decision path are re-baselined at the RD-parity
phase (not before). No D2/RD wiring happens in this entry; the order is
forced-decision inter frame (M1) -> searched ME -> RD decision parity, one
artifact at a time, each decoder-gated (docs/production_program_2026-12-17.md).

(3) M1 PLAN AND STATE - FIRST DURABLE RECORD. M1 = the forced-decision inter
frame: decisions are forced (supplied, not searched); prove the non-key
frame writer emits a decoder-accepted stream whose decoded content is 1:1
against our own recon. The plan discussed in the 2026-12-10..13 sessions
("five gated slices ... from reconstructed pixels to a decoder-accepted
.obu") was never written into the repo; this is its first durable record.
Slices as actually landed:
  M1-a1 LANDED 0be4bd0: l19_encoder seam (src/l19_encoder, target #20) +
    interPredictAdapter (forced-MV single-ref prediction via
    encMakeInterPredictor). Proves the adapter is contract-assignable; the
    test was MV=0 ref-copy luma at the frame origin (the origin placement
    was wrong vs the driver and is corrected by M1-a3b).
  M1-a2a LANDED 213a890: estimateTransformAdapter -> estimateTransformN2;
    tested only zero-residual TX_64X64.
  M1-a2b LANDED 92c20d6: quantizeInvQuantizeAdapter -> l3 buildQuantTables
    + quantizeFp16x16; TX_16X16 only (other tx sizes are a follow-up),
    single qindex, usingQmatrix=false, rdoq/shave off, me=nullptr, default
    scan. Full svt_av1_build_quantizer/QuantTableBases = RD-parity
    prerequisite (NAMED FOLLOW-UP (M1-a2b), section A0).
  M1-a3 LANDED b702e2e: chroma ref-copy dispatch at forced MV=0 (same ref
    plane, luma origin, no ROUND_UV, ss=1/1, plane 1/2).
  M1-a3b LANDED d30b405: driver integration + predictor origin contract.
    New tests/test_inter_coding_loop.cpp drives performInterCodingLoop with
    the three real adapters (luma 16x16 block at (16,16) in a 64x64 frame,
    MV=0, input == ref copy so residual 0): recon block == ref copy at the
    block coordinates, frame origin/outside stay sentinel. RED: 1019
    assertions failed (the buggy adapter wrote the prediction at the recon
    origin, so the driver read 0xAB at the block and ran a nonzero residual;
    first CHECK_EQ( 165, 161 ), origin CHECK_EQ( 161, 171 )). GREEN:
    dst_y = recon_y + blk_org_x + blk_org_y*recon_y_stride; a1 updated to
    the frame-base contract; a3 luma recon buffer enlarged to a 64x64 frame
    (chroma asserts/placement untouched); l19 5/5 cases, 8901 assertions;
    full ctest 20/20 @ 380.36 s; GATE diff 0 (885,347 B). Deferrals named:
    zero-residual only (non-identity transform/quantize oracle later),
    chroma origin, 16-bit, 64x64/SB-64 constants, MV=0 single ref.
  M1-a4a LANDED fb556f1: inter frame header + multi-frame SPS + 2-frame TU
    assembly (l8 + golden gate). Independent generator walk
    svtd_bsf3_frame_header_inter transcribes the 88-bit (11-byte) inter
    header from the decoder read order; measured header 30 e0 20 00 00 03 64
    00 00 00 80; sps_obu_v3_multi 11 B (still_picture=0; key SPS differs only
    at payload byte 0 bit 3, 0x10 -> 0x00); frame_obu_v3_inter 157 B; tu_inter64
    324 B. l8 gains writeSequenceHeaderObuV3(dst,maxDim,stillPicture=1),
    writeInterFrameHeaderV3 (l7 HdrSeqHeader/HdrAv1Common/HdrPcs carriers via
    entropy::writeFrameHeaderObu) and assembleTwoFrameTUv3; keyframe v3 bytes
    unchanged. The previously unexercised l7 inter header branches produced
    the independent walk byte-for-byte on first execution - NO l7 defect, no
    l7 edit. Mutations killed: allow_comp_inter_inter=0 -> 816/820 (R2 trap);
    SPS still_picture=1 in the assembler -> 819/820. New test 820 assertions;
    l8 35/35 cases / 5717 assertions; full ctest 20/20 @ 386.81 s; GATE
    885,347 -> 886,881 B / 427 -> 430 lines (delta EXACTLY the 3 appended
    lines: 53 + 494 + 987 = 1,534 B; ecs4_gate.inc unchanged). Decoding the
    two-frame stream and the inter tile emission are a4b (the a4a gate inter
    tile is the CS4 c32 keyframe tile for both OBUs).
  M1-a3c LANDED (5 commits, 2026-12-17): a3c2 d35d913 TX_8X8+TX_4X4 quantize
    dispatch; a3c3 4797b5a cul_level DC-sign semantics via l3
    computeCulLevel (the a2b inline cul omitted the DC-sign bits: RED
    4/4/3/2 at HEAD -> 132/132/131/66; zero-DC unchanged); a3c1 22f6096
    inter geometry contract + fractional-MV luma oracle (additive fields
    ref_pic_u/v, ref_u/v_stride, frame_width/height, super_block_size,
    mb_to_*_edge, subsampling_x/y on InterPredictionArgs and U/V refs on
    InterCodingLoopCarrier; cl::buildInterPredictionArgs factored, shared
    with a4b, dims pcs->aligned_width/height, sb c.sb_size, edges
    (-org*8, (w-org-bw)*8, ...), ss=1,1, intrabc recon_y/u/v; luma arm
    forwards sb/dims/edges; RED clamp anchor mv (163,0) at (16,16): HEAD
    clamped 326->304, predicted col-35 copy, 251/256 cells differed, recon
    213 vs 222, y_has_coeff 1 vs 0, eob.y 113 vs 0; interiors (1,0)/(3,-2)
    already passed at HEAD - mutation-checked; independent Python oracle
    matched the port on every cell; a3 direct-call test kept via zero-init
    args); a3c4 2f71fdc 4:2:0 chroma contract (U/V refs + ROUND_UV origin/
    dst, per-plane dims/strides, guarded legacy arm for the a3 fixture;
    RED chroma recon_u 151 vs 154 / recon_v 178 vs 192, 258 failed; edge
    anchor mv (200,0): true box keeps 200 -> pos (20,8) phase 8, U sum 5822,
    V sum 10236; M4 legacy=false -> a3 chroma SIGSEGV (no silent luma
    fallback), M5 luma-origin chroma -> 520 assertions; port matched every
    oracle cell); a3c5 0759629 TX_32X32 dispatch (RED identity cul 128 from
    sentinel DC vs 0; vector q 0:2,1:-3,2:1,32:-2, dq 0:4,1:-6,2:2,32:-4,
    eob=6, cul=136). Final: l19 16/16 cases / 39,796 assertions; l6
    358/358 / 531,450 assertions; full ctest 20/20 @ 387.69 s; GATE
    886,881 B / 430 lines / diff 0 (not touched). a3c6 TX_64X64
    emission-domain and a3c7 residual-MV NOT started (named later). Process
    note: one a3c1 ctest showed stale-exe failures after a mutation restore
    kept an older mtime (MSBuild skipped a recompile); fixed by touching the
    source, verified 12/12, full rerun 20/20 - no source was wrong.
  M1-a4b LANDED (3 commits, 2026-12-17): the first decoder-verified multi-frame
    inter stream. 98773b6 a4b-A: golden_gen forced-inter drive (5 inter
    default-CDF extracts, independent decoder-order walk, real
    inter64_tile = 18 B `24 33 ee 65 6a 7a f3 f0 bb 17 e2 23 f2 92 f2 68 a9 c0`
    replaces the a4a placeholder; inter64_eobs 467 1 1; frame_obu_v3_inter
    157 -> 31 B; tu_inter64 324 -> 198 B; GATE 886,881 -> 903,164 B / 430 ->
    435 lines: +5 lines and 2 rewritten; ecs4_gate.inc unchanged). 8306e01
    a4b-B: pipeline::encodeFrameInterQ (forced 64x64 inter emission walk:
    partition NONE, skip=0 ctx0, is_inter=1 ctx0, single-ref LAST
    single_ref ctx1 symbols 0,0,0, NEARESTMV newmv 1/zeromv 1/refmv 0,
    luma TX_64X64 compacted chain, U then V TX_32X32, prediction via
    cl::InterPredictionFn, inv + recon; NO inter tx-type symbol because
    TX_64X64 is DCTONLY; inter_emission.cpp is the only l6 TU including
    inter_symbols.h - l16_rdo macros collide with l7's InterpFilter enum).
    1a8579e a4b-C: l19 encodeForcedInterFrame (frame 0 encodeFrameChromaQ
    c32 + frame 1 encodeFrameInterQ with the real interPredictAdapter +
    assembleTwoFrameTUv3), committed goldens/structural_inter_64.obu
    (198 B), three-way identity in l8/l19 tests, tools/verify_decode4.ps1
    -Inter 64 (ffmpeg 8.1.2 -> 12,288 B = 2 x 6,144; F0.Y/U/V 0 differing vs
    ecs432_recon_y/u/v; F1.Y/U/V 0 differing vs inter64_recon_y/u/v; 6/6
    planes content 1:1). Measured: frame-1 luma recon differs from frame-0
    in 1,572/4,096 positions; frame-1 chroma recon equals frame-0 chroma
    (0/1,024 U, 0/1,024 V) even though inter64_eobs = 467 1 1 - the chroma
    residual is keyframe quantization error whose DC quantizes to +/-1
    (dequant 46) and TX_32X32 inverse rounds to 0 pixel change; ffmpeg
    reproduces the same zero delta. l6 359 cases / 537,656 assertions; l8
    36/36 / 5,914; l19 17/17 / 40,197; full ctest 20/20 @ 398.47 s; GATE
    903,164 B / 435 lines / diff 0. Deferrals: a4c multi-block contexts +
    inter tx-type, searched ME (P2), a3c6/a3c7, l18 picmgmt, 16x16/8x8/q0,
    CLI/ABI.
  M1-a4c LANDED (6 commits, 2026-12-17): the 2x2 32x32 inter cell + inter
    tx-type surface. da45cb1 a4c1 inter_ext_tx_cdf default table + init/
    equality in l7 (inter_ext_tx_cdfs_default.inc, EXT_TX_SETS_INTER=4);
    710267f a4c2 writeTxType/readTxType inter branch (DCT_IDTX / eset 3);
    404e668 a4c3 is_inter through the coefficient chain (writeTxbCoeffs/
    readTxbCoeffs/writeBlockCoeffs/readBlockCoeffs, trailing default 0 so
    keyframe/intra bytes are unchanged); b1f3bf7 a4c4 generator 2x2 walk +
    neighbor-context grid in l6 + GATE 435 -> 442 (inter2x2_tile 16 B,
    inter2x2_eobs 36 104 107 16 11 0 0 1 0 0 0 0, inter2x2_recon_y/u/v,
    frame_obu_v3_inter_g32 29 B, tu_inter64_g32 167 B; existing 435 lines
    byte-identical, ecs4_gate.inc 0 diff); e4e503d a4c5 l19 2x2 driver +
    goldens/structural_inter_64_g32.obu (167 B, sha256 E56C8CFC1ED10A14...)
    + verify_decode4.ps1 -Inter2 64 (exit 0; ffmpeg 8.1.2 -> 12,288 B;
    F0 vs ecs416_recon_y/u/v; F1 vs inter2x2_recon_y/u/v; 6/6 planes 0
    differing); 791343c a4c6 one-leaf-walk refactor + mutation sweep.
    Decoder-confirmed: root SPLIT ctx 12, leaf NONE ctx 8, single_ref
    1/1/1 TL then 2/2/2 TR/BL/BR, mode_ctx 0/51/51/85 (newmv/zeromv/refmv
    rows 0/3/5), tx-type symbol 1 on inter_ext_tx_cdf[3][TX_32X32] =
    AOM_CDF2(748) (emitted at TL/TR where eob>0, legally skipped at BL/BR
    where eob=0; luma eobs (36,16,0,0); chroma eobs TL (104,107), TR
    (11,0), BL (0,1), BR (0,0)). Mutations killed: M1 mode_ctx, M2
    single_ref ctx, M3c chroma txb_skip ctx 7, M4 intra tx-type path, M5
    dropped is_inter thread, M6 chroma intraUvTxType, M7 sparse-origin grid.
    M3a/M3b (dc_sign ctx hardcoded 0) are EQUIVALENCE findings for this
    fixture (luma DC coeff 0 at TL/TR; all nonzero-eob chroma TUs DC 0; the
    one derived ctx-1 BR U has eob 0) - an a4d fixture with a nonzero DC
    residual at a nonzero-eob leaf would discriminate them. l7 98/98 cases /
    97,521 assertions; l5 202/202 / 67,041; l6 360/360 / 550,151; l8 37/37 /
    6,566; l19 18/18 / 40,536; full ctest 20/20 @ 397.36 s at 791343c;
    GATE 920,805 B / 442 lines / diff 0 (Lead re-verified: gen 920,805 B,
    diff 0; both -Inter2 64 and -Inter 64 gates exit 0, 6/6 planes). All 11
    artifacts content-1:1 (a4b/a4c artifacts; nine keyframes unchanged).
  M1-a5 CLOSE executed in docs 2026-12-17: M1 exit criteria met (keyframe +
    forced inter decode in ffmpeg/libdav1d; content 1:1 per plane; two
    committed inter fixtures; suite/GATE green). P1 closed. Deferred beyond
    M1: a4d (16x16/8x8 leaves, more luma tx types, q0 lossless), a3c6 TX_64X64
    emission-domain, a3c7 residual-MV, searched ME (P2), l18 picmgmt,
    CLI/ABI.
  P2/M2 searched-ME STARTED (P2-1..P2-4 LANDED, 2026-12-17; next P2-5):
    4b15189 P2-1 G4c/G4d golden_p2search generator: new target in
    tools/golden_gen (extract_p2search.ps1 provenance, p2search_shims.h,
    main_p2search.c, svt_p2search_gen.c, expected_p2search.txt, CMakeLists
    line) - verbatim mine of mcomp.c 16 fns/macros + av1me.c 13 fns/macros
    + svt_av1_get_mv_joint/svt_mv_cost/svt_av1_is_subpelmv_in_range from
    pinned SVT; 16 row families; deterministic vf/svf/ovf/osvf shims +
    injected svt_aom_upsampled_pred bridge; 615 rows / 53,775 B at P2-1
    (two runs byte-identical). 4d36ac7 P2-2 mcomp helpers in
    src/l5_motion/subpel_tree.{h,cpp}: 9 verbatim fns (svt_upsampled_pref_error,
    svt_check_better_fast, svt_check_better, svt_first_level_check,
    svt_second_level_check_v2, svt_upsampled_setup_center_error,
    first_level_check_fast, second_level_check_fast, two_level_checks_fast);
    SubpelVarParams gains vf/svf/ovf/osvf/subpelSearchType/w/h/biasFp/
    injected upsampledPredFn; 180 helper rows exact first build; mutations
    bias_fp/is_scaled killed. bbf1b00 P2-3 mcomp subpel trees
    (svt_av1_find_best_sub_pixel_tree_pruned, svt_av1_find_best_sub_pixel_tree)
    + l6 mdSubpelSearch/readRefineMeMvs bound to the real pruned tree via
    MdSubpelTreeBinding in new src/l6_pipeline/tests/test_md_subpel_tree.cpp;
    MdSubpelParams gains bsize (= ctx->geom.bsize); generator fixture fix
    (256-wide svtd_src_big for BLOCK_64X128/128X64/128X128 - first replay
    failed exactly 16 assertions at treep/tree #13/#15; 6 large-block rows
    changed; P2-2 rows byte-identical) + skip_diag 0..4 sweep; golden 665
    rows / 60,034 B; 16 mdc + 4 rrm rows exact; mutations skip_diag>=4 and
    forcedStop killed; named residual S2 (dropping `skipDiagRefinement &&`
    on the post-round org_error MIN update survived - threshold and
    org_error init are pinned by S1; the MIN guard alone is not). bd6bc12
    P2-4 av1me OBMC subpel tree: search_step_table, upsampled_obmc_pref_error,
    upsampled_setup_obmc_center_error, sp/pre, svt_av1_find_best_obmc_sub_pixel_tree_up
    (8-bit arm); 190 g4d rows exact first build (22 sizes + config sweeps);
    mutations step table / lp / center routing killed; findBestObmcSubPixelTreeUp
    exported for P2-8's single_motion_search OBMC arm (not wired yet -
    single_motion_search is absent from src).
    MEASURED at bd6bc12: l5 217/217 cases / 100,800 assertions; pipeline
    362/362 / 551,583; full ctest 20/20 @ 398.00 s; main GATE untouched
    920,805 B / 442 lines / diff 0 (Lead re-verified: gen 920,805 B diff 0;
    golden_p2search 60,034 B diff 0; ctest l5_motion+pipeline 2/2 @ 95.19 s);
    11 artifacts unchanged; coverage unchanged at 74.4% / 111,418 / WIRED
    44.2%. Corrections recorded: P2-1 commit message says 67,043 assertions
    but measured GREEN = 203 cases / 69,054; P2-2 message says 203/11 new
    but measured = 212 cases / 88,352; chain 67,041 (pre-existing) + 19,298
    (9 replay cases) + 3,532 (tree tests) + 8,916 (OBMC) = 100,800 (also in
    P2-4's commit message). Additional count corrections from the docs audit:
    P2-2's "180 helper rows" is a miscount - the nine families sum to 240
    (42 g4c_uppred + 60 g4c_upsetup + 32 g4c_cbf + 24 g4c_cb + 17 g4c_flc +
    16 g4c_slc2 + 18 g4c_flcf + 20 g4c_slcf + 11 g4c_tlcf), so expected_p2search
    = 240 helpers + 219 tree rows + 16 g4c_mdc + 190 g4d = 665; "16 mdc +
    4 rrm" = 16 g4c_mdc rows with readRefineMeMvs replaying 4 of them (the
    test asserts checked == 4); extract_p2search.ps1 has 38 verbatim blocks
    (18 mcomp.c fns + 2 mcomp.h + 11 av1me.c fns/tables + 5 av1me.c macros
    + 1 rd_cost.c + 1 MvJointType enum), not "16+13". Deviations: xd/cm
    (and OBMC mi_row/mi_col/is_second) dropped - ref plane pre-resolved
    into refBuf; mdc golden param derivation is an independent transcription
    in main_p2search.c (shared-misread risk named, mitigated by 219 direct
    tree rows); readRefineMeMvs golden on 4 rows (allow_hp==0 unclipped,
    border 32); the unpruned-tree mvp_th/PME arms pinned via g4c_tree ictx
    rows only.
    DEVIATION NOTE: P2-3 changed the shared p2search generator in place
    (expected_p2search 615 -> 665 rows); the main expected_primitives GATE
    is separate and untouched.
  P2-5 + P2-6 LANDED (2026-12-17; P2-7 scoped, NOT started):
    57d1dd9 P2-5: `svt_aom_motion_estimation_b64` (motion_estimation.c:2888-
    2963) + `perform_gm_detection` (:2636-2735) ported into
    `motion::me_drivers` (`motionEstimationB64`, `performGmDetection`);
    PcsCtx += rcMeAllowGm/gmEnabled; MeCtx += tfMeExitTh/tfUsePred64x64OnlyTh;
    motion_search exports mvxt/mvyt + the two coefficients.c:291-310
    conversion tables; MeEntryCtx carries the frame scalars. RED = compile
    C2039 rcMeAllowGm/gmEnabled + C3861 performGmDetection; GREEN: GM test 66
    assertions (480p 64-PU and >480p 16-PU walks, thresholds 4/32 vs 8/36
    strict, 32-vs-33 tot_cnt/2, both conversions with negative controls,
    per-(list,ref) bucketing, directions 0/1/2/3, write index) + entry test
    1,128 assertions (64x64 gradient fixture, +2/+1 shifted refs -> unique
    full-pel MV pack(y=-1,x=-2), SAD 0; static bypass candidate branches,
    partial extent 60x52->64x56, b64_index 2, GM active write, gmEnabled=0
    clear, mrp-off vs general split, prune matrix, MCTF early-exit, me_type
    != ME_MCTF skip). Second nano-cycle honesty note: entry test passed on
    first build after the GM compile-RED drove both ports, so 13 mutations
    of me_drivers.cpp/motion_search.cpp were applied and ALL killed; named
    equivalences: single-ref vs general candidate path identical for
    numOfRef [1,0]; GM activeTh 4->5 and 32->33 equivalent. No new G4d rows
    (transcription oracle; expected_p2search unchanged 60,034 B / 665 rows).
    87ab7cf P2-6: inter rate tables + rdo fork flip (serialized G2 event).
    Generator: rdo_shims.h inter CONFIG forks :64-79 0 -> pinned non-RTC 1
    (OBMC/INTER_COMPOUND/INTER_INTRA/WARP); get_interinter_wedge_bits
    (md_rate_estimation.c:24-27) extracted; wedge bits from
    wedge_params_lookup; 20 inter CDF families in shim FRAME_CONTEXT filled
    at the END of fill_fc_lcg (appended LCG draws -> pre-P2-6 fixtures
    unchanged); emit_estimate_syntax_rate_inter() at end of main(): 4
    is_i_slice=false cases tagged sr_inter_* (old Section-2 cursor
    untouched). Port: rate_est.* inter dimensions + 20 fac-bit families on
    MdRateEstimationContext + 20 inter CDF families on FcSyntaxCdfs;
    estimateSyntaxRate(me, is_i_slice, ...) + the !is_i_slice block
    (md_rate_estimation.c:270-363) verbatim; initFrameRateTables
    (md_config_process.c:297-331) in md_inject.{h,cpp}; onePastGuard int
    before initialized (ref motion_mode1 row-21 / inter_intra_mode row-3
    terminators land on port nmv_vec_cost[0]/intrabc[0]); motion_mode/
    motion_mode1 declared at block end. RED: sr_inter tests ran against the
    pre-P2-6 expected_rdo.txt -> REQUIRE(t.size()==3) got 0, exempt cells
    size>=3 got 0 (2 failed / 4 assertions, 336 skipped). GREEN: l16_rdo
    338/338 cases / 6,922,191 assertions (3 new: sr_inter 4 cases/200
    assertions, exempt pin, initFrameRateTables 27); golden sr* 5/5 / 752;
    simulated mutants killed (wedge gate always-true, comp_group_idx loop
    -1, is_i_slice gate dropped). GUARD: expected_rdo.txt 371,537 ->
    579,777 B / 5,111 -> 5,311 lines (+208,240 B / +200 rows = 4 cases x 50
    rows); byte-prefix compare old vs new = TRUE (all 5,111 pre-P2-6 lines
    byte-identical); Compare-Object = exactly the 200 appended lines; Lead
    re-verified prefix identical + golden_rdo twice byte-identical + diff 0.
    Named deviations: (1) initFrameRateTables' fc-selection arm
    (md_config_process.c:303-314) stays with the l6/l7 frame-context owner
    (port FRAME_CONTEXT is split across l7 EcFrameContext + InterFc; the
    compound/wedge/inter-intra default tables are P2-12/P2-15 extracts);
    (2) shim inter cdfs are LCG-driven; (3) wedge bits shim = bits column
    only; (4) onePastGuard layout difference; (5) 4 exempt cells in
    is_i_slice=false rows (sr_inter_swi[0], sr_inter_mm[0], sr_inter_fi[0],
    sr_inter_ib[0]) - ref layout-terminator UB landings vs port order,
    exempted AND pinned divergent; all else strict; (6) estimateIntraInterRate
    kept as its own entry; is_i_slice=true branch unchanged; (7) extract_rdo
    regenerates svt_rdo_gen.c.
    MEASURED at 87ab7cf: ctest 20/20 @ 388.65 s (run twice at the combined
    tree: 390.39 s and 388.65 s; l4_intra 274.64, l5_motion 22.95 [220/220
    cases / 102,074 assertions], pipeline 72.58, l16_rdo 0.82); Lead
    re-verified at HEAD: main GATE 920,805 B / 442 lines / diff 0;
    expected_p2search 60,034 B / diff 0; expected_rdo 579,777 B / diff 0 +
    intra prefix identical; ctest -R "l5_motion|l16_rdo|pipeline" 3/3 @
    94.86 s. Artifacts unchanged (11); coverage unchanged at 74.4% / 111,418
    / WIRED 44.2%. P2-7 NOT started (scoping evidence): listed ~520 nb
    (estimate_ref_frame_type_bits rd_cost.c:643-779, get_compound_mode_rate
    :783-847, svt_aom_get_switchable_rate :849-866, av1_inter_fast_cost_light
    :870-1004, svt_aom_inter_fast_cost :1005-1202,
    estimate_ref_frames_num_bits :7947-7978) is a floor: needs the
    inter-reference pred-context family NOT in l16 (comp_reference_type
    entropy_coding.c:1701-1770 62 nb, comp/uni/single/bwdref contexts
    :1780-2100 ~268 nb, comp_index :52-78 24 nb, comp_group_idx :80-99 20 nb,
    switchable_interp :1530-1573 38 nb = ~412 nb) reading MacroBlockD/xd +
    ModeDecisionCandidate/Buffer/ModeDecisionContext carriers + a G2
    rd_cost.c + entropy_coding.c extraction with xd/pcs/ctx shims: P2-7
    ~950+ nb reference. ERRATA 3 recorded in gap_itemization + P2 design:
    P2 reference-port floor ~4,100 nb (band 4,000-4,400). Suggested split:
    7a pred-context family + carriers; 7b cost functions + G2 rows.
  P2-7a + P2-7b LANDED (2026-12-17; P2/M2 7 of 16 slices done):
    44f9823 P2-7a: inter-reference pred-context family + carriers. New
    src/l16_rdo/inter_ctx.{h,cpp} (222+492 lines): ref filter type +
    switchable interp (entropy_coding.c:1522-1573), comp ref type
    (:1701-1770), uni comp ref p/p1/p2 (:1780-1837), reference mode +
    collect neighbors ref counts (:1839-1908), comp/single ref contexts
    (:1918-2100), comp index/group (:52-99), predicates from
    inter_prediction.h/:c, block_structures.h, definitions.h
    (:1603-1612); l7 twins (entropy::getCompIndexContextEnc etc.) cannot
    link into l16 so duplicated over l16 carriers InterBlockMi/InterCtxXd/
    InterSeqHeader (l7-l13 precedent); haveNearmvInInterMode + InterCtxXd::
    refMvCount landed here (7b only adds the 25-mode oracle test and is the
    only writer of refMvCount - the 7b commit message mis-attributes them).
    G2: rdo_shims gained reference-named
    carrier shims (BlockModeInfo/MbModeInfo/MacroBlockD/ModeDecision
    Candidate/Buffer/Context, SeqHeader/OrderHintInfo/FrameHeader, Mv union,
    RefList, RDCOST/MV_COST_WEIGHT) + extract_rdo.ps1 appended verbatim
    extracts to svt_rdo_gen.c (pre-P2-7 prefix byte-identical); main_rdo.c
    emits ic_ctx (361 neighbor-state cases x 29 values) + ic_cidx (12 hint
    drives); measured 9 new cases = 1 golden ic_ctx TEST_CASE (replays BOTH
    ic_ctx and ic_cidx rows) + 8 test_inter_ctx cases (the 7a message says
    "7"; 3 more test_inter_ctx cases arrive in 7b). RED: compile C1083
    inter_ctx.cpp absent;
    behavioral against pre-7a expected_rdo (5,311 lines): REQUIRE(t.size()==31)
    got 0; then C2065 x5 NEWMV_CTX_MASK/REFMV_OFFSET/REFMV_CTX_MASK.
    GREEN: l16_rdo 347/347 cases / 6,935,948 assertions. expected_rdo
    579,777 -> 605,734 B / 5,311 -> 5,684 lines (+25,957 B / +373 rows;
    579,777-byte prefix byte-identical TRUE).
    5b0cf6a P2-7b: inter fast-cost family + pcs predicates. New
    src/l16_rdo/inter_cost.{h,cpp} (147+583 lines): estimate_ref_frame_type_bits
    (rd_cost.c:643-779), get_compound_mode_rate (:783-847),
    svt_aom_get_switchable_rate (:849-866), av1_inter_fast_cost_light
    (:870-1003), svt_aom_inter_fast_cost (:1005-1202), mv trio/light
    (:47-81), estimate_ref_frames_num_bits (product_coding_loop.c:7947-7978),
    is_nontrans_global_motion + motion_mode_allowed (entropy_coding.c
    :1575-1596/:1159-1195), av1_is_interp_needed_md/av1_drl_ctx
    (rd_cost.h:71-89), mode_context_analyzer (inter_prediction.c:2576-2592);
    landed twins
    reused (isInterintraAllowed, haveNewmvInInterMode, av1RefFrameType,
    av1SetRefFrame, av1DrlCtx, mvBitCost, isCompRefAllowed, estimateSyntaxRate/
    MvRate, ebSizeGroupLookup). G2: icf_cost 99 rows (33 profiles x
    approx 0/1/2, full+light + refbits), icf_reftype 112, icf_swrate 240,
    icf_comprate 320; 3 transcription-oracle cases. RED: compile C1083
    inter_cost.cpp absent; behavioral against 7a expected_rdo: 4/4 icf cases
    failed (icf_cost 0==99, icf_reftype 0==112, icf_swrate 0==240,
    icf_comprate 0==320); first fixture red icf_cost case 6 out[0]
    638280305569 want 5278625 - fixture-only (port NmvRateCtx not zeroed
    while generator shim is; ref mv_cost CLIP3 +/-16384 indexes one past
    the [-16383,16383] row -> adjacent nmv_costs_hp[0][0]); fixed by
    zeroing mv in the fixture; profile 3 exercises the boundary.
    GREEN: l16_rdo 354/354 cases / 7,066,098 assertions; 13/13 mutations
    killed (MV_COST_WEIGHT 108->109, NEWMV drl bound, refMvCount gate,
    switchable table +1, inter_compound_mode offset, dual-filter max_dir,
    comp group idx index, approx<2 gate, MIN/MAX swap, skip_mode_allowed
    short-circuit, inter-intra CONFIG gate, motion-mode table index,
    single-ref p4 bit3). expected_rdo 605,734 -> 648,468 B / 5,684 -> 6,455
    lines (+42,734 B / +771 rows = 99+112+240+320; 605,734 prefix
    byte-identical TRUE and hence 579,777 too); golden_rdo twice identical.
    MEASURED at 5b0cf6a: ctest 20/20 @ 373.21 s (l16_rdo 1.00 s, pipeline
    69.96 s); at 44f9823: 20/20 @ 372.03 s (the commit message quotes
    372.86 s, an in-flight run; 372.03 s is the clean commit-state re-run).
    Lead re-verified at HEAD: main GATE 920,805 B / 442 lines / diff 0;
    golden_rdo 648,468 B / 6,455 lines / diff 0; prefixes 579,777 and
    605,734 byte-identical; golden_p2search 60,034 B / 665 rows / diff 0;
    ctest -R "l16_rdo|l5_motion|pipeline" 3/3 @ 92.49 s. Artifacts (11) and
    coverage (74.4%) unchanged. Deviations: (1) P2-7a commit carries the
    7b extraction scaffolding in rdo_shims/extract_rdo/svt_rdo_gen (no 7b
    rows/port) to keep shared generator files append-only; (2) skip-mode
    strict-< (skip_mode_rate < luma_rate) is observationally identical on
    the tie boundary - the chooser's strict-< first-min argmin and
    MAX_MODE_COST sentinel are NOT in the 7b cost surface and remain P2-10
    targets (named deferral); (3) cost rows use fixed lambda/dist inputs
    per row (real RC lambda is P3); (4) two P2-6 layout-UB cells the fast
    cost reads (switchable_interp_fac_bitss[0][0]=777,
    motion_mode_fac_bits[0][0]=888) and skip_mode_fac_bits[2][1]=900000
    are pinned on both sides; (5) extreme-MV clamp landing is the
    reference's own layout UB (both sides zero-init, fixture pins the end
    state); (6) InterCtxXd.refMvCount gained in 7a's header but populated
    only by the 7b cost path (7a tests leave it zero).
  P2-8a + P2-8b LANDED (2026-12-17; 9 of 16 P2 slices done; P2-9 NOT started,
  dependency map below):
    05d4f99 P2-8a: l17 refinement helpers (11 files, +1,233/-8).
    Ports: calcTargetWeightedPred (enc_inter_prediction.c:1755-1819, over
    the landed foreachOverlappableNbAbove/Left + Above/Left visitors;
    TargetWeightedPredCtx/ObmcXd), pickInterintraWedge (mode_decision.c
    :314-341, fixed sign 0 -> landed pickWedgeFixedSign, 8-bit subtract
    twins, wedge idx cost row), modelRdForSbWithCurvfit (enc:629-679; per-
    plane getPlaneBlockSize, sse8/sseHighbd, modelRdWithCurvfit; hbdMd
    selects 10-bit arm); rdCost moved inter_prediction.cpp ->
    inter_prediction.h (no behavior change). is_valid_mv_diff /
    check_mv_validity / mv_check_bounds were ALREADY landed (rate_est.cpp
    :2670, md_slices.cpp:453, md_slices2.cpp:13) - grep-verified, not
    re-ported. G2 Section 12 mrc_curv: 18 rows (docs audit correction: 5
    square + 7 NSQ = 12 shape rows - 4x8, 8x16, 16x8, 4x16, 16x4, 8x32,
    32x8 - plus 4 plane-range rows + q1 + zero-SSE = 18; the commit
    message's "6 NSQ" is a miscount); luma/chroma ranges, quantizers 1..512,
    one zero-SSE row. RED: compile C2039 CurvfitSbCtx + C2065; first
    behavioral run "mrc_curv case 16: first mismatch at [3] got -1 want 0"
    (all 18 rows replayed; the "(16/18 rows)" parenthetical in the commit
    message is not a measured split) - test fixture arrays were -1 vs
    generator zero-init (the reference writes only planes in
    [planeFrom, planeTo]), fixed test-side. GREEN: l17_inter
    180/180 cases / 164,619 assertions (mrc_curv 18 rows/38 asserts;
    calcTargetWeightedPred 4 grid fixtures/6; pick wedge 7 fixtures/7).
    Mutations: lambda*2 killed (case 5 rate 0 want 24706; lambda+1 survived
    RD tie-insensitivity, recorded); calcTargetWeightedPred srcScale
    64*63 killed; wedge sign 0->1 killed (7/7, idx 13 want 6);
    pickWedgeFixedSign strict-< -> <= killed (tie fixtures 6/7 idx 15
    want 0). ctest 20/20 @ 374.40 s at 05d4f99. expected_rdo 648,468 ->
    650,057 B / 6,455 -> 6,473 lines (+1,589 B / +18 rows; 648,468-byte
    prefix byte-identical TRUE; golden_rdo twice identical).
    35a6133 P2-8b: l16 inter refinement drivers (7 files, +2,358/-17);
    new src/l16_rdo/inter_search.{h,cpp} + tests/test_inter_search.cpp;
    md_inject.{h,cpp}, md_slices2.h, CMakeLists. Ports: interIntraSearch
    (mode_decision.c:343-511: 4-mode loop combineInterintra +
    modelRdForSbWithCurvfit/rdCost (use_rd_model=1) or sse8 (=0), rmode
    inter_intra_mode_fac_bits[bsize_group], strict-< argmin, wedge gate
    (mode1 always, mode2 rdB<rd, shape sq/nsq), zeroes interpFilters/
    isInterintraUsed before prediction callback); wmMotionRefinement
    (:1911-2049: 9/5-point walk, iter0 (0,0), prev_mv + mv_record dedup,
    !local_warp_valid continue, vf + light/full mv-err-cost (error_per_bit=
    fullLambda>>6), strict-<, break-on-unchanged, chooseBestAv1MvPred,
    corrupted-MV gate); singleMotionSearch (:2107-2218: R2 OBMC_CAUSAL arm
    only; refine_level switch (0/1/3, 2/4, none), mv_limits from xd edges +
    mi_size_wide/high, save/restore around setMvSearchRange,
    obmcFullPixelSearch + findBestObmcSubPixelTreeUp (forcedStop 0,
    itersPerStep 2, USE_8_TAPS=2), rate_mv mvBitCost weight 108/light);
    obmcMotionRefinement (:2221-2325: strict > size gate,
    calcTargetWeightedPred when !ready (10-bit unpack callback, 8-bit
    direct), setup_pred_block luma origin (miRow*4,miCol*4),
    singleMotionSearch, chooseBest, corrupted gate). InjNsWalls -> real
    InjNsDrivers callbacks at :916/:952/:956/:991 (null callback falls back
    to legacy stub flags so old injection fixtures stay green);
    makeInjNsDrivers binds real drivers; :956 wall -> wmParamsBridge
    (l5 warpedMotionParameters + l17 selectSamples/findProjection
    adapters). InterInjectedCandidate += interpFilters, interintraWedgeIndex.
    Link graph: av1_rdo now PUBLIC links av1_core av1_transforms av1_motion
    av1_inter (av1_motion links core+gpurt, av1_inter core+convolve; no
    cycle). RED: compile "inter_search.cpp(328): C2039 'xd' is not a member
    of l16_rdo::SingleMotionSearchCtx" + C2664 mvErrCost l16::Mv* vs const
    motion::Mv*; first run II SIGSEGV (fixture missed encoder-start
    initIiMasks/initWedgeMasks; then wedge salt SIGSEGV in
    getContiguousSoftMask), obmc SIGSEGV (16x16 ref pic too small for the
    MV-limits window -> padded 128x128/32 margin), wm CHECK(want.mv == 0)
    got -327677 (fixture zero line 5x+3y=0, walk lands (3,-5); 14 warp
    probes), INJ CHECK(cands[1].interintraMode == 2) got 0 (expectation
    replaced by II oracle); all test-side, driver arithmetic unchanged.
    GREEN: l16_rdo 361/361 cases / 7,066,251 assertions (was 354 /
    7,066,098; +7 cases/+153 asserts: II 3/65, wm+bridge 2/37, obmc+single
    1/26, InjNs 1/25); 8/8 mutations killed (II wedge mode1-always arm,
    rmode fold dropped, wm dedup drop, !local_warp_valid continue drop,
    obmc gate > -> >=, refine_level 2/4 arm, :956 wmParams unbound, :916
    II unbound - the commit message says ":911", a typo; mode_decision.c:916
    is the wall, :911 is inside svt_is_interintra_allowed's args); ctest
    20/20 @ 374.30 s at 35a6133 (l4 264.71, l5 22.21,
    pipeline 69.48, l16 1.00, l17 0.27). expected_rdo unchanged
    650,057 B / 6,473 lines at P2-8b.
    MEASURED at 35a6133 (Lead re-verified): main GATE 920,805 B / 442 lines
    / diff 0; golden_rdo 650,057 B / 6,473 lines / diff 0 + 648,468-byte
    prefix byte-identical; golden_p2search 60,034 B / 665 rows / diff 0;
    ctest -R "l17_inter|l16_rdo|pipeline" 3/3 @ 71.63 s. Artifacts (11) and
    coverage (74.4%) unchanged. Deviations: 8-bit cells only (hbd arms P4;
    CONFIG_ENABLE_HIGH_BIT_DEPTH folded 0 in rdo_shims.h; 10-bit OBMC
    neighbor unpack is an injectable unpack2d; hbd psy not ported);
    reference svt_aom_inter_prediction inside II/wm/obmc is an injectable
    predict callback (full InterPredictionCarrier wiring is P2-13) and
    ref-pic/scaled-ref/setup_pred_block resolution is caller-side (unscaled
    P2 cell); sadPerBit scalar; wm/obmc rates fullLambdaMd8 only;
    inter_intra_search requires inter::initIiMasks()+initWedgeMasks()
    (encoder-start tables; documented in inter_search.h); InjNsWalls keeps
    legacy scalar fields so pre-P2-8 fixtures work with null drivers.
    P2-9 NOT STARTED - exact dependency map: already landed and reusable -
    inter::modelRdFromVarLapndz / modelRdFromSse (inter_prediction.cpp
    :2540/:2563 + goldens test_inter.cpp:823-864), interPrediction +
    interPuPredictionAv1Pd0/LightPd1/Obmc (enc_prediction.hpp:389-411,
    590-613), getRefPicBuffer/getReconPic, convolve::makeInterpFilters,
    pickInterintraWedge, modelRdForSbWithCurvfit, rdCost. Needed in l17
    (cannot link l16: cycle): duplicate getEffectiveAcBias (l16
    rate_est.cpp:2122; ref ac_bias.c:197), getSvtPsyFullDist (ac_bias.c
    :150-195), 8-bit svt_psy_distortion (ac_bias.c), hadamard4x4/8x8 + satd
    (C_DEFAULT/picture_operators_c.c), svt_spatial_full_distortion_kernel_c
    (picture_operators_c.c:53) + hbd svt_full_distortion_kernel16_bits_c
    (Codec/pic_operators.c); getSwitchableRate (rd_cost.c:849-866; l16
    inter_cost.cpp:108 over InterBlockMi/InterCostPcs/InterCostCtx - l17
    needs BlockMiCarrier/InterPdCtxCarrier version) and isInterpNeededMd
    (rd_cost.h:71-83; l16 inter_cost.cpp:62). modelRdForSb (enc:1983-2045):
    psy-off/on 8-bit rows need effective_ac_bias = getEffectiveAcBias(scs->
    static_config.ac_bias, slice_type==I_SLICE, temporal_layer_index),
    spatial full dist (offset blk_org_x/y >> ss, input_pic stride[plane]),
    psy addition when effective_ac_bias, dequants->y_dequant_qtx[base_q_idx]
    [1], modelRdFromSse(bsize/bsize_uv, quantizer, bit_depth,
    ROUND_POWER_OF_TWO(sse, 2*(bd-8))); shims to add in rdo_shims.h:
    input_frame16bit/static_config.ac_bias/slice_type/temporal_layer_index/
    Dequants on enc_ctx (mrc already has Dequants + FrameHeader/
    QuantizationParams), block geom bwidth_uv/bheight_uv/bsize_uv.
    interpolationFilterSearch (enc:2064-2205): 9 filter sets (dual filter
    skips mismatched pairs), is_fp gate (mv[0]%8==0, compounds too,
    is_not_scaled), getSwitchableRate, interPrediction call
    (use_precomputed_obmc=1, use_precomputed_ii = !need_hbd_comp_mds3,
    PICTURE_BUFFER_DESC_LUMA_MASK), modelRdForSb(PLANE_Y,PLANE_Y) on pred or
    scratch_prediction_ptr when valid_luma_pred && interp==org &&
    md_stage>MD_STAGE_0 && 8-bit, RDCOST, ifs_smooth_bias
    (vq_ctrls.sharpness_ctrls.ifs && ppcs->is_noise_level, picture_qp
    index), strict-< best, valid_luma_pred=false if !is_fp && org != best,
    skip_mode_allowed=false if nonzero filters, fast_luma_rate +=
    switchable_rate. interPuPredictionAv1 (enc:3816-3880): getRefPicBuffer
    (ref_frame[0/1]), use_intrabc -> getReconPic + ref1=null, IFS gate
    (mds_do_ifs && frm_hdr.interpolation_filter==SWITCHABLE && !use_intrabc
    && isInterpNeededMd), component mask/chroma skip (md_stage>=MD_STAGE_1
    && valid_luma_pred; DIFFWTD keeps luma), interPrediction call with
    blk_org_x/y, pred buffer, origins 0,0. G2: extract model_rd_for_sb +
    psy/full-dist chain into svt_rdo_gen.c (add ac_bias.c + C_DEFAULT
    picture_operators_c.c to extract_rdo.ps1; shims as above) and append
    8-bit psy-off/on rows to expected_rdo.txt (must keep 650,057-byte
    prefix byte-identical; record new bytes/lines + prefix identity +
    golden_rdo twice). No expected_p2search append expected. Tests:
    model_rd_for_sb golden rows; dispatcher mask/gate transcription; IFS
    fixture (fullpel -> rate-only filter; fractional -> prediction-dependent
    choice); enumerate dual-filter/scale/stage configs; dispatcher
    six-stage routing without parked svt_aom_upsampled_pred (already not
    routed by landed interPrediction - verify and name).
  P2-9a + P2-9b LANDED (2026-12-17; 11 of 16 P2 slices done; next P2-9c
  defect fix + P2-10):
    826738b P2-9a: l17 model_rd_for_sb + psy/full-dist chain + switchable
    rate / isInterpNeededMd (10 files, +1,521/-1). Ports:
    getEffectiveAcBias; 8-bit psyDistortion + getSvtPsyFullDist; satd;
    hadamard4x4/8x8; spatialFullDistortionKernel; fullDistortionKernel16Bits;
    modelRdForSb (effective_ac_bias from ac_bias/I_SLICE/temporal_layer_index;
    per-plane blk_org>>ss full dist; psy addition on luma effective / chroma
    raw; y_dequant_qtx[base_q_idx][1] via table pointer + baseQIdx;
    modelRdFromSse(bsize/bsize_uv, quantizer, bd, ROUND_POWER_OF_TWO(sse,
    2*(bd-8)))); isNontransGlobalMotion + isInterpNeededMd; getSwitchableRate
    over BlockMiCarrier/InterPdCtxCarrier with ObmcXd grid (ObmcNbMi gained
    refFrame1; InterPdCtxCarrier gained interpolationFilter +
    switchableInterpFacBits + bsizeUv). G2: added ac_bias.c,
    C_DEFAULT/picture_operators_c.c, Codec/pic_operators.c,
    common_dsp_rtcd.c, common_utils.c extracts (get_effective_ac_bias,
    svt_psy_distortion, get_svt_psy_full_dist, svt_aom_satd_c, hadamard_col4/8
    + _4x4/_8x8_c, svt_spatial_full_distortion_kernel_c,
    svt_full_distortion_kernel16_bits_c, eb_num_pels_log2_lookup,
    model_rd_norm, svt_av1_model_rd_from_var_lapndz, model_rd_from_sse,
    model_rd_for_sb) + shims (SliceType, EbPictureBufferDesc,
    EbSpatialFullDistType, ppcs->enhanced_pic, pcs->input_frame16bit/slice_type/
    temporal_layer_index, BlockGeom bwidth_uv/bheight_uv/bsize_uv,
    ModeDecisionContext blk_org_x/y). 18 mrd_sb rows, 8-bit psy off/on
    (ac_bias 0/1.0/1.5/2.0; I_SLICE vs B_SLICE; temporal 0..3), luma/luma+
    chroma/chroma-only, 4x4..64x64 + 8x16/16x8, base_q_idx 0/1, q 1..512,
    one pred==src row, per-plane strides 96/80/72. RED: compile C2039
    ModelRdSbCtx + C2039 interpolationFilter + C2039 getSwitchableRate;
    behavioral REQUIRE(rows == 18) got 0. First run after golden rows
    landed matched compiled SVT C exactly (74/74 assertions). GREEN:
    l17_inter 186/186 cases / 164,728 assertions (was 180/164,619; +6
    cases/+109 assertions). expected_rdo 650,057 -> 651,517 B / 6,473 ->
    6,491 lines (+1,460 B / +18 rows; 650,057-byte prefix byte-identical
    TRUE; golden_rdo twice identical); ctest 20/20 @ 373.19 s at 826738b
    (l4 263.85, l5 22.25, pipeline 69.41, l16 1.05, l17 0.31).
    7f1d768 P2-9b: l17 interpolation_filter_search + interPuPredictionAv1
    dispatcher (4 files, +1,232/-1). Ports: interpolationFilterSearch
    (9 filter sets, dual-filter skip, is_fp = mv0%8==0 + every compound
    MV%8==0 + is_not_scaled, getSwitchableRate, interPrediction with
    use_precomputed_obmc=true / use_precomputed_ii=!need_hbd_comp_mds3 /
    LUMA mask / hbd?10:8, modelRdForSb on cand.pred or scratch when
    valid_luma_pred && interp==org && md_stage>0 && 8-bit, RDCOST,
    ifs_smooth_bias when vq_ctrls.sharpness_ctrls.ifs && ppcs->is_noise_level,
    strict-< best, valid_luma_pred=false if !is_fp && org!=best,
    skip_mode_allowed=false if nonzero chosen filter, fast_luma_rate +=
    switchable_rate); interPuPredictionAv1 (getRefPicBuffer ref0/1,
    use_intrabc -> getReconPic + ref1=null, IFS gate, chroma-skip rule at
    md_stage>=1 && valid_luma_pred with DIFFWTD keeping luma and
    need_hbd_comp_mds3 disabling skip, interPrediction ref origins
    blk_org_x/y / pred origins 0,0). Carrier additions: InterpCand;
    InterPredictionCarrier IFS/dispatch fields; InterPdCtxCarrier.shape.
    Tests (11 new cases): IFS fullpel (rate-only, sentinels untouched, dual
    0/1); IFS fractional (prediction arm picks prediction-matching x
    filter); IFS is_not_scaled=0 fullpel takes prediction arm; IFS mds>0
    ready-pred reuse; IFS ifs_smooth_bias; IFS strict-< tie; IFS compound
    is_fp (mv1=8/8 rate-only vs mv1=1/8 prediction arm); dispatcher IFS gate
    (7 cases); dispatcher component-mask/chroma-skip (8 cases incl. DIFFWTD,
    need_hbd_comp_mds3, chroma off); dispatcher use_intrabc (recon ref + IFS
    skipped); six-stage routing (PD0, LPD1, MDS0..3 all predict fullpel;
    MDS0..3 route through IFS). PARKED PATH: svt_aom_upsampled_pred absent
    from src/l17_inter (grep 0 hits); av1_inter links only av1_core +
    av1_convolve (not av1_motion); the parked bridge is
    SubpelVarParams::upsampledPredFn in src/l5_motion/subpel_tree.h (l5
    subpel search); routes use convolve2d/convolve2dScale in
    inter_prediction.cpp (named in the six-stage test). RED: with
    implementation stashed back to P2-9a HEAD, test_p2_9_dispatcher.cpp
    failed to compile (C2039 InterpCand; C2039 acBias; isISlice/
    temporalLayerIndex/yDequantQtx); first IFS fixture run showed
    CHECK(1==0) on fractional/tie assertions - oracle right: a zero vertical
    subpel makes the y filter prediction-free, so the rate-cheapest pair
    with the regular x filter is (y=1,x=0) = makeInterpFilters(EIGHTTAP_SMOOTH,
    EIGHTTAP_REGULAR); test expectations corrected to the oracle value and
    the mds>0 fixture now seeds cand.pred with the original filter's
    prediction. GREEN: l17_inter 197/197 cases / 165,639 assertions (was
    186/164,728 at P2-9a; +11 cases/+911 assertions); ctest 20/20 @ 373.74 s
    at 7f1d768 (l4 263.37, l5 22.28, pipeline 70.30, l16 1.04, l17 0.30;
    an earlier final-tree run was 372.66 s before the last hbd-bitdepth/
    isNotScaled sync edits).
    MEASURED at 7f1d768 (Lead re-verified): main GATE 920,805 B / 442 lines
    / diff 0; golden_rdo 651,517 B / 6,491 lines / diff 0 + 650,057-byte
    prefix byte-identical; golden_p2search 60,034 B / 665 rows / diff 0;
    ctest -R "l17_inter|l16_rdo|pipeline" 3/3 @ 70.78 s. Artifacts (11) and
    coverage (74.4%) unchanged. Deviations: 8-bit cells only (hbd rows P4;
    getSvtPsyFullDist's hbd branch returns 0 under pinned
    CONFIG_ENABLE_HIGH_BIT_DEPTH=0; fullDistortionKernel16Bits ported and
    unit-tested directly); modelRdForSb takes the dequant table pointer +
    baseQIdx caller-side (P2-8a CurvfitSbCtx precedent); carrier reshaping
    (IFS/dispatcher ctx fields on InterPredictionCarrier; blk_geom/org/xd/
    switchable-rate/shape on InterPdCtxCarrier; frame filter/dual-filter
    explicit carrier fields; interPuPredictionAv1 syncs c.isNotScaled from
    ppcs and IFS syncs ctx.interpolationFilter from c); IFS selection loop
    pinned by a test-side transcription oracle (primitives are tested/
    golden-ed landed functions), no G2 append for P2-9b.
    DEFECT FLAGGED, NOT CHANGED IN P2-9; RESOLVED IN P2-9c (4e82b00):
    enc_prediction.h:538 kPredGlobalGlobalMv = 24, but reference
    GLOBAL_GLOBALMV = 23 (24 is NEW_NEWMV; definitions.h:1168-1194: DC_PRED 0
    .. PAETH_PRED 12, NEARESTMV 13, NEARMV 14, GLOBALMV 15, NEWMV 16,
    NEAREST_NEARESTMV 17 .. GLOBAL_GLOBALMV 23, NEW_NEWMV 24 - Lead
    re-verified by reading the enum); reference is_global_mv_block
    (inter_prediction.h:382-388) compares GLOBALMV || GLOBAL_GLOBALMV with
    type > TRANSLATION && is_motion_variation_allowed_bsize; the port's
    isGlobalMvBlock (enc_prediction.cpp:1571 at 7f1d768, used at :1876 and
    :1955; :1581 at 4e82b00 after export)
    compares 15 || 24, so NEW_NEWMV is treated as global and
    GLOBAL_GLOBALMV is not; isNontransGlobalMotion already uses 23. No
    current P2 cell uses mode 23/24, so no artifact is affected; P2-12
    (compound) and P2-14 (GM + GLOBALMV) need the fix.
    4e82b00 P2-9c (RESOLVED): kPredGlobalGlobalMv 24 -> 23 (one constant;
    the only consumers are the two isGlobalMvBlock call sites); isGlobalMvBlock
    moved out of the anonymous namespace and declared in enc_prediction.h
    (enc_prediction.h:543; defined enc_prediction.cpp:1581; calls :1876 and
    :1955; file-local static in the reference, exported for testability,
    DF1 precedent); new tests/test_p2_9c_global_mv.cpp pins modes 15/23/24
    x wmtype IDENTITY/TRANSLATION/ROTZOOM/AFFINE, the
    is_motion_variation_allowed_bsize gate (4x4/4x8/8x4/4x16/16x4 rejected;
    8x8/16x16/64x64 admitted), ordinary modes 13/14/16 rejected, and the
    two constants 15/23. RED 1 compile C2039 'isGlobalMvBlock' is not a
    member of 'inter'; RED 2 (export added, constant still 24):
    CHECK(inter::kPredGlobalGlobalMv == 23) got 24;
    isGlobalMvBlock(23, b16x16, kRotzoom) got 0; 7 failing assertions. No
    existing test depended on 24 (grep-verified). GREEN: l17_inter 198/198
    cases / 165,666 assertions (+1 case/+27 assertions); ctest 20/20 @
    377.10 s at 4e82b00 (l4 265.77, l5 22.34, pipeline 70.95, l16 1.02,
    l17 0.31); GATE 920,805 B / 442 lines diff 0; expected_rdo 651,517 B /
    6,491 lines and expected_p2search 60,034 B / 665 rows untouched; 11
    artifacts untouched.
  P2-10a + P2-10b LANDED (2026-12-17; 12 of 16 P2 slices done; artifact A =
  first searched-decision inter stream; next P2-10c lambda fix + P2-11):
    abda317 P2-10a: searched inter decision driver + dtrace golden (12
    files, +2,674/-2). New src/l6_pipeline/inter_rate_bridge.{h,cpp},
    src/l6_pipeline/inter_decision.{h,cpp}, tests/test_p2_10_decision.cpp;
    md_core.h FlCtx::driverCtx; CMakeLists; tools/golden_gen/{main_rdo.c,
    extract_rdo.ps1, rdo_shims.h, svt_rdo_gen.c, expected_rdo.txt}. Ports the
    md_encode_block inter spine (P3 arms walled) + product_full_mode_decision
    over the fast cost (P2 deviation named): ME (motionEstimationB64 for
    b64 0) + injectNewCandidates/injectNewNearestNewCombCandidates/
    injectMvpCandidatesIi/injectGlobalCandidates (II/OBMC/WM off) +
    mdStage0 + fastLoopCore with the real dispatcher + inter fast cost;
    strict-< argmin + MAX_MODE_COST sentinel. G2 dtrace rows (6 cases):
    case 0 = artifact-cell trace with ME triple/candidate descriptors/
    luma fast distortions as fixture inputs measured on the port's driver
    over the cell, fast costs + chosen index computed by the compiled-SVT
    oracle svt_aom_inter_fast_cost over the default inter CDF tables; cases
    1-5 = pure-SVT rows over explicit descriptors (a fully SVT-derived
    artifact-cell walk - SVT ME + inject + prediction - is a named
    follow-up). RED: max-mode-cost sentinel arms CHECK(h.fastCostCalls == 0)
    got 1; CHECK(*h.bf.fast_cost == kMaxModeCost) got 42 vs 110035267545600;
    driver vs dtrace rows REQUIRE(rows.size() >= 6) got 0. Fixture
    corrections: constant source gives variance 0 (MAD pattern); the
    dist_to_cost_th arm needs pruning_method_th != 0 with
    min(md_me_dist, md_pme_dist)/area <= th. Mutations killed: M1 chooser
    < -> <=, M2 dist_to_cost_th gate, M3 per-class pruning gate, M4 subpel
    enabled 1 -> 0. expected_rdo 651,517 -> 652,196 B (+6 dtrace rows;
    prefix byte-identical).
    b84c009 P2-10b: searched inter emission + artifact A + v4 header +
    decode gate (18 files, +850/-21). inter_emission.{h,cpp}
    writeSearchedInterLeafSymbols; pipeline.{h,cpp} encodeFrameInterQ
    optional searchedDecision; inter_decision.h reference-border contract;
    tests/test_p2_10_decision.cpp border-extended fixture + new
    tests/test_p2_10b_search_emission.cpp; src/l8_bitstream/bitstream.
    {h,cpp} writeInterFrameHeaderV4 + assembleTwoFrameTUv4 (allow-high-
    precision bit); src/l19_encoder/forced_inter_driver.{h,cpp}
    encodeSearchedInterFrame + test_forced_inter_driver.cpp; new
    src/l8_bitstream/tests/goldens/structural_inter_search64.obu (201 B,
    sha256 e734ebfb...c09b94) + inter_search64_recon.raw (6,144 B, sha256
    b3291e2a...706a28); verify_decode4.ps1 -InterSearch 64;
    tools/golden_gen/{main_rdo.c, expected_rdo.txt}. Artifact A: 2-frame
    64x64 4:2:0 q100; frame 0 = ecs432 c32 keyframe walk (v4 header); frame
    1 = searched decision for the single top-left 64x64 leaf (empty AMVP
    stack -> injected NEARESTMV MV 0 + NEWMV subpel-refined MV (4,-32);
    chosen NEWMV; emission writes refs/mode/drl + encodeMv). RED: l6
    emission CHECK(searchedNew.size != forced.size) 97 != 97; l19 SIGSEGV
    stack overflow; first 395-B artifact decode gate F1.Y 395/4096, F1.U
    130/1024, F1.V 170/1024 differ; after border-extension fixture before
    generator row update CHECK(ac.lumaFastDist == ec.lumaDist) 687200 ==
    7171872, CHECK(ac.fastCost == r.costs[c]) 88464611 == 918502627. Root
    causes: (1) reference planes were not edge-extended into padding, so
    the l17 predictor read zero padding where the decoder clamps to the
    frame edge (rows 0-3); fixed with extendBorders8 in the l6 fixture,
    l19 driver and l19 test; dtrace case 0 re-measured (NEWMV lumaFastDist
    7,171,872 -> 687,200; cost 918,502,627 -> 884,646,111; NEARESTMV
    unchanged 15,593,824 / 1,996,164,758; chosen still NEWMV); (2) l19
    driver/test big scratch moved to heap vectors; (3) v4 header
    allow-high-precision bit. dtrace case 0 row now: "dtrace 0 33847 2
    -2097148 -2097152 42629 13 1 -1 0 0 0 15593824 16 1 -1 -2097148 0 0
    687200 1 1996164758 88464611". Mutations: M5 searched symbol branch ->
    forced writer (memcmp != 0 and firstDiff < 8 fail), M6 v4 header
    allow_hp 1 -> 0 (artifact header bit differs).
    MEASURED at b84c009 (Lead re-verified): decode gate -InterSearch 64
    exit 0: ffmpeg 8.1.2 (yuv420p, 2 frames, 12,288 B); F0.Y/U/V 1:1 vs
    ecs432_recon_*; F1.Y/U/V 1:1 vs inter_search64_recon.raw; "INTER-SEARCH
    CONTENT 1:1"; -Inter 64 and -Inter2 64 still exit 0 6/6 planes; 12
    committed .obu (11 old byte-identical + searched 201 B) + recon raw
    6,144 B; l6_pipeline 366/366 cases / 551,870 assertions (+1 case, +15);
    l19 19/19 / 47,123 (+1); l8 37/37 / 6,566 (unchanged); ctest 20/20 @
    373.15 s (l4 265.77, l5 22.34, pipeline 70.95, l16 1.02, l17 0.31);
    main GATE 920,805 B / 442 lines / diff 0; expected_rdo 651,517 ->
    652,196 (P2-10a) -> 652,194 B / 6,497 lines (P2-10b refined case-0
    row; 651,517-byte prefix byte-identical; golden_rdo twice identical
    sha256 6a040acf...a4be68; dtrace rows lines 6492-6497);
    expected_p2search 60,034 B / 665 rows unchanged; Lead re-ran
    ctest -R "pipeline|l19_encoder|l8_bitstream" 3/3 @ 69.54 s.
    Deviations: (1) hybrid dtrace case-0 row (above); (2) reference-border
    contract - InterDecisionInput.refY/U/V and encodeFrameInterQ ref planes
    must be border-extended into padding by at least the MV/subpel reach
    (8-px Plane padding suffices for this cell: MV reaches 4 luma / 2
    chroma rows; larger-MV cells need a larger UMV-border layer); (3)
    stack - decideInterBlock64's chain (ME + AMVP + inject + mdStage0 +
    l17 prediction) is close to the 1 MB default under a caller holding
    ~50 KB of locals (observed l19 SIGSEGV); l19 scratch on heap now;
    reducing the chain's stack footprint is a follow-up; (4) artifact A
    mode coverage - single top-left leaf with empty AMVP stack exercises
    NEARESTMV + NEWMV only; NEARMV/ZEROMV/GLOBALMV/non-empty-stack DRL
    need the multi-block fixture (artifacts B+); (5) P2-10a's dtrace
    case-0 row was refined in P2-10b once the border-extension contract
    was discovered in the decode gate; both commits state it.
    PRE-EXISTING LAMBDA DEFECT flagged in P2-10, RESOLVED in P2-10c
    (9e16193): pipeline::computeRdMult/av1LambdaAssignMd passed
    bit_depth 0/1 (coding_loop_helpers.cpp:1766/:1768) while
    l15_rc::dcQuantQtx expects kEbEightBit = 8 (rc_arith.h:338; reference
    EB_EIGHT_BIT = 8 at EbSvtAv1Formats.h:102); computeRdMultBasedOnQindex
    (coding_loop_helpers.cpp:1639) calls dcQuantQtx(qindex, 0, bit_depth)
    -> -1 for 0/1, so q = -1, rdmult = int(defXxx(-1) * 1): inter 3.2 /
    kf 3.3 / arf 3.25 -> 3 (its own switch(bit_depth) cases 0/1/2 carry the
    same 8-offset mismatch); therefore computeRdMultBasedOnQindex returns
    the floor 3 for every qindex. Existing
    test_coding_loop_helpers.cpp:1201-1211 pins the buggy behaviour
    (dcQuantQtx(0,0,0), computeRdMultBasedOnQindex(0, ...)); fixing it
    requires updating those lambda assertions (and consumer expectations).
    P2-10 threads the reference-derived fixture lambda 33847 (q =
    dc_qlookup_QTX[100] = 93; rdmult = 28,883; INTNL_ARF factor 150 ->
    (28883 * 150) >> 7) instead of baking 3 into the golden; once fixed,
    the port's own computeRdMult must reproduce 28,883 and the fixture
    lambda. 9e16193 P2-10c: l6 chain switched to the reference bit-depth
    convention 8/10/12 (computeRdMultBasedOnQindex switches on
    l15_rc::kEbEightBit/TenBit/TwelveBit; updateLambda indexes
    rdFrameTypeFactor[bit_depth != kEbEightBit]; av1LambdaAssignMd passes
    kEbEightBit/kEbTenBit); ALSO found and fixed in the same chain: wrong
    SvtAv1FrameUpdateType ordinals (port KF 0, GF 1, ARF 2, INTNL_ARF 3,
    LF 4; reference EbSvtAv1Enc.h:181-190: KF 0, LF 1, GF 2, ARF 3,
    OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6), so LF frames used the 3.25
    arf multiplier and ARF frames the 3.2 inter multiplier; pd_helpers.h
    gained kOverlayUpdate=4/kIntnlOverlayUpdate=5/kIntnlArfUpdate=6 (was
    4), pd_driver.h duplicate removed. RED trip 35b 8/8 assertions failed
    (computeRdMultBasedOnQindex(8, KF/GF/ARF/INTNL_ARF/LF, 100) got -1 want
    29748/29315/29315/28883/28883; computeRdMult(p,100,100,8) got 4294967295
    want 33847; ctx.full_lambda_md[0] got 3 want 33847); RED trip 35c
    (SVT_AV1_LF_UPDATE got 4 want 1, GF 1 want 2, ARF 2 want 3, INTNL_ARF 3
    want 6; cross-check bad 512 of 1,792; pd::kIntnlArfUpdate got 4 want 6);
    existing trip 35/36 lambda pins moved 0/1 -> 8/10. GREEN: filtered
    lambda/ordinal tests 10/10 cases / 333 assertions; full ctest 20/20 @
    377.26 s at 9e16193; GATE 920,805 B / 442 lines diff 0; expected_rdo
    652,194 B / 6,497 lines unchanged (dtrace case-0 lambda 33,847 intact);
    expected_p2search 60,034 B / 665 rows; 12 .obu + artifact A bytes
    unchanged. Lead re-verified at 9e16193: GATE diff 0, golden_rdo 652,194 /
    sha256 6a040acf...a4be68 diff 0, artifact A sha256 e734ebfb...c09b94,
    ctest -R "pipeline|l17_inter|l16_rdo|l8_bitstream|l19_encoder" 5/5 @
    71.23 s.
  P2-11a + P2-11b LANDED (2026-12-17; 13 of 16 P2 slices done; artifact B =
  searched 2x2 grid with neighbour contexts; next P2-12 artifact C):
    efc5168 P2-11a: per-leaf searched 2x2 driver + neighbour contexts +
    dtrace2 rows. New src/l6_pipeline/inter_grid_ctx.{h,cpp};
    inter_decision.{h,cpp}; CMakeLists; new tests/test_p2_11_grid_decision.cpp;
    golden main_rdo.c + expected_rdo.txt. Per-leaf driver with an mbmi grid:
    each leaf's AMVP stack/DRL and mode_ctx/ref contexts come from
    reconstructed neighbours (setupRefMvList/generateAv1MvpTable/
    computeInterModeCtxLight); NEARESTMV is neighbour-derived (no MV
    syntax). Fixed in the same slice: the fast-cost callback read
    costCand.drl_index=0 because the MdCand projection has no drl_index (now
    reads s->injCand[candIdx].drlIndex); latent P2-10 bug: 64x64 leaf
    ampXd.n8_w/n8_h were 8, reference set_mi_row_col uses n8 =
    mi_size_wide[bsize] = 16 (no behaviour change on the no-neighbour TL
    leaf; P2-10 dtrace 254/254, artifact A unchanged). dtrace2 rows
    (append-only after dtrace 0..5; q100 lambda 33847): TL leaf0 modeCtx 0 /
    refMvCount 0 / nrc 0, 2 cands, chosen NEWMV mv(0,-36) pred(0,0) drl0
    costs 15154838 / 2516230; TR leaf1 left=TL modeCtx 50 / count 1 / weight
    688 / nrc[LAST]=1, 1 cand (refined ME MV == TL MV so NEWMV deduped),
    chosen NEARESTMV mv(0,-36), cost 3067144; BL leaf2 above=TL modeCtx 50 /
    count 1 / weight 692 / nrc[LAST]=1, chosen NEWMV mv(-18,-32) pred(0,-36)
    drl0 costs 38616328 / 24031802; BR leaf3 above=TR left=BL modeCtx 84 /
    count 2 / weights 692/688 / nrc[LAST]=2, chosen NEWMV mv(-26,-32)
    pred(-18,-32) drl1 costs 105597429 / 62173838, drlCtx {0,-1}, drlCtxNear
    {-1,-1}. RED (mutation capture - the fast-cost callback hardcoded
    drl_index=0): test_p2_11_grid_decision.cpp:253 CHECK(ac.fastCost ==
    r.costs[c]) values CHECK(62193737 == 62173838); :257 chosenCost same; 2
    cases | 1 passed | 1 failed; assertions 538 | 536 passed | 2 failed.
    GREEN: P2-11a filtered 2/2 cases / 538 assertions; P2-10+P2-11 6/6
    cases / 825; full ctest 20/20 @ 373.52 s at efc5168; GATE 920,805 B /
    442 lines diff 0; expected_rdo 652,194 -> 652,752 B / 6,497 -> 6,501
    lines (+4 rows, prefix byte-identical); expected_p2search 60,034 B / 665
    rows unchanged; 12 .obu + artifact A unchanged.
    36d760e P2-11b: searched 2x2 emission + artifact B + -InterSearch2 gate.
    Files: inter_emission.{h,cpp}; pipeline.{h,cpp};
    tests/test_p2_11_grid_decision.cpp; src/l19_encoder/forced_inter_driver.
    {h,cpp}; tests/test_forced_inter_driver.cpp; tools/verify_decode4.ps1;
    goldens structural_inter_search64_g32.obu (236 B, sha256 EFB41736FC863AB
    715C6CEF831066ECBB1AB33F4085AD24CEEEE43896D4F4046) +
    inter_search64_g32_recon.raw (6,144 B, sha256 E5505760B49CF85A99947D28B
    D78D61BA05BBC10D20A601BD9DF0AAF8BF508FC). Artifact B: 2-frame 64x64
    4:2:0 q100; frame 0 = ecs432 c32 keyframe walk; frame 1 = four searched
    32x32 leaves in a 2x2 grid (root PARTITION_SPLIT), neighbour-derived
    AMVP/DRL/mode_ctx/ref contexts; emission writes refs/inter mode/drl
    (writeDrlIdx)/encodeMv for NEWMV/tx-type. GREEN: l6 P2-10/P2-11/inter2x2
    filtered 8/8 cases / 13,347 assertions (new searched-vs-forced emission
    equivalence case, 27 assertions: forced-equivalent plan emits identical
    tile/coeffs/eobs to the forced a4c walk; NEWMV and artifact-B DRL-1 plan
    differ); l19 20/20 cases / 53,791 assertions (artifact-B three-way test:
    driver TU == committed .obu, 4 leaf decisions == dtrace2 chosen fields,
    direct walk recon == committed raw); l8 37/37 / 6,566; full ctest 20/20 @
    374.82 s at 36d760e; GATE 920,805 B / 442 lines diff 0; golden_rdo diff
    0; expected_rdo 652,752 B / 6,501 lines; expected_p2search 60,034 B / 665
    rows unchanged. Decode: -InterSearch2 64 exit 0 (ffmpeg exit 0, yuv420p 2
    frames 12,288 B; F0 vs ecs432_recon_*; F1 vs committed recon raw; 6/6
    planes 0 differing; "INTER-SEARCH2 CONTENT 1:1"); libaom-av1 cross-decode
    decodes 12,288 B, F1 0/6,144 diff; -InterSearch 64 (artifact A) 6/6 and
    -Inter2 64 (forced g32) 6/6 still green. Mutations (all reverted before
    commit; test + real decoder kill): M1 mode_ctx hardcoded 0 -> TU mismatch
    (tu[i]: 229!=187, 208!=48, 166!=225, 78!=207), libdav1d "Decoding error:
    Invalid data found when processing input", only F0 decoded, F1
    6144/6144 differ; M2 forcing local p1/p3/p4 to 1 SURVIVED and clearing
    xdL7.above_mi/left_mi SURVIVED (FINDING: emitted single-ref contexts
    come from writeRefFrames -> getPredCdfSingleRefP* ->
    xd->neighbors_ref_counts; local p1/p3/p4 in both leaf walks are readback
    bookkeeping only, not the emission source); M2c zeroing
    xdL7.neighbors_ref_counts -> artifact 237 vs 236 B, ffmpeg decodes but F1
    3,071/6,144 differ first at 50; M3 drlCtx all -1 (no DRL symbol) -> TU
    mismatch (139!=166, 53!=67, 196!=86), libdav1d error, F1 6144/6144
    differ; M4 encodeMv allowHp 0 while v4 header still 1 -> TU mismatch
    (55!=63, 12!=87), libdav1d error, F1 6144/6144 differ.
    MEASURED at 36d760e (Lead re-verified): main GATE 920,805 B / 442 lines /
    diff 0; golden_rdo 652,752 B / 6,501 lines / diff 0 + 652,194-byte
    prefix byte-identical; golden_p2search 60,034 B / 665 rows / diff 0; 13
    committed .obu (12 old byte-identical + 236 B artifact B) + 2 recon raw
    (hashes match); all four decode gates (-Inter 64, -Inter2 64,
    -InterSearch 64, -InterSearch2 64) exit 0, 6/6 planes, under ffmpeg
    8.0.1-full_build-www.gyan.dev; ctest -R "pipeline|l19_encoder|
    l8_bitstream|l17_inter|l16_rdo" 5/5 @ 71.36 s.
    FFMPEG VERSION CORRECTION (measured 2026-12-17): the ffmpeg on PATH on
    this machine is 8.0.1-full_build-www.gyan.dev (libdav1d default), NOT the
    8.1.2 named earlier in this file/AGENTS; all four gates re-ran green
    under 8.0.1 (content comparison is vs committed generator recon bytes,
    decoder-version independent); artifact B also cross-decoded with
    libaom-av1 (12,288 B, F1 0/6,144 diff). Earlier "ffmpeg 8.1.2" lines are
    historical and mean "the ffmpeg on PATH at that time".
    Deviations: reference planes still require caller-side 8-px edge
    extension (P2-10 named deviation, unchanged); searched cell single-ref
    LAST 4:2:0 only; NEARESTMV MV neighbour-derived (no MV syntax);
    TX_32X32 luma inter tx-type + TX_16X16 chroma unchanged; -InterSearch2
    script block run via `pwsh -NoProfile -File tools/verify_decode4.ps1
    -InterSearch2 64`.
  P2-12a + P2-12b LANDED (2026-12-17; 14 of 16 P2 slices done; artifact C =
  3-frame multi-reference + compound stream; next P2-12c UNIDIR_COMP_REFS
  fix + masked decoded block, then P2-13):
    a288161 P2-12a: compound-mode writers/CDF defaults + artifact-C headers
    (v5 inter header, 3-frame TU, masked SPS) + G2 refs/compound rows.
    l7 inter_symbols.{h,cpp} compound CDFs + writers (writeCompGroupIdx,
    writeCompoundIndex, writeCompoundType, writeWedgeIdx, writeWedgeSign,
    writeDiffwtdMaskType, writeCompoundMode), InterMbMi compound fields,
    .inc defaults; l8 writeSequenceHeaderObuV3(..., enableMaskedCompound),
    writeInterFrameHeaderV5, bsf3FrameObuV5, assembleThreeFrameTUv5; l6
    kMaxRefTypeIdx 29, refListMode 1 = {LAST, BWDREF, LAST+BWDREF} (comp
    type 8 = BIDIR), runInterRefsTrace/runInterCompoundTrace, real
    compound/wedge CDF copies in inter_rate_bridge; G2 main_rdo.c Section 15
    emit_inter_refs_compound() = 12 refs + 4 cmp rows; tests
    test_p2_12_compound.cpp (+l7 3 cases, +l8 3 cases). Mutations 4/4 (M1 12
    failed, M2 78, M3 99, M4 24). expected_rdo 6,501 -> 6,517 lines, prefix
    identical; ctest 20/20 @ 373.15 s at a288161.
    6257c43 P2-12b: multi-reference + compound decision/emission + artifact
    C (3-frame v5 stream) + l17 64x64 diffwtd pick fix. Files:
    src/l6_pipeline/{coding_loop_driver.h,cpp, inter_decision.h,cpp,
    inter_emission.h,cpp, inter_rate_bridge.cpp, md_core.h, pipeline.h,cpp,
    tests/test_p2_12_compound.cpp}, src/l16_rdo/md_slices2.h,
    src/l17_inter/inter_prediction.cpp, src/l19_encoder/{CMakeLists.txt,
    forced_inter_driver.h,cpp, inter_prediction_adapter.cpp,
    tests/test_p2_12_compound_artifact.cpp}, goldens, golden_gen/main_rdo.c
    + expected_rdo.txt, tools/verify_decode4.ps1. Artifact C:
    structural_inter_search64_compound.obu 218 B (sha256 5EA64EAC6C82E413
    24243C27263EB6D8EC1DDA6976DBF9D5D09625EE0867F1EF) +
    inter_search64_compound_recon.raw 6,144 B (sha256 F1B7E76BF64E1D54F97
    89347E3656543F762A509275769D372E9DEB63A77771F). 3 frames: 0 = CS4 c32
    keyframe (slot 0); 1 = CS4 shifted down 4 rows, searched single-ref
    LAST (artifact-A cell: NEWMV mv(4,-32) pred(0,0) drl0),
    reference_mode=SELECT, refresh 0x02 (slot 1); 2 = source = 50/50
    average of f0/r1 recons, multi-ref decision over {LAST=r1 slot1,
    BWDREF=f0 slot0, LAST+BWDREF}, chosen candidate 2 = NEAREST_NEARESTMV
    compound AVERAGE, LAST+BWDREF, MV (0,0)/(0,0), dist 0, cost 274676;
    header ref_dpb LAST=1 / BWDREF=0, refresh 0x04; SPS multi,
    enable_masked_compound=1, jnt comp off, order hints off. RED: l19
    artifact-C calibration exit -1073740791 / 0xC0000409, trace inject
    candTotal=7 then crash in prepareMaskedCompound -> l17 pickInterinterSeg
    tempMask[2*32*32] overflowed on the 64x64 COMPOUND_DIFFWTD mask (4,096 B;
    reference uses 2*MAX_SB_SQUARE); fixed to tempMask[2*64*64] (64x64
    DIFFWTD candidates 3/5 pick mask_type 0); l19 full suite with trace
    capacity 64: artifact B SIGSEGV stack overflow (4 cases: 3 passed/1
    failed), cause buildDefaultInterRateTables kept EcFrameContext 17,440 +
    InterFc 2,274 + FcSyntaxCdfs 12,350 = 32 KB on the stack behind ~24 KB
    InterGridDecision -> heap-allocated those aggregates (values unchanged,
    GATE/golden_rdo byte-identical), kInterDecisionMaxCands=24 kept; G2 cmp
    16 is a hybrid row (candidates + lumaFastDist measured on the port
    driver; compiled-SVT costs reproduce the 7 candidates exactly:
    475265399, 476441568, 274676, 44987407, 41516009, 68710148, 387593630;
    DIFFWTD cands 3/5 compoundRate=1745 (group-1: comp_group_idx + 1 mask
    literal; no compound_type at 64x64), avg cand 2 compoundRate=153).
    Mutations 5/5: M1 plan refMode 0 (23 failed), M2 masked pick dropped
    mask=55 (6 failed), M3 h2 ref_dpb LAST->slot0 (1 failed byte), M4 adapter
    drops ref1 (REQUIRE TU size, 1 failed), M5 compound mode symbol replaced
    by inter-mode (2 failed); decode-failing mutations: compound mode
    symbol written as NEAREST_NEWMV -> libdav1d "Decoding error: Invalid
    data found when processing input", only 12,288 B decoded; mode_ctx 0->1
    -> same decode error. GREEN: l6 P2-12a filtered 2 cases / 408 assertions;
    cmp rows 5 (case 16 nc=7), strict-< argmin == 2; expected_rdo 657,717 ->
    658,222 B, 6,517 -> 6,518 lines (+1 row; 6,517-line prefix
    byte-identical to a288161); l19 21 cases / 60,310 assertions (artifact-C
    case 1/6,519: TU == committed artifact, frame-2 trace == cmp 16 row,
    recon == committed raw); verify_decode4.ps1 -InterSearchC 64: ffmpeg
    8.0.1-full_build exit 0, 18,432 B = 3 frames, 9/9 planes byte-exact (F0
    vs ecs432_recon_*, F1 vs inter_search64_recon.raw, F2 vs
    inter_search64_compound_recon.raw); libaom-av1 cross-decode 18,432 B, 0
    differing; -InterSearch 64, -InterSearch2 64, -Inter 64, -Inter2 64 all
    content-1:1; full ctest 20/20 @ 373.08 s at 6257c43; GATE 920,805 B /
    442 lines byte-identical; expected_p2search 60,034 B / 665 rows
    unchanged; no existing .obu modified; l7 101/97,587, l8 40/6,924, l17
    198/198/165,666, l16 361/361/7,066,251.
    MEASURED at 6257c43 (Lead re-verified): main GATE 920,805 B / 442 lines
    / diff 0; golden_rdo 658,222 B / 6,518 lines / diff 0 + 652,752-byte
    prefix byte-identical; golden_p2search 60,034 B / 665 rows / diff 0; 14
    committed .obu (13 old byte-identical + 218 B artifact C) + 3 recon
    raws (hashes match); all five decode gates (-Inter 64, -Inter2 64,
    -InterSearch 64, -InterSearch2 64, -InterSearchC 64) exit 0, 6/6 or 9/9
    planes, under ffmpeg 8.0.1-full_build; ctest -R "pipeline|l19_encoder|
    l8_bitstream|l7_entropy|l17_inter|l16_rdo" 6/6 @ 70.91 s.
    Deviations: artifact C's decoded block is COMPOUND_AVERAGE (group 0);
    DIFFWTD candidates injected/searched/fast-costed (cand3 dist 348496 /
    cost 44987407; cand5 530288 / 68710148) but do not win on the
    average-of-recons fixture (dist 0); group-1 emission (comp_group_idx=1,
    compound_type, mask literal/sign) and masked prediction are pinned by l7
    writers + G2 cmp rows + trace, not by a decoded block - wedge is not
    signalable above 32x32, so a decoded masked block needs a 32x32-leaf or
    8x8-cell artifact (P2-12d follow-up); pick_interinter_mask (l17
    pickInterinterWedge/Seg) has no compiled-SVT G2 row yet (DIFFWTD
    candidates' mask_type=0 is port-produced, pinned by l19 trace +
    compiled-SVT costs derived from it; add G2 row in P2-12c); hybrid cmp 16
    row; performMdReferencePruning not wired/exercised (ref list 3 types / 2
    refs); svt_aom_calc_pred_masked_compound is not a separate port -
    prepareMaskedCompound does the equivalent (p0/p1 prediction,
    residual1/diff10, pickInterinterMask with quantizer y_dequant_qtx[100][1],
    fullLambda 33847, useRate=1, writes wedge/mask back); reference-border
    contract unchanged (caller extends refs 8 px); both inter frames single
    64x64 leaf (TX_64X64 luma + TX_32X32 chroma).
    PRE-EXISTING DEFECT flagged, NOT fixed (fix as P2-12c): UNIDIR_COMP_REFS
    is 2 in src/l16_rdo/rate_est.h:226 and tools/golden_gen/rdo_shims.h:334
    (comment "definitions.h:1409 (BWDREF_ALTREF_FRAMES + 1)"), but the
    reference enum (definitions.h:1396-1410) has BWDREF_ALTREF_FRAMES = 3
    (LAST_LAST2 0, LAST_LAST3 1, LAST_GOLDEN 2, BWDREF_ALTREF 3), so
    UNIDIR_COMP_REFS = 4; the port's uni_comp_ref_cdf/uniCompRefFacBits
    dimensions [UNIDIR_COMP_REFS - 1] are [][1] where the reference is
    [][3]; fixing + re-baselining affects ~567 expected_rdo rows (lead
    sign-off given for the fix); current P2-12 cells use only LAST+BWDREF
    (comp type 8 = BIDIR) so no artifact is affected.
  P2-12c + P2-12d + mask row LANDED (2026-12-17; 15 .obu committed; artifact
  C2 = decoded group-1 masked compound; next P2-12e l18 UNIDIR fix + P2-13):
    440d4ce P2-12c: UNIDIR_COMP_REFS 2 -> 4 (reference
    definitions.h:1409: UNIDIR_COMP_REFS = BWDREF_ALTREF_FRAMES + 1 = 4) +
    uni-dir default CDF/rate/pair G2 rows + expected_rdo re-baseline.
    Files: src/l16_rdo/rate_est.h, tools/golden_gen/rdo_shims.h (2 -> 4),
    extract_rdo.ps1 (appended default_uni_comp_ref_cdf block), svt_rdo_gen.c
    (+7 lines), main_rdo.c Section 16, expected_rdo.txt, l16
    test_rdo_golden.cpp (2 new cases), new l6 test_p2_12c_rate_bridge.cpp
    (+CMake). RED: l16 REQUIRE(2==4) and REQUIRE(t.size()==11) values 0==11;
    l6 REQUIRE(cdfRows.size()==3) values 0==3. GREEN: l16 363/363 /
    7,066,398 assertions; l6 374/374 / 552,980; ctest 20/20 @ 376.80 s at
    440d4ce. expected_rdo 658,222 B / 6,518 lines -> 659,338 B / 6,550
    lines (+1,116 B, +32 rows; 567 changed, 32 appended, 0 removed);
    changed rows: icf_comprate 300/320, icf_cost 99/99, icf_reftype 84/112
    (rt 8..28), sr_inter_* 84. Root cause: the uni loop draws 3 cols x 3 ctx
    (+12 LCG) shifting the fixture stream; fixes inter_cost.cpp:195-202
    [1]/[2] alias. All 14 .obu unchanged; decode gates green; GATE 920,805 B
    / 442 lines diff 0; expected_p2search 60,034 B / 665 rows diff 0.
    fe87e45 P2-12d: decoded masked-compound artifact C2 (group-1
    COMPOUND_DIFFWTD) + cmp 17 oracle + -InterSearchM 64 decode gate.
    Artifact C2: structural_inter_search64_masked.obu 219 B (sha256
    7B137ACDEB810509BDE1C0C268E5BEC77081D913BB29D738CFD62652F0F39332) +
    inter_search64_masked_recon.raw 6,144 B (sha256
    1F0D56A44A3276A0F83E413784C4AD84F6D03BED41A7D3F0DC4B679E571D846D).
    3 frames: F0/F1 identical to artifact C; F2 decided on the DIFFWTD_38
    masked blend of r1 (LAST) and f0 (BWDREF) using l17
    buildCompoundDiffwtdMask + blendA64Mask. Chosen block: 64x64 single
    leaf, NEAREST_NEARESTMV LAST+BWDREF at MV (0,0)/(0,0),
    comp_group_idx=1, COMPOUND_DIFFWTD (type 3), mask_type=0, lumaDist 0;
    candidate 2 (avg) lumaDist 348496; chosen fast cost 379919 vs avg
    44882164. Group-1 symbols exercised: comp_group_idx=1 + diffwtd mask
    literal; NOT compound_type/wedge: is_interinter_compound_used(
    COMPOUND_WEDGE, 64x64)=false, so writeCompoundMode emits comp_group_idx
    then the mask literal at 64x64 (wedge not signalable at 64x64). cmp 17
    hybrid row (candidates+lumaFastDist driver trace; costs/rates
    compiled-SVT: chosen 3 cost 379919 / luma 5747 / chroma 0 /
    compoundRate 1745; cand 2 44882164/4155/153; cand 5 (NEW_NEARESTMV
    DIFFWTD (0,4)) 32605901/1745). expected_rdo 659,338 -> 659,841 B / 6,550
    -> 6,551 lines (+503 B, 1 row), sha256 EC503468F62ACAEE3A7D39C164F1427B
    84029774BFAA1F9E2BA9087255C2591C. l6 cmp replay extended to 6 rows (row
    17: best 3; all 4 outputs/cand vs compiled SVT incl. group-1
    compoundRate 1745); l19 C2 test pins TU==.obu, trace==cmp 17,
    recon==raw, chosen fields. RED: test_p2_12_compound_artifact.cpp(375)
    REQUIRE(readFileBytes("...structural_inter_search64_masked.obu",
    &artifact)) values REQUIRE(false); 1 case, 0 passed, 1 failed;
    assertions 2 | 1 passed 1 failed. GREEN: l19 22/22 / 66,829; l6 374/374
    / 552,980; ctest 20/20 @ 373.76 s at fe87e45. Decode: ffmpeg
    8.0.1-full_build, -InterSearchM 64 exit 0, yuv420p 18,432 B (3 frames),
    9/9 planes 1:1 (F0 vs ecs432_recon_*, F1 vs inter_search64_recon.raw, F2
    vs masked recon raw); libaom-av1 cross-decode 18,432 B, 0 differing
    (sha256 94BE9F8E82CE820FE10E16161AFFF34256827B5F649D2839149667FD9208
    0100); 15 gates green. Decoded F2 Y == DIFFWTD_38 blend(r1,f0)+residual
    exactly (diff 0; vs inverse-mask blend 1,997/4,096) -> decoder read
    mask_type 0 and comp_group_idx 1. Mask-symbol mutation (1-bit flips of
    committed artifact tail; inter2 tile bytes 216..218): byte 217 bit 4
    (0x93 -> 0x83): dav1d exit 0/18,432 B but F2 diverges Y 1,677/4,096, U
    504/1,024, V 162/1,024 (2,343/6,144), F0+F1 0/12,288; libaom-av1 rejects
    frame 2 (12,288 B only); byte 218 bit 7 / byte 216 bit 0: both decoders
    drop frame 2 (12,288 B).
    c19fbc4 P2-12c (mask row): compiled-SVT G2 oracle for DIFFWTD mask_type
    selection (pick_interinter_seg, the DIFFWTD arm of
    pick_interinter_mask) + l17 replay + expected_rdo append. Extracts in
    svt_rdo_gen.c (+168 lines; pre-12c2 prefix byte-identical):
    definitions.h:716 negative_to_zero; inter_prediction.c diffwtd_mask :71,
    diffwtd_mask_highbd :82, build_compound_diffwtd_mask_highbd :142,
    build_compound_diffwtd_mask_c :157, wedge_sse_from_residuals_c :2468;
    enc_inter_prediction.c pick_interinter_seg :540. rdo_shims.h shims:
    MAX_SB_SIZE/SQUARE, AOM_BLEND_A64_*, DIFF_FACTOR, WEDGE_WEIGHT_BITS,
    MAX_MASK_VALUE, RTCD pointer->C maps, InterCompCtrls.use_rate. main_rdo.c
    Section 18 emits 10 pi_seg rows (64x64 x3, 32x32 x3, 8x8 x2, 16x16,
    32x8; use_rate 0/1; inv 0/1): rows 0,3,5,7,9 -> mask_type 0 (DIFFWTD_38);
    rows 1,2,4,6,8 -> mask_type 1 (DIFFWTD_38_INV). New l17 test
    test_p2_12c_mask_golden.cpp replays through inter::pickInterinterMask
    with COMPOUND_DIFFWTD (4 echoed fixture checksums + mask_type). RED:
    REQUIRE(rows == 10) values 0 == 10. GREEN: l17 198/198 / 165,666; l16
    363/363 / 7,066,398; l6 374/374 / 552,980; l19 22/22 / 66,829; ctest
    20/20 @ 373.60 s at c19fbc4. expected_rdo 659,841 -> 660,376 B / 6,561
    lines (+535 B, +10 rows appended, 0 changed/removed; the whole 12d file
    is an exact byte prefix), sha256 08E16982009544A980E8368408452C33331DF1
    B9DBF011578A220D34AA4DF8DD; golden_rdo re-run byte-identical.
    MEASURED at c19fbc4 (Lead re-verified): main GATE 920,805 B / 442 lines
    / diff 0; golden_rdo 660,376 B / 6,561 lines / diff 0 + 659,338 and
    659,841 prefixes byte-identical (the 658,222 prefix is NOT identical -
    12c re-baselined 567 rows); golden_p2search 60,034 B / 665 rows / diff
    0; 15 committed .obu (14 old byte-identical + 219 B artifact C2) + 4
    recon raws (hashes match); all six decode gates (-Inter 64, -Inter2 64,
    -InterSearch 64, -InterSearch2 64, -InterSearchC 64, -InterSearchM 64)
    exit 0 (6/6 or 9/9 planes) under ffmpeg 8.0.1-full_build; ctest -R
    "pipeline|l19_encoder|l8_bitstream|l7_entropy|l17_inter|l16_rdo" 6/6 @
    71.08 s.
    Deviations: mask G2 row is DIFFWTD-arm only (pick_interinter_seg); the
    WEDGE arm (pick_interinter_wedge -> pick_wedge) is NOT extracted and
    named blocked: needs the precomputed wedge-mask family
    inter_prediction.c:1525-2223 (~700 lines: wedge_signflip_lookup 398
    lines, wedge_codebook_16_* tables, WedgeParamsType lookup with mask
    pointers, init_wedge_primary_masks/init_wedge_signs/init_wedge_masks,
    svt_av1_init_wedge_masks) + subtract_block/sum_squares_i16/wedge
    delta-squares/sign helpers + shim surgery (EbPictureBufferDesc
    y_buffer/y_stride; a real wedge_params_lookup replacing rdo_shims'
    bits-only table; svt_aom_is_interintra_wedge_used is already extracted
    earlier in svt_rdo_gen.c and reads wedge_params_lookup[bsize].bits so
    the full table must precede it) + an init call; wedge selection remains
    pinned by the l17 fixed-sign transcription test + l7 writer tests / G2
    cmp rows 12-15 (32x32/8x8) (follow-up; likely with P2-15 inter-intra);
    cmp 17's trace still carries the driver-produced mask_type 0 - mask_type
    SELECTION is now compiled-SVT-oracled at 64x64/32x32 and the decoded C2
    proves the decoder read mask_type 0 + comp_group_idx 1; C2 exercises
    comp_group_idx + diffwtd mask literal at 64x64 only; compound_type/
    wedge_idx/wedge_sign not emitted there.
    PRE-EXISTING DEFECT flagged, NOT fixed (out of p2-m2i's partition; fix
    as P2-12e): src/l18_picmgmt/cdfavg.h:62 `constexpr int UNIDIR_COMP_REFS
    = 9;` (comment "BWDREF_ALTREF_FRAMES + 1") and :165
    `uni_comp_ref_cdf[UNI_COMP_REF_CONTEXTS][UNIDIR_COMP_REFS - 1]
    [CDF_SIZE(2)]` = [3][8][3] vs reference [3][3][3]; l7 inter_symbols.h:122
    is already 4. Lead-verified live. Fix + tests in P2-12e.
    092d933 P2-12e (RESOLVED): src/l18_picmgmt/cdfavg.h:62 UNIDIR_COMP_REFS
    9 -> 4 (9 is TOTAL_UNIDIR_COMP_REFS from definitions.h:1406, a different
    enumerator); uni_comp_ref_cdf dims [3][8][3] -> [3][3][3] (144 -> 54 B,
    72 -> 27 elements); every other cdfavg.h constant checked against the
    reference (TX_SIZES 5, INTER_COMPOUND_MODES 8, SINGLE_REFS 7,
    COMP_REF_TYPE_CONTEXTS 5, UNI_COMP_REF_CONTEXTS 3, FWD_REFS 4, BWD_REFS
    3, TXFM_PARTITION_CONTEXTS 21); cdfavg.cpp AVERAGE_CDF(uni_comp_ref_cdf,
    ..., 2) is reference enc_dec_process.c:2620 verbatim; no consumer
    outside l18 includes cdfavg.h (l16/l7/rdo_shims already use 4). RED
    test_encdec.cpp new TEST_CASE: CHECK(UNIDIR_COMP_REFS == 4) 9 == 4;
    CHECK(== BWD_REFS + 1) 9 == 4; sizeof == 3*3*3*sizeof(AomCdfProb)
    144 == 54; l18 150/151, 3 failed; after the header fix avgCdfSymbols
    touchedCount RED 8084 == 8129 (-45 = 3*5*3, the shrunk uni rows) and
    the fixture was updated to 8084 touched / 10,406 elements (was
    8,129/10,451). GREEN l18 151/151 / 1,411,203; full ctest 20/20 @
    376.90 s at 092d933; GATE 920,805 B / 442 lines diff 0; expected_rdo
    660,376 B / 6,561 lines unchanged; expected_p2search 60,034 B / 665
    rows; 15 .obu unchanged; l18-only, no golden/artifact change.
    AUDIT FINDING (docs-p2h, recorded in README/provenance/layers count
    corrections; verification assigned to the P2-13 agent): at c19fbc4 the
    l17 source has 199 TEST_CASEs (198 + test_p2_12c_mask_golden.cpp with
    its 1 case / 152 assertions) but build/src/l17_inter/
    av1_l17_inter_tests.vcxproj OMITTED the new file, so the reported l17
    198/198 / 165,666 is a stale-exe count; derived true count 199 / 165,818
    until reconfigure+rebuild+re-run confirms it. Same for l6: the 374/374 /
    552,980 reported at fe87e45/c19fbc4 is the 440d4ce count; cmp row 17
    adds ~139 assertions -> 553,119 derived. Other count corrections: P2-12c
    rate-bridge RED is at :70 not :69; "first change line 5124" is 0-based
    (1-based 5,125, last 6,455); svt_rdo_gen.c strict common byte prefix
    192,789/192,790 (all old lines unchanged; old trailing blank becomes a
    separator); rdo_shims.h:441 comment cites definitions.h:1367 for
    TOTAL_UNIDIR_COMP_REFS (reference :1406); l19 test comment says cmp 17
    is "Section 15" (row 17 is emitted by Section 17 via shared cmp_emit;
    Section 15 is the row-family emitter); cmp 17 committed row has 7
    candidates (cand 0 234,996,087; cand 1 803,963,872; cand 4 84,378,546;
    cand 6 196,496,743) - full table in README/provenance.
  P2-13a LANDED (2026-12-17; 15 slices done; artifact D = decoded OBMC
  motion-mode stream; next P2-13b warped + P2-14 GM/GLOBALMV):
    3c74270 P2-13a: OBMC motion mode (write_motion_mode, OBMC refinement/
    injection, OBMC prediction, artifact D), 23 files, +1,607/-38. Files:
    l8 bitstream.{h,cpp} InterFrameHeaderParams motion-mode flags,
    writeSequenceHeaderObuV3 warped bit, writeInterFrameHeaderV6,
    bsf3FrameObuV6, assembleTwoFrameTUv6 (routed through V6); l6
    inter_decision.cpp enableObmc/enableWarped, obmc_mode 1 controls, real
    P2-8 InjNsDrivers/ObmcRefineCtx, precomputeObmcData, OBMC
    interPuPredictionAv1, overlappable counts, trace motionMode/numProjRef;
    inter_emission.cpp writeMotionMode after MV suffix +
    derivedOverlappableNeighbors; l19 inter_prediction_adapter.cpp OBMC
    emission arm over the decided leaf grid; forced_inter_driver.cpp
    encodeSearchedInterObmcFrame (split-36/18 two-zone fixture); tests
    test_p2_13_motion_mode.cpp, test_p2_13_obmc_artifact.cpp,
    test_bitstream.cpp; verify_decode4.ps1 -InterSearchO 64; main_rdo.c
    dtrace3 emitter appended at end. Artifact D:
    structural_inter_search64_obmc.obu 272 B (sha256
    16CAA0FA3DA856C3B2350A0DFBE6E6CF8C6CF3E054198CA06AC8C2B6CFE838F4) +
    inter_search64_obmc_recon.raw 6,144 B (sha256
    82354F1DCE19DAF4F5D50B96BF7CCF84F3F4C3D1839645A1F65365A8EEBA9B36).
    Frame 0 = CS4 S=32 keyframe; frame 1 = split-36/18 fixture searched with
    enableObmc=1. Decisions: TL NEWMV (0,-36); TR NEARESTMV (0,-36) SIMPLE;
    BL NEWMV (64,-64) OBMC drl 0; BR NEWMV (72,-64) OBMC drl 1;
    overlappable 0/1/1/2. Header v6 88-bit, is_motion_mode_switchable=1
    (byte 5 0x43 -> 0x47), hp=1, SPS unchanged. Decode: ffmpeg 8.0.1 exit
    0, 12,288 B = 2 frames; F0 vs ecs432_recon_* 3/3 planes 0 differing; F1
    vs committed recon 3/3 planes 0 differing; libaom-av1 cross-decode
    12,288 B, F1 0/6,144 differing; existing 15 .obu unchanged.
    4 dtrace3 rows appended: expected_rdo 660,376 -> 661,202 B, 6,561 ->
    6,565 lines, prefix byte-identical, sha256
    297C3CF9CE306E2C83708B8C0F7BBD53C9CA3BBABAE542C672FCEBB4CFBA01D4;
    expected_p2search 60,034 / 665 unchanged. Compiled-SVT and port costs
    match for all 12 candidates: leaf0 15154838 / 2516230 (chosen 1); leaf1
    3078713 / 3142903 (chosen 0); leaf2 401676857 / 401741047 / 295148964 /
    25855081 (chosen 3, OBMC lumaDist 196352); leaf3 1118973734 / 1005416932
    / 810519483 / 85308029 (chosen 3, OBMC lumaDist 663568, drl 1).
    Verification: l8 41/41 / 7,123; l6 376/376 / 553,351; l16 363/363 /
    7,066,398; l17 199/199 / 165,818; l18 151/151 / 1,411,203; l19 23/23 /
    73,290; full ctest 20/20 @ 373.26 s at 3c74270; GATE 920,805 B / 442
    lines diff 0 (sha256 8F022E82...); audit follow-up confirmed (l17 now
    199 / 165,818 and l6 376 after reconfigure; no separate fix commit was
    needed). Defects found and fixed while wiring: (1) singleMotionSearch
    passed 2 for the OBMC subpel tree's use_accurate_subpel_search (comment
    said USE_8_TAPS; reference enum USE_8_TAPS = 3) - caused null-
    upsampledPredFn SIGSEGV then wrong-filter path; fixed to 3 + supplied
    convolve::upsampledPred; (2) interFastCostCb mapped single-ref
    ref_frame[1] = -1 to 0 (INTRA_FRAME); reference motion-mode rate gate is
    rf[1] != INTRA_FRAME, so SIMPLE and OBMC had identical fast cost; -1
    preserved, no existing expected_rdo row moved; (3) l6 component mask (3)
    passed into l17's OBMC precompute gates (expect 6/7) skipped chroma
    neighbour precompute and blended uninitialized zeros; adapter now
    translates luma/chroma bits; (4) 8-px reference padding insufficient
    for BR MV x=72 (9 px; 8-tap reaches 13 px) - artifact D and l6 fixture
    edge-replicate 16 px (decoder has full UMV border); 8-px had produced
    OOB reads, different BR decisions and luma diffs at x=62..63; (5)
    assembleTwoFrameTUv6 routed through bsf3FrameObuV5 -> now V6. RED:
    l8 compile C2039 (isMotionModeSwitchable/allowWarpedMotion/
    enableWarpedMotion/writeInterFrameHeaderV6) and C2660
    (writeSequenceHeaderObuV3 5 args); after compiling, initial byte
    assertion 0x63 vs measured 0x47 corrected to pin 0x47/bit 45, 89-bit/
    12-byte allow=1 header, SPS byte 6 0x99 (bit 55). Mutations: M1
    nsCtrls.obmcEnabled=0 -> l6 replay fails 12+ CHECKs and l19
    REQUIRE(tuSize>0) 0>0; M2 emission motion_mode forced 0 -> l19 TU check
    fails; M3 header switchable bit cleared -> l8 CHECK(bitAt(v6,45)==1)
    0==1, CHECK(v6[i]==0x47) 67==71 (3 failed), l19 TU mismatch.
    Lead re-verified at 3c74270: GATE 920,805 / 442 diff 0; golden_rdo
    661,202 B / 6,565 lines / diff 0 + 660,376-byte prefix byte-identical
    (sha256 297c3cf9...01d4); golden_p2search 60,034 / 665 diff 0; 16
    committed .obu (15 old byte-identical + 272 B artifact D) + 5 recon
    raws; all seven decode gates (-Inter 64, -Inter2 64, -InterSearch 64,
    -InterSearch2 64, -InterSearchC 64, -InterSearchM 64, -InterSearchO 64)
    exit 0 under ffmpeg 8.0.1-full_build; ctest -R "pipeline|l19_encoder|
    l8_bitstream|l7_entropy|l17_inter|l16_rdo|l18_picmgmt" 7/7 @ 71.78 s;
    l17 exe live 199/199 / 165,818.
    Deviations: OBMC only - single-ref LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR,
    non-compound; fast-cost OBMC prediction is luma-only (decision cell),
    emission uses full mask. WARPED (P2-13b) NOT landed: l8 header/SPS
    primitives are in and pinned (SPS enable_warped_motion bit 55, 89-bit/
    12-byte allow_warped_motion header), and InterDecisionInput.enableWarped
    only sets the header allow_warped_motion flag; warped candidate
    injection (wmEnabled/wmUseForMvp, initWmSamples/wmParamsBridge/
    wmMotionRefinement), 3-way motion_mode_cdf emission, warped prediction,
    and a warped artifact/decode gate are NOT wired; with enableWarped=1
    the decision still chooses SIMPLE/OBMC only (stated in the commit
    message and inter_decision.h).
  P2-13b + P2-14a LANDED (2026-12-17; artifact D2 warped + artifact E GM;
  18 .obu + 7 raws; next P2-14b + P2-15):
    2fe6b64 P2-13b: warped motion (WARPED_CAUSAL injection/refinement,
    3-way motion_mode emission, warp prediction, artifact D2). l6 2x2 driver
    runs wm_level 1 controls (wmEnabled, wmUseForMvp, 16 refinement
    iterations, refine_diag 1, refine_level 0, allowWarpedMotion), computes
    svt_aom_init_wm_samples over the decided-neighbour mi grid, binds real
    P2-8 wmMotionRefinement + wmParamsBridge through makeInjNsDrivers,
    predicts each injected candidate with its motion mode and recovered
    AFFINE model, carries chosen wm model + num_proj_ref on ClBlk. Emitter
    writes the 3-symbol motion_mode_cdf (SIMPLE=0, OBMC=1, WARPED=2) with
    the V6 allow_warped_motion bit; l19 prediction adapter WARPED arm
    (warpPlane via interPrediction with carried wmmat; getShearParams
    re-derives alpha/beta/gamma/delta). Artifact D2:
    structural_inter_search64_warped.obu 301 B (sha256
    118EB42BC4BA9C8DF6C8A9514BA8C53B979D77241979296175E081BD5F6263AF) +
    inter_search64_warped_recon.raw 6,144 B (sha256
    11229C2FFFF8D984596465CD2F1714C083CB3E9C1B4FA8152EB7FD46F9BF4A81).
    F0 = CS4 S=32 keyframe; F1 source = CS4 rotated 6 degrees about (32,32)
    (chroma (16,16)) bilinearly resampled. Decisions: TL NEWMV (-14,10)
    SIMPLE; TR NEWMV (-14,-12) WARPED npr 1; BL NEARESTMV (-14,10) WARPED
    npr 2 (beats SIMPLE twin at same MV on fast cost); BR NEWMV (-15,-21)
    OBMC drl 1 npr 3. Header v6 89-bit / 12-byte (is_motion_mode_switchable
    1, allow_warped_motion 1, SPS enable_warped_motion 1, hp 1).
    -InterSearchW 64: ffmpeg 8.0.1 exit 0, 12,288 B = 2 frames; F0 vs
    ecs432_recon_* 3/3 planes 0 differing; F1 vs committed recon 3/3 planes
    0 differing; libaom-av1 cross-decode 12,288 B, F1 0/6,144 differing.
    RED (warpedOn=false, captured before restoring): l6 CHECK(t.numCands ==
    r.numCands) 4 == 6 (leaf 1); CHECK(ac.numProjRef == ec.npr) 0 == 1;
    CHECK(ac.motionMode == ec.mm) 1 == 2; CHECK(ac.fastCost == r.costs[c])
    384369209 == 384368482; 2 failed cases / 98 failed assertions (367
    total); l19 REQUIRE(tuSize > 0) 0 > 0. G2: 4 dtrace4 rows appended,
    expected_rdo 661,202 -> 662,336 B, 6,565 -> 6,569 lines, prefix through
    661,202 byte-identical, sha256
    E0EA4640A0ABBFAD9343CEF7F44EA48FB705E07415A1504DCE36EA8EE89A5820;
    compiled-SVT and port costs match all 20 measured candidates (dtrace4
    row nc 2/6/6/6; the commit message's "26" was a miscount - its own cost
    list covers 2+6+6+6 = 20; leaf 1 384368482/
    387565538/384476633/15148776/2956310/14439208; leaf 2 2619234/1161186/
    2727385/2785921/3049663/2797856; leaf 3 591152207/509568208/285096647/
    134945086/131010606/82696052). Mutations: M1 motion_mode WARPED->OBMC
    (plan.motionMode 2->1): TU differs 70 bytes (first 231), F1 1,298/6,144
    differ (first Y offset 35); M2 wm params (fillClBlk wm[0].wmmat[0] +=
    4096): TU differs 72 bytes, mutated recon 512/6,144 (first 32), decoded
    F1 448/6,144 (first 32); M3 allow_warped_motion=0 (SPS bit kept):
    libdav1d "Invalid data found when processing input", frame 1 dropped
    (6,144 B only). Counts at 2fe6b64: l8 41/41; l6 P2-13 filter 4/4 / 764
    assertions; l19 P2-13 filter 2/2 / 12,954 assertions; full ctest 20/20
    @ 373.93 s; GATE 920,805 B / 442 lines diff 0; p2search 60,034/665 diff
    0; 16 old .obu unchanged (+ D2). Deviations: warped cell single-ref
    LAST, 8-bit 4:2:0, EIGHTTAP_REGULAR, non-compound; fast-cost warp
    prediction through interPuPredictionAv1 (luma); TR (1 sample) and BL/BR
    (2/3 samples) carry reference np=1 find_affine_int regularization; wm
    projection parameters are the decided ones carried on ClBlk (decoder
    re-derives the same model from decoded neighbour MVs: verified 1:1);
    64x64 single-leaf cell has no neighbours -> WARPED not injected there.
    b19692f P2-14a: global motion estimation + GLOBALMV emission (artifact
    E), 20 files, +1,559/-20. l5 global_motion.cpp + test_motion.cpp; l6
    global_me.{h,cpp} (new), inter_decision, CMakeLists,
    tests/test_p2_14a_gm.cpp; l8 bitstream; l19 forced_inter_driver +
    tests/test_p2_14a_gm_artifact.cpp; main_rdo.c, expected_rdo.txt,
    verify_decode4.ps1; 2 goldens. Landed: gm_level 4 controls
    (performGmDetection rc_me_allow_gm -> bypass, integer average_me_sad
    level gates 1/5/10, MV_8x8 correspondence_from_mvs over P2-5 ME results
    (me_mv_array full-pel), RANSAC TRANSLATION..ROTZOOM via l17,
    convertToParams, refineIntegerizedParam + warpError, getShearParams,
    isEnoughErroradvantage); set_global_motion_field (TRANSLATION
    convert_to_trans_prec*8192 + spec wmmat[0]/[1] swap); GLOBALMV candidate
    injection via gmMd[1]/gmWmtype[1]/icPcs.gm_wmtype[1] (gmSkipIdentity 1
    = reference skip_identity 1); header write_global_motion via
    InterFrameHeaderParams.gmWmtype[8]/gmWmmat[8][6] -> HdrPcs.global_motion;
    header length unchanged (zero defaults keep old headers byte-identical).
    Artifact E: structural_inter_search64_gm.obu 1,630 B (sha256
    840E1244A047D93AAFC3DEF7CF63F24D48DF2CF35788C8205AF0ED5DC83551AC) +
    inter_search64_gm_recon.raw 12,288 B (new 2-frame raw shape = F0 hash
    keyframe + F1 inter Y/U/V sha256
    0062BD880E4CC2F835E8A01E9B937C9D498576F00815D9E20ABF54DEB50D1304;
    the hash keyframe is not an ecs4 gate fixture). Oracle: estimate wmmat
    (-262144,-131072) (-4,-2 px) -> field/header (-131072,-262144,65536,0,
    0,65536); GLOBALMV MV (-32,-16) packed -983072; 64 correspondences;
    refSad 153960; TL GLOBALMV chosen (393728703 vs NEWMV 394030021, equal
    luma 3073904); TR/BL/BR NEARESTMV (-32,-16) chosen (inherit TL global
    MV; e.g. leaf1 646405439 vs 646527936), so 2x2 yields one GLOBALMV leaf
    (NEARESTMV at same MV dominates GLOBALMV on zeromv symbol). Decode:
    -InterSearchG 64 -> ffmpeg 8.0.1 exit 0, 12,288 B, 6/6 planes 0
    differing; libaom-av1 exit 0, 12,288 B, 0/12,288 diff. GM-header byte
    mutations (dav1d, temp copies): byte 938^0x40 -> F1 3,536/6,144 diff
    (first 6,272; libaom same), 938^0x20 -> 5,792, 939^0x10 -> 5,984,
    939^0x40 -> 4,156, 937^0x10 (wmtype translation bit) -> frame 1 dropped
    (6,144 B; libaom "zero_bit out of range"), 937^0x04 -> 6,096; F0 always
    0. RED: l5 convertToParams negative floor test, 4/6 assertions failed:
    model[0] -261120 == -262144, model[1] -31744 == -32768, model[3]/[4]
    -64 == -66 (global_motion.c:37-48 floor(x+0.5) vs C++ trunc); GREEN l5
    221/221 / 102,080. Mutations: M1 setGmControlsLevel4 enabled=0 -> l6 2
    cases / 49 failed asserts of 272 (gmApplied 0==1, gmWmmat 0==-131072),
    l19 REQUIRE(tuSize > 0) 0 > 0; M2 swap removed in
    setGlobalMotionField -> l6 2 cases / 37 failed asserts of 312 (gmWmmat
    -262144==-131072, GLOBALMV mv -2031632==-983072, luma
    32854320==3073904), l19 0 > 0. expected_rdo 662,336 -> 663,011 B /
    6,569 -> 6,573 lines (+4 dtrace5 rows; 662,336-byte prefix
    byte-identical; sha256
    7A71446C4FD2BB3F11C7480E7EB5D927A9D236F85C93F53E5C2960E22F5F1C16);
    compiled-SVT vs port costs match all 9 measured candidates exact
    (dtrace5 row nc 3/2/2/2; the commit message's "11" was a miscount - its
    own cost list covers 3+2+2+2 = 9). Tests final
    build: l5 221/221 / 102,080; l8 41/41 / 7,123; l6 380/380 / 554,090;
    l19 25/25 / 81,509; ctest 20/20 @ 374.82 s. 18 .obu + 7 raws; GATE
    920,805 B / 442 lines diff 0; p2search 60,034/665 diff 0. Deviations:
    MV_8x8 gm_level 4 path only (CORNERS/fast9 and other MV_* levels not
    wired; fast9 unported); single 64x64 cell, single-ref LAST, 8-bit
    4:2:0, non-compound, motion-mode flags off; GLOBALMV at TL only;
    nontranslation GLOBALMV prediction goes through the new shear gate in
    predictInjected but not exercised by artifact E (ROTZOOM/AFFINE GLOBALMV
    decode left for P2-14b); 12,288 B raw superset of 6,144 B convention;
    hash keyframe tile large (TU 1,630 B); GM estimator placed in l6 (not
    l5) because it consumes l17 ransac/warpError/gmGetParamsCost. Named
    limitation: inter_emission.cpp:547 hardcodes writeMotionMode's
    gm_type_rf0 = IDENTITY while the decision fast cost reads real
    fl.gm_type_rf0 (inter_decision.cpp:1816); D2 has GM identity and E has
    motion-mode flags off, so no current artifact is affected, but combined
    warped + non-identity GM is unexercised. Also main_rdo.c:2238-2240
    comment says artifact-E GLOBALMV/NEARESTMV MVs are (-32,-32) while rows
    and the l19 oracle are (-32,-16) packed -983072 (rows win); fast9 source
    is third_party/SVT-AV1/third_party/fastfeat/fast_9.c in this tree;
    artifact-E GM-header mutation offsets in the 12,288 B raw are
    6,272/6,148/6,144 (= 6,144 + F1-relative 128/4/0).
    MEASURED at b19692f (Lead re-verified): main GATE 920,805 B / 442 lines
    / diff 0; golden_rdo 663,011 B / 6,573 lines / diff 0 + 661,202 and
    662,336 prefixes byte-identical (sha256 7a71446c...f1c16);
    golden_p2search 60,034 B / 665 rows / diff 0; 18 committed .obu (16 old
    byte-identical + 301 B artifact D2 + 1,630 B artifact E) + 7 recon raws
    (hashes match); all nine decode gates (-Inter 64, -Inter2 64,
    -InterSearch 64, -InterSearch2 64, -InterSearchC 64, -InterSearchM 64,
    -InterSearchO 64, -InterSearchW 64, -InterSearchG 64) exit 0 (6/6 or
    9/9 planes) under ffmpeg 8.0.1-full_build; ctest -R "pipeline|
    l19_encoder|l8_bitstream|l7_entropy|l17_inter|l16_rdo|l18_picmgmt|
    l5_motion" 8/8 @ 94.40 s.
    47a36bb P2-14b: ROTZOOM global motion + shear-quad GLOBALMV on the
    searched 2x2 grid (artifact E2). Root cause of the unexercised shear
    gate: ported l17_inter::gmGetParamsCost (global_me_cost.c:24-69) was a
    "simplified" transcription whose local countPrimitiveRefsubexpfin used a
    fake entropy formula and wrong alpha/translation shift model with
    n=4096 - over-costed ROTZOOM 4x (124,928 vs 31,232), so global_me's
    skip-identity gate rejected ROTZOOM (ratio 0.4485 < 0.65 but ratio *
    paramsCost < 20000 failed) and the 6-degree rotated hash fixture fell
    back to a translation model. RED test_p2_14b_gm_cost.cpp:
    CHECK(gmGetParamsCost(&rz, &kIdentity, 1) == 31232) values 124928 ==
    31232; AFFINE (10000,-20000,66000,1000,-500,65000): 187392 == 40960;
    TRANSLATION (-131072,-262144,65536,0,0,65536): 47104 == 8192; 2 cases |
    1 passed | 1 failed. GREEN: verbatim reference transcription of
    recenter_nonneg/recenter_finite_nonneg/count_primitive_quniform/
    count_primitive_subexpfin/count_primitive_refsubexpfin
    (entropy_coding.c:2841-2994) with reference constants (alpha precision
    15, non-translation GM translation terms at GM_TRANS_PREC_BITS=6 ->
    prec diff 10, TRANSLATION GM_TRANS_ONLY_PREC_DIFF + !allow_hp, n =
    GM_ALPHA_MAX+1 = 4097); upscaleWmParams clamp factor
    GM_TRANS_DECODE_FACTOR 16 -> 1<<10; ROTZOOM 31,232 / AFFINE 40,960 /
    TRANSLATION 8,192 / IDENTITY 0; l17 2/2 cases / 15 assertions. Wiring:
    l19 inter_prediction_adapter warp arm covers WARPED_CAUSAL (mode 2) OR
    (wmtype > TRANSLATION and mode 15 GLOBALMV), so ROTZOOM GM predicts
    through the l17 warp predictor with the shear quad re-derived from the
    header model (ClBlk.wm[0] = injected GLOBALMV candidate's GM model);
    motionMode carried from block_mi.motion_mode rather than hardcoded 2.
    forced_inter_driver: encodeSearchedInterGmRotFrame - hash-block
    keyframe + F1 source = hash source rotated 6 degrees about (32,32)
    bilinear + decideInterGrid2x2 enableGm=1 + oracle assertions +
    encodeFrameInterQ + assembleTwoFrameTUv6 (v6 flags 0; gmWmtype[1]=2,
    gmWmmat[1]=field model). bitstream.cpp: bsf3FrameObuV3WithParams
    header-size probe scratch uint8_t scrub[16] -> scrub[256]; the 19-byte
    ROTZOOM V6 header overflowed the 16-byte stack buffer (E2 driver
    crashed 0xC0000409); new l8 test pins the 19-byte ROTZOOM V6 header
    bytes (30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5 ff af 80) and
    the 50-byte two-frame TU with the 19-byte header at the inter OBU; l8
    42/42 / 7,169. G2: main_rdo.c dt6_emit +
    emit_inter_grid_gm_rot_decision: gmrot header row (applied 1, ROTZOOM
    2, est 2, 64 correspondences, refSad 91,890, est == field wmmat =
    (-221184, 228352, 65418, 6908, -6908, 65418) - the AV1 wmmat[0]/[1]
    swap is TRANSLATION-only) + 4 dtrace6 rows (same layout as dtrace5).
    expected_rdo 663,011 -> 663,938 B / 6,573 -> 6,578 lines (+5 rows:
    gmrot + 4 dtrace6); the 663,011-byte prefix is byte-identical; sha256
    5DE2B78C4F49BAB2DFFF4CB7C90DDB8B81A756B840B6376ABD8DD12EA13CCD33. All 12
    measured candidates (4 leaves x 3: NEARESTMV, NEWMV, GLOBALMV) have
    identical compiled-SVT and port fast costs; the DRL stack weights the
    first draft guessed were corrected to the measured 0/688/688,644/688,
    688,4. l6 test test_p2_14b_gm_rot.cpp replays gmrot+dtrace6 against
    decideInterGrid2x2 + independent shear-quad transcription + header
    quantization round-trip; second case enableGm=0 drops ROTZOOM/GLOBALMV
    and TL chooses NEWMV (candidate count 3 -> 2, no GLOBALMV); pipeline
    382/382 / 554,466. Artifact E2: structural_inter_search64_gm_rot.obu
    1,724 B (sha256
    EC6C177EB6431191F0E2EAD82C1AFE8BF98067A5B9C919541F2067E613F4F27C) +
    inter_search64_gm_rot_recon.raw 12,288 B (sha256
    53435F4EEAD0D9EFB9BF818B18A70A2B56E8542EEA27BFD9EE787C37071D585F).
    F1 Y/U/V = warp-predicted GLOBALMV leaves + residuals; l19 test
    test_p2_14b_gm_rot_artifact.cpp three-way pin (emitted TU == committed
    artifact; decision == oracle: ROTZOOM model, all four leaves mode 15
    GLOBALMV at (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2, 3
    candidates, motionMode 0, refs LAST/NONE, shear-gate luma
    1,675,360/2,576,560/1,799,056/1,339,520; recon == raw); l19 26/26 /
    83,322. Decode -InterSearchG2 64: ffmpeg 8.0.1 exit 0, 12,288 B, 6/6
    planes 1:1; libaom cross-decode 0/12,288. RED decode gate (adapter
    nontrans-GLOBALMV arm disabled, predMode 15 -> 99): F1 5,926/6,144
    differ first at offset 6,144. Mutations: byte 937 ^= 0x40 (ROTZOOM
    wmtype bit read as TRANSLATION): ffmpeg only frame 0 (6,144 B), libaom
    rejects frame 1 (zero_bit out of range); byte 939 ^= 0x04 (alpha):
    frame 1 dropped; byte 943 ^= 0x10 (ROTZOOM translation): frame 1
    dropped; byte 940 ^= 0x20 (alpha): both decoders 12,288 B, F1
    4,881/6,144 differ; M5 source set_global_motion_field applies the
    TRANSLATION swap to ROTZOOM too -> l6 fails field wmmat[0]
    229,376 == -221,184, GLOBALMV MV -2,621,400 == 1,048,561, luma
    105,458,896 == 1,675,360, cost 13,499,007,679 == 214,715,071; M6 shear
    gate drops the wmtype > TRANSLATION arm -> l6 P2-14b 12 assertions
    fail, TL GLOBALMV luma 2,253,936 == 1,675,360. Full suite: ctest 20/20
    @ 375.10 s; l5 221/221 / 102,080; pipeline 382/382 / 554,466; l8 42/42
    / 7,169; l16 363/363 / 7,066,398; l17 201/201 / 165,833; l18 151/151 /
    1,411,203; l19 26/26 / 83,322; GATE 920,805/442 diff 0; expected_
    p2search 60,034/665 diff 0; 18 pre-existing .obu unchanged (+2 new E2
    files; 19 .obu + 8 raws total). Lead re-verified at 47a36bb: main GATE
    920,805 B / 442 lines / diff 0; golden_rdo 663,938 B / 6,578 lines /
    diff 0 + 663,011-byte prefix byte-identical (sha256
    5de2b78c...3ccd33); golden_p2search diff 0; 19 .obu + 8 raws; all ten
    inter decode gates (-Inter, -Inter2, -InterSearch, -InterSearch2,
    -InterSearchC, -InterSearchM, -InterSearchO, -InterSearchW,
    -InterSearchG, -InterSearchG2 64) exit 0; ctest touched 8/8 @ 95.04 s.
    Deviations: ROTZOOM is the only non-translation model exercised end to
    end; AFFINE and gm_level 5/CORNERS/fast9 correspondence modes not
    wired; GLOBALMV + ROTZOOM only (GLOBAL_GLOBALMV/compound/inter-intra
    later); single-ref LAST 8-bit 4:2:0 EIGHTTAP_REGULAR 64x64 q100 one
    tile; P2-14a gm_type_rf0 = IDENTITY limitation stands (E2 has
    motion-mode switchable 0, symbol never written); E2 GM header isolated
    to the V6 writer via InterFrameHeaderParams.gmWmtype/gmWmmat (v3/v4/v5
    unchanged).
    51e0ab7 P2-15a: interpolation filter search (IFS) + artifact F1, 20
    files. l8: writeSequenceHeaderObuV3/bsf3SequenceHeader gain
    enable_interintra_compound + enable_dual_filter; InterFrameHeaderParams
    gains interpolationFilter/enableInterintraCompound/enableDualFilter;
    V5/V6/bsf3EncodeSpsV3/assembleTwoFrameTUv6 forward them (defaults 0
    keep prior SPS/header bytes identical). Test pins: switchable V6 header
    11 bytes 30 e0 20 00 00 6d 90 00 00 02 00; SPS payload 00 00 00 02 af
    ff 98 30 21 -> interintra ...9c 30 21, dual ...98 b0 21; 42-byte
    two-frame TU with switchable header at byte 28; l8 43/43 / 7,246.
    l6: InterDecisionInput.enableIfs; header filter SWITCHABLE(4) +
    IFS_MDS0; interpolation_filter_search inside interPuPredictionAv1;
    selected pack written back from blockMi.interpFilters -> injected cand
    -> fastCand[ci].interp_filters -> trace/grid/ClBlk; switchable rate
    charged in svtAomInterFastCost. Two missing surfaces found by the first
    probe (SIGSEGV) and landed: (a) 8-bit y_dequant_qtx rows from
    l15_rc::dcQuantQtx/acQuantQtx (modelRdForSb in IFS reads [baseQIdx][1]);
    (b) InterCtxXd.mi must be the CURRENT cell slot &l16Grid[miRow*16+miCol]
    because svt_aom_get_pred_context_switchable_interp indexes mi[-1]/
    mi[-miStride]. l6 384/384 / 554,731. Emission: plan carries
    interpFilters/interpolationFilter/enableDualFilter/gmWmtype;
    writeSearchedInterGridLeaf calls entropy::writeMbInterpFilter after the
    motion-mode block; encodeFrameInterQ trailing int ifsLevel = 0. l19:
    encodeSearchedInterIfsFrame (CS4 keyframe F0 + CS4-shift F1,
    enableIfs=1, oracle, V6 switchable header); l19 27/27 / 83,614. RED:
    C2039/C3861 encodeSearchedInterIfsFrame not a member / identifier not
    found. Artifact F1: structural_inter_search64_ifs.obu 234 B (sha256
    86FAF15F5C80982C8037C4BEC55CA07412CBA9B0183461C2DF44236A2BAA6460) +
    inter_search64_ifs_recon.raw 12,288 B (sha256
    BD54CF5BC6A2478F39388C02CC335C057303CE547170FC02FD35B9F14E1576F7).
    TD + multi SPS ...98 30 21 + CS4 key OBU 149 B payload + TD + inter OBU
    0x41 = 65 B = 11-byte header + 54-byte tile. Decode: ffmpeg 8.0.1
    12,288 B = 2 frames, 6/6 planes 0 differing; libaom 0/12,288;
    -InterSearchF 64 PASS 6/6 (also re-ran -InterSearch2 64 and
    -InterSearchG2 64: PASS); existing 19 .obu/8 .raw untouched (now 20/9).
    G2: dt7_emit + emit_inter_grid_ifs_decision, 4 dtrace7 rows.
    Compiled-SVT vs port costs match all 7 candidates: leaf0
    15,162,044/1,578,508; leaf1 1,448,173; leaf2 38,702,863/24,077,855;
    leaf3 105,159,363/62,121,587; ifsc 3/1/1/1; candidate packs 0/65537,
    65537, 0/65537, 131074/65537; chosen 1/0/1/1; all chosen leaves pack
    65537 (EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH). expected_rdo 663,938 -> 664,574
    B, 6,578 -> 6,582 lines, prefix 663,938 B identical, sha256
    D60A23D93294E5F7E5423CBA263D6711074ECD4A9E414A05A7181EB7EE1F73F1. GATE
    rebuilt byte-identical 920,805 B / 442 lines (sha256 8F022E82...AB7C2B);
    golden_p2search byte-identical 60,034 B / 665 rows (sha256 1873FD26...
    025959). Mutations: M1 omit writeMbInterpFilter -> l19 REQUIRE 233 !=
    234, both decoders drop F1 (6,144 B = F0 only); M2 header filter forced
    0 while tile has switchable symbols -> l19 4 byte asserts, both
    decoders drop F1; M3 emit symbol 0 while predicting SMOOTH -> l19 52
    byte asserts, ffmpeg 12,288 B with F1 1,297/6,144 differing vs
    committed raw (F0 0/6,144); M4 driver enableIfs=0 -> oracle rejects,
    REQUIRE(tuSize>0) fails; M6 icCtx.ifs_level=0 -> l6 2/2 cases fail,
    15/265 assertions (e.g. 15,154,838 == 15,162,044); M7 SPS interintra
    bit 0 -> l8 1 assert; M8 header filter forced regular -> l8 8 asserts.
    Suite: ctest 20/20 @ 373.93 s at 51e0ab7; l6/pipeline 384/554,731; l8
    43/7,246; l17 201/165,833; l19 27/83,614; l5 221/102,080. Lead
    re-verified at 51e0ab7: GATE 920,805/442 diff 0; golden_rdo 664,574 B /
    6,582 lines diff 0 + 663,938 prefix byte-identical (sha256
    d60a23d9...1f73f1); golden_p2search diff 0; 20 .obu + 9 raws; all
    eleven inter decode gates (adds -InterSearchF 64) exit 0; ctest touched
    8/8 @ 94.39 s. Deviations: single-ref LAST 2x2-of-32x32 8-bit 4:2:0;
    enable_dual_filter=0 (one filter symbol per leaf, single-direction
    filter sets only; 9-set dual arm not exercised); header filter only 0
    or 4; IFS rate in dtrace7 uses the real switchable_interp_fac_bits
    table (captured before the 777 sentinel and restored after); F1 has
    enable_interintra_compound=0.
    P2-15b (inter-intra) NOT landed; investigation correction: inter-intra
    cannot be signalled on a 64x64 leaf - reference
    svt_aom_is_interintra_allowed (entropy_coding.c:4923-4928) requires
    svt_aom_is_interintra_allowed_bsize = bsize >= BLOCK_8X8 && bsize <=
    BLOCK_32X32 (port twin isInterIntraAllowedBsize at
    src/l16_rdo/rate_est.cpp:1033-1035); getIiMask(BLOCK_64X64, 0) ==
    nullptr pinned at test_enc_prediction.cpp:1189; intrapred_buf is 32*32
    per mode (md_process.c:366). F2 must be a top-left 32x32 leaf.
    is_interintra_wedge_used(BLOCK_32X32) is true (wedge_params_lookup[
    BLOCK_32X32].bits = 4, inter_prediction.c:2011), so a non-wedge 32x32
    inter-intra block still emits the wedge_interintra flag (value 0);
    only the wedge mask/index path is avoidable (named gap: wedge-arm G2
    row + wedge mask family not extracted). Blueprint for the next push:
    l7 3 default CDFs (svt_rdo_gen.c:3894-3915) + InterFc arrays + memcpy +
    writeInterIntraBlock after MV suffix before motion-mode; l6
    enableInterintra, seqHdr.enableInterintraCompound=1, initIiMasks,
    ii controls + nsDriverCtxt.ii + runInjection restructure (currently
    gated on obmcOn && ov; TL leaf ov=0), InterIntraSearchCtx, intrapredBuf
    128 for top-left leaf, combineInterintra via l17 (mask-based), MdCand
    fields, real CDF copies in inter_rate_bridge, iiEnabled top-left-only;
    l19 adapter combineInterintra per component mask; driver fixture F1
    shift with F1 source = (shift(src)+128+1)>>1; header
    enableInterintraCompound=1 filter regular flags 0 (V6 12-byte header,
    SPS ...9c 30 21); 4 dtrace8 rows; artifact
    structural_inter_search64_interintra.obu + recon; -InterSearchII 64.
    e75d75b P2-15b: inter-intra on the top-left 32x32 leaf + artifact F2 (27
    files: l7 inter_symbols + 3 new *.inc extracts + test; l6 inter_decision/
    inter_emission/inter_rate_bridge/md_core/coding_loop_driver/pipeline +
    test_p2_15_ii.cpp; l19 forced_inter_driver/inter_prediction_adapter +
    test; 2 goldens; main_rdo, expected_rdo, verify_decode4). Inter-intra is
    not signalable on 64x64 so the II block is the TOP-LEFT 32x32 leaf
    (isInterintraAllowedBsize 8x8..32x32); SPS enable_interintra_compound
    makes every allowed 32x32 candidate pay the interintra_cdf session flag
    and non-wedge 32x32 II blocks still emit wedge_interintra flag 0 (wedge
    mask family + wedge-arm G2 row remain gaps). l7: 3 mechanical extracts
    from cabac_context_model.c:375-391 -> InterFc families +
    initDefaultInterFrameContext memcpy; InterMbMi gains is_interintra_used/
    interintra_mode/use_wedge_interintra/interintra_wedge_index;
    writeInterIntraBlock mirrors entropy_coding.c:5241-5269 (gate
    enable_interintra_compound && is_interintra_allowed: bsize 8x8..32x32,
    mode NEARESTMV..NEWMV, rf0 > INTRA, rf1 <= INTRA; interintra_cdf[group]
    (2); if used interintra_mode_cdf[group] (4); if wedge-used
    wedge_interintra_cdf[bsize] (2) and if used wedge_idx_cdf[bsize] (16));
    test_inter_symbols +2 cases / 89 assertions; RED compile C3861
    'writeInterIntraBlock' identifier not found and C2039 interintra_cdf/
    interintra_mode_cdf/wedge_interintra_cdf not members of entropy::InterFc;
    l7 103/103 / 97,676 (was 101/97,587). l6: InterDecisionInput.
    enableInterintra; InterDecisionCand/MdCand/BlockModeInfo carry II fields;
    applyMotionModeHeader sets seqHdr.enableInterintraCompound=1; runInjection
    for the top-left leaf (px==0 && py==0) nsCtrls.iiEnabled=1,
    interIntraCfg=1, wedgeModeSq/Nsq=0; fills InterIntraSearchCtx (bsize
    BLOCK_32X32, source origin, interIntraModeFacBits, wedgeIdxFacBits[bsize],
    useRdModel=0 SSE arm, lambda 33847, quantizer) + nsDriverCtxt.ii; calls
    inter::initIiMasks(); makeInjNsDrivers restructured to run when iiOn ||
    (obmcOn && ov != 0) || warpedOn (TL leaf ov=0; builder binds only
    non-null carriers so pre-P2-15b cells keep their exact driver set).
    Top-left intra predictors: fillIiIntraBuffers builds the four precomputed
    luma predictors with intra::buildIntraPredictors at the picture origin
    where every neighbour is unavailable: DC 128, V 127, H 129, SMOOTH from
    above 127 / left 129 / corner 128 (AV1 spec 7.11.2.2, reference
    enc_intra_prediction.c:86-225) - deliberate deviation from the briefed
    "constant 128" simplification (constant 128 exact only for DC; real
    unavailable-edge defaults keep the l6 search and l19/decoder prediction
    exact for all four INTERINTRA_MODES); chroma predictIntra callback does
    the same for 16x16 planes. predictInjected/interPredictCb carry II fields
    into l17 interPrediction; interFastCostCb projects c.interintra_mode/
    use_wedge/interintra_wedge_index; buildTrace/fillClBlk/putGridLeaf carry
    them. inter_rate_bridge: interintra_cdf/interintra_mode_cdf/
    wedge_interintra_cdf uniform placeholders replaced by real copies of the
    l7 default arrays. inter_emission: InterSearchedLeafPlan carries the II
    fields + enableInterintraCompound; fillSearchedLeafCarriers sets
    mb.ref_frame[1]=INTRA_FRAME for an II block; writeSearchedInterGridLeaf
    calls writeInterIntraBlock after the MV suffix before the motion-mode
    block; pipeline::encodeFrameInterQ gains trailing int interintraLevel = 0.
    test_p2_15_ii.cpp (2 cases / 299 assertions): dtrace8 replay + toggle;
    fixture s1'(x,y) = (shifted + 128 + 1) >> 1; chosen TL candidate 3 NEWMV
    mv (26,-4) packed -262118, predmv (0,0), drl 0, is_interintra_used 1,
    interintra_mode DC 0, non-wedge, refs LAST/INTRA, cost 2,527,390; TR
    NEWMV (36,-6) pred (26,-4); BL/BR NEARESTMV (26,-4). l19 adapter gains
    the inter-intra arm; artifact F2 structural_inter_search64_interintra.obu
    333 B (sha256 18A08D8E...F520896; SPS payload 00 00 00 02 af ff 9c 30 21;
    11-byte V6 inter header 30 e0 20 00 00 43 64 00 00 00 80 regular filter
    hp=1 flags 0) + inter_search64_interintra_recon.raw 12,288 B (sha256
    E2DAA337...DBE2AA); ffmpeg 8.0.1 exit 0 12,288 B 6/6 planes 0 differing;
    libaom cross-decode 0/12,288; -InterSearchII 64 PASS 6/6. Mutations: M1
    writeInterIntraBlock forces is_interintra_used 0 -> l19 REQUIRE tuSize ==
    artifact.size() fails; mutated 332 B; ffmpeg F1 1,536/12,288 differ (first
    6,144); M2 driver SPS enable_interintra_compound=0 -> l19 TU byte compare
    fails; libdav1d "Invalid data found when processing input", output
    6,144 B F0 only; M3 fillIiIntraBuffers intrapred 128 -> value change ->
    l6 dtrace8 fails, TL II luma 13,872 vs 13,808, cost 2,527,390 vs
    2,519,198; M4 l19 adapter II blend arm disabled -> TU size fails; 350 B;
    F1 1,536/12,288 differ. RED l19 artifact before generation:
    REQUIRE(readFileBytes("...structural_inter_search64_interintra.obu"))
    REQUIRE(false). GREEN: l6/pipeline 386/386 / 555,030 (+2 cases/+299); l7
    103/103 / 97,676; l8 43/43 / 7,246; l17 201/201 / 165,833; l19 28/28 /
    84,027 (+1/+413); ctest 20/20 @ 373.69 s at e75d75b. G2: 4 dtrace8 rows
    appended; expected_rdo 664,574 -> 665,380 B / 6,582 -> 6,586 lines (+806
    B/+4 rows); first 664,574 B byte-identical; sha256
    848C7B3B4AFC2114029AEDF19519925D8657A4EA015CD3DD1ADEEAD878941B1F;
    compiled-SVT and port costs match all 10 candidates (leaf 0 99,606,037/
    4,438,930/101,536,545/2,527,390; leaf 1 102,245,510/101,195,302; leaf 2
    93,273,222/123,350,874; leaf 3 254,376,308/324,473,532); TL nc4 (2
    ordinary + 2 II twins), TR/BL/BR nc2. GATE rebuilt byte-identical 920,805
    B / 442 lines; golden_p2search byte-identical 60,034/665. Existing 20
    .obu + 9 raws untouched (21 .obu / 10 raws). Deviations: II restricted to
    TL 32x32 leaf (TR/BL/BR have no II candidates, emit session flag 0);
    non-wedge only (wedge mask family + wedge-arm G2 row named gaps;
    wedge_idx writer l7-tested only); single-ref LAST, 8-bit 4:2:0,
    EIGHTTAP_REGULAR, one 64x64 tile, no hbd/IFS+II combination; BL/BR/TR
    chosen leaves inherit TL MV (26,-4); modeCtx 0/50/50/84, ov 0/1/1/2,
    modes 16/16/13/13. Lead re-verified at e75d75b: GATE 920,805/442 diff 0;
    golden_rdo 665,380 B / 6,586 lines diff 0 + 664,574 prefix byte-identical
    (sha256 848c7b3b...941b1f); golden_p2search diff 0; 21 .obu + 10 raws;
    all twelve inter decode gates (adds -InterSearchII 64) exit 0; ctest
    touched 8/8 @ 94.25 s. P2-16 CLOSE: P2-1..P2-16 = 56 commits
    cd0e086..e75d75b; deliverable docs/p2_close_2026-12-17.md (measured P2
    range src/ added 26,227/del 228 across 119 files; non-test src added
    12,370/del 199 across 61 files: l6_pipeline 4,601, l16_rdo 2,620,
    l19_encoder 2,214, l5_motion 1,239, l17_inter 1,096, l8_bitstream 304,
    l7_entropy 294, l18_picmgmt 2; tests 13,857/del 29 across 58 files; 21
    .obu + 10 raws; 21 decode gates = 12 inter + 9 keyframe/color;
    expected_rdo 371,537 -> 665,380 B / 5,111 -> 6,586 lines; design estimate
    ~4,100 nb reference port band 4,000-4,400 vs measured non-test added
    12,370 lines - different measures, no coverage-ledger move claimed;
    ctest 20/20 @ 373.69 s). Mode/setting matrix + remaining gaps in
    docs/p2_close_2026-12-17.md. P3 (full RD) started: docs/p3_full_rd_design_
    2026-12-17.md + additive RD-cost slices in flight.
WHAT IS NOT WIRED (measured 2026-12-17): all 16 references to the three
adapters before a3b were inside src/l19_encoder and its tests; after a3b
the adapters are still referenced only inside src/l19_encoder and its tests
(the driver test binds them) - zero production callers; l19 has no top-level
entry that builds carriers, sets bypass_encdec=0, or assembles a frame -
EXCEPT the a4b/a4c forced paths: encodeForcedInterFrame and
encodeForcedInter2x2Frame build the forced two-frame artifacts through
encodeFrameChromaQ + encodeFrameInterQ (with the real interPredictAdapter) +
assembleTwoFrameTUv3; they are called only from tests (zero production
callers; no general encode loop, CLI, y4m or IVF).
performInterCodingLoop / performIntraCodingLoop / encodeB / encodeLoop are
called only from src/l6_pipeline/tests/test_coding_loop_driver.cpp with
recording stubs; encodeB early-returns when bypass_encdec (documented as
structurally 1 in production). Of the nine coding-loop wall callables only
EstimateTransform, QuantizeInvQuantize and InterPrediction are bound by l19;
PredictIntraBlock, TuneLambda, SsimRdmult, CflPred, TxSizeBits and
UpdateStats are unbound. l6 emit loops write keyframe tile payloads plus
the forced inter walks (encodeFrameInterQ: single 64x64 leaf and 2x2 32x32
grid with neighbor contexts + inter tx-type); l8 assembles
keyframe structural TUs plus the 2-frame TD + SPS_multi + key OBU + TD +
inter OBU stream (assembleTwoFrameTUv3); l7 inter symbols, non-key header
branches and the inter tile walk are exercised by the a4b path. a3c
enlarged the l19 adapters (luma edges/frame dims, 4:2:0 chroma,
TX_8X8/4X4/32X32, cul fix) and factored cl::buildInterPredictionArgs.
Still absent: searched ME/inter modes (P2), full RD (P3), keyframe
generalization/multi-tile/multi-frame GOP (P4), filters (P5), C ABI/CLI/
y4m/IVF, a4d geometries.
REVISED SLICE ORDER (the plan as described had a3 = drive
perform_inter_coding_loop with real geometry + non-identity oracle; the
landed a3 is narrower): M1-a3b driver integration + predictor origin
contract (LANDED d30b405); M1-a4a header + multi SPS + 2-frame TU assembly
(LANDED fb556f1); M1-a3c fractional-MV non-identity prediction oracle,
chroma ref-plane/subsampling contract, TX_8X8/4X4/32X32+ quantize coverage
(LANDED d35d913, 4797b5a, 22f6096, 2f71fdc, 0759629); M1-a4b inter emission
walk (encodeFrameInterQ single 64x64) + l19 2-frame driver + decode gate
(LANDED 98773b6, 8306e01, 1a8579e); M1-a4c 2x2 32x32 neighbor contexts +
inter tx-type (LANDED da45cb1, 710267f, 404e668, b1f3bf7, e4e503d, 791343c);
M1-a5 close done in docs. NEXT: P2/M2 searched ME per
docs/p2_m2_searched_me_design_2026-12-17.md (P2-1 golden_p2search generator
first). Design notes: docs/m1_a4_design_2026-12-17.md,
docs/m1_a3c_design_2026-12-17.md, docs/m1_a4c_design_2026-12-17.md, P2:
docs/p2_m2_searched_me_design_2026-12-17.md.

(4) COVERAGE REPORTING CORRECTED - A2 PASS-3 RESET + WALL-INCLUSIVE CAVEAT.
The 75.6% headline was not wrong arithmetic, but it was mis-framed and A2
was inflated. A2 pass-3 reset (adopted rulings 5a/5b/5d; full span
arithmetic in docs/coverage_rebaseline_2026-12-17.md):
  rulings: 5d slice-cited ranges; 5b cross-layer allowed + registered
  (scale_chroma_bsize 53 -> l17; availability 138 -> l6); 5a plumbing/data
  INCLUDED by the dispatch-chain equivalence (the file's own functional-
  coverage definition, coverage_areas.txt:29-32); 5c resolved by the wall
  ratification.
  A2 = 2,783 / 3,478 = 0.80017 (was 0.9195 / 3,198). Covered = ported
  algorithmic 1,375 (enc 386 + lbd-era 26 bodies 439 + hbd 305 + S7 54 +
  cross-layer 191) + plumbing/data 1,408. Residual 695 = walls 430 +
  open_loop_mb park 19 + headers 246 (unclassified, 0 covered). Alternative
  exclude-5a: 1,375/3,478 = 0.39534. PASS-2 CORRECTION: the 531 lbd-era
  figure was an overlapping start-to-next-def sum (439 disjoint bodies + 70
  interleaved non-body + 22 double-counted boundaries); the 26 bodies are
  439 disjoint nb.
  MEASURED AFTER PASS 3 (coverage.ps1 stdout, 2026-12-17): TOTAL 112,913 /
  149,812 = 75.4% (was 75.6%; -415 = A2 only); pre-ruler 71.6%; WIRED 44.9%;
  gap 36,899; areas file 97,849 B sha256:44E1E5CD9010CCD9.
  PASS-4 RESET (A5 + A7 over-credit, docs/coverage_reset2_2026-12-17.md;
  executed and re-measured 2026-12-17): the gap itemization showed two rows
  credited more than the live tree contains. A5: recorded 0.9239 / 7,816;
  measured ported bodies 3,436 + non-body 2,177 + headers 936 = 6,549 max;
  unported 1,911 (wall 274 + genuine portable 1,637); legacy 0.55 base 4,653
  removed; NEW 0.77411 (6,549), gap 1,911 (over-credit removed 1,267). A7:
  recorded 0.6929 / 995; measured ported bodies 152 + non-body 71 + headers
  544 = 767 max; unported 669 (all wall/config-dead; adds kernel body 13 +
  reorder-queue 11); legacy 0.40 base 574 removed; NEW 0.53412 (767), gap
  669 (over-credit removed 228). MEASURED AFTER PASS 4: TOTAL 111,418 /
  149,812 = 74.4% (pre-ruler 111,418/157,718 = 70.6%); WIRED SHARE 44.2%
  (49,240 / 111,418); INDEPENDENCE 19/114; +1 pt = 1,498; gap 38,394; areas
  file 102,553 B sha256:1AAE9CAFC551A5C9. The header=0 alternative (stated,
  not adopted) is 73.4% / gap 39,874.
  WHOLE-GAP CLASSIFICATION AFTER PASS 4 + ITEMIZATION (docs/
  gap_itemization_2026-12-17.md; A5/A7 arithmetic per reset2): 38,394 =
  14,399 identified unported surface (2,164 non-portable wall = 2,074 bodies
  + 90 A3 driver non-body; 12,235 PORTABLE, PARITY-REQUIRED = A3 2,003 +
  A4 8,595 + A5 1,637) + 5,337 header/non-body accounting residual (A3
  3,067 + A4 2,071 + A12 199) + 18,658 other itemized wall/park story (A1
  1,185; A2 695; A6 6,462; A8 1,215; A9 9; A10 5,597; A11 2,524; A13 971).
  74.4% is WALL-INCLUSIVE reference-line coverage; coverage.ps1 still has no
  wall-excluded denominator or walls field, so "all portable C ported 1:1 /
  parity achieved" is NOT independently reproducible. Do not present 74.4%
  as completion. The 12,235 portable gap is the real remaining port work
  (see (7)). If a parity figure is wanted: add a walls ledger (seeded from
  the 2,164 measured wall nb) + a second (wall-excluded) metric line with
  explicit unclassified gap; adopt one global header convention; re-audit
  the A3 355 / A4 863 legacy bases. Stale prose verified/fixed in the
  reset2/gap docs: A10 components sum 5,804 = 4-file TOTAL (use gap 5,597);
  A11 fft HOLD 278 landed (AN12-AN14); A9 99.849% prints 100%, gap 9 = A9E
  judge-cap residue; A14 IP1 park sentence stale (SAD wrappers landed 119
  nb); A8 svt_sb_compute_cdef_list = enc_cdef.c:153-184 = 30 nb.

(5) TODO LIST / DOC REFRESH (this entry's edits):
  - docs/todo.md: this entry + the top direction banner; A0 entries for M1
    and coverage updated.
  - README.md + docs/project_status.md: 20/20 tests (was 19/19) at 399.2 s
    measured 2026-12-17; coverage 75.4% re-measured; coverage-is-not-
    completion caveat; M1 status; full-parity goal reset.
  - AGENTS.md: completion-metric headline + per-area table brought to the
    2026-12-17 measured state (was 2026-11-14 / 60.1%); last-measured-state
    block refreshed; historical campaign text kept as history.
  - Stale claims corrected/qualified where load-bearing: luma decision is
    RD-lite + chroma SAD (pipeline.h:150-177), not "D2 SAD" only; angle-delta
    and tx-type are landed in the emission (RE6/RE7), not fixed at 0/DCT_DCT;
    !KEY header branches are PORTED in header_symbols.cpp, the gap is l8
    wiring; FS5d OPEN; default scan + TX_16X16-only are M1-a2b scope limits.
  - New: docs/production_program_2026-12-17.md (full-parity program phases,
    slice queue, gates), docs/m1_a4_design_2026-12-17.md (a4 design),
    docs/m1_a3c_design_2026-12-17.md (a3c slices), docs/
    gap_itemization_2026-12-17.md (18,241 itemized), docs/
    coverage_reset2_2026-12-17.md (A5/A7 reset).

(6) VERIFICATION STATE AT ENTRY (measured 2026-12-17): at b702e2e (entry
start) build exit 0, ctest 20/20 @ 399.2 s, GATE 885,347 B / 427 lines /
diff 0, coverage 75.4% / 112,913. After M1-a3b (d30b405): build OK, ctest
20/20 @ 380.36 s (l19_encoder 5/5 cases, 8901 assertions), GATE diff 0
(885,347 B / 427 lines); coverage unchanged (areas/source math independent
of the new test code). 9 .obu artifacts content-1:1 (recorded; fixtures
unchanged). master ahead 11 of origin at entry; the docs/coverage
rebaseline + a3b commits land with this entry. After M1-a4a (fb556f1):
ctest 20/20 @ 386.81 s (l8 35/35 cases / 5717 assertions; new a4a test 820
assertions), GATE 886,881 B / 430 lines / diff 0 (delta +1,534 B / +3 lines,
the three new gate lines only); coverage unchanged at 75.4% / 112,913
(reference-line math independent of src/l8).
  After pass-4 coverage reset: TOTAL 111,418 / 149,812 = 74.4%; WIRED 44.2%;
  gap 38,394. M1-a3c fully landed (d35d913, 4797b5a, 22f6096, 2f71fdc,
  0759629): l19 16/16 cases / 39,796 assertions; full ctest 20/20 @ 387.69 s
  at 0759629; GATE 886,881 B / 430 lines / diff 0.
  After M1-a4b (98773b6, 8306e01, 1a8579e): l6 359 cases / 537,656
  assertions, l8 36/36 / 5,914, l19 17/17 / 40,197; full ctest 20/20 @
  398.47 s at 1a8579e; GATE 903,164 B / 435 lines / diff 0 (Lead
  re-verified: gen 903,164 B, diff 0; decode gate exit 0, 6/6 planes 0
  differing); ten committed .obu artifacts (nine keyframes + 2-frame
  structural_inter_64.obu 198 B); coverage unchanged at 74.4% / 111,418 /
  WIRED 44.2% (reference-line math independent of the new src/test lines).
  After M1-a4c (da45cb1, 710267f, 404e668, b1f3bf7, e4e503d, 791343c): l7
  98/98 cases / 97,521 assertions, l5 202/202 / 67,041, l6 360/360 /
  550,151, l8 37/37 / 6,566, l19 18/18 / 40,536; full ctest 20/20 @ 397.36 s
  at 791343c; GATE 920,805 B / 442 lines / diff 0 (Lead re-verified: gen
  920,805 B, diff 0; -Inter2 64 exit 0, 6/6 planes; -Inter 64 exit 0, 6/6
  planes); eleven committed .obu artifacts; coverage unchanged at 74.4% /
  111,418 / WIRED 44.2%. M1-a5 close recorded (P1 exit met).
  After P2-1..P2-4 (4b15189, 4d36ac7, bbf1b00, bd6bc12): golden_p2search
  generator (665 rows / 60,034 B) + mcomp subpel helpers + both subpel
  trees bound into l6 md_core + OBMC subpel tree; l5 217/217 / 100,800
  assertions; pipeline 362/362 / 551,583; full ctest 20/20 @ 398.00 s at
  bd6bc12; main GATE 920,805 B / 442 lines / diff 0; coverage unchanged.
  After P2-5/P2-6 (57d1dd9, 87ab7cf): motionEstimationB64 + performGmDetection
  landed (13 mutations killed); rdo fork flip + inter rate fill landed
  (expected_rdo 371,537 -> 579,777 B / 5,111 -> 5,311 lines, all 5,111
  pre-existing intra lines byte-identical); l16_rdo 338/338 / 6,922,191
  assertions; l5 220/220 / 102,074; pipeline 362/362; ctest 20/20 @ 388.65 s
  at 87ab7cf; main GATE 920,805 B / 442 lines / diff 0; expected_p2search
  60,034 B / diff 0; coverage unchanged.
  After P2-7a/P2-7b (44f9823, 5b0cf6a): inter_ctx (pred-context family) +
  inter_cost (fast-cost family + pcs predicates) landed; expected_rdo
  579,777 -> 605,734 -> 648,468 B / 5,311 -> 5,684 -> 6,455 lines
  (+373/+771 rows), prefixes byte-identical; l16_rdo 354/354 / 7,066,098
  assertions; 13/13 mutations killed; ctest 20/20 @ 373.21 s at 5b0cf6a;
  main GATE 920,805 B / 442 lines / diff 0; expected_p2search 60,034 B;
  coverage unchanged.
  After P2-8a/P2-8b (05d4f99, 35a6133): l17 calcTargetWeightedPred +
  pickInterintraWedge + modelRdForSbWithCurvfit (G2 mrc_curv 18 rows);
  l16 interIntraSearch + wmMotionRefinement + obmcMotionRefinement +
  singleMotionSearch (OBMC arm wired via findBestObmcSubPixelTreeUp) +
  real InjNsDrivers; is_valid_mv_diff/check_mv_validity/mv_check_bounds
  were already landed (not re-ported); expected_rdo 648,468 -> 650,057 B /
  6,455 -> 6,473 lines (+18 rows; prefix identical); l17 180/180 / 164,619
  assertions; l16_rdo 361/361 / 7,066,251; 8/8 mutations killed; ctest
  20/20 @ 374.30 s at 35a6133; main GATE 920,805 B / 442 lines / diff 0;
  expected_p2search 60,034 B; coverage unchanged.
  After P2-9a/P2-9b (826738b, 7f1d768): l17 model_rd_for_sb + psy/full-dist
  chain + switchable rate/isInterpNeededMd (G2 mrd_sb 18 rows) +
  interpolation_filter_search + interPuPredictionAv1 dispatcher (IFS
  fixture, six-stage routing); expected_rdo 650,057 -> 651,517 B / 6,473 ->
  6,491 lines (+18 rows; prefix identical); l17 197/197 / 165,639
  assertions; ctest 20/20 @ 373.74 s at 7f1d768; main GATE 920,805 B / 442
  lines / diff 0; expected_p2search 60,034 B; coverage unchanged. Flagged
  pre-existing defect: enc_prediction.h:538 kPredGlobalGlobalMv = 24 should
  be 23 (GLOBAL_GLOBALMV; 24 is NEW_NEWMV) - no current cell affected;
  P2-12/P2-14 need it fixed.
  After P2-9c (4e82b00): kPredGlobalGlobalMv 24 -> 23 (isGlobalMvBlock
  exported + pinned); l17_inter 198/198 / 165,666 assertions; ctest 20/20 @
  377.10 s at 4e82b00; GATE 920,805 B / 442 lines / diff 0; expected_rdo
  651,517 B / 6,491 lines; expected_p2search 60,034 B untouched.
  After P2-10a/P2-10b (abda317, b84c009): searched decision driver + dtrace
  golden (G2 6 rows) + searched emission + artifact A
  structural_inter_search64.obu (201 B, ffmpeg 8.1.2 6/6 planes, -InterSearch
  64) + v4 header + recon raw 6,144 B; 12 committed .obu; expected_rdo
  651,517 -> 652,196 -> 652,194 B / 6,497 lines (651,517 prefix
  byte-identical); l6 366/366 / 551,870; l19 19/19 / 47,123; ctest 20/20 @
  373.15 s at b84c009; main GATE 920,805 B / 442 lines / diff 0;
  expected_p2search 60,034 B. Flagged pre-existing lambda defect
  (computeRdMult/av1LambdaAssignMd bit_depth 0/1 vs dcQuantQtx kEbEightBit=8;
  floor 3; existing test pins buggy behaviour) - fix as P2-10c.
  After P2-10c (9e16193): l6 lambda chain 8/10/12 + reference
  SvtAv1FrameUpdateType ordinals; computeRdMult reproduces 28,883 / fixture
  lambda 33,847; filtered lambda/ordinal tests 10/10 / 333 assertions;
  ctest 20/20 @ 377.26 s; GATE/expected_rdo/p2search/artifact A unchanged.
  After P2-11a/P2-11b (efc5168, 36d760e): per-leaf searched 2x2 driver +
  neighbour contexts + dtrace2 rows + searched 2x2 emission + artifact B
  structural_inter_search64_g32.obu (236 B, -InterSearch2 64 6/6 planes,
  libaom cross-decode) + 13 committed .obu; expected_rdo 652,194 -> 652,752
  B / 6,501 lines (+4 rows, prefix byte-identical); l6 13,347 assertions
  filtered / l19 20/20 / 53,791; ctest 20/20 @ 374.82 s at 36d760e; GATE
  920,805 B / 442 lines / diff 0; expected_p2search 60,034 B. ffmpeg on PATH
  measured 8.0.1-full_build (not 8.1.2; correction recorded). Single-ref
  context emission source = xd->neighbors_ref_counts (writeRefFrames ->
  getPredCdfSingleRefP*; local p1/p3/p4 are readback bookkeeping).
  After P2-12a/P2-12b (a288161, 6257c43): compound writers/CDFs + v5/3-frame
  headers + G2 refs 12 / cmp 4 rows + multi-ref/compound decision/emission
  + artifact C structural_inter_search64_compound.obu (218 B, 3 frames,
  -InterSearchC 64, 9/9 planes, libaom cross-decode) + l17 64x64
  diffwtd-mask overflow fix + heap aggregates; expected_rdo 652,752 ->
  657,717 -> 658,222 B / 6,518 lines (prefix byte-identical); 14 committed
  .obu; ctest 20/20 @ 373.08 s; GATE 920,805 B / 442 lines / diff 0;
  expected_p2search 60,034 B. Flagged UNIDIR_COMP_REFS 2 -> 4 defect +
  missing pick_interinter_mask G2 row + undecoded masked compound block.
  After P2-12c/P2-12d/mask row (440d4ce, fe87e45, c19fbc4): UNIDIR_COMP_REFS
  2 -> 4 with G2 Section 16 uni rows (expected_rdo re-baselined: 658,222 ->
  659,338 B / 6,518 -> 6,550 lines, 567 changed / 32 appended); artifact C2
  structural_inter_search64_masked.obu (219 B, group-1 COMPOUND_DIFFWTD
  decoded, -InterSearchM 64, 9/9 planes, libaom cross-decode) + cmp 17 +
  Section 18 pi_seg 10 rows (DIFFWTD mask_type selection); expected_rdo
  660,376 B / 6,561 lines (659,338 and 659,841 prefixes byte-identical);
  l6 374/374 / 552,980, l16 363/363 / 7,066,398, l17 198/198, l19 22/22 /
  66,829, ctest 20/20 @ 373.60 s at c19fbc4; GATE 920,805 B / 442 lines /
  diff 0; 15 .obu + 4 recon raws. Flagged: l18 cdfavg.h UNIDIR_COMP_REFS=9
  defect; wedge-arm G2 row blocked (wedge-mask family not extracted).
  After P2-12e (092d933): l18 cdfavg UNIDIR 9 -> 4 + [3][3][3] dims; l18
  151/151 / 1,411,203; ctest 20/20 @ 376.90 s; GATE/expected_rdo/p2search/
  15 .obu unchanged. Audit finding: l17 new mask case missing from the built
  exe at c19fbc4 (stale 198/198; derived 199 / 165,818); l6 derived 553,119;
  reconfigure+rebuild+re-run assigned to the P2-13 agent.
  After P2-13a (3c74270): artifact D structural_inter_search64_obmc.obu
  272 B (decoded OBMC motion-mode stream, -InterSearchO 64, 2 frames 6/6
  planes, libaom cross-decode); expected_rdo 661,202 B / 6,565 lines (+4
  dtrace3 rows; 660,376 prefix byte-identical); l6 376/376 / 553,351, l17
  199/199 / 165,818 (reconfigure performed), l8 41/41 / 7,123, l19 23/23 /
  73,290; ctest 20/20 @ 373.26 s; GATE 920,805 B / 442 lines; 16 .obu + 5
  recon raws. Warped NOT landed (l8 primitives pinned; injection/emission/
  prediction/artifact pending).
  After P2-13b (2fe6b64) + P2-14a (b19692f): artifact D2
  structural_inter_search64_warped.obu 301 B (decoded WARPED motion mode,
  -InterSearchW 64, 2 frames 6/6 planes, libaom F1 0/6,144; 4 dtrace4 rows /
  20 measured candidates (nc 2/6/6/6), expected_rdo 661,202 -> 662,336 B /
  6,565 -> 6,569 lines)
  and artifact E structural_inter_search64_gm.obu 1,630 B (decoded GLOBALMV
  TL, GM LAST TRANSLATION header, -InterSearchG 64, 2 frames 6/6 planes,
  libaom 0/12,288; 4 dtrace5 rows / 9 measured candidates (nc 3/2/2/2),
  expected_rdo 662,336 ->
  663,011 B / 6,573 lines; 12,288 B hash-keyframe raw shape); 18 .obu + 7
  raws; l5 221/221 / 102,080, l8 41/41, l6 380/380 / 554,090, l19 25/25 /
  81,509; ctest 20/20 @ 374.82 s; GATE 920,805 B / 442 lines; nine inter
  decode gates green. Deviations: GLOBALMV at TL only, translation GM
  model only in artifact E (ROTZOOM/AFFINE shear gate unexercised),
  MV_8x8 gm_level 4 only.
  After P2-14b (47a36bb): artifact E2 structural_inter_search64_gm_rot.obu
  1,724 B (ROTZOOM GM + shear-quad GLOBALMV, all four leaves GLOBALMV,
  -InterSearchG2 64 6/6 planes + libaom 0/12,288); gmGetParamsCost fixed
  verbatim (ROTZOOM 31,232 / AFFINE 40,960 / TRANSLATION 8,192); 5 dt6 rows
  (gmrot + 4 dtrace6) / 12 candidates, expected_rdo 663,011 -> 663,938 B /
  6,573 -> 6,578 lines; 19-byte V6 header scrub[256] fix; l17 201/201 /
  165,833; pipeline 382/382 / 554,466; l8 42/42 / 7,169; l19 26/26 /
  83,322; ctest 20/20 @ 375.10 s; 19 .obu + 8 raws; ten inter decode gates
  green. Deviations: ROTZOOM only (AFFINE/CORNERS/fast9 not wired),
  GLOBALMV+ROTZOOM only.
  After P2-15a (51e0ab7): artifact F1 structural_inter_search64_ifs.obu 234
  B (decoded switchable-filter stream, -InterSearchF 64, 2 frames 6/6
  planes, libaom 0/12,288; 4 dtrace7 rows / 7 candidates, expected_rdo
  663,938 -> 664,574 B / 6,578 -> 6,582 lines); 20 .obu + 9 raws; l6
  384/384 / 554,731, l8 43/43 / 7,246, l19 27/27 / 83,614; ctest 20/20 @
  373.93 s; GATE/p2search unchanged; eleven inter decode gates green.
  P2-15b NOT landed (inter-intra 8x8..32x32 only -> F2 = top-left 32x32;
  blueprint in the P2-15a paragraph above).
  P2 CLOSED at e75d75b (2026-12-17): P2-15b inter-intra landed (artifact F2
  333 B, -InterSearchII 64, 6/6 planes + libaom; dtrace8 4 rows / 10
  candidates, expected_rdo 664,574 -> 665,380 B / 6,582 -> 6,586 lines);
  P2-16 close deliverable docs/p2_close_2026-12-17.md (mode/setting matrix,
  P2 range measurements, P3 handoff); 21 .obu + 10 raws, 21 decode gates;
  ctest 20/20 @ 373.69 s at e75d75b.
  P3 IN PROGRESS (stopped at clean HEAD 8ffa80f, 2026-12-17): design
  docs/p3_full_rd_design_2026-12-17.md (8d7a217; 419 lines / 37,700 B at
  HEAD; measured unported-A4 inventory, data flow, P3-1..P3-10 plan,
  switch-over/re-baseline plan, execution notes); P3-1 6bbd2f3 full-RD cost
  surface: new src/l16_rdo/rd_cost.{h,cpp} ports 7 rd_cost.c functions
  verbatim = 278 nb (get_tx_size_context 31, cost_tx_size_vartx 47,
  cost_selected_tx_size 21, svt_aom_tx_size_bits 29,
  svt_aom_get_tx_size_bits 31, svt_aom_full_cost_pd0 12,
  svt_aom_full_cost 107); two latent W25 TX-domain defects fixed (TX_SIZES
  4 -> 5 / MAX_TX_CATS 3 -> 4 / TXFM_PARTITION_CONTEXTS 15 -> 21 /
  txfmPartitionContext (19-1-max)*2 -> (L16_TX_SIZES-1-max)*2; txsizeToBsize
  identity {0..18} -> reference BlockSize map {0,3,6,9,12,1,2,4,5,7,8,10,
  11,16,17,18,19,20,21}); new oracle tool golden_p3rd separate from G2
  (G2 rdo_shims keeps the reduced TX domain baked into committed P2-6 rows):
  59 rows / 9,981 B sha256 341C8623...8D9DE8 (fc_txsz 20, fc_txsz_wrap 12,
  fc_full 21, fc_full_pd0 6); RED test C1083 'rd_cost.h' missing; GREEN P3-1
  7/7 / 8,338, l16 370/370 / 7,074,686, ctest 20/20 @ 380.17 s; 11/11
  mutations killed; guards unchanged. P3-2 8ffa80f per-quadrant
  source-to-recon distortion: new src/l6_pipeline/rd_dist.{h,cpp} ports
  calc_scr_to_recon_dist_per_quadrant (50 nb) over
  picops::spatialFullDistortion; quadrants c+(r<<1); chroma only has_uv &&
  uv_mode <= CHROMA_MODE_1 && quadrant_size > 4; golden_p3rd Section 5
  rd_quad 12 rows -> expected_p3rd 71 rows / 10,701 B sha256
  F54316AA...52488930; RED test C1083 'rd_dist.h' missing; GREEN P3-2 2/2 /
  106, l6 388/388 / 555,136, ctest 20/20 @ 382.98 s on final tree; 10/10
  mutations killed. Lead-verified at 8ffa80f: GATE 920,805/442 diff 0;
  golden_rdo 665,380 B / 6,586 lines diff 0; golden_p2search 60,034/665 diff
  0; golden_p3rd 10,701 B / 71 lines diff 0 (sha256 f54316aa...52488930);
  21 .obu + 10 raws clean. Deviations: G2 world untouched (test_rdo_golden
  legacy 3/15 fill); inter_rate_bridge new tx CDF rows (cat 3, ctx 15..20)
  uniform placeholders until P3-7 real defaults + allowUpdateCdf; lossless
  gates fold false (CONFIG_ENABLE_LOSSLESS 0); internal carrier structs
  until P3-10 switch-over mapping.
  NEXT ACT: resume P3-2b svt_aom_txb_estimate_coeff_bits_pd0 (108 nb +
  coefficient-chain oracle) -> P3-3 coding_loop_context_generation +
  init_fast_loop (25 nb; needs default tx CDFs) -> P3-4 full_loop_core
  single-DCT (183+308+253) -> P3-5 product_full_mode_decision (203 +
  helpers) -> P3-6 TX search (939+113) -> P3-7 config/stats -> P3-8 CFL ->
  P3-9 partition search -> P3-10 switch-over + deliberate re-baseline
  (expected_rdo/GATE/p2search/21 .obu/21 gates; dtrace..dtrace8 30 rows +
  cmp 16/17 hybrid rows to revisit; Sections 1-13,16 + pi_seg expected
  stable); then P4 stream surface (keyframe completeness, multi-frame/GOP,
  IVF/OBU, CLI y4m, C ABI, settings matrix; A5 emission gap 1,544 nb), P5
  in-loop filters (deblock/CDEF/restoration), P6 FFmpeg integration after
  production readiness. First docs task on resume: P3 design/P3-1/P3-2
  provenance in golden_gen README/provenance.md/layers.md.
  RESUME NOTES (2026-12-17 evening): P3 design/P3-1/P3-2 provenance landed
  in golden_gen README/provenance.md/layers.md at 00cefa8; P4/P5/P6 design
  landed at 332032b (docs/p4_p5_p6_design_2026-12-17.md, 84,413 B / 805
  lines: measured remaining-gap inventory + ordered P4-1..P4-12, P5-1..P5-8,
  P6/P7 plan; A5 genuine portable gap 1,637 nb; P3 remainder ~7,679 nb;
  "pinned CONFIG_ENABLE_HIGH_BIT_DEPTH=0" is a PORT FOLD, not the vendored
  default -> hbd is P4-10a/b/c; aomdec/dav1d not on PATH - only ffmpeg 8.0.1
  libdav1d + libaom-av1; stale PARKED comments in l10_filters/
  restoration_pick.h, l10_filters/cdef.h, l6_pipeline/pd_helpers.h).
  P3-2b e65830b LANDED (coefficient-cost chain: txbEstimateCoeffBitsPd0 23
  nb + txbEstimateCoeffBits 85 nb over costCoeffsTxb/costSkipTxb; 179
  non-blank port lines in rd_cost.{h,cpp} + 20 in rate_est.{h,cpp};
  golden_p3rd Sections 6-9 txb 95 / txb_pd0 76 / txb_comp 5 / txb_upd 8 =
  184 rows; expected_p3rd 71 -> 255 rows / 10,701 -> 21,819 B sha256
  86668997...F5D4844; two latent defects found by the oracle and fixed:
  FcTokenCdfs/coeffFacBits TX_SIZES 4 -> L16_TX_SIZES 5 (pipeline.cpp l7
  token copy truncated the 5th table; TX_SIZES stays 4 as the G2 tag so
  expected_rdo unchanged) and estimateCoefficientsRate coeffBrCdf[tx_size]
  missing the reference AOMMIN(tx_size,TX_32X32) clamp
  (md_rate_estimation.c:554; lps_cost differed for txs_ctx 4, 1,077 ints;
  test_rate_est oracle fixed the same way, loop extended to 5 and brRate[4]
  -> [4+1]); RED C2065 kMaxTxSquare / first row CHECK(out.y==r[22]) 0 ==
  12226; GREEN P3-2b 6/6 / 875, l6 394/394 / 556,011, l16 370/370 /
  7,076,629, ctest 20/20 @ 377.99 s; 16/16 mutations). P3-3 ecbf2b6 LANDED
  (codingLoopContextGeneration 19 nb + productCodingLoopInitFastLoop 6 nb
  in coding_loop_helpers + 4 getters in inter_ctx: getSkipContext 7,
  getKfYModeCtx 17, getSkipModeContext 7, getIntraInterContext 15 +
  intraModeContext table 15; reuses P2-7a collectNeighborsRefCounts; 164
  non-blank port lines in 7 non-test files; md_core.cpp file-local
  isInterSinglerefMode dropped -> l16_rdo::isInterSinglerefMode;
  golden_p3rd Section 10 ctxgen 24 rows; expected_p3rd 255 -> 279 rows /
  21,819 -> 24,183 B sha256 B0B16575...A21175; first fixture draft
  entangled availability with inter/intra so M17 survived; fixture reworked
  and 21/21 mutations die; RED C2182 InterBlockMi / first row CHECK 81 ==
  0; GREEN 2/2 / 401, l6 396/396 / 556,413, l16 370/370 / 7,076,630, ctest
  20/20 @ 375.64 s). 1caa85a docs-only: P3-4 state/plan appended to
  docs/p3_full_rd_design_2026-12-17.md (measured spans
  av1_perform_inverse_transform_recon_luma 58 nb, recon 195 nb,
  perform_dct_dct_tx 308 nb, full_loop_core 166 nb; planned split). Lead
  re-verified at 1caa85a: GATE 920,805/442 diff 0; golden_rdo 665,380 B /
  6,586 lines diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
  24,183 B / 279 rows diff 0 sha256 b0b16575...; expected_p3rd 10,701-byte
  prefix vs 8ffa80f byte-identical; 21 .obu + 10 raws clean. Deviations:
  tx_size_cdf[3]/txfm_partition_cdf[15..20] placeholders NOT read by
  ctxgen/full_cost -> P3-7; one transient in a standalone l6 run
  (test_coding_loop_helpers svtPmeSadLoopKernel 4067==4066, passed in
  isolation and next two full runs) flagged as possible pre-existing
  order/uninit flake; HBD wording corrected (port's current 8-bit fold, not
  a reference pin; reference non-RTC HIGH_BIT_DEPTH=1; HBD/lossless P4-9/
  P4-10). P3-4 (full_loop_core) in flight; next: P3-4 -> P3-5
  product_full_mode_decision -> P3-6 TX search -> P3-7 config/stats (real
  tx CDF defaults) -> P3-8 CFL -> P3-9 partition search -> P3-10
  switch-over + deliberate re-baseline; then P4-1/P4-2/P4-8/P4-11 ->
  P4-3.. -> P4-6/7/9/10/12 -> P5 -> P6 evidence -> P7 FFmpeg.
  P3-4 2ef76a3 LANDED full_loop_core single-DCT path: av1_perform_inverse_
  transform_recon_luma / _recon, perform_dct_dct_tx, full_loop_core,
  svt_aom_full_loop_uv, get_start_end_tx_depth (txs-off fold),
  skip_chroma_rate_est, get_effective_ac_bias + leaf helpers as
  pipeline::mdc:: in md_core.cpp/h + rd_cost.h = 834 nb production; test
  1,008 lines/897 nb; oracle gen +951; kComponent* moved to
  l16_rdo/full_loop.h; FlCtx/MdCand/MdCandBf gain the full-loop window;
  mdStage1/2/3 call (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore),
  drivers leave fullLoopFn null so P2 decision path unchanged and 21 .obu +
  10 raws byte-identical; real leaves bound via bindRealFullLoopLeaves
  (estimateTransformN2 + quantizeInvQuantize through QuantInvQuantCarrier
  + invTransformReconWrapper; fixture leaves injectable via
  FlCtx::fullLoopLeaves). Bugs caught: FlCtx::blk_y_has_coeff uint8 ->
  uint16 (reference BlkStruct.y_has_coeff uint16; 0xA5A5 rows); missing
  init-time svt_aom_build_tx_org()/buildTxOrg() in oracle main() and replay
  (all TU origins (0,0); M2 survived until built). Oracle narrowed: golden_
  p3rd Section 11 = 30 rows over 64x64 4:2:0 q100 2x2-cell fixture
  (fl_recon_luma 5, fl_recon 5, fl_tx 6, fl_loop 14; FNV-1a 64 digests;
  0x5A sentinels; fixture leaf formulas in both oracle and replay, rest
  reference verbatim; TXS/TXT/CFL/chroma-detector/WM/ac_bias/SSIM/
  bypass_encdec assert-gated); real-leaf bridge tests cover a nonzero 32x32
  inter leaf, zero-residual skip-mode row (1190/18/0/skip_mode 1), and
  mdStage3-null == direct fullLoopCore. RED C2039 'bindRealFullLoopLeaves'
  not a member of pipeline::mdc / C3861 fullLoopCore not found; first run
  after port 3/8 cases, 28/401 asserts failed (coeffRateEstLvl=1: oracle
  1,439,241 == port 444,428; chroma residual stride bug in test: eob_u
  84==85, eob_v 113==73, full_dist 6,342,944==12,188,320) fixed in test;
  11/11 mutations; l6 406/558,139, l16 370/7,076,636, ctest 20/20 @
  376.34 s; expected_p3rd 24,183/279 -> 27,418 B/309 rows (first 279
  byte-identical, 30 appended) sha 9D067E33...ED32. P3-5 5d2778d LANDED
  product_full_mode_decision: new full_mode_decision.{h,cpp} + test; 213
  nb production + CMake 2; MdCand.drl_index + wm_params[2]; strict-< first-
  min over full_cost gated md_stage_3_total_count > 1; unipred bias
  cost*uni_psy_bias[qp]/100 when sharpness unipred_bias && is_noise_level;
  RDCOST(full_sb_lambda_md[0], total_rate, full_dist) unless pd_pass ==
  PD_PASS_1 && fixed_partition; cl::BlockModeInfo projection; INTER
  drl_index/compound-average assert/predmv[0..1]/wm copy/pd_pass1
  inter_mode_ctx + av1DrlCtx; INTRA palette no-copy + skip_mode_allowed=0;
  TX skip_mode |= !block_has_coeff, candidate y/u/v clear, skip, tx_type/
  tx_type_uv, eob/quant_dc; golden_p3rd Section 12 = 31 rows (full_md_drl
  12 + full_md 19); RED intermediate build C2039s; first complete build
  passed (2 cases / 1,325 assertions) with 24/24 mutations killed (-tc=
  *P3-5*); l6 406/558,139, l16 370/7,076,636, ctest 20/20 @ 388.93 s;
  expected_p3rd 27,418/309 -> 34,388 B/340 rows (first 309 byte-identical,
  31 appended) sha 880F37EA...C34F. Lead re-verified at 5d2778d: GATE
  920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0; golden_p2search
  60,034/665 diff 0; golden_p3rd 34,388/340 diff 0 (24,183-byte prefix vs
  1caa85a identical); 21 .obu + 10 raws clean. Deviations: P3-4 2x2 32x32
  grid fills 64x64 so aligned_width/height distortion cropping ported but
  unexercised; fixture leaves not real transform math (real-leaf bridge
  covers 1 nonzero 32x32 leaf + chroma and zero-residual row; 64x64
  depth-2 real-leaf recon oracle-only); TXS/TXT/CFL/chroma-detector/WM/
  SSIM/bypass_encdec gated to P3-6/P3-7/P3-8/P3-10; P3-5 SSIM two-pass
  selector gated, palette pmi/color_idx_map copy gated (P4), compound
  winner at pd_pass 1 gated, generate_md_stage_0_cand not re-oracled, 32x32
  rows only, wm alpha/beta/gamma/delta copied not oracled. Cumulative P3
  landed 1,508 nb of >= 9,619 nb A4; remainder >= 8,111 nb. P3-6 (TX
  search: perform_tx_partitioning, search_dct_dct_only, txs-enabled
  get_start_end_tx_depth, shortcuts; golden_p3rd Section 13 full_tx) in
  flight; next P3-6 -> P3-7 config/stats + real tx CDF defaults -> P3-8
  CFL -> P3-9 partition search -> P3-10 switch-over + deliberate
  re-baseline -> P4 -> P5 -> P6 -> P7.
  P3-6 27fa48a LANDED DCT-only TX search: 552 added non-test src lines
  (md_core.cpp +497/-42, md_core.h +55/-3) + CMake 2; tests +816;
  golden_gen +1,755 (svt_p3rd_gen.c 5,708 -> 6,752 lines / 341,079 ->
  399,046 B; main_p3rd.c +531/-5; p3rd_shims.h +93/-21; extract +19);
  getEndTxDepth (:4059-4071), searchDctDctOnly (:4475-4503),
  getStartEndTxDepth all arms (:6635-6674), initTxCandBf (:5039-5146),
  updateTxCandBf (:5148-5220), DCT-only txTypeSearchDctOnly (:4534-5037),
  performTxPartitioning (:5222-5371), fullLoopCore dispatch (:6817-6890),
  shared flFullCostCtx; uses rightSignedShift (definitions.h:547) - also
  fixes latent P3-4 negative-shift UB for TX_64X64 spatial=0. Golden_p3rd
  Section 13 = 68 rows: tx_dct_only 22, tx_start_end 19, full_tx 27;
  expected_p3rd 340 -> 408 rows / 34,388 -> 44,492 B sha
  C6722D8A...AFCC70. RED LNK2019 unresolved searchDctDctOnly + LNK1120;
  during port full_tx case 3 failed 9 asserts then 64x64 negative shift then
  initTxCandBf residual copy (int16 stride as bytes): 120 -> 41 -> 9 -> 0
  failed. GREEN P3-6 3/3 / 1,062 (tx_dct_only 23, tx_start_end 39, full_tx
  1,000); P3-4 8/8 / 417 (section 7 rewritten; was 401); full ctest 20/20 @
  376.92 s (first run 19/20: l16_rdo 369/370 stale byTag.size()==16, fixed
  16 -> 19; row-count cases updated in test_p3_4_full_loop + test_p3_1_
  full_cost); 10/10 mutations (-tc=*P3-6*,*P3-4*, baseline 11 cases/1,479
  asserts). Deviations: intra TXS + multi-type TXT are named P3-6b assert
  gates (rows inter-only, update_skip_ctx_dc_sign_ctx==0); ac_bias/ssim
  gated; updateTxCandBf quant_dc_y copies 16 bytes vs ref 64-byte over-copy;
  TX_64X64 TX-domain distortion uses ref stride/cap 32. FLAGGED pre-existing
  P3-1 defect NOT fixed (append-only prefix): ref svt_aom_init_xd
  (adaptive_mv_pred.c:1061-1062)/set_mi_row_col (entropy_coding.c:4704-4705)
  set xd->n8_w/n8_h = mi_size_wide/high = bwidth>>2/bheight>>2, but P3-1
  fixture (main_p3rd.c:381-382,464-465,617-618) and rd_cost.cpp:188 use
  >>3; n8_w/n8_h only drive set_txfm_ctxs AFTER bits computed -> TX costs
  identical; only TX_MODE_SELECT write-back fills 4 of 8 entries; P3-6
  full_tx rows 4,5 set g_xd.n8_w/n8_h = bsize>>3 to stay P3-1-consistent;
  fix forward at P3-10 re-baseline (>>2 + re-baseline fc_txsz/
  fc_txsz_wrap/full_tx 4,5). P3-7a 964107d LANDED real default
  tx_size_cdf / txfm_partition_cdf: 78 added / 68 net non-test src lines +
  CMake 3 (inter_symbols.h +16, inter_symbols.cpp +15, two new inc
  txfm_partition_cdfs_default.inc 7 + tx_size_cdfs_default.inc 7;
  inter_rate_bridge.cpp +19/-12, .h +14/-10; test_p3_7_tx_cdfs.cpp +166;
  extract_tx_cdfs.ps1 95; tx_cdfs_ref.inc 18; main_p3rd.c +66; expected_p3rd
  +4). InterFc gains txfm_partition_cdf[21][CDF_SIZE(2)] + tx_size_cdf[4][3]
  [CDF_SIZE(3)]; extracts copy cabac_context_model.c:587-592 and 666-671
  verbatim (AOM_CDF-only rows + ASCII validated); bridge replaces P3-1
  uniform loops with copyFamily + 2 static_asserts; initFrameRateTables
  derives real txSizeFacBits/txfmPartitionFacBits (md_rate_estimation.c:
  228-236). Golden_p3rd Section 14 = 4 tx_cdf rows (ref txfm partition bytes
  21, ref tx_size bytes 12, derived tx_size_fac_bits 36, derived
  txfm_partition_fac_bits 42); expected_p3rd 408 -> 412 rows / 44,492 ->
  44,628 B sha 2B97AB04...3F53ECB. RED first complete replay 2 cases / 0
  passed / 2 failed, 28 asserts / 15 passed / 13 failed (restored l7/bridge
  kept pre-split mtimes, MSBuild skipped -> touch + rebuild); then SIGSEGV
  stack overflow (InterRateTables on stack -> heap). GREEN P3-7 2/2 / 114;
  l6 P3* 25/25 / 4,305; l7 103/103 / 97,676; l16 370/370 / 7,076,640; full
  ctest 20/20 @ 376.93 s; 6/6 mutations. Deviations: bridge families
  outside l7 split stay uniform (y_mode/cfl_*/restore/intrabc); oracle and
  l7 tables come from the same extract script but are two independently
  committed copies (tx_cdfs_ref.inc vs src/l7_entropy/*.inc); no driver
  switch-over (P3-10), artifacts unchanged. Lead re-verified at 964107d:
  GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0; golden_p2search
  60,034/665 diff 0; golden_p3rd 44,628/412 diff 0 (34,388/44,492/44,628
  prefix chain identical); 21 .obu + 10 raws clean. Cumulative P3 added
  non-test src lines 2,138 (278+50+108+25+834+213+552+78). P3-7b
  config/stats + P3-8 CFL + P3-9 partition search in flight; next P3-7b ->
  P3-8 -> P3-9 -> P3-10 switch-over + deliberate re-baseline (incl. n8_w/
  n8_h >>2 fix + re-baseline of fc_txsz/fc_txsz_wrap/full_tx 4,5) -> P4 ->
  P5 -> P6 -> P7.
  P3-7b fae3c5d LANDED default mode-decision-config composition +
  coeff-level derivation: src/l16_rdo/mode_config.{h,cpp} +758 nb (cpp +600,
  h +158): MdCfgPcs/MdCfgOut/deriveMdCfgDefault (118x42 inputs -> 61
  outputs: rdoq/cdf/hp-mv/hierarchical-mv/obmc/switchable/txt/lambda/nsq/
  depth-removal/IQ/pme-subpel/dlf/r0-modulation/mfmv),
  deriveIntraCoeffLevel/deriveInterCoeffLevel (36 rows); all static build
  configs + guards; golden_p3rd Section 15 mode_cfg 118 rows / 42 inputs +
  61 outputs + coeff_lvl 36; extract_p3rd.ps1 + enc_mode_config.c/
  md_config_process.c + 22 Emit-Block lines; p3rd_shims.h +214; main_p3rd.c
  +856; svt_p3rd_gen.c 453,993 B / 7,497 lines; 12 files +3,887/-9. RED
  C2039 'deriveIntraCoeffLevel' / 'MdCfgPcs', C3861
  'deriveInterCoeffLevel', C2737 'got', LNK2019 x3 + LNK1120: 3; first full
  build only the 4 hand-written pin asserts failed; 118x61 + 36 rows green.
  GREEN P3-7b 4/4 / 7,656; l16 374/374 / 7,084,298; l6 411/411 / 559,337;
  ctest 20/20 @ 375.93 s; 16/16 mutations (rdoq M10->M9, cdf base->1,
  hp-mv </<=, wm hier<=3 base, switchable obmc arm, txt M10->M9, lambda
  qp>=16, nsq_search qp, depth-removal M1->M0, IQ lambda +128->+127, inter
  coeff HIGH >/>=, pme_subpel, dlf shift -3->-2, r0-mod </<=, mfmv L0/L1
  arms); one equivalent switchable-obmc first variant replaced/documented;
  fixture adjustments r0=0.40 at tl2, enable_dlf_flag=2 at ENC_M12.
  expected_p3rd 44,628/412 -> 72,782 B/566 rows (prefix byte-identical) sha
  992BEB09...882223. Decision: svt_aom_update_stats/update_part_stats NOT
  landed -> P3-7c (runs only in update_b/update_se tail + encode_sb, CDF
  writes consumed at next SB/frame boundary; P3-10 consumes config
  composition + sigDerivEncDec* + av1LambdaAssignMd, not update_stats;
  P3-7c needed for multi-SB/multi-frame CDF parity P4-3/P4-6); rtc/allintra
  dispatchers P4; hbd_md pinned 0. P3-8a 7fc81f1 LANDED CFL kernels +
  cost/alpha: new src/l6_pipeline/md_cfl.{h,cpp} +385 nb (h 75, cpp 310) +
  md_core.h +10; cflIdxToAlpha (intra_prediction.h:134-142), cflPredictLbd
  (cfl_c.c:26-41), cflLumaSubsampling420Lbd (intra_prediction.c:421-443),
  subtractAverage (:451-477), computeCflAcComponents (product_coding_loop.c:
  3633-3676), av1CostCalcCfl (:3327-3488), mdCflRdPickAlpha (:3500-3631);
  svt_aom_get_intra_uv_fast_rate already landed (l16 getIntraUvFastRate,
  rate_est.cpp:1819), cfl_uvrate replays it; MdCand cfl_alpha_idx/
  cfl_alpha_signs; FlCtx predBufQ3/scratchPrediction/cflItrTh/
  allowScreenContentTools/allowIntrabcFrame. Scope finding: CFL arm gated
  !is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled && max(bh,bw) <=
  32 (product_coding_loop.c:6880-6896); every P3-10 candidate is inter or II
  -> CFL NOT on the P3-10 64x64 inter-grid critical path; reachable at
  intra-MDS3 (P4 keyframe path) or if candidates admit intra; driver wiring
  P3-8b deferred. Golden_p3rd Section 16 = 455 rows (cfl_alpha 256,
  cfl_predict 126, cfl_ac 7, cfl_ac_comp 7, cfl_cost 33, cfl_pick 6,
  cfl_uvrate 20); expected_p3rd 72,782/566 -> 91,495 B/1,021 rows (+455,
  29 tags; first 72,782 B byte-identical) sha 4656DB8B...2449C9. RED new
  replay C1083 md_cfl.cpp / md_cfl.h; first complete build cfl_alpha/
  cfl_predict/cfl_ac/cfl_uvrate green; cfl_ac_comp oracle bug (read fl.geom
  before fl_prep_luma_tx rebuilt it -> case 4 64x64 row hashed 32x32 UV
  dims: got CflTemp -2103029996871094193 vs 4600079969360507637; q3
  -5417558148756555035 vs 4895362276147709641; moved bw/bh/cw/ch reads
  after setup); cfl_cost/cfl_pick port defect (CB/Cr zero loops c<3 on
  [2][2] -> stack-cookie 0xC0000409 at av1CostCalcCfl return; fixed c<2).
  GREEN P3-8 8/8 / 1,982; l6 419/419 / 561,326; l16 374/374 / 7,084,312;
  P3-2b filter 6/6 / 889; ctest 20/20 @ 375.71 s; 16 mutations killed
  (M1 pos+1, M2 alpha V nibble, M3 signed-round, M4 clip 255->254, M5
  subsample, M6b round_offset, M7 subtract avg, M8 ac round_offset, M9 CB
  check_dc, M10 Cr alpha U plane, M11 cfl_allowed, M13 alpha idx swap, M14
  joint_sign, M15b CB pred dist, M16 progress flag, M17 progress +=1);
  survivors: M12/M12b itr_th guard (> vs >=) not discriminated (in all 6
  pick rows c=0 improves; itr_th pinned by M16/M17), M15 equivalent (CB
  call with COMPONENT_CHROMA; av1_cost_calc_cfl discards Cr half).
  Deviations: four CFL/uv rate families are deterministic fixture fillers
  (fill_cfl_rate_families), not default-CDF-derived; cfl_uvrate palette
  mapping palette_info != NULL && palette_size > 0 -> paletteSize[0/1];
  hbd twins gated; cfl_prediction/check_best_indepedant_cfl gated;
  search_best_independent_uv_mode not started. Pre-existing l6 flake fixed
  in 7fc81f1: test_coding_loop_driver encodeB recon16 8,192 B / recon8 4,096
  B while writing 4:2:0 u/v at offsets 8,192/12,288, 4,096/5,120 -> heap
  OOB (SIGSEGV ~1/6 runs; hit at P3-7b HEAD and once in ctest); fixed
  recon16 12,288 B (y 8,192 + u 2,048 + v 2,048), recon8 6,144 B (4,096 +
  1,024 + 1,024), recon16_v offset 10,240; 25/25 stress runs pass. Lead
  re-verified at 7fc81f1: GATE 920,805/442 diff 0; golden_rdo 665,380/6,586
  diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd 91,495/1,021 diff
  0 (44,628 and 72,782 prefixes identical; chain from 24,183); 21 .obu + 10
  raws clean. Cumulative P3 added non-test src lines 3,291 (baseline 2,138
  + P3-7b 758 + P3-8a 395); remainder >= 6,328 nb. P3-9 partition search
  in flight (P3-9a foundations + P3-9b split/pick); next P3-9 -> P3-10
  switch-over + deliberate re-baseline -> P4 -> P5 -> P6 -> P7.
  P3-9a 66765be LANDED partition search foundations: 14 files +2,238/-10;
  new src/l6_pipeline/md_partition.h (149 lines), md_partition.cpp (204),
  tests/test_p3_9_partition.cpp (388 non-blank); +353 nb (h 149, cpp 204;
  307 non-blank); no md_core change; CMakeLists +3/-2. pipeline::mdp::
  updatePartNeighs = update_part_neighs (product_coding_loop.c:10638-10650)
  over ctx leaf_partition_na ring via cl::naLeftPtrPu/naTopPtrPu
  (neighbor_arrays.h:194-200, 4-px PU granularity; INVALID_NEIGHBOR_DATA
  0xFF -> 0); pipeline::mdp::testDepth = test_depth (:10788-10933)
  verbatim over PartCtx/PartTree/PartScan/PartBlk (shape-set loop, validity/
  boundary gates, shape_block_cnt decrement incl. H4/V4 3*quarter_step,
  ns_blk_offset_md/ns_blk_offset_128_md, partitionRateCost, partitionMiOffset
  per-nsi origin, RDCOST(lambda, part_rate, 0) + sum(cost), parent-rdc early
  exit with tested_blk set before break, mid-shape break, strict-< update,
  copy_neigh_arrays save/restore via copied_neigh_arrays,
  md_update_all_neighbour_arrays on nsi+1<shape_block_cnt, params_status==1
  reset arm select, 8-bit vs 10-bit-at-MDS3 lambda fold, redundant_blk/
  update_redundant gate); PartCallbacks walls (resetParams, initBlock,
  skipProcessingNsq, fasterMdSettingsNsq, updateRedundant, encodeBlock,
  updateAllNeighbourArrays, copyNeighbourArrays). Golden_p3rd Section 17 =
  3 tags / 91 rows appended: part_ctx 10, part_rate 47, part_depth 34;
  expected_p3rd 91,495/1,021 -> 100,566 B/1,112 rows (91,495-byte prefix
  byte-identical) sha 001F1E0D...41B42A; extract_p3rd.ps1 +22 (12 verbatim
  extracts from common_utils.c/.h, rd_cost.c, full_loop.c,
  product_coding_loop.c); svt_p3rd_gen.c 480,948 -> 499,790 B (+397 LF);
  p3rd_shims.h 64,076 -> 72,809 B (+176/-1); main_p3rd.c 194,117 -> 220,402
  B (+576); row-count tests 29 -> 32 tags. RED: test added before
  md_partition.cpp; LNK2019 unresolved pipeline::mdp::updatePartNeighs /
  pipeline::mdp::testDepth + LNK1120: 2; first complete build had 2
  hand-written part_rate pins wrong (used 128x128 table for 64x64 bottom;
  ctx 12 vs 15; measured 746 = 300+15*29+11, 665 = 200+15*31), pins fixed
  -> 4/4 green. GREEN P3-9a 4/4 / 958; l6 423/423 / 562,290 (was
  419/561,326); l16 P3 filter 11/11 / 16,032; full ctest 20/20 @ 375.19 s
  (pipeline 70.31 s, l16_rdo 1.10 s). Mutations 26/26 killed (-tc=*P3-9a*):
  M1 above INVALID fallback; M2 left ctx uses above byte; M3 left/top ring
  arrays swapped; M4 params_status gate inverted; M5 allintra/rtc arm swap;
  M6 copy_neigh_arrays tot_shapes>2 -> >3; M7 hbs >>1 -> >>2; M8 right-
  boundary exemption; M9 shape_block_cnt decrement; M10 H4 quarter_step
  3->2; M11 10-bit pd_pass==1 -> 0; M12 lambda select; M13 block-cost
  accumulation; M14 early-exit gate; M15 early-exit >= -> > AND strict-<
  update -> <= (row 30 partition); M16 tested_blk set after early-exit;
  M17 redundant_blk gate; M18 nsi gate < -> <=; M19 copied_neigh_arrays
  save gate; M20 128 offset table; M21 I_SLICE faster gate; M22 NSQ shape
  gate; M23 restore-copy nsi 0 -> 1; M24 partition ctx left/above swapped
  (md_core.cpp); M25 boundary arm swapped (md_core.cpp); M26 128 vert arm
  (md_core.cpp). Equivalent-mutant note: flipping only early-exit >= -> >
  or only update < -> <= survives; tie pinned jointly (combined M15 killed
  by row 30); M3 first x/y-swap variant was C4100 warning-as-error build
  failure replaced. Deviations: (1) partition rate tables and child costs
  are deterministic fixtures (real default-CDF-derived partition rate
  family pinned by l16 rate_est tests, wired P3-10); (2) NSQ skip family,
  update_redundant, neighbour-array updates and sig_deriv trio are
  record-only callbacks in Section 17 (skip family pinned by A4D S2, config
  by P3-7b); wiring P3-9b; (3) blk_geom_mds 64-entry table folded to the
  row's single BlockGeom; init_block_data stubbed to its partition-
  observable subset (blk_org_x/y, shape, blk_ptr->mds_idx); (4)
  svt_aom_do_md_recon extracted verbatim and re-derived in replay via
  l16_rdo::doMdRecon; hbd_md is the pinned 0 SVT_EFFECTIVE_HBD_MD fold
  (P4-10); (5) PartCtx::slice_type uses reference SliceType ordinal (B=0,
  I=1); older l6 carriers use other folds; (6) 8x8 boundary rows not
  exercised (reference asserts bsize != BLOCK_8X8 there); (7) tie
  semantics. Lead re-verified at 66765be: GATE 920,805/442 diff 0;
  golden_rdo 665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0;
  golden_p3rd 100,566/1,112 diff 0 (91,495 prefix vs 7fc81f1 identical);
  21 .obu + 10 raws clean. Cumulative P3 added non-test src lines 3,644
  (3,291 + 353); remainder >= 5,975 nb. P3-9b NOT started: full-MD
  test_split_partition (79 nb) + svt_aom_pick_partition (42) +
  from_part_to_shape + md_update_all_neighbour_arrays_multiple (~19) +
  eval_sub_depth_skip_cond1 + real NSQ/neighbour callbacks; PD0/LPD1 arms
  (78 + 46 + 91+16 + 44) deferred to P4; plan (a) extract, (b) PartTree
  split[4] + block_data/tested_blk windows + PartScan split[4] +
  parent_cost_bias/split_cost_th/early_exit_th/use_accurate_part_ctx/
  split_flag + copied_neigh_arrays&&split_flag restore, (c) bind real NSQ
  skip family + md_update_all_neighbour_arrays(_multiple), (d) Section 17
  part_tree rows + replay + ~10-14 mutations, est ~350-450 nb. P3-10
  switch-over in flight (PinStage0 arm -> MDS1..MDS3 fullLoopCore + TX
  search + productFullModeDecision + bindRealFullLoopLeaves; n8_w/n8_h
  >>2 fix + re-baseline; expected_rdo Sections 14-15 + cmp 16/17 +
  pi_seg; new dtrace9; artifacts + decode gates); P3-10 -> P3-9b -> P4 ->
  P5 -> P6 -> P7.
  P3-10 8a5fcc3 LANDED (2026-12-18): full-RD inter switch-over + n8 >>2 fix
  + deliberate re-baseline; 25 files, +1,516/-110. src/l6_pipeline/
  inter_decision.{h,cpp}: runStage0 keeps P2 MDS0 fast pass ("trace") then
  runs MDS1 per class -> MDS2 -> MDS3 -> productFullModeDecision over the
  same buffers; configureFullRd = P3-7b ENC_MR base inter cell (TXS on /
  TX_MODE_SELECT / setTxShortcutCtrls(0); SSSE_MDS1; av1LambdaAssignMd
  bit-depth 8 -> full lambda 33,847 at q100; real l3/l16 leaves via
  bindRealFullLoopLeaves; q100 quant rows via l15_rc + invert_quant);
  resetTxfmContext (0xFF) + updateTxfmContextLeaf per leaf; skip decision
  on; TXT + update-stats stay at P3 folds (mds_do_txt=0/txtEnabled=0,
  updateSkipCtxDcSignCtx=0); pd_pass 0 for multi-ref compound cells, 1
  otherwise. InterDecisionInput gained srcU/srcStrideU/srcV/srcStrideV
  (chroma full loop); Cand/Trace gained full cost/dist/rate + tx/skip/EOB/
  quant/recon-digest surface; buildTrace/fillClBlk carry full-RD chosen/
  block; trace-only APIs remain fast-only. inter_rate_bridge.cpp: real
  coefficient token CDFs copied from ec (eobFlag16..1024, txbSkip,
  coeffBaseEob/Base, eobExtra, dcSign, coeffBr) and
  in.estimateCoefficients=true. runFullRdStages builds tx-org on first use:
  buildTxOrg() - FOUND BY BRING-UP: l19 F2 returned 0 while l6 chose
  leaf1=1; hashes showed identical inputs/pred/residual but l6 [COST] txd=1
  vs l19 txd=1 with different y-dist; l6 test exe had buildTxOrg() called
  by a test-TU static initializer, l19 never did -> txOrg all-zero; fix
  makes l19 F2 decisions match dtrace9 cases 25..28 exactly. n8 fix:
  src/l16_rdo/rd_cost.cpp >>2 + main_p3rd.c 4 fixture sites >>2; Section 17
  banner part_depth x20 -> x34 (verified 34 rows). l19
  forced_inter_driver.cpp: srcU/srcV added at all sites; F2 aim table
  updated (TL 3, TR 1, BL/BR 1 with NEWMV (16,-28), pred (26,-4)/(16,-28),
  drl 0/1). Tests: l6 P2-10/11/13/14a/14b/15_ifs/15_ii + new
  tests/p3_10_dtrace9.h (184 non-blank lines; DT9_CHECK + P3_DTRACE9_DUMP=1
  re-dump); l19 test_forced_inter_driver, p2_12_compound_artifact,
  p2_14a/14b, p2_15b updated to full costs/chosen. RED (quoted):
  forced_inter_driver:322 96060958 != 88464611; p2_12:318 440606 != 274676,
  :400 545849 != 379919; p2_14a:180 399226140 != 393728703, :189
  655998313/492854633/353333054 vs fast; p2_14b:154
  224202690/362496398/234494541/191234175 vs fast; p2_13:337 off BL/BR mode
  13 == 16; p2_15_ii:239 254159525 == 254095732, :308 -262118 == 0; l19 F2
  REQUIRE(tuSize>0) 0>0; n8 mutation M1 after fix: l16 -tc=*P3-1* 8 cases /
  3 failed / 221 asserts (e.g. test_p3_1_full_cost.cpp:117 above 0 == 4).
  GREEN: l6 423/423, 564,447 assertions (+2,157); l19 28/28, 84,029 (+2);
  l16 P3-1 8/8 / 8,432; ctest 20/20 @ 376.43 s (also 375.70 s pre-cleanup).
  GATE 920,805 B / 442 diff 0; golden_p2search 60,034/665 diff 0;
  golden_p3rd and golden_rdo regenerate byte-identical. GOLDENS:
  expected_p3rd 100,566 -> 100,578 B, 1,112 rows, 21 changed (fc_txsz
  0,13,14; fc_txsz_wrap 1,2,4,5,6,7,8,9; fc_full 7..13,20; full_tx 4,5), 0
  appended, sha 93F41E0E...B1530CA8. expected_rdo 665,380 -> 672,981 B,
  6,586 -> 6,615 lines; first 6,585 rows byte-identical (Sections 1-13,16
  incl. pi_seg and all pure-SVT rows); 1 existing row changed = dtrace8
  row3; +29 dtrace9 rows appended (Section 19), measured pins replayed by
  l6 tests; sha 53897685...03FDF0F. dtrace8 row3 (artifact F2 BR): full-RD
  BL winner NEWMV (16,-28) feeds BR AMVP, so NEARESTMV=(36,-6)=-393180,
  NEWMV=(16,-28) pred -1834992 drl1; meSad 146532->146314, refMvCount
  2->3, weights {692,688,0,0}->{688,688,4,0}; fast costs
  254376308/324473532 -> 254095732/324089713; fast argmin 0, full-RD winner
  1. dtrace9 layout: dtrace9 case tag leaf nc lambda chosen fastChosen
  fullCost totalRate fullDist skip txDepth txTypeY txTypeUv hasCoeff cntNz
  reconY reconU reconV eobY[16] eobU[4] eobV[4] qdcY[16] qdcU[4] qdcV[4]
  candFullCost[nc] candFastCost[nc] (72 tokens for nc=2; 16-hex 62-bit
  FNV-1a digests). Cases 0 A; 1-4 B; 5-8 D; 9-12 D2; 13-16 E; 17-20 E2;
  21-24 F1; 25-28 F2. ARTIFACTS/DECODE: ONLY F2 changed:
  structural_inter_search64_interintra.obu 333 -> 323 B sha
  5d47245b...f36d013ee (old 18a08d8e...F520896); inter_search64_interintra_
  recon.raw 12,288 B sha 4b27786b...550120f3d (old e2daa337...DBE2AA). F2
  BL/BR now NEWMV (16,-28) drl 0/1; all other searched artifacts chose the
  same candidate as the fast argmin (their costs/recon unchanged, only l19
  cost assertions moved); 9 keyframes + forced structural_inter_64* + 10
  other searched artifacts unchanged. 21/21 tools/verify_decode4.ps1 gates
  exit 0 content 1:1 under ffmpeg 8.0.1-full_build; F2 libaom-av1
  cross-decode 12,288 B decoded, 0/12,288 differing. MUTATIONS (all
  reverted): M1 rd_cost >>3: l16 3/8 failed/221; M2 full lambda 28883: l6
  P2-10 8 asserts (chosenCost 96060958 == 95527891); M3 fast chooser in
  buildTrace: 88464611 == 96060958; M4 TXS off: l6 P2-11 14 asserts
  (40300699 == 28968883); M5 tx-org init removed: l19 F2 REQUIRE 0>0; M6
  SSSE off: l6 P2-10 7 asserts (10047390 == 96060958, dist 50099 == 722080,
  recon hashes differ); M7 txfm invalid fill 0xFF->0x00: l6 P2-11 (12982181
  == 12956003, rate 47715 == 47311); call-removal-only M7 survived on 2x2
  grid (TL 32x32 ctx maps to same getTxSizeBits branch as invalid >=32;
  invalid-fill mutation discriminating, recorded). DEVIATIONS/HANDOFF:
  emitter still writes fixed skip=0/DCT_DCT/TX_64X64-32x32 syntax; full-RD
  skip/TX/EOB/coeff state is carried on ClBlk/trace but not emitted -> P4-3;
  F2 stays decodable because BL/BR are SIMPLE NEWMV on the same emission
  path; TXT/stats/lossless at P3 folds; IFS MDS0-only as before; C/C2 not
  in dtrace9 (pinned by l19 full-cost asserts + cmp 16/17 fast rows); txfm
  reset 0xFF vs decoder 64 equivalent in this fixture world; dtrace9 is
  measured port pins (compiled-SVT oracle remains dtrace..dtrace8 +
  cmp/pi_seg). nb: non-test src +854 (inter_decision.cpp 728, .h 52,
  forced_inter_driver 49, inter_rate_bridge 19, rd_cost 6) -> cumulative P3
  3,644 + 854 = 4,498; tests/header 314; generator tools 131 (incl. 51
  golden data lines). Lead re-verified at 8a5fcc3: GATE 920,805/442 diff
  0; golden_rdo 672,981/6,615 diff 0 (1 changed row + 29 appended vs
  66765be); golden_p2search 60,034/665 diff 0; golden_p3rd 100,578/1,112
  diff 0 (21 changed rows, 0 appended); 21 .obu + 10 raws clean; F2 323 B
  sha 5d47245b..., raw 12,288 B sha 4b27786b...; all 12 decode gates exit
  0 content 1:1. P3-9b in flight (full-MD test_split_partition +
  svt_aom_pick_partition + tree recursion + real NSQ/neighbour callbacks;
  PD0/LPD1 -> P4; P3-9a rows additive); next P3-9b -> P3 close -> P4-1/
  P4-2/P4-8/P4-11 -> P4-3 -> P4-4.. -> P5 -> P6 -> P7.
  P3-9b 016b5d7 LANDED recursive partition tree (pick_partition /
  test_split_partition) + Section 18 part_tree oracle; 15 files, +2,497/-36.
  Files: src/l6_pipeline/md_partition.{h,cpp}; new
  tests/test_p3_9b_partition_tree.cpp; test_p3_9_partition.cpp skip-callback
  signature; CMakeLists; row-count updates (32 -> 33 tags + part_tree) in
  test_p3_1_full_cost.cpp, test_p3_7b_mode_cfg.cpp, test_p3_2b_txb.cpp,
  test_p3_4_full_loop.cpp; tools/golden_gen/{extract_p3rd.ps1 +18 lines,
  p3rd_shims.h 72,809 -> 76,929 B (+87/-6), main_p3rd.c 220,856 -> 254,381
  B (+662), svt_p3rd_gen.c 499,790 -> 529,490 B (+578 lines), expected_p3rd
  +42 rows}; docs/p3_full_rd_design_2026-12-17.md + note. NB: non-test src
  +304 non-blank (md_partition.h 58, cpp 246; 12 deleted); test 515;
  generator tools 1,262 non-blank (extract 17, shims 84, main_p3rd 655,
  svt_p3rd_gen 506 incl. 42 golden data lines); row-count tests +14,
  test_p3_9 +3, CMake +3. Cumulative P3 non-test src added 4,498 + 304 =
  4,802 non-blank. WHAT LANDED: testSplitPartition (test_split_partition
  product_coding_loop.c:10699-10786) and pickPartition
  (svt_aom_pick_partition :10944-10991) verbatim over the P3-9a carriers;
  mdUpdateAllNeighbourArraysMultiple (:676-689); bridges
  getSkipProcessingNsqBlock / evalSubDepthSkipCond1 from PartCtx/PartTree
  to the already-ported mdc NSQ skip family (md_core.cpp:1224 evalSubDepthSkipCond1,
  md_core.cpp:1754 getSkipProcessingNsqBlock, md_partition.cpp:315/:325 bridges); PartTree split[4]/index/parent, PartScan split[4]/index,
  PartBlk mode/total_rate/full_dist, PartCtx controls
  (use_accurate_part_ctx, parent_cost_bias, depth_split_cost_th/
  early_exit_th, skip_sub_depth, nsq, nsq_psq_txs, leaf_partition_na,
  full_lambda_md, rec_dist_per_quadrant, min_nz_h/v);
  PartCallbacks::skipProcessingNsq gains const PartScan* mds; testDepth
  syncs ctx->geom from pc_tree->bsize when the node bsize differs (Section
  17 rows untouched). ORACLE: extract_p3rd.ps1 +18 lines adds 9 verbatim
  extracts (from_part_to_shape; update_skip_nsq_based_on_split_rate,
  _sq_recon_dist, update_skip_nsq_shapes, _sq_txs;
  eval_sub_depth_skip_cond1; md_update_all_neighbour_arrays_multiple;
  test_split_partition; svt_aom_pick_partition). Section 18 part_tree x42
  over a deterministic flat 3-level tree (21 nodes, mds_idx = node*32; cost
  = enc_base + enc_step*((blk_idx*3+shape*5+mi_row*7+mi_col*11+seed*13)%11)
  + depth_bias*depth, clamped; deterministic total_rate/full_dist/mode/
  block_has_coeff/cnt_nz_coeff). Rows cover parent/split wins, depth-2
  split, last_quad_valid boundaries (1/2/2 quadrants), parent_cost_bias
  900/1100, use_accurate_part_ctx 0/1, early exit i=0/i=1,
  eval_sub_depth_skip_cond1 true/high-dev/max_size, all NSQ arms
  (nsq_split_cost_th, H_vs_V 100/102, non_HV, lower_depth with split_flag=1,
  component_multiple, max_part0 flat/asymmetric, sq_weight 50/300,
  hv_weight 90, sq_txs h_to_v 10/50 + min_nz 10/10), copied_neigh save/
  restore, 10-bit vs 8-bit lambda, root tot_shapes=0, invalid child, root
  split_flag=0 index<3, redundant gate, H4 conservative offset,
  bottom-boundary H-only tested_blk gate, out-of-bounds root guard, root
  origin (8,8) partition context. RED: test_p3_9b_partition_tree.cpp added
  before Section 18 rows existed; build succeeded, tests failed:
  test_p3_9b_partition_tree.cpp(303): FATAL ERROR: REQUIRE( rows.size() ==
  39 ) is NOT correct! values: REQUIRE( 0 == 39 );
  test_p3_9b_partition_tree.cpp(434): FATAL ERROR: REQUIRE( rows.size() ==
  39 ) is NOT correct! values: REQUIRE( 0 == 39 ); row count later extended
  to 42 (rows 39-41 for tested_blk gate, out-of-bounds guard, neighbour
  context); two hand-written discriminator pins corrected (row 19
  lower_depth gated on split_flag; row 22 H0+H1 both run). GREEN P3-9b 2/2
  / 2,797; l6 425/425 / 567,246 (was 423/564,447; +2 cases/+2,799); l16
  374/374 / 7,084,320 (+2); full ctest 20/20 @ 376.53 s (pipeline 70.86 s,
  l16_rdo 1.18 s). GUARDS: expected_p3rd 100,578 -> 118,071 B, 1,112 ->
  1,154 rows, first 1,112 rows byte-identical, sha
  E8D2572B...BC510DA; GATE 920,805/442 diff 0; expected_rdo 672,981/6,615
  diff 0; expected_p2search 60,034/665 diff 0; 21 .obu + 10 raws
  byte-identical (F2 323 B sha 5D47245B...). MUTATIONS 20/20 killed + 3
  equivalent survivors (M1 accurate bias *=2->*=1 (4 failed); M2 *=2->*=4
  (13); M3 parent retention <= -> >= (56); M4 early-exit <= -> >= (280);
  M5 th select i==0->i!=0 (24); M8b array_update_part != SPLIT gate
  inverted (24); M9 mds->index <3 -> <=3 (22); M10 !valid_part inverted
  (18); M11 eval_sub_depth split_flag clear dropped (20); M12
  pick_partition restore copy dropped (4); M13 copied_neigh_arrays reset
  dropped (50); M14 split_cost accumulation dropped (64); M15 early-exit
  rdc.valid gate dropped (75); M16 out-of-bounds guard dropped (6); M17
  tested_blk gate dropped (4); M18 multiple shape fromPartToShape->PART_N
  (22); M19 skip_sub max_size <= -> >= (20); M20 updatePartNeighs call
  dropped (2); M21 skip callback dropped (139; constant-false is C4127
  build failure, used (ctx->mi_rows < 0)); M22 updateAll callback dropped
  (84). Equivalent survivors: M6 last_quad_valid false->true and M7
  array_update_part=split[3] always (when last_quad_valid false, quadrant 3
  is out of bounds/untested so the tested_blk gate makes the multiple a
  no-op; reference same); M8 dropping partition != SPLIT gate
  (from_part_to_shape[SPLIT]=PART_S=9 -> numNsPerShape[9] reads one byte
  past the table (0 here), loop empty; UB guard, inverted M8b killed).
  DEVIATIONS/RISKS: deterministic fixture rate tables/child costs;
  faster_md_settings_nsq / update_redundant / single-block
  md_update_all_neighbour_arrays / svt_aom_copy_neighbour_arrays stay
  record-only walls in Section 18 (update_redundant stub returns
  redundant_ret for every shape incl. SQ; real one ported and pinned by A4D
  S2); get_skip_processing_nsq_block is the shim wrapper that records the
  call and runs the four extracted arms; testSplitPartition/bridge read
  ctx->do_md_recon (replay computes via l16_rdo::doMdRecon); 64-entry
  blk_geom_mds folded to current node square geometry; PartCtx::geom synced
  only when bsize differs; last_quad_valid guard redundant under tested_blk
  gate; PD0/LPD1 arms deferred to P4; 128x128 nodes pinned by Section 17,
  not part_tree. Lead re-verified at 016b5d7: GATE 920,805/442 diff 0;
  golden_rdo 672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0;
  golden_p3rd 118,071/1,154 diff 0 (100,578 prefix vs 8a5fcc3 identical);
  21 .obu + 10 raws clean. Cumulative P3 non-test src added 4,802 non-blank;
  remainder >= 4,817 nb. P3-9b/P4 HANDOFF: P3 partition-search arm closed.
  P4-1/P4-2 need no P3-9b change (headers/artifacts unchanged; l8 header
  walks + main_rdo remain the source). P4-3 consumes the P3-10 full-RD
  block surface (InterDecisionTrace/ClBlk: tx_depth, skip, skip_mode,
  uv_mode, txTypeY/Uv, eobY/Uv, quantDcY/Uv, blockHasCoeff, cntNzCoeff,
  inter_mode_ctx, drl_ctx) plus the P3-9b PartTree/PartScan/PartBlk tree;
  current tree is single-SB 3-level, so P4-3 must build the flat tree per SB
  and call pickPartition per SB, and extend PartBlk or read ClBlk for the
  full-RD coeff/EOB/recon payload (PartBlk carries mode/cost/total_rate/
  full_dist/block_has_coeff/cnt_nz_coeff only). P4-8 needs the l6/l19 driver
  chain behind a C ABI; the caller-owned flat tree suits it, but the
  PartCallbacks walls (encodeBlock, initBlock, updateAllNeighbourArrays,
  copyNeighbourArrays) must be bound to real l6/l19 implementations rather
  than replay fixtures. PD0/LPD1 partition arms remain a P4 named arm. P4
  STARTED: P4-1 header parameterization + P4-8 C ABI/CLI in flight; next
  P4-1 -> P4-8 -> P4-11/P4-2 -> P4-3 emitters -> P4-4... -> P5 -> P6 -> P7.
  P4-1 56afbc2 LANDED 2026-12-18 header parameterization: StreamConfig/
  FrameConfig -> HdrSeqHeader/HdrPcs generic writer; src/l7_entropy/
  header_symbols.{h,cpp} (+26/-2), src/l8_bitstream/stream_writer.{h 132,
  cpp 332} + tests/test_p4_1_header_config.cpp; tools/golden_gen/
  {composition.c svtd_p4 +243, main_p4hdr.c 22, expected_p4hdr.txt 12 rows
  / 1,155 B}; non-test src +490 nb; test/tools +1,333 nb. Zero-invention
  oracle: independent bit reader parses all 21 artifacts -> StreamConfig/
  FrameConfig -> re-encode -> 21/21 SPS OBUs and 21/21 full streams
  byte-identical (1 case / 141 assertions); golden_p4hdr 12 cells (128x64,
  192x128, 176x144, render 96x48, superres 9/12/16/8-on, mono 128x64, q0
  color, 2-frame, mono 176x144). monochrome added to writeColorConfig;
  v1..v6 assemblers untouched. RED: C2039 'monochrome' is not a member of
  'entropy::HdrSeqHeader'; C1083 Cannot open include file: 'stream_writer.h';
  new-cell replay REQUIRE(in.good()) false; mutation base_q_idx ^ 1 -> frame
  0 header byte 2 mismatch + stream mismatch (2/2 cases failed). GREEN 6
  cases / 477 assertions; l8 49/49 / 7,723 (was 43/7,246); l7 105/105 /
  97,701 (was 103/97,676); ctest 20/20 @ 377.67 s; GATE 920,805/442 diff 0;
  expected_p4hdr 12 rows diff 0; 21 .obu + 10 raws sha identical; rdo/
  p2search/p3rd untouched. Deviations: 8-bit MAIN, single tile, shown
  KEY/INTER only; level carried 2.0 (derivation P4-2); mono subsampling
  0/0 carrier convention. P4-8 58afb59 LANDED C ABI + CLI: src/l20_api/
  include/cusv1/av1_gpu_enc.h (98 nb) + av1_gpu_enc.cpp (289) + CMake (8);
  tools/cli/{y4m_reader,ivf_writer,cli_main,main,cli,tests/test_cli 649,
  test_harness 5}; non-test src +1,042 nb (l20 395, cli 647); tests +654.
  Av1GpuEnc session over the existing 64x64 keyframe walk; av1_gpu_cli y4m
  in -> .obu/.ivf out, --qp 1..255 (q0 refused P4-9), --recon, --bench,
  --version. RED: first av1_api compile C2143/C2059 at inter_symbols.h(48)
  (include-order: stream_writer.h before pipeline.h, inter_rate_bridge.h:
  13-16 precedent); mutations fourcc 0x31305641 -> 0x31305642 (2 failures)
  and mono monochrome 1 -> 0 (REQUIRE(got.size() == artifact.size())
  failed); one test-side bug fixed (frame-count patch 7 vs 2). GREEN cli 8
  cases / 1,916 assertions; ctest 21/21 @ 379.94 s (l4_intra 267.76 s,
  l5_motion 22.61 s, cli 0.05 s). GATES: CLI 64x64 4:2:0 q100 .obu =
  structural_keyframe_color32.obu (165 B); mono = structural_keyframe_d64.obu
  (440 B); --recon == committed CS4 F0 raw (6,144 B, diff 0); .ivf 209 B =
  32+12+TU; ffmpeg 8.0.1 libdav1d + libaom-av1 on .obu/.ivf/mono exit 0,
  decoded == recon diff 0; ffprobe nb_read_frames=1; aomdec absent -> SKIP;
  exit codes 2/3/4/5 verified. Lead independent smoke (custom 64x64 4:2:0
  y4m): obu 327 B, ivf 371 B (32+12+327), recon 6,144 B; ffmpeg default
  (libdav1d) and -c:v libaom-av1 both exit 0, 6,144 B, decoded == recon 0
  differing. Deviations: 64x64-only single-frame path; other geometries ->
  encode error 4 (P4-3); multi-frame -> 4 (P4-6); "64x64 q100 equals
  structural_keyframe.obu" corrected: structural_keyframe.obu is the 32x32
  mono artifact (66 B), so the committed 64x64 q100 artifacts color32
  (165 B)/d64 (440 B) are the gate; q100 gated; 10-bit refused (P4-10);
  bitrate/crf refused (P4-12); C ABI additive fields/accessors named; test
  scratch under build/cli_test_tmp because sandboxed test process got EACCES
  on %TEMP%. P4-11 4ccbca6 LANDED decode conformance harness:
  tools/verify_stream.ps1 (190 nb / 9,222 B) + tools/conformance_matrix.ps1
  (319 nb / 19,678 B / 332 lines; message/design said 318 nb / 19,590 B) + docs/conformance_matrix_2026-12-18.md (59 lines /
  9,607 B, LF, ASCII, sha 2FA91435...55ECDE); design doc +103. RED: first
  matrix run PASS 23 FAIL 7 - FAIL: unknown decoder libdav1d,libaom (pwsh
  -File comma literal; splitter added) and ST-03 byte-count+7 accepted by
  ffmpeg (replaced with non-AV1 input); after fixes PASS 30 FAIL 0 SKIP 0.
  GREEN matrix PASS 30 FAIL 0 SKIP 0 (A 21, B 6, C 3); ctest 21/21 @
  379.86 s. Details: 21/21 verify_decode4 content-1:1 + 21/21 libaom
  null-decode exit 0; synthetic IVF; known-bad ST-01/02/03 rejected (exit
  3/6/6); libdav1d content delegates to verify_decode4 (authoritative
  per-mode contents); verify_stream does per-frame/per-plane diffs for
  streams with committed/--recon raws; -Grain unused; -ExpectLosslessSource
  implemented (first exercised by P4-9); matrix is not a ctest target.
  expected_p4hdr blob is 1,155 B / 12 rows (56afbc2 message/design said 1,143 B); verify_stream prints PASS before FAIL; C-01..C-03 comments vs ST-01..ST-03 rows; l7 +26 added/-2 deleted nb (net +24); root CMake +2 lines not in P4-8 1,042; test_cli 7 TEST_CASEs + runner boot = 8 cases. Lead-verified at 4ccbca6: golden_primitives 920,805/442 diff 0; golden_rdo
  672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
  118,071/1,154 diff 0; golden_p4hdr 1,155 B / 12 rows diff 0; 21 .obu + 10
  raws clean; ctest -R cli|l7_entropy|l8_bitstream 3/3 passed. Cumulative P4
  non-test src added 1,532 nb (P4-1 490 + P4-8 1,042); P4-11 tools/docs
  only. NEXT: P4-2 level derivation -> P4-3 generic SB walk + emitters ->
  P4-3b full-RD carried-state emission -> P4-4.. -> P5 -> P6 -> P7.
  P4-2 b13fa88 LANDED level derivation 2026-12-18: doesLevelMatch (9 nb) +
  setBitstreamLevelTier (123 nb) verbatim; HdrBitstreamLevel + HdrLevelScs;
  StreamConfig.levelMajor/Minor replaced by frameRate + level; buildSeqHeader
  derives level_*/seq_tier; --level / --sps-max WxH CLI + Av1GpuCfg tail
  level/max_width/max_height; 302 nb non-test src (l7 181, l8 31, l20 50,
  cli 40). New oracle golden_p4lvl 52 rows / 2,462 B sha
  5C281624...63A75E15 (id maxW maxH fps explicitLevel major minor tier op;
  op = count of the 32 operating points with identical {level,tier} = 32);
  rows cover chain 2.0..6.2, luma-pel/dim-mult/display-rate boundaries
  (512x289, 704x397, 1088x613, 1377x774, 2049x1152, 4096x2177, 6144x384 vs
  6145x300, 8192x1088 vs 8193x1087, 30 vs 30.001, 64x64 1080/1081, 1280x720
  153/154, 1920x1080 68/69), default {9,3}->idx31 (8192x4352@121), explicit
  20/23/30/33/40/41/43/50/53/60/62/63; files p4lvl_shims.h, extract_p4lvl.ps1,
  svt_p4lvl_gen.c, main_p4lvl.c, expected_p4lvl.txt, composition.c svtd cell.
  golden_p4hdr 12 -> 13 rows / 1,155 -> 1,261 B sha 1AC9FC80...0C677A, first
  12 byte-identical (cell kf_sps720p_64x64_q100 = 1280x720 max, explicit
  level 4.0, fso=1). Artifact structural_keyframe_sps720p.obu 169 B sha
  B8B6FA94...B44946F8: SPS max 1280x720, seq_level_idx 8 = level 4.0, tier
  0, coded frame 64x64 (fso=1); ffprobe level=8 width=64 height=64; ffmpeg
  8.0.1 libdav1d + libaom-av1 decode 6,144 B, F0.Y/U/V 0 differing vs CS4
  recon; matrix B-07/B-08. RED: l7 test_p4_2_level.cpp(61) error C2039
  'HdrLevelScs': is not a member of 'entropy' (+C2065/C2146); l8
  test_p4_1_header_config.cpp(173) error C2039 'level': is not a member of
  'bitstream::StreamConfig'; test_p4_2_level.cpp(36) error C2039 'frameRate'.
  Mutations: M1 4.1 fps bound 60.0->59.0: P4-2 l7 filter 3 cases | 2 passed |
  1 failed, 539 asserts | 535 passed | 4 failed (1280x720_153 5==4,
  1920x1080_68 5==4/0==1); M2 level_minor+1: l8 P4-2 filter 2 cases | 0
  passed | 2 failed, 47 asserts | 35 passed | 12 failed. GREEN l7 108/108 /
  98,240; l8 51/51 / 7,774; cli 9/9 / 2,283; full ctest 21/21 @ 386.87 s;
  matrix PASS 32 (A21 B8 C3). P4-3 4d79008 LANDED generic keyframe SB-grid
  walk (all-NONE forced tree) + multi-SB / partial-edge artifacts, CLI/ABI
  geometry surface, decode gates: 412 nb non-test src (l6 221, l7 32, l20
  150, cli 9). src/l6_pipeline/pipeline.{h,cpp} encodeFrameKeyframeGridQ:
  all-NONE 64x64 leaves raster SB order, DC_PRED luma+UV, skip=0 real q100
  residual, TX_64X64 luma + TX_32X32 chroma, edge prediction counts +
  visible-only residual, mono; src/l7_entropy/entropy.{h,cpp}: trailing
  plane_mi_cols/rows clamp on writeBlockCoeffs/readBlockCoeffs (default 0 =
  pre-P4-3; reference get_txb_ctx :258-261 clamp, NA update full extent);
  src/l20_api: 64x64 keeps pinned decision walks, other geometries
  runKeyframeGrid, genericGeometrySupported, real recon dims; tools/cli
  usage/version; tests l6 test_p4_3_keyframe_grid.cpp 3 cases / 66,777,
  test_cli +144 nb; matrix script + doc. Artifacts added (5 .obu + 5 raws;
  existing 21 .obu + 10 raws byte-identical): 128x64 2,153 B sha
  8D79C8BE...B89C69D + raw 12,288; 128x128 4,269 B sha 1B81F225...5AD3A4 +
  raw 24,576; 192x128 6,443 B sha 74D24583...C23A3A + raw 36,864; 176x168
  9,594 B sha A18F4FC3...C17B47 + raw 44,352 (3x3 = 9 SBs, partial right
  48-px / bottom 40-px edge SBs); 128x64_mono 785 B sha
  351578D4...E63AA8 + raw 8,192. Total 27 .obu + 15 raws (21 + 1 P4-2 + 5
  P4-3; raws 10 + 5). Oracle: independent l7 read-back (readPartition/
  readSkip/readKfLumaMode/readUvMode/readBlockCoeffs vs encoder decisions/
  eob/coeffs) + ecFrameCdfsEqual + full-tile consumption in l6 test; all 5
  artifacts decode under ffmpeg 8.0.1 libdav1d AND libaom-av1 with 0
  differing bytes vs committed recon (matrix B-09..B-13); matrix PASS 37
  FAIL 0 SKIP 0 (A21 B13 C3). RED: (1) compile pipeline.cpp(2645)/(2706)
  error C2664 writeBlockCoeffs transforms::TxType -> entropy::TxType;
  test_p4_3_keyframe_grid.cpp(147)/(162) error C2665 readBlockCoeffs
  overload. (2) decode: first all-NONE 176x144 attempt: libaom-av1 'Failed
  to decode frame: Corrupt frame detected' / 'Failed to decode tile data'
  (0 bytes); libdav1d decoded 38,016 B diff=4198 first=22528 (=176*128,
  luma row 128 = bottom SB row); read-back CHECK(1 == 0) at readPartition
  for the 3 bottom-row SBs. Root cause: bottom SB row has has_rows=0;
  reference 2-symbol partition_gather_vert_alike alias decodes symbol 0 as
  PARTITION_HORZ, so a 64x64 NONE leaf is NOT signalable; 176x144 bottom
  row is only 16 px (<32). Resolution: all-NONE requires has_rows &&
  has_cols on every SB root; >=32-px partial edges stay all-NONE (176x168);
  <32-px edges refused (176x144, 1280x720 frame). (3) Mutation M1c
  (write-side clamp loosened +4 mi units): 176x168 decode diff=15103
  first=11392 (=176*64+128, partial right-edge SB row1); l6 P4-3 filter 3
  cases | 2 passed | 1 failed, 66,777 asserts | 58,956 passed | 7,821
  failed. Killed. GREEN l6 pipeline full 428/428 / 634,023 (was 425 cases);
  cli 10/10 / 35,195; l7 108/108 / 98,240; full ctest 21/21 @ 385.02 s
  (l4_intra 270.55 s, l5_motion 22.79 s); GATE 920,805/442 diff 0;
  golden_p4hdr 13 / golden_p4lvl 52 unchanged; rdo/p2search/p3rd untouched.
  Lead-verified at 4d79008: GATE 920,805/442 diff 0; golden_rdo 672,981/
  6,615 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd 118,071/
  1,154 diff 0; golden_p4hdr 1,261 B / 13 rows diff 0; golden_p4lvl 2,462 B
  / 52 rows diff 0; 27 .obu + 15 raws clean; ctest -R cli|l7_entropy|
  l8_bitstream 3/3; matrix re-run PASS 37 FAIL 0 SKIP 0. NB: P4-2 302 nb,
  P4-3 412 nb; cumulative P4 non-test src added 2,246 nb (P4-1 490 + P4-8
  1,042 + P4-2 302 + P4-3 412; P4-11 tools/docs only). DEVIATIONS/RISKS:
  P4-3 is the coherent smaller slice: verbatim write_modes_b (449) +
  write_modes_sb (125) + ec_update_neighbors (58) + set_mi_row_col (39) NOT
  landed; walk is composed equivalent of write_modes_b keyframe arm over
  landed l7 writers; no compiled-SVT symbol oracle (oracle = l7 read-back +
  CDF equality + ffmpeg/libaom decode+recon equality); forced tree all-NONE
  64x64 leaves only (no split/vartx/tx-size/filter-intra; DC_PRED only;
  8-bit; 4:2:0 or mono; TX_64X64/TX_32X32; single frame, single tile; q
  1..255, artifacts q100); 176x144 NOT landed; 1280x720 full frame NOT
  landed (same + DcSignLevelCoeffNa above/left 64 mi units need growth to
  1024 for 4096-px rows); 1280x720 level 4.0 covered by P4-2 64x64-frame
  artifact only; 64x64 through the session still uses pinned decision walk
  so committed 64x64 artifacts/CLI gates stay byte-identical; new
  geometries .obu decode-gated only, .ivf carries same TU but no
  new-geometry IVF matrix row; ABI version stays 0.4.0; Av1GpuCfg tail
  fields level/max_width/max_height additive (source-compatible, not
  binary-compatible with pre-P4-2 callers); seq tier always 0 (reference
  hardcodes main tier); {9,3}->31 reachable only via pure oracle;
  StreamConfig.levelMajor/Minor replaced by frameRate+level (P4-1 oracle
  feeds parsed level explicitly; 21/21 artifacts still byte-identical);
  P4-3b (full-RD carried-state emission), P4-6 F0 4-frame all-intra NOT
  reached. P4-3 tail/P4-3b HANDOFF: P4-3 tail = recursive partition tree for
  sub-32-px edges (SPLIT at has_rows/has_cols false to 16x16 leaves;
  gathered 2-symbol aliases SPLIT/HORZ; filter-intra flag for <=32x32;
  TX_16X16 luma / TX_8X8 chroma; chroma 8x8 prediction at 4:2:0; edge clamp
  for smaller TUs) -> unlocks 176x144 + 1280x720; then verbatim
  write_modes_b/sb/ec_update_neighbors/set_mi_row_col port if required.
  P4-3b = emit carried full-RD block state (InterDecisionTrace/ClBlk:
  skip, tx_depth, txTypeY/Uv, eobY/Uv, quant, blockHasCoeff, cntNzCoeff,
  coeff tokens) instead of fixed skip=0/DCT_DCT/TX_64X64-32x32; where
  full-RD chosen differs from fixed syntax -> named re-baseline (keep 9
  keyframes + forced structural_inter_64* unless their state differs).
  P4-4 tile config refused; P4-6 multi-frame/session/RPS untouched; P4-9 qp
  0 refused; P4-10 10-bit refused; P4-12 rate control refused. NEXT: P4-3
  tail (in flight) -> P4-3b (in flight) -> P4-4/P4-6 -> P4-5/P4-9/P4-10/
  P4-12 -> P5 -> P6 -> P7.
  P4-3 tail fbd3866 LANDED 2026-12-18: recursive keyframe partition tree +
  176x144 / 1280x720 artifacts, full-frame partition context, decode gates;
  15 files, +1,121/-399. Forced recursive tree in encodeFrameKeyframeGridQ:
  64x64 NONE iff has_rows&&has_cols else SPLIT (gathered 2-symbol alias for
  one-false flag; SPLIT=1; both false forced symbol-less); 32x32 SPLIT
  always; 16x16 NONE full 10-symbol CDF; 64 leaf unchanged; 16 leaf =
  [skip=0][kf DC][uv DC cfl=1][filter_intra flag 0][TX_16X16 luma][U,V
  TX_8X8]. Full-frame partition context: new updatePartitionContextFull
  (direct per-mi left[mi_row+i], reference ec_update_neighbors :4156-4179/
  neighbor_arrays.h:194-200); old updatePartitionContext (&15 ring) kept for
  pinned callers; real bug: 64x64 SPLIT below a split row needs the left
  byte from the preceding 16x16 leaf. NA template: DcSignLevelCoeffNaT<N>;
  DcSignLevelCoeffNa=<64> stays 128 B (fixed l19 stack overflow:
  test_forced_inter_driver.cpp:410 SIGSEGV when the single struct grew to
  1024 B); DcSignLevelCoeffNaWide=<1024> for the walk; write/readBlockCoeffs
  templated with <64>/<1024> explicit instantiations in entropy.cpp.
  Geometry: keyframeGridGeometryValid (multiples of 8, max 4096, reached
  16x16 leaves full); admits 32x32/48x48/64x80/80x64/64x96/176x144/1280x720,
  refuses 72x64/64x72; keyframeGridLeafCount; per-leaf DFS coeff/eob
  indexing; genericGeometrySupported delegates; CLI/ABI refusals updated;
  ABI 0.4.0. RECURSIVE read-back oracle replaces old flat readback: 7 cases
  / 4,590 assertions (128x64,128x128; 176x168,192x128; 176x144 17 leaves;
  1280x720 300 leaves; 80x64/64x96/32x32; 128x64 mono; 80x64 mono); compares
  every coeff value via aggregate mismatch checks (lower assertion count
  than old 66,777; coverage same). New artifacts (2 .obu + 2 raws; totals 29
  .obu + 17 raws): 176x144 obu 7,315 B sha 193CE232...7145522C / recon
  38,016 B sha 7B8A7EAD...79FDD090; 1280x720 obu 241,216 B sha
  50668072...9FCE6377 / recon 1,382,400 B sha 456EBF84...F8EC4A88. ffmpeg
  8.0.1 libdav1d AND -c:v libaom-av1: 176x144 38,016 B diff 0; 1280x720
  1,382,400 B diff 0. CLI regenerates both byte-for-byte (also 176x144 via C
  ABI). Matrix PASS 39 FAIL 0 SKIP 0 (A 21, B 15, C 3; new B-14
  artifact_grid_176x144, B-15 artifact_grid_1280x720); matrix doc
  regenerated (66 lines / 12,955 B at fbd3866); matrix script 379 lines /
  362 nb / 22,965 B (both are the 4d79008 state - corrected forward: at
  fbd3866 matrix doc 68 lines / 13,961 B sha DE086373...; script 382 lines
  / 365 nb / 24,050 B sha 6F0832B6...). NB: non-test src +587 added / -256 superseded (net
  +331): l6 494 + l7 71 + l20 13 + cli 9; tests/tools test_p4_3 +251/-96;
  test_cli +42/-32; matrix ps1 +11/-8; matrix doc +9/-7; cumulative P4
  non-test src added 2,246 + 587 = 2,833 nb. RED: compile C2039
  'keyframeGridGeometryValid'/'keyframeGridLeafCount' not members of
  pipeline; updated reader vs old all-NONE encoder on 176x144 read alias
  0->HORZ instead of SPLIT + old pAbove[64] walk SIGSEGV on 1280x720; real
  decoders with &15 context clamp: 176x144 libdav1d diff=3439 first=22560
  (row128,x32), libaom 'Corrupt frame detected / Failed to decode tile
  data' 0 B; 1280x720 libdav1d diff=29798 first=901152 (row704,x32), libaom
  0 B; CLI gate REQUIRE(readFile(...176x144.obu)) absent 32,298->32,299.
  MUTATIONS (clean rebuild each): M1 alias->0: l6 4/7 passed (3 failed, 69
  asserts), CLI P4-3 29,709/30,625 (916 failed), obu 7,315, dav1d diff=4210
  first=22528; M2 no edge split: l6 3/7, 861 failed, CLI 23,299/23,300, obu
  9,007, diff=4206 first=22528; M3 &15 clamp: l6 stays green, CLI
  23,299/23,300 (artifact 7,316 vs 7,315), diff=3439 first=22560; M4 64-edge
  pred clamp: l6 stays green, CLI 12,900/12,901 (176x168 mismatch first),
  obu 7,316, diff=3734 first=11392. GREEN: l6 pipeline 432/432 / 571,836
  (P4-3 7/4,590); l7 108/108 / 98,240; l8 51/51 / 7,774; cli 10/10 /
  281,462; l19 28/28 / 84,029; full ctest 21/21 @ 377.44 s. GATE 920,805/
  442 diff 0; golden_rdo 672,981/6,615; p2search 60,034/665; p3rd
  118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52 all diff 0; 27 old .obu +
  15 old raws unchanged. Lead-verified at fbd3866: six goldens diff 0; 29
  .obu + 17 raws clean; ctest -R cli|l7_entropy|l8_bitstream 3/3; matrix
  re-run PASS 39. P4-3b HANDOFF (not started; fresh full slice): requires
  missing l7 writers txfm_partition_context/write_tx_size_vartx/
  txfm_partition_update (entropy_coding.c:4486-4555) and tx-size symbol
  chain write_selected_tx_size/av1_code_tx_size/code_tx_size/
  get_tx_size_context (:4620-4750); inter frame headers must set
  tx_mode_select=1 (TX_MODE_SELECT; header writers currently hardcode 0) and
  write_modes_b only then emits tx-size symbols (:5369-5379); CDFs
  txfm_partition_cdf/tx_size_cdf already exist in l7 inter_symbols; carried
  state in ClBlk/inter_decision (P3-10): block_mi.skip, tx_depth,
  tx_type[]/tx_type_uv, eob.y/u/v, y/u/v_has_coeff, cnt_nz_coeff,
  coeff_tmp_y/u/v, recon_tmp_y/u/v; every chosen leaf of A..F2 has skip=0;
  txDepth=1 on B leaf3, D leaves2/3, D2 leaves0/3, E 0..3, E2 0..3, F1
  leaf3, F2 leaves1/3; A and C stay txDepth 0 -> emitting carried TX state
  moves B/D/D2/E/E2/F1/F2 + recons (named re-baseline), updates dtrace9/l19/
  CLI/matrix; 9 keyframes + structural_inter_64*.obu stay unchanged unless
  forced path wired; emit per-TU chains over tx_blocks_per_depth with
  carried eob/txType/coeffs and reconstruct from carried recon_tmp (never
  re-quantize). P4-4 multi-tile + P4-6 F0 4-frame all-intra not reached.
  NEXT: P4-3b (in flight) -> P4-4/P4-6 -> P4-5/P4-9/P4-10/P4-12 -> P5 ->
  P6 -> P7.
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
    P4-4 CLOSED (2026-12-23, Lead): administrative closure, no source/code
    change. Landed in 5649b5a (task-76, 2026-12-18); verified today:
    (a) Golden gate PASS: regenerated golden_primitives, 920,805 B / 442 lines,
    sha-equal to expected_primitives.txt (diff 0).
    (b) Decode gates green: -Tiles2 64 / -Tiles4 64 exit 0, 3 CONTENT 1:1 each
    (128x128 2-tile-col 4,278 B; Y/U/V 16,384/4,096/4,096 B; 256x128 2x2,
    8,643 B; 32,768/8,192/8,192 B; both byte-exact vs committed recons).
    (c) Suite 20/21: the one red case is l19_encoder (test_restore_low_delay.cpp
    :110, CHECK(onP1.size() == 42) -> 47, TEST_CASE :93) - the other agent's
    uncommitted WIP (src/l19_encoder/forced_inter_driver.cpp, different
    partition), not this campaign. NOT fixed by this closure.
    (d) Partial-edge limitation CARRIED FORWARD, not claimed covered: 176x144 /
    1280x720 remain single-tile-only; the tile walk does not mix partial edge
    SBs with tile boundaries. No further P4-4 slice.
  -> P4-9 lossless continues with the committed gate.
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
  doc 94 lines / 26,993 B sha db6c42e4...; F1 45 -> P4-4 52 -> P4-9 61);
  P4-8 stale test_cli qp0 expectations updated in 7f88cd6 (qp0 64x64 now
  exit 0; -1/256 create errors). GOLDENS: TEN diff 0 at e0c4edc - primitives
  920,805/442 sha 8F022E82...; rdo 672,983/6,615 sha a1d5f09b...; p2search
  60,034/665; p3rd 118,071/1,154; p4hdr 1,261/13; p4lvl 2,462/52; p4rps
  233/6 d553e50c...; p4rps_f1 435/11 624b924b...; p4tile 9,934/8 387accfb...;
  NEW p4lossless 2,428/14 sha 9338ef8d.... Lead-verified at e0c4edc: ten
  goldens diff 0 after clean rebuild; 36 .obu + 24 raws clean; new
  artifacts/shas; -Lossless64 64 / -Lossless128 128 / -LosslessF0 64 exit 0
  3 CONTENT 1:1 each; libdav1d/libaom 0 differing; matrix re-run PASS 61
  FAIL 0 SKIP 0 (matrix doc clean); full ctest 21/21 @ 382.29 s at 7f88cd6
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

(7) GAP ITEMIZATION (2026-12-17, docs/gap_itemization_2026-12-17.md) - the
18,241 "asserted" uncovered lines were itemized against the pinned reference
and live src/ (function-body scan + camel/name match + direct greps + manual
false-positive repair). RESULT: 14,274 identified unported surface (pre-reset
arithmetic) = 2,132 non-portable walls + 12,142 PORTABLE, PARITY-REQUIRED
(after pass-4 A5 refinement: 2,164 wall + 12,235 portable = 14,399) + 3,967
accounting/header residual (after reset: 5,337). The portable gap is the real
remaining parity work, most of it booked by the campaign as named parks:
  A4 full-RD decision / RDO / pc_tree - 8,595: product_coding_loop.c 4,736
    (tx_type_search 476, perform_dct_dct_tx 308, tx-partitioning, CFL 572,
    uv-mode search 423, pc_tree/partition 534, md_encode_block 585);
    mode_decision.c 1,022 (product_full_mode_decision, intra_bc_search,
    single_motion_search, inter_intra_search, wm/obmc refinement); rd_cost.c
    766; enc_mode_config.c 1,130 (three sig_deriv dispatches); md_config_
    process.c 492; md_rate_estimation.c 449.
  A3 searched-ME / inter / GM - 2,003: mcomp subpel 571, av1me OBMC subpel
    232, ME drivers 159 (perform_gm_detection, svt_aom_motion_estimation_b64),
    global_me 351, GM correspondence 145, enc_inter_prediction RD/dispatcher
    286, hbd warps/hash/blend 259.
  A5 emission-driver / multi-frame / level - 1,637: write_modes_b subtree
    1,397 (Tier-2 cluster; incl. encode_intra_luma_mode_nonkey_av1 11 needed
    by a4b, av1_code_tx_size 30, code_tx_size 29, write_inter_segment_id 34),
    CDF reset counters 108, level derivation 132.
  A7 669 unported bodies = all wall/config-dead; A12 algorithm surface
    complete (gap 199 = headers/non-body). Corrections to the campaign
    record: (a) P3's "l16_rdo library already ported" holds only for
    rate/emission/config - the full-RD search loop, pc_tree/partition and
    tx/CFL/uv searches are NOT in src (grep-verified absent), so P3 budgets
    8,595 nb; (b) A4 W25 "~7,600 walled + 254 portable" is ~1,800 low
    (omits RE1 update_stats 208 + update_part_stats 51 + md_process
    ctor/dctor 554); measured 9,371 unported bodies (8,595 + 776); (c) A3
    stale park prose: init_xd 74, mi-map quartet 118, init_wm_samples 23,
    warped_motion_parameters 47 landed in W24 (4b8fb65, cbf5112, 9233410,
    187c4ee); only the mi-map pair update_mi_map_enc_dec/update_mi_map 75
    remains; (d) A12P charge 575/612 vs adjudicated 549 (26-63 unresolved);
    (e) A5 Tier-2 cluster is 1,397 nb, not ~450; the rest is needed by
    P4/P5. Estimate caveats: unported-body lists bounded (+/- few nb); four
    legacy bases (A3 355, A4 863, A5 4,653, A7 574) lacked ledgers (A5/A7
    reset now); one global header convention still open.
