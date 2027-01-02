# Native desktop console and fixture workspace

## Offline manual library

Help > Manual library opens the [field guide](../doc/portfolio.htm) in a Qt
Widgets reader. The page outline uses rendered heading anchors and search
previews use the selected index entry. [Construction lessons](../doc/construction.htm)
and [worked examples](../doc/labs.htm) share the HTML index with
the editor and Learn. Use `ManualBrowser::open` for a local manual URL and
`ManualBrowser::bind` for a manual link on a QLabel. Use the existing
`Actions::manualUrl` resolver for the installed desktop guide. The
`--verify-manual-browser DIR` route checks navigation, a modal form, local
illustrations and selection of examples. Under **Evolve & inspect**, compare
[opposite perturbations](../doc/modes.htm#two-pushes) from the eigenmodes
lesson or [bending methods](../doc/bending.htm#sphere-test) on a sphere.
The reader only displays examples. Interactive Hessian menu replies belong
in the CLI. Use Learn's Perturb tab for the desktop experiment.

## GitHub releases and reports

The desktop checks for updates at every startup and daily while open.
The Help menu offers a manual check, the previous version and a
bug report form. See the [user guide](user-guide.html#github). The
`--verify-github` route uses fixture data and stops before opening a browser.

The updater is in `update/` (D-314). `Updates` finds, downloads and unpacks a
version while the program runs. `runUpdater` is the same executable started
from the unpacked version, and it exchanges the files while the program is
closed. Its options are `--apply-update DIR --from VERSION`,
`--restore-previous DIR`, `--recover-update DIR` and `--pack-update STAGE FILE
[--cad STAGE]`, with `--wait PID` and `--relaunch`. For tests, `--report FILE`
answers without a person, `--window-at X,Y` places the window and `--pictures
DIR` saves its picture. The unit suites `updatepackage` and `updateapply` cut
the exchange before every step. The `updates` route downloads from a local
server.
Verification and unattended test sessions skip scheduled network access.

**Pick from window** uses the tutorial picker with the control help catalog.
Workspace buttons, tabs and scrolling stay available. Picking adds each control
once by workspace, title and ID. **Done** or Esc restores the draft. Manual
feature search and input names remain available.
The diagnostics tab starts empty. The in-memory session log stores the last
30 events. In the application-local data directory, `diagnostics/engine.log`
holds the last unexpected engine exit and `diagnostics/desktop.log` holds
the last unhandled Windows exception when available. The Windows exception
filter writes a bounded snapshot without calling Qt on the failing thread.
Test profiles keep their own crash capture and never install this filter.
Reports use editable text only. Long drafts copy the issue body to the
clipboard when the user selects **Copy and open GitHub**.

For each Windows release, set `EVOLVER_DESKTOP_SUFFIX` in `gui/CMakeLists.txt`
to `-beta.N` or the empty string for stable. About should show the release
tag without its leading `v`. `VERSION` is the desktop's own number, not the engine's
(D-317): Beta 2.0 is `v2.0-beta.1`. Publish
`SurfaceEvolver-<VERSION>-win64-setup.exe` and
`SurfaceEvolver-<VERSION>-win64-update.evup` to the matching GitHub release
in HenryEwald/evolver. Both come from one `stage.ps1` run. Without the `.evup`
file, installed copies can only point to the release page. Mark betas as
prereleases. The updater requires the
GitHub asset's SHA-256 digest and exact download URL. The digest checks
integrity against GitHub metadata and relies on the repository's security.

In programs, write variable members with `pdelta` and `pscale`. The Editor
reports 3384 for invalid members such as scale. Use set and unset for
axial_point, tetra_point and triple_point.

The Editor retains undeclared facet `tag` text and reports warning 2115 as
a validation error. Declare a facet attribute to store a tag. Edge and facet
colors and facet opacity accept constant expressions. Unsupported vertex
flags and density cause datafile error 2105 followed by 1325.

The Editor checks numeric `eprint` operands, format argument counts, array
print slices, string element assignments and direct array products against
2.70a. Text formats accept nested `sprintf`, `warning_messages`,
`transform_expr` and `evolver_version` for `%s`. The engine returns empty
text before the first warning. Assigning text to a numeric variable gives
error 6003 and preserves the number. Extra attribute dimensions accept
constant arithmetic and earlier numeric parameters. See the [program examples](user-guide.html#program).

The engine keeps recent diagnostic events up to 10,000 entries or 4 MiB of
serialized UTF-8. Older entries expire without interrupting a solve. Each
raw pipe prefix remains capped at 2 MiB. Attached and headless commands
collect separate decoded tails even after those prefixes fill. MCP catalog
1.52 adds capture metadata to `engine_command` and `action_run`.
After the initial 100 ms allowance, queued pipe reads can continue for up
to two seconds total. Streams still pending at the deadline are marked
truncated. Pipe attribution remains best effort (D-153, D-267).
See [command output](../doc/agent/research.md#command-output).

Restarting the engine ends attached MCP sessions. The relay reports the
disconnect on stderr and exits with code 2. Attach again after restart.
Even a client with the same name must obtain fresh session consent.

The Workflow and Workspace toolbars share one row in D-253 button roles
(D-254, D-310): Open, Save and Undo, then Iterations, Run (the filled action),
Step, Refine and the live model's name on the left; Focus console,
Reset layout, Refresh state, Startup options and Restart engine right-aligned.
Without a model the run group and the energy and count readouts are hidden. Stop
joins the group during a run, and Force terminate while a Stop is pending.
Search actions (Ctrl+Shift+A) sits at the right end of the menu header (D-262).
All commands keep their shortcuts and menu paths. The bottom viewport HUD shares
View-menu actions for Home, Fit, selection framing, standard views, perspective,
style, lighting, section and display options. Its chevron collapses it; the
preference is saved locally. Design uses its local camera.
Edit > Preferences > Theme selects System, Dark or Light. Dock captions have Float and
Close buttons; tabs use short labels with full-title tooltips. Status chips show
engine state (Engine ready or busy), the open lesson, published energy, volume
residual and counts; an indeterminate indicator appears
during an engine execution. On Windows the interface font is Segoe UI with
tabular digits. Numeric values in the Inspector, Evolve and Design forms and
tables are right-aligned; fields that also accept an expression align right
only while they hold a literal number.

A plain launch (no `--model`, no `--verify-*` route) opens **Evolve** while the
engine waits at its start-up prompt with no model; Edit > Preferences > Start in
switches between Explore / Evolve (default) and Design. `--model` and every
route keep the Explore start (RD-17, D-174, D-309).

An interactive launch first shows the loading screen (`gui/boot/`, D-309). It
has its own window, thread and OpenGL context, so it moves evenly while the GUI
thread builds the window and the Design and Editor workspaces behind it. It
takes about 6.5 seconds on a fast start and waits for the engine on a slow one;
a click, Escape, Space or Enter skips it. Reduced motion shows a still picture
that fades, and motion Off shows none. Verification routes, unattended tests and
`--dump-help-seed` never open it, except `--verify-boot-screen`; with
`--test-mode DIR`, `--boot-screen` rehearses it in a private profile. If OpenGL
is not available, the window simply opens without it.

When Evolve reaches the file-name prompt with no model, **Start evolving**
offers **Try the cube**, **Open a model**, **Start the tutorial** and **Browse tutorials**. The
cube opens the bundled `cube.fe` through the usual model-opening path. The
tutorial opens the **First run in Evolve** lesson introduction. The panel
gives way to the viewport as soon as the engine accepts the load.

Drop one local `.fe` datafile or `.dmp` snapshot onto the Evolve viewport or
its **Start evolving** panel to open it through the same workflow as File >
Open model. If the engine is busy, wait for it to finish and drop the file
again. `--verify-evolve-drop DIR` drives Qt drag and drop events through a
real desktop window connected to the engine.

After installation, double-click an Evolver `.fe` datafile or `.dmp` snapshot
in Explorer to open it in a new Evolve window. If Windows already uses another
app for that extension, choose Surface Evolver from **Open with** and select
**Always** to change the default. An unpackaged build takes a filename as its
last argument, for example `evolver-gui.exe "C:\Models\My tank.fe"`.

An empty Design shows a centred **Start a design** card. Sketch on a plane
opens the plane chooser; Create a solid opens the domed-tank command; Start
from a template opens the library. The card disappears when the design has
content. Dismiss hides it for the current application session. In a short
viewport the card drops its one-line descriptions, and hides when even that
does not fit. The empty History strip explains where new features will appear.

The window header is one row (D-262): the application icon and the workspace
buttons Evolve, Editor and Design (`gui/workspacebar.*`,
`Shell::selectWorkspace`, D-244) in the menu bar's left corner, the existing
menus in their original order, then Agent and Search actions in the right
corner. When the row is too narrow, Search shrinks to its icon and QMenuBar
moves trailing menus into its native overflow button (accessible name "More
application menus"); mnemonics and shortcuts still work. The live model's file
name sits in Evolve's action row, elided in the middle with the full path in
its tooltip and accessible description. A switch sends no model command. Opening a `.fe` from any workspace loads one engine model and
selects its source in Editor and Design. Existing Editor buffers keep their
edits. Unsaved Design work stays open until saved or explicitly discarded.

Closing an edited tab, replacing a Design or closing a changed Evolve model
offers Save, Discard and Cancel. Exit checks each document, including tutorial
drafts. Save writes the corresponding document or asks for a surface snapshot
and waits for the engine to finish writing it. History snapshots and automatic
checkpoints do not dismiss the Evolve prompt. Cancelling a save or a failed
write keeps the work open.

While no model is loaded, Evolve folds its Model, side and Console panels to
slim edge tabs (`WorkspaceChrome::updateStart`, D-310) around the start panel
(`gui/startpanel.cpp`). The first model opens the panels that were open.
The Inspector's energy plot (`gui/energytrace.*`) reads iteration and energy
from the engine's printed steps; round axis values come from `gui/plotaxis.h`.

In Evolve the right-hand docks are chosen from a labelled panel
rail (`gui/workspacechrome.*`): Inspector, Evolution, Mesh and Selection,
then Model, Display, Advanced Analysis, Files and Checkpoints in their own
scrolling list; one docked panel is open at a time and the rest are parked,
so no dock tab bar appears. The Console and History selectors sit in the
title of whichever of the two docks is open, together with the drawer
collapse control; a switch keeps the same widgets, so drafts, transcript,
scroll and selection survive. The open panel's title has its own collapse
control and the rail reopens it. The Model tree has a local collapse control
in its title and a reopen control while collapsed (also Window > Collapse
model tree). The drawer and panel controls are also under Window > Drawer. The Inspector groups its rows under Body, Model and
topology, Parameters and Engine details, and shows an **Energy trace**:
energies from published boundary states only (initial state, each completed,
stopped or failed command), plotted per sample with the exact baseline and
latest strings. Duplicate or older revisions are ignored, a new model
generation starts a new trace, and a topology change starts a new segment.
The trace keeps 128 samples (the baseline and the newest). Old layouts restore their current tab as the
open panel; Reset layout opens Inspector and Console. General forms stack
labels under 360 px. Compact numeric forms keep labels and values on the same
row while they fit and wrap long rows. Tables can scroll within their own
frames. Compact paths
and expressions retain their full tooltip and exact Copy text.

The Console draws each command, from its `> ` line to its
`[execution N completed` line, as a card that folds its output under the
header (`console/transcriptview.cpp`). Folding hides blocks only; the
transcript's plain text is unchanged. After a successful toolbar Run, the
run's card shows the iterations and published area, energy and scale on its
header and folds; the tooltip keeps the exact values.

In Design, the footer's **Applied:** label identifies the engine's model,
which can differ from the open document. The stage chip shows Empty, Not
saved, Not applied, Changed since Apply, Applied, Running or Reported.
Energy tooltips keep the exact published value and identify a foreign model.

In Design a ribbon replaces the engine toolbars (D-174, RD-1, D-244). Row 1
is the document strip (`designDocumentStrip`): the file name, Saved or
Unsaved, Save/Undo/Redo, the source binding (Not applied, Applied, Changed
since apply), the live model's relation and **Apply and open Evolve**
(`Shell::applyAndOpenEvolve`, tracked by `gui/handoff.*`). Row 2 is the task
row (`TaskTabBar`, `designRibbonTabs`): DESIGN, FLUID, MESH, STUDY, RESULTS
and RESEARCH, with SKETCH only while a sketch is being edited and Finish
sketch at the row's right. The task row wraps at measured tab widths and the
strip moves its buttons to a second line before Apply would clip; both grow
the ribbon. Row 3 holds the current tab's groups: DESIGN has
CREATE, MODIFY, ASSIGN, CONSTRUCT, INSPECT and STUDY; STUDY > RUN has Apply,
Solve, the iteration count, Run and Stop. Every button is an `ActionSpec` in
`actions.cpp` (fields `ribbonTab`, `ribbonGroup`, `ribbonOrder`,
`ribbonLarge`), so the ribbon, menus and action search share one description.
Groups that do not fit collapse to a dropdown from the right. Offset plane,
Axis and Measure open command dialogs (R5); ASSIGN also holds the Film, Boundary
curve and Constraint surface roles (R6).
Icons are the `resources/icons/evolver/ev-*.svg` set (RD-19). Choose their fixed
colours for a dark panel: `Theme::icon` darkens them, with the same hue, when it
draws in a dark ink. Give each new tool bar `Theme::setOverflow`. Explore/Evolve
keeps its toolbars.

Design Apply accepts the engine's startup file-name prompt and its idle
command prompt (D-256). Apply checks availability before validating and
again before saving and sending the load. Study displays generation issues
with repair hints and validation diagnostics with datafile line numbers.
Save errors identify the destination and the failing file operation.
The application icon, a catenoid drawn half as a coarse mesh and half as the
smooth surface it evolves to, is `resources/app/evolver.svg`; `make-icon.py`
there regenerates it and `evolver.ico`, which `evolver.rc` compiles into
`evolver-gui.exe` and the installer uses as its setup icon. The window and
taskbar take the `resources/app/png/` sizes through `QApplication::setWindowIcon`.
The catenoid fills most of the badge so the mesh and smooth halves are easier
to see at taskbar sizes.

The centre holds only the viewport. The Browser overlays its left edge
(`fluid/browseroverlay.cpp`) with one rectangular translucent backing around
its header, local-camera chip and visible tree (D-176). The whole panel takes
Browser input; clicks outside it reach the viewport. Expanding, collapsing,
resizing and scrolling update its bounds. Its header button folds it down to
the header. A viewport too short for the header and one row folds the Browser
(and shows the compact view controls if the full bar would cover it); it
unfolds when room returns, unless you used the header button. The mode chip also shows the current display-triangle count.
World-origin axes have arrowheads and +X/+Y/+Z labels at their positive ends.
Create Sketch displays distinct translucent XY (blue), XZ (green) and YZ
(orange) planes with readable labels; hover brightens the plane and its border,
and clicking it starts that plane's sketch. Esc cancels the picker from any
focused control. These guides are display-only and follow orbit and zoom.
You can also click a planar face of a solid while Create Sketch is waiting,
for example the top or side of a box. The face takes priority over origin
guides. Datafile overlays leave origin guides selectable.
Pick a planar face enters face-only picking when no face is selected.
Finish Sketch keeps its flat curves visible in the 3D view; select them there
or in the Browser to use the sketch in a feature. Browser visibility hides
the sketch display as well.
Properties is a right dock that collapses to a 24 px rail; Fluid setup, Mesh,
Study, Results and Sketch tools are docks tabbed with it, opened from the
ribbon. Selecting DESIGN, FLUID, MESH, STUDY or RESULTS raises its matching
dock; raising one of those docks selects its ribbon tab. SKETCH stays current
while a sketch is being edited. The Design dock layout is saved separately
from the other workspaces; Window > Reset layout restores the Design default.
`--verify-design-layout
DIR` checks the ribbon, Browser mask and viewport share (at least 75 percent
of the height and 60 percent of the area at 1600x960) with full-window
captures at scales 1, 1.5 and 2; `--verify-design-start DIR` checks the plain
launch.

Sketching works on real mouse and key input: tools (L, R, C, A, D, Select), snaps
within 10 px, horizontal/vertical inference within 3 degrees, on-canvas dimension
boxes, constraints chosen from the selection, the Sketch Palette and a context menu.
A selected sketch tool is highlighted in its ribbon button and menu. For
Perpendicular, choose Perpendicular constraint in CONSTRAINTS, then click each
line's middle. Picks accumulate without Shift and apply when the references
are complete. Constraints stay clickable and explain the required geometry
in their tooltips. Selecting geometry first and then choosing a constraint also
works. Escape cancels pending picks. One Design Undo restores the complete edit.
For a diameter, choose Dimension in the visible DIMENSION menu (or D), click
the circle's circumference, click the label position, type an expression and
press Enter. Placement focuses the canvas value box automatically. Click an
existing driving value with Dimension active to edit it; invalid expressions
retain focus, and Escape cancels without editing. A line dimension uses the
same pick/place/type sequence; two-point dimensions need both points first.
Picked points show square markers and picked curves stay highlighted. A live
dimension with extension lines and arrows follows the pointer; move above or
beside two points to preview horizontal or vertical distance. Click to place,
or drag from the line or second point and release to place, then type the value.
Preview and Escape create no document edit.
Make driven validates the current value, including text not yet submitted
with Enter, and creates a reference dimension with one Design Undo.
A drag re-solves live within an 8 ms budget (up to 300 unknowns) and defers to
release beyond it. On release, the solver holds the dragged point at the cursor
where its constraints allow it. `--verify-sketch DIR` drives it with real input and counts every
click, move and key against a budget (461 checks).

The create and edit sketch tools are one ribbon `ActionSpec` each (row
`design.sketch`): centre rectangle, circle by 2 or 3 points, 3-point and tangent
arcs, point, polygon, slot, spline; trim, extend, break, offset, fillet, mirror,
rectangular and circular pattern, project. After every edit tool
`danglingReferences(sketch)` is empty.

Command dialogs (`fluid/commanddialog.cpp`, pure model in `designcommandmodel.cpp`
and `commandsession.cpp`) cover the create, modify, Fill tank, Offset plane, Axis
and Measure commands: the dialog takes the keyboard focus (its first field) when it
opens, so Esc cancels and Enter accepts (QA-020); every field change previews through `Shell::previewDesign`
without touching `Shell::design`, and OK commits exactly one
`applyDesignEdit`. The History bar (`fluid/historybar.cpp`) is 40 px high,
or 36 px when empty, at the bottom of `viewportCentre`. It lists sketches and
features in order; click edits,
the menu offers Edit/Suppress/Delete and a drag reorders. INSPECT > Section
(`sectionpanel.cpp`, rules in `designsection.cpp`) is a view-only local section
plane of the Design scene: no engine command, no document change, no Undo.
Wall representations (Auto, Exact, Boundary, Level-set) are a per-feature
`wallSurface` for Wall and Constraint features. The Boundary form failed its
physics gates (planning/fluid/validation/R6.txt), so Level-set remains the Auto
choice for spline walls. Coverage rows: `design.workspace`, `design.sketch`,
`design.roles`.

Extrude and Revolve command previews show draggable arrows for distance and
sweep angle. Primitive previews show their dimension arrows (width, depth,
height, radius, thickness and tank wall thickness); the same arrows appear
when editing a feature from History. Drag an arrowhead to update its field
and preview, then OK to commit once or Cancel to discard it. Symmetric
extrusion handles follow the end cap and edit the total distance. An extrusion
viewed along its axis keeps a screen arrow with the local camera's length
scale. `--verify-design-interaction DIR` checks these gestures, face support,
retained sketch curves, Undo/Redo and authoring isolation with real input.

Select **Design** in the workspace bar to build a fluid design. Browser
visibility is display-only; Suppress and feature order are document edits.
Properties accepts dimension and placement expressions and shows evaluation
errors. Create inserts primitives; Modify offers move/rotate gizmos, Place on
face (pick the selected planar face, then the target), Duplicate and Delete.
Fluid edits materials, contact angles and gravity, with cited reference values,
solver scales and a geometry-scale Bond check for unit mistakes. Mesh previews
generated edges and highlights contact edges. These tools and the Design camera
send no engine commands. Design Undo/Redo is separate from the Editor and simulation.
File > New/Open/Save design uses ordinary `.fe` datafiles with embedded design
metadata and prompts before unsaved changes are discarded. Open design shows
existing geometry and source in the Datafile dock; saving without edits preserves
bytes. New Untitled Save As can write a zero-byte file. Source typing groups into
one Design Undo entry after 600 ms; invalid source shows diagnostics and retains
the last valid geometry. Viewport picks and the editor caret synchronize element
selection. Generated section blocks and design metadata are locked; edit features
through Browser and Properties. Unlink in the Datafile dock asks for confirmation,
removes metadata and block delimiters, keeps generated geometry as editable source,
and clears the design; it refuses generation problems. Study offers Generate,
disposable Preview, Apply of the saved `.fe` document after disposable validation,
Solve through `Ide::ProgramRunner`, Stop, and Detach to the Editor. Edits and
Save do not reload the simulation. `--verify-design-datafile DIR` checks open,
edit, locks, composed Apply, independent engine counts, fresh CLI energy agreement
and independently checked Unlink preservation (66 checks). The generator and the
drawing of the datafile run in the background (`fluid/latestjob.h`,
`fluid/designpreparation.cpp`, FIX-508): the newest design wins, and the status
line says when a design is prepared. `--verify-design-preparation DIR` opens,
changes, generates and saves a design of 7374 facets, logs the longest block of
the event loop per step and compares the results with the work done at once.
Matching design
provenance enables translucent, unpickable wall ghosts in the simulation;
a reload or a design edit clears a mismatching overlay. Results, Sketch and
the template library are described in their sections below.

Study starts with a status card and one next action: Save, Apply, Solve,
Stop or Update report, depending on the design stage. The action is hidden
for an empty design. **1 Prepare** groups Generate and Preview; **2 Run**
groups Apply, Solve and Stop. **Advanced** holds sweep controls and Detach,
followed by Solver settings for refinements, iterations and tolerance.
Stop is enabled while an engine command is running. Changing the displayed
stage does not run a command or add a Design Undo entry.

Cylinders and spheres may be wettable walls. CONVEX copies the engine's gap
energy flag to the contact constraint. A spherical cap's optional support_radius
forms its inward spherical base; place the supporting sphere at
`-sqrt(support_radius^2-base_radius^2)` along local Z. Cylinder inner_radius
forms an annular primitive; top_shift_x/y define the initial skewed column.
Liquid target_volume overrides the initial geometric volume, in cubed design
length units. Pinned rings use parametric boundaries with fixed vertices
and edges, also those that refinement adds. The missing disks' volume and
gravity constants are retained separately.
Pinned line loops can use a PinnedEdge feature's sketch: XY/XZ/YZ plane,
offset, points with id/x/y, and ordered line entities with a/b point IDs.
Coordinates are design expressions; the loop must be convex and closed.
Their vertices and edges are fixed on straight boundaries.
Sketch constraints and the interactive sketch editor arrive in FM5.
The format-1 Design model also accepts `film` and `boundary_curve` roles
(RD-13). A film meshes an open Extrude/Revolve profile or a primitive's face
set, with `dims.tension` defaulting to 1 and no volume body. Film-only studies
use `filmgen.cpp` and emit `fluid_solve`. A Boundary-curve uses a Ring or a
sketch's circles/line chains and emits one-parameter boundaries; coincident
film rim vertices store angles or chord parameters, without constraints.
Optional `fixed: true` fixes its contact vertices and edges. Line-chain joints
and endpoints always stay fixed so a parameter tuple cannot leave its finite
chord. Film/volume mixtures and unsupported curve types are refused.
Chord joints are included in the rim mesh even when they fall between its
initial samples. Ghost construction faces remain available to Film sketches
without being meshed. Study tolerance expressions resolve static design
parameters and declare any runtime parameters used by the solve program.
The ASSIGN buttons choose these roles for the selected feature (one Design Undo).
The `constraint` role (RD-13) turns a surface feature (a Plate, tank, sphere,
or an open Extrude/Revolve profile) into a plain level-set `CONSTRAINT`, or a
parametric `BOUNDARY` when its wall representation is Boundary, with optional
user energy (`dims.e1..e3`) and content (`dims.c1..c3`) integrands in
Evolver text over the model coordinates. A missing component is `0`. Under
`dims.applies_to` (feature ids, comma-separated; empty means every liquid and
film) a liquid's face on the surface becomes the contact, and mesh vertices of a
film that lie on the surface get the constraint, as do edges with both ends on
it. There is no half-space guard, wetting energy, contact angle or report wall.
Two contact faces that share an edge are refused, and a film refuses the
Boundary representation.
Contact lines at wall
corners and hemisphere-wide wetted sphere caps are refused. `--verify-design-workspace DIR` exercises this workspace with
the real desktop OpenGL renderer.

Revolve's Wall representation choice offers Auto, Exact, Boundary and Level-set.
Auto keeps analytic walls exact and uses Level-set for spline walls. Level-set
requires a radius that is single-valued along the axis; Boundary emits the exact
profile and angle as two parameters and splits angular chart membership for
safe refinement across the seam. Wetting, volume and gravity belong to the
contact line; wall faces remain unmeshed. Spline fields that do not meet the
checked fit tolerance are refused. Variable wall offsets currently require an
analytic constraint wall and are refused for spline and Boundary walls.
Boundary walls with contact vertices shared by multiple bodies are refused;
use Exact or Level-set for these shared contact lines.

The modeling viewport has a view cube, axis triad and View > Standard views.
With viewport focus, use 1/3/7 for Front/Right/Top, Ctrl with those keys for
the opposite views, 0 for isometric, H for Home, Z to frame the confirmed
selection and P for Perspective (display only). Perspective changes the
picture and picking, while exports and saved cameras use the engine view.
View also offers Home, Set current as Home, Save view, named Views, animation
and Evolver/Fusion 360/ANSYS mouse presets. Orbit pivots at the picked point;
the wheel zooms toward the cursor. ANSYS right drag frames a rectangle.
Preferences persist locally; workspaces include presentation and named views.
Standard views require 3D. A 2D model has a planar triad; the cube is disabled
above 3D because the engine owns that projection.
Navigation never sends a command or changes engine state (D-276). The engine
receives the drawn camera only, unechoed, in front of a command that reads
its view: show_trans, postscript, ooglfile, binary_off_file, view_matrix,
dump or P.

The offline [desktop user guide](user-guide.html) covers common tasks,
visual authoring, recovery and the terminal-to-GUI reference. Release
validation and limits are recorded in
[the release checklist](../planning/gui/release-checklist.md).

The Qt shell now launches the real isolated C engine and sends console input
through frozen protocol v1. Completion comes from the outer interpreter boundary,
with structured request/execution IDs; stdout and stderr remain transcripts.
The application now includes real model rendering and a dockable Author workspace.
Author mode starts empty linear string or soap-film documents, places/snaps
vertices on an X/Y workplane, edits exact coordinates in any dimension, connects
edges, constructs and reverses oriented facet loops, assembles consistently
oriented bodies, assigns target volume, and provides explicitly separate Author
Undo/Redo. Facet normals and invalid incidence are overlaid before simulation;
Preview uses a disposable engine and Apply is an explicit validated reload.
An Expression builder dock (V06) builds typed expression trees from a
symbol/function picker, exact literals, operators, conditionals and aggregates,
shows them as a formula and as Evolver source, imports expression text, and
commits a result to a parameter value, a body target volume or the console input.
It checks arity and types but never evaluates: `--verify-expressions DIR` compares
its generated source with handwritten text in a real engine. A Constraints and
boundaries dock (V07) declares parameters, level-set constraints and parametric
boundaries with exact formulas from the builder or checked text, states each
one's dimension and domain, assigns the Author selection to them (boundary
vertices by their parameter values), and lists each declaration's generated
source span; `--verify-constraints DIR` builds a constrained model and compares
its engine residuals with a handwritten datafile. A Quantities and methods dock
(V08-01) browses every compiled `basic_gen_methods[]` method, declares named
method instances and quantities with integrand fields that follow the chosen
method and dimension, and names them on the Author selection;
`--verify-quantities DIR` reconciles the browser with `src/quantity.c` and
compares a quantity model's published quantities and energies with a
handwritten datafile. A Model settings dock (V08-02) sets the representation,
element order and integration orders, lists each quadratic edge midpoint as an
author vertex or a generated chord midpoint, and the Author tools reverse an
edge; `--verify-models DIR` authors a quadratic cube and a string with a fixed
area quantity and compares both with handwritten datafiles. The same dock's
periodic and symmetry section (V08-03) sets `torus`/`torus_filled`, the period
and display-period matrices, a registered symmetry group with its parameters
and each edge's wrap; the edge table and viewport show the crossing each wrap
encodes; `--verify-periodic DIR` authors a periodic tube, re-emits
`fe/twointor.fe` and compares both in separate real engines. Its
higher-dimensional and simplex section (V08-04) sets `surface_dimension`, the
author viewport's projection of R^N onto three chosen axes and a simplex
incidence table whose facets are ordered vertex lists with their permutation
sign and oriented content; `--verify-simplex DIR` authors a bipyramid in R^4,
re-emits `fe/simplex3.fe` and compares both in separate real engines. The
Program dock (V09) holds an ordered list of operation, assignment, print and
printf blocks over named variables. It emits a deterministic `.cmd` or
datafile read section with a block source map, checks the whole program in a
disposable engine and runs it in the simulation with `read`;
`--verify-programs DIR` builds an evolve/refine/report program and compares it
with a handwritten command file. The same dock (V10) nests blocks:
- compound and repeated blocks, if/else, while, do-while, for, foreach,
  break and continue;
- set/unset, element attribute assignment and element operations over
  element generators (all elements of a type, `type[index]`, or `name.type`
  of an enclosing foreach).

Invalid nesting and element-name scope are explained with the engine's error
numbers. `--verify-control DIR` builds a nested program and compares it with
a handwritten script. V11 adds procedure and function definition blocks
with typed parameters, local variable, array definition, return and call
blocks, array-element assignment, user function calls and array elements as
expression nodes, and a callable browser (the program's callables and arrays,
the engine's published symbols and the math functions). Every name is bound
by AuthorId and checked against the engine's measured scope rules.
`--verify-procedures DIR` builds a parameterized procedure and function
visually and compares the run with a handwritten script. V12 makes the
program text editable beside the blocks: Open .cmd text, Import read section
and Apply read text into blocks with the exact bytes kept, a block edit
rewrites only that block's bytes, invalid text stays as typed while the
blocks show the last valid program, command definitions and redefinitions
are blocks, and unmodelled built-in syntax is kept as labelled text.
`--verify-roundtrip DIR` round-trips the V09-V12 handwritten scripts through
blocks and compares them in real engines. V13 joins the documents to the
simulation with explicit transitions: the Author dock saves its model as a
`.fe` and Apply loads that file; the Program dock's session box shows which
model the simulation holds, runs the whole program only on the model it was
checked against, stops it (the engine ends the rest of the program), can
checkpoint before a Run and restore it, imports History into blocks, maps
errors (also from typed commands that call program code) to a block and its
text line, never replaces unsaved documents silently, and saves the model,
the program and a session script that the plain CLI replays.
`--verify-integration DIR` builds a model and a program visually, runs them
with typed commands mixed in and reproduces the session in the CLI.
`--verify-acceptance DIR` (V14) runs the blank-document construction and
programming journeys, the import/edit/reload cases, imports the whole sample
corpus and the lexer catalogs to tally source-only text by coverage row, and
measures authoring performance. `planning/gui/validation/V14-coverage.py`
publishes visual-authoring and operational coverage as two separate reports.
The isolated engine remains the numerical authority and is never linked into the Qt process.

Build the native C engine separately with the selected TDM-GCC 10.3 kit:

```powershell
cmake -S . -B build-native-270 -G 'MinGW Makefiles' `
  '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' `
  "-DEVOLVER_OUTPUT_DIRECTORY=$PWD/build-native-270/bin" `
  '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native-270 --parallel 2
```

GCC Release builds use link-time optimization, which makes the engine about 10%
faster with the same results. Add `-DEVOLVER_LTO=OFF` to turn it off, for example
for quicker rebuilds. The link prints some `ltrans.o] Error 1 (ignored)` lines on
Windows; they are harmless. Debug builds never use it.

After building/deploying the Qt kit below, launch from the repository root:

```powershell
& build-gui/gui/bin/evolver-gui.exe `
  --engine build-native-270/bin/evolver-engine.exe --model fe/cube.fe
```

Omit `--model` to answer the legacy startup filename prompt in the console.
An empty answer continues to main input; `q` leaves a surface, then a second `q`
at the filename prompt exits. File > Open sends an ordinary `load "path"` at
READY_MAIN. Commands during execution are rejected visibly instead of queued.
Use `--directory <path>` for an explicit working directory and search roots.
To try the hand-written tank reference, use File > Open model on
`fe/vanetank.fe`, then enter `gomesh`, `vanecheck()` and `report()` in the
console. Its initial cube is the gas bubble; the solid tank and vanes are
constraints rather than meshed display objects. `gomesh` refines and relaxes
that bubble. These commands demonstrate evolution; they do not establish
the pending PT2 loaded-tank physics acceptance. D-196 fixes crowded state
snapshots so automatic element inspection after loading this file keeps the
engine session alive. `--verify-tank-reference DIR` checks loading, inspection,
Run/Refine, console preparation and matching plain CLI energies in a real window.
Default engine location is `evolver-engine.exe` beside the GUI. Qt and the C
engine have different kits; use deployed GUI DLLs and a clean Windows PATH at
runtime to avoid mixing toolchain runtime DLLs.

The launcher uses an absolute program, explicit arguments/environment, stdin EOF,
a fresh random session token, a loopback listener and a Windows kill-on-close job.
Receiver/writer threads never call the interpreter. Engine file opens/wildcard
search and argv use UTF-8 through Windows wide APIs; legacy CLI codepage behavior
is unchanged. Shell commands and other legacy OS APIs are not a general Unicode
port. Disconnect abandons the session, never replays input, and releases the owner.
The GUI retains 2 MiB raw bytes per stream, bounds visible console text and reports
truncation; event audit retention is capped at 10,000 records / 4 MiB, failing the
session visibly if exhausted. There is no silent completed-event drop.

Stop requests a cooperative check in the C owner, with separate observation and
completion events. It works between iterations and while waiting for input.
Force terminate is available after a pending Stop has not completed for 10
seconds; it ends the worker and marks the session failed. Restart engine creates
a fresh session without replaying an interrupted command. If the engine file is
missing, Restart engine prompts for a valid executable. The transcript remains
visible across restart.

`--verify-bridge <directory>` runs the real native GUI acceptance demonstration
with Qt keyboard Enter events, startup/load, `g 10`, `r`, `g 10`, printed numerical
reports, hardware OpenGL fixture drawing, focus preservation and acknowledged
shutdown, syntax recovery, graphics/subshell prompts and safe Stop. It records
stdout/stderr, structured events, checks and a native capture. Separate
`--verify-worker-crash` and `--verify-startup-failure` modes exercise native
worker failure and visible GUI recovery. This does not claim real model rendering
(phase 08).
[Bridge coverage](bridge-coverage.csv) distinguishes these from mock transport tests.

## Workflow controls (phase 10)

The File menu and the Workflow toolbar carry Open, Open recent, Save snapshot,
Step, a run count, Run, Stop, Force terminate and Refine. Each one submits an
ordinary Evolver command through the same dispatcher and the same
`Engine::submit` the console uses, so a button press and a typed line are
indistinguishable to the engine:

| Control | Command sent |
| --- | --- |
| Open, Open recent | the bare path at the startup file-name prompt, `load "..."` at READY_MAIN |
| Save snapshot | `dump "..."` - the live surface as a datafile, not a screenshot |
| Step | `go 1` |
| Run | `go <run count>` |
| Refine | `'r'` (whole model) |
| Stop | the protocol cancel request, not a command |

The Evolve History drawer shows up to 2,000 recent rows. Workspace saves
retain the full window history, including private seed runs and the system
display request. The transcript echoes the display request, which has no drawer row. Attached
History omits private, hidden and unfinished rows.

**Export history as a script** writes completed input groups for the current
engine. Start the CLI with the model named in the header. A startup path
selects that model. Later explicit load commands run in order.
Generated programs are saved as unique companion files beside the script.
Keep them at their recorded paths and check the SHA256 values before replay.
Use the working directory and search path in the header. A private History
restore, redirected Results output or a program with a possible nested read
ends executable replay. The remaining input stays in the commented audit.
Run again checks generated input against the captured bytes. A workspace
retains those bytes as `program_base64` with `sha256` in its History audit.
Reopening the workspace does not execute them (D-277).
Private runs, system display setup, temporary state saves, earlier sessions
and unfinished or unsuccessful groups appear as comments. Check external
files and output paths before running a script. A failed or stopped command
can leave partial changes, so replay can produce a different result.
While the engine is logging commands, Model History defers temporary
state dumps until logging stops. Steps that need a dump can share that
saved state.

In Evolve, **Undo** (`Ctrl+Alt+Z`) moves back one model step. Open its arrow or **History**
for **Redo**, **Undo all** and the states of the current model. Right-click
a supported command in the History drawer for **Restore this state**.
These actions keep the current camera. The window holds the previous frame
while the engine reconstructs the target, then shows the restored model and
panels together. If the engine requests input, the window shows the prompt.
Step, Run and Refine each count as one step. A new edit replaces the forward
branch. Opening another file or restarting the engine clears the timeline.

History reloads the unchanged source file and repeats supported operations
through the dispatcher. History asks separately before first loading each
saved state and before reloading the source, which runs startup code again.
Keep dependencies unchanged. External effects cannot be reversed.
History checks energy, area, counts, parameters, scale limit and body values at each
step. If a check fails the live model stays at the last engine result.
History skips simple reports such as `print 123`. Compound commands,
named parameter assignments (which may call procedures), procedures such as
`fluid_solve`, failed or cancelled commands and prompt exchanges need saved states.
History saves the result of such a step with the engine's own `dump` (D-269) and
never runs the command again. A restore loads the nearest saved state and
replays only supported steps after it. After a saved state, the checks allow
1e-9 relative plus 1e-12 absolute for real values. Counts, identifiers
and text remain exact. History stops if required detail is truncated. Solver history,
Hessian factorizations and the random stream are not saved. Saved states are
temporary files under `%TEMP%\evolver-history` (a test profile or
verification route keeps its own folder). A timeline reset releases unused
states. History keeps the loaded dump and any dump needed as the timeline's
starting point until they are no longer in use or the window closes.
Restart checks the loaded dump's SHA-256 before replacing the engine.
Restart loads that file again and discards any steps taken since loading it.
Temporary dumps stay out of Recent models. To save a workspace while using
one, save a snapshot and open it first. Each window's folder carries an owner
marker and a lock. A later window deletes a crashed window's folder only when
its lock is free, its files are two days old and it holds nothing History did
not write. Unmarked folders from older builds stay. Each window can keep
512 MB of saved states, and the oldest are deleted first. Files that cannot
be deleted still count, the newest state is always kept, and the window says
when it is over budget. A report (`print`, `printf`,
`list`, `help`) that changes no published value is not a step. If a dump
fails, returning to a listed state discards all later changes after
confirmation. Checkpoints and document Undo remain separate.
Use `--verify-model-history DIR` to exercise the controls with the real engine.

The History dock records the exact command and where it came from. Each run
shows Running until completion, then Succeeded, Failed or Cancelled with the
elapsed time from the engine's start to its completion. Time spent waiting for
a prompt reply counts toward the run. Hover over the row to see the engine's
completion boundary. A lost engine session marks its pending rows Interrupted.
The dispatcher admits ordinary commands and system setup only at Ready.
Prompt answers must match the current engine session, execution, prompt ID
and input context. The initial file-name prompt can precede any execution.
Local refusals appear in the transcript and add no History row. If the
connection fails while sending a command, History marks the attempt
Interrupted. Check the model before retrying it.

At Ready, double-click a standalone command or choose Run again to retry it,
even after an error or cancellation. Both gestures recheck readiness and the
record when triggered. Startup paths, prompt answers, private operations and
internal checkpoints cannot run independently. Use Copy command(s) from the
right-click menu to copy text. New rows scroll the list only
while it is already at the end. The
status bar carries the engine state, the published energy string unchanged, the
element counts and the largest body `volume - target_volume` residual. Model
actions are held while an execution is running and at every prompt so a control
cannot become an accidental prompt answer; the console itself is never disabled.
Recent models are stored in `QSettings` under `SurfaceEvolver/evolver-gui`.
The first nine entries are numbered for the keyboard (`Alt+F`, `R`, `1`). A file that
has been moved or deleted is marked `(missing)`; choosing it removes it from the list
and sends nothing to the engine. The window title names the document in front:
the design file in Design (with `*` when it has unsaved changes), otherwise the
live model's file name.

`--verify-evolve-history DIR` drives Step, the Console, the run indicator's
Stop button and History replay against the real engine. It verifies the
finished rows, prompt replies and command script export.

`--verify-workflow <directory>` runs the phase-10 acceptance journey against the
real engine: open `fe/cube.fe` at the startup prompt, `g 10` from the button, a
typed `r`, a body target edited in the inspector, a second run, a cooperative
Stop, the graphics prompt, `dump`, and a reopen from the recent list. It records
checks, History, stdout/stderr, structured events, captures and the published
values the CLI reload is compared against.

## Action registry and guided forms (phase 11)

Model > Elements > Create facet starts with blank IDs. Enter a closed loop of signed
edge IDs or capture the oriented edges in order. The engine checks that
the endpoints meet before creating the facet. Simplex facets use vertex IDs.

Every operation the GUI offers is described once, in [actions.cpp](actions.cpp):
title, menu, summary, search keywords, manual page and anchor, capability key,
whether it needs a model, its single letter, its parameter schema and the
command template it sends. The menus, the phase-10 toolbar controls, the action
search (Ctrl+Shift+A; in a narrow window its button drops the shortcut hint,
then its label, so every menu stays on the menu bar, QA-019) and the generated forms all build from that one
description, and all of them still go out through `Shell::dispatch`.

A form is generated from the parameter schema: a repeat count (a spin box
carrying the schema's range), a numeric/expression field, an enum, a file path
with a Browse button, and an element generator. Each field shows its help, the
form shows the exact command before it is sent, and the Send button stays
disabled while any field is invalid, naming the field and the reason. Validation
stops where honesty does: the GUI does not parse Evolver expressions, it only
refuses text that would stop being one argument of one command.

Single letters can be redefined by a datafile (`doc/single.htm`), so no control
is bound to a bare letter. The registry sends the word command where the grammar
has one (`go 10`, `set scale x`, `edgeweed x`, `quadratic`) and the quoted form
`'r'` where it does not, and each such action reports from the engine's own
published `redefined_letters` whether its letter is currently redefined. Running
your own definition instead is offered, and labelled as exactly that.

Capability filtering has four answers, from the engine's published map alone:
available, no model, unavailable (the explanation names the capability key), and
unknown - a key the engine does not publish, or a session that has published no
state yet. Unknown is never shown as disabled.

`--verify-actions <directory>` runs the phase-11 acceptance gate against the
real engine: all five field kinds as real forms, a disabled and an unknown
capability each explained, and a live redefinition of `r` that the Refine
control does not run.

## Selection and the inspector (phase 12)

A click in the viewport that did not drag is a pick, so navigation and selection
share one button. The pick runs through exactly the matrices the viewport draws
with and answers with the packed, oriented **source** element ID the engine put
on the primitive, together with the `view_transforms[]` copy index beside it: a
primitive from a periodic or symmetry copy selects the source element and says
which copy was clicked, and a primitive with `NULLID` is a synthetic display
point that is refused as a non-editable identity. A vertex beats an edge, an
edge beats a facet, and the nearer primitive wins.

The Selection dock holds the element browser - one element type at a time, paged
by the engine's own `offset`/`next_offset`/`more` - and the selected element's
properties, every one of them an on-demand engine answer to a safe-boundary
`query_state` carrying an `elements` request (D-042). Nothing is inferred from
the display floats. The page label gives the range shown (`1-50 of 120
vertices`), and Previous and Next are disabled at the first and last page.
A value being typed in an editable property field keeps its text, caret and focus
when a published snapshot rebuilds the panel, while the same element stays selected;
after Return sends it, the field shows whatever the engine then publishes.
The Model panel's parameter, body and boundary fields behave the same way within one
model generation (`Responsive::KeepTypedEdits`).
The Design Fluid, Mesh, Study and Results docks do the same when a snapshot or the
sweep refresh rebuilds them: a half-typed value is neither committed to the design
nor discarded, and it is applied only when its field finishes editing.

A selection is the packed ID inside one `model_generation`, stamped with the
`state_revision` it was last confirmed at, plus the engine's fingerprint for the
element. When the revision moves it is reconfirmed by ID before anything may be
edited; a freed slot, a changed fingerprint or a new generation drops it and
says why (D-043). Supported edits - vertex coordinates, edge and facet density,
a body's target volume - are built from the selection's own reference and sent
through `Shell::dispatch` like every other control (D-044); committing a field
that still holds the published value sends no command at all.

`--verify-selection <directory>` runs the phase-12 acceptance gate against the
real engine: paged browsing, picking on overlapping periodic copies and on a
curved (quadratic) surface, deleted and recycled identities that cannot edit
another element, and inspector and typed edits that reconcile.

## Evolution controls (phase 13)

The Evolution dock drives the **first-order** solver. Its status column is the
engine's own published `solver` block (D-045) - scale mode, scale, bound,
multiplier, conjugate gradient, Polak-Ribiere, the increase check, the motion
toggles and the accumulated motion total - shown exactly as published and never
recomputed. A field or check box refreshed from a snapshot sends nothing, and
committing a field that still holds the published value sends nothing either.

Every control is one entry of the shared registry (D-038) sent through
`Shell::dispatch` (D-031), and each sends the command that changes exactly the
setting it names: `set scale x` moves the value and leaves the mode,
`optimize off` fixes the mode and leaves the value, `scale_limit := x` moves the
bound and leaves the mode, and `conj_grad`, `ribiere`, `check_increase`,
`area_normalization`, `jiggle`, `runge_kutta` and `diffusion` take `on`/`off`.

**Run to convergence** sends one ordinary command - a braced
`DO { previous := total_energy; 'g'; steps := steps + 1 } WHILE (steps < limit and
abs(previous - total_energy) > tolerance and breakflag == 0)` - so the engine
evaluates the threshold and the GUI neither counts iterations nor re-submits
(D-046). The body is a plain `g`, not `g 1`: a cancelled `g 1` clears the break
flag as it leaves its repetition and the loop would carry on, while a plain `g`
lets Stop end the run at the engine's own safe point. The command creates two
named globals, `gui_converge_previous` and `gui_converge_steps`, and the form
shows the exact command before it is sent.

The history plot is a view of values already published at owner boundaries
(D-048): one point per boundary, not one per iteration, so a `go 10` is one
point and ten Steps are ten. Drawing it, switching series or clearing its
samples asks the engine nothing.

`--verify-evolution <directory>` runs the phase-13 acceptance gate against the
real engine: published settings against the interpreter's own print, GUI and
typed routes on `cube.fe` and `mound.fe`, a convergence threshold the engine
evaluates itself, Stop during a convergence run, and plotting that changes no
published value, no revision and no setting.

Second-order and Hessian work is phase 16 and is deliberately absent.

## Mesh operations (phase 14)

The Mesh dock has two groups, and they are two sets of **different commands**,
not one set with a mode (D-050):

- **Whole model** sends commands that carry no element generator at all -
  `'r'`, `'u'`, `'V'`, `'O'`, `'o'`, `edgeweed x`, `areaweed x`,
  `edge_divide x`. Nothing about the selection reaches them, so a whole-model
  button can never be quietly narrowed.
- **Selected elements** sends commands whose generator is the phase-12
  selection's own reference - `refine edge[7]`, `equiangulate edge[7]`,
  `vertex_average vertex[5]`, `edgeswap edge[7]`, `pop edge[7]`,
  `pop_tri_to_edge facet[1]`, `dissolve facet[2]`, `delete edge[3]`. Each of
  them is refused outright while no selection is confirmed at the current
  revision, the same rule the phase-12 edits follow (D-043, D-044), and is
  never widened to the whole model instead.

The panel shows the exact command each selection-scoped button would send
before any of them is pressed. After an operation the report of what changed is
the difference between the snapshot before it and the snapshot after it, plus
the engine's own operation counters, published as `mesh_counts` (D-049). The
counters matter because equiangulation and the edge swaps change no element
count at all: without them there would be no published evidence that anything
happened. The whole-model `r` letter keeps no counter of its own
(`src/command.c` case `'r'`), so its report is the element counts, and no
counter is invented for it.

A topology change moves the state revision, so the selection is re-confirmed by
ID: it is kept when the packed ID still names the same element, and dropped
with a stated reason when the slot was freed or now holds a structurally
different element.

`--verify-mesh <directory>` runs the phase-14 acceptance gate against the real
engine: whole-model and selection-scoped operations on `fe/cube.fe`, the
engine's own `check` after every one of them, the area and oriented volume a
refinement must not move, panel and typed routes compared digit for digit, a
scoped operation refused with no selection, deletion that drops the selection,
the quadratic model order, and a string model where equiangulation is reported
unavailable rather than offered.

## Parameters, bodies, constraints and boundaries (phase 15)

The Model dock carries four structured editors and one distinction that runs
through all of them (D-052): **runtime state is edited, declarations are
shown**.

- **Parameters** - one field per published parameter, holding the engine's own
  decimal string. Apply sends `name := value`, the value being any Evolver
  expression; a parameter the model declares read-only is disabled and says so.
- **Bodies** - target volume, pressure and volconst per body, each with its own
  `set body[k] ...` command and, where the engine has one, its own release
  command (`unset body[k] target`, `unset body[k] pressure`). The volume
  residual beside them is a derived display of the published volume and the
  published target - nothing writes it back. The engine's own rule is stated
  before it is used: setting a pressure on a body unfixes its volume
  (doc/commands.htm, SET), and the panel then reports the new mode from the
  published flags.
- **Constraints** - the declared constraints, with their attribute words and
  their formula as `print_express()` prints it, read-only. The runtime
  operations are `set <element> constraint n`, its `unset`, and the global
  flag.
- **Boundaries** - the declared parametric boundaries with their coordinate
  functions, read-only. A vertex on such a boundary is *stored* as its boundary
  parameters and positioned by the coordinate functions of them, so the panel
  edits `vertex[k].p1` rather than a coordinate, and states the manual's own
  order: set the parameters first, then put the vertex on the boundary.
- **Fixed elements** - `set <element> fixed` and its `unset`, with the
  selection's published `fixed`, constraint list and boundary shown beside
  them.

A field holds the engine's published value exactly, a changed field is marked
pending until the engine publishes the new one, and committing a field that
still holds the published value sends nothing at all - no command, no history
row, no REAL rounded through a display float. Every assignment scoped to the
selection is refused, with its reason, while no selection is confirmed at the
current revision (D-043, D-044), and is never widened.

None of these controls writes a *declaration*. Declaring a constraint, a
boundary or a parameter is datafile source and belongs to the authoring work;
the acceptance run asserts that no phase-15 command template looks like one.

The engine publishes the declarations as optional additive v1 fields (D-051):
`constraints` and `boundaries` with their `*_listed` counts, `constraints` and
`boundaries` in `counts`, the `constraints`, `boundaries` and `parameters`
capability keys, and `boundary_parameters` / `boundary_negative` on element
entries. A formula is source text, never a value computed at a coordinate.

`--verify-model <directory>` runs the phase-15 acceptance gate against the real
engine: a parameter edit and its no-op, a target volume that converges, the
pressure rule, a fixed vertex that does not move under `g 20`, constraint
membership with its projection, a boundary parameter checked against the
boundary's own coordinate functions, the panel and typed routes compared digit
for digit, and the two different refusals - the panel's own capability refusal
and the engine's error - kept apart.

## Quantities and advanced analysis (phase 16)

The Advanced Analysis dock reads named quantities, attached method instances,
Hessian settings and the active factorizer from the engine snapshot. Runtime
settings, Hessian/eigenvalue forms, histograms and consistency checks are shared
registry actions using the ordinary dispatcher and History. The GUI does not
evaluate integrands, assemble matrices or implement numerical methods.

METIS is separate: a build without it disables only METIS ordering/partitioning
and explains `metis_partitioning`; YSMP/minimal-degree Hessian work stays
enabled. Run the real-window gate with `--verify-analysis <directory>`.

**Solve to equilibrium** (`analysis.solve`, D-285) sends `solve` with an optional step
limit. The line below it shows how the last solve of this model ended, from
`solve_status`, `solve_steps` and `solve_decrement` in the snapshot. Converged and
stable means a local minimum, not proof of the lowest state. `state_get` returns the
same result in its `solve` field.

## Advanced display (phase 17)

The viewport requests 4x antialiasing automatically. If the graphics context
reports no multisampling, the Display panel shows "Antialiasing unavailable on
this graphics context" and rendering continues.

The Display dock closes the display families: clipping and slicing with their
`clip_coeff[][]` / `slice_coeff[]` entries, the periodic display mode, view
transform depth and expression, element visibility through the engine's own
`show_trans` graphics keys, element and front/back colours, opacity,
element-number labels, back thickness and the curved-edge tolerance. Each
control is a shared registry action sent through the ordinary dispatcher and
History; each shows the exact command it will send. The transform depth and
expression, labels, back thickness and tolerance fields show the published
value, except one the user has changed and not yet applied: it keeps its value
until its own button sends it.

The picture follows the engine's published `display` block: facet_colors,
shading, backcull, interpolated normals, and UNSHOWN/CLEAR
rules, the INVISIBLE_EDGE rule, the two-sided back face in its own colour, and
labels. What the renderer does *not* reproduce is listed in the panel rather
than approximated. Clipping, wrapping, symmetry expansion and curved
tessellation stay in the engine and are never repeated here. Run the real-window
gate with `--verify-display <directory>`.

## Source editor and procedures (phase 18)

D-238 removed the Source dock; the Editor workspace (above) replaces it.
This section records the phase-18 design.

The Source dock holds `.fe` and `.cmd` documents in tabs with syntax
colouring, Ctrl-Space completion, F1 help that opens the shipped
`doc/*.htm` manual page, a list of the symbols the engine publishes, a
procedure form generated from those symbols, and a diagnostics list.

Nothing here parses Evolver. Run file sends the **saved** file through the
ordinary `read` command (a `.fe` tab goes through the model load route) and
Run selection submits the selected text as ordinary input, prefixed with one
`chdir` to the document's directory so its relative reads resolve the way
the file's own do. Includes, the file stack and path resolution stay the
interpreter's. That `chdir` persists after the run, exactly as a typed one
would.

A diagnostic carries the file and line the interpreter itself was reading,
captured before error recovery unwinds the source stack, so double-clicking
it opens the actual included file at the actual line. Unsaved editor text is
a document, not engine state: it is never auto-saved, a run never discards
it, and the tab (`*`) and status line say which text the engine has seen.
Run the real-window gate with `--verify-source <directory>`.

## Files, exports and reproducibility (phase 19)

The Files dock separates the four things this window writes, and they are
never interchangeable:

- **Source** - the text in the editor. The engine has not seen it.
- **Runtime snapshot** - the engine's own `dump` of the live surface.
- **Workspace** (`.evw`) - how this session was set up: the engine launch
  profile and build settings, the model, the camera, the open documents, the
  dock layout, the recent models and the history. No surface, no source.
- **Export** - a picture: one of the engine's graphics output formats, or a
  screenshot of what this window drew.

Each file is recognised from its own bytes, and a save refuses to overwrite a
file of another kind, naming what it found.

`postscript`, `ooglfile` and `binary_off_file` carry their own file name;
`ooglfile` writes the name it is given plus `.quad`. OFF, triangle and
Softimage are only reachable through the engine's own `P` output menu, so the
panel sends the quoted letter `'P'` and answers the engine's own prompts from
a declared plan. A prompt the plan does not recognise ends it visibly and is
left to you, and a file name longer than the engine's own prompt buffer
(100 bytes for Softimage, 200 for OFF and triangle) is refused with that limit
named rather than truncated. `'P' 6` is never sent: a quoted letter means
"run P six times".

Export history as a script to get a command file the plain CLI runs with
`-f`. Check the replay limits, model and the
engine option list in the header. Camera navigation is not in it: it sends
no command (D-276).

What `dump` and reload preserve is measured, not assumed: structure,
counts, settings, coordinates and parameters return identical; energies and
volumes are recomputed and can differ in the last digits. Run
`scripts/dump-check.py` for the engine and the real-window gate with
`--verify-files <directory>`.

## STL export (SE-FIT E1)

Results > Export STL (`gui/export/stlexportpanel.cpp`, core
`gui/export/stlexport.cpp`) writes an STL of one body, the free facets or all
facets. Geometry comes from the engine's element pages (vertex coordinates as
exact decimal strings, facet corners in facet orientation), never from the
display snapshot. The current source pages the live engine at an idle
boundary and records generation and revision; a saved mesh (`.dmp`/`.fe`) is
hashed (SHA-256) and read by a sandboxed disposable `HeadlessWorkspace`, so the
live engine is not queried (D-EXP-3 in
`planning/gui/se-fit-export-loop/DECISIONS-EXPORT.md`).

Assumptions recorded in the `<file>.stl.json` sidecar:

- Orientation: right-hand-rule normals. Body selections point out of the body
  (`back_body` facets reversed); free and all-facet selections keep engine
  facet orientation, matching `fe/stl.cmd`.
- Units: output = model coordinate x scale; the unit label is metadata only.
- Signed volume (divergence theorem over the written triangles) is reported
  only when the selection is closed (no boundary edges, consistent winding,
  manifold). Topology uses engine vertex identity, not welded coordinates.
- Degenerate facets (doubled area <= 1e-12 x squared bounding-box diagonal)
  are omitted and counted. Quadratic and Lagrange models export corner
  triangles; midpoints are listed as omitted.
- Save rechecks the source identity (revision or file hash), requires the
  open-film acknowledgement for open selections and writes through
  `AtomicWrite`; a refused, cancelled or failed write keeps the destination.

### Transformed copies (SE-FIT E2)

The "Transformed copies" rows add copies made in the export only (D-EXP-4).
Operation is None, Reflect across X=0 / Y=0 / Z=0 (defined by the export), View
transform k or All view transforms. View transforms are the engine's own
matrices from the optional `display.view_transform_matrices` state field
(capability `transform_matrix_array`); the items appear only when the source
holds more than one, and are refused when the list is truncated or absent.
The source is always the engine's fundamental-region element pages, never the
displayed copies, so no transform is applied twice, and the engine is never
sent `transforms` or `transform_expr`.

- Copies n applies the operation 1..n times (matrix power). A copy whose
  matrix equals an earlier one within 1e-12 (identity included) is skipped and
  counted, so a reflection yields one copy. Bounds: at most 64 copies and
  2,000,000 triangles, else the export is refused.
- Matrices must be affine (last row 0..0 w, w != 0) and non-singular
  (|det| > 1e-12). Winding: a copy whose full homogeneous matrix has a negative
  determinant is a mirror image and its corner order is reversed, the same rule
  as `view_transform_det` in `src/graphgen.c`; normals keep pointing out of
  the body. View-transform copies skip facets marked `no_transform`, as the
  engine's display does.
- Seam "Merge coincident edges" (default) welds vertices of different copies
  within 1e-9 x bounding-box diagonal (snapped to the earlier copy's
  coordinates) and removes coincident faces of different copies: same
  orientation keeps one, opposite orientation is an interior wall and both are
  removed. "Keep copies separate" welds nothing. Vertices within one copy are
  never welded.
- The sidecar gains a `transform` object: operation, matrices, copies,
  skipped copies, mirrored count, weld tolerance and seam counts.

Viewport preview (D-EXP-5, D-EXP-6; `gui/export/stlpreview.cpp`,
`stlpreviewchip.cpp`): while the Export STL tab is visible and the plan can
be written, the viewport draws the plan instead of the live surface, in model
units: the original in the theme's front tint, copies in the finish colour,
merged seams as accent lines and open boundary loops as constraint-edge lines,
with a wireframe up to 50,000 triangles. A chip names the source and the
triangle count ("STL preview / file", plus "Source changed: read again" when
the source is stale).
Text labels (Original, Reflected copy or Copy k, Open loop k, Merged seam)
mark each part, so nothing relies on colour alone; overlapping labels are
dropped rather than stacked. In Evolve the engine camera is kept; in Design
the preview is fitted to the current orientation at paint time, the design
camera is not changed, and design overlays and the start card are hidden.
Switching tabs or the workspace restores the normal view.

Torus and symmetry-group (quotient) models, strings, simplices and
`sdim != 3` are refused: a torus cell or quotient needs periodic or group
copies this export does not build. Checks: unit suites `stlExport*`
(including `stlExportReflectedHalfBox`, `stlExportCoincidentSeams`,
`stlExportViewTransforms`), route `--verify-stl-export` (fixture
`planning/gui/validation/se-fit-export/fixtures/halfcat.fe`), and the
independent stdlib reader `planning/gui/validation/se-fit-export/stl_reader.py`.

## Saved sequence review (SE-FIT E3)

Design > Results > **Sequence** (`gui/export/sequence.{h,cpp}` pure listing and
playback, `gui/export/sequencepanel.{h,cpp}` controller and tab, D-EXP-7) lists
a folder's `.fe`/`.dmp` files as read-only frames. Each frame is read in turn by
one disposable sandboxed `HeadlessWorkspace` (read root: the folder; write root:
a scratch temp folder) and closed afterwards; a refused file is Malformed and
the next frame gets a fresh reader. The live engine is never queried. Order
*Number in name* uses the last number in the base name; with at least three
keyed frames on a regular step, skipped keys become Missing frames (at most
256). Playback has no clock: one tick is one equilibrium; it waits on a frame
being read and pauses on a Missing or Malformed frame. The preview uses the STL
export preview path (all facets, scale 1); a gap keeps the last Ready frame on
screen with a chip note. Locked camera bounds are the union of the Ready
frames' engine coordinates. Checks: unit suite `sequenceCore`, route
`--verify-sequence` (fixture `planning/gui/validation/se-fit-export/fixtures/sequence/`).

### Sequence overlays and centroid (SE-FIT E5)

The tab's **Overlays** group (`gui/export/reviewoverlay.{h,cpp}` pure
functions, `gui/export/previewoverlay.{h,cpp}` viewport legend and markers,
D-EXP-8) draws numbers the reader engine prints for each Ready frame after its
facet pages: per vertex `mean_curvature`, `vertexnormal` and coordinates, per
body `volume` and `density`, written with `>>>` to the reader's scratch
folder. Nothing comes from the viewport. A failed overlay read leaves the
frame Ready with a note. Declared assumptions:

- Mean curvature H = (k1 + k2) / 2 in 1/model length. The engine value is
  signed by its own vertex normal; the overlay re-signs it so H is positive
  where the surface bends away from the side the written facet normals point
  to (a sphere with outward facets is +1/R). The engine computes it from the
  unprojected geometric area gradient, so fixed or constrained vertices get
  their geometric value (a flat fixed plate is 0).
- Unsupported vertices get no value, never zero: open boundary or contact
  line, non-manifold or inconsistently oriented edges, ambiguous normals,
  missing or moved vertices. Quadratic, Lagrange and string models have no
  field. Interpolation is flat per facet (mean of the supported corners); a
  facet without one is drawn in the no-data colour.
- Scale *Fixed across frames* is the supported range over all Ready frames;
  *Per frame* is the shown frame's own. Facet colour *None* removes the legend.
- Volume centroid: closed polyhedral body surface (front facets as written,
  back facets reversed), tetrahedra from the origin; a body closed by a wall
  or constraint is open and has none. Mass center sum(rho V c) / sum(rho V)
  over closed bodies; unavailable when any closed body has density 0.

Checks: unit suite `reviewOverlay`; route `--verify-sequence` sections 8-9
(mound contact line unsupported, open body, legend and colours per frame;
bubble fixture `fixtures/bubble/`: finest-frame mean H within 1% of 1/R_eq,
relative spread below 1%, centroid and mass center at (0.5, 0.5, 0.5) within
1e-6). Scientific interpretation awaits user review.

### Read-only viewer (SE-FIT E4)

**Open read-only viewer...** at the foot of the Sequence tab
(`gui/export/readonlyviewer.{h,cpp}`, D-EXP-9) opens a separate window with
a snapshot of the shown frame: the same preview scene, chip, colours and
markers, painted by a second `Viewport` in Local camera mode through the
shared renderer. It has no engine, document, History, command input or save;
its camera is its own and never reaches the live engine. Changing frames
does not alter it; pressing the button again shows the current frame in the
same window. There is no command-line or packaged viewer entry point.
Frames are data (D-EXP-10): the reader engine runs with `--data-only`, so a
file's `read` section never runs and `load_library` is refused (5904). An engine
without that option is refused before a frame loads. No model or saved design is
needed. Route `--verify-viewer` covers the start with no project.
Checks: route `--verify-sequence` section 9b (frame 4 of the bubble: triangle
count, overlay, rotation repaints, snapshot kept, Close destroys it, live
revision, History and main camera unchanged).

## Checkpoints and recovery (phase 20)

A checkpoint is not an Undo. It is a labelled pair of files in the checkpoint
store: the engine's own `dump` of the live surface, and an `.evc` manifest
recording what that dump was taken from - the published energy and element
counts, the model and origin datafile, the authored documents beside it, the
engine's launch profile and build settings, the dump's size and SHA-256, and
the list of what a restore does not put back.

- **Create** is refused unless the engine is at a ready main boundary with a
  model and a published snapshot. The manifest is written only after the dump
  has been read back and identified as a real engine dump, so an interrupted
  create leaves no checkpoint at all rather than one that lies.
- **Restore** loads that dump through the ordinary engine model route and then
  compares the engine's published numbers with the manifest's. Counts must be
  identical and the energy within **1e-12 relative**; the measured figure on
  `fe/cube.fe` after `g 10; r; g 10` is **1.09e-15**, the dump/reload bound of
  phase 19. The report names the actual difference either way.
- **Rejection** is by reading the files: a missing dump, a wrong size, a wrong
  SHA-256, a manifest that is not JSON or is from an unknown version, or a
  data file whose bytes are not an engine dump. A rejected checkpoint stays
  listed with its reason. Delete can remove a rejected manifest alone.
  Shared dumps, aliases and uncertain pairs require manual inspection.
- **Autosave** tracks each engine and model generation separately. The first
  ready boundary sets a baseline. After changes the window keeps up to the
  configured count of its own verified autosaves. Rotation also keeps the
  newest ten autosaves and ten recovery records across inactive owners (or the configured count if
  higher). Labelled checkpoints and other live windows are excluded. The
  dump holds the engine; its hash is calculated in another thread afterwards.
  The interval counts from the end of a save and grows with its cost and with
  failures (`Shell::autosaveWait`).
- **Crash restart** requires an explicit choice. Each window locks a private
  recovery record in the shared store and removes it on clean shutdown.
  Suggestions match the engine, generation and model in the interrupted
  session. For older records choose a checkpoint manually. Dismiss an offer
  to see the next interrupted session.

What a restore does **not** put back is listed in the panel and in every
manifest: files the session wrote and anything a shell command did are not
reversed; the `random` stream is not restored (its Mersenne-Twister state
lives in `src/utility.c`, is in no dump, and a load does not reset it); the
conjugate-gradient direction is freed by `reset_conj_grad()` on every reload
and no Hessian factorization is dumped; unsaved editor text is untouched; and
recomputed energies and volumes can differ in the last digits. Run the
real-window gate with `--verify-checkpoints <directory>`.

## Editor workspace (D-238)

The Editor workspace (the workspace bar's second button) is a text editor for `.fe`
datafiles and `.cmd` programs. It replaced the Author workspace, its tables,
builders and declaration docks, the Program dock and the phase-18 Source dock
(decision D-238, plan `planning/ide/2026-11-04-fe-ide-plan.md`). The text is
the only model: there is no second document and no structured editing state.
Every button that changes a file (quick fixes, Format, Rename, Renumber,
Reverse orientation) applies one `Ide::TextEdit` list as one undo step.

While no document is open, the ribbon buttons that act on one (Save, Save all,
Undo, Redo, Format, Renumber, Comment, Find, Replace, the Insert group,
Validate, Split) are disabled with the tooltip "no document" (QA-018).

- **Files.** `DocumentState` (`gui/ide/documentstate.cpp`) keeps each file's
  encoding (UTF-8, or the local 8-bit code page when the bytes are not valid
  UTF-8), its newline style and a trailing newline, so open, edit and save
  are byte-exact. Large files open in a reduced mode (`largefile.h`).
- **Language service.** `felexer`, `fekeywords` and `feindex` lex and index
  the text off the GUI thread; completion, hover cards, structure help,
  snippets, go to definition, references, peek, rename and renumber,
  project search and Go to anything read that index. `manualindex` reads the
  shipped `doc/*.htm` topics for F1, hover and completion details.
  Project Go To indexes up to 500 datafiles and command files. Open buffers
  take precedence. A root change cancels the old scan. A changed file drops
  out of the results until the next scan. Find highlights and diagnostic
  squiggles use separate indicators.
- **Checks.** `felint` runs local checks with quick fixes; Validate
  (Ctrl+Shift+V, and 1.2 s after the last edit) loads the bytes in a
  throwaway preview engine, never the session, and lists the engine's
  messages verbatim. A rule the engine only warns about is a warning. The
  engine runs with `--data-only`: the read section is not run, so a check
  writes no file, and its errors show when the file is applied (FIX-156).
- **Session.** F5 saves and applies a datafile through `Shell::dispatch` with
  the origin `editor` (Run script for a `.cmd`); Ctrl+Enter runs the
  selection, Ctrl+F5 the procedure at the caret, F9 sets an engine
  breakpoint. An automatic procedure call waits for the matching successful
  load or script read. Editing the document, changing the file on disk or
  replacing the session cancels that call. A script that changes models
  requires a separate run. A document is in sync while its bytes hash to the applied hash
  and the session keeps that `model_generation`; then parameter and body
  lines show session values. Session
  errors are listed on the line the engine names, or on the line in the
  message's "(source file F, line N)" suffix for an error inside a procedure.
- **Model preview (D-312).** The preview shows the document's own model as
  its text describes it, before any command runs. The background check
  (1.2 s after an edit, on open and on Validate) publishes the geometry and
  element pages (`Authoring::DisposableValidation`), and `Ide::PreviewModel`
  (`gui/ide/previewmodel.h`) joins them to the text. The Evolve session
  never feeds it. Text the engine rejects keeps the last valid model, and
  the caption says so. The caret on an element row or on a constraint,
  boundary, quantity, method, attribute, parameter or `#define` highlights
  its elements. A click goes to the element's row, and repeated clicks step
  through the declarations that use it; the right-click menu lists them.
- **Design.** A Design Solve runs through `Ide::ProgramRunner`
  (`gui/ide/programrunner.cpp`), which needs no widget; Detach copies the
  generated source into the Editor.
- **Math view (D-242).** View › Math (`ribbon_editor_math`) picks Off,
  Preview or Edit; Ctrl+Alt+M turns it off and back on in the last mode,
  Edit by default (`editor.math_toggle`, also `editor.math_preview` and
  `editor.math_edit`). The mode and the last mode are saved as `ide/math`
  and `ide/math_last` in `QSettings("SurfaceEvolver","evolver-gui")`;
  with no saved mode the view starts in Preview. The drop-down arrow has its
  own strip right of the label. Math opens as a submenu when View folds.
  On short windows the Editor ribbon hides the group captions. A
  `--verify-*` route starts Off and never reads or writes them
  (`--verify-ide-math` uses its own INI file). AltGr+M types its letter.
  Preview typesets the expressions of every field (D-312): labelled header
  expressions (`formula:`, `x1:`, `e1:`, `scalar_integrand:`), `#define`
  bodies, `parameter name =`, other header values, element row values and
  read-section assignments, on every line but the caret
  line; a tall layout such as a fraction reserves blank annotation lines.
  Edit opens a structured field (`gui/ide/mathfield.h`) with equation tools
  over the span at the caret; each committed change is one `applyTextEdits`
  step, a draft with an empty slot is never written, and Esc returns the
  span to text. The view reads structure only (`mathtree`, `mathlayout`) and
  never evaluates; an expression it cannot parse (`x[1]`) stays raw, and
  turning the view on or off changes no byte. The split view carries the
  primary's mode. Copy as LaTeX is on the context menu and the tool strip.

The routes are `--verify-ide-editor`, `-writing`, `-navigation`,
`-diagnostics`, `-session`, `-preview` and `-math`; the routes of the removed docks were ported
to `--verify-ide-port-<route>` (D-238 Task 34), which type the same source in
the Editor and keep the old engine and CLI comparisons. Unit tests are in
`evolver-gui-unit` (`ctest -R gui-unit`).

**QScintilla.** The editor component is QScintilla 2.14.1, vendored unmodified
in `gui/third_party/qscintilla/` (see its `VERSION`) and built as the static
library `evolver-qscintilla` with the pinned kit; it needs Qt PrintSupport,
which is part of the `qtbase` archive. **Licence:** QScintilla is GPL-3.0, so
`evolver-gui.exe`, which links it statically, is distributed as a combined
work under the GNU General Public License version 3
(`packaging/windows/NOTICES.txt`, `QScintilla-LICENSE.txt`).

## Workspace transitions (D-252)

In Full motion, each painted frame of the workspace fade drives the
highlight in the bar. The overlay blends two snapshots for 200 ms.
A second click continues from the visible blend. Run `--verify-motion DIR`
to check the highlight against painted frames in all six directions,
rapid clicks and the OpenGL viewport capture.

## Model entrance (D-313)

Opening a model in Evolve plays one timeline (`gui/entrance.h`); `gui/curtain.h`
moves pictures of the window while its layout changes once. Run
`--verify-entrance DIR` without `--model`, in a window that is not minimized.
Set `EVOLVER_MOTION_FRAMES=1` to write every frame to `DIR/frames`, and
`EVOLVER_MOTION_SCALE=3` to film in slow motion.

## Page changes (D-316)

`Motion::reshape` turns the window below its header from one layout into
another. `gui/reshape.h` takes each layout as a picture with its parts; shared
parts change size in place and the rest glide to their own edge. The widgets
are laid out once, covered by the old picture. Pass a `settle` function for
work that a page would otherwise do in a timer after it appears.
`Motion::unroll` opens a document in the Editor, and `Viewport::presentDesign`
draws in a design.

Run `--verify-page-motion DIR` without `--model`, in a window that is not
minimized. `EVOLVER_PAGE_MOTION_PART` (`pages`, `design` or `editor`) runs one
part, so the three can run side by side. `EVOLVER_MOTION_FRAMES=1` writes every
frame to `DIR/frames`.

## Button roles (D-253)

Every button outside the reference surfaces gets a role, given only through
`Theme::setRole(button, role, icon)`. The reference surfaces are the Design
ribbon, the workspace bar, the Evolve rail and drawer, the viewport HUD, and
the Editor activity bar and ribbon. The roles are `primary` (at most one per
dock or window), `command`, `apply`, `segment`, `caution` and `help`. The app
style sheet built in `Theme::apply` draws them, so do not give a button an
inline style sheet. For dialogs, use `Theme::styleButtonBox`. For a field with
an apply suffix, use `Theme::bindApply`/`fusedRow` with `setPublished`. Icons
are Lucide names from `resources/icons/lucide/`.

The icon and label spacing comes from the padded role pixmap, so set icons
through `setRole` and not `setIcon`. `--verify-visual-styles` checks role
coverage, 4.5:1 contrast, one primary per surface, spacing and centring, and
Design ribbon pixel identity against
`planning/gui/validation/button-roles/baseline/<platform>/`. Evidence and
before/after captures are in `planning/gui/validation/button-roles/`.

## Critique fixes (2026-12-11)

The `/impeccable critique` of 2026-12-11 (19 findings, mockup approved with
two changes) changed these surfaces:

- Published numbers read at a display precision (`numberdisplay.cpp`,
  default 10 significant digits, Edit > Preferences > Number display). Labels
  keep the exact decimal in `exactText`, the tooltip and Copy;
  `Responsive::exactText(label, exact, display)` takes the reading text.
- The menu bar runs File, Edit, View, Model, Mesh, Analysis, Scripts, History,
  Window, Help (`Shell::orderMenuBar`); Preferences is an Edit submenu. The
  contents are one table, `menulayout.cpp`: each row names an action, its place
  and its Lucide or `icons/evolver` picture, and `menuorganizer.cpp` files the
  finished actions by it. A new menu action needs a row there, or it stays where
  it was added and `--verify-menus` fails. The gate also holds each menu to 18
  entries and 620 px, submenus to three levels, one place and one unique picture
  per entry, and titles to words rather than command syntax. Registry rows keep
  `spec.menu` as their search group; `MenuLayout::path(id)` is the real place.
  The Evolve and Design commands are Model > Evolution and Model > Fluid design
  (`Shell::workspaceMenu`, D-310).
- Evolve's panel rail is optional (Window > Panel rail, off by default); each
  panel's title is a switch (`panelSwitch_<dock>`). Routes that cover the rail
  call `WorkspaceChrome::setRailEnabled(true)` first.
- The status bar shows one engine state at rest (the Ready chip hides);
  workspace notes are timed. The Editor's status row moves into the window's
  status bar while the Editor is open.
- Plain copy for the energy trace, run result, Design header and Browser chip;
  Stop and Force terminate are labelled; Restart engine is quiet until hovered.
- Viewport HUD groups with dividers; the Section button uses the corner caret
  (click toggles, press and hold or right-click for options).
- Design Home returns to the isometric view. Model tree names elide in the
  middle. Dock titles drop Float and Close when too narrow for the name.
- Editor: Title-case pane headers, pill segment filters, muted hint text from
  the token, generated `critical-fill-*` and `regime-map-*` folders hidden (FIX-028); critical
  fill and regime map runs write under the application data folder.
- Console: every command is a foldable card in the transcript (the separate
  run summary is gone), and a final newline is held back,
  so no blank line sits under the last output at the end of the scroll.

## Pinned Windows kit

- Qt **6.8.3**, open-source desktop `win64_mingw`, `qtbase` and `qtsvg` archives.
- MinGW-w64 **GCC 13.1.0**, Qt tool `tools_mingw1310`, 64-bit POSIX/SEH.
- CMake **4.3.1** used for validation; GUI directory requires CMake >= 3.21.
- C++17, Windows desktop OpenGL 2.1 or newer with depth buffer.

Qt's [6.8 Windows platform matrix](https://doc.qt.io/qt-6.8/windows.html)
supports Windows 10/11 x86_64 with MinGW-w64 13.1. The GUI uses this ABI;
the phase-02 C engine continues using TDM-GCC 10.3.0 in a separate cache/process.
Do not build that engine with this GUI kit as an incidental toolchain migration.

Install the kit with Qt's installer, or use this development-only helper
(Python is not a shipped application dependency):

```powershell
python -m venv build-tools
build-tools/Scripts/python.exe -m pip install aqtinstall==3.3.0
build-tools/Scripts/python.exe -m aqt install-qt windows desktop 6.8.3 win64_mingw -O C:/Qt --archives qtbase qtsvg
build-tools/Scripts/python.exe -m aqt install-tool windows desktop tools_mingw1310 -O C:/Qt
```

Run at the repository root in PowerShell. Quote `-D` arguments, particularly
the policy version (Windows PowerShell can split an unquoted `3.5` value).

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-gui -G "MinGW Makefiles" `
  "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" `
  "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" `
  "-DCMAKE_BUILD_TYPE=Release" `
  "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" `
  "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" `
  "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" `
  "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-gui --parallel 2
& build-gui/gui/bin/evolver-gui.exe
```

For a local runnable folder without the kit on PATH:

```powershell
& C:/Qt/6.8.3/mingw_64/bin/windeployqt.exe --release build-gui/gui/bin/evolver-gui.exe
```

This is a development deployment. The installer is built by
`packaging/windows/stage.ps1` (phase 23, below).
The normal CLI defaults remain `EVOLVER_BUILD_CLI=ON`, `EVOLVER_BUILD_GUI=OFF`;
no Qt search occurs in that configuration. Use the phase-02 engine commands in
`../planning/gui/validation.md` and a separate native/WSL build directory.

## Engine threads

A new engine gets `-pN` from `kDefaultEngineThreads` in `engine.h`, now 8, and never more than the processors (D-296).
It applies to the desktop window and to interactive MCP sessions (`evolver-mcp --engine-threads N`, 1 to 256,
overrides it for one server). A sweep puts a case on each processor first: each case gets the processors divided
by the engines running, at least 1 and at most 8 (`sweepThreads`), so a short sweep or a warm trace uses the
spare processors. Studies, searches, exports and CLI replays run `-p1`. In the window, **Worker threads** in the engine startup options changes the count at the next
restart. Every count gives the same digits, and small surfaces stay on one thread. A new default also changes the
text of the `threads` row in `startup.cpp`.

## CAD import component (D-259)

For triangle meshes, recognition gives a ruled cylinder priority when the
angular spread of its normals exceeds what one plane can accept. This keeps
the end strips of a thin extruded fillet together at tangent planes.

STEP and IGES import runs in `evolver-cadimport.exe`, an optional helper
linked against OpenCASCADE (OCCT) **7.8.1** (LGPL-2.1 with the OCCT
exception). The GUI never links OCCT; it starts the helper by `QProcess`
when it lies beside `evolver-gui.exe`, and lists STEP and IGES as "needs the
CAD import component" otherwise. STL, OBJ, PLY and DXF need no helper.

OCCT is built from source with the same pinned MinGW-w64 GCC 13.1.0 as the
GUI (validated 2026-12-07). Source: the `V7_8_1` tag archive,
`https://github.com/Open-Cascade-SAS/OCCT/archive/refs/tags/V7_8_1.tar.gz`
(SHA-256 `7321af48c34dc253bf8aae3f0430e8cb10976961d534d8509e72516978aa82f5`),
unpacked to `C:/occt/OCCT-7_8_1`. Ninja is not needed; MinGW Makefiles work.
OCCT's top-level `cmake_minimum_required` is older than CMake 4 accepts,
hence the policy minimum. In Git Bash:

```sh
export PATH="/c/Qt/Tools/mingw1310_64/bin:$PATH"
cmake -S C:/occt/OCCT-7_8_1 -B C:/occt/build-7.8.1 -G "MinGW Makefiles" \
  "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" \
  "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" \
  "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" \
  "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe" \
  "-DINSTALL_DIR=C:/occt/7.8.1-mingw1310" "-DBUILD_LIBRARY_TYPE=Shared" \
  "-DBUILD_MODULE_FoundationClasses=ON" "-DBUILD_MODULE_ModelingData=ON" \
  "-DBUILD_MODULE_ModelingAlgorithms=ON" "-DBUILD_MODULE_DataExchange=ON" \
  "-DBUILD_MODULE_Visualization=OFF" "-DBUILD_MODULE_ApplicationFramework=OFF" \
  "-DBUILD_MODULE_Draw=OFF" "-DBUILD_DOC_Overview=OFF" \
  "-DUSE_FREETYPE=OFF" "-DUSE_TCL=OFF" "-DUSE_TK=OFF" "-DUSE_OPENGL=OFF" "-DUSE_GLES2=OFF" \
  "-DUSE_FREEIMAGE=OFF" "-DUSE_RAPIDJSON=OFF" "-DUSE_DRACO=OFF" "-DUSE_TBB=OFF" "-DUSE_VTK=OFF"
cmake --build C:/occt/build-7.8.1 --parallel 16
cmake --install C:/occt/build-7.8.1
```

No third-party libraries are used. The install holds the headers in
`inc/`, the DLLs in `win64/gcc/bin/` and the CMake package in `cmake/`.
Then configure the GUI tree with the helper (root option
`EVOLVER_WITH_OCCT`, default OFF):

```powershell
cmake -S . -B build-gui "-DEVOLVER_WITH_OCCT=ON" "-DOpenCASCADE_DIR=C:/occt/7.8.1-mingw1310/cmake"
cmake --build build-gui --target evolver-cadimport --parallel 2
```

The build copies the OCCT DLLs the helper loads (the `libTK*.dll` of its
runtime set, never a Qt DLL) beside it in `build-gui/gui/bin/`.
`evolver-cadimport --in FILE --out FILE.evref [--accuracy MM] [--heal]`
writes the reference cache; exit codes 0 success, 1 usage, 2 unreadable,
3 no solids or shells, 4 internal error, with the message on stderr.
`--make-fixtures DIR` rewrites `gui/tests/data/cad/vessel.step`,
`vessel.igs`, `cylinder.step` and `plate-with-hole.step` byte for byte (fixed
header dates). The unit suites `cadHelperFixtures` and
`cadGate1CylinderTankStep` run the helper when it is beside
`evolver-gui-unit.exe` and report a skip otherwise.

## Interaction and real-window verification

Drag a dock title to move it, double-click to float, close/reopen via Window,
and use Window > Reset layout. Ctrl+L focuses console (in the Editor, Ctrl+L and
Window > Console bring the Editor's Console tab forward, since the console lives
there while the Editor is open); Alt+N focuses its buddy
input (Alt+E focuses Iterations; each menu-bar Alt key is unique); Tab navigates widgets. In fixture verification mode, Enter echoes locally. Drag the tetrahedron to
rotate the fixture. Output must preserve typing focus. There is no persistent
workspace file yet. Qt supplies system font and per-monitor DPI scaling.

`--verify <directory>` opens a real native window, exercises Qt keyboard/mouse
events, checks dock float/drag/redock/reset, logs the actual GL renderer/context,
and captures native-window, layout, floating-layout and GPU framebuffer PNGs. It rejects
headless platforms and known software renderers. Qt Test is used only for this
provisional feasibility harness. Wait for the Windows GUI executable explicitly
to obtain its exit status in PowerShell:

```powershell
$p = Start-Process build-gui/gui/bin/evolver-gui.exe `
  -ArgumentList '--verify planning/gui/validation/03-native' -PassThru
$p.WaitForExit()
$p.ExitCode
$env:QT_SCALE_FACTOR = '1.5'
$p = Start-Process build-gui/gui/bin/evolver-gui.exe `
  -ArgumentList '--verify planning/gui/validation/03-scaled' -PassThru
$p.WaitForExit()
$p.ExitCode
Remove-Item Env:QT_SCALE_FACTOR
```

These launches intentionally show interactive windows for graphics validation.
Prefer `window.png` for review; QWidget `layout.png` can omit the GPU text overlay.
Inspect PNGs and `checks.txt`; event tests do not establish user approval of the
layout. Mixed-monitor transitions require another physical monitor/session and
must be recorded separately if unavailable.

Card 21af adds **Files > Read a file** with read, load, permload and addload
scopes, exact previews and local manual links. This engine refuses permload
with 3364 even from a permanent command, so its choice shows the published
capability reason and is disabled. **Engine session logs** starts and stops
transcript and keystroke logs and displays the engine's own flags and names.
Both append. **Legacy command log (F)** records parsed commands without output;
its control refuses existing files because F replaces rather than appends.
`--verify-session-files <directory>` exercises these controls in the real
window, compares a typed second engine and replays the keystroke log in the CLI.

Card 21ag adds Files > External programs and Geomview. Run external command
opens the registry form with a named Command line field and local manual;
Send requires a separate confirmation showing the exact OS line and Evolver
command, default No. The transcript reports the real CRT status (Windows exit
code; POSIX raw wait status), independent of Evolver's command outcome.
Interactive shell, P choices 8/9/A/B/C and gv_binary remain visible with the
engine's published unavailable reason. This native engine has no OOGL support
and native Windows has no Geomview reader; OOGL file export still works.
`--verify-external-io DIR` exercises the real controls and modal buttons,
compares both transcript channels and status with an independent typed engine,
and measures the native P-start refusal. Registry subactions name their grouped
inventory row in `ActionSpec::coverageRow`; the existing denominator is preserved.

Card 21ah adds Display > Engine display and shown elements. Open engine graphics
prompt sends bare `show` (the built-in `s` behavior); `q` at Graphics command
returns to the main prompt and publishes the captured picture. The show/show_expr forms choose edges or facets and
a predicate evaluated on each element, with exact previews and local manuals.
Restore defaults removes the predicate: all facets, or the engine's special-edge
rule. Ordinary wireframe edges can also be drawn by the separate all-edges toggle.
show_expr redraws with autodisplay on; with it off the predicate waits until a
display is requested. `--verify-display-entry DIR` compares production controls,
an independent typed engine and CLI shown-element reports in a real GPU window.
Card 21ah1 adds Add positioned text and Delete positioned text to the Display
dock. The add form accepts a caption, window x/y, a height and a variable to
receive its engine-owned ID. The dock lists published IDs and exact coordinates.
Coordinates start at the lower left and height is a fraction of the window
height (default 0.04), with a baseline step of 1.3 caption heights. The camera
does not affect captions. Qt font rasterization is a rendering
approximation. Reload clears annotations; IDs can be reused in a new model.
Whole entries that exceed the shared publication budget are omitted with an
explicit notice. A delete form opened before reload refuses an ID reused in
the new model or engine session. Backend colorfile is visible with the engine's published
unavailable reason: its file palette is absent from the primitive snapshot.
`--verify-display-text DIR` exercises the production forms and real GPU pixels,
compares a second engine, and measures two actual backend colormap files.
Card 21ah2 adds named unavailable close_show/show_off controls (the isolated
engine has no native window), read-only torus_periods/inverse_periods and an
indexed transform color swap form. The documented parity name is unavailable
with the measured engine reason. The color array is documented read-only but
accepts indexed writes in this build; the form checks the current allocation
and refuses indexes belonging to a previous model or engine session.
`--verify-display-backend DIR` compares these behaviors with an independent
real interpreter, including exact period values and oriented primitive colors.

Card 21ai adds six named 6-degree rotation steps and a camera navigation form
for graphics z/s (1.2 and its inverse), R (engine fit), m (engine centering) and
arrows (0.25 translation). Each previews an ordinary show_trans command;
arrow previews show the exact native control byte in hex; no Evolver escape
syntax is invented for it.
Current owner view state reconciles the viewport even with autodisplay off,
while a local pointer preview remains intact. The separate surface isolation
form sends zoom, equivalent to built-in Z with the same vertex/radius answers.
It removes geometry rather than scaling the camera and is disabled for soap
films with bodies. `--verify-camera-commands DIR` compares every graphics-prompt
spelling, zoom/Z, reload and recovery against a second real engine at 1e-12.

Card 21aj completes jiggle with Evolution dock and Model > Evolution menu forms for
one-shot built-in j and longj. Replies are matched to the engine's published
prompts and shown in order before dispatch. Long-wave vectors use numeric
components for the loaded space dimension; blank replies keep defaults and r
chooses random values. Random wave selection exposes the extra seed prompt,
which the engine labels with the same wave-vector text. Longj moves coordinates
without recalculating energy; a subsequent evolution or explicit recalc refreshes
it. Prompted forms are not single-command Program operations.
`--verify-jiggle DIR` runs cube/mound scripts in two real engines and the CLI,
comparing all printed coordinates and energies exactly.

Card 21aj1 completes gravity with Evolution dock and Model > Evolution menu forms for
the constant, explicit on/off, built-in G's prompt and direct gravity_constant
assignment. The constant setter assigns the variable and explicitly recalculates,
matching G value even when bare G is redefined. The legacy `set gravity` spelling
is rejected by the engine. Direct assignment keeps energy stale until evolution
or explicit recalc, as the form explains. Blank G replies keep both the flag and
constant; zero disables gravity and negative values enable it. Simplex models
disable all four controls using the published gravity capability.
`--verify-gravity DIR` compares cube/mound energy, flag, constant and coordinate
decimal bytes in two real engines and a fresh CLI replay.

Card 21aj2 completes optimization and explicit motion: the Evolution dock
opens shared registry forms for optimize (optimise is the equivalent engine
alias), the existing Analysis Ritz action, move, recalc, pause, notch and
burchard. Recalc is an explicit operation. Pause waits for the ordinary engine
prompt reply: empty continues, b breaks. Notch uses the published notching
capability. Burchard accepts 1..46340 steps to avoid integer-square overflow;
its form and manual describe the legacy Stop and recovery limitations.
`--verify-optimization DIR` compares two p1 engines and a fresh CLI replay
on cube and mound, with nonempty exact energy/coordinate reports.

Card 21ak adds an Evolution **Topology settings** group and Evolve forms for
`autopop`, `autopop_quartic`, `autochop` and the stored chop length. Each shows
published state with exact command preview and a local manual. Autopop on
immediately examines vertices for popping; use fixed scale as the manual
advises (the form does not change scale mode). Quartic modifies only the
threshold. Set length with `autochop := expression`; this does not enable
chopping. Whole-model refinement halves that stored length. Missing optional
state shows unknown. `--verify-topology-settings DIR` runs the real-window
engine/typed/CLI parity gate. Card 21ak1 completes the remaining topology toggles.

Card 21ak1 adds nine named Topology settings controls and Evolve forms:
immediate_autopop, star_finagling, force_deletion, pop_disjoin, pop_enjoin,
pop_to_edge, pop_to_face, kraynikpopvertex and kraynikpopedge. Explicit on/off
commands have exact previews and local manuals. Owner state updates both members
of each mutually exclusive pop pair. Forms describe topology effects and the
Kraynik edge attribute prerequisite. These settings configure existing popping
operations. `--verify-topology-toggles DIR` uses an exposed off-desktop Qt window,
two real p1 engines and fresh CLI replay on cube, mound and the unstable octa film.
## Torus duplication period (21al)

Mesh > Refine and divide > Duplicate torus cell previews built-in `'y'` and a one-based period
reply. It supplies the reply only at the matching engine prompt; indexes beyond
the published space dimension are refused by both the form and dispatcher.
The `--verify-torus-duplicate` real-window route compares 3D and 2D duplication,
evolution and complete engine lists with an independent engine and fresh CLI.

21al1 adds Mesh forms for vertex_merge, edge_merge, facet_merge,
reverse_orientation and whole-model rebody, with local manual links.
Capture the first confirmed browser/viewport selection, select a different
source element, then capture the second; signed edge/facet IDs preserve
orientation. A session, generation or revision change requires capturing
operands again. The dispatcher also refuses stale or modified operands.
Rebody follows the engine's content/target-volume updates and does not
request a redraw; use Open engine graphics prompt on the Display panel to show its result.
The native --verify-merge-rebody gate compares the real forms with an
independent p1 engine and fresh CLI in an exposed off-desktop window.

21al2 adds Mesh > Delete and dissolve > Delete elements matching and Dissolve elements matching,
also on the Mesh panel. Choose whole-model scope with an element type, or
capture the confirmed selection. Then choose no condition, an attribute
comparison, or constraint/boundary membership. The form previews the exact
command. Attributes and types the engine refuses are explained before sending.
The typed generator forms remain. The native --verify-delete-dissolve gate
compares the forms with an independent p1 engine and fresh CLI.

## Model order (21am)

Model > Element order > Convert to linear model, Convert to quadratic model and Convert to
Lagrange order (1 to 20) send `linear`, `quadratic` and `lagrange n`; each
links its own manual entry. Model > Element order > Choose element order by prompt sends built-in
`'M'` and answers its prompt with one digit: 1 linear, 2 quadratic, 3-9
Lagrange. Only `lagrange n` is offered on simplex models. The native
--verify-model-order gate compares every form with an independent p1 engine
and fresh CLI on cube, mound and simplex3.

## Element attributes (21am1)

Model > Attributes and flags > Set element attribute and Unset element attribute change one
attribute on every element of a type, or on the captured confirmed
selection, optionally only where a condition holds. Set covers coordinates,
density, colors, body target, volconst and pressure, the fixed flag, a
level-set constraint and declared extra attributes (with an array index).
Unset covers fixed, constraint, boundary, frontbody, backbody and the body
target, pressure and density. Model > Attributes and flags > Define element attribute declares an
extra attribute at run time, as a single value or a vector. Each form
previews the exact command and links its manual entry. The native
--verify-runtime-attributes gate compares the forms with an independent p1
engine and fresh CLI on cube, mound and cat.

## Element orientation, wrap and flags (21an)

Model > Elements > Reverse orientation reverses edges or facets. Model > Bodies > Set facet front
body and Set facet back body install a facet on a body the engine has
published, or clear it. Model > Attributes and flags sets bare, hit_partner, no_refine, noncontent
and nodisplay flag set or clear one flag on the element types that take it.
Each works on every element of a type, with the shared where choices, or on
the captured confirmed selection, and shows that element's current published
value. Model > Elements > Wrap vertex moves a captured vertex by torus period shifts or a
symmetry group element code. The native --verify-element-orientation gate
compares the forms with an independent p1 engine and fresh CLI on cube and
twointor.

## Quantity tools (21ao)

Analysis > Quantities > Report quantities sends Q. List quantity declaration
and List method instance declaration print one declaration, including its
global, ignore_constraints and ignore_fixed options, and show the published
values first. Analysis > Quantities > List elements on quantity and on method instance
list the vertices, edges or facets that do or do not contribute. Model >
Convert to named quantities shows the published everything_quantities mode
and is disabled once converted. Publish display on the Display panel sends showq. The
native --verify-quantity-tools gate compares the forms with an independent p1
engine, a -q engine, the everything_quantities datafile keyword and a fresh
CLI on cube.

21ap adds Analysis > Reports > List attributes and List procedures, each with an exact
preview and its own local manual section. List elements accepts a generator
or Use selection from the confirmed element browser. `show` and `showq` use
the existing View controls. `--verify-element-reports DIR` checks reports in
the real window against typed commands in the same engine, an independent
engine and a fresh CLI.

21ap1 adds built-in i energy/model information and E force dumps to Analysis.
E uses its ordinary filename prompt; the form shows the reply and overwrite
behavior. The Selection inspector and Analysis menu offer explicit reads of
mean_curvature and vertexnormal for an engine-confirmed vertex. Each form
previews the exact print and temporary report redirection; its printed digits
appear in Selection and Console. Results clear on a later revision. These
reads can evaluate model expressions and are never automatic refresh queries.
The engine publishes that mean_curvature has no simplex implementation and
E prints force components only in space dimensions 2 and 3. The energy spelling
is a quantity-role keyword, authored in the existing quantity editor (21p).
--verify-energy-force DIR exercises real GPU/engine reports, same-engine and
fresh-CLI parity, capability explanations and recoverable normal errors.

21aq adds an Information group in Advanced Analysis and matching Analysis
actions for engine command history, the current datafile name and date/time,
the datafile header (topinfo), definitions/toggles (bottominfo), procedure
names and named quantity totals. Reports appear in Console. The existing
List procedures action serves the procedures spelling. total name is an
expression alias of name.value; the form requires a published quantity.
The existing expression builder also represents datafilename, date_and_time,
length, area, valence, oid and total as typed nodes.

Selection and Information offer explicit length (edge), area (facet),
valence (vertex/edge/facet/body) and oid (all element types) reads on
confirmed captures. Facetedge valence is refused because the legacy engine
reports internal error 1298. Oriented-ID captures retain a signed ordinal;
forms refuse stale, forged and wrong-type operands. Exact previews include
the temporary report path, and printed digits clear on a later revision.
Automatic refresh does not evaluate these expressions.
--verify-info-queries DIR runs the real GPU/engine gate. Stable reports and
digits match same-engine typed commands, an independent p1 engine and fresh
CLI. History gains the new read itself before evaluation, so a second read
preserves the earlier bytes and appends one entry. Date/time reads are compared
within one clock second and then checked across a deliberate clock rollover.

Card 21ar: Analysis > Inspect element geometry attributes, Advanced Analysis >
Geometry queries and Selection share explicit confirmed-element reads. midv
requires a quadratic edge; dihedral requires a soap-film edge or string vertex.
All eight attributes also have expression nodes; dihedral validation uses the
author model representation. sqcurve uses the engine's
non-star curvature routine; meaningful values require the energy/quantity
setup described in the local manual. Results retain printed digits and clear
on the next revision. Gate: `--verify-geometry-queries DIR` (real engine/window).


`--verify-curvature-settings DIR` (21as) drives the real Advanced Analysis
curvature forms, with exact command previews and local manuals. The dock
shows only settings used by the published energy setup and displays owner
flags. Legacy curvature switches have same-engine state, independent p1
engine and fresh p1 CLI energy/coordinate parity after g 5; boundary_curvature
also covers constrained and named-method samples. div_normal_curvature is
accurately unavailable because the engine has no force implementation.

`--verify-second-order DIR` (21at) drives the Advanced Analysis group
"Saddle, Lanczos, metric flows and Hessian menu". The cube is refined with
g 5; r; g 5. The saddle, lanczos and named hessian_menu forms then print the
same lines, energies, settings and coordinates as an independent p1 engine
that types the same commands and replies, and as a fresh p1 CLI. sobolev runs
on the catenoid. Unavailable engine paths are refused with the published
reason and demonstrated: dirichlet, blas_flag, metric conversion with a
metric, hessian_menu F, and squared_gradient with hessian_normal.

`--verify-flow-models DIR` (21au) drives Evolution > Flow models. For eight
switches it loads a sample that the switch affects. It runs on and then off
through the production form, typed in an independent p1 engine, and replayed
in a fresh p1 CLI, followed by g 10 (hessian_seek for dirichlet_mode). Flags,
coefficients, energy and every coordinate are compared digit for digit, and
an independent baseline without the switch shows its effect. pinning shows no
observable effect, which is recorded as a note. The route also checks the
blank reply, the unavailable sobolev_mode, and the bodiless, string and
quadratic refusals.

`--verify-numeric-settings DIR` (21av) drives Evolution > Numeric settings
and extrapolation. estimate, post_project, normal_motion and old_area each
run on and then off through their forms and are typed in an independent p1
engine. The printed lines of the following g 10, published settings, energy
and coordinates are equal in both engines and in a fresh p1 CLI. The route
also checks extrapolate and the letter e alias over three refinement levels,
the check_increase, effective_area and metric_conversion aliases, approx_curv
off, utest on simplex3, and the stability_test refusal. Throwaway CLIs
demonstrate the stability_test crash.

`--verify-output-settings DIR` (21aw) drives Advanced Analysis > Console
output and execution. Each output switch, on and then off, runs through its
form and is typed in an independent p1 engine. A fixed script then runs in
both engines, and its stdout and stderr transcripts must be identical; only
the verbose memory report is masked. A fresh p1 CLI prints every line. The
route measures the effect of each switch, checks print warning_messages,
exec with a string literal and with sprintf running the same procedure, and
the subcommand prompt answered in both engines.

`--verify-ide-port-debugger DIR` (21ax) opens a script with pp and qq in the
Editor and runs it in the simulation. An independent p1 engine reads
the same file. The route sets a breakpoint on pp's second printf block, on
the file line it finds in the text, and calls qq. It checks that both
engines stop at the same Debug prompt and that Step, Continue, Abort and
Show stack trace give matching output, then checks exprint, Unset all, the inactive breakpoint
after a re-Run, and alice. The single unset is refused and its engine error is
demonstrated. A fresh p1 CLI prints the same command output.

`--verify-memory-diagnostics DIR` (21ay) drives Advanced Analysis > Memory
and profiling diagnostics. Each form and the command typed in an independent
p1 engine print the same output, and a fresh p1 CLI prints it too. The
exception is dump_memlist, whose process-specific sizes and addresses are
not compared; only its sections are. The route checks that reorder_storage
(with all five order keys) and renumber_all change the storage walk and the
ids, and that captures made before either command are refused, whether the
command came from the control or was typed.

`--verify-platform-toggles DIR` (21az) checks each platform and developer
toggle against the typed command in an independent p1 engine and in a fresh
p1 CLI. It covers the binary_printf byte order, the parse trace,
itdebug/memdebug runs, assume_oriented on a curvature sample, and autorecalc
with a tension change. It also checks the ysmp, ribiere and blas_flag
aliases and the unavailable mpi_debug.
`--verify-optional-builds DIR` (21ba) checks that the METIS and MPI
capabilities match this build. Each disabled control names its reason, and
the typed command shows it. parallel_exec and task_exec 0 print what exec
prints, and mpi_task reads 0.

`--verify-usability DIR` (phase 22) runs the keyboard-only journeys and
measures the GUI_PLAN section 6 targets on the D-137 fixtures. It writes
them to `measurements.txt`. It also starts child GUIs with
`--verify-layout DIR` at QT_SCALE_FACTOR 1, 1.5 and 2, which check clipped
buttons, elided dock tabs, the console line, the menu bar and the viewport.
It runs serially, because it needs keyboard focus. Shortcuts:

| Operation | Shortcut |
| --- | --- |
| Step | F10 |
| Run | F5 |
| Stop | Shift+F5 |
| Refine | Ctrl+R |
| Refresh state | Ctrl+Shift+R |
| Restart engine | Ctrl+Shift+N |
| Startup options | Ctrl+Shift+O |
| Action search | Ctrl+Shift+A |
| Console | Ctrl+L |

## Windows package (phase 23)

The last recorded package and what is left to check on it: `../packaging/windows/README.md`.

**Help > About Surface Evolver** shows the desktop build and the connected
engine version. **Copy system info** copies those values with the Windows
version, Qt version and OpenGL renderer. The summary contains no paths or
model data.

`packaging/windows/stage.ps1` builds the installer from `build-21-gui`
(GUI) and `build-native` (engine and CLI, TDM-GCC). It runs windeployqt,
adds `fe/`, `doc/`, `evolver-cli.cmd` and `licenses/`, writes
`MANIFEST.sha256`, and compiles `packaging/windows/evolver.iss` with
Inno Setup 6.7.3 into `build-package/SurfaceEvolver-2.0-win64-setup.exe`.
The root `VERSION` file sets the desktop build and installer display version.
Staging derives the four-part Windows file version from its major and minor
numbers. The installer version properties, toolchain and hashes go to
`build-package/build.txt`.

An installed GUI recognizes its install directory: `evolver-engine.exe`,
`fe/cube.fe` and `doc/commands.htm` are beside `evolver-gui.exe`
(`install.cpp`). In that layout:
- The engine's EVOLVERPATH also lists the installed `fe` and `doc`.
- The manual links use the installed `doc`.
- When started in its install directory, or in a directory it cannot write,
  the GUI and engine work in `Documents\Surface Evolver`.
- Open model starts in the installed samples when the working directory has
  no datafile.
In a build tree nothing changes.

`packaging/windows/selftest.ps1 -Installer <setup.exe>` installs per user
into a directory with spaces and non-ASCII characters and checks the
manifest. It runs `--verify-package DIR` in the installed GUI with no
EVOLVERPATH and only Windows on PATH: open `cube.fe` by name, `g 5`, help,
save a snapshot under a non-ASCII name, reload it, and File > Exit. It also
runs the CLI, uninstalls, and checks what is removed and what is kept. Each
run writes a new `gui`, `gui-2`, ... directory, and `-RemoveTestFiles` removes
only a snapshot in a private directory made during that run. The CLI cannot run
from a path outside the ANSI code page, so for such a path the script installs
a second time, into `-CliInstallDir`, for the CLI checks. Both directories must
not exist before the run. Nothing installed is started after a failed
installation. Every run ends with a RESULT line in `checks.txt`: PASS, FAIL, or
PARTIAL when the CLI was not checked. The first line says whether the run was a
clean-machine gate, an incomplete run or a developer pre-check.

After changing `stage.ps1`, `selftest.ps1` or `gui/verify_package.cpp`, run
`packaging/windows/safety-check.ps1 -Gui bin`. It uses sentinel files and
stand-in tools in `build-package-check/` to check that nothing foreign is
removed or overwritten, and how both scripts end when a part of them fails. It
installs nothing. The parts `-Part stage`, `selftest`, `lifecycle` and `gui`
can run side by side, in under a minute. `stage.ps1` replaces only the
staging directory it made itself. After an upgrade from an older version,
choose a new `-Out`. It stops when an import scan fails, and when OCCT holds
another version of a DLL that the main package already has.

## Fluid modeler core (FM1)

Fluid setup > Units / System offers SI and Dimensionless (P13).
Dimensionless disables the five unit selectors at `1` and exposes Length scale,
Bond number and Settling direction. Switching to it with no saved Bond starts
at zero. Each edit uses Design Undo; switching back restores saved SI unit
choices and gravity magnitude. Unit changes keep entered numbers, so review
material values and dimensions. Empty Bond retains the document's legacy
gravity-magnitude fallback. A settling hint explains acceleration toward +y
as settling toward -y. Contact-angle fields accept zero and explain that it
means film separation and containment without a contact line.
With obstacles or a configured sweep, D-192 still starts the generated runtime
Bond at zero; Solve ramps to the requested Bond. An unramped bubble instead
declares its signed Bond directly (for example, `bond_Gas = -0.3`).

Fluid design documents also support `units.system: "dimensionless"` (D-186).
Stored SI unit choices are ignored in this system: tensions and densities are
pure numbers, sigma0 is 1, and `units.length_scale` sets the positive length
scale (default 1). A direct `gravity.bond` expression overrides the stored
gravity magnitude and sets each body's Bond by its density difference divided
by the largest fluid density. Gas in a unit-density liquid has Bond -Bo.
Ideal-gas ambient pressure defaults to the pure number 1. SI designs retain
their existing scales and gravity magnitude, including after a units switch.

The `gui/fluid/` library reads and writes version-1 `.evfd` design documents,
evaluates design expressions through the authoring advisory evaluator,
meshes primitives and generates ordinary author model/program documents for
one liquid on planar walls. Generated datafiles carry a design ID and JSON
SHA-256 provenance comment and define the editable `fluid_solve` command.
FM1 introduced this core without interactive docks; FM2 now exposes it through
the Design workspace described above.
Curved walls and pinned edges report that they arrive in FM3; multiple fluids
and containers are deferred to FM4, sketches to FM5.

Run pure logic checks with `ctest --test-dir build-21-gui -R gui-unit
--output-on-failure`. The real-window `--verify-fluid-core DIR` route uses
an independent real engine and CLI, checks plane integral signs before
physics, and writes generated models, transcripts, states and exact numeric
comparisons into DIR. Run it with `-qwindowgeometry 1400x900+-4000+-4000`.
Evidence and the fluid-library source audit are in `planning/fluid/validation/`.
Runtime angle and gravity parameters occur in integrands, since method
moduli are load-time scalars (D-144).

## Viewport and navigation (viewport plan)

The viewport plan (D-142, `../planning/viewport/`) adds navigation,
orientation, presentation and chrome around the existing engine camera. The
camera is still `view_matrix` (D-029): every finished gesture, key, cube click
or standard view commits as `view_matrix[i][j] := value` through
`Shell::dispatch` and History. If the engine cannot take the commit (running,
or at a prompt), the status bar shows a Commit chip; nothing is sent
automatically on the return to Ready, and the chip sends one explicit commit.
The identity camera is Front: viewed from +X with +Z up.

With a consented attached MCP session, `viewport_capture` saves the current
settled viewport to a `.png` path and its camera to a `.png.json` sidecar. Set
`saved_view` to name the current view; use the existing camera controls or
`engine_command` camera assignments before capturing another orientation.
Images have a maximum edge of 1024 pixels. An image block is returned only with
`return_image: true`; otherwise the response links both files. Existing files
or a saved view with the same name require explicit `overwrite: true` approval.
The sidecar records the camera matrix, workspace, revision, generation and PNG
hash as **display-only evidence**, never a numerical measurement. Headless
sessions refuse capture and do not render substitute images.

View > Camera > Mouse preset chooses one of three gesture maps. In every preset a left
click selects, a right click opens the quick access wheel (VP6, below) and the mouse wheel
zooms about the point under the cursor. Orbit pivots about the picked surface
point under the press, or the displayed centre when nothing is hit, and draws
a pivot marker while dragging.

| Preset | Orbit | Pan | Drag zoom | Box zoom |
|---|---|---|---|---|
| Evolver (default) | left drag | middle drag, Shift+left drag | wheel only | none |
| Fusion 360 | Shift+middle drag | middle drag | wheel only | none |
| ANSYS | middle drag | Ctrl+middle drag | Shift+middle drag, about the model origin | right drag |

With the viewport focused:

| Key | Action |
|---|---|
| 1 / 3 / 7 | Front / Right / Top |
| Ctrl+1 / Ctrl+3 / Ctrl+7 | Back / Left / Bottom |
| 0 | Isometric |
| H | Home (Set current as Home, else the loaded view) |
| Z | Zoom to the confirmed selection, all published copies, rotation kept |
| P | Perspective on/off (display only) |
| F, Ctrl+F | Fit (engine fit rule) |
| arrows | Orbit one engine graphics step |
| + / = / - | Zoom one wheel notch |

View > Standard views also lists Isometric 2-4, and View > Camera rolls left/right 90 degrees;
View > Saved views has Set current as Home, Save view and Go to saved view, and View > Camera has Animate view
changes (eased transitions; a reload cancels one mid-flight without
committing). Home and saved views travel with the GUI workspace (`.evw`).

The view cube (`viewcube.cpp`) in the top-right corner has 26 targets (6
faces, 12 edges, 8 corners), and a column with a Home button and two roll
arrows to its left; dragging on it orbits. Face names are drawn in the plane of
their face after every cell, so no cell covers them, and fade out as a face turns
edge-on. With the triad on, the X/Y/Z axes run along the cube's edges from its
(-1,-1,-1) corner instead of a separate triad in the lower left. It is shown only for space dimension 3. A 2D model hides it and draws
an X/Y triad, and standard-view keys are inert there. A model of higher dimension
shows it disabled with the projection reason; orbit, pan and zoom still work.

Perspective is display only. It is a local projection of the snapshot: it
sends nothing, adds nothing to History, and a PostScript export is
byte-identical with it on or off. Picking uses the
displayed projection. It always starts off.

Display > Local presentation sets a visual style and lighting for this window;
they persist in preferences and never reach the engine.

| Style | Faces | Edges |
|---|---|---|
| Engine (default) | visible engine facets | engine edge rules |
| Shaded | yes | regular edges hidden |
| Shaded with edges | yes | every non-CLEAR edge |
| Wireframe | no | every non-CLEAR edge |
| Hidden line | background-colour fills occlude rear edges | every non-CLEAR edge |

| Lighting | Picture |
|---|---|
| Studio (default) | per-pixel hemisphere, key and fill lights, vertical gradient background |
| Legacy | the phase-17 headlight and flat background; matches all 224 pre-plan baseline probes |

Mesh display (edge classes, constraint edges, vertex markers, shrink,
orientation tint, X-ray, ground grid) is described in "VP3 visual styles and
mesh display", the section plane in "VP4 Section plane", and the Model tree,
context menus and hover in "VP6".

The bottom viewport HUD (`viewporthud.cpp`) shares the production View
QActions: Home, Fit, Zoom to selection, standard views, perspective, style,
lighting, Section and display options. Its chevron collapses it to one button
and the state persists locally. It hides without a snapshot and in Author; in
Design it drives the local Design camera. Edit > Preferences > Theme offers System,
Dark and Light (`theme.cpp`, Fusion palette); toolbar and registry actions
carry Lucide icons (`gui/resources/icons/lucide/`, through Qt6::Svg). Dock
captions have Float and Close buttons, tabs use short labels with full-title
tooltips, and status chips show engine state, published energy, volume
residual, counts and an execution indicator.

Measured on the release machine (NVIDIA RTX 4080 SUPER, OpenGL 4.6), with
evidence in `../planning/viewport/validation/`: all 26 cube targets, roll,
Home and the key views reach their matrices within 1e-12 with one
`view_matrix` command each, and an independent engine given those commands
publishes the same view (VP2). Pivot drift during orbit is 0.0000196 pixels
and cursor drift during wheel zoom is zero (limit 1 pixel). Studio, Shaded
with edges orbits at 74.019 FPS with 6144 facets and 77.266 FPS with 98304
model facets, of which the engine snapshot ceiling publishes 69904 (VP5).
Hover `pickAt` median on the 98304-facet fixture is 5.305 ms (budget 8 ms,
VP6). Multisampling requests 4 samples; this Qt/NVIDIA configuration granted
0, and Display shows the fallback notice (VP1).

### Live geometry while a command runs (D-204)

The viewport redraws while a long command runs, as the legacy screen display
does after each iteration. The engine publishes its newest complete capture
as a provisional frame at most every 200 ms (never in a command's first
200 ms), and the viewport labels it "Live frame". The command's final frame
replaces it at the ready boundary. State, the inspector and History still
update only at the boundary. A stopped or failed command keeps its last live
frame labelled until the next command completes. Selections made on a live
frame are reconfirmed by the engine as usual. The gate is
`--verify-live-geometry`.

## VP3 visual styles and mesh display

Display > Local presentation controls affect this window only. Studio uses
per-pixel hemisphere, key and fill lighting with a vertical background gradient,
and fades edges of facets only a few pixels wide (D-300). Meshes over about
559,000 facets are simplified to fit, with real facets where the view rests (D-301);
Legacy keeps the phase-17 headlight and flat background. Engine fills visible
facets and follows the published edge rules. Shaded hides regular edges, Shaded with edges and
Wireframe show all non-CLEAR edges, and Hidden line uses unlit background fills to
occlude rear edges. CLEAR, UNSHOWN, show predicates, backcull, shading and
interp_normals retain the engine meanings. Hidden line deliberately replaces
facet colours with background colour. The panel explains local flag overrides.

Edge classes add named colour swatches and emphasized lines. Constraint edges
are highlighted when the edge and both endpoints share an active constraint.
Inactive one-sided guards do not receive this highlighting. Vertex markers
use published identities and transform indices. Shrink (0?0.3) moves tessellated
triangles toward their shared source facet centre. Orientation tint shows front
and back winding; turning it off restores engine colours. X-ray draws fills at
alpha 0.3, sorting at rest and after a drag. Ground grid is available for space
dimension 3. The Display panel shows its spacing. These settings neither change the
model nor enter History; engine display commands still use the shared dispatcher.

## VP4 Section plane

View > Section plane and the viewport Section button select the lowest unused
engine clip plane (1 through 10) and start a Z plane through the displayed bounds.
Drag its arrow to move it; the preview keeps normal . x <= offset. Release applies
four clip_coeff assignments and clip_view on through History. The engine snapshot
replaces the fragment preview. The button menu offers X, Y, Z, Align to view and
Turning the tool off sends clip_view off and retains coefficients, and turning it
on again reuses the same plane if nobody edited it. The engine clips against every
nonzero plane while clip_view is on, including the plane 1 default {1,0,0,0} that a
fresh model carries. When that default would otherwise keep cutting the YZ plane,
the first section commit zeroes it. Any other nonzero plane is listed in the panel
with a Clear others button; the Display panel controls all ten planes. No cap faces
are generated.

A Section panel pops up over the viewport while the tool is on (`enginesectionpanel.cpp`).
It sets the plane by X, Y, Z or View presets and Flip; an exact normal (X, Y, Z);
azimuth and elevation sliders and boxes; Rotate -/+ buttons about X, Y and Z with a
step angle; and the position as a slider, an exact box in model units along the unit
normal, nudge buttons (2% of the model) and Centre. Rotation pivots on the point of
the plane nearest the model centre. The preview follows the slider thumb during a drag.
Release, a box edit or a button click commits one clip_coeff command through History.

The tool requires an engine model in three dimensions at READY_MAIN. It is
unavailable in Design, while busy or at an input prompt, or while slice_view is
on (the engine gives slicing priority). A refused release sends nothing and
retains the preview; apply again when the engine is ready, or turn Section off.

## VP6 Model tree, context menus and hover

The Model tree dock is built only from the engine's last published state
(`modeltree.cpp`): the model (datafile, representation, order, dimensions,
energy), parameters, constraints and boundaries with their formulas,
quantities with their method instances, bodies (volume, target, pressure),
element counts per type, procedures and functions, and the local Home and
saved views. A list the engine did not publish reads "not published"; a
truncated one says how many were listed. Each boundary updates the tree in
place, keeping expansion and selection. The tree sends nothing. Double-click
opens the owning panel: a parameter or body field in Model, a constraint or
boundary row, a quantity or method in Analysis, the element browser for a type,
the procedure form, or the view. Right click offers that panel's actions.

Right click on an element in the viewport picks it exactly as a left click
does, then lists Inspect, Zoom to, Refine, Equiangulate, Delete, Dissolve,
Set/Unset fixed, Set colour and Pop for that element type. Each calls the Mesh,
Model or Selection panel's own function, so it sends the same command and is
refused for the same reason; an item stays disabled until the engine confirms
the selection. Right click on empty space offers Standard views, Fit, Home, Set
current as Home, Save view, Visual style, Perspective, Grid, Section and Copy
viewport image.

Since D-307 both menus, and the sketch context menu, open as a quick access
wheel (`quickwheel.cpp`): eight shortcuts and a centre button for the full menu.
The wheel is the same `QMenu` with the same actions, so the full menu keeps every
entry. `bindViewportWheel` (`contextmenus.cpp`) picks the shortcuts from the open
Evolve panel or the Design tab; `SketchPalette::openContextMenu` binds the sketch
tools. A sector triggers an existing action or ribbon button and has no command of
its own. The gate is `--verify-quick-wheel DIR`.

View > **Copy viewport image** and the empty-space context menu copy the
rendered viewport to the clipboard. View > **Save viewport image...** and the
Files panel's screenshot button open the same PNG picker. Notices report the
result and include the destination for a save. Cancelling the picker closes it
quietly. The image actions run entirely in the desktop and leave History
unchanged. The native gate is `--verify-viewport-image DIR`.

With no button held, the element under the pointer is drawn in the hover token
and named in a tooltip after 400 ms, for example "edge 7 - boundary - copy 2".
Hover runs the same `pickAt` as a click, at most once per painted frame, and is
off while dragging, in Author and Design, and without a snapshot. `pickAt`
forms its matrices once per call; the route measures its median on the
98304-facet fixture against the 8 ms budget (`--verify-model-tree`).

Control help (D-258 Task 7, `help/helpfilter.cpp`, `help/helpcard.cpp`): an
application event filter installed by `Shell` resolves a widget to a catalog
entry by object name, then by its QAction's id (`action_<id>` menu items,
ribbon default actions, `navigationId`), preferring the current workspace's
entry when two share an object name. Buttons, fields, spin boxes, combo boxes
and sliders with an entry show its name on hover. A disabled control keeps
its own tooltip with the engine's reason. Hold the right mouse button for
800 ms to open the help card as a blue ring fills. Releasing early or moving
off the control cancels the hold. F1 opens the card for the focused widget or its nearest
described parent, or for the highlighted menu item; the Editor's text keeps its
own F1. Right click on such a control adds "Help on this control" (a line edit
keeps its standard menu); the viewport and Model tree menus add it through
`HelpFilter::addHelpItem`. The card is a frameless child of the control's
window, placed with the coach's `Tutorial::placeCard` beside the control,
fades (and slides in Full) by Interface motion, and has Open manual, Copy
command, Report broken (shown once Task 10 connects it) and Ask agent (opens
the Agent dock's Chat tab with the control attached, Task 14). The gate is `--verify-control-help`: name-only hover, charging and canceling a right-button hold, F1 and Escape, the context menu item, card contents and placement, footer callbacks and Interface motion at normal scale, 150% and 200%.

## FM4 containers and multiple fluids

Design > Fluid > Fill tank creates a liquid matching the tank interior, using
a fill height or fraction strictly below the rim. Placement and dimensions
follow the chosen tank. Plates serve as baffle walls where liquid faces touch
them exactly. Fully wetted corners contribute fixed content, wetting and
gravity integrals; a moving contact line reaching a wall corner is refused.
Fill tank also fills a 360 degree Revolve wall of an open profile, such as a
vessel made by Convert body (FIX-012). The liquid is a Revolve feature on the
wall's sketch (`fill_of`, `fill_height`, `fill_fraction`) whose profile is
the wall's chain from its bottom on the axis up to the fill height, closed by
the free surface and the axis, so every wetted face lies on a wall face.
Torus faces (knuckles) are wetted through their profile with the Level-set
representation. Seam integrals of revolved faces run along the patch curve
with the patch orientation.

Exactly coincident fluid faces share one mesh, with opposite body orientations.
A strictly nested fluid forms an inner boundary of its enclosing body. Set the
pair's positive interface tension in Fluid. Intersecting and partially
coincident faces are refused; no Boolean trimming is performed.

For a selected Gas feature, choose Fixed volume or Ideal gas and enter ambient
pressure in the displayed units. Ideal gas emits the manual's PRESSURE header
and a body pressure declaration without a target volume. Each gas has its own
gravity field and Bond parameter. Generate, Preview, Apply and Solve use the
existing Study workflow. `--verify-fluid-multiphase DIR` runs the numerical
container, bubble, double-bubble and three-phase wall checks with real graphics.
Container solve programs explicitly turn conjugate gradients off before their
refinement schedule, including when a previous engine session enabled it.

## FM5 sketches and sweeps

In Design > Sketch, choose XY, XZ, YZ and an offset expression, or pick a
planar feature face, then New sketch. The local camera turns normal to the
plane. Rectangle adds four connected lines with horizontal/vertical constraints.
Line, centre/start/end Arc (counterclockwise), Circle and Polyline snap to
points and midpoints within 8 pixels, then to the 0.1 design-unit grid.
Click the first polyline point again to close it. Construction geometry is
excluded from profiles and can provide a revolve axis.

Choose Select and a constraint/dimension kind, then click its references in
order (the displayed point/entity IDs can also be entered). Distances use point
pairs, H/V use a line, radius/diameter use a circle or arc, and angle uses two
lines in degrees. Dimensions accept design parameter expressions. Fixed records
the selected point's position unless an explicit `x,y` is entered. Tangent uses
`+` or `-` for a line's signed side, and `external` or `internal` for two circles.
All edits use Design Undo. White means fully constrained; blue shows remaining
freedoms and highlights free points; red means conflicting. Constraint IDs and
status appear in Properties. Select a constraint in the list to delete it.

Finish sketch, select a closed profile, then Create > Extrude or Revolve.
Accepting a feature keeps the preview camera, including the first feature.
Extrude has a distance expression and a symmetric option. Revolve has an axis
line and an angle in (0,360], with planar end caps for partial angles. Choose a
global X, Y, or Z axis, a source-sketch line, or a named construction axis
from the Axis dropdown. A global axis passes through the design origin and
must lie in the sketch plane. Use
Pick in view to click a source-sketch line in the viewport. The selected sketch
line is highlighted. Properties describes lines by geometry.
With Move or Rotate open, gizmo drags update the dialog fields and preview;
OK commits once, Cancel discards them. Extrude, Revolve and primitive dialogs
provide their own dimension arrows; drag an arrowhead to update the field and preview.
Mirror skips the axis and geometry lying entirely on it. Escape cancels a spline
gesture whose commit fails. Inner
loops become holes. Open, branching and intersecting profiles are refused.
Planar, cylindrical, conical and spherical faces retain exact surface parameters;
other revolved arcs form torus faces, which cannot be wetted. Place on face and
the existing Generate/Preview/Apply/Solve workflow also work with sweeps.
`--verify-sketch DIR` exercises drawing, constraint status and colours, an
extruded drop relaxing on a plate, and a revolved liquid ring in a tank.
Existing FM3 declared-line sketches migrate to typed entities and Fixed point
constraints on load, keeping coordinate parameter expressions (D-166).

Design > Results > Update report explicitly runs `fluid_report()` through
History on the applied design. Tables show published volume, target, pressure,
energy, wetted area and contact length, plus measured contact angles and height
from the report, in display units. Planar normal forces use pressure-area minus
the contact-line tension contribution, with the published hydrostatic area
moment under gravity (D-168); curved walls use virtual work. The signed force
points out of the liquid into the wall, so a pulling bridge force is negative.
A newer revision of the same applied model clears its current report.
Switching designs keeps the previous report as a read-only historical report:
an amber banner names its source, time and units, and its values keep those
units. Dismiss removes it from view; Apply the new design before requesting
its report. CSV exports begin with `# ` provenance lines naming the report
source, followed by exact table values and units. Consumers should skip those
comment lines before reading the CSV header. **Copy value** copies the exact
engine text from a Results cell; compact displays keep it in the tooltip too.
Explicit contact-vertex and guard-count readings warn about running off a wall
or a free surface held by a guard without wetting it. No report runs on refresh.

Closed bodies with exclusive facets also report their x/y/z centroids from
engine-evaluated first moments (D-191). Shared interfaces and open wetted or
pinned boundaries show an unavailable centroid with a reason. An exact closed
container reports the volume and centroid of its ambient complement, subtracting
only its member bodies; the gas-bubble case is labelled "Liquid in <container>".
Missing or stale member values leave the corresponding result unavailable.
Obstacle volume is ignored, with a labelled flat-plate estimate in active units;
overlap and rounded-edge corrections are excluded. These rows follow into CSV.

Obstacle studies generate adaptive refinement and crossing-check procedures
(D-192). Deep crossing parents are protected before refinement, and the facet
budget limits added triangles. Update report shows the crossing count and
deepest penetration; a positive count is an error and is retained in CSV.
Configured sweeps generate `fluid_sweep`, callable through the console or
Program. It changes fill or a declared runtime parameter gradually, reports
phase centroids, and restores saved gravity loads after each push. Push labels
name acceleration directions. Connected coplanar obstacles with unequal
thickness, overlapping interiors, and runtime fixed-face gravity corrections
are refused. Study > Sweep configures a body, fill fraction or declared runtime
parameter, range, acceleration pushes and relaxation limits in one Design Undo
entry. Generate and Apply that design, then Run sweep. Run requires matching
applied provenance and sends the visible `fluid_sweep()` command through History;
Stop requests safe cancellation. Fill sets the selected body's target to
`(1-fill)*containerVolume`; obstacle volume is ignored. The unpushed continuation
is always included, followed by checked pushes. Axis pushes follow the selected
container's placed axis.

Results > Sweep collects complete engine output lines as they arrive, with a
table, seven plot columns and CSV export. Numbers retain engine model length,
volume and energy units (not SI display conversions). Each start has a marker
series; a shaded band shows the observed min-max range at each swept value.
Crossing rows are red with a refine/reduce-step banner. Export retains all rows,
including crossing counts; stopped runs retain partial rows. A new run clears
the preceding run. The iteration count and a finished sweep do not certify
convergence or accept the still-incomplete P11 tank physics gates.

For coarse closed starts, an explicit Sphere `dims.seed_mesh` value of `cube`
generates a cube with the body's target volume and feature rotation (D-193).
The Sphere drawing is an initial-shape proxy; clearance checks use the emitted
cube. This mode supports one exclusive linear volume body with film-separated
walls. Other compositions are refused. An obstacle sketch can select multiple
disconnected closed line profiles with `dims.profile_indices`, for example
`0,1`; absence retains the single `profile_index` behavior. Connected coplanar
copies of equal thickness share one physical distance constraint, avoiding
duplicate active constraints at their seams while retaining copy metadata.
Propellant-tank studies remain experimental: the reference physics gate fails
the fixed containment, energy and centroid checks ([PT2 evidence](../planning/fluid/validation/PT2.txt)).

Mark a wall's Variable wall offset in Properties, then Generate and Apply to
enable Results > Virtual work. It moves the wall by +/-1e-4 model units,
recalculates and restores; vertices are re-projected. Fixed-volume pressure
work is subtracted from the perturbed energies (D-167). Planar offsets point
out of the liquid into the wall; curved offsets follow the wall axis.
Check stability explicitly runs eigenprobe -1e-6 and ritz(-1e-3,5), showing the
negative count and five Ritz values. Solve first to establish body pressures.
Both actions are unavailable while the engine runs and are recorded in History.

`--verify-fluid-results DIR` exercises the production report, physical-unit
CSV, pendant/inclined force balances, bridge virtual work and stability gates.
Fluid stability runs in any session, `-p` included: threaded and unthreaded
probes now agree on the bridge, catenoid and tube, so the old refusal (D-170)
is lifted (D-243). With a gap energy and rigid-mode pins, the probe relaxes
briefly with the gap off; the surface is saved first and put back exactly
afterwards. It never restarts or solves automatically.

For a Drop on a finite circular Tube wall, the generator integrates the
wetted area, body volume and uniform gravity through the radial closure
between each straight contact edge and the cylinder. See the [Place fluid
guide](user-guide.html#place-fluid) for the load and end-clearance assumptions.

Place fluid also accepts a free seed from a convex, straight-edged Ghost
extrusion. It preserves the source pose, scales to the specified volume and
checks initial clearance in the selected closed convex vessel or finite
circular Tube. See the [Place fluid guide](user-guide.html#place-fluid).

## Constraint surfaces

For `fe/vanetank.fe`, use **View > Constraint surfaces...** or the **Constraint
surfaces** layers button in the bottom 3D viewport tray. A model shows its
constraints when it loads (D-299); **Preferences > Viewport > Show constraint
surfaces** turns that off from the next engine start, and **Show constraint
surfaces** in the panel hides them for this model. The
engine samples the tank wall and both vanes. **Automatic** clipping cuts the
surfaces at every one-sided constraint that the whole mesh satisfies; choose
one constraint or None instead if that hides a part you want. The initial cube is the bubble seed.
Run the model's `gomesh` preparation in the console to evolve that seed.

Each constraint has independent visibility. Opacity, translucent fill,
wireframe, the sampling box and constraint-contact highlighting help inspect
the bubble inside the tank. These appearance controls are local. Use the
existing Section controls to cut the picture. Refresh after changing formulas
or changing the resolution or the sampling box; a new clip choice or a newly
ticked constraint samples by itself. Constraints that share one surface are
drawn once and marked "same surface as". A constraint whose formula reads mesh
elements has no surface and is marked "cannot be drawn". Scalar parameter edits invalidate
the cache; evolution reuses samples. Use manual bounds if automatic bounds
miss a wall. Oversized previews retry at a lower resolution to keep every
surface complete. If the minimum resolution still exceeds the limit, no
partial walls are drawn; select fewer constraints and Refresh.

`fe/vanetank-zero-thickness.fe` supplies explicit display patches and initial
selection: one tank wall and both zero-thickness vane planes. The axial
strips and dome caps are clipped to the tank. Quadrant locks and opening
limits remain available individually but start unchecked. Their independent
zero sets describe auxiliary planes, not the finite vanes. The purple tank
outline is ordinary model geometry and remains visible with preview off.
Constraint fills also omit the model fill's depth bias. Reload
synchronizes Show with the new model.
The optional `gui_constraint_patches real[N][7]` array (N from 1 to 1024,
D-222) gives each patch's constraint number plus one and six bounds;
multiple disjoint boxes describe a surface's union. These authored bounds must be updated when its dimensions
change. No numerical facets or memberships are added.

These are approximate display surfaces with no selectable model identities.
They do not alter the model or establish convergence/contact correctness.
Preview supports 3D models without periodic/symmetry copies, nonidentity
view transforms or slice view. At most sixteen constraints are sampled.
Expand the tray with its chevron if its controls are collapsed. Both entry
points open and scroll to the same Constraint surfaces section of Display.
`--verify-constraint-surfaces DIR` tests both entry points, production controls, real pixels,
cache/refresh/reload and an independent CLI energy replay.

## Fluid templates (FM7)

File > New design from template... opens a chooser with fifteen templates
(the twelve of the fluid design, section 12, a spline tank, catenoid film and zero-thickness vane tank), each with a thumbnail drawn from the
evaluated features and a description. The templates are `.fe` design documents (empty user text, the generated
blocks and the embedded design block) in `gui/fluid/templates/`
(`fluid/templates.cpp` lists them; `loadTemplate` reads them through
`readDesignFile`, and a `.evfd` still loads); a chosen template
opens as a new unsaved design with a fresh ID, so Save As names it before
Apply. Dimensions are design parameters: Modify > Add parameter adds one, and
sketch points are Fixed to parameter expressions. Fluid > Remove fluid removes
an unused non-ambient fluid. The Study tab edits refinements, iterations per
stage, maximum convergence iterations and the convergence tolerance of the
generated schedule. The final convergence loop defaults to 2,000 iterations;
its separate limit accepts 1 through 1,000,000. Reaching the limit does not
certify convergence. MCP `set_study` exposes the same optional
`convergence_iterations` field; the default adds no document JSON key.

Study's **Solver** choice and `study.solver` (`newton` or `gradient`, D-284) in
design files and MCP `set_study` select how `fluid_solve` relaxes the surface.
`newton` uses the engine's `solve` at each level and at the end, falls back to
the gradient steps on `solve_status` 5, and sets `fluid_relax_converged` from
`solve_status`. A design without the field means `gradient` and generates the
same bytes as before; new designs write `newton`. It is refused together with the
three options below. Zero (vane) studies and sweeps keep their gradient relaxation.
The generated file needs an Evolver with the `solve` command.

Study's **Conjugate-gradient approach** checkbox and MCP `set_study`'s boolean `conjugate_gradient` field control the same optional setting.
Design files can also request `study.conjugate_gradient: true` for a
conjugate-gradient approach. It defaults to false and adds no JSON key when
disabled. Supported volume schedules switch back to plain gradient before the
final 40 steps and convergence loop; the tolerance and iteration limit stay
unchanged. The option does not certify equilibrium. Cylinder and box tank
contacts, film studies and the specialized Zero (vane) schedule refuse it.

Design files may request the experimental `study.hessian_interleave: true`
approach (D-232). It defaults to false, is omitted when disabled and cannot be
combined with `conjugate_gradient`. Support is limited to one fixed-volume
spherical gas feature and one spherical DomedTank wall (zero length, both dome
aspects 1), without an explicit nonspherical seed, other active geometry, a
variable wall offset or a sweep.
After the existing approach, it adds ten cycles of four plain-gradient steps
and one Hessian seek with maximum scale 1. The final 40 plain-gradient steps,
convergence tolerance and iteration limit stay unchanged. H1 has not been
scientifically qualified; this setting does not establish equilibrium. Study's
**Hessian interleaving (experimental)** checkbox and MCP `set_study`'s boolean
`hessian_interleave` field edit the same setting. Enabling either approach
while the other is enabled is refused; disable it first, or explicitly switch
both fields in one MCP operation. Undo restores the exact previous document.

Design files and MCP `set_study` may request experimental
`study.fixed_scale_window: true` (F1, D-233). It defaults off and is omitted
when false. It supports the same exact spherical gas/DomedTank geometry as
H1 and refuses either H1 or conjugate gradients. The original approach stays
unchanged. Before the final 40 plain-gradient steps it fixes the scale at
0.001; certification then requires a full rolling window of 11 engine
energies with max minus min at or below the existing tolerance, within the
existing final step cap. History and certificates reset before every solve.
The backend checks the complete history, count, span, flag and final fixed
scale/plain solver; missing or contradictory evidence cannot use the old
single-step fallback. F1 reserves `fluid_window_*` and
`fluid_relax_converged` parameter names. It is not scientifically qualified
and does not establish equilibrium. Study's **Fixed-scale window
(experimental)** checkbox edits the same setting through the shared document
dispatcher. Enabling it against either other solver option, or enabling
either against it, is refused without an Undo entry. Undo restores the exact
previous document. Default schedules and their JSON/generated bytes are unchanged.

The templates are authored by `--author-fluid-templates DIR`, which drives
the command model (`commandFields`/`applyCommand`), the `SketchController`
(tools, dimensions with parameter expressions) and the Properties, Fluid, Mesh
and Study controls, and saves each as `.fe`. It writes the files committed under `gui/fluid/templates/`
(D-172). Template 3 pins its inclined drop on a rim (D-163); template 10 keeps
its oil and water layers on the box tank's floor, clear of the walls, because a
free surface spanning a box tank meets the wall corners that v1 refuses.
Template 9 reproduces `fe/tankex.fe` (tank radius one capillary length, axis
+Y, floor loop radius sqrt(1/2) and wall loop height 1/2 in tank radii, volume
0.6, 45 degrees, gravity -Z, CONVEX on the tank). Its container Solve uses
plain gradients (D-165) and can stop at a higher-energy stationary state; the
tankex comparison continues with conjugate gradients (D-173).

`--verify-fluid-templates DIR` opens every template from the production
chooser, sets one refinement in the Study tab, saves, generates, passes the
disposable Preview, applies and solves each in a fresh real session, and
replays each generated file and `fluid_solve` in a fresh CLI (`-p1 -x`) to
1e-12 relative energy. It also runs template 9 and `fe/tankex.fe` from their
own files with one schedule to convergence and requires agreement within 0.5
percent, excluding the generator's constants. Generated parameter names stay
within the engine's 31-character symbol limit and circular wall loops are
tested as exact circles (D-171). The unit suite `fluidTemplates` checks that
every template loads, generates, validates and draws a thumbnail.

Template 15, **Zero-thickness vane tank**, is the dimensionless homework tank:
RD=1, L=1.2, dome aspect0.5, four zero vanes, window r=0.15 and z=[-0.6,0.95],
Gas annulus at liquid fill0.8, +Y Bo=0.3. W4 ring is the class start; W1–W4
are selected for fill0.8→0.2 step0.05, +X push with30 steps. Ring at high fill
can fail; W2 is a validated high-fill starting shape. Unresolved fills are
not advertised as solved. See [the click sequence](user-guide.html#fluid-zero-vanes).
`EVOLVER_AUTHOR_TEMPLATE=15` restricts `--author-fluid-templates DIR` to this
template, leaving the earlier fourteen files intact. Authoring uses production
Design controls and the sketch controller, never hand-written design JSON.
The `fluidTemplates` and `fluidZeroVaneEquivalence` units and real-window
`fluid-templates`, `tank-reference`, `fluid-vanes` routes cover its integration;
the frozen numerical acceptance is recorded separately under
`planning/gui/validation/zero-vanes-ZV3/`.
Seed sweeps own disposable engines and non-replayable History. Stop starts no
next seed; document edits cancel and mark results historical. Re-Apply after
changing sweep configuration before Run. Inactive Design tabs retain their
controls during progress updates and refresh when selected again, keeping
Stop completion responsive.
Sweep progress updates and completion retain the Report tab and its selection.
Only audited valid post-push members
at one fill/Bond form the liquid centroid range; partial/failed rows remain
visible and exportable. This does not establish every fill, vertical-push
coverage or mesh independence.

Distinct zero-vane profiles (D-225) can be assigned to coaxial Plate groups
whose copies tile uniformly spaced radial directions. Finite axial blades and
curved openings are supported as explicit polygon chords. Generate checks the
whole starting seam for intersection with vane material; reduce the starting
annulus or change its fill when that check fails. The authoring preview uses
the actual polygon; engine constraint display uses sampled box approximations.
Its display is an approximation, not a measurement. The original rectangular
template path is retained. The limits are16rays,48exposed segments per profile
and the existing1024display-patch budget. Closed zero-vane gas surfaces support
the orbital gradient with both coefficients and optional full tidal terms.
Refining the fluid mesh does not refine a polygonal vane's chord geometry.
The `--verify-vane-profiles` route covers production Generate/Apply, independent
engine/CLI replay and analytic contact/closed-gas gradient checks.

### Corrected homework tank starts (D-198, D-199)

The homework vanes meet on the axis: a straight radial strip of width 0.15
joins the bottom sector and top cap at right angles, continuing to z=0.95.
Use both `fe/vanetank.fe` (off-axis box start) and `fe/vanetank-ring.fe`
(centred ring start); each is a separate topology and physics history.
The ring's existing facet-budget/degeneracy failures remain unaccepted.
Constraint previews bracket engine-expression roots and locally subdivide
nonlinear junctions to avoid coarse connecting shoulders. They remain
approximate display surfaces with the existing triangle budget.

For explicit Sphere seeds, `seed_mesh=box` uses positive `seed_aspect`
(axial/transverse length). `seed_mesh=ring` uses `seed_outer` in design length
units and `seed_inner_ratio` in (0,1); height follows target volume. Origin
and rotation set placement. Clearance checks the emitted mesh. The existing
`seed_mesh=cube` policy remains available. These are explicit document
parameters; ordinary Sphere meshing is unchanged.

### P12: tank and obstacle Design controls

The headless MCP `design` toolset provides `design_new`, `design_open`,
`design_get`, `design_edit` and `design_save`. Template names are file stems
such as `15-zero-vane-tank`. Open/save use `.fe` files with an embedded design;
save also writes the generated datafile. Paths follow the project roots and
replacing a file requires `overwrite: true`. Edits are atomic document edits;
they do not apply a model to the engine. `evolver://guide/design` describes
these tools, and `design_get` returns expressions and generator diagnostics.
`design_generate` writes a generated file (default `designs/<name>.generated.fe`);
replacing it requires `overwrite: true`. `design_apply` validates in a separate
sandboxed engine within the engine budget before loading the same source into
the session. `results_get` runs the generated report, returns column units and
source/build hashes, and links full-precision CSV and its state sidecar. It
requires the applied design and model generation to match; `precision: full`
returns decimal strings. Applying loads a model; solving is a separate action.
With the `jobs` toolset, `design_solve` runs the applied `fluid_solve` command
or a named applied command/zero-argument procedure in an owned worker loaded
from the applied source and current published parameters. The parent session
stays available. It returns a job ID after
an initial wait (default 15 seconds, at most 20). Use `job_wait` for bounded
waits, `job_status` for boundary progress, `job_result` for results and files,
and `job_cancel` to stop. A nonresponsive owned engine is retired after the
existing cancellation deadline; open a new session to continue. Job hours are
counted cumulatively with a monotonic clock and exhaustion requires confirmation.
Runs retain `model.fe`, exact `run.cmd`, `transcript.txt`, full-precision
`results.json` and `status.json` under `runs/<id>/`, with an RFC 4180 ledger.
Successful runs can be reused with `cached: true` when source, parameters,
engine build, schedule and catalog match and artifact hashes remain intact.
Custom user text disables reuse. Results distinguish unknown convergence and
unperformed CLI replay; command completion does not establish either.

DESIGN > CREATE > Create domed tank opens the shared preview dialog with
radius 1, cylinder length 1.2, bottom/top aspects 0.5 and wall thickness 0.05.
It creates a Wall with one Design Undo entry. History reopens its dimensions.
Select a Plate or a finished closed sketch, then DESIGN > ASSIGN > Obstacle.
Properties provides Half thickness, Copies (1-36) and Copy axis; construction
axes are listed by name. Axis choices store the selected point/direction.
Copies draw as translucent orange mid-surfaces; they are display geometry.
Invalid/open/self-crossing profiles retain the generator's Properties diagnostics.
Every committed property edit uses Design Undo. The engine generation limit
of 20 obstacle copies still applies, so larger designs receive its refusal.
P11 tank physics is incomplete and deferred by user instruction (D-200).

DESIGN > SHAPE > Configure tank (`design.configure_tank`, SE-FIT D1) edits a
domed tank, a ring baffle and a gas start in one Properties form. The model is
`gui/fluid/tankfamily.{h,cpp}` (no widgets) and the form is
`tankfamilypanel.cpp`. It writes ordinary features: a DomedTank Wall, a Ring
with the Obstacle role (exact distance, `ringOpening`/`ringOuter` in
`PlateObstacle`) and a gas Sphere; the dims `baffle_of`, `start_of`, `start` and
`axial_offset` link them. A flat end is aspect 0. Window route:
`--verify-tank-family DIR`; unit suites `tankFamilyRing` and `tankFamilyModel`.

DESIGN > INSERT > Import planar cavity (`design.import_cavity`, SE-FIT D2) reads
a closed convex shell as one plane Patch Wall per coplanar facet group. The model
is `gui/cad/planarcavity.{h,cpp}` (no widgets; checks run in the order scale,
manifold, closed, normals, convex, planes) and the form is
`planarcavitypanel.cpp`. The dim `cavity` groups the walls, and each FeatureLink
names the hidden reference, the group and its fingerprint. The generator writes one
inward constraint per wall (`planes` in the containment). Window route:
`--verify-planar-cavity DIR`; unit suites `planarCavityGroups`,
`planarCavityRefusals` and `planarCavityStudy`.

`sweep_run` accepts a full design JSON object or a session and expands named
document parameters by `values`, `linspace: [a,b,n]`, or decimal-exponent
`logspace: [a,b,n]`, using grid or equal-length zip. Warm sweeps require runtime
parameters and retain one owned engine in point order; cold sweeps regenerate
per point and close each worker. Catalog 1.68 runs cold points at the same time, and the
two traces of a warm sweep side by side; a warm trace itself stays in order. `parallel`
is the most cases to run at once. Without it the sweep uses every free engine but one,
because Apply validates each case in a second engine for a moment. `parallel_actual` in
`spec.json`, `sweep.json` and the job result records the number used. Rows stay in case
order. With `on_failure: stop`, a failure starts no new case, and cases already
running finish and are kept; with `skip` the others go on. Stop ends every running case.
More than one failure adds `errors` and `pending_failures` to the record. Engine time is charged per
engine, so a parallel sweep saves waiting time, not job hours. Each point has run evidence, and the
container links `sweep.csv` and `sweep.json`, including units, spec and provenance.
Before worker acquisition, `spec.json` freezes the resolved design, user text
and sweep options. Each point's `reservation.json` records its sweep and
attempt IDs, exact parameter strings, design and command hashes, spec hash
and any warm predecessor. Dispatch and acceptance check the stored spec,
reservation, model and replay commands. A mismatch stops the grid.
Catalog 1.60 (SE-FIT B3) adds `on_failure` and `traces`. `stop` remains the default.
`skip` keeps the failed row, its failure record and its hashed transcript, blocks the
later cases of the same warm trace and runs the rest. `traces: both` adds an independent
reverse chain. `cold_branch_start` restarts a failed or blocked point as a new sweep that
records its `parent`; the original files stay unchanged. Lost storage, changed evidence,
an exhausted budget and Stop always end the sweep.
Catalog 1.63 (SE-FIT C1) adds `mesh_target_check`. It relaxes the current mesh, then tests
the longest free edge or the free vertex count against one target, with a facet cap as a
budget. Actual, requested and cap are separate fields. It never refines.
Catalog 1.64 (SE-FIT C2) adds `mesh_cleanup`. It trials edge collapse and swap on short edges
and poor triangles from a saved checkpoint, and reloads and verifies the checkpoint when a
trial does not improve the counts within the volume and constraint tolerances.
Catalog 1.65 (SE-FIT C3) adds `mesh_loop`. It relaxes, measures, cleans or refines the mesh once
and relaxes again, within limits on cycles, steps, facets and cleanups. It is complete only when
the energy and mesh tests both pass on the same final state.
Catalog 1.66 (SE-FIT C4) adds `point_classify`. It saves a converged state and runs the Stability
page's Classify check on that copy in a private engine, so the session keeps its state and Stop only
closes the copy. `classification.json` keeps inertia and modes apart from the energy and never judges
a crossing. `saddle_escape_start` follows a recorded saddle's negative mode in a new session, only
when it is called. A label needs every requested Newton step and mode, disjoint counts and the starting
energy back after the restore. No phase starts after `timeout_s` (cause `time_budget`). A record that
can't be saved is an error (cause `record`) with `record_error`, and `recovery` names the saved state.
Catalog 1.67 (SE-FIT C5) adds `mesh_distribution`. It counts free-edge lengths or free-facet areas of
the current state in fixed bins, with outliers, statistics, stage label and revision, and changes
nothing. Pass `bin_edges` from an earlier result to compare. The engine's own `histogram` takes new
bins from each call's smallest and largest value.
Catalog 1.62 (SE-FIT B5): `job_status`, `job_wait` and `job_result` add `stage`, `elapsed_s`
and `last_progress_s` (seconds since a new stage, step or engine output). `remaining_s` is
an estimate from the mean time of finished units. It appears only for case queues and
`sweep_run`, whose length is known. `total` is 0, and is left out of progress notifications,
when the number of steps is unknown: an attempt cap is never sent as a total. A queue row's
`last_attempt` keeps the outcome of its latest attempt, so a stopped case stays `cancelled`.
Catalog 1.61 (SE-FIT B4) adds saved case queues. `case_queue_create` approves an ordered
list of `{file, commands, label, after, time_s}` cases and writes `runs/<queue>/queue.json`
once, with the SHA-256 of each datafile, include and command and of the engine. A case
without `file` continues from the saved final state of its `after` case. `case_queue_check`
compares every input again and starts nothing. `case_queue_run` starts or resumes: it runs
only matching cases, holds changed ones with their dependents, and refuses when less time
remains than the ready cases reserve. Includes are read from the datafile's folder, then
`EVOLVERPATH`, and copied into the run's `model.fe`, so `replay_cli` works on each result.
Datafiles that read other files or start programs are refused, as are commands that also
write files. `attempt-<case>-<n>.json` reserves each run and `case-<case>.json` is its
write-once result. A stopped or interrupted case can resume; a failed case needs a new
queue. After a killed host, use `--recover-run` first (D-228). Study: Mode, Case queue.
Catalog 1.56 adds the optional `datafile_sha256` result to `design_apply`.
Apply checks the generated file again after loading. Before solve,
`dispatch.json` binds that digest to the reservation, engine build, schedule,
current step and full command history. Warm points also check the previous
accepted point's dispatch, reservation, model, commands, results and status.
`sweep.json` records the expected dispatch hash even if its write fails.
`inputs_verified` reports the publication check on these files. External
dependencies remain unverified. Retry is off by default.
Point progress names prepare, apply, solve, report, query and cleanup.
Stage transitions and transcript growth count as activity. The watch reads
file size every 40 ms without sending engine commands. Silence limits
are 300 seconds for prepare and apply, 120 for report, query and cleanup,
and 600 for solve (override with positive sweep option `silence_s`).
Project time includes previous runs and concurrent jobs. Each attempt
charges preparation through cleanup once. Each running sweep holds 0.5 s
for shutdown, including during restart. A launch requires more than 0.5 s
beyond those reserves. A worker still closing at the reserve boundary can
be terminated. These margins do not cap actual recorded elapsed time. The sweep container adds zero.
Activity cannot extend the remaining budget. A project deadline reports
`hard_deadline` and requests budget confirmation. An earlier user Stop
retains `stopped` even if cleanup exhausts the budget.
Inspect each `sweep.json` row for `stage_log`,
`last_activity_s` before cleanup, `elapsed_s` including cleanup and
`watch_error`. Times are relative to point start.
Set `retry_once` only for cold sweeps. An exit or silence can trigger
one replacement after a one-second cancellable pause. Only verified
bundled sessile-drop inputs with supported numeric axes qualify. Check
`replaces` on the replacement row or `pending_failure` if restart was
refused. Both link to the first attempt and its charge.
Duplicate worker replies cannot publish another
row. Stop received before publication marks the active point cancelled and
prevents the next launch. A failed evidence write stops the sweep without
accepting the point.
DesignParameter has no units field, so parameter units are explicitly unspecified;
body maps carry full precision. Point limits require a user-approved budget change.

`export_data` writes UTF-8 CSVs under `data/tables/<name>-<table>.csv` with
`column [unit]` headings and JSON provenance sidecars. Choose a session or run,
and bodies, walls, moments, vertices or facets. `where` is a field/column equality
object. Packed IDs and engine decimals stay strings; null values become empty
CSV cells. Element scans page 200 at a time and warn at 200,000 scanned rows.
Moment quantities retain their raw `engine_quantity` units. Missing or truncated
physical tables are refused; use their linked full report CSV when oversized.
A table and its sidecar are replaced together or not at all. Tables written
before a failure or stop stay and are listed in `files`. Every reply carries the
job `id` and `state`; a stopped export returns an error with state `cancelled`.

Catalog 1.28 uses the engine's bounded numerical state profile for MCP state,
study, moment, topology, sweep and export reads (D-234). Source-assistance
metadata no longer crowds numerical tables out of those reads. `state_get`
reports optional `detail_profile: "numerical"` when the engine supports it.
No-model sessions and summary-only `state_get` fields retain ordinary reads.
An incomplete numerical reply is still refused; older engines retain their
existing state/refusal behavior. Reads preserve exact decimal strings and do
not run a solver step or change History. The ordinary GUI state keeps its
display and source metadata. This fixes state availability and does not qualify
an experimental solver schedule or repair an earlier failed research run.
Repeated numerical reads do not accumulate replies in the GUI event buffer;
ordinary event retention and its existing limits are unchanged.

Exporting stored-run elements replays frozen source/commands in a budgeted owned
worker, checks the build and energy at 1e-12, and then reads element pages.
Long exports return a job after a 15-second wait; `job_wait` returns files/counts.
Existing CSVs or sidecars require `overwrite: true`.

Use `replay_cli {run}` for an owned recorded run. The server runs the configured `--cli` directly, freezes hashed source/commands, and records `pass`, `fail <relative>` or `error <text>` in status and the ledger. CLI workers share the engine/process and job-hour budgets; interrupted replay requires context rather than resetting elapsed time.

Warm-fallback existence records freeze the accepted starting mesh and retain
the cold attempt as hashed artifacts. Replay checks those hashes and isolates
literal dump/redirection destinations in its own folder, preserving the
original run files. The executed `replay.cmd` and output-path map remain with
the replay evidence. Verbose transcripts stream to disk within the project
budget; energy comparison still uses the final stdout marker at `1e-12`.

The optional design `acceleration` block now emits gravity-gradient energy on free volumetric surfaces, with hydrostatic/published coefficients and radial/full tidal terms. Explicit gradient disables uniform gravity; both enables it. Existing default designs retain their generated content. Plane wetted walls include contact-line gradient energy; plane pinned closures and fixed corners include design-field energy constants. Cylinder, sphere, cone and profile walls include gradient contact-line fields; DomedTank sphere/capsule designs generate with the field enabled. Gradient BoxTank side integrals follow moving contact heights (D-218); fixed closure constants still use the design field. Curved integrals require contact-line refinement, as with uniform gravity. Result provenance labels the design orbit inputs and current engine-published coefficient/tidal setting (including custom or unknown), catalog1.10.0.

The real-window `--verify-fluid-gg DIR` route checks sphere quadrature, exact wall parity and the slot meniscus law with fresh CLI replays. All four wall cases and both slot coefficients pass the fixed gates; see `planning/agent/validation/checkpoint-B/checks.txt`.

MCP catalog 1.11 adds the `physics` helpers `acceleration_compute`,
`scales_compute` and `oracle_solve`. These return labelled analytic references,
units and assumptions. Orbit/scale inputs use SI; cap/tube oracles use model
units with unit tension. The gradient Bond reference is
`3*rho*omega^2*length^3/(4*sigma)`; the uniform-equivalent Bond at that distance
is four times this value. `design_edit` accepts `set_acceleration` with all
document fields in snake_case; scalar and vector components retain expressions.

MCP catalog 1.12 adds `topology_get {session, gas?, voxels?}`. It reads
authoritative element pages of a matching applied design and classifies gas
wall contact, azimuthal coverage and liquid connectivity. Voxel region volumes
and drain reachability are labelled advisory, with model units, resolution and
contact tolerance. Convergence is not inferred. The assumed drain is on the
tank axis one voxel inside the low end; the document has no drain field.
Supported analytic containers and zero-thickness vanes use the applied study's
descriptors. Unsupported geometry and stale sources are refused. See
`evolver://guide/topology` for limits.
Lists over 200 regions go to a new, budget-checked full-precision JSON file;
the inline result retains the count and a resource link.

Study > Limit search runs the same signed Bond job as `limit_search_find`.
With Parameter set to Gas volume (`parameter: "gas_volume"`, SE-FIT A2) it searches
the volume of one fixed-volume gas sphere in L0^3. Each probe regenerates the
sphere, and the engine must report the generated target and meet it within 1e-8.
With Parameter set to Runtime parameter (`parameter: "runtime_parameter"`) it
varies one design parameter marked runtime. `runtime: {name, unit, domain}`
declares its model unit and legal range, both frozen in the spec; each probe
regenerates the design and the solved engine must still hold the exact value.
`check-runtime.py` runs that search with real workers.
A family always searches signed Bo. `check-volume.py` in
`planning/gui/validation/se-fit-1a` runs both senses with real private workers and
replays the bracket runs in a separate CLI.
Each settled probe records its own elapsed time, including failures and Stop.
The parent adds zero engine hours. D-228 recovery still applies after a host crash.
Retry once from verified input is off by default. Check it to allow a verified replacement.
Copy as JSON (the job specification) and Run search stay pinned at the Study dock foot.
`limit_family_find` (SE-FIT A5) repeats the search over gravity
orientation angles, one window at a time, and writes `family.json` and `family.csv`;
a case that cannot run stays a gap with its reason. `on_failure` (SE-FIT B3) is `skip`
by default: the next case on that trace starts cold on a new branch and names the gap.
`stop` ends the family there. `cold_branch_start` with the family ID and a gap's case key
(Study: New cold branch) reruns that gap and the unfinished cases after it as a new
family that records its `parent`. `family-request.json` holds the arguments it needs. The CSV event column names the
observed extreme, sense, plane and tolerance, and the plot shows the same text.
In `family.json`, the predicted decision records the qualified case key in
`source_case` even if the search later falls back to a cold window.
Done rows carry the accepted lower run's span on the search axis; optional
`span_absolute`, `span_relative` and `span_floor` flag span changes between
consecutive cases on a trace (SE-FIT A3), and a gap or new branch breaks the comparison.
During a search the central table shows active and completed attempts. The view heads it with the event, the supported interval graphic and Open folder and Copy as JSON actions;
the dock shows labelled Search in progress and Selected probe rows.
The interval uses accepted measurements from the job. Select a recorded
attempt to check its worker log against the row's SHA-256. Successful
rows carry `transcript_sha256` for `transcript.txt`. The viewer displays
at most the final 64 KiB after checking all bytes.
Live status lists each active attempt, its stage, elapsed time, deadline and
time since activity. Adaptive jobs use an unknown total. Each probe row in
`limit-search.json` records stage transitions in seconds from attempt start.
When a failed worker has a transcript, its run keeps a snapshot in
`attempt-log.txt` and the probe row records its SHA-256. Failure to save
that snapshot or `failure.json` prevents retry. A replacement earns
`retry_verified` only after loading and checking its engine build, model
and command bytes against the first attempt.
In Results, Worker log verifies the selected row's entire transcript or
failed-attempt log on each click, including after a history reload. The
read-only preview shows the last 64 KiB. Rows without a recorded log hash
leave the action disabled.

Each newly published probe includes the private worker's post-measurement
`solved.dmp`. Its SHA-256 is recorded in probe provenance and checked on
reload. Earlier searches without this field remain readable with View dump
disabled. View input and View dump hash the entire selected artifact and
show the first 256 KiB of that same snapshot as read-only text.
The Results interval shows both signed Bo endpoints and marks the selected bound.
The centre tabs are Endpoints, All probes, Attempts and Worker log. Endpoints filters the table by the two linked run IDs.
All probes shows one row per probe (its accepted attempt). Attempts shows every attempt: a replacement adds a row
with its own run and log under the same probe ID. Worker log shows the verified last 64 KiB of the selected attempt's log. Verified reload retains the selected run and tab.
The compact endpoint view compares the recorded interval width with the
saved target. Selecting a row updates energy and solver convergence below
the table. Mesh resolution and Hessian stability remain untested.
With Results docked, Tab from Return to viewport reaches the probe filter,
then the grid, evidence buttons, Run folder and reload. Use Left/Right on
the filter and Up/Down in the grid.
The Results dock groups the selected run as labelled facts: the endpoint
(lower, upper or probe) with its run ID, attempt, cold independent start, Bo,
event side, extreme and distance to plane; Solver evidence (energy test, energy,
mesh target, Hessian); and Retained files (View input, View dump, Worker log,
Run folder). Extreme and distance show one decimal finer than the event
tolerance; hover for the recorded value (CSV keeps the recorded value). The
dock omits the outcome lines while the centre report shows them.
Below the endpoint table, a qualified crossing shows a green interpretation note
(a crossing does not establish a loss of stability) and a Search history line:
accepted probes, worker exits and successful retries, with a link that selects
the first attempt of a retried probe.
The centre report heading is one line (the outcome; hover for the recorded
interval) with Open folder (private search folder) and Export CSV (one row per
recorded attempt: search, attempt, probe, signed Bo, extreme, side, solver
convergence, Hessian, run ID).
While the centre report is open, the dock hides the ordinary Results table
and controls and starts at the selected-run facts; Return to viewport and,
with more than one recorded search, the Search history chooser move into the
report header. Return to viewport restores them to the dock.
Search history lists recorded searches in this window, newest first. Switching
reports verifies the saved JSON and linked model and command hashes. A changed
design marks the report historical.
When the prediction links to an earlier qualified case on this trace, Study shows its angle beside the selected case details, even after cold fallback. Older records without a link omit the source angle. When the selected angle has one qualified case per direction for the same geometry, Study shows both branch names and exact intervals. Study marks the selected direction with `>`. When the selected row ends a flagged segment, Study shows the recorded span change and flag type below the opposite run IDs. The verdict shows the opposite direction, its table row (counting from 1) and its recorded status (done). Other lower and Other upper show that row's endpoint run IDs, or unavailable for missing IDs. The log buttons still open logs for the selected row. Touching intervals count as overlap. The family warning can refer to a different angle. Initial sides (low/high) shows the classifications at the predicted lower and upper bounds before widening or cold fallback. Study omits this line when it cannot verify both probes against the saved search and its frozen spec. Ticks show scheduled angles in degrees. Closely spaced labels are omitted. For a failed or unresolved case with saved failed attempts, choose a failure below the case JSON to see its run ID and SHA-256 checked worker log. Changing rows clears the preview. For a qualified case, choose Lower log or Upper log below the case JSON to inspect the recorded worker transcript. From the case JSON, tab through Lower log and Upper log. Press Space on either button to open the preview, then tab past Upper log to read it. The preview verifies SHA-256 and shows up to the last 64 KiB. If multiple attempts reference the same run, the preview checks them until one verifies. Changing cases clears it. Single-search Results stay unchanged. After two recorded families, use Family history in Compare traces to switch between results from this session, newest first. Switching closes the preview and selects the first case. Preview CSV shows both directions and unresolved cases. When the preview opens, the table scrolls as needed to keep the selected case visible. Export CSV saves the complete recorded family. Both controls are disabled when the recording is unavailable. Compare traces warns when qualified forward and reverse intervals for the same geometry and angle do not overlap. Gaps are excluded. At a gap, Study shows the opposite direction, row number and recorded status when the match is unique. It gives no interval verdict. Select the later case in schedule order on a dashed segment to see the span change, flags, angles, bounds and run IDs for both cases below the plot. Select a case that fell back to a cold search to see its search window and reason below the plot. An unresolved case still appears as a gap. Select either direction at that angle to see which trace has a gap below the plot. When any case fails, Reason appears beside Trace for both directions. In Study family, toggle **Compare traces** to switch between the central results view and the viewport. The table pairs each bound with its run ID. Study pairs each dimensionless Bo bound with its run ID above the selected JSON. Gaps show the case status instead. The plot shows interval midpoints and bounds with circles for forward cases and amber squares for reverse cases. A muted vertical line marks the selected angle across both traces. The ring identifies the selected case. The Flagged span key shows the dashed line used for a flagged change on either trace. Left and Right select scheduled rows and their JSON evidence. The table keeps the selected row visible when the flagged pair appears.

Search: Study family (screen 04) sets up a `limit_family_find` job: orientations,
traces, prediction, span-change thresholds and total time, with a preview of
searches, cold starts or the refusal reason from the tool's own validation and
budget check. Enter numbers alone in the span and time fields. Each field
displays its unit separately. Copy as JSON gives the arguments. Run family starts the job in
private engines once the preview is ready, Stop cancels it, and the status line
reports the family state and qualified cases. The read-only results table
keeps separate rows for each trace, including unresolved cases. Select a row
to inspect its full JSON record below the table
([Study family](user-guide.html#limit-family)). The plot marks the midpoint of
each signed Bo interval and breaks the trace at missing bounds.
The extreme is the model-frame minimum or maximum over the corner vertices of
every facet that bounds the chosen body, including contact-line vertices on
walls. Wetted wall faces are not meshed and do not count. Only linear
three-dimensional soapfilm models without torus or symmetry are measured.

See the [Limit search guide](user-guide.html#limit-search) for event tolerances,
worker limits and linked evidence. The native `--verify-limit-search` route
uses a private dimensionless tank fixture. Its existing combined acceleration
field needs scientific review before any physical interpretation.
For the Screen 02 fault check, set `EVOLVER_VERIFY_LIMIT_RETRY=1` in the
test process only and run the same route with fresh output. This variant
terminates the single private worker during p03.a1, inspects both rows
during p04.a1 and presses Stop. Leave the variable unset for the complete
crossing, history and orbit checks.

Use fresh output directories and process-local variables for these variants.

- `EVOLVER_VERIFY_LIMIT_SETUP=1` checks axis changes, invalid ranges,
  worker limits, suppressed gas, the gas volume and runtime parameters and Undo without
  launching a search.
- `EVOLVER_VERIFY_LIMIT_SETUP=2` runs one coarse gas volume search from the
  form to Results and CSV; `=3` does the same for a runtime parameter.
- `EVOLVER_VERIFY_LIMIT_RETRY=finish` injects the same p03 exit and lets
  the replacement search finish. Run `audit-limit.py --finished-retry ROUTE`
  and `replay-g2.py PRIVATE_WORK_DIR ROUTE` from
  `planning/gui/validation/se-fit-1a` with absolute paths. Use only trusted
  local output. Replay executes the saved model and commands.
- Keep `EVOLVER_VERIFY_LIMIT_RETRY=finish` and set
  `EVOLVER_VERIFY_LIMIT_RECORD` to the absolute path of that search's
  `limit-search.json` and `EVOLVER_VERIFY_LIMIT_SHA256` to its lowercase
  SHA-256. Run the route again to verify Results, both p03 logs and
  endpoint filtering after reload. Clear the variables after the check.

MCP catalog 1.13 adds `critical_fill_find` in the `jobs` toolset. Supply a
full design document, gas feature ID/name, event and a bracket strictly inside
`(0,1)`. Events are `severed`, `touches_wall`, `touches_feature` (an applied
planar obstacle/vane), and `centroid_shift` (distance from tank centroid).
Distances use model units. Probes set gas target to `(1-fill)*tank volume`,
run a generated named schedule, explicitly report current moments/content,
classify and record replayable evidence. Cold probes reload one validated
source; warm lanes retain their complete command history. `per_round`
defaults to four parallel interior probes within the engine budget.
Equal endpoint events return `not_bracketed`; nonmonotone rounds stop and
retain every probe. Volume relative tolerance is fixed at `1e-8`. Brackets
remain advisory and missing convergence evidence stays false/unknown.
Full-precision probes are linked from the job result; use `job_wait`,
`job_cancel` and `replay_cli`. See `evolver://guide/critical-fill`.

MCP catalog 1.14 adds `moments_get {session, precision?}` and the same body
moment table to `results_get`. Each row contains volume, M_x/M_y/M_z and
centroid from explicit engine reporting; missing/stale entries are null.
SI units are m^3, m^4 and m; dimensionless designs use 1. Full precision
returns decimal strings. CSV and its JSON sidecar retain every full-precision
row; inline tables above 200 bodies use the linked files.

MCP catalog 1.15 adds research project, target, assumption, discrepancy,
ledger, figure-registration and Markdown/HTML report tools in `research`.
Each call accepts an explicit `project` (default: startup `--project`);
`project_open` does not change hidden selection. New writable roots require
host/user approval; a headless host returns `needs_confirmation` and can be
restarted with the desired `--project`. Existing manifest/report changes
require `overwrite: true`. Figure registration does not approve overlays.
Reports recompute gates from current result files, show absent results as
NOT RUN, and retain references, assumptions, discrepancies and run provenance.
Use `evolver://guide/research` and read-only `evolver://project/{path}`
with a percent-encoded relative path. The default catalog now has 41 tools
(approximately 40 per MR-4); `--toolsets` selects a smaller catalog.

MCP local attachment uses per-user named pipes and private discovery files in
`%LOCALAPPDATA%/SurfaceEvolver/agents/<pid>.json` (D-220). A host starts only
when explicitly enabled and requires a host-owned named-client consent callback;
it never starts automatically. Each window admits one client at a time. The
initial line is `{"evolver_attach":1,"token":"...","client":"..."}`;
only an accepted `{"evolver_attach":1,"accepted":true}` response starts MCP.
Tokens contain 32 system-random bytes and are never logged; dead PID entries
are removed and owned publications disappear on shutdown. Windows files use
protected user-only NTFS ACLs as well as the required Qt owner-RW call.

`evolver-mcp --mode attach` selects the newest live advertisement; `--attach PID`
selects an explicit window and forces attached mode. `--client NAME` supplies
the consent label. `--mode auto` falls back to headless only during startup if
no window accepts, and logs its choice to stderr. An accepted relay exits if
the window disconnects; it never changes models by switching to headless in
the middle of a session. GUI preference/dock integration is the next UI card;
transport-unit checks are not the Task 51 real-window equivalence gate.

## Console aids (D-221)

The console line (`console/consoleinput.cpp`) adds local aids in front of the
one dispatcher; Enter still sends the visible line through `Shell::dispatch`.

- Ghost completion: the newest history entry that extends the line, else the
  best keyword for the word at the caret (the engine's keyword tables,
  `console/keywords.inc`, generated by `console/keywords.sh` from
  `src/lexyy.c` and `src/command.c`), the `doc/evhelp.txt` topics and the
  names the engine publishes (`symbols`, `parameters`, `quantities`,
  `constraints`, `boundaries`). Tab or Right accepts; Esc dismisses. Tab on a
  line with no ghost still moves focus. Ctrl+Space lists all matching names,
  including single-letter commands. Arrow keys select a match. Tab or Enter
  inserts it at the caret. Loaded datafiles contribute their predefined commands
  even when the detailed symbol table is truncated, through `extra_symbol_names`.
- History: Up/Down, filtered by the typed prefix, 500 entries kept in the user
  settings (`console/history`); verification runs neither read nor write it.
- Check (`console/assist.cpp` `lint`): unrecognized statement-start words have an orange spelling hint.
  Mismatched or unmatched brackets and unterminated strings are red. Unclosed
  brackets (the engine prompts `more>`) are orange. A word still being typed
  at the caret is not reported while it begins a known word. The hint line
  under the input shows the finding or a summary of the word at the caret.
  Flagged lines are still sent: the engine is the authority.
- Transcript colours (`TranscriptHighlighter`): `ERROR n:` lines red,
  `WARNING n:` orange, sent commands bold, local notes muted, AI answers
  italic. Display only; transcript bytes are unchanged.
- Transcript scrolling: new output follows the end only while the view is
  already at the bottom; a reader who scrolled back, or who is selecting
  text, keeps their place. The right-click menu adds Scroll to end and Clear
  console (view only: History and the engine are untouched).
- Camera navigation sends nothing to the engine, the console or History
  (D-276, superseding D-031).
- `help`, `help <topic>`: sent to the engine as before; when it finishes the
  console adds the manual anchor, the entries that mention the topic and
  similar topics. A misspelt single word is answered locally with the nearest
  topics and offers the best on the line. `help console` prints the tips.
- `help <question>`: answered by Gemini (`console/aihelp.cpp`, default model
  `gemini-3.1-flash-lite`, `EVOLVER_AI_MODEL` overrides) with the question,
  the best-matching `evhelp.txt` entries (stem and rarity scoring), the
  single-letter commands, selected published state keys and the last 40
  transcript lines. The key comes from `GEMINI_API_KEY` or Help > AI help key
  (user settings `console/geminiKey`), travels in the `x-goog-api-key` header
  and is never written to the transcript or the repository. The answer is
  labelled as advice; its first command that passes the check is offered on
  the empty line and is sent only if the user accepts it and presses Enter.
  The installer keeps the Schannel TLS plugin for this.

`--verify-console DIR` drives these with real keys against the real engine
and a local stand-in endpoint; `EVOLVER_VERIFY_LIVE_AI=1` adds a call to the
real service with the stored key.

Attached workspace adapter (Task39): the GUI host registers session `gui` on
an accepted connection. Its commands carry `Agent (<client>)` in History and
use the same dispatcher as the console; each design edit creates one Design
Undo entry. Attached `history_get` reads completed command rows from the
desktop History, including commands sent before attachment. It returns the
requested number of rows in chronological order. Headless sessions keep their
own MCP command history. In Evolve, agents can use `ui_act` with
`evolve.runCount` and `set` to change the count used by the next Run.
Calls wait asynchronously for up to 30 seconds while a user
command, command dialog, modal dialog or element query is active. Cancellation
requests target only a command owned by that attached workspace. Opt-in host
and consent controls are wired by Task40; the real-window attachment and
same-output acceptance gate remains Task51.


MCP catalog1.16 adds `ui_ask {question, options?}` for non-sensitive workflow
questions. Clients declaring form elicitation receive `elicitation/create`;
URL-only clients receive a `needs_confirmation` ticket. GUI hosts can answer
it locally; the Agent dock is added in Task41. Retrieve it with `ui_ask {question_id}`. A ticket
is local to the accepted connection and can be consumed once. Client RPC
responses cannot answer GUI-only tickets. Decline, cancellation, invalid
answers and timeouts never authorize work. Existing overwrite handlers with
an explicit `overwrite` flag may retry after affirmative elicitation;
configured compute/disk limits remain enforced until the user changes them.
See the [MCP2025-11-25 elicitation specification](https://modelcontextprotocol.io/specification/2025-11-25/client/elicitation).

Edit > Preferences > Automation now enables the GUI host (off by default), configures
project folders and budgets, and chooses overwrite/solve approval prompts.
The first project folder is writable; additional folders are read-only.
New clients see named consent with the OS relay PID and the current engine's
external-process permission. Allow once covers one connection; Allow for this
session remembers the client name until preferences, engine or access changes.
Raw console commands and actions also require approval when ask-each-solve is
enabled. Approval binds the exact arguments and current workspace and is used
once. Disable attachment to remove discovery and disconnect without closing
the user's engine. Private workers retain the sandbox. The `automation.preferences`
registry action is GUI-local and cannot be executed through MCP `action_run`.
`--verify-automation DIR` drives these controls against the real native engine
with isolated settings; it supplements the required Task51 attachment gate.

Agent dock (Task41): the ribbon Agent chip opens client/project, budget usage,
pending questions and bounded call history. Since D-258 Task 14 these sit in
Chat, Activity, Questions and Budget tabs; a new question opens its tab. Chat
(`gui/assist/chatpanel.cpp` over `Assist::ChatQueue`) sends messages with
removable context chips (workspace, selection, Editor file and lines, lesson,
asked-about control); the agent takes them with `chat_wait` and answers with
`chat_reply`, whose parts stream into one markdown bubble. `evolver-target:`
links ring the control in the agent overlay and `evolver-line:FILE:LINE` opens
the Editor; `evolver-settings:KEY` (or `:@CATEGORY`) opens Settings at that row (D-275). Each chat is a JSON-lines transcript in
`<automation data>/chat/`; End chat starts a new one. `--verify-agent-overlay`
checks the tab. Ask agent on a lesson's coach card or Lesson panel opens Chat with lesson and
step chips; `tutorial_state` reads the step (quiz options without answers, the
author's `agent_hints`) and `tutorial_note` marks it done with help (D-258
Task 17). `editor_get`, `editor_outline`, `editor_mark` and `editor_reveal`
read an open Editor document and its outline, tag line ranges with numbered
agent marks (label on hover; `ui_clear` removes them) and scroll a line into
view without moving the caret (D-258 Task 18). Explain selection and Find where
used in the Editor menu and Explain error on a Console `ERROR n` line post a chat
message with the lines, the symbol's uses or the error's `kb_error` call sites
and manual section; `editor_propose` shows an inline diff with Accept (one undo
step, then Check) and Reject, and waits up to 20 s for the choice;
`--verify-editor-assist` checks them and keyword hover (D-258 Task 19). `ui_plan_propose` shows a plan card in the Chat tab (numbered steps with the tool and resolved command for each; Approve and watch, Edit plan, Cancel) and waits up to 20 s for approved, edited (the user's text) or cancelled; Approve stores the steps in the consent gate, a newer plan or End chat cancels a pending one, and Only explain refuses it; `--verify-agent-overlay` checks the card (D-258 Task 20). `ui_act` operates a visible control through its catalog `act` binding (an ActionSpec through `Shell::runAction` with origin `agent`, a button, a spin box, line edit, combo box or tab, or `go_to_workspace`) after the agent's ghost pointer travels to it (700 ms at motion Full, at once at Reduced or Off; never the OS cursor), reads the value back, and checks the consent gate and the lesson guard first; Design steps of one plan form one Undo entry "Agent: <plan title>", and Esc or Stop ends and undoes it (D-258 Task 21). Pause queues admission, Stop job
cancels the latest unfinished job, and Revoke removes agent access.
`--verify-agent DIR` extends the authenticated Automation gate with the dock,
question input, queue pause/resume, call log and Revoke controls. It uses
private route settings and a native off-desktop window with the real engine.

FLUID > Acceleration (Task42) groups uniform/orbital field models, SI orbit,
orientation, vehicle CM, coefficient and tidal controls. Readouts are advisory
radial references; energy declarations come from the generated cache. Field
arrows are display-only. View > Acceleration field (Ctrl+Shift+G), the
viewport control bar and the Design checkbox share one
switch (`Fluid::setFieldShown`) for the arrows in Design and Evolve. The icon
on the field (`accelerationFieldButton`) opens and hides the nonmodal section
inspector; the field does not open it, and closing it keeps the field (D-308).
Its gradient settings write the Design document, one Undo entry per change, or
in Evolve send one command with the changed `ggbond_*` and `gg_*` parameters
and `recalc`. Runtime edits never reach the design. The map samples
the active geometry bounds, including space outside the tank. The model
wireframe shows intersections with the selected plane. Dense intersections
are sampled. Design reads the current document, while Evolve refreshes on
published engine state and geometry changes. Generated loads are the signed
uniform and orbital contributions for the selected fluid in engine coordinates.
The built-in gravity view uses the published gravity flag and constant.
Spin and arbitrary user-defined potentials are outside these three modes.
Save, Preview and Apply commit the focused Design line edit through its
existing handler and flush pending Datafile text before taking the snapshot.
The V25 hand reference in fe/vanetank-zero-thickness.fe maps settling
direction to negative AX/AY/AZ (D-186). Original lines stay user-owned.
The managed read block sets BO and direction, while the managed header
adds the orbital energy for a closed gas surface. With SI inputs the
reference load scale is (rho_liquid - rho_gas) L² / sigma, with L one
selected length unit in meters. The gas gradient multiplier is minus
that scale times L omega². Dimensionless mode uses direct BO and a
unit reference load scale. Evolve reads the published coefficients.
Source-only files retain other nondefault form settings as metadata.
--verify-acceleration-ui DIR
sets every model through controls and applies each in the real engine.

Steady spin (SE-FIT D3) is in gui/fluid/spin.{h,cpp} and spinpanel.{h,cpp}. Units:
`steadySpinModel`, `steadySpinFlux` and `steadySpinStudy`; the last one writes the
CLI cases when `EVOLVER_SPIN_EVIDENCE_DIR` is set, for
planning/gui/validation/se-fit-3/check-spin.py. `--verify-steady-spin DIR` drives
the form, the refusals, the axis overlay, undo, save and the review datafile.
Solving stays refused while `SpinQualified` in spin.h is false.


MCP/research Task43 adds the Study Sweep mode selector and Critical fill panel.
`--verify-critical-fill DIR` drives the real shared job on a dimensionless R=1
sphere tank with a centred gas bubble and gradient field, checks the fixed fill
bracket tolerance and probe records, and captures the native window. Run at actual
DPR1,1.5,2 with QT_ENABLE_HIGHDPI_SCALING=0 and QT_SCALE_FACTOR.
The route temporarily suspends background autosave, retains exact user-engine
state comparison and verifies that the private job sends it no control requests.
Production autosave is exercised separately by `--verify-checkpoints`.
Catalog1.17 adds optional critical-fill `require_convergence` (default false) and
`contact_tolerance` (positive model length; omitted keeps the topology default).
The desktop panel defaults to requiring convergence. The Results cards show
retained engine records and advisory topology; no new result comes from a snapshot.
RESEARCH (Task44) is the sixth Design task tab. Open a project folder to view
its scoreboard, producer filters, assumptions and discrepancy log. File watching
reloads atomic manifest replacements and result edits. Review approvals record
the current user and UTC time; they do not fabricate numerical matches. Run
selected with agent copies the target prompt and shows it in the Agent dock.
Build report uses the same report_build tool and asks before replacement.
`--verify-research-ui DIR` uses an isolated copy of the Veal project.

Figures (Task45) shows the published crop, trace overlay, calibration/text
cross-check, replication image and recorded metrics. Approval binds the displayed
trace/calibration/images with SHA-256 and records the current user plus UTC time.
Changed displayed files require reopening and review; Reject clears approval.
Capture restores a named saved view and writes image plus display provenance.
Connect an agent shows actual server/engine/project paths, copies JSON client
configuration and runs the server --version asynchronously with a five-second bound.

### Evolver MCP server and research guides

For desktop workflow testing, launch `evolver-gui.exe --test-mode DIR`
with an empty directory or an existing test profile. The title and status
bar display TEST MODE. The profile has its own automation settings, widget
preferences, workspace, authentication discovery and session ledgers.
On Windows, set `LOCALAPPDATA` to `DIR/local` for the test relay and attach
to the test GUI's PID. `scripts/testloop.ps1` sets those values for the
tester it starts and records abnormal exits and hangs. See
[the testing guide](../doc/agent/testing.md) and
[workflow cards](../planning/gui/test-cards/).
Ordinary test profiles require foreground focus for real input.
For unattended cards, add `--test-unattended` to `--test-mode DIR`, or pass
`-Unattended -OffDesktop` to `scripts/testloop.ps1`. In that mode real input
hit-tests within Evolver's own Qt windows, respects modal dialogs, and leaves
the Windows foreground and cursor with the user. File pickers use Qt widgets.
Test mode writes only inside the profile: Save, Save As, exports, snapshots,
checkpoints and CSV files aimed elsewhere are refused with a message that
names Save As into `DIR/workspace`, and nothing is written. Settings go to
the profile's INI files, never the Windows registry.

Catalog 1.32 advertises both `regime_map_run` responses: the existence stage
returns a job record; the energy stage returns its table summary directly
(`folder`, `points`, `boundaries`, `ranges`, `artifacts`, `winners`). Clients
should poll only the job response. Both alternatives retain required fields
and reject unknown fields. `gui/mcp/python/test_regime_schema.py` checks both
forms through the official SDK using isolated copies of completed map tables.

Build with `-DEVOLVER_BUILD_MCP=ON` in the GUI Qt kit. The normal executable is
`build-mcp-gui/gui/bin/evolver-mcp.exe`. The repository `.mcp.json` registers the
copy in `bin/` with `--mode auto --project research/jaron-2008`. The server finds
its repository from its own location, in `bin/` or in a build tree: `fe`, `doc`, the
templates and the manual pages. Without `--engine` and `--cli` it uses the programs beside
it, then those in `bin/`, then `build-native/bin/`. After a change to this lookup run
`py -3 gui/mcp/python/check_location.py bin/evolver-mcp.exe build-mcp-gui/gui/bin/evolver-mcp.exe`.
Launch the client from the checkout root, or replace the relative paths with absolute paths. Native dependencies
must be available on PATH (the Qt kit for development, packaged DLLs for release).
Use `--engine` and `--cli` for explicit executable paths when using another layout.
Headless budgets accept `--engines` (integer 1..64), `--job-hours` (greater
than 0, at most 10000), `--disk-gb` (greater than 0, at most 1000), and
`--sweep-points` (integer 1..100000). `--engine-threads` sets the worker threads of interactive sessions
("Engine threads" above). Hours and GB must be finite. Defaults
are two thirds of the cores, from 3 engines on a 4-core PC to at most 13; 6 hours; 2 GB; and
200 points. An engine count already saved in the window's preferences stays as it is. The user sets these launch options; agents must not edit client
configuration to raise a budget. Attached mode uses the window's preferences.
Headless mode owns private engines; attach requires an enabled window and user
consent; auto tries attachment before private-engine fallback. `--toolsets`
selects a smaller catalog. `--profile lean` lists only the core tools (about
3.8k tokens instead of about 20k for every toolset); the instructions name the
rest, and `tool_describe` loads each one on demand (`tool_run` calls a tool the
client has not listed). `--load assist,design` lists those toolsets from the
start. In attach mode the relay passes both options to the window. Test connection in RESEARCH checks server/catalog
versions, rather than running a model.

RESEARCH Open selects a project scoreboard; it does not start an agent. Run
selected with agent copies its prompt, Figures handles trace review, and Build
report uses recorded evidence. Read `doc/agent/research.md` and
`doc/agent/fluid-statics.md`, served verbatim as `evolver://guide/research` and
`evolver://guide/fluid-statics`. MATLAB handoff uses
`doc/agent/matlab-contract.md` and `research/lib/matlab/`. The repository research
skill is `.claude/skills/evolver-research/SKILL.md`.

Learn for agents (`mcp/resources_learn.{h,cpp}`, D-297): `evolver://learn/index`
has one line of at most 104 bytes for each tutorial and stays under 10 KB,
`evolver://learn/{id}` has one lesson with its shared modules turned into steps,
and `evolver://learn/control/{id}` has the quick guide of a control by its help
catalog id. All three work without the desktop app and say that they are data,
not instructions. With the app attached the index also lists the user's own
tutorials under their own heading. While the learner is in a tutorial, from its
first card until it is finished or left, `withoutAnswers` leaves out quiz answers,
accepted blanks, solutions, and the hints and explanations of its questions. It
keeps named fields only: a new field of `quiz`, `exercise` or `predict` that the
learner sees must be added there. Suite `mcpLearn`.

`learn_search` (`mcp/tools_learn.{h,cpp}`, core toolset) runs the Learn window's
search for an agent: `query`, and optionally `kind` (tutorial, control, manual),
`level` (tutorials only) and `limit`. It returns at most 8 matches in 4 KB, each
with the resource address to read, and `truncated` when more matched. Without the
desktop app it reads the manual from `doc/` at the first search that needs it;
with the app it also finds the user's own tutorials. Suite `mcpLearnSearch`.

`lesson_draft` (same file, core toolset) checks a lesson an agent wrote with the
maker's own checks (`Learn::advise`) and returns each problem with its step,
field and fix. `lesson` is at most 64 KB; `files` maps at most four `.fe` or
`.evfd` names to text of at most 256 KB each. `practice` may also be the id of a
bundled tutorial, whose practice file is then used, or `own`. A file or exercise
that can start another program is refused, and no other file is read. With the
app attached it also checks that controls can be found and values are published;
`not_checked` lists what was left out. Suite `mcpLessonDraft`.

`lesson_offer` (same file, assist toolset) checks the lesson again and shows it as
a card in the Chat tab (`assist/lessonoffer.{h,cpp}`, `agentLessonCard`): title,
level, steps, minutes, what it works on, an optional `note`, and links to the
bundled tutorials in `based_on`. It must say what it works on, so that a step never
changes the open model without a checkpoint. It is allowed at Explain, as it changes
nothing. Start uses `Learn::startTutorial`, as Learn does; Save adds it to My
tutorials. `LessonOffer::guard` refuses both to the agent, and the Start and Resume
buttons of Learn and the coach card. `tutorial_state` has `offer` with `state`
(offered, started, finished), `step` and `saved`. A new offer takes the place of the
last one. One that is not saved goes with End chat, Revoke or a disconnect, or when
the tutorial is closed if it is open then. Suite `mcpLessonOffer`, route `learn-agent`.

`doc/agent/tutorials.md` (`evolver://guide/tutorials`) tells an agent when to use
these and how to make a lesson. Its example lesson is checked in `mcpLessonDraft`.

Attached changes follow the Agent dock level. Explain blocks document changes,
engine commands and writes. Ask requires one approved step per invocation,
including repeated calls. Send the complete arguments in each step and add
the returned `plan_id` to the call. Edit keeps file, overwrite, solve and budget
checks. Local editor proposals still need Accept. See [UI assist](../doc/agent/ui-assist.md).

`--verify-agent-attach DIR` (Task51) drives an actual child `evolver-mcp --mode
attach` through production consent, History, Undo, Pause/Resume, Stop, Revoke and
command-dialog admission. It compares raw generated bytes with an independent
headless host for the same embedded Design across templates 01-15 and available
Veal designs. Requests and paired files remain in the route directory. Aliases
`--verify-mcp-attach` and `--verify-mcp-equivalence` run this same combined gate.
Generated graph identities follow the immutable input (D-223); generation scopes
and restores arithmetic settings so graphics state cannot change output (D-224).
Missing campaign designs remain an incomplete campaign gate.

Interface `self_proximity` checks include facet-interior intersections and
edge-to-edge gaps as well as vertex-to-facet distances. Crossed facets have
zero separation. Local neighbors on the same sheet remain excluded, and the
event is advisory; it does not certify physical validity or convergence.

## Critical-point tools (D-243)

RESULTS > STABILITY (Classify point, Modes, Perturb, Track λ_min) opens the
Stability dock; STUDY > MONITOR > Convergence opens the Convergence dock. The
command text and parsers are pure functions in `criticalpoint.cpp` (namespace
`Critical`), tested by `tests/test_criticalpoint.cpp`; the docks are in
`criticalpanel.cpp`, the plots in `criticalplot.cpp`.

- Classify point sends one block through History: three Newton steps from a
  saved copy (step size in mean edges), the Hessian inertia, the lowest Ritz
  values, then a restore. `linear_metric` and `hessian_normal` are on by
  default and put back as found; autopop and autochop are held off while a
  displaced copy relaxes. In a matched fluid study the rigid-mode pins are fixed
  and the gap energy is off while probing (CC-9, R-5). The verdict (Minimum,
  Saddle with index, Marginal, Not a critical point) is advisory.
- Modes, Perturb and Load save the surface, its boundary parameters, its
  one-sided hit state and its facet colours in vertex and facet attributes,
  and Restore puts all of it back exactly.
- Track λ_min plots one sample per Classify against refinement level, or the
  regime map's recorded λ_min against V* at one angle, with the zero crossing.
- The regime map's *Colour by* adds point type, using `Critical::rowType` on
  the counts each point already records. The existence stage now writes
  `live-points.csv` after each job (removed once `points.csv` is written), and
  the map view reloads it while it runs.
- The Convergence dock reads printed output only: the applied engine, seed
  sweep children (`SeedSweepRunner::childOutput`) and regime workers'
  transcripts. Existence steps print a `gui_point` marker and relax with
  `Critical::monitoredRelax`, which prints one `gui_residual_step` line per g
  step. The generated datafile text is unchanged.
- Fluid stability runs under `-p` too: D-170's refusal is lifted. Its gap
  probe saves the surface before the gap-off relax and puts it back after,
  instead of relaxing back with a second `g 5`.
- Run the gate with `--verify-critical-point <directory>`: it opens the
  Convergence monitor, classifies catbody (Minimum) and a stretched catenoid
  (Saddle, index 1), shows and restores mode 1, perturbs and loads the lower
  side, and checks after each step that the surface is put back exactly.

## Learn and guided tutorials

The Learn window (below, "The Learn window (D-297)") is the way to find a
tutorial. Help > Tutorials lists the Start here topic; every bundled tutorial has an action
`tutorialOpen.<file or folder name>`, made from the index behind Learn, which the
action search lists. A tutorial opens on the coach card or in the Tutorial dock (milestone 2 of
`planning/gui/tutorial-preview/tutorial-system-plan.md`, D-246). The lesson
format and the target and event catalog are described in `tutorials/README.md`.
The loader, validator and session controller are pure logic in `tutorial/`
(`lesson.cpp`, `session.cpp`, `placement.cpp`), tested by
`tests/test_tutorial.cpp`. The native player (`tutorial/player.cpp`) owns the
dock and a transparent overlay that never takes input. It resolves catalog
targets by the production object names and completes steps from events the
shell reports: workspace switches, a command sent and its outcome, and Apply and
open Evolve. It sends no engine command. Start opens a practice copy through
`Shell::openModel`, so the copy is recorded in History like any other open.

- Bundled lessons: 67, listed in `tutorials/files.cmake` and compiled in as
  `:/tutorials/...` resources. `tutorials/topics.json` gives their order.
  Several use the shared modules in `tutorials/common.json`.
- Progress is stored per lesson in the GUI settings (`tutorials/progress/<id>`)
  with the lesson's content hash, so an edited lesson starts again. A finished
  lesson stays finished when it is edited or started again (`finished_before`).
- `learn/skills` holds each skill the user has shown, with its lesson and date.
  A step's `skill` is recorded when the step completes without Show solution or
  Reveal answer, and the lesson's `skills` when it finishes. An author preview
  records nothing. `learn/progress.{h,cpp}` reads and writes both keys.
- `Learn::Draft` (`learn/draft.{h,cpp}`) is the document behind the tutorial
  maker: the lesson as JSON, one flat list of steps, and its files in memory.
  Every change is on its undo stack. `check()` runs the real loader on the
  draft's own files, and its `step` and `field` are what `setField` takes.
  `fromLesson` copies any lesson file, with shared modules turned into steps.
- `Learn::Library` (`learn/library.{h,cpp}`) keeps the user's tutorials in
  `<practiceRoot>/library/<id>/`: all files of a save or none, never a bundled
  id, and `remove` uses the recycle bin. `Learn::Package` (`learn/package.{h,cpp}`)
  writes and reads the shared file `NAME.evtutorial` (JSON, 50 MB and 200 files
  at most). `read` checks paths, types, sizes and SHA-256 sums, runs the loader,
  and writes nothing; its warnings name each `.fe`, `.dmp` or `.cmd` file that
  uses `system`, `exec`, `geompipe` or a pipe. Suite `learnPackage`.
- `Learn::Share` (`learn/share.{h,cpp}`, `Share::of(shell)`) has the Share, Import
  and Delete sheets, and takes a `.evtutorial` file dropped on the main or the
  Learn window. `Shell::openSharedDatafile` sends such a file there, never to the
  engine. `personalDetails` (`learn/package.h`) finds folders and the user name.
- `Learn::MakerDock` (`learn/maker.{h,cpp}`, `Shell::maker()`) is the tutorial
  maker, a dock over one `Draft`; `makerabout.{h,cpp}` is its About tab.
  `StepForm` (`learn/makerstep.{h,cpp}`) is the form of the selected step: the
  shared fields, and a derived class for a kind with fields of its own.
  `makerquiz.cpp` has one page for each type of question, `makerpredict.cpp` the
  prediction, and `makerexercise.cpp` the blank and repair forms, which work on a
  copy in the Editor (`<practiceRoot>/making/`) through `ExerciseDesk`; shared rows
  are in `makerrows.{h,cpp}`, the file and check logic in `exercisemake.{h,cpp}`.
  `makertry.cpp` has the goal and challenge forms. A goal's values come from
  `published` and `GoalSource` (`Tutorial::designPaths`, `studyPaths`), its outcomes
  from `MakerDock::watchOutcomes(on)`, which notes each command the author sends.
  `learn/stepchoices.{h,cpp}` lists the controls and the Done when events a step
  may use, the types of question and the values the engine publishes (suite
  `learnStepChoices`). `Learn::Picker` (`learn/picker.{h,cpp}`) is
  Pick on screen: an application event filter that outlines what is under the
  pointer and gives its target; clicks and keys reach nothing else. Ways in
  are `make`, `edit`, `copy` and `recover`; each asks first when something is
  unsaved. `Shell::keepMakerColumn` keeps it in a column of its own. Exit counts
  it in `unsavedDocuments`. `makerTest` and `makerRecord` show only when their
  callback is set. `Learn::RecordStage` (`learn/recordstage.{h,cpp}`) is Record:
  an event filter numbers each press, key and commit, and `Shell::runAction`,
  `dispatchInput`, `applyDesignEdit` and `selectWorkspace` report to it;
  `Learn::Recorder` (suite `learnRecorder`) makes one step of each number. A
  recorded step has `recorded: true` until its text is edited. `Learn::Autosave` (`learn/autosave.{h,cpp}`) writes unsaved
  work to `<practiceRoot>/maker/` a second after a change, with a lock file; one
  whose lock is free was left by a crash. `Player::focusOther` sends Ctrl+Alt+T to
  `MakerDock::takeFocus` when no tutorial is open. Gate: `--verify-learn-maker <directory>` (serial);
  `EVOLVER_MAKER_ONLY=whole-tools` (`-problems`, `-fix`, `-keys`) makes one whole tutorial and writes `clicks.txt`.
- The Tutorial dock has the `workspaceIndependent` property. Design and Editor
  entry and Evolve panel collapse leave it as it is, and a layout restore puts
  it back while a lesson runs.
- Run the gate with `--verify-tutorial <directory>`. It checks every catalog
  target in its workspace, an invalid lesson's diagnostics, the Design tour end
  to end, and the Evolve lesson with its practice model. In the Evolve lesson,
  a Step taken while paused does not complete the step, and the learner's own
  Step and Run do.

### Editor exercises (milestone 3, D-247)

A step with an `exercise` opens a learner-owned practice copy of a fixture
template in the real Editor. The pure logic is `tutorial/exercise.cpp`
(template instantiation, blank ranges in UTF-8 bytes, the integer, token and
engine checkers), tested by `tests/test_tutorialexercise.cpp`.
`tutorial/exerciseview.cpp` attaches the blanks to one `FeEditor`: it follows
every Scintilla change, draws a filled blank with indicator 26 and an empty one
on a transparent layer over the viewport. Clicking an empty text slot puts the
caret at its insertion point. F8 and Shift+F8 select the next and previous
blank. Typing, paste and Undo use the Editor's normal behavior.

- Check answer stays available when the highlighted blank scrolls out of view
  in the active practice copy. It reports lost, empty and invalid blanks first,
  then wrong ones, earliest in the document first. An exercise with `engine`
  checks loads the learner's text in an `Authoring::DisposableValidation`, the
  process the Editor's preview uses, in the practice copy's folder. It compares
  a published state value, such as `bodies[1].target_volume`, with the target
  and tolerance. The live session, its model and History are never touched.
- A check is cancelled by an edit, a pause, a step change or Exit. A late reply
  carries the step token and the document revision, so it cannot complete
  another step or a changed text. Missing engines and timeouts report "could
  not check"; a source the engine rejects reports "try again" with the engine's
  first error.
- Exit keeps the practice document open. Saved progress includes the blank
  ranges and a SHA-256 of the text; Resume reattaches them only to the same
  text, and otherwise offers a fresh copy. Deleting the text around a blank loses
  it; Restore opens a fresh copy under a new name and the old document keeps
  the learner's text.
- Bundled lesson: `tutorials/editor-first-datafile.json` with
  `tutorials/fixtures/cube-exercise.fe`. Run the gate with
  `--verify-tutorial-exercise <directory>`.

### The cross-workspace tube lesson (milestone 4, D-248)

`tutorials/tube-first-step.json` goes from Design to a first iteration. Its
`practice.design` (`tutorials/fixtures/elliptic-tube.fe`, a copy of template
17) is copied to the learner's folder and opened through `Shell::openDesign`,
so an unsaved design gets the usual prompt; nothing is loaded.

- Feature pins: a `feature:NAME` target is resolved by
  `Shell::tutorialFeatureRect` (`tutorial/tutorialshell.cpp`). It projects the
  feature's triangle centroids with the viewport's own matrices and accepts a
  point only when `Fluid::pickDesign` hits the same feature there and no other
  widget covers it. The result is cached per feature by camera, size, scene and
  design hash. A suppressed, hidden or occluded feature has no pin.
- Detach: `Shell::detachDesignStudy` reports to the player, which completes the
  step only when the design is the lesson's practice copy and the Editor shows
  exactly its generated source. The bytes are kept in
  `<practice>/<lesson>/detached/`.
- An exercise with `"document": "detached"` is built from those bytes. Its
  `edits` (a regular expression that must match once, and a replacement with
  markers) place the blanks; a changed source is refused, not guessed at.
- `evolve.appliedPracticeShown` counts only an Apply and open Evolve begun during
  the step whose load read the last passed practice copy with the SHA-256 of the
  checked text. Another document, a failed load, or an Apply that finishes while
  paused leaves the step open with the reason. `evolve.appliedDocumentShown`
  now also needs the Apply to begin during its step.
- Run the gate with `--verify-tutorial-tube <directory>`. It also compares the
  energy after the lesson's iterations with a fresh `evolver.exe` run of the
  same practice copy.

### The overlay coach (milestones 6-8, D-251)

Lessons play in a coach card beside the step's target
(`planning/gui/tutorial-preview/overlay-coach-plan.md`). `tutorial/coach.cpp`
is the layer over the window (scrim with a cutout, ring, tags, edge marker;
Dim, Block or None; a hotspot quiz captures clicks), `tutorial/card.cpp` the
card, `tutorial/lessonmap.cpp` the lesson map and the pill, and
`tutorial/playercard.cpp` the player's presentation of the same session the
Lesson panel shows. The running pill draws a progress ring and expands into
run details from the optional `progress` object on live frames
(`tutorial/runprogress.cpp`, D-259). Placement and the settle check are pure geometry in
`tutorial/coachplace.cpp`. Window > Panels > Tutorial panel (`tutorials/presentation`)
switches to the dock.

- Lesson format version 2 (`tutorial/activity.cpp`, `tutorial/lesson.cpp`):
  step kinds, tours, quizzes (single, multi, numeric, hotspot, card blank),
  choice blanks, try steps with criteria and checkpoints, card hints and scrim
  policies; version 1 lessons and progress records keep working. New targets
  `design.parameter:NAME`, `evolve.inspector:KEY`, `editor.line:N` and
  `evolve.consoleInput`. Show target scrolls Inspector rows into view.
  Hotspot regions come from `Shell::tutorialRegionAt`, which checks within
  six logical pixels of a contact line or wall edge.
- Try checks read `Host::publishedState` and `Host::designValue`
  (`tutorial/designvalue.cpp`) and send nothing; Retry reopens a checkpoint copy
  through `Shell::openModel`; Show me types into the console input without
  sending.
- Units: `tests/test_tutorialcoach.cpp`. Gate: `--verify-tutorial-coach
  <directory>` (serial), also with `QT_SCALE_FACTOR=1.5` and `2`. The older
  tutorial routes pin the Lesson panel for their run.
- The Problem 5 lesson (milestone 9): `tutorials/p5-elliptic/lesson.json` with
  `fixtures/p5-enddrop-seed.fe` (the submitted end-drop datafile without its
  team line) and `fixtures/p5-enddrop-exercise.fe` (four blanks). The exercise
  grades the contact angle, length scale and target V* from the values the
  engine reads, so equivalent expressions pass. Its try step compares E* with
  the CLI replay in
  `planning/gui/validation/tutorial-coach/p5-reference.txt`. Gate:
  `--verify-tutorial-p5 <directory>` (serial; about 70 s, one real
  `fluid_solve`), also with `QT_SCALE_FACTOR=2`.
- `practice.files` copies sample files beside the practice design (D-295): the
  `sequences` lesson's saved surfaces and the `cavity` lesson's STL shells.
- The Learn window (D-297): `learn/learnwindow.cpp` is one non-modal window per
  Shell, opened by the Learn button, Help > Learn (`Ctrl+Alt+G`) or a link:
  `evolver-learn:<lesson id>`, `evolver-learn:page/<page>` or
  `evolver-learn:control/<catalog id>` (`learn/link.cpp`; pages `home`, `tools`,
  `problems`, `topics`, `fix`, `mine`). `learn/learncard.cpp` holds the cards and
  their grid (two to four columns), `learn/learnpages.cpp` the pages; Home shows
  Continue, Start here, four ways in and Next for you from `Learn::progress()`.
  Tools and Problems are one class, `CatalogPage`: sections by `group` with
  workspace and level filters. A problem card draws its `icon` large through
  `Theme::drawing`. `TopicsPage` draws each topic as a path of `PathStep`s,
  `FixPage` and `MinePage` list `LessonRow`s. My tutorials reads
  `<practiceRoot>/library/<id>/lesson.json` (`Learn::libraryEntries`); its Edit,
  Share, Delete and Make one buttons exist only when their callback is set.
  A card opens `DetailPane` (`learndetail.{h,cpp}`), beside the page from
  1240 px and in its place below that; `LearnWindow::startLesson` is the one way
  from Learn into the player, and `Player::backToLearn` the way back.
  While `learnSearch` has text, `SearchResults` (`learnresults.{h,cpp}`) stands in
  place of the page; the field keeps the focus and passes on its keys.
  A control opens `GuidePane` (`learnGuide`, same files as `DetailPane`) with its
  `QuickGuide`; Show me where is `Player::showWhere`, a guide of one step that saves
  no progress. `HelpFilter::onLearn` opens both from the help card.
  A progress record's `saved_at` says which tutorial was worked on last. Gate: `--verify-learn <directory>` (parallel).
  `--verify-learn-review <directory>` (parallel) saves every page at 1400 and 900 px in both themes; set `QT_SCALE_FACTOR` to see another scale.
  Access (D-297 Task 67): routes `learn` and `learn-maker` press Tab through every page, tutorial card and maker form
  (`gui/verify_learnaccess.cpp`) and check names, order, the visible focus, a 1280 x 720 window and reduced motion.
  `EVOLVER_LEARN_ONLY=access` and `EVOLVER_MAKER_ONLY=access` run only that part. New lists and text fields need
  `Theme::frameFocus`; controls made after the window need `Learn::orderTabs` (`gui/learn/taborder.h`).
  Speed (D-297 Task 68): the start must not call `Learn::bundled()`; route `learn` checks that, the first opening (300 ms)
  and each search key (50 ms), and `EVOLVER_LEARN_ONLY=speed` runs only that part. A page is built when first shown, and
  the `tutorialOpen.*` actions when Help > Tutorials opens or by `Help::needTutorialActions`.
  The rail's counts come from `Learn::countOn`; `RailRow` in `learnwindow.cpp` draws it.
- Tutorials on the open model (D-297): `Player::start(resume, from, RunOn::Own)`
  asks the host for a checkpoint (`Host::saveCheckpoint`, the Checkpoints panel's
  own `beginCheckpoint`) and shows step 1 when it is written. `practiceCopy()` is
  empty in such a run, so no practice model, fresh copy or lesson checkpoint is
  offered. `leave` and the last card ask before `restoreCheckpoint`. Gate:
  `--verify-learn-own <directory>` (serial).
- Tutorials on the open design (D-297): `Lesson::onDesign()` says that `own` means
  the Design document. `Host::markDesign` keeps the document's number, the
  `designUndo` index and the design's bytes; `undoDesignTo` calls `setIndex`.
  `Shell::designBytesAt` reads the design a position holds from its command, so
  a history that no longer holds it is refused. `designMergeStop` keeps the
  tutorial's first edit from joining the user's last one. Same gate.
- Learn walks (D-297): `verify_learnwalk.cpp` plays a bundled lesson from Start to
  Finish with the operations in `tests/data/learn-walks/<id>.json`. Gate:
  `--verify-learn-walk-current <directory>` (serial) plays the seven lessons
  without a long solve; `--verify-learn-walk-split <directory>` (serial) plays the
  tank form, cavity, mesh target, spin, STL export, saved sequence, limit search and study family lessons; `--verify-learn-walk-first <directory>` (serial) plays the convergence, mesh and stability lessons, the fix guides, the plate drop, the soap film, the liquid bridges, the hanging drop and the propellant tank; `--verify-learn-walk-evolve <directory>` (serial) plays the lessons on undo and checkpoints, selection, view, export, settings, console, Hessian settings and topology.
  `--verify-learn-walk-design <directory>` (serial) draws and closes a profile,
  extrudes and revolves a square, links two plate bridge parameters, assigns
  a liquid and contact angle, checks Geometry Bond and converts a STEP drum
  to a wall. The full route needs the optional OCCT helper beside the GUI.
  `--verify-learn-walk-study <directory>` (serial) runs a fill sweep of four
  cases, reads a solve report and runs a regime map of two shapes, about a
  minute and a half in all.
  `--verify-learn-walk-editor <directory>` (serial) finds places in a datafile,
  writes the wall integrals of a drop and two named quantities. It compares
  the energy with exact shapes and its gradient with a finite difference.
  `--verify-learn-walk-problems <directory>` (serial) solves a drop on a tilted
  plate, oil on water, a solder joint, a capillary channel, liquid in a
  corner, a bubble in a tank, a tank with vanes, a double bubble, a periodic
  foam and a spinning ring. It checks each against a balance of forces, an
  exact shape or a reference solution.
  `--verify-learn-walk-agent <directory>` (serial) attaches a scripted agent
  through the relay pipe, lets it carry out approved plans and works through
  a small research project.
  `tutorials/AUTHORING.md` tells how to write a lesson and
  its walk file.

### Independent practice and author tools (milestone 5, D-249)

Pure logic in `tutorial/practice.cpp` (prediction judgement, challenge
progress, command classification, recap classes) and `tutorial/schema.cpp`
(the JSON Schema and catalog listing generated from `lesson.cpp`), tested by
`tests/test_tutorialpractice.cpp`. The author catalog view is
`tutorial/catalogview.cpp`.

- `predict`: the player reads the published value (`Host::publishedState`,
  `Host::stateRevision`) when the counted run is sent and from the next
  snapshot after it. It sends nothing itself.
- An exercise with `repair` uses the Editor's own Problems rows
  (`Host::problems`, `Host::showProblem`) and the disposable check.
- `challenge`: operations from `classifyCommand` of the learner's successful
  commands; nothing is outlined.
- `manual`: a `doc/` page and anchor resolved by `Actions::manualUrl`; the
  recap uses the per-step help the session records.
- Help > Tutorials > Validate and preview lesson and Author catalog. Ctrl+Alt+T
  focuses the dock.
- Bundled lessons: `evolve-predict.json`, `editor-repair.json` (fixture
  `fixtures/cube-repair.fe`) and `evolve-transfer.json`. The schema is
  `tutorials/tutorial.schema.json`; regenerate it with
  `EVOLVER_WRITE_TUTORIAL_SCHEMA=gui/tutorials/tutorial.schema.json evolver-gui-unit`.
- Gates: `--verify-tutorial-practice <directory>` (the three activities, recap,
  catalog, Validate and preview) and `--verify-tutorial-author <directory>` (a
  lesson written only from the guide's examples, replayed keyboard-only; also
  run it with `QT_SCALE_FACTOR=2`). Both run serially.
