---
name: Surface Evolver
description: Native desktop workbench for the Surface Evolver engine; precise, quiet chrome around a live surface.
colors:
  window-dark: "#1b1e24"
  panel-dark: "#22262e"
  raised-dark: "#2b3039"
  border-dark: "#3a404b"
  text-dark: "#e6e9ef"
  muted-text-dark: "#a3abb8"
  accent-dark: "#4c9aff"
  accent-hover-dark: "#66a7fc"
  selected-fill-dark: "#2f4b71"
  geometry-selection-dark: "#ffd21a"
  geometry-hover-dark: "#7fd3ff"
  warning-dark: "#f5a524"
  error-dark: "#f05252"
  caution-text-dark: "#ff7b72"
  finish-dark: "#3ecf8e"
  agent-accent-dark: "#b98cff"
  viewport-top-dark: "#2a3140"
  viewport-bottom-dark: "#11141a"
  grid-minor-dark: "#2c323d"
  grid-major-dark: "#3d4552"
  axis-x-dark: "#e5534b"
  axis-y-dark: "#57ab5a"
  axis-z-dark: "#539bf5"
  front-tint-dark: "#5aa7e6"
  back-tint-dark: "#e69a5a"
  window-light: "#f3f4f6"
  panel-light: "#ffffff"
  raised-light: "#e9ecf0"
  border-light: "#c9ced6"
  text-light: "#1b1f24"
  muted-text-light: "#5b6472"
  accent-light: "#0a66d8"
  accent-hover-light: "#0d5ab9"
  selected-fill-light: "#d3e3f8"
  geometry-selection-light: "#c98a00"
  geometry-hover-light: "#0b7bc0"
  warning-light: "#b26a00"
  error-light: "#c62828"
  caution-text-light: "#b3261e"
  finish-light: "#147d4c"
  agent-accent-light: "#7c3aed"
  viewport-top-light: "#e8edf4"
  viewport-bottom-light: "#c3ccd8"
  grid-minor-light: "#c9d1dc"
  grid-major-light: "#a9b4c3"
  axis-x-light: "#c62828"
  axis-y-light: "#2e7d32"
  axis-z-light: "#1565c0"
  front-tint-light: "#2f7fc4"
  back-tint-light: "#c4702f"
  edge-bare: "#b07fe0"
  edge-fixed: "#e5534b"
  edge-constraint: "#39c5bb"
  edge-boundary: "#539bf5"
  edge-single: "#e0c341"
  edge-triple: "#f08a24"
  ink-on-accent-dark: "#000000"
  ink-on-accent-light: "#ffffff"
typography:
  body:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "9pt"
    fontWeight: 400
    fontFeature: "tnum"
  body-strong:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "9pt"
    fontWeight: 600
    fontFeature: "tnum"
  group-caption:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "10.5px"
    fontWeight: 600
  shortcut-chip:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "11px"
    fontWeight: 400
  about-title:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "15pt"
    fontWeight: 400
  code:
    fontFamily: "Cascadia Mono, Consolas, monospace"
    fontSize: "10pt"
    fontWeight: 400
  tutorial-caption:
    fontFamily: "Segoe UI, system-ui, sans-serif"
    fontSize: "7.2pt"
    fontWeight: 400
    letterSpacing: "0.06em"
  tutorial-eyebrow:
    fontFamily: "Consolas, monospace"
    fontSize: "9pt"
    fontWeight: 400
    letterSpacing: "0.12em"
rounded:
  chip: "3px"
  control: "4px"
  banner: "6px"
  tutorial-card: "12px"
spacing:
  hairline: "1px"
  icon-gap: "6px"
  row: "8px"
  panel: "12px"
  section: "16px"
  control-height: "28px"
components:
  button-primary:
    backgroundColor: "{colors.accent-dark}"
    textColor: "{colors.ink-on-accent-dark}"
    rounded: "{rounded.control}"
    padding: "0px 12px"
    height: "28px"
  button-primary-hover:
    backgroundColor: "{colors.accent-hover-dark}"
    textColor: "{colors.ink-on-accent-dark}"
  button-primary-disabled:
    backgroundColor: "transparent"
    textColor: "{colors.muted-text-dark}"
  button-command:
    backgroundColor: "{colors.raised-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.control}"
    padding: "0px 12px"
    height: "28px"
  button-command-checked:
    backgroundColor: "{colors.selected-fill-dark}"
    textColor: "{colors.text-dark}"
  button-caution:
    backgroundColor: "transparent"
    textColor: "{colors.caution-text-dark}"
    rounded: "{rounded.control}"
    padding: "0px 12px"
    height: "28px"
  button-help:
    backgroundColor: "transparent"
    textColor: "{colors.muted-text-dark}"
    rounded: "{rounded.control}"
    padding: "0px 12px"
    height: "28px"
  button-segment:
    backgroundColor: "transparent"
    textColor: "{colors.muted-text-dark}"
    height: "24px"
  button-segment-checked:
    backgroundColor: "transparent"
    textColor: "{colors.text-dark}"
  field-apply:
    backgroundColor: "{colors.panel-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.control}"
    padding: "2px 6px"
  workspace-button-selected:
    backgroundColor: "{colors.selected-fill-dark}"
    textColor: "{colors.text-dark}"
    padding: "3px 10px"
    height: "31px"
  rail-row-selected:
    backgroundColor: "{colors.selected-fill-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.chip}"
    padding: "5px 8px 5px 6px"
    height: "28px"
  status-chip:
    backgroundColor: "{colors.raised-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.control}"
    padding: "3px"
  tutorial-primary:
    textColor: "#ffffff"
    rounded: "{rounded.tutorial-card}"
    padding: "10px 20px"
---

# Design System: Surface Evolver

## Overview

**Creative North Star: "The Lab Instrument"**

Surface Evolver's desktop interface is a calibrated bench instrument. The surface in the viewport and the numbers the engine publishes are the reading; everything else is the instrument body, and the body stays quiet. Chrome is cool graphite in Dark and cool paper in Light, built from five neutral steps (window, panel, raised, border, text) and one blue accent. Colour appears only where it carries a reading: a state, an element type, an axis, a selection.

Density is a feature. Experts keep many docks, tables and the console open at once, so controls are compact (28 px rows, 4 px corners), labelled, and aligned on tabular digits. Precision shows in small things: right-aligned numbers, middle-elided paths with the full path in the tooltip, focus rings that appear only after keyboard navigation, and contrast pairs held to 4.5:1 by an automated check. Motion explains change of place (a selection mark travels, a panel grows) and never decorates.

This is not a web dashboard. There are no hero numbers, KPI tiles, marketing cards or decorative gradients in the working chrome. The one sanctioned warm voice is the guided-learning card used by tutorials and the first-run panel.

**Key Characteristics:**
- Two schemes (System, Dark, Light) from one token table; every chrome colour is a token or a blend of tokens.
- One accent (blue) for action and current state; yellow is reserved for selected geometry in the viewport.
- Flat, tonal layering; no shadows on working chrome.
- Six button roles (primary, command, apply, segment, caution, help) cover every button outside the reference surfaces.
- Segoe UI with tabular figures on Windows; Cascadia Mono or Consolas for source.
- Motion has five duration tokens and three modes (Full, Reduced, Off).

## Colors

A cool graphite neutral ramp with a single instrument blue, plus a reserved set of semantic hues that each mean exactly one thing.

### Primary
- **Instrument Blue** (#4c9aff Dark, #0a66d8 Light): the one accent. Primary buttons, the selected tab underline, the rail's 3 px selected edge, focus borders, field focus, links and the palette Highlight. Ink on it comes from `readableOn` (black in Dark, white in Light).
- **Selected Fill** (#2f4b71 Dark, #d3e3f8 Light): the accent blended over panel at 32% (Dark) or 18% (Light). Checked commands, selected rail rows, workspace buttons, History tiles and HUD toggles.

### Neutral
- **Window** (#1b1e24 / #f3f4f6): the main window ground and the workspace bar's outer frame.
- **Panel** (#22262e / #ffffff): dock contents, fields, the workspace bar, tables.
- **Raised** (#2b3039 / #e9ecf0): command buttons, hover fills, tooltips, status chips, dock titles.
- **Border** (#3a404b / #c9ced6): 1 px rules, group dividers, field edges.
- **Text** (#e6e9ef / #1b1f24) and **Muted Text** (#a3abb8 / #5b6472): ink and secondary ink; muted also marks disabled text.

### Semantic
- **Geometry Selection** (#ffd21a / #c98a00): selected surface elements in the viewport only.
- **Geometry Hover** (#7fd3ff / #0b7bc0): pre-selection highlight in the viewport.
- **Warning** (#f5a524 / #b26a00): warning tone and chip edges; in Light it is pulled 25% toward text when used as text.
- **Error** (#f05252 / #c62828): error rings and dots; **Caution Text** (#ff7b72 / #b3261e) is the readable destructive ink.
- **Finish Green** (#3ecf8e / #147d4c): the SKETCH contextual tab, Finish sketch and a successful run outcome.
- **Agent Violet** (#b98cff / #7c3aed): the agent overlay's rings and callouts, kept apart from tutorial blue.

### Viewport and element palette
- **Viewport gradient** (#2a3140 to #11141a Dark, #e8edf4 to #c3ccd8 Light), grid minor and major lines, and RGB axis colours (X red, Y green, Z blue).
- **Front and back tints** (blue and orange) distinguish facet sides.
- **Edge classes**, shared by both schemes: bare violet #b07fe0, fixed red #e5534b, constraint teal #39c5bb, boundary blue #539bf5, single-edge yellow #e0c341, triple-junction orange #f08a24.

### Named Rules
**The One Accent Rule.** Blue is the only chrome accent. A second hue in chrome must name a state (warning, error, finish, agent), never decorate.

**The Reserved Yellow Rule.** Geometry Selection yellow belongs to selected geometry in the viewport. Panel and History selection use Selected Fill.

**The Token-Only Rule.** Every chrome colour is a Theme token or a blend of tokens, so Light follows Dark automatically. No literal hex in widget code.

## Typography

**Interface Font:** Segoe UI on Windows with OpenType `tnum` (tabular figures), falling back to the platform UI font. **Source Font:** Cascadia Mono, falling back to Consolas, at 10 pt in the Editor.

The interface uses the system UI size and differentiates by weight, colour and case rather than a large type scale. Numbers line up because every digit has the same width.

### Hierarchy
- **Body** (400, system size, tabular): labels, values, table cells, console text.
- **Body Strong** (600): primary buttons, the selected segment and tab, workspace buttons, document names, section headers in the Inspector.
- **Group Caption** (600, 10.5 px, muted): small captions above ribbon groups and button groups.
- **Shortcut Chip** (11 px, muted): key hints inside Search actions.
- **About Title** (system size plus 6 pt): the About dialog's product name only.
- **Code** (Cascadia Mono or Consolas, 10 pt): the `.fe` source editor.
- **Tutorial Caption and Eyebrow** (uppercase, 0.8x size with 106% spacing; monospace with 112% spacing in accent): tutorial and first-run cards only.

### Named Rules
**The Tabular Rule.** Numeric values are right-aligned in Inspector, Evolve and Design forms and tables. A field that also accepts an expression aligns right only while it holds a literal number.

**The Case Rule.** Dock, pane and task names use Title case. UPPER case is reserved for the ribbons and tutorial captions: the Design ribbon's task tabs and group captions (CREATE, MODIFY, ASSIGN) and the Editor ribbon's group captions (FILE, EDIT, NAVIGATE). This is the CAD-ribbon exception, kept by decision on 2026-12-11. Editor pane headers (Project, Outline, Bookmarks, Model preview, Inspector) are Title case.

**The Display Precision Rule.** Published numbers read at the display precision (default 10 significant digits; Edit > Preferences > Number display). The exact published decimal stays in the tooltip, Copy and `exactText`. A value that already fits shows unchanged.

## Layout

Docked desktop layout under one menu bar and one 31 px workspace bar (Evolve, Editor, Design, then the live model's name).

- **Spacing rhythm:** panel margins 12 px, row spacing 8 px, section gap 16 px, banner padding 8/12 px, icon-to-label gap 6 px.
- **Controls:** 28 px tall (26 px content plus a 1 px border); icon-only buttons are 26 px square.
- **Evolve:** workflow toolbars on top, a Console and History drawer on the bottom edge. The panel's title is its switch (a menu of the Evolve panels); the panel rail (28 px rows, 24 px compact) is optional, under Window > Panel rail, and off by default.
- **Design:** document strip 30 px, task row 28 px, command row 64 px; the ribbon is 124 px, or 96 px compact.
- **Compact:** a window or screen under 650 px tall. Evolve and Design with the Console fit 911x512 (1366x768 at 150%).
- **Narrow panels:** from 300 px wide a form never scrolls sideways; below 360 px labels stack above fields.
- **Icons:** 16 px for selectors and Browser rows, 20 px for the viewport HUD, 22 px for Design and Editor ribbon actions.
- Opening a panel closes the one it replaces first, so the window keeps its size. Task rows wrap rather than show scroll arrows.

## Elevation & Depth

Working chrome is flat. Depth comes from tonal layering: window, then panel, then raised, separated by 1 px border rules. Selection is a fill plus an accent edge, never a lift.

**Shadow Vocabulary**
- **Tutorial card shadow** (palette Shadow at 55% alpha, a three-pass box blur approximating a Gaussian): tutorial cards, the first-run panel and other guided-learning overlays only.

### Named Rules
**The Flat Bench Rule.** No drop shadows on docks, buttons, fields, chips or toolbars. If something needs to stand out, change its fill tier or add an accent edge.

## Shapes

Small, consistent corners on a dense grid.

- **Chips and rail rows** (3 px): status chips, document state chips, shortcut chips, rail rows, the live-model label.
- **Controls** (4 px): every role button, fields, the energy trace, run summary frames, Search actions.
- **Banners** (6 px): notices and banners.
- **Tutorial cards** (12 px): guided-learning cards and their primary button only.
- Joined buttons (Load + | Load −) square their inner corners and share one border seam. An apply suffix fuses to its field with no gap and square inner corners.
- Selection marks are lines, not shapes: a 3 px left edge on rail rows, a 2 px underline on task tabs and segments, a 2 px top line on drawer selectors and dock tabs.

## Components

Buttons follow the D-253 roles in `gui/theme.cpp`. Light uses the same rules with the Light tokens.

### Buttons
- **Primary:** the one filled action of a panel, dialog or player step. Accent fill and border, 600 weight, ink from `readableOn`. Hover moves the fill 17% toward text and draws a text-coloured border; pressed returns to accent; disabled is transparent with muted text and a border. Keyboard focus is a 1.5 px text-coloured ring.
- **Command:** an ordinary action. Raised fill with a transparent border; hover lightens (Dark) or darkens (Light) the fill and shows a border; pressed or checked uses Selected Fill; disabled is muted on panel. `listRow` stretches it with left-aligned text.
- **Apply:** a suffix fused to a field. Idle it is a check icon in muted ink; while the field differs from the published value it reads "Apply" in 600 weight on Selected Fill with an accent border.
- **Segment:** one of a set of checkable choices. Muted text, no fill; hover shows raised; checked is text in 600 weight with a 2 px accent underline. Filter toggles that can all be on together (Problems filters) are pill segments: a 1 px border and 4 px corners, Selected Fill when on.
- **Caution:** destructive or discarding. Outlined in caution text at 30% over panel, never filled; hover tints the ground 12%. A rarely used caution control (Restart engine) is quiet at rest: muted icon and no outline, with the caution colour on hover, press and focus.
- **Help:** manual, hint and explanation links. Quiet muted text; hover shows raised.
- Dialog button boxes map Accept, Yes and Apply to primary, Reject, No and Cancel to command, and Destructive to caution, keeping the platform order.

### Navigation
- **Workspace bar:** Evolve, Editor and Design buttons in 600 weight. Muted at rest, text on hover; the current workspace is text on Selected Fill. It is the only workspace selector.
- **Panel switch:** the open Evolve panel's title (icon, name, caret) opens the list of Evolve panels.
- **Evolve rail** (optional): rows with a 3 px left edge that turns accent when selected, over Selected Fill.
- **Viewport HUD:** grouped controls (view, camera, appearance, section and overlays, collapse) with hairline dividers in Border. A control with options shows the small corner caret; the section plane toggles on click and opens its options on press and hold or right-click.
- **Drawer selectors** (Console, History): a 2 px accent top line when selected.
- **Ribbon task tabs:** muted text; the selected tab gets a 2 px accent underline. The SKETCH contextual tab uses Finish Green.

### Chips and status
- **Status chips:** raised fill, 4 px corners, 3 px padding: engine state, open lesson, energy, volume residual, counts, uncommitted camera.
- **Document state chip:** muted text with a 1 px border. Unsaved or Changed since apply uses text with a warning border; Applied uses an accent border. The state reads without colour.

### Fields
- Panel ground, 1 px border, 4 px corners, accent border on focus. Placeholder and disabled text use muted. Selection background is accent.

### Design History tiles
- Normal: panel fill, 1 px border. Hover: raised. Selected: Selected Fill, 2 px accent border, a 3 px accent bar along the bottom, ink from `readableOn`. Error: a 1.5 px error ring and a 6 px error dot. Suppressed: 50% opacity with strike-out.

### Signature: Guided-learning card (sanctioned exception)
Tutorial cards, the first-run Start evolving panel, About fields, image notices and the drop zone share `gui/tutorial/cardstyle.*`. A 12 px corner, a surface slightly off the window (10% darker in Dark, 3% lighter in Light), a 1 px accent border at 55% alpha and a soft blurred shadow. Its primary button is white bold text on a horizontal gradient from the accent to the accent rotated 60° in hue, 10/20 px padding. Captions are uppercase and muted; eyebrows are monospace uppercase in accent. This voice belongs to guided learning and first-run surfaces only.

### Motion
Durations (Full mode): Fast 120 ms (hover fills), Standard 200 ms (travelling selection marks, crossfades), Emphasis 280 ms (a panel or drawer growing, a new History tile), Camera 250 ms, Flash 700 ms. Exits run at 0.7x. The only travel distance is 8 px. Reduced replaces movement with a fade of at most 120 ms and stops loops; Off is instant and ends in the same geometry. Windows' "Show animations" off selects Reduced. Every `--verify-*` route runs with motion Off.

### Focus
Every control that takes keyboard focus shows it. The workspace bar, rail rows, drawer selectors, document name and live-model name draw a 1 px accent border. Other tool buttons and role buttons get a 1.5 px accent ring, painted over the button, once the window has seen keyboard navigation.

## Do's and Don'ts

### Do:
- **Do** take every chrome colour from `Theme::tokens` or a blend of tokens, and register icons with `Theme::themed` so a live theme switch recolours them.
- **Do** give every button outside the reference surfaces one D-253 role: primary, command, apply, segment, caution or help.
- **Do** keep one primary (filled accent) button per panel, dialog or player step.
- **Do** hold every enabled text state to 4.5:1 against its ground; add new pairs to `Theme::roleTextPairs` so the check covers them.
- **Do** right-align numeric values and keep Segoe UI's tabular figures.
- **Do** give every icon-only control a tooltip and an accessible name.
- **Do** use the motion tokens in `gui/motion.h` (Fast 120, Standard 200, Emphasis 280 ms) and support Full, Reduced and Off.
- **Do** keep the guided-learning card style on tutorial and first-run surfaces, and use it consistently there.

### Don't:
- **Don't** build web-dashboard patterns in the working chrome: no hero numbers, KPI tiles or marketing-style cards.
- **Don't** use colour decoratively. Every hue must map to a state, an element type, an axis or the selection.
- **Don't** use Geometry Selection yellow outside the viewport; panel and History selection use Selected Fill.
- **Don't** fill a caution button; it stays outlined.
- **Don't** add drop shadows or gradients to docks, toolbars, buttons, fields or chips; those belong to the guided-learning card only.
- **Don't** put an opacity effect on live content or the OpenGL viewport; fade a grabbed overlay instead.
- **Don't** use corners larger than 6 px outside guided-learning cards.
- **Don't** write literal hex values in widget code or style sheets.
