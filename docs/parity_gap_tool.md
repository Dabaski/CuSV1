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
`svt_aom_` / `svt_av1_` / `svt_` / `aom_` / `av1_` prefixes, and the
camelCase form of each (for example `svt_aom_highbd_blend_a64_hmask_16bit_c`
matches the ported `highbdBlendA64Hmask16bit`, and
`svt_av1_warp_affine_c` matches `warpAffineC`).

A function with at least one matching variant is counted as **matched by
name**. But "matching" is strict: a variant only counts when it appears in
`src/` as a *definition* - a function body actually follows it. Comments,
declarations and call sites are stripped or excluded, because none of them
prove the port implements the function. (A looser rule that counted any
`name(` token inflated the matched count by about 485 functions: this
codebase cites reference names heavily in comments, and a citation is not a
port.) The rest are **unmatched** - but that is not the end of the story. The
tool then runs two more evidence passes over the unmatched set, so an unmatched
function is classified into one of four tiers rather than dumped into a single
"verify by hand" pile.

## Evidence tiers

Every unmatched function ends up in exactly one of these tiers, in this
priority:

1. **content-evidenced** - no name match, but the function's *signature
   constants* (hex literals, or integers of 1000 or more) appear in `src/`.
   Two or more of them turning up is treated as positive evidence that the
   function was ported under a different name. Evidence of presence, not proof.
2. **documented-parked** (needs `-Docs`) - no content evidence, but the
   function's name appears on a line of the project's own records (`docs/*.md`,
   the `coverage_areas.txt` rationales, the gap itemizations) that mentions a
   park, a wall, "not landed", "unported", or "absent". The project has
   explicitly decided to leave it alone.
3. **unclassified** - no name match, no content evidence, no ledger mention.
   This is the strongest static claim the tool can make: *no evidence found*.
   It is **not** "proven missing".

(Functions that name-match are not in the unmatched set at all; they are the
"matched" count in the table.)

**Why "proven missing" is impossible.** A port is free to inline a reference
function, rename it, restructure it, or fold it into a neighbour under any name
with any constants. So no search of the source can ever prove a function is
absent - that is undecidable, not a tool weakness. The tiers can only gather
evidence of *presence*; the residual tier means "nothing found", the honest
maximum short of proof.

One limitation worth naming: the documented-parked tier matches *exact function
names* (or mechanical candidates) on ledger lines. Records sometimes park a
whole *family* by description - "N2/N4 named-parked", "the highbd wrappers" -
without naming each function. Those individual functions stay
**unclassified** even though the areas rationale parks them by family. A human
reading the areas file knows; the tool, refusing to guess, does not.

## What it does not measure

- **It cannot prove anything is missing.** See "Evidence tiers" above: the tool
  gathers evidence of presence (name, signature constants, ledger), but absence
  is undecidable by source search. "Unclassified" means "no evidence found",
  never "absent". A renamed, shortened, or composed-equivalent port can land in
  any unmatched tier.
- **The reference extractor is brace-tracking, not a full C parser.** A major
  leak was fixed on 2026-12-22: an `#ifdef`/`#else` duplicated definition (one
  `{` per branch sharing one `}`) leaked +1 brace depth and blinded the
  detector for the rest of the file - `write_modes_b` (entropy_coding.c:4932)
  was invisible in every earlier version. The fix recovered 146 functions
  (baseline 2,496 -> 2,642). Residual limits: conditions other than `#if 0`
  are assumed taken (first branch counted), and braces inside string/char
  literals are not modeled, so the baseline is still a lower bound, not a
  proven-complete count.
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
powershell -File tools\parity_gap.ps1 -Docs          # + classify the unmatched set against the park/wall ledger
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
- **An evidence-tier block** for the unmatched set: how many are
  content-evidenced, how many documented-parked (with `-Docs`), and how many
  are unclassified. `-Missing` tags each function with its tier (`[content]`,
  `[parked]`, `[unclassified]`).
- **The worst files** by unmatched count, so the biggest remaining work is
  visible at a glance. `-Missing` prints the full list; each entry is the
  reference file, the line, the function name, and the size of its body.
- **A limits block**, printed with every run, so a quoted number always carries
  its caveats.

## Built-in checks

`-SelfTest` runs seventeen constructed checks on a miniature reference tree: a
kept name matches, a camelCase rename matches, an absent function does not,
declaration-only lines are not counted as functions, an initializer is not
mistaken for a function, a multi-line signature is read correctly, a
non-name-matched function whose constants appear in `src/` is upgraded to
content-evidenced, one whose constants are absent stays unevidenced, a
**commented-out definition in `src/` is not counted**, a **call site is not
counted**, a **bare declaration is not counted**, a **one-line reference
definition is extracted**, a **`const`-qualified method is matched**, an
**`#ifdef`/`#else` duplicated definition is extracted once and does not blind
the rest of the file**, and - the important one - when the ported counterpart
is deleted, the matcher flips to "unmatched". The last check is a mutation: a
tool that could not fail is indistinguishable from a dead tool. All seventeen
must pass, and the script exits non-zero if any fails. Mutation demos confirm
the checks discriminate: forcing the name matcher to always claim a match fails
the absent-function and mutation checks; forcing the content tier never to fire
fails the content-evidence check; disabling comment-stripping fails the comment
check; disabling the definition filter fails the call-site and declaration
checks; disabling the preprocessor-aware brace counting fails the
duplicate-definition check.

## Measured example (2026-12-22, after the accuracy + extractor fixes)

A full run with `-Docs` on this tree, measured 2026-12-22:

- 2,642 reference functions across 124 files (250 surface files).
- 1,551 name-matched (58.7%); 1,091 unmatched.
- Of the 1,091 unmatched: 18 content-evidenced, 191 documented-parked, and 882
  unclassified (no evidence found - not "proven missing").
- Elapsed: about 47 seconds.
- Self-test: 17 of 17 pass (see the mutation demos above).

**About the number.** Two fixes moved it on 2026-12-22. First, matching was
tightened to definitions-only: a looser rule that counted any `name(` token
(comments, call sites, declarations included) had reported 77.6%; that removed
about 485 false matches. Second, the reference extractor was made
preprocessor-aware: an `#ifdef`/`#else` duplicated definition was leaking brace
depth and blinding the detector for the rest of each affected file, hiding 146
functions (baseline 2,496 -> 2,642). The result is 58.7% - still a lower bound,
because renamed and composed ports do not name-match.

**2026-12-23 re-measurement (same command, this tree):** 2,642 reference
functions / 124 files / 250 surface files; **1,578 name-matched (59.7%)**;
**1,064 unmatched** (18 content-evidenced, 176 documented-parked, 870 unclassified);
src index 459 files / 4,615 function-like identifiers / 5,374 constant literals;
elapsed 46.2 s; areas file 102,812 B sha256:9CA03F18E4D42961. The 1,551 /
58.7% / 1,091 figures above are the 2026-12-22 record and are now superseded
(the tree gained src files since, e.g. sig_deriv + emission_atomic).

**2026-12-25 re-measurement (same command, this tree):** 2,642 reference
functions / 124 files / 250 surface files; **1,618 name-matched (61.2%)**;
**1,024 unmatched** (17 content-evidenced, 855 unclassified); src index
493 files / 4,833 function-like identifiers / 5,376 constant literals;
elapsed ~52 s; areas file 102,812 B sha256:9CA03F18E4D42961. The tree gained
the A4 full-RD family (product_coding_loop, all spans) + A3 global-motion
family (fast9, mi-map, gm_pre_processor) between the 2026-12-23 and
2026-12-25 measurements; the 1,578 / 59.7% figures above are the 2026-12-23
record and are now superseded.

Spot-checks done the same day: `full_loop_core` is matched, because the port
does carry `fullLoopCore` - the older record that called it unported is the
judgement layer being stale, not the tool being wrong. `write_modes_b`
(entropy_coding.c:4932) is the extractor fix made concrete: it was invisible in
every earlier version (the brace tracker lost sync at an `#ifdef`/`#else` pair
~3,400 lines above it); it is now extracted and lands in the unmatched set as
*unclassified* - correctly, since the port carries a composed equivalent, not a
same-name function. The N2/N4 and `highbd_inv_txfm_add_*` transform families
show as *unclassified* even though the areas rationale parks them by family -
the exact example of the family-mention limitation above.

(An earlier version of this example cited `write_inter_segment_id` as an
unmatched spot-check. It did not appear in the tool output at the time; the
extractor leak this fix addresses is the most likely cause.)

## Related tools

- `tools/coverage.ps1` - the line-share coverage metric (the judgement layer;
  areas file `tools/coverage_areas.txt`).
- `tools/verify_decode4.ps1` - decoder acceptance and content-1:1 against the
  committed reconstructions (correctness, not coverage).
- `tools/conformance_matrix.ps1` - the automated decode-gate matrix.
- `tools/bench_matrix/av1_bench_matrix` - where encode time goes (see
  [benchmark_tool.md](benchmark_tool.md)).
