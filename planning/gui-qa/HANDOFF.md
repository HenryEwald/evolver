<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 12 (2026-11-26). Phase 4 visual review of explore-fp11 samples.
Fixed QA-027 (Editor minimap empty strip with no document, 858c2013).
Recorded S4 QA-028 and QA-029. Triage of constraint-surfaces (QA-012): it is
not a GUI defect. No full batch run yet.

## Where things stand
- build-qa-gui exe = 858c2013 code. build-qa-snap still holds the 19584f57
  exe. Copy build-qa-gui/gui/bin/evolver-gui.exe there before the batch.
- Batch lists are ready in build-qa-snap: par12.txt (103 routes, adds
  qa-forms and qa-inventory), ser12a.txt (25 serial routes), ser12b.txt
  (fluid-vanes, qa-pairwise). Each fits the 2 h background limit.
- constraint-surfaces: the plain 2.30c CLI needs 457 s for `gomesh` on
  fe/vanetank.fe (50916 facets, relax(400) refines to FMAX). The route
  allows 90 s, so all 6 FAILs follow from that. VF6.txt (2026-10-19,
  43bcb584) recorded PASS 54/54 in 40 s with the same route and datafile.
  An engine from 43bcb584 is built in build-qa-oct19/bin (ignored) to test.
- Visual review so far: scale 1 (1024x640, 1600x960, 2560x1440), 1.25
  (1280x720, 1600x960), 1.5 (1366x768), 2 (1920x1080). Not yet: Legacy
  Light at 1.5 and 2, System theme ws1/ws2.
- Junctions bin and build-native point at build-qa-native.

## Next
1. Time gomesh with build-qa-oct19/bin/evolver.exe (same command as
   evidence/QA-012/checks.txt, session 12). If fast, an engine change on
   main after 43bcb584 slowed it (record as engine defect, not GUI); if
   slow too, the environment differs from VF6. Close the QA-012 triage
   either way.
2. Refresh the snap exe (decision 2). Run par12.txt, then ser12a.txt, then
   ser12b.txt in the background with
   `regressions.ps1 -Build build-qa-snap -Engine build-qa-native/bin/evolver-engine.exe
   -Routes (Get-Content build-qa-snap/par12.txt).Split(',') -Out build-qa-snap/regressions12 -Summary build-qa-snap/sum12-par.txt`.
   Compare with baseline-s3. Expected FAILs: QA-010/011/012/013/014/015.
3. Finish the visual review sample (see above). Consider fixing QA-029
   (set Shadow/Dark palette roles in Theme::apply; check visual-fixes).
4. If 1-3 find no new S1-S3 defect, record sweep 1 in Sweeps.

## Open defects (top by severity)
- QA-012 (engine-2.70 except constraint-surfaces: route time budget).
- QA-010, QA-011, QA-013, QA-014, QA-015 engine-2.70 (record only).
- QA-028 S4 caption wrap (Responsive::tame), QA-029 S4 Light tab edge.

## Facts the next session needs
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
- Run scripts as `powershell -NoProfile -Command "& <script> ..."`.
- gui/ source files are LF in the working tree (git converts). Edit with
  Python bytes; heredoc backslashes get lost, so avoid them in match keys.
- git archive must run in Git Bash (a PowerShell pipe corrupts the tar).
- ide-editor route takes about 10 s.
- QSettings read right after setValue in the Editor gave a stale minimap
  value in the route (first QA-027 attempt); a member bool fixed it.
- Size findings: classify by physical size (display 1709x1047 logical at
  DPR 1.5; decision 3), and below 900x500 logical is unsupported (decision 9).

## Warnings
- Soft wind-down at 55% context.
- Do not build or relink while a pairwise run or serial route is running.
- Do not fix QA-010..015 here (charter migration rule).
