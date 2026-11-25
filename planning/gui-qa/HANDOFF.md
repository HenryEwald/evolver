<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 3 (2026-11-25). Baseline triage, QA-004 and QA-007 fixed.

## Where things stand
- Fixed and committed this session: QA-004 (Editor ribbon groups fold into
  menu buttons at narrow widths, 9cdefade), QA-007 (window height grew on
  leaving Design/Editor, 2a81d62f). qa-explore now logs `resize <size> <step>
  WxH -> WxH` lines naming the step that changed the window size.
- Baseline reruns: all 42 routes that failed in the killed parallel half fail
  again with the same checks (evidence/baseline/refail-s3.txt), so none is a
  flake. agent-attach, mcp-capture and research-ui failed only because
  evolver-mcp was not built; build-qa-gui now has -DEVOLVER_BUILD_MCP=ON and
  the three PASS. Copy `build-qa-gui/gui/bin/evolver-mcp.exe` into
  build-qa-snap with the GUI exe whenever the snap is refreshed.
- The rest triaged into ledger rows QA-010 (2.70a `--` token breaks fluid
  generator text, fluid-gg), QA-011 (27 ide-port-* catalog drift vs 2.70a
  src) and QA-012 (engine-parity routes, per-route triage pending): all
  engine-2.70, not fixed here.
- Serial half of the baseline (26 routes) was started near the end of the
  session: `build-qa-snap/regressions-ser`, summary
  `build-qa-snap/summary-ser.txt`, log `build-qa-snap/ser.log`. It reached
  about 10/26 routes; it may have been killed with the session. If
  summary-ser.txt does not exist, rerun it (command below).
- build-qa-gui's exe currently includes the parked QA-008 patch (it was
  built before the patch was reverted from the tree). Rebuild before use.

## Next
1. If `build-qa-snap/summary-ser.txt` is missing, rerun the serial half on
   a refreshed snap (copy evolver-gui.exe and evolver-mcp.exe first):
   `$r=(Get-Content build-qa-snap/ser.txt).Split(','); planning/gui/validation/regressions.ps1 -Build build-qa-snap -Engine build-qa-native/bin/evolver-engine.exe -Routes $r -Out build-qa-snap/regressions-ser -Summary build-qa-snap/summary-ser.txt *> build-qa-snap/ser.log`
   with run_in_background, timeout 7200000. Run no window route while it
   runs (serial routes need focus). Then record the Sweeps "baseline" row
   (parallel half: evidence/baseline/refail-s3.txt plus 0-FAIL routes).
2. QA-008 (Editor minimum width 998 px): `git apply
   planning/gui-qa/wip/QA-008-search-row.patch`. It moves the Search page's
   Files filter to the Replace row, makes the summary label Ignored-width,
   and adds "hidden page" lines to qa-explore's minimum triage (a stack is
   as wide as its widest hidden page). Build, then run
   `explore.ps1 -Scales 1.5 -Sizes 1366x768 -Workspaces 0,1,0 -Themes 0 -Presentations studio`
   and read the `minimum ... hidden page` and `wide` lines to find the
   remaining wide parts (ideBottom was 608, right panel about 270). Goal:
   Editor fits 911 logical px. Needs a failing-first check: add to
   ide-editor a check that the Editor minimum width is at most 900 px.
3. QA-005 HUD collapse button clipped at 1024x640 (viewporthud.cpp
   reposition/adjustSize; layout uses SetNoConstraint). Measure the HUD
   sizeHint vs its buttons at runtime first.
4. QA-009 Design start card squeezed to about 104 px at 1024x640 scale 1.5
   (gui/fluid/overlaylayout.cpp bounds the card to the area right of the
   browser). QA-006: no overflow finding seen in session 3 runs at ws0;
   recheck with a full explore before closing it.
5. QA-013 selection: on fe/phelanc.fe with transforms the loop never finds
   a pick on a copy (no "overlap at pixel" line). Check whether 2.70a still
   publishes transformIndex on picks (engine-2.70) or the pick is wrong.
6. Then the full explore product and screenshot review.

## Open defects (top by severity)
- QA-013 S2 selection: picks on periodic copies (triage).
- QA-010 S2 engine-2.70: `--` token breaks generated fluid datafiles.
- QA-008 S3 Editor minimum width 998 px (WIP patch parked).
- QA-005 S3 HUD collapse button clipped at 1024 px.
- QA-009 S3 Design start card labels truncated at 1024x640 scale 1.5.
- QA-006 S3 Inspector page wider than viewport (recheck).
- QA-011, QA-012 engine-2.70 groups (record only).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Batches run on the frozen copy in `build-qa-snap`; build-qa-gui may be
  relinked meanwhile. Single routes: `regressions.ps1 -Build build-qa-gui
  -Routes <r> -Retry 0 -Out build-qa-gui/qa/<dir>`.
- This display is about 1709x1047 logical (devicePixelRatio 1.5): explore
  sizes larger than that are clamped by Windows (environment limit, see
  ledger decisions). Explore sizes are physical: at QT_SCALE_FACTOR 1.5,
  1366x768 means 911x512 logical.
- Bash heredocs passed to `py -3 -` lose `\n` escapes; use the Edit tool for
  C++ string literals with backslashes. sed `\n` in a replacement is fine.
- The worktree's src is 2.70a (`evolver_version = "2.70a"`).

## Warnings
- Soft wind-down at 55% context again; keep route output short.
- Do not fix QA-010/011/012 here (charter migration rule).
