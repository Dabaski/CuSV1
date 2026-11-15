# External review - 2026-11-15 (Claude Sonnet 5.5, medium)

Status: this file records an EXTERNAL review of the 23.7% -> 60.1% coverage
campaign, and the remediation it triggered. The reviewer is identified by the
user as "Claude Sonnet 5.5 (medium)". The reviewer read the review bundle
(`review_bundle.zip`, HEAD `8ec5eee2b2c7ab35d05b31c0cab982b5d1fb40a0`) and did
NOT re-run anything, so its pass/fail claims are not independently reproduced
by it.

REVIEWED REVISION: `8ec5eee`. Every VERIFY below is measured against that
revision, because the tree has since advanced (see "Post-review status"). The
rule this file follows is AGENTS.md's "measure the subject": a claim about the
reviewed revision is checked with `git show 8ec5eee:<path>`, never against the
moving working tree. An earlier draft of this file got that wrong (it measured
the post-remediation tree and wrongly refuted finding 4); the correction is
noted inline.

## Post-review status (the tree moved)

The remediation landed while this review was being recorded. Commits since the
reviewed revision `8ec5eee` (current HEAD at the time of writing: `d3d9da0`):

- `7dc8b12` - "remediation 1: retire the last CHECK(true) sites and add the
  independence/wired second numbers" (adds `tools/independence.ps1`,
  `tools/test_map.txt`, and the WIRED/INDEPENDENCE lines to `coverage.ps1`).
- `05fa342` G1 - independent SVT-C golden oracle for the `l15_rc` rate-control
  arithmetic (19 functions, 1,365 cases).
- `63e2bf3` G2 - independent SVT-compiled golden oracle for `l16` rate
  estimation + mode config (33 extracts, 5,111 cases).
- `f2544a4` G3 - independent golden oracle for the `l6` `md_core` pure surface
  (288 cases).
- `53823b4` M2, `fb27d65` M1, `e808288` M4, `6290e11` M6, `5918c8c` M5,
  `63788aa` M3 - mutation audits of l15+l18, l16+l17, l6-l9, l11-l14, l10, and
  l0-l5, with survivors fixed.
- `42eb112` - the remediation docs.

Current numbers (re-measured, not carried from the review):
`tools/independence.ps1` reports 13 of 108 test files independent (12.0%):
12 golden + 1 committed. `tools/line_independence.ps1` reports the
independent surface share at 11.7% (17,505 / 149,812) and the independent
covered-line share at 12.8% (12,114 / 94,730). So findings 1, 3, 4 and the
second-number request below have all been acted on.

## Findings (the reviewer's order, most important first)

### 1. The campaign has almost no independent check.

- Only 9 of 105 test files use goldens from compiled SVT C, plus 1 committed
  fixture (the nine `.obu` files). In the campaign layers (l15 to l18, about
  40 test files) it is one file.
- Everything else is the author's own transcription of the C, hand-typed
  literals, or tests that parse SVT source at runtime (mostly for tables).
  The same agent writes the port and the oracle from the same source, so a
  shared misreading passes both - a failure mode the repo's own lesson
  register already names (the M3 lesson, and the RC1/AN14 paired-metric
  caveat).
- Example given: `test_rc_crf.cpp` computes its expected value by calling the
  port's own `calculateBoostBits`, plus one hand-computed `2133`. That is a
  self-consistency check, not a conformance check.

VERIFY (at `8ec5eee`): `TEST_MAP.md` classifies 9 files as
`golden: tools/golden_gen` and 1 as `golden: committed fixture` (10 total);
among l15-l18 (17+6+5+12 = 40 test files) the only golden file is
`src/l16_rdo/tests/test_mode_config.cpp`. CONFIRMED at the reviewed revision.
`src/l15_rc/tests/test_rc_crf.cpp:54` and `:70` call `rc::calculateBoostBits`
as the expected value; the `2133` is hand-computed per the comment at `:30`.
CONFIRMED.

RESOLVED SINCE: G1/G2/G3 add compiled-SVT goldens for the campaign's highest-
risk surfaces (`l15_rc`, `l16` rate-est/mode-config, `l6` `md_core`), lifting
the independent share to 13 of 108 (12.0%) and the campaign layers from one
golden file to several.

### 2. The coverage number is judged, not measured.

- `coverage.ps1` multiplies each area's line count by a hand-set fraction in
  `coverage_areas.txt`. The jump to 60.1% is edits to those fractions, backed
  by "judge-measured" line counts from the same agent system.
- Rate control is rated 98.9% while the docs say no rate-control driver exists
  in the encoder.
- The repo's own rule says a slice counts as progress only if it moves the
  conformance number too, and this campaign broke that rule.

VERIFY (at `8ec5eee`): `tools/coverage_areas.txt` rows carry a hand-set
fraction, e.g. A4 `0.62735` and A9 `0.98908`; `coverage.ps1` reports those as
`cov%`. CONFIRMED. The A9 rationale in the same file states "No rate-control
driver in the emission: base_q_idx is a caller-supplied constant (0 lossless,
100 lossy)". CONFIRMED (the fraction is 98.9%). The AGENTS.md rule that
progress must move both numbers is real, and the campaign movement is
documented as "coverage-only ... no conformance movement". CONFIRMED as a
statement of the campaign's own record.

PARTIALLY ADDRESSED: the WIRED SHARE (37.0%) and INDEPENDENCE (12.0%) second
numbers now exist so the judged percentage is never quoted alone; the coverage
number is still a judged fraction, which is by design (`coverage.ps1` measures
line counts, `coverage_areas.txt` judges the fraction).

### 3. Driver tests mostly check control flow.

Drivers take their SVT-side dependencies as stubs or scalars. `test_md_core.cpp`
uses OBMC stubs, for example. That proves the branching logic, not that the
pieces behave like SVT when wired together.

VERIFY: this is a judgement about test design, not a countable fact. The
bundle's `TEST_MAP.md` and the layer tests show drivers tested against
stub/scalar carriers, which is the repo's stated struct-free/carrier approach.
NOT INDEPENDENTLY REPRODUCED as a claim (no single grep settles "mostly"); the
specific example is consistent with the file's own header. VERDICT: PLAUSIBLE,
UNVERIFIED.

PARTIALLY ADDRESSED: G3 adds an independent golden oracle for the `l6`
`md_core` pure surface (288 cases), which is exactly the file the reviewer
named.

### 4. Mutation evidence is thin where it matters.

- 60 of 105 test files have no mutation evidence, including 12 of 17 in l15
  and 11 of 12 in l18.
- A commit (`ed75f78`) had to retire eight `CHECK(true)` placeholders in l18.
- Five more `CHECK(true)` calls remain at `test_grain.cpp:387`,
  `test_pad.cpp:141/183/282` and `test_downsample_filtering.cpp:132`. They may
  be "didn't crash" checks, but they assert nothing.

VERIFY (at `8ec5eee`): `TEST_MAP.md` records 60 of 105 files as mutation
`unknown`; l15 is 12 of 17, l18 is 11 of 12. CONFIRMED at the reviewed
revision. `git show ed75f78` is titled "l18: fix the A10Q/A10R carrier
collision and retire eight CHECK(true) placeholders", and its diff shows each
of the eight replaced by a real checked-iteration counter or a field
assertion. CONFIRMED.

The five cited `CHECK(true)` sites were PRESENT at `8ec5eee`, exactly as
claimed: `git show 8ec5eee:src/l10_filters/tests/test_grain.cpp` line 387 is
`CHECK(true);`, and the same holds for `test_pad.cpp` lines 141/183/282 and
`test_downsample_filtering.cpp` line 132. CONFIRMED at the reviewed revision.

RESOLVED SINCE: commit `7dc8b12` retires those five (and the last remaining
`CHECK(true)` sites); the current tree has `CHECK(true)` only in the
`test_harness.cpp` doctest smoke mains. The M-series audits add the mutation
evidence the reviewer found thin.

MEASUREMENT NOTE (the lesson this file paid for): an earlier draft of this
file marked the five-sites claim REFUTED, on the strength of a `rg` over the
WORKING TREE that found only the harness hits. That re-measurement was against
the post-remediation tree (`7dc8b12` had already removed the sites), not the
reviewed revision - the subject had moved between the review and the check.
The verdict is restored to CONFIRMED for `8ec5eee`; the general rule is the
one AGENTS.md states, measure the SUBJECT (pin the revision with
`git show <rev>:<path>`), not whatever the tree currently holds.

### 5. Smaller observations.

- `l4_intra` takes 211 of the 299 seconds.
- About 94 SKIP-style hits (mostly GPU-gated tests) mean some tests only run on
  the right hardware.

VERIFY: `outputs/ctest_full.txt` records `l4_intra` at 211.37 s of a 299.21 s
total. CONFIRMED. The SKIP count is CORRECTED: a literal `SKIP:` appears 83
times in `src/*/tests/*.cpp` (`docs/svt_tests.md` reports 84 CUDA `SKIP:`
guards). The reviewer's ~94 is not reproduced; the point (a large fraction of
tests are GPU-gated) still stands.

## Actions the reviewer proposes

1. Extend `golden_gen` to the campaign layers. The extractor already pulls SVT
   functions out verbatim; pure functions (RC arithmetic, qindex math, rate
   estimation, mode-config derivations) can be diff-tested against compiled SVT
   C on thousands of random inputs. This kills the same-author problem.
2. Run mutation testing on l15 to l18 and fix whatever survives.
3. Replace the `CHECK(true)` calls with real assertions or delete them.
4. Report the coverage number alongside a second one: the share of ported lines
   that have a golden from compiled SVT C, on top of the existing conformance
   count.
5. Offer from the reviewer: pick the highest-risk files (`rc_arith`, `md_core`,
   the A4 rate-estimation code) and write a differential-test plan.

Status of the four actions: (1) DONE (G1/G2/G3); (2) DONE (M1-M6); (3) DONE
(`7dc8b12`); (4) DONE (`tools/independence.ps1` + `tools/line_independence.ps1`,
reported alongside coverage). Action 5 is superseded by (1).
