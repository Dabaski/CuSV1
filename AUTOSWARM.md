# AUTOSWARM runbook - the judge/child loop for this repo

This is the OPS layer. AGENTS.md is the constitution (TDD discipline,
commit rules, citation rules); docs/todo.md section A0 is the live plan;
this file is how a new agent drives the swarm. Everything below was
measured on this machine - re-verify before trusting, per the repo's own
citation rule.

## What AutoSwarm is here

AutoSwarm (github.com/HKUDS/AutoSwarm) coordinates local agent CLIs. This
repo uses ONE collaborator: the `opencode` CLI, driven with the model
`openrouter/z-ai/glm-5.3-flash` (the user's instruction: "if you need a
model use glm 5.3 flash"). The user is the boss; the agent driving the
swarm is "the judge": it writes briefs, dispatches children, approves
their permission requests, and INDEPENDENTLY VERIFIES every landing
before accepting it.

## Installation state (re-verify, then trust)

- Package: autoswarm 2.0.0.dev0, installed from the checkout
  `C:\Users\Dabaski\AutoSwarm` (a clone of the official repo) via
  `uv tool install --force .` - rerun that from the checkout to update.
- Executable: `C:\Users\Dabaski\AppData\Roaming\io.github.logiclyra.opencodeclassic\sidecar\bin\autoswarm.exe`
  NOT on PATH by default. Every invocation needs:
  `$env:PATH = "C:\Users\Dabaski\AppData\Roaming\io.github.logiclyra.opencodeclassic\sidecar\bin;$env:PATH"`
- Skill + plugin installed for the opencode host under
  `...sidecar\config\opencode\{skills,plugins}\autoswarm` (restart the
  opencode desktop app after install to bind the plugin).
- AutoSwarm home: `C:\Users\Dabaski\AppData\Local\autoswarm`
  ({agents, calls, oc-data, session-locks}; config.json there points the
  opencode provider at the wrapper below).
- Child auth: `...\autoswarm\oc-data\auth.json` (openrouter).

## THE WRAPPER IS LOAD-BEARING - do not bypass it

`...\autoswarm\opencode-clean.cmd` is what config.json invokes instead of
the raw CLI. Why (both defects measured, not guessed):
1. The opencode DESKTOP app exports XDG_DATA_HOME / XDG_CONFIG_HOME /
   OPENCODE_* pointing at its own sidecar dirs. A child CLI inheriting
   them opens the app's LIVE opencode.db, fails its data migrations
   (DrizzleError), and every POST /session returns HTTP 500. The wrapper
   clears the inherited vars.
2. The CLI's own historical DB predates this CLI version and fails
   message inserts (NOT NULL constraint failed: session_message.seq), so
   the wrapper points XDG_DATA_HOME at a dedicated child data dir
   (`...\autoswarm\oc-data`) seeded once with the user's auth.json.
A raw CLI call produced 500s and empty sessions; through the wrapper the
doctor probe verified end-to-end. If sessions start failing with HTTP
500 or schema errors, check this file first.

## Launching a child (the established pattern)

1. Write the brief to a file OUTSIDE the repo:
   `%TEMP%\opencode\autoswarm\<name>_brief.txt` (ASCII only). A brief is
   a task order: the WHY, the verified anchors (file:line YOU have read),
   the hard rules, and the deliverable. See the brief-writing rules below.
2. Launch:
   `$env:PATH = "...sidecar\bin;$env:PATH"`
   `autoswarm run --agent opencode --model openrouter/z-ai/glm-5.3-flash`
   `  --name <name> --background --input <brief-path>`
   (add `--cwd <repo>` if the shell is not already in the repo).
   It returns a call_id. Save it.
3. The child may pause on a PERMISSION request (usually
   `external_directory` for `%TEMP%\*`, surfaced by `receive` as
   `approval_required` with a request_id). Approve session-scoped:
   `autoswarm approve <CALL_ID> <APPROVAL_ID> --scope session`
4. Poll for results (NON-BLOCKING):
   `autoswarm receive <CALL_ID>` - returns empty until the child's turn
   completes. `wait --any` also exists but BLOCKS indefinitely with no
   output; do not use it interactively.
5. If a child dies mid-turn with `finish_reason: length` (the model's
   output limit), RESUME - do not restart: the native session keeps its
   context.
   `autoswarm resume <CALL_ID> --background --input <nudge-file>`
   The nudge says: continue, keep replies to ONE line, write findings to
   a worklog file, work in small turns.
6. `autoswarm cancel <CALL_ID>` stops a child; it does NOT revert the
   tree - the child's uncommitted work stays in the working directory.
   `autoswarm inspect <CALL_ID>` shows state; `autoswarm calls` lists
   everything (the JSON is large - pipe it to a file and read it).

## The record quirk that matters

A completed call's `content` field is sometimes EMPTY even when the work
succeeded and committed. The durable evidence is never the record text:
it is the GIT COMMIT (message carries RED evidence + measured values),
the child's worklog file, and your own re-measurement. Judge from those.

## The judge loop (never accept a child's word)

For every landed slice, re-measure yourself:
- `git show --stat <HASH>` + read the full commit message (RED evidence
  and measured values live in the MESSAGE, not the tree - AGENTS.md rule).
- `ctest --test-dir build -C Release` - the FULL suite, ~261-273 s,
  10 targets, all must pass.
- The GATE per AGENTS.md's documented procedure (the CR-strip redirect).
  A raw `cmd /c "... > out.txt"` redirect measures 885,272 B because the
  CRT writes CRLF; committed + 421 = line count is the tell. The
  documented PowerShell procedure (capture, Out-String, strip CR, write
  UTF8-no-BOM, Compare-Object) must report byte-identity, diff 0.
- `tools/coverage.ps1` (the progress metric; +1.0 point = 1,577
  non-blank reference lines), `tools/cite_check.ps1` (0 out-of-range
  required), `tools/doc_audit.ps1 -SelfTest` (4/4 PASS).
- If the child named a mutation log, spot-check one mutation yourself
  when cheap; if it flagged gaps outside its partition, route them to
  the next docs pass.

## Concurrency: why ONE src-writer at a time

All children share ONE working tree and ONE build directory. Two
constraints make concurrent writers unsafe today:
1. TDD means the tree is INTENTIONALLY broken (RED compile failures)
   most of the time - a second child's build then fails on the first
   child's half-done code, even from a separate build directory, because
   the SOURCE tree is shared.
2. Commits race on HEAD.
So: exactly ONE child may write src/ at a time. Docs-partition children
(AGENTS.md / docs / README) run in parallel safely (disjoint files).
Read-only scouts run in parallel freely - they are the pipeline: while
one writer lands slices, scouts produce the derivation tables, test
plans, and fixture sketches for the next slices, so the writer never
starves.

Scale-up pattern, documented for when it is needed: give each writer its
own `git worktree` (`git worktree add ..\<name> -b <branch>`), its own
build directory, and its own branch; commits land on the branch, the
judge merges to master serially and re-verifies the suite + GATE after
each merge. The known conflict points are analysis.h appends and the
CMakeLists.txt test-file line - both trivial, resolved at merge time.
This was NOT needed so far; the scout pipeline kept one writer fed.

## Brief-writing rules (paid for in blood across this arc)

- A BRIEF IS NOT A SOURCE. Every figure you hand a child must be
  re-derivable from the working directory. Briefs in this arc carried a
  wrong file:line anchor (twice), a wrong expected value (twice), and a
  wrong percentage digit (once) - the children caught all of them by
  measuring. Keep that standard; demand the child re-derive, never
  transcribe.
- Name the kill branch / falsifier BEFORE the work, and demand mutation
  checks for any assertion that passes on first build (an assertion
  whose failure you have not demonstrated may be vacuous).
- Small turns: one large multi-part brief hit the model's output limit
  mid-turn twice. Split work; file-based reporting; one-line replies.
- The child's partition is the whole world: if it finds a defect outside
  its brief, it reports, it does not fix. Route the finding yourself.
- Never let a child leave scratch files in the repo root; worklogs live
  in %TEMP%\opencode\autoswarm\.

## Known failure modes (all measured in this arc)

- PowerShell `1>` redirect writes UTF-16LE: the gate "fails" on a
  passing tree and the intuitive fix corrupts the golden. Use the
  documented procedure (AGENTS.md).
- `Set-Content -Encoding utf8` in PowerShell 5.1 writes a BOM: it
  corrupted a commit message once (repaired by message-only amend).
  Use `[IO.File]::WriteAllText(..., UTF8Encoding($false))` or -m.
- A `/WX` build failure leaves the STALE binary in place: a mutation
  "capture" can measure nothing. Rebuild-verify after every revert.
- Linear test fixtures make different transforms bit-identical (a
  linear field averages exactly): use non-linear data, and re-run every
  mutation against the FINAL fixture set.
- The Edit tool matches content and ignores indentation: when two
  identical-looking lines exist at different depths, context-pin the
  edit or the mutation hits the wrong site.
- A single tool call that emits a large file (a 300-800 line Write)
  exhausts the turn budget and kills the child with
  `finish_reason: length` (measured three deaths on one slice). The
  fix is explicit in the child's brief: every file is built from many
  small appends, ~120 lines max per tool call, and the brief says so
  up front for code-heavy slices.
- Git worktree + shared build: never point two children at one build
  directory.

## What the children work on

- The live plan: docs/todo.md section A0 (the AN-series decomposition,
  22 slices) and sections 1-9 (the production roadmap). Section A0's
  register is updated IN-COMMIT by every slice (the arc's rule: a fix
  whose registration is deferred is a red register).
- The progress metric: tools/coverage.ps1 over the pinned reference's
  portable-C surface (the denominator and its exclusions are defined in
  AGENTS.md's completion-metric section; re-run the tool, never quote a
  hand-typed percentage).
- Conformance is settled by REAL DECODERS only (ffmpeg with -c:v
  libaom-av1 / libdav1d), never by internal writer/reader agreement -
  the TD-series lesson, see docs/todo.md's lesson register.
