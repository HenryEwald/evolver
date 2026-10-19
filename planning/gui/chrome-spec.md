# Desktop chrome

Native Qt Widgets chrome; D-211. All sizes are logical pixels and colours
come from Theme tokens for the current scheme (`muted` is `mutedText`).

| Element | Rest | Hover | Active / selected | Disabled |
| --- | --- | --- | --- | --- |
| Ribbon task tab | text muted, no fill | text text, fill raised | text text, 2 px accent underline | muted at 50% |
| SKETCH contextual tab | text finish | as task tab | finish underline | - |
| Dock tab | text muted | fill raised | fill panel, 2 px accent top line | - |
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
Icons: 16 px for tabs and Browser, 20 px for HUD, 22 px for ribbon.
Register currentColor action/button icons with Theme::themed, including SVGs
with fixed accents; preserve Qt's generated disabled icon mode.

Spacing: panel margins 12, row spacing 8, section gap 16, control height 28,
banner padding 8/12, corner radius 6. Menu buttons reserve the measured
menu-indicator width plus 6 px, keeping arrows clear of their text.

The workspace switch reads `Design workspace` in Design and `Explore / Evolve`
in Explore, with its menu arrow. The DESIGN task tab keeps its short name.
The ribbon shows the saved file name, or `<design name> — unsaved`; an empty
name uses `Untitled — unsaved`.

Theme changes update task-tab states, group dividers, dock icons, and HUD
states immediately. Browser and History selection text must reach 4.5:1.
Design task tabs and raised docks share one active task; an edited sketch
keeps SKETCH current when a task dock is raised.
