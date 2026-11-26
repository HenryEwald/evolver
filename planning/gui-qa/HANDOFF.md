<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 10 (2026-11-26). QA-023, QA-024, QA-025 fixed; qa-pairwise
encodes the 900x500 minimum; s9 mojibake in verify_ideeditor.cpp fixed.

## Where things stand
- build-qa-gui exe = session 10 code (5328518e). build-qa-gui was
  reconfigured (new icon file; the icon list is a configure-time glob).
  build-qa-snap still holds the 19584f57 exe; refresh it before a full batch.
- PW-* rows: PASS at scales 1 and 1.25. Scale 1.5: every earlier FAIL now
  PASS in subset reruns (pw150s10, pw150min), but no full 1.5 run since
  QA-023/024 and the below-minimum notes. Do not mark the rows "PASS at
  1.5" until a full run passes.
- Design layout changed (QA-024): in a short viewport the HUD goes compact,
  the Browser folds by height and unfolds when room returns, the start card
  goes compact or hides. design-layout, design-workspace, design-start,
  viewport, ide-editor, layout, qa-inventory PASS; gui-unit PASS.

## Next
1. Full pairwise scale 1.5 (`pairwise.ps1 -Scales 1.5 -Out
   build-qa-gui/pw150b`, background, about 15 min). If all PASS (notes
   allowed), set the PW-* matrix rows to "PASS at 1, 1.25, 1.5".
2. Pairwise scale 2 (`-Scales 2 -Out build-qa-gui/pw200`, about 20 min).
   Most scale-2 sizes are below 900x500, so expect notes.
3. Rerun pairwise scale 1 and 1.25 for the design and docks families
   (QA-024 changed Design overlay behavior), and the qa-explore route.
4. QA-006 recheck (explore.ps1 -Scales 1 -Sizes 1600x960 -Workspaces 0
   -Themes 1 -Presentations studio); close it if it does not reproduce.
5. QA-009 real-window confirmation; QA-012 triage (junctions to
   build-qa-230); then a full batch on a fresh snap and Phase 4 review.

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
  Check `$LASTEXITCODE`. A new icon or resource file needs `cmake build-qa-gui` first.
- Run scripts as `powershell -NoProfile -Command "& <script> ..."`;
  `-File` with comma lists passes them as one route name.
- Edit files with Python reading/writing bytes and keeping CRLF; never
  rewrite a source through a PowerShell pipe (adds a BOM and mojibake).
  In Bash heredocs write backslashes as `chr(92)`.
- pairwise.ps1 deletes its -Out scale dir first: use a new -Out per run.
  Single cases: `-Cases PW-x-nnn,...`; include the 2 preceding cases.
- qa-pairwise below 900x500: growth and folded menus are a NOTE (decision 9).
- qa-explore always reports 2 warning + 1 size finding for 1920x1080 and
  2560x1440 (display limit, ledger decision 3); not a regression.
- Focus-only FAILs (design-layout Esc checks) need one rerun (charter rule).
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes a,b -Retry 0
  -Out build-qa-gui/qa/<dir>`.

## Warnings
- Soft wind-down at 56% context, five-hour usage 78%.
- Do not build or relink while a pairwise or serial route runs.
- Do not fix QA-010..015 here (charter migration rule).
