# GUI quality campaign: charter

This charter is the fixed brief for every session of the campaign. Sessions
change it only to correct an error, and they record the reason in the ledger.

## Objective

Make every existing feature of the desktop GUI (`gui/`, `evolver-gui.exe`)
work correctly, look right, and stay usable. Test it the way a person uses it:
mouse clicks on ribbon, menu, toolbar and dock controls, keyboard shortcuts,
keyboard-only navigation, dialogs, drags in the viewport, and window resizing.
Cover these paths at every supported window size and scale factor, in each
theme and presentation, and with each kind of model. Find defects, fix them at
the narrowest responsible layer, prove each fix with a real-window check, and
repeat until the definition of done holds.

Scope is the current feature set. Do not add features. Fixing broken behavior,
layout, wording, focus order, shortcut conflicts, tooltips, empty states and
error messages of existing features is in scope. Engine changes are out of
scope (see the 2.70a rule below). Changes to the GUI side of the protocol or
to the fluid physics are in scope only when a GUI defect cannot be fixed
without them, and they then follow every rule in `gui/AGENTS.md` (protocol
additions are optional and additive, a decision entry for each non-trivial
choice, physics changes need their gates).

## Rules

- Follow `AGENTS.md`, `gui/AGENTS.md`, `gui/ARCHITECTURE.md` and the
  decisions in `planning/gui/DECISIONS.md`. Cite a decision (D-nnn) instead of
  re-arguing it. Add a decision entry for a new non-trivial choice.
- Work only in this worktree, on branch `gui-qa-loop`. Commit each finished
  step there with a Conventional Commit message (`fix(gui): ...`,
  `test(gui): ...`). Never push, merge, rebase, amend published history,
  force anything, or touch another checkout or branch.
- Another agent is migrating the engine to Surface Evolver 2.70a on branch
  `engine-2.70` in the main checkout. That work owns `src/`, `fe/`, `doc/` and
  the engine side of the bridge. Do not fix engine or migration defects
  here: record them in the ledger as `engine-2.70` defects with a minimal
  reproduction, and test the GUI around them. A GUI fix that needs an engine
  change waits for that work; mark the row BLOCKED with the reason. Never
  merge or cherry-pick from `engine-2.70` yourself; the user merges.
- Use build directories private to this worktree: `build-qa-native` (engine,
  TDM-GCC 10.3) and `build-qa-gui` (GUI, Qt 6.8.3 with MinGW-w64 GCC 13.1.0).
  Never mix the two kits. Set `-DEVOLVER_OUTPUT_DIRECTORY` for the engine tree
  so nothing is written to the repository `bin/`.
- Real windows only. Never use the offscreen or minimal Qt platform, a
  software renderer or the mock engine for a check that needs real graphics or
  the real engine. Report a check that could not run as blocked, not as passed.
- The user may be using this computer. Place windows off the desktop
  (`-qwindowgeometry WxH+-4000+-4000`) and never over the user's screen. Routes
  that need keyboard focus run serially; if one fails only for focus while
  another window holds the foreground, rerun it once and record the retry.
- Every fix gets a check that fails before the fix and passes after it: a
  `verify_<name>.cpp` route (listed in `CMakeLists.txt`, `main.cpp` and
  `planning/gui/validation/regression-routes.txt`) or a unit test in
  `gui/tests/`. Keep the failing first attempt in the evidence.
- Never weaken, skip or delete an existing check to make it pass. If a check
  is wrong, fix it and explain why in the commit and the ledger.
- Commit compact text evidence under `planning/gui-qa/evidence/<id>/`
  (`checks.txt`). Screenshots and raw transcripts stay untracked in the build
  tree. User-visible behavior changes also update `gui/README.md` and
  `gui/user-guide.html`.
- Do not publish, package or install anything. Do not change user-level
  Claude Code settings, the loop tooling in `tools/session-loop/`, or files
  outside this worktree.

## Test dimensions

Each scenario names the dimensions it covers. The full product of all
dimensions is far too large to run, so the campaign uses this policy:

- Every control and shortcut runs at least once on each input path that
  reaches it.
- All pairs of values across the dimensions run for each control family
  (pairwise coverage, generated and recorded in the ledger).
- The full product runs for the high-risk combinations: layout and rendering
  against every window size, scale factor and theme.

Dimensions:

| Dimension | Values |
|---|---|
| Window size | 1024x640, 1280x720, 1366x768, 1600x960, 1920x1080, 2560x1440, and a resize sweep from small to large and back |
| Scale factor | `QT_SCALE_FACTOR` 1, 1.25, 1.5, 2 |
| Theme | each theme the GUI offers (inventory it) |
| Presentation | Studio (default), Legacy |
| Workspace | each workspace and dock layout the GUI offers (inventory it) |
| Input path | ribbon or toolbar click, menu, keyboard shortcut, command search, context menu, console command, keyboard-only (Tab, arrows, Enter, Esc) |
| Model | none loaded, string (`fe/` string sample), soap film (`cube.fe`, `mound.fe`), quadratic (`quad*.fe`), simplex (`simplex3.fe`), torus (`twointor.fe`), large (`100grain.fe`), a fluid design (`.evfd` template) |
| Engine state | idle, busy (long `g`), after a recoverable engine error, after reload, after the engine process exits |

## Defect classes

Record each defect in the ledger with a severity.

- S1: crash, hang, data loss, wrong number shown, a command sent that the
  user did not ask for, or a command not sent that the user asked for.
- S2: a control that does nothing, the wrong enabled state, a broken
  shortcut, a dialog that cannot be completed or closed, broken keyboard
  navigation, a stale display after a state change.
- S3: a clipped, overlapping, off-screen or truncated control or label;
  unreadable contrast; misalignment; a layout that breaks at a supported size
  or scale; a missing or wrong tooltip, status text or error message.
- S4: cosmetic inconsistency in spacing, wording or icons.

## Method

Work in phases. Later sessions return to earlier phases whenever a fix could
affect them.

0. Bootstrap. Build the engine and GUI in this worktree, run the unit tests
   and the full regression batch (`planning/gui/validation/regressions.ps1
   -Build build-qa-gui -Engine build-qa-native/bin/evolver-engine.exe -Out
   build-qa-gui/regressions`), and record the exact commands, durations and
   the baseline result in the ledger's Environment section.
1. Inventory. Build the scenario matrix in the ledger from the code:
   every `ActionSpec` in `gui/actions.cpp`, every menu, ribbon tab, toolbar,
   dock, dialog, context menu, shortcut (find conflicts), workspace and theme.
   Cross-check it with `gui/commands/coverage.csv`. Generate the pairwise
   combinations for each control family and add them as matrix rows.
2. Exploration harness. Add a real-window route that crawls the production
   window the way a person would: for each window size and scale factor it
   visits each workspace, triggers each enabled action through its user path,
   opens and closes each dialog with the keyboard, and records findings. It
   detects crashes, hangs (no event-loop progress for a set time), Qt
   warnings, engine errors that the action did not expect, dialogs that do
   not close, focus traps, widgets clipped by or outside their window,
   overlapping sibling widgets, elided or truncated text, and controls whose
   enabled state disagrees with the capability map. It saves a screenshot per
   state under the build tree. Keep it deterministic and fast enough to run
   per session.
3. Scenario routes. Write human workflows as routes: open a sample, evolve,
   refine, change the view with mouse and keyboard, select elements, edit in
   the Editor workspace, run a script, save and reopen, undo where it
   applies, handle an engine error and recover, resize the window during
   work. Each route uses the production controls and compares engine state
   with a fresh CLI where `gui/AGENTS.md` asks for it.
4. Visual review. Look at the screenshots yourself with the Read tool, which
   shows images. Check each size, scale, theme and presentation for clipping,
   overlap, truncation, misalignment, contrast, empty states and spacing.
   Record each finding as a defect with the screenshot's state.
5. Fix loop. Take the highest-severity open defect. Reproduce it in a real
   window, add the failing check, fix the narrowest layer, run the new check,
   the routes that touch the same code and the unit tests, then commit. Run
   the full regression batch after every few fixes and at the end of every
   session that has the budget for it. A regression introduced by the
   campaign is an S1 defect.
6. Sweep. When no S1-S3 defect is open, run a full sweep: the unit tests,
   the full regression batch, the exploration harness over the full size,
   scale and theme product, and a visual review. Record it in the ledger's
   Sweeps section.

## Definition of done

Set `STATUS: DONE` in the handoff only when all of these hold, with evidence
in the ledger:

- Every scenario matrix row passed in the latest full sweep.
- No S1, S2 or S3 defect is open. Each open S4 defect has a recorded reason.
- The unit tests and the full regression batch pass, with known failures
  only where an existing decision accepts them.
- Two consecutive full sweeps, run in different sessions, found no new S1-S3
  defect.

Set `STATUS: BLOCKED` only when every remaining item needs a human: a tool to
install, a decision the charter leaves open, or desktop access that the
loop cannot get. State the exact request in the handoff. Work any item that
does not need the human before you block.
