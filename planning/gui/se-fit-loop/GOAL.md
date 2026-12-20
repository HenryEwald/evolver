# SE-FIT relay: charter

This charter is the fixed brief for every session of the SE-FIT relay. Sessions
change it only to correct an error, and they record the reason in the ledger.

## Objective

Finish the approved SE-FIT follow-up in Surface Evolver Desktop as specified in
[the plan](../SE-FIT-PLAN.md), proven against the
[visual gates](../se-fit-mockups/GATES.md). Work the plan's delivery table in
order (steps 0, 1a, 1b, 2, 3, 4, 5). Each row is a reviewable increment: close
its named checks and applicable visual gate before claiming it, and keep
partial work marked partial.

Sessions 1-34 of earlier relays and follow-up sessions delivered most of 1a
and 1b. Their record is in `planning/gui/STATUS.md` (SE-FIT session entries at
the top), [checks](../validation/se-fit-1a/checks.txt) and the
[screen record](../validation/se-fit-1a/screens.md). Continue session
numbering from 35.

## Order of work

1. Re-validate the merged tree (main 59aeed97 was merged into the branch in
   d197b00f; `tools_sweep.cpp` had a conflict). Run the sweep routes first.
2. Close the first milestone (1a + 1b): B2 remaining evidence (fixture R, kill
   between artifact and terminal publication, repeated callback, denied write,
   cancel during restart), screens 01-03 functional and agent visual verdicts,
   FIX-180..183 where they block those screens.
3. Step 2: A3, A4 after 1a; B3 after 1b; then A5 and B4; audit B5. Screens
   04-07. Unattended release gate before unattended operation.
4. Step 3: C1, C5, C2, C3, C4 (opt-in). Screen 08. Numerical release gate.
5. Step 4: D1, then D2, D3, D4 per their prerequisites. Screens 09-11. D5 and
   the AVM experiment are research: prepare under `research/README.md` only if
   everything else is done or blocked; never ship a D5 control.
6. Step 5: E1, E2, then verify E3-E5. Screens 12-13. Output release gate.

E1 may run any time after step 0 if an earlier step is blocked on a human.

## Rules

- Follow `AGENTS.md`, `CLAUDE.md`, `gui/AGENTS.md`, `gui/mcp/AGENTS.md`,
  `gui/ARCHITECTURE.md`, `planning/development/WORKFLOW.md` and the decisions
  in `planning/gui/DECISIONS.md` (D-188, D-202, D-228 in particular). Cite a
  decision instead of re-arguing it. Add a decision entry for a new
  non-trivial choice. Read `src/AGENTS.md` before any C change.
- Work only in the main checkout on branch `claude/admiring-dirac-vdqef6`.
  Commit each finished step with a clear message. Never push, pull, merge,
  rebase, amend, force, switch branches or touch another checkout.
- Toolchains: engine and CLI with TDM-GCC 10.3 (`build-native`), GUI with Qt
  6.8.3 and MinGW-w64 GCC 13.1.0 (`build-gui`). Never mix kits. Use per-session
  output folders such as `build-gui/fit<session>/` for raw evidence.
- Every executable you build is copied into repo-root `bin/` and checked with
  `cmp` (CLAUDE.md). Record which `bin/` files changed in the ledger.
- Real windows only: no offscreen or minimal Qt platform, software renderer or
  mock engine for checks that need graphics or the real engine. A check that
  could not run is blocked, not passed.
- The user may be using this computer. Place windows off the desktop
  (`-qwindowgeometry WxH+-4000+-4000`). Never move the cursor, take focus from
  the user's windows or run routes that synthesize global input (qa-* and
  other serial focus routes). If a check needs that, record it as blocked on
  the user.
- Engine state owns measurements. No coordinates from viewport buffers,
  camera transforms or rounded labels. Protocol v1 is frozen: additions are
  optional, additive and capability-gated.
- Every fix or feature gets a check that fails before and passes after: a unit
  test in `gui/tests/` or a `verify_*` route registered in CMake, `main.cpp`
  and `planning/gui/validation/regression-routes.txt`.
- Never weaken, skip or delete a check to make it pass. Never hard-code mockup
  numbers. Never replace approved references or accept a new regression
  baseline.
- Physics changes need a real known solution with tolerances fixed at first
  run and fresh CLI replay at 1e-12 relative energy plus volume and
  constraint residuals.
- Broken tools, controls or features go in `planning/gui/fix-ledger.md` (read
  its open entries first).
- Compact evidence goes in `planning/gui/validation/se-fit-<card>/checks.txt`
  and `screens.md`; raw captures and transcripts stay untracked under the
  build tree. User-visible changes update `gui/README.md`,
  `gui/user-guide.html`, coverage and help. Add a short SE-FIT session entry
  at the top of `planning/gui/STATUS.md` each session.
- Do not publish, package, install or sign anything. Do not change user-level
  Claude Code settings, `tools/session-loop/`, or files outside this checkout.

## What only the user can do

Record these in the handoff's "Needs the user" list instead of blocking on
them while other work remains:

- Final visual approval of any screen (agent verdicts are recorded as agent
  reviews, never as user approval).
- Scientific review of new numerical methods (step 3) and of D4/D5
  interpretations.
- Packaging and installer hash refresh.
- Checks that need the desktop foreground or synthesized global input.
- A decision the plan leaves open.

## Definition of done

Set `STATUS: DONE` only when, with evidence in the ledger and checks files:

- Every card A1-A5, B1-B5, C1-C5, D1-D4 and E1-E5 is delivered with its
  required pass evidence, or recorded as verified-equivalent with evidence.
- Screens 01-13 have functional route passes and an agent comparison record
  in both themes at the canonical and compact sizes.
- The unattended, numerical and output release gates have run and passed.
- `evolver-gui-unit` and the affected regression routes pass on the final
  tree, `git diff --check` is clean, and `bin/` holds the final builds.

Set `STATUS: BLOCKED` only when every remaining item needs the user. State
each exact request in the handoff. Work every item that does not need the
user before you block.
