# Settings baseline (D-275 Task 1)

Captured 2026-12-13 from sources at cc4c531a plus the new `settings` route
(`gui/verify_settings.cpp`), run off-desktop:

    bin\evolver-gui.exe --verify-settings DIR -qwindowgeometry 1400x900+-4000+-4000 fe\cube.fe

Each surface is captured in the light and the dark theme (`-light`, `-dark`).

| File | Surface |
|---|---|
| `preferences-menu-*.png` | Edit › Preferences submenu, painted onto the window grab (menus are never popped up in tests) |
| `appearance-dialog-*.png` | Edit › Preferences › Appearance… dialog |
| `automation-dialog-*.png` | Edit › Preferences › Automation… dialog, default preferences |
| `display-panel-*.png` | Full window with the Display panel raised |
| `evolution-panel-*.png` | Full window with the Evolution panel raised |
| `startup-options-*.png` | Startup options dialog |
| `editor-settings-menu-*.png` | Editor workspace, activity-bar Settings menu painted onto the window grab |
| `census.csv` | One row per `QSettings` key (F2) and per engine setting control (F6) |

Census notes:

- Startup options (`gui/startup.cpp`) are not stored anywhere: they last for the session only.
- Besides the three styles F2 names, many files open the store with an explicit
  `QSettings(defaultFormat(),UserScope,"SurfaceEvolver","evolver-gui")`
  (automation, agent dock, AI help, console, tutorials, viewport, HUD), and
  `criticalfillpanel.cpp` / `regimepanel.cpp` read automation budgets from a default `QSettings`.
- F12 re-run: see FIX-015 in `planning/gui/fix-ledger.md` (22 of 23 Preferences cases now pass).
