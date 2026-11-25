<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 6 (2026-11-25). qa-pairwise debugged and run at scale 1 (part);
QA-016/017 fixed, QA-015 triaged, QA-018 found.

## Where things stand
- build-qa-gui exe = 656546c3 code (QA-016/017 + harness fixes). build-qa-snap
  still holds the 19584f57 exe; refresh it before a batch.
- qa-pairwise works: about 3.5 s per case, scale 1 (262 cases) about 15 min.
  Latest scale-1 results: build-qa-gui/pw2 (evolve, mesh, view, console all
  PASS; editor 9 FAIL = QA-018). Families file, selection, design, docks,
  preferences, dialogs, analysis last ran in pw1 BEFORE the harness fixes
  (pw1 hung at PW-design-006 on the Unsaved changes question, now fixed).
- QA-015 is engine-2.70 (2.70a-only "hits more constraints" diagnostic).

## Next
1. Fix QA-018 (S2): EditorWorkspace::refreshRunButtons
   (gui/ide/editorworkspace.cpp ~2197) disables only Apply/Run proc/Run
   sel. with no document. Disable the document buttons (save, save_all?,
   undo, redo, format, renumber, comment, find, replace, snippet,
   constraint, quantity, elements, validate) when currentIndex()<0, tooltip
   "no document". Failing first: pw2 PW-editor-001 etc. Rerun
   `pairwise.ps1 -Scales 1 -Families editor -Out build-qa-gui/pwE` and the
   ide-editor route; update ledger PW-editor row.
2. Run pairwise scale 1 for the remaining families:
   `pairwise.ps1 -Scales 1 -Families file,selection,design,docks,preferences,dialogs,analysis -Out build-qa-gui/pw3`
   (run in background; serial, nothing else focus-related at the same time).
   Fix harness FAILs first, then record real defects. Then scales 1.25,
   1.5, 2 (about 110-125 cases each). Fill PW-* matrix rows.
3. Add qa-pairwise to regression-routes.txt and the $serial list in
   regressions.ps1 once all scale-1 families pass (route runs the scale-1
   cases when QT_SCALE_FACTOR is unset).
4. QA-009 real-window confirmation and QA-006 recheck (explore.ps1
   -Scales 1.5 -Sizes 1024x640 -Workspaces 2 -Themes 0 -Presentations
   studio; visual-fixes serial).
5. QA-012 triage with junctions repointed at build-qa-230 (steps in the
   ledger QA-012 row). Then Phase 4 screenshot review and a full batch on
   a refreshed snap.

## Open defects (top by severity)
- QA-018 S2 Editor ribbon buttons enabled with no document.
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
- pairwise.ps1 deletes its -Out scale dir first: never leave a Bash cwd
  inside it (Remove-Item fails "used by another process"); use a new -Out.
- Single cases: `pairwise.ps1 -Scales 1 -Cases PW-x-nnn,... -Out <dir>`.
  Case order matters (state carries over); reproduce with the preceding
  cases.
- A hung route: `planning/gui-qa/tools/windows.ps1` lists the window titles
  of every evolver-gui process (shows the modal it waits on).
- Crash backtrace: run the exe under `C:/Qt/Tools/mingw1310_64/bin/gdb.exe
  -batch -ex run -ex bt --args ...` with the env vars pairwise.ps1 sets
  (Release build: function names only).
- Engine-2.70 triage shortcut: grep the engine diagnostic text in
  `git show main:src/<file>.c`; if 2.30c lacks it, it is 2.70a behavior.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`.

## Warnings
- Soft wind-down came at 55% context again; keep route output short.
- Do not build or relink while a pairwise or serial route runs.
- Do not fix QA-010..015 here (charter migration rule).
