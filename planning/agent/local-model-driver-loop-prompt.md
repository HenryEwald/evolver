# Task: control-sweep driver loop for local Ollama models

You are setting up a driver that sweeps the Evolver desktop GUI control by
control and records what is broken, with evidence. Light local models
(Ollama, 8B to 24B) do the judging. A later frontier session reviews the
evidence and makes the fixes. You build the driver and prove it runs. You do
not fix GUI bugs.

## Why a driver, not an agent

Two local models were tried as free-running testers through opencode
(`scripts/testloop-ollama.ps1`, `opencode.json`, `scripts/mcp-errfix-proxy.js`).
The plumbing works: the GUI starts off-desktop in test mode, the MCP server
attaches, and tool calls reach the GUI. The models do not work as agents:

- `devstral-64k` (24B) reads the files, then ends its turn without calling the
  GUI tools. Seen twice.
- `qwen3:latest` (8B) made one bad `ui_snapshot` call, then called
  `session_summary` listing steps it never ran. A fabricated pass is the worst
  failure for a bug tester.

So the code owns the loop, the bookkeeping and every MCP call. The model never
decides what to do next and never writes the summary. It answers one narrow
question per control and returns a small JSON object.

## Read first

1. `AGENTS.md` at the root, `gui/AGENTS.md`, `gui/mcp/AGENTS.md`, `CLAUDE.md`.
2. `doc/agent/testing.md` (test mode, finding kinds, unattended input, file
   picker handling, `--merge-ledger`).
3. `planning/agent/2026-12-11-mcp-test-mode-plan.md` (what `ui_act`,
   `ui_inventory`, `ui_capture` and `issue_record` do).
4. `planning/gui/test-cards/` (cards 01 to 10) and `planning/gui/fix-ledger.md`
   (read the open entries so you do not re-record known bugs).
5. `gui/tests/testmode_tester.py` (a working raw JSON-RPC client for
   `evolver-mcp.exe`; copy its framing).
6. `scripts/testloop.ps1`, `scripts/testloop-ollama.ps1`, `opencode.json`,
   `scripts/mcp-errfix-proxy.js`.
7. Get exact tool schemas from the server with `tool_describe`; do not guess
   argument names. Run `bin/evolver-mcp.exe --mode attach --attach <pid>
   --profile lean` against a test GUI and read `tools/list`.

## Hard constraints

- Never touch the user's desktop. Launch the GUI the way `testloop.ps1` does:
  `--test-mode <profile> --test-unattended`, window at
  `-qwindowgeometry 1280x800+-4000+-4000`. Never move the OS cursor, never use
  `SendInput`, `mouse_event` or `SetCursorPos`, never take focus. Never use an
  offscreen or minimal Qt platform. Use `input: "real"` for `ui_act`.
- Write only inside the test profile and under the new files you add. Other
  sessions have uncommitted edits in `gui/` and `planning/`. Do not edit or
  reformat files you were not asked to change. Do not change the GUI or MCP
  server sources. If you think a server change is needed, record it as a note
  in the handoff and stop short of making it.
- Do not commit or push. Leave new files untracked.
- If you do rebuild any executable, copy it to `bin/`, verify with `cmp`, and
  say which `bin/` files changed (root `CLAUDE.md`). You should not need to.
- Test data and captures stay in the profile workspace, never in the repo's
  `fe/` or `doc/`.
- Skip controls that can damage the machine or leave the profile: quit,
  close-app, delete or overwrite outside the profile, update or network
  actions, anything that launches an external program. Keep the skip list in a
  data file with a reason per entry, so a reviewer can audit it.

## What to build

Put the driver in `scripts/control-sweep/`. Use Node (it is on PATH and
`mcp-errfix-proxy.js` already uses it) or PowerShell. Do not add a Python
dependency, since the user's Python is not on the shell PATH. Suggested files:
`sweep.js` (entry), `mcp.js` (stdio JSON-RPC client), `judge.js` (Ollama
call), `controls.json` (skip list and per-control hints), `report.js`
(evidence pack writer), and a short `README.md`.

### Deterministic part (no model)

For each control the driver does the work itself, with a per-control timeout
and a global time budget:

1. Enumerate controls with `ui_snapshot` (paginate if the server limits
   results) and `ui_inventory`. Group by workspace. Visit workspaces by
   activating their navigation controls the same way a user would. Record
   which workspaces were reached.
2. For each control: `ui_describe` for the documented behavior, a before
   state (`ui_snapshot`, `state_get` or the equivalent small state call, and
   a `ui_capture` of the control or its window), `ui_act` with
   `input: "real"`, then an after state and an after capture. Take the
   `effect` field from `ui_act` as the primary observation.
3. Use the server's own findings first. `ui_act` and `ui_capture` already
   report covered, `small_target`, `no_effect`, `window_not_active` and
   layout problems. Map them to the finding kinds in `doc/agent/testing.md`
   without asking a model.
4. After each control, return the GUI to a known state (close dialogs and
   popups, return to the starting workspace) so one failure does not poison
   the rest. If a modal blocks, press its documented dismiss control through
   `ui_act`. If a file picker leaves the trigger call pending, follow the
   second-request pattern in `doc/agent/testing.md`.
5. Detect GUI death or hang (process exit, MCP connection closed, a call
   exceeding its timeout). Record it with the last completed control and the
   crash folder, restart the GUI on a fresh profile copy, and resume at the
   next control. Reuse the `crash/` handling that `testloop.ps1` reads.
6. Checkpoint progress to `sweep-state.json` after every control. A rerun
   resumes where it stopped and never repeats a control already judged.

### Model part (narrow, one shot)

For each control that the deterministic checks did not already classify, make
one chat call to Ollama's `/api/chat` (`http://localhost:11434`) with:

- `format` set to a JSON schema, `stream: false`, `temperature: 0`, no tools,
  `think: false` where supported, `num_ctx` no larger than 16384.
- A prompt under about 1500 tokens: the control's catalog id and label, its
  `ui_describe` text, the `ui_act` effect object, the before and after state
  diff (trimmed), and the list of finding kinds with one-line definitions.
- A required answer such as
  `{"verdict":"ok|no_effect|broken|unclear","kind":"<one finding kind or null>","observation":"<one sentence quoting the evidence>","quote":"<exact substring of the supplied evidence>"}`.

The driver validates every answer. Reject and retry once, then mark `unclear`:

- the JSON must match the schema,
- `quote` must be an exact substring of the evidence that was supplied (this
  is the guard against invented findings),
- `verdict: ok` may not accompany an error string in the evidence.

If a model has vision (`devstral-64k` lists it), an optional second pass may
send the after-capture PNG for `layout` checks only. Keep it behind a flag and
report the model's confidence as unverified.

Make the model name a flag (`--model`, default `devstral-64k`). Check VRAM
use with `ollama ps` before a long sweep. These models run about 65% GPU and
35% CPU at 64k context; the small `num_ctx` above keeps them faster.

### Recording

- Every `broken`, `no_effect`, `layout`, `covered`, `small_target`, `crash` and
  `hang` finding goes through the server's `issue_record` with `triage:
  "unconfirmed"`, `repro_steps` built from the driver's own action log (never
  from model text), the capture path, a card or sweep ID, and the exact
  observation. Let the server add the build hash.
- Do not record `ok` and `unclear` as issues. Put them in the evidence pack.
- The driver, not the model, writes the `session_summary`: counts of controls
  visited, skipped (with reasons), ok, flagged, unclear, and the issue IDs.

### Evidence pack for the frontier reviewer

Write to `<profile>/workspace/sweep-<timestamp>/`:

- `index.md`: one table row per control with workspace, control id, verdict,
  kind, one-line observation and links to evidence. Flagged controls first.
- `controls/<safe-id>/`: `describe.json`, `act.json` (request and response),
  `before.png`, `after.png`, `diff.json` and `judge.json` (prompt, raw model
  reply, validation result).
- `unclear.md`: everything the models could not classify, for a human or
  frontier pass.
- `ledger/`: the session ledger files from `issue_record`, ready for
  `bin/evolver-gui-unit.exe --merge-ledger planning/gui/fix-ledger.md
  <session.md>`. Do not run the merge. The fixer session reproduces entries
  first.
- `run.json`: build hash, model, flags, start and end time, GUI restarts,
  skipped controls.

## Launcher

Add `scripts/control-sweep.ps1` as the one entry point. It starts the GUI the
same way `testloop.ps1` does (reuse that script's profile, discovery and crash
logic rather than copying it, if you can do so without editing it), then runs
the driver with `--model`, `--workspaces`, `--max-minutes` and `--resume`
parameters. Default budget 60 minutes. Print the evidence pack path at the
end.

## Validation (required before you say done)

1. Unit tests for the parts that need no GUI: the answer validator (reject a
   quote that is not a substring, reject `ok` beside an error), the resume
   logic, and the finding-kind mapping. Run them.
2. A dry run with a stub judge (no Ollama) over at least two workspaces on a
   real off-desktop test GUI. Show the evidence pack, and show that a rerun
   with `--resume` skips judged controls.
3. A real run with `devstral-64k` over at least one workspace (the Evolve
   workspace with `fe/cube.fe` is a good start). Report controls visited,
   verdict counts, how many model answers failed validation, wall time, and
   GPU memory.
4. A fault test: make the driver survive a killed GUI mid-sweep (kill the
   `evolver-gui.exe` process by PID for the profile you started; never any
   other process) and show that the crash is recorded and the sweep resumes.
5. Compare against what is in `planning/gui/fix-ledger.md`: list which open
   entries the sweep re-found and which findings are new. State any false
   positives you saw.
6. Confirm the desktop stayed untouched: the sweep used `input: "real"` with
   the unattended profile, with no `window_not_active` blocks caused by your
   code.

## Report back

Give: files added, how to run it (two example commands), the validation
results above with real numbers, known limits (controls the sweep cannot
reach, for example native dialogs), and anything you recommend changing on
the server side (for example dropping `structuredContent` on `isError`
results, which today forces `scripts/mcp-errfix-proxy.js` for opencode). Say
plainly what you did not verify. Do not claim a pass for a step you did not
run.
