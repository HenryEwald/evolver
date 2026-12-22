<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Relay seeded 2026-12-22. Session 1 is the first session.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`, base
  690b4a49. No build trees yet (create `build-native` and `build-gui` per
  `gui/README.md` "Pinned Windows kit", `-j 4`).
- E1-E5: not started. Screens 12, 13: not started.
- Uncommitted work: none.

## Next
1. Read GOAL.md, LEDGER.md, INTEGRATION.md.
2. Short inventory of existing export/sequence/viewer/overlay/centroid
   capabilities; record in the ledger.
3. Build engine and GUI in this worktree; establish baseline.
4. Implement E1 end to end (engine/export core, Results panel UI, tests,
   independent STL parser check, Screen 12 route), commit.
5. E2, then E3-E5.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
