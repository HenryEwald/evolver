# Surface Evolver integrated GUI plan

Status: reviewable implementation plan; this planning task does not implement it.
Prepared: 2026-09-14. Repository inspected at `fefab06` (Surface Evolver 2.30c).

## 1. Outcome and decisions

Build a single desktop workspace containing the surface viewport, a fully usable
Evolver command console, and discoverable graphical controls for the engine's
built-in capabilities. Existing datafiles and scripts remain usable. A user can
alternate between typing and clicking without creating two competing model states.

Visual model construction and visual programming for custom scripts are required
parts of the complete GUI, including graphical expression and selector editing.

The implementation sequence below is divided into bounded phases for **fresh
Codex Sol sessions**. Each phase has a deliverable and an acceptance gate. Later
sessions consume files in the repository, not the previous session's chat.

The user has accepted the platform, framework, visual-authoring scope and visual
programming style. The dockable layout is the working assumption; its question
has not yet received an answer:

| Decision | Status and choice | Design consequence |
| --- | --- | --- |
| First release platform | **Accepted:** native Windows desktop | Native engine feasibility is an early gate; the final installer must run without WSL. Preserve the existing Unix CLI. |
| Workspace | **Proposed:** scientific desktop with dockable console, model tree, inspector, and toolbars | A simpler layout can use the same architecture, showing task panels on demand. |
| Framework and integration | **Accepted:** Qt 6 Widgets, C++ GUI, separate C engine process | Isolate legacy C recovery and provide an embedded OpenGL viewport. |
| Meaning of full GUI | **Accepted:** include a visual model builder and visual programming for custom scripts | The authoring sessions in section 10 are required before full release. A source editor alone does not meet scope. |
| Visual programming | **Accepted:** structured blocks and visual expressions, synchronized with generated source | Map visual structure to Evolver control flow and preserve meaningful text/visual round trips. |

Recommendation: prove Windows engine feasibility early, then finish one usable
workflow before expanding command coverage and visual authoring. There is no
need for cloud services or an account to use the application.

## 2. Evidence from this checkout

| Area | Existing implementation | Design implication |
| --- | --- | --- |
| Build | [root CMake](../../CMakeLists.txt), [source CMake](../../src/CMakeLists.txt) | One executable, explicit source list, GLUT/OpenGL/pthreads, optional METIS. Native MSVC is not configured. Windows support needs a measured feasibility phase. |
| Command execution | [tmain.c](../../src/tmain.c), `exec_commands()`; [command.c](../../src/command.c), `old_menu()` | Preserve the existing interpreter and its input semantics. |
| Input/output and recovery | [userio.c](../../src/userio.c), `prompt()`, `outstring()`, `erroutstring()`, `kb_error()` | Nested prompts, file input, output redirection, and `longjmp` recovery need explicit bridge handling. A simple prompt-text scraper is insufficient. |
| Rendering | [graphgen.c](../../src/graphgen.c), [extern.h](../../src/extern.h), `struct graphdata` and rendering callbacks | Reuse geometry generation, including model-dependent display processing, through a snapshot backend. |
| Display lifecycle | [grapher.c](../../src/grapher.c), [glutgraph.c](../../src/glutgraph.c), [display.c](../../src/display.c) | GLUT has its own loop/thread; graphics commands have a separate prompt; exporters temporarily replace callbacks. Integrating these is more than placing an existing window inside another. |
| Language inventory | [datafile.lex](../../src/datafile.lex), [command.yac](../../src/command.yac), [single-letter manual](../../doc/single.htm), [commands manual](../../doc/commands.htm), [toggles](../../doc/toggle.htm), [graphics manual](../../doc/graphics.htm) | Build a reviewed coverage registry from documentation and source. Parser keywords alone do not describe usable operations. |
| Verification | [smoke.cmake](../../scripts/smoke.cmake), [smoke.cmd](../../scripts/smoke.cmd) | Existing smoke is a useful minimum, but does not establish numerical equivalence or GUI correctness. |

Specific compatibility findings:

- Single-letter commands are case-sensitive and can be redefined by a datafile.
- Commands may request more lines, parameter values, a graphics command, or a new
  datafile. These are different input states.
- `q` leaves a surface before a subsequent `q` exits the datafile prompt.
- `REAL` and packed, oriented element IDs have configurable representations.
- Graphics generation can modify bookkeeping and even expand color attributes;
  do not assume it is a pure, thread-safe query.
- `recalc()` updates display before completing some energy work. The bridge must
  defer publishing coherent state until an appropriate safe boundary.

## 3. Workspace and interaction design

Default layout (all docks can be resized; the layout can be reset):

```text
+------------------------------------------------------------------------+
| File  Model  Evolve  Mesh  View  Analysis  Scripts  Window  Help          |
| Open  Save snapshot | Step  Run [10]  Stop | Refine | Search actions     |
+------------------+----------------------------------+------------------+
| Model tree       |                                  | Inspector        |
| Parameters       |           3D viewport            | Selection        |
| Constraints      |                                  | Coordinates      |
| Boundaries       |  axes / selection / view controls| Attributes       |
| Quantities       |                                  | Constraints      |
| Bodies           +----------------------------------+                  |
| Element lists    | Console | Problems | History      | Context actions  |
| Procedures       | Enter command: g 10              |                  |
|                  | energy and command output        |                  |
+------------------+----------------------------------+------------------+
| Ready / Running / Input needed | Energy | Volume error | Mesh counts    |
+------------------------------------------------------------------------+
```

Use ordinary readable widgets, system font scaling, keyboard navigation, clear
focus, and accessible labels. Selection and errors use labels/icons as well as
color. The initial layout should remain useful at 1280 x 800 logical pixels;
collapse optional docks at smaller sizes. Avoid a toolbar containing hundreds
of commands. Expose common workflows directly and advanced operations through
searchable, categorized task panels.

| Surface of the UI | Contents and behavior |
| --- | --- |
| Console | Persistent transcript, command history/search, completion, multiline entry, normal Evolver prompt responses, copy/paste, Stop shortcut, and links from diagnostics to source. Output never steals typing focus. |
| Viewport | Orbit, pan, zoom, fit, standard views, projection, edges/faces, lighting, colors, labels, selection, clipping/slicing, periodic display, and saved views. |
| Model tree | Parameters, constraints, boundaries, energies/quantities, bodies, attributes, and user procedures. Large element collections open paged/filterable tables. |
| Inspector | Current selection, orientation where relevant, editable properties, constraints and boundary membership, and valid contextual operations. Expressions remain allowed in appropriate numeric fields. |
| Evolution panel | Step/run count, optimization settings, scale controls, convergence criteria, progress, and cooperative Stop. |
| Mesh panel | Whole-model and selection-based refinement, equiangulation, averaging, deletion and supported topology operations, with an explicit scope summary. |
| Analysis panel | Energy/quantity values, body targets and residuals, consistency checks, plots, and tabular export. |
| Authoring workspace | Model-construction tools and a visual program editor with expression/selector builders, generated source, diagnostics and local manual. The text editor is an equal entry point. Unsaved source, authoring documents and runtime surface changes have separate indicators. |
| Action search | Search by plain-language task or Evolver spelling. Results open an executable action or a guided form with parameter help and a command preview. |

Rules that make typing and clicking interchangeable:

1. Every model-changing UI action submits to the same engine executor as console
   input. Show its actual Evolver command in History, with an optional preview.
2. The engine owns model truth. After typed commands, scripts, errors, and GUI
   actions, reconcile inspectors and controls from versioned engine state.
3. During a nested prompt, input answers that prompt. Model actions are disabled
   or held explicitly until a main-command boundary; they must never become an
   accidental answer to a question.
4. Preserve the graphics prompt entered by `s` inside the same console. Route its
   display operations to the embedded viewport; honor the meaning of `q` there.
5. Prefer documented explicit commands for built-in buttons. A control intentionally
   bound to a redefinable letter must show the current binding. If there is no
   equivalent explicit command, disclose and honor the active binding rather than
   silently claiming built-in semantics. Built-in dispatch beyond this requires a
   separately documented engine API; do not secretly bypass user definitions.
6. View dragging is locally previewed for responsiveness. Commit the resulting
   camera state through the bridge at a valid boundary, using Evolver's view
   conventions. Typed view changes, saved datafiles, and exports must agree.
7. Changing a parameter requires Apply/Enter; dragging a slider must not enqueue
   hundreds of numerical operations. Show pending versus applied values.
8. Keep source Save, runtime Save Snapshot, and workspace Save distinct. A viewport
   screenshot is separate from an Evolver geometry/vector export.

Example acceptance journey: open `cube.fe`, run ten steps with a button, type `r`,
see counts and viewport update, inspect a body, edit its target, run again, see
the residual update, save a snapshot, and reload it in the original CLI.

## 4. Architecture

```mermaid
flowchart LR
    Console[Command console] --> Dispatch[One command dispatcher]
    Forms[Toolbars and guided forms] --> Dispatch
    Editor[Text and visual program editors] --> Dispatch
    Dispatch --> Bridge[Versioned local protocol]
    Bridge --> Engine[Isolated Evolver C process]
    Engine --> State[State, output, prompts and diagnostics]
    Engine --> Geometry[graphgen snapshot backend]
    State --> Models[GUI state models and panels]
    Geometry --> View[Qt embedded OpenGL viewport]
```

### Technology and build boundary

Use Qt 6 Widgets for the shell and C++ code confined to `gui/`. Qt supplies
[dock widgets](https://doc.qt.io/qt-6/qdockwidget.html), an
[embedded OpenGL widget](https://doc.qt.io/qt-6/qopenglwidget.html), and
[child-process support](https://doc.qt.io/qt-6/qprocess.html). These are a good fit
for the proposed desktop workspace; that recommendation is a design judgment.
Select and pin the exact Qt release and compiler during the feasibility phase
using Qt's [platform matrix](https://doc.qt.io/qt-6/supported-platforms.html).

Keep the numerical engine in C and retain the existing CLI target. Add an
`evolver-engine` target using the same numerical sources and a bridge/display
adapter without starting GLUT. Audit GLUT-provided globals and functions rather
than assuming removing one file creates a headless build. Keep GUI configuration
optional; normal CLI users should not need Qt. Portability fixes must be isolated,
motivated by captured diagnostics, and avoid unrelated numerical modernization.

Do not embed the GLUT operating-system window. Do not migrate the engine to C++
to make it a Qt object: C recovery jumps must not cross C++ object lifetimes.
Do not require a Python runtime for the shipped application.

### Engine protocol and scheduling

- Use a private local control connection, with a versioned, length-prefixed
  envelope. JSON is suitable for small control/state messages; geometry uses
  bounded binary chunks. Specify encoding, byte order, size limits, and protocol
  compatibility. Select a small C serialization dependency in phase 04.
- Keep stdout/stderr as transcript channels so existing redirection, pipes, and
  direct diagnostic writes cannot corrupt protocol framing. Attach execution IDs
  to structured engine events. Do not infer authoritative ordering between two
  independently captured text streams.
- Initial message families: hello/capabilities, submit input, reply to prompt,
  command started/finished, input needed, diagnostic, state invalidation/snapshot,
  display snapshot, query selection, cancel request/acknowledgment, and shutdown.
- Include session ID, request ID, model generation, and state/geometry revision.
  Prompt replies reference a unique prompt ID and input context. Chunked geometry
  becomes visible only when the complete matching snapshot is received.
- A single owner executes interpreter/model operations. Existing internal
  numerical worker threads may remain; the GUI and IPC receiver never manipulate
  `web` or call the parser concurrently. A receiver can enqueue input and set a
  correctly synchronized cancellation request, with no interpreter calls.
- Completion means control has returned to the expected interpreter boundary,
  not that an input line was sent or a recognizable string appeared on stdout.
  Continuation, nested scripts, graphics mode, subshells, and model loading need
  explicit state transitions. Preserve existing long-input chunking semantics.
- Recoverable errors must unwind bridge execution bookkeeping too. Restore any
  overridden callbacks, discard incomplete snapshots, clear stale queued prompt
  answers, and publish the resulting actual state. Partial model mutation is
  possible: never label a failed command as automatically rolled back.
- Stop must reach a running engine independently of the command queue. Connect
  it to verified cooperative break checks. Report “Stopping…” until acknowledged;
  some operations may not have a quick safe interruption point. Force termination
  is a separate recovery action, never an implementation of ordinary Stop.
- Drain output asynchronously, limit in-memory transcript and snapshot queues,
  and coalesce superseded display updates. Preserve diagnostics and completed
  command records. Do not let the engine block indefinitely when a GUI closes.
- Spawn with an explicit executable and argument list, not a shell command.
  Define working directory, `EVOLVERPATH`, paths with spaces/non-ASCII characters,
  EOF, crash, protocol mismatch, and orphan-process cleanup behavior.

### State, rendering, and selection

Use the rendering callbacks after Evolver's established geometry processing.
Capture vertices/edges/triangles, normals, front/back colors, visibility flags,
and source element identities. Audit which transformations `graphgen` performs
and which the GLUT backend performs; specify one coordinate-space contract to
prevent double wrapping, clipping, or camera transforms. Curved elements and
higher-dimensional models use Evolver's supported display tessellation/projection,
not a second numerical geometry implementation in the GUI.

Snapshots are immutable after publication. Run their generation at safe engine
boundaries; do not reuse temporary pointers once a command or recovery frees them.
Guard exporter callback replacement and restore it on every recovery path.
Graphics-only approximation must never be written back as simulation geometry.

Represent element IDs as typed, oriented values without truncation and include a
model generation to avoid accidentally selecting a recycled ID after a reload.
Map picked rendered copies back to their source element and transformation.
Synthetic clipping/tessellation points without an editable source identity must
be marked as such. Revalidate selections after every topology change.

Transmit authoritative numeric values as round-trippable decimal strings with
precision metadata, including explicit non-finite-value handling. GUI display
rounding must not change values on a no-op edit. Rendering may use reduced
precision buffers with documented origin/scale handling; edits never use those
buffers as authoritative coordinates. Query element properties on demand rather
than sending the whole model after every command.

The first implementation may conservatively invalidate all visible state after
each command. Add selective invalidation only after profiling and correctness
checks. Never poll by issuing commands such as `recalc` that alter solver state.

## 5. What “full GUI” means and how to measure it

Maintain `gui/commands/coverage.csv` with one row per user-facing operation,
reviewed against source and local manual. Required columns:

```text
id, category, engine_spellings, source_reference, manual_reference,
availability, input_context, parameter_schema, ui_location,
implementation_status, acceptance_evidence, exclusion_reason
```

Cover single-letter commands, general commands, toggles, graphics menu/prompt
actions, startup settings, exports, datafile declarations, parameters, quantities,
boundaries/constraints, attribute assignment, selectors, and procedure execution.
Classify grammar constructs, constants, aliases, and mathematical functions
separately: a keyword is not necessarily a distinct action. Model-dependent and
optional-build capabilities remain visible with an explanation when unavailable.
Deprecated/nonfunctional operations should be identified accurately, not recreated
just to improve the percentage.

Three presentation levels share the same registry:

1. Frequent actions: dedicated controls and contextual menus.
2. Advanced actions: categorized forms with named parameters, selectors,
   defaults, validation, help, and an exact command preview.
3. User programs and formulas: visual control-flow/procedure blocks, expression
   and selector builders, symbol/function browser and templates, alongside an
   integrated text editor. Support custom programs through composable language
   constructs, not only a fixed set of prebuilt macros.

A search result that only pastes a raw command into the console does **not** count
as guided UI coverage. Formula fields may accept expressions, but the surrounding
operation, target selection, and parameters must be discoverable without knowing
command syntax. File-time declarations and mathematical expressions need visual
editors for the agreed full-authoring scope. Track source-only declarations and
opaque code blocks as outstanding visual coverage, not as fully visual editing.

Full-release gate: every inventory row is implemented and demonstrated, an alias
of a demonstrated action, unavailable with an accurate capability reason, or an
explicitly reviewed exclusion. Publish the denominator and exclusions. Source-only
workflows are reported separately. Any exclusion that narrows the agreed scope
needs a user decision; do not silently change the definition of completion.

## 6. Recovery, projects, and performance

Start with one active model per workspace. Additional top-level workspaces can
eventually each own one engine process; do not attempt multiple global surfaces
inside one engine. A workspace file stores layout, recent paths, view settings,
history references, and checkpoint metadata. `.fe` and `.cmd` remain portable.

Do not promise arbitrary Undo. Audit ASCII dump/reload coverage, random state,
procedures, optimizer history, include files, and external side effects first.
Provide labeled checkpoints and restore only for the validated state subset.
Record dependencies and engine/build settings. Replay may be nondeterministic
and cannot reverse a file write or shell side effect. Confirm ordinary destructive
file replacement/force-stop operations at the point of use, without adding modal
confirmation to every harmless control.

Proposed performance acceptance targets, to calibrate in phase 01 on named
hardware and fixtures (targets, not measured claims):

- UI input and Stop acknowledgment processing remain responsive during long
  solver operations; target under 100 ms for GUI handling, separately report
  actual engine cancellation latency.
- Smooth orbit/pan on the agreed typical dataset, target 30 frames/s or better.
- Small-model state appears within 250 ms of a completed command when the engine
  is idle; benchmark serialization, transfer, upload, and rendering separately.
- Large models have bounded queues, paged element tables, and optional reduced
  display detail with visible status; numerical accuracy is unchanged.
- Publish headless CLI versus bridge timings. Optimize measured overhead before
  introducing deltas, shared memory, or elaborate caching.

## 7. Session-sized implementation phases

Follow the order below. Each numbered phase starts in a new Codex Sol session.
Each session implements only its card, passes its gate, and writes the handoff.
If a gate exposes another bounded work package, create a numbered continuation
card before ending; do not declare the phase complete or start unrelated work.

The base sequence is **38 sessions plus coverage/authoring continuation batches**:
24 core phases and 14 required authoring phases inserted before coverage closure.
This is work
decomposition, not a guarantee of wall-clock time or that every unknown fits one
session. The highest-risk boundaries are tested before broad UI construction.

| Phase | Deliverable and bounded work | Acceptance gate |
| --- | --- | --- |
| 01 — Scope, inventory, baseline | Record user decisions; inventory operations and classify coverage; create architecture decisions, state-machine draft, representative fixtures, and before-change numerical transcripts. Capture toolchain/hardware and current build result. | Every capability family has an inventory owner/category; the existing build/smoke result and baseline energies/residuals are recorded; known toolchain failures are explicit. |
| 02 — Native engine feasibility | Attempt a minimal native Windows engine build, audit platform macros, threading and GLUT coupling, and isolate required portability fixes. Preserve the Unix CLI build. Select a working native C toolchain from evidence; Qt and the separate engine need not share an ABI. | Native engine starts, loads `cube.fe`, evolves/refines, dumps/reloads, and exits without requiring a graphics window. Compare to the baseline with stated tolerances. If feasibility fails, document actual diagnostics and create bounded porting continuation cards; changing the accepted native Windows requirement needs a user decision. |
| 03 — Desktop feasibility and layout | Add optional Qt GUI build and a disposable/provisional shell with real docking, console input, inspector, and a simple OpenGL scene. Pin Qt/compiler and document build steps. | Shell builds and opens on the selected platform; docking, focus, DPI, and a real GPU context work. CLI configuration still works without Qt. Capture a layout screenshot for review. |
| 04 — Protocol contract and harness | Finalize envelope/schema, message limits, versions, state transitions, cancellation route, and C encoding dependency. Add mock engine/client fixtures and malformed/truncated-message tests. | Fragmentation, Unicode, oversized messages, mismatch, disconnect, and interleaved output do not corrupt framing or hang the harness. Freeze protocol v1 before panel work. |
| 05 — Real command bridge | Connect engine input/output and the dispatcher for startup, load, ordinary commands, and explicit completion. Add the headless display adapter and lifecycle wiring as needed. | Real GUI console runs `g 10`, `r`, `g 10`, reports correct completion and results, and shuts down cleanly. CLI semantics and smoke still pass. |
| 06 — Input modes, errors, and Stop | Complete multiline and nested prompt handling, graphics prompt, subshell/file input, error recovery, cancellation, EOF and crash states. Keep recovery cleanup entirely within C. | Valid command works after syntax/recoverable error; prompt-looking output does not fool state; a long run can stop at a safe point; startup failure and worker crash leave a usable GUI. |
| 07 — Authoritative state | Add capability queries, model generations/revisions, summary values, parameter/quantity metadata and invalidation. Query state at safe boundaries without changing numerical behavior. | Typed commands and errors update counts, values, and capability enablement accurately; stale replies are ignored; no-op numeric editing preserves precision. |
| 08 — Geometry capture | Implement the `graphgen` snapshot backend and source-ID/transform mapping, without GUI interaction features. Add snapshot fixtures and cleanup tests. | Cube/string/periodic/curved samples produce finite, correctly mapped primitives. Export callbacks and state recover after an induced capture failure; incomplete snapshots are never published. |
| 09 — Integrated viewport | Consume complete snapshots in QOpenGLWidget; implement basic faces/edges, camera controls, fit, and redraw. Establish camera synchronization. | The cube evolves in the same window as its console; typed graphics/view commands agree with pointer navigation; no GLUT window opens in bridge mode. |
| 10 — First complete workflow | Add Open, Save Snapshot, Step, run count, Stop, Refine, energy/residual status, basic history, busy/input-needed states and recent files. | Complete the example journey in section 3 and reload the saved surface in CLI. This is the first usable milestone, not the full GUI release. |
| 11 — Action registry and guided forms | Build shared action metadata, action search, form generation, parameter validation, command preview, manual links, and capability filtering. Convert the first workflow controls to this shared path. | Test numeric/expression, enum, file, element-selector and repeat-count forms. An unknown/disabled capability is explained; redefinable letters are handled truthfully. |
| 12 — Selection and inspector | Implement picking, source-element resolution, orientation display, paged element browsing, property queries, and supported attribute edits. | Pick/edit fixtures with overlapping periodic copies and curved surfaces; deleted/recycled IDs cannot affect the wrong element; UI and typed edits reconcile. |
| 13 — Evolution controls | Add verified first-order solver/scale settings, conjugate-gradient controls, convergence stopping and history plots. Limit scope to first-order evolution. | GUI actions and equivalent typed commands produce matching energies and constraint residuals on cube and mound; thresholds, Stop, and plotting do not alter solver execution. |
| 14 — Mesh operations | Add refinement/equiangulation/averaging and supported deletion/pop operations with whole-model/selection scope. Split off a continuation if an operation family needs engine changes. | Representative selected/whole-model operations preserve documented topology/orientation invariants; checks run; selection refreshes after topology changes. |
| 15 — Parameters, bodies and constraints | Add structured parameter/body editors, volume/pressure controls, constraint and boundary inspection/assignment, with representation-specific availability. | Changes match typed operations; fixed vertices, parameterized boundaries and volume constraints behave correctly. Clearly separate runtime edits from source declarations. |
| 16 — Quantities and advanced analysis | Add quantity/method-instance inspection and supported settings, Hessian/second-order operation forms, and consistency/diagnostic workflows. Use the registry; do not implement new numerical methods. | A named-quantity case and a Hessian workflow match CLI results; missing METIS/other optional capabilities are represented accurately. |
| 17 — Advanced display fidelity | Complete clipping/slicing, periodic modes, front/back colors, labels, projections, higher-order display and remaining supported graphics controls. | Compare against legacy display/export fixtures; clipping and wrapping occur once; oriented colors and source selection are correct. Record any unsupported graphics capability explicitly. |
| 18 — Source editor and procedures | Add `.fe`/`.cmd` tabs, syntax support, local help, symbol/function assistance, run selection/file, procedure forms, and diagnostics. Avoid writing a second Evolver parser. | Existing sample scripts run unchanged; includes and working directories resolve correctly; source errors navigate to the correct file/line; unsaved editor text is distinguished from engine state. |
| 19 — Files, exports and reproducibility | Add all supported export forms, history-to-script export and workspace persistence. Audit what dump/reload actually preserves; document checkpoint scope. | A saved script executes in CLI; exported fixtures open/validate; source, snapshot and workspace saves cannot be confused; camera/export state agrees. |
| 20 — Checkpoints and recovery | Implement validated checkpoint creation/restore, crash restart, recovery choices and bounded autosave policy. Do not implement generic inverse-command Undo. | Restore an evolved/refined fixture within documented fidelity; corrupt/incomplete checkpoints are rejected; external side effects are never claimed to be reversed. |
| 21 — Coverage closure batches | After V01–V14, generate numbered cards `21a`, `21b`, etc. from unfinished operation and authoring inventory rows; each new session handles one family and at most 8–12 comparable operations, fewer for complex forms. Include startup controls, declarations, selectors and uncommon command/language families. | Each card supplies visual behavior, engine equivalence evidence, help links and updated coverage. Continue new sessions until the full-release gate in section 5 is met for both operation and visual-authoring coverage. A generic raw-command or raw-code box does not close a row. |
| 22 — Usability and performance | Run keyboard-only and expert/novice journeys, DPI/layout checks, output stress, large-mesh profiling and queue/memory checks; optimize measured issues. | Record observed times and memory against section 6 targets. All core workflows work without mouse-only access; heavy output and long solves leave controls responsive. |
| 23 — Packaging and clean-machine install | Package GUI, engine, sample models and offline help for native Windows. Resolve assets without relying on a developer shell's EVOLVERPATH; include dependency/license notices. | Install/run on a clean Windows machine without development tools or WSL; paths with spaces/non-ASCII characters, launch, save/reload and uninstall behave correctly. |
| 24 — Release audit and user guide | Run the full acceptance matrix, publish coverage/exclusions, produce GUI tutorials for common tasks and a terminal-to-GUI reference, and finalize the release checklist. | Numerical comparison, CLI smoke, GUI journeys, recovery, coverage and install gates pass on the selected matrix. Report remaining limitations and secure approval for any scope reduction before calling the GUI complete. |

Dependency summary: 01–09 establish the integration; 10 delivers the first usable
workspace; 11 enables efficient feature expansion; 12–20 develop capability
families; **V01–V14 implement required visual authoring**; 21 closes measured gaps;
22–24 validate and ship. Keep development
sequential across fresh sessions unless the user explicitly requests delegation.

The first user-review milestones are phase 03 (workspace layout), phase 10
(unified console/viewport workflow), V05 (construct and evolve a model visually),
and V13 (custom visual program with CLI reproduction). Review these concrete
results before expanding adjacent features; existing accepted choices do not need
to be approved again. A changed product behavior or scope should be presented as
a specific decision with its consequences.

## 8. Handoff contract for every fresh Codex Sol session

Create these planning/tracking files in phase 01, after reading any applicable
directory instructions. This proposal is the only file added during planning.

```text
GUI_PLAN.md                         approved design and phase map
planning/gui/DECISIONS.md            accepted decisions and rationale
planning/gui/STATUS.md               current phase, results, next card, blockers
planning/gui/protocol.md             exact protocol/state/coordinate contracts
planning/gui/validation.md           fixtures, environments, tolerances, results
planning/gui/sessions/01.md ...      one bounded task and handoff per session
gui/commands/coverage.csv            capability inventory and completion evidence
gui/authoring/coverage.csv           declarations, program constructs and expressions
```

Each session card contains objective, prerequisites, relevant files, intended
deliverables, exclusions, acceptance commands/manual steps, and completion
evidence. At its end record changed files, checks actually run, observed results,
known failures, protocol/schema changes and the exact next session. Include commit
identity when available; do not require a commit or touch unrelated user changes
just to make a handoff.

Reusable start prompt:

```text
Implement phase <ID> of GUI_PLAN.md using Codex Sol.
Read root AGENTS.md, relevant directory AGENTS.md and CLAUDE.md sections,
planning/gui/DECISIONS.md, planning/gui/STATUS.md and this phase's session card.
Inspect git status first and preserve unrelated work and Claude configuration.
Implement this phase only, preserving existing datafile and CLI behavior.
Reuse the established protocol and action registry; do not redesign accepted
decisions without evidence of a concrete incompatibility. Ask a focused question
if such a decision is needed while continuing independent work.
Run the phase gate and required repository validation. Record actual results,
limitations and the next bounded task in the handoff files. Do not label an
incomplete or blocked gate as passing. Do not start the next phase in this session.
```

This avoids repeatedly rediscovering architecture, accumulating undocumented
assumptions, and asking later sessions to infer state from a long conversation.
Session boundaries describe deliverables rather than arbitrary token budgets.

## 9. Validation matrix

Executable changes always require the repository build and smoke instructions,
plus a relevant sample. For numerical equivalence, compare identical commands,
inputs, random settings, precision, optional libraries and thread count on CLI
and bridge builds. Record energy, body/quantity constraint residuals, element
counts, consistency results and absolute/relative tolerances. Establish tolerances
from baseline behavior in phase 01; do not invent one universal tolerance for all
models. GUI/transport changes are expected to preserve numerical results.

| Area | Representative checks |
| --- | --- |
| Basic evolution | `fe/cube.fe`, `fe/mound.fe`; `g 10`, `r`, `g 10`; identical run through console and forms. |
| Strings and topology | `fe/knotty.fe`; source IDs, edges, appropriate operations and consistency checks. |
| Periodicity | `fe/twointor.fe`; display modes, wrapping, volumes and picking rendered copies. |
| Curved elements | `fe/quad.fe`, `fe/qmound.fe`; a short documented Lagrange case derived from `fe/cube.fe` or `fe/cat.fe`, not an unattended full high-order demo. |
| Higher dimensions | `fe/simplex3.fe`; supported projection/display semantics and accurate capability limits. |
| Scale | `fe/100grain.fe` and a deterministically refined fixture with recorded size; transfer/render latency, memory and paged tables. |
| Command semantics | Multiline input longer than the current line buffer, nested reads, prompt replies, letter redefinition, history, graphics mode, EOF, `q` semantics, output redirection and pipes. |
| Recovery | Invalid command, bad datafile, missing include, failed export, error during snapshot, interrupted solver, worker exit, lost transport, partial message and stale response. |
| Persistence | Source save, dump/reload, workspace restore, checkpoint fidelity, external dependencies and scripts replayed by the original CLI. |
| UI | Keyboard focus, selection, live console synchronization, pending edits, busy state, high DPI, supported OS graphics contexts and clean install. |

Protocol tests should verify framing and scheduling invariants, not duplicate
implementation details. Numerical comparisons and end-to-end workflows carry
more weight than isolated widget snapshots. Use a few stable visual fixtures,
not a screenshot baseline for every minor control.

Required repository commands, in the supported Unix/WSL/Cygwin environment:

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -P scripts/smoke.cmake
git diff --check
```

Native GUI/engine commands are defined and recorded by phases 02–03. Use separate
Windows and Linux build directories/caches; account for the legacy fixed
`bin/evolver` output path when keeping before/after binaries. Copy baselines to
distinct named locations before a rebuild. Do not overwrite one platform's
artifacts with another's during comparison.

Documentation-only planning work requires path/link checks and `git diff --check`,
not an engine rebuild. GUI graphics validation needs a real supported graphics
session; report headless-only validation honestly.

## 10. Required visual model builder and programming environment

These features are part of the user's accepted scope. Execute V01–V14 in order
after phase 20 and before phase 21, each in a fresh Codex Sol session. Expand the
authoring coverage inventory in phase 01, so omissions are visible from the start.

### Model builder

Provide an **Author** workspace beside the **Explore/Evolve** workspace, sharing
the viewport, selection and inspector. Author mode adds construction tools and
model settings; changing modes must not silently reload or overwrite a surface.

- Create from an empty document or a small verified template library: strings,
  planar patches, closed surfaces and periodic examples.
- Create/move vertices numerically or with constrained viewport tools; connect
  edges, assemble oriented facet loops, and group oriented facets into bodies.
  Include coordinate tables for higher-dimensional data rather than forcing all
  models into a 3D mouse workflow.
- Expose fixed status, attributes, boundaries and constraints through selection
  tools and structured forms. Preview orientation/normals and show invalid loops,
  duplicate references and unsupported incidence before applying.
- Edit model representation/order, dimensions, periods/symmetry, parameters,
  quantities/method instances, integrands and initial read-section programs through
  guided editors and visual expressions. Complex families receive dedicated
  coverage continuation cards, not a permanently hidden source-only escape hatch.
- Keep a structured authoring document with stable authoring IDs. Map those IDs
  to engine IDs per generation; they are not interchangeable after refinement.
- Generate readable `.fe` source and validate it in a disposable engine process.
  Preview must not execute candidate code in the active simulation. Applying an
  authored document explicitly starts/reloads the selected simulation.
- An evolved snapshot can become a new authoring document after validated import.
  It cannot reconstruct the original construction history or procedural generator.

### Visual programs and expressions

Accepted style: a vertical sequence of readable blocks, nested bodies for
loops/conditions, separate procedure/function tabs, and expression trees displayed
as mathematical formulas. The program IR is an authoring
representation; the Evolver interpreter remains the execution authority.

Palette families include commands from the existing action registry; assignment;
variables, arrays and indexing; element selection/generators; sequence/repetition;
conditionals and loops; procedure/function definition and invocation; local scope;
returns and supported flow control; input/output; and file/script operations.
The expression builder offers literals, symbols, attributes, math functions,
arithmetic/comparison/boolean operators, aggregates and conditional expressions,
according to the actual grammar and precision semantics in this checkout.

Support typed expressions too, but visual entry cannot require knowing Evolver
syntax. Reuse registry forms inside operation blocks. Procedure inputs and local
variables must preserve binding/scoping; graph connections or block order must not
silently reorder side effects. Emit deterministic readable source with source maps
from diagnostics back to visual blocks. Execute generated programs as ordinary
Evolver programs; do not run a parallel GUI implementation of their semantics.

Text and visual synchronization is explicit and recoverable. Valid supported text
imports into the structured document; preserve comments, formatting and source
spans wherever possible through a lossless source layer. An invalid edit retains
the last valid visual model and shows diagnostics; never overwrite the user's
text to force it back into the visual form. During development, unconverted syntax
can be preserved as a labeled opaque region. Such a region does not count as full
visual coverage; add an import/editor card for any current built-in language
construct still needing it. External C extensions or code outside available files
can be referenced/invoked, but cannot be synthesized into visual source locally.

Do not assume arbitrary source execution is reversible or that a checkpoint makes
an import transactional. Source includes, read sections, shell/file commands and
user procedures may have side effects even in a disposable worker; preserve the
engine's documented behavior and make Run/Preview semantics clear.

### Required session cards

| Phase | Deliverable and bounded work | Acceptance gate |
| --- | --- | --- |
| V01 — Authoring contracts | Specify model/program IR, stable authoring IDs, source maps, lossless-source strategy, undo boundaries, complete construct inventory and text/visual transitions. Reuse accepted protocol and action registry. | Map each datafile/language family to a visual representation and test fixture. No silent restriction to only cubes or fixed macros. Publish required continuation cards for unusually large grammar families. |
| V02 — Model document and serialization | Implement structured vertices, edges, oriented facets, bodies and basic declarations, deterministic `.fe` emission and engine validation. Begin with linear soap films. | Emit/load the same cube geometry and constraints as a hand-authored fixture; invalid references/orientation produce actionable diagnostics. |
| V03 — Source import foundation | Implement lossless document/source association, include references, parser/import adapters and diagnostic mapping for the initial model subset. Keep this code outside the numerical engine. | Import/edit/save the fixture with preserved comments and untouched regions; invalid source is retained; no partial import overwrites a valid document. |
| V04 — Vertex and edge tools | Add empty model/template start, placement/snapping, coordinate tables, edge construction, selection and author-document undo/redo. | Construct and edit a string and a cube's wireframe without source syntax; document undo is exact and never misrepresented as simulation Undo. |
| V05 — Facet and body tools | Add oriented loop construction, facet reversal, body assembly, normals, validity overlays and explicit preview/apply. | Build a closed cube, assign volume and evolve it; detect a deliberately broken loop and reversed incidence before simulation. |
| V06 — Visual expressions | Add expression tree/model, formula display, symbol/function picker, type/arity validation, numerical literal precision and text-expression import. | Build parameterized arithmetic, attribute, boolean and aggregate expressions visually; generated expressions evaluate identically in Evolver. Expand missing grammar families through continuation cards. |
| V07 — Constraints and boundaries authoring | Add parameter, level-set constraint and parametric boundary declarations and assignments using V06; maintain source and IR mappings. | Create a constrained parameterized model from an empty/template document, validate it and compare constraint residuals to handwritten source. |
| V08 — Quantities and advanced models | Add quantity/method-instance declarations and integrands, representation/order, periodic/symmetry settings and higher-dimensional coordinate/incidence editing. Split into numbered family continuation cards where needed. | Author/load representative named-quantity, periodic and higher-order/simplex cases. All remaining declaration families have explicit cards and remain outstanding until completed. |
| V09 — Program IR and emitter | Implement program document, ordered command blocks, variables/assignment, source mapping and deterministic `.cmd`/read-section emission. | A visually authored evolve/refine/report sequence executes in the original CLI with the same results and output ordering. |
| V10 — Control flow and selectors | Add sequence/repetition, conditionals, loop bodies, element generators/selectors and flow-control blocks based on the existing grammar. | Nested branches/loops and element-scoped edits preserve order, scope and effects compared with handwritten scripts; invalid connections/nesting are explained. |
| V11 — Procedures, functions and data | Add custom procedures/functions, arguments/returns, local variables, arrays/indexing, callable browser and expression bindings. | Create and call a user-defined parameterized procedure and function entirely visually; scoping, arrays and return values match the engine. |
| V12 — Program text round trip | Extend import and lossless source support to programs, redefinitions and remaining supported constructs; synchronize edits and preserve source maps. | Text-to-visual-to-text preserves tested semantics; invalid edits never destroy source or last-valid visual state. Opaque built-in constructs create outstanding coverage cards. |
| V13 — Author/run integration | Connect author documents, procedures, console history-to-program import, Run/Stop, source diagnostics and checkpoint workflows. Prefer whole-program execution to per-block dispatch that would alter scope. | Create a model visually, author a custom evolution program, run it, mix in typed commands, save both `.fe`/`.cmd`, and reproduce in CLI. Error navigation selects the correct block. |
| V14 — Authoring acceptance and gaps | Run blank-document user journeys, import/edit/reload cases, full expression/control-flow/declaration coverage review and authoring performance checks. | Publish visual-authoring coverage separately from operational UI coverage. Create numbered continuation cards for every unmet agreed capability; phase 21 must close them before full release. |

V08 and language-completeness work may require several sessions. The inventory
determines the continuation count; do not hide unresolved families behind a single
large “finish authoring” task. The release is complete only after those cards pass.

Optional future work after the accepted Windows release: separate native build,
graphics and packaging cards for Linux/macOS, multi-workspace comparisons and
visual debugging with runtime variable inspection. Ordinary visual programming,
model construction and custom script execution are already in the required scope.
