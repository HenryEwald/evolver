<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 19 (2026-12-22) ended at the soft context wind-down. Next is session 20.

## Where things stand
- Commits s19: c1478db9 (Screen 13 captures, `--verify-sequence` section 9c, evidence in
  `validation/se-fit-export/screens.md`, agent verdict PASS WITH DIFFERENCES), f386d992 (Malformed
  reason names the engine's first ERROR line; shared gui/mcp/headlessworkspace.cpp; route 125 PASS)
  + this handoff commit.
- E1-E5 delivered; Screens 12 and 13 have functional route passes and agent records in both themes
  at 1440/1280/1000. E5 scientific review, packaged viewer entry and screen approval are the user's.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` updated s19 (cmp). Engine s6, CLI s1 unchanged.
- Uncommitted work: none.

## Next
1. Output release gate (GOAL.md definition of done): run the independent reader
   (`stl_reader.py`, find it with Grep; s12 used `stl_reader.py check build-gui/s12/route1`) on a fresh
   `--verify-stl-export` run; record version, expected units, parsed triangle count, signed volume,
   boundary count and discrepancies; confirm cancelled and failed writes keep an existing destination
   (route sections from s4-s6 already assert this: cite them with the fresh run's lines).
2. Then `evolver-gui-unit` full run (all suites; log to file, print the summary only), affected routes
   (`--verify-stl-export`, `--verify-sequence`) on the final tree, `git diff --check`.
3. Final integration report in LEDGER.md (outstanding issues, validation gaps: 150% scaling not
   exercised, real mouse drag, packaged viewer entry, E5 scientific review), INTEGRATION.md complete
   (base, commits, shared files, conflicts, order, tests). Then STATUS: DONE if everything passes;
   archive old LEDGER session lines first if it nears 15k characters (now about 13k).

## Needs the user
- Final visual approval of Screens 12 and 13 (screens.md differences: Results ribbon Export/Review
  groups and sticky Cancel/Save footer are shared Codex areas; locked-camera sphere smaller than the
  mockup from the D-EXP-6 box fit; light theme Design viewport stays dark).
- Whether to add a packaged/command-line read-only viewer entry (none added, D-EXP-9).
- Scientific review of E5 interpretations (D-EXP-8 sign convention, flat-per-facet mean of supported
  corners, centroid from closed facet surfaces only, mass center needs every closed body's density;
  the mound legend range includes the flat fixed table-top facet, H = 0 there).

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt DLLs): copy first,
  then (Git Bash, worktree root) `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe
  --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-sequence DIR
  -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt` (s19: 125 PASS, ~1.5 min).
  Same pattern for `--verify-stl-export DIR` (s12: 145 PASS).
- The Results dock widgets are rebuilt between route sections (theme/workspace): look widgets up by
  name each time (`w("...")`); a cached QTableWidget pointer crashed s19 run r1.
- Sequence route sections: 0-7 E3, 8-9 E5, 9b E4 viewer, 9c Screen 13 captures, 10 isolation.
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe <suite>`
  (no argument = all suites). Help suites: controlHelpLint, controlHelp, mcpDrift.
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native --target evolver-engine -j 4`.
- Shell quoting: never put backticks or `&&` inside `py -3 -c "..."`. Write a .py under build-gui/
  and run `timeout 60 py -3 file.py . < /dev/null`. NEVER run `py -3 -`.
- Patching CRLF files: `py -3 build-gui/s14/patch.py . SPEC.py < /dev/null` (SPEC defines
  EDITS=[(path, old, new)], APPEND=[(path, text)]). Crop/downscale: `build-gui/s14/crop.py SRC DST
  x0 y0 x1 y1 scale`.
- gui has NO AUTOMOC (`qt6_wrap_cpp`): a new Q_OBJECT header needs adding to that list.
  Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
- gui/fluid/designworkspace.cpp is Codex territory: s11 added one condition only.
- Fixture dumps contain trailing blanks; fixture `.gitattributes` set `*.dmp -whitespace`.
- Engine redirection: `>>>` overwrites, `>>` appends; `>` is a comparison (syntax error).
- viewport.h and gui/mcp/headlessworkspace.cpp are shared: keep changes minimal and record them in
  INTEGRATION.md.
