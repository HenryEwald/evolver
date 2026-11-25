<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 0 (campaign seeded by the setup script; no work done yet).

## Where things stand
- Phase: 0 (bootstrap). Nothing is built in this worktree yet.
- Uncommitted work: none.

## Next
1. Read GOAL.md, LEDGER.md, AGENTS.md and gui/AGENTS.md.
2. Configure and build the engine in `build-qa-native` with TDM-GCC 10.3
   (`-G "MinGW Makefiles" -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON
   -DEVOLVER_BUILD_GUI=OFF -DEVOLVER_OUTPUT_DIRECTORY=<worktree>/build-qa-native/bin`,
   compiler `C:/TDM-GCC-64/bin/gcc.exe`). Run the CLI smoke check.
3. Configure and build the GUI in `build-qa-gui` with the pinned Qt kit
   (`gui/README.md`, "Pinned Windows kit"). Build `evolver-gui-unit` too.
4. Run the unit tests and the full regression batch against these builds.
   Record commands, durations and results in LEDGER.md (Environment,
   Sweeps: "baseline").
5. Start Phase 1: inventory the controls into the scenario matrix.

## Open defects (top by severity)
None recorded yet.

## Facts the next session needs
- The loop tooling and this campaign's charter come from
  `tools/session-loop/` in the user's main checkout; do not edit them.

## Warnings
None yet.
