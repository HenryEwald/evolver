# Engine overhaul relay: charter

This charter is the fixed brief for every session. Sessions change it only to
correct an error, and record the reason in the ledger.

## Objective

Carry out [the approved plan](../2026-12-25-engine-overhaul-plan.md): make the
shared engine as fast as it can reasonably go while every result keeps its
present physical meaning. The plan holds the task cards, the targets and the
rules. This file only says how the relay runs them.

## Isolation

- Branch `claude/engine-overhaul`, worktree `../evolver-engine-overhaul`. It
  was created new for this work and contains the fix-ledger relay's result.
- Nothing is committed on `main` or on any other branch. Other worktrees may
  belong to running relays or to the user: never build, edit or clean there.
- `build-baseline/` holds the frozen engine every comparison uses. Never
  rebuild, replace or delete it.

## Order

Tasks 1 to 34 in numeric order. A task is sized for one session, but it may be
handed over after any numbered step. Section 4 of the plan lists the two allowed reorderings. Close a phase with
`scripts/perf/gate.ps1 -Level phase`, the benchmark table and a ledger entry.

## Rules

- The plan's Global Constraints bind every task and are appended to each brief.
- Accuracy decides pass or fail. Speed targets do not, except that one-thread
  runs may not get more than 3% slower in phase H.
- Every fast path has a switch back to the old path and a mode that compares
  the two. Fast paths are the default once their card is done.
- Every new behavior gets a check that fails before and passes after. Never
  weaken, skip or delete a check, or re-record a baseline, to make a change
  pass.
- Broken tools, controls or features found on the way go in
  `planning/gui/fix-ledger.md`. Fix them here only if they block the task.
- Do not change `tools/session-loop/` (except the README section in Task 1),
  user settings, `.mcp.json`, or anything under `research/`.

## What only the user can do

List these in the handoff under "Needs the user" and keep working:

- merging the branch into `main`, pushing, packaging and installing;
- changing the visible default thread count in the GUI, MCP or sweeps;
- judging a case where `solve` finds a different, lower-energy shape;
- downloading or installing anything;
- replacing any approved numerical baseline outside this plan's own files.

## Definition of done

- `STATUS: DONE`: Task 34 is complete, all checks pass on a clean build,
  `summary.md` is written and `bin/` holds the final executables.
- `STATUS: BLOCKED`: no task can move without the user. State exactly what is
  needed. One blocked task is not enough while another allowed task remains.
