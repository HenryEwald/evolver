# Checkpoint F: final Editor tour (Task 38 step 1)

Captured 2026-11-09 in the real window at 1600 px wide, off the desktop, with
the real engine (`build-ide-native/bin/evolver-engine.exe`), from branch
`fe-ide` after Tasks 1-37. The Author workspace, the Program dock and the
Source dock are gone; the Editor is the only text and program surface.

The five Editor routes ran once more, two at a time, with
`regressions.ps1 -Build build-ide-gui`:

| Route | Checks | Result |
|---|---|---|
| `ide-editor` | 66/66 | PASS |
| `ide-writing` | 35/35 | PASS |
| `ide-navigation` | 58/58 | PASS |
| `ide-diagnostics` | 54/54 | PASS |
| `ide-session` | 59/59 | PASS |

Also since checkpoint E: the adjust batch (Task 34.7,
[../ide-task-34.7/checks.txt](../ide-task-34.7/checks.txt)), the MCP check
(Task 36, mcp-equivalence 57/57,
[../ide-task-36/checks.txt](../ide-task-36/checks.txt)), coverage moved to
the Editor (Task 35) and the documentation (Task 37).

## Tour

| File | Shows | From |
|---|---|---|
| `editor-dark.png`, `editor-light.png` | The whole Editor workspace on `mound.fe`: ribbon, activity bar, Project / Outline / Bookmarks, breadcrumbs, minimap, Model preview, Inspector on face 2 (edge loop 2 11 −6 −10, vertices 2→3→7→6 closed), Problems | checkpoint A |
| `editor-fold-dark.png` | The vertices section folded to its summary line | checkpoint A |
| `writing-dark.png` | The completion popup after `13   9 10 co` on line 45 | checkpoint B |
| `hover-side-by-side.png` | Hover on face 2's `-10`: edge 10, its uses, attributes, actions | checkpoint B |
| `card-L-side-by-side.png` | The contact-angle wall snippet after its tab walk | checkpoint B |
| `navigation-dark.png` | References for vertex 6 and the Alt+F12 peek of edge 10 | checkpoint C |
| `card-G-side-by-side.png`, `rename-preview.png` | Project search and the F2 rename of `angle` to `theta` (6 edits in mound.fe, 2 in the script, comments untouched) | checkpoint C |
| `diagnostics-dark.png` | `no_refne` and a broken face loop: squiggles, gutter marks, Problems, `Preview: rejected` | checkpoint D |
| `card-D-side-by-side.png` | Ctrl+. on face 2: "Change 6 to −6", "Reverse the whole loop" | checkpoint D |
| `problems-light.png` | The Problems tab with filters, lightbulb fix and source | checkpoint D |
| `preview-face2.png` | After F5 Apply: caret on face 2, its edges lit in the preview, "synced" | checkpoint E |
| `breakpoint-dark.png` | F9 on `gogo`, Ctrl+F5 stops at the debug prompt; Continue / Step / Abort | checkpoint E |
| `session-dark.png`, `session-light.png` | After `angle := 45` and Apply: Outline `angle = 45`, body hint with the session volume, ▶ on the read procedures, "mound.fe applied, rev 4" | checkpoint E |
| `detach.png` | Design Study Detach: the generated source as untitled `design.fe ●`, "Session: not applied" | checkpoint E |
| `design-rotate.png` | Design workspace after the adjust batch: the Rotate dialog at +90° from a real ring drag (`design-workspace` 127/127) | Task 34.7 |

## For your review

1. **Ribbon labels overlap at 1600 px.** In the Editor ribbon some labels run
   into each other: "Renumber"/"Comment" (Edit), "Replace"/"Symbol"/"Element"
   (Navigate) and "Run proc"/"Run sel." (Run); see `editor-dark.png`. The
   buttons work and the routes pass. Options: shorter labels, icon-only
   buttons below a width, or leave as is.
2. **The Study dock still shows after Detach** (`detach.png`). You chose to
   leave this as is at checkpoint E; noted only because it is in the tour.
3. **channel-physics.** 18 of its case groups pass with no failures. The
   plug and sleeve gap, sleeve-oracle, stability and limit groups still fail.
   Their solves stall in the engine on zero-area facets, or their jobs hit the
   shared MCP budget. `src/` is unchanged on this branch, so those failures
   belong to the capillary-channels campaign and not to the Editor
   (details: [../ide-task-34.7/checks.txt](../ide-task-34.7/checks.txt)).
4. **A hung route process.** An `evolver-gui.exe --verify-mcp-equivalence`
   (pid 48448, started 2026-11-07 01:53, output `build-ide-gui/rev-30/`) and
   its engine (pid 48156) still run in evolver-ide. This session did not start
   them, so it left them alone and moved the locked `evolver-gui.exe` aside
   as `evolver-gui.locked-48448.exe`. May I end those two processes?
   (2026-11-19: both had exited by themselves.)

On 2026-11-19 the user told the next session to keep working on this plan,
which it took as approval of checkpoint F, taking the recommended option for
each item: shorter ribbon labels for item 1, nothing more for items 2 to 4.

## After approval (Task 38 steps 2-4)

The full regression batch with `-Build build-ide-gui`, `24-numerical.py` and
`V14-coverage.py`; then `stage.ps1` and `selftest.ps1` (NOTICES with
QScintilla and the GPL statement, `Qt6PrintSupport.dll` staged, new package
hashes, not published); then your choice of the repository's top-level
licence file, since `evolver-gui.exe` is now GPL-3.0.

## Item 1 follow-up (2026-11-19)

The ribbon labels overlapped because the six groups needed 1414 px and the
route window gives the ribbon 1272 logical px (1600 physical px at device
pixel ratio 1.25); the ribbon's `Ignored` size policy then squeezed the
buttons below their text. The labels stay as in the mockup. Button minimums
are now the text width plus 6 px (at least 34 px), with 1 px between buttons
and 2 px group and row margins, so the ribbon needs 1266 px.
`ide-editor` gained the check "every Editor ribbon label fits its button at
1600 px" (it failed before the change with 12 squeezed buttons). The five
Editor routes pass again: `ide-editor` 67/67, `ide-writing` 35/35,
`ide-navigation` 58/58, `ide-diagnostics` 54/54, `ide-session` 59/59.
`editor-dark-ribbon-fit.png` shows the result.
