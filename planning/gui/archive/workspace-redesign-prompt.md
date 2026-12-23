# Duet implementation assignment — Surface Evolver desktop workspace redesign

Implement the complete design below in the native Windows Qt application, test it against the real engine, and deliver a reviewable implementation. Carry the work through all six stages, including feature parity, model continuity, layout migration, visual polish and release verification.

## Repository and starting point

- GitHub repository: https://github.com/HenryEwald/evolver
- Base branch: main. Verified design baseline: a4986533f5d0933559cc2f5010fe4638a0790229.
- Local checkout, when available: C:\Users\Henry\Documents\Research\evolver.
- Fetch origin, confirm the remote and base commit, and create a working branch named feat/desktop-workspace-redesign from origin/main. If main has advanced, inspect the relevant changes since the baseline and build on the current main. Preserve existing local work.
- At handoff the design files were untracked in the local checkout. The complete specification is embedded in this prompt so a fresh clone can proceed. If supplied, open planning/gui/archive/workspace-design.html for the corrected interactive mockup and planning/gui/archive/workspace-graphics-comparison.png for the earlier graphics comparison. Where the illustration omits controls, follow the written specification and the current native app. Repository-relative source links in the embedded design resolve from planning/gui/.
- Read the root and gui/ AGENTS.md, the applicable directory instructions, GUI_PLAN.md, gui/ARCHITECTURE.md, gui/README.md, planning/gui/STATUS.md, DECISIONS.md, chrome-spec.md, protocol.md and validation.md. Check the current sources and runner before using historical paths or version labels.

## Execution and review

1. Capture baseline evidence from the base revision before the first UI change. Use identical fixtures, commands, camera, window size, theme and display scale for candidate comparisons. Record pre-existing failures. Keep each implementation stage independently reviewable.
2. Implement in the existing C++17 Qt Widgets shell. Reuse production widgets, action IDs, capability rules, dispatcher, dock state, editor bindings and Design validation paths. Search every caller of workspaceMode, including programmatic transitions and verification routes. Preserve the engine as the only numerical authority, exact decimal strings, generation-scoped identities, document Undo and protocol v1.
3. Treat feature access as a release gate. Produce the before/after control ledger described below. Exercise conditional controls in their real contexts. Keep verification assertions meaningful when replacing widget types. A lookup that finds a hidden compatibility widget does not demonstrate that a user can reach the feature.
4. Build the GUI with Qt 6.8.3 and MinGW-w64 GCC 13.1.0, and the 2.70a CLI and headless engine with TDM-GCC 10.3, in separate build trees. Use the repository build instructions. Point the runner explicitly at the newly built engine and GUI. Run the GUI unit suite with ctest -R gui-unit --output-on-failure in the GUI build, and run cmake -P scripts/smoke.cmake with the documented CLI configuration.
5. Add a real-window --verify-* route for workspace navigation, handoff and feature access. Register it in the GUI build, CLI option handling and planning/gui/validation/regression-routes.txt. Run relevant routes during development, then run planning/gui/validation/regressions.ps1 with the candidate -Build and -Engine and no -Routes filter for the full matrix. Use real desktop OpenGL, exposed windows positioned off desktop, and serial execution for focus-sensitive checks. Compare actual engine results and command History with baseline. Fix candidate regressions and rerun affected checks.
6. Stage the candidate Windows package and hashes, then run the installed-app self-test in an isolated Windows user or disposable VM if the developer account already has a conflicting installation. Keep the package local for review. On a host lacking the pinned toolchain, GPU desktop or installer tools, finish all available checks and report each outstanding native gate with its exact diagnostic, required environment and rerun command. Count only executed passing checks as passes.
7. Update the relevant user guide, decisions, status, chrome specification, coverage locations and compact validation evidence. Keep raw captures and transcripts in the build tree per repo guidance. Run git diff --check. Deliver the working branch, base and candidate SHAs, changed behavior, control-ledger results, test commands and pass/fail/blocked totals, representative matched screenshots, artifact locations and outstanding failures. Distinguish successfully reproduced and fixed handoff defects from scenarios that passed on both revisions.

## Complete implementation specification

# Surface Evolver desktop workspace redesign

Design for Surface Evolver 2.70a on Windows, 27 November 2026. Open the [interactive layout](workspace-design.html) to review Evolve, Editor and Design. It runs locally and simulates navigation. The [earlier comparison](workspace-graphics-comparison.png) records the visual direction. Use this specification for feature placement.

## The everyday workflow

Keep three workspace buttons immediately below the native menu bar, in the order **Evolve, Editor, Design**. Put the live model name at the opposite end of that same bar. Its position and meaning stay consistent even when the active document changes. Each workspace then owns its next row of commands. A user can switch page with one click, see which model is in the engine and return to their previous task.

For Evolve, a labeled vertical panel selector replaces the horizontal dock-tab strip. For Design, the horizontal task selector is valuable because it changes both the command ribbon and the active task panel. Give it a dedicated row. For Editor, keep the document at the center and the existing editing commands grouped above it.

**Review these three interactions in the prototype**

1. From Evolve, select Mesh, collapse the panel, then select Inspector. Collapse the bottom drawer and click History. Each named destination opens directly.
2. Open Design. Click Fluid, Mesh, Study, Results and Research. Return to Design, start a sketch and finish it. The feature history stays beside the viewport, distinct from Evolve’s command history.
3. Note the live model and the Design draft. Click **Apply and open Evolve**, then visit Editor. The example shows the new live filename alongside the still-open source document. Filename and geometry are illustrative here. Production identity comes from the engine and document binding.

## Control placement and access

| Existing surface | Proposed home and interaction |
| --- | --- |
| Shell menus, shortcuts, Search actions, Help, Preferences and Agent | Keep menu actions, mnemonics, search results, shortcut scopes, connection status and Agent dock entry. The fixed workspace bar is separate from movable toolbars. Long paths elide in the middle with the full path accessible by tooltip and keyboard focus. |
| Evolve workflow toolbar | Keep Open, recent files, Save, Step, run count, Run, Stop, Force terminate and Refine in the workflow area with existing availability rules. Keep Reset layout, Focus console, restart and startup options reachable through their current actions. Preserve direct toolbar access for commands currently exposed there. |
| Model tree, viewport HUD and context menus | Tree at left, viewport in center. Keep tree editing, selection, camera controls, sections, display settings, named views and context-sensitive actions in their existing owners. Distinguish the tree from the right-side Model form. |
| Evolve tabified panels | Fixed order at right: Inspector, Evolution, Mesh, Selection, then Model, Display, Advanced Analysis, Files and Checkpoints. Use the existing full panel titles. Selecting a row opens or raises that dock. Selecting another row replaces the active form. A collapse control releases the form width and leaves its selector available. |
| Evolve Console and History | Two labeled buttons on the bottom edge remain visible when the drawer closes. Clicking either opens its content. Keep command input, prompt handling, multi-selection, recorded origins/outcomes and double-click replay. Ctrl+L opens Console and focuses input. |
| Design document and tasks | Document strip shows filename, save/apply state, Save, Undo, Redo and **Apply and open Evolve**. Beneath it, keep the six task tabs and their action groups listed below. Opening a task raises its associated panel. Raising that panel updates the active task, subject to the existing Sketch rule. |
| Design model and history | Keep Browser, feature context menus, viewport HUD, Section panel and bottom feature history. Preserve edit, reorder, suppress, selection and document Undo. A long history can scroll inside its strip. |
| Specialist panels | Keep Datafile and its editing controls, Checks, Map, Stability, Convergence, report/sweep views and Research at their existing task/action entry points. Keep available Window toggles and the Agent chip. Preserve lazy creation, detach, redock and close behavior. Opening a secondary tool leaves the primary workspace buttons visible. |
| Editor | Retain File, Edit, Navigate, Insert, Run and View groups, document tabs, Project, Outline, Bookmarks, source editor, split, minimap, math modes, model preview, session inspector and source/element navigation. Bottom destinations remain Problems, References, Engine output, Search and Console. Debug prompt controls remain attached to Console. Preserve contextual and keyboard-only editing commands. |
| Window layout | Keep Window toggles, detached docks, splitter sizes and Reset layout. A rail click on a floating panel raises it in place. Closing the panel clears its selected state. Reset restores the workspace’s default arrangement while preserving documents, engine state and command history. |

### Design task inventory

Every action in a group keeps its registered ID, form, capability rule and contextual availability. A group can fold into its existing named menu at compact widths. The task names themselves remain directly accessible.

| Task | Command groups | Primary destination |
| --- | --- | --- |
| Design | Create, Modify, Assign, Construct, Inspect, Study | Properties |
| Fluid | Place, Materials, Assign, Contact, Loads | Fluid setup |
| Mesh | Sizing, Preview | Design mesh settings |
| Study | Generate, Run, Check, Map, Monitor, Export | Study |
| Results | Report, Stability | Results |
| Research | Project, Replication, Agent, Report | Research |
| Sketch, while editing | Create, Modify, Constraints, Dimension, Finish | Active sketch and its tools |

The baseline is the live ribbon model. Reuse it for the task row, including late-added critical-point and research actions. Keep direct access to Finish sketch while a sketch is active. [Design ribbon model](../../../gui/ribbonmodel.cpp) · [Action descriptions](../../../gui/actions.cpp)

### Feature parity contract

The placement table covers the containers. The **per-action mapping** is inherited within each container: every current menu item keeps its menu path, every ribbon member keeps its task/group, each form field and context action stays with its panel, and every existing shortcut keeps its scope. The table above specifies the new entrance to each moved container. Existing coverage includes 219 operational rows and 81 authoring rows at this checkout, including reviewed exclusions. A coverage row can represent several controls. [Operational inventory](../../../gui/commands/coverage.csv) · [Authoring inventory](../../../gui/authoring/coverage.csv) · [Shell coverage](../../../gui/shell-coverage.csv)

Before replacing widgets, capture a real-window ledger with workspace, container, action ID or stable widget name, visible label, shortcut and scope, enablement reason, old path, new path, and baseline click count. Include registry actions, ordinary QActions, non-action buttons, dynamic menus, viewport context menus, lazy docks and Editor-local commands. Exercise empty, loaded, selected, sketch, debug, busy and disconnected states to populate conditional entries. Record existing exclusions explicitly. Compare with the post-change capture by stable ID and context. Every previously reachable item needs a working destination. Promoted direct controls must work without opening search, an overflow menu or the Window menu. Any increase in access cost for a frequent action requires a layout correction.

## Model continuity

The live model, Design document, and Editor buffers have different owners. A workspace click changes which tools and documents are visible. It sends zero model commands. The Evolve header follows the live engine in every workspace. Design and Editor each show the active document and its relationship to that engine. Distinguish **Unsaved** (disk state) from **Changed since apply** (source binding). An applied source can have a later simulation revision after evolution.

| Starting condition and gesture | Result visible to the user |
| --- | --- |
| Switch between any two workspaces with a running or edited model | Preserve engine generation, live revisions as work proceeds, open drafts, undo stacks and applicable camera state. Restore the destination’s panel, scroll, document and focus. Keep Stop and prompt handling reachable. |
| Enter Editor with a live datafile | Keep current buffers and caret. When the live file differs, show **Open live source** for a readable path. Focus an already-open matching buffer, preserving unsaved text. Explain missing or temporary source paths. Run-time geometry can differ from source. |
| Enter Design with an ordinary .fe | Show the current draft, if any, with its actual relationship to the live model. Offer Open design and New design. For a supported file carrying an embedded design, offer its existing open/import path and retain dirty-document handling. Arbitrary evolved surfaces have no implied editable design history. |
| Apply from Design | Reuse generation and disposable-engine validation, then the existing live load. Retain the Study Apply action for users staying in Design. The new combined action switches once its exact request and resulting engine generation match the intended document/hash. |
| Apply from Editor | Preserve existing Apply, validation, dirty-buffer and script workflows. Offer the combined destination for eligible model datafiles using the same Apply route. Keep script execution and selection execution in their own existing actions. |
| Error, cancellation, pending prompt or competing load | Keep the draft and expose the specific reason and diagnostics. Show the actual engine state, including “No live model” if a live load failed after replacement started. Release the pending operation on cancel, restart or superseding load. An old response cannot switch the user to Evolve. |
| Double click Apply, switch away during validation, or edit while it runs | Submit once. Track initiating workspace, input identity/hash and engine instance. Honor a newer navigation choice. If text changed, identify the version actually applied and leave the newer draft marked changed. |
| Open another model, restart the engine, or restore a checkpoint | Recompute the relationship from published generation and existing provenance. Invalidate stale picks, source bindings and results. Preserve unrelated drafts. Checkpoints keep their existing restore semantics. |

The transfer issue is user-reported. Capture its trigger before assigning a root cause. Test all six directed workspace transitions, direct file opening, Editor “select in Explore,” Design’s generated-file-to-Editor path and refresh after an external model load. Log origin, generation, revision, document identity, visible viewport owner and pending operation at each boundary. Distinguish an incorrect model load from a correct load displayed with stale geometry or status. [Editor integration](../../../gui/ideshell.cpp) · [Design generation and binding](../../../gui/fluid/designpanel.cpp)

## Graphics, sizing and interaction

- **Hierarchy.** Use native Qt Widgets and the system UI font. Keep document names prominent, action labels in sentence case and existing technical names and units intact. Workspace selection uses text plus a filled state. Task selection uses an underline. Use geometry-selection yellow only in the viewport. Keep warnings readable through text as well as color.
- **Icons.** Use a common outline family and consistent optical size. Distinguish Inspector (information), Evolution (step/run), Mesh (triangulation), Selection (target), History (clock with return arrow), and feature history (ordered features). Keep established domain symbols for contact lines, constraints and mesh operations. Use 16 logical px for selectors and browser items, 20 for HUD and 22 for ribbon actions. Render through Theme tokens in light, dark and system schemes. Give every icon-only control a tooltip, accessible name and visible keyboard focus.
- **Forms.** Use 12 px panel margins, 8 px row spacing, 16 px section gaps and 28 px controls. Align values and units. Keep exact engine strings selectable and copyable. From 300 logical px panel width avoid form-level horizontal scrolling. Below 360 px stack labels above fields. Tables and trees can scroll within their own frames.
- **Responsive priority.** Reserve space for workspace buttons, the four primary Evolve panel labels, bottom Console/History selectors and all Design tasks. Place the four Evolve primary rows above an independently scrollable secondary list on short windows. Let long filenames elide before controls disappear. Allow the task row to wrap at measured text widths. Wrap the document strip before clipping Apply. Let the active form collapse for viewport space. Use native splitter resizing. Preserve tool accessibility at laptop sizes including 1280×720 at 125% and 1366×768 at 150%.
- **Keyboard and focus.** Tab enters each selector, arrow keys move between sibling entries, Enter activates and Escape returns focus from a transient menu. Reuse existing shortcuts, including F10 Step, F5 Run, Shift+F5 Stop, Ctrl+R Refine and Ctrl+L Console in their current contexts. Do not intercept source-editor keystrokes or prompt input. Restore the previous valid focus target on return. Announce selected task, active document and apply outcome to assistive technology.
- **View and layout persistence.** Store active panel, drawer, widths and visibility per workspace; clamp restored geometry to the current monitor. Keep existing object names and dock state where compatible. Read old layout keys, restore compatible docks, then apply defaults for new selectors. Write a versioned layout only after successful restoration. A monitor/DPI change or stale layout must leave Reset layout and the workspace switcher reachable.

The baseline chrome specification supplies state colors and measurements. D-174 retains Design’s action-backed ribbon, D-211 couples task selection to docks, and D-238 defines Editor ownership. The clipped Evolve tabs and relocated workspace switch provide the concrete reason to revise the shared-switch and dock-tab portions of the chrome spec. Record the accepted delta in the decision log at implementation. [Chrome specification](../chrome-spec.md) · [GUI decisions](../DECISIONS.md)

## Implementation sequence

| Stage | Change and code ownership | Exit gate |
| --- | --- | --- |
| 1. Capture baseline | Record the control ledger, old layouts and click counts. Reproduce transfer scenarios with an ordinary .fe, an embedded Design file and a dirty Editor buffer. Save paired screenshots at fixed model, camera, size and theme. | Each migrated control has an owner, ID/path and destination. Classify any observed transfer failure with captured state. |
| 2. Shared workspace navigation | In Shell and Editor integration, give user, file-open, selection, startup and programmatic transitions one workspace-selection entry point. Put a persistent labeled selector above workspace-specific ribbons. Migrate direct lookups of the workspaceMode combo, including Design dirty-state updates and verify routes. Keep centralized mode entry/exit and layout restoration. | All six directed switches work by mouse and keyboard. Measured button coordinates match across pages. Passive switches introduce zero command-history entries. |
| 3. Evolve panels and drawer | Use existing dock instances and actions. Keep the selector independent of the active dock’s visibility. Implement fixed primary rows, the scrollable secondary group and bottom Console/History selectors. Migrate and restore saved dock positions. | One click opens each primary panel and either drawer from collapsed, docked and restored layouts. Floating panels raise correctly. Replay sends one recorded command. |
| 4. Design and Editor | Move Design’s workspace selector out of its ribbon. Generate task rows from Ribbon::build, including contextual Sketch. Preserve task/dock synchronization, feature history and document controls. Place Editor under the common header while retaining its group, shortcut and console routing. | Every action has a counterpart in the ledger. Exercise all six Design tasks, Sketch entry/finish, Research, History editing, Editor groups, debug input and detach/restore. |
| 5. Model handoff | Bind the document strip and combined apply action to existing state, Apply and completion paths. Use request identity, engine identity and generation to resolve async completion. Keep source validation in the disposable engine. Keep design edits in Shell::applyDesignEdit, and model commands in the shared dispatcher. | Successful, failed, superseded and cancelled transfers show the correct document and live model. One click submits one load. A stale callback cannot redirect navigation. |
| 6. Visual pass and release | Update themed icons, focus/selected/disabled states, responsive forms and accessible names. Update chrome spec, guide, coverage locations and decision record. Build both native targets and run the production verification matrix. | Keyboard-only and DPI checks pass. Compare baseline and candidate inventories. Resolve access regressions before packaging and installed-app verification. |

### Verification evidence required for implementation

Use the pinned native kits and real-window regression runner. Add a workspace-navigation and feature-access route to the route list. Reuse workflow, usability, actions, selection, design-workspace, design-layout, design-interaction, design-save-follow, design-datafile, ide-session, ide-port-chrome, ide-math and critical-point for affected behavior. Run the GUI unit suite, CLI smoke, full route matrix and installed package checks before release. Keep known baseline failures separately identifiable.

At 100%, 125%, 150% and 200% scaling, capture the effective logical window size, theme, workspace, keyboard focus, clipped widgets, primary target coordinates and click counts. Cover a dark and a light scheme, desktop and compact layouts, wrapped Design tasks, and an old saved layout with a detached panel. Prove every permanent task is visible and actionable, Ctrl+L targets the correct input and opening History takes one click after collapse.

For continuity checks, compare the model path, generation, revision, command history and selected identity before and after idle page switches. Compare the applied bytes, source binding and first authoritative state after explicit Apply. Run controlled evolution on the same fixture through the existing route and candidate UI. Require identical dispatched commands and engine-reported values under identical settings. Record compact checks and summaries under the existing validation tree. These are implementation gates; the HTML review file is a layout prototype. [Validation guidance](../validation.md) · [Registered routes](../validation/regression-routes.txt) · [Protocol contract](../protocol.md)
