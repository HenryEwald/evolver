<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 8 (2026-11-25). qa-pairwise joined the regression batch; scale
1.25 run triaged: 5 harness fixes, one real defect fixed (QA-021).

## Where things stand
- build-qa-gui exe = session 8 code (afc68c4a). build-qa-snap still holds
  the 19584f57 exe; refresh it before a full batch.
- qa-pairwise is in regression-routes.txt and the `$serial` list; under
  regressions.ps1 it runs the scale-1 cases (PASS 7/7, 262 cases, 767 s).
- Scale 1.25 (124 cases): first run 15 FAIL (build-qa-gui/pw125), all
  fixed or harness. Full rerun build-qa-gui/pw125z: 122/124 PASS; new
  FAILs PW-evolve-027 "menu Evolve did not open" and PW-selection-008
  "menu Window did not open". Both passed in the first 1.25 run, so they
  may be focus flakes; not yet rerun.

## Next
1. Rerun PW-evolve-027 and PW-selection-008 with their preceding cases
   (pairwise.tsv order). Flake: record the retry; real: QA-022. Then set
   the PW-* rows to "PASS at 1, 1.25".
2. Run pairwise scales 1.5 and 2 (`pairwise.ps1 -Scales 1.5 -Out
   build-qa-gui/pw150`, one scale per background run). Expect more
   Editor height FAILs at 1.5: 1366x768 at 150% is 911x512 logical, and
   the Editor activity bar alone needs 211 px; decide (ledger decision) the
   smallest logical window the campaign supports before fixing. Resize
   FAILs now log the Editor splitter minimums in checks.txt ("resize ...").
3. QA-006: run `explore.ps1 -Scales 1 -Sizes 1600x960 -Workspaces 0
   -Themes 1 -Presentations studio`; the overflow finding names the widest
   Inspector page widget. Note: Shell::renderState already tames the rows
   (ResponsiveState destructor), so the session-7 guess is likely wrong;
   recent explore runs show "no overflow findings (0)", so first confirm
   the defect still reproduces; close it if not.
4. QA-009 real-window confirmation (explore.ps1 -Scales 1.5 -Sizes
   1024x640 -Workspaces 2 -Themes 0 -Presentations studio; visual-fixes).
5. QA-012 triage with junctions repointed at build-qa-230 (ledger QA-012
   row). Then Phase 4 screenshot review and a full batch on a fresh snap.

## Open defects (top by severity)
- QA-006 S3 Inspector page wider than viewport (recheck; may be gone).
- QA-009 real-window confirmation pending.
- QA-010, QA-013, QA-014, QA-015 engine-2.70 (record only).
- QA-011, QA-012 engine-2.70 groups (QA-012 triage partly done).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
- Python edits through Bash heredocs lose backslashes: write `chr(92)` for
  a backslash in C++ text (bit again this session).
- pairwise.ps1 deletes its -Out scale dir first: use a new -Out per run.
- Single cases: `pairwise.ps1 -Scales 1.25 -Cases PW-x-nnn,... -Out <dir>`.
  Case order matters (state carries over: a "none" model case leaves the
  engine at the datafile prompt for the next case).
- Console replies to an engine prompt are never added to the console
  history (shellconsole.cpp submitConsoleLine); that is by design.
- The Editor panels are not QDockWidgets; History and Console docks still
  dock below the Editor and take its height.
- Engine-2.70 triage shortcut: grep the engine diagnostic text in
  `git show main:src/<file>.c`; if 2.30c lacks it, it is 2.70a behavior.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`.

## Warnings
- Soft wind-down came at 55% context again; keep tool output short.
- Do not build or relink while a pairwise or serial route runs.
- Do not fix QA-010..015 here (charter migration rule).
