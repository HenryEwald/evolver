# SE-FIT-EXPORT integration notes

- Base commit: 690b4a49 (`claude/admiring-dirac-vdqef6`, SE-FIT 113)
- Branch: `claude/se-fit-export`

## Completed commits and features
- s2: E1 STL export core (gui/export/stlexport.{h,cpp}) + unit suite (gui/tests/test_stlexport.cpp); not yet wired to the UI.
- s3: E1 live reader + Results "Export STL" tab (gui/export/stlexportpanel.{h,cpp}); route pending.

## Shared files modified
- gui/CMakeLists.txt: lines appended at the end only (stlexport.cpp, stlexportpanel.cpp + qt6_wrap_cpp EVOLVER_EXPORT_MOC, test_stlexport.cpp).
- gui/shell.h: +4 lines after `agentQueryInFlight` (exportStateChanged, exportQueryInFlight).
- gui/shell.cpp: +1 line after `if(agentStateChanged) agentStateChanged();`.
- gui/inspector.cpp: pumpElementQueries guard gains `|| exportQueryInFlight`.
- gui/fluid/resultspanel.cpp: +1 include, +1 addTab line ("Export STL").

## Potential conflicts with Codex
Likely hot spots: `gui/CMakeLists.txt`, `gui/main.cpp`, `gui/actions.cpp`,
`planning/gui/validation/regression-routes.txt`, `gui/README.md`,
`gui/user-guide.html`, coverage tables, `gui/fluid/resultspanel.cpp`.

## Required integration order
1. Codex's branch first; then rebase or merge this branch (separately
   authorized). Resolve additive-list conflicts by keeping both sides.

## Tests required after integration
- `evolver-gui-unit`, affected `--verify-*` routes (see regression-routes.txt),
  Screen 12/13 routes, output release gate, `git diff --check`.
