# D-275 Phase 6 gate: Interaction table walk

Date: 2026-12-14. Build: D-275 Task 25 (e7772f00), `build-settings`.
Evidence: `regressions.ps1 -Build build-settings -Minimized -Routes settings`
(123/123 pass, `checks.txt` in the route output folder, not committed) and the
`evolver-gui-unit` settings suites (all pass). Each row of the plan's
Interaction table is listed with the checks that cover it.

| Trigger | Result | Covered by |
|---|---|---|
| Ctrl+, anywhere in the main window | Pass, partly | Route: "Settings… is enabled with Ctrl+,", "Settings… opens a non-modal settingsWindow". A minimized route window receives no shortcut key event, so the action is triggered directly; search focus is not checked. |
| Edit › Preferences › Settings… | Pass | Same `settingsWindowAction`; Preferences submenus from the registry: "sync store to Number display menu", Preferences menu captures. |
| Type in search | Pass | "\"dark\" selects the Theme row", "categories with no match hide", "matched words are highlighted", "an empty result shows settingsNoMatch", "the no-match link opens action search with the same text". |
| `@modified`, `@engine`, `@restart` | Pass | Route: "@modified after two changes lists exactly two rows", "@modified combines with words". Unit `settingsSearch`: "@engine lists Engine rows only", "@restart lists startup rows only". |
| Down/Up, Enter, Esc in search | Pass, partly | "Down moves the selection", "Up moves it back", "Esc clears the search", "a second Esc closes the window". Enter focusing the row's control is implemented (`settingswindow.cpp` key filter) but not route-checked. |
| Change a row's control | Pass | "row controls write the store", "popover X-ray change updates the Display page in the same turn", sync checks, history checks in `settingsStore`. |
| Engine row change while busy or at a prompt | Pass | Unit `engineSettings` refusals; Task 25 route run showed "Not sent: The engine is busy or waiting at a prompt; no command sent." in the action search when the engine was busy. |
| Engine row change equal to the published value | Pass | Unit `engineSettings` "No change" rule (`samePublished`, `prepare`). |
| Engine row with no model loaded | Pass | "with no model the solver category shows settingsEngineEmpty", "Open… on the empty engine page runs the open action". |
| `[↺]` on a row | Pass | "row reset clears the bar and restores the default", "reset returns the row and the panel to the load-time value". |
| Reset page | Pass | "Reset page asks with both rows and restores them", "Reset page is one history entry with an Undo bar", "Undo brings the reset rows back". The 10 s timeout itself is not route-checked. |
| Hover a choice with `HoverPreview` | Pass | "hover on the wireframe choice previews it; store unchanged", "leaving the choice restores the style"; Motion Off handled in `HoverPreviewer` (unit `settingsPreviews`). |
| Gear in a dock title | Pass | "gear displayPanel/evolution/console/inspector opens N rows", "Esc closes the … popover", "All settings › opens the Settings window at Solver". |
| Right-click a bound control | Pass | "right-click on solverConjGradBox offers Show in Settings and Reset to default", "Show in Settings from solverConjGradBox selects and flashes its row". |
| "Also on: …" link | Pass | Theme (menu path), X-ray (Display page), conjugate gradient (Evolution) reveal checks. |
| Ctrl+Z / Ctrl+Shift+Z in the Settings window | Pass | Task 27: window shortcuts settingsUndoShortcut and settingsRedoShortcut run store undo and redo; History sheet Undo, Redo and Revert checked in the settings route. |
| Profile ▾ › a profile | Pass | Task 26: `settings` route applies Projector from the footer menu; the `profileDiff` table lists exactly the changed keys; Apply is one history entry `profile:Projector`; undo restores all. Capture `settings-phase7/profile-diff-projector.png`. |

Task 25 (action search): "conjugate" lists operations, then the Settings
header, then the engine row; Enter toggles it in place, the popup stays open
and the item follows the publish; reset returns it; "theme" lists
"Theme: Dark". Capture: `settings-phase6/action-search-settings.png`.

Gate: treated as approved by the run instructions (2026-12-14); the two
"Not yet" rows are checked again after Tasks 26 and 27.
