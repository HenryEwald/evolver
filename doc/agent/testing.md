# Desktop workflow testing

Run one workflow card per MCP session. Start the desktop with
`--test-mode DIR`, using an empty directory or an existing test profile.
Check the title and status bar for TEST MODE. Use the profile's workspace
for test data and output. Read the card and its cited sources before acting.
The starting cards live in [planning/gui/test-cards](../../planning/gui/test-cards/).

Use `ui_snapshot` and `ui_describe` to find the controls a user would use.
Pass `input: "real"` to `ui_act`. Test profiles also accept inventory
object paths with real input. Real input delivers Qt events after a hit
test. If the window is minimized or another application owns the foreground,
record the blocked step in the summary and stop or continue with read-only
checks in ordinary test mode. Leave foreground ownership and the system
cursor to the user.

For unattended input, launch with `--test-mode DIR --test-unattended`, or
pass `-Unattended -OffDesktop` to `scripts/testloop.ps1`. Look for “Unattended
test input” in initialize. Keep using `input: "real"` with the same controls.
The test GUI hit-tests its own windows and honors its modal dialogs and popups.
It scrolls a panel to bring a control below the fold into view first, as a
user would, and reports `scrolled: true`. A press that opens a menu, popup or
modal dialog replies at once with `effect.opened` (`kind`, `object_path`,
`class`) while the window stays open. Operate the opened window, or call
`ui_act` with `action: "dismiss"` and no target to send Escape to it. For a
Qt file picker, inventory its `fileNameEdit`, set a path inside the profile,
then trigger the picker's Open or Save button.

`target_outside_window` means no part of the window lies under the
control's centre; `point` and `window_rect` are in the window's own
coordinates. `covered` names the widget that does. Error results put the
error object in a second text item after the summary, with no
`structuredContent`.

Test mode writes only inside the test profile. Save, Save As, exports,
snapshots, checkpoints and CSV files aimed elsewhere are refused with
“Test mode writes only inside the test profile” and nothing is written.
Settings go to the profile, not the Windows registry. Tools that read the
engine answer while a dialog is open: `history_get` always, and `state_get`
with `fields` limited to energy, area, counts and revision. Asking for
bodies, quantities or variables returns `busy` with the dialog named in
`reason`.

Capture each failure with `ui_capture`. Save the path and the exact
observation, including any error or warning. Look for the expected behavior
in the manual, this guide, the card or the control's `ui_describe` entry,
and quote the relevant part. If the expected behavior is uncertain, leave
the finding `unconfirmed`. A skipped prerequisite or a documented physical
limit belongs in the summary when it explains the result.

| Finding kind | Use it for |
| --- | --- |
| `broken` | A documented operation errors or returns the wrong result |
| `unusable` | A user cannot complete the documented steps |
| `wrong-doc` | The guide and the shipped control disagree |
| `covered` | Hit testing finds another widget at the control's target |
| `small_target` | A visible control falls below the input target threshold |
| `no_effect` | A user action has no observable effect |
| `uncatalogued` | An exposed interactive control lacks a help entry |
| `layout` | Clipped text, overlap, off-window or zero-size controls, or low contrast |
| `crash`, `hang` | The GUI exits abnormally or stops responding |

Call `issue_record` with the target, kind, observation, ordered
`repro_steps`, capture path and card ID. The test host records its executable
hash and writes to the session ledger. Use `ui_inventory` with
`record_missing` when the card explicitly calls for catalog coverage. Use
`session_summary` at the end even when the card found no defects. Record
findings for a separate fixer session. Leave implementation fixes for that
session.

The fixer reproduces each candidate on the stated build where possible,
repeats the documented user steps and verifies the expected outcome. Mark
the source ledger entry `Triage: reproduced` after confirming it. Merge
reproduced findings from a session file using the helper below. Source
session files retain the original evidence.

```powershell
bin/evolver-gui-unit.exe --merge-ledger planning/gui/fix-ledger.md <session.md>
```

The tester and fixer MCP prompts are `test-workflow-card` and
`fix-workflow-findings`. To supervise a tester process, run
`scripts/testloop.ps1` with the profile, tester executable and arguments.
The runner provides `EVOLVER_GUI_PID`, `EVOLVER_TEST_PROFILE` and the
profile's discovery location through `LOCALAPPDATA` to the tester process.
It records a crash, or a hang when the GUI thread stops answering for
10 s, in the profile's ledger with a native dump. The regression routes
`crash-capture` and `hang-capture` check both.
