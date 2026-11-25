<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 9 (2026-11-25). 1.25 flakes cleared; pairwise scale 1.5 run;
supported-minimum decision; QA-022 fixed; QA-023 found.

## Where things stand
- build-qa-gui exe = session 9 code (4b587a04). build-qa-snap still holds
  the 19584f57 exe; refresh it before a full batch.
- PW-* rows: PASS at scales 1 and 1.25.
- Scale 1.5 (109 cases, build-qa-gui/pw150): 104 PASS. Rerun after QA-022
  (build-qa-gui/pw150r, 13 cases with predecessors): PW-docks-024 now
  PASS; still FAIL: PW-mesh-003 and PW-docks-003 (683x427, below the
  supported minimum), PW-preferences-011 (853x480, below minimum,
  Preferences in the menu-bar extension), PW-docks-019 (QA-023, real).
- Ledger decision (s9): smallest supported logical window 900x500.
  Below it, window growth and menus in the extension are not defects.
  qa-pairwise does not encode this yet.

## Next
1. QA-023: Design at 911x512, Ctrl+L Console grows 512 -> 517. Lower
   Viewport minimum height (gui/viewport.cpp:46 setMinimumSize(240,180)),
   e.g. 150; add a failing check first (ide-editor style check, or a
   Design check in an existing design-layout route at 911x512 with the
   Console dock shown); rerun PW-docks-011,013,019 at 1.5, viewport and
   design-layout routes.
2. Encode the 900x500 decision in verify_qapairwise.cpp: when the
   requested logical size is below 900x500, report window growth and
   "menu X did not open"/"not shown in the menu bar" as a note
   ("below supported minimum"), not FAIL; keep every other check. Explain
   in the commit. Then rerun the 1.5 FAIL cases and set PW-* rows
   "PASS at 1, 1.25, 1.5".
3. Pairwise scale 2 (`pairwise.ps1 -Scales 2 -Out build-qa-gui/pw200`,
   background, about 20 min). Most scale-2 sizes are below 900x500.
4. QA-006 recheck (explore.ps1 -Scales 1 -Sizes 1600x960 -Workspaces 0
   -Themes 1 -Presentations studio); old explore-s2 showed "no overflow
   findings (0)"; close it if it does not reproduce.
5. QA-009 real-window confirmation; QA-012 triage (junctions to
   build-qa-230); then a full batch on a fresh snap and Phase 4 review.

## Open defects (top by severity)
- QA-023 S3 Design + Console at 911x512 grows the window.
- QA-006 S3 Inspector page wider than viewport (recheck; may be gone).
- QA-009 real-window confirmation pending.
- QA-010, QA-013, QA-014, QA-015 engine-2.70 (record only).
- QA-011, QA-012 engine-2.70 groups (QA-012 triage partly done).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
  pairwise.ps1 does not use them (it passes build-qa-native engine).
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
  Check `$LASTEXITCODE`: a failed build silently leaves the old exe.
- Python edits through Bash heredocs lose backslashes: write `chr(92)`.
- pairwise.ps1 deletes its -Out scale dir first: use a new -Out per run.
- Single cases: `pairwise.ps1 -Scales 1.5 -Cases PW-x-nnn,... -Out <dir>`.
  Include the 2 preceding same-scale cases (state carries over).
- In the Editor, the Console dock is empty (Editor borrows its widget);
  since QA-022 showing it redirects to the Editor Console tab.
- After hiding/showing docks, wait ~50 ms before resize() in a route, or
  the old layout minimum clamps the resize.
- Logical window = charter size / QT_SCALE_FACTOR in qa-pairwise.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`.
- Engine-2.70 triage: grep the diagnostic in `git show main:src/<file>.c`.

## Warnings
- Soft wind-down came from five-hour usage (88%) at 43% context.
- Do not build or relink while a pairwise or serial route runs.
- Do not fix QA-010..015 here (charter migration rule).
