# CuPort design: automated source-to-source porting generator (2026-12-22)

Status: design. M1 (inventory + classification, stage 1-2) has landed as
`tools/cuport/inventory.ps1` (2026-12-22); the C++/CUDA generators and the
differential-test harness are NOT implemented yet. No claim is made that any
generated code exists.

2026-12-25 update (working tree, not committed): M2-M6 now exist
(generate.ps1, difftest.ps1, ledger.ps1, gencuda.ps1, genhybrid.ps1,
audit.ps1, pipeline.ps1) and candidates have been generated; see
[cuport_expansion_2026-12-25.md](cuport_expansion_2026-12-25.md). The dated
text below is the original design record and is not rewritten.

Sources read (all committed state): `AGENTS.md` (strategy, TDD, docs rules,
test commands); `docs/parity_gap_tool.md` (the function-level gap locator and
its evidence tiers); `docs/coverage_reset2_2026-12-17.md` and
`docs/coverage_rebaseline_2026-12-17.md` (the coverage metric and its measured
figures); `tools/coverage.ps1` + `tools/coverage_areas.txt` (the judgement
layer); `tools/golden_gen/` (the committed golden pipeline); `third_party/SVT-AV1/`
(pinned tree, commit `fd116158`, 2026-08-15, a post-v4.2.0 master snapshot,
BSD 3-Clause Clear).

Measurement rule: "nb" = non-blank lines; every tool cited runs the same
reference-surface definition. No new numbers were measured for this document
beyond the dated figures in the sources above; nothing here is a measured
validation result. This is a design, so any unverifiable estimate is flagged.

## 0. Verdict

CuPort is a **separate tool, under `tools/cuport/`, that automates the
mechanical part of porting the pinned SVT-AV1 C reference to CuSV1's C++ and
CUDA stack**. It is not the agent workflow, not a replacement for it, and not
a gate. It complements `tools/parity_gap.ps1` (which answers "which reference
functions have no counterpart") by answering the next question: "what would a
counterpart look like, and has it passed parity?"

The honest framing, drawn from the sources:

1. **The hard part is behavior preservation, not syntax.** C -> C++ is mostly
   mechanical; C -> CUDA adds host/device separation, memory spaces,
   synchronization, thread indexing; CPU algorithm -> GPU algorithm is the
   hardest step. CuPort automates the mechanical 80% and hands the hard 20%
   to the agent, exactly the way the current workflow works.
2. **Not everything should become a kernel.** A function with a complicated
   scalar control-flow chain stays ordinary C++; a function that processes
   every pixel in a block independently is a strong CUDA candidate. CuPort
   must classify this, not blindly convert every function to a kernel.
3. **Generated code never counts as ported because it compiles.** It counts
   when it passes behavioral parity against the reference, on randomized and
   boundary inputs, for the exact build configuration. This is the
   non-negotiable rule from the ChatGPT transcript, and the one the repo's
   existing discipline (TDD, goldens, mutation checks) already enforces.
4. **CuPort never fabricates.** It does not invent implementations,
   placeholders, or tests that pass by construction. If a function is outside
   its toolbox, the record says "not suitable" and the agent takes it.

What CuPort is NOT: a claim that the encoder is complete; a new gate; a
replacement for goldens, `verify_decode4.ps1`, or the coverage metric; a
license to skip the agent's judgment.

## 1. Purpose and non-goals

Purpose:

- Take the pinned SVT-AV1 C reference as input.
- Identify functions, types, dependencies, macros, and constants.
- Classify each function into a porting class.
- Generate a candidate C++ or CUDA (or hybrid) implementation per class.
- Compile the generated code.
- Differential-test it against the original C reference.
- Record a mapping for every reference function: generated counterpart,
  target, dependencies, verification status, evidence.
- Only promote an implementation that passes the required parity checks.

Non-goals:

- No whole-program rewrite. The reference stays the north star; CuPort produces
  *candidates*, not a new reference.
- No CUDA rewrite of the encoder. It produces per-function candidates.
- No CUDA for functions that are not parallel-shaped (scalar/control-flow,
  memory-layout-sensitive, SIMD-intrinsic, platform-specific).
- No fabrication of tests, implementations, or evidence.
- No gate. CuPort is a standalone instrument, like `parity_gap.ps1` and
  `coverage.ps1`.

## 2. Inputs and the reference surface

The reference surface is the same as the coverage and parity-gap tools:
`Source/Lib/Codec/` and `Source/Lib/C_DEFAULT/` under the pinned tree,
minus the generated dispatch-table files (`*_rtcd.*`). Every extraction this
tool makes reuses the brace-tracking extractor and name-variant logic of
`tools/parity_gap.ps1` (verbatim, minus a trailing `_c`, minus the
`svt_aom_` / `svt_` / `aom_` prefixes, and the camelCase form).

Measured, 2026-12-22, from the parity_gap report (not re-measured here;
figures updated after the preprocessor-aware extractor fix recovered 146
functions - see docs/parity_gap_tool.md):
- 2,642 reference functions across 124 files (250 surface files).
- 1,551 name-matched (58.7%); 1,091 unmatched.
- Of the 1,091 unmatched: 18 content-evidenced, 191 documented-parked, 882
  unclassified ("no evidence found", not "absent").

The areas file (`tools/coverage_areas.txt`) is the parallel judgement layer
(areas A1-A14, covered fractions, parked/wall rationales) and the coverage
metric (`tools/coverage.ps1`, 74.4% = 111,418 / 149,812, measured 2026-12-17)
stays as-is. CuPort consumes these as inputs; it never edits them.

**2026-12-23 re-measurement (same command, this tree):** 2,642 reference
functions / 124 files / 250 surface files; **1,578 name-matched (59.7%)**;
**1,064 unmatched** (18 content-evidenced, 176 documented-parked, 870
unclassified); src index 459 files / 4,615 function-like identifiers / 5,374
constant literals; elapsed 46.2 s; areas file 102,812 B sha256:9CA03F18E4D42961.
The 1,551 / 58.7% / 1,091 figures above are the 2026-12-22 record and are
superseded (the tree gained src files since).

Dependency graph: the call graph is built from the extracted functions
plus their identifiers. It is a candidate for the ledger, not a proof of
correctness.

## 3. Pipeline stages

### Stage 1 - Ingest and inventory
- Read the reference tree (read-only) and the caller-supplied `src/` index.
- Extract: function name, file, line, signature constants (hex literals and
  integers of 1000+), approximate body size.
- Build a per-function record: name, source location, caller set (identifiers
  appearing in the body), callee set.
- Output: an inventory file (JSONL, one record per function).
- Limits: the extractor is the same one that parity_gap uses. It is a
  heuristic, not a Clang AST. A shallow multi-line-signature miss is a
  known, documented limit; CuPort records it rather than guessing.

### Stage 2 - Function classification
For each function, classify into exactly one of:

| Class | What it is | Target |
|---|---|---|
| `scalar-control` | Scalar/control-flow logic; no uniform per-element parallelism | C++ |
| `data-parallel` | A loop iterating over pixels/blocks/elements with simple per-element work | CUDA (kernel) |
| `memory-ops` | Memory copy/init/fill with no data dependence | C++ (or CUDA memcopy) |
| `simd-intrinsic` | Uses SIMD intrinsics or arch-specific instructions | C++ (preserve, do NOT convert) |
| `platform-specific` | Dispatch tables, generated code, intrinsics, arch-specific guards | C++ (preserve, do NOT convert) |
| `unknown` | Cannot be confidently classified by the heuristics | held for the agent |

The classifier must never guess. A function that does not fit the heuristic
is `unknown`, and CuPort refuses to generate a kernel for it.

### Stage 3 - Generator

**3A. C++ generator.** Preserves logic and types; adapts incompatible
constructs (headers, C -> C++ namespace/type adjustments, `restrict`,
signedness, `_Bool`, etc.). Produces candidate `.h`/`.cpp`.

**3B. CUDA generator.** Produces a kernel for `data-parallel` functions:
`__global__` kernel, grid/block config derived from the loop bounds, and a
host-side wrapper. For `scalar-control` and everything else, it does not
produce a kernel.

**3C. Hybrid.** A function with a parallel loop guarded by scalar setup (a
typical CPU algorithm: decode a parameter, then process N blocks) generates
a host C++ wrapper + a device kernel. The wrapper does scalar work; the kernel
does the per-element loop.

### Stage 4 - Compile and validate
- Compile generated code against the pinned reference's headers.
- Differential-test against the original C reference:
  - randomized inputs (fixed seed, seeded and recordable);
  - boundary inputs (empty, single-element, max-sized, odd sizes);
  - exact bit-match against the reference for every input in the corpus.
- Pass = the generated code matches the reference output bit-for-bit on
  every test. Failure = the function is `failed`, not `untested`.
- Compilation alone is never sufficient. A function that compiles but fails
  differential parity is recorded as `failed`.

### Stage 5 - Record and promote
The output is a ledger, one row per reference function, with every field
present. A function is promoted only when `parity status = verified` and the
evidence names the test corpus that established it.

Ledger schema (one row per reference function):

| Field | Purpose |
|---|---|
| reference_function | Original SVT-AV1 symbol (name, file, line) |
| generated_function | CuSV1 counterpart name (or `null`) |
| target | C++ / CUDA / hybrid / none |
| classification | scalar-control / data-parallel / memory-ops / simd-intrinsic / platform-specific / unknown |
| dependencies | Required functions and data (caller and callee identifiers) |
| parity_status | untested / failed / verified |
| evidence | Test corpus name, seed, pass count, failure list, source mapping |
| notes | Why not suitable, or what was deliberately left to the agent |

The ledger is the artifact that makes the work visible and auditable. It is
never used to claim the encoder is done; it only answers "what is ported
so far, and how do we know".

## 4. Supported targets

- **Host: C++** (portable; same toolchain as the existing `src/`).
- **GPU: CUDA** - target architectures **Pascal (sm_61), Volta (sm_70), and
  Turing (sm_75)**, where practical. sm_61 is Pascal.
- CuPort should not assume a new GPU generation is required; it must
  generate for the three target architectures and record which it
  supports, or leave the target `unknown` if it cannot be verified.
- Where a kernel cannot be built for a target (e.g. unsupported feature),
  the ledger records it, and the host path still works.

## 5. Architecture and integration

- Location: `tools/cuport/` (a self-contained tool; no CMake target required
  to start, and not a gate input).
- Language: a small script/CLI in the same family as the existing tools
  (PowerShell for inventory + ledger IO; a small C++ or Python CLI for
  parsing/generation, as the slice plan decides). No new framework dependency
  is introduced by this design.
- Input: read-only access to `third_party/SVT-AV1/` (the pinned tree) and
  `src/`. The generator writes to a staging directory (e.g. `build/cuport/`),
  never directly into `src/`. Promotion into `src/` is a separate,
  human-reviewed step.
- Complement, not replacement: `tools/parity_gap.ps1` stays the gap locator;
  CuPort consumes it. `tools/golden_gen/` stays the gate; CuPort output is
  never an input to it. `tools/coverage.ps1` stays the judgement layer;
  CuPort output never rewrites `coverage_areas.txt`.

## 6. Safety gates

1. **Compile-to-parity**: a generated implementation does not count as ported
   until it passes differential parity. Compilation is a prerequisite, not a
   verdict.
2. **No fabrication**: CuPort refuses to generate a function it cannot
   classify. It does not invent expected values, expected signatures, or
   plausible-looking tests.
3. **No false-pass tests**: the validation corpus is fixed/seeded and
   recorded. A mutated reference must fail; the self-test for this includes a
   mutation check like the one parity_gap uses.
4. **Provenance**: every promoted row records the source mapping (reference
   file:line -> generated file:line) and the corpus that proved parity.
5. **No gate**: CuPort output never gates a commit. It is a standalone
   instrument for the agent, like parity_gap.

## 7. Slice plan (future work, not committed here)

- M0: this design doc (no code).
- M1: inventory + classification (stage 1-2); output: JSONL inventory +
  classification counts; input: the existing extractor; validation: the
  classifier's `unknown` rate, parity_gap-style self-test.
- M2: C++ generator for scalar-control functions (stage 3A); validation:
  compile + diff against the reference on a small safe subset.
- M3: differential-test harness (stage 4); validation: a mutated reference
  fails its tests; the harness is discriminating.
- M4: CUDA generator for data-parallel functions (stage 3B) for sm_61/70/75.
- M5: hybrid generator (stage 3C) for scalar-setup + parallel-loop functions.
- M6: ledger viewer + audit tool.
- Each M-step has the same RED-evidence discipline as every slice in this repo.

This plan is explicitly a plan; no slice has been built from it yet.

## 8. Risks and honest limits

- **False positives**: the extractor and the classifier are heuristics, not
  a Clang AST. They can mis-extract functions and mis-classify. The
  ledger records `unknown` rather than guessing; CuPort never promotes on
  heuristic evidence alone.
- **Undecidable absence**: like parity_gap, CuPort cannot prove a function is
  missing. It records evidence of presence/absence and leaves the residual
  to a human.
- **Aggregate-parity risk**: a differential test on a small corpus is a
  strong signal but not a proof. CuPort must record the corpus it tested, not
  claim total parity.
- **Cross-arch divergence**: CUDA kernels generated for sm_61 may not match
  sm_75. CuPort generates per-arch candidates and records which were
  verified.
- **License**: SVT-AV1 is BSD 3-Clause Clear (2021, Alliance for Open Media).
  Generated code must retain the copyright/license notice and record
  provenance. CuPort does not invent a new license; it preserves the
  reference's.
- **No fabrication of evidence**: every `verified` row cites the corpus, the
  seed, and the failure list, so an audit can re-run and reconcile.

## 9. Relationship to the agent workflow

The agent workflow is not replaced. CuPort automates the mechanical work
(classification, C++ generation, initial compile, initial parity check); the
agent handles:

- difficult transformations (restructured algorithms, SIMD preservation,
  scalar-control-heavy functions);
- judgment calls on misclassification;
- review of promoted code before it lands in `src/`.

The test system (goldens, ctest, verify_decode4) decides whether the result
is actually correct. CuPort only accelerates the mechanical path.

## 10. One-paragraph summary

CuPort is a separate, non-gate tool under `tools/cuport/` that automates the
mechanical part of porting the pinned SVT-AV1 C reference to CuSV1's C++/CUDA
stack. It classifies each function, generates a candidate implementation,
compiles it, differential-tests it against the original C reference, and
records a ledger with provenance. It never claims parity without a verified
result, never fabricates, and never replaces the agent workflow. Targets:
host C++ (portable) and CUDA generated for Pascal (sm_61), Volta (sm_70) and
Turing (sm_75) where practical. It is a future development project; this
document is its design.
