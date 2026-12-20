<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 34 was the last worked session (interactive follow-up, 2026-12-19).
The relay was seeded on 2026-12-20; session 35 is the first relay session.

## Where things stand
- Branch `claude/admiring-dirac-vdqef6` at d197b00f plus the relay seed
  commit: main 59aeed97 merged into SE-FIT sessions 1-33 (18b76bd8), with
  session 34 Limit search display edits.
- 1a: delivered except screen 01/03 visual verdicts (partial).
- 1b: B1 done for limit search and grid. B2 for limit search has a qualified
  crossing with one replacement (session 33, Bo [0.375, 0.4375]). Grid
  retry_once exists (session 25). Fixture R and remaining B2 fault cases are
  not yet recorded as a complete set.
- Screens: 01 Partial, 02 Fail, 03 Partial (see
  `planning/gui/validation/se-fit-1a/screens.md`).
- Open ledger items: FIX-180, FIX-181 (check status), FIX-182, FIX-183.
- Uncommitted work: none.

## Next
1. Read GOAL.md, LEDGER.md, the SE-FIT entries at the top of STATUS.md and
   the last 60 lines of `planning/gui/validation/se-fit-1a/checks.txt`.
2. Build `evolver-gui` and `evolver-gui-unit` in `build-gui` (merged tree)
   and copy both into `bin/` with `cmp`. Check that `bin/evolver-engine.exe`
   hash matches the engine used in session 33-34 (B902069F...) or rebuild it
   in `build-native`.
3. Run the sweep routes not yet run on the merged tree (fluid-sweep,
   ui-sweep, critical-fill, design-workspace), then limit-search, gui-unit.
   Record results in checks.txt (session 35).
4. Screen 02/03 visual work from screens.md: structured dock evidence rows,
   02 heading with event subtitle, interval graphic shared with 03; then the
   top (+23 px) and dock (+64 px) offsets with the shared Design layout.
5. Close B2 with fixture R and the remaining fault cases from the plan.
6. Then start step 2 (A3, A4, B3...).

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`;
  `QT_ENABLE_HIGHDPI_SCALING=0` fails compact-size checks (test environment).
- `EVOLVER_VERIFY_LIMIT_RETRY=finish` lets the replacement search complete.
- `evolver-mcp` is not built in `build-gui` (`EVOLVER_BUILD_MCP=OFF`).
- Audit and replay helpers: `planning/gui/validation/se-fit-1a/*.py`.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes.
