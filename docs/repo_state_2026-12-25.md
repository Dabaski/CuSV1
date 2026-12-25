# Repo working-tree state at 2026-12-25 (record)

Point-in-time record of the uncommitted state left in the working tree,
captured 2026-12-25 before the periodic push. This is a record doc, not a
readable doc; measured values only.

## HEAD

`c9d80abdcf2bc224fb0cf817e518d542faa7149d` (2026-12-25 07:16:25 -0500,
"Docs: stale 1,551/58.7%/1,091 in 2026-12-22 addendum -> fresh 1,618/61.2%/1,024"),
branch `master`, 19 commits ahead of `origin/master` (list: see
`git log --oneline origin/master..master`). The push of these 19 commits was
attempted and FAILED: `fatal: unable to access 'https://github.com/Dabaski/CuSV1.git/':
schannel: AcquireCredentialsHandle failed: SEC_E_NO_CREDENTIALS (0x8009030e) -
No credentials are available in the security package`. The working tree and the
record below were captured after that failed push.

Correction (2026-12-25, this record): the sandbox was later raised to full
access; `git push origin master` then succeeded, publishing the doc commit
`a05f50e` (this record). `origin/master` is at `a05f50e` (2026-12-25) as of
this correction. The uncommitted-change list below was captured at the
failed-push moment and still describes the tree.

## Modified tracked files (not committed)

- `AGENTS.md` - 3913 changed lines (`git diff --stat`), uncommitted at capture
  time. Contents are the analyst's own edits (the AGENTS.md condensation).
- `src/l19_encoder/forced_inter_driver.cpp` - 112 changed lines, uncommitted at
  capture time. This is the unrelated dirty file already named in AGENTS.md
  (2026-12-22 note). The diff replaces the two-pass CDEF/restoration emission
  for P frames (pass 1 scratch + pass 2 re-emit) with a single unfiltered
  `pipeline::encodeFrameInterQ` call (the "CDEF-4d R9b descoped (2026-12-22)"
  comment block). Per the in-diff rationale, restoration is keyframe-only for
  this slice; P frames use the unfiltered walk + a restoration-free header.
  This is a named P-frame deviation, not a landed feature.

  Combined `git diff --shortstat` at capture: 2 files changed, 712 insertions(+),
  3313 deletions(-).

## Untracked scratch / odd files (not committed)

- `16` - 52,036 B
- `Hello.txt` - 15,189 B
- `err_l6.txt` - 0 B
- `filler_audit_2026-12-10.md` - 7,092 B
- `out2.txt` - 0 B
- `out_l6.txt` - 0 B
- `out_l6_full.txt` - 0 B
- `review_bundle.zip` - 4,569,629 B
- `announcement/` (directory) containing:
  - `CuSV1_Announcement.pptx` - 57,154 B
  - `cuvs1_announcement.deckcraft` - 7,967 B
  - `recording_script.md` - 5,512 B
  - `renders/` - 16 PNG files (slide1.png through slide16.png), 1,435,643 B total

## Rule

The periodic push records this state here and pushes only committed history.
The modified files and the untracked scratch files above are deliberately
NOT committed or pushed by the push routine. To commit real changes, a human
must first review and commit them.

The push of the 19 ahead commits FAILED with the schannel SEC_E_NO_CREDENTIALS
error at capture time. After the sandbox was raised to full access, the push
succeeded (`a05f50e` and the 19 ahead commits are on origin/master as of this
correction). The doc commit made after this record is committed and pushed only
if the push succeeds - and it did.
