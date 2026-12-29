# AGENTS.md

Working agreement for CuSV1. Read this before any work.

**Rules vs records.** The rules below are binding. The dated numbers below them
are point-in-time measurements, not permanent facts: re-measure before quoting,
and treat the record docs as authoritative for history and detail. This file was
condensed on 2026-12-22 from 269,091 B / 3,394 lines so that it fits the
harness's 64 KiB workspace-instruction budget and is read whole instead of
truncated. The per-slice ledger and campaign history it used to carry remain in
`docs/todo.md`, `docs/project_status.md`,
`docs/production_program_2026-12-17.md`, `docs/layers.md`,
`docs/provenance.md`, the dated design/close records, and git history. Nothing
was removed without a surviving record.

## 1. Project identity and strategy - READ THIS BEFORE ANY WORK

CuSV1 is a bit-exact, 1:1 software port of the pinned vendored SVT-AV1 reference
(`third_party/SVT-AV1`, commit `fd116158`), accelerated over CUDA. Its purpose
is to be a real SOFTWARE AV1 encoder that runs on CUDA - including older GPUs
the codec vendors never gave software AV1-encode support. The owner built this
because software encode support for these codecs over CUDA was withheld from
older hardware. The encoder itself is the point; any particular use for it
(live streaming or otherwise) is secondary.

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

## 2. Prime directive: incremental TDD only (the Three Laws)

You do not write a feature, function, or file in one pass. Follow Robert C.
Martin's Three Laws of TDD as a **nano-cycle** - run on almost a second-by-second
basis, not test-file-by-test-file:

1. You may not write production code until you have written a failing test.
2. You may not write more of a test than is sufficient to fail - and a
   compilation or syntax error counts as a failure.
3. You may not write more production code than is sufficient to pass the one
   currently failing test.

These are training wheels, not superstition - the point is staying in small,
always-verified steps instead of writing a pile of code and hoping it is right.
Treat "one behavior" as far smaller than a feature: often one assertion,
sometimes just enough to fail to compile. If a step can be split into two
smaller ones, split it.

**Never write implementation code before there is a failing test that requires
it.** **Never write more test than is needed to fail (including "fails to
compile").** **Never write more implementation than the minimum needed to pass
the current test.**

### The loop (repeat constantly - a nano-cycle, not a per-feature cycle)

1. **Pick the smallest next slice.** Smaller than you think. One assertion, or
   one line that will not even compile yet. Not "handle the whole function" -
   just the next tiny fact about its behavior.
2. **RED - write just enough test to fail.**
   - Write only the test. Do not touch implementation files in this step.
   - Stop as soon as it fails or fails to compile - do not pre-write further
     assertions "while you are in there."
3. **Run the test suite and confirm it fails.**
   - Actually run it. Do not assume it fails - show the failure or compiler
     output.
   - A compile error is a valid, expected RED state - treat it as step 2's
     natural first failure, then move to step 4 to make it compile and fail
     correctly, or pass, whichever comes first.
   - If it passes immediately with zero new code, the test is wrong or
     redundant - fix the test, do not touch implementation.
4. **GREEN - write the minimum code to pass.**
   - Minimum literally means minimum: hardcode a return value if that is all
     the current test demands. Generalization comes later, driven by a test
     that forces it - not written speculatively now.
   - No extra abstraction, no handling of cases you have not written a test
     for yet.
5. **Run the full test suite and confirm everything passes.**
   - Not just the new test - the whole suite. Regressions count as failure.
   - Do not stack new increments on top of a red suite.
6. **REFACTOR (only on green, and only here do you step back from the Three
   Laws).**
   - Clean up naming, remove duplication, generalize hardcoded values into
     real logic if the accumulated tests now justify it - behavior must not
     change.
   - Rerun the full suite after refactoring. Must stay green before continuing.
7. **Report status, then go back to step 1.**
   - One line: what tiny slice was added, test name, pass/fail state.
   - Do not batch multiple loop iterations into a single summary - report each
     one.

### Slice discipline

- If a task looks big, decompose it into an ordered list of small slices before
  writing any test. Show that list before starting the loop.
- Do not write a test you already know will pass. If it passes on the first run
  without new code, you skipped ahead or the test is too weak.
- Do not write more than one new assertion at a time. Two things to test means
  two trips through the loop.
- Do not generalize ahead of the tests. Hardcoded/special-cased GREEN code is
  correct and expected early on - let a future failing test force the
  generalization; do not anticipate it.
- If you get stuck failing the same test after a couple of honest attempts,
  stop and explain what you are seeing rather than guessing repeatedly.

## 3. Hard rules

### Evidence and measurement

- **RED evidence is mandatory in every slice report**: the failing doctest line
  (or compile error) is shown before GREEN. Refactor-only slices declare
  themselves and show green-before/green-after instead. A test that passes on
  first build must be proven discriminating (mutation check) or it counts as a
  skipped RED.
- **Commit messages carry measured values only** - register counts, SADs, MSEs
  quoted in a commit message come from an actual run, never from memory or
  estimation. Reports follow the same rule.
- **NEVER make a performance change without a before/after bench measurement**
  (`tools/bench` -> `av1_bench`, same config, both numbers in the commit
  message). A perf claim without paired bench lines is not done.
- **Citation rule: existence and negative-existence claims are grep-verified
  against the tree before being written.** Never cite a symbol as missing (or
  present) without checking. Precedent: a citation edit once dropped
  `compute8x8_sad_kernel_c` as nonexistent when it exists at
  `Source/Lib/Codec/motion_estimation.c:71`.
- **Citation rule: `file:line` citations into `src/` or `tools/` are
  re-verified by `tools/cite_check.ps1`, not by memory.** Those files move with
  every commit, so a line number written three commits ago is a guess. The
  script extracts every `file.ext:NNN` from tracked markdown, resolves the
  path, and prints the actual bytes at that line for a claim-vs-content diff.
  It is a doc audit, NOT a build input and NOT a GATE line. Run
  `powershell -NoProfile -ExecutionPolicy Bypass -File tools\cite_check.ps1`
  after any edit that adds, removes, or moves a citation, and quote the
  printed counts only with the doc-set identity the script prints alongside
  them. A citation count is a function of the doc set, and the doc set moves
  whenever any tracked doc is edited. Citations that resolve outside the tree
  (the AV1 spec markdown, dav1d decoder internals) are unresolvable by design:
  check those against the external checkouts by hand, and never report them
  as verified in-tree.

### Reference, goldens, and fidelity

- **REFERENCE PINNING**: the project's 1:1 reference is the VENDORED SVT-AV1
  snapshot in `third_party/SVT-AV1/` - upstream commit
  `fd116158a00986d923db8a1fdddd0dbd5fd0e240` (2026-08-15), a post-v4.2.0
  master snapshot (CHANGELOG 4.2.0, 2026-07-14) that is NOT byte-identical to
  the official v4.2.0 tag; upstream master has diverged further. The vendored
  tree is pinned and is NOT to be updated without a court order (updating it
  would invalidate every golden and provenance citation). The north star is
  "bit-exact 1:1 with the pinned vendored SVT-AV1 reference", not with current
  upstream.
- **Goldens come from `tools/golden_gen`** (committed generator), cited with
  generator line + SVT provenance. Hand-traces are commentary, never expected
  values. Never hand-write or hand-edit a golden, and never regenerate a
  committed expected file to make a failing comparison pass.
- **Deviations and limitations are named in the slice report**, never silent.
  If a port intentionally differs from the reference, say so, with the reason.
- **Range conditions are enumerated, never spot-checked** (audit rule,
  R-series): any mode/size/index range in a port (for example
  `isDr = m >= 1 && m <= 8`) must be checked against the reference for EVERY
  value it admits, not just the ones the current tests exercise. Precedent: a
  block-8x8 port shipped with `H_PRED` (`m == 2`) inside the directional range;
  both the acute bug and a latent V/H angle-delta divergence were invisible to
  a spot-checked subset of modes.
- **A slice's test and its implementation land in the SAME commit**, and the
  suite is GREEN at commit time. There are no red commits and no test-only
  commits. Write the test, run it, capture the failing output, write the
  implementation, re-run the FULL suite, then commit both together.
- **RED evidence does not live in the tree, it lives in the commit message.**
  The test, the failing output that motivated the code, the pass after, and the
  full-suite result are all quoted in the message, because the tree at that
  commit can only show the green state. A slice with no RED evidence in its
  message is incomplete even if its tree is green.

### Authoring

- **ASCII-only authoring: never write em-dashes or ANY non-ASCII characters in
  source, docs, commit messages, or reports.** Use "-" or "->" instead.
  Non-ASCII bytes are the mojibake class: PowerShell's default-encoding writes
  (`Set-Content` without `-Encoding utf8`) have corrupted this repo's files
  three times. Byte-level writes must be explicit UTF-8 without a BOM; the
  edit tools described above are safe. Legacy non-ASCII already in tracked
  files is repair-on-touch, not urgent.
- Do not delete files you do not understand, change global system
  configuration, or clean up another agent's worktree.

## 4. Documentation: keep it readable for the average person

Docs come in two classes, and the rule for each is different. Classifying the
file is the FIRST step of every doc edit, before a single word is written.

- **Readable docs** are written for a person who is not a codec expert:
  `README.md` (the front door), `docs/index.md` (the map), the "At a glance"
  intro of `docs/project_status.md`, and `docs/development.md` (the how-to).
  Plain language, short sentences, every term of art explained the first time
  it appears. A reader who has never heard of AV1, SVT-AV1 or CUDA must be able
  to finish the README and know what this project is, why it exists, where it
  stands, and how to build it.
- **Record docs** are evidence: `docs/provenance.md`, `docs/todo.md`, the dated
  design/close/reset records, `docs/decode_conformance.md`, the conformance
  matrix, and the "Verified milestones" record below the intro of
  `docs/project_status.md`. They are precise, measured, citation-heavy, and NOT
  required to read like prose. Never rewrite a record into polished prose and
  never strip its measured values - the density IS the function. Records are
  fixed forward (a wrong number is corrected in place, correction named), never
  quietly regenerated.

Hard rules for readable docs:

- **No walls of hashes, sha fragments, or byte counts in the README.** Those
  numbers belong in the status and record docs. The README carries a handful of
  dated, verified headline numbers and links to the rest. The 2026-12-21 README
  rewrite (README, new `docs/index.md`, the `project_status.md` "At a glance"
  intro) is the model: honest status in plain language, detail where it is
  citable.
- **Every number in a readable doc is measured against the tree before it is
  written, and dated.** Counts, test targets, artifact counts and matrix
  verdicts come from an actual check (`git ls-files`, the CMakeLists, the
  generated matrix doc), never from memory or from the previous version of the
  same doc. A stale number is worse than no number, because it reads as
  current. If you cannot re-measure it, do not write it.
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
  tracked doc set (readable docs included), so a citation added in a README is
  a citation that will be audited.
- **Fix-on-touch:** while editing any doc, a stale number, a broken link, or a
  wrong claim found in that same doc is corrected forward in the same edit,
  and named in the slice report.
- **ASCII-only applies to docs doubly** (see Authoring).

The procedure for any doc edit, in order:

1. Classify the file: readable doc or record doc.
2. Readable doc: verify every number you state or leave against the tree; keep
   the plain-language register; update `docs/index.md` if the doc set changed;
   fix forward anything stale you find in the same file.
3. Record doc: fix forward only; keep the measured values; never restyle.
4. Before finishing: ASCII-check what you wrote, and run
   `tools/cite_check.ps1` if citations moved.

## 5. Parallel-work protocol

- Each agent works ONLY its assigned partition (directories named in the
  assignment). Any file outside it requires a court order first.
- The GATE (`tools/golden_gen`) and `expected_primitives.txt` are SHARED
  infrastructure: generator additions are serialized - one agent's gate-line
  additions per commit, rebase before adding; never edit
  `expected_primitives.txt` concurrently. Coordinate via the user.
- Every commit: full CTest suite green (21 targets; expect 21/21) + GATE diff
  0. If the suite is red at your commit time because the OTHER agent's WIP
  broke it, halt and report - do not fix another partition.
- Commit cadence: one slice = one commit, RED evidence, measured values,
  citation rule.
- Branch strategy: agents commit to master sequentially through the user
  (small slices make rebasing trivial); no force-push.

## 6. Build, test, and gates

Determine the project's test command before starting work. This project is the
CMake + CTest case (step 5 of the generic detection order: `package.json`,
`Cargo.toml`, `pyproject.toml`/`setup.py`/`pytest.ini`, `go.mod`,
`CMakeLists.txt`/`Makefile`, `*.csproj`/`*.sln`, or a documented custom script).
If a new component has no test runner yet, its first task is to add the minimal
harness via the nano-cycle; the first test is "the runner can run a trivial
passing test".

Run the full suite with the project command. Run a single test by name or file
when iterating on one RED/GREEN step, then always re-run the full suite before
moving on.

### This project's actual commands (CMake + CTest)

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release              # 21 targets; expect 21/21
ctest --test-dir build -C Release -R l4_intra  # one layer
```

### The golden gate (byte-exact, separate from CTest)

The GATE is separate from CTest and from the coverage metric. Build the
generator and compare its output byte-for-byte with the committed
`tools/golden_gen/expected_primitives.txt`:

```powershell
cmake --build build --config Release --target golden_primitives
$o = & "build\tools\golden_gen\Release\golden_primitives.exe" 2>$null
[IO.File]::WriteAllText("$PWD\out.txt", (($o | Out-String) -replace "`r",""),
                        (New-Object Text.UTF8Encoding $false))
(Get-Item out.txt).Length          # 920,805 B, 442 lines
$a = (Get-FileHash out.txt).Hash
$b = (Get-FileHash tools\golden_gen\expected_primitives.txt).Hash
$a -eq $b                          # must be True
```

**THE WRITE IS PART OF THE GATE.** Windows PowerShell 5.1's `1>` / `>`
redirection writes UTF-16LE with a BOM (roughly double the byte count), so a
file produced that way cannot be byte-identical to an ASCII/LF expected file
and every run reports the gate as failed. The byte-safe `WriteAllText` above,
with `UTF8Encoding($false)` and the carriage-return replace, is the supported
route.
**Never "fix" a mismatch by regenerating `expected_primitives.txt`**: that
turns a reporting or line-ending bug into a corrupted golden that the real
gate then ratifies. If the hash differs, investigate the encoding, the line
endings, and the generator - in that order.

The gate inventory and generator provenance are in
[`tools/golden_gen/README.md`](tools/golden_gen/README.md).

### Instruments

Only CTest and the byte-exact GATE gate a commit. The rest are instruments.

| Instrument | Answers | Status |
|---|---|---|
| `ctest --test-dir build -C Release` | Does the suite pass? | Commit gate: full suite green |
| `golden_primitives` + expected diff | Is the primitive output byte-identical? | Commit gate: diff 0 |
| `tools/verify_decode4.ps1` | Do real decoders accept the artifacts, and is decoded content 1:1? | Standing decoder instrument; not a commit gate |
| `tools/conformance_matrix.ps1` | The A/B/C conformance matrix; regenerates its doc | Not CTest; run after artifact changes |
| `tools/coverage.ps1` | Line-share coverage, WIRED SHARE, INDEPENDENCE | Progress metric only |
| `tools/parity_gap.ps1` | Which reference functions have no name-matched port | Locator only; not a gate |
| `tools/cuport/inventory.ps1` | CuPort M1 inventory + classification JSONL | Not a gate; no code generation |
| `tools/cite_check.ps1` | Are `file:line` doc citations still true? | Doc audit; not a build input |
| `tools/doc_audit.ps1` | Are numeric prose claims self-consistent? | Advisory only; always exits 0 |
| `tools/independence.ps1` | How many test files carry a golden/committed oracle? | Advisory |
| `tools/bench/av1_bench` | Frame and per-kernel timings, before/after | Perf evidence; not CTest |
| `tools/bench_matrix/av1_bench_matrix` | Configuration-matrix sweep; decodes each stream | Report tool; `--selftest` |

Treat "looks like it worked" as the review question, not "looks like it
failed." A visible failure is the safe case; the dangerous failures are the
ones whose output agrees with what you hoped. Measure the subject, not the exit
code. Prefer a check whose coverage you can demonstrate - one that prints its
input identity (doc-set hash, areas-file hash, reference pin) and carries a
self-test - to one whose silence reads as health; a stale instrument and a
clean tree look identical.

## 7. Current measured state (2026-12-22, point-in-time)

These are the latest recorded measurements at HEAD `ba01d2a`, not permanent
facts and not a substitute for re-running the instrument. The record docs below
supersede this table when they are newer. Dates and sources matter: quote them
with the number.

- **CTest**: 21/21 passed, 404.41 s at `9c6e05e` (2026-12-22; recorded in
  `docs/project_status.md`). The current worktree has an unrelated, uncommitted
  `src/l19_encoder/forced_inter_driver.cpp` change, so this is the last
  recorded clean full run, not a fresh one.
- **GATE**: 442/442 lines, 920,805 B, diff 0 at `9c6e05e` (2026-12-22). The
  expected file is 442 lines / 920,805 B in the tree now. This condensation
  changes documentation only; it does not change the gate or the test tree.
- **Committed artifacts**: 37 `.obu` + 25 `.raw` files under
  `src/l8_bitstream/tests/goldens/` (verified with `git ls-files`,
  2026-12-22). Conformance matrix: PASS 72 / FAIL 0 / SKIP 0 at `9c6e05e`.
- **Coverage**: 74.4% = 111,418 / 149,812 non-blank reference lines
  (pre-ruler 111,418 / 157,718 = 70.6%), measured 2026-12-17. WIRED SHARE
  44.2% (49,240 / 111,418); INDEPENDENCE 19 of 114 test files.
- **Function-level gap**: 2,642 reference functions in 124 files / 250 surface
  files; 1,551 name-matched (58.7%); 1,091 unmatched (18 content-evidenced,
  191 documented-parked, 882 unclassified). `-Docs` run, 46.4 s, 2026-12-22.
- **CuPort M1**: 2,642 functions / 250 files; classification 1,326
  scalar-control, 778 data-parallel, 134 memory-ops, 5 SIMD-intrinsic, 162
  platform-specific, 237 unknown; live reconciliation with parity_gap OK;
  self-test 12/12. JSONL 1,164,682 B. 2026-12-22.
- **Definition of Done**: 0 of 6 checkpoints (5 partial, 1 not met - the
  "zero named deviations unresolved" clause is false at HEAD), so the FFmpeg
  integration gate remains blocked (2026-12-22 addendum,
  `docs/project_status.md`).
- **Open named deviations** include FS5d and P5-3f. Search `docs/todo.md` for
  the current task register rather than trusting this line.

## 8. General dev environment guidance

- **Before writing any code**, read the project's existing structure,
  conventions, and neighboring files. Mimic the style already present -
  naming, formatting, imports, error handling, logging.
- **Never assume a library is available**, even if it is well known. Check the
  project's manifest (`CMakeLists.txt` here) for dependencies actually
  declared.
- **Language/framework conventions take precedence over personal preference.**
  Follow the surrounding code and any configured linter or formatter.
- **Run lint and typecheck** after reaching GREEN, alongside the test suite,
  if the project has them configured. If the repo documents no such commands,
  check CI configuration for the exact commands. If still unknown, ask the user
  and record the answer.
- **Environment-specific skips:** tests that require hardware, a specific OS
  feature, an external service, or a large binary skip gracefully rather than
  fail. Detect availability at runtime and return early with a clear message
  starting with `SKIP:` so it is visible in CI output but does not fail the
  build.
- **Platform notes:** this machine runs Windows. Prefer cross-platform commands
  where possible. When a Windows-specific tool is needed, quote paths
  containing spaces and prefer full cmdlet names in PowerShell.
- Do not modify global system state or delete files outside the task's
  partition. Local build output belongs under `build/`.

## 9. CUDA/GPU-specific addendum (SVT-AV1 CUDA 12.2 port)

The Three Laws still apply, but "GREEN" needs sharper definitions for GPU code
than for ordinary application code. Correctness and performance are separate
axes here, and a naive kernel can be functionally correct while being close to
useless. Do not conflate them.

- **Correctness-green is not performance-acceptable.** A passing kernel test
  only claims "produces correct output," never "is fast enough to ship." Do not
  mark a slice done on the strength of a passing correctness test if the task
  was a performance-motivated port. Track perf status separately.
- **Floating point comparisons need an explicit tolerance, decided up front.**
  GPU FP results will not bit-match the existing AVX2/AVX-512 CPU reference
  paths in SVT-AV1. Before writing the first RED test that compares GPU output
  to a CPU reference, decide and document the tolerance (ULP-based or epsilon,
  whichever fits the operation) in the test file itself as a comment. Do not
  pick a tolerance ad hoc per test - inconsistent tolerances make it impossible
  to tell a real regression from noise. If a comparison fails and you are not
  sure whether it is a bug or expected rounding divergence, stop and explain;
  do not guess and loosen the tolerance.
- **GPU availability is an environment skip, not a failure.** Tests requiring
  an actual CUDA device, a specific compute capability, or VRAM beyond what is
  available must use the `SKIP:`-prefixed early-return pattern. Do not "fix" a
  missing-GPU skip by weakening or removing the assertion - the skip exists so
  the suite stays honest on machines without the hardware, not so the test
  becomes meaningless everywhere.
- **A kernel can pass and still be badly formed.** Occupancy problems,
  register spills to local memory, uncoalesced memory access, and warp
  divergence are invisible to a functional correctness test. When a kernel
  reaches GREEN, note in the step report whether a compile/PTX-level sanity
  check (for example `nvcc --ptxas-options=-v` register/spill output) was
  reviewed. This is a checklist item during REFACTOR, not a reason to add
  unrequested generalization.
- **Perf regressions get their own check, run less often than the unit suite.**
  Do not fold throughput assertions into the nano-cycle's RED/GREEN loop -
  they are too slow and too noisy to gate every tiny slice. Maintain a separate
  benchmark pass run at slice-group boundaries, not per assertion. If no
  harness exists when the first performance-sensitive kernel lands, say so
  explicitly rather than silently skipping perf verification.

## 10. Benchmarks

- Run: `cmake --build build --config Release --target av1_bench`, then
  `build\tools\bench\Release\av1_bench.exe`, with the CUDA Toolkit `bin`
  directory on `PATH`. It is not a CTest target.
- It reports GPU name/driver/clocks at run time, host vs GPU composite
  auto-frame encodes (lossless + q100, 4x4 and 8x8, 64x64 frame tiled from the
  B7 fixture, 30 iterations + 3 warmup, median/min), and per-stage single-launch
  kernel timings. Every GPU configuration runs an untimed bit-exactness check
  against the host first and withholds timings on mismatch. Measured values
  only: every number quoted comes from an actual run on the machine named.
- Known caveat: the composite loop is host decision + per-block synchronous
  kernel launches, so its numbers include per-launch/per-copy sync overhead per
  block. They measure the current structure, not the kernels' potential.
- **Rule: perf-relevant slices must quote before/after bench lines** (same
  config from this tool, same machine, clocks as recorded at run time). A perf
  slice without bench lines is not done.
- Dated baseline (2026-09-10, RTX 3090, driver 591.86; clocks unlocked, SM
  clock varied 210-1695 MHz across runs - record what `nvidia-smi` prints):
  host 4x4L 0.374 / 4x4Q 0.403 / 8x8L 0.244 / 8x8Q 0.268 ms (median); GPU
  4x4L 227.0 / 4x4Q 390.7 / 8x8L 93.4 / 8x8Q 99.5 ms (median); per-stage
  single launches about 0.056-0.061 ms (4x4 all stages; 8x8 predict 0.085,
  rest about 0.059-0.063 ms). Re-measure before comparing; these are historical.
- Parked perf candidates (do not build unprompted): per-block launch-set
  elimination (streams/graphs/wavefront), memory pooling, clock locking via
  NVML. Clock locking is the first candidate; the baseline above is
  noise-sensitive without it.
- `tools/bench_matrix/av1_bench_matrix` is the second benchmark tool: it sweeps
  encode configurations, decodes each stream, and ranks the report. It is not a
  CTest target; its pure logic is covered by `--selftest`. See
  [docs/benchmark_tool.md](docs/benchmark_tool.md).

## 11. Layer map and where the code lives

North star: a working, bit-exact 1:1 port of SVT-AV1 on CUDA 12.2 - every
algorithm traceable to the pinned vendored reference in `third_party/SVT-AV1/`;
the target is bit-exact 1:1 with the pinned reference, not with upstream.

| Layer | Responsibility |
|---|---|
| `l0_core` | Minimal shared types (`Sample`, `BlockSize`). |
| `l1_pixels` | Strided pixel plane with padding. |
| `l2_gpurt` | NVRTC JIT + driver-API runtime (context, buffers, kernels); synchronous launches, no batching. |
| `l3_transforms` | SVT fixed-point transforms 4x4-64x64, inverse transforms, quantizer. |
| `l4_intra` | Intra predictors, edge filter/upsample, smooth/filter-intra, GPU twins. |
| `l5_motion` | SAD primitives, motion hash, global motion, AMVP. |
| `l6_pipeline` | Block/frame composition and decision at all geometries; GPU frame paths. |
| `l7_entropy` | OD entropy writer/reader and the symbol surface (modes, partitions, coefficients, CDFs). |
| `l8_bitstream` | Bit writer, OBU/SPS/frame headers, committed `.obu` artifacts. |
| `l9_analysis` | Content analysis (mean/variance, screen content, FFT). |
| `l10_filters` | Deblock, CDEF, loop restoration, grain. |
| `l11_resize` | Resize 1D kernel family. |
| `l12_convolve` | Convolution kernels. |
| `l13_palette` | Palette, k-means, segmentation. |
| `l14_utility` | Block geometry and utility helpers. |
| `l15_rc` | Rate-control tables and arithmetic. |
| `l16_rdo` | Rate estimation, trellis, symbol costs. |
| `l17_inter` | Inter prediction (motion compensation and friends). |
| `l18_picmgmt` | Picture management and threading. |
| `l19_encoder` | Forced/search inter drivers, carried state, emission. |
| `l20_api` + `tools/cli` | C ABI and the command-line encoder. |

`docs/layers.md` is the authoritative layer reference: it carries the module
detail, per-slice history, measured provenance and test-suite map that this file
used to duplicate. `docs/provenance.md` is the function-by-function source
mapping. When a layer changes, update `docs/layers.md` (and the docs index if
the doc set changes), not this table.

## 12. The evidence contract: the working directory, not git

**A measurement is durable if the WORKING DIRECTORY holds its subject, and
only then.** Git tracks what it tracks; the working directory is what makes a
claim re-checkable by the next session, and the two are not the same surface.
State the sense every time.

**"Vendored" has two senses and they are not interchangeable.** Measured
2026-09-29; the two trees differ in kind, not merely in degree:

| Tree | In the working directory | Tracked by git |
|---|---|---|
| `third_party/dav1d/` | PRESENT, 359 files, no `.git` of its own | NOT vendored - listed in `.gitignore` |
| `third_party/aom/` | PRESENT, 1,522 files excluding its own `.git` | NOT vendored - listed in `.gitignore` |

Neither is vendored in the git sense. Both are working-directory checkouts:
they survive a reboot, but **neither survives a fresh clone**. A citation into
either is checkable while this working directory stands and is not
reproducible from the repository alone. Use both trees: dav1d is the
resolution target for dav1d-side citations, aom for aom-side ones.

The contract, in the cases that actually arise:

0. **A BRIEF IS NOT A SOURCE.** A figure handed to you in a session is not
   citable until it is re-derived, and a brief that pairs two numbers invites a
   comparison between two different SUBJECTS. If a figure cannot be re-derived,
   that is a finding about the brief, not a defect in the number - so measure
   the subject, and report which subject you measured.
1. **A measurement living only in `%TEMP%` is a RECOLLECTION, not a citation.**
   It is not citable or verifiable, and does not become citable by being
   described accurately in a commit message. Move the subject into the working
   directory, or record the result as a claim in a doc with the command that
   produced it.
2. **A measurement derived from `third_party/` IS citable while the working
   directory stands** - and its subject is **the decoder source, never a build
   of it.** An instrumented copy is a different thing and a wrong arbiter.
3. **A measurement that touches neither** - a gate diff, an `.obu` decode, a
   CTest run - is citable because the committed gate, the committed artifacts,
   and the test suite carry it. That is the durable core.

**The throwaway dav1d is RETIRED (2026-09-29), not parked.** It was an
instrumented decoder, not upstream; it diverged from libaom on luma; it lived
in `%TEMP%`; and it is not needed, because ffmpeg exposes `libaom-av1` (and
`libdav1d`) as independent decoders. `tools/verify_decode4.ps1` is the standing
instrument. The retirement record and the measured numbers are in
`docs/todo.md` and `docs/decode_conformance.md`; do not resurrect it.

**All four classic failures share one property: they look like success.** A
`1>` redirect produced a file that could not match; a narrow gate regex made a
wrong tree report clean; a parser written for a different shape mis-read it; a
delete aimed at a wrong path reported success while removing nothing. Treat
"looks a bit narrow" as a review question, and measure the subject, not the
exit code.

## 13. Coverage metric (progress, not completion)

North star #1 is "bit-exact 1:1 with the pinned reference". That is a QUALITY
bar, not a PROGRESS bar - it says whether what we ported is correct, not how
much is ported. This section defines the portable-C reference-line coverage
metric.

**With the 2026-12-17 direction this is NOT the encoder progress bar.** It
measures ported reference lines, not working functionality: the port is at
74.4% reference-line coverage (2026-12-17) while the end-to-end encoder still
supports only a subset of modes, sizes and tools. Do not quote it as
completion. The program progress bar is the phase/slice gates in
`docs/production_program_2026-12-17.md` plus the decoder-verified conformance
matrix.

**THE NUMBER, as measured 2026-12-17: 74.4% = 111,418 / 149,812** non-blank
reference lines (pre-ruler equivalent 111,418 / 157,718 = 70.6%). **WIRED
SHARE 44.2%** (49,240 / 111,418); **INDEPENDENCE 19 of 114** test files. This
is WALL-INCLUSIVE reference-line coverage, NOT a completion measure. The gap is
38,394 uncovered lines: 14,399 identified unported (2,164 non-portable wall +
12,235 portable, parity-required), 5,337 header/non-body residual, and 18,658
other itemized wall/park story. The per-area table and the gap itemization are
in `docs/coverage_reset2_2026-12-17.md`,
`docs/coverage_rebaseline_2026-12-17.md`, and
`docs/gap_itemization_2026-12-17.md`; this file no longer duplicates the table.

**Denominator: the pinned reference's portable C algorithm surface only** -
`third_party/SVT-AV1/Source/Lib/Codec` (239 files) +
`.../C_DEFAULT` (15 files) = 254 files / 157,718 non-blank lines. Deliberately
EXCLUDED:

- all 11 `ASM_*` directories (217,092 non-blank lines of x86/ARM SIMD). Our
  CUDA kernels are the analog of those, not a separate algorithm; counting
  them would measure SVT's optimisation work rather than our coverage. This is
  the single biggest judgement in the metric.
- `Source/Lib/Globals`, `Source/API`, `Source/App` - the library shell, public
  API and CLI; none is a 1:1 algorithm target.
- the four `*_rtcd.*` files inside Codec (7,906 lines of generated
  function-pointer dispatch tables plus inline intrinsic stubs).
- `third_party/` in its entirety.

The Phase-2 ruler (`9127cbf`, 2026-12-09) excludes the four `*_rtcd.*` files
from the denominator: the printed percentage is covered / 149,812 over 250
files, and the pre-ruler equivalent is covered / 157,718 over 254 files.
ALWAYS report both: 74.4% post-ruler and 70.6% pre-ruler at this entry. +1.0
point = 1,498 post-ruler reference lines (1,577 pre-ruler).

**Metric: NON-BLANK lines.** Regenerate with
`powershell -NoProfile -ExecutionPolicy Bypass -File tools\coverage.ps1`;
never quote a hand-typed percentage or line count. The tool prints the areas
file hash and the reference pin with the number, so a disagreement is settled
by the inputs rather than by argument.

**THE NUMBER IS THREE NUMBERS, and the second and third are not optional.** A
bare line percentage can be moved by transcribing a data table and cannot be
moved by fixing an algorithm. The extreme case is in this tree: SVT's
`q_matrices.h` is 13,424 non-blank lines of pure quant-matrix data in one file,
and transcribing it would add about 9 points (8.5 on the pre-ruler
denominator) while the encoder's behavior is unchanged, because it sits dormant
behind `using_qmatrix = 0`. Therefore, alongside the percentage, report:

1. the **decoder-gated conformance count**: committed artifacts x decoders
   verified content-1:1, per `docs/decode_conformance.md`;
2. the **WIRED SHARE**: the share of covered lines in areas wired into the
   emission (`coverage.ps1` prints it; the `WIRED` field in
   `tools/coverage_areas.txt` is the judgement);
3. the **INDEPENDENCE** count: test files with a golden/committed oracle
   (`tools/independence.ps1`, from `tools/test_map.txt`).

**A slice counts as progress only if it moves the conformance count or is
explicitly labeled coverage-only.** The 2026-11-15 external review found that
the 23.7% -> 60.1% campaign was coverage-only and largely self-checked; the
remediation added independent compiled-SVT goldens and a mutation audit, and
the three-number reporting rule above is now mandatory. Do not quote the
coverage number without the other two.

**Coverage is not quality, and it is not completion.** The table is a
reference-line ledger, not a working-encoder measure; the coverage campaign's
"goal achieved under interpretation (a)" (2026-12-10) is withdrawn as a
completion claim by the 2026-12-17 direction. A high fraction is not a claim
that the area is wired, bit-exact, or exercised by the emission; the
decoder-verified conformance matrix and the phase/slice gates are the progress
measures. `coverage.ps1` has no wall-excluded denominator, so "all portable C
ported 1:1" is not independently reproducible.

**CITATION RULE EXTENSION.** The fractions above are judgement and must be
grep-verified against the tree before being quoted, exactly as existence and
negative-existence claims already are. Re-run `tools/coverage.ps1` after any
edit to `tools/coverage_areas.txt`; the number in this paragraph and the
per-area table in the record docs must agree with that run or this section is
stale.

## 14. Finding and closing the remaining port: parity_gap and CuPort

Both tools are standalone instruments. Neither gates a commit, neither proves
absence, and neither replaces the agent workflow.

### `tools/parity_gap.ps1` - the function-level gap locator

Guide: [docs/parity_gap_tool.md](docs/parity_gap_tool.md).

The code-wise companion to the coverage percentage: coverage says how many
reference lines are credited as ported; this says which individual reference
functions have no counterpart in `src/`. It walks the pinned portable-C surface
(the same 250-file surface, with the four generated `*_rtcd.*` dispatch files
excluded), extracts every function DEFINITION, and matches names to definitions
in `src/` using variants: verbatim, minus a trailing `_c`, with `svt_aom_` /
`svt_` / `aom_` stripped, and the camelCase form of each. Only a body counts;
comments, declarations and call sites are excluded, because a citation is not a
port.

Every unmatched function falls into exactly one evidence tier, in priority
order:

1. **content-evidenced** - no name match, but two or more of the function's
   signature constants (hex literals or integers >= 1000) appear in `src/`.
   Evidence of presence, not proof of a port.
2. **documented-parked** (needs `-Docs`) - named on a project-record line that
   mentions a park, a wall, "not landed", "unported", or "absent". Parking a
   family by description does not classify each function in it.
3. **unclassified** - no evidence found. This is NOT "proven missing". A port
   may inline, rename, shorten, or compose an equivalent under any name with
   any constants; absence is undecidable by source search.

Commands (from the repo root):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\parity_gap.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\parity_gap.ps1 -Missing
powershell -NoProfile -ExecutionPolicy Bypass -File tools\parity_gap.ps1 -Missing -FileFilter transforms
powershell -NoProfile -ExecutionPolicy Bypass -File tools\parity_gap.ps1 -Docs
powershell -NoProfile -ExecutionPolicy Bypass -File tools\parity_gap.ps1 -SelfTest
```

A full `-Docs` run prints the reference pin, the areas-file hash, the `src/`
index size, a per-area table (A1-A14), the tier counts, the worst files, and a
limits block. Measured 2026-12-22 on this tree: 2,642 reference functions in
124 files / 250 surface files; 1,551 name-matched (58.7%); 1,091 unmatched (18
content-evidenced, 191 documented-parked, 882 unclassified); 46.4 s;
`-SelfTest` 17/17. The number is a LOWER BOUND: renamed, shortened and
composed-equivalent ports do not name-match. The extractor is a brace tracker,
not a full C parser; conditions other than `#if 0` are assumed taken and braces
inside string/char literals are not modeled, so the baseline is still a lower
bound. It does not judge the areas file's credit fractions, and it never gates
a commit.

### `tools/cuport/inventory.ps1` - CuPort M1 (inventory + classification only)

Design: [docs/cuport_design_2026-12-22.md](docs/cuport_design_2026-12-22.md).
Record: [docs/cuport_m1_2026-12-22.md](docs/cuport_m1_2026-12-22.md).

CuPort is a separate, non-gate tool under `tools/cuport/` that is intended to
automate the mechanical part of porting the pinned C reference to CuSV1's
C++/CUDA stack. **STATUS: only M1 (stages 1-2, inventory + classification) is
implemented.** The C++/CUDA generators, the differential-test harness, and the
promotion ledger are NOT implemented. No generated code exists, and nothing in
CuPort promotes a function to "ported". Do not describe M2-M6 as available.
The design targets host C++ and CUDA for Pascal (`sm_61`), Volta (`sm_70`) and
Turing (`sm_75`) where practical; M2-M6 remain future slices.

M1 does five things:

1. Extracts every reference function DEFINITION from the same pinned surface
   the coverage and parity-gap tools use.
2. Records per-function dependencies: external calls, reference-defined
   callees, and the inverse caller map.
3. Classifies each function, with evidence, first match wins:
   `simd-intrinsic`, `platform-specific`, `memory-ops`, `data-parallel`
   (loop plus small body/call surface), `unknown` (unclassifiable; the
   coarsest tier, and the evidence names the reason), and `scalar-control`
   (everything else).
4. Emits a JSONL inventory (one record per function) to
   `build/cuport/inventory.jsonl`; `-Output <path>` overrides it.
5. Reconciles its inventory against parity_gap's LIVE output (it runs
   parity_gap and parses its MEASURED line) and exits non-zero on mismatch.
   Because both tools share the same reference extractor, this catches
   copy-drift between them, not extraction bugs.

Commands:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\inventory.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\inventory.ps1 -SelfTest
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\inventory.ps1 -Output build\cuport\inventory.jsonl
```

Measured 2026-12-22: 2,642 functions in 250 surface files; classification
1,326 scalar-control / 778 data-parallel / 134 memory-ops / 5 SIMD-intrinsic /
162 platform-specific / 237 unknown; 2,946 distinct external calls (6,483
occurrences); live reconciliation OK (2,642 = 2,642; 124 = 124); JSONL 2,642
lines, 0 parse errors, 1,164,682 B; self-test 12/12; about 82 s (dominated by
the live parity_gap cross-check; CuPort's own inventory is about 9 s).

Hard rules and limits for any future CuPort slice:

- **Extraction and classification are heuristics** (brace-tracking, no Clang
  AST). They can mis-extract or mis-classify. The ledger records `unknown`
  rather than guessing; `unknown` is not "proven missing" and is never a
  license to generate code without review.
- **The self-test proves the classifier responds to its input**, not that the
  real corpus is correctly classified.
- **Generated code never counts as ported because it compiles.** It counts only
  when it passes behavioral parity against the reference on randomized and
  boundary inputs for the exact build configuration. Compilation is a
  prerequisite, not a verdict.
- **Never fabricate** implementations, placeholders, expected values, or tests
  constructed to pass. If a function is outside the toolbox, the record says
  "not suitable" and the agent takes it.
- **Never promote on heuristic evidence alone.** A row is `verified` only with
  a recorded corpus, seed, pass/fail list, and source mapping.
- **Stage generated code under `build/cuport/`, never directly into `src/`.**
  Promotion into `src/` is a separate, human-reviewed TDD slice, with RED
  evidence and the full suite.
- **Preserve the reference license/provenance** (SVT-AV1 is BSD 3-Clause
  Clear); generated code retains the notice and records the source mapping.
- **Not a gate.** CuPort output is never an input to the golden gate, the
  conformance matrix, or the coverage judgement, and never rewrites
  `coverage_areas.txt` or the reference.

### Related instruments

Coverage answers "how many lines"; the conformance matrix and
`verify_decode4.ps1` answer "does it decode and match"; parity_gap answers
"which functions have no counterpart"; CuPort M1 answers "what kind of function
is it and what does it depend on"; `bench_matrix` answers "where does encode
time go". Report them together; none alone is a completion claim.

## 15. Persistent memory checkpoints (external memory CLI)

The active context window is finite and compaction summaries lose precision. A
persistent memory database lives outside the harness at `D:\qwen4\memory` and is
used through the shell tool. The harness's own compaction stays the in-session
safety net; this store is for what must survive sessions, compactions and
restarts. Invoke it as:

```
D:\qwen4\memory\memory.cmd <command> [args]
```

**RECALL at session start.** In a new session, or immediately after a
compaction notice, run
`D:\qwen4\memory\memory.cmd recall --project av1-cuda --budget 8000` before
planning. Pinned memories and the latest checkpoint come first. Do not
re-derive facts the store already holds; `search "<keywords>" --project
av1-cuda` retrieves them on demand.

**SAVE at every gate close, not per message.** When a slice goes GREEN and is
committed, when the goal state changes, when an experiment FAILS, or when a bug
and its fix are understood, record one distilled memory:

```
D:\qwen4\memory\memory.cmd save --category project --project av1-cuda --title "<stable title>" --body "<facts>" --source "<commit hash | test name | file:line | session id>" --tags <tags> --importance <1-5>
```

- Re-saving an updated title replaces the old version (the old row is kept for
  provenance and hidden from search; `get` reports the chain). Do not re-save
  an unchanged fact.
- Record failures with the same discipline as successes: what was tried, what
  broke, what ruled it out. A failed approach that is not recorded will be
  retried.
- **Provenance is mandatory.** `--source` must point at something checkable. A
  hypothesis, estimate, or unverified reading gets `--confidence 0.5`; never
  silently promote it to an established fact.
- Save distilled knowledge, not transcripts: numbers, decisions, file/symbol
  relationships, gotchas. The session log keeps the raw history.

**BACKUP after imports or large saves:**
`D:\qwen4\memory\memory.cmd backup` (keeps the 20 most recent snapshots).

Token budgets in `search`/`recall` are enforced with the real served-model
tokenizer; `count --stdin` is exact. A `~` before a token count means a
tokenizer-calibrated estimate, not a measured request size.

## 16. Where the records live

`docs/index.md` is the authoritative map of every doc, one line each. Use it to
navigate; the list below is the short version.

| Need | Read |
|---|---|
| What this is, why it exists, how to build | `README.md`, then `docs/development.md` |
| Current status and scope boundaries | `docs/project_status.md` ("At a glance"), `docs/index.md` |
| The plan for the remaining port | `docs/production_program_2026-12-17.md`, `docs/todo.md`, `docs/gap_itemization_2026-12-17.md` |
| How the encoder works, layer by layer | `docs/layers.md`, `docs/bitstream.md`, `docs/emission.md`, `docs/color.md` |
| Proof it decodes and matches | `docs/decode_conformance.md`, `docs/conformance_matrix_2026-12-18.md` |
| Where each ported function came from | `docs/provenance.md` |
| Coverage method, resets and the per-area table | `docs/coverage_rebaseline_2026-12-17.md`, `docs/coverage_reset2_2026-12-17.md` |
| The gap locator and CuPort | `docs/parity_gap_tool.md`, `docs/cuport_design_2026-12-22.md`, `docs/cuport_m1_2026-12-22.md` |
| Benchmarks | `docs/benchmark_tool.md` |
| SVT's own tests and data | `docs/svt_tests.md` |
| FFmpeg integration (gated) | `docs/ffmpeg_integration.md` |
| Historical reviews, campaign and close records | `docs/external_review_2026-11-15.md`, `docs/remediation_2026-11-15.md`, `docs/campaign_handoff_2026-12-09.md`, the dated design/close records, and git history |

When a doc is added or removed, update `docs/index.md` in the same edit. When a
dated record is superseded, write a new record; do not rewrite history.
