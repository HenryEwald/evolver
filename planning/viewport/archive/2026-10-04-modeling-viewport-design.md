# Modeling-grade viewport and desktop polish: design

Status: approved design, 2026-10-04. Implementation plan:
[2026-10-04-modeling-viewport-plan.md](2026-10-04-modeling-viewport-plan.md). The companion
[fluid modeler design](../../fluid/archive/2026-10-04-fluid-modeler-design.md) reuses this
renderer, navigation, cube and HUD in its Design workspace (MD-7: GUI-local camera).
Decision record: [D-142](../../gui/DECISIONS.md).

This plan follows the completed desktop GUI (phases 01-24, V01-V14; see
[STATUS](../../gui/STATUS.md)). It raises the viewport and the application chrome
toward the interaction and visual quality of modeling programs such as
Autodesk Fusion and ANSYS Mechanical. It does not change the engine.

## 1. Goal and success criteria

A user who knows Fusion or ANSYS can orient, navigate, inspect and present a
Surface Evolver model without reading the manual, and the application looks
deliberate rather than provisional.

The work is complete when:

- A view cube and an axis triad always show the camera's orientation, and
  clicking the cube reaches every standard view with an animated transition.
- Orbit turns about the point under the cursor, the wheel zooms toward the
  cursor, and three mouse schemes (Evolver, Fusion 360, ANSYS) are selectable.
- The viewport is antialiased and lit, offers five visual styles, and can
  emphasize the engine's edge classes, show vertices, shrink elements, tint
  facet orientation, show X-ray transparency, a ground grid and a section plane.
- Toolbars and panels use a consistent icon set and theme. The Model tree is
  live, the viewport and tree have context menus, and elements pre-highlight
  under the cursor.
- Every existing gate still passes, the engine and CLI are unchanged, and the
  published camera, clipping and exports stay engine-authoritative.

## 2. Scope

In scope, as selected by the user:

1. **Navigation and orientation**: view cube, axis triad, standard and
   isometric views, Home, saved views, animated transitions, orbit about a
   pivot, zoom to cursor, zoom to selection, mouse presets, perspective display.
2. **Rendering and display modes**, including mesh display: MSAA, lighting
   presets, gradient background, visual styles, edge-class emphasis, vertex
   markers, element shrink, orientation tint, X-ray, ground grid, section plane.
3. **App-wide polish**: icons, toolbars, viewport HUD bar, theme, dock title
   bars and tabs, status bar, live Model tree, context menus, hover highlight.

Out of scope (deferred, see section 13): mesh quality analytics, result
contour plots, multi-selection and box selection, any engine, bridge or
protocol change, new numerical methods, other platforms.

## 3. Constraints carried over

These are existing accepted rules ([gui/AGENTS.md](../../../gui/AGENTS.md),
[protocol.md](../../gui/protocol.md)). Nothing in this plan relaxes them.

- **The engine is the numerical authority (D-003, D-025).** Display floats are
  a rendering approximation. Every presentation feature in this plan works on
  the published snapshot and never feeds a number back as model data.
- **The camera is `view_matrix` (D-029).** Navigation composes matrices the way
  `src/grapher.c` does and commits once per gesture as
  `view_matrix[i][j] := value` through `Shell::dispatch`.
- **One route to the engine.** Every command a new control sends goes through
  `Shell::dispatch`, appears in History and, if it is a new operation, is an
  `ActionSpec` in `gui/actions.cpp`.
- **Selections are typed, oriented identities** with generation and revision.
  Context-menu operations follow the Mesh panel's refusal rules (D-043, D-044).
- **Engine display semantics are honoured.** CLEAR, UNSHOWN, show predicates,
  engine colours, `backcull`, `shading`, `interp_normals` and the
  INVISIBLE_EDGE rule keep their phase-17 meaning in every style.
- **Pinned kit.** Qt 6.8.3 `win64_mingw`, MinGW-w64 GCC 13.1.0, C++17,
  desktop OpenGL 2.1 / GLSL 1.20 minimum. No new 3D toolkit.

## 4. Decisions

| ID | Decision | Consequence |
| --- | --- | --- |
| VD-1 | Split the viewport into focused units (section 5) and keep the OpenGL 2.1 / GLSL 1.20 baseline. VTK and Qt Quick 3D are rejected: a large MinGW dependency, a broken pinned kit and a projection that violates D-029. | No change to the release GPU floor. Each unit is testable alone. |
| VD-2 | Everything the engine camera can express is engine camera: orbit about a pivot, zoom to cursor, standard views, cube clicks, Home, saved views. Perspective is a **display-only** presentation setting. It is labelled in the viewport, never committed, and not used by exports. | Typed views, exports and dragged views still agree. Perspective is a viewing aid only. |
| VD-3 | Axis convention: model +Z is up. The identity camera is **FRONT**, viewed from +X with +Y to the right. This is the legacy default view (`gui/camera.cpp` `axisRotation`, `src/glutgraph.c` vt3). Cube faces: FRONT +X, BACK -X, RIGHT +Y, LEFT -Y, TOP +Z, BOTTOM -Z. | A model that loads with the identity camera shows the FRONT face of the cube. A datafile's own view matrix is shown as whatever orientation it is. |
| VD-4 | The view cube and standard views are available only for space dimension 3. A 2D model gets an X/Y triad and Top only. A model above 3D shows the cube disabled, with the reason that the engine projects it. Orbit, pan and zoom stay as they are today in every dimension. | No invented higher-dimensional orientation semantics. |
| VD-5 | Default presentation: **Engine** visual style with **Studio** lighting. The **Legacy** preset reproduces today's picture exactly and is one click away. Gates that assert pixel colours pin Legacy. | New users get the modern look; existing pixel evidence stays comparable. |
| VD-6 | The section plane drives the engine's own clip plane. A drag previews locally by discarding fragments; release commits `clip_coeff` and `clip_view` through the registry. | Exports and typed commands see the same section. |
| VD-7 | Icons: vendored Lucide SVGs (ISC license, with portions under Feather's MIT license), recoloured to theme tokens at load through `QSvgRenderer`. Add Qt6::Svg to the kit, CMake, installer and `NOTICES.txt`. Icons that Lucide lacks (view cube, visual styles) are drawn in the same 24-unit, 2-unit-stroke style and kept in the repository. | One coherent icon vocabulary, crisp at DPI 1 to 2. |
| VD-8 | Multi-selection and box selection are deferred to their own plan. Hover pre-highlight uses the same `pickAt` as a click. | No set-selection command semantics are invented here. |
| VD-9 | Lighter gates (the user's choice): one real-window route per phase plus the full regression batch, recorded as one summary file per phase in `planning/viewport/validation/`. No session cards or per-card STATUS entries; `planning/gui/STATUS.md` carries one pointer line. | Less ceremony. Real-engine and real-graphics checks are still required. |

## 5. Architecture

`Viewport` stays the `QOpenGLWidget` and keeps its public API (`setSnapshot`,
`setDisplay`, `pickAt`, `projectPoint`, `fit`, `commitCamera`, author overlay).
It routes input and delegates the rest.

| Unit | File | Responsibility | Depends on |
| --- | --- | --- | --- |
| `ViewPresentation` | `presentation.h/.cpp` | Plain value type: visual style, lighting, perspective, mesh-display options, grid, X-ray, cube/triad visibility, animation, Home and named views. `legacy()` and `studio()` presets; JSON read/write. | Qt core only |
| `SceneRenderer` | `scenerenderer.h/.cpp` | Shader programs (Studio and Legacy), vertex buffers, CPU rebuild from `Snapshot` + `DisplayState` + presentation, and the passes in section 7. Moves `rebuild`, `draw` and the scene part of `paintGL` out of `viewport.cpp`. | `Snapshot`, `DisplayState`, `ViewPresentation`, `Camera` |
| `Camera` (extended) | `camera.h/.cpp` | Adds public `apply(matrix)` (left-multiply, as today's private `leftMultiply`), `decompose()` into rotation, uniform scale and translation, and `compose()`. The existing operations are unchanged. | - |
| `NavigationController` | `navigation.h/.cpp` | Maps mouse, wheel and key events to camera operations for the active preset. Owns pivot orbit, zoom to cursor, zoom to selection, standard-view targets and animation. Calls back into `Viewport` to preview and commit. | `Camera`, `ViewPresentation` |
| `ViewCube` | `viewcube.h/.cpp` | Pure geometry: given the camera rotation and a widget rectangle, lays out the cube (26 targets, roll arrows, Home) and the triad, paints them with `QPainter`, and hit-tests a pixel to a target. | `Theme` |
| `SectionTool` | `sectiontool.h/.cpp` | Section plane state (engine plane index, normal, offset), the gizmo, the local preview uniform and the commit commands. | `Camera`, registry |
| `ViewportHud` | `viewporthud.h/.cpp` | Overlay `QWidget` bar at the bottom of the viewport (section 9). | `Theme`, `ViewPresentation` |
| `Theme` | `theme.h/.cpp` | Colour tokens for dark and light, the `QPalette` and the small style sheet, and `Theme::icon(name)`, which loads, recolours and caches the SVG icons per DPR. | Qt6::Svg |
| Model tree, context menus | `modeltree.cpp`, `contextmenus.cpp` | `Shell` member functions, like the existing panels. | published state, registry |

Data flow is unchanged at the edges: the engine publishes state and a
snapshot, `Shell` hands them to `Viewport`, and `Viewport` hands them to
`SceneRenderer`. Presentation changes come from the HUD, menus or
preferences into one `ViewPresentation` held by `Viewport`. A presentation
change that alters geometry (style, shrink, edge classes, vertices) marks the
scene dirty. A change that alters only uniforms (lighting, X-ray alpha,
perspective, section preview) does not rebuild buffers.

All new `.cpp` files are listed in `gui/CMakeLists.txt`. Icons live in
`gui/resources/icons/` with `gui/resources/resources.qrc`.

## 6. Camera and navigation

### Composition

All operations act on `Camera::view` (HOMDIM x HOMDIM) by left
multiplication, as `src/grapher.c` does, so the committed matrix is an
ordinary engine camera.

- **Pivot orbit.** At press, the pivot is the model display-space point under
  the cursor (the picked primitive's point at the pick depth). On a miss it is
  the centre of the snapshot's bounding box. With `q` the pivot in view space,
  each orbit step applies `T(q) * R * T(-q)`, where `R` is the existing
  `spin`/`tip` rotation. A pivot marker is drawn while the gesture lasts.
- **Zoom to cursor.** With `q` the view-space point under the cursor at the
  scene-centre depth, a wheel notch applies `T(q) * S(f) * T(-q)` with
  `f = 1.2^notches` (the existing `zoomPerNotch`). The point under the cursor
  stays fixed on screen.
- **Zoom to selection.** Frames the bounding box of every published primitive
  of the selected source element (all copies), by the same rule as `fit()`.
- **Standard view.** The target keeps the current uniform scale and the
  view-space position of the scene centre, and replaces the rotation with the
  named view's basis. If the current matrix is not a similarity (a typed
  `view_matrix` can shear), the target uses the cube root of the 3x3
  determinant as its scale, and the transition says so in the status bar.

### Standard views

Each view is named by the direction the viewer looks from (VD-3). Up is +Z
except for TOP and BOTTOM, whose up is -X and +X respectively, so +Y stays to
the right and the far side of the model is at the top. Every row is a
right-handed basis (right = forward x up).

| View | From | Screen right | Screen up |
| --- | --- | --- | --- |
| FRONT (identity) | +X | +Y | +Z |
| BACK | -X | -Y | +Z |
| RIGHT | +Y | -X | +Z |
| LEFT | -Y | +X | +Z |
| TOP | +Z | +Y | -X |
| BOTTOM | -Z | +Y | +X |
| Isometric (4) | the four (+-1, +-1, +1) octants | derived | +Z projected |

The cube's 26 targets are its 6 faces, 12 edges and 8 corners. An edge looks
from the sum of its two face directions; a corner from the sum of its three.
The roll arrows rotate 90 degrees about the viewing axis. Home restores the
saved Home view, or the camera the model loaded with if none is set. Dragging
on the cube orbits like the viewport.

### Animation

A transition interpolates the rotation by quaternion slerp, the scale
geometrically and the translation linearly over 250 ms with a cubic ease-out,
redrawing each frame as a local preview. The final frame sets the exact target
matrix, not the last interpolated one, and commits once. A new gesture cancels
a running transition and keeps the current camera as the preview. With
animation turned off, the target is applied at once.

### Mouse presets

| Action | Evolver (default) | Fusion 360 | ANSYS |
| --- | --- | --- | --- |
| Select (click) | Left | Left | Left |
| Orbit | Left drag | Shift + middle drag | Middle drag |
| Pan | Middle drag, Shift + left drag | Middle drag | Ctrl + middle drag |
| Zoom | Wheel (to cursor) | Wheel (to cursor) | Wheel (to cursor), Shift + middle drag |
| Box zoom | - | - | Right drag |
| Context menu | Right click | Right click | Right click without drag |

Existing keys stay: arrows orbit, `+`/`-` zoom, `F` fits. New keys, when the
viewport has focus: `H` Home, `1`/`3`/`7` FRONT/RIGHT/TOP, `Ctrl+1`/`Ctrl+3`/
`Ctrl+7` BACK/LEFT/BOTTOM, `0` isometric, `P` perspective, `Z` zoom to
selection. They do not collide with the window shortcuts (F5, F10,
Shift+F5, Ctrl+R, Ctrl+L, Ctrl+Shift+A/R/N/O). Every viewport action is also in
View > Navigation and View > Standard views, so the phase-22 keyboard rule
still holds.

### Perspective (display only)

A vertical field of view of 30 degrees, with the eye at the distance that
frames the legacy +-1.4 window, composed with the same axis rotation.
`projectPoint`, `pickAt`, labels, the cube and the triad all use the projection
actually drawn. The HUD shows "Perspective - display only". Committed cameras,
saved views, workspaces and engine exports stay orthographic.

### Commit rules

Unchanged from phase 09: one commit per gesture or transition, none if the
engine already holds the camera, and a refused boundary leaves the preview
visible. The HUD shows a "Camera not committed" chip with a Commit button
while a preview is outstanding. It never auto-sends later.

## 7. Rendering

### Surface and passes

`main.cpp` requests 4x multisampling in the default `QSurfaceFormat`. If the
context grants none, rendering continues without it and the Display panel says
"Antialiasing unavailable". Each frame:

1. **Background**: a vertical gradient between two theme tokens (Studio), or
   today's flat clear colour (Legacy).
2. **Fills**: facet triangles with polygon offset, as today.
3. **Edges and vertex markers**: lines, then points (`gl_PointSize` with
   `GL_VERTEX_PROGRAM_POINT_SIZE`).
4. **Grid** (when on): depth-tested lines that fade with distance.
5. **Transparent pass**: X-ray fills and the section plane quad, blended with
   depth writes off.
6. **Selection and hover highlight**: unoccluded, as today.
7. **QPainter overlays**: labels, engine display text, the triad, the cube,
   the pivot marker and the gizmo handles.

### Lighting

- **Legacy**: today's per-vertex headlight, `color * (0.35 + 0.65 * |n.z|)`
  after the axis rotation, unchanged.
- **Studio**: per-pixel, two-sided (`gl_FrontFacing` flips the normal), with
  a hemisphere ambient (sky and ground tokens, by `n . up`), a key light from
  upper front left, a fill light at 30 percent from the opposite side, and a
  low Blinn-Phong highlight (strength 0.15, exponent 32).
- The engine `shading` flag off means flat colour in both presets. When the
  engine supplies normals, `interp_normals` keeps its meaning.

If the Studio program fails to link, the renderer uses Legacy and reports it
in the Display panel. Only the failure of both is a viewport failure.

### Visual styles

| Style | Fills | Edges |
| --- | --- | --- |
| Engine (default) | Follows the engine's hidden-surface flag | Follows the engine's edge rules, exactly as today |
| Shaded | On | Only emphasized edge classes, when that option is on |
| Shaded with edges | On | Every non-CLEAR edge in its engine colour |
| Wireframe | Off | Every non-CLEAR edge |
| Hidden line | Background colour, depth only | Every non-CLEAR edge, depth-tested |

In every style, CLEAR is never drawn, UNSHOWN facets are never filled,
INVISIBLE_EDGE segments of UNSHOWN facets are skipped and engine colours are
used. When a local style differs from the engine's own flags, the Display
panel says which engine setting it overrides for display. The engine flag is
not changed.

### Mesh display options

- **Edge-class emphasis.** The class comes from the edge-type bits on each
  primitive, in the engine's priority order (`src/extern.h`): BARE, FIXED,
  CONSTRAINT, BOUNDARY, SINGLE, TRIPLE, then regular. Each class has a theme
  colour and a 2-pixel width. A legend in the HUD lists class names with
  swatches, and the hover tooltip names the class, so the information is not
  carried by colour alone.
- **Vertex markers.** One 5-pixel point per distinct (vertex ID, transform
  index).
- **Element shrink.** Each display triangle moves toward the centroid of all
  triangles sharing its (facet ID, transform index), by a factor from 0 to
  0.3. A tessellated curved facet therefore shrinks as one engine facet.
- **Orientation tint.** Front faces (the captured winding, which is the facet's
  orientation) take the theme's front colour and back faces its back colour,
  with a legend. Engine facet colours return when it is turned off.
- **X-ray.** Fills drawn at alpha 0.3, sorted back to front by centroid depth
  when the camera settles; unsorted while a drag is in progress.
- **Ground grid.** For space dimension 3 only: the plane at the bounding box's
  minimum Z, extending twice the box. Spacing is 1, 2 or 5 times a power of
  ten, close to one tenth of the extent, with a major line every 5. The HUD
  shows the spacing.

### Performance budget

Measured on the D-137 fixtures (`cube.fe` at 24, 6144 and 98304 facets) on
the release hardware: orbit at least 60 frames/s at 6144 facets and at least
30 frames/s at 98304, in Studio lighting with Shaded with edges. A snapshot
rebuild must not regress the phase-22 state-arrival measurement by more than
10 percent.

## 8. Section plane

- The tool owns one engine clip plane `k`: the lowest index from 1 to 10 whose
  four coefficients are all zero, or one the user picks. The panel names it.
  Other planes are left alone; the Display panel remains the full control.
- The engine keeps `a x + b y + c z <= d` (`doc/graphics.htm`, Clip view). The
  gizmo shows the plane as a translucent quad over the bounding box, with an
  arrow handle along the normal. The HUD popup offers X, Y, Z, Align to view
  and Flip side.
- While dragging, fragments outside the kept half-space are discarded locally,
  using the same inequality, and the HUD shows "Section preview - release to
  apply".
- On release, the tool dispatches `clip_coeff[k][1..4] := ...` and
  `clip_view on`, as the existing `display.clip_coeff` and `display.clip_view`
  actions do, followed by the existing display request. The engine snapshot
  then replaces the preview. Turning the tool off sends `clip_view off` and
  keeps the coefficients.
- The tool is disabled, with the reason, when no model is loaded, when the
  space dimension is not 3, and while the engine is busy or at a prompt.

## 9. Desktop polish

### Icons and toolbars

- `ActionSpec` gains an optional `icon` resource name. Menus, toolbars, action
  search and forms show it when present.
- The Workflow toolbar groups File (Open, Save snapshot), Run (Step, run count,
  Run, Stop, Force terminate) and Mesh (Refine) with icons; Run keeps its text
  label. The Workspace toolbar becomes icon buttons with tooltips. No action is
  removed, and every one keeps its shortcut or menu path.
- A **viewport HUD bar**, centred at the bottom of the viewport on a
  translucent rounded background, holds: Home, Fit, Zoom to selection,
  Standard views (menu), Perspective, Visual style (menu), Lighting (menu),
  Section, X-ray, Grid and Display options (edge classes, vertices, shrink,
  orientation tint). It can collapse to one button. The HUD is hidden in Author
  mode, which keeps its own X/Y workplane. In the fluid modeler's Design mode the
  cube, triad, HUD and `NavigationController` run on a GUI-local camera that is
  never committed (fluid design MD-7).

### Theme

`Theme` holds named tokens (window, panel, raised, border, text, muted text,
accent, selection, hover, warning, error, viewport top and bottom, grid minor
and major, axis X/Y/Z, edge classes, front and back tint) for dark and light.
It follows the Windows colour scheme by default, with an override in
preferences. Body text reaches a contrast ratio of at least 4.5:1 against its
background in both themes.

### Docks, tabs and status bar

- Dock title bars show the panel icon and title, plus icon Float and Close
  buttons with tooltips and accessible names, replacing the text "Float" and
  "x".
- Tabbed dock groups show icon and short label, with the full title as a
  tooltip. No tab elides at 1280 x 800 at scale factors 1, 1.5 and 2.
- The status bar has segments: an engine-state chip (dot and text: Ready,
  Running, Input needed, Stopping), energy, volume residual, counts and the
  camera-commit state. An indeterminate progress bar shows during an execution.

### Live Model tree

The fixture placeholder is replaced by a tree built only from published
state:

- Model: file, representation, model order, dimensions.
- Parameters (name and value).
- Constraints and Boundaries.
- Quantities and method instances.
- Bodies (volume, target, pressure).
- Elements, with counts per type. Opening a type shows the element browser for
  that type.
- Procedures and functions (published symbols).
- Views (Home and saved views; local).

A new snapshot updates the tree in place and keeps expansion and selection.
Double-click opens the owning panel or form. The tree sends nothing by itself.

### Context menus and hover

- **Right click on an element** picks it exactly as a left click does,
  confirms the selection, then lists the registry actions for that element
  type whose capability is available: Inspect, Zoom to, Refine, Equiangulate,
  Delete, Dissolve, Set/Unset fixed, Set colour and Pop, as applicable. Each
  one opens the same form or sends the same command as the Mesh, Model or
  Selection panel, with the same refusal rules.
- **Right click on empty space**: Standard views, Fit, Home, Set current as
  Home, Save view, Visual style, Perspective, Grid, Section and Copy view image.
- **Model tree items** offer their owning panel's actions (edit a parameter,
  set a body target or pressure, report a quantity, call a procedure form).
- **Hover pre-highlight.** When no button is held, at most one `pickAt` per
  frame. The hovered element is drawn in the hover token, and after 400 ms a
  tooltip names it, for example "edge 7 - boundary - copy 2". Hover is off
  while dragging, in Author mode and without a snapshot. If the median
  `pickAt` time exceeds 8 ms at 98304 facets, a screen-space bucket grid is
  built when the camera settles and used by both hover and click, so both
  still give identical answers.

## 10. Persistence

- **Preferences** (`QSettings`, `SurfaceEvolver/evolver-gui`, group
  `viewport`): mouse preset, default style and lighting, multisampling,
  animation, cube and triad visibility, theme, toolbar label mode.
- **Workspace** (`.evw`): one new optional object, `presentation`, holding the
  style, lighting, perspective, mesh-display options, grid, X-ray, the section
  tool's plane index, Home and the named views. Views store `dimension` and
  `view` as exact decimal strings, like the existing `camera` key. The
  workspace format has no version key and ignores unknown keys, so older
  builds still open new files and new builds open old ones with preference
  defaults.
- Restoring Home or a saved view commits it through the existing camera
  route. A view whose dimension differs from the loaded model is refused, with
  the reason.

## 11. Degraded and error cases

| Case | Behaviour |
| --- | --- |
| No multisampling | Render without; Display panel notice. |
| Studio shader fails | Use Legacy; notice. Both fail: today's "Viewport unavailable". |
| Commit refused (busy, prompt) | Preview stays; HUD chip with Commit. |
| No snapshot, fixture shown | Cube, HUD and hover are disabled. |
| Truncated or non-finite snapshot | Existing notices; presentation applies to what was published. |
| Space dimension 2 or above 3 | VD-4. |
| Selection becomes stale | Context and zoom-to-selection refuse with the existing reason. |
| Model reload | Hover and highlight clear; presentation and named views persist. |

## 12. Verification

Gate policy VD-9. Each phase:

1. Builds the GUI with the pinned kit. The engine is not rebuilt, because no
   engine source changes.
2. Runs its new route, `--verify-<name> DIR`, in an exposed off-desktop window
   on real graphics against the real engine, with the route added to
   `planning/gui/validation/regression-routes.txt`.
3. Runs the full regression batch with `planning/gui/validation/regressions.ps1`.
4. Writes `planning/viewport/validation/VPn.txt`: build line, route result,
   batch summary, the measured numbers and any failure kept as found.

Routes that assert pixel colours today (`authoring`, `display-entry`,
`display-text`, `periodic`, `simplex`, `viewport`, `workflow`) set the Legacy
preset at start in VP1, so their evidence stays comparable.

| Phase | Route | Checks |
| --- | --- | --- |
| VP1 | `presentation` | Legacy pixels at fixed probes equal a baseline captured from the pre-change build. The granted sample count is logged. Every registered icon renders non-null at DPR 1, 1.5 and 2. Both themes apply. Orbit frame rate is at least 90 percent of the baseline. |
| VP2 | `navigation` | All 26 cube targets, roll, Home and the six key views reach their expected matrices within 1e-12, with exactly one `view_matrix` command each in History. An independent engine given the same commands publishes the same view. The pivot and the cursor point stay within 1 pixel during orbit and zoom. Perspective sends nothing, and a PostScript export is identical with it on and off. Picking is correct under perspective. Mouse presets are tested with synthetic Qt events. A saved view round-trips through `.evw`. The cube is hidden on a 2D model (`fe/slidestr.fe`) and disabled, with its reason, on `fe/simplex3.fe`. |
| VP3 | `visual-styles` | Pixel probes per style and lighting. `show_expr` predicates, CLEAR and engine colours are honoured in every style. Edge classes appear on samples that have them (for example `fe/mound.fe` constraint edges, `fe/cat.fe` boundary edges, `fe/phelanc.fe` triple edges; VP3 confirms each sample publishes that class). The orientation tint flips after `reverse_orientation` of a facet. Shrink groups a tessellated facet on `fe/quad.fe`. X-ray and grid. The section 7 frame-rate budget. |
| VP4 | `section` | The gizmo commits exactly the expected `clip_coeff` and `clip_view` commands. The resulting snapshot hash equals an independent engine's after the typed commands. The preview discards the same side the engine keeps at probe points. Off restores the view. A busy engine refuses. |
| VP5 | `chrome` | The existing `layout` route passes at 1, 1.5 and 2 with no elided tabs. Every toolbar and HUD control has an accessible name, a tooltip and a shortcut or menu path. Theme text contrast is at least 4.5:1. The `usability` route passes. |
| VP6 | `model-tree` | The tree equals published state after typed commands change parameters, bodies, quantities and counts. Each context action sends the same command as its panel, and a stale selection is refused. Hover equals click at sampled pixels, and the hover timing budget is met. |
| VP7 | full batch | `gui/README.md`, `gui/user-guide.html`, `CLAUDE.md` and `gui/AGENTS.md` are updated. The package is rebuilt with Qt6::Svg and its plugins, `NOTICES.txt` has the icon licence, and `selftest.ps1` and `--verify-package` pass. `planning/gui/release-checklist.md` records the new installer hash. |

## 13. Phases

| Phase | Deliverable | Gate |
| --- | --- | --- |
| VP1 Foundations | Viewport split into the section 5 units with no visible change; MSAA; `Theme` with icon loader; Qt6::Svg in CMake and the documented kit; Lucide vendored with licence; Legacy pinning in the pixel routes. | `presentation` + batch |
| VP2 Navigation and orientation | Camera extensions, `NavigationController`, view cube, triad, standard views, Home, saved views, animation, pivot orbit, zoom to cursor and selection, presets, perspective, View menu entries. | `navigation` + batch |
| VP3 Visual styles and mesh display | Studio lighting, gradient, styles, edge classes and legend, vertex markers, shrink, orientation tint, X-ray, grid, Display panel notices. | `visual-styles` + batch |
| VP4 Section plane | `SectionTool`, gizmo, preview, commit, HUD popup. | `section` + batch |
| VP5 Toolbars, HUD and theme | `ActionSpec::icon`, toolbars, HUD bar, dark and light themes, dock title bars, tabs, status bar. | `chrome` + batch |
| VP6 Model tree, context menus, hover | Live tree, the three context menus, hover highlight and tooltip, bucket cache if measured necessary. | `model-tree` + batch |
| VP7 Release refresh | Documentation, package, licence notices, full matrix. | VP7 row in section 12 |

VP2 to VP4 depend on VP1. VP5 can run in parallel with VP3 and VP4. VP6
needs VP5's theme tokens.

## 14. Risks

- **Pixel evidence.** MSAA blends edge pixels. Probes in the pinned routes
  must sit inside fills, and VP1 reviews each probe.
- **Driver variance.** Line widths above 1 and point sizes vary by driver. Only
  NVIDIA is in the tested matrix. Widths are clamped to the reported range.
- **Hover cost** on 98304 facets; mitigated by the measured bucket cache.
- **Keyboard rule.** The phase-22 gate requires a key or menu path for every
  toolbar operation; the HUD controls must meet it.
- **Packaging.** Qt6::Svg adds a DLL and two plugins, which changes the
  manifest count and the installer hash.
- **Perspective misunderstanding.** The badge and the exports' orthographic
  rule are stated in the HUD tooltip and the user guide.

## 15. Deferred

- Mesh quality analytics and result contour plots. When taken up, values come
  from new optional, additive, read-only engine fields (the user's stated
  preference), not from display floats.
- Multi-selection and box selection, which need a set-selection model and
  rules for commands on sets.
- GPU ID-buffer picking, shadows and ambient occlusion, crease-angle feature
  edges, and per-body colours (no body ID on display primitives).
