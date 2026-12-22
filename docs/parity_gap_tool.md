# The parity-gap tool (parity_gap.ps1)

Plain-language guide to `tools/parity_gap.ps1`, the function-level gap
locator. CuSV1 is a 1:1 port of the pinned SVT-AV1 snapshot in
`third_party/SVT-AV1/`. This tool answers one question: **which parts of the
reference encoder have not been ported yet, function by function?**

It is the code-wise companion to the coverage percentage. Coverage tells you
how much of the reference's source lines are credited as ported; this tool
tells you which individual functions have no counterpart in our source. The
two are different instruments for different questions, and this page says
where each one's limits are.

## What it measures

The tool walks the pinned reference surface (the same surface the coverage
metric uses: the portable C algorithm files under `Source/Lib/Codec` and
`Source/Lib/C_DEFAULT`, minus the generated dispatch-table files) and extracts
every function definition in it. Then it looks for a matching function name in
our `src/` tree. Names rarely match exactly, because a port usually renames
things, so for each reference function the tool tries a small set of name
variants: the name as written, without a trailing `_c`, without the
`svt_aom_` / `svt_` / `aom_` prefixes, and the camelCase form of each (for
example `svt_aom_highbd_blend_a64_hmask_16bit_c` matches the ported
`highbdBlendA64Hmask16bit`).

A function with at least one matching variant is counted as **matched**. The
rest are **unmatched**. With `-Docs`, unmatched names are additionally checked
against the project's own docs: a name that appears on a line mentioning a
park or a wall is counted as **documented-parked** (the project has decided to
leave that function alone for a named reason); the remainder are simply
unclassified.

## What it does not measure

- **It cannot prove anything is missing.** A port that renamed a function,
  shortened its name, or built it by composing several other functions does
  not name-match, and shows up as unmatched. "Unmatched" means "no name match
  found - verify by hand". It is a lower bound on what is ported, never a
  verdict.
- **Capability-level gaps may not show up.** If a whole feature is absent as
  a set of dispatch entries rather than as named functions, the function list
  will not surface it. The coverage judgement layer is where those are
  recorded.
- **It does not judge.** The covered fractions in `tools/coverage_areas.txt`
  are hand-audited judgements (what a park or a composed equivalent is worth);
  this tool measures names. The two can legitimately disagree - a function can
  name-match while the judgement has not yet credited its lines, because the
  judgement is re-struck only at audits.
- **It is not a gate.** It is a standalone instrument, like the coverage
  metric. It never gates a commit.

## How to run it

From the repo root:

```powershell
powershell -File tools\parity_gap.ps1                # per-area summary + worst files
powershell -File tools\parity_gap.ps1 -Missing       # every unmatched function, with file and line
powershell -File tools\parity_gap.ps1 -Missing -FileFilter transforms   # narrow the list
powershell -File tools\parity_gap.ps1 -Docs          # + the documented-parked cross-check
powershell -File tools\parity_gap.ps1 -SelfTest      # the built-in checks
```

It reads the reference tree and `src/` only. It does not build anything and
does not run the encoder. A full run takes about half a minute.

## What the report shows

- **An input block first**: the reference pin, the areas-file hash, and the
  size of the `src/` index. A gap number is meaningless without these, so they
  are printed with every run.
- **A per-area table**: for each area (the same A1-A14 areas the coverage
  metric uses), how many reference functions exist, how many matched, how many
  are unmatched, and the match percentage.
- **The worst files** by unmatched count, so the biggest remaining work is
  visible at a glance. `-Missing` prints the full list; each entry is the
  reference file, the line, the function name, and the size of its body.
- **A limits block**, printed with every run, so a quoted number always carries
  its caveats.

## Built-in checks

`-SelfTest` runs eight constructed checks on a miniature reference tree: a
kept name matches, a camelCase rename matches, an absent function does not,
declaration-only lines are not counted as functions, an initializer is not
mistaken for a function, a multi-line signature is read correctly, and - the
important one - when the ported counterpart is deleted, the matcher flips to
"unmatched". The last check is a mutation: a tool that could not fail is
indistinguishable from a dead tool. All eight must pass, and the script exits
non-zero if any fails.

## Measured example (2026-12-22)

A full run with `-Docs` on this tree, measured 2026-12-22:

- 2,496 reference functions across 123 files (250 surface files).
- 1,938 name-matched (77.6%); 558 unmatched.
- Of the 558, 38 appear on a docs line mentioning a park or a wall
  (documented-parked); the other 520 are unclassified and need a by-hand look
  before anyone calls them missing.
- Elapsed: about 30 seconds.
- Self-test: 8 of 8 pass. A mutated copy of the matcher (forced to always
  claim a match) fails exactly the two checks that should fail, and exits
  non-zero.

Spot-checks done the same day: `write_inter_segment_id` is unmatched, which
agrees with the gap itemization that lists it as an unported emitter;
`full_loop_core` is matched, because the port does carry `fullLoopCore` -
the older record that called it unported is the judgement layer being stale,
not the tool being wrong.

## Related tools

- `tools/coverage.ps1` - the line-share coverage metric (the judgement layer;
  areas file `tools/coverage_areas.txt`).
- `tools/verify_decode4.ps1` - decoder acceptance and content-1:1 against the
  committed reconstructions (correctness, not coverage).
- `tools/conformance_matrix.ps1` - the automated decode-gate matrix.
- `tools/bench_matrix/av1_bench_matrix` - where encode time goes (see
  [benchmark_tool.md](benchmark_tool.md)).