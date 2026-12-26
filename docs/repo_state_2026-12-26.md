# Repo working-tree state at 2026-12-26 (record)

Point-in-time record of the uncommitted state left in the working tree,
captured 2026-12-26 before the periodic push. This is a record doc, not a
readable doc; measured values only.

## HEAD

`27c58e58bd87e1fa73774f5625fc731b13364181` (2026-12-25 18:07:16 -0500,
"restore low-delay P loop restoration and carried CDF"), branch `master`.
The push of the committed work not on origin (20 commits: `7befca8` ASan pass
through `27c58e5`) was attempted and succeeded: `9434e3c..27c58e5  master -> master`.

## Modified tracked files (not committed)

54 modified tracked files (`git status --short`: 54 lines of ` M`), per
`git diff --shortstat`: 54 files changed, 2028 insertions(+), 3411 deletions(-).
This is a heavily dirty tree; contents are the analyst's own WIP plus the
l19 P-frame restoration work. Named highlights:

- `AGENTS.md` - 3913 changed lines (uncommitted; the AGENTS.md condensation).
- 9 modified `src/l8_bitstream/tests/goldens/*.raw` and 9 modified
  `src/l8_bitstream/tests/goldens/*.obu` (binary; measured as size-change only:
  each listed file is a `Bin` change, no content diff).
- `src/l17_inter/warped_motion.{cpp,h}` + test, `src/l3_transforms` (transform.h
  + cpp, CMakeLists.txt, two test files), `src/l6_pipeline/tests/test_p2_15_ii.cpp`,
  `src/l19_encoder/tests/*` (four files) - feature WIP.
- `tools/golden_gen` (expected_a3w.txt, expected_rdo.txt, main_a3w.c,
  main_rdo.c, svt_a3w_gen.c, extract_a3w.ps1, CMakeLists.txt, README.md),
  `tools/cuport/{generate.ps1, ledger.ps1}`, `tools/fuzz_configs.ps1`,
  `tools/td0_ladder.ps1`, `tools/conformance_matrix.ps1` - WIP.
- `docs/conformance_matrix_2026-12-18.md`, `docs/cuport_design_2026-12-22.md`,
  `docs/development.md`, `docs/emission.md`,
  `docs/ffmpeg_phase0_toolchain_license.md`, `docs/index.md`,
  `docs/project_status.md`, `docs/provenance.md`, `docs/todo.md` - WIP doc edits.
- Notable: the working-tree `docs/index.md` also carries an uncommitted line
  for `docs/cuport_expansion_2026-12-25.md` (untracked) and a description
  update to two other rows; these are the analyst's WIP edits, left uncommitted.

## Untracked scratch / odd files (not committed)

Top-level files and directories (28 entries):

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
- `docs/cuport_expansion_2026-12-25.md` - 14,450 B (untracked record doc,
  referenced by the dirty docs/index.md)
- `src/l3_transforms/tests/test_fdct32_n2_ref.cpp` - 1,769 B
- `tools/cuport/audit.ps1` - 12,073 B
- `tools/cuport/gencuda.ps1` - 34,280 B
- `tools/cuport/genhybrid.ps1` - 34,792 B
- `tools/cuport/needed.ps1` - 10,467 B
- `tools/cuport/pipeline.ps1` - 10,014 B
- `tools/golden_gen/expected_fdct32_n2.txt` - 780 B
- `tools/golden_gen/fdct32_n2_alternatename.rsp` - 6,959 B
- `tools/golden_gen/fdct32_n2_stubs.c` - 75 B
- `tools/golden_gen/main_fdct32_n2.c` - 1,242 B

## Rule

The periodic push records this state here and pushes only committed history.
The modified files and the untracked scratch files above are deliberately
NOT committed or pushed by the push routine. To commit real changes, a human
must first review and commit them. The working-tree `docs/index.md` WIP
(cuport_expansion line, two row descriptions) is also left unstaged; the new
record is committed with only its own index line added via `git apply --cached`.
