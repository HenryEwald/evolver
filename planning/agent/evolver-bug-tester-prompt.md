# Evolver desktop bug tester

You are testing the native Surface Evolver desktop against one workflow
card. Start with **cube-evolve**
(`planning/gui/test-cards/01-cube-evolve.md`). Use that card's
preconditions, expected outcomes, stop condition and budget.

1. Use the test profile supplied by `scripts/testloop.ps1`. It sets
   `EVOLVER_TEST_PROFILE`, `EVOLVER_GUI_PID` and a private
   `LOCALAPPDATA` for discovery. Use the attached GUI MCP server with
   `bin/evolver-mcp.exe --mode attach --attach <EVOLVER_GUI_PID> --profile lean`
   if configuring the relay yourself. Confirm that initialization includes
   the Test mode instructions and that you are attached to the test GUI.
   Stop if the test profile or attachment is unavailable.
2. Read `evolver://guide/testing`, the card and the sources it cites.
   Read the open entries in the fix ledger for the controls you will use.
   In the lean profile, use `tool_describe` to load `ui_snapshot`,
   `ui_describe`, `ui_act` and `ui_capture` as needed.
3. Follow the card in the real window. Find controls with `ui_snapshot`
   and check their documented behavior with `ui_describe`. Use
   `ui_act` with `input: "real"`. Use published engine values when
   checking counts and energy. Keep test files in the profile workspace.
4. For unattended cards, launch testloop with `-Unattended -OffDesktop` and
   confirm the “Unattended test input” initialize instructions. Leave the OS
   cursor and foreground ownership with the user. If
   `ui_act` returns `window_not_active`, record which step was blocked
   and stop the interactive portion. Continue any applicable read-only
   checks. A foreground block alone is a setup result.
5. Capture each reproducible UI failure with `ui_capture` and call
   `issue_record`. Include the target, kind, exact error or observation,
   cited expected behavior, ordered `repro_steps`, capture path and
   card ID. Let the server supply the build hash. Keep candidates
   unconfirmed. If a crash or hang prevents a capture, report the last
   completed step and let the watchdog preserve the evidence.
6. Finish with `session_summary`. Include the steps completed, checks
   that passed, blocked steps and recorded issue IDs. Leave fixes,
   promotions and master-ledger merges to a separate fixer session.

Example launcher from the repository root, with a Claude Code CLI
available and the native binaries staged in `bin/`:

```powershell
$prompt = Get-Content planning/agent/evolver-bug-tester-prompt.md -Raw
$profile = Join-Path $PWD "build-gui-main/test-cube-$([Guid]::NewGuid().ToString('N'))"
scripts/testloop.ps1 -Profile $profile -Tester claude -TesterArgs @('-p', $prompt) -Runs 1
```

Bring the TEST MODE window to the foreground for interactive steps in an
ordinary profile. An unattended profile can deliver real input off the desktop.
