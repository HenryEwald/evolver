# Desktop chrome

Native Qt Widgets chrome; D-211, revised by D-244 (the shared workspace bar,
Evolve's panel rail, Design's document strip and task row). All sizes are
logical pixels and colours come from Theme tokens for the current scheme
(`muted` is `mutedText`, `selectedFill` is Theme::selectedFill).

| Element | Rest | Hover | Active / selected | Disabled |
| --- | --- | --- | --- | --- |
| Workspace button (bar) | text muted, semibold | text text, fill raised | text text, fill selectedFill | - |
| Evolve rail row | text text, no fill | fill raised | fill selectedFill, 3 px accent left edge | text muted |
| Drawer selector (Console, History) | text text | fill raised | fill selectedFill, 2 px accent top line | - |
| Ribbon task tab | text muted, no fill | text text, fill raised | text text, 2 px accent underline | muted at 50% |
| SKETCH contextual tab | text finish | as task tab | finish underline | - |
| Document state chip | text muted, 1 px border | - | Unsaved and Changed since apply: text text, warning border; Applied: accent border | - |
| Apply and open Evolve | text white, fill accent | accent, text-coloured border | - | text muted, no fill, border |
| Dock tab (Design, Editor) | text muted | fill raised | fill panel, 2 px accent top line | - |
| HUD button | icon text | fill raised | fill selectedFill | Qt disabled icon |
| History tile | table below | table below | table below | table below |
| Browser row | no fill | fill raised | selectedFill + readableOn | muted |

History uses Theme::selectedFill(scheme) and Theme::readableOn(fill).

| Tile state | Fill | Border | Text and icon |
| --- | --- | --- | --- |
| normal | panel | 1 px border | text |
| hover | raised | 1 px border | text |
| selected | selectedFill | 2 px accent | readableOn(fill) |
| error | normal or selected fill | 1.5 px error | error on normal; readableOn on selected, with 6 px error dot |
| suppressed | as above | as above | 50% opacity and strike-out |

Selected History tiles also have a 3 px accent bar along their bottom edge.
The viewport selection token is reserved for selected geometry.

Dock task names use Title case; UPPER case is reserved for ribbon tabs.
Icons: 16 px for selectors (rail rows, drawer selectors, tabs, the Editor's
activity bar) and Browser items, 20 px for HUD, 22 px for ribbon actions in
Design and the Editor. Panel icons: Inspector `info`, Evolution
`step-forward`, Mesh `ev-mesh`, Selection `target`, History `history`.
Register currentColor action/button icons with Theme::themed, including SVGs
with fixed accents; preserve Qt's generated disabled icon mode. Every
icon-only control has a tooltip and an accessible name.

Focus: a control that takes keyboard focus shows it. The bar, rail rows,
drawer selectors, the document name and the live-model name draw a 1 px
accent border; Apply and open Evolve a 2 px text border; other tool buttons a
1.5 px accent ring once the window has seen keyboard navigation (Theme's
focus ring, painted over the button; no widget is added). Task tabs use the
style's focus frame.

Spacing: panel margins 12, row spacing 8, section gap 16, control height 28,
banner padding 8/12, corner radius 6. Menu buttons reserve the measured
menu-indicator width plus 6 px, keeping arrows clear of their text. From a
300 px panel width a form does not scroll sideways; below 360 px
(Responsive::StackWidth) labels stack above their fields.

Rows, top to bottom: menu bar; workspace bar (31 px: Evolve, Editor, Design,
then the live model's name, elided in the middle, full path in its tooltip and
accessible description). Evolve: workflow toolbars, then the rail at the right
edge (primary rows 28 px each, 24 px compact, above a secondary list that
scrolls and keeps at least one whole row) and the drawer strip on the bottom
edge. Opening a panel or a drawer pane closes the one it replaces before it is
shown, so the window keeps its size. Design: document strip 30 px (28
compact), task row 28 px, command row 64 px (40 compact, captions hidden), so
the ribbon is 124 px (96 compact). Compact means a window, or a screen, under
650 px tall (`Responsive::shortWindow`), so Evolve and Design with the Console
fit 911x512, a 1366x768 screen at 150%. With larger text the strip and task
lines grow to what they show. When the tasks do not fit, the task row wraps
onto further lines at the tabs' measured widths and never shows scroll arrows;
the strip moves its buttons to a second line before Apply would be clipped.
Editor: its ribbon directly under the bar.

The workspace bar is the only workspace selector (D-244): the current
workspace is text plus a fill, never a menu. Design's button reads `Design *` while
the design is unsaved. The document strip shows the file name, or the design
name (`Untitled` when it has none), with its disk state (`Saved`, `Unsaved`) and,
separately, its source binding (`Not applied`, `Applied`, `Changed since
apply`). The Editor's tab row shows `Applied source`, `Changed since apply`
or `Unsaved, changed since apply` for the live file.

Theme changes update task-tab states, group dividers, dock icons, and HUD
states immediately. Browser and History selection text must reach 4.5:1.
Design task tabs and raised docks share one active task; an edited sketch
keeps SKETCH current when a task dock is raised.

Announcements (QAccessibleAnnouncementEvent): the task chosen by the user
("FLUID task"), the open design's name when it changes ("Design document
<name>") and the outcome of Apply and open Evolve; a failed or superseded
Apply is assertive, the rest polite.
