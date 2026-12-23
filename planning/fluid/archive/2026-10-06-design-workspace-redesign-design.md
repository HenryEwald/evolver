# Design workspace redesign: design

Status: approved with feedback, 2026-10-06. Decision record: D-174 (recorded by R1).
Mockups: [Evolver Design Workspace Redesign](https://claude.ai/artifact/LrDYgA2Ragjoe3ueVE5qbx)
(six screens and a clickable ribbon component; approved, with the changes in
section 2.1).
Implementation plans: [2026-10-06-design-workspace-redesign-plan.md](2026-10-06-design-workspace-redesign-plan.md)
(R1-R3) and [2026-10-08-design-workspace-r4-r7-plan.md](2026-10-08-design-workspace-r4-r7-plan.md) (R4-R7),
executed with subagent-driven development; prompts in
[DESIGN_REDESIGN_PROMPTS.md](../../../DESIGN_REDESIGN_PROMPTS.md). Mockup sources: [mockups/](../mockups/).
Supersedes the workspace sections of the
[fluid modeler design](2026-10-04-fluid-modeler-design.md) (section 10, and the
sketch interaction in section 7). Its document model, generator, wall
integrals and physics gates stay in force.

## 1. Why this redesign exists

The FM2-FM7 Design workspace passes every recorded gate but is not usable:

1. **The viewport gets about 10 percent of the window.** `buildDesignTools()`
   inserts a `QTabBar` and an unbounded `QStackedWidget` of full forms into
   the same `QVBoxLayout` as the viewport, with no stretch factors and no
   splitter (`gui/fluid/designpanel.cpp:337-341`). The 280 px cap applies only
   to the inner scroll area (`:516`). At 3837x2085 the viewport is 13 percent of
   the height and cannot be resized.
2. **The sketcher is a test harness.** Constraints are added by choosing a
   kind in a combo box and typing point or entity IDs, read from `p2`/`e3`
   labels drawn on the canvas, into a line edit (`sketchpanel.cpp:40-44`,
   `viewportsketch.cpp:25-26`). Snapping is nearest point or midpoint within
   8 px, else a fixed 0.1-unit grid. There is no preview, no inference, no
   glyphs, no on-canvas dimensions and no edit tools.
3. **The plan specified widgets, not interactions.** "Like Fusion" appears
   only in the goal sentence. FM2.4 prescribed "tool tabs above the viewport
   (a `QTabBar` + `QToolBar` per tab)"; FM5.4 listed tools by name only.
4. **Gates never looked at the window.** Routes found controls by
   `objectName`, typed IDs, and captured `viewport->grabFramebuffer()` only.
   `verify_layout.cpp` has no Design checks. FM5.txt records that the route's
   click fell outside the tiny viewport and the camera was moved instead.
5. **The process rewarded passing gates.** Fourteen cold-start sessions,
   "Scope: FMn only", medium effort, no usability acceptance criterion, and a
   full 107-route batch after every phase that measured everything except the
   new feature's usability. Two files carry 23 lines over 300 characters,
   which resisted review.

The document model, evaluator, geometry, mesher, generator, wall fields,
sketch solver core, Author text-preserving import and every physics gate are
sound and are kept.

## 2. Goal and success criteria

A user opens the GUI and lands in the Design workspace on an empty
`Untitled.fe`. They sketch the way they would in Fusion, turn sketches into
liquids, walls, films and constraints, and edit the resulting `.fe` text in the
same window. They can also open any existing `.fe` there and keep working on
it. The viewport is the dominant surface.

The redesign is complete when:

- **Start.** A plain launch (no `--model`, no `--verify-*`) opens the Design
  workspace on a new `Untitled.fe` with no elements.
- **Space.** At 1600x960 with default panels, the viewport is at least 75
  percent of the window height and at least 60 percent of its area (75
  percent with Properties collapsed). The Browser floats over the viewport
  and covers no area except behind its rows.
- **Ribbon.** One top region holds the menus, the workspace switch, the tabs
  (DESIGN, FLUID, MESH, STUDY, RESULTS and a contextual SKETCH) and the tool
  groups. In the Design workspace the engine run controls move to STUDY.
- **Icons.** Every ribbon, Browser, HUD and command-dialog control uses the
  Evolver line icon set drawn in the mockup style (section 5.5).
- **Sketching.** No sketch task asks for an element ID. The scripted tasks
  in section 6.8 complete within their interaction budgets.
- **Datafiles.** Any `.fe` opens in Design. Its text is editable in the
  Datafile panel with diagnostics, its geometry shows in the viewport, and
  Save writes it back byte for byte when nothing changed. Design features
  add generated blocks to the same file without touching the user's text.
- **Parametric walls and general constraints.** A revolved spline profile
  becomes a wall emitted as `BOUNDARY n PARAMETERS 2`. Constraint, Film and
  Boundary-curve roles emit plain Evolver constraints, films and wires. Each
  family passes a reference gate in the real engine.
- **Reviewed by a person.** Every phase attaches full-window captures at
  scale 1, 1.5 and 2, and the user approves them before the next phase starts.

### 2.1 Changes from the mockups (user feedback, 2026-10-06)

1. Start in Design on an empty `Untitled.fe`.
2. `.fe` files are edited in this workspace too: the Generated datafile pane
   becomes an editable Datafile panel.
3. The Browser is an overlay: each row has a semi-transparent backing behind
   its text, and the rest of the Browser is fully transparent and passes
   mouse events to the viewport.
4. Lighter verification: feature-specific and visual checks per phase; the
   full regression batch runs once, at the end.
5. More icons in the mockup style.

## 3. Non-goals

Engine, bridge or protocol changes. Mesh booleans. 3D sketches. Freeform
(non-revolved, non-extruded) spline surfaces. Fusion's timeline rollback
marker (deferred). macOS and Linux layouts. Changes to the Explore/Evolve and
Author workspaces beyond sharing the ribbon frame and the icon set. Editing
the inside of a generated block by hand (the panel locks those lines).

## 4. Decisions

| ID | Decision |
| --- | --- |
| RD-1 | The **ribbon** replaces the tool tabs. It is built from `ActionSpec` entries with new `ribbonTab`, `ribbonGroup`, `ribbonOrder` and `ribbonLarge` fields, so the registry stays the one description per operation (gui/AGENTS.md). Groups whose buttons do not fit collapse to a dropdown, right to left. In the Design workspace the Run count, Run and Stop controls appear in the STUDY tab's RUN group, and the engine toolbars are hidden. Explore/Evolve keeps its toolbars. |
| RD-2 | The **central widget holds only the viewport** and its overlays. The **Browser is an overlay** on the viewport's left edge: a transparent tree whose rows paint a rounded, semi-transparent backing behind their text. Its mouse mask is the union of those row rectangles and its header, so clicks anywhere else reach the viewport. Properties (right, collapsible to a 24 px rail), Results, Datafile, Fluid setup, Mesh, Study and Program are `QDockWidget`s. Layout persists per workspace in `QSettings`; View › Reset layout restores the defaults. |
| RD-3 | Create and modify operations open a **command dialog**: a panel floating over the viewport's top-right corner (a sibling overlay of the viewport, never a reparent of the GL widget). It previews while you edit, and OK commits exactly one Design Undo entry. Cancel or Esc restores the document. Enter is OK. |
| RD-4 | Sketch interaction lives in a pure-logic **`SketchController`** (tool state machine, hover, snap, inference, pending points, selection, drag). It is unit-tested without widgets. The viewport only forwards mouse and key events in sketch coordinates and draws the `SketchView` the controller exposes. |
| RD-5 | **Snaps** use a radius of 10 logical px. Point snaps (endpoint, centre, midpoint, intersection, tangent) beat on-curve snaps, and on-curve beats the grid. Among point snaps the nearest wins, with ties broken in that order. A snap shows a glyph and a tooltip. Shift suspends snapping. The grid is adaptive: the minor step is the 1, 2 or 5 times power of ten nearest 10 logical px. |
| RD-6 | **Inference while drawing**: horizontal or vertical within 3 degrees, shared points from endpoint and centre snaps, point-on-curve from on-curve snaps, midpoint from midpoint snaps, tangent from tangent snaps, and perpendicular to the previous line of a chain within 3 degrees. Inferred constraints are created with the entity. A **typed value** (Tab to the length or angle box) creates a driving dimension. Each constraint draws a pickable glyph; Delete removes it. |
| RD-7 | **Constraints apply to the selection.** Select geometry, then click a constraint button or press its key. The button is enabled only when the selection fits. **Dimensions** are canvas objects with an editable value box. A value is an expression (MD-2): typing `r_tank` uses the design parameter, and typing `r_tank = 40` creates it. An over-constraining dimension can become a driven (reference) dimension. |
| RD-8 | **Solver.** Keep the Levenberg-Marquardt and pivoted-QR core (MD-3). Add the Midpoint, Concentric and Collinear constraints, driven dimensions (shown, not solved), and drag solving: move the dragged point to the cursor and re-solve warm-started; if the solve fails, the sketch is left unchanged. The budget is 8 ms for up to 300 unknowns; above it, dragging updates on release only. |
| RD-9 | **New sketch entities** (R4): centre rectangle, three-point and tangent arcs, polygon, slot, point, and a **spline** made of fit points with optional tangent handles (a piecewise cubic Hermite curve). **Edit tools**: trim, extend, break, offset, fillet, mirror, rectangular and circular pattern, project/include face edges, and the construction toggle. Each edit maps or removes the constraints it touches and never leaves a dangling reference. |
| RD-10 | **Wall surface representation** is a per-wall choice: *Exact* (MD-4: plane, cylinder, sphere, cone; unchanged), *Parametric boundary* (`BOUNDARY n PARAMETERS 2` for revolved profiles with splines or tori, `PARAMETERS 1` for curves), or *Level-set* (`rho = r(s)` piecewise polynomial, for profiles single-valued in the axial coordinate). Default: Exact when possible, else Parametric boundary. |
| RD-11 | **Spline-wall integrals.** Wetting, content and gravity fields on surfaces of revolution generalize the design section 8 construction from closed-form `f(s)` to a piecewise polynomial in the axial coordinate `s`. Over the wetted range the profile must be monotone in `s`, or the generator refuses with a diagnostic. Each piece of `A(s)` and `B(s, phi)` is a Chebyshev fit, degree at most 16, with the fit error checked against Gauss-Legendre quadrature (relative error 1e-10 or the generator refuses). The fields are emitted with `?:` conditionals. The closed/open self-check (design section 8) covers spline walls. |
| RD-12 | **Guards on boundary walls.** A vertex on a boundary cannot also have constraints (doc/constrnt.htm). Contact-line vertices sit on the boundary; the one-sided guard on the other free-surface vertices is a level-set `rho - r(s) >= 0` from RD-10. Where the profile is not single-valued in `s` there is no guard, and the diagnostic says so. |
| RD-13 | **General roles.** *Constraint*: a surface feature emits a plain level-set CONSTRAINT or a parametric BOUNDARY, with optional user energy and content integrands. The user chooses which liquid or film faces and edges lie on it. *Film*: a meshed surface with tension and no volume, such as a catenoid between rings. *Boundary curve*: a sketch curve or ring emitted as a 1-parameter BOUNDARY (the `fe/cat.fe` pattern), optionally fixed. |
| RD-14 | **The Design document is a `.fe` file.** It holds the user's text, zero or more **generated blocks**, and at the end an **embedded design block**: `/* evolver-design 1` + the `FluidDesign` JSON (with every `*/` written `*\/`) + `*/`. A plain `.fe` opens with an empty design and all of its text owned by the user. Saving with no design features writes the user text unchanged. `.evfd` files and templates still open; Save As offers `.fe` (default) and `.evfd`. |
| RD-15 | **Generated blocks.** The generator's output is split by datafile section (header declarations, vertices, edges, faces, bodies, read) and spliced into the matching sections of the user text between `// >>> design <section>` and `// <<< design <section>` marker lines. Missing sections are created in datafile order. Element IDs in a block start after the largest user ID in that section, rounded up to the next multiple of 1000. Names the generator declares that collide with user names get a `_d` suffix, and a diagnostic says so. Regeneration replaces the blocks only. If the spliced text fails to import, nothing is written and the panel shows why. |
| RD-16 | **Datafile panel.** A dock shows the whole file. User text is editable: an edit is applied through the Author text importer (`EditorDocument::applyText`) with diagnostics, as one Design Undo entry per editing pause. Generated blocks are read-only, tinted and marked with a lock. Selection syncs both ways: a viewport pick highlights the element's lines; placing the caret in an element's lines selects it. Buttons: Compare with last, Save .fe As, Unlink design (removes the blocks' markers so their text becomes user text, and clears the design). |
| RD-17 | **Start-up.** A plain launch opens Design on `Untitled.fe` (an empty design and empty user text). The engine starts with no model; Apply loads the file. `--model` and every `--verify-*` route keep today's start (Explore/Evolve), so existing routes are unchanged. Preferences › Start in offers Design (default) or Explore/Evolve. |
| RD-18 | **History bar.** A strip at the bottom of the workspace lists features in order. Clicking a feature edits it in its command dialog, right-click offers Suppress and Delete, and dragging reorders (through `applyDesignEdit`). |
| RD-19 | **Icons.** A new `gui/resources/icons/evolver/ev-*.svg` set (the `ev-` prefix keeps Lucide names from shadowing them in `Theme::icon`) in the mockup style: 24 px grid, 1.6 px round-capped strokes, `currentColor` for the main stroke (recoloured by `Theme::icon`) and fixed accent colours for meaning: sketch blue `#7fb2ff`, liquid `#5aa9ff`, bubble `#9fd0ff`, wall `#b8c0cc`, pinned and contact `#ffb454`, constraint `#c9a2f2`, construction `#e7c36a`/`#f0a24a`, finish `#3ecf8e`, fix `#ff8a8a`. Every Design-workspace control uses it; Lucide stays only where no Evolver icon exists. |
| RD-20 | **Verification is proportionate.** Each task runs its own unit tests and the build. Each phase runs only its own new or changed routes, a visual check (layout share assertion plus full-window captures at scale 1, 1.5 and 2 with `QWidget::grab()` of the top-level window), and the user's review of the captures. The full regression batch, the numerical comparison and the package rebuild run once, in R7. A phase that changes an existing route runs that route too. Real graphics only (existing rule). |
| RD-21 | **Code shape.** One statement per line. No new file over about 600 lines. `designpanel.cpp` is split by responsibility (section 9). |

## 5. Layout

### 5.1 Ribbon (mockup 1)

Row 1 is the menu bar, with an engine chip and the action search in its
corner. Row 2 holds the workspace switch, the tabs, the document name and
Save/Undo/Redo. Row 3 holds the tool groups: 22 px icons in 36 px buttons, and
a group label with a dropdown arrow. The total height is about 126 px at
scale 1.

### 5.2 Tabs and groups

- **DESIGN:** CREATE (Create sketch, Extrude, Revolve, Box, Cylinder, Sphere,
  Plate, Tank), MODIFY (Move, Rotate, Place on face, Duplicate, Delete),
  ASSIGN (Liquid, Gas bubble, Wall, Pinned edge, Constraint), CONSTRUCT
  (Offset plane, Axis), INSPECT (Measure, Section, Preview mesh), and
  Generate .fe.
- **FLUID:** MATERIALS, ASSIGN (adding Film, Boundary curve and Ghost),
  CONTACT (angles, interface tensions), LOADS (gravity, fill tank), plus a
  live readout of Bond number and units.
- **MESH:** SIZING, PREVIEW.
- **STUDY:** GENERATE, RUN (Apply, Solve, Stop, Run count, Refinements),
  CHECK, EXPORT.
- **RESULTS:** REPORT.
- **SKETCH** (contextual, green): CREATE, MODIFY, CONSTRAINTS (14 small
  buttons), DIMENSION, FINISH SKETCH.

### 5.3 Browser overlay

The Browser is 260 px wide from the viewport's left edge, starting 8 px below
its top. Each row's backing is `panel` at 72 percent opacity with a 4 px
radius, as wide as the row's indent, icon and text plus 10 px. The header
chip ("BROWSER", collapse arrow) uses the same backing. The collapsed Browser
is the header chip only. Hover and selection tint the row backing.

### 5.4 Docks and overlays

Properties is 290 px and collapses to a 24 px rail. Results, Datafile, Fluid
setup, Mesh and Study open on demand, tabbed with Properties. On the
viewport: the mode chip top left beside the Browser header; view cube top
right, with command dialogs and the Sketch Palette below it; the HUD bottom
centre, replaced by the key-hint bar while sketching; triad and sketch-status
chip bottom left. The History bar is 40 px and the status bar 24 px.

### 5.5 Icons

The mockup's icons become SVG files under `gui/resources/icons/evolver/` (RD-19).

## 6. Sketching

### 6.1 Entering and leaving

Create Sketch, then pick a plane (origin plane, offset plane, or a planar
face). The camera animates to look normal to the plane. The SKETCH tab
appears and the Sketch Palette opens. Finish Sketch (or double-click empty
space with no tool active) returns to DESIGN. Every sketch edit is a Design
Undo entry; a drawing chain merges into one entry.

### 6.2 Tools

| Tool | Input | Notes |
| --- | --- | --- |
| Line (L) | click points | chains until Esc or a click on the chain start |
| Rectangle (R) | two corners (R2); centre then corner (R4) | H/V inferred |
| Circle (C) | centre then radius (R2); 2-point, 3-point (R4) | |
| Arc (A) | centre, start, end (R2); 3-point and tangent (R4) | |
| Polygon, Slot, Spline, Point | R4 | |
| Dimension (D) | pick 1 or 2 entities or points, click to place, type a value | distance, radius, diameter, angle by pick |
| Fillet, Trim (T), Extend, Break, Offset (O), Mirror, Pattern, Project (P) | R4 | |
| Construction (X) | toggle on the selection | dashed orange |

### 6.3 Selection

Click picks the nearest point, entity or glyph within the snap radius.
Shift-click and Ctrl-click add to or toggle the selection. Dragging
left-to-right selects entities fully inside the window; dragging
right-to-left selects anything the window crosses. Delete removes the
selection; constraints that referenced it go too. Right-click opens a context
menu with the common tools and the constraints valid for the selection.

### 6.4 Drawing feedback

The pending entity follows the cursor (rubber band). Length and angle boxes
sit beside it; Tab moves focus into them and Enter commits. Snap glyphs:
square (endpoint), circle (centre), triangle (midpoint), X (intersection),
T (tangent), hourglass (on-curve). Inferred-constraint glyphs show beside the
cursor before the click.

### 6.5 Status colours

Fully constrained geometry is white (dark theme) or black (light theme).
Free geometry is blue. Geometry in conflict is red. Construction geometry is
dashed orange and projected geometry is purple. The status chip shows the
free degrees of freedom.

### 6.6 Dragging

Dragging free geometry re-solves with the dragged point at the cursor
(RD-8). Dragging a dimension label moves only the label.

### 6.7 Profiles

Closed loops are shaded and pickable as profiles; a loop inside a loop is a
hole (existing `profiles()`). An open chain is pickable only for surface
features: a Wall, Constraint or Film made by Revolve or Extrude.

### 6.8 Task budgets (scripted in the sketch route)

| Task | Budget |
| --- | --- |
| Draw a 40 x 20 rectangle at the origin, fully constrained | 2 clicks, then Tab, `40`, Tab, `20`, Enter |
| Dimension an existing circle's diameter to `2*r_tank` | D, 1 click, 1 placement click, type, Enter |
| Make two lines perpendicular | 2 clicks, 1 button |
| Close a line chain on its start point | 1 click on the start (no Esc needed) |
| Fillet a corner with radius 4 (R4) | Fillet, 1 click, type, Enter |
| Trim a crossing segment (R4) | T, 1 click |

## 7. Commands and roles (R5, R6)

- **Command dialogs** (mockup 3): Extrude, Revolve (with the wall surface
  representation), the primitives, Move/Rotate (with the existing gizmo),
  Place on face, Fill tank, Offset plane, Axis. Selection boxes take viewport
  picks, are highlighted, and clear with an x.
- **Roles**: Liquid, Gas bubble, Wall, Pinned edge, Ghost (existing), plus
  Constraint, Film and Boundary curve (RD-13).
- **Contact** stays derived from geometry (design section 6).

## 8. Generator additions

- Section splitting and splicing (RD-15) and the embedded design block (RD-14).
- `BOUNDARY` emission through `Authoring::EditorDocument::declareBoundary`,
  vertex parameter values, and `INTERP_BDRY_PARAM` where both ends of an edge
  are on the same boundary (R6).
- Spline-wall fields (RD-11), guards (RD-12), general roles (RD-13) (R6).
- A source map from each design element to the line ranges it emitted.

## 9. Code structure

| Unit | Responsibility |
| --- | --- |
| `gui/ribbonmodel.cpp/.h` | pure: tabs and groups from `ActionSpec`s; collapse widths |
| `gui/ribbon.cpp/.h` | `RibbonBar` widget |
| `gui/resources/icons/evolver/ev-*.svg` | the icon set (RD-19) |
| `gui/fluid/designworkspace.cpp` | enter and leave Design; ribbon and docks; start-up (from `designpanel.cpp`) |
| `gui/fluid/browseroverlay.cpp/.h` | the Browser overlay tree, row backings and mouse mask |
| `gui/fluid/designproperties.cpp` | Properties forms (from `renderDesign`) |
| `gui/fluid/designpanels.cpp` | Fluid setup, Mesh and Study dock forms (from `renderDesignTools`) |
| `gui/fluid/sketchsnap.cpp/.h` | pure: snaps and the adaptive grid |
| `gui/fluid/sketchinfer.cpp/.h` | pure: inference and selection applicability |
| `gui/fluid/sketchcontroller.cpp/.h` | pure: the interaction state machine |
| `gui/viewportsketch.cpp` | draws the `SketchView`; forwards events |
| `gui/fluid/sketchpalette.cpp` | Sketch Palette overlay and value boxes |
| `gui/fluid/datafiledoc.cpp/.h` | pure: `.fe` document = user text + blocks + embedded design; split and splice |
| `gui/fluid/datafilepanel.cpp` | the Datafile dock: editor, locks, diagnostics, selection sync |
| `gui/fluid/commanddialog.cpp/.h` | command dialog base (R5) |
| `gui/fluid/sketchedit.cpp/.h`, `spline.cpp/.h` | edit tools and splines (R4) |
| `gui/fluid/paramwall.cpp/.h` | spline-wall fields, boundary and level-set emission (R6) |
| `gui/fluid/historybar.cpp` | History bar (R5) |

`designpanel.cpp` and `sketchpanel.cpp` are removed once their code has moved.

## 10. Phases

| Phase | Deliverable | Depends on |
| --- | --- | --- |
| R1 Shell | Start in Design on `Untitled.fe`; ribbon from ActionSpecs; viewport-only centre; Browser overlay; panels to docks; run controls in STUDY; icon set | FM7 |
| R2 Sketch core | SketchController; snaps, inference, typed values; selection; glyphs; on-canvas dimensions; constraint commands; drag; Sketch Palette; SKETCH tab; ID typing removed | R1 |
| R3 Datafiles in Design | `.fe` document with embedded design and generated blocks; Datafile panel with editing, locks, diagnostics and selection sync; open plain `.fe` with geometry display; Save/Save As | R1 |
| R4 Sketch entities and edit tools | RD-9 | R2 |
| R5 Command dialogs and history | Command dialogs; History bar; open-profile surface features | R2, R3 |
| R6 Parametric walls and general roles | Spike, spline-wall fields, boundary and level-set walls, guards, Constraint/Film/Boundary-curve roles; physics gates | R4, R5 |
| R7 Release | Docs, templates re-saved as `.fe`, full regression batch, numerical comparison, package | R6 |

## 11. Verification

| Gate | Expected result |
| --- | --- |
| Visual (every phase) | Viewport at least 75 percent of the height and 60 percent of the area at 1600x960; Browser overlay mask covers only its rows; no elided ribbon labels at 1366x768, 1600x960 and 1920x1080 at scale 1, 1.5 and 2; captures saved and approved by the user |
| Start-up (R1) | A plain launch shows Design, `Untitled.fe`, no engine model and no engine command sent |
| Ribbon (R1) | Every ribbon button maps to one `ActionSpec` with a tooltip, an accessible name and an Evolver icon |
| Sketch tasks (R2, R4) | Section 6.8 budgets met by real mouse and key events on the viewport; resulting sketches solve to the expected geometry within 1e-12 |
| Datafiles (R3) | `fe/cube.fe`, `fe/mound.fe` and `fe/tankex.fe` open, save byte for byte, show their geometry, and accept a text edit with diagnostics; a design added to `fe/cube.fe` splices blocks that the engine loads, and the user text outside the blocks is unchanged byte for byte |
| Edit tools (R4) | Unit tests per tool: exact geometry, no dangling constraint, Undo restores the document byte for byte |
| Command dialogs (R5) | Preview changes no document state; OK adds one Undo entry; Cancel restores byte for byte |
| Boundary spike (R6) | A cylinder wall emitted three ways (exact, level-set, 2-parameter boundary) gives the same tank-meniscus energy within 1e-6 relative after the same refinement |
| Spline walls (R6) | Closed/open self-check; a revolved spline tank agrees with its level-set form within 0.5 percent; a hand-written parametric-boundary version of `fe/tankex.fe` (its cylinder wall as `BOUNDARY 2 PARAMETERS 2`, `CONVEX` removed from both files) matches the constraint version within 1e-6 relative after the same refinement |
| General roles (R6) | A catenoid film between Boundary-curve rings matches `fe/cat.fe` energy within 0.5 percent |
| Release (R7) | Full route batch zero FAIL; 24-numerical 9/9; protocol tests; package selftest |

## 12. Risks

- **Splicing into user text** (R3) can meet unusual datafiles (macros,
  `#include`, `read` sections, `define` attributes). The splice is checked by
  re-importing the whole text; on failure nothing is written and the design
  stays unspliced, with the reason.
- **Two-parameter boundaries with integrands are rarely exercised** in the
  samples (`fe/column.fe` uses 1-parameter boundaries). The R6 spike runs
  first; if the engine misbehaves, spline walls fall back to Level-set.
- **Spline-wall field accuracy.** Chebyshev fits are checked numerically and
  refused above tolerance.
- **Overlay compositing.** The Browser overlay relies on `QOpenGLWidget`
  composition with translucent sibling widgets. R1 verifies it in a real
  window at every scale; the fallback is a narrow opaque dock.
- **Drag-solve performance** on large sketches (RD-8 fallback).
- **Route churn.** Six routes (`design-workspace`, `fluid-physics`,
  `fluid-multiphase`, `fluid-results`, `fluid-templates`, `sketch`) find the
  old tab bar and line edits by `objectName`. R1 and R2 rewrite them in the
  same commit as the UI change.
