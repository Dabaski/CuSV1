# External review - 2026-11-15 (Claude Sonnet 5.5, medium)

Status: this file records an EXTERNAL review of the 23.7% -> 60.1% coverage
campaign. The reviewer is identified by the user as "Claude Sonnet 5.5
(medium)". The reviewer read the review bundle (`review_bundle.zip`, HEAD
`8ec5eee2b2c7ab35d05b31c0cab982b5d1fb40a0`) and did NOT re-run anything, so
its pass/fail claims are not independently reproduced by it.

Per this repo's citation rule, every checkable claim below is re-verified
against the working tree before it is written. Each finding carries a
`VERIFY` line with the grep/measurement and a verdict of CONFIRMED, CORRECTED
or UNVERIFIED. The reviewer's own text is reproduced in substance, not
quoted verbatim.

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

VERIFY: `TEST_MAP.md` classifies 9 files as `golden: tools/golden_gen` and 1
as `golden: committed fixture` (10 total). Among l15-l18 (17+6+5+12 = 40 test
files) the only golden file is `src/l16_rdo/tests/test_mode_config.cpp`.
CONFIRMED. `src/l15_rc/tests/test_rc_crf.cpp:54` and `:70` call
`rc::calculateBoostBits` as the expected value; the `2133` is hand-computed
per the comment at `:30`. CONFIRMED.

### 2. The coverage number is judged, not measured.

- `coverage.ps1` multiplies each area's line count by a hand-set fraction in
  `coverage_areas.txt`. The jump to 60.1% is edits to those fractions, backed
  by "judge-measured" line counts from the same agent system.
- Rate control is rated 98.9% while the docs say no rate-control driver exists
  in the encoder.
- The repo's own rule says a slice counts as progress only if it moves the
  conformance number too, and this campaign broke that rule.

VERIFY: `tools/coverage_areas.txt` rows carry a hand-set fraction, e.g. A4
`0.62735` and A9 `0.98908`; `coverage.ps1` reports those as `cov%`.
CONFIRMED. The A9 rationale in the same file states "No rate-control driver in
the emission: base_q_idx is a caller-supplied constant (0 lossless, 100
lossy)". CONFIRMED (the fraction is 98.9%). The AGENTS.md rule that progress
must move both numbers is real, and the campaign movement is documented as
"coverage-only ... no conformance movement". CONFIRMED as a statement of the
campaign's own record.

### 3. Driver tests mostly check control flow.

Drivers take their SVT-side dependencies as stubs or scalars. `test_md_core.cpp`
uses OBMC stubs, for example. That proves the branching logic, not that the
pieces behave like SVT when wired together.

VERIFY: this is a judgement about test design, not a countable fact. The
bundle's `TEST_MAP.md` and the layer tests show drivers tested against
stub/scalar carriers, which is the repo's stated struct-free/carrier approach.
NOT INDEPENDENTLY REPRODUCED as a claim (no single grep settles "mostly");
the specific example is consistent with the file's own header. VERDICT:
PLAUSIBLE, UNVERIFIED.

### 4. Mutation evidence is thin where it matters.

- 60 of 105 test files have no mutation evidence, including 12 of 17 in l15
  and 11 of 12 in l18.
- A commit (`ed75f78`) had to retire eight `CHECK(true)` placeholders in l18.
- Five more `CHECK(true)` calls remain at `test_grain.cpp:387`,
  `test_pad.cpp:141/183/282` and `test_downsample_filtering.cpp:132`. They may
  be "didn't crash" checks, but they assert nothing.

VERIFY: `TEST_MAP.md` records 60 of 105 files as mutation `unknown`; l15 is 12
of 17, l18 is 11 of 12. CONFIRMED. `git show ed75f78` is titled "l18: fix the
A10Q/A10R carrier collision and retire eight CHECK(true) placeholders".
CONFIRMED. The five remaining sites are exactly
`src/l10_filters/tests/test_grain.cpp:387`,
`src/l9_analysis/tests/test_pad.cpp:141`, `:183`, `:282`, and
`src/l9_analysis/tests/test_downsample_filtering.cpp:132`. CONFIRMED. (Note:
each of the 19 `test_harness.cpp` files also carries one `CHECK(true)` as a
doctest smoke main; the reviewer's count of five is the non-harness set.)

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

## Disposition

Recorded, not adjudicated here. Nothing in this file changes the tree. The
four proposed actions are candidates for the next campaign; action 4 in
particular is a new metric proposal that would need its own definition
(which lines count as "having a golden from compiled SVT C") before it could
be quoted.
