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
checks. Leave foreground ownership and the system cursor to the user.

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
