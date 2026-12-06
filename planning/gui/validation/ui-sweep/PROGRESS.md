# UI sweep progress (resume notes)

Task: systematic GUI bug hunt (Phases 1-4) with `--verify-ui-sweep DIR`
(`gui/verify_uisweep.cpp`), monkey mode `--monkey SEED --steps N`.
Triage table: `bugs.md`. Baseline run: `baseline-checks.txt`.

Build tree: `build-gui-main` (Qt 6.8.3 / MinGW 13.1). Raw run output:
`build-gui-main/regressions/<name>/` (untracked). `build-base/gui/bin`
holds the pre-session GUI for baseline comparisons.

Run alone (off-desktop, no model at start):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
planning/gui/validation/regressions.ps1 -Build build-gui-main -Routes ui-sweep
```

Triage subset: set `EVOLVER_UI_SWEEP_ONLY` (regex on `kind:id`) and
`EVOLVER_UI_SWEEP_STATES` (`empty,cube,fluid`).

## Status

- [x] Phase 1 route, registered and in the regression list. Baseline
      2113 PASS / 75 FAIL / 27 SKIP.
- [x] Phase 3 fixes committed: see `bugs.md` (rows 1-9, 15-18).
- [x] Cursor: routes that called QTest::mouseMove(QWidget*) moved the real
      cursor (QCursor::setPos); they now use VerifyInput::mouseMove
      (`gui/verify_input.h`).
- [x] Full sweep after fixes: 2173 / 25 / 27 (then row 19 fixed).
- [x] Phase 2 monkey: seeds 1-4, 819 steps, only the open row-10 class.
- [x] gui-unit passes after all fixes.
- [x] Phase 4: batch of 139 routes (qa-*, bridge, shell, workflow excluded)
      stopped at 115 run: 79 all-pass, 36 with failures, sampled as
      pre-existing. channel-physics, agent-attach and mcp-capture were stopped
      (over-long or hung). bin/evolver-gui.exe and evolver-gui-unit.exe copied
      and cmp-verified.
- Session closed 2026-12-06. Remaining work: NEXT-SESSION.md.
- Open, needs the user: rows 10-13 need an additive engine state field.
