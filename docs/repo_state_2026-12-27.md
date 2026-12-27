# Repo working-tree state at 2026-12-27 (record)

Point-in-time record of the uncommitted state left in the working tree,
captured 2026-12-27 before the periodic push. This is a record doc, not a
readable doc; measured values only.

## HEAD

`3423109b402692a0a22b42b986ec1db52228bb6d` (2026-12-27 10:35:33 -0500,
"Docs: refresh 2026-12-27 record (HEAD b415fe8, 3095/3458, 37 untracked entries)"),
branch `master`. The branch is up to date with `origin/master`
(`git log origin/master..master` is empty); nothing new was pushed in this
round.

Original capture (2026-12-27 ~08:00, HEAD `abf4171`): 69 modified tracked
files, `git diff --shortstat` 69 files changed, 2905 insertions(+),
3457 deletions(-). Updated 2026-12-27 ~10:40 with the working tree re-measured:
HEAD `b415fe8`, 69 files changed, 3095 insertions(+), 3458 deletions(-).
Updated 2026-12-27 ~11:00 (this round): HEAD `3423109`, 69 files changed,
3122 insertions(+), 3458 deletions(-).

## Modified tracked files (not committed)

69 modified tracked files (`git status --short`: 69 lines of ` M`), per
`git diff --shortstat` (re-measured 2026-12-27 ~11:00): 69 files changed,
3122 insertions(+), 3458 deletions(-).
This is a heavily dirty tree; contents are the analyst's own WIP. Named
highlights (no per-file diff sizes, deliberately - see the shortstat line):

- `AGENTS.md` (uncommitted; the condensation).
- 12 modified doc files (`docs/conformance_matrix_2026-12-18.md`,
  `docs/cuport_design_2026-12-22.md`, `docs/development.md`, `docs/emission.md`,
  `docs/ffmpeg_integration.md`, `docs/ffmpeg_phase0_toolchain_license.md`,
  `docs/index.md`, `docs/layers.md`, `docs/parity_gap_tool.md`,
  `docs/project_status.md`, `docs/provenance.md`, `docs/todo.md`). Note: the
  working-tree `docs/index.md` carries the analyst's uncommitted
  cuport_expansion line and two row-description updates (cuport_design,
  ffmpeg_phase0); left unstaged.
- `src/l10_filters/grain.{cpp,h}` + test (grain WIP).
- `src/l17_inter/enc_prediction.{cpp,h}` + test, `src/l17_inter/warped_motion.{cpp,h}`
  + test (uncommitted warped/enc-prediction work).
- `src/l20_api/av1_gpu_enc.cpp` + `include/cusv1/av1_gpu_enc.h`.
- `src/l3_transforms` (transform.{h,cpp}, CMakeLists.txt, two tests).
- `src/l6_pipeline/tests/test_p2_15_ii.cpp`.
- 9 modified `src/l8_bitstream/tests/goldens/*.raw` and 9 modified
  `src/l8_bitstream/tests/goldens/*.obu` (binary; measured as size-change only:
  each listed file is a `Bin` change, no content diff).
- `tools/golden_gen` (expected_a3w.txt, expected_rdo.txt, main_a3w.c,
  main_rdo.c, svt_a3w_gen.c, extract_a3w.ps1, a3w_shims.h, CMakeLists.txt,
  README.md), `tools/cuport/{generate.ps1, ledger.ps1}`, `tools/fuzz_configs.ps1`,
  `tools/td0_ladder.ps1`, `tools/parity_gap.ps1`, `tools/conformance_matrix.ps1`,
  `tools/cli/CMakeLists.txt`, `tools/cli/tests/test_cli.cpp` - WIP.

## Untracked scratch / odd files (not committed)

Top-level files and directories (37 entries; updated 2026-12-27 ~10:40):

- `16` - 52,036 B
- `Hello.txt` - 15,189 B
- `checksums.sha256` - 5,696 B
- `err_l6.txt` - 0 B
- `out.txt` - 920,805 B
- `out2.txt` - 0 B
- `out_l6.txt` - 0 B
- `out_l6_full.txt` - 0 B
- `filler_audit_2026-12-10.md` - 7,092 B
- `review_bundle.zip` - 4,569,629 B
- `vc140.pdb` - 151,552 B
- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1.zip` - 138,346,270 B
- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-shared-7.1.zip` - 62,024,053 B
- `_tmp_rest/` - 359,421,473 B (directory)
- `announcement/` - 1,506,276 B (directory; pptx + deckcraft + recording_script.md
  + 16 render PNGs, as in the 2026-12-25 record)
- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-7.1/` - 335,327,403 B (directory)
- `ffmpeg-n7.1.4-7-gadcf20da26-win64-lgpl-shared-7.1/` - 153,549,203 B (directory)
- `docs/cuport_expansion_2026-12-25.md` - 15,655 B (untracked record doc,
  referenced by the dirty docs/index.md)
- `docs/fate_validation_matrix_2026-12-27.md` - 21,956 B (untracked record doc)
- `docs/multi_arch_gpu_upgrade_2026-12-27.md` - 37,781 B (untracked record doc)
- `src/l3_transforms/tests/test_fdct32_n2_ref.cpp` - 1,769 B
- `tools/cli/tests/ffmpeg_hwctx_test.cpp` - 3,336 B
- `tools/cuport/audit.ps1` - 12,073 B
- `tools/cuport/gencuda.ps1` - 34,280 B
- `tools/cuport/genhybrid.ps1` - 34,792 B
- `tools/cuport/needed.ps1` - 10,467 B
- `tools/cuport/pipeline.ps1` - 10,014 B
- `tools/golden_gen/expected_fdct32_n2.txt` - 780 B
- `tools/golden_gen/fdct32_n2_alternatename.rsp` - 6,959 B
- `tools/golden_gen/fdct32_n2_stubs.c` - 75 B
- `tools/golden_gen/main_fdct32_n2.c` - 1,242 B
- `tools/golden_gen/expected_grain.txt` - 42 B
- `tools/golden_gen/grain_ref_shim.c` - 321 B
- `tools/golden_gen/grain_wrapper_ref.c` - 2,729 B
- `tools/golden_gen/main_grain.c` - 2,624 B
- `tools/fate/` - 32,775 B (directory; `fate_matrix.json` 17,408 B, `run_fate_matrix.ps1` 15,367 B)
- `tools/ffmpeg_plugin/` - 18,321 B (directory; `av1_gpuenc.c` 12,482 B, `README.md` 5,839 B)

## Rule

The periodic push records this state here and pushes only committed history.
The modified files and the untracked scratch files above are deliberately
NOT committed or pushed by the push routine. To commit real changes, a human
must first review and commit them. The working-tree `docs/index.md` WIP
(cuport_expansion line, two row descriptions) is also left unstaged; the new
record is committed with only its own index line added via `git apply --cached`.
