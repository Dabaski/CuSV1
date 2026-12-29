# CuPort expansion: M4 CUDA candidates, M5 hybrid candidates, M6 audit, pipeline (2026-12-25)

Record doc. Status: **working-tree record, NOT committed** (the owner asked for
the expansion to be generated and documented without applying it to the main
repo). Nothing under `src/` was touched; no function is promoted; no gate runs
were changed.

The CuPort design (see [cuport_design_2026-12-22.md](cuport_design_2026-12-22.md))
named stages M1-M6. When this slice started, the main repo had M1
(`tools/cuport/inventory.ps1`, record
[cuport_m1_2026-12-22.md](cuport_m1_2026-12-22.md)) and M2/M3
(`generate.ps1`, `difftest.ps1`, `ledger.ps1` - committed, their docs were not
updated). The CUDA generator (M4), the hybrid generator (M5) and a ledger audit
tool (M6) were missing. This slice adds them, plus a small parity pipeline, and
runs what they can honestly produce over the pinned SVT-AV1 corpus.

## What was added (all new files are untracked in the working tree)

| File | Role |
|---|---|
| `tools/cuport/gencuda.ps1` | M4: CUDA kernel candidate generator for pure data-parallel functions (single counted loop, no scalar setup). Refuses anything else with a named reason. |
| `tools/cuport/genhybrid.ps1` | M5: hybrid candidate generator: scalar setup re-executed in a host wrapper, per-element loop emitted as a `__global__` kernel; setup locals passed to the kernel. Refuses pure data-parallel bodies (point at M4). |
| `tools/cuport/audit.ps1` | M6: read-only ledger audit. Checks the honesty invariant `verified => live MATCH evidence` (evidence dir exists, verdict MATCH, inputs/ref_out/gen_out all present, corpus_size equals the inputs line count, ref_out and gen_out are byte-identical). Exits 1 on a violation. |
| `tools/cuport/pipeline.ps1` | Orchestrates M2 -> M3 -> ledger -> audit for harness-handleable scalar-control functions, with a signature gate and a result manifest. |

`tools/cuport/ledger.ps1` was extended (uncommitted): it now reads the M4/M5
candidate manifests (`build/cuport/cuda_manifest.jsonl`,
`build/cuport/hybrid_manifest.jsonl`) and fills `target` (`CUDA` / `hybrid`)
and `generated_function` (`<name>_kernel (device) + <name>_host (host wrapper)`)
for staged candidates. A manifest candidate stays `parity_status = untested`:
generation is not verification. Verified C++ rows are never overridden.

## Measured (2026-12-25, this working tree)

### Parity pipeline over scalar-control (the only class the M3 harness can drive)

`tools/cuport/pipeline.ps1 -Class scalar-control -Seed 20261222 -RandomCount 500`

- 33 scalar-control functions have a signature the M3 harness can handle
  (scalar integer/unsigned return and 1..4 scalar integer params);
  1,293 scalar-control functions were skipped by the signature gate and stay
  untested (pointers, structs, floats - not handled by `difftest.ps1`).
- First run: MATCH 15, MISMATCH 0, COMPILE_FAILED 17, other fail 1
  (`REF_EXECUTION_FAILURE` for `count_units_in_tile` under the generic corpus:
  a zero argument divides by zero).
- `count_units_in_tile` was re-verified with its domain constraint
  `-DomainSpecs "1..4095;1..4096" -RandomCount 100` -> MATCH over 116 inputs
  (16 edge rows + 100 seeded). The earlier ledger row for it is restored.
- Final ledger: **2,642 rows; 16 verified, 17 failed, 2,609 untested**.
  scalar-control: 16 verified / 17 failed / 1,293 untested; the other five
  classifications are untouched (all untested).
- Newly verified (7): `fixed_point_scale_to_coarse_point_scale`, `get_q_ctx`,
  `get_tpl_params_level`, `hash_block_size_to_index`, `qbpm_enumerator`,
  `svt_aom_get_denom_idx`, `svt_aom_get_scaled_picture_distance`.
  The 9 previously verified rows are still verified (with
  `count_units_in_tile` restored via its domain spec).
- The 17 failed rows are `COMPILE_FAILED`: the generated candidate does not
  compile because the reference function depends on types/macros/helpers not
  emitted by the M2 generator. This is honest "failed", not "verified".
- `audit.ps1`: honesty invariant OK - every verified row has a live evidence
  dir, MATCH verdict, non-empty corpus, inputs/ref_out/gen_out present,
  corpus_size == inputs line count, and byte-identical outputs.

### CUDA candidate generation (M4)

List: the 158 data-parallel functions with one simple counted loop (the
heuristic filter: exactly one `for`, no `while`, small call surface).
`gencuda.ps1 -Function <n> -Output build/cuport/generated_cuda/<n>.cu -SkipCompile`

- **30 generated**, **128 refused** (named reason), 0 errors.
- Refusal reasons (top): scalar setup lines before the loop (1..20 lines) ->
  "use genhybrid.ps1" (most of them); non-3-clause/empty `for` headers;
  loop step not increment-by-one; loop bound not a literal/simple identifier;
  loop condition operator `>=` / `>`; loop body continue/break/return.
- Every candidate is marked "generated, NOT verified" in its header and lists
  its **UNRESOLVED dependencies** (e.g. `round_shift`, `new_sqrt2`,
  `new_sqrt2_bits` for `svt_av1_fidentity4_c`) that the agent must supply
  from the reference before any parity test.
- The 30 generated .cu candidates are in `build/cuport/generated_cuda/`;
  the manifest (name, status, reason, output) is
  `build/cuport/cuda_manifest.jsonl` (build/ is gitignored).
- Batch run used `-SkipCompile`; the compile check is a prerequisite, not a
  verdict, and (see below) cannot pass on this machine anyway.

### Hybrid candidate generation (M5)

List: 559 data-parallel functions with meaningful scalar setup lines before
the first `for` loop (the M5 shape).
`genhybrid.ps1 -Function <n> -Output build/cuport/generated_hybrid/<n>.cu -SkipCompile`

- First pass: 100 generated, 452 refused, 7 errors (3 signatures with trailing
  comments that the signature parser did not strip; 4 duplicate-name lookups
  for `suffix`).
- After fixing the signature parser (strip `//` and `/* */` comments), adding a
  named refusal for macro-template bodies (`##` token pasting / backslash line
  continuations - not a C function definition), and adding an ambiguous-name
  check: **generated 102 entries, refused 453, not attempted 4**.
  - 2 of the 3 signature-error functions now generate
    (`svt_aom_compute8x4_sad_kernel_c`, `compute8x8_sad_kernel_c`);
    `x4d_c` is refused as a macro template.
  - The 4 `suffix` entries are not attempted: the inventory has 14 records
    named `suffix` (10 scalar-control fft macro templates and 4 data-parallel
    noise-model functions) and name-only lookup cannot disambiguate them.
  - The manifest has 102 generated entries but only 101 distinct `.cu` files:
    `set_txfm_ctx` occurs twice in the data-parallel corpus
    (`Codec/entropy_coding.c:4555` and `Codec/rd_cost.c:1651`); both wrote to
    the same name-keyed output path, so one overwrote the other. The new
    ambiguity check will refuse such names on later runs.
- Top refusal reasons: 2 for-loops (201), 3 for-loops (49), 4 for-loops (30),
  continue/break/return in the loop body (17), empty 3-clause for header (17),
  8 for-loops (12), no scalar setup - pure shape, use gencuda (11), while
  loop (8), and the same unsupported-bound/step/condition reasons as M4.
- Generated candidates re-execute the scalar setup in the host wrapper and
  pass the setup locals the kernel uses (e.g. a derived `bound`) as kernel
  parameters.
- Manifest: `build/cuport/hybrid_manifest.jsonl`.

### Ledger targets after the runs

`ledger.ps1` now reads both candidate manifests:

- target CUDA: 30 rows; target hybrid: 102 rows; target C++: 2,510 rows.
- 132 rows carry a generated_function name; all are `parity_status = untested`
  (a generated candidate is never promoted).
- Verified rows (16) all remain target C++ with live MATCH evidence.
- `audit.ps1`: honesty invariant OK.

### Compile prerequisite: nvcc 12.2 vs the installed MSVC

- CUDA toolkit found at `C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v12.2\bin\nvcc.exe`
  (V12.2.91). Host: MSVC 19.44.35227 (VS 2022 Community). GPU: RTX 3090 (sm_86),
  driver 591.86. The design target archs remain sm_61 / sm_70 / sm_75
  (`-arch=sm_61` is used for the compile check; the candidate comment names
  all three).
- With `-allow-unsupported-compiler`, nvcc 12.2 still fails over the installed
  MSVC STL: `yvals_core.h(902): error STL1002: Unexpected compiler version,
  expected CUDA 12.4 or newer.` The same happens on a minimal one-line CUDA
  file. So the compile prerequisite cannot be completed on this machine; the
  check reports `Attempted=True, Pass=False` honestly (and a deliberately
  broken candidate is also `Pass=False`, so the check is not a rubber stamp).
- For a generated candidate the reported errors are its UNRESOLVED
  dependencies (e.g. `new_sqrt2`, `new_sqrt2_bits`, `round_shift`) - it is
  NOT self-contained, as its header says.
- No CUDA or hybrid candidate is claimed as verified. There is no GPU
  differential harness: the M3 harness only drives simple scalar signatures.

### Self-tests (all green on 2026-12-25)

| Tool | Result |
|---|---|
| `inventory.ps1 -SelfTest` | 12/12 PASS (unchanged) |
| `generate.ps1 -SelfTest` | PASS (unchanged) |
| `difftest.ps1 -SelfTest` | PASS (unchanged) |
| `ledger.ps1 -SelfTest` | PASS (unchanged; 2,642 rows, 16 verified) |
| `gencuda.ps1 -SelfTest` | 6/6 PASS (T1 shape; T2 honest compile report; T3 while refused; T4 setup refused in pure mode; T5 broken candidate not verified; T6 setup local passed as kernel param) |
| `genhybrid.ps1 -SelfTest` | 6/6 PASS (hybrid shape; compile report; while refused; pure body refused; broken candidate; bound param) |
| `audit.ps1 -SelfTest` | 3/3 PASS (genuine row OK; forged verified row caught; MATCH-claim outputs differ caught) |
| `pipeline.ps1 -SelfTest` | 2/2 PASS (signature gate; signature reader) |

## What this is NOT

- Not a main-repo change: nothing was committed or staged. All new tools and
  the ledger edit are in the working tree (untracked / modified), and the
  generated artifacts live under gitignored `build/cuport/`.
- Not a claim of parity for CUDA/hybrid candidates: they are candidates;
  `parity_status` stays untested.
- Not a complete generator: the simple-loop heuristic refuses most of the
  corpus (the 128 CUDA refusals name why; the hybrid list is itself a
  heuristic subset). Extending the pattern matcher is the next slice.
- Not a gate: `audit.ps1` is advisory; it is not in CTest or golden gate.

## How to run

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\gencuda.ps1 -SelfTest
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\genhybrid.ps1 -SelfTest
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\audit.ps1 -SelfTest
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\pipeline.ps1 -SelfTest

# one candidate (refuses with a named reason when the shape does not match)
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\gencuda.ps1 -Function svt_av1_fidentity4_c -Output build\cuport\generated_cuda\svt_av1_fidentity4_c.cu -SkipCompile
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\genhybrid.ps1 -Function <name> -Output build\cuport\generated_hybrid\<name>.cu -SkipCompile

# parity pipeline over harness-handleable scalar-control functions
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\pipeline.ps1 -Class scalar-control -Seed 20261222 -RandomCount 500
# restore one function under its domain constraint
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\pipeline.ps1 -Function count_units_in_tile -Seed 20261222 -RandomCount 100 -DomainSpecs '1..4095;1..4096' -NoLedger

powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\ledger.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\cuport\audit.ps1
```

## Files touched

- added: `tools/cuport/gencuda.ps1`, `tools/cuport/genhybrid.ps1`,
  `tools/cuport/audit.ps1`, `tools/cuport/pipeline.ps1`
- modified: `tools/cuport/ledger.ps1` (candidate manifests -> `target` /
  `generated_function`; `parity_status` untouched)
- added: this record; `docs/index.md` line; pointer note at the top of
  `docs/cuport_design_2026-12-22.md`.
- working-tree artifacts (gitignored): `build/cuport/generated_cuda/` (30 .cu),
  `build/cuport/generated_hybrid/` (101 .cu; 102 manifest entries), manifests,
  `build/cuport/pipeline_scalar_results.jsonl`,
  `build/cuport/pipeline_scalar_run.log`, `build/cuport/ledger.jsonl`,
  `build/cuport/evidence/`.

## Addendum 2026-12-26: needed-reference selection and batch generation

- Added `tools/cuport/needed.ps1`. It reads the unmatched rows emitted by
  `tools/parity_gap.ps1 -Missing -Docs`, keeps functions whose inventory class
  is `scalar-control`, `data-parallel`, `memory-ops` or `unknown`, requires a
  name of at least 5 characters, at least 3 body lines, and no exact
  word-boundary mention anywhere in `src/`, and writes a deterministic target
  list plus a manifest.
  It then invokes the generator for every selected target.
- Modified `tools/cuport/generate.ps1`:
  - batch mode via `-ListFile` with `-OutputDir`, `-ReferenceDir`, `-Manifest`;
  - explicit occurrence selection via `-SourceFile` / `-SourceLine` (needed
    for duplicate names such as `get_ref_obj` and `suffix`);
  - a cached vendor `#define` / enum index built once per process, including
    implicit enum values (for example `PARTITION_SPLIT = 3`), replacing the
    per-macro full-tree scan;
  - candidate/reference format helpers accept an already resolved source
    record so batch generation resolves each target once;
  - `-WithDependencies` / `-DependencyDepth N` emit the target's direct
    reference callees (from the inventory `referenceCallees` graph) before the
    target, with shared macros emitted once and dependencies listed in the
    manifest.
- Measured run:
  - `tools/cuport/generate.ps1 -SelfTest`: `SELFTEST PASS`
  - `tools/cuport/needed.ps1 -SelfTest`: 3/3 PASS
  - `tools/cuport/pipeline.ps1 -SelfTest`: 2/2 PASS
  - `tools/cuport/audit.ps1 -SelfTest`: 3/3 PASS
  - Batch selection (after the parity_gap `svt_av1_`/`av1_` variant update):
    **274 of 274 generated** (182 scalar-control, 66 data-parallel, 13
    memory-ops, 13 unknown), elapsed 28.5 s with dependency bundles.
  - Outputs: `build/cuport/needed/targets.txt`,
    `build/cuport/needed/manifest.jsonl`, 274 reference C files under
    `build/cuport/needed/reference/` (1,647,827 B total), and 274 C++ candidates
    under `build/cuport/needed/generated/` (744,349 B total).
  - Dependency coverage: 121 of 274 reference bundles include direct
    dependencies; 376 direct-callee entries total. Example: `svt_od_ec_enc_init`
    bundles `svt_od_ec_enc_reset`. In the earlier 275-row batch,
    `svt_av1_add_film_grain` bundled `svt_av1_add_film_grain_run` and
    `svt_aom_fgn_copy_rect` before the target (26,071 B); after the wrapper
    landed, `parity_gap` matches it, so it is no longer in this 274-row target set.
  - Validation: all 274 manifest rows are `status = generated`, both files
    exist, and both contain the selected function name. Generated candidates
    are **untested candidates**, not verified parity, and nothing was written
    to `src/`.
  - Borrowed from the generated reference: `svt_av1_add_film_grain`
    (`Codec/enc_dec_process.c:349-415`) landed as
    `l10_filters::grain::addFilmGrain` in `src/l10_filters/grain.h` /
    `grain.cpp`; `golden_grain` (pinned vendor `grainSynthesis.c` + verbatim
    wrapper) verifies it. After this landing `parity_gap` reports 1,929
    matched / 713 unmatched (11 content-evidenced, 122 documented-parked, 580
    unclassified).
