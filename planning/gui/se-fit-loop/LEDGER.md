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
| A5 | pure core (schedule, CSV, segments) + 12 checks (s47); family run orchestration + 11 fake-runner checks, withOrientation adapter (s48); MCP family job layer + fake-runner suite 18/18, real FamilyExecution compiled (s49); limit_family_find registered, catalog 1.58.0, suite 25/25, real-engine smoke ran (10 deg probes unconverged) (s50); UI pending | se-fit-2/checks.txt |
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
| 04 | form, preview, Run family, Stop 10/10 in route =1 (s54) | not started | pending |
| 05-13 | not started | | |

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
- 35: merged tree rebuilt; 5 sweep/limit routes PASS; bin/ evolver-engine,
  evolver, evolver-gui, evolver-gui-unit updated (cmp ok).
- 36: gui-unit PASS; fixture R PASS all lanes; screen 02 heading, interval
  graphic, labelled dock rows. bin/ evolver-mcp, evolver-gui updated (cmp ok).
  evolver-gui-unit in bin/ is the s35 build (gui-unit not rebuilt; no unit change).
- 37: dock Facts rows side by side (compactNumericRows); limit-search 45/45.
  Header Open folder / Copy as JSON; gui-unit PASS; dock focus during search.
  Timeline WIP reverted at wind-down (check "exit before verified restart"
  failed 51/52); patch kept untracked at build-gui/fit37/timeline-wip.patch. bin/ evolver-gui,
  evolver-gui-unit updated (cmp ok).
- 38: screen 02 worker event timeline + Show log; live rows carry
  retry_verified (retry 52/52, default 475/475, gui-unit PASS). bin/ evolver-gui,
  evolver-gui-unit updated (cmp ok). Dock per-probe attempt table, retention
  note, Open run beside Stop (retry 58/58, gui-unit PASS; default route not
  rerun). Open: wider Facts row pitch in the 02 capture. bin/ evolver-gui,
  evolver-gui-unit updated again (cmp ok).
- 39: default limit-search 475/475 on s38 HEAD; 02 capture-time pitch check
  (retry 60/60). 03 Facts port failed default route, shelved in
  build-gui/fit39/03-facts-wip.patch. bin/ evolver-gui updated (cmp ok).
- 40: 03 dock Facts groups landed; default limit-search 477/477, =finish
  55/55. bin/ evolver-gui updated (cmp ok).
- 41: retry 60/60 on s40 HEAD; landmark INFO logging; 03 one-line header with
  Open folder / Export CSV, default 485/485 DPR 1. bin/ evolver-gui updated (cmp ok).
  gui-unit PASS; bin/ evolver-gui-unit updated (cmp ok). Dock-summary hide shelved
  at wind-down: build-gui/fit41/dock-summary-wip.patch (unbuilt).
- 42: 03 dock hides outcome/event while centre report open (before 486/490,
  after 490/490 DPR 1). Dock groups in reference order (before 490/510, after
  510/510). bin/ evolver-gui updated (cmp ok). Agent verdicts 01-03 recorded
  (Partial; open gaps in se-fit-1a/screens.md). 03 lengths at tolerance
  precision (before 490/514, after 514/514); bin/ evolver-gui updated (cmp ok).
  gui-unit PASS on 6251cd6b; unit exe not relinked, bin/ copy already matches (cmp ok).
- 43: retry 60/60 on HEAD. 03 Search history line + success-tone callout
  (before 514/522, after 522/522 default; finish 57/57). bin/ evolver-gui updated (cmp ok).
- 44: 03 centre tabs Endpoints | All probes | Attempts | Worker log (before
  454/458, after 538/538; retry 60/60; finish 57/57); gui-unit PASS. bin/
  evolver-gui, evolver-gui-unit updated (cmp ok). Dock endpoint buttons hide
  with the centre report open (before 538/546, after 546/546); bin/ evolver-gui
  updated again (cmp ok).
- 45: 03 header holds Return to viewport and chooser (before 547/552,
  after 552/552). bin/ evolver-gui updated (cmp ok).
  Retry 60/60. Stopped-replacement branch reached via a saved stopped
  record from the =1 run (PASS 31/31; recipe in checks.txt). Finish 57/57.
  01 retry check box (before 22/23, after 60/60; default 552/552);
  gui-unit PASS. bin/ evolver-gui, evolver-gui-unit updated (cmp ok).
- 46: 01 pinned Copy as JSON / Run search (before 552/556, after 556/556);
  02 axis bracket ends (before 556/557, after 557/557). gui-unit not rerun.
  bin/ evolver-gui updated (cmp ok).
- 47: gui-unit PASS on s46 HEAD (364 s); bin/ evolver-gui-unit updated (cmp ok). A3, A4, A5
  pure cores (stubs 75/86, 94/102, 111/114; real 114/114 portable). gui-unit not rebuilt with
  the cores. Retry 64/64 and finish 61/61 on the s46 gui build.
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
