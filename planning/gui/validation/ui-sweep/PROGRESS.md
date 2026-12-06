# UI sweep progress (resume notes)

Task: systematic GUI bug hunt (Phases 1-4) with `--verify-ui-sweep DIR`
(`gui/verify_uisweep.cpp`), monkey mode `--monkey SEED --steps N`.

Build tree: `build-gui-main` (Qt 6.8.3 / MinGW 13.1). Raw run output:
`build-gui-main/regressions/ui-sweep/` (untracked).

Run alone (off-desktop, no model at start):

```powershell
$env:PATH='C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;'+$env:PATH
planning/gui/validation/regressions.ps1 -Build build-gui-main -Routes ui-sweep
```

## Status

- [x] Phase 1 route written, registered in `main.cpp`, `CMakeLists.txt`,
      `regressions.ps1` and `regression-routes.txt`.
- [ ] Phase 1 first full run recorded (baseline counts).
- [ ] Phase 2 monkey run.
- [ ] Phase 3 triage table in `bugs.md`, one commit per root cause.
- [ ] Phase 4 full regression batch, gui-unit, `bin/` copies.
