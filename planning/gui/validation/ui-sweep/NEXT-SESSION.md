# Next session: verify and land the ide-operational-c1 merge

Paste this into a new Claude Code session at the repository root.

---

Continue the GUI bug hunt from the 2026-12-06 sessions. Read first:
`CLAUDE.md`, `gui/AGENTS.md`, `planning/gui/validation/ui-sweep/bugs.md`
(rows 25-34 are this session's work), and your memory notes on
no-desktop-interference, Windows shell gotchas and the engine 2.70 merge.

## State at handoff

**main** (this tree) holds these commits since 92c3876d, each tested:

| Commit | Fix |
|---|---|
| 63f99aed | D-257: engine publishes Hessian/storage preconditions; GUI gates 24 actions (user-approved protocol addition) |
| 1e4d7d97 | Engine: `__velocity` writable again (2.70a made it read-only, broke Stability Show mode/Perturb); `move` prints its real step |
| e391eab0 | Saving a design to its own file cancels a stale live-datafile sync (Apply had written over fe/cube.fe, bytes identical) |
| f88a7c01 | output-settings route mirrors the shell's `autodisplay on` |
| 82c30e0b | agent-attach/mcp-* routes find the repo root; a Preferences refusal no longer hangs |
| 41add56b | regressions.ps1 `-TimeoutMinutes` (default 30, 0 = none), kills the route and its engine |
| 1b88950f | Reset layout shortcut Ctrl+Alt+L |
| 8b94766e | Toolbar Step/Run/Refine centred on the Windows kit (visual-styles: 92 failures to 2) |
| 1a6d02bb | sketch circle-gap tolerance 0.01 px |
| 8f0915dd | Each --verify-* run keeps its own checkpoint store; --verify-layout uses private settings |
| 5ea8591b | bugs.md rows 25-34 |

Results on main: `--verify-ui-sweep` 2203 PASS / 1 FAIL (row 14,
`model.new_facet`, low impact); gui-unit passes; real-engine protocol 59/59;
smoke passes. Routes now passing: critical-point, acceleration-ui,
output-settings, selection, layout, usability, checkpoints, agent-attach,
mcp-capture, the 17 design/fluid/tutorial routes. Still failing on main:
critical-fill 5 (needs the Windows foreground, run attended), visual-styles 2
(no 150% Design ribbon baseline; this machine is DPR 1.5), ide-math 1
(Editor ribbon label at 1280x800), and every ide-port-* failure (below).

`bin/` now holds: evolver-engine.exe and evolver.exe from
`build-native-270` (the tree bin matches; not `build-native`, which is
2.30c), evolver-gui.exe and evolver-gui-unit.exe from `build-gui-main`, all
verified with cmp. `bin/evolver-gui.exe.old` was deleted. Caveat: that GUI
build also compiled another session's uncommitted Editor edits (see below).
`evolver-mcp` (`.mcp.json` runs it from `build-mcp-s2b9`) was not rebuilt and
does not have the D-257 availability rules.

**Another session was editing this tree** during the session: uncommitted
changes to `gui/ide/editorworkspace.cpp/.h`, `gui/ideshell.cpp`,
`gui/verify_idenavigation.cpp`, `planning/gui/DECISIONS.md` (a D-258 agent
assist entry), `planning/gui/STATUS.md`, plus untracked
`planning/gui/agent-assist/` and `planning/gui/fix-ledger.md`. They are not
mine. Do not commit, revert or stash them; ask the user who owns them.

## Task 1: finish the ide-operational-c1 merge (user chose to merge)

The ide-port-* failures (24 routes, about 50 checks: lexer/grammar catalogs,
2.70a differences) are fixed on branch `ide-operational-c1` (27 commits,
including aa8eb86e "Reconcile the Editor with Evolver 2.70a"). The merge is
done and committed on branch **`merge-ide-c1`** (commit 3317c880) in the
worktree **`C:\Users\Henry\Documents\Research\evolver-merge-c1`**, not on main.
It was done there because main's working tree has the other session's edits
in the same Editor files.

Resolution choices (see the merge commit message): the branch's
`submitEditorSource` Editor pipeline and per-execution history; main's D-250
shared datafile (a .fe Apply is noted at send time with share on), D-244
handoff, D-252 notices and error banner, tutorial hooks, camera-commit
hiding, `caretElement()` with no argument, and both protocol tests.

Verified so far: engine and GUI build in the worktree (`build-native-270`,
`build-gui` there); real-engine protocol 60/60. The full regression batch was
stopped for travel after 12 routes; only `model` failed (2 checks, not yet
read: `build-gui/regressions/model/checks.txt` in the worktree).

Next steps:
1. In the worktree, read the `model` failures and compare with main's build
   (`C:\Users\Henry\Documents\Research\evolver\build-gui-main`) before calling them merge bugs.
2. Run gui-unit there: `ctest --test-dir build-gui -R gui-unit --output-on-failure`.
3. Run the batch there (PowerShell, from the worktree root):
   `planning/gui/validation/regressions.ps1 -Build build-gui -Engine build-native-270/bin/evolver-engine.exe -Routes <list> -TimeoutMinutes 20`
   with every route in `regression-routes.txt` except qa-*, bridge, shell,
   workflow and channel-physics. Focus on ide-*, ide-port-*, design/fluid,
   workspace-navigation, tutorial-*, critical-*, ui-sweep.
4. Fix merge regressions on `merge-ide-c1`, one commit per cause.
5. To land it: main must be clean of the other session's edits first (ask
   the user). Then `git merge --ff-only merge-ide-c1` on main (main has not
   moved past 5ea8591b unless someone committed since; if it has, merge
   main into merge-ide-c1 first). Rebuild `build-gui-main`, copy to `bin/`,
   cmp, and remove the worktree (`git worktree remove ../evolver-merge-c1`).

## Task 2: remaining items

- ide-math "every Editor ribbon label fits at 1280x800": check after the
  merge lands, since both the branch and the other session change the Editor.
- visual-styles (e): baselines exist only for scale 1 and 2
  (`planning/gui/validation/button-roles/baseline/windows/`). Ask the user
  whether to add a 150% baseline from a pre-change build or run that check
  at QT_SCALE_FACTOR 1/2 only. Do not generate a baseline from the current build.
  Done 2026-12-24: the user approved captures of the current ribbon (FIX-097).
- critical-fill 5: run attended (window must hold the Windows foreground).
- channel-physics runs 4.75 h (3256 checks). Find why, or split it; run it
  with `-TimeoutMinutes 0`.
- Product issue found, not fixed: `recovery.json` in
  `%LOCALAPPDATA%\evolver-gui\checkpoints` is shared by every GUI process, so
  two open windows, or one killed, make the next start show crash recovery.
  Routes are isolated now (8f0915dd); the product fix (per-session records
  or a liveness check) needs the user's go-ahead.
- Row 14 `model.new_facet` default `1,2,3`: fix only if a cheap default
  from published state exists.
- Rebuild `evolver-mcp` (it compiles actions.cpp) if the user wants D-257
  gating there.

## Rules that bit

- Never move the cursor or steal focus; no qa-*, bridge, shell or workflow
  routes without approval.
- Patch CRLF files with Python scripts written by the Write tool; heredocs
  drop backslashes.
- Do not rebuild a GUI tree while a batch is running from it.
- Copy every rebuilt executable to `bin/`, cmp it, and name the files.
