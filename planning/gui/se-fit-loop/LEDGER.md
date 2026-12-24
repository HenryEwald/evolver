# SE-FIT relay ledger

Keep under about 15k characters. Move closed items to LEDGER-ARCHIVE.md.

[Shared priorities](../SE-FIT-HANDOFF.md) govern future work on both tracks.

## Environment
- s179 unified the relay order at the user's request. The original charter
  still scheduled completed export work. Acceptance gates are unchanged.
- 2026-12-23: the user asked for parallel sweeps by default, so GOAL.md has a
  new rule (D-280). Evidence: ../validation/parallel-sweeps/checks.txt.
- Main checkout, branch `claude/admiring-dirac-vdqef6`.
- GUI: `build-gui` (Qt 6.8.3, MinGW-w64 13.1.0). Engine: `build-native`
  (TDM-GCC 10.3). Executables copied to `bin/` after every build.
- Session 33-34 engine SHA-256 B902069F685A8B48AA5544C6C731E914D1CF1AD315942912D3EE9493AF4BB78A.
- Session 35 engine 781923E8... (rebuilt from unchanged src, not bit-identical).
- MCP host: `build-mcp-gui` (EVOLVER_BUILD_MCP=ON, this checkout).

## Card status
| Card | State | Evidence |
|---|---|---|
| A1 | delivered, real-engine and CLI extrema checked (bodyExtentEngine), screen verdicts partial | se-fit-1a/checks.txt |
| A2 signed Bo, gas volume (A2.1), runtime parameters (A2.2) | delivered, real-worker and CLI checks; screen verdicts partial | se-fit-1a/checks.txt |
| B1 | delivered (limit search and grid) | sessions 13-19 |
| B2 | fixture R 6/6 lanes PASS s36; other fault cases cite check-grid lanes; screen verdicts pending | sessions 20-36 |
| A3 | Span fields, preview, Run family, Stop and flags. Screens 04-06 partial. | se-fit-2/checks.txt |
| A4 | delivered, real-engine smooth, jump and gap families (check-predict.py); screen verdicts partial | se-fit-2/checks.txt, relay A4 |
| A5 | delivered, real two-trace family rebuilt from its CSV (check-family-csv.py); screen verdicts partial | se-fit-2/checks.txt, relay A5 |
| B3 | delivered, real-engine skip, stop, retry, blocked chain and cold branch (check-policy.py); screen verdicts partial, Screen 07 queue table is B4 | se-fit-2/checks.txt, relay B3 |
| B4 | delivered, saved case queue with input checks and explicit resume (check-queue.py); Screen 07 verdict partial | se-fit-2/checks.txt, relay B4 |
| B5 | delivered, stage, elapsed time and last progress in all solve views, estimates only for known schedules (check-live.py); FIX-195 open | se-fit-2/checks.txt, relay B5 |
| C1 | delivered, resolution rule, free selection and facet budget after relaxation (check-mesh-target.py); Screen 08 verdict partial | se-fit-2/checks.txt, relay C1 |
| C2 | delivered, checkpointed collapse and swap trials as the MCP tool mesh_cleanup (check-mesh-cleanup.py); Screen 08 cleanup controls left to C3 | se-fit-2/checks.txt, relay C2 |
| C3 | delivered, the coupled relax, clean and refine loop as the MCP tool mesh_loop (check-mesh-loop.py); no window controls: Screen 08 trial cleanup, cleanup checks, cycle count and Restore checkpoint are open | se-fit-2/checks.txt, relay C3 |
| C4 | delivered, Classify on a saved copy of a converged state as the MCP tool point_classify, with the escape as the separate tool saddle_escape_start (check-classify.py); no new window controls | se-fit-2/checks.txt, relay C4 |
| C5 | delivered, distributions on fixed bins as the MCP tool mesh_distribution (check-mesh-distribution.py) and before/after in the Mesh panel (route SETUP=6) | se-fit-2/checks.txt, se-fit-2/histograms.md, relay C5 |
| D1 | delivered, the Tank family form over the existing tank, ring and sphere primitives (route tank-family, check-tank-family.py); Screen 09 | se-fit-3/checks.txt, relay D1 |
| D2 | delivered, the Planar cavity form: a closed convex shell becomes one wall and one inward constraint per plane (route planar-cavity, check-planar-cavity.py); Screen 10 | se-fit-3/checks.txt, relay D2 |
| D3 | delivered as preview only, Steady spin in the Acceleration form with axis, origin, speed and unit; solving is refused until the evidence is reviewed (route steady-spin, check-spin.py); Screen 11 | se-fit-3/checks.txt, relay D3 |
| D4 | delivered as datafile fixtures with CLI checks (check-edge-drop.py, check-junction-bubble.py); S6 fig. 10 trend reproduced, limits 2 to 29% lower, phi = 0 and 80 open; not shown on Screens 04 to 06 | se-fit-3/checks.txt, d4-interpretation.md |
| E1-E5 | Merged bcb405a5 | [Integration checks](../validation/se-fit-integration/checks.txt) |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 01 | PASS 1639/1639 default (relay A2.2) | Partial | pending |
| 02 | PASS retry, live times, Stop (relay B5) | Partial | pending |
| 03 | PASS 1639/1639 default DPR 1, retry and finish (relay A2.2) | Partial | pending |
| 04 | form, preview, Run family, Stop, captures: route =1 82/82 (s57) | Partial (s57, se-fit-2/screens.md) | pending |
| 05 | Study comparison, recall, CSV, paired gap status through s175 | Partial | pending |
| 06 | Failed and unresolved logs s177–178 | Partial | pending |
| 07 | Queue table, preflight, resume, stop, budget (relay B4), live times and stopped rows (relay B5) | Partial | pending |
| 08 | partial: C1 rows and C5 distributions; no cleanup or loop controls | se-fit-2/checks.txt, relay C1 | |
| 09 | PASS 59/59 route tank-family (relay D1) | Pass with differences (se-fit-3/checks.txt) | pending |
| 10 | PASS 67/67 route planar-cavity (relay D2) | Pass with differences (se-fit-3/checks.txt) | pending |
| 11 | PASS 56/56 route steady-spin (relay D3) | Pass with differences (se-fit-3/checks.txt) | pending |
| 12-13 | Integrated s179 | Pass with differences | pending |

## Decisions
- 2026-12-20: relay seeded in the main checkout (not a worktree) because
  `bin/` holds the Qt and MinGW runtime and is ignored by git.

## Decisions (relay)
- s35: build-gui cache named a moved checkout; reconfigured in place (deleted
  only CMakeCache.txt and CMakeFiles) rather than a new tree, as GOAL names build-gui.
- s35: fixture R as a separate script (check-fixture-r.py) instead of more
  lanes in check-grid.py, to keep the five-case assertions readable.

- s36: Live interval and fixture R decisions archived.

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
- 48: FamilyRun core (archive).
- 49: (archive).
- 50: Family registration and smoke (archive).
- 51: FIX-184 (archive).
- 52: (archive).
- 53: (archive).
- 54: Run family and Stop (archive).
- 55: Preview accent (archive).
- 56: Screen 04 inline units. See archive.
- 57: Screen 04 inline units. See archive.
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
- 86: Screen 05 flagged pair visible with bounds (archive).
- 87: Screen 05 compact JSON keyboard traversal (archive).
- 88: Screen 05 Ctrl+End/Home ignored (archive).
- 89: Screen 05 JSON external Tab stops both ways (archive).
- 90: Screen 05 compact fallback visible (archive).
- 91: Screen 05 forward fallback plot keys (archive).
- 92: Screen 05 reverse fallback keys (archive).
- 93: Screen 05 compact 90 deg turn passed both scales (archive).
- 94: Screen 05 gate audit partial (archive).
- 95: A5 session history for cancelled families passed (archive).
- 96: A5 qualified history fixtures passed (archive).
- 97: Screen 05 history visual slice passed 24 captures (archive).
- 98: Screen 05 empty family cleared selection, bounds, JSON and CSV and hid table and plot in both themes (archive).
- 99: Screen 05 signed Bo history [-13,-12] and [-1,1] passed both themes and scales (archive).
- 100: Screen 05 long JSON paths passed at 1000 x 768 in both themes and scales. (archive)
- 101: Screen 05 history stayed readable with the shell engine pointer cleared at 1000 x 768 in both themes. (archive)
- 102: Screen 05 combined forward fixture passed (archive).
- 103: Screen 05 reverse 30 and return passed (archive).
- 104: Screen 05 keyboard gap passed (archive).
- 105: History return passed (archive).
- 106: Combined visual subset passed (archive).
- 107: A5 audit (archive).
- 108: A5 logs (archive).
- 109: A5 tabs (archive).
- 110: A5 tails (archive).
- 111: A5 prefix (archive).
- 112: A5 wrong run rejected. bin/evolver-gui.exe cmp OK.
- 113: (archive).
- 114: (archive).
- 115: Prediction source_case (archive).
- 116: Source angle (archive).
- 117: Prediction crops (archive).
- 118: Saved sides (archive).
- 119: Sides unit (archive).
- 120: Initial sides (archive).
- 121: Compact sides (archive).
- 122: Fallback audit (archive).
- 123: Midpoint fixture (archive).
- 124: Compact client (archive).
- 125: Wider clients (archive).
- 126: Flag isolation (archive).
- 127: CSV audit (archive).
- 128: Recorded previews (archive).
- 129: Compact tails (archive).
- 130: FIX-188 (archive).
- 131: Wider previews (archive).
- 132: Flag audit (archive).
- 133: Reverse pair (archive).
- 134: (archive).
- 135: FIX-189 (archive).
- 136: Reverse audit (archive).
- 137: Reverse scale (archive).
- 138: (archive).
- 139: (archive).
- 140: (archive).
- 141: (archive).
- 142: (archive).
- 143: (archive).
- 144: (archive).
- 145: (archive).
- 146: (archive).
- 147: (archive).
- 148: (archive).
- 149: (archive).
- 150: (archive).
- 151: (archive).
- 152: (archive).
- 153: (archive).
- 154: (archive).
- 155: (archive).
- 156: (archive).
- 157: (archive).
- 158: (archive).
- 159: (archive).
- 160: (archive).
- 161: (archive).
- 162: (archive).
- 163: (archive).
- 165: (archive).
- 164: (archive).
- 166: (archive).
- 167: (archive).
- 168: (archive).
- 169: CSV attempts 36/36, setup 1051/1051. bin/evolver-gui.exe cmp OK. Screen 05 partial.
- 170: CSV metadata 36/36, setup 1087/1087. bin/evolver-gui.exe cmp OK. Screen 05 partial.
- 171: Screen 05 gate matrix partial (se-fit-2/screens.md). Opposite status missing in Study. No bin changes.
- 172: Study opposite status, setup 1087/1087. bin/evolver-gui.exe cmp OK. Screen 05 partial.
- 173: Screen 05 paired status visible 12/12 (se-fit-2/screens.md). Partial. No bin changes.
- 174: Gap status setup 1117/1117. bin/evolver-gui.exe and bin/evolver-gui-unit.exe cmp OK. Screen 05 partial.
- 175: Gap display 12/12 (se-fit-2/screens.md). No bin changes.
- 176: Screen 06 audit (se-fit-2/screens.md). No bin changes.
- 177: Screen 06 failed attempt logs partial. Retry 1145/1145. bin/evolver-gui.exe cmp OK.
- 178: Cross-branch review and Screen 06 unresolved logs. Retry 1146/1146. bin/evolver-gui.exe cmp OK.
- 179: Merged export, unified priorities. FIX-190 verified. GUI, unit, engine and CLI bin copies checked. See integration checks.
