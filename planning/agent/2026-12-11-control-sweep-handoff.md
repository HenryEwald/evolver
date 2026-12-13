# Handoff: control-sweep driver, next steps

Date: 2026-12-11. Previous brief: `planning/agent/local-model-driver-loop-prompt.md`.
Read that brief, `scripts/control-sweep/README.md`, `doc/agent/testing.md` and
`gui/mcp/AGENTS.md` before you start.

## State at handoff

The driver works end to end against the real off-desktop test GUI. Nothing
is committed. The new files are untracked:

- `scripts/control-sweep.ps1` is the single entry point. It wraps
  `scripts/testloop.ps1 -Runs 1 -Unattended -OffDesktop` and restarts the
  GUI after a crash or hang (sweep exit code 3).
- `scripts/control-sweep/`:
  - `sweep.js`: loop, restore and recording.
  - `mcp.js`: stdio JSON-RPC client.
  - `classify.js`: finding-kind mapping and answer validator.
  - `judge.js`: Ollama `/api/chat` with a JSON schema, plus the stub judge
    and the vision pass.
  - `state.js`: checkpoint and resume.
  - `report.js`: evidence pack.
  - `controls.json`: skip list and value hints.
  - `README.md` and `test/sweep.test.js` (14 tests, all pass).

Other sessions have uncommitted edits in `gui/`, `doc/agent/testing.md`,
`planning/gui/` and `scripts/testloop.ps1`. Leave those changes in place.
Read `git status` first.

### Validation done (real numbers)

| Check | Result |
| --- | --- |
| Unit tests | 14/14 pass: `node --test scripts/control-sweep/test/sweep.test.js` |
| Stub, Evolve + Design + Editor | 89 visited, 32 skipped, 51 ok, 38 flagged, 0 restarts, 6 min |
| Resume | After a `-Limit 6` run, `-Limit 10 -Resume` logged "6 already judged, 4 to visit" per workspace |
| devstral-64k, Evolve, `cube.fe` | 26 visited, 9 skipped, 19 ok, 6 flagged, 1 unclear; 23 judge calls, 3 rejected; 161 s; about 5.3 s per call; GPU 15.7–15.8 GB of 16 GB; 15%/85% CPU/GPU at num_ctx 16384 |
| Fault test (killed own GUI PID) | Crash recorded against `evolve.hud_` with repro steps; GUI restarted; sweep resumed at the next control |
| Desktop | `input: "real"` everywhere, 0 `window_not_active` blocks |

Evidence packs are under `build-gui-main/control-sweep/<stamp>/workspace/sweep-*/`.
These are the main ones:

- `20261211-180122`: full stub sweep of three workspaces. This run rewrote
  `fe/cube.fe`. The file has since been restored from git.
- `20261211-180822`: first devstral run, with 11 false `wrong-doc` verdicts.
- `20261211-181215`: second devstral run, after the evidence wording fix.
- `fault-180909`: the kill test.

All findings there are `triage: unconfirmed` and none were merged. Pack
ledgers from runs made before the driver fixes contain false `hang` and
`no_effect` entries. Do not merge from those packs; rerun instead.

### Findings that need reproducing (unconfirmed)

1. **Test-mode write isolation gap.** With `--model fe/cube.fe`, the Editor
   ribbon Format and Save / Save all rewrote `fe/cube.fe` in place, outside
   the profile. The launcher now passes a copy in `<profile>-data/`; the GUI
   is not fixed.
2. **Engine reads stall.** `state_get` and `history_get` do not answer, and
   do not return `busy`, while any Design command dialog is open (Create Box,
   Cylinder, Sphere, Plate, Cylindrical tank, Extrude, Revolve, Domed tank,
   Move, Place, Rotate). UI tools still answer. Leaving the workspace ends
   the stall.
3. **Unreachable Cancel.** After Create Domed tank, `design.commandDialogCancel`
   returns `covered` with `covered_by: ""`. `inputHit` found no widget, which
   probably means the button's centre lies outside the window or a visible
   region.
4. **Covered controls.** `evolve.bodyTarget_1` and
   `evolve.inspectorEngineDetailsToggle` return `covered`.
5. **Small targets.** `design.ribbonGroupLabel_DESIGN_CREATE` and
   `design.ribbonGroupLabel_DESIGN_MODIFY` return `small_target`.
6. **Ledger re-finds.** FIX-014 (Editor Symbol and Element disabled, "arrives
   in Task 19") was re-found, as was the clipped `runCountLabel`
   (needs 70 px, has 61 px).

### Known false positives

- `no_effect` from the server on:
  - `global.workspaceToolbarSpacer`, `evolve.runCountLabel`;
  - `workspace.evolve` while Evolve is already active;
  - Undo, Redo, Back and Forward with empty stacks.
- `clipped_text` on icon-only Editor ribbon buttons and on collapsed ribbon
  groups (`ribbonCollapsed_*`).
- `off_window` and `overlap` on hidden `QMainWindowTabBar[n]` dock tab bars.
- One devstral `wrong-doc` on `global.noticeHistoryButton`.

## Work for the next session

Do it in this order. Each task ends with its checks green. Report any
skipped check as skipped.

### Part A: server changes (GUI and MCP sources)

These tasks change executables. Build with the pinned kit (`gui/README.md`,
"Pinned Windows kit"), copy each changed exe into `bin/`, verify it with
`cmp`, and say which `bin/` files changed. Run `mcpDrift` after any catalog
change. Add a `planning/gui/DECISIONS.md` entry if behaviour changes
(next free D number). Record each fixed ledger item with its validation.

**A1. Drop `structuredContent` on error results.**
`ToolRegistry::callResultJson` (`gui/mcp/toolregistry.cpp:30-35`) always
sends `structuredContent`. When `r.isError` is set:

- put the error object's JSON into the text content after the summary
  (keep three lines at most, or add a second text item);
- omit `structuredContent`.

Check callers that read `structured` from error results inside the server.
For example, `tools_export.cpp:54` and `tools_study.cpp:248` read
`r.structured` themselves. Those reads use the C++ `ToolResult`, not the
wire JSON, so they should be unaffected; verify it.

Update `gui/tests/test_mcpserver.cpp`, and `gui/mcp/python/test_mcp.py` if it
asserts on error `structuredContent`. Then delete the workaround: remove
`scripts/mcp-errfix-proxy.js` and point `opencode.json` at `bin/evolver-mcp.exe`
directly. Update `mcp.js` in the sweep: its `actError` reads
`structured.error` and must fall back to parsing the text.

Checks:
- `mcpServer` and `mcpDrift` unit suites;
- `gui/mcp/python/test_mcp.py`;
- one opencode call returning an error, which should show the real message.

**A2. `ui_act` returns when a popup or modal opens.**
In unattended mode (`gui/assist/agentdrive.cpp` around 601-680, `run`
lambda, `realOperate`), a click that opens a `QMenu` or a modal `QDialog`
runs `exec()` inside the call. The reply then waits until the window closes
(about 9 s per popup in the sweep, plus driver workarounds).

Detect a new popup or modal top-level window after the press. Use
`QApplication::activePopupWidget()`, `activeModalWidget()` or a
`QEvent::Show` filter, deferred with `QTimer::singleShot(0)`. Reply right
away with `effect.opened: {kind: "popup"|"modal", object_path, class}`.

Keep the second-request file-picker pattern working, since the brief and
`doc/agent/testing.md` describe it. Update that doc section.

Also add a dismissal path for popups. One option: a new `ui_act` action
`dismiss`, which sends Escape to `activePopupWidget()` or
`activeModalWidget()` (test mode with real input only). The other option:
make real-input presses outside a popup close it, as Qt does for real mouse
input.

Extend `--verify-ui-real-input` with a QMenu button and a modal dialog
fixture.

**A3. Engine reads never stall.**
Find why `state_get` and `history_get` (`gui/mcp/tools_core.cpp`; `busy` at
line 35) do not answer while a Design command dialog is open. Suspects:

- a nested event loop in the dialog;
- the preview engine holding the workspace;
- the reply being queued behind the dialog.

The tools should answer from the last published snapshot or return
`{"error":"busy","reason":...}` within 20 s at most (MR-4 says job tools
return within 20 s). Add a route check: open a Design command dialog
through `ui_act`, call `state_get`, and expect an answer or `busy` within 2 s.

**A4. `covered_by` is never empty.**
In `realOperate`, when `inputHit` returns null:

- report `covered_by: "(nothing: point outside any visible widget)"`, or
  return a distinct error `target_outside_window` with the point and the
  window rect;
- keep `covered` for a real occluder.

Then reproduce finding 3 (Domed tank Cancel) and fix the dialog geometry if
it is a real layout bug, for example the dialog extending past the viewport
at 1280x800.

**A5. Test-mode write isolation.**
`main.cpp:710` makes `<profile>/workspace` the only writable project folder,
but Editor Save (`gui/ide/editorworkspace.cpp:769-800`, `save`, `saveAs`,
`saveAll`) wrote `fe/cube.fe`. In test mode, refuse writes outside
`<profile>/` everywhere a document is saved:

- Editor Save, Save As and Save all, plus Format followed by save;
- Design Save;
- snapshot and export dialogs;
- checkpoints.

Choose one behaviour: either "Save As into the workspace" or an error the
sweep can see. Look for a central file-policy helper first
(`assisthostimpl.cpp:236` already builds the workspace path); do not scatter
checks.

Route check: open a model outside the profile in test mode, press Save, and
expect the file unchanged and a visible refusal. Afterwards the launcher can
pass the repo datafile directly again; keep the copy anyway as defence in
depth.

**A6 (optional). Layout check noise.**
In `ui_capture` checks, skip:

- `QMainWindowTabBar` children that are hidden or belong to tabified docks
  not shown;
- buttons with `toolButtonStyle == Qt::ToolButtonIconOnly`;
- labels that elide on purpose.

This removes the false positives listed above. Add unit fixtures.

### Part B: driver work (`scripts/control-sweep/`)

No rebuild is needed. Keep the unit tests green and add tests for new logic.

**B1. Use A2.** When `effect.opened` is present, treat the control as
"opened UI", dismiss it with the new dismissal path, and drop the 6 s and
3 s pending waits. Keep the old pending path as a fallback for older builds.

**B2. Reach more controls (known limit 1).**
- **Docks and panels.** For each workspace, open each panel or dock selector
  (`evolve.panelSelector_*`, `evolve.drawerSelector_*`, Design docks) and
  sweep the controls that appear. Use `ui_snapshot` after opening, and
  remember which opener reveals each control so that the repro steps include
  opening it. Restore by closing the panel.
- **Menus.** Inventory menu-bar actions (`ui_inventory` rows of class
  `QAction` under a `QMenuBar`) and trigger enabled ones through
  `object_path`. Apply the same skip list to the action text.
- **Dialog contents.** When a control opens a dialog, optionally sweep the
  dialog's catalogued fields one level deep before cancelling, behind
  `--depth 2`.
- **Uncatalogued widgets.** Sweep them through `object_path`, with the
  `uncatalogued` kind recorded once (`ui_inventory record_missing`, card 10
  behaviour). The judge has no documentation for these, so classify them by
  server findings only.

**B3. Better values for `set` and `select` (known limit 2).**
Read `ui_describe` `inputs[].range` and `meaning` for set values: pick an
in-range value that differs from the current one. For `select`, read the
items from the snapshot `value` or `ui_inventory` combo rows and choose a
different item, then restore it. Hints in `controls.json` still win.

**B4. Fewer false positives (known limit 4).**
- Do not record `no_effect` when the catalog entry's `what` or `how` says
  the control is a label or spacer, or when the control was already in the
  target state (`workspace.*` whose value is already `true`).
- For Undo, Redo, Back and Forward, read the enabled state or the stack
  first, and skip with a reason when there is nothing to do.
- Leave the decision to the judge only when the server warning conflicts
  with a documented no-op.

**B5. Quote matching.**
The 3 rejected devstral answers quoted JSON with `\"` unescaped. Either:

- render the RESULT and NEW HISTORY lines without JSON escaping (for
  example `key=value` text) so quotes appear literally, or
- tell the model to quote only plain words.

Keep exact-substring validation. Do not loosen it.

**B6. Full real runs.**
- devstral-64k over Evolve, Design and Editor with the default 60-minute
  budget.
- One run with `--model qwen3:latest` for comparison: verdict agreement with
  devstral, rejection rate and time.

Report controls visited, verdict counts, rejected answers, wall time and
GPU memory (`nvidia-smi`; sample it as in the earlier runs).

Also run one real hang test, not just a kill. A test-only action that
blocks the GUI thread may already exist through `--verify-crash-capture`;
otherwise ask the user before you add one.

**B7. Vision pass.** Run `-Vision` on about 10 controls with devstral. Report
whether the model's layout opinions agree with the `ui_capture` checks.
Keep the results unverified.

**B8. Native dialogs (known limit 3).** Document which controls open native
(non-Qt) windows, from the pending-call recoveries that find no new Qt rows.
Add them to the skip list with reasons. Do not drive native windows.

### Part C: wrap-up

- Rerun a full stub sweep and a devstral Evolve sweep on the final build.
  Compare against the numbers above.
- Write compact evidence to
  `planning/gui/validation/control-sweep/checks.txt`. Raw packs stay in
  `build-gui-main/`.
- For each reproduced finding, mark the session ledger entry
  `Triage: reproduced`, then merge with
  `bin/evolver-gui-unit.exe --merge-ledger planning/gui/fix-ledger.md <session.md>`.
  Do this only after reproducing each finding by hand.
- Update `scripts/control-sweep/README.md` (limits and flow),
  `doc/agent/testing.md` (popup and modal reply, dismissal, isolation), and
  `gui/README.md` and `user-guide.html` if user-visible behaviour changes.
- Do not commit or push unless the user asks.

## Rules that still apply

- Never touch the user's desktop: no cursor moves, no `SendInput`, no focus
  stealing. Windows stay at `-qwindowgeometry 1280x800+-4000+-4000`. Never
  use the offscreen or minimal Qt platform.
- Kill only GUI PIDs that you started, taken from the profile's discovery
  record.
- Test data stays in the profile or `<profile>-data/`, never in `fe/` or
  `doc/`. Check `git status --short fe/ doc/` after every sweep.
- Model text never enters `repro_steps`.
