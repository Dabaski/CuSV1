 AGENTS.md

## Project identity and strategy - READ THIS BEFORE ANY WORK

CuSV1 is a bit-exact, 1:1 software port of the pinned vendored SVT-AV1
reference (third_party/SVT-AV1, commit fd116158), accelerated over CUDA. Its
purpose is to be a real SOFTWARE AV1 encoder that runs on CUDA - including
older GPUs the codec vendors never gave software AV1-encode support. The owner
built this because software encode support for these codecs over CUDA was
withheld from older hardware. The encoder itself is the point; any particular
use for it (live streaming or otherwise) is secondary.

THE STRATEGY IS CORRECTNESS FIRST, OPTIMIZATIONS LATER. This is deliberate and
is the single most important thing to understand before touching this code:

1. Phase 1 (NOW): bit-exact parity with the reference. Every slice is verified
   against the reference (goldens, decode gates, mutation checks). Speed is NOT
   a goal in this phase. This is a synchronous, quality-mode, correctness-first
   build, so it is SLOW - and that slowness is EXPECTED, not a defect.
2. Phase 2 (LATER): optimization - pipelining, batching, removing the
   per-launch sync, faster kernels. This is where real-time/throughput would
   come from. It is gated behind correctness, because you cannot optimize
   something that is not yet correct.

DO NOT MISREAD THE CURRENT SLOWNESS AS A DEAD END. If you catch yourself
thinking "this encoder cannot stream in real time, so what is the point," that
is the wrong conclusion, and it is NOT a reason to refuse, stall, or redesign
the work. The point of the project is the correct software AV1 encoder itself.
Real-time throughput is a later-phase possibility, not the current gate, and
was never the definition of done. Build the bit-exact encoder first;
optimizations (and any real-time use) come after.

## Prime directive: incremental TDD only (Uncle Bob's Three Laws)

You do not write a feature, function, or file in one pass. You follow Robert C.
Martin's Three Laws of TDD as a **nano-cycle** -" run on almost a second-by-second
basis, not test-file-by-test-file:

1. You may not write production code until you have written a failing test.
2. You may not write more of a test than is sufficient to fail -" and a
   compilation/syntax error counts as a failure.
3. You may not write more production code than is sufficient to pass the one
   currently failing test.
These are training wheels, not superstition -" the point isn't the literal
order of test-vs-code, it's staying in small, always-verified steps instead of
writing a pile of code and hoping it's right. Treat "one behavior" as far
smaller than a feature: often one assertion, sometimes just enough to fail to
compile. If you can split a step into two smaller ones, split it.

**Never write implementation code before there is a failing test that requires it.**
**Never write more test than is needed to fail (including "fails to compile").**
**Never write more implementation than the minimum needed to pass the current test.**

## The loop (repeat constantly -" this is a nano-cycle, not a per-feature cycle)

1. **Pick the smallest next slice.** Smaller than you think. One assertion,
   or one line that won't even compile yet. Not "handle the whole function" -"
   just the next tiny fact about its behavior.
2. **RED -" write just enough test to fail.**
   - Write only the test. Do not touch implementation files in this step.
   - Stop as soon as it fails or fails to compile -" do not pre-write further
     assertions "while you're in there."
3. **Run the test suite and confirm it fails.**
   - Actually run it. Do not assume it fails -" show the failure or compiler output.
   - A compile error is a valid, expected RED state -" treat it as step 2's
     natural first failure, then move straight to step 4 to make it compile
     and fail correctly, or pass, whichever comes first.
   - If it passes immediately with zero new code, the test is wrong or
     redundant -" fix the test, don't touch implementation.
4. **GREEN -" write the minimum code to pass.**
   - Minimum literally means minimum: hardcode a return value if that's all
     the current test demands. Generalization comes later, driven by a test
     that forces it -" not written speculatively now.
   - No extra abstraction, no handling of cases you haven't written a test for yet.
5. **Run the full test suite and confirm everything passes.**
   - Not just the new test -" the whole suite. Regressions count as failure.
   - Do not stack new increments on top of a red suite.
6. **REFACTOR (only on green, and only here do you step back from the Three Laws).**
   - Clean up naming, remove duplication, generalize hardcoded values into
     real logic if the accumulated tests now justify it -" behavior must not change.
   - Rerun the full suite after refactoring. Must stay green before continuing.
7. **Report status, then go back to step 1.**
   - One line: what tiny slice was added, test name, pass/fail state.
   - Do not batch multiple loop iterations into a single summary -" report each one.
## Hard rules

- **RED evidence is mandatory in every slice report**: the failing doctest
  line (or compile error) is shown before GREEN. Refactor-only slices declare
  themselves and show green-before/green-after instead. A test that passes on
  first build must be proven discriminating (mutation check) or it counts as
  a skipped RED.
- **Commit messages carry measured values only** - register counts, SADs,
  MSEs quoted in a commit message come from an actual run, never from
  memory or estimation.
- **NEVER make a performance change without a before/after bench
  measurement** (tools/bench -> av1_bench, same config, both numbers in the
  commit message). A perf claim without paired bench lines is not done.
- **Citation rule: existence / negative-existence claims are grep-verified
  against the tree before being written.** Never cite a symbol as missing
  (or present) without checking; precedent: the HK1 l5 citation edit wrongly
  dropped compute8x8_sad_kernel_c as nonexistent (it exists at
  motion_estimation.c:71) and had to be fixed forward in L0.
  - **Citation rule: file:line citations into src/ or tools/ are re-verified
    by `tools/cite_check.ps1`, not by memory.** Those files move with every
    commit, so a line number written three commits ago is a guess. The script
    extracts every `file.ext:NNN` from the tracked markdown, resolves the path,
    and prints the ACTUAL bytes at that line for a claim-vs-content diff. It is
    a doc audit, NOT a build input and NOT a GATE line. **Regenerate the
    figures below with `powershell -File tools\cite_check.ps1` - they are
    instrument output, not a claim, and no commit hash is quoted here because
    a number measured on a working tree cannot name the commit that the edit
    producing it will create. As measured 2026-09-28:
    363 citations, 352 resolved in-tree, **0 out-of-range**, 11 unresolvable
    (the AV1 spec markdown plus three dav1d decoder internals, which are not
    vendored - check those against the external checkouts by hand). The script
    prints the scanned doc set's size and a content hash WITH every count, so a
    disagreement about the total is settled by the doc-set identity rather
    than by argument: a citation count is a function of the doc set, and the
    doc set moves whenever any tracked doc is edited. **The out-of-range count
    went 1 -> 0 because the audit's own finding was applied**: the single
    out-of-range claim was a bare `CMakeLists.txt` line reference in
    `tools/golden_gen/README.md` meaning SVT-AV1's OWN build options
    (the MINIMAL_BUILD / RTC_BUILD definitions, lines 53 and 86), which
    resolved against the 39-line ROOT `CMakeLists.txt` instead. It is now
    qualified as SVT-AV1's, and the resolver matches a cited partial path on
    its SUFFIX rather than its bare basename, so a partial prefix can no
    longer land on an unrelated file. The failure mode the rule exists to
    catch is real and was live: `docs/cs5c_deltas.md` had 15 wrong
    `transform.cpp` line numbers because `transform.cpp` grew by ~700 lines
    after that doc was written.
- **REFERENCE PINNING**: the project's 1:1 reference is the VENDORED SVT-AV1
  snapshot in `third_party/SVT-AV1/` - upstream commit
  `fd116158a00986d923db8a1fdddd0dbd5fd0e240` (2026-08-15), a post-v4.2.0
  master snapshot (CHANGELOG 4.2.0, 2026-07-14) that is NOT byte-identical to
  the official v4.2.0 tag, and upstream master has diverged further. The
  vendored tree is pinned and is
  NOT to be updated without a court order (updating it would invalidate
  every golden and provenance citation). The north star is therefore
  "bit-exact 1:1 with the pinned vendored SVT-AV1 reference".
- **Goldens come from tools/golden_gen** (committed generator), cited with
  generator line + SVT provenance. Hand-traces are commentary, never
  expected values.
- **Deviations and limitations are named in the slice report**, never
  silent.
- **Range conditions are enumerated, never spot-checked** (audit rule, R-series):
  any mode/size/index range in a port (e.g. `isDr = m >= 1 && m <= 8`) must be
  checked against the reference for EVERY value it admits, not just the ones
  the current tests exercise. Precedent: B6's predict_block_8x8 shipped with
  H_PRED (m==2) inside the dr range - acute bug caught in QW3, latent V/H
  angleDelta divergence caught in the QW audit; both were invisible to the
  spot-checked subset of modes.
- **ASCII-only authoring: never write em-dashes or ANY non-ASCII characters
  in source, docs, commit messages, or reports.** Use "-" or "->" instead.
  Non-ASCII bytes are the mojibake class: PowerShell's default-encoding
  writes (Set-Content without -Encoding utf8) have corrupted this repo's
  files three times (Q1 comment lines, the todo.md incident, the CS0
  insert). The Edit tool is safe; byte-level writes must be explicit UTF-8.
  Legacy non-ASCII already in tracked files is repair-on-touch, not urgent.


- **A slice's test and its implementation land in the SAME commit, and the
  suite is GREEN at commit time. There are no red commits and no
  test-only commits.** This line replaced "Do not write test and
  implementation in the same edit/commit", which was the opposite rule and
  which the practice had already abandoned for a dozen slices. The reason
  it had to be abandoned rather than obeyed: a test-only commit is a RED
  tree, and this repo's rule for a commit is that the full suite is green
  at commit time, so the two rules are jointly unsatisfiable and the
  practice silently picked one. Keep the sequence, drop the separate
  commit: write the test, run it and capture the failing output, write the
  implementation, re-run the FULL suite, then commit both together.
- **The RED evidence does not live in the tree, it lives in the commit
  message.** The test, the failing output that motivated the code, the
  pass after, and the full-suite result are all quoted in the message
  because the tree at that commit can only ever show the green state. A
  slice with no RED evidence in its message is incomplete, even if its
  tree is green. Precedent for why the distinction matters: the frozen
  `cs7_prefix_baseline.inc` had to record the pre-fix bytes somewhere,
  because after the fix landed nothing in the repo could show them.
  **PROVENANCE of these two rules, since they arrived by accident and a
  reader deserves to know that.** They are on disk at `AGENTS.md:131-149`
  and they have no commit of their own. They were the court author's
  uncommitted edit when this file was staged for `c6836e6` - a commit
  titled for the throwaway's retirement, which is a different subject
  entirely - and they were swept in with it, so the commit that carries
  them says nothing about them. Measured, not inferred: `git log -S` for
  "There are no red commits" over `AGENTS.md` returns `c6836e6` and
  nothing else, and that commit's own diff carries these paragraphs
  verbatim. **The two rules above replaced the OPPOSITE rule** - "Do not
  write test and implementation in the same edit/commit" - which the
  practice had already stopped obeying for about a dozen slices, and
  which was jointly unsatisfiable with this file's own commit rule: a
  test-only commit is a red tree, and a commit requires a green suite.
  Two rules, each individually reasonable, cannot both be honoured, and
  the practice resolved it silently by picking one. Recording the
  replacement is the point; the accident of the carrier is noted only so
  the next reader does not go looking for a commit that is not there.
- Do not write a test you already know will pass -" if it passes on first run
  without new code, you skipped ahead or the test is too weak.
- Do not write more than one new assertion at a time. If two things need
  testing, that's two trips through the loop, not one.
- Do not generalize ahead of the tests. Hardcoded/special-cased GREEN code is
  correct and expected early on -" let a future failing test force the
  generalization, don't anticipate it.
- If a task looks big, your first job is to decompose it into an ordered list
  of small slices before writing any test. Show that list before starting the loop.
- If you get stuck failing the same test after a couple of honest attempts,
  stop and explain what you're seeing rather than guessing repeatedly.

## Documentation: keep it readable for the average person

Docs come in two classes, and the rule for each is different. Classifying the
file is the FIRST step of every doc edit, before a single word is written.

- **Readable docs** are written for a person who is not a codec expert:
  `README.md` (the front door), `docs/index.md` (the map), the "At a glance"
  intro of `docs/project_status.md`, and `docs/development.md` (the how-to).
  Plain language, short sentences, every term of art explained the first time
  it appears. A reader who has never heard of AV1, SVT-AV1 or CUDA must be
  able to finish the README and know what this project is, why it exists,
  where it stands, and how to build it.
- **Record docs** are evidence: `docs/provenance.md`, `docs/todo.md`, the
  dated design/close/reset records, `docs/decode_conformance.md`, the
  conformance matrix, and the "Verified milestones" record below the intro of
  `docs/project_status.md`. They are precise, measured, citation-heavy, and
  NOT required to read like prose. Never rewrite a record into polished prose
  and never strip its measured values - the density IS the function. Records
  are fixed forward (a wrong number is corrected in place, correction named),
  never quietly regenerated.

Hard rules for readable docs:

- **No walls of hashes, sha fragments or byte counts in the README.** Those
  numbers belong in the status and record docs. The README carries a handful
  of dated, verified headline numbers and links to the rest. Precedent: the
  pre-2026-12-21 README was a 228-line run-on in which nearly every clause
  carried a commit hash or a byte count; no reader outside the author could
  extract what the project was. The 2026-12-21 rewrite (README, new
  `docs/index.md`, the `project_status.md` "At a glance" intro) is the model:
  honest status in plain language, detail moved to where it is citable.
- **Every number in a readable doc is measured against the tree before it is
  written, and dated.** Same discipline as the commit-message rule: counts,
  test targets, artifact counts and matrix verdicts come from an actual check
  (`git ls-files`, the CMakeLists, the generated matrix doc), never from
  memory or from the previous version of the same doc. Precedent: the
  pre-2026-12-21 docs carried numbers that had been accurate when written
  and were stale by the cleanup date - the README said "36 .obu + 24 raw"
  where the tree holds 37 + 25, and a "61/61" matrix where the latest run
  is 70/70; `project_status.md` said "20 CTest targets" where the count is
  now 21. Nothing re-measures a doc, so a number written once is wrong the
  first time the tree moves: a stale number is worse than no number, because
  it reads as current.
- **Honesty is not negotiable.** A readable doc must say what the project is
  NOT: not production-ready, slow by design (correctness first, speed is a
  later phase), and coverage is a progress measure, not a completion measure.
  Cleanup must never become hype, and "experimental" must never disappear.
- **`docs/index.md` is the map and is updated in the SAME edit as the doc it
  describes.** Every tracked doc gets exactly one one-line description there.
  A new doc without an index line is an orphan; a deleted doc with an index
  line is a broken link.
- **Avoid `file:line` citations in readable docs.** That is the citation
  rule's domain and the line numbers go stale with every commit; put
  provenance in `docs/provenance.md` and the record docs, and keep readable
  docs to file names and links. `tools/cite_check.ps1` audits the whole
  tracked doc set (readable docs included), so a citation added in a README
  is a citation that will be audited - run it after any edit that adds,
  removes or moves one.
- **Fix-on-touch:** while editing any doc, a stale number, a broken link or a
  wrong claim found in that same doc is corrected forward in the same edit,
  and named in the slice report. This matches the repo's standing "fixed
  forward, never silent" practice.
- **ASCII-only applies to docs doubly** (see Hard rules): docs are the most
  read surface in the repo, and the mojibake class has corrupted this repo's
  files three times.

The procedure for any doc edit, in order:

1. Classify the file: readable doc or record doc.
2. Readable doc: verify every number you state or leave against the tree;
   keep the plain-language register; update `docs/index.md` if the doc set
   changed; fix forward anything stale you find in the same file.
3. Record doc: fix forward only; keep the measured values; never restyle.
4. Before finishing: ASCII-check what you wrote, and run
   `tools/cite_check.ps1` if citations moved.

## Parallel-work protocol

- Each agent works ONLY its assigned partition (directories named in the
  assignment). Any file outside it requires a court order first.
- The GATE (`tools/golden_gen`) and `expected_primitives.txt` are SHARED
  infrastructure: generator additions are serialized - one agent's gate-line
  additions per commit, rebase before adding; never edit
  `expected_primitives.txt` concurrently. Coordinate via the user.
- Every commit: full 7/7 suite green + GATE diff 0 (per AGENTS.md).
  If the suite is red at your commit time because the OTHER agent's WIP broke
  it, halt and report - do not fix another partition.
- Commit cadence unchanged: one slice = one commit, RED evidence, measured
  values, citation rule.
- Branch strategy: both agents commit to master sequentially through the user
  (small slices make rebasing trivial); no force-push.

## Test command

Determine the project's test command before starting work. Check, in order:

1. `package.json` -' `npm test`, `npm run test`, or `yarn test` / `pnpm test`
2. `Cargo.toml` -' `cargo test` (optionally `cargo test -p <crate>` for workspace members)
3. `pyproject.toml` / `setup.py` / `pytest.ini` -' `pytest`
4. `go.mod` -' `go test ./...`
5. `CMakeLists.txt` / `Makefile` -' `ctest` or `make test`
6. `*.csproj` / `*.sln` -' `dotnet test`
7. A custom script documented in the repo's README or CI config
If no test runner exists yet, the first task is to add the minimal test
harness for the language/framework in use -" itself done via the nano-cycle
(the first test: "the test runner can run a trivial passing test").

Run the full suite with whatever command applies. Run a single test by name
or file when iterating on one RED/GREEN step, then always re-run the full
suite before moving on.

### This project's actual commands (step 5 applies: CMake + ctest)

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release              # 19 targets; expect 19/19
ctest --test-dir build -C Release -R l4_intra  # one layer
```

The **GATE** is separate from ctest and is also separate from the coverage
metric: build the generator and diff it against the committed
`tools/golden_gen/expected_primitives.txt`.

```
cmake --build build --config Release --target golden_primitives
# THE REDIRECTION IS PART OF THE GATE. `1> out.txt` in Windows PowerShell
# 5.1 writes UTF-16LE WITH A BOM, so out.txt measures 1,770,750 B against a
# committed 884,953 B file and a byte comparison reports a ~886 KB difference
# on a PASSING tree. Do not "fix" that by regenerating the file.
$o = & "build\tools\golden_gen\Release\golden_primitives.exe" 2>$null
[IO.File]::WriteAllText("out.txt", (($o | Out-String) -replace "`r",""),
                        (New-Object Text.UTF8Encoding $false))
# out.txt must now be 920,805 B (the 2026-12-17 a4c gate size; it was 903,164 B
# before the a4c 2x2 lines, 886,881 B before a4b, 885,347 B before a4a) and
# byte-identical to expected_primitives.txt
Compare-Object (Get-Content tools\golden_gen\expected_primitives.txt) `
                  (Get-Content out.txt)     # must print nothing
```

**THE `1>` TRAP, measured 2026-09-28, because it is the highest-value
defect found in this arc and it is SILENT.** Three byte counts for one
passing run of the same binary: `1>` gives **1,770,750 B**, an ASCII pipe
gives **885,374 B**, and the committed file is **884,953 B**. The first is
UTF-16LE (`FF FE 63 00` = BOM then `'c'`), the second is ASCII but still
CRLF-terminated, and the third is ASCII + LF. The ASCII-vs-LF gap is exactly
**421 bytes = the line count**, which is the tell. The `1>` route is not
merely imprecise: it CANNOT match, so every run reports the gate as failed,
and the intuitive response - regenerate `expected_primitives.txt` - converts
a reporting bug into a corrupted golden that the real gate then ratifies.

Three other instruments, none of which gate a commit:
  `tools/verify_decode4.ps1` (decoder acceptance + content-1:1, real decoders),
  `tools/coverage.ps1` (the progress metric, below), and
  `tools/cite_check.ps1` (the doc citation audit). A fourth,
  `tools/doc_audit.ps1`, audits NUMERIC claims in prose; it is ADVISORY ONLY,
  always exits 0, and is deliberately wired into nothing. **It HAD a
  three-condition blind spot on the gate byte count, since FIXED in `32b2c57`;
  the mechanism is recorded here because the reasoning behind it is the
  transferable part.** The check could not fire on any of the four wrong gate
  figures this tree carried, because it needed THREE conditions on the same
  line and no stale site met all three:
  1. the line names the gate file (`expected_primitives` and friends) - its
     context guard is narrower than its own `$gateCtx`, deliberately, because
     the bare word "gate" is too loose;
  2. the unit is the abbreviation `B` - the regex ended `\s*B\b`, which the
     word "bytes" does not satisfy;
  3. **the figure is punctuated the way the regex expects** - the comma branch
     was `{2,3}` comma-groups, so a ONE-comma figure like `884,953 B` never
     matched at all, and only the unpunctuated `\d{6,9}` branch or a
     three-group figure like `1,770,750 B` did.
  Condition 3 is the sharpest of the three, because it means **this file's
  own gate figure was invisible to the check guarding it** - `884,953 B` is
  one comma, and the check could only see `884980 B`. `32b2c57` widened the
  branch to `{1,3}` and the unit to `B\b|bytes?\b`, and added a `-SelfTest`
  that PASSES 4/4 (cases A-D, including the `out.txt` UTF-16 case that must
  NOT be flagged), plus a live tree scan that now finds 6 gate candidates
  where the pre-fix scan found 4. Verified 2026-09-29.

  **PROVENANCE, corrected, because the first version of this paragraph was
  wrong in a way that is worth recording.** It said "measured at `db83ea2`",
  and a later reader took that to mean the instrument had been introduced or
  broken there. It had not. `db83ea2` touches exactly three files -
  `AGENTS.md`, `docs/decode_conformance.md`, `docs/todo.md` - and no tools
  file, which is true. But `tools/doc_audit.ps1` was **already in the tree at
  `db83ea2`**: it was created at `b246d44`, and
  `git merge-base --is-ancestor b246d44 db83ea2` succeeds. The original
  paragraph was also self-invalidating, because its worked example cited
  `AGENTS.md` line 211 as a spelled-out-"bytes" case, and `db83ea2` had
  already corrected that very line to `884,953 bytes` - the doc was citing
  evidence it had itself just repaired. The measurement underneath was real:
  the tool WAS run at `db83ea2` and DID report 0 mismatches over a tree
  holding four wrong gate figures, and that output is quoted in that commit's
  own message. The error was the provenance, never the number.
  **THE LESSON, and it is about direction of inference: a claim about what a
  commit contains is a claim to be MEASURED, never inferred from which agent
  was working on what.** The specific trap here is an inference that runs
  BACKWARDS - "this file has one commit, therefore it did not exist at the
  later commit" is false, because a file created at commit X exists at every
  commit after X. The correct reading of "exactly one commit" was "it has
  existed unchanged since it was created", which is what made the measurement
  at `db83ea2` valid in the first place. Two independent readers (a briefing
  and the fix commit's own message) made that inverted inference in the same
  direction on the same fact, which is the strongest argument in this arc
  for checking the tree instead of reasoning about it: the claim was specific,
  plausible and checkable, and no amount of careful reading would have
  produced it without asking git.

  **THE PATTERN IS THE FINDING, NOT THE FIX: conditions that each look merely
  NARROW, rather than a broken conjunction, observed THREE times in one arc.**
  - `bcf16_modes` colon-vs-space: a parser written for the ecs4 shape
    mis-reads bcf16 twice over, the colon and the three-per-leaf arity.
  - the `1>` UTF-16 redirect: a command that cannot match, whose naive fix
    corrupts the golden it is meant to verify.
  - the gate byte check above: three jointly necessary conditions, one of
    which made this file's own figure invisible to it.
  **And a FOURTH, which is the same shape with a destructive edge:** a `rm`
    aimed at a briefed path that does not exist. `%TEMP%\opencode\dav1d_td4`
    was the briefed path for the throwaway dav1d tree; the tree is actually at
    `%TEMP%\dav1d_td4`, one level up. The delete would have removed nothing,
    returned success, and reported the tree gone - indistinguishable from a
    real delete by its output. **All four share one property: the failure
    mode is to look like success.** The `1>` redirect produced a file that
    could not match and made a passing tree report as failing; the gate regex
    was narrow enough to make a wrong tree report as clean; the `bcf16`
    parser mis-read a shape it was not written for; and a wrong-path delete
    reports a removal that never happened. **Treat "looks like it worked" as
    the review question, not "looks like it failed"** - a visible failure is
    the safe case, and the dangerous ones are the ones whose output agrees
    with what you hoped. The escape is identical in each: measure the SUBJECT,
    not the exit code.
  Treat "looks a bit narrow" as a REVIEW QUESTION rather than a reassurance,
  and prefer a check whose coverage you can demonstrate - `cite_check.ps1`
  prints the doc-set hash, `coverage.ps1` prints the areas-file hash and the
  reference pin, and `doc_audit.ps1` now carries a self-test - to one whose
  silence reads as health. A stale instrument and a clean tree look
  identical, which is why a self-test is the only thing that distinguishes
  them.

### Last measured state (2026-12-17, the full-parity program start)

Quote these numbers only with their date; they are re-measured, not permanent.
The active goal is a full-parity, bit-exact, production-ready encoder
(docs/todo.md USER DIRECTION (2026-12-17); docs/production_program_2026-12-17.md).
The 2026-12-10 "goal ACHIEVED under interpretation (a)" is withdrawn as a
completion claim: it described the coverage campaign at its ratified wall
ceiling, not a working encoder.

- **Reference-line coverage: 74.4% = 111,418 / 149,812** (pre-ruler
  111,418 / 157,718 = 70.6%), re-measured 2026-12-17 after the A2 pass-3
  reset (A2 0.9195 -> 0.80017; total -415) and the A5/A7 pass-4 reset
  (A5 0.9239 -> 0.77411, 7,816 -> 6,549; A7 0.6929 -> 0.53412, 995 -> 767;
  total -1,495; areas file 102,553 B sha256:1AAE9CAFC551A5C9). **WALL-INCLUSIVE
  reference-line coverage; NOT a completion measure.** Gap 38,394 = 14,399
  identified unported (2,164 wall + **12,235 portable, parity-required**:
  A4 full-RD 8,595, A3 searched-ME 2,003, A5 emission drivers 1,637) + 5,337
  header/non-body residual + 18,658 other itemized wall/park story; no
  wall-excluded denominator exists in coverage.ps1, so "all portable C ported
  1:1" is not independently reproducible. See
  docs/coverage_rebaseline_2026-12-17.md, docs/coverage_reset2_2026-12-17.md,
  docs/gap_itemization_2026-12-17.md.
- **WIRED SHARE 44.2%** (49,240 / 111,418); **INDEPENDENCE 19 of 114** test
  files with a golden/committed oracle (mutation-audited 114/114; 52.5%
  estimated line-share independence as of the 2026-11-15 remediation).
- **ctest: 21/21 passed, 0 failed, 382.29 s at P4-9 7f88cd6 (2026-12-18; Lead full run; author's clean run 378.26 s; fixup e0c4edc author 379.78 s)**
  (21/21 @ 381.10 s at P4-4 5649b5a; 21/21 @ 382.57 s at P4-6 F1 4c8d63b; 21/21 @ 382.22 s at P4-6 F0 8e85786; 21/21 @ 383.69 s at P4-3c 6f7fde0; 21/21 @ 382.52 s at P4-3b 63f6f4f; 21/21 @ 379.31 s at P4-3b 68a919d; 21/21 @ 376.93 s at P4-3b 03c417d; 21/21 @ 377.44 s at P4-3 tail fbd3866; 21/21 @ 385.02 s at P4-3 4d79008; 21/21 @ 386.87 s at P4-2 b13fa88;
  21/21 @ 379.86 s at P4-11 4ccbca6;
  21/21 @ 379.94 s at P4-8 58afb59; 20/20 @ 376.43 s at P3-10 8a5fcc3;
  20/20 @ 376.53 s at P3-9b 016b5d7;
  (measured 2026-12-17 at 8ffa80f: 382.98 s;
  earlier runs this day: 399.2 s at b702e2e, 380.36 s at d30b405, 386.81 s at
  fb556f1, 387.69 s at 0759629, 398.47 s at 1a8579e, 398.00 s at bd6bc12;
  388.65 s at 87ab7cf, 373.21 s at 5b0cf6a, 374.30 s at 35a6133, 373.74 s
  at 7f1d768, 377.10 s at 4e82b00, 373.15 s at b84c009, 377.26 s at 9e16193,
  374.82 s at 36d760e, 373.08 s at 6257c43, 376.80 s at 440d4ce, 373.76 s
  at fe87e45, 373.60 s at c19fbc4, 376.90 s at 092d933, 373.26 s at 3c74270,
  373.93 s at 2fe6b64, 374.82 s at b19692f, 375.10 s at 47a36bb, 373.93 s
  at 51e0ab7, 373.69 s at e75d75b, 380.17 s at 6bbd2f3 (P3-1);
  l4_intra
  273-282 s, pipeline ~73 s, l5_motion ~23 s, l3_transforms ~15 s, rest
  <= 1.2 s). 21 targets (cli added #21 in P4-8); docs
  quoting 19/19 are pre-M1 and stale.
- **GATE: 442/442 lines, diff 0**, expected_primitives.txt 920,805 B,
  re-measured 2026-12-17 after M1-a4c b1f3bf7 appended 7 lines (+17,641 B:
  inter2x2_tile 16 B, inter2x2_eobs, inter2x2_recon_y/u/v,
  frame_obu_v3_inter_g32 29 B, tu_inter64_g32 167 B; existing 435 lines
  byte-identical, ecs4_gate.inc 0 diff; a4b was 903,164 B / 435 lines, a4a
  886,881 B / 430, 885,347 B / 427 before that). The M1 seam and the coverage
  reset did not move the gate; only generator walks (a4a, a4b, a4c) did.
- **P3-10 landed at 8a5fcc3 (2026-12-18): full-RD inter switch-over +
  deliberate re-baseline.** golden_rdo 672,981 B / 6,615 lines (1 changed
  row = dtrace8 row3; +29 dtrace9 rows Section 19; first 6,585 rows
  byte-identical incl. Sections 1-13,16 and pure-SVT rows); golden_p3rd
  100,578 B / 1,112 rows (21 re-baselined rows: fc_txsz 0,13,14;
  fc_txsz_wrap 1,2,4,5,6,7,8,9; fc_full 7..13,20; full_tx 4,5); only
  artifact F2 changed (323 B sha 5d47245b...d013ee, from 333 B); 21/21
  decode gates exit 0 content 1:1 under ffmpeg 8.0.1 + libaom F2 0/12,288;
  P3 added non-test src lines 4,498; remainder >= 5,121 nb.
- **Committed artifacts: 37 .obu files (+25 raws), content-1:1** on every plane/frame
  (9 single-frame q100 keyframes: 5 grayscale geometries + 4 color 4:2:0;
  plus `structural_inter_64.obu`, 198 B, the two-frame forced-decision inter
  stream: 64x64 4:2:0 q100, frame 1 = LAST/NEARESTMV/MV=0/skip=0, TX_64X64
  luma + TX_32X32 chroma; ffmpeg 8.1.2 decodes 12,288 B, 6/6 planes 0
  differing vs ecs432_recon_* and inter64_recon_*; `-Inter 64` gate; plus
  `structural_inter_64_g32.obu`, 167 B, 2x2 of 32x32 leaves with neighbor
  contexts and the luma inter tx-type; F0 vs ecs416_recon_*, F1 vs
  inter2x2_recon_*, 6/6 planes 0 differing; `-Inter2 64` gate; plus
  `structural_inter_search64.obu`, 194 B at P4-3b 63f6f4f (was 201 B, sha 32FA4A99...), the P2-10b searched-decision
  two-frame stream: frame 0 = ecs432 c32 keyframe walk, frame 1 = searched
  decision for the single top-left 64x64 leaf (ME + AMVP/injections +
  mdStage0 + fastLoopCore + strict-< argmin; chosen NEWMV with subpel MV
  (4,-32)); v4 headers with allow-high-precision bit; ffmpeg 8.1.2 decodes
  12,288 B, F0 vs ecs432_recon_*, F1 vs committed inter_search64_recon.raw
  (6,144 B), 6/6 planes 0 differing; `-InterSearch 64` gate; plus
  `structural_inter_search64_g32.obu`, 209 B at P4-3b 03c417d (was 236 B at
  P2-11b; re-baselined when it became the first TX_MODE_SELECT + carried
  full-RD-state stream, sha 54E66FE7...A9ACB26; recon raw now 30ABD04D...
  561DD7), the P2-11b searched 2x2 grid
  stream: frame 0 = ecs432 c32 keyframe walk, frame 1 = four searched 32x32
  leaves with neighbour-derived AMVP/DRL/mode/ref contexts (TL NEWMV mv
  (0,-36); TR NEARESTMV; BL NEWMV mv (-18,-32); BR NEWMV mv (-26,-32) drl 1),
  TX_32X32 luma inter tx-type + TX_16X16 chroma; ffmpeg decodes 12,288 B, F0
  vs ecs432_recon_*, F1 vs committed inter_search64_g32_recon.raw (6,144 B),
  6/6 planes 0 differing; libaom-av1 cross-decode 0/6,144; `-InterSearch2
  64` gate; plus `structural_inter_search64_compound.obu`, 211 B at P4-3b 63f6f4f (was 218 B, sha 9C2EE299...), the
  P2-12b 3-frame multi-reference + compound stream: frame 0 = CS4 c32
  keyframe (slot 0); frame 1 = CS4 shifted down 4 rows, searched single-ref
  LAST NEWMV mv (4,-32), refresh 0x02 (slot 1); frame 2 = 50/50 average of
  f0/r1 recons, chosen compound NEAREST_NEARESTMV AVERAGE LAST+BWDREF,
  refresh 0x04; v5 inter header, enable_masked_compound=1; ffmpeg
  (8.0.1-full_build) decodes 18,432 B = 3 frames, 9/9 planes 0 differing
  (F0 vs ecs432_recon_*, F1 vs inter_search64_recon.raw, F2 vs
  inter_search64_compound_recon.raw 6,144 B); libaom-av1 cross-decode 0
  differing; `-InterSearchC 64` gate; plus
  `structural_inter_search64_masked.obu`, 212 B at P4-3b 63f6f4f (was 219 B, sha 9A80DB6A...), the P2-12d decoded
  group-1 masked-compound stream (artifact C2): F0/F1 same as artifact C;
  F2 = 64x64 single leaf NEAREST_NEARESTMV LAST+BWDREF MV (0,0)/(0,0),
  comp_group_idx=1, COMPOUND_DIFFWTD type 3, mask_type 0 (DIFFWTD_38 blend
  of r1/f0), lumaDist 0; ffmpeg decodes 18,432 B = 3 frames, 9/9 planes 0
  differing (F2 vs committed inter_search64_masked_recon.raw 6,144 B);
  libaom-av1 cross-decode 0 differing; `-InterSearchM 64` gate; plus
  `structural_inter_search64_obmc.obu`, 225 B at P4-3b 68a919d (was 272 B; carried-state stream, sha 477738F3...), the P2-13a decoded OBMC
  motion-mode stream (artifact D): F0 = CS4 S=32 keyframe; F1 = split-36/18
  fixture searched with enableObmc=1, TL NEWMV (0,-36), TR NEARESTMV
  (0,-36) SIMPLE, BL NEWMV (64,-64) OBMC drl 0, BR NEWMV (72,-64) OBMC
  drl 1, overlappable 0/1/1/2; v6 88-bit header, byte 5 0x43 -> 0x47
  (is_motion_mode_switchable=1), hp=1; ffmpeg decodes 12,288 B = 2 frames,
  F0 3/3 planes vs ecs432_recon_*, F1 3/3 vs committed
  inter_search64_obmc_recon.raw (6,144 B), 0 differing; libaom-av1
  cross-decode 12,288 B, F1 0/6,144; `-InterSearchO 64` gate; plus
  `structural_inter_search64_warped.obu`, 261 B at P4-3b 68a919d (was 301 B, sha DE381FFA...), the P2-13b decoded WARPED
  stream (artifact D2): F0 = CS4 S=32 keyframe, F1 source = CS4 rotated 6
  degrees about (32,32); TL SIMPLE, TR WARPED npr 1, BL WARPED npr 2, BR
  OBMC drl 1 npr 3; v6 89-bit/12-byte header (allow_warped_motion 1, SPS
  enable_warped_motion 1); ffmpeg decodes 12,288 B = 2 frames, F0 3/3 +
  F1 3/3 vs committed inter_search64_warped_recon.raw (6,144 B); libaom F1
  0/6,144; `-InterSearchW 64` gate; plus `structural_inter_search64_gm.obu`,
  962 B at P4-3b 68a919d (was 1,630 B, sha 05F29FE3...), the P2-14a decoded GLOBALMV stream (artifact E): hash keyframe
  F0 + F1 source shifted right 4/down 2 luma px, GM LAST TRANSLATION
  (wmmat (-131072,-262144,65536,0,0,65536), GLOBALMV MV (-32,-16) packed
  -983072), TL GLOBALMV chosen, TR/BL/BR NEARESTMV; ffmpeg decodes 12,288 B
  = 2 frames, 6/6 planes 0 differing vs committed
  inter_search64_gm_recon.raw (12,288 B = F0 hash keyframe + F1 inter
  Y/U/V); libaom 0/12,288; `-InterSearchG 64` gate; plus
  `structural_inter_search64_gm_rot.obu`, 1,165 B at P4-3b 68a919d (was 1,724 B, sha 93282BCB...), the P2-14b decoded
  ROTZOOM GM + shear-quad GLOBALMV stream (artifact E2): hash keyframe +
  F1 rotated 6 deg about (32,32); ROTZOOM model wmmat
  (-221184,228352,65418,6908,-6908,65418) (wmmat[0]/[1] swap is
  TRANSLATION-only); all four leaves mode 15 GLOBALMV at
  (-15,15)/(-15,-12)/(12,15)/(12,-12), chosen index 2, 3 candidates,
  motionMode 0, shear-gate luma 1,675,360/2,576,560/1,799,056/1,339,520;
  19-byte V6 header bytes 30 e0 20 00 00 43 64 00 00 00 fe d7 ff af cf d5
  ff af 80; ffmpeg decodes 12,288 B = 2 frames, 6/6 planes vs committed
  inter_search64_gm_rot_recon.raw (12,288 B); libaom 0/12,288;
  `-InterSearchG2 64` gate; plus `structural_inter_search64_ifs.obu`,
  209 B at P4-3b 68a919d (was 234 B, sha 4221EFCC...), the P2-15a decoded IFS stream (artifact F1): CS4 keyframe F0 +
  CS4-shift F1, switchable filter header (11 bytes 30 e0 20 00 00 6d 90 00
  00 02 00), 4 dtrace7 rows, chosen packs EIGHTTAP_SMOOTH/EIGHTTAP_SMOOTH
  65537; ffmpeg decodes 12,288 B = 2 frames, 6/6 planes vs committed
  inter_search64_ifs_recon.raw (12,288 B); libaom 0/12,288;
  `-InterSearchF 64` gate; plus
  `structural_inter_search64_interintra.obu`, 307 B at P4-3b 68a919d (was 323 B at P3-10 8a5fcc3, sha DCE37900...),
  (re-baselined from the P2-15b 333 B stream; old sha 5d47245b...d013ee), the
  decoded inter-intra stream (artifact F2): top-left 32x32 leaf II (mode DC,
  non-wedge), interintra_cdf + wedge_interintra flag 0, SPS `...9c 30 21`,
  11-byte V6 header 30 e0 20 00 00 43 64 00 00 00 80, 4 dtrace8 rows /
  10 candidates (BL/BR now NEWMV (16,-28) drl 0/1 under the full-RD
  decision; dtrace8 row3 changed); ffmpeg decodes 12,288 B = 2 frames, 6/6
  planes vs committed inter_search64_interintra_recon.raw (12,288 B at
  8a5fcc3 sha 4b27786b...20f3d); P3-10 21/21 decode gates exit 0 under
  ffmpeg 8.0.1; F2 libaom 0/12,288; `-InterSearchII 64` gate). All one
  tile; no lossless artifact yet.
- **P4 started at 56afbc2/58afb59/4ccbca6 (2026-12-18): first end-to-end
  encode path landed.** P4-1 56afbc2 header parameterization: StreamConfig/
  FrameConfig -> HdrSeqHeader/HdrPcs generic writer (src/l7_entropy/
  header_symbols, src/l8_bitstream/stream_writer); zero-invention oracle
  parses all 21 artifacts -> re-encode -> 21/21 SPS OBUs and 21/21 full
  streams byte-identical; new svtd_p4 walk + golden_p4hdr 12 cells / 1,155 B;
  monochrome; +490 nb; RED C2039 'monochrome' + C1083 stream_writer.h +
  replay REQUIRE + base_q_idx^1 mutation; GREEN l7 105/105 / 97,701, l8
  49/49 / 7,723, ctest 20/20 @ 377.67 s. P4-8 58afb59: src/l20_api
  Av1GpuEnc C ABI + tools/cli av1_gpu_cli (y4m -> .obu/.ivf, --qp 1..255,
  --recon, --bench, --version) over the 64x64 keyframe walk; +1,042 nb;
  RED include-order C2143/C2059 at inter_symbols.h(48) + fourcc/mono
  mutations; GREEN cli 8/1,916, ctest 21/21 @ 379.94 s; gates: CLI 64x64
  4:2:0 q100 .obu == structural_keyframe_color32.obu (165 B), mono ==
  structural_keyframe_d64.obu (440 B), --recon == CS4 F0 raw (6,144 B),
  .ivf 209 B = 32+12+TU; ffmpeg libdav1d + libaom-av1 exit 0 decoded ==
  recon; ffprobe 1 frame; exit codes 2/3/4/5. Lead independent smoke:
  custom 64x64 4:2:0 y4m -> obu 327 B, ivf 371 B, recon 6,144 B; ffmpeg
  libdav1d + libaom exit 0, decoded == recon 0 differing. P4-11 4ccbca6:
  tools/verify_stream.ps1 (190 nb) + tools/conformance_matrix.ps1 (319 nb / 19,678 B / 332 lines)
  + docs/conformance_matrix_2026-12-18.md (59 lines / 9,607 B); RED first
  matrix run PASS 23 FAIL 7 (comma-literal decoder arg; ST-03 byte-count+7
  accepted -> non-AV1 input); GREEN matrix PASS 30 FAIL 0 SKIP 0 (A 21,
  B 6, C 3), ctest 21/21 @ 379.86 s; note: expected_p4hdr blob is 1,155 B / 12 rows (56afbc2 message/design said 1,143 B); conformance_matrix.ps1 is 332 lines / 319 nb / 19,678 B sha 43FB0707... (message/design said 318 nb / 19,590 B); verify_stream prints PASS before FAIL; C-01..C-03 comments vs ST-01..ST-03 rows; l7 +26 added/-2 deleted nb (net +24); root CMake +2 lines not in P4-8 1,042; test_cli 7 TEST_CASEs + runner boot = 8 cases; 21/21 verify_decode4 content 1:1 +
  21/21 libaom null-decode exit 0; ST-01/02/03 rejected exit 3/6/6.
  At 4ccbca6 (Lead-verified): all five goldens diff 0 (primitives
  920,805/442; rdo 672,981/6,615; p2search 60,034/665; p3rd 118,071/1,154;
  p4hdr 1,155/12); 21 .obu + 10 raws clean; ctest -R cli|l7_entropy|
  l8_bitstream 3/3. Deviations: still a 64x64-only single-frame keyframe
  path; other geometries/multi-frame refused at the session until P4-3/
  P4-6; `structural_keyframe.obu` is the 32x32 mono artifact (66 B) so the
  64x64 q100 gate is color32 (165 B)/d64 (440 B); q0/10-bit/crf refused
  (P4-9/P4-10/P4-12); level carried 2.0 (P4-2); test scratch
  build/cli_test_tmp (sandbox EACCES on %TEMP%). Cumulative P4 non-test src
  added 1,532 nb (P4-1 490 + P4-8 1,042); P4-11 tools/docs only. P4-2
  b13fa88: level derivation (doesLevelMatch 9 + setBitstreamLevelTier 123
  verbatim; HdrBitstreamLevel/HdrLevelScs; StreamConfig frameRate+level ->
  level_*/seq_tier; --level/--sps-max; 302 nb) + golden_p4lvl 52 rows /
  2,462 B sha 5C281624...63A75E15 (chain 2.0..6.2 + dim/rate boundaries
  incl. 1280x720 153/154, 1920x1080 68/69, default {9,3}->31) and
  golden_p4hdr 12 -> 13 rows / 1,261 B sha 1AC9FC80...0C677A (first 12
  byte-identical) + structural_keyframe_sps720p.obu 169 B sha
  B8B6FA94...B44946F8 (SPS max 1280x720, level 4.0, tier 0, coded 64x64
  fso=1; ffmpeg + libaom 6,144 B 0 differing); RED C2039 x3; M1 fps bound
  60->59 (4 failed), M2 level_minor+1 (12 failed); l7 108/108 / 98,240,
  l8 51/51 / 7,774, cli 9/9 / 2,283, ctest 21/21 @ 386.87 s; matrix 32.
  P4-3 4d79008: generic keyframe SB-grid walk all-NONE 64x64 leaves
  (encodeFrameKeyframeGridQ; DC_PRED luma+UV; skip=0 real q100 residual;
  TX_64X64 luma + TX_32X32 chroma; edge prediction counts + visible-only
  residual; mono; trailing plane_mi_cols/rows clamp in writeBlockCoeffs/
  readBlockCoeffs (default 0 = pre-P4-3; reference get_txb_ctx :258-261
  clamp, NA full extent); 64x64 keeps pinned walks, other geometries
  runKeyframeGrid; +412 nb) + 5 new artifacts/raws (128x64 2,153 B sha
  8D79C8BE...; 128x128 4,269 B sha 1B81F225...; 192x128 6,443 B sha
  74D24583...; 176x168 9,594 B sha A18F4FC3... (3x3 SBs, partial 48-px
  right / 40-px bottom); 128x64_mono 785 B sha 351578D4...); total 27
  .obu + 15 raws; read-back oracle + ecFrameCdfsEqual + full-tile
  consumption; all 5 decode ffmpeg 8.0.1 libdav1d AND libaom-av1 0
  differing vs recon; matrix PASS 37 FAIL 0 SKIP 0 (A21 B13 C3). RED:
  compile C2664/C2665; decode first 176x144 all-NONE attempt: libaom
  'Corrupt frame detected' / 'Failed to decode tile data' (0 bytes),
  libdav1d 38,016 B diff=4198 first=22528 (=176*128) - bottom SB row
  has_rows=0 and reference 2-symbol partition_gather_vert_alike alias
  decodes symbol 0 as PARTITION_HORZ so a 64x64 NONE leaf is not
  signalable at a 16-px bottom row; resolution all-NONE requires has_rows
  && has_cols, >=32-px partial edges stay all-NONE (176x168), <32-px edges
  refused (176x144, 1280x720); M1c clamp loosened +4 mi units: 176x168
  diff=15103 first=11392, l6 7,821 failed of 66,777. GREEN l6 pipeline
  428/428 / 634,023; cli 10/10 / 35,195; l7 108/108 / 98,240; ctest 21/21
  @ 385.02 s. Lead-verified at 4d79008: all six goldens diff 0 (primitives
  920,805/442; rdo 672,981/6,615; p2search 60,034/665; p3rd 118,071/1,154;
  p4hdr 1,261/13; p4lvl 2,462/52); 27 .obu + 15 raws clean; ctest -R
  cli|l7_entropy|l8_bitstream 3/3; matrix re-run PASS 37. Cumulative P4
  non-test src added 2,246 nb (490 + 1,042 + 302 + 412; P4-11 tools/docs
  only). Handling deviations: verbatim write_modes_b (449)/write_modes_sb
  (125)/ec_update_neighbors (58)/set_mi_row_col (39) not landed (composed
  equivalent over l7 writers; no compiled-SVT symbol oracle); all-NONE
  64x64 leaves only (DC_PRED; TX_64X64/TX_32X32; 8-bit; 4:2:0/mono; single
  frame, single tile; q 1..255); 176x144 and 1280x720 full frame not landed
  (1280x720 level 4.0 only via 64x64-frame artifact; DcSignLevelCoeffNa
  above/left 64 mi units must grow to 1024 for 4096-px rows); new
  geometries .obu decode-gated only; ABI 0.4.0; Av1GpuCfg tail fields
  additive; tier always 0; {9,3}->31 only via pure oracle; StreamConfig
  frameRate+level replaces levelMajor/Minor. P4-3 tail fbd3866: recursive
  forced keyframe partition tree + 176x144 / 1280x720 artifacts + full-frame
  partition context + decode gates (15 files +1,121/-399; +587 added/-256
  superseded nb; cumulative P4 2,833 nb): 64x64 NONE iff has_rows&&has_cols
  else SPLIT (gathered 2-symbol alias one-false; SPLIT=1), 32x32 SPLIT,
  16x16 NONE full 10-symbol CDF, 16 leaf [skip=0][kf DC][uv DC cfl=1]
  [filter_intra flag 0][TX_16X16 luma][U,V TX_8X8]; updatePartitionContext
  Full fixes the &15 ring bug (64x64 SPLIT below a split row needs the left
  byte from the preceding 16x16 leaf; reference ec_update_neighbors
  :4156-4179 / neighbor_arrays.h:194-200); DcSignLevelCoeffNaT<64> keeps
  128 B (fixes l19 stack overflow at test_forced_inter_driver.cpp:410),
  DcSignLevelCoeffNaWide<1024> for the walk; keyframeGridGeometryValid
  admits 32x32/48x48/64x80/80x64/64x96/176x144/1280x720 (multiples of 8,
  max 4096), refuses 72x64/64x72; recursive read-back oracle 7 cases /
  4,590 assertions. New artifacts: 176x144 7,315 B sha 193CE232...7145522C
  + recon 38,016 B sha 7B8A7EAD...79FDD090; 1280x720 241,216 B sha
  50668072...9FCE6377 + recon 1,382,400 B sha 456EBF84...F8EC4A88; totals
  29 .obu + 17 raws; both decode ffmpeg 8.0.1 libdav1d AND libaom-av1 diff
  0; CLI regenerates both byte-for-byte; matrix PASS 39 FAIL 0 SKIP 0
  (A21 B15 C3; new B-14 artifact_grid_176x144, B-15 artifact_grid_1280x720;
  matrix doc 68 lines / 13,961 B sha DE086373...; script 382 lines / 365 nb / 24,050 B sha 6F0832B6...; the 66/12,955 and 379/22,965 figures in earlier notes are the 4d79008 state, corrected forward).
  RED: compile C2039 keyframeGridGeometryValid/keyframeGridLeafCount;
  updated reader vs old all-NONE encoder on 176x144 read alias 0->HORZ
  instead of SPLIT + old pAbove[64] SIGSEGV on 1280x720; &15 clamp real
  decoders 176x144 libdav1d diff=3439 first=22560 (row128,x32), libaom
  'Corrupt frame detected' 0 B; 1280x720 libdav1d diff=29798 first=901152
  (row704,x32), libaom 0 B; CLI gate REQUIRE(readFile(...176x144.obu))
  absent 32,298->32,299. Mutations M1 alias->0 (l6 3 failed/69 asserts,
  CLI 916 failed, dav1d diff=4210 first=22528), M2 no edge split (l6 861
  failed, obu 9,007, diff=4206 first=22528), M3 &15 clamp (l6 green, CLI
  23,299/23,300, diff=3439 first=22560), M4 64-edge pred clamp (l6 green,
  CLI 12,900/12,901, diff=3734 first=11392). GREEN l6 pipeline 432/432 /
  571,836 (P4-3 7/4,590); l7 108/108 / 98,240; l8 51/51 / 7,774; cli 10/10
  / 281,462; l19 28/28 / 84,029; ctest 21/21 @ 377.44 s; six goldens diff
  0; 27 old .obu + 15 old raws unchanged. Lead-verified at fbd3866: six
  goldens diff 0; 29 .obu + 17 raws clean; ctest -R cli|l7_entropy|
  l8_bitstream 3/3; matrix re-run PASS 39. P4-3b handoff (not started):
  needs l7 writers txfm_partition_context/write_tx_size_vartx/
  txfm_partition_update (entropy_coding.c:4486-4555) + tx-size chain
  (:4620-4750); inter header tx_mode_select=1 (hardcoded 0 now);
  write_modes_b tx-size symbols only then (:5369-5379); CDFs txfm_partition_
  cdf/tx_size_cdf exist; emit per-TU chains over tx_blocks_per_depth with
  carried eob/txType/coeffs and recon from carried recon_tmp (never
  re-quantize); dtrace9 facts: all chosen leaves skip=0; txDepth=1 on B
  leaf3, D leaves2/3, D2 leaves0/3, E 0..3, E2 0..3, F1 leaf3, F2 leaves1/3;
  A/C stay txDepth 0 -> emitting carried TX state moves B/D/D2/E/E2/F1/F2
  + recons (named re-baseline), updates dtrace9/l19/CLI/matrix; 9 keyframes
  + forced structural_inter_64* stay unchanged unless forced path wired.
  Recorded discrepancies: 48x48/64x80 are admitted (predicate + live CLI
  exit 0) but NOT in the read-back matrix (read-back covers 80x64 5
  leaves, 64x96 9, 32x32 4, 176x144 17, 1280x720 300, 128x64/128x128/
  176x168/192x128, mono 128x64/80x64); message 'test_p4_3 +251/-96 (451
  nb)' - measured added non-blank 251 / deleted 96 (net +155; 217 -> 372
  nb, 229 -> 392 lines); '+3 P4-3 cases/+66,777' belongs to 4d79008
  (at fbd3866 +4 cases 3->7, l6 428->432, assertions 634,023->571,836 =
  -62,187 from replacing the 3-case flat 66,777 read-back with the
  7-case 4,590 recursive oracle); src/l20_api/include/cusv1/av1_gpu_enc.h:57
  stale 'P4-8 keyframe walk: 64x64 only' (recorded, not edited); new
  artifacts drop the structural_keyframe_grid_ prefix; uninvestigated
  observation: zero-content CLI probe 48x48 -> 529 B obu (3,456 B recon,
  ffmpeg 0 differing) vs 64x80/80x64 -> 39 B and 48x64/64x48 -> 133 B
  (48x48 admitted but uncommitted/not read-back-tested - flagged for
  P4-3b/P4-4).
  P4-3b slice 1 c1d6ca4 + slice 2 03c417d (2026-12-18): l7 tx-size/txfm-
  partition symbol writers (maxBlockWide/High, txfmPartitionUpdate,
  txfmPartitionContext, writeTxSizeVartx, setTxfmCtxs, getTxSizeContext,
  writeSelectedTxSize, codeTxSizeInter; entropy_coding.c:4427-4762; tables
  common_utils.c:73-88/:214-237; 2 cases / 10,010 assertions; exhaustive
  ctx sweep bsize 8x8..64x64 x 19 tx sizes x 16 above/left pairs; RED C2039
  'TxfmCtx' + C3861 'writeTxSizeVartx'; +293 nb; l7 110/110 / 108,250;
  ctest 21/21 @ 381.04 s) + full-RD carried-state end-to-end emission for
  artifact B (TX_MODE_SELECT header: InterFrameHeaderParams.txModeSelect,
  writeInterFrameHeaderParams trailing arg, writeInterFrameHeaderV4Tx,
  assembleTwoFrameTUv4 trailing txModeSelect, FrameConfig.txModeSelect ->
  HD_TX_MODE_SELECT, P4-1 oracle parses tx_mode_select; InterCarriedState
  carrier, ClBlk.dq_tmp_y/u/v, fillClBlk winner slot, optional carrier array
  in decideInterBlock64/decideInterGrid2x2, l19 heap 4x~55KB; skip grid via
  av1_get_skip_context B leaf0 ctx0 leaves1/2/3 ctx1, honored ONLY on
  carried path; carried skip leaves context-only tx-size arm + no coeff
  chains; writeSearchedInterLeafTxSize/writeSearchedInterGridLeafTxSize
  with per-tile txfm ctx 0xFF; B leaf0/1 skip, leaf2 txDepth0, leaf3
  txDepth1 (1 then four 0s); per-TU coeff chains in tx_org order with
  carried eob/txType, flat quant/dq offsets, U/V TX_16X16; recon rebuilt
  from emitted syntax = decoder-conformant prediction + inverse transforms
  of carried dq; +317 nb; tests +36; RED REQUIRE(tuSize == artifact.size())
  REQUIRE(209 == 236) (208 before arm split), libdav1d 'Invalid data found',
  libaom 'Corrupt frame detected', decoded F1 vs full-RD cb.recon
  1,259/6,144 apart, rebuilt from carried dq + emitter pred -> 0/6,144,
  isolation old chains + tx-size + tx_select decoded 12,288 B old recon 0
  diffs). RE-BASELINE: structural_inter_search64_g32.obu 236 B sha
  EFB41736...4F4046 -> 209 B sha 54E66FE7...A9ACB26 (header byte 178 0x00
  -> 0x02 tx_mode_select); inter_search64_g32_recon.raw 6,144 B sha
  E5505760...F508FC -> 30ABD04D...561DD7; matrix doc B row 236 -> 209;
  28 other .obu + 16 other raws unchanged; 9 keyframes + forced
  structural_inter_64* untouched; six goldens diff 0; dtrace2..9 do not
  move. GREEN l19 28/28 / 83,975 (-54 from shorter B compare loops); l8
  51/51 / 7,774; l6 432/432 / 571,836; l7 110/110 / 108,250; cli 10/10 /
  281,462; ctest 21/21 @ 376.93 s; verify_decode4 -InterSearch2 64 F0/F1
  6/6 planes CONTENT 1:1, libaom == libdav1d; matrix PASS 39 FAIL 0 SKIP 0.
  Lead-verified at 03c417d: six goldens diff 0; 29 .obu + 17 raws clean;
  B 209 B sha 54E66FE7...; raw 6,144 B sha 30ABD04D...; ctest -R
  cli|l7_entropy|l8_bitstream|l19_encoder 4/4; -InterSearch2 64 exit 0
  CONTENT 1:1; matrix re-run PASS 39. Cumulative P4 non-test src added
  2,833 + 293 + 317 = 3,443 nb. FINDING (recorded, NOT fixed): full-RD
  cb.recon (dtrace9 recon pins) != decoder recon on fractional-MV
  right-column leaves: leaf hashes match dtrace9, decoded F1 differs leaf0
  0, leaf1 Y 512/1024 + U 192/1024, leaf2 0, leaf3 Y 555/1024 (all +/-1);
  leaf1 is skip=1 so the full-RD MD prediction path (l17 interPuPrediction
  Av1 -> interPrediction, blk_org origins) disagrees with decoder/l19
  predictor for a 32x32 block at x=32 with half-pel MV (0,-36); same MV at
  x=0 matches exactly. Latent since P3-10 (dtrace9 recon digests are
  cb.recon, never decoder-verified). Fixing moves full-RD recon/costs/
  decisions + dtrace9/dtrace2..8 + artifacts -> own slice. Committed B raw
  is decode-side recon; carried skip/txDepth/txType/eob/quant are the
  full-RD winner's. HANDOFF: D/D2/E/E2/F1/F2 (2x2 grids, V6): heap
  InterCarriedState[4] -> decideInterGrid2x2, txModeSelect=1,
  assembleTwoFrameTUv6(..., hp); D/D2 OBMC/WARPED, E/E2 all four leaves
  txDepth1, F2 mixes 0/1; each own re-baseline + decode gate. C/C2
  (3-frame V5): thread carrier into compound decision + txModeSelect;
  add carried skip/tx-size/per-TU chains to multi-ref leaf writer. A
  (single 64x64): blocked on TX_64X64 full-loop layout (a3c6): quantizer
  reads its 32x32 scan from a natural 64-stride transform buffer (quant is
  a mis-indexed 32x32 raster), dq is natural 64x64; emitting valid
  TX_64X64 tokens with matching recon needs the emission-domain fix first.
  Not exercised: txDepth2 (16 TUs), rect TX, lossless gate. STALE DOCS
  corrected forward: B current entries now 209 B / 54E66FE7 + raw
  30ABD04D (old 236 B / EFB41736 / E5505760 kept as history in P2 records).
  P4-3b slice 3 68a919d (2026-12-18): carried-state emission for the
  remaining 2x2 grid artifacts D, D2, E, E2, F1, F2 with named re-baseline
  (no new emission code: per-driver heap InterCarriedState[4] ->
  decideInterGrid2x2, hp.txModeSelect=1, existing assembleTwoFrameTUv6; +35
  non-test src nb; cumulative P4 3,478 nb; l19 28/28 / 82,620 (28 cases
  unchanged, no new case; 83,975 -> 82,620 = -1,355 = D -47, D2 -40, E
  -668, E2 -559, F1 -25, F2 -16; D/D2 edits alone -87 -> 83,888, then
  E/E2/F1/F2 -1,268)). All six fresh
  streams decoded 12,288 B on libdav1d and libaom (identical), 0 differing
  vs rebuilt raw; verify_decode4 -InterSearchO/W/G/G2/F/II 64 all exit 0
  CONTENT 1:1; matrix re-run PASS 39 FAIL 0 SKIP 0 (A-16..A-21 sizes
  updated); GATE 920,805 B diff 0; six goldens diff 0; 23 other .obu + 11
  other raws unchanged; dtrace2..9 unchanged. RE-BASELINE: obmc 272 B sha
  16CAA0FA...E838F4 -> 225 B sha 477738F33523CB0FCAFB35D18FF8B6732F966F9D42CDA5F916E98135587CF74B;
  warped 301 B 118EB42B...6263AF -> 261 B DE381FFAA44C65772EBC229B40288D9DF24B8A7435784820496F23A774AFE8BF;
  gm 1,630 B 840E1244...551AC -> 962 B 05F29FE3B95AEDD05B721DD49D304833151E0C09A1960093204986A1C5061129;
  gm_rot 1,724 B EC6C177E...FD50B2 -> 1,165 B 93282BCB0464B55D551DFCA6D1175550DFF720B12201772C74C819C05F0D50B2;
  ifs 234 B 86FAF15F...A76CA -> 209 B 4221EFCC41415744CF83A670D8F6B26EA213786757E0E01FB948B8D11E2A76CA;
  interintra 323 B 5D47245B...2ECFFE -> 307 B DCE379004DA68FC3A416D0B62D7E5AC0303DCE77726FB881F222B5AF462ECFFE;
  recon raws (same lengths; F0 of E/E2 unchanged, F1 is decode-side carried
  recon): obmc 6,144 B 82354F1D... -> AC5561A2...; warped 6,144 B
  11229C2F... -> FCCACEE3...; gm 12,288 B 0062BD88... -> 6B672D56...; gm_rot
  12,288 B 53435F4E... -> 6CD67F52...; ifs 12,288 B BD54CF5B... ->
  C561C2ED...; interintra 12,288 B 4B27786B... -> 8AC78D68...; matrix doc
  rows A-16..A-21 sizes 272->225, 301->261, 1630->962, 1724->1165,
  234->209, 323->307. RED: E 962==1630, E2 1165==1724, F1 209==234, F2
  307==323; D/D2 same-size pin (225 vs 272, 261 vs 301); mutation M1 (D
  txModeSelect forced 0): D test fails CHECK( 0 == 2 ) at
  test_p2_13_obmc_artifact.cpp:116 (1 failed/6,414), mutated stream decodes
  but F1 differs 2,422/6,144 -> reverted. GREEN: l19 28/28 / 82,620; full
  ctest 21/21 @ 379.31 s. Lead-verified at 68a919d: six goldens diff 0; 29
  .obu + 17 raws clean; new D/D2/E/E2/F1/F2 sizes/shas;
  -InterSearchO/W/G/G2/F/II 64 exit 0 CONTENT 1:1; matrix re-run PASS 39;
  ctest -R cli|l7_entropy|l8_bitstream|l19_encoder 4/4. P4-3b slice 4 63f6f4f (2026-12-18): carried-state emission for the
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
  ctest 21/21 @ 378.57 s; verify_decode4 -InterSearch/-InterSearchC/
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
  (Forward note 2026-12-22: the current value is PASS 72 (A 29 / B 40 /
  C 3); this record keeps the 61 that was true at P4-9 time.)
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
  PASS 72 (A 29 / B 40 / C 3); this record keeps the 61 that was true at
  P4-9 time.) full ctest 21/21 @ 382.29 s at 7f88cd6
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
- **Encoder state:** P4-8 (2026-12-18) landed the first end-to-end path
  (Av1GpuEnc C ABI + av1_gpu_cli); P4-3 extended it to a generic keyframe
  SB-grid walk for 128x64/128x128/192x128/176x168/128x64 mono (all-NONE
  64x64 leaves, DC_PRED, real q100 residual; 64x64 keeps the pinned
  decision walks); P4-3 tail added the recursive forced keyframe partition
  tree so 176x144 and 1280x720 encode and decode byte-exactly (29 .obu + 17
  raws); now multi-frame all-intra (P4-6 F0 8e85786: 4-frame KEY_FRAME
  session/CLI, gop_size 0) AND low-delay P (P4-6 F1 4c8d63b: 4-frame
  keyframe + 3 searched full-RD inter frames via session/CLI, --gop N,
  surface 64x64 4:2:0 8-bit qp100 30fps), uniform multi-tile
  keyframes (P4-4 5649b5a: 128x128 2x1 tiles, 256x128 2x2 tiles via
  --tiles CxR / tileColsLog2/tileRowsLog2), keyframe lossless (P4-9
  7f88cd6 + fixup e0c4edc: qp0 / --lossless -> coded_lossless q0 header +
  ONLY_4X4 4x4 WHT walk, per-TU 4x4 intra prediction from current recon,
  lossless 64/128 keyframes + F0 2-frame, golden_p4lossless) plus the
  single-frame keyframe path; no HBD/RC; see the P4 bullet above. The M1 seam
  (src/l19_encoder, target #20) has five landed commits - 0be4bd0 a1
  interPredictAdapter, 213a890 a2a estimateTransformAdapter, 92c20d6 a2b
  quantizeInvQuantizeAdapter (TX_16X16 only), b702e2e a3 chroma ref-copy at
  MV=0, d30b405 a3b driver integration + predictor origin contract
  (performInterCodingLoop with the three real adapters; luma 16x16 at
  (16,16), MV=0, zero residual, recon == ref copy at the block; l19 5/5,
  8901 assertions) - referenced only from src/l19_encoder and its tests.
  M1-a4a fb556f1 (l8 bitstream + golden_gen) added the 88-bit forced inter
  header (`30 e0 20 00 00 03 64 00 00 00 80`), the multi-frame SPS
  (still_picture=0, 11 B), writeInterFrameHeaderV3 and assembleTwoFrameTUv3;
  the previously unexercised l7 inter header branches matched the independent
  walk byte-for-byte (l8 35/35 cases / 5717 assertions; ctest 20/20 @ 386.81 s;
  GATE 886,881 B / 430 lines). M1-a3c (d35d913 a3c2 TX_8X8/4X4, 4797b5a a3c3
  cul DC-sign fix, 22f6096 a3c1 geometry + fractional luma mv (163,0) anchor,
  2f71fdc a3c4 4:2:0 chroma ROUND_UV, 0759629 a3c5 TX_32X32; l19 16/16 cases /
  39,796 assertions; ctest 20/20 @ 387.69 s) completed the l19/l6 seam; a3c6
  TX_64X64 emission-domain and a3c7 residual-MV are deferred. M1-a4b
  (98773b6 generator forced-inter walk, 8306e01 l6 encodeFrameInterQ,
  1a8579e l19 encodeForcedInterFrame + structural_inter_64.obu + decode
  gate; l6 359/537,656, l8 36/36, l19 17/17; ctest 20/20 @ 398.47 s; GATE
  903,164 B / 435 lines) emitted the first decoder-verified multi-frame
  inter stream (6/6 planes content-1:1 under ffmpeg 8.1.2). M1-a4c
  (da45cb1 a4c1 inter_ext_tx_cdf, 710267f a4c2 writeTxType inter,
  404e668 a4c3 is_inter chain, b1f3bf7 a4c4 generator 2x2 walk + neighbor
  grid + GATE 435 -> 442, e4e503d a4c5 l19 2x2 driver +
  structural_inter_64_g32.obu 167 B + `-Inter2 64` gate, 791343c a4c6
  refactor + mutation sweep; l7 98/98, l5 202/202, l6 360/360, l8 37/37,
  l19 18/18; ctest 20/20 @ 397.36 s; GATE 920,805 B / 442 lines) added the
  2x2 32x32 cell, decoder-confirmed contexts 0/51/51/85 + single_ref
  1/1/1 -> 2/2/2, and the luma inter tx-type symbol. **M1-a5 is closed
  (2026-12-17): the forced-decision M1 spine meets its exit criteria.**
  Still forced decisions: no searched ME, no full RD. The coding-loop
  drivers are called only from l6 tests with recording stubs plus the
  forced l19 two-frame drivers (called only from tests); no C ABI, CLI, y4m
  or IVF exists. P2/M2 searched ME started: P2-1..P2-4 LANDED (4b15189 G4c/G4d
  `golden_p2search` generator, 665 rows / 60,034 B, separate from the main
  GATE; 4d36ac7 mcomp subpel helpers in subpel_tree.*; bbf1b00 both subpel
  trees + l6 mdSubpelSearch/readRefineMeMvs through the real pruned tree;
  bd6bc12 OBMC subpel tree + search_step_table; l5 217/217 cases / 100,800
  assertions, pipeline 362/362 / 551,583; ctest 20/20 @ 398.00 s; main GATE
  untouched 920,805 B / 442 lines). P2-5 57d1dd9 (motionEstimationB64 +
  performGmDetection; 13 mutations killed; no new G4d rows) and P2-6 87ab7cf
  (rdo fork flip + inter rate fill; expected_rdo.txt 371,537 -> 579,777 B /
  5,111 -> 5,311 lines, +200 is_i_slice=false rows, all 5,111 pre-existing
  lines byte-identical; 4 exempt layout-terminator cells pinned divergent;
  initFrameRateTables derivation tail in md_inject; l5 220/220 / 102,074,
  l16_rdo 338/338 / 6,922,191; ctest 20/20 @ 388.65 s; main GATE untouched;
  expected_p2search 60,034 B / 665 rows unchanged). P2-7a 44f9823
  (src/l16_rdo/inter_ctx.{h,cpp}: pred-context family + carriers; G2 ic_ctx
  361 cases x 29 + ic_cidx 12) and P2-7b 5b0cf6a (inter_cost.{h,cpp}:
  estimate_ref_frame_type_bits/estimate_ref_frames_num_bits/
  get_compound_mode_rate/svt_aom_get_switchable_rate/av1_inter_fast_cost_light/
  svt_aom_inter_fast_cost + pcs predicates; G2 icf_cost 99, icf_reftype 112,
  icf_swrate 240, icf_comprate 320) LANDED: expected_rdo.txt 579,777 ->
  605,734 -> 648,468 B / 5,311 -> 5,684 -> 6,455 lines (+373/+771 rows; both
  prefixes byte-identical); l16_rdo 354/354 / 7,066,098 assertions; 13/13
  mutations killed; ctest 20/20 @ 373.21 s; main GATE untouched 920,805 B /
  442 lines). P2-8a 05d4f99 (l17 calcTargetWeightedPred, pickInterintraWedge,
  modelRdForSbWithCurvfit; G2 mrc_curv 18 rows; l17 180/180 / 164,619) and
  P2-8b 35a6133 (l16 interIntraSearch, wmMotionRefinement,
  obmcMotionRefinement, singleMotionSearch with the OBMC arm wired via
  findBestObmcSubPixelTreeUp, real InjNsDrivers; l16_rdo 361/361 / 7,066,251;
  8/8 mutations killed) LANDED: expected_rdo.txt 648,468 -> 650,057 B /
  6,455 -> 6,473 lines (+18 rows; prefix byte-identical); ctest 20/20 @
  374.30 s; main GATE untouched; expected_p2search 60,034 B / 665 rows
  unchanged). P2-9a 826738b (l17 model_rd_for_sb + psy/full-dist chain +
  switchable rate/isInterpNeededMd; G2 mrd_sb 18 rows, 8-bit psy off/on;
  l17_inter 186/186 / 164,728) and P2-9b 7f1d768 (l17
  interpolation_filter_search + interPuPredictionAv1 dispatcher; 11 new
  cases: IFS fullpel/fractional/scale/bias/tie/compound, dispatcher IFS
  gate/component mask/use_intrabc, six-stage routing; l17_inter 197/197 /
  165,639) LANDED: expected_rdo.txt 650,057 -> 651,517 B / 6,473 -> 6,491
  lines (+18 rows; prefix byte-identical); ctest 20/20 @ 373.74 s; main
  GATE untouched; expected_p2search 60,034 B / 665 rows unchanged. Flagged
  pre-existing defect (not changed in P2-9): enc_prediction.h:538
  kPredGlobalGlobalMv = 24 but reference GLOBAL_GLOBALMV = 23 (24 is
  NEW_NEWMV; enum re-verified: NEARESTMV 13, GLOBALMV 15, NEWMV 16,
  NEAREST_NEARESTMV 17..GLOBAL_GLOBALMV 23, NEW_NEWMV 24); port
  isGlobalMvBlock (enc_prediction.cpp:1571 at 7f1d768, used :1876/:1955)
  compares
  15 || 24 so NEW_NEWMV is treated as global and GLOBAL_GLOBALMV is not;
  isNontransGlobalMotion already uses 23. No current P2 cell uses mode
  23/24; P2-12/P2-14 need the fix). P2-9c 4e82b00 RESOLVED it:
  kPredGlobalGlobalMv 24 -> 23 (one constant; only consumers are the two
  isGlobalMvBlock call sites); isGlobalMvBlock exported (declared
  enc_prediction.h:543, defined enc_prediction.cpp:1581, calls :1876/:1955)
  and pinned by tests/test_p2_9c_global_mv.cpp (15/23/24 x
  IDENTITY/TRANSLATION/ROTZOOM/AFFINE, bsize gate, constants 15/23); RED
  compile C2039 then 7 failing assertions at 24; no existing test depended
  on 24; l17_inter 198/198 / 165,666 assertions; ctest 20/20 @ 377.10 s;
  GATE unchanged; expected_rdo 651,517 B / 6,491 lines; expected_p2search
  60,034 B / 665 rows. NEXT: P2-10 decision driver + artifact A (single
  64x64 searched leaf; strict-< first-min argmin + MAX_MODE_COST sentinel
  now owned here), P2-11..P2-15 artifacts B-F, P2-16 close (P2
  reference-port floor ~4,100 nb, band 4,000-4,400); then P3 full RD; a4d
  deferred. P2-10a abda317 (searched inter decision driver: md_encode_block
  inter spine + product_full_mode_decision over the fast cost; ME +
  injectNewCandidates/injectNewNearestNewCombCandidates/injectMvpCandidatesIi/
  injectGlobalCandidates + mdStage0 + fastLoopCore + real dispatcher + inter
  fast cost; strict-< argmin + MAX_MODE_COST sentinel; G2 dtrace 6 rows,
  case 0 hybrid artifact-cell row with fixture inputs measured on the port
  driver and compiled-SVT fast costs/chosen index, cases 1-5 pure-SVT rows;
  l6 366/366) and P2-10b b84c009 (writeSearchedInterLeafSymbols; optional
  searchedDecision in encodeFrameInterQ; writeInterFrameHeaderV4 +
  assembleTwoFrameTUv4 allow-high-precision bit; encodeSearchedInterFrame;
  artifact A structural_inter_search64.obu 201 B + inter_search64_recon.raw
  6,144 B + -InterSearch 64 gate 6/6 planes; l19 19/19 / 47,123; expected_rdo
  651,517 -> 652,196 -> 652,194 B / 6,497 lines, prefix identical; ctest
  20/20 @ 373.15 s; GATE unchanged 920,805 B / 442 lines; expected_p2search
  60,034 B). Named deviations: reference-border contract (ref planes must be
  edge-extended into padding by at least the MV/subpel reach; 8-px Plane
  padding suffices for this cell; larger-MV cells need a larger UMV-border
  layer); decideInterBlock64 chain stack close to the 1 MB default (l19
  scratch on heap; footprint reduction follow-up); artifact A exercises
  NEARESTMV + NEWMV only (empty AMVP stack). FLAGGED pre-existing lambda
  defect, RESOLVED in P2-10c 9e16193: pipeline::computeRdMult/
  av1LambdaAssignMd pass bit_depth 0/1 (coding_loop_helpers.cpp:1766/:1768)
  while l15_rc::dcQuantQtx expects kEbEightBit=8 (rc_arith.h:338; reference
  EB_EIGHT_BIT=8 at EbSvtAv1Formats.h:102) -> q=-1 -> rdmult floor 3 for
  every qindex; test_coding_loop_helpers.cpp:1201-1211 pins the buggy
  behaviour; P2-10 threads the reference-derived fixture lambda 33,847
  (q=dc_qlookup_QTX[100]=93; rdmult=28,883; factor 150 -> (28883*150)>>7).
  P2-10c 9e16193 switched the l6 chain to the reference bit-depth
  convention 8/10/12 (computeRdMultBasedOnQindex switches on
  l15_rc::kEbEightBit/TenBit/TwelveBit; updateLambda indexes
  rdFrameTypeFactor[bit_depth != kEbEightBit]; av1LambdaAssignMd passes
  kEbEightBit/kEbTenBit) and fixed wrong SvtAv1FrameUpdateType ordinals
  (port KF 0, GF 1, ARF 2, INTNL_ARF 3, LF 4; reference EbSvtAv1Enc.h:181-190
  KF 0, LF 1, GF 2, ARF 3, OVERLAY 4, INTNL_OVERLAY 5, INTNL_ARF 6;
  pd_helpers.h kOverlayUpdate=4/kIntnlOverlayUpdate=5/kIntnlArfUpdate=6, was
  4; pd_driver.h duplicate removed); RED trip 35b 8/8 failed at -1/3, trip
  35c 512/1,792 cross-check bad; GREEN filtered lambda/ordinal tests 10/10 /
  333 assertions; ctest 20/20 @ 377.26 s; GATE/expected_rdo/p2search/
  artifact A unchanged (computeRdMult reproduces 28,883 / lambda 33,847).
  P2-11a efc5168 (per-leaf searched 2x2 driver + neighbour contexts: mbmi
  grid; AMVP stack/DRL + mode_ctx/ref contexts from neighbours
  (setupRefMvList/generateAv1MvpTable/computeInterModeCtxLight); drl_index
  read from s->injCand[candIdx].drlIndex; latent P2-10 n8 fix 8 -> 16; G2
  dtrace2 4 rows: TL NEWMV mv(0,-36) drl0; TR NEARESTMV cost 3067144; BL
  NEWMV mv(-18,-32) drl0; BR NEWMV mv(-26,-32) drl1 cost 62173838; RED
  CHECK(ac.fastCost == r.costs[c]) 62193737 == 62173838, 538 | 536 passed |
  2 failed; GREEN 2/2 cases / 538; ctest 20/20 @ 373.52 s; expected_rdo
  652,194 -> 652,752 B / 6,501 lines (+4 rows, prefix identical)) and
  P2-11b 36d760e (searched 2x2 emission; writeDrlIdx; artifact B
  structural_inter_search64_g32.obu 236 B sha256 EFB41736...4F4046 +
  inter_search64_g32_recon.raw 6,144 B sha256 E5505760...F508FC +
  -InterSearch2 64 gate 6/6 planes + libaom cross-decode; l19 20/20 / 53,791
  three-way test; l6 filtered 8/8 / 13,347; l8 37/37 / 6,566; ctest 20/20 @
  374.82 s; GATE/expected_p2search unchanged) LANDED. FINDING: emitted
  single-ref contexts come from writeRefFrames -> getPredCdfSingleRefP* ->
  xd->neighbors_ref_counts (local p1/p3/p4 in both leaf walks are readback
  bookkeeping only; M2 survived); M2c zeroing xdL7.neighbors_ref_counts
  gives 237 vs 236 B and F1 3,071/6,144 differ; M1/M3/M4 killed by TU
  mismatch + libdav1d error + F1 6,144/6,144. FFMPEG VERSION CORRECTION
  (measured 2026-12-17): ffmpeg on PATH is 8.0.1-full_build-www.gyan.dev
  (libdav1d default), NOT the 8.1.2 named earlier in this file; all four
  decode gates (-Inter 64, -Inter2 64, -InterSearch 64, -InterSearch2 64)
  re-ran exit 0 / 6/6 planes under 8.0.1; content checks are vs committed
  generator recon bytes. Deviations: reference planes still need caller-side
  8-px edge extension; searched cells single-ref LAST 4:2:0 only; NEARESTMV
  MV neighbour-derived (no MV syntax); TX_32X32 luma inter tx-type +
  TX_16X16 chroma unchanged. NEXT: P2-12 artifact C (multi-reference +
  compound). P2-12a a288161 (l7 compound CDFs + writers writeCompGroupIdx/
  writeCompoundIndex/writeCompoundType/writeWedgeIdx/writeWedgeSign/
  writeDiffwtdMaskType/writeCompoundMode; l8 writeSequenceHeaderObuV3
  enableMaskedCompound + writeInterFrameHeaderV5 + bsf3FrameObuV5 +
  assembleThreeFrameTUv5; l6 kMaxRefTypeIdx 29, refListMode 1 = {LAST,
  BWDREF, LAST+BWDREF}, runInterRefsTrace/runInterCompoundTrace, real
  compound/wedge CDF copies; G2 12 refs + 4 cmp rows; l7 101/97,587, l8
  40/6,924; mutations 4/4; expected_rdo 6,501 -> 6,517 lines; ctest 20/20 @
  373.15 s) and P2-12b 6257c43 (multi-ref/compound decision + emission;
  artifact C structural_inter_search64_compound.obu 218 B sha256 5EA64EAC...
  67F1EF + inter_search64_compound_recon.raw 6,144 B sha256 F1B7E76B...
  77771F; -InterSearchC 64 gate 9/9 planes + libaom cross-decode; l19 21
  cases / 60,310 assertions; expected_rdo 657,717 -> 658,222 B / 6,518
  lines; ctest 20/20 @ 373.08 s; GATE/expected_p2search unchanged; l17
  pickInterinterSeg tempMask 2*32*32 -> 2*64*64 fix for 64x64 DIFFWTD masks;
  heap-allocated EcFrameContext/InterFc/FcSyntaxCdfs in
  buildDefaultInterRateTables) LANDED. cmp 16 hybrid row (candidates +
  lumaFastDist from port driver; compiled-SVT costs reproduce the 7
  candidates exactly; DIFFWTD cands 3/5 compoundRate=1745, avg cand 2
  compoundRate=153). Deviations: artifact C decoded block is
  COMPOUND_AVERAGE (group 0); DIFFWTD candidates searched/fast-costed but
  do not win on the average-of-recons fixture; group-1 emission pinned by
  l7 writers + G2 rows + trace only (wedge not signalable above 32x32; a
  decoded masked block needs a 32x32-leaf or 8x8-cell artifact, P2-12d);
  pick_interinter_mask has no compiled-SVT G2 row yet (P2-12c);
  performMdReferencePruning not wired/exercised; svt_aom_calc_pred_masked_
  compound not a separate port (prepareMaskedCompound does the equivalent);
  both inter frames single 64x64 leaf. FLAGGED pre-existing defect, NOT
  fixed (fix as P2-12c, lead sign-off given): UNIDIR_COMP_REFS is 2 in
  src/l16_rdo/rate_est.h:226 and tools/golden_gen/rdo_shims.h:334 but the
  reference enum (definitions.h:1396-1410) has BWDREF_ALTREF_FRAMES = 3 so
  UNIDIR_COMP_REFS = 4; uni_comp_ref_cdf/uniCompRefFacBits dimensions are
  [][1] vs reference [][3]; ~567 expected_rdo rows re-baseline; current
  P2-12 cells use only LAST+BWDREF (comp type 8 = BIDIR) so no artifact is
  affected). P2-12c 440d4ce RESOLVED the UNIDIR defect: UNIDIR_COMP_REFS
  2 -> 4 in rate_est.h/rdo_shims.h + default_uni_comp_ref_cdf extract + G2
  Section 16 uni rows; RED l16 REQUIRE(2==4)/REQUIRE(t.size()==11) 0==11,
  l6 REQUIRE(cdfRows.size()==3) 0==3; GREEN l16 363/363 / 7,066,398, l6
  374/374 / 552,980; ctest 20/20 @ 376.80 s; expected_rdo 658,222 ->
  659,338 B / 6,550 lines (567 changed: icf_comprate 300/320, icf_cost
  99/99, icf_reftype 84/112 rt 8..28, sr_inter_* 84; +32 appended; root
  cause uni loop 3 cols x 3 ctx +12 LCG shifting the fixture stream; fixes
  inter_cost.cpp:195-202 [1]/[2] alias); 14 .obu unchanged. P2-12d fe87e45
  (artifact C2 219 B sha256 7B137ACD...F39332 + recon 6,144 B sha256
  1F0D56A4...71D846D + cmp 17 hybrid row (chosen 3 cost 379919/luma
  5747/chroma 0/compoundRate 1745; cand 2 44882164/4155/153; cand 5
  32605901/1745) + -InterSearchM 64 9/9 planes + libaom cross-decode;
  l19 22/22 / 66,829; l6 374/374; ctest 20/20 @ 373.76 s; expected_rdo
  659,338 -> 659,841 B / 6,551 lines; decoded F2 Y == DIFFWTD_38 blend
  diff 0 vs inverse-mask 1,997/4,096; mutation byte 217 bit 4 -> F2
  2,343/6,144 differ + libaom rejects frame 2; bytes 218/216 -> both
  decoders drop frame 2) and P2-12c mask row c19fbc4 (compiled-SVT oracle
  for pick_interinter_seg DIFFWTD arm: svt_rdo_gen +168 lines, G2 Section
  18 pi_seg 10 rows, l17 replay test_p2_12c_mask_golden.cpp; rows 0,3,5,7,9
  mask_type 0 DIFFWTD_38, rows 1,2,4,6,8 mask_type 1 DIFFWTD_38_INV; RED
  REQUIRE(rows == 10) 0 == 10; expected_rdo 659,841 -> 660,376 B / 6,561
  lines (+10 rows appended, 0 changed; 12d file exact prefix), sha256
  08E16982...4DF8DD; ctest 20/20 @ 373.60 s) LANDED. WEDGE-arm G2 row NOT
  extracted (named blocked: needs precomputed wedge-mask family
  inter_prediction.c:1525-2223 ~700 lines + helpers + shims + init call;
  svt_aom_is_interintra_wedge_used already extracted reads
  wedge_params_lookup[bsize].bits); wedge selection pinned by l17 fixed-sign
  transcription + l7 writer tests / G2 cmp rows 12-15. FLAGGED pre-existing
  defect, NOT fixed (fix as P2-12e): src/l18_picmgmt/cdfavg.h:62
  `constexpr int UNIDIR_COMP_REFS = 9;` and :165 uni_comp_ref_cdf [3][8][3]
  vs reference [3][3][3]; l7 inter_symbols.h:122 already 4. P2-12e 092d933
  RESOLVED it: UNIDIR_COMP_REFS 9 -> 4 (9 is TOTAL_UNIDIR_COMP_REFS), dims
  [3][3][3] (144 -> 54 B, 72 -> 27 elements), other cdfavg constants
  enumerated and matching, AVERAGE_CDF verbatim, no consumer outside l18;
  RED test_encdec new TEST_CASE 9==4 / 9==4 / 144==54 (l18 150/151) then
  touchedCount 8084==8129 (-45 = 3*5*3) fixture updated to 8084/10,406;
  GREEN l18 151/151 / 1,411,203; ctest 20/20 @ 376.90 s; GATE/expected_rdo/
  p2search/15 .obu unchanged. AUDIT FINDING (docs-p2h): at c19fbc4 the l17
  source has 199 TEST_CASEs (198 + new test_p2_12c_mask_golden.cpp, 1 case /
  152 assertions) but build/src/l17_inter/av1_l17_inter_tests.vcxproj
  OMITTED the new file - reported l17 198/198 / 165,666 is a stale-exe
  count, derived true 199 / 165,818 pending reconfigure+rebuild+re-run;
  l6 cmp row 17 adds ~139 assertions -> 553,119 derived (reported 552,980
  is the 440d4ce count). Other corrections: P2-12c rate-bridge RED at :70
  not :69; "first change line 5124" is 0-based (1-based 5,125, last 6,455);
  svt_rdo_gen.c common byte prefix 192,789/192,790; rdo_shims.h:441
  comment cites definitions.h:1367 (reference :1406); l19 comment "Section
  15" vs row emitted by Section 17 via shared cmp_emit; cmp 17 has 7
  candidates (cand 0 234,996,087; cand 1 803,963,872; cand 4 84,378,546;
  cand 6 196,496,743). P2-13a 3c74270 LANDED: OBMC motion mode
  (write_motion_mode, OBMC refinement/injection, OBMC prediction, artifact
  D 272 B sha256 16CAA0FA...E838F4 + recon 6,144 B sha256 82354F1D...BA9B36;
  -InterSearchO 64 12,288 B 6/6 planes + libaom cross-decode; G2 4 dtrace3
  rows expected_rdo 660,376 -> 661,202 B / 6,565 lines, prefix identical,
  sha256 297C3CF9...A01D4; compiled-SVT and port costs match for all 12
  candidates; l6 376/376 / 553,351, l17 199/199 / 165,818 (reconfigure
  confirmed), l8 41/41 / 7,123, l19 23/23 / 73,290; ctest 20/20 @ 373.26 s;
  GATE unchanged; 16 .obu + 5 recon raws). Defects found and fixed while
  wiring: use_accurate_subpel_search 2 -> 3 (USE_8_TAPS) for the OBMC
  subpel tree + convolve::upsampledPred; interFastCostCb single-ref
  ref_frame[1] -1 preserved (was mapped to 0/INTRA_FRAME, making SIMPLE
  and OBMC fast costs identical); l6->l17 component mask translation
  (3 -> 6/7); 8-px reference padding insufficient for BR MV x=72 (8-tap
  reaches 13 px) -> artifact D/l6 fixture edge-replicate 16 px (decoder
  has full UMV border); assembleTwoFrameTUv6 routed through
  bsf3FrameObuV6. RED: l8 compile C2039/C2660 then byte 0x63 vs measured
  0x47 corrected (pins 0x47/bit 45, 89-bit/12-byte allow=1 header, SPS
  byte 6 0x99/bit 55); mutations M1 obmcEnabled=0 (l6 12+ CHECKs, l19 0>0),
  M2 motion_mode forced 0 (l19 TU), M3 switchable bit cleared (l8 3
  failed + l19 TU). Deviations: OBMC only - single-ref LAST, 8-bit 4:2:0,
  EIGHTTAP_REGULAR, non-compound; fast-cost OBMC prediction luma-only,
  emission full mask. WARPED (P2-13b) NOT landed: l8 header/SPS primitives
  pinned (enable_warped_motion bit 55, 89-bit/12-byte allow_warped_motion
  header) and enableWarped only sets the header flag; warped candidate
  injection (wmEnabled/wmUseForMvp, initWmSamples/wmParamsBridge/
  wmMotionRefinement), 3-way motion_mode_cdf emission, warped prediction,
  warped artifact/decode gate NOT wired. P2-13b 2fe6b64 LANDED warped:
  wm_level 1 controls + svt_aom_init_wm_samples + real P2-8
  wmMotionRefinement/wmParamsBridge + 3-symbol motion_mode_cdf + l19 WARPED
  arm; artifact D2 301 B sha256 118EB42B...6263AF + recon 6,144 B sha256
  11229C2F...BF4A81; -InterSearchW 64 12,288 B 6/6 planes + libaom F1
  0/6,144; RED warpedOn=false: l6 CHECK numCands 4==6, numProjRef 0==1,
  motionMode 1==2, fastCost 384369209==384368482 (2 cases / 98 failed
  asserts of 367), l19 REQUIRE 0>0; G2 4 dtrace4 rows, expected_rdo
  661,202 -> 662,336 B / 6,565 -> 6,569 lines sha256 E0EA4640...A5820;
  mutations M1 WARPED->OBMC (F1 1,298/6,144), M2 wmmat+4096 (F1 448/6,144),
  M3 allow_warped_motion=0 (libdav1d invalid data, frame 1 dropped); ctest
  20/20 @ 373.93 s. P2-14a b19692f LANDED GM + GLOBALMV: l5
  global_motion.cpp + l6 global_me.{h,cpp} (gm_level 4 controls,
  MV_8x8 correspondence_from_mvs, RANSAC TRANSLATION..ROTZOOM,
  convertToParams, refineIntegerizedParam+warpError, getShearParams),
  set_global_motion_field (TRANSLATION convert_to_trans_prec*8192 + spec
  wmmat[0]/[1] swap), GLOBALMV injection gmMd[1]/gmWmtype[1]/
  icPcs.gm_wmtype[1], header write_global_motion via
  InterFrameHeaderParams.gmWmtype[8]/gmWmmat[8][6] -> HdrPcs.global_motion
  (header length unchanged); artifact E structural_inter_search64_gm.obu
  1,630 B sha256 840E1244...551AC + inter_search64_gm_recon.raw 12,288 B
  (hash keyframe + inter Y/U/V sha256 0062BD88...0D1304); -InterSearchG
  64 12,288 B 6/6 planes + libaom 0/12,288; RED l5 convertToParams floor
  4/6 failed (model -261120==-262144, -31744==-32768, -64==-66); GREEN l5
  221/221 / 102,080; M1 setGmControlsLevel4 enabled=0 (l6 2 cases / 49
  failed of 272, l19 0>0); M2 swap removed (l6 2 cases / 37 failed of 312,
  l19 0>0); GM-header byte mutations 938^0x40 -> F1 3,536/6,144,
  938^0x20 -> 5,792, 939^0x10 -> 5,984, 939^0x40 -> 4,156, 937^0x10 ->
  frame 1 dropped, 937^0x04 -> 6,096; G2 4 dtrace5 rows, expected_rdo
  662,336 -> 663,011 B / 6,573 lines sha256 7A71446C...F1C16; compiled-SVT
  vs port costs match all 9 measured candidates (dtrace5 row nc 3/2/2/2; the
  commit message's "11" was a miscount - its own cost list covers 3+2+2+2);
  dtrace4 likewise carries nc 2/6/6/6 = 20 measured candidates (the P2-13b
  message's "26" was a miscount - its cost list covers 2+6+6+6); l6 380/380
  / 554,090, l19 25/25 /
  81,509, l8 41/41; ctest 20/20 @ 374.82 s; GATE/p2search unchanged; 18
  .obu + 7 raws. Deviations: GLOBALMV at TL only, translation GM only in
  artifact E (ROTZOOM/AFFINE shear gate unexercised), MV_8x8 gm_level 4
  only (CORNERS/fast9 not wired). Named limitation: inter_emission.cpp:547
  hardcodes writeMotionMode's gm_type_rf0 = IDENTITY while the decision
  fast cost reads real fl.gm_type_rf0 (inter_decision.cpp:1816); D2 has GM
  identity and E has motion-mode flags off, so no current artifact is
  affected, but combined warped + non-identity GM is unexercised. Also
  main_rdo.c:2238-2240 comment says artifact-E GLOBALMV/NEARESTMV MVs are
  (-32,-32) while rows and the l19 oracle are (-32,-16) packed -983072
  (rows win); fast9 source is third_party/SVT-AV1/third_party/fastfeat/
  fast_9.c in this tree. NEXT: P2-14b (ROTZOOM/AFFINE GLOBALMV
  prediction + decode; GLOBAL_GLOBALMV/compound), P2-15 artifact F
  (inter-intra + IFS; may carry wedge-mask extraction/G2 row), P2-16
  close. P2-14b 47a36bb LANDED ROTZOOM GM + shear-quad GLOBALMV: root
  cause was the ported l17_inter::gmGetParamsCost "simplified"
  transcription (global_me_cost.c:24-69) using a fake entropy formula and
  wrong alpha/translation shift model with n=4096 - over-costed ROTZOOM 4x
  (124,928 vs 31,232), so global_me's skip-identity gate rejected ROTZOOM
  (ratio 0.4485 < 0.65 but ratio*paramsCost < 20000 failed) and the
  6-degree fixture fell back to translation; RED test_p2_14b_gm_cost.cpp
  CHECK 124928 == 31232, AFFINE 187392 == 40960, TRANSLATION 47104 ==
  8192; GREEN verbatim recenter_nonneg/recenter_finite_nonneg/
  count_primitive_quniform/count_primitive_subexpfin/
  count_primitive_refsubexpfin (entropy_coding.c:2841-2994), constants
  alpha precision 15, non-translation trans terms GM_TRANS_PREC_BITS=6 ->
  prec diff 10, TRANSLATION GM_TRANS_ONLY_PREC_DIFF + !allow_hp, n =
  GM_ALPHA_MAX+1 = 4097; upscaleWmParams clamp factor
  GM_TRANS_DECODE_FACTOR 16 -> 1<<10; ROTZOOM 31,232 / AFFINE 40,960 /
  TRANSLATION 8,192 / IDENTITY 0; l17 201/201 / 165,833. l19 adapter warp
  arm covers WARPED_CAUSAL (2) OR (wmtype > TRANSLATION and mode 15
  GLOBALMV); motionMode from block_mi.motion_mode. bitstream.cpp
  bsf3FrameObuV3WithParams probe scratch scrub[16] -> scrub[256] (19-byte
  ROTZOOM V6 header overflowed; E2 driver crashed 0xC0000409); l8 pins the
  19-byte header + 50-byte TU, l8 42/42 / 7,169. G2 dt6_emit +
  emit_inter_grid_gm_rot_decision: gmrot row (applied 1, ROTZOOM 2, est 2,
  64 correspondences, refSad 91,890) + 4 dtrace6 rows; expected_rdo
  663,011 -> 663,938 B / 6,573 -> 6,578 lines (+5 rows, prefix identical,
  sha256 5DE2B78C...3CCD33); 12 candidates (4 leaves x 3) match compiled
  SVT; DRL stack weights 0/688/688,644/688,688,4; pipeline 382/382 /
  554,466. Artifact E2 1,724 B sha256 EC6C177E...F4F27C + recon 12,288 B
  sha256 53435F4E...1D585F; l19 26/26 / 83,322 three-way pin; -InterSearchG2
  64 12,288 B 6/6 planes + libaom 0/12,288; RED decode gate (adapter arm
  disabled predMode 15 -> 99) F1 5,926/6,144 differ; byte mutations
  937^0x40 (frame 1 dropped; libaom zero_bit out of range), 939^0x04
  (dropped), 943^0x10 (dropped), 940^0x20 (F1 4,881/6,144 differ); M5
  TRANSLATION swap applied to ROTZOOM -> l6 field wmmat[0] 229,376 ==
  -221,184, GLOBALMV MV -2,621,400 == 1,048,561, luma 105,458,896 ==
  1,675,360; M6 shear gate drops wmtype>TRANSLATION arm -> l6 12 asserts
  fail, TL GLOBALMV luma 2,253,936 == 1,675,360; ctest 20/20 @ 375.10 s;
  GATE/p2search unchanged; 19 .obu + 8 raws. Deviations: ROTZOOM only
  non-translation model end to end; AFFINE and gm_level 5/CORNERS/fast9
  not wired; GLOBALMV + ROTZOOM only; single-ref LAST 8-bit 4:2:0
  EIGHTTAP_REGULAR 64x64 q100 one tile; gm_type_rf0=IDENTITY limitation
  stands (E2 switchable 0); E2 GM header V6-only. P2-15a 51e0ab7 LANDED
  interpolation filter search (IFS) + artifact F1: l8
  writeSequenceHeaderObuV3/bsf3SequenceHeader gain
  enable_interintra_compound + enable_dual_filter, InterFrameHeaderParams
  interpolationFilter/enableInterintraCompound/enableDualFilter;
  switchable V6 header 11 bytes 30 e0 20 00 00 6d 90 00 00 02 00, SPS
  payload ...98 30 21; l6 InterDecisionInput.enableIfs, header filter
  SWITCHABLE(4) + IFS_MDS0, interpolation_filter_search inside
  interPuPredictionAv1, pack written back blockMi.interpFilters ->
  fastCand.interp_filters -> trace/grid/ClBlk, switchable rate in
  svtAomInterFastCost; two missing surfaces landed after first-probe
  SIGSEGV: 8-bit y_dequant_qtx rows from l15_rc::dcQuantQtx/acQuantQtx, and
  InterCtxXd.mi = current cell slot &l16Grid[miRow*16+miCol] (context
  indexes mi[-1]/mi[-miStride]); emission writes
  entropy::writeMbInterpFilter after the motion-mode block; l19
  encodeSearchedInterIfsFrame; l6 384/384 / 554,731, l8 43/43 / 7,246, l19
  27/27 / 83,614; artifact F1 structural_inter_search64_ifs.obu 234 B sha256
  86FAF15F...AA6460 + recon 12,288 B sha256 BD54CF5B...76F7; -InterSearchF
  64 12,288 B 6/6 planes + libaom 0/12,288; G2 dt7_emit +
  emit_inter_grid_ifs_decision, 4 dtrace7 rows, 7 candidates match compiled
  SVT; expected_rdo 663,938 -> 664,574 B / 6,578 -> 6,582 lines, prefix
  identical, sha256 D60A23D9...1F73F1; GATE/p2search unchanged; ctest
  20/20 @ 373.93 s; 20 .obu + 9 raws. Mutations M1 omitted filter (l19 233
  != 234, F1 dropped), M2 header filter 0 (F1 dropped), M3 symbol 0 vs
  SMOOTH (F1 1,297/6,144 differ), M4 enableIfs=0 (oracle rejects), M6
  ifs_level=0 (l6 15/265 assertions), M7 SPS interintra bit (l8), M8 header
  filter regular (l8 8 asserts). Deviations: single-ref LAST 2x2-of-32x32
  8-bit 4:2:0; enable_dual_filter=0 (one filter symbol per leaf,
  single-direction sets only; 9-set dual arm not exercised); header filter
  only 0 or 4; F1 enable_interintra_compound=0. P2-15b inter-intra NOT
  landed: inter-intra is NOT signalable on 64x64 - reference
  svt_aom_is_interintra_allowed (entropy_coding.c:4923-4928) requires
  bsize >= BLOCK_8X8 && <= BLOCK_32X32 (port twin isInterIntraAllowedBsize
  at src/l16_rdo/rate_est.cpp:1033-1035); getIiMask(BLOCK_64X64, 0) ==
  nullptr pinned at test_enc_prediction.cpp:1189; intrapred_buf is 32*32
  per mode (md_process.c:366) -> F2 must be a top-left 32x32 leaf.
  is_interintra_wedge_used(BLOCK_32X32) is true (wedge_params_lookup[
  BLOCK_32X32].bits = 4, inter_prediction.c:2011), so a non-wedge 32x32
  inter-intra block still emits wedge_interintra flag 0; wedge mask family
  + wedge-arm G2 row remain named gaps. NEXT: P2-15b inter-intra per
  blueprint (l7 3 CDF defaults + writeInterIntraBlock; l6 ii injection/
  prediction/emission top-left-only, intrapredBuf 128, combineInterintra
  via l17; SPS enable_interintra_compound; l19 adapter; 4 dtrace8 rows;
  artifact F2 structural_inter_search64_interintra.obu; -InterSearchII 64).
  P2-15b e75d75b LANDED inter-intra on the top-left 32x32 leaf + artifact
  F2 (27 files; l7 3 mechanical extracts from cabac_context_model.c:375-391
  + InterFc families + writeInterIntraBlock mirroring
  entropy_coding.c:5241-5269; l6 enableInterintra, top-left real
  unavailable-edge intra predictors DC 128 / V 127 / H 129 / SMOOTH from
  above 127 / left 129 / corner 128 via intra::buildIntraPredictors (a
  deliberate deviation from the briefed constant-128), II fast-cost fields,
  emission after MV suffix before motion-mode; l19 adapter II blend arm;
  RED compile C3861/C2039 then l19 artifact REQUIRE(false); M1-M4 mutations;
  artifact F2 333 B sha256 18A08D8E...F520896 + recon 12,288 B sha256
  E2DAA337...DBE2AA; -InterSearchII 64 12,288 B 6/6 planes + libaom
  0/12,288; dtrace8 4 rows / 10 candidates; expected_rdo 664,574 -> 665,380
  B / 6,582 -> 6,586 lines, prefix identical, sha256 848C7B3B...941B1F;
  l6 386/386 / 555,030, l7 103/103 / 97,676, l8 43/43 / 7,246, l19 28/28 /
  84,027; ctest 20/20 @ 373.69 s; 21 .obu + 10 raws; deviations: II TL
  only, non-wedge only, EIGHTTAP_REGULAR, no hbd/IFS+II combo).
  P2-16 CLOSE (2026-12-17, docs/p2_close_2026-12-17.md): P2-1..P2-16 = 56
  commits cd0e086..e75d75b; measured src/ added 26,227/del 228 across 119
  files; non-test 12,370/199 across 61 files (l6 4,601; l16 2,620; l19
  2,214; l5 1,239; l17 1,096; l8 304; l7 294; l18 2); tests 13,857/29
  across 58 files; 21 .obu + 10 raws; 21 decode gates; expected_rdo 371,537
  -> 665,380 B / 5,111 -> 6,586 lines; design estimate ~4,100 nb reference
  port (band 4,000-4,400) vs measured non-test added 12,370 lines
  (different measures; no ledger move claimed). Remaining gaps:
  wedge mask family + WEDGE-arm G2 row; AFFINE GLOBALMV; gm_level
  5/CORNERS/fast9; dual-filter IFS 9-set; hbd; TR/BL/BR II; multi-tile;
  lossless; >16-px edge extension; performMdReferencePruning; combined
  WARPED + non-identity GM. NEXT: P3 full RD (docs/p3_full_rd_design_2026-
  12-17.md + additive RD-cost oracle slices in flight; then switch-over with
  deliberate re-baseline), P4/P5, FFmpeg. P3 STARTED (clean stop at 8ffa80f):
  design docs/p3_full_rd_design_2026-12-17.md 8d7a217 (unported-A4
  inventory, data flow, P3-1..P3-10 plan, switch-over/re-baseline plan);
  P3-1 6bbd2f3 full-RD cost surface: new src/l16_rdo/rd_cost.{h,cpp} ports 7
  rd_cost.c functions verbatim = 278 nb; two latent W25 TX-domain defects
  fixed (TX_SIZES 4->5, MAX_TX_CATS 3->4, TXFM_PARTITION_CONTEXTS 15->21,
  txfmPartitionContext formula; txsizeToBsize identity -> reference
  BlockSize map); new oracle golden_p3rd separate from G2 (G2 rdo_shims
  keeps reduced TX domain baked into P2-6 rows): expected_p3rd.txt 59 rows /
  9,981 B sha256 341C8623...8D9DE8; RED C1083 'rd_cost.h' missing; P3-1
  7/7 / 8,338, l16 370/370 / 7,074,686, ctest 20/20 @ 380.17 s, 11/11
  mutations killed. P3-2 8ffa80f per-quadrant source-to-recon distortion:
  new src/l6_pipeline/rd_dist.{h,cpp} ports
  calc_scr_to_recon_dist_per_quadrant (50 nb); golden_p3rd Section 5 rd_quad
  12 rows -> expected_p3rd 71 rows / 10,701 B sha256 F54316AA...52488930;
  RED C1083 'rd_dist.h' missing; P3-2 2/2 / 106, l6 388/388 / 555,136, ctest
  20/20 @ 382.98 s, 10/10 mutations killed. At 8ffa80f: GATE 920,805/442
  diff 0; golden_rdo 665,380 B / 6,586 lines diff 0; golden_p2search
  60,034/665 diff 0; golden_p3rd 10,701 B / 71 lines diff 0; 21 .obu + 10
  raws clean. Deviations: inter_rate_bridge new tx CDF rows (cat 3, ctx
  15..20) uniform placeholders until P3-7 real defaults + allowUpdateCdf;
  lossless gates fold false (CONFIG_ENABLE_LOSSLESS 0); G2 world untouched
  (test_rdo_golden legacy 3/15 fill). NEXT: P3-2b txb_estimate_coeff_bits_pd0
  (108 nb) -> P3-3 coding_loop_context_generation + init_fast_loop (25 nb)
  -> P3-4 full_loop_core single-DCT -> P3-5 product_full_mode_decision ->
  P3-6 TX search -> P3-7 config/stats (real tx CDF defaults) -> P3-8 CFL ->
  P3-9 partition search -> P3-10 switch-over + deliberate re-baseline
  (expected_rdo/GATE/p2search/21 .obu/21 gates; dtrace..dtrace8 30 rows +
  cmp 16/17 hybrid rows to revisit; Sections 1-13,16 + pi_seg expected
  stable); then P4/P5, FFmpeg. No switch-over or re-baseline started; no
  new .obu; 21 artifacts unchanged.
  P4/P5/P6 DESIGN (332032b, docs/p4_p5_p6_design_2026-12-17.md, 84,413 B /
  805 lines): measured remaining-gap inventory + ordered plan. P4 =
  assembly + parameterization + verification (header parameterization
  P4-1 with zero-invention oracle reproducing all 21 artifacts' SPS/frame
  headers byte-for-byte; level derivation 132 nb P4-2; generic recursive SB
  walk + A5 emitters P4-3; multi-tile P4-4; cross-frame A5 extras 198 nb
  P4-5; multi-frame all-intra -> low-delay P -> RA GOP P4-6/7; C ABI
  src/l20_api + CLI + y4m/IVF P4-8; lossless P4-9; hbd P4-10a/b/c; settings
  matrix + tools/verify_stream.ps1 + conformance_matrix.ps1 P4-11; RC
  l15_rc WIRED=0 P4-12). P5 = filter symbols + CDF/state 160 nb (P5-1),
  header/config (P5-2), deblock (P5-3), CDEF + svt_sb_compute_cdef_list
  44 nb (P5-4), restoration (P5-5), combined+grain+superres (P5-6), filter
  decision parity after P3-10 (P5-7), close (P5-8). Measured gaps: A5
  genuine portable 1,637 nb (P4 1,477 = P4-3 1,147 + P4-5 198 + P4-2 132;
  P5 160); P4 extra hbd qtx 68 + hbd A3 242 + app ports 341; reference
  driver walls not ported 5,804 nb; P5 library remainder
  svt_sb_compute_cdef_list 44 + ~1,200 A8 parks; P3 remainder derived
  ~7,679 nb A4 (8,007 - 278 - 50). Finding: "pinned
  CONFIG_ENABLE_HIGH_BIT_DEPTH=0" is a PORT FOLD, not the vendored default
  (EbConfigMacros.h:25-33,174-176 non-RTC = 1; 10/12-bit qtx tables live at
  inv_transforms.c:3374-3410,3428-3464) -> hbd is P4-10a/b/c, not permanently
  parked. Decode acceptance for filtered artifacts: commit encoder filtered
  recon (--recon) for per-plane content-1:1 via ffmpeg libdav1d and
  -c:v libaom-av1; decoded != unfiltered recon proves filter active.
  aomdec/dav1d binaries are NOT on PATH (only ffmpeg 8.0.1 libdav1d +
  libaom-av1); DoD "aomdec + dav1d + ffmpeg" wording needs aomdec installed
  or a ratified two-decoder definition. Stale PARKED comments contradict
  landed code in src/l10_filters/restoration_pick.h, src/l10_filters/cdef.h,
  src/l6_pipeline/pd_helpers.h (repair-on-touch). P6 = six-checkpoint DoD
  (0/6 met); P7 = FFmpeg phases 0-6; target Layer A C ABI + CLI -> .obu/.ivf
  decoded by ffmpeg, then Layer B native AVCodec av1_gpu with CUDA context
  adoption. P3-2b e65830b LANDED coefficient-cost chain: txbEstimateCoeffBitsPd0
  (rd_cost.c:1206-1231, 23 nb) + txbEstimateCoeffBits (:1233-1328, 85 nb) over
  costCoeffsTxb/costSkipTxb; 179 non-blank port lines in rd_cost.{h,cpp} + 20
  in rate_est.{h,cpp}; golden_p3rd Sections 6-9 txb 95 / txb_pd0 76 /
  txb_comp 5 / txb_upd 8 = 184 rows; expected_p3rd 71 -> 255 rows / 10,701
  -> 21,819 B sha256 86668997...F5D4844; two latent defects fixed:
  FcTokenCdfs/coeffFacBits TX_SIZES 4 -> L16_TX_SIZES 5 (pipeline.cpp l7
  token copy truncated the 5th table; TX_SIZES stays 4 as G2 tag so
  expected_rdo unchanged) and estimateCoefficientsRate missing the reference
  AOMMIN(tx_size,TX_32X32) coeffBrCdf clamp (md_rate_estimation.c:554; lps
  cost differed for txs_ctx 4, 1,077 ints; test_rate_est oracle fixed, loop
  5, brRate[4] -> [4+1]); RED C2065 kMaxTxSquare / first row CHECK 0 == 12226;
  GREEN P3-2b 6/6 / 875, l6 394/394 / 556,011, l16 370/370 / 7,076,629,
  ctest 20/20 @ 377.99 s; 16/16 mutations. P3-3 ecbf2b6 LANDED coding-loop
  context generation: codingLoopContextGeneration 19 nb +
  productCodingLoopInitFastLoop 6 nb + 4 inter_ctx getters (getSkipContext 7,
  getKfYModeCtx 17, getSkipModeContext 7, getIntraInterContext 15) +
  intraModeContext table 15; md_core.cpp file-local isInterSinglerefMode
  dropped -> l16_rdo::isInterSinglerefMode; golden_p3rd Section 10 ctxgen
  24 rows; expected_p3rd 255 -> 279 rows / 21,819 -> 24,183 B sha256
  B0B16575...A21175; fixture rework (first draft entangled availability with
  inter/intra so M17 survived; now 21/21 die); RED C2182 InterBlockMi / first
  row CHECK 81 == 0; GREEN 2/2 / 401, l6 396/396 / 556,413, l16 370/370 /
  7,076,630, ctest 20/20 @ 375.64 s. 1caa85a docs-only: P3-4 state/plan
  (measured spans recon luma 58 nb, recon 195 nb, perform_dct_dct_tx 308 nb,
  full_loop_core 166 nb). At 1caa85a: GATE 920,805/442 diff 0; golden_rdo
  665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
  24,183/279 diff 0 (10,701-byte prefix vs 8ffa80f identical); 21 .obu + 10
  raws clean; ctest 20/20 @ 375.64 s. Deviations: tx CDF placeholders not
  read by ctxgen/full_cost -> P3-7; one transient l6 standalone run
  (svtPmeSadLoopKernel 4067==4066, passed in isolation and next two full
  runs) flagged as possible pre-existing order/uninit flake; HBD wording
  corrected (port 8-bit fold, not a reference pin). NEXT: P3-4 full_loop_core
  -> P3-5 product_full_mode_decision -> P3-6 TX search -> P3-7 config/stats
  -> P3-8 CFL -> P3-9 partition search -> P3-10 switch-over + re-baseline;
  then P4/P5/P6/P7. P3-4 2ef76a3 LANDED full_loop_core single-DCT path:
  av1_perform_inverse_transform_recon_luma/_recon, perform_dct_dct_tx,
  full_loop_core, svt_aom_full_loop_uv, get_start_end_tx_depth (txs-off),
  skip_chroma_rate_est, get_effective_ac_bias + helpers as pipeline::mdc::
  in md_core.cpp/h + rd_cost.h = 834 nb production; test 1,008 lines/897
  nb; oracle gen +951; kComponent* moved to l16_rdo/full_loop.h;
  FlCtx/MdCand/MdCandBf gain the full-loop window; mdStage1/2/3 call
  (ctx->fullLoopFn ? ctx->fullLoopFn : &fullLoopCore); drivers leave
  fullLoopFn null so P2 decision path unchanged and 21 .obu + 10 raws
  byte-identical; bindRealFullLoopLeaves binds real leaves
  (estimateTransformN2 + quantizeInvQuantize + invTransformReconWrapper;
  fixtures injectable via FlCtx::fullLoopLeaves). Bugs caught:
  blk_y_has_coeff uint8 -> uint16 (reference uint16; 0xA5A5 rows) and
  missing init-time buildTxOrg() in oracle + replay (TU origins (0,0)).
  Golden_p3rd Section 11 30 rows (fl_recon_luma 5, fl_recon 5, fl_tx 6,
  fl_loop 14; FNV-1a 64 digests; 0x5A sentinels; fixture leaves exact
  formulas in oracle+replay; rest reference verbatim; TXS/TXT/CFL/chroma-
  detector/WM/ac_bias/SSIM/bypass_encdec assert-gated); real-leaf bridge
  tests (nonzero 32x32 inter leaf; zero-residual skip-mode 1190/18/0/
  skip_mode 1; mdStage3-null == fullLoopCore). RED C2039
  'bindRealFullLoopLeaves' / C3861 fullLoopCore; first run after port 3/8
  cases, 28/401 asserts (coeffRateEstLvl=1: 1,439,241 == 444,428; chroma
  residual stride bug in test) fixed; 11/11 mutations; l6 406/558,139, l16
  370/7,076,636, ctest 20/20 @ 376.34 s; expected_p3rd 24,183/279 ->
  27,418/309 sha 9D067E33...ED32. P3-5 5d2778d LANDED
  product_full_mode_decision: full_mode_decision.{h,cpp} + test; 213 nb +
  CMake 2; MdCand.drl_index + wm_params[2]; strict-< first-min over
  full_cost gated stage3_total_count > 1; unipred bias
  cost*uni_psy_bias[qp]/100 when sharpness unipred_bias && is_noise_level;
  RDCOST unless pd_pass==PD_PASS_1 && fixed_partition; BlockModeInfo
  projection; INTER drl_index/compound-average assert/predmv/wm copy/
  pd_pass1 inter_mode_ctx + av1DrlCtx; INTRA palette no-copy +
  skip_mode_allowed=0; TX skip_mode |= !block_has_coeff, candidate y/u/v
  clear, skip, tx_type/tx_type_uv, eob/quant_dc; Section 12 31 rows
  (full_md_drl 12 + full_md 19); first complete build passed (2/1,325) with
  first-build-pass rule satisfied by 24/24 mutations; l6 406/558,139, l16
  370/7,076,636, ctest 20/20 @ 388.93 s; expected_p3rd 27,418/309 ->
  34,388/340 sha 880F37EA...C34F. At 5d2778d (Lead-verified): GATE
  920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0; golden_p2search
  60,034/665 diff 0; golden_p3rd 34,388/340 diff 0 (24,183 prefix vs
  1caa85a identical); 21 .obu + 10 raws clean. Deviations: P3-4 cropping
  unexercised (2x2 32x32 fills 64x64), fixture leaves not real transform
  math (bridge covers 1 leaf + chroma + zero-residual row), gated arms to
  P3-6/P3-7/P3-8/P3-10; P3-5 SSIM two-pass gated, palette pmi/color_idx_map
  copy gated (P4), compound pd_pass1 winner gated, generate_md_stage_0_cand
  not re-oracled, 32x32 rows only, wm alpha/beta/gamma/delta not oracled.
  Cumulative P3 1,508 nb of >= 9,619 nb A4; remainder >= 8,111 nb. NEXT:
  P3-6 TX search (golden_p3rd Section 13 full_tx) -> P3-7 config/stats +
  real tx CDF defaults -> P3-8 CFL -> P3-9 partition -> P3-10 switch-over +
  re-baseline; then P4/P5/P6/P7. P3-6 27fa48a LANDED DCT-only TX search: 552
  added non-test src lines (md_core.cpp 497, md_core.h 55) + CMake 2;
  tests +816; golden_gen +1,755 (svt_p3rd_gen.c 5,708 -> 6,752 lines /
  341,079 -> 399,046 B; main_p3rd.c +531/-5; p3rd_shims.h +93/-21;
  extract +19); getEndTxDepth (:4059-4071), searchDctDctOnly (:4475-4503),
  getStartEndTxDepth all arms (:6635-6674), initTxCandBf (:5039-5146),
  updateTxCandBf (:5148-5220), DCT-only txTypeSearchDctOnly (:4534-5037),
  performTxPartitioning (:5222-5371), fullLoopCore dispatch (:6817-6890),
  shared flFullCostCtx; rightSignedShift (definitions.h:547) also fixes
  latent P3-4 negative-shift UB at TX_64X64 spatial=0. Golden_p3rd Section
  13 = 68 rows (tx_dct_only 22, tx_start_end 19, full_tx 27); expected_p3rd
  340 -> 408 rows / 34,388 -> 44,492 B sha C6722D8A...AFCC70. RED LNK2019
  unresolved searchDctDctOnly + LNK1120; during port full_tx case 3 failed 9
  asserts, then 64x64 negative shift, then initTxCandBf residual copy
  (int16 stride as bytes): 120 -> 41 -> 9 -> 0 failed. GREEN P3-6 3/3 /
  1,062; P3-4 8/8 / 417; ctest 20/20 @ 376.92 s (first run 19/20: l16 stale
  byTag.size()==16 fixed 16 -> 19); 10/10 mutations. Deviations: intra TXS +
  multi-type TXT are named P3-6b assert gates; ac_bias/ssim gated;
  updateTxCandBf quant_dc_y 16 bytes vs ref 64-byte over-copy; TX_64X64
  TX-domain distortion uses ref stride/cap 32. FLAGGED pre-existing P3-1
  defect NOT fixed: reference sets xd->n8_w/n8_h = mi_size_wide/high =
  bwidth>>2/bheight>>2 (adaptive_mv_pred.c:1061-1062,
  entropy_coding.c:4704-4705) while P3-1 fixture and rd_cost.cpp:188 use
  >>3; TX costs identical (n8_w/n8_h only drive set_txfm_ctxs after bits);
  only TX_MODE_SELECT write-back fills 4 of 8 entries; P3-6 full_tx rows
  4,5 set bsize>>3 to stay P3-1-consistent; fix forward at P3-10 re-baseline
  (>>2 + re-baseline fc_txsz/fc_txsz_wrap/full_tx 4,5). P3-7a 964107d LANDED
  real default tx_size_cdf/txfm_partition_cdf: 78 added / 68 net non-test
  src lines + CMake 3 (inter_symbols.h +16, inter_symbols.cpp +15, new inc
  txfm_partition_cdfs_default.inc 7 + tx_size_cdfs_default.inc 7;
  inter_rate_bridge.cpp +19/-12, .h +14/-10; test_p3_7_tx_cdfs.cpp +166;
  extract_tx_cdfs.ps1 95; tx_cdfs_ref.inc 18; main_p3rd.c +66; expected_p3rd
  +4). Extracts copy cabac_context_model.c:587-592 and 666-671 verbatim
  (AOM_CDF-only + ASCII validated); bridge replaces P3-1 uniform loops with
  copyFamily + 2 static_asserts; initFrameRateTables derives real
  txSizeFacBits/txfmPartitionFacBits (md_rate_estimation.c:228-236).
  Golden_p3rd Section 14 = 4 tx_cdf rows; expected_p3rd 408 -> 412 rows /
  44,492 -> 44,628 B sha 2B97AB04...3F53ECB. RED first complete replay 2
  cases / 0 passed / 2 failed, 28 asserts / 13 failed (restored files kept
  pre-split mtimes, MSBuild skipped -> touch + rebuild); then SIGSEGV stack
  overflow (InterRateTables on stack -> heap). GREEN P3-7 2/2 / 114; l6 P3*
  25/25 / 4,305; l7 103/103 / 97,676; l16 370/370 / 7,076,640; ctest 20/20
  @ 376.93 s; 6/6 mutations. Deviations: bridge families outside l7 split
  stay uniform (y_mode/cfl_*/restore/intrabc); oracle + l7 tables share the
  extract script but are two independently committed copies. At 964107d
  (Lead-verified): GATE 920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0;
  golden_p2search 60,034/665 diff 0; golden_p3rd 44,628/412 diff 0
  (34,388/44,492/44,628 prefix chain identical); 21 .obu + 10 raws clean.
  Cumulative P3 added non-test src lines 2,138; remainder >= 7,481 nb
  (9,619 - 2,138 in the added-lines convention). NEXT: P3-7b config/stats ->
  P3-8 CFL -> P3-9 partition -> P3-10 switch-over + re-baseline; then
  P4/P5/P6/P7. P3-7b fae3c5d LANDED default mode-decision-config
  composition + coeff-level derivation: src/l16_rdo/mode_config.{h,cpp}
  +758 nb (cpp +600, h +158): MdCfgPcs/MdCfgOut/deriveMdCfgDefault (118x42
  -> 61 outputs: rdoq/cdf/hp-mv/hierarchical-mv/obmc/switchable/txt/lambda/
  nsq/depth-removal/IQ/pme-subpel/dlf/r0-modulation/mfmv),
  deriveIntraCoeffLevel/deriveInterCoeffLevel (36 rows); 12 files
  +3,887/-9; golden_p3rd Section 15 mode_cfg 118 + coeff_lvl 36;
  svt_p3rd_gen.c 453,993 B / 7,497 lines; expected_p3rd 44,628/412 ->
  72,782 B/566 rows sha 992BEB09...882223. RED C2039/C3861/C2737/LNK2019 x3
  + LNK1120: 3; first full build only the 4 hand-written pin asserts
  failed. GREEN 4/4 / 7,656; l16 374/374 / 7,084,298; l6 411/411 / 559,337;
  ctest 20/20 @ 375.93 s; 16/16 mutations; one equivalent switchable-obmc
  variant replaced/documented; fixture r0=0.40 at tl2, enable_dlf_flag=2 at
  ENC_M12. Decision: update_stats/update_part_stats NOT landed -> P3-7c
  (runs only in update_b/update_se tail + encode_sb; CDF writes consumed at
  next SB/frame boundary; P3-10 consumes config composition +
  sigDerivEncDec* + av1LambdaAssignMd, not update_stats; P3-7c needed for
  multi-SB/multi-frame CDF parity P4-3/P4-6); rtc/allintra dispatchers P4;
  hbd_md pinned 0. P3-8a 7fc81f1 LANDED CFL kernels + cost/alpha: new
  src/l6_pipeline/md_cfl.{h,cpp} +385 nb (h 75, cpp 310) + md_core.h +10;
  cflIdxToAlpha, cflPredictLbd, cflLumaSubsampling420Lbd, subtractAverage,
  computeCflAcComponents, av1CostCalcCfl, mdCflRdPickAlpha;
  svt_aom_get_intra_uv_fast_rate already = l16 getIntraUvFastRate
  (rate_est.cpp:1819); cfl_uvrate replays it; MdCand cfl_alpha_idx/
  cfl_alpha_signs; FlCtx predBufQ3/scratchPrediction/cflItrTh/
  allowScreenContentTools/allowIntrabcFrame. Scope finding: CFL arm gated
  !is_inter && md_stage == MD_STAGE_3 && cfl_ctrls.enabled && max(bh,bw) <=
  32 (product_coding_loop.c:6880-6896); every P3-10 candidate is inter or II
  -> CFL NOT on P3-10 64x64 inter-grid critical path; reachable at
  intra-MDS3 (P4 keyframe path) or if candidates admit intra; driver wiring
  P3-8b deferred. Golden_p3rd Section 16 = 455 rows (cfl_alpha 256,
  cfl_predict 126, cfl_ac 7, cfl_ac_comp 7, cfl_cost 33, cfl_pick 6,
  cfl_uvrate 20); expected_p3rd 72,782/566 -> 91,495 B/1,021 rows (+455,
  29 tags; 72,782-byte prefix byte-identical) sha 4656DB8B...2449C9. RED
  C1083 md_cfl.cpp/md_cfl.h; then oracle bug (emit_cfl_ac_comp read fl.geom
  before fl_prep_luma_tx rebuilt it; CflTemp -2103029996871094193 vs
  4600079969360507637) and port defect (CB/Cr zero loops c<3 on [2][2] ->
  stack-cookie 0xC0000409 at av1CostCalcCfl return; fixed c<2). GREEN 8/8 /
  1,982; l6 419/419 / 561,326; l16 374/374 / 7,084,312; ctest 20/20 @
  375.71 s; 16 mutations killed; survivors M12/M12b itr_th guard (> vs >=)
  not discriminated (in all 6 pick rows c=0 improves; itr_th pinned by
  M16/M17), M15 equivalent (CB call with COMPONENT_CHROMA; av1_cost_calc_cfl
  discards Cr half). Deviations: four CFL/uv rate families are deterministic
  fixture fillers (fill_cfl_rate_families), not default-CDF-derived;
  cfl_uvrate palette maps palette_info != NULL && palette_size > 0 ->
  paletteSize[0/1]; hbd twins gated; cfl_prediction/
  check_best_indepedant_cfl gated; search_best_independent_uv_mode not
  started. Pre-existing l6 flake FIXED in 7fc81f1: test_coding_loop_driver
  encodeB recon16 8,192 B / recon8 4,096 B while writing 4:2:0 u/v at byte
  offsets 8,192/12,288 and 4,096/5,120 -> heap OOB (SIGSEGV ~1/6 runs; hit
  at P3-7b HEAD and once in ctest); fixed recon16 12,288 B (y 8,192 + u
  2,048 + v 2,048), recon8 6,144 B (4,096 + 1,024 + 1,024), recon16_v
  offset 10,240; 25/25 stress runs pass. At 7fc81f1 (Lead-verified): GATE
  920,805/442 diff 0; golden_rdo 665,380/6,586 diff 0; golden_p2search
  60,034/665 diff 0; golden_p3rd 91,495/1,021 diff 0 (44,628 and 72,782
  prefixes identical; 24,183-chain); 21 .obu + 10 raws clean. Cumulative P3
  added non-test src lines 3,291 (2,138 + 758 + 395); remainder >= 6,328
  nb. NEXT: P3-9 partition search -> P3-10 switch-over + re-baseline; then
  P4/P5/P6/P7. P3-9a 66765be LANDED partition search foundations: new
  src/l6_pipeline/md_partition.{h,cpp} (h 149, cpp 204 = +353 nb) +
  test_p3_9_partition.cpp (388 non-blank) + CMake; pipeline::mdp::
  updatePartNeighs (product_coding_loop.c:10638-10650) + testDepth
  (:10788-10933) verbatim over PartCtx/PartTree/PartScan/PartBlk with
  PartCallbacks walls (resetParams, initBlock, skipProcessingNsq,
  fasterMdSettingsNsq, updateRedundant, encodeBlock, updateAllNeighbourArrays,
  copyNeighbourArrays). Golden_p3rd Section 17 = 3 tags / 91 rows (part_ctx
  10, part_rate 47, part_depth 34); expected_p3rd 91,495/1,021 -> 100,566 B
  /1,112 rows (91,495 prefix identical) sha 001F1E0D...41B42A; gen
  svt_p3rd_gen.c 480,948 -> 499,790 B (+397 LF); p3rd_shims.h 72,809 B;
  main_p3rd.c 220,402 B. RED LNK2019 updatePartNeighs/testDepth + LNK1120:
  2; first complete build 2 hand-written part_rate pins wrong (128x128
  table for 64x64 bottom; ctx 12 vs 15; measured 746 = 300+15*29+11, 665 =
  200+15*31); fixed -> 4/4 green. GREEN 4/4 / 958; l6 423/423 / 562,290;
  l16 P3 filter 11/11 / 16,032; ctest 20/20 @ 375.19 s; 26/26 mutations
  (combined M15 tie; equivalents documented). Deviations: partition rate
  tables + child costs deterministic fixtures (real family wired P3-10);
  NSQ/update_redundant/neighbour/sig_deriv callbacks record-only until
  P3-9b; blk_geom_mds folded; doMdRecon re-derived via l16_rdo::doMdRecon;
  SliceType ordinal B=0/I=1; 8x8 boundary unexercised; tie semantics. At
  66765be (Lead-verified): GATE 920,805/442 diff 0; golden_rdo
  665,380/6,586 diff 0; golden_p2search 60,034/665 diff 0; golden_p3rd
  100,566/1,112 diff 0; 21 .obu + 10 raws clean. Cumulative P3 added
  non-test src lines 3,644; remainder >= 5,975 nb. P3-9b scope accepted:
  full-MD test_split_partition + svt_aom_pick_partition + from_part_to_shape
  + md_update_all_neighbour_arrays_multiple + eval_sub_depth_skip_cond1 +
  real NSQ/neighbour callbacks; PD0/LPD1 arms -> P4; P3-9a Section 17 rows
  stay additive. P3-10 switch-over in flight (PinStage0 arm ->
  MDS1..MDS3 fullLoopCore + performTxPartitioning/searchDctDctOnly +
  productFullModeDecision + bindRealFullLoopLeaves; av1LambdaAssignMd
  lambda; n8_w/n8_h >>2 fix + re-baseline fc_txsz/fc_txsz_wrap/full_tx 4,5;
  expected_rdo Sections 14-15 30 rows + cmp 16/17 + pi_seg expected to
  move; pure-SVT Sections 1-13,16 byte-identical; new dtrace9 rows;
  searched artifacts + recon raws + all decode gates regenerated under
  ffmpeg 8.0.1 + libaom; GATE + expected_p2search + keyframes/forced
  structural_inter_64* expected unchanged). NEXT: P3-10 -> P3-9b -> P4 ->
  P5 -> P6 -> P7. P3-9b 016b5d7 LANDED recursive partition tree
  (pick_partition / test_split_partition) + Section 18 part_tree oracle; 15
  files +2,497/-36; +304 nb non-blank (md_partition.h 58, cpp 246);
  testSplitPartition (product_coding_loop.c:10699-10786) + pickPartition
  (:10944-10991) verbatim over P3-9a carriers; mdUpdateAllNeighbourArrays
  Multiple (:676-689); bridges getSkipProcessingNsqBlock /
  evalSubDepthSkipCond1 to mdc NSQ skip family; PartTree split[4]/index/
  parent, PartScan split[4]/index, PartBlk mode/total_rate/full_dist,
  PartCtx controls; testDepth syncs ctx->geom from pc_tree->bsize when node
  bsize differs. Golden_p3rd Section 18 part_tree x42 over deterministic
  flat 3-level tree (21 nodes); expected_p3rd 100,578/1,112 -> 118,071 B
  /1,154 rows (first 1,112 byte-identical) sha E8D2572B...BC510DA; gen
  svt_p3rd_gen.c 529,490 B (+578 lines); p3rd_shims.h 76,929 B; main_p3rd.c
  254,381 B. RED REQUIRE(rows.size()==39) 0==39 at :303 and :434, then
  extended to 42 rows + 2 hand-written pins corrected. GREEN P3-9b 2/2 /
  2,797; l6 425/425 / 567,246; l16 374/374 / 7,084,320; ctest 20/20 @
  376.53 s; 20/20 mutations + 3 equivalent survivors (M6 last_quad_valid
  false->true, M7 array_update_part=split[3] always, M8 partition != SPLIT
  gate; UB-guard M8b inverted killed). Deviations: deterministic fixture
  rate tables/child costs; faster_md_settings_nsq / update_redundant /
  single-block md_update_all_neighbour_arrays / svt_aom_copy_neighbour_
  arrays record-only in Section 18; get_skip_processing_nsq_block shim
  wrapper; doMdRecon via l16_rdo::doMdRecon; blk_geom_mds folded;
  PartCtx::geom synced only when bsize differs; last_quad_valid guard
  redundant under tested_blk gate; PD0/LPD1 -> P4; 128x128 nodes pinned by
  Section 17. At 016b5d7 (Lead-verified): GATE 920,805/442 diff 0;
  golden_rdo 672,981/6,615 diff 0; golden_p2search 60,034/665 diff 0;
  golden_p3rd 118,071/1,154 diff 0 (100,578 prefix vs 8a5fcc3 identical);
  21 .obu + 10 raws clean. Cumulative P3 non-test src added 4,802 non-blank;
  remainder >= 4,817 nb. P3 partition-search arm closed; P3 deferred =
  P3-6b (intra TXS + multi-type TXT), P3-7c (update_stats/part_stats +
  y_mode/cfl_*/intrabc CDF families), P3-8b (CFL driver), PD0/LPD1 (P4).
  P4 handoff: P4-1/P4-2 need no P3-9b change; P4-3 consumes P3-10 full-RD
  block surface (InterDecisionTrace/ClBlk) + P3-9b PartTree/PartScan/PartBlk
  (build flat tree per SB; PartBlk carries mode/cost/total_rate/full_dist/
  block_has_coeff/cnt_nz_coeff only - extend or read ClBlk for coeff/EOB/
  recon payload); P4-8 needs real PartCallbacks bindings (encodeBlock,
  initBlock, updateAllNeighbourArrays, copyNeighbourArrays). NEXT: P4-1 ->
  P4-8 -> P4-11/P4-2 -> P4-3 -> P4-4.. -> P5 -> P6 -> P7.
- **Direction:** full-parity, bit-exact, production-ready encoder first;
  FFmpeg integration follows production readiness (six-checkpoint DoD in
  docs/todo.md section 8; none met). The RD replacement (SVT full RD in place
  of the project RD-lite/SAD policy) is adopted as the RD-parity target and
  will re-baseline the goldens and the twenty-one artifacts at that phase.

### Earlier campaign state (2026-11-14, the 60.1% campaign close - kept as history)

Quote these numbers only with their date; they are re-measured, not permanent.

- **Portable-C coverage: 60.1%** (see the completion metric section;
  re-measured 2026-11-14 at the campaign close: 94,730 of 157,718
  non-blank lines, +5,300 from 89,430 at the 2026-11-14 56.7% close).
  The campaign: A3F (A3 58% -> 66%, 10,203 -> 11,628), A6R (A6 46% ->
  53%, 6,385 -> 7,449), A8E (A8 67% -> 80%, 7,113 -> 8,444), A11F (A11
  62% -> 73%, 7,460 -> 8,750) and A13V (A13 33% -> 37%, 1,776 -> 1,966).
  The 2026-11-14 56.7% measurement was 89,430, +17,151 from 72,279 at
  the 45.8% close. All coverage-only: no conformance movement, the nine
  artifacts untouched.
- **The second and third numbers (2026-11-15, after the external-review
  remediation and the pre-70% gate work): WIRED SHARE 37.0%** (35,041 of
  94,730 covered lines are in areas wired into the emission) and
  **INDEPENDENCE 19 of 114 test files** (16.7%) have a golden/committed
  oracle (18 golden + 1 committed; 36 runtime-parse, 59 self-authored).
  Mutation evidence: **114 of 114 files** (100%) audited. The line-share
  independence is an estimated **52.5%** of covered lines (49,731 / 94,730;
  `tools/line_independence.ps1`, a citation-heuristic estimate). The
  remediation added independent compiled-SVT goldens for the RC arithmetic
  (19 functions, 1,365 cases), rate estimation + mode config (33 extracts,
  5,111 cases), md_core (288 cases), A3 (A3M + A3W, 2,530 golden lines), A8
  (deblocking + CDEF, 6,267 cases), A11 (70 functions, 600 golden lines,
  which caught three latent port bugs) and A6 (block_structures.c/.h, 152
  independent lines), and a mutation audit of all layers (M1-M6: 53 + 34 +
  22 + 26 + 72 mutations, 28 survivors fixed). See
  `docs/remediation_2026-11-15.md` and `docs/pre_70_gate_2026-11-15.md`.
  The coverage number is not to be quoted without these two.
- **PRE-70% GATE (2026-11-15): the 70% milestone is GATED on the remaining
  test-quality fixes.** `docs/pre_70_gate_2026-11-15.md` records the
  evidence: A3 (17,738 lines), A6 (13,928), A8 (10,600), A10 (9,662), A11
  (12,028), A12 (1,612) and A13 (5,357) are at ZERO independent lines, and a
  70% campaign would add ~15,673 covered lines in the same self-authored
  style, lowering the independent share. The gate requires, before 70%:
  (1) the open ASan restoration-test fixture OOB fixed (l10 ASan clean);
  (2) independent compiled-SVT goldens for A3/A6/A8/A11 (each non-zero in
  `line_independence.ps1`); (3) the line-share made a per-slice register,
  not a per-test-file heuristic; (4) a re-measured gate state. Do not start
  the 70% campaign until these land.
- **ctest: 19/19 passed, 0 failed, 301.26 s** (re-measured 2026-11-14 on
  the campaign-close tree; the 56.7% close recorded 293.85 s, a
  doc-currency re-run 277.88 s, the 45.8% close 274.92 s and the
  l5-repair verification run 278.30 s. The suite is 19 targets since A10P
  added l18_picmgmt; l4_intra is the slow one, `pipeline` (about 54 s) and
  `l3_transforms` next; the rest under 1 s). THE VERIFICATION FLAKE (found
  2026-11-14, repaired test-side; the ports match the reference): three
  latent l5 test-fixture OOBs made the suite intermittently red - the
  A3M computeDistortion fixture passed b64Index 1 with a single B64Geom
  (a divide-by-zero when the adjacent read landed on zero; observed once
  in a full run), the A3M check00Center Case B read ~642 bytes past its
  128x128 ref vector (observed SIGSEGV 1/25), and the pre-existing SW1
  OBMC sweep allocated 17,024 B against a 17,273 B max-stride read
  (observed SIGSEGV 1/50). Post-repair: the l5 target ran 60/60 clean
  and three consecutive full runs passed 19/19 (278.30/278.37/278.31 s).
  The 2026-11-14 45.8% close
  measured 19/19 in 274.92 s; the 2026-11-13 37.6% close measured 18/18
  in 278.70 s; the run before it (after the two l10 fixture repairs)
  18/18 in 279.32 s. Earlier runs of the same tree: the
  2026-11-12 campaign close 18/18 (281.39 s), the RE8A landing 17/17
  (273.39 s), the RE7 landing 17/17 (371.71 s), the worktree run
  271.27 s, the RE5 writer's runs (272.39/272.92/279.34 s), the wave-13
  close 17/17 (277.95 s), the wave-12 close 17/17 (292.08 s), the
  wave-11 close 17/17 (295.11 s), the wave-10 close 17/17 (262.85 s),
  the HM1 wave 15/15 (277.34-278.39 s), the wave-4 close 15/15
  (294.41 s), the TF1/PU1/PO1 run 278.04 s (14 targets), the
  LR3/PAL1/TX1 run 272.63 s, the GR1/AN21/CV1 run 264.97 s (13 targets),
  the LR2 run 260.65 s (11 targets), and the AN-series runs
  260.65-280.41 s. The l10 and l5 fixture repairs
  stay in force (test-side only).
- **GATE: 427/427 lines, diff 0.** `expected_primitives.txt` is **885,347
  bytes**, 427 lines (the RE7 tx-type regen: +450 B from the RE6 884,897 -
  the derived-type emission's token/tx-type symbols; rebuilt and
  byte-identical to the committed file at the 56.7% campaign close
  2026-11-14, and the campaign touched neither tools/golden_gen nor the
  artifact set). History, not a figure to chase: 884,897 B at RE6,
  884,651 B at RE5, 884,851 B from the RT21 regen through the RE4 landing;
  884,980 B from RT10b through the doc-currency pass, and
  884,961 B before RT10b. The CS7 regen moved it to 884,953 B by 27 B -
  13 gate lines, all chroma-side - and the RT21 regen moved it to 884,851 B
  - five moved lines, all chroma-side (ecs44_bytes, ecs44_eobs,
  ecs44_coeffs, ecs44_recon_v, tu_color4). The earlier numbers are correct
  statements about their own commits. Always re-measure; `git log` carries
  stale numbers by design.
- **Coverage history, waves 6-18** (span-measured; register entries in docs/todo.md section A0): wave 6 (TX2 +205 in A1,
  SYM1 +436 in A5 + +45 in A12) and wave 7 (IP1 +203 across A3/A13/A14,
  SUB1 +149 in A14) and wave 8 (SW1 +119 the SAD wrapper instances, HB1
  +168 the hbd twins) and wave 9 (RS2 +273 the hbd resize 1D family - the hbd park resolves, AM1+AN20 +386 the vmaf activity-masking family + the preprocessing statistics + the firstpass pure pair - the A4 RDO input side) and wave 10 (RE1 +485 in A4 - the rate-estimation core, the campaign's foundation slice, conformance-free) and wave 11 (RE2 +1,222 the optimize_b trellis + the scan/tx carries + the nz-map LUT carry - charged A1+A4+A5+A13; the JUDGE'S J3 SURVIVOR sharpened - the fast-path zbin-trim had no boundary fixture) and wave 12 (RE3 +576 the rd_cost.c symbol-cost surface - three carry double-counts struck at merge, three judge probes all killed) and wave 13 (RE4 +476 the ac_bias psy-distortion family + the intra candidate-injection family + the FI ERRATA - FILTER_INTRA_MODES 7 -> 5 with the mis-citation fixed and the fimodeToIntradir content corrected) and wave 14 (TF2 +234 the temporal-filtering hbd twins - the TF1 park resolves; the block-error pre-shifts are HARD-CODED >>4/>>6 at hbd, not bd-parameterized) and wave 15 (the 30.3% campaign: AMVP1 +1,523 + MC1 +524 in A3; EMC1 +4,050 + MD1 +572 in A4; SRC1 +380 in A6; A8W1 +770 in A8; RC2 +2,447 in A9) and wave 16 (the 37.6% campaign: TXH1 +482 in A1; A3W +1,019 + A3M +1,361 in A3; EMC2 +4,174 in A4; A5E +818 in A5; A6C +2,420 in A6; A8R +831 in A8; A9R +470 in A9) and wave 17 (the 45.8% campaign: A1Q +270 in A1; A2 +42; A3E +1,380 in A3; A4M +1,087 and A4C +2,125 in A4; A5H +1,831 in A5; A6P +1,062 in A6; A7P +421 in A7; A8D +1,583 in A8; A9D +1,691 in A9; A10P +913 in A10; A11D +197 in A11; A13U +380 in A13) and wave 18 (the 56.7% campaign: A1R +268 in A1; A3G +2,790 and A4E/A4D/A10Q +126 in A3; A4D +1,423, A4E +1,450, A4F +765, A10S +32, A9E +72 and A10Q +82 in A4; A6Q +2,902 in A6; A9E +1,000 in A9; A10R +1,397, A10S +251 and A10Q +1,504 in A10; A11E +2,209 and A10S +7 in A11; A12P +549 and A3G +314 in A12; A10S/A10Q +10 in A13) - all span-measured; register entries in docs/todo.md
  section A0); A1 prints 45% (12,151 of 27,008), A2 92% (3,198 of 3,478), A3 58% (10,203 of 17,738), A4 63% (19,503 of 31,088), A5 92% (7,816 of 8,460), A6 46% (6,385 of 13,928), A7 69% (995 of 1,436), A8 67% (7,113 of 10,600), A9 99% (5,886 of 5,951), A10 42% (4,065 of 9,662), A11 62% (7,460 of 12,028), A12 88% (1,413 of 1,612), A13 33% (1,776 of 5,357), A14 prints 100% (1,466 of 1,466 - COMPLETE). All of it is COVERAGE-ONLY (it moves no conformance count).
  PARSE-BUG EPISODE (recorded, wave 4): an embedded
  pipe in a prose sentence (get_msb(x|1)) split the A12 row's 5 fields
  and the tool silently printed A12 as 0 files/0 lines - caught by the
  -13 total move, fixed by rewriting the sentence; the areas rows are
  pipe-delimited DATA and prose in them must not contain pipes. All of
  it is
  COVERAGE-ONLY: it moves no conformance count; the printed percentage
  history: 23,207/157,718 = 14.7168% crosses the 14.65 boundary (CDEF1
  prints 14.7%); 22,840/157,718 = 14.4807% crosses the 14.45 boundary (DF2
  prints 14.5%); 22,745/157,718 = 14.4204% (DF1) and 22,530/157,718 =
  14.2841% (AN12) crossed 14.25, so AN12 printed 14.3% and the AN10/AN11
  runs printed
  13.8% (21,778/157,718 = 13.8082% crosses the 13.75 rounding
  boundary the AN9 13.5685% sat below). Earlier history of the same
  metric: the AN9 run measured 21,400/157,718 = 13.5685%; the AN8 run
  measured 21,347/157,718 = 13.5349%; the AN7 run measured
  20,918/157,718 = 13.2629%; the AN6 run measured 20,803/157,718 =
  13.1900%; the AN5 run 20,774/157,718 = 13.1716%; the printed
  percentage MOVED at AN4: 20,756/157,718 = 13.1602% crosses the 13.15
  rounding boundary that AN1-AN3's 13.1443% sat below, so N1 prints
  13.2% where AN1-AN3 printed 13.1%).
- **Committed artifacts: 9** `.obu` files, ALL content-1:1 on every plane,
  RE-VERIFIED 2026-11-10 under the RE7 tx-type emission (the last emission
  change; the 2026-11-14 45.8% campaign is conformance-free and touched
  none of the nine)
  (color4 was the last divergent one: its V 43/1024 residual was the chroma
  above-right Z-order gap, closed by RT21 at 927e697; color8 closed at CS7,
  5ce0224). Sizes (2026-11-10, the RE7 tx-type regen; unchanged at the
  2026-11-14 campaign close): d4 33 B / d8 30 B / d16 43 B / d32 66 B /
  d64 440 B / color4 214 B / color8 161 B / color16 136 B / color32 165 B.
  See `docs/decode_conformance.md` for the authoritative matrix rather than
  a summary line, because that matrix is what changes as the RT-series
  lands.

## General dev environment guidance

- **Before writing any code**, read the project's existing structure,
  conventions, and neighboring files. Mimic the style already present -"
  naming, formatting, imports, error handling, logging.
- **Never assume a library is available** even if it's well-known. Check
  `package.json`, `Cargo.toml`, `pyproject.toml`, `go.mod`, etc. for
  dependencies actually declared in the project.
- **Language/framework conventions take precedence over personal preference.**
  If the codebase uses Option over Result, or async/await over callbacks, or
  a specific linter config, follow it.
- **Run lint and typecheck** after reaching GREEN, alongside the test suite.
  Typical commands: `npm run lint`, `npm run typecheck`, `cargo clippy`,
  `ruff check`, `mypy`, `golangci-lint run`, `dotnet format --verify-no-changes`.
  If the repo doesn't document these, check the CI config (`.github/workflows/`,
  `.gitlab-ci.yml`, etc.) for the exact commands and use those. If still
  unknown, ask the user and record the answer here for future sessions.
- **Environment-specific skips:** tests that require hardware, a specific OS
  feature, an external service, or a large binary should skip gracefully
  rather than fail. Detect availability at runtime and return early with a
  clear `eprintln!` / `print()` / `console.warn()` message starting with
  `SKIP:` so it's visible in CI output but doesn't fail the build.
- **Platform notes:** this machine runs Windows. Prefer cross-platform
  commands where possible. When a Windows-specific tool is needed, quote
  paths containing spaces and prefer full cmdlet names in PowerShell.
## CUDA/GPU-specific addendum (SVT-AV1 CUDA 12.2 port)

The Three Laws still apply, but "GREEN" needs sharper definitions for GPU
code than for ordinary application code. Correctness and performance are
separate axes here, and a naive kernel can be functionally correct while
being close to useless. Do not conflate them.

- **Correctness-green is not performance-acceptable.** A passing kernel test
  only claims "produces correct output," never "is fast enough to ship."
  Do not mark a slice as done, or move on to the next slice, on the strength
  of a passing correctness test alone if the task was a performance-motivated
  port (e.g. replacing an existing SIMD path). Track perf status separately -"
  see below.
- **Floating point comparisons need an explicit tolerance, decided up front.**
  GPU FP results will not bit-match the existing AVX2/AVX-512 CPU reference
  paths in SVT-AV1. Before writing the first RED test that compares GPU
  output to a CPU reference, decide and document the tolerance (ULP-based or
  epsilon, whichever fits the operation) in the test file itself as a
  comment. Do not pick a tolerance ad hoc per test -" inconsistent tolerances
  make it impossible to tell a real regression from noise. If a comparison
  fails and you're not sure whether it's a bug or expected rounding
  divergence, that's a stop-and-explain situation, not a guess-and-loosen-
  the-tolerance situation.
- **GPU availability is an environment skip, not a failure.** Tests requiring
  an actual CUDA device, a specific compute capability, or VRAM beyond what's
  available must use the `SKIP:`-prefixed early-return pattern already
  defined above. Do not "fix" a missing-GPU skip by weakening or removing the
  assertion -" the skip exists so the test suite stays honest on machines
  without the hardware, not so the test becomes meaningless everywhere.
- **A kernel can pass and still be badly formed.** Occupancy problems,
  register spills to local memory, uncoalesced memory access, and warp
  divergence are all invisible to a functional correctness test. When a
  kernel reaches GREEN, note in the step-report whether a compile/PTX-level
  sanity check (e.g. `nvcc --ptxas-options=-v` register/spill output) was
  reviewed. This isn't a new law-breaking step -" it's a checklist item during
  REFACTOR, not a reason to add unrequested generalization.
- **Perf regressions get their own check, run less often than the unit
  suite.** Do not fold throughput/benchmark assertions into the nano-cycle's
  RED/GREEN loop -" they're too slow and too noisy to gate every tiny slice.
  Instead, maintain a separate benchmark pass (documented once a harness
  exists) that's run at slice-group boundaries, not per-assertion. If no
  such harness exists yet when the first performance-sensitive kernel lands,
  say so explicitly rather than silently skipping perf verification.

## Benchmark harness (BM-series, tools/bench)

- Run: `cmake --build build --config Release --target av1_bench` then
  `build\tools\bench\Release\av1_bench.exe` with the CUDA toolkit `bin` on
  PATH (same requirement as the test exes). Not a ctest.
- What it reports: GPU name/driver/clocks at run time (nvidia-smi query),
  host vs GPU composite auto-frame encodes (lossless + q100, 4x4 and 8x8,
  64x64 frame tiled from the B7 fixture, 30 iters + 3 warmup, median/min),
  and per-stage single-launch kernel timings (predict/subtract/fwd/quant/
  inv, both geometries). Every GPU configuration runs an untimed
  bit-exactness verification vs host first and withholds timings on
  mismatch. MEASURED VALUES ONLY: every number quoted anywhere comes from
  an actual run on this machine.
- Known caveat baked into the tool's output header: the composite loop is
  HOST decision + per-block synchronous kernel launches - the numbers
  include per-launch/per-copy sync overhead per block. They measure the
  current structure, not the kernels' potential.
- **Rule: perf-relevant slices must quote before/after bench lines** (the
  same config from this tool, same machine, clocks as recorded at run
  time). A perf slice without bench lines is not done.
- Baseline (2026-09-10, RTX 3090, driver 591.86; clocks unlocked, SM clock
  varied 210-1695 MHz across runs - record what nvidia-smi prints):
  host 4x4L 0.374 / 4x4Q 0.403 / 8x8L 0.244 / 8x8Q 0.268 ms (median);
  gpu 4x4L 227.0 / 4x4Q 390.7 / 8x8L 93.4 / 8x8Q 99.5 ms (median);
  per-stage single launches ~0.056-0.061 ms (4x4 all stages; 8x8 predict
  0.085, rest ~0.059-0.063 ms).
- Parked perf candidates (do not build unprompted): per-block launch set
  elimination (streams/graphs/wavefront), memory pooling, clock locking
  via NVML. Clock locking is the first candidate: baselines above are
  noise-sensitive without it.


## Layer map (current)

North star: a working, bit-exact 1:1 port of SVT-AV1 on CUDA 12.2 - every algorithm traceable to the pinned vendored reference in third_party/SVT-AV1 (REFERENCE PINNING rule above); the target is bit-exact 1:1 with the pinned vendored SVT-AV1 reference, not with upstream.

- l0_core - minimal types (Sample, BlockSize) shared across layers.
- l1_pixels - pixels::Plane (strided pixel buffer with padding).
- l2_gpurt - NVRTC JIT + driver-API runtime (GpuContext, DeviceBuffer, Kernel, ptxEntryNames); kernels are CUDA C++ source strings compiled for compute_61. No CUstream anywhere: Kernel::launch uses the hard-coded stream 0 and a cuCtxSynchronize per launch (gpurt.cpp:104-115), so there is no batching, no async copy and no graph capture.
- l3_transforms - SVT-AV1 fixed-point transforms at 4x4 / 8x8 / 16x16 (C-series) then 32x32 / 64x64 (L-series). Host 1D kernels: fdct4/fadst4, fdct8/fadst8, fdct16/fadst16 (verbatim svt_av1_fdct/fadst_N_new) and idct4/iadst4, idct8/iadst8, idct16/iadst16 (verbatim, clamps only where SVT consumes stage_range: idct16 stages 3-7, iadst16 stages 3/5/7; iadst16 has no all-zero early-out at 16); fdct32/fadst32 + idct32/iadst32 (idct32 clamps ONLY stages 3-9, iadst32 clamps EVERY stage, no all-zero early-out at 32); fdct64/idct64 DCT-only within our TxType scope (av1_txfm_type_ls[4] = {DCT64, INVALID, INVALID, IDENTITY64}, inv_transforms.h:196 - no ADST is signalable at TX_64X64; the IDENTITY64 column is parked, not ported) - ported mechanically from the committed extract svt_gen.c with the SVT pointer-swap structure preserved, fdct64B takes cos_bit. Host 2D: fwdTxfm2d4x4/8x8/16x16/32x32/64x64 + invTxfm2dAdd4x4/8x8/16x16/32x32/64x64 (64x64 DCT-only; the 64x64 fwd has net shift 0 so the roundtrip is lossy like 8x8/32x32). cos_bit findings from the SVT tables (transforms.c:19-22, inv_transforms.h:32-41): fwd 4x4 13/13, 8x8 13/13, 16x16 col 13 / row 12, 32x32 12/12, 64x64 col 13 / row 10 (the only pass below 12 - fdct16/fadst16 and fdct64B are cos_bit-parameterized via cospiRow = cospi_arr mirror); inv is 12/12 (INV_COS_BIT) at every size. Shifts: fwd {2,0,0} / {2,-1,0} / {2,-2,0} / {2,-4,0} / {0,-2,-2}; inv {0,-4} / {-1,-4} / {-2,-4} / {-2,-4} / {-2,-4}. Quantizer stage: buildQuantTables (luma rows of svt_av1_build_quantizer, sharpness=0), size-parameterized quantizeFpN/quantizeBN (verbatim semantics of quantize_fp_helper_c / svt_aom_quantize_b_c) with 4x4/8x8/16x16 (log_scale 0) / 32x32 (log_scale 1) / 64x64 (log_scale 2) wrappers per av1_get_tx_scale_tab (full_loop.c:22) - the escalated arithmetic (rounding ROUND_POWER_OF_TWO(round, log_scale), threshold << (1+log_scale), quant >> (16-log_scale), dq >> log_scale) cited in the L5/L9a commits; defaultScan4x4/8x8/16x16/32x32/64x64 (svt_aom_init_iscan formula); dc/ac unified via table index [rc != 0] - this SVT tree has no av1_quantize_dc. GPU twins at every size: fwd_txfm_2d_4x4..64x64, inv_txfm_2d_add_4x4..64x64, quant_dequant_4x4..64x64 (32x32 fwd/inv cos_bit 12 via kC12f/kC12; 64x64 d_fdct64 selects bit 13 col / 10 row; quant_dequant_64x64 = 4 scan positions per thread). MSVC toolchain limit named: raw string literals > ~16.8KB fire C2026 - all CuSource functions are += chunked (<= ~13.5KB per chunk). Integer only.; TX1 (2026-11-04) the non-square 2D transform family - 14 shapes (the brief's 12 missed 8x16/16x8; the writer caught it), the generic cfg machinery (shift/type/cos_bit tables + two_d_core + dispatch switches) generalized, 76 admissible (shape,TxType) pairs enumerated (46 fwd / 62 inv), roundtrip exactness classified per shape (8x16 exact, 16x8 lossy-1 - the reference itself is asymmetric, measured and pinned), 220 nb of highbd inv wrappers NAMED-PARKED (A1 charges 928); TX2 (2026-11-04) the remaining TxType surface - the FULL 16-type list the lowbd tables admit (definitions.h:1031-1047): set_flip_cfg verbatim (inv_transforms.h:139-181), the vtx/htx tables all 16 rows, fwdIdentity4..64/invIdentity4..64 (the reference's fidentity/iidentity renamed, named deviation), the fwd/inv core flip branches (the TX1 fixed-zero-flips deviation RESOLVED), IDTX joined at the 32-class shapes and the six one-axis types at TX_32X32 through the CONFIG=1 fallback branch (EbConfigMacros.h:246; the 64-axis shapes stay DCT_DCT-only), supported() 165 fwd / 243 inv; the ten square facades route through the TX1 config+core path (the reference's own facade shape) with the landed DCT/ADST outputs unchanged; invTxfm2dAdd64x64 keeps the landed 4096 facade (no compaction - the port's callers expand, the FS5d named follow-up; routing it through the compacting form broke the FS3 emission walk and was reverted in-slice). 204 nb measured. TXH1 (2026-11-13): the highbd transform twin lands in transform_hbd.{h,cpp} - the bd-parameterized inv core (uint16 r/w split, the bd stage-range ladder, clip/check/wrap helpers), the 16-type facades, the lossless iwht pair, the recon/dispatch chain and the fwd chain (genFwdStageRangeHb/highbdFwdTxfmHb/whtFwdTxfmHb); 482 nb newly charged (the TX1 surface excluded), 52 hbd TEST_CASEs; the hbd warp twins parked named.
 A1Q (2026-11-14): the highbd quantizer twin lands in transform_hbd.cpp - the bd-threaded buildQuantTables, quantizeBHb/quantizeFpHb, the 10/12-bit QTX rows and txScale; 270 nb; 12 TEST_CASEs; the qm/iqm branches and the MacroblockPlane facade park named.
 A1R (2026-11-14): the lossless WHT fwd, the energy/handleTransform helpers, the qm/iqm quantize branches, the highbd quantize facades + QuantParamHb and isRectTx/isRectTxAllowedBsize; 268 nb; 22 TEST_CASEs.
- l4_intra - buildIntraPredictors (1:1 with SVT build_intra_predictors, luma, size-generic over 4/8/16/32/64, DC availability variants, missing-neighbor fills), drZ1/2/3 + drPredictor, edge filter/upsample, smoothPredict family, filterIntraPredictor. Corner blend (enc_intra_prediction.c:190-191 8-bit, :392-393 16-bit, the guard `txwpx + txhpx >= 24`): dead at 4x4/8x8 (sums 8/16), LIVE at 16x16 (32), 32x32 (64) and 64x64 (128) - the 16x16/32x32/64x64 GPU kernels carry it. Upsample never fires at 16x16/32x32/64x64 (blk_wh 32/64/128 > 16, svt_aom_use_intra_edge_upsample). GPU twins: predict_block_4x4, predict_block_8x8, predict_block_16x16 (256 threads, shared sizing: above/left max 32 used, zone-1 maxBaseX = 31, above[31] reach within 96-byte arrays), predict_block_32x32 (1024 threads = the CUDA block maximum, __launch_bounds__(1024) after CUresult 701 at naive 1024-thread/64-reg; zone-1 maxBaseX = 63, edge-filter nPx = 65, corner blend live) and predict_block_64x64 (1024 threads, FOUR pixels per thread p = t + 1024k - the stated thread-map design; zone-1 maxBaseX = 127, edge-filter nPx = 129 within 256-byte shared arrays; filter-intra NOT signalable at 64x64 so the 64x64 kernel has no FI path).
 A6P (2026-11-14): the CFL helpers of intra_prediction.c (the 420 lbd/hbd subsampling, subtract_average_c, cfl_idx_to_alpha) land in src/l6_pipeline/pd_helpers; 42 nb charged to A2.
- l5_motion - motion::sad4x4 / sad8x8 / sad16x16 / sad32x32 / sad64x64 (strided uint8) + GPU kernels for 4x4 and 8x8 only; the 16x16 / 32x32 / 64x64 D2 policies score host-side (frame GPU tests are host-decides-gpu-executes, like 8x8). Provenance: sad8x8 mirrors the dedicated 8x8 kernel compute8x8_sad_kernel_c (motion_estimation.c:71); sad4x4 / sad16x16 / sad32x32 / sad64x64 mirror svt_nxm_sad_kernel_helper_c at those dims (compute_sad_c.c:21). (HK1 correction: both citations restored - the HK1 edit had dropped compute8x8_sad_kernel_c, which does exist at motion_estimation.c:71.); HM1 (2026-11-05) the motion-hash + global-motion surface - hash_motion.{h,cpp} (the crc32c pair hash.c:28-:70, the hash-table machinery + block-hash generation + the walk, hash_motion.c:20-:341 = 269 nb) and global_motion.{h,cpp} (the GM param surface global_motion.c:30-:212 = 163 nb incl. refine_integerized_param with GmControls threaded as scalars); 473 nb judge-charge, 137 nb parked named (the two hbd twins + the correspondence/PCS walls); the transport-wedge ops lesson (wait's stale-final replay is not evidence of death; never mutate-verify a worktree with recent mtime activity) is in the register entry. AMVP1 (2026-11-12, judge takeover) the adaptive_mv_pred surface in src/l5_motion/amvp.{h,cpp} (namespace motion::amvp, struct-free via the TileInfo/BlockModeInfo/MbModeInfo/MacroBlockD/Av1Common/WarpedMotionParams/OrderHintInfo/TplMvRef/MvRefSetup carriers - the RE8A DeblockContext precedent): 1,523 nb across 23 measured spans (get_block_mv/clamp_mv_ref, the row/col/blk scan family, has_top_right, get_relative_dist, add_tpl_ref_mv/sort_mvp_table/scan_row_col_light/setup_ref_mv_list, gm_get_motion_vector_enc, compute_inter_mode_ctx_light/generate_av1_mvp_table/get_av1_mv_pred_drl, record_samples/av1_find_samples, the overlappable counters, is_dv_valid, ref_mv_from_stack/find_best); 91 cases / 783 assertions (the whole-domain level enumerations, the AMVP stack ordering, the light-context top-right/outer-row/outer-col matrix, the DRL indexing and the DV validity bands pinned); RED = LNK2019 x42 at the first full-API link; parks named: init_xd 74 (the mi-grid wall), the mi-map mutation quartet update_mi_map_enc_dec/copy_mi_map_grid_c/get_mbmi/update_mi_map 118, init_wm_samples 23 (the wm_sample_info wall), warped_motion_parameters 47 (needs warped_motion.c's select_samples/projection); coverage-only, no emission change. A3M (2026-11-13) the pure motion-search surface in src/l5_motion/motion_search.{h,cpp} (namespace motion; the Mv union reused from amvp, MvLimits/SearchSite/SearchSiteConfig/SearchInfo/SearchResults/SearchArea/MeCandidate carriers cited verbatim, the IntraBcContext surface threaded as SearchCtx and the MeContext/PictureControlSet windows as MeCtx/PcsCtx): 1,361 nb measured across 44 spans - the av1me.c cost/range/site family (set_mv_search_range 24, mv_err_cost_light/mvsad_err_cost_light/mv_err_cost/mvsad_err_cost 32, init3smotion_compensation 24, is_mv_in 4, get_mvpred_var 14, exhaustive_mesh_search 73, diamond_search_sad 95 with the NEW_DIAMOND_SEARCH block :397-:416 = 20 nb DEAD in the pinned tree (no define exists, grep-verified) excluded, set_subpel_mv_search_range 12), the mcomp.c cost/subpel family (svt_mv_err_cost 30, svt_mv_err_cost_ 21, svt_aom_fp_mv_err_cost 3, svt_get_subpel_part 5, svt_get_buf_from_mv 4, svt_estimated_pref_error 15, get_best_diag_step 6; the mcomp.h svt_mv_cost 8 + rd_cost.c svt_av1_get_mv_joint 7 twins DUPLICATED from the l16 packed-int form - l5 cannot link l16, the SYM1 wb-trio precedent; the av1me.c sp/pre pair :869-:878 = 8 nb FOLDS into the mcomp pair, identical arithmetic), the motion_estimation.c SAD aggregation family (ext_sad_calculation_8x8_16x16 55 + _32x32_64x64 32, ext_eight_sad_calculation_8x8_16x16 107, ext_all_sad_calculation_8x8_16x16 31, ext_eight_sad_calculation_32x32_64x64 50; the internal compute8x4/compute8x8 kernels route to the landed nxm instances - function-identity deviation, arithmetic 1:1) and the carrier driver helpers (get_scaled_picture_distance 8, apply_me_sa_boost 18, check_00_center 58, get_zz_sad 19, check_prehme_early_exit 24, me_prune_ref 40 + tab8x8 9, get_worst_quadrant 29, get_hme_l0_search_area 53, hme_prune_ref_and_adjust_sr 43, construct_me_candidate_array_mrp_off 99 + single_ref 44 + general 127 + z_to_raster 2, me_static_b64_bypass 54, init_me_hme_data 37, compute_distortion 41); 41 new TEST_CASEs (doctest 9,360 total in l5, 9,360 assertions) incl. the three searches against test-side transcription oracles (second independent transcriptions of av1me.c:212-487) and the SAD family against scalar adversarial-block oracles; M1-M12 mutations recorded in the commit message (M5, the all_in strict-> probe, is an EQUIVALENCE finding: a boundary-equal probe leaves every candidate in-range where the all_in and bounded paths are observationally identical; M7 forced the left-edge-correction fixture via a padded RefPic - the range-enumeration rule); PARKED named: init_fn_ptr (66 nb, the rtcd vtable wall), search_step_table (16 nb, consumed only by the parked OBMC subpel driver), full_pixel_diamond (58) + the OBMC subpel tree driver (126) + the mcomp subpel-tree/check_better family + the upsampled-pref-error paths, the motion_estimation.c open-loop/prehme/HME/ integer-search DRIVERS (prehme_core/prehme_b64/hme_level0_b64/integer_search_b64/svt_aom_motion_estimation_b64/ perform_gm_detection) and the intrabc hash search; coverage-only, no emission change (GATE 885,347 B diff 0).
 A3F (2026-11-14): me_drivers.{h,cpp} - the motion_estimation.c open-loop/HME/prehme/integer-search drivers (the open-loop search-point walkers, hme_level_0/1/2, hme_level0/1/2_b64, prehme_core/b64, integer_search_b64, set_final_search_centre_sb, init_zz_sad, hme_b64) + me_sad_calculation.c initialize_buffer_32bits; 1,425 nb; 10 commits.
- l6_pipeline - block + frame composition and DECISION at all five geometries: 4x4 (encode
Block4x4 / encodeRecon4x4 / encodeFrameRecon4x4 / encodeFrameAuto4x4 / encodeFrameAuto4x4Q), 8x8 (encodeFrameRecon8x8 / Auto8x8 / Recon8x8Q / Auto8x8Q), 16x16 (encodeFrameRecon16x16 / Auto16x16 / Recon16x16Q / Auto16x16Q), 32x32 (encodeFrameRecon32x32 / Auto32x32 / Recon32x32Q / Auto32x32Q + decideBlockMode32x32) and 64x64 (encodeFrameRecon64x64 / Auto64x64 / Recon64x64Q / Auto64x64Q + decideBlockMode64x64, DCT-only within our TxType scope) - raster grids, intra-only, each block predicting from RECONSTRUCTED neighbors (M1 availability rules) with the FR-series REAL recon top-right gather in every variant (above[B..2B-1] = recon[(py-1)][px+B..px+2B-1]; row above fully reconstructed by raster order). Each Auto variant's mode is CHOSEN by the D2 SAD policy per geometry (decideBlockMode4x4/8x8/16x16/32x32/64x64 - policy is ours; primitives 1:1) evaluated against reconstructed edges; chosen modes feed NeighborContext (filt_type live) = plane window (l1) + buildIntraPredictors (l4) -> int16 residual (no clamp) -> fwdTxfm2d (l3) -> invTxfm2dAdd (l3 inverse) onto the same predictor. GPU frame paths: per-block kernel chains (predict_block / subtract_4x4..64x64_plane / fwd_txfm_2d / quant_dequant / inv_txfm_2d_add), edges gathered host-side from the device recon buffer; ALL FIVE geometries are bit-exact vs host in both lossless and q100 GPU frame tests. The 16x16 fwd/inv roundtrip is exact (recon == source at 16x16); 8x8 / 32x32 / 64x64 are lossy by design (fwd shift sums -2, 0 for 64). Goldens captured from SVT's own C in the committed generator (tools/golden_gen). Emission sites (TD5b): encodeFrameAuto16x16 (pipeline.cpp:832) inits the frame context with q0 (CodedLossless, bucket 0, pipeline.cpp:840) and encodeFrameAuto16x16Q (pipeline.cpp:982) passes the frame qindex (pipeline.cpp:991) - the l7 init is qindex-bucketed (see l7). FS-series (CLOSED, content-1:1 at all five geometries): the 4x4Q/8x8Q/32x32Q/64x64Q loops take optional w/fc/na (defaults nullptr) and emit the full per-block walk [partition iff the frame reads one: 8x8 = the 4-symbol row, 16/32/64 = the 10-symbol rows, 4x4 = none][skip=0 ctx 0][kf mode + the angle-delta symbol for directional at bsize >= 8X8][FI iff DC_PRED && bsize <= 32x32][writeBlockCoeffs] with initDefaultEcFrameContext(fc, qindex) (the bucketed init, see l7) - bit-exact vs the fs2S_* gate lines per size (the 64x64 emission-domain = the TX_64X64 scan contract: compact the fwd64 top-left 32x32, quantize n_coeffs=1024 with the 1024-position token scan via quantizeFp64x64Token, expand the compacted dqcoeff for inv64; the legacy/GPU callers keep the 4096 facade - the FS5d named follow-up); the 8x8Q/32x32Q/64x64Q emit RUNNING partition contexts (updatePartitionContext after each coded block; for uniform grids these coincide with fresh INVALID - the lookup bit at the leaf's own bsl is 0 for every square size, mutation-check-proven) and writeBlockCoeffs takes mi-unit args. The grid conformance gate = the fs5g32 fixture (the 2x2 of 32x32). CHROMA (CS-series, LANDED - the layer map used to describe l6 as luma-only, which was stale): the 4:2:0 chroma-emitting walk is encodeFrameChromaQ (pipeline.cpp:1785), taking srcY/srcU/srcV and reconY/reconU/reconV, with uvB = lumaB/2 (pipeline.cpp:1794) and UV block sizes {4,8,16,32} selected from lumaB {8,16,32,64} per av1_get_max_uv_txsize (common_utils.h:142-149). The chroma-ownership predicate is the AV1 is_chroma_reference rule for 4:2:0 (pipeline.cpp:1859-1861). The walk is a real superblock tree in the DECODER's Z-order DFS (zorderLeaves, pipeline.cpp:1772-1784, cited to aom decodeframe.c:1392-1397) and it is the only emitter that writes a partition value other than PARTITION_NONE: PARTITION_SPLIT at the 64x64 root and at the 32x32/16x16 interior nodes (pipeline.cpp:1839, :1965, :1969). Per leaf the order is [luma kf mode][uv_mode - ONE per block, the V TU shares the U decision][uv angle-delta where gated][luma chain][U chain][V chain], U BEFORE V, with three separate neighbour arrays naY/naU/naV. Chroma mode decision is the project's own SAD policy (decideBlockModeUv pipeline.cpp:1742, decideBlockModeUv16x16 pipeline.cpp:1720) over 13 folded candidates via intra::uv2y with UV_CFL_PRED excluded (the loop bounds, pipeline.cpp:1726 and :1748) - the CFL alpha combine is out of scope by named policy (pipeline.h:169-171). The chroma transform type is DERIVED, never signalled: transforms::intraUvTxType (transform.h:97, RT9 step 2) 1:1 with svt_aom_get_intra_uv_tx_type (mode_decision.c:2985-2997), called at pipeline.cpp:2155. The bottom-left availability rule is a single named function, `pipeline::bottomLeftPx` - **DECLARED at pipeline.h:246, DEFINED at pipeline.cpp:2469-2473** (the definition slides: 2420 -> 2459 at CS7 -> 2469 at RT21). Read the declaration and the definition as different things: the declaration has not moved since the be67d6f extraction and is the stable thing to cite in prose, while the definition slides with every edit below it in the file. The ABOVE-RIGHT twin (RT21, LANDED 927e697): chroma top-right is Z-order gated via `pipeline::topRightPx` - **DECLARED at pipeline.h:255 beside bottomLeftPx, DEFINED at pipeline.cpp:2480-2484** - the same shape with the diagonal on the other corner (bx + 1 >= grid / by <= 0 guards, owner (by-1)*grid + (bx+1), available exactly when zPos[owner] < zPos[bIdx]); the chroma gather consumes ONE count for BOTH the cAbove gather bound (pipeline.cpp:2113) and the buildIntraPredictorsUv argument (pipeline.cpp:2142), so they cannot disagree; the generator mirror is `cNTr` (composition.c:6595-6596), likewise one fact at the gather bound (:6613) and the builder call (:6733). The chroma D2 DECISION site (pipeline.cpp:2001) keeps the structural gather by named scope, and the luma twin (composition.c:6264) is measured live and PARKED (see the RT21 register entry in docs/todo.md section 9). The two call sites are `pipeline.cpp:1884` (luma) and `pipeline.cpp:2103` (chroma, the site CS7 changed - it was a literal `0` before; the line moved +10 under the RT21 topRightPx insertion), and the luma gather that consumes the count is `pipeline.cpp:1892-1894` (RT10b). Do not cite 1884 as the gate - 1885-1886 are the above/left buffer declarations. Do not cite 2469 as a call site; it is the rule. The UV side is three different things, not two: **the site CS7 changed is pipeline.cpp:2103**, now a `bottomLeftPx` call like the luma one. **Do NOT "fix" pipeline.cpp:2231.** That is `encodeFrameReconChroma16x16`, one of four standalone 16x16-UV compositions whose grid is `src.width()/16 x src.height()/16`, so on the committed 16x16 UV fixture the grid is 1, no below-left neighbour exists, and the `nBottomLeftPx = 0` there is CORRECT BY GEOMETRY rather than by omission. It is on record as a site where zero is right, so that nobody reads it as CS4, and so that nobody believes CS4 is already handled. Its siblings are pipeline.cpp:2281 (`AutoChroma16x16`), :2356 (`ReconChroma16x16Q`) and :2413 (`AutoChroma16x16Q`), same fixed 16x16 shape. The one condition that would make :2231 a real hole is a caller passing a UV plane larger than one block; no committed caller does, and the fix should either leave it alone or add the rule behind the same guard rather than special-casing the literal. Four standalone UV-plane compositions also exist at 16x16 UV (encodeFrameReconChroma16x16 pipeline.cpp:2217, AutoChroma16x16 :2267, ReconChroma16x16Q :2337, AutoChroma16x16Q :2395). Scope: single-TU + the grid fixtures gate-pinned; the FI DC-deciding fixture still open; FS5d the named dual-domain follow-up (a 1024-position GPU kernel + bench work). Per-geometry decode conformance: the five committed artifacts (d4 33 B the 8x8-frame four-4x4-TU structure - the decoders align frame dims to 8 px so the 8x8 node reads the partition symbol; d8 30 B; d16 43 B; d32 66 B; d64 440 B, the RE7 tx-type regen sizes) decode content-1:1 per geometry via tools/verify_decode4.ps1 -Geometry. PO1 (2026-11-04) the struct-free pic_operators kernels in src/l6_pipeline/picops.{h,cpp} (namespace pipeline::picops) - 199 nb: the two residual kernels (NO clamp, the uint16 wrap-cast - matches the l6 convention), the three full-distortion kernels + the 32-single dispatcher (shift-free int64 SQR - the brief's shift-table claim did not reproduce, corrected), the yv12 copy trio and generatePadding16Bit (struct-free; AN10 had NAMED it excluded - now landed in picops); 172 nb parked named (the pack2d/unpack2d dispatches - callees are PU1's packunpack - and the five EbPictureBufferDesc-walled pic drivers); memset32bit grep-verified DEAD. SRC1 (2026-11-12) the A6 source-ops surface in src/l6_pipeline/src_ops.{h,cpp} (namespace pipeline::srcops): 380 nb ported of src_ops_process.c's 2,014, the TPL dispenser/synthesizer + the SSIM-rdmult driver - getNeighborSamplesDc :364-:376, roundFloor :1453-:1462, getOverlapArea :1423-:1451, deltaRateCost :1464-:1490, perpixelVariance :2151-:2156 (the AN8 offs-folded instances), rateEstimator :263-:276, tplModelUpdateB :1496-:1549 + tplModelUpdate :1555-:1582 (the verbatim non-reset-i scan quirk fixture-pinned), tplMcFlowSynthesizer :1589-:1602, generateLambdaScalingFactor :188-:234, generateR0beta :1604-:1697, setMbSsimRdmultScaling :2158-:2236; 1,449 nb parked named (the pcs/scs/me/tpl walls - the dispenser :524-:1200, tpl_mc_flow :1810-:1992, the kernel pair :2243-:2298); BRIEF CORRECTION: the brief's plane copy/pad helpers do not exist in this file (the only pad content is one call of svt_aom_generate_padding); RED = LNK2019 x16; 31 TEST_CASEs / 164 CHECK sites; deviations named (one flat TplStatsCell array, the mefn dispatch replaced by the offs-folded instances at the live sizes); coverage-only, no emission change. A6C (2026-11-13): the coding-loop pure helpers land in coding_loop_helpers.{h,cpp} - 2,420 nb of product_coding_loop.c/coding_loop.c/md_process.c: the neighbour-array update/copy/reset family, set_nics/set_md_stage_counts/the stage sorts, the NSQ/subsize/uv-txsize surfaces, the MV/ME helpers, the lambda chain + av1_lambda_assign_md, setup_mds/setup_pc_tree and update_coeff_cdf; 40 TEST_CASEs; the context-generation wall parked named.
 A6P (2026-11-14): pd_helpers.{h,cpp} - the pd_process.c ref-management/skip-mode/sframe pure helpers, the pic_operators pack2d/driver remainder and the coding_loop.c CFL/recon-copy helpers; 1,062 nb charged to A6; 48 TEST_CASEs.
 A6Q (2026-11-14): pd_driver.{h,cpp} + pd_pred_struct.{h,cpp} - the pd_process.c RPS/mini-gop/sframe/HME/overlay drivers and the pred_structure.c surface; 2,902 nb; 13 commits.
 A6R (2026-11-14): coding_loop_driver.{h,cpp} - the coding_loop.c drivers (av1_encode_loop, av1_encode_generate_recon, perform_intra/inter_coding_loop, update_b, encode_b) + the block_structures predicates/tile setters; 1,064 nb (the pred_structure.c 716 nb and svt_aom_move_blk_data 42 nb duplicate A6Q/A4D and are not charged). G-A6min (2026-11-15): the first independent compiled-SVT oracle for A6 - block_structures.c/.h (tile_log2, the two tile setters, the four block-mode predicates) driven from `tools/golden_gen/main_a6min.c` (498 golden lines, expected_a6min.txt) and replayed by `src/l6_pipeline/tests/test_coding_loop_golden.cpp`; 152 independent reference lines, the pre-70 gate A6 exit.
- l7_entropy - the od_ec writer/reader families + the full symbol surface: initDefaultEcFrameContext(fc, base_q_idx) (TD5b: the coefficient tables QINDEX-BUCKET-SELECTED per the spec's init_coeff_cdfs, 07.bitstream.semantics.md:1800-1820, via the verbatim getQCtx mirror of cabac_context_model.c:1907-1918; the 13 token-table families carried as the 4-bucket *_buckets.inc files mechanically split from the committed svt_gen.c extracts - no hand-transcribed values; previously the idx-0 bucket was used for every frame = the TS1 deviation, RESOLVED 2026-09-21: it was the q100 tile-divergence root cause), writeTxbCoeffs/writeBlockCoeffs/readBlockCoeffs (the token chain: txb_skip, tx-type, eob_pt/eob_extra, base_eob+br, reverse base+brs, dc_sign + raw signs + golomb; FS3-prep: the in-chain tx-type symbol requires tx_size_sqr_up < TX_32X32 - DCTONLY at 32x32/64x64 intra writes/reads NO symbol, entropy_coding.c:321-322), writeKfLumaMode/readKfLumaMode, writeSkip, writePartition/readPartition, writeTxType, updatePartitionContext (FS5a: wired into the 8x8Q/32x32Q/64x64Q emission loops), getKfYModeCtx (entropy.cpp:840 - the context is DERIVED from live neighbour modes, not pinned), updateCdf (the spec adaptation rate), writeGolomb/readGolomb. CONTEXT DERIVATION IS LIVE, not stubbed: getTxbCtx (entropy.cpp:1455) drives the per-coefficient skip context from the real neighbour arrays via the skip_contexts table, the nz-map offset LUT (nz_map_ctx_offset.inc) and the chroma ctx_base + 7 branch (entropy.h:605-612); the per-block call sites are entropy.cpp:1533 and :1562. Named scope: the skip symbol is always emitted as skip=0 ctx 0 (no skip decision is taken - pipeline.cpp:499, :685, :1356, :1694, :1982), the angle delta is always 0 in our emission (pipeline.h:156, named parked), and the tx sets fold reduced_tx_set=1 (entropy.cpp:1585). Provenance: every primitive cites the vendored extract; the per-bucket rows cite cabac_context_model.c (the court-cited [2]-bucket EobPt256 row {3089, 3920, ...} = token_cdfs.h:861 on the aom side). CHROMA (CS1b, LANDED): the uv_mode write/read pair (entropy_coding.c:1080-1081 write, decodemv.c:144-147/:823-837 read; alphabet UV_INTRA_MODES - !cflAllowed = 14 at bsize <= 32x32 / 13 at 64x64), the uv angle-delta pair (:1087-1092 / :830-833, gated on bsize >= BLOCK_8X8 AND the folded mode directional), a ComponentType enum threading six component-dim CDF families through both twins, and writeFilterIntra for the chroma walk. Named deferral: write_cfl_alphas (:1060-1071) - UV_CFL_PRED is not a D2 candidate (pipeline.cpp:1726), so the alphas are dead in our emission. SYM1 (2026-11-04) the palette + segmentation symbol surface - six palette CDF families + the EcSegProbs struct (cabac_context_model.c:477-:586 + the nine mechanical .inc extracts via the committed tools/extract_palette_cdfs.ps1), allowPalette + getPaletteBsizeCtx with the FINDING pinned (the reference's bsize >= BLOCK_8X8 gate is ENUM order, not geometry - BLOCK_4X16/16X4 pass it; the enumerated 22-bsize want[] table pins the quirk), deltaEncodePaletteColors (the odEcEncTell delta == l13_palette::deltaEncodeCost's formula), writeUniform/readUniform + readLiteralBits, writePaletteColorsY/readPaletteColorsY + the local indexColorCache twin (DUPLICATED from l13_palette - l7 cannot link l13 without a CMake edit; both port palette.c:111-141), writePaletteModeInfo (the uv continuation PARKED - the pinned writer emits no uv palette, entropy_coding.c:4371 asserts palette_size[1] == 0), the fast-context family twin (palette.c:639-776, also duplicated), tokenizeColorMap (palette.c:781-828; PAL1 had parked it) + packMapTokens + getColorIndexContext + decodeColorMapTokens - TWO roundtrip-caught defects named (the cdf-row pointer indexed the ELEMENT dimension instead of the [ctx]-th ROW; and an out-of-range fixture map value, the fixture's bug), the wb trio duplicated into l7 (entropy_coding.c:1343-1382; l7 cannot link l8 - cycle) + rbRead* + writeSegFeatures/readSegFeatures (a third caught defect: the seg-enabled bit was a parameter; the reader reads enabled itself and FORCES update_map=1/temporal=0/update_data=1 at PRIMARY_REF_NONE), getSegmentId/updateSegmentationMap/getSpatialSegPrediction/negInterleave/negDeinterleave/writeSegmentId/readSegmentId. SVT-side 634 nb (481 new-to-the-port + 153 duplicated with l13) + 242 nb aom reader twins (out-of-tree, not in the denominator). Parks named: write_palette_colors_uv (does not exist in the pinned encoder; the aom read twin parked with it), the uv palette families LANDED but unreachable (the uv emission is DCE'd upstream), the seg TEMPORAL path (the SVT writer SVT_ERRORs on it, entropy_coding.c:4895-4903). A5E (2026-11-13): the INTER symbol + context surface lands in inter_symbols.{h,cpp} - 818 nb of entropy_coding.c: the comp-index/group, skip-mode, intra-inter, motion-mode, inter-mode/drl, mv-component/encode_mv, switchable-interp, ref-mode/comp-ref/uni-ref/bwdref/single-ref context family and write_ref_frames, with the 19 inter CDF default extracts; 24 TEST_CASEs; the frame-header/tile writers stay parked named.
 A5H (2026-11-14): header_symbols.{h,cpp} - the entropy_coding.c frame-header/tile-info writer surface (restoration/segmentation/loopfilter/cdef/quantization, tile limits/cols/rows/info, render-size/superres/frame-size, sequence header/color/GM/film-grain, the primitive bit writers); 1,831 nb; 33 TEST_CASEs.
- l8_bitstream - the bit assembly: wb family (bit writer), uleb128, OBU header + temporal delimiter, SPS encode (writeSequenceHeaderObu, sps_obu; FS5b: maxDim-parameterized max frame dims - frame_width_bits = msb(maxDim), the default 32 = the committed walk), the frame-header v1 (writeFrameHeader, lossless q0, 22-bit walk + 2 pad = 3 bytes) and v2 (writeFrameHeaderV2, lossy q100, 40-bit walk - verified field-by-field against both aom decodeframe.c and dav1d obu.c), assembleStructuralKeyframeTUv2 (TD + SPS + OBU_FRAME; FS5b: the dims threaded through bsf3EncodeSps), the committed artifact SET src/l8_bitstream/tests/goldens/structural_keyframe*.obu - the 66-byte d32 (TD5b: the v2 header + the idx-2-coded tile, the four-16x16-leaves walk; decodes exit 0 with the content 1:1 - the ecfrm_recon fingerprint 05 08 0c 11, byte-diffs 0/1024) plus the FS5 per-geometry set (d4 33 B = the 8x8-frame four-4x4-TU structure - the decoders align frame dims to 8 px; d8 30 B; d16 43 B; d64 440 B - each three-way-identity-tested and content-1:1 measured per geometry; tools/verify_decode4.ps1 -Geometry = the standing instrument; the sizes are the RE7 tx-type regen). Gate: tu_bytes_v2 47 + tu_bytes_v2_d4/d8/d16/d64 (tools/golden_gen). COLOR HEADERS (CS3, LANDED - the layer map used to stop at v2): writeSequenceHeaderObuV3 (bitstream.cpp:390, the D1 un-patch: mono bit 0, the 4:2:0 colour config, chroma_sample_position = UNKNOWN, separate_uv_delta_q = 0) + writeFrameHeaderV3 (bitstream.cpp:413, v2's 40 bits + the unconditional U/V delta_q bits = 42 bits + 6 pad = 6 bytes) + assembleStructuralKeyframeTUv3 (bitstream.cpp:476). The D1 mono producers stay pinned for the mono artifact set. The committed artifact set is NINE .obu files: the five grayscale above plus color4 214 B / color8 161 B / color16 136 B / color32 165 B (the RE7 tx-type regen; color4 201 -> 198 B at CS7 -> 183 B at RT21 -> 214 B at RE7, color8 139 -> 137 B at CS7 -> 161 B at RE7; the earlier sizes are correct statements about their own commits); the per-artifact decode outcomes are in docs/decode_conformance.md.
- third_party/ - vendored SVT-AV1 (1:1 source of truth), doctest, hardware docs (perf-axis only: PTX ISA, GP104 whitepaper, Pascal Tuning Guide, Nsight-focused guides; CUDA 12.2 profiling is ncu, not nvprof). NOTE for anyone auditing third_party: it is NOT just SVT-AV1 + doctest. third_party/aom is a FULL libaom checkout (av1/decoder/decodeframe.c, av1/decoder/decodemv.c, av1/common/token_cdfs.h, av1/encoder/av1_quantize.c are all present and are the resolution target for the aom-side citations in docs/provenance.md and docs/color.md), third_party/aom_dsp carries src/entdec.c + src/bitreader.c, and third_party/dav1d is **present in the working directory but NOT tracked by git** (see the evidence contract below - "vendored" is ambiguous across exactly these two trees, and only one of the two senses is true of each).

## The evidence contract: the working directory, not git

**A measurement is durable if the WORKING DIRECTORY holds its subject, and
only then.** Git tracks what it tracks; the working directory is what makes a
claim re-checkable by the next session, and the two are not the same surface.
This was unstated, which is why the next session read a dead instrument as a
live convention. State the sense, every time.

**"Vendored" has two senses and they are not interchangeable.** Measured
2026-09-29, and note the two trees DIFFER in kind, not merely in degree:

| tree | sense A: in the working directory | sense B: tracked by git |
|---|---|---|
| `third_party/dav1d/` | PRESENT, 359 files, **no `.git` of its own**, `dav1d_api_version_major` 7 / meson `version: '1.5.4'` | **NOT vendored** - listed in `.gitignore` (line 9), `git ls-files` returns 0 |
| `third_party/aom/` | PRESENT, 1522 files excluding its own `.git` (1550 including), **has its own `.git`**, HEAD `208e9c49db` | **NOT vendored** - listed in `.gitignore` (line 8), `git ls-files` returns 0 |

So: **neither is vendored in the git sense.** Both are working-directory
checkouts, identical in KIND to the retired `%TEMP%` throwaway - differing
only in being pristine and correctly placed. `dav1d` and `aom` survive a
reboot; **neither survives a fresh clone.** A citation into either is
checkable *while this working directory stands* and is not reproducible from
the repository alone. Say which sense you mean: "vendored" unqualified is
wrong for both, and "dav1d is not vendored, therefore do not use it" is wrong
in the working-directory sense, which is the sense the standing instruction
uses. **Use both trees.** dav1d is the resolution target for the dav1d-side
citations; aom is the target for the aom-side ones.

**The contract, in the three cases that actually arise:**

0. **A BRIEF IS NOT A SOURCE.** A figure handed to you in a session is not
   citable until it is re-derived, and a brief that pairs two numbers invites
   a comparison between two different SUBJECTS. The general form: **if a
   figure cannot be re-derived, that is a finding about the BRIEF, not a
   defect in the number** - so measure the subject, and report which subject
   you measured. Both parties got this wrong in one exchange, four commits
   after this contract was written: a brief paired a `%TEMP%` throwaway's
   luma ("Y max 255, mean 233.5") against ffmpeg's ("94/24.0"), where the
   second half is real and is **color4** (measured 2026-09-29: Ymin 0, Ymax
   94, Ymean 23.9629, reproducing exactly) and the first is not citable at
   all; and the agent then compared the throwaway's **color16** against that
   color4 half, so the two numbers were about different artifacts. A brief is
   the one input with no provenance of its own, so it is exactly where a
   recollection enters the tree wearing the appearance of a measurement.
   Re-measuring is not scepticism about the brief; it is the only way to find
   out which artifact a number is about.
1. **A measurement living only in `%TEMP%` is a RECOLLECTION, not a citation.**
   It is not citable, not verifiable, and it does not become citable by being
   described accurately in a commit message. Either move the subject into the
   working directory or record the result as a claim in a doc, with the
   command that produced it.
2. **A measurement derived from `third_party/` IS citable while the working
   directory stands** - and its subject matter is **the decoder, never a build
   of it.** The reference is the source. An instrumented copy is a different
   thing and, as the retired throwaway demonstrated, a wrong arbiter.
3. **A measurement that touches neither** - a gate diff, an `.obu` decode, a
   ctest run - is citable because the committed gate, the committed
   artifacts, and the test suite carry it. That is the durable core, and it
   is why the working-directory rule is about the reference trees, not about
   every number in this repo.

**The throwaway dav1d is RETIRED (2026-09-29), not parked.** Superseding the
two-exit entry in `docs/todo.md` at `33e9199` so the next session does not
read a live convention for a dead instrument. The brief's proposed grounds
are partly right and I re-measured rather than restated them:

- **It cannot arbitrate, and the reason is sharper than "wrong numbers": it
  is an INSTRUMENTED decoder, not upstream.** Measured - `dav1d_td4/src/
  recon_tmpl.c` carries **66** RT-marked lines against its own untouched
  baseline copy's **22**. A patched arbiter is a different decoder wearing
  upstream's name, and it is exactly the "instrumented copy" this contract
  forbids.
- **It diverges on luma from a genuinely independent implementation.** Both
  decode the same artifact to YUV; luma only, first 4096 B, both 4:2:0 so
  the Y plane is the first 4096 bytes in each: on
  `structural_keyframe_color4.obu` the throwaway gives **max 160, mean
  118.1**, ffmpeg's `libaom-av1` gives **max 94, mean 24.0**. A 4.9x mean
  gap on the luma plane of a committed artifact. (`color16` gives 158/83.8
  against 93/24.1, the same direction and a 3.5x gap - measured again
  2026-09-29 and consistent with the first run.) The comparison is
  apples-to-apples by construction, not by luck: both files are 64x64 4:2:0,
  so Y occupies bytes 0-4095 in each and the luma plane is the same 4096
  bytes in both.
- **It is not in the working directory and cannot be**, being `%TEMP%`, which
  does not survive a reboot - the case-1 failure above, live.
- **It is not needed.** ffmpeg exposes `libaom-av1` (and `libdav1d`, and
  `av1`) as independent decoders, so the acceptance check has a real arbiter
  that is not this project's own code. `tools/verify_decode4.ps1` is the
  standing instrument; the throwaway was a debugging aid, and a debugging aid
  that is patched, mis-arbitrating, and non-durable has no residual value.
  **A wrong arbiter that looks like evidence is the specific harm** - it is
  worse than no arbiter, because it produces confident numbers.
 A7P (2026-11-14): packet_helpers.{h,cpp} - the packetizer OBU composition, TU aggregation/layout, bitstream-unit carriers and reorder-queue index math; 421 nb; 22 TEST_CASEs; the SPS region stays byte-identical to the committed artifact.
- l9_analysis - content analysis (AN-series). AN1 LANDED 2026-11-01:
  analysis::mean8x8 in src/l9_analysis (host-only, CMake mirrors l5_motion,
  ctest target l9_analysis), the 8x8 port of svt_compute_mean_c
  (pic_analysis_process.c:194-216, declaration twin compute_mean.h:21 which
  is A12-classified - both anchors cited, the cross-area question named in
  coverage_areas.txt), VARIANCE_PRECISION = 16 at pic_analysis_process.c:36.
  The campaign's 22-slice decomposition (AN0 scout, phases A-D) lives in
  docs/todo.md section A0; the target area is A11 in the coverage metric
  below. AN2 LANDED 2026-11-01: analysis::meanSquare8x8, the 8x8 port of
  svt_compute_mean_squared_values_c (pic_analysis_process.c:220-240,
  declaration twin compute_mean.h:26), same layer, same test file
  (src/l9_analysis/tests/test_variance.cpp); the SSE2 twin cross-check and
  the consumer-scale cross-check are recorded in the AN2 register entry.
  AN3 LANDED 2026-11-01: the sub-mean pair - analysis::subMean8x8
  (svt_compute_sub_mean_8x8_c, pic_analysis_process.c:242-261,
  compute_mean.h:31, uint16 stride) and analysis::subMeanSquareValues
  (svt_aom_compute_sub_mean_squared_values_c, :263-284, compute_mean.h:34,
  generic w/h) - rows {0,2,4,...} via the skip = vi + vi loop, then
  << 3 / << 11 with NO division; the << 11 is the HALF-area normalization
  confirmed by the SSE2 twins (sub << 11 vs full << 10) and the consumer
   variance scale, and it is HARDWIRED for every (w,h) (the code, not the
   comment); register entry in docs/todo.md section A0.
   AN4 LANDED 2026-11-01: analysis::intermVarFour8x8, the port of
   svt_compute_interm_var_four8x8_c (pic_analysis_process.c:286-313,
   compute_mean.h:40) - the COMPOSITION that CALLS the AN3 pair, never
   recomputes: four subMean8x8 + subMeanSquareValues(stride, 8, 8) pairs at
   offsets 0, 8, 16, 24 accumulated +8, i.e. FOUR SIDE-BY-SIDE 8x8 BLOCKS
   along one row origin, all reading rows {0,2,4,6} (the reference's own
   "(0,1)..(0,4)" comments are meaningless labels and the brief's
   "16x16 raster quadrants" reading is NOT the mechanics; the live caller
   pic_analysis_process.c:350-359 passes the frame-strided buffer and
   advances blk_offset by 32 per call); register entry in docs/todo.md
   section A0. AN5 LANDED 2026-11-01: analysis::calculateHistogram
   (calculate_histogram, pic_analysis_process.c:170-188; NO header
   declaration twin - grep-verified file-local to its .c, and its real
   name is calculate_histogram, not the brief's
   svt_aom_calculate_histogram), the 256-bin PIXEL-VALUE histogram: the
   outer loop steps its counter by decim_step but selects the row by
   POINTER advance (stride * decim_step), the inner steps the column;
    sum accumulates the SAMPLED pixels (the caller rescales by
    decim_step^2 at :569 and pre-initializes bins to 1 at :545-547);
    host only, no GPU twin (parked per the brief). AN6 LANDED
    2026-11-01: analysis::downsample2d, the port of
    svt_aom_downsample_2d_c (pic_analysis_process.c:134-164, declaration
    twin Codec/motion_estimation.h:33-35 - charged to A3, the body
    counted under A11), the 2x2 0-phase decimation GENERIC over
    decim_step: the input pointer is pre-advanced by half_decim_step
    rows (:148) and prev_input_line is one stride above it (:151), so
    the summed 2x2 window sits at rows/cols {half-1, half} WITHIN each
    decim_step cell (the cell's top-left 2x2 at step 2, its MIDDLE 2x2
    at step 4 - the live callers pass 2 at :1504-1510 and 4 at
    :1530-1536); each output is (sum + 2) >> 2 (:157); host only, no
    GPU twin (parked per the brief). AN7 LANDED 2026-11-01:
    analysis::b64Variance, the port of compute_b64_variance
    (pic_analysis_process.c:318-442, static, single caller :610, NO
    header declaration twin - grep-verified file-local to its .c), the
    RDO-input chain's capstone composing the landed AN primitives:
    sixteen intermVarFour8x8 calls in the live BLOCK_MEAN_PREC_SUB
    branch (:347-361, blk_8x8_idx = 8*row + 4*colGroup, blk_offset +32
    per call) or 64 mean8x8 + meanSquare8x8 pairs in the FULL branch
    (:335-346, ported because the reference carries it; the live
    reference always selects Sub, enc_handle.c:4339), then the
    16x16/32x32/64x64 folds each >>2 over {+0,+1,+8,+9} at 16R + 2C
    and {+0,+1,+4,+5} at 8P + 2Q - every fold independent PER ARRAY
    (means from means, squared-means from squared-means), no level
    recomputes from pixels; variance = (sq - mean*mean) >> 16 with the
    sub-block loops gated on allintra || aq_mode == 1 ||
    variance_octile (:412) and the 64x64 entry unconditional
    (:438-441); the sbVar layout is the EbMeTierZeroPu bases
    (me_context.h:47/:48/:52/:68: 0/1/5/21), only 0..84 ever written;
    named deviations: scs/pcs/b64_idx/origin dropped (y at the block
    origin, sbVar ONE flat row), the stack arrays exposed as
    out-params, the :412 gate and the prec selector threaded as
    parameters; host only, no GPU twin (parked, named).
  AN8 LANDED 2026-11-01: the screen-content detector pair - TEN new
  primitives: countColorsWithThreshold (svt_av1_count_colors_with_
  threshold, pic_analysis_process.c:911-930), isValidPaletteNbColors
  (is_valid_palette_nb_colors, :956-978, static, the nb_colors <= 1
  palette gate its caller relies on), findDominantValue
  (svt_av1_find_dominant_value, :984-1003, strictly-greater update =
  first max wins ties), dilateBlock (svt_av1_dilate_block,
  :1024-1076), variance16x16/variance8x8 (the VAR(W,H) macro
  instances, C_DEFAULT/variance.c:141-190 - A14's first new lines
  since the row was written; the detectors call vf(src, stride,
  svt_aom_eb_av1_var_offs, 0, &sse) with the offs constant 128 at
  ref_stride 0 :936-942, so the 128 cancels: the return is the
  population-variance SUM, :189's (int64_t) cast + truncating division
  kept) and getSbyPerpixelVariance16x16/8x8 (svt_av1_get_sby_perpixel_
  variance, :944-952: ROUND_POWER_OF_TWO(var, eb_num_pels_log2_
  lookup[bs]), definitions.h:457 + common_utils.c:39 -> 8/6; the
  fn_ptr dispatch replaced by per-size wrappers), ScAaCounts
  (Sc_AA_Counts :1078-1086), scAaCollectCounts
  (svt_aom_sc_AA_collect_counts, :1088-1190: multiplier 2 + the
  checkerboard initial_col + 2*blk_w step under fast_detection
  :1096-1104, region_id = ((r>=h2)?2:0)+((c>=w2)?1:0) :1106-1108, the
  complex branch dilates and re-counts, the x2 fast counts
  :1177-1187), isScreenContent (svt_aom_is_screen_content, :1354-1429:
  16x16 pass thresh 4/var 0 -> sc_class0..3 :1386-1398, 8x8 pass
  var 16 -> sc_class4 :1427-1428) and isScreenContentAaAware
  (svt_aom_is_screen_content_antialiasing_aware, :1207-1350: 16x16
  collect final 6/var 5, 8x8 collect final 8/var 50, six class
  formulas :1297-1321). pcs->enhanced_pic + the scs fast flag threaded
  as parameters (b64Variance deviation pattern); sc_class5 is NEVER
  written by is_screen_content (grep-verified) - zero-init false named.
  BRIEF CORRECTION (measured against the reference's actual inputs):
  the detectors consume NONE of the AN1-AN7 primitives - AN5's
  histogram (caller :560) and AN7's b64Variance (caller :610) are
  disjoint from :911-1429; the spans call their own helpers. Caller
  context: pd_process.c:4795-4822 (mode 2 gates is_screen_content to
  <= 1080p; mode 3 = AA-aware; is_input_luma_dominant at :4813 reads
  pcs->chroma_downsampled_pic, NOT enhanced_pic). Host only, no GPU
  twin (parked, named).
  AN9 LANDED 2026-11-01: analysis::isInputLumaDominant, the port of
  svt_aom_is_input_luma_dominant (pic_analysis_process.c:1440-1493)
  with its eight FRAME_LUMA_DOMINANT_* defines (:1431-1438: SAMPLE_STEP
  8, CORE_THR 16, TAIL_THR 18, MIN_CORE_PCT 85, MIN_TAIL_PCT 95,
  NEUTRAL_THR 6, UV_DIFF_THR 4, MIN_NEUTRAL_PCT 75). SELF-CONTAINED
  (no AN1-AN8 helper calls): samples every 8th CHROMA pixel over
  (width>>1) x (height>>1), counts chroma_mag_sq = du*du + dv*dv
  against core <= 256 / tail <= 324 and the neutral box
  (|du| <= 6 && |dv| <= 6 && |uv| <= 4), returns sample_cnt &&
  core*100 >= sample*85 && (tail*100 >= sample*95 ||
  neutral*100 >= sample*75) (:1490-1492) - three nested classes
  (neutral -> core -> tail). Caller: pd_process.c:4813 passes
  pcs->chroma_downsampled_pic gated on scs->detect_luma_dominant_input
  (:4812); chroma_downsampled_pic is a 4:2:0 buffer desc carrying the
  LUMA dims (pcs.c:1192-1199) - why the >>1. Named deviations: the
  null/EB_YUV400 guard (:1441-1443) threaded as the monochrome flag;
  the uv_w/uv_h == 0 guard (:1448-1450) kept but behavior-redundant
  with the sample_cnt conjunct (dropping it is not observable). Host
  only, no GPU twin (parked, named).
  AN12 LANDED 2026-11-02: the 1D FFT kernels - BOTH families, the first
  FLOAT slice in the layer (every preceding primitive is fixed-point).
  analysis::fft1d2/4/8/16/32 = GEN_FFT_2..GEN_FFT_32
  (fft_common.h:113-414, 298 non-blank) and analysis::ifft1d2/4/8/16/32
  = GEN_IFFT_2..GEN_IFFT_32 (:416-823, 406 non-blank), transcribed
  verbatim as scalar float (T_VEC = float, load/store = point
  read/write, add/sub/mul = the float operators - the macros' own
  scalar instantiation, fft.c:82-86 fwd / :173-177 inv). N-set
  {2,4,8,16,32} for both families; no other N exists in the reference.
  The 2D drivers fft_2d_gen/ifft_2d_gen (fft.c:51/:108) are AN13, NOT
  here. TOLERANCE (the first float decision, test-header documented,
  inherited by AN13-AN15): EPSILON = 1e-4 ABSOLUTE for per-transform
  assertions - the kernels are pure float graphs with NO libm in
  :113-823, but the twiddles are 6-decimal truncations (<= 4.7e-7 each;
  measured worst port-vs-definition delta 1.01e-5 at N=16 r_1); ONE
  derived exception: the fft->ifft round-trip fixture uses n * 1e-4
  (the inverse re-sums the forward's truncation noise across n terms;
  measured deltas 0 / 0 / 9.5e-6 / 1.5e-4 / 2.4e-4 at N = 2/4/8/16/32).
  Fixture discipline: impulse (all-ones -> DC only), sinusoid at bin 1
  (energy in exactly one packed slot; N=16 r_1 = 8, N=32 r_1 = 16),
  generic non-symmetric instrument-derived vectors, ifft DC-impulse +
  hand-chosen non-symmetric spectra + the round-trip composition, plus
  stride fixtures. Six mutations captured against the FINAL fixture set
  (twiddle corrupt x2, re/im swap x1, dropped mul x1, ifft asymmetry x1,
  w16 half swap x1), all killed by named fixtures. The register's
  corrected scout errors: the anchor is fft_common.h:113-414/:416-823,
  NOT :114-330, and the "cos/sin tables" are inline literals, no tables
  exist. Host only, no GPU twin (parked, named - scout marked [G]).
  TF1 (2026-11-04) the temporal filtering kernel family in
  src/l9_analysis/temporal_filter.{h,cpp} (namespace analysis::temporal)
  - 534 nb of temporal_filtering.c measured span-by-span (judge exact):
  the log1p_tab_fp16 table :339-:565 (227, mechanically extracted, 0
  hand-typed), noise_log1p :568-:586, the decay/shift factors :589-:619,
  the expf/sqrt tables :624-:677, the squared-error sum :697-:707 and
  both planewise kernel pairs (zz :738-:814, non-zz :930-:1087); the
  consumed MeContext fields threaded as parameters; the brief's "partial
  vs full split" phrasing did not reproduce - the actual half-open
  subblock/quadrant rule pinned via M3. PARKED named: the hbd twins, the
  subpel searches, block_plane_wise, apply_filtering_central (wall deep).
  PU1 (2026-11-04) the pack/unpack + blend + VAR family in
  src/l9_analysis/packunpack.{h,cpp}: pack_unpack_c.c WHOLE (183 nb, all
  7 kernels), blend_a64_mask_c.c WHOLE (31 nb - its reference name
  carries "highbd" but it is struct-free; judgment named) and
  varianceCore + the 20 missing VAR instances (general two-buffer shape;
  AN8's offs-folded shape coexists) = +236 in A14; the FINDING pinned:
  at bStride 0 varianceCore still indexes b[0..w-1] - the offs array is
  REAL. PARKED named: SUBPIX/OBMC_VAR families, the bilinear helpers,
  upsampled_pred, the highbd wrappers. Both host only, no GPU twins.
 A11D (2026-11-14): the temporal-filtering central path - apply_filtering_central (8-bit + hbd), get_final_filtered_pixels, tf_use_64x64_pred, convert_64x64_info_to_32x32_info, set_hme_search_params_mctf; 197 nb charged to A11 (+40 nb of svt_psnr HIGHBD_VAR to A13).
 A11E (2026-11-14): temporal_driver.{h,cpp} - the temporal_filtering.c driver surface (block-plane-wise, subpel searches, inter-prediction drivers, produce-pic carriers, pad/decimate, save buffers); 2,209 nb; 34 TEST_CASEs.
 A11F (2026-11-14): the noise_model.c grain surface (pointwiseMultiplyC, getGrainParameters, the half-cos window tables + getHalfCosWindow, ditherAndQuantize/applyWindowFunctionToPlane, wienerDenoise2d), the resize.c superres decision and the firstpass stats machinery; 1,290 nb (664 nb is the half-cos window TABLE, labeled).
- l10_filters - the 8-bit deblocking kernel family (A8 campaign, DF1+DF2).
  Ported 1:1 from the pinned deblocking_common.c: the mask/flat/hev gates
  (filterMask2/filterMask/filterMask3Chroma/flatMask3Chroma/flatMask4/
  hevMask :152-:223), the filter4/6/8 cores (:225-:317), the
  lpfHorizontal/Vertical 4/6/8 entry points (:253-:386, blimit/limit/
  thresh flattened from the SIMD_WIDTH element-[0] reads to scalars) and
  updateSharpness (:568-:589, hev_thr excluded - set by the
  loop_filter_frame_init wall, not in DF1); highbd_* and
  signed_char_clamp_high are PARKED. Host only, no GPU twin. COVERAGE-ONLY
  slice: moves no conformance count, touches no bitstream (the filter
  enable bits stay literal 0). DF2 LANDED: the 14-tap family (95 nb,
  measured 23+35+4+30+3) - filter14 (:786-:809, the 13-tap
  [1,1,1,1,1,2,2,2,1,1,1,1,1] writing op5..oq5 with RPOT(...,4), op6/oq6
  untouched), mbLpfHorizontalEdgeW (:811-:847, step=4, taps s[-7p..+6p],
  flat2 = flatMask4(1, p6, p5, p4, p0, q0, q4, q5, q6) - the OUTER flatness
  vs p0/q0) + lpfHorizontal14 (:849-:852, count=1 with step=4 = FOUR
  columns per call, pinned from the code), mbLpfVerticalEdgeW (:854-:885)
  + lpfVertical14 (:887-:889, count=4 = four rows); the else chain STACKS
  filter14 -> filter8 -> filter4 composed from the DF1 primitives (the
  mb_* edge functions are file-local static in the port as in the
  reference). Mutations M1 (swapped op5 tap order), M2 (flat2 span
  p5-for-p6), M3 (else chain reordered to filter4), M4 (RPOT shift 3) each
  killed by a named fixture; the h/v count pins are mutation-verified too.
  CDEF1 LANDED (2026-11-04): a SECOND file pair, cdef.{h,cpp} - the CDEF
  find_dir + filter kernel family of cdef.c, 367 nb: sign :16-:18,
  constrain :20-:27 (the damping/get_msb guard; cdefSign/cdefConstrain
  exported for testability, DF1 signedCharClamp precedent), the padded
  directions table :35-:56 + :58 (kCdefDirectionsPadded, the +2 offset
  folded into cdefDirections/cdefDirectionsRc accessors), adjust_strength
  :66-:70, cdefFindDir :88-:150 (THE SPEC kernel: div_table
  {0,840,420,280,210,168,140,120,105} - div_table[8] = 105 = 840/8, the
  8-pixel-bucket weight; cost MAXimizes because cost[d] is the weighted
  variance around per-line means along direction d), cdefFindDirDual
  :152-:156 + cdefFindDirList :158-:187 (list walker, CdefList +
  kCdefNblocks = 16), pri/sec taps :189-:190, cdefFilterBlock :193-:254
  (the 16-bit SPEC filter: kCdefVeryLarge 0x7F7F sentinel, max guarded,
  min unguarded-but-sentinel-never-wins, int16 sum, round-half-away
  (8+sum-(sum<0))>>4), cdefFilterBlock8bit :257-:300 (interior twin, no
  sentinel, sub = BLOCK_4X4 ? 1 : sub), cdefFindDir8bit :303-:311 +
  cdefFindDirDual8bit :313-:317 + cdefFindDir8bitList :509-:535 (widen,
  delegate), cdefTapOffFrame :427-:430 + cdefFilterBlock8bitBounded
  :437-:504 (the frame-edge kernel: off-frame taps excluded from
  sum/max/min - the geometric equivalent of the sentinel; single damping).
  Local CdefBlockSize enum (only equality used; l0_core::BlockSize lacks
  4X8/8X4 - named deviation). The 16-bit kernel is the SPEC; the 8-bit
  twins are their own 1:1 bodies and the derivation relationship is pinned
  BY TESTS (8-bit == 16-bit widened; bounded == 16-bit-with-sentinels at
  exactly the off-frame taps, both corners). Integer-only (no float in the
  family). LANDED AFTER CDEF1 (2026-11-04): CDEF2, the fb/lbd driver
  chain + the copy helpers (svt_cdef_filter_fb :322-:402,
  cdef_filter_fb_lbd_impl :542-:638, the luma/chroma wrappers
  :640-:704, the svt_cdef_filter_fb_lbd dispatch :706-:778, and
  cdef_copy.h svt_cdef_copy_rect8 :28-:74 + svt_aom_copy_rect :79-:85
  + svt_aom_copy_sb8_16 :96-:105 - 377 nb; the strength derivation
  factored out as cdefPriStrength/cdefSecStrength, cdefSign
  precedent), and CDEF3, the enc_cdef mse/search block (the four
  mse_8xn/4xn 16bit/8bit kernels, svt_aom_compute_cdef_dist_16bit/
  _8bit, cdef_apply_fb :200-:298, svt_search_one_dual_c :714-:772 +
  joint_strength_search_dual :787-:818, and cdef_copy.h
  svt_aom_fill_rect :88-:94 - 318 nb; the struct-walled driver chain
  svt_sb_compute_cdef_list / svt_av1_cdef_frame / svt_pick_cdef_from_
  qp / propagate_cdef_strength / finish_cdef_search stays parked, and
  corner_match.c/corner_detect.c stay orphaned). RESTORATION (LR1 +
  LR2, src/l10_filters/restoration.{h,cpp}, the A8 restoration.c
  spans): LR1 the math core, 243 nb - sgr_params :31-:49,
  extend_frame_lowbd :110-:126 + the svt_extend_frame entry :150-:157,
  copy_tile_lowbd :159-:164 + the dispatcher :173-:180, the
  boxsum1/boxsum2/boxsum family :430-:594 (edge handling is
  TRUNCATION - a 2D box sum clamped at the array bounds, pinned by an
  independent clamped-box oracle), svt_decode_xq :597-:608 (the
  params-aware form, NOT the brief's spec-style constants) and the
  x_by_xplus1/one_by_x tables (0-mismatch formula oracles over ALL
  entries); LR2 the selfguided restoration family, 306 nb - the fast
  internal :632-:764 (estimation rows stepped by 2, *6/*5 kernels),
  the slow internal :766-:884 (stride 1, the 3x3 *4/*3 kernel),
  svt_av1_selfguided_restoration_c :886-:922 and
  svt_apply_selfguided_restoration_c :924-:962 (6 named-parked: the
  highbd staging loop and the CONVERT_TO_SHORTPTR write). highbd
  branches assert-parked (8-bit discipline); enable_restoration stays
  0, so CDEF2/CDEF3/LR1/LR2 are all COVERAGE-ONLY. Parked still: the
  stripe machinery (setup/restore_processing_stripe_boundary,
  get_stripe_boundary_info), wiener_filter_stripe, sgrproj/wiener
  stripe + highbd, the :1040+ filter_unit/frame walkers and the tile
  walkers/boundary-line savers. Mutations: the whole-pair dir+2/dir-2 swap
  SURVIVES BY CONSTRUCTION (read multiset invariant) - sharpened to the
  minimal observable s0-only swap, killed by the asymmetric sec fixture;
  div_table[1]<->[2] killed by a weighting fixture derived with an
  independent PS replica (cost[6] 36,126,720 > cost[0] 36,114,432);
  damping-shift, sentinel-guard-inversion and edge-flag mutations each
  killed by named fixtures.
  GR1 (2026-11-04) the film grain synthesis core in
  src/l10_filters/grain.{h,cpp} (namespace l10_filters::grain) - 998 nb
  of grainSynthesis.c's 1,140: gaussian_sequence :28-:181 (2,048 entries
  transcribed, caveat STATED, diff-verified), the rng pair :306-:328,
  init_arrays :182-:266, the luma/chroma grain generators :328-:466,
  scaling :466-:506, add_noise_to_block :506-:607, params_equal
  :709-:793, the copy helpers + boundary overlaps :793-:865 and the
  frame driver :865-:1140; hbd :607-:709 (92) + dealloc :266-:287 (18)
  named-parked; the brief's noise_shape parameter does not exist in the
  reference (corrected). LR3 (2026-11-04) the restoration stripe/unit
  family - 249 nb ported: whole_frame_rect, count_units_in_tile,
  get_stripe_boundary_info, setup/restore_processing_stripe_boundary,
  wiener_filter_stripe, sgrproj_filter_stripe,
  svt_av1_loop_restoration_filter_unit; the wiener stripe consumes
  convolve::wienerConvolveAddSrc (the l10 link line gained av1_convolve
  under a JUDGE COURT ORDER, one line); FINDINGS pinned:
  WienerInfo's alignas(16) is LOAD-BEARING (the convolve selects its
  tap row BY ADDRESS ALIGNMENT, measured offV=15) and the wiener
  stripe's w round-up rule differs from sgrproj's plain AOMMIN; 571 nb
  parked named (the highbd stripes, the Av1Common-walled filter_frame
  pair, the tile walkers). RE8A (2026-11-11, judge takeover) the
  deblocking DRIVER machinery in src/l10_filters/deblock_driver.{h,cpp}
  (struct-free, the walls threaded; CONFORMANCE-FREE, RE8B wires):
  deblocking_common.c get_filter_level_delta_lf :46-:81 (35 nb) +
  loop_filter_frame_init :86-:149 (56); deblocking_filter.c
  scaled_buffer_offset :101-:108 (8), setup_pred_plane :110-:129 (19),
  setup_dst_planes :131-:193 (63), get_transform_size :196-:211 (14),
  set_lpf_parameters :213-:334 (111), filter_block_plane_vert :340-:466
  (123), filter_block_plane_horz :467-:603 (131), loop_filter_sb
  :604-:683 (72), loop_filter_frame :684-:710 (23),
  pick_filter_level_by_q :1016-:1109 (83) = 738 nb span-measured;
  245 cases / 33,302 assertions; the enumeration tests caught a real
  kSsSizeLookup transcription bug (rows 19-21 [1][1] 14/15/16 ->
  17/18/19) and pinned the chroma odd-mi read, skip-forces-depth-0, the
  SB-local dst.buf contract and the frame-header plane gates; PARKED
  named: the search walls :828-:953/:954-:1010/:1110-:1286 and the SD
  copy/SSE trio :711-:822; highbd assert-parked; plane_type not carried.
  A8W1 (2026-11-12, judge takeover) the hbd deblocking family + the
  DLF-search walls in src/l10_filters/deblock_hbd.{h,cpp} and
  deblock_driver.{h,cpp}: 770 nb measured (347 the hbd kernel family -
  signed_char_clamp_high :34-:44, highbd_flat_mask3_chroma :194-:203,
  highbd_filter_mask2 :388-:398, highbd_filter_mask :400-:414,
  highbd_flat_mask4 :416-:427, highbd_hev_mask :429-:437,
  highbd_filter4 :439-:471, lpf_horizontal/vertical_4 :473-:505,
  highbd_filter8 :507-:524, lpf_horizontal/vertical_8 :526-:558,
  highbd_filter14 :591-:627, highbd_mb_lpf_horizontal_edge_w :629-:672,
  lpf_horizontal_14 :674-:677, highbd_filter_mask3_chroma :679-:690,
  highbd_filter6 :692-:706, lpf_vertical/horizontal_6 :708-:739,
  highbd_mb_lpf_vertical_edge_w :741-:779, lpf_vertical_14 :781-:784;
  423 the walls - disable_dlf_th :29-:32, svt_copy_buffer :711-:740,
  picture_sse_calculations :742-:770, try_filter_frame :772-:822,
  search_filter_level :828-:952, me_based_dlf_skip :954-:1010,
  svt_av1_pick_filter_level :1110-:1286); the RE8A assert-parks RESOLVE
  (filterBlockPlaneVert/Horz dispatch the 4/6/8/14 cases on the plane's
  bit depth); 315 cases / 35,207 assertions; FOURTEEN judge-adjudicated
  errata (all staged-fixture defects; the filter8 bd=10 op1 absolute
  114 -> 101, the flat fallbacks, the tempPic WRITE-bind, the element
  stride r*stride*2); parks named: the svt_aom_ac_quant_qtx call site
  (the walls' q IS the dequant), the dlf_process persistence of
  zero_filt_sse/best_filt_sse, the recon-pic selector, the EB_NEW
  temp-recon allocation; conformance-free. A8R (2026-11-13): the restoration_pick.c pure-math surface lands in restoration_pick.{h,cpp} - 831 nb: the proj-error/subspace family, the sgr search (encode/apply/search/count), the wiener normal equations/linsolve/decompose/score/finalize/count and both hbd twins; 23 TEST_CASEs; the RestSearchCtxt driver wall parked named.

## New module layer map (the wave-era layers, src/)
 A8D (2026-11-14): cdef_driver.{h,cpp} - cdef_frame/pick_from_qp/propagate/finish, the cdef_process compute_dist/seg_search/copy_recon/superres, the rest-kernel iter, the grain hbd twins and the restoration hbd branches; 1,583 nb; 52 TEST_CASEs.
 A8E (2026-11-14): the restoration stripe machinery (setup/restore_processing_stripe_boundary, get_stripe_boundary_info, the wiener/sgrproj stripes + highbd twins, the boundary-line savers, the per-plane stripe walk, corners_in_sb, the allocation pair) + the restoration_pick search drivers (rsc plumbing, sse_restoration_unit, try_restoration_unit_seg, the search_*_seg/finish family, restoration_seg_search, rest_finish_search); 1,331 nb; 15 commits.

- l11_resize - AN21 (2026-11-04): the resize 1D kernel family in
  src/l11_resize (namespace resize, scaffold 1e9ac65 pre-wired its
  CMake) - resize.c :147-:489 = 328 nb algorithm (judge re-measured) +
  the four interp tables :36-:137 (99) + the 1000-set from super_res.c
  :20-:47 (28, charged to A8); 21 TEST_CASEs, 15 nano-slices, 8
  mutations killed; one property-RED was a TEST BUG (the in_length==1
  break) corrected with M3 proving the correction's discrimination;
  parked named: highbd :489-:781, save_YUV :782-:791,
  pack/unpack_highbd :791-:881, the EbPictureBufferDesc resize_frame
  driver :881+. Host only.
- l12_convolve - CV1 (2026-11-04): the convolve.c kernel family in
  src/l12_convolve (namespace convolve) - 163 nb: the scalar products +
  filter offset/base, add_src horiz/vert hip, the wiener convolve
  add-src (the uint16 staging contract: temp stride 128, h+6 rows,
  sentinel row), convolve_horiz/vert + the convolve8 pair;
  ConvolveParams + get_conv_params_wiener + the sub_pel_filters_8
  table (128 entries, diff-verified); highbd :155-:253 parked. LR3
  depends on it (see l10). Host only.
- l13_palette - PAL1 (2026-11-04) the palette + k-means family in
  src/l13_palette (scaffold e128cbb): 389 nb of palette.c (+18 of
  pic_analysis_process.c charged to A11 - count_colors' body lives
  there), k_means_template.h bodies both dims (k 2..8 enumerated);
  BRIEF CORRECTIONS pinned: count_colors is DEFINED in
  pic_analysis_process.c:868-:909; dim-2 k-means has no portable-C
  caller (palette.c:526 is dim 1) - ported + tested anyway.
  SEG1 (2026-11-04) the struct-free segmentation surface in
  src/l13_palette/segmentation.{h,cpp}: 116 nb (get_variance_for_cu
  :23-:84, calculate_segmentation_data :260-:271, find_segment_qps
  :273-:326 + 3 nb of params tables); 165 parked (the roi_map/PCS
  walls); temporally_update_qps grep-verified DEAD (declared, defined
  nowhere); the QUIRKS preserved 1:1 and fixture-pinned: the ROUND
  identity (step_size can only ever be 1), the POW2 narrowing wraps,
  the descending bin-edge pairing, the transposed getVarianceForCu
  index pairings, log2f_safe = get_msb(x|1). Host only.
 A12P (2026-11-14): the palette.c remainder (countColorsHighbd, block dimensions, cache, palette_rd_y, search_palette_luma, color-map params/cost/tokenize) + the segmentation ROI-map surface; 549 nb; 19 TEST_CASEs.
- l14_utility - U1 (2026-11-04): the utility.c surface in
  src/l14_utility (scaffold 0f0cf7e, namespace l14_utility) - 347 nb of
  utility.c (the block geometry builder svt_aom_build_blk_geom
  :332-:413 = 82, the md-scan walk :227-:289, the coded-unit + mini-GOP
  stats arrays, the ns/d1-depth-offset tables, hvsizeToBsize) + 31 nb of
  common_utils.c dependencies (ssSizeLookup + getPlaneBlockSize) = 378
  nb to A13; the FULL builder enumeration over all 11 geoms + the
  GEOM_2 85-block cross-check against coded_unit_stats_array (two
  independent transcriptions agreeing through the algorithm); park
  named: the FIXED_POINT_ASSERT_TEST breakpoint (5 nb, dead under
  NDEBUG). Host only.
 A13U (2026-11-14): mathutils (linsolve/least-squares/multiply_mat), the definitions/utility scalar helpers, common_utils remnants, random.h LCG, the svt_psnr SSE core and the svt_time/svt_malloc surfaces; 312 nb; 64 TEST_CASEs.
 A13V (2026-11-14): the definitions.h/utility.h scalar and table helpers (svtCtzll, alignPowerOfTwo, addOffsetOrNull, the margin/sframe/blend/tx/rf constants, BlockList, getBlkGeomMds, MinigopIndex, MAX_CU_COUNT), av1_common.h SEGMENT_* geometry, object.h base-object helpers, svt_log predicates/level strings, kernel_dispatch table shapes/init/register, and encoder.h get_stats_buf_size; 190 nb.
- l15_rc - RC1 (2026-11-05, judge slice, scaffold 1909438): rc_tables.h
  in src/l15_rc - 18 qindex-mapping tables x 256, 278 nb, mechanically
  extracted, the runtime diff-verify test parses the reference file
  itself; the PAIRED-METRIC CAVEAT STATED (transcription, not
  algorithm - the AN14 OD_DIVU precedent). Host only.
  RC2 (2026-11-12) the rate-control arithmetic + driver families in
  src/l15_rc/rc_arith.{h,cpp} (namespace l15_rc, struct-free via the
  RcControl/RcConfig/PcsCarrier carriers + the grown FrameHdrCarrier /
  CrRefreshCarrier / MeStatCarrier / ResizePendingCarrier): 2,447 nb
  across the A-D waves, span-measured - the rc_vbr_cbr.c /
  rc_rtc_cbr.c / rc_crf_cqp.c / rc_aq.c / rc_process.c arithmetic
  (R1-R3 125: the active-quality + one-pass target/buffer helpers;
  A+B 1,076: the D-series qindex/qdelta arithmetic + the AQ series +
  the one-pass alloc/dyn-resize family, 85 nb parked at the TPL-lambda
  wall; C1 351: the RTC primitives; C2 279: the RTC-CBR driver family
  incl. the Kalman rcf state; D1 102: the recode helpers;
  D2 130: recode_loop_update_q; D3 288: the VBR updater + postencode
  pair + regulated pair; D4 96: the cyclic-refresh trio), the 8-bit
  dc/ac qlookup rows mechanically extracted into the registry (the
  10/12-bit rows are the CONFIG_ENABLE_HIGH_BIT_DEPTH=0 -1 branch,
  pinned); integer outputs exact, doubles at fabs 1e-9; the oracles
  parse the reference tables and are the authority (five hand-trace
  errors caught); parks named (the TPL-lambda wall, the mutex ops,
  SVT_DEBUG prints, the pick-q/rate-allocation shell); coverage-only,
  no conformance movement. A9R (2026-11-13): the remaining rate-control arithmetic lands in rc_arith.{h,cpp} - 470 nb: the rc_process.c rd-multiplier/lambda family, the initial_rc_process.c tpl-level pair + set_1pvbr_param, and the pass2_strategy.c two-pass stats/correction/GF arithmetic; 10 commits; the queue/PCS/SCS drivers and the TPL-lambda wall parked named.
 A9D (2026-11-14): the rc_process reset/update/init/superres/sb-qindex surface, the pass2 GF allocation/interval/lap/kf/postencode families and the initial_rc tpl-group/LAD surface; 1,691 nb; 34 TEST_CASEs.
 A9E (2026-11-14): the rate-control driver remainder in rc_arith - the pass2 tails, LAD queue, rc_process percentage trio, TPL r0-boost/pick-q tables, VBR correction, interval-param, CBR active-best, q pickers, CRF/CQP family, qindex driver and rate-allocation composition; 1,493 nb reported, 1,000 A9 + 72 A4 judge-charged (the rest re-measured over the A9 capacity).
- l16_rdo - the RE-series (A4 machinery, the golden-regeneration
  campaign's foundation; scaffold bef6904 links av1_transforms; all
  four slices CONFORMANCE-FREE - no emission change, no golden churn;
  the wiring rung opens next):
  RE1 (2b9ff79) the rate-estimation core of md_rate_estimation.c -
  485 nb judge-charged (the writer's 645 struck: the parked inter
  block 90 + the 69-nb struct carry per the AN17 precedent): the
  cdf->cost core, the estimate_syntax_rate INTRA surface :76-:269,
  the mv class + nmv cost tables, the coefficient-rate estimator
  :486-:607, the interintra-allowed helpers + the header tables
  (av1_prob_cost 8, ext-tx 26); the cfl sign-cost quirk verbatim
  (the oracle caught the first draft's sign_fac_bits on both planes);
  110,035 assertions, 10 mutations killed; M3's LESSON: an oracle
  that reads the same fixture as the port cannot see a substitution
  bug (the fixture was made divergent); parked named: update_stats
  (BlkStruct-walled), update_part_stats (pcs-walled), the inter
  block.
  RE2 (485f478 + the judge addendum 4f6e4d1) the optimize_b trellis
  of full_loop.c :613-:1236 (562 nb + verified carries = 1,222 nb
  charged across A1 +1,043 / A4 +33 / A5 +30 / A13 +116): the cost
  helpers, the three trellis updaters + update_skip +
  update_coeff_eob_fast, svt_fast_optimize_b, the driver with the
  pcs/ctx walls threaded as OptimizeBArgs; the GENERATED
  eb_av1_scan_orders (svt_aom_init_iscan coefficients.c:314-:374),
  the tx-size tables, get_eob_pos_token + get_txsize_entropy_ctx,
  cabac + rd_cost carries, and the court-ordered
  nz_map_ctx_offset.inc byte-copy (runtime twin-checked against BOTH
  the l7 copy and third_party coefficients.c); 17 TEST_CASEs /
  611,254 assertions incl. the RD-MONOTONICITY property over the full
  grid + the full test-side transcription oracle; 9 writer mutations
  + the judge's J3 survivor sharpened by the addendum (the fast
  path's zbin-trim had no boundary fixture - the flip band absCoeff
  in [29,56] at shift 0); BRIEF CORRECTIONS (measured): the span map
  drifted, "scan tables landed in l3" was WRONG (l3 has only the
  iscan formulas - the scan ORDERS are generated), the tx-helper
  family lives in l7 (unlinkable).
  RE3 (d11678a) the rd_cost.c symbol-cost surface - 576 nb
  judge-charged (the writer's 583 minus THREE merge-time
  double-counts: build_nmv = RE1's :437-:448, get_qc_dqc/
  get_coeff_dist = RE2's spans, the nz-map twin = the RE2 .inc
  re-listed): transform_type_rate_estimation :107-:153,
  update_eob_context :157-:195 (the cdf state-comparing grid),
  cost_skip_txb :213-:222, the one_eob + eob_loop + cost_coeffs_txb
  driver :224-:474, the uv fast rate + intra fast cost :476-:640 +
  the carries (mv trio 24 -> A4, av1_ext_tx_ind 8 + update_cdf 27 +
  get_unsigned_bits/write_uniform_cost 14 -> A5, ext-tx getters 32 ->
  A13, is_comp_ref_allowed 3 -> A3); 24 TEST_CASEs incl. the
  19-shape x 16-type tx-type grid; 8 writer mutations + THREE JUDGE
  PROBES all killed (the eobFlag cdf16 adaptation nsymbs corruption
  caught by BOTH the state assert and the memcmp grid; the CFL
  high-nibble corruption; the driver's not-skip base-cost swap);
  parked named: the inter surfaces (~1,074 nb) + the in-body palette
  tail.
  RE4 (b453a78 + the judge errata 9e999ef) ac_bias + the intra
  candidate-injection family - 462 nb judge-verified (117 + 201 + 14
  + 144; the InjectedCandidate carry uncharged per the AN17
  precedent): ac_bias.c 117 nb (the psy-distortion family; the
  brief's 'ac_bias tables' do not exist - corrected; the hbd twin
  parked) + the injectors 201 nb (the candidate-set CONSTRUCTION
  over the enumerated intra modes + the angle_delta counter walk -
  the search's definition) + is_valid_mv_diff 14 + the classified
  support carries 144; 39 TEST_CASEs (114 total, 644,596
  assertions); 9 mutations killed (M9 the psyFullDist llrint
  SURVIVED its first fixture - sharpened with a half-to-even
  discriminator, the RE2 J3 pattern); THE ERRATA (the writer's
  finding, judge-adjudicated): FILTER_INTRA_MODES was 7 in the
  landed RE1 surface with a MIS-CITATION to definitions.h:1361 (the
  frame-type enum) - the reference's count is 5
  (definitions.h:1295-:1302); AND fimodeToIntradir's 5th entry was
  DC_PRED where the reference's fimode_to_intramode
  (definitions.h:1304) has PAETH_PRED (=12) - a latent semantic bug
  (an FI PAETH candidate folded to DC); the test oracle mirrored
  both errors; fixed: the constant, the array content, the oracle,
  the sentinel pins; latent-safe (the FI costs are not wired);
  parked named: the palette injection :3404-:3476 (68), the
  sframe/me candidates :3478-:3560 (79, inter), the psy hbd twin
  (33), the decision loops (the wiring rung).
  RE5 (8aa7cd3) the RD-lite D2 wiring rung - the FIRST gated golden
  event: rdliteLambda (the policy lambda q == 0 ? 0 : q),
  initRdliteFrameCtx (the l7 EcFrameContext -> l16
  MdRateEstimationContext bridge), the kf-y ctx bridge and rdliteDecide
  (variance<<4 distortion + the landed intraFastCost + the RDCOST
  macro, strict < tie-break) wired into decideBlockMode4x4..64x64 + the
  generator's svtd_rdlite_decide twin; chroma UV stays SAD-only. The
  new mode map EXPOSED two latent FI emission bugs the SAD policy
  masked (d4's FI symbol through a per-site local cdf re-initialized
  from default while the decoder reads the ADAPTING
  frame_context->filter_intra_cdfs[bsize] - all six l6 sites + the
  fs5g32/fs5g4 drives now write through the adapting cdf; d32's
  svtd_bsf3_tile_data_v2 had NO FI write at all - the mirror now writes
  FI for DC_PRED blocks); all nine artifacts + the gate regenerated IN
  THE SLICE, re-verified content-1:1.
  RE6 (050e8da) the angle-delta wiring rung - the second gated golden
  event: the emission's delta=0 park (pipeline.h:156) RESOLVES -
  rdliteDecide enumerates angleDelta over {-3..+3} for directional
  candidates (bsize >= 8X8; at 4x4 no variants), the
  angular-pred-level policy = 1 (ours, named), ModeDecision gains the
  angleDelta field; 11 predictor sites predict at the CHOSEN delta and
  7 writeKfLumaMode sites emit it; UV delta stays 0; the mirror gains
  the same enumeration (17 call sites); new gate fixtures bsf1q_* +
  bsf3v2_deltas; 6 mutations (4 killed + M3/M5 SURVIVED their first
  forms and were SHARPENED).
  RE7 (167ca35) the tx-type rung - the third gated golden event: the
  derived-type emission (intraUvTxType's l3 Twin, transform.h:97) lands;
  artifacts regenerate (d4 33 / d8 30 / d16 43 / d32 66 / d64 440 /
  color4 214 / color8 161 / color16 136 / color32 165 B, all content-
  1:1) and the GATE moves to 885,347 B / 427 lines (+450 from RE6's
  884,897 - the token/tx-type symbols).
  EMC1 (2026-11-12) the mode-config conveyor in src/l16_rdo/
  mode_config.{h,cpp} - 4,050 nb of enc_mode_config.c ported
  struct-free via mirror carriers (the RE8A DeblockContext pattern):
  slice 1 + batch A (the qp-th scaling, pf/angular, the wn/sg/dlf
  level families, gm correspondence + set_gm_controls, set_hme/
  me_search_params, the five prune ctrl setters, tf_set_me_hme_params_
  oq, sig_deriv_me/_tf), batch B (the cdef search/recon setters, the
  dlf/intrabc/palette setters, sig_deriv_multi_processes, the
  inter-comp ctrls, the level getters + enable wrappers, set_obmc_
  controls + dimensions_require_8x8) and batch C (the MD search,
  subpel/rdoq/shaving, txt/interpolation-search and
  set_cand_reduction_ctrls setters); the CONFIG_ENABLE_GLOBAL_MOTION /
  _LOSSLESS / _INTER_INTRA forks threaded as runtime parameters (the
  pinned build is neither RTC_BUILD nor MINIMAL_BUILD); the
  poison-and-oracle whole-struct discipline throughout; the l16 test
  target closes at 185 cases / 4,707,133 assertions; coverage-only.
  MD1 (9002c95) the mode-decision pure-arithmetic surface in
  src/l16_rdo/md_slices.{h,cpp} - 572 nb: the similarity + cc1/cc2
  family (enc_dec_process.c:638-671), the SSIM family (mode_decision.c
  :4238-4490 incl. the hbd twins and the block walkers/dispatch), the
  hbd hadamard trio (picture_operators_c.c:176-262), the hbd psy
  (ac_bias.c:103-144, the RE4 hbd park resolves but stays unwired) and
  the MV/ME helpers (is_lossless_segment, check_mv_validity, the
  me-block-offset tables, have_newmv_in_inter_mode, get_max_drl_index,
  mv_is_already_injected, the uni/bipred validity pairs); 23
  TEST_CASEs; three RED rounds incl. the LNK2019 x29 full-API link;
  coverage-only, no emission change. EMC2 (2026-11-13): the remaining enc_mode_config.c setter/driver conveyor lands in mode_config.{h,cpp} - 4,174 nb from :4396 to the file end: the NIC/NSQ/intra/pd0/pd1/tx/cfl/rate-est/mds0/depth-refinement setters, the max-block-size and enc-dec derivation families, the disallow/nsq-geom getters and the light-pd1/default/rtc/allintra drivers; 48 TEST_CASEs; the pic-level config coordinators parked named.
 A4M (2026-11-14): md_slices2 - the mode_decision.c remainder (inter-intra/FI gates, wedge pick, compound/MVP choice, bipred/DC gates, wm refinement, pred-block setup, ME luts, palette/ref-type gates, tuned lambda); 1,087 nb. A4C (2026-11-14): md_core - the product_coding_loop.c fast-loop/stage/search/recon-chain remainder + the md_process.c tail; 2,125 nb (judge re-measured from the cited spans).
 A4D (2026-11-14): the product_coding_loop.c stage/pruning/move/recon remainder + rd_cost partition cost (1,423 nb A4 + 37 A3). A4E (2026-11-14): the candidate-injection family + md_config derivations (1,450 nb A4 + 74 A3). A4F (2026-11-14): the full_loop.c remainder (765 nb; the pass2 remainder was reverted to A9E to avoid a double-count).
- l17_inter - MC1 (2026-11-12, writer + judge): the inter-prediction
  surface in src/l17_inter/inter_prediction.{h,cpp} (namespace
  l17_inter; the 18th ctest target), 524 nb ported in two slices -
  slice 1 (T1a/T1b/T2, 168 nb: pack_block, div_mult,
  is_masked_compound_type, the diffwtd mask family + the highbd build,
  the fixed-point scale-factor family + setup_scale_factors_for_frame,
  has_scale/revert_scale_extra_bits, get_relative_dist_enc + the
  dist-wtd weight assign) and slice 2 (T3, 240 nb: convolve_2d_sr /
  _y_sr / _x_sr / _2d_copy_sr / _2d_scale / _2d_for_intrabc +
  svt_inter_predictor; T4, 116 nb: the wedge delta-square/sign pair,
  sse/highbd_sse, model_rd_norm/from_var_lapndz/from_sse + the
  mechanically extracted rate/dist/xsq_iq tables via the committed
  gen_t4.ps1). 36 TEST_CASEs / 747 assertions; parks named: the jnt
  compound convolve family and the highbd convolve family, pack2d_src
  (the PO1-parked dispatch), the subtract pair (l6 picops carry), the
  sub-pel filter tables (l12 CV1 carry), the wedge mask synthesis +
  get_contiguous_soft_mask, the asm setter block; deviations named
  (the convolve fn-table dispatches as direct calls, sseHighbd aliases
  the uint16 planes through the uint8 params, SQR keeps the int32
  product widened at the int64 accumulator); coverage-only, no
  emission change. A3W (2026-11-13): the warped-motion + RANSAC surface lands in warped_motion.{h,cpp} + ransac.{h,cpp} - 1,019 nb of warped_motion.c (div lut, projection/affine/shear, warp, shear params, select_samples) and ransac.c (scoring/fitting/ransac_internal); 48 TEST_CASEs; the hbd warp twins and the dead limited-precision branch parked named.
 A3E (2026-11-14): the inter_prediction.c highbd/jnt convolve families + intrabc, the pd0/light-pd1/highbd inter predictors, the wedge mask/soft mask, scale_chroma_bsize, clamp_mv_to_umv_border_sb, the curvfit RD model, the pick_wedge family and the OBMC walkers; 1,380 nb.
 A3G (2026-11-14): the enc_inter_prediction.c masked-compound/OBMC/pd0/light-pd1/inter-intra/dispatcher drivers + the global-motion cost/warp helpers (2,790 nb A3) and blend_a64_mask.c (314 nb A12); 7 commits.

- l18_picmgmt - A10P (2026-11-14): the first picture-management slice, in src/l18_picmgmt (namespace l18_picmgmt, ctest target l18_picmgmt): pic_buffer_desc layout calc/assign + ctor/update, reference_object ring/param updates, sequence_control_set resolution/copy, svt_threads synchronization primitives and the pcs.c geometry/alloc-size helpers; 913 nb, 37 TEST_CASEs. The allocation/ctor/dctor walls are parked named. Host only.
 A10Q (2026-11-14): encdec.{h,cpp} + cdfavg.{h,cpp} - the enc_dec_process/segments/tasks/results surface, the MD-scan family, the PD0/light-PD1 detectors, the SSIM/SSE quality arithmetic and the avg_cdf_symbol family; 1,504 nb A10 + 15 A3 + 82 A4 + 6 A13. A10R (2026-11-14): resource coordination/sys resource/pic manager (1,397 nb). A10S (2026-11-14): pcs/SCS/encode-context updates (251 A10 + 32 A4 + 7 A11 + 4 A13).

## Completion metric (the portable-C coverage number)

Noth star #1 above is "bit-exact 1:1 with the pinned reference". That is a
QUALITY bar, not a PROGRESS bar - it says whether what we ported is correct,
and says nothing about how much is ported. This section defines the
portable-C reference-line coverage metric.

**With the 2026-12-17 direction this is NOT the encoder progress bar.** It
measures ported reference lines, not working functionality: the port is at
74.4% reference-line coverage and still has no end-to-end encode path. Do not
quote it as completion. The program progress bar is the phase/slice gates in
`docs/production_program_2026-12-17.md` plus the decoder-verified conformance
matrix.

**THE NUMBER, as measured 2026-12-17 (after the A2 pass-3 reset AND the
A5/A7 pass-4 reset): 74.4% = 111,418 / 149,812** non-blank reference lines
(pre-ruler equivalent 111,418 / 157,718 = 70.6%). WIRED SHARE 44.2%
(49,240 / 111,418); INDEPENDENCE 19 of 114. The A2 pass-3 reset changed A2
0.9195 -> 0.80017 (3,198 -> 2,783 covered; TOTAL 113,328 -> 112,913, -415);
the pass-4 reset removed A5/A7 over-credit the live tree does not support
(A5 0.9239 -> 0.77411, 7,816 -> 6,549; A7 0.6929 -> 0.53412, 995 -> 767;
TOTAL 112,913 -> 111,418, -1,495); see `docs/coverage_rebaseline_2026-12-17.md`
and `docs/coverage_reset2_2026-12-17.md`. **This is WALL-INCLUSIVE
reference-line coverage, NOT a completion measure.** The gap is 38,394
uncovered lines = 14,399 identified unported (2,164 non-portable wall +
**12,235 portable, parity-required**: A4 full-RD 8,595, A3 searched-ME/inter/GM
2,003, A5 emission drivers/multi-frame/level 1,637) + 5,337 header/non-body
accounting residual + 18,658 other itemized wall/park story (A1, A2, A6, A8,
A9, A10, A11, A13); see `docs/gap_itemization_2026-12-17.md`. `coverage.ps1`
has no wall-excluded denominator or walls field, so "all portable C ported
1:1 / parity achieved" is not independently reproducible. Do not report the
percentage without WIRED SHARE, INDEPENDENCE, and this caveat.

**History: the 2026-11-14 campaign close measured 60.1%**
(94,730 of 157,718 non-blank lines - the covered count moved +5,300 from
89,430 at the 2026-11-14 56.7% close. The campaign: A3F +1,425 in A3
(the motion_estimation.c open-loop/HME/prehme/integer-search drivers),
A6R +1,064 in A6 (the coding_loop.c drivers + block_structures; the
pred_structure/move_blk_data duplicates are not charged), A8E +1,331 in
A8 (the restoration stripe machinery + the restoration_pick search
drivers), A11F +1,290 in A11 (the noise_model grain surface, the resize
superres decision and the firstpass stats; 664 nb of the noise_model
span is the half-cos window TABLE, labeled per the q_matrices rule) and
A13V +190 in A13 (definitions/utility/av1_common/object/svt_log/
kernel_dispatch helpers). All coverage-only: no conformance movement,
the nine artifacts untouched.
Before the campaign
the count moved +11,578 from
47,719 at the 2026-11-12 30.3% close: TXH1 +482 in A1, A3W +1,019 and
A3M +1,361 in A3, EMC2 +4,174 in A4, A5E +818 in A5, A6C +2,420 in A6,
A8R +831 in A8 and A9R +470 in A9. The wave-13 movement was +476 from
36,004 at the wave-12 close: RE4 +476 in A4 (the ac_bias psy-distortion
family 117 nb - the brief's 'ac_bias tables' do not exist, the file is
the psy family - + the intra candidate-injection family 201 nb (the
candidate-set CONSTRUCTION, the search's definition) + is_valid_mv_diff
14 + the classified support carries 144; 39 TEST_CASEs, 9 mutations
killed incl. one survive-then-sharpen; THE FI ERRATA adjudicated:
FILTER_INTRA_MODES 7 -> 5 with the definitions.h:1361 mis-citation
fixed and the fimodeToIntradir 5th entry DC_PRED -> PAETH_PRED(12)),
so A4 prints 2,419 of 31,088 (8%). The wave-12 movement
was +1,221 from 34,207 at the wave-10 close: RE2 +1,222 in A1+A4+A5+A13
(the optimize_b trellis of full_loop.c :613-:1236 in src/l16_rdo + the
scan/tx carries + the court-ordered nz-map LUT carry; 611,254
assertions; the JUDGE'S J3 SURVIVOR sharpened by the addendum 4f6e4d1 -
the fast-path zbin-trim had no boundary fixture, the flip band
absCoeff in [29,56] at shift 0 was unreachable for the writer's >=137
jumps), so A1 prints 11,087 of 27,008 (41%). The wave-10 movement
was +485 from
33,722 at the wave-9 close: RE1 +485 in A4 (the rate-estimation core of
md_rate_estimation.c in src/l16_rdo - the cdf->cost core, the syntax
INTRA surface, the nmv/token cost tables, the interintra helpers, the
ext-tx/geometry tables; 110,035 assertions, 10 mutations killed; the
judge struck the writer's 645 - the parked inter block 90 was inside
the quoted span and the struct carry 69 is not counted per the AN17
precedent), so A4 prints 1,418 of 31,088 (5%). The wave-9 movement
was +660 from 33,062 at the wave-8 close: RS2 +273 in A11 (the hbd resize 1D family -
the AN21 8-bit-discipline park resolves; BRIEF CORRECTION: the hbd path
does NOT scale filter coefficients by bd, the only bd dependence is
clip_pixel_highbd) and AM1+AN20 +386 in A11 (the vmaf activity-masking
family + the preprocessing statistics + the firstpass pure accumulation
pair - the A4 RDO INPUT side; 25 new TEST_CASEs, 11 mutations killed,
one UNOBSERVABLE finding recorded), so A11 prints 4,812 of 12,028
(40%). The wave-8 movement
was +331 from 32,731 at the wave-7 close: SW1 +119 in A14 (the SAD
wrapper instances - the nxmSadKernelHelper generic + the
sadMxN/sadMxNx4D/OBMCSADMxN macro
families + all 66 instances, compute_sad_c.c and sad_av1.c land 100% of
their portable surface, the paired-metric caveat STATED: instances are
transcription of the reference's own dispatch surface) and HB1 +168 in
A14 (the hbd twins: varianceHighbd + highbdMse16x16, cflPredictHbd,
upsampleIntraEdgeHigh + hbdDrZ3 with the complete 54-config dy-surface
enumeration, and the hbd hadamard family - the 8-bit-discipline parks
RESOLVE for A14's completion, derivation-relationship fixtures
throughout, 7 mutations killed), so A14 prints 1,466 of 1,466
(100% - the first area to reach COMPLETE). The wave-7 movement
was +352 from
32,379 at the wave-6 close: IP1 +203 (the interp filter-params machinery +
upsampled_pred in src/l12_convolve: A3 +105 the five filter tables +
params/getters, A13 +34 the enums/struct, A14 +64 av1_get_filter +
upsampled_pred - the BRIEF MISPLACED upsampled_pred in
inter_prediction.c, grep 0 hits, it lives in C_DEFAULT/variance.c
:71-:137) and SUB1 +149 in A14
(the subpel variance family in src/l9_analysis/subpel: the bilinear
2-tap pair + table, the SUBPIX_VAR macro + 22 instances, the obmc core
+ OBMC pairs 22/22/22; the brief's four errors all corrected by
measurement - the table is [8][2] row 0 {128, 0}, rounding (sum+64)>>7,
counts 22/22/22, offsets 0..7), so A14 prints 1,135 of 1,466 (77%), A3
1,006 of 17,738 (6%), A13 889 of 5,357 (17%). The wave-6 movement
was +686 from 31,693 at the 20% line: TX2 +205 in A1 (0.3643 -> 0.3719; the slice's
span count is 204 nb - the full 16-TxType surface: flips + identity,
l3_transforms) and SYM1 +436 in A5 + +45 in A12 (the palette +
segmentation symbol surface, SVT-side 634 nb of which 481
new-to-the-port; the +45 is tokenizeColorMap palette.c:781-828, charged
to palette.c's own area), so A1 prints 10,044 of 27,008 (37%), A5
5,089 of 8,460 (60%) and A12 550 of 1,612 (34%). The wave-5 movement
was +750 from 30,943 at the wave-4 close: HM1 +473 in A3 (the motion-hash + global
motion surface in src/l5_motion: crc32c, the hash-table machinery, the
block-hash generation and walk, and the GM param surface incl.
refine_integerized_param; 21 TEST_CASEs, M1-M5 killed) and RC1 +278 in
A9 (rc_tables.h's 18 qindex-mapping tables, mechanically extracted,
runtime diff-verified - the transcription caveat STATED, the AN14
OD_DIVU precedent), so A3 prints 901 covered of 17,738 (5%) and A9 278
of 5,951 (5%). All of it is COVERAGE-ONLY: it
moves NO conformance count
- see the paired-metric caveat. Earlier
history of the same
metric: the DF2 run measured 22,840 = +95 from 22,745 (the 14-tap family,
23+35+4+30+3); the DF1 run measured 22,745 = +215 from 22,530 (the 8-bit
deblocking kernel family: the mask/flat/hev gates, filter4/6/8, the lpf
4/6/8 entry points, updateSharpness + the scc helper); the AN12 run
measured 22,530 = +704 from 21,826 (the AN12 FFT port,
+704 in A11 (the fft_common.h GEN_FFT_2..GEN_FFT_32 macro bodies :113-414,
298 non-blank, and the GEN_IFFT_2..GEN_IFFT_32 macro bodies :416-823,
406 non-blank; the 10 fft.c entry-point instantiation lines are NOT
counted - our analysis:: names have no instantiation shell); the
printed percentage MOVED at AN12: 22,530/157,718 = 14.2841% crosses
the 14.25 rounding boundary, so AN12 prints 14.3% where AN10/AN11 printed
13.8%; the AN12 percentage did NOT move again at DF1's +215: 22,745/157,718
= 14.4204% stays below the 14.45 boundary; DF2's +95 moved it:
22,840/157,718 = 14.4807% crosses the 14.45 boundary, so DF2 prints 14.5%;
CDEF1's +367 moved it again: 23,207/157,718 = 14.7168% crosses the 14.65
boundary, so CDEF1 prints 14.7%);
the AN11 run measured 21,826 = +48 from 21,778 (the AN11 HME
downsampling driver port); the AN10 run measured 21,778 = +378 from 21,400: the AN10
pad-family port, +142 in A6 (the pic_operators.c pad spans) and +236
in A11 (the pic_analysis_process.c pad spans); the AN9 run measured
21,400/157,718 = 13.5685%; the AN8 run
measured 21,347 = +429 from 20,918: the AN8
screen-content port, +406 in A11 (pic_analysis_process.c :911-1429, the
nine detector/helper spans) and +23 in A14 (variance.c :141-158 +
:183-190, the variance_c + VAR macro);
the AN7 run measured 20,918 = +115 from 20,803: the AN7 b64Variance port
(:318-442); the AN6 run measured 20,803 = +29 from 20,774: the AN6 downsample2d port
(:134-164); the AN5 run measured 20,774 = +115 from 20,659: the AN1
mean8x8 port, the AN2 meanSquare8x8 port, +18 each, the AN3 sub-mean
pair, +36, the AN4 intermVarFour8x8 port, +25, and the AN5
calculateHistogram port, +18, all
in pic_analysis_process.c (:170-188, :194-214, :220-240, :242-261,
:263-284, :286-313); the printed percentage MOVED at AN12: 22,530/157,718 =
14.2841% crosses the 14.25 rounding boundary, so N1 prints 14.3% where
AN10/AN11 printed 13.8%; the printed percentage did NOT move at AN11:
21,826/157,718 = 13.8386% stays below the 13.85 boundary, so N1 prints
13.8% again where AN10 printed 13.8%; the printed percentage MOVED at
AN10: 21,778/157,718 = 13.8082% crosses the 13.75 rounding boundary the
AN9 13.5685% sat below, so N1 prints 13.8% where AN9 printed 13.6%; the
printed percentage MOVED at AN9: 21,400/157,718 = 13.5685% crosses the
13.55 rounding boundary the AN8 13.5349% sat below, so N1 prints 13.6%
where AN8 printed 13.5%; the earlier
move: AN8 crossed the 13.45 boundary that AN7's 13.2629% sat below, and
AN4 crossed the 13.15 boundary that AN1-AN3's 13.1443% sat
below). Regenerate with `powershell -File tools\coverage.ps1`; never quote a
hand-typed percentage, for the same reason a hand-typed line count is not
allowed.

**Denominator: the pinned reference's portable C algorithm surface only** -
`third_party/SVT-AV1/Source/Lib/Codec` (239 files) + `.../C_DEFAULT` (15
files) = 254 files, 157,718 non-blank lines. Deliberately EXCLUDED:

- all 11 `ASM_*` directories (217,092 non-blank lines of x86/ARM SIMD). Our
  CUDA kernels are the analog of those, not a separate algorithm, so counting
  them would measure SVT's optimisation work rather than our coverage. This is
  the single biggest judgement in the metric and it is the reason the number
  is 13% rather than 6%.
- `Source/Lib/Globals`, `Source/API`, `Source/App` - the library shell, the
  public API and the CLI; none is a 1:1 algorithm target.
- the four `*_rtcd.*` files inside Codec (7,906 lines of generated
  function-pointer dispatch tables plus inline intrinsic stubs - dispatch
  glue, not portable algorithm).
- `third_party/` in its entirety.

**Denominator ruler (updated 2026-12-17; history kept):** the
2026-11-12 audit noted that the four rtcd files remained in the 157,718
denominator at 0 covered points (the 60.1% era). The Phase-2 ruler
(`9127cbf`, 2026-12-09) changed the tool's denominator to 149,812 by
excluding the four rtcd files (7,906 nb); the printed percentage is
covered/149,812 and the pre-ruler equivalent is covered/157,718. ALWAYS
  report both: 74.4% post-ruler and 70.6% pre-ruler at this entry. +1.0 point
= 1,498 post-ruler reference lines (1,577 pre-ruler).

**Metric: NON-BLANK lines.** `Measure-Object -Line` and
`[IO.File]::ReadAllLines | Where Trim` both report non-blank; the trap is that
`Get-Content | Measure-Object -Line` LOOKS like it counts physical lines and
does not. Verified on the pinned tree: `entropy_coding.c` is 4,898 non-blank
vs 5,551 physical (653 blank). Both sides of the ratio are measured the same
way, so the percentage is sound - but an absolute line count quoted without
naming its metric is not.

**The per-area judgement lives in `tools/coverage_areas.txt`, not in the
script.** `tools/coverage.ps1` MEASURES (line counts, recomputed from the
reference every run); the file JUDGES (what fraction of each area is ported),
with a one-line rationale per row that is the audit surface. A fraction with no
reason is not reviewable. The file lists explicit paths per area, so a file
claimed by two areas is reported as a classification bug and a reference file
claimed by none is reported as UNASSIGNED - counted in the denominator, so a
newly added reference file lowers the percentage loudly rather than silently.

Measured 2026-12-17 (post-A2 pass-3 reset AND post-A5/A7 pass-4 reset; areas
file 102,553 B sha256 1AAE9CAFC551A5C9; copy from coverage.ps1 stdout, never
hand-sum):

| id | area | files | non-blank | cov% | covered | gap |
|---|---|---|---|---|---|---|
| A1 | Transform/TX | 9 | 27,008 | 96% | 25,823 | 1,185 |
| A2 | Intra prediction | 4 | 3,478 | 80% | 2,783 | 695 |
| A3 | Inter prediction + motion estimation | 44 | 17,738 | 69% | 12,223 | 5,515 |
| A4 | Mode decision + RDO + pc_tree | 18 | 31,088 | 63% | 19,646 | 11,442 |
| A5 | Entropy coding (CABAC/OD) | 11 | 8,460 | 77% | 6,549 | 1,911 |
| A6 | Coding loop + PCS + block structures | 22 | 13,928 | 54% | 7,466 | 6,462 |
| A7 | Bitstream + OBU + headers | 5 | 1,436 | 53% | 767 | 669 |
| A8 | Post-filters (deblock/CDEF/restoration/grain) | 27 | 10,600 | 89% | 9,385 | 1,215 |
| A9 | Rate control | 17 | 5,951 | 100% | 5,942 | 9 |
| A10 | Picture management + threading | 30 | 9,662 | 42% | 4,065 | 5,597 |
| A11 | Content analysis + temporal filtering | 16 | 12,028 | 79% | 9,504 | 2,524 |
| A12 | Palette + segmentation + misc | 8 | 1,612 | 88% | 1,413 | 199 |
| A13 | Utility + platform + core headers | 24 | 5,357 | 82% | 4,386 | 971 |
| A14 | C_DEFAULT portable reference kernels | 15 | 1,466 | 100% | 1,466 | 0 |
| - | excluded: `*_rtcd.*` dispatch | 4 | 7,906 | - | 0 | - |
| | **TOTAL** | **254** | **149,812** | | **111,418** | **38,394** |

Notes on the printed rows: A9 prints 100% at 5,942/5,951 (99.849%, gap 9);
A14 is genuinely 1,466/1,466; the other cov% values are the tool's printed
rounding. The gap column is measured (lines - round(lines*fraction)); it is
shown so the wall-inclusive ceiling is legible. Gap classification
(2026-12-17, after the gap itemization + pass-4 reset): 14,399 identified
unported (2,164 wall + 12,235 portable parity-required: A3 2,003, A4 8,595,
A5 1,637) + 5,337 header/non-body residual (A3 3,067, A4 2,071, A12 199) +
18,658 other itemized wall/park (A1, A2, A6, A8, A9, A10, A11, A13) = 38,394.
See `docs/coverage_reset2_2026-12-17.md` and `docs/gap_itemization_2026-12-17.md`.

**+1.0 point = 1,498 non-blank reference lines** (post-ruler; 1,577
pre-ruler). So coverage movement is legible arithmetically - but it is not
the encoder progress bar.

**THE NUMBER IS THREE NUMBERS, and the second and third are not optional.**
A bare LOC percentage can be moved by transcribing a data table and cannot be
moved by fixing an algorithm. The most extreme case is in this very tree:
SVT's `q_matrices.h` is 13,424 lines of pure quant-matrix data in one file,
and transcribing it would add 8.5 points while the encoder's behaviour is
unchanged, because it sits dormant behind `using_qmatrix = 0`. (It is also
poor value per line - our `.inc` files pack at 8.87 numbers/line against the
reference's 15.97, so it costs roughly 2,835 of our lines per point, versus
about 1,580 for algorithm code.) Therefore, alongside the percentage, report:

1. the **decoder-gated conformance count**: committed artifacts x decoders
   verified content-1:1, per `docs/decode_conformance.md`;
2. the **WIRED SHARE**: the share of covered lines in areas wired into the
   emission (`coverage.ps1` prints it; the `WIRED` field in
   `coverage_areas.txt` is the judgement);
3. the **INDEPENDENCE** count: test files with a golden/committed oracle,
   from `tools/test_map.txt` (`tools/independence.ps1` prints it).

**A slice counts as progress only if it moves the conformance count or is
explicitly labeled coverage-only.** The 2026-11-15 external review
(`docs/external_review_2026-11-15.md`) found that the 23.7% -> 60.1% campaign
was coverage-only and largely self-checked; the remediation
(`docs/remediation_2026-11-15.md`) added independent compiled-SVT goldens for
the RC and rate-estimation surfaces and a mutation audit, and the reporting
rule above is now mandatory. The measured state at the remediation close:
60.1% coverage, 37.0% wired share, 19 of 114 test files independent, 114 of
114 mutation-audited, 52.5% estimated line-share independence. Do not quote the coverage number without the other
two.

**Coverage is not quality, and it is not completion.** The table is a
reference-line ledger, not a working-encoder measure; the coverage
campaign's "goal achieved under interpretation (a)" (2026-12-10) is
withdrawn as a completion claim by the 2026-12-17 direction. A high fraction
is not a claim that the area is wired, bit-exact, or exercised by the
emission; the decoder-verified conformance matrix and the phase/slice gates
in `docs/production_program_2026-12-17.md` are the progress measures.

**CITATION RULE EXTENSION.** The fractions above are judgement and must be
grep-verified against the tree before being quoted, exactly as existence and
negative-existence claims already are. Re-run `tools/coverage.ps1` after any
edit to `tools/coverage_areas.txt`; the table above and the number in this
paragraph must agree with that run or this section is stale.


## Persistent memory checkpoints (external memory CLI)

The active context window is finite and compaction summaries lose precision.
A persistent memory database lives outside the harness at
`D:\qwen4\memory` and is used through the shell tool. dsh's own compaction
stays the in-session safety net; this store is for what must survive
sessions, compactions and restarts. Invoke it as:

```
D:\qwen4\memory\memory.cmd <command> [args]
```

**RECALL at session start.** In a new session, or immediately after a
compaction notice, run
`D:\qwen4\memory\memory.cmd recall --project av1-cuda --budget 8000`
before planning. Pinned memories and the latest checkpoint come first. Do
not re-derive facts the store already holds; `search "<keywords>"
--project av1-cuda` retrieves them on demand.

**SAVE at every gate close, not per message.** When a slice goes GREEN and
is committed, when the goal state changes, when an experiment FAILS, or
when a bug and its fix are understood, record one distilled memory:

```
D:\qwen4\memory\memory.cmd save --category project --project av1-cuda --title "<stable title>" --body "<facts>" --source "<commit hash | test name | file:line | session id>" --tags <tags> --importance <1-5>
```

- Re-saving an updated title replaces the old version (the old row is kept
  for provenance and hidden from search; `get` reports the chain). Do not
  re-save an unchanged fact.
- Record failures with the same discipline as successes: what was tried,
  what broke, what ruled it out. A failed approach that is not recorded
  will be retried.
- **Provenance is mandatory.** `--source` must point at something
  checkable. A hypothesis, estimate or unverified reading gets
  `--confidence 0.5`; never silently promote it to an established fact.
- Save distilled knowledge, not transcripts. Numbers, decisions, file/symbol
  relationships, gotchas. The session log keeps the raw history.

**BACKUP after imports or large saves:**
`D:\qwen4\memory\memory.cmd backup` (keeps the 20 most recent snapshots).

Token budgets in `search`/`recall` are enforced with the real served-model
tokenizer (calibrated; `count --stdin` is exact). A `~` before a token count
means tokenizer-calibrated estimate, not a measured request size.
