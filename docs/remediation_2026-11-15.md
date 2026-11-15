# Remediation - 2026-11-15 (response to the external review)

The external review (`docs/external_review_2026-11-15.md`) found that the
23.7% -> 60.1% coverage campaign was largely self-checked: the coverage
number is a hand-judged fraction, most oracles are the author's own
transcription, and the campaign moved no conformance count. This file records
what was fixed, what was measured, and what remains.

## What the review got right (confirmed against the tree)

1. **The campaign had almost no independent check.** Only 9 of 105 test files
   used compiled-SVT goldens; the rest were self-authored or runtime-parsed.
   `test_rc_crf.cpp:54/:70` used the port's own `calculateBoostBits` as the
   expected value.
2. **The coverage number is judged, not measured.** `coverage.ps1` multiplies
   line counts by hand-set fractions in `coverage_areas.txt`. A9 was 98.9%
   while its own rationale said there is no rate-control driver in the
   emission.
3. **Mutation evidence was thin.** 60 of 105 files had no mutation evidence;
   five non-harness `CHECK(true)` sites remained.
4. **The campaign broke the paired-metric rule.** It was coverage-only; the
   conformance count did not move.

## What was fixed

### Immediate honesty fixes

- The five non-harness `CHECK(true)` sites are gone. Each is replaced with a
  real assertion: checked-iteration counters compared to the exact domain
  size (`test_grain.cpp`, `test_downsample_filtering.cpp`) and real-buffer
  pad assertions after the null-guard calls (`test_pad.cpp` x3).
- `coverage_areas.txt` gained a sixth `WIRED` field. A9's rationale now says
  explicitly: **HOST-ONLY - there is no rate-control driver in the emission;
  the 98.9% is ported surface, not encoder behavior.** The same `WIRED=0`
  note is on A3/A4/A8/A10/A11/A12.
- `coverage.ps1` now prints two second numbers with every coverage run:
  - **WIRED SHARE** - the share of covered lines in areas wired into the
    emission.
  - **INDEPENDENCE** - the number of test files with a golden/committed
    oracle (from `tools/test_map.txt`).
- `tools/test_map.txt` is the auditable per-test-file manifest (oracle type +
  mutation status); `tools/independence.ps1` reports the counts.

### Independent golden tests (the review's action 1)

- **G1 (l15, RC arithmetic):** `tools/golden_gen/main_rc.c` +
  `extract_rc.ps1` + `svt_rc_gen.c` + `rc_shims.h` compile 41 verbatim SVT
  extracts and emit `expected_rc.txt` (1,365 cases). The test
  `src/l15_rc/tests/test_rc_golden.cpp` replays them against the port. 19
  functions covered: qindex/q conversions, qdelta, bits-per-mb, qindex
  search, rdmult/lambda, boost bits, correction factors, twopass worst
  quality, active worst quality.
- **G2 (l16, rate estimation + mode config):** `main_rdo.c` +
  `extract_rdo.ps1` + `svt_rdo_gen.c` + `rdo_shims.h` compile 33 verbatim
  extracts and emit `expected_rdo.txt` (5,111 cases). The test
  `src/l16_rdo/tests/test_rdo_golden.cpp` replays them. Covers the syntax
  rate, coefficient rate, MV cost, interintra/FI predicates, and the
  mode-config getters/setters.
- Both golden files are committed and regenerate byte-identically. The
  expected values come from compiled SVT C, not from the port. Each has a
  mutation proof (a port mutation makes the golden test fail).

### Mutation audit (the review's action 2)

- **M1 (l15 + l18):** 42 mutations run. 40 killed by the existing tests; 2
  survived and were fixed by strengthening the test:
  - `test_rc_updater.cpp`: the `> 110` gate was not exercised at exactly 110;
    a boundary fixture now pins `rc1Frame == 0` and `rcf 0.714`.
  - `test_rc3.cpp`: the chroma row bound was unchecked past row 19; row 20
    is now asserted `0xEE` on U and V.
  - One equivalence recorded (`rcClampIframeTargetSize` cap order; `min` is
    commutative).
- **M2 (l16 + l17):** 11 mutations run, 11 killed, 0 survived.
- Results: `tools/mutation_l15_l18.txt`, `tools/mutation_l16_l17.txt`.

## Measured state after the remediation (2026-11-15)

- **Coverage: 60.1%** (94,730 / 157,718 non-blank lines) - unchanged; the
  remediation added tests, not ported lines.
- **WIRED SHARE: 37.0%** (35,041 / 94,730 covered lines are in areas wired
  into the emission).
- **INDEPENDENCE: 12 of 107 test files** (11.2%) have a golden/committed
  oracle: 11 golden + 1 committed. 36 are runtime-parse, 59 self-authored.
- **Mutation: 71 of 107 test files** (66.4%) have captured mutation evidence;
  36 remain unknown.
- ctest 19/19 (301.26 s); GATE 427/427, 885,347 B, diff 0; nine artifacts
  untouched.

## What remains (named, not hidden)

1. **The line-share of golden-backed coverage is not computed.** The
   independence number is a TEST-FILE share, not a line share; a line share
   needs a per-slice mapping from test files to reference spans, which the
   repo does not yet carry. Do not quote the 11.2% as a line share.
2. **36 test files still have no mutation evidence.** The next mutation pass
   should cover them; the manifest names them.
3. **59 test files are self-authored.** The golden generator now covers the
   highest-risk pure surfaces (RC, rate estimation, mode config); the
   remaining self-authored files are mostly struct-carried drivers where a
   compiled-SVT golden needs a larger shim.
4. **The host-only areas (A3/A4/A8/A9/A10/A11/A12) are not wired.** Their
   coverage is ported surface, not encoder behavior. The WIRED SHARE makes
   this visible; it does not make the port production-ready.
5. **The conformance count did not move.** The campaign remains
   coverage-only; the nine artifacts are unchanged.

## The reporting rule from here

Quote the coverage number only with its two second numbers:

```
PORTABLE-C COVERAGE: 60.1%  (94,730 / 157,718)
WIRED SHARE: 37.0%  (35,041 / 94,730)
INDEPENDENCE: 12 of 107 test files have a golden/committed oracle
```

A coverage-only slice is progress in ported surface, not in verified
behavior. The paired conformance count remains the quality bar.
