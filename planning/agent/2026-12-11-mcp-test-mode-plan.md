# MCP test mode: agent-driven product testing

Date: 2026-12-11. Proposed decision: D-263 (record it in
`planning/gui/DECISIONS.md` when Task 1 lands).

## Goal

An agent session drives the real desktop GUI through the MCP server, runs a
workflow card, and records every problem a user would meet in the fix ledger.
A separate fixer session later reproduces, fixes and closes each entry. The
server must let the tester find problems that today pass unnoticed:

| Gap | Today | After this plan |
|---|---|---|
| Buttons | `ui_act` calls `click()`, `trigger()`, `setValue()` and emits `activated` directly (`gui/assist/agentdrive.cpp:155-250`). It checks only `isEnabled()`. | `input: "real"` sends mouse and key events at the control's centre after a hit test, and reports covered, too-small and no-effect controls. |
| Uncatalogued controls | Invisible to `ui_snapshot`; `ui_act` refuses them. | `ui_inventory` lists visible interactive widgets with no `gui/help/controls.json` entry; `ui_act` accepts an `object_path` target in test mode. |
| Visual problems | `viewport_capture` covers only the 3-D view. | `ui_capture` grabs any window, dock or control, under light or dark theme, and runs automatic layout checks. |
| GUI crashes | The relay exits and the session ends silently. | A crash handler writes a minidump and the recent MCP calls; a watchdog script restarts the GUI and records an issue. |
| Consent | `ui_act` needs the Agent may level; unattended runs stall. | `--test-mode` sets an isolated profile in which the consent gate allows every call. |
| False positives | Ledger entries have no reproduction status. | `issue_record` gains `repro_steps`, `build_hash` and `triage`; fixers promote entries only after reproducing them. |

Already done (2026-12-11, uncommitted at time of writing): the lean tool
profile. `--profile lean` lists the core tools only (about 3.8k tokens instead
of about 20k), names the rest in the instructions, and loads each through
`tool_describe`; `tool_run` calls unlisted tools through normal admission.
Files: `gui/mcp/tools_catalog.{h,cpp}`, `gui/mcp/mcpserver.{h,cpp}`,
`gui/mcp/relay.{h,cpp}`, `gui/mcp/app/main.cpp`, tests in
`gui/tests/test_mcpserver.cpp` and `gui/tests/test_mcpdrift.cpp`. Every new
tool below must fit that pattern: a `tools.csv` row, a toolset purpose and
guide list in `tools_catalog.cpp`, and listed JSON within 3072 bytes.

## Constraints

- No desktop interference (user rule): never move the OS cursor, never use
  `SendInput`, `mouse_event` or `SetCursorPos`, never steal focus from other
  applications. Synthesized Qt events go only to Evolver's own widgets.
- Real-window checks only; never an offscreen or minimal Qt platform.
- The engine stays the numerical authority. Test mode changes consent and
  file scope, not numerics.
- Protocol v1 is frozen. Nothing here touches the bridge protocol.
- New `.cpp` files must be listed in `gui/CMakeLists.txt` (no globbing).
- Builds land in `bin/` and are verified with `cmp` (root `CLAUDE.md`).
- Another session may hold uncommitted GUI edits. Do not edit, revert or
  reformat files outside each task's list. If the build breaks in a file you
  did not touch, report it and build only the targets you need.

## Tasks

Order: 1, 2, 3, 4, 5, 6, 7. Each task ends with its unit suite or route green,
`mcpDrift` green, and changed executables copied to `bin/`.

### Task 1: test-mode launch flag and isolated profile

- `gui/main.cpp`: parse `--test-mode <dir>`. It requires a directory; the GUI
  uses `<dir>/settings.ini` (`QSettings::IniFormat`) in place of the user
  registry settings, `<dir>/workspace/` as the only writable project folder,
  and `<dir>/ledger/` for fix-ledger files. Refuse to start if `<dir>` is the
  repository root or a user project.
- Automation preferences in that profile: attach allowed, Agent may = `edit`,
  ask-before-solve and ask-before-overwrite off, budgets raised to the
  maximum the existing validators accept.
- `gui/assist/consentgate.cpp`: add a `testMode` flag. With it set,
  `check()` allows every tool and records `"test-mode"` as the reason. Close
  FIX-027 for test mode by routing `design_edit`, `action_run` and
  `engine_command` through the gate as well (keep normal-mode behaviour as
  FIX-027 describes until that entry is fixed separately).
- `gui/automation.cpp`: in test mode, `askAgentConsent` is skipped (auto
  accept) and `authorizeTool` runs without questions.
- Visible marker: window title suffix ` [TEST MODE]` and a persistent banner
  in the status bar. Test mode is never reachable from Preferences.
- Server instructions in test mode append a short testing section: the
  workflow-card contract, "record with issue_record, never fix", and the
  testing guide name.
- Validation: unit test for the gate in test mode; route
  `--verify-test-mode` (real window) that launches with a temporary profile,
  checks the title, banner, settings isolation (registry untouched) and that
  `ui_act` runs with no consent prompt.

### Task 2: `ui_act` real input

- `gui/assist/agentdrive.cpp`: new argument `input`, `"synthetic"` (default,
  current behaviour) or `"real"`.
- Real path, per action:
  - Target point: centre of the control's visible rect; for tab selection the
    tab centre (existing code computes it).
  - Hit test: `QApplication::widgetAt(globalPoint)`; the hit widget must be
    the target or its descendant (or the focus proxy). Otherwise return
    `{"error":"covered","covered_by":<objectName or class path>}`.
  - Size check: a visible rect under 16x16 logical pixels, or under 50 % of
    the widget's size hint, returns a `warning: "small_target"` and still acts.
  - Window check: the target's window must be visible and not minimized.
    Do not raise or activate the window if another application owns the
    foreground; return `{"error":"window_not_active"}` instead.
  - Events: `QMouseEvent` press and release via `QCoreApplication::sendEvent`
    to the hit widget, with local coordinates. Key input uses `QKeyEvent`
    sequences (`QTest::keyClicks` semantics without linking QtTest into the
    product; write a small helper). Spin boxes: select all, type the value,
    press Enter. Combo boxes: click, then click the item in the popup view
    after a hit test inside the popup.
  - Effect check: snapshot before and after (signals observed through a
    temporary `QSignalSpy`-like connection on `clicked`/`triggered`/
    `valueChanged`/`currentIndexChanged`, plus `Shell` state revision,
    focus widget, open top-level windows). Return `effect` with the changes.
    No change at all returns `warning: "no_effect"`.
  - The ghost pointer still travels first; real input fires at the end of
    the travel. The OS cursor never moves.
- Validation: route `--verify-ui-real-input` with a fixture dialog holding a
  covered button, a 6x6 button, a button whose handler does nothing, and a
  normal button. Expect `covered`, `small_target`, `no_effect` and success.

### Task 3: `ui_inventory` and object-path targets

- New tool `ui_inventory` (toolset `assist`, read-only) in
  `gui/mcp/tools_assist.cpp` with the host side in
  `gui/assist/assisthostimpl.cpp`. It walks the visible top-level widgets and
  returns interactive widgets (buttons, actions in tool bars and menus, line
  edits, spin boxes, combo boxes, check boxes, tabs, sliders) with
  `object_path` (objectName chain, or class and sibling index where a name is
  missing), class, text, enabled, rect, and `catalog_id` when
  `gui/help/controls.json` resolves it. Paging: at most 200 rows; rows beyond
  that go to a JSON file under the test workspace and are linked.
- Option `record_missing: true` (test mode only) records one ledger entry per
  uncatalogued control, kind `uncatalogued`, deduplicated by object path.
- `ui_act` accepts `object_path` in place of `target` in test mode only;
  real input is mandatory for those calls.
- Validation: unit test of the path builder; extend `--verify-ui-sweep` or
  add `--verify-ui-inventory` to check that every catalogued control in the
  current workspace appears with its id and that a planted unnamed button is
  reported.

### Task 4: `ui_capture` and layout checks

- New tool `ui_capture` (toolset `assist`, read-only): arguments `target`
  (catalog id, object path, `window`, or a dock id), `theme`
  (`current|light|dark`) and `checks` (boolean, default true). Capture with
  `QWidget::grab()` at the current scale and report the device pixel ratio;
  other DPI scales need a relaunch and are out of scope.
- Output: PNG written under the test workspace (`captures/`), at most 1024 px
  on the long side, returned as a `resource_link`; image content inline only
  with `inline: true`.
- Theme switch: apply the theme, capture, restore, all inside one event-loop
  turn sequence; never leave the user's theme changed.
- Layout checks, returned as `findings[]` with object paths:
  - clipped text: `fontMetrics().horizontalAdvance(text)` wider than the
    content rect for labels, buttons and tab text (elided text that the
    widget elides on purpose is not a finding).
  - overlap: visible sibling interactive widgets whose rects intersect.
  - off-window: an interactive widget whose rect leaves its window.
  - zero-size: visible interactive widget with an empty rect.
  - contrast: text colour against background colour below 4.5:1 for normal
    text, from the palette roles the widget paints with.
- Validation: unit tests for each check on fixture widgets; route
  `--verify-ui-capture` writing light and dark captures of each workspace.

### Task 5: crash and hang capture

- New `gui/crashguard.{h,cpp}` (and a C variant for the engine in
  `src/` only if needed; prefer leaving the engine untouched and relying on
  the GUI's existing worker-crash reporting): `SetUnhandledExceptionFilter`
  writes `MiniDumpWriteDump` output (`dbghelp`) to `<profile>/crash/` with a
  timestamp, plus `calls.json` holding the last 50 MCP calls (tool, arguments,
  outcome) kept in a ring buffer fed by `McpServer::callObserved`.
- Hang watchdog: a heartbeat timer in the GUI thread updates an atomic; a
  watcher thread writes a dump and `hang.json` when the heartbeat stops for
  10 s (test mode only).
- `scripts/testloop.ps1`: starts `bin/evolver-gui.exe --test-mode <dir>`,
  waits for the automation discovery record, runs the tester command line
  given as a parameter (for example `claude -p` with the tester prompt and
  `.mcp.json`), and on GUI exit with a non-zero code or a new crash folder
  records a ledger entry (kind `crash` or `hang`, observed = exception code,
  tried = last calls) and restarts, up to N runs. It never moves the cursor
  and never touches windows other than the GUI it started.
- Validation: route or unit hook `--verify-crash-capture` that triggers a
  deliberate access violation in a test-only action and checks dump and
  `calls.json`; run `testloop.ps1 -Runs 1` with a stub tester that calls the
  crash action.

### Task 6: ledger fields for tester and fixer sessions

- `gui/assist/fixledger.{h,cpp}` and `gui/mcp/tools_issues.cpp`:
  `issue_record` gains `repro_steps` (array of strings, required in test
  mode), `build_hash` (filled by the server from the executable's SHA-256
  when absent), `capture` (path from `ui_capture`), `card` (workflow card id)
  and `triage` (`unconfirmed` default in test mode, `open` otherwise).
- Per-session files: in test mode each MCP session writes to
  `<profile>/ledger/<session>.md`; `issue_list` merges these with
  `planning/gui/fix-ledger.md` and deduplicates by target and observation.
- New `scripts/ledger-merge.ps1` (or a `--merge-ledger` CLI on the GUI unit
  helper) moves reproduced entries into `planning/gui/fix-ledger.md` with
  the next FIX number. The fixer, not the tester, runs it.
- Validation: unit tests for parsing the new fields, merge, dedupe and FIX
  numbering; keep reading old entries unchanged.

### Task 7: workflow cards, testing guide and prompts

- `doc/agent/testing.md` (embedded as `evolver://guide/testing`): the tester
  contract (one card per session, real input by default, capture on every
  failure, never fix, record with repro steps, call `session_summary`),
  the finding kinds, and how to tell a defect from intended behaviour
  (quote the manual or `ui_describe`; otherwise mark `triage: unconfirmed`).
- `research/testing/cards/*.md` (or `planning/gui/test-cards/`): 10 starting
  cards covering open and evolve `cube.fe`, `mound.fe` with refinement,
  Editor edit and run of a `.cmd` script, Design template to applied study,
  critical fill on a template, export of results, tutorials, preferences,
  dark theme pass, and an all-controls sweep with `ui_inventory`.
- Card format: id, goal, preconditions, steps in user language (not tool
  calls), expected outcomes with sources, stop condition, budget.
- Add `testing` to `instructionGuides()`, the resource list in
  `gui/CMakeLists.txt` and `hosttools.cpp`, and the toolset guide map.
- Validation: `mcpDrift` (guide exists); one end-to-end dry run of a card
  with `testloop.ps1 -Runs 1`, recorded in the plan's validation notes.

## Out of scope

- Pixel-diff baselines across builds (revisit after Task 4 has run for a
  while).
- Changing DPI scale at runtime (needs relaunch; can be a card precondition).
- Fuzzing the engine command language (separate plan; the datafile sweep
  over `fe/*.fe` is a candidate for a script outside the MCP server).

## Validation summary

Unit: `mcpServer`, `mcpDrift`, `fixLedger`, consent gate, inventory path,
layout checks. Routes (real window, through `regressions.ps1 -Routes`):
`--verify-test-mode`, `--verify-ui-real-input`, `--verify-ui-inventory`,
`--verify-ui-capture`, `--verify-crash-capture`, plus the existing
`--verify-agent-drive`, `--verify-agent-overlay`, `--verify-mcp-attach` and
`--verify-mcp-equivalence`. Python: `gui/mcp/python/test_mcp.py`.

### Dark-theme card dry run

`scripts/testloop.ps1 -Runs 1` used the local fixture tester with the
`dark-theme` card and the real `cube.fe` engine session. The relay read
the embedded testing guide, loaded `ui_capture` on demand in the lean
profile, and captured native light and dark PNGs with
long edges of at most 1024 pixels. The published counts, energy and
revision stayed unchanged. The tester posted its session summary.

Layout checks returned eight candidates. The tester recorded the first as
an unconfirmed session finding, `FIX-001`, for the light capture's
`runCountLabel` clipped-text check. The evidence and source finding remain
under `build-gui-main/mcp-test-7-dark-theme-final/`; the repository ledger
received no promotion. The first dry run stopped at
`TypeError: '>' not supported between instances of 'str' and 'int'`
in the fixture's facet-count assertion. The retry read the engine's decimal
string as an integer.
