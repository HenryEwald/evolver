# SE-FIT relay ledger

Keep under about 15k characters. Move closed items to LEDGER-ARCHIVE.md.

## Environment
- Main checkout, branch `claude/admiring-dirac-vdqef6`.
- GUI: `build-gui` (Qt 6.8.3, MinGW-w64 13.1.0). Engine: `build-native`
  (TDM-GCC 10.3). Executables copied to `bin/` after every build.
- Session 33-34 engine SHA-256 B902069F685A8B48AA5544C6C731E914D1CF1AD315942912D3EE9493AF4BB78A.
- Session 35 engine 781923E8... (rebuilt from unchanged src, not bit-identical).
- MCP host: `build-mcp-gui` (EVOLVER_BUILD_MCP=ON, this checkout).

## Card status
| Card | State | Evidence |
|---|---|---|
| A1 | delivered, screen verdicts partial | se-fit-1a/checks.txt |
| A2 signed Bo | delivered; volume and runtime adapters not started | se-fit-1a/checks.txt |
| B1 | delivered (limit search and grid) | sessions 13-19 |
| B2 | fixture R 6/6 lanes PASS s36; other fault cases cite check-grid lanes; screen verdicts pending | sessions 20-36 |
| A3 | pure core + 15 checks (s47); family job span fields + span_* arguments, mcpLimitFamily 34/34, catalog 1.59.0 (s52); previewLimitFamily core 39/39, family form + preview in panel, route =1 70/70 (s53); Run family dispatch + Stop, route =1 74/74, default 567/567 (s54); captures, screens 05-06 not started | se-fit-2/checks.txt |
| A4 | pure core + 17 checks (s47); job wiring not started | se-fit-2/checks.txt |
| A5 | pure core (schedule, CSV, segments) + 12 checks (s47); family run orchestration + 11 fake-runner checks, withOrientation adapter (s48); MCP family job layer + fake-runner suite 18/18, real FamilyExecution compiled (s49); limit_family_find registered, catalog 1.58.0, suite 25/25, real-engine smoke ran (10 deg probes unconverged) (s50); UI partial (s59-62) | se-fit-2/checks.txt |
| B3-B5 | not started | |
| C1-C5 | not started | |
| D1-D4 | not started | |
| E1-E5 | not started | |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 01 | PASS 557/557 default (s46) | Partial | pending |
| 02 | PASS 64/64 (retry, s47) | Partial | pending |
| 03 | PASS 552/552 default DPR 1 (s45), retry 60/60, finish 57/57 (s44) | Partial | pending |
| 04 | form, preview, Run family, Stop, captures: route =1 82/82 (s57) | Partial (s57, se-fit-2/screens.md) | pending |
| 05 | Table, evidence and keyboard plot partial (s62), CSV (s63), reload (s64), synthetic disagreement and flag (s65), centre comparison (s67), disjoint warning (s68, setup 75/75, bin/evolver-gui.exe copied and cmp passed) | Partial (s81, se-fit-2/screens.md) | pending | pending |
| 06-13 | not started | | |

## Decisions
- 2026-12-20: relay seeded in the main checkout (not a worktree) because
  `bin/` holds the Qt and MinGW runtime and is ignored by git.

## Decisions (relay)
- s35: build-gui cache named a moved checkout; reconfigured in place (deleted
  only CMakeCache.txt and CMakeFiles) rather than a new tree, as GOAL names build-gui.
- s35: fixture R as a separate script (check-fixture-r.py) instead of more
  lanes in check-grid.py, to keep the five-case assertions readable.

## Decisions (s36)
- Live interval endpoints derive side and run from the recorded attempt rows
  (matching bond decimal) instead of adding fields to the MCP progress bounds.
- Fixture R runs with build-tools/Scripts/python.exe -I (psutil installed there).

## Decisions (s37)
- Open folder targets the controller's private search directory (holds runs/)
  rather than the per-search run folder, so MCP progress stays unchanged.

## Decisions (s38)
- Timeline restart events: "Started a replacement private worker." when an
  earlier attempt of the same probe was seen; verified inputs is a separate
  event from the live retry_verified field (GUI progress callback only, MCP
  job progress text unchanged).
- Open run opens the selected attempt's run folder (same policy-checked
  QDesktopServices path as Open folder) rather than a Results view, which
  only exists after the search finishes.

## Decisions (s39)
- 02 row pitch: the s38 50 px spread did not reproduce at HEAD; kept a
  capture-time pitch guard instead of changing layout without a failing case.
- 03 Facts port shelved, not committed: the taller dock clipped evidence
  buttons; a QScrollArea wrapper (Preferred policy) made 1440 worse too.

## Decisions (s40)
- 03 dock: Retained files (actions, reload, status) placed above Solver
  evidence and always visible; dropped the dock's duplicated "Solver
  convergence is per probe" line, instead of a scroll area, to fit 1000x768.

## Decisions (s41)
- Kept the 330 px shared Design dock (+64 px vs reference) as explained native
  chrome (GATES layout rule) rather than widening every Design screen.
- 03 Export CSV writes recorded result fields (not table display text); the
  route checks the CSV via limitSearchCsv and never opens the save dialog.

## Decisions (s42)
- Restored reference dock order (endpoint, solver, files) over the s40 swap:
  with the outcome lines hidden, all fit and keyboard checks pass at 1000x768.
- 03 display precision = event tolerance decimals + 1 (reference 0.01 mm ->
  11.987 mm); recorded decimal kept in tooltip, CSV and JSON.

## Decisions (s43)
- 03 success tone uses the existing theme `finish` token (equals the
  reference --ok colours) instead of a new theme token.
- Search history link selects the retried probe's first attempt in the
  dock table rather than navigating to screen 02 (no live search then).

## Decisions (s44)
- 03 All probes shows each probe's accepted attempt (else latest); the dock
  Worker log button stays as the separate preview beside the new centre tab.

## Decisions (s45)
- 03 gap (c): Return to viewport and the Search history chooser move into
  the centre report header while it is open (chooser only with >1 search),
  rather than removing them; Report/Sweep dock tabs kept as shared chrome.
- 01: no "Require schedule convergence" box (no backing setting); Frame and
  Orientation rows wait for step 2 cases (orientation is a case key, A3).

## Decisions (s46)
- Dock footer: DesignDockScroll (QScrollArea subclass, footer under the
  viewport margins) instead of a container widget, so the ~15 casts of a
  design dock's widget() to QScrollArea stay valid.
- Pinned row uses reference labels (Run search, no icons) to fit 330 px;
  setup Copy as JSON hides during a search (the monitor header copies the live record).

## Decisions (s47)
- Step 2 starts with Qt-free cores in limitsearch.h (A3 spanSteps, A4 planWindow/afterSearch,
  A5 schedule/familyCsv/familySegments) checked by the portable harness and gui-unit;
  family job and screens 04-06 build on them. Widening extends only the side the event lies on.
- 01 footer: Stop stays visible but disabled before a search (reference hides it); kept, minor.

## Decisions (s48)
- Family orientation = rotate the authored numeric gravity direction right-handed about a model axis
  (default y; whole multiples of 90 deg exact); Bo unchanged. Expression directions are refused.
- FamilyRun: one case at a time per trace; a cold fallback opens branch cold-<n> on that trace; the
  MCP family job will run windows one at a time (engines field later); A3 span flags not yet wired.

## Decisions (s49)
- limit_family_find runs windows one at a time; affordable() only gates search starts (a running
  search keeps its own attempt limits). min_pad defaults to the search width (WindowPolicy needs > 0).
- A window that cannot run or publish becomes a gap (failJob) with its reason; the family continues.

## Decisions (s50)
- A family whose every case is a gap still ends job state done (rows say unresolved); the rows and
  CSV are the record. Family schema uses terse inherited descriptions (drift byte budget 3072).
- A3 span wiring plan: min/max on the axis from the accepted lower run's recorded attempt row
  (Execution rows carry run_id and extent), spanSteps per trace, span fields on rows; optional
  span_absolute / span_relative / span_floor arguments.

## Decisions (s51)
- 10 deg unresolved case = schedule defect (FIX-184), not physics: keep the generated schedule and the honest
  convergence flag; tilted family evidence should use study conjugate_gradient on (CG approach, plain
  certificate). A certificate fix (stricter stop) is a numerical change: needs a known-solution gate first.
- Span extents come from Execution.endRows (set in stop) via limitRowExtent(rows, run_id, axis); span fields
  only on done rows; relative_change only when span_relative is set; floor defaults to 1 for absolute-only.

## Decisions (s53)
- Screen 04 lives in the Limit search panel behind Search: Study family (reuses bracket, event, worker limits as outer limits).

## Decisions (s54)
- Run family shares the Search controller id/Stop but keeps familyResult apart; the single-search monitor stays hidden for a family job.

## Decisions (s52)
- Span steps are computed only when extents exist (no extents, no span fields). Family schema kept under the
  3072-byte drift budget by trimming inherited descriptions and the tool description; detail lives in the limit-search guide.

## Sessions
- 35-46: archived in LEDGER-ARCHIVE.md.
- 47: archived in LEDGER-ARCHIVE.md.
- 35+: see STATUS.md and checks.txt.
- 48: rebuilt gui + gui-unit with s47 cores; FamilyRun core (portable 125/125, stub 116/125);
  withOrientation + familyOrientation suite. bin/ evolver-gui, evolver-gui-unit updated (cmp ok). MCP header WIP shelved at build-gui/fit48/family-mcp-header-wip.patch.
- 49: MCP family job layer (parse, case request, driver, result; stub 9/18, real 18/18; mcpLimitSearch
  37/37) and real FamilyExecution (unregistered). bin/ evolver-gui-unit updated (cmp ok); evolver-gui not rebuilt.
- 50: limit_family_find registered (stub 18/19, real 25/25; mcpDrift 1021/1021; mcpLimitSearch 37/37).
  bin/ evolver-gui, evolver-mcp updated (cmp ok). Full gui-unit PASS (ctest 353 s); bin/ evolver-gui-unit
  updated (cmp ok). Real-engine smoke done: 0 deg [0.375,0.4375], 10 deg
  predicted -> fallback -> unresolved (convergence_missing), gap kept in CSV.
- 51: FIX-184 (plain-gradient stop certifies creeping tilted bubble; CG continuation evidence). A3 span
  wiring drafted, shelved unbuilt at build-gui/fit51/span-wiring-wip.patch. No builds; bin/ unchanged.
- 52: A3 span wiring landed (fail-before: no compile; after mcpLimitFamily 34/34, mcpLimitSearch 37/37, mcpDrift 1021/1021).
  bin/ evolver-gui, evolver-gui-unit, evolver-mcp updated (cmp ok). Real-engine [0,10] CG span smoke started (build-gui/fit52/smoke.log).
- 53: screen 04 step a: previewLimitFamily + shared limitFamilyBudgetRefusal (stub 35/39 -> 39/39). bin/ evolver-gui,
  evolver-gui-unit, evolver-mcp updated (cmp ok).
  Step b1: family form + preview callout in limitsearchpanel (route =1 64/65 -> 70/70, default 563/563).
  Run family visible but disabled until LimitFamilyJob dispatch (decision: one panel with a Search combo,
  not a 6th sweep mode; Private engines shown read-only from the budget). bin/ evolver-gui, evolver-gui-unit updated (cmp ok).
- 54: Run family dispatch + Stop (route =1 before 70+2 FAIL, after 74/74; default 567/567); degree-sign byte fixed.
  bin/ evolver-gui, evolver-gui-unit updated (cmp ok).
  Screen 04 captures (dark/light, 1440/1280/1000) + agent verdict Partial; route =1 80/80. bin/ evolver-gui updated again (cmp ok).
- 55: screen 04 gap (d) preview callout accent tone (route =1 before 80/81, after 81/81).
  bin/ evolver-gui updated (cmp ok).
- 56: screen 04 gap (c) inline units implemented. Source checks 0/4 to 4/4. Real-window approval failed before launch. bin/ evolver-gui updated (cmp ok).
- 57: Screen 04 gap (c) verified, retry 81/82 before and 82/82 after. Six dock comparisons in se-fit-2/screens.md. Updated bin/evolver-gui.exe (cmp passed). Session close still flags FIX-059.
- 58: Family table model (archive).
- 59: Family table selection (archive).
- 60: Selected JSON evidence (archive).
- 61: Screen 05 plot model (archive).

- 62: Screen 05 plot and keyboard (archive).

- 63: A5 six-row CSV reconstruction (archive).

- 64: A5 file-backed reload (archive).

- 65: Screen 05 plot follows table reset (archive).

- 66: Screen 05 full clients, setup 60/72 -> 72/72 at 100% and 150% (archive).

- 67: Screen 05 centre comparison and viewport toggle (archive).

- 69: Screen 05 flagged span pair inspection (archive).

- 70: Screen 05 fallback inspection (archive).

- 71: Screen 05 family CSV preview and export (archive).

- 72: Screen 05 CSV layout reviewed across 24 captures (archive).

- 73: Screen 05 synthetic 60 degree gap (archive).

- 74: Screen 05 synthetic gap review, 24 clients (archive).
- 75: Screen 05 keyboard and accessible Reason (archive).
- 76: Compact Reason fits (archive).
- 77: Screen 05 selected angle gap label (archive).
- 78: Screen 05 amber reverse trace and legend (archive).
- 79: A4 saved 10 deg midpoint inside tolerance, cold qualified (archive).
- 80: Default limit-search 650/650 in 502 s (archive).
- 81: Screen 05 legend and gap labels reviewed across 24 clients (archive).
- 82: Screen 05 orientation ticks (archive).
- 83: Screen 05 selected bounds and run IDs (archive).
- 84: Screen 05 Study review partial across 48 clients (archive).
- 85: Screen 05 Study capture scroll (archive).
- 86: Screen 05 flagged pair visible with bounds. Updated bin/evolver-gui.exe (cmp passed).
- 87: Screen 05 compact JSON keyboard traversal. Updated bin/evolver-gui.exe (cmp passed).
- 88: Screen 05 Ctrl+End/Home ignored. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 89: Screen 05 JSON external Tab stops both ways. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 90: Screen 05 compact fallback visible. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 91: Screen 05 forward fallback plot keys. Setup 271/271 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 92: Screen 05 reverse fallback keys. Setup 279/279 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 93: Screen 05 compact 90 deg turn passed both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 94: Screen 05 gate audit partial. Historical family selection next. No bin changes.
- 95: A5 session history for cancelled families passed. Qualified IDs pending. Updated bin/evolver-gui.exe (cmp passed). FIX-185 and close FIX-059.
- 96: A5 qualified history fixtures passed. Setup 285/288 (FIX-185). Updated bin/evolver-gui.exe (cmp passed).
- 97: Screen 05 history visual slice passed 24 captures. Setup 298/298 both scales. Updated bin/evolver-gui.exe (cmp passed). Screen partial.
- 98: Screen 05 empty family cleared selection, bounds, JSON and CSV and hid table and plot in both themes. Setup 300/300. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
