# Control sweep

Sweeps the desktop GUI one control at a time and records what is broken,
with evidence. The driver owns the loop, every MCP call and the bookkeeping.
A local Ollama model only answers one question per control: does the
observed effect match the documented behaviour? The answer is checked
before the driver uses it. The brief is
`planning/agent/local-model-driver-loop-prompt.md`. The tester contract is
`doc/agent/testing.md`.

## Run

```powershell
# Real run: Evolve workspace with fe/cube.fe, devstral judge, 60 minute budget
scripts/control-sweep.ps1 -Model devstral-64k -Workspaces evolve

# Dry run without Ollama over two workspaces, then resume the same sweep
scripts/control-sweep.ps1 -Judge stub -Workspaces evolve,design -Limit 10
scripts/control-sweep.ps1 -Judge stub -Workspaces evolve,design -Limit 20 -Resume
```

Parameters: `-Model`, `-Judge ollama|stub`, `-Workspaces` (comma list of
`evolve`, `design`, `editor`), `-MaxMinutes` (default 60, counted across
restarts), `-Resume` (newest profile under `build-gui-main/control-sweep/`
unless `-Profile` is given), `-Datafile` (default `fe/cube.fe`; the launcher
creates the profile with its marker, copies the datafile to
`<profile>/workspace/` and passes the copy as `--model`, because test mode
refuses writes outside the profile and Editor Save, Format and Design Apply
write the open file), `-MaxRestarts`,
`-Limit` (controls per workspace and phase), `-Only` (comma list of catalog
ids), `-Vision`, `-Depth 2` (also set catalogued fields inside dialogs that a
control opens), and `-NoMenus`, `-NoUncatalogued`, `-NoRevealed` to leave out
those phases.

The launcher calls `scripts/testloop.ps1 -Runs 1 -Unattended -OffDesktop`,
so the GUI starts with `--test-mode <profile> --test-unattended` at
`-qwindowgeometry 1280x800+-4000+-4000`. `testloop.ps1` supplies the
GUI's PID and the profile to `sweep.js`. If the GUI dies or a UI call times
out, `sweep.js` records the incident and exits with code 3.
`testloop.ps1` then stops the GUI and writes its own crash entry. When the
GUI itself writes crash or hang evidence (a dump after 10 s without a GUI
heartbeat), `testloop.ps1` stops the driver at once; the launcher counts the
new report as a restart. The launcher deletes `settings.ini`,
`preferences/` and `checkpoints/` from the profile, starts a new GUI and
reruns with `--resume`. On its first call to the new GUI, the driver records
the incident with `issue_record`. To test this path, pass
`-FirstGuiArgs @('--verify-hang-capture', DIR)`: the first GUI blocks its
thread for 12 s after the first `ui_snapshot`. testloop allows the budget
plus 10 minutes, so the driver stops at its own budget first.

`sweep.js` can also attach to a GUI you started yourself. Pass
`--profile DIR --gui-pid PID` and set `LOCALAPPDATA=DIR/local` so that the
relay finds the discovery record.

## What happens per control

1. Enter the workspace with `ui_act go_to_workspace` (`input: "real"`).
   Capture the window with layout checks. Save the full `ui_inventory`. List
   the controls with `ui_snapshot` and describe them with `ui_describe`.
2. Skip the control if `controls.json` lists it, if it is disabled or has no
   `act`, or if it needs a value that the driver cannot choose. Every skip
   has a reason in `index.md` and `run.json`.
3. Before the action, read `ui_snapshot`, `state_get`, `history_get` and
   `ui_inventory`. Capture the window (`before.png`) and the control
   (`control.png`, with layout checks).
4. Run `ui_act` with `input: "real"`. A press that opens a menu, popup or
   modal dialog replies at once with `effect.opened`; the driver closes the
   window with `ui_act` `dismiss` (Escape) and falls back to pressing
   Cancel, Close, No, Dismiss or Done. Builds without `effect.opened` keep
   the older path: a call still pending after 6 s gets a second request on
   the same connection, then a workspace switch.
5. After the action, read the same state again and capture `after.png`.
   Then compute `diff.json`.
6. Classify the control. Server findings come first: `covered`,
   `small_target`, `no_effect` (ignored when the call was held by a popup),
   `target_outside_window` (`layout`) and `window_not_active` or
   `window_blocked` (`blocked`, environment). Workspace buttons already
   active are skipped; labels and spacers with a trigger act are `ok`;
   Undo, Redo, Back and Forward go to the judge with a documented no-op
   line. Layout checks on the control's capture are recorded separately
   from the action's verdict. Anything else goes to the judge.
7. Restore the GUI. Dismiss new dialogs, toggle or set the value back and
   return to the workspace. Then record any flagged finding with
   `issue_record` (`triage: unconfirmed`, `repro_steps` from the driver's
   action, capture path, card `control-sweep-<stamp>`). Checkpoint
   `sweep-state.json`.

After the catalogued controls of a workspace, three more phases run:

- revealed: controls that appeared after another control ran (panels,
  docks, drawers); the opener is replayed and kept in `repro_steps`;
- menus: each menu-bar menu is opened and each enabled action is triggered
  through its `object_path`; submenus, disabled actions and the
  `menu_skip` patterns in `controls.json` are skipped with a reason;
- uncatalogued: `ui_inventory record_missing` once per workspace, then
  buttons and check boxes without a help entry are pressed and classified
  by server findings only.

Set and select values come from a hint in `controls.json`, else from the
range in `ui_describe` `inputs[]`.

The engine reads `state_get` and `history_get` have a 5 s timeout and do
not count toward hang detection. With a dialog open, `history_get` answers
and `state_get` returns `busy` with the dialog named. A UI call that times
out counts as a hang.

## Judge

`judge.js` sends one `/api/chat` request with a JSON schema in `format`,
`stream: false`, `temperature: 0`, `think: false` and `num_ctx: 16384`. The
evidence is trimmed to 4500 characters. The model replies with
`{"verdict","kind","observation","quote"}`. `classify.js` rejects the reply in
these cases:

- it does not match the schema,
- `quote` is not an exact substring of the evidence (a quote of several
  `key=value` fields joined by `; ` passes when each field is one),
- the verdict is `ok` but the evidence carries an error string.

The driver retries a rejected reply once, then marks the control `unclear`.
Model text never reaches `repro_steps`. `-Vision` sends `after.png` for a
layout opinion, which is stored as `vision.json` with
`confidence: "unverified"` and never recorded as an issue. On 2026-12-11,
devstral-64k called all 7 screenshots it was shown free of layout problems.
It missed the clipped Run count label that `ui_capture` measured (61 of
70 px) and described an error message that was not there. Use the
`ui_capture` checks.

## Evidence pack

The pack goes to `<profile>/workspace/sweep-<stamp>/`:

- `index.md`: one row per control, flagged rows first. It also lists window
  layout checks, workspaces, crashes and hangs, engine read timeouts and
  skips.
- `controls/<workspace>.<id>/`: `describe.json`, `act.json` (request,
  response and recovery steps), `before.png`, `control.png`, `after.png`,
  `diff.json` and `judge.json` (prompt, raw replies and validation).
- `unclear.md`: the controls the judge could not settle.
- `ledger/`: the session ledger files written since the sweep started, ready
  for `bin/evolver-gui-unit.exe --merge-ledger planning/gui/fix-ledger.md
  <session.md>` after each entry is reproduced. The sweep never merges.
- `run.json`: the GUI build hash, model, flags, times, GUI starts, counts,
  incidents, issues and skips.
- `workspace-<ws>/`: `inventory.json` and `window.png`.
- `sweep-state.json`: the checkpoint read by `--resume`.

## Tests

```sh
node --test scripts/control-sweep/test/sweep.test.js
```

These cover the answer validator, the finding-kind mapping and the resume
logic.

## Limits

- Controls in collapsed panels and closed docks are reached only when an
  earlier control opens them (revealed phase). Dialog fields are swept only
  with `-Depth 2`, and a dialog's OK or Apply is never pressed.
- `set` and `select` acts need a hint or a documented range or item list.
- Native (non-Qt) dialogs and the OS file picker are not reachable.
- The `no_effect` warning is taken from the server as it comes. A command
  with nothing to act on in the loaded model (for example Fit surface and
  constraints on a model without constraints) shows up as `no_effect`.
- Layout checks skip icon-only buttons and the dock tab bars QMainWindow
  parks outside the window, and measure text under an icon at the full
  button width. Review the remaining layout rows before you file them.
