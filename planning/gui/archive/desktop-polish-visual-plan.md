# Desktop polish visual pass

Status: Tasks 1 to 6 implemented 2026-12-10 (uncommitted). See
[STATUS](../STATUS.md) for the route results and the remaining package step.

Implementation notes that differ from the task text:

- About keeps Close in the command role, because `Theme::styleButtonBox`
  maps Reject to command. Copy system info uses the command role with a
  copy icon, which changes to a check icon while the button reads "Copied".
- Notices take detail lines after a newline. The card draws them muted and
  elided in the middle. The status bar, the notice history menu and screen
  reader announcements flatten or drop them.
- A refused drop of a local file now takes the drag enter, so the centre
  receives the leave that hides the overlay. It still refuses every move and
  the drop. The `evolve-drop` route checks for this.

The five desktop polish items (first-run panel, About, viewport image
notices, History outcomes, drag-and-drop) work and pass their gates, but
they use stock Qt widgets and plain text. The run progress pill and the
tutorial card set the visual standard for the app. This plan brings the
five items up to that standard. Behaviour, object names, actions, engine
traffic and History records stay as they are.

Review captures are in [validation/polish-review](../validation/polish-review/).

## Visual language to reuse

Take these from the run pill (`gui/tutorial/lessonmap.cpp`, `Pill`) and the
tutorial card (`gui/tutorial/card.cpp`, `Card::restyle`). Do not invent new
colours. Derive everything from `Theme::tokens(Theme::current())` or the
application palette, so light and dark themes both work.

| Element | Source | Rule |
|---|---|---|
| Surface | `Card::restyle`, `sheetStyle` | Window colour darker(110) in dark, lighter(103) in light. 1 px border of the accent at 55% alpha. Radius 16 (cards) or 18 (pill). |
| Shadow | `CardShadow` in `card.cpp` | Same effect, shadow colour at 55% alpha. |
| Eyebrow | `tutorialCardStep` | System fixed font, 112% letter spacing, uppercase, accent colour. |
| Caption | `caption()` in `lessonmap.cpp`, `Theme::setCaption` | Small uppercase muted label over a value. |
| Headline value | Pill `etaHead` | Bold, +4 pt. |
| Secondary text | `mutedStyle()` | Text mixed 60% toward the surface. |
| Primary button | `tutorialCardPrimary` | Gradient from accent to accent hue +60, white bold text, radius 12, padding 10x20. |
| Quiet button | `tutorialCardBack` | Text colour, no border. |
| Outcome colours | `Theme::Tokens` | `finish` or the Good notice green, `error`, `warning`, `mutedText`. |

Move the shared helpers (`rgba`, `mix`, `withAlpha`, `CardShadow`, caption
and eyebrow builders, the primary-button rule) into one small header, for
example `gui/tutorial/cardstyle.h`, before Task 2. Card and Pill then call
the shared code, and their routes must still produce the same pixels.

## Findings

1. **First-run panel** ([capture](../validation/polish-review/01-first-run-panel.png)).
   The title and buttons float on the flat Base colour with no container.
   The title is left-aligned over a centred column. The primary button is
   narrower than the two secondary buttons. Nothing explains what the
   choices do. The panel does not mention drag-and-drop, which it supports.
   The background is flat, while the loaded viewport uses the gradient.
2. **About** ([capture](../validation/polish-review/02-about.png)). This is a
   stock `QDialog` with default margins. The name is bold but not larger.
   The form labels have the same weight as the values. The button box is not
   passed to `Theme::styleButtonBox`, so Close is not the primary role.
   **Copy system info** gives no feedback.
3. **Viewport image notices** ([capture](../validation/polish-review/03-image-notices.png),
   [status bar](../validation/polish-review/03b-status-path.png)). The save
   notice prints the full absolute path and breaks it after `C:`. The status
   bar repeats the full path. There is no way to open the saved file.
4. **History** ([capture](../validation/polish-review/04-history.png)). Rows
   are plain strings: `16:41:05  Succeeded · 0.009 s  [Step]  go 1`. The
   outcome, duration, origin and command do not line up in columns and have
   no colour. Durations always show three decimals. The Stop row uses a
   different form (`[Stop] (cancel request) - sent`) and reads as a separate
   command.
5. **Drag-and-drop**. A drag over the viewport gives no feedback apart from
   the cursor. There is nothing to capture.

## Tasks

### Task 1: Shared card style helpers

Tier B. Files: `gui/tutorial/card.cpp`, `gui/tutorial/lessonmap.cpp`, new
`gui/tutorial/cardstyle.h` and `.cpp`, `gui/CMakeLists.txt`.

Move `rgba`, `mix`, `withAlpha`, `CardShadow`, `sheetStyle`, `mutedStyle`,
`caption` and an `eyebrow(QLabel *)` font setter into `CardStyle`. Add
`QString primaryButtonRule(const QString &selector)`, which returns the
`tutorialCardPrimary` rule for any selector. Card and Pill must call the
new code and produce the same style sheets.

Checks: build the GUI and gui-unit. Run the `tutorial-coach` and `tutorial`
routes. Compare `card-150.png` and `running-pill-expanded.png` against the
current captures and confirm no visible change.

### Task 2: First-run panel as a card

Tier C. File: `gui/workflow.cpp` (`buildEvolveStartPanel`).

- Paint the panel background with the viewport gradient
  (`viewportTop` to `viewportBottom`), so the panel matches the loaded view.
- Put the content in a `QFrame#evolveStartCard`: card surface, border,
  radius 16, `CardShadow`, padding 24, fixed width 360.
- Eyebrow `GET STARTED` in accent. Title `Start evolving` (bold, +4 pt).
  One muted line below it: "Load a model to minimize its surface energy."
- Make all three buttons the full card width. **Try the cube** uses
  `primaryButtonRule`. Open and tutorial keep `setListRow`, with a muted
  one-line description under each label: "Browse for a .fe datafile or
  .dmp snapshot" and "A guided first run on a practice copy".
- Footer: a 1 px divider, then a muted, centred line: "Or drop a .fe or
  .dmp file anywhere on this view".
- Keep the object names `evolveStartCube`, `evolveStartOpen` and
  `evolveStartTutorial` and every signal connection.

Checks: run the `evolve-start`, `workflow` and `tutorial` routes. Capture
the panel in dark and light themes, and at 911x512 to check that the card
fits.

### Task 3: About dialog

Tier B. File: `gui/about.cpp`.

- Margins 24, spacing 16, fixed width 420.
- Header: 64 px icon, then the name (bold, +6 pt) and a muted line,
  "Created by Kenneth A. Brakke".
- Replace the form with a two-column grid of caption over value: `DESKTOP
  BUILD`, `ENGINE VERSION`, `QT`. Values use the fixed font and stay
  selectable. Keep the objects `aboutDesktopBuild` and `aboutEngineVersion`.
- Call `Theme::styleButtonBox`. **Copy system info** uses the command role.
  After a copy, its text changes to "Copied" with a check icon for 1.5 s,
  then reverts. The clipboard text does not change.

Checks: run the `about` and `control-help` routes. Capture in both themes.

### Task 4: Image notices and status line

Tier B. Files: the viewport image save code (find it with
`grep -n "Viewport image saved" gui/*.cpp`) and `gui/feedback.cpp` only if
the notice needs a second line style.

- Success notice text: "Saved view.png", and the folder on a second muted
  line, elided in the middle to the card width. Never break inside a path
  component.
- Add the notice action **Show in folder**, which runs
  `explorer /select,<path>` through `QProcess::startDetached`.
- The status bar message uses the file name only. The full path stays in
  the tooltip and in the notice history.
- Failure notices keep the full reason, and the path stays elided in the
  middle.

Checks: run the `viewport-image` and `files` routes. Confirm the saved PNG
bytes match the current gate.

### Task 5: History rows with a delegate

Tier C. Files: `gui/workflow.cpp` (`recordHistory`, `finishHistory`) and a
new `HistoryDelegate` in `gui/workflow.cpp` or its own file.

- Keep the item text as it is today, because routes, accessibility and Copy
  read it. Store the parts in item roles: time, outcome, duration in ms,
  origin and command.
- Paint four columns: a status dot with a fixed-width outcome word, the
  command in the fixed font, the origin as a muted rounded chip, and the
  time and duration right-aligned and muted.
- Status colours: Running uses the accent with the same spinner as the pill
  header. Succeeded uses the Good green, Failed uses `error`, Cancelled and
  Interrupted use `warning`.
- Duration format: under 1 s "9 ms", under 60 s "1.03 s", from 60 s "2:14".
  The tooltip keeps the exact value to the millisecond.
- The Stop request row is drawn indented under the run it cancelled, with a
  muted "Stop requested" label, and is not a top-level outcome row.
- Selection uses `Theme::selectedFill`, not the full-strength highlight.
  Row height is the line spacing + 10.

Checks: run the `evolve-history`, `workflow`, `console` and `ide-session`
routes. History replay, Copy command and script export must return the same
text as before.

### Task 6: Drop target overlay

Tier B. Files: `gui/workflow.cpp` (the drag event filter around line 491)
and a small overlay widget.

- On DragEnter with one acceptable file, show an overlay on the viewport or
  the first-run panel: a translucent accent fill at 8%, a 2 px dashed accent
  border inset 16 px with radius 16, and a centred card that reads `DROP TO
  OPEN` (eyebrow) over the file name (bold).
- With an unsupported or busy drop, use a muted border and a reason: "Only
  .fe and .dmp files open here" or "Wait for the engine to finish".
- Hide the overlay on DragLeave and on Drop. Fade in and out with `Motion`
  in 120 ms, which respects reduced motion.

Checks: run the `evolve-drop` route and add captures of the accepting and
rejecting overlays to it.

## Phase gate

After Tasks 1 to 6, run only the changed routes with full-window captures,
in dark and light themes, and stop for screenshot approval. After approval,
run the full regression batch, the CLI smoke check and the package stage
once. Copy the changed executables to `bin/`.
