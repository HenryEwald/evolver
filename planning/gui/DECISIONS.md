# GUI architecture decisions

## D-242 - Editor math view (2026-11-25)

The Editor workspace (D-238) gains an optional rendered, editable math view
for single-line expressions in `.fe` datafile headers. The setting `ide/math`
takes `off` (the default), `preview` or `edit`. The design and the task cards
are in `planning/ide/2026-11-25-math-view-plan.md`.

1. Own math model, no TeX library. One expression tree serves parsing,
layout, hit testing, structured editing and printing back to Evolver syntax.
A LaTeX renderer such as MicroTeX or JKQtMathText only draws, needs an
Evolver-to-LaTeX translation and cannot map a caret back to source. The own
model keeps the theme palette and editor fonts and adds no dependency (D-238
allows QScintilla only). "Copy as LaTeX" prints the tree.

2. Text is the only model (IDE-7). The tree is rebuilt from text. Every
math-field edit prints the tree and applies the result as one
`FeEditor::applyTextEdits` call, so undo is the editor's undo. After an edit
or an undo the field re-parses and restores its caret by structural path.

3. Lossless printing (IDE-8). An unedited node prints its exact source slice.
Only edited nodes print canonically, with the fewest parentheses that keep
Evolver's meaning. Turning the math view on or off, or moving the caret
through a rendered span, changes no byte.

4. Unsupported means raw. A span that does not parse fully, or that holds a
construct the model does not know, stays raw text. The view never guesses.

5. Evolver grammar, not standard math. Precedence follows `src/command.yac`
(the `%left '^'` and `%nonassoc UMINUS_TOK` lines). `^` is left associative,
so `a^b^c` is `(a^b)^c` and renders with visible parentheses. Unary minus
binds weaker than `^`, so `-x^2` is `-(x^2)`. `**` lexes as `^`. The 2.70a CLI
confirms these rules ([evidence](../ide/validation/math-task-1/checks.txt)).

6. Overlay painting. Scintilla 3.x cannot hide text or place images inside a
line. The math view paints over the viewport after the base paint, as the
inlay hints do (`FeEditor::paintEvent`). For a rendered expression the overlay
owns the line from the span start to the line end: it fills the background,
draws the math, then redraws the rest of the line in its style colours. A
formula taller than one line reserves blank annotation lines below it.

7. The GUI never evaluates (IDE-2, D-003). Layout reads structure only. No
number is computed or simplified, and no engine command is sent. No protocol,
bridge or engine change is made.

## D-241 - Display compatibility with Surface Evolver 2.70a (2026-11-25)

Protocol v1 adds an optional decimal-string `size` for each positioned text
entry. It is the height in window units from `display_text(x,y,size,string)`.
Clients use the 18-pixel legacy height when the field is absent. The bridge
keeps `hidden_surface` true for existing clients after the engine removes the
`H` key. The GUI's local Wireframe style still suppresses filled faces.

Evolver 2.70a renumbers the internal `UNSHOWN` facet color to -3. The bridge
emits the established wire sentinel -2 for hidden facets, preserving the
geometry record layout and how existing clients render and pick those facets.

D-104's recoverable `permload` refusal remains in force. The 2.70a command
path reproduced a corrupt `PERM_BLOCK` error (2465) when called from a
permanent command. Ordinary `load` preserves permanent symbols and replaces
the model, with the internal array descriptors regenerated on each load.

## D-222 - Zero-thickness frame vanes with an interior opening (2026-10-22)

D-207 derived one rectangular opening that always reached the tank wall
(`s1` = the section's largest radius), and sketch obstacles refused profiles
with holes. The user asked for a vane drawn as a frame around its opening, as
in their test design.

For `thickness=zero` only, a sketch profile may have holes: `convexPieces`
gains an outline-plus-holes form (earcut with holes, each hole simple, strictly
inside and disjoint). `vaneWindow` snaps `s1` to a vane edge or the wall like
the other three edges, and `VaneWindow::wall` keeps the tank radius. The
window constraint text already carried `s1`. The vane region adds the outer
strip `[s1, wall] x [t0, t1]` and the caps now run to the wall. The seam audit
bounds the wall-contact test by `s1` when it is short of the wall, and the
collapsed-crossing scale stays the wall radius. Finite plates still refuse
holes.

The user then asked for more than 16 display patches so designs scale. D-203's
`gui_constraint_patches real[16][7]` becomes `real[N][7]` for N from 1 to
`CONVIS_MAX_PATCHES` (1024) in `src/constraintvis.c`; other shapes are a
recoverable error 3505, and the row count joins the cache hash. Patches only
clip sampled triangles, so the 32768-triangle budget and its resolution
fallback are unchanged. The 16 sampled constraints (`CONVIS_MAX_SURFACES`,
`gui_constraint_numbers integer[16]`) stay as they were, so a zero-vane design
may show at most 15 distinct vane planes. The generator emits
`real[max(16, patches)][7]`, keeping the original text for every display that
already fit. This is an optional, additive engine change with no protocol
message or field change; the `vanetank-zero-thickness` real-engine group now
also resizes the array to 17 rows and refuses 1025.

A starting-gas sector that is not star-shaped from its vertex average now fans
its caps from the best sampled interior point instead of being refused. Each
change applies only where the old code refused, so previously generated
designs keep their text (the zero-vane equivalence and generator tests pass
unchanged).

The physics gate is not run: no hand reference or known solution exists yet
for a frame vane, so this claims generation and engine loading only.

## D-221 - Console aids and optional AI help (2026-10-22)

The user asked for console autocompletion shown as gray text and accepted with
Tab, more detailed `help` and `help <command>`, `help <plain-language
question>` answered by Gemini 3.1 Flash-Lite with adequate context, and red
error highlighting.

All aids are local to the console line and sit in front of the one
dispatcher (D-031): Enter sends the visible line through `Shell::dispatch`,
History records it, and nothing is sent that the user did not see and accept.
Suggestions come from history, the engine's own keyword tables (generated from
`src/datafile.lex`/`src/lexyy.c`, not hand-copied), `doc/evhelp.txt` topics and
published names only. The check is lexical (words, brackets, strings) and never
evaluates an expression; a flagged line is still sent because the engine is the
authority, and its own `ERROR`/`WARNING` lines are coloured in the transcript.
Help prints the engine's text first and adds local notes after the command
finishes, so `help <topic>` output on stdout is unchanged (21ae gates).

AI help is optional and opt-in by key. It is the first GUI feature that talks
to the internet: the request carries the question, matching help entries,
selected published state keys and the transcript tail, and the console says so
before sending. The key is read from `GEMINI_API_KEY` or the user's settings,
sent in a header, and never stored in the repository, a model, a transcript or
History. The answer is labelled as advice; a suggested command is only offered
on the line. The package keeps Qt's Schannel TLS plugin (removing only the
certificate-only backend and network information). `--verify-console` uses a
local stand-in endpoint so the regression matrix does not depend on the
network; `EVOLVER_VERIFY_LIVE_AI=1` adds a real-service check. No engine,
bridge or protocol change.

## D-220 - Private agent discovery needs an NTFS ACL (2026-10-22)

MCP discovery follows MR-1/MR-8: user-only local pipes and a per-process
discovery file with a random 32-byte token. Qt 6.8's
[QFile permission documentation](https://doc.qt.io/qt-6.8/qfile.html) states
that Windows permission calls change only the legacy read-only flag and do
not change ACLs. That call alone cannot meet the user-only token requirement.

Create Windows discovery files with a protected DACL granting access only
to the current user SID, with that user as owner, using existing Windows
APIs. Retain the required owner-read/write QFile call and verify the native
DACL before publishing or reading a token. Unix creation uses owner-only
permissions. Refuse malformed/insecure discovery entries; delete only valid
entries with a dead PID, and remove owned publications on shutdown. No token
is written to stdout or logs. This is private MCP discovery, not a change
to the frozen engine protocol. GUI hosting stays off until explicitly enabled.

## D-219 - Analytic curved references and hemisphere gauges (2026-10-21)

Task 29 exposes two limits of the Task 28 interface: the closed self-check
uses planar triangles for analytic walls (cylinder mismatch 0.00440516 at
the required 1e-10), and a tangent-pole sphere chart cannot cover an exact
hemisphere. Keep the gate and its tolerance.

For gradient closed self-checks, pull the cubic flux back through radial
projection of cylinder and sphere triangles. The projection's Jacobian
cofactor is (R/r) nn^T for a cylinder and (R/r)^2 nn^T for a sphere. Circular
planar wetted faces use triangle fans mapped to circular sectors, with
planar Jacobian lambda^2. These reference methods evaluate the physical
flux directly, independently of the contact-line Fourier primitive. They
are restricted to the existing closed self-check option, not solver models.
Reference facet quadrature and curved gradient edge quadrature use order
20: the cylinder reference stabilizes from order 20 to 30 at 3e-17 absolute;
order 12 leaves a 5.2e-7 error. The required 1e-10 bound is unchanged.

For gradient exact hemispheres, align the chart with the directed cap axis
and use A(s)-A(R). Symbolic cancellation of (s-R) and the angular rho powers
makes the primitive finite at the cap pole. Pull the resulting form back
through radial projection, so linear edges integrate spherical arcs rather
than a different off-surface extension. Retain the wider-cap refusal.
For DomedTank spheres choose the directed hemisphere patch when matching
coincident spheres; same-tank inner sphere/cylinder joins are smooth only
where their oriented normals agree. True corners retain their refusal.
Reuse the existing whole-tank containment formula for gradient DomedTank
guards: an infinite dome sphere must not clip the cylindrical interior.
Equal circular end disks of a cap and cylinder of the same liquid can join
by removing both disks; no face split or inter-fluid interface is needed.
An explicit same-fluid interface keeps the bodies separate. Other whole-face
joins retain their prior behavior. Unequal nested
disks retain the annular-join path, and different fluids never join. This
supplies the capsule half-fill fixture without adding a new shape kind.
Default and uniform generation use their prior paths. Acceptance requires
independent full-cap flux/pole tests and the real G-GG1/CLI gates.

## D-218 - Moving contact heights at gradient BoxTank corners (2026-10-21)

Task 29's slot gate exposes a concrete limit of D-217: the horizontal
integration coordinate on a planar side wall puts its line primitive on
vertical edges shared with the neighboring wall. Those edges are replaced
by initial-design constants, losing energy and volume derivatives when the
contact height moves. The pre-fix G-GG2 run reaches its 2000-step cap and
misses the hydrostatic rise; frozen-shape parity alone did not detect this.

For gradient BoxTank side contacts, use the directed inner-floor normal as
the integration coordinate. The primitive then lies along the live top
contact line, with zero circulation on vertical corner edges. Keep the
floor, other walls, uniform/default designs, corner/rim refusals and runtime
parameter semantics unchanged. This is a gauge choice for existing wall
integrals, with no new engine or protocol input. Acceptance requires static
rotated parity and the converged real-engine slot law with fixed tolerances.

## D-217 - Plane gradient wall flux and matched BoxTank corners (2026-10-21)

MCP research Task 27 requires a half-full box-tank wall-energy gate, but
D-143's generic corner refusal rejects every flat BoxTank fill (eight
same-wall corner diagnostics in task-27-unit.log). For gradient models permit only corners
between matched planar contacts of the same BoxTank: the existing vertex
path attaches both plane constraints. Unmatched corners, tank rims and
different wall features retain the refusal. Default uniform models retain
their previous corner policy. Existing valid default designs
retain their generated bytes. This is a bounded extension of D-143, not a
general corner-crossing implementation or an equilibrium-stability claim.
BoxTank's existing display rim patches join reversed inner-bottom vertices
to outer-top vertices; their planes are unsuitable for this corner test.
Use the directed inner-wall axis and top extent to guard the actual rim;
the geometry producer and its display rim defect are outside this card.

The card's quadratic-density parenthesis conflicts with its cubic-field
instruction and Task 26's emitted facet primitive. Use the exact normal
flux of that primitive, -k*s^3*(axis.wallNormal) plus
tidal*m^3*(orbitNormal.wallNormal)/6. Its plane antiderivative is quartic.
Keep all field parameters in runtime edge expressions (D-144); fixed disk
and corner contributions use the design field, like existing uniform
gravity constants. Results label them as fixed-face constants.

Evidence: [Task 27](validation/mcp-task-27/checks.txt), including aligned
and tilted unit-box analytic field energies at fixed relative 1e-10,
open/closed parity and independent fresh CLI replay at 1e-12. Curved walls,
the full G-GG0/1/2 gates and the D-01 choice remain Tasks 28-29.

## D-216 - Release consumed headless query records (2026-10-21)

Task 21's real repeated export of a 770-vertex/1536-facet cube reached the
Engine's 4 MiB session-event evidence limit and interrupted the session.
HeadlessWorkspace consumes each published page immediately and does not read
the historical Engine records. It now explicitly releases consumed records
before state and element queries, including their byte accounting. Published
state, command transcripts, protocol sequence validation and per-query limits
are preserved. Desktop hosts retain the existing bounded evidence history.
The repeated scan passes after this change; raw diagnostics and replay evidence
are under build-mcp-gui/task-21-stdio-*/.

## D-215 - Reproducible research solve runs (2026-10-20)

Task 19 realizes U-1/MR-1 with an owned headless worker for each uncached
research solve. It loads the frozen applied datafile and copies the source
session's published parameter values into the recorded command file. The source
simulation stays available. A continued live solve starts from an already
refined mesh, which cannot be reproduced by loading the original datafile and
running one schedule; Task 18's repeated-solve stress transcript demonstrates
this incompatibility with CLI replay and result caching.

Each run records its exact source, commands, transcript, full-precision results
and status before entering the ledger. Job completion waits for owned worker
exit. Cache validity includes full source bytes, published parameters, engine
build, schedule and catalog version; artifact hashes reject edited evidence.
Custom user text disables cache reuse because its external dependencies are
not captured. A successful command does not establish convergence or CLI replay.
These remain explicit evidence fields and gates. MR-2's independent-host byte
gate remains required at Task 51; legacy random author UUIDs are not normalized.

## D-214 - MCP research implementation and external process restriction (2026-10-20)

The user authorized the MCP/research task cards through checkpoint A (Task 13).
Agent engines use the bridge-only --sandbox option: system, shell and piped
output fail recoverably before launching a process. The new optional capability
uses the existing boolean plus reason convention, rather than the string/object
shape suggested in Task 8; protocol.md specifies a flat boolean map and bridge.c
already uses external_shell plus external_shell_reason. This preserves that
interface. File roots and budgets remain separate MCP policy checks. No required
protocol field changes and no CLI behavior changes are authorized by this option.

This log records product decisions separately from implementation assumptions. A
later phase may supersede an entry only with concrete incompatibility evidence or
a new user decision.

| ID | Status | Decision | Rationale and consequence |
| --- | --- | --- | --- |
| D-001 | Accepted | The first release is a native Windows desktop application. | The installed application must not require WSL. The existing Unix CLI remains supported. Native engine feasibility is phase 02's gate. |
| D-002 | Accepted | Use Qt 6 Widgets and C++ for GUI code under `gui/`. | Qt is optional for CLI builds. The exact Qt release and compiler are deliberately deferred to phase 03 after phase 02 selects an engine toolchain from evidence. |
| D-003 | Accepted | Run the legacy C engine in an isolated process. | C recovery jumps never cross C++ lifetimes. GUI and engine communicate through a versioned local protocol; the engine remains numerical authority. |
| D-004 | Accepted | Integrate a command console and an embedded viewport in one workspace. | Typed commands and graphical actions use one executor and one model state. GLUT is not embedded. |
| D-005 | Accepted | Full scope includes a visual model builder. | Source-only editing does not close declaration/model-construction coverage. Stable authoring IDs remain distinct from runtime element IDs. |
| D-006 | Accepted | Visual programs use structured blocks and visual expressions synchronized with source. | Evolver remains execution authority. Invalid text retains the last valid visual representation and is never overwritten. |
| D-007 | Working assumption; not approved | Use a dockable scientific-desktop layout with console, model tree, inspector, task panels, and toolbars. | Phase 03 builds a reviewable shell. This is not recorded as an accepted user decision. |
| D-008 | Architecture baseline | The engine owns runtime truth; GUI edits become engine commands and state is reconciled at safe boundaries. | No parallel GUI simulation model and no state-changing polling commands. Conservative full invalidation is acceptable initially. |
| D-009 | Architecture baseline | Preserve stdout and stderr as transcript channels separate from structured protocol framing. | Direct writes, pipes, and redirection cannot corrupt control messages. Ordering between independently captured streams is not claimed. |
| D-010 | Architecture baseline | Do not promise generic simulation Undo. | Later checkpoints cover only measured dump/reload fidelity. External side effects and partial mutations remain explicit. Author-document undo is separate. |
| D-011 | Architecture baseline | Use typed, oriented engine IDs plus model generation and revision in selections. | Reloads/topology changes cannot silently retarget stale selections; synthetic rendered vertices are not editable identities. |
| D-012 | Architecture baseline | Publish only complete immutable state and geometry snapshots. | Snapshot generation occurs at interpreter-safe boundaries; incomplete/recovered captures are discarded. |
| D-013 | Selected in phase 02 | Build the isolated native C engine with TDM-GCC 10.3.0/MinGW Makefiles and `EVOLVER_HEADLESS=ON`. | This toolchain passed the real native gate. The engine remains a separate process, so phase 03 may select a different Qt ABI. Revisit the engine compiler only with measured incompatibility or packaging evidence. |

## Phase-03 selections and remaining work

- D-014 (selected in phase 03): pin GUI Qt **6.8.3 win64_mingw** and Qt's
  MinGW-w64 **GCC 13.1.0** kit. Native hardware GL/docking/focus/DPI checks pass.
  The C engine retains D-013's TDM-GCC compiler and separate cache/process.
  Root build options default to CLI on / GUI off; GUI-only builds disable CLI.
- D-015 (implementation assumption): model tree left, inspector right, console
  bottom, central QOpenGLWidget. Qt title widgets provide consistent Float/Dock,
  Close and mouse docking in both states. Cap initial size to the work area at
  high scaling. D-007 remains an assumption, not user approval of the screenshot.
- Phase 04 completed the serialization/transport selection and froze protocol v1.

## Phase-04 protocol selections

- D-016 (selected in phase 04): protocol v1 uses a 12-byte big-endian header,
  strict UTF-8 JSON control and bounded binary snapshot chunks on a private
  loopback TCP socket. stdout/stderr remain separately drained transcripts.
  This preserves D-003/D-009 and permits native C Winsock2 without Qt linkage.
  Envelope/shape is in [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json). Any incompatible change needs
  a new negotiated major and adversarial gate before panel work.
- D-017 (selected in phase 04): vendor unchanged **cJSON 1.7.19**, MIT license,
  with a C wrapper enforcing strict syntax, Unicode, resource and shape checks.
  Recorded hashes/license are in [vendor manifest](../../gui/protocol/vendor/README.md).
  No Python runtime or C++ interpreter is added to the shipped C engine.
- D-018 (scheduling contract): one pending input assembly, no command backlog
  during execution/prompts; cancellation bypasses that queue through a
  synchronized owner mailbox. Completion occurs at the declared safe boundary.
  Disconnect invalidates the session; recovery spawns a fresh session and never
  silently replays partially executed commands. Numerical rollback is not claimed.
- Transport gate passes on the selected native engine compiler and WSL. Mock
  cancellation and opaque geometry only test protocol behavior. Real lifecycle
  is phase 05, nested input/recovery/Stop phase 06, state payload phase 07 and
  primitive coordinate/layout fidelity phase 08. D-007 remains the dockable
  working assumption; accepted platform/framework/authoring decisions persist.

## Phase-05 bridge implementation

- D-019 (measured native repair): TDM-GCC Win64 LOAD crashes in Windows
  `RtlVirtualUnwind` when longjmp returns to main; the same input crashes the
  unbridged CLI with 0xC0000005. Main's MinGW Win64 C setjmp targets now use
  `_setjmp(buf, NULL)`, the kit's register-restore variant. C++ is excluded and
  all intervening interpreter/recovery frames remain C. Before/after diagnostics
  and successful CLI/engine load are retained in phase-05 evidence.
- D-020 (implementation detail within frozen v1): bridge input remains in the
  legacy prompt/getstring/MOREIN/file-stack machinery. One assembled submission
  retains its execution ID across source lines; only the outer stdin boundary
  finishes it. Qt sends bounded UTF-8 chunks and rejects busy input visibly.
  State invalidation is conservative; real values are demonstrated through
  ordinary interpreter reports pending phase-07 property contracts.
- D-021 (encoding scope): isolated Windows engine argv, fopen, wildcard search
  and EVOLVERPATH use wide Windows APIs with UTF-8 bridge strings. Normalize GUI
  search directories to native separators to avoid the legacy mixed-slash
  basename lookup defect. CLI codepage semantics and other legacy OS APIs are
  preserved. This is not a blanket Unicode port of shell/export APIs.
- D-022 (lifecycle detail): drain structured control through EOF and separately
  await QProcess exit before deciding clean shutdown. Owner-originated q exit
  declares STOPPED; requested shutdown also acknowledges. Windows kill-on-close
  job assignment is mandatory, with an actual parent-kill/child-exit check.
  No reconnect/replay is implemented. Phase 06 retains the complete recovery UI
  and cooperative Stop scope. D-007's dockable layout remains an assumption.

## Phase-06 implementation decisions

- D-023 (recovery): a recoverable error inside a nested interpreter prompt
  aborts the active bridge execution to the outer C recovery target. The legacy
  error cleanup resets its evaluation frame, so resuming the nested frame is
  invalid; a native syntax-error reproduction crashed before this repair.
  Unconsumed source/prompt replies are discarded. The next command is accepted
  after the structured error completion. Existing CLI behavior is preserved.
- D-025 (phase-07 state payload): `state_snapshot` is published only at the
  `READY_MAIN`/`NO_MODEL` owner boundaries and in answer to a `query_state`
  while the owner already waits at `READY_MAIN`. Its payload contents are frozen
  by [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json); the v1 envelope is unchanged.
  Authoritative REALs are decimal strings with `real_format` metadata and the
  explicit spellings `nan`/`+inf`/`-inf`; counts, ordinals and packed IDs are
  canonical decimal strings. Snapshots read `web` through the ordinary
  accessors and never call `recalc()`/`calc_content()`, so staleness is
  reported (`values_stale`, `volumes_current`) rather than repaired. Capability
  enablement is derived from `web` and the compiled options, each entry citing
  the source guard. A well formed query the owner cannot serve is refused with a
  non-fatal `protocol_error` (`query_state_not_at_safe_boundary`,
  `query_state_stale_request`) instead of failing the session; only malformed or
  wrong-direction frames stay terminal. The GUI ignores a snapshot from another
  generation or an older revision, and keeps unapplied edits visibly pending.
- D-024 (Stop): cancellation is a synchronized receiver-to-owner mailbox.
  The owner observes it before the next complete iteration or while waiting
  for prompt input, acknowledges observation, then publishes cancelled
  completion. A command without such a safe check can be explicitly force
  terminated after 10 seconds. Force termination marks the session failed;
  restart launches a fresh isolated worker without replaying partial work.


## Phase-08 geometry decisions

- D-026 (phase-08 geometry payload): the named primitive encoding is
  **`evolver-primitives-v1`**, frozen by [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json); the v1 envelope is unchanged
  and `opaque-v1` stays fixture-only. Snapshots are big-endian records of IEEE
  binary64 coordinates in **model display space**: after every model-dependent
  step `graphgen()` performs and before the interactive camera, which the
  device backends apply themselves. `manifest.transforms_applied` names what
  graphgen already did, so the GUI applies only its camera and repeats no
  transformation. They are declared `approximate`: tessellated, clipped,
  duplicated and narrowed to three components, never authoritative numbers.
  Authoritative values stay on the phase-07 state route (D-025). Every
  primitive keeps its packed oriented source element ID, its corners' packed
  vertex IDs and the `view_transforms[]` copy index (`-1` untransformed); a
  non-finite coordinate drops the primitive and increments
  `dropped_nonfinite` rather than publishing a NaN.
- D-027 (capture boundary and cleanup): capture runs on the interpreter owner
  inside the ordinary `graphgen()` pipeline through the engine's own
  `display()` hook, so there is no second display route. Publication waits for
  the `READY_MAIN`/`NO_MODEL` owner boundary and follows the state snapshot, so
  geometry and state describe the same boundary; an execution that ended in
  error or cancellation drops its capture. `graphgen()`'s device callbacks are
  now saved on a shared balanced stack (`graph_callbacks_push`/`_pop`) that
  `kb_error`'s recovery targets unwind (`graph_callbacks_unwind`). The
  exporters in `display.c` previously restored their callbacks with locals that
  a recoverable error inside `graphgen()` jumped past, leaving an exporter
  installed as the screen device; they use the shared stack now. This also
  makes a partial capture unpublishable: the longjmp skips the completion flag.
- D-028 (client receipt, not rendering): the Qt `Engine` validates and retains
  the geometry transaction — one pending snapshot, ordered chunks in the shared
  sequence space, exact byte and chunk accounting, generation and revision
  checks, discard on invalidation — and exposes the committed bytes and
  manifest. It renders and selects nothing; the viewport and selection are
  later phases and the central scene stays its labeled fixture.

## Phase-09 viewport decisions

- D-029 (phase-09 camera contract): the geometry manifest also publishes the
  interactive camera graphgen did **not** apply - `view_dimension` and
  `view_matrix`, row major REAL decimal strings in the phase-07 `real_format`
  spelling - frozen by [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json); the v1 envelope is unchanged.
  The GUI is a device backend, so its camera *is* `view_matrix[][]`: orbit,
  roll, zoom, pan and fit build the same matrices `src/grapher.c` builds for the
  graphics letters `r l u d c C z s`, the arrow keys and `resize()`, and
  left-multiply them the same way, and the GUI projection reproduces the legacy
  screen backend's `vt3`/`vt2` axis rotation and +/-1.4 orthographic window. A
  drag previews locally and commits once, at the end of the gesture, as ordinary
  `view_matrix[i][j] := value` commands at a ready boundary - no new message and
  no second input path. A camera the engine already holds, published or already
  sent, produces no command at all, and a refused boundary leaves the preview
  visible. Coordinates are pre-camera, so a view change never moves one.
  Measured in phase 09 against the real engine: assigning `view_matrix[i][j]`
  writes through the interpreter's global array that aliases `view`, so it sets
  no redisplay flag and a commit causes no snapshot of its own; `set facet
  color` does set that flag and does redisplay. The client therefore treats the
  camera it sent as current and lets the next snapshot published for any other
  reason confirm it, rather than blocking on an echo that will not come.
- D-030 (phase-09 display request and boundary honesty): the GUI asks the engine
  to display once a model exists, by submitting the ordinary `autodisplay on`
  toggle at a ready boundary and echoing it in the transcript; it is a one-time
  user-visible setting with a View-menu toggle, not a poll, and it changes no
  numerical state. Publication still waits for the `READY_MAIN`/`NO_MODEL` owner
  boundary (D-027), so a view change made inside the graphics prompt is captured
  at once but published when the prompt is left; the viewport states that rather
  than implying the picture is current. Colour fidelity stays at Evolver's 16
  named indices with `CLEAR` not drawn; RGBA attributes, clipping and slicing
  controls, labels and higher-order display remain phase 17. `graphgen` fills in
  normals only when the `normals` toggle is on or a facet's two sides differ, so
  most captures carry none; the viewport then computes the flat triangle normal
  from the primitive's own corners, in the same form `src/glutgraph.c`'s
  `Oglz_facet` uses. That is shading only and derives nothing the snapshot is
  authoritative about. The phase-08 geometry acceptance run turns the automatic
  display request off (`Shell::autoDisplay`) so it keeps testing the engine's
  own property - that it publishes no geometry until a display is requested -
  and that gate is unchanged rather than weakened.

## Phase-10 workflow decisions

- D-031 (one dispatcher, and History is what was sent): every model-changing
  control - Open, Open recent, Save snapshot, Step, Run, Refine, the inspector's
  parameter and body-target fields, the capability menu items and the View
  toggles - submits through `Shell::dispatch`, the same route and the same
  `Engine::submit` the console uses. There is no second input path and no
  GUI-side command queue. History records the exact Evolver command that was
  sent, its origin, and the outcome and boundary the engine reported in
  `command_finished`; double-clicking a row replays that recorded command
  through the same dispatcher. A control whose command the engine refuses at the
  current boundary says so in the transcript and changes no GUI state.
- D-032 (Open has exactly two routes, and no third): the engine accepts a model
  at its startup file-name prompt, where the answer is the bare path, and at
  READY_MAIN, where it is the engine's own `load "..."` with only the backslash
  and the quote escaped. `Shell::openModel` uses the published input context to
  choose between them and refuses anywhere else rather than guessing. Recent
  files are a `QSettings` list of absolute paths under
  `SurfaceEvolver/evolver-gui`, capped at eight, and reopening one takes the
  same two routes.
- D-033 (Save Snapshot is the engine's `dump`): the runtime snapshot is the
  engine writing a datafile of the live surface, kept distinct from saving
  source and from a viewport screenshot (plan rule 8). Its acceptance evidence
  is a reload in the unmodified legacy CLI, compared against the values the GUI
  published at the moment of the dump.
- D-034 (busy and input-needed are held states, not disabled typing): model
  actions are disabled while an execution is running and at every prompt, so a
  control can never become an accidental answer (plan rule 3); Open stays
  available at the file-name prompt, because that prompt is asking for exactly
  that. The console input is never disabled - answering a prompt is what it is
  for, and a usable console after a failure is a phase-06 recovery property -
  and its placeholder names the context it would answer. The status bar reports
  `Ready`, `Running`, `Input needed (<context>)`, `Stopping`, `Stopped` or
  `Failed` from the engine's own condition, refreshed on engine events and by a
  100 ms GUI-local timer that asks the engine nothing (D-008 forbids a
  state-changing poll).
- D-035 (Stop covers the submit-to-start window): a command that has been
  submitted but whose `command_started` has not arrived is already the user's
  running command. Stop is enabled there, and the request is held and delivered
  as soon as there is an execution to cancel, then cleared if the engine reaches
  a boundary first. Stop remains the cooperative protocol cancellation; force
  termination is still a separate recovery action, unchanged from phase 06.
- D-036 (status numbers are published, never recomputed): the status bar shows
  the engine's `total_energy` decimal string unchanged, the element counts from
  the same snapshot, and a volume residual computed only as
  `volume - target_volume` over the published bodies with a fixed volume,
  reported with the ordinal of the body it came from. The inspector's body
  target is editable on the same terms as a parameter: it shows the published
  string exactly, and committing an unedited field sends no command at all, so a
  displayed value can never be written back as if it had been typed.

## Phase-11 action registry decisions

- D-037 (the engine publishes which single letters are redefined): a datafile or
  a command can give a single letter a new meaning, and nothing on the GUI side
  can know that from outside. The state snapshot therefore carries
  `redefined_letters`, an optional additive v1 field read from the engine's own
  `single_redefine[]` table. Protocol v1 stays frozen: no message type, required
  field, limit or state semantic changed, and a client that ignores the field
  behaves exactly as before. Its absence means *unknown*, never "nothing is
  redefined". The contract is in [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json).
- D-038 (one registry describes each operation, and every surface reads it): an
  operation is described once in `gui/actions.cpp` - title, menu, summary,
  search keywords, manual page and anchor, capability key, whether it needs a
  model, its single letter, its parameter schema and its command template. The
  menus, the toolbar controls, the action search and the generated forms all
  build from that one description, so a control and a search result cannot
  disagree about what will be sent. Every one of them still ends in
  `Shell::dispatch` (D-031): the registry adds no second input path.
- D-039 (the registry sends explicit commands, and tells the truth about
  letters): a control is never bound to a bare single letter. Where the grammar
  has a word spelling the registry sends it (`go 10`, `set scale x`,
  `edgeweed x`, `quadratic`), and where it does not, it sends the quoted form
  `'r'`, which `datafile.lex` always resolves to the built-in command. Quoting
  is used only for an action that passes no argument, because `'y' 2` is a
  repetition of `y`, not `y` with an argument. Each such action states, from
  `redefined_letters`, whether its letter is currently redefined, and offers the
  bare letter only as a deliberate choice labelled as running whatever the
  letter now means.
- D-040 (validation stops at what the GUI can honestly check): the GUI does not
  parse Evolver expressions - the engine is the only parser. A numeric field
  accepts a REAL literal or an expression, and rejects only what would stop the
  text being one argument of one command: an unbalanced bracket or quote, an
  embedded `;`, or an assignment. A selector must start with an element word the
  lexer accepts. A count is a whole number inside the schema's range, and the
  control itself carries that range. A path is sent as an Evolver string literal
  with only the backslash and the quote escaped. Every form shows the exact
  command before it is sent and refuses to send while any field is invalid,
  naming the field and the reason.
- D-041 (capability answers are Available, No model, Unavailable or Unknown):
  capability filtering reads the engine's published `capabilities` map and
  nothing else. A key published as false is *disabled*, and the explanation
  names the key. A key the engine does not publish, and a session that has
  published no state yet, are *unknown* - reported as unknown, never silently
  treated as disabled. An action that needs neither a model nor a capability is
  available even before the first snapshot, because there is nothing to look up.
  A refused action explains itself in the console and changes no GUI state.

## Phase-12 selection decisions

- D-042 (element pages are an additive v1 query answer): the engine answers a
  `query_state` that carries an optional `elements` request with an optional
  `element_page` on the state snapshot - one bounded page of one element type,
  or one bounded list of 1 to 64 packed element IDs. Protocol v1 stays frozen:
  no message type, required field, limit or state semantic changed, and a client
  that sends no `elements` gets exactly the phase-07 answer. The contract is in
  [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json). The page reads `web` through
  the ordinary accessors at a safe boundary and recalculates nothing, so a
  selection cannot perturb a number (D-008, D-025). A request the engine will
  not serve is refused non-fatally with
  `query_state_element_request_unsupported`.
- D-043 (the selection key, and what revalidation does and does not prove): a
  selection is the engine's typed, oriented packed element ID inside one
  `model_generation`, stamped with the `state_revision` it was last confirmed at
  (D-011), plus the fingerprint the engine publishes for that element - its
  `original` lineage and its structural neighbourhood. A pick resolves through
  the packed source ID the geometry snapshot already carries and the
  `view_transforms[]` copy index beside it (D-026), so a primitive from a
  periodic or symmetry copy selects the **source** element and the copy index is
  reported, not hidden; a primitive whose source ID is `NULLID` is a synthetic
  display point and is not an editable identity. Whenever the revision moves,
  the selection is reconfirmed by ID before anything may be edited: a freed slot
  or a changed fingerprint drops the selection and says so, and a new generation
  retires it outright. What this establishes is that a reload, a deletion or a
  slot reused by a structurally different element can never retarget an edit.
  What it cannot establish is the one case where a freed slot is refilled by an
  element with the same lineage *and* the same neighbourhood; the engine has no
  per-element birth counter to distinguish that, and the limitation is recorded
  rather than papered over.
- D-044 (edits are commands on the common path): every supported attribute edit
  in the inspector is built from the selection's own reference
  (`vertex[k].x := ...`, `edge[k].density := ...`, `body[k].target := ...`) and
  sent through `Shell::dispatch`, the single dispatcher (D-031), so History
  records the exact command. Committing a field that still holds the published
  value sends nothing at all, as the phase-07 fields do, and an edit is refused
  while the selection is not confirmed at the current revision. Rendering
  buffers are never written; the viewport only highlights what the engine
  published.

## Phase-13 evolution decisions

- D-045 (the engine publishes its first-order solver settings): a control
  cannot honestly show a scale mode, a bound or a conjugate-gradient state it
  has to guess, so the state snapshot carries `solver` - the settings
  `iterate()` itself reads (`web.motion_flag`, `web.scale`, `web.maxscale`,
  `web.scale_scale`, `conj_grad_flag`, `ribiere_flag`, `check_increase_flag`,
  `web.jiggle_flag`/`web.temperature`, `web.area_norm_flag`,
  `runge_kutta_flag`, `web.diffusion_flag`/`web.diffusion_const`,
  `web.homothety`) plus `total_time`, the sum of accepted scales. Protocol v1
  stays frozen: no message type, required field, limit or state semantic
  changed, and a client that ignores the field behaves exactly as before. Its
  absence means *unknown*, never a default. Nothing is computed or refreshed to
  publish it, so it perturbs no number (D-008, D-025). **No second-order or
  Hessian setting is published here**; phase 16 owns those. The contract is in
  [protocol.md](protocol.md) and [schema.json](../../gui/protocol/schema.json).
- D-046 (a convergence threshold is the interpreter's own test, never a GUI
  scheduler): "Run to convergence" sends **one** ordinary command - a braced
  `DO { previous := total_energy; g; steps := steps + 1 } WHILE (steps < limit
  and abs(previous - total_energy) > tolerance and breakflag == 0)` - so the
  engine decides when it has converged and the GUI neither counts iterations
  nor re-submits. The loop body is a plain `g`, not `g 1`, deliberately: a
  cancelled `g 1` clears the break flag as it leaves its repetition
  (`evaltree.c` `REPEAT_`), and the enclosing loop would carry on; a plain `g`
  has no repetition wrapper, so `iterate()`'s `BREAKREPEAT` reaches `DO_END_`
  and Stop ends the run at the engine's own safe point, reported as
  `cancelled`. The command creates two named globals
  (`gui_converge_previous`, `gui_converge_steps`); the form shows the exact
  command before it is sent, so this is visible rather than hidden, and it is
  the same idiom `doc/commands.htm#do` documents.
- D-047 (evolution controls are registry actions, and the panel is a view): each
  scale, conjugate-gradient and motion control is one entry of the shared
  registry (D-038) sent through `Shell::dispatch` (D-031), and each sends the
  command that changes exactly the setting it names - `set scale` moves the
  value and not the mode, `optimize off` fixes the mode and not the value,
  `scale_limit := x` moves the bound and not the mode. The panel's status column
  is the published `solver` block shown as published and never recomputed; a
  field or check box refreshed from a snapshot sends nothing (check boxes act on
  `clicked`, which is user-only), and committing a field that still holds the
  published value sends nothing either, as the phase-07 parameter fields and the
  phase-12 edits do.
- D-048 (the history plot is a view of published boundaries): one sample per
  state snapshot the engine published - its generation, revision, energy, scale
  and volume residual. Drawing, switching series or clearing the collected
  samples asks the engine nothing and changes no published value, no revision
  and no solver setting; there is no extra iteration and no `recalc` (D-008).
  The plot therefore has one point per owner boundary, not one per iteration:
  a `go 10` is one point and ten Steps are ten. A new `model_generation` clears
  the samples, because energies from a replaced surface are not comparable with
  the new one's, and the count of samples held is always stated.

## Phase-14 mesh decisions

- D-049 (the engine publishes its own mesh operation counters): the state
  snapshot carries `mesh_counts` - `web.equi_count`, the refine, delete,
  dissolve, pop, swap and notch counters `web.h` declares - read where the
  interpreter itself keeps them. It exists because the element counts are not
  a complete answer: equiangulation and the edge swaps change no element count
  at all, so without the counter there is no published evidence that anything
  happened, and the alternative would be scraping the console. Nothing is
  computed, reset or reported to publish it: `counts_reported` and
  `counts_changed` are untouched, so what the engine prints and when it next
  zeroes a counter are unchanged (D-008, D-025). The meaning stays the
  engine's own: a counter is zeroed when that operation next runs after having
  been reported, so a boundary value is the count from the most recent batch,
  and an operation whose generator matched nothing leaves the previous value
  standing - which is why the GUI reports an operation as the difference
  between the snapshot before it and the snapshot after it. Two capability
  keys are published beside it for the same reason capabilities exist,
  `refinement` and `equiangulation`, each naming the source guard that refuses
  the operation (`trirevis.c`). Protocol v1 stays frozen: no message type,
  required field, limit or state semantic changed, and a client that ignores
  the field behaves exactly as before. Its absence means *unknown*, never zero.
  The contract is in [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json).
- D-050 (scope is a property of the command, never of a mode): a whole-model
  mesh operation and a selection-scoped one are **different registry entries
  sending different commands**. A whole-model entry carries no element
  generator at all (`'r'`, `'u'`, `'V'`, `'O'`, `'o'`, `edgeweed x`,
  `areaweed x`, `edge_divide x`), so it cannot be narrowed by whatever happens
  to be selected; a scoped entry carries exactly one generator and will not
  send without it. The panel's two groups are those two sets, and the scoped
  group shows the exact command each button would send. A scoped operation is
  refused, with the reason named, while no selection is confirmed at the
  current revision - the phase-12 rule (D-043, D-044) - and is never silently
  widened to the whole model as a fallback. Every one of them still ends in
  `Shell::dispatch`, the single dispatcher (D-031), and is one entry of the
  shared registry (D-038), so History records the command that was actually
  sent. After a topology change the selection is re-confirmed by ID and
  dropped when it no longer names the same element, so a mesh operation cannot
  retarget a later edit onto a reused slot.

## Phase-15 parameter, body, constraint and boundary decisions

- D-051 (the engine publishes the model's own declarations): the state
  snapshot carries `constraints` and `boundaries` with their `*_listed`
  counts, `counts` gains `constraints` and `boundaries`, and `capabilities`
  gains `constraints`, `boundaries` and `parameters`. Each list is read
  exactly where `dump.c` `list_constraint()` and `list_boundary()` read it,
  skipping any slot that is not `IN_USE` as `top_dump()` does, so what the
  panel shows and what `list constraint` prints are the same declaration. A
  formula is **source text, not a value**: it is `print_express()`'s output,
  the interpreter's own printer, so nothing is evaluated at a coordinate to
  publish it and a snapshot still perturbs no number (D-008, D-025). It is
  folded to one line and bounded at 240 characters, with `formula_truncated`
  beside it when the tail was dropped and `list constraint` still the full
  text. The element page gains the other half: a vertex on a parametric
  boundary is *stored* as its boundary parameters, so a vertex entry carries
  `boundary_parameters` beside its `boundary` number, and an edge or facet on
  a boundary now carries `boundary` too, all three with `boundary_negative`.
  Protocol v1 stays frozen: no message type, required field, limit or state
  semantic changed, and a client that ignores the fields behaves exactly as
  before. Absence means *unknown*, never "the model declares none". The
  contract is in [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json). One consequence was found by
  running it: the real-engine harness compared the whole `counts` object for
  equality, which an additive key breaks. `counts` is an object with fixed
  *required* keys, not a closed set; the harness now checks the required keys
  by value, which is what the envelope rule always meant.
- D-052 (runtime edits and source declarations are different things, and the
  window says which it is doing): the Model panel edits **runtime state** - a
  parameter's current value, a body's target volume, pressure or volconst,
  which elements are on a declared constraint or boundary, a vertex's boundary
  parameters, and whether an element is fixed. It never writes a
  *declaration*. Declaring a constraint, a boundary or a parameter is datafile
  source, and authoring source is separate work (V07) with its own round-trip
  requirements; every phase-15 registry template is therefore a `set`, `unset`
  or assignment command, and the acceptance run asserts that none of them
  looks like a declaration. The declaration itself is shown, read-only, as the
  engine prints it, so a user can see what a runtime edit is an edit *of*.
  Applied and pending stay distinct for the same reason they do in the
  inspector (D-014): every field holds the engine's published decimal string,
  a changed field is marked pending until the engine publishes the new value,
  and committing a field that still holds the published value sends nothing at
  all - no command, no history row, no REAL rounded through a display float.
  The engine's own rules are stated rather than worked around: a prescribed
  pressure unfixes the volume (doc/commands.htm, SET) and the panel says so
  before it happens, and a vertex on a parametric boundary is positioned by
  its parameters, so the panel edits the parameters rather than the
  coordinates. Every control is one entry of the shared registry (D-038) sent
  through `Shell::dispatch` (D-031), and an assignment scoped to the selection
  is refused with its reason while no selection is confirmed at the current
  revision (D-043, D-044) - never widened.

## Phase-16 quantity and advanced-analysis decisions

- D-053 (quantity and second-order inspection is inert, additive state): each
  quantity includes stored runtime attributes and attached method instances,
  identified by the engine's method-instance name and `basic_gen_methods[]`
  entry. `second_order` reads the exact flags, cutoffs and factorizer selector
  used by `hessian*.c`. Neither path evaluates a quantity, assembles a Hessian,
  factors a matrix or calls `recalc()`. These are optional fields in the
  existing protocol-v1 state snapshot; absence means unknown, not a default.
- D-054 (METIS is a factorizer capability, not a Hessian capability): ordinary
  Hessian, seek, eigenvalue and diagnostic forms remain enabled without METIS
  because YSMP and minimal-degree factorization remain. Only `metis_factor` and
  METIS partitioning use `metis_partitioning`. Every operation and supported
  setting is an existing interpreter spelling in the shared action registry
  and reaches `Shell::dispatch`; the GUI implements no numerical method.

## Phase-17 advanced display decisions

- D-055 (display settings are inert, additive published state, and every
  control is an engine spelling): with a model loaded the state snapshot
  carries `display`, read straight from the globals the graphics pipeline
  itself branches on - `clip_view`/`slice_view` and their coefficient arrays,
  the torus display mode, the view-transform count/depth/expression, the
  `show_trans` visibility flags, and the appearance, label, projection and
  higher-order flags. Publishing it calls no `graphgen()`, `resize()` or
  `update_display()`, so a snapshot still draws nothing and perturbs no number
  (D-008, D-025). Absence of the block means unknown, never a default. The
  capability map additionally publishes this build's element-ID packing
  (`element_id_offset_bits`, `element_id_sign_bit`, `element_id_valid_bit`,
  `element_id_type_shift`), so a client names an element with the
  interpreter's own arithmetic (`storage.h` ELNAME) rather than a guess.
  Every Display control is one entry of the shared registry (D-038) sent
  through `Shell::dispatch` (D-031): a toggle word, an array assignment, a
  `raw_cells`/`clipped_cells`/`connected_cells` command, `transform_depth`,
  `transform_expr`, or `show_trans "<key>"`, which is the graphics-key
  processor (`src/grapher.c` view_transform) reached from the ordinary prompt.
  A `show_trans` key *flips* its flag, so its control is a button whose state
  is reconciled from the published block, never a setter that assumes.
  Settings that exist only inside a screen backend (glutgraph's per-thread
  `facetshow_flag`) are not published, because the engine does not have them;
  settings the engine keeps but this renderer does not reproduce are listed in
  the panel as unavailable rather than approximated.
- D-056 (`evolver-primitives-v2`: the facet record names its corner edges):
  the frozen phase-08 encoding carried each facet corner's colour and edge
  type but not the edge's packed source ID, so a soapfilm model's wireframe -
  which is the only way its edges reach the display - had no element identity.
  The encoding is revised to `evolver-primitives-v2`: magic `EVGEOMS2`, the
  same 88-byte edge record, and a 240-byte facet record whose corner block
  gains the `u64` source edge ID `graphgen` already puts in `graphdata.id`
  (the same field the screen backend picks a wireframe edge by,
  `glutgraph.c` Oglz_facet). The manifest declares every record size and the
  header repeats it, so a reader validates the sizes it was told and rejects,
  rather than misreads, a layout it cannot decode; `protocol.c` requires the
  identical manifest keys for both names. This adds identity, never authority:
  the coordinates remain the declared rendering approximation of D-026 and
  every number stays on the state route (D-025). The consequence for picking
  is intended and recorded: a facet-corner segment is now an edge pick, so on
  a dense tessellation the pointer may answer with an edge where it previously
  answered with the facet. The identity rule is unchanged - a pick always
  answers with an element the engine published on some primitive, and a
  synthetic display point is still not an editable identity.

- D-057 (source is edited by the client, executed only by the engine, and
  located by the interpreter itself): the editor holds `.fe` and `.cmd`
  documents as client text and never parses Evolver. A saved file runs
  through the ordinary `read` route of the shared registry (D-038,
  `Shell::dispatch`, D-031) and a selection runs as ordinary submitted
  input, so includes, the file stack and relative path resolution stay the
  engine's own; the GUI only chooses the process working directory, which
  is the file's own directory for a run of that file. An unsaved buffer is
  a document, not state: it is never auto-saved, never discarded by a run,
  and the tab and status line say which text the engine has actually seen,
  so editor text and engine state are never conflated (D-025 ownership).
  Two additive v1 publications support this and add no message type,
  required field or limit. A `diagnostic` may carry `source_file`, `line`
  and `source_kind`, captured in `bridge_error()` from the interpreter's
  own source stack (`datafile_stack`, `cmdfile_stack`, `file_names`,
  `line_no`) *before* `kb_error()` unwinds it - parser metadata, not a
  reconstruction from transcript text; absence means the engine did not
  know, never a guess. The state snapshot carries `symbols`, read from
  `web.global_count`/`web.perm_global_count` with each callable's
  `procstuff` argument names and `datatype_name` types, which is what the
  procedure form and completion are built from. Language words and help
  come from the shipped `datafile.lex` keyword sets and the local
  `doc/*.htm` manual, so assistance needs no network and no second
  grammar. Completion and help are advisory only: nothing they show is
  ever sent to the engine on their own.

- D-058 (four kinds of save, told apart by what they contain, and one export
  route that is the engine's own): this window writes four different things
  and they are never interchangeable. *Source* is the editor's text, which
  the engine has not seen (D-057). A *runtime snapshot* is the engine's own
  `dump` of the live surface. A *workspace* is how the session was set up -
  engine launch profile, model, camera, open documents, dock layout, recent
  models and the command history - and contains no surface and no source. An
  *export* is a picture: one of the engine's graphics output formats, or a
  screenshot of what this window drew. Each is identified by its own bytes
  rather than by its name (`Shell::fileKind`: the workspace's `kind` field,
  `dump.c`'s own "Dump of structure." first line, the script's marker line,
  the exporters' magic), and a save refuses to overwrite a file of another
  kind and names what it found. A screenshot is stated as a picture of the
  window and sends the engine nothing.

  Every geometry export is an existing Evolver command sent through
  `Shell::dispatch` (D-031) from the shared registry (D-038). Three of them -
  `postscript`, `ooglfile`, `binary_off_file` - carry their own file name.
  The rest are only reachable through the engine's own `P` output menu, which
  prompts for the choice and the file name, so the registry sends the quoted
  letter `'P'` (always the built-in meaning) and the panel answers those
  prompts from a *declared* plan of (expected prompt text, answer). A prompt
  the plan does not recognise ends the plan visibly and is left to the user;
  an answer longer than the engine's own prompt buffer (`char name[100]` in
  `src/softimag.c`, `char file_name[200]` in `src/filgraph.c`) is refused
  with that limit named, because the engine would otherwise truncate it and
  mark the line as continued. `'P' 6` is deliberately never sent: a quoted
  letter is `SINGLE_LETTER_`, so that form means "run P six times"
  (`src/datafile.lex:1091`, `src/command.yac:445`).

- D-059 (reproducibility is recorded, not described): a workspace records the
  engine's own command-line option list, which `src/tmain.c` reads once at
  startup, plus the build settings a number depends on (`real_kind`,
  `max_coordinates`, `element_id_bits`, `thread_count`, METIS). Applying a
  recorded profile therefore starts a fresh isolated engine with those
  options rather than pretending a running one can change them. The history
  exports as a command file the plain CLI runs with `-f`: it is the exact
  text this session sent, in order, with a command the engine reported as an
  error commented out rather than silently dropped. Because a camera commit
  now goes through the one dispatcher like every other control, the camera is
  part of that history too. The camera a workspace records is the one the
  *engine holds*: the matrix this client last committed when that is newer
  than the last published snapshot, because assigning `view_matrix[][]`
  causes no redisplay; the record says which of the two it is, and an
  uncommitted local preview is recorded as a preview, never as engine state.

  What dump/reload preserves is measured, not assumed
  (`planning/gui/validation/19-dump-reload/audit.txt`): topology and counts,
  target volumes, `scale`, `scale_limit`, gravity, the view matrix and the
  saved toggles come back identical, while coordinates and everything derived
  from them - energy, area, volume, pressure - move by about 1e-15 relative,
  because `src/dump.c` writes a coordinate as `%17.15g`, 15 significant
  digits, and a double needs 17. A checkpoint built on `dump` is therefore
  exact in structure and settings and equal to about 1e-15 relative in
  geometry; phase 20 must state that bound rather than claim bit-exact
  restore (D-010).

- D-060 (a checkpoint is a validated dump plus a manifest, and a restore is
  reported at a measured bound rather than claimed): this is the narrow thing
  D-010 always allowed and nothing wider. A checkpoint is two files - the
  engine's own `dump` of the live surface, and an `.evc` JSON manifest holding
  the label, the engine's published `total_energy` and `counts` at the instant
  of the dump, the model and origin datafile, the authored documents beside
  it, the launch profile and build settings, and the dump's byte size and
  SHA-256. It is created only at a ready main boundary with a model and a
  published snapshot, and the manifest is written only after the dump has been
  read back, hashed, and identified as an engine dump by its own bytes
  (`Shell::fileKind`, D-058); an interrupted create therefore leaves no
  checkpoint, not a checkpoint that lies.

  A restore loads that dump through the ordinary model route (`startup.load`
  through `Shell::dispatch`, D-031) and then compares the engine's own
  published numbers with the manifest's. Counts must be identical and the
  energy within **1e-12 relative** - the bound phase 19 measured is 1.09e-15,
  caused by `src/dump.c` writing a coordinate as `%17.15g` - and the report
  names the measured difference either way. A restore into an engine whose
  `real_kind`, `max_coordinates` or `element_id_bits` differ from the recorded
  ones is refused and the difference named, because the recorded numbers would
  not be comparable. A manifest that is not JSON, is from an unknown version,
  is incomplete, or whose dump is missing, the wrong size, the wrong hash or
  not a dump at all is rejected with the reason and stays listed as rejected.

  What a restore does *not* put back is stated in the panel and written into
  every manifest, and each line is a property of the engine's own code:
  files the session wrote and shell side effects are not reversed; the
  `random` stream is not restored, because `kb_drand()`'s Mersenne-Twister
  state is a static in `src/utility.c` that no dump writes and that
  `initialize()` does not reset (`src/lexinit.c` re-seeds only `srand` and
  `srand48`); the conjugate-gradient direction is freed by `reset_conj_grad()`
  on every reload and no Hessian factorization is dumped; unsaved editor text
  is the client's document (D-057) and is neither absorbed nor overwritten;
  and geometry returns to about 1e-15 relative, not bit for bit. The word
  Undo is not used for any of it.

  Autosave is bounded rather than continuous: at most one per interval, only
  when the engine's `state_revision` has moved, at most a configured number
  kept, and the oldest autosave deleted when a new one is written - a
  checkpoint the user labelled is never rotated out. Crash restart is a
  choice, never automatic: a recovery record beside the store marks a live
  session and is marked clean at `closeEvent`, so an unclean record on the
  next start, or an engine process that dies mid-session, offers restoring the
  newest valid checkpoint, reloading the recorded model, or continuing -
  and says in the same breath that restarting undoes nothing the session
  wrote. Evidence: `planning/gui/validation/20-native-checkpoints/checks.txt`
  and `planning/gui/validation/20-cli-checkpoints/fixture.txt`.

- D-061 (authoring state is a lossless source document with a stable structured
  projection, not a second interpreter): model and program nodes have persistent
  random canonical UUID AuthorIds. They survive ordinary edits, save/load and
  undo/redo, while a clone gets new IDs and a deleted ID is not reused. Oriented
  topology is `{AuthorId, reversed}` rather than a signed author ID. Engine IDs
  remain the typed packed IDs of D-011 and are linked only by an ephemeral map
  scoped to `(session_id, model_generation)`; reload invalidates it and refinement
  does not invent author IDs.

  Exact source bytes, tokens including comments/whitespace and recoverable syntax
  structure are retained beside the last valid model/program IR. Visual changes
  patch only unambiguous owned spans; untouched bytes and opaque regions copy
  exactly. Deterministic canonical emission is for new documents or an explicit,
  undoable Format action, never an automatic save rewrite. A source map uses
  half-open byte spans plus stable token anchors and maps engine diagnostics to
  the smallest enclosing author node. Invalid edited text remains the text
  authority while visual controls show the last valid IR read-only; valid but
  unconverted built-in syntax is labeled opaque and remains incomplete coverage.

  Author-document undo is its own bounded history. A visual gesture commits its
  IR and source patch atomically; parsing and view switching are derived and add
  no entry. Apply/Run, console commands, checkpoints, simulation state and file or
  shell side effects are outside it. Applying a model or running a program is
  explicit, validates in a disposable isolated engine and then uses ordinary
  protocol-v1 source submission. Operation blocks foreign-key the accepted action
  registry; Evolver remains execution authority. The full contract and transition
  rules are in `gui/authoring/README.md`, with family/fixture mapping in
  `gui/authoring/grammar-families.csv` and `gui/authoring/fixtures.csv`.

- D-062 (V02 author documents persist as versioned JSON and emit ordinary
  `.fe` source): the first concrete `ModelDocument` storage is UTF-8 JSON with
  `format_version: 1`; canonical UUID AuthorIds and orientation booleans are
  independent fields. Canonical Evolver source is derived, deterministic and
  readable, with `@author` comments and generated byte/line spans. It is not a
  runtime-ID store and is not the lossless source representation planned for
  V03. Candidate validation writes this source to a private temporary directory,
  launches a new isolated `evolver-engine -x`, records structured diagnostics
  and state, then shuts it down. It never submits to or reloads the active
  simulation. V02 supports only linear soap films and rejects other settings
  explicitly; broader representations remain on their existing cards.

- D-063 (V03 lossless import commits source and structure on different rules):
  `SourceDocument` always retains the current root bytes, including an invalid
  text edit, but replaces its last-valid `ModelDocument` and generation-scoped
  source links only after the whole supported subset imports and validates.
  A visual coordinate edit is a single owned-token patch followed by full
  reimport; failure changes neither bytes nor IR. Saving writes the current bytes
  even when invalid. This is the concrete V03 form of D-061's text/visual state
  machine and prevents a partial parse from erasing a valid document.

  Includes are explicit source references with separate AuthorIds and preserved
  spelling; the importer neither opens nor executes them. The read section and
  unsupported header/property syntax are labeled opaque with coverage IDs and
  preserved exactly, never presented as visually editable. Source diagnostics use
  exact file/line/column and the smallest enclosing current-generation primary
  span; an include diagnostic maps to its referenced file identity without
  inventing an author node. The adapter stays entirely in `gui/authoring`; the
  numerical engine and frozen protocol v1 are unchanged.

- D-064 (V04 construction is an author-document transaction, never a runtime
  command): new linear string and soap-film documents use the V02 model IR and
  canonical emitter. The Author workplane is an X/Y placement view with optional
  decimal grid snapping; the coordinate table is authoritative exact text for
  every space dimension. Edge endpoints and selections are stable AuthorIds.
  Each completed placement, coordinate edit, connection, or deletion stores an
  exact bounded document/source/selection state. New and template actions set a
  baseline and clear that history. The UI spells the actions `Author Undo` and
  `Author Redo`, and the editing object has no engine route, so neither action
  can be mistaken for Evolver's simulation `u` command or checkpoint restore.
  Switching workspaces retains both documents and does not reload either one.
  Evidence: `planning/gui/validation/V04-native/checks.txt`.

- D-065 (V05 orientation is explicit author topology and Apply is a validated
  state transition): selecting edges asks the editor to compute one closed loop;
  selecting facets asks it to propagate one consistent shell orientation. The
  stored result remains ordered `{AuthorId, reversed}` references, and reversal
  is a document transaction rather than a runtime engine command. Numeric facet
  normals and red validity overlays are advisory views of author coordinates and
  incidence, not authoritative engine geometry. A broken explicit loop or one
  reversed body incidence stays visible but blocks Preview and Apply.

  Preview validates structure and then loads generated source in a disposable
  isolated engine. Apply always repeats that preview and only then uses the
  ordinary `startup.load` route on the selected active simulation. Neither step
  is author Undo: applying records only the exact source bytes/path last handed
  off, while subsequent `g`, `r`, or other engine topology changes cannot rewrite
  stable AuthorIds, source, or author history. Protocol v1 and the C engine are
  unchanged. Evidence: `planning/gui/validation/V05-native/checks.txt`.
- D-066 (V06 expressions are typed author trees checked against the grammar,
  never evaluated by the GUI): an expression is an `Expr` tree whose Number
  nodes keep their exact lexeme and whose keyword/operator nodes keep their
  source spelling. Emission uses the `src/command.yac` precedence table and adds
  only the parentheses that table requires; the V06 gate proves the grouping by
  printing differently grouped trees in the real engine. Type and arity checks
  are guidance; the Evolver parser and engine decide acceptance and value.
  Families outside V06 import as labelled Opaque nodes that keep their text and
  name their coverage row. A builder gesture is one entry in the builder's own
  bounded history; committing a result to an author field is one author-history
  entry; putting `print <expr>` into the console input does not run it. The
  shared action `Number` schema uses the same checker. A `D` exponent is kept but
  warned about because the lexer passes it to `atof`, which Windows and glibc read
  differently (measured: `1.5D+2` is 150 natively and 1.5 under WSL). Protocol v1
  and the C engine are unchanged. Evidence:
  `planning/gui/validation/V06-native/checks.txt`.
- D-067 (V07 declarations are author IR with domain checks; the engine still
  decides names and values): parameters, level-set constraints and parametric
  boundaries are `ModelDocument` records, and putting an element on a
  constraint or boundary is an author-document transaction, never a runtime
  command. Every exact formula field is imported as a V06 tree in its own
  datafile context: a constraint formula over x1..xN of the model's dimension
  with at most one top-level `=`; a boundary coordinate function over its own
  p1..pk only (the lexer's `PARAM_` token, k at most MAXPARAM = 4); a parameter,
  coordinate or target value with no equation, aggregate or element attribute.
  Syntax, arity, dimension and domain mistakes, a reserved declaration name
  (coordinate, p0..p9, pi/e/G) and an element on both a constraint and a
  boundary are errors and are refused before any engine starts. A name the
  document does not declare is only a warning, because opaque source may
  declare it and the engine decides; the disposable engine is the authority.
  A boundary vertex stores its k parameter values in place of coordinates, as
  the datafile does; releasing it writes the boundary functions with p
  substituted as exact expressions, so the point is unchanged and still
  unevaluated by the GUI. Emission keeps the V02 one-span-per-line contract and
  adds separate zero-based field spans (`value`, `formula`,
  `component_formula:i`, `coordinate:i`, `boundary_parameter:i`); the importer
  records the same roles for multi-line declarations. Energy and content
  integrands stay labelled opaque (V07a). An engine syntax error is reported on
  the line after the offending token, so a declaration immediately followed by
  another can be attributed one declaration late; this is recorded, not hidden.
  Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/V07-native/checks.txt`.
- D-068 (V08 is split into four representative family cards; V08-01 quantities
  are author IR checked against the compiled method table): phase V08 is closed
  by four family continuation cards, each with its own real-engine gate:
  V08-01 named quantities and method instances, V08-02 representation and model
  order, V08-03 periodic and symmetry models, V08-04 higher-dimensional
  coordinates and simplex incidence. The V01 completion cards V08a, V08b and V08c
  stay as they are and follow the V08 gate; they close the whole catalog,
  settings and legacy families rather than one representative each. In V08-01,
  `method_instance` declarations and quantities are `ModelDocument` records; a
  quantity's method is either an inline instance (named by the engine
  `<quantity><n>_<method>`) or a reference to a named instance, with
  `global_method` kept as a flag. The method browser is generated from
  `src/quantity.c` `basic_gen_methods[]` by
  `gui/authoring/generate_method_catalog.py` and reconciled row by row with the
  source at run time by the V08-01 gate. Integrand fields follow the method's
  `SPEC_*` flags and the model dimension exactly as `read_instance_attr()` reads
  them: a scalar over x1..xN (x1..x2N for `SPEC_EXTRADIM`), a vector q1..qN, a
  k-vector q1..q(N-k)N after `k_vector_order`, a 2-form q1..qN(N-1)/2. Rules the
  engine enforces while reading the datafile are errors and refuse the edit
  (unknown method 1559, missing or unexpected integrands 1714/1716/1721/1725/
  1726, component counts 1719/1723, k-vector order 1717/2862, fixed target 1735,
  tolerance 2128); naming a quantity on an element of a type none of its methods
  act on is only a warning, because `apply_method_num()` records it without a
  type check. Elements name a quantity bare and a named instance as
  `method NAME`: the `quantity NAME` keyword form fails on vertex and facet
  lines (`src/lexinit.c` errors 1121 and 1179, measured), so it is imported but
  never emitted. JSON additions are optional fields; format_version stays 1.
  Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/V08-native/checks.txt`.
- D-069 (V08-02 model settings are author IR; quadratic midpoints are always
  listed): representation, element order, Lagrange order and the three
  integration orders are `ModelSettings` fields, changed as one Author history
  entry each and emitted as header settings (the representation before the
  order, because the header's `lagrange_order` converts according to the
  representation already read), each with its own field span. The 2.30c reader
  requires an edge midpoint after a `quadratic` header (error 1131, measured)
  although the manual calls it optional, so every quadratic edge lists one: an
  author vertex (`Edge::midpoint`, a curved or imported midpoint) or a vertex
  the emitter generates after the author vertices at `(tail + head)/2` as
  exact text, with the edge's fixed flag and level-set constraints as
  `linear_to_quad()` gives them; imported midpoints are kept as author
  vertices, never dropped. A string face is an area bounded by one or more
  edges and need not close, and a string body is a set of faces
  (`fe/slidestr.fe`); the soap-film loop and shell rules no longer apply to
  strings. A Lagrange datafile lists every edge and facet interpolation point,
  so generating and importing those lists is continuation V08-02a: until then
  a Lagrange document with edges is refused and a Lagrange file's element
  lines stay labelled source owned by `data.model_order`. JSON additions are
  optional fields; format_version stays 1. Protocol v1 and the C engine are
  unchanged. Evidence: `planning/gui/validation/V08-02-native/checks.txt`.
- D-070 (V08-03 periodic and quotient models are author IR): `torus` /
  `torus_filled`, the N x N `periods` and `display_periods` matrices of exact
  expressions and `symmetry_group` are `ModelSettings` fields, changed with the
  other model settings as one Author entry and emitted after the order and
  integration settings, one period vector per line, each entry its own field
  span (`period:i:j`). A symmetry group is chosen only from the names
  `src/registry.c` `sym_register[]` registers (a GUI table reconciled with that
  file at run time); the globals a group's wrap reads (`rotation_order`,
  `generator_power`, `screw_height`, `screw_angle`, `quarter_turn_period`) are
  ordinary document parameters, not extra settings. An edge carries either a
  torus wrap (-1/0/+1 per axis, emitted as the `* + -` symbols that must follow
  its vertices; no crossing is stored empty and written `*`) or a group wrap
  code (exact text, `wrap VALUE`). Torus and symmetry group together, a wrap on
  a non-quotient model, a period matrix that is not N x N, an unregistered
  group, a facet whose wraps do not cancel and two edges with the same vertices
  and crossing are refused before any engine; a wrap that does not join the
  nearest copy of its head is a warning (the engine accepts it). In a quotient
  model Connect accepts a second edge between the same vertices, Reverse edge
  negates a torus wrap, and a body may list one facet twice with opposite
  signs (fe/twointor.fe), so body closure is edge-use balance there. The
  viewport draws a crossing to the translated copy of its head. JSON additions
  are optional fields; format_version stays 1. Protocol v1 and the C engine
  are unchanged. Evidence: `planning/gui/validation/V08-03-native/checks.txt`.
- D-071 (V08-04 simplex models and higher-dimensional authoring are author IR;
  one engine fix): `simplex_representation` is a `ModelSettings` representation
  with `surfaceDimension` k (1..N, emitted as `surface_dimension k` after the
  representation keyword; every other representation keeps 2 and emits
  nothing). A simplex facet is `Facet::vertices`, its k + 1 vertices in datafile
  order, with no edge boundary and no edges section: the engine derives the
  edges. The vertex order is the facet's orientation; the GUI states it as the
  sign of the permutation that sorts the labels and, for plain-number
  hypersurfaces (k = N - 1), as the advisory oriented content det / N! of the
  cone from the origin. Reverse facet swaps the first two vertices; a body over
  simplex facets is closed when every ridge's induced signs cancel, and
  `makeBody()` orients the selected facets across shared ridges from the first
  one. A wrong vertex count (1153/1155), a repeated or missing vertex, a
  surface dimension outside 1..N (1064) or above 2 without simplex (1107),
  edges, a non-linear order or a torus/group in a simplex model, and a body over
  non-hypersurface facets are refused before any engine; the 2.30c reader
  accepts too few vertices and a repeated vertex silently (measured). Lagrange
  simplices of order > 1, periodic simplices and view transforms stay out of
  scope. For N > 3 the vertex table has one exact column per axis (x1..xN);
  the author viewport shows a chosen projection (the space axis on each of its
  X, Y, Z), which is display state of the shell, never document state or
  source, and workplane clicks place on the projected X and Y axes. JSON adds
  `surface_dimension` and a facet's `vertices` as optional fields;
  format_version stays 1. Protocol v1 is unchanged. The engine had one defect
  on this route: `src/tmain.c` `thread_stage_setup()` walked each facet's
  facetedges, which a simplex facet does not have, so every threaded (`-p N`)
  `g` on a simplex model crashed (SIGSEGV in `get_fe_edge`), and the GUI
  starts every engine with `-p1`. The loop now reads a simplex facet's vertex
  list; soap-film, torus and quadratic results are bit-identical before and
  after in all thread settings, and threaded simplex runs equal unthreaded
  ones exactly. Evidence: `planning/gui/validation/V08-04-native/checks.txt`,
  `planning/gui/validation/V08-04-native/thread-fix.txt`.
- D-072 (V09 programs are ordered author IR executed only as whole Evolver
  programs): a `ProgramDocument` is an AuthorId, the variables its
  assignments create and an ordered top-level block of operation, assignment,
  print and printf blocks. List order is execution order. An operation block
  stores a registry `action_id` and typed values and is edited with the
  registry's own `ActionForm` in block mode, which sends nothing. An
  assignment binds its variable by AuthorId, so a rename follows every read.
  Names that `src/datafile.lex` resolves as anything else are refused from the
  generated `keywordcatalog.inc`, as are single letters (engine error 3672).
  Reading a variable before an earlier block assigns it is refused (2381).
  Emission is canonical: each block is a statement line with its `@author`
  comment plus one blank line, both owned by the block, because the engine
  reports an error on the statement line or the next one (measured). The same
  text is a `.cmd` file or a datafile read section. The GUI never evaluates a
  block. Check loads the model with the program as its read section in a
  disposable `-x` engine. Run sends the whole `.cmd` to the active simulation
  through the registry's `read` action. Engine diagnostics that name the
  emitted file map to blocks; the parser's explanation of a syntax error,
  which the engine publishes after it has closed the file, stays with the
  2408 block of the same execution. Program history is separate from the
  model document's, the console and the simulation. Protocol v1 and the C
  engine are unchanged. Evidence: `planning/gui/validation/V09-native/checks.txt`.
- D-073 (V10 control flow and selectors are nested program IR, emitted one
  block per line): a `Statement` may hold inner blocks. A compound block
  `{ }` with an optional repeat count, if with an optional else branch,
  while, do-while, for (at most one simple initializer and one increment
  command) and foreach hold ordered bodies; break and continue carry a level
  count. The element blocks are set/unset of an attribute, the assignment of
  one element's attribute (`name.attr op value` or `type[index].attr`) and an
  element operation (list, refine, delete, fix, unfix, dissolve,
  vertex_average, equiangulate, edgeswap, pop, reverse_orientation). Each
  runs over an `ElementSelector`: every element of a type, `type[index]`,
  `name.type` of an enclosing foreach, or that element itself. The enclosing
  foreach is bound by its AuthorId, so renaming its element name follows every
  inner selector and `name.attr`. Tree order is execution order. A block's
  label is its path ("3", "3.2", "3.else.1", "6.init"). Emission is
  canonical: one line per simple block and per compound header, else and
  closing line, each ending in `// @author`, two spaces per level, `;` after
  every inner block and none at the top level. `} else {`,
  `} while test` and `} N` stay on one line. A newline after a top-level
  `}` ends the command, so an `else` on the next line is engine error 2335
  (measured). Each top-level block keeps its separator line. The
  validator follows the parser's rules:
  - Variables exist from their first assignment in text order; an assignment
    in an untaken branch still creates the variable with value 0 (measured),
    which is a warning.
  - break and continue count only while, do, for and foreach, not a repeated
    block (1388, 1389, measured).
  - An element name is in scope only inside the block that binds it (2381
    outside, 2404 for an unbound `name.type`). It must be new: a program
    variable or model parameter is 1893, an enclosing name 3988.
  - Attribute and operation element types come from a measured table (1482,
    1487, 1304, 1493, 1485, 1484, 1489, 1492, 1488, 1395; 1241, 1392, 2230,
    2881, 1238, 2501, 1394, 2433, 4392). Subelements come from
    `src/yexparse.c`.
  Structural refusals (a bad element name, a slot a block does not have)
  record no history. Nesting and binding errors made by moving blocks are kept
  in the document, explained and block Check and Run. A runtime error inside
  a compound block is reported after its closing line, and the message names
  the inner line ("(source file F, line N)"). The dock maps the error to the
  inner block. JSON adds optional nested fields; format_version stays 1, and
  V09 documents re-emit the same bytes. Expression contexts gained enclosing
  element scopes. Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/V10-native/checks.txt`.
- D-074 (V11 procedures, functions and data are scope-resolved program IR
  over named entities): every name a program declares is a `ProgramVariable`
  entity bound by AuthorId with a role: `global` (created by its first
  assignment or define), `local` (declared by a local block), `parameter`
  (typed real or integer, owned by its definition block), `procedure` or
  `function`. New blocks: procedure and function definitions (top level only;
  a function has a return type; the body is the block's inner blocks), local,
  define array (real or integer, one dimension expression each), return with
  an optional value, and procedure call (bound to the program's procedure by
  AuthorId, or naming a procedure the engine publishes). An assignment may
  target an array element with one index per dimension, or a whole array.
  Expressions gain `FunctionCall` and `ArrayElement` nodes; `name(...)` and
  `name[...]` are no longer opaque. The validator resolves every name as the
  parser does (measured): a compound block's body, an else body and a
  definition's body each open a scope; parameters are one scope outside the
  body; a local joins its scope after its own block, so an earlier use names
  the global; an assignment to an undeclared name inside a body creates a
  global. A block's explicit binding must agree with what the name resolves
  to where it stands, or the block is marked (for example an assignment bound
  to a local but moved above its declaration, which the engine silently
  applies to the global). Definitions and arrays count from their block in
  parse order; the body may call its own callable (recursion). Measured
  engine rules cited: 2380 (unknown procedure or call before definition),
  2381 (unknown function, array or out-of-scope local), 2623 and 2620
  (arity), 2333 and 3893 (procedure in an expression), 3988 (function as a
  command), 2613 (duplicate parameter or local), 3704/3706 (callable name
  taken), 3605/3625 (keyword parameter), 3267/3268 (index count), 2238, 3289,
  3756 and 2871. Integer parameter and return types do not truncate
  (measured). A local at the top level covers only its own line and is
  refused. A function without `return value` returns an undefined number
  (measured) and is refused. An engine defect was measured and not fixed: a
  local array whose size is not constant fails (3209 when the call ends, or
  2046 on a later call), so a local array needs a constant size; `src/` is
  unchanged. Renames are scope-aware: only references that resolve to the
  renamed entity change, so a local that shadows a global keeps its name.
  Engine-published callables (`symbols`, D-057; counts are decimal strings)
  are guidance for the validator and the callable browser; a zero-argument
  engine procedure is refused because the published row cannot tell a
  `name := { }` macro (called as `name`) from `procedure name ( )` (called
  as `name()`); card V11a owns it. Redefinition, prototypes, permanent
  variables, initializers and macros are card V11a. JSON adds optional entity
  and block fields; format_version stays 1 and V09/V10 documents re-emit the
  same bytes. Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/V11-native/checks.txt`.
- D-075 (V12 program text is lossless source synchronized with the blocks):
  a program's text is authoritative source kept byte for byte. Each Program
  history state holds the document and its text; a program authored visually
  has no text of its own and is its canonical emission, and stays canonical.
  `importProgramText` (`gui/authoring/programsource.h/.cpp`) is an import
  adapter over the V09-V11 IR, not a second interpreter: it follows the
  engine's measured statement boundaries (a newline ends a top-level command
  unless brackets are open, a procedure or function header is read or the
  line ends in an operator or control keyword; inside braces commands need
  ';'), binds every name through the validator's scopes, keeps every
  expression's exact bytes and records a syntax map per block (its text,
  owned leading comment lines, terminator, same-line comment, field spans and
  inner-block regions). Keywords and names are case-insensitive (measured).
  Text is invalid only for lexical and structural errors the engine always
  rejects: unclosed brackets, strings or comments; if without then (2334);
  else on a new line at the top level (2335); a missing ';' between commands
  in braces (2333); a for loop's command on the next line at the top level
  (3988). Invalid text never produces a document: Apply refuses it, the text
  stays exactly as typed and saves byte for byte, the problems are listed,
  and the blocks keep the last valid program read-only (Run, Check, Undo and
  the block form wait). A visual edit on a program with its own text is
  written by `patchProgramText`: an unchanged block keeps its bytes, a
  changed field rewrites only its span (a rename only its identifier
  tokens), inserted, moved and deleted blocks carry their comments, a
  one-line braced body gains the ';' it needs, and a block whose shape
  changes is written canonically in place. Every patch is re-imported and
  must read back as the edited program, else the text becomes the canonical
  emission and the history entry says so. Re-reading text keeps AuthorIds:
  `// @author` and `// @program` comments restore them, identical structure
  maps every block and entity to the previous document, and edited text
  keeps the ids of matching blocks (longest common subsequence, then same
  kind in order). Format is an explicit history entry. Redefinitions: a
  later procedure or function definition of the same name binds the same
  entity; calls are checked against the definition in effect where they are
  read (measured: calls before a redefinition run the earlier body, calls
  after it the later one, including calls inside earlier procedures; an
  arity change makes the earlier count 2623; a function redefining a
  procedure is 3704). Command definitions `name := { ... }` and
  single-letter redefinitions `x :::= { ... }` are Command blocks over a
  `command` entity, run as `name` or `name N` (N repetitions, measured); a
  redefined letter is called as the command, not the registry action
  (measured 2380, 3660, 3899, 2383, 2377). Registry actions import from any
  of their command forms, compared token by token; the bare-letter form
  (`g 5`, `r`, `v`) keeps its spelling. Valid syntax the IR does not model
  is an Opaque block with its exact text, its coverage row and continuation
  card (V10a, V11a, V12a); it runs unchanged and never counts as visual
  coverage. A datafile's read section imports as a program. JSON adds
  optional fields (`spelling`, `text`, `coverage`, a call's `verb` and
  `repeat`, kinds `command` and `opaque`); format_version stays 1 and the
  JSON does not carry the text (the `.cmd` does). Protocol v1 and the C
  engine are unchanged. Evidence: `planning/gui/validation/V12-native/checks.txt`.
- D-076 (V13 author/run integration: explicit transitions, whole-program
  Stop, sessions the CLI reproduces): the Author model, the program and the
  simulation stay separate documents joined only by explicit transitions.
  The Author model is saved with Save model .fe (its saved baseline); Apply
  validates it in a disposable engine and then loads the saved file itself
  when the document is unchanged since the save, else a private candidate
  file. The shell records where the simulation's model came from and which
  History record loaded it (`ModelOrigin`: datafile, Author Apply, or
  snapshot - a dump or a restored checkpoint, an evolved surface and never a
  generator). A program checked against the Author model runs only when the
  simulation holds that document's last Apply and the document has not
  changed since. Run stays one whole-program `read` of the exact text
  (D-074, D-075); each Run is remembered with its History record, bytes and
  outcome. Stop is the toolbar's cooperative Stop. Engine change, bridge
  builds only (`src/bridge.c`, `src/iterate.c`): when the cancel mailbox is
  observed while a `read` command file executes, `bridge_cancel_point`
  returns BREAKFULL, the legacy interrupt level (`catcher()` in
  `src/utility.c`), so error 2073 at the next node aborts the command and,
  like any recoverable error, the rest of the command files; a typed command
  keeps BREAKREPEAT, so D-024 and D-046 are unchanged. Measured: before V13
  a Stop in a command file broke only the iteration and the file ran on;
  the 2073 node line is the line the parser had read ahead to, so a mapped
  line outside the block's own code lines falls back to the block's first
  line. The outcome stays `cancelled`; protocol v1 is unchanged. Run can
  first write a checkpoint (Checkpoint before Run) and sends the program
  only once it validates; Restore pre-run checkpoint loads it, reports the
  phase-20 fidelity and leaves the simulation holding a snapshot, after
  which Save for CLI and Import read section are refused rather than
  reconstructing a generator. Engine errors map to blocks from Run and Check
  (D-073), and from a typed command that fails in code the last Run defined
  (the message names the program file and line); choosing a mapped error
  selects its block and its line in the text pane. History to program
  appends the chosen records to the program's text as one Program history
  entry (existing bytes and AuthorIds kept, D-075) and skips, by name, errors,
  stopped or unfinished commands, model loads, program Runs, checkpoint
  dumps, prompt answers, camera commits and exports. Author and Program
  documents track their saved state; New, Open, Open .cmd text, Import read
  section, New empty and Use template ask before replacing unsaved changes.
  Save .fe + .cmd for CLI writes `<base>.fe` (the loaded model's exact
  bytes), `<base>.cmd` (the program text), `<base>-run-N.cmd` for an
  earlier Run's different text, and `<base>-session.cmd`: every History
  record after the model load, each Run as `read "<file>"`, errors, stops
  and checkpoint dumps as comments; `evolver -f <base>-session.cmd
  <base>.fe` reproduces the session. Evidence:
  `planning/gui/validation/V13-native/checks.txt`.
- D-077 (V14 authoring acceptance: measured gaps become numbered phase-21
  cards; two separate coverage denominators): V14 closes the V01-V14
  sequence with an acceptance route (`--verify-acceptance`) instead of new
  authoring features. It runs a blank-document construction journey and a
  blank-document programming journey through the real docks, import/edit/
  reload cases, an import of the whole sample corpus (`fe/*.fe`, every read
  section, `fe/*.cmd`) and of the four lexer catalogs one name at a time,
  and authoring timings. A row counts as visual only when the corpus shows
  no source-only text for it and its constructs are authored with visual
  editors against a real engine; a source-only region, an opaque block or a
  raw-text box never counts. Every outstanding row of
  `gui/authoring/coverage.csv` names, in the new `continuation_card` column,
  one of the numbered cards `21a`-`21ac` that phase 21 must close before
  release; the open scope of the older cards V06a, V06b, V07a, V08a-V08c,
  V08-02a, V10a, V11a, V12a and V12b moved into them (those files stay as
  background, marked superseded). Card 21ab holds the measured authoring
  performance miss, which has no inventory row. The phase-21 coordinator
  generates the operational cards; V13a stays the operational regression
  card. Visual-authoring coverage (`planning/gui/coverage-authoring.md`) and
  operational UI coverage (`planning/gui/coverage-operational.md`) are
  generated separately by `planning/gui/validation/V14-coverage.py`, which
  fails if the inventories share a counted row. The operational rows
  `program.io` and `program.control_flow` are language constructs owned by
  authoring rows, so they move out of the operational denominator (status
  `authoring_row`); this is a reclassification, not a scope exclusion. The
  corpus audit found a source-only label that named no inventory row
  (`data.unsupported_header`): the importer now labels each unconverted
  datafile header line by its first word (`headerCoverage`), falling back to
  `roundtrip.opaque`, and the missing family gets row
  `data.evolution_settings` (card 21o). Reviewed contract rows
  `author.model_ir` and `author.program_ir` become implemented; identity
  and runtime binding stay open (card 21b). Full release remains incomplete.
  Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/V14-native/checks.txt`.
- D-078 (phase 21 coordinator: operational cards, card order, and the
  generator scope of per-element registry numbers): the coordinator splits
  the 56 outstanding rows of `gui/commands/coverage.csv` into 24 numbered
  cards, `21ad`-`21az` and `21ba`. Each card covers one family and at most
  about 12 comparable spellings. A new column `continuation_card` maps every
  outstanding operational row to its card, as V14 did for authoring.
  `V14-coverage.py` and `V01-check-contracts.py` now fail when an
  outstanding operational row has no card. The run order is in
  `planning/gui/sessions/21.md`: V13a, then 21a-21ac (authoring, 21ab last),
  then 21ad-21ba. The cards that may end in a scope exclusion (21ag
  geomview and `system`, 21ay, 21az, 21ba) must ask the user; an exclusion
  is never decided by the card alone. V13a: a registry number the engine
  evaluates on each element of a generator names that generator's parameter
  (`ParamSpec::scopeFrom`), and `Actions::validate` opens the generated
  element's scope for it. A bare attribute such as `length` over edges is
  then valid, and `area` over edges is still explained before sending. The
  audit, measured in the CLI, found seven more such numbers: body target,
  pressure and volconst, and the constraint and boundary numbers of set and
  unset. `vertex[k].p1 := value` has no element scope in the engine (error
  1896), so its value keeps none. Protocol v1 and the C engine are
  unchanged. Evidence: `planning/gui/validation/21-analysis/checks.txt`,
  `planning/gui/validation/21-native/V13a-cli-scope.txt`.
- D-079 (card 21a: Author model open, save and text/visual
  synchronization): the Author dock opens a datafile (Open .fe) or an author
  document (Open author document) as the editable model, and has a model
  text pane with Apply text, Discard text edits and Format, like the Program
  dock. An opened datafile keeps its exact bytes (`EditorDocument` state
  `preserved`). A widget edit of a field the importer links to one token (a
  coordinate, a boundary parameter, a parameter value, a constraint
  formula, a boundary component, a body volume) rewrites only that token;
  the result is imported again and must equal the edited model. Any other
  edit regenerates the canonical text when the text has no source-only
  region; with a source-only region it is refused with the reason, because
  the generated text would drop that source. Patch ownership for structural
  edits stays with card 21c. Open is the history's baseline entry; Apply
  text and Format are Author history entries; invalid text changes nothing
  and stays as typed. The author document is `ModelDocument::toJson()` plus
  an additive optional `source` field (base64 bytes of the kept text);
  `format_version` stays 1. Opening it imports that text with the saved
  nodes as the label hint, so every AuthorId persists. The model importer
  now reads a trailing `// @author <uuid>` comment (the canonical emission
  writes one per node) as that node's AuthorId, so a generated .fe keeps its
  AuthorIds when opened again; a plain datafile has none. The document
  remembers the bytes of the file it last opened or saved. When another
  program changes that file, the text state says so and offers Reload (a new
  baseline) and Compare (the file's text in the pane as typed text, to Apply
  or Discard); keeping the document is doing nothing, and a save over the
  changed file asks first. Saves wait until typed text is applied or
  discarded, as in the Program dock (V12). Kept text is
  validated as it is (`startDatafile`), and an unchanged opened file is
  applied from its own path. Protocol v1 and the C engine are unchanged.
  Evidence: `planning/gui/validation/21a-native/checks.txt`.
- D-080 (card 21b: authoring identity and runtime binding): blocks that
  share a line keep their AuthorIds through the header's comment: a for
  loop's is `// @author <for> init <uuid> step <uuid>`, which the importer
  reads beside the old one-id form. A re-import with a hint pairs the
  blocks of one kind between two content-equal matches only when both sides
  hold the same number of them; otherwise, and for a `// @author` id already
  taken, the blocks or nodes get new AuthorIds and the import reports
  `identity_changed` (a program warning; `SourceDocument::identityChange()`
  for model text, which stays valid), which the Program and Author docks
  show. After Apply, the shell binds each author vertex, edge, facet and
  body to the engine elements whose `original` is its datafile number, read
  from the phase-12 element pages (`original - id + ordinal` is the
  original's ordinal; no mask is decoded). The map is one-to-many because
  the load splits a facet of more than three edges into triangles that keep
  its original; it is checked against the engine's edge ends and facet
  vertices, and a reload, a restarted engine, or any move of the element
  counts or mesh operation counters invalidates all of it, with the reason
  shown. One selected author element selects and highlights its first
  engine element, carrying the binding-time fingerprint. A by-id element
  answer that does not contain the current selection is an earlier
  selection's answer and is ignored (it used to drop the newer selection
  during keyboard browsing). Protocol v1 and the C engine are unchanged.
  Evidence: `planning/gui/validation/21b-native/summary.txt`.
- D-081 (card 21c: datafile lexical round trip and patch ownership): kept
  datafile text takes every Author, Declarations and Model settings edit as
  a preserving patch (`SourceDocument::patchModel`), checked by importing
  the result again: a linked field (value, formula, component, coordinate,
  boundary parameter, volume, integrand, period value) is rewritten by its
  differing bytes; an element, declaration or setting line whose words
  change is patched word by word against the canonical emission (keyword
  and value units matched in any order, case ignored), so its label
  spelling, spacing, comments and unconverted words stay; a removed node
  takes its lines, its continuation lines and the comment lines directly
  above it (not a section header's or the file's opening comments); an
  inserted node follows its previous sibling, else its next, else starts
  its section, which is created before the next section or `read`. New
  element labels are one more than the largest label of their kind. What
  cannot be written that way (a reordering, a continuation-line change of a
  multi-line declaration, a period matrix shape change, a settings change
  whose element lines would need generated midpoints) is refused with the
  reason while the text keeps a source-only region, and regenerated
  otherwise, as in 21a. Expression spans compose with file links:
  `Builder::importText` keeps each node's imported text and
  `preservingSource()` writes unchanged nodes as imported, so a
  subexpression edit sent through the Declarations dock's To builder / From
  builder changes only its own bytes. The importer follows the datafile
  lexer as measured on the native CLI (LF and CRLF): a backslash ending a
  line splices it (not in a // comment), one inside a line is refused like
  error 3659, a line without a leading integer continues the element above,
  an incomplete header expression continues on the next line, commas are
  whitespace, keywords and declaration names ignore case. The manual's
  semicolon-as-whitespace rule is not followed: `2  1.0; 0.0; 0.25` reads
  as (1, 0, 0) in the engine, so the importer refuses it. A body edge used
  once is an `open_body` warning (fe/mound.fe), not an orientation error.
  Remainders are on existing cards: fe/knotty.fe's `boundary 1 parameter 1`
  (21d) and kept-text element-order changes (21s). Protocol v1 and the C
  engine are unchanged. Evidence:
  `planning/gui/validation/21c-lexical/checks.txt`,
  `planning/gui/validation/21c-native/summary.txt`.
- D-082 (card 21d: datafile spelling aliases): the importer and the
  preserving patcher compare datafile keywords by one canonical spelling
  (`canonicalKeyword()` over `datafileKeywordAliases()`), and kept text keeps
  the file's spelling. The table holds every `datafile_keywords[]` token of
  `src/datafile.lex` spelled more than one way and gap_constant /
  spring_constant (one case of `src/lexinit.c`); `--verify-aliases` fails
  when the lexer gains a spelling the table lacks. A colon after a keyword is
  whitespace (as in the lexer), so colon section headers open sections and
  `formula`/`function`/integrand keywords take a value with or without it.
  Synonyms named only by the manual that the engine refuses (EQUATION,
  sqgauss) are refused. An alias spelling is classified under its canonical
  construct's row, so the three alias rows keep no source-only text while
  legacy energy declarations stay `data.legacy_energies` (21q). A soap film
  body may list fewer than four facets, as the engine allows (fe/sphere.fe),
  with the `open_body` warning; the Make body gesture still asks for four.
  `V14-coverage.py --tally` checks a newer acceptance tally in place of
  V14's frozen one. Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/21d-aliases/checks.txt`,
  `planning/gui/validation/21d-native/summary.txt`.
- D-083 (card 21e: datafile macros and startup file references): a
  `#define` macro is a source-level record of the kept text, not model IR
  and not a source-only region. The importer does not expand macros; each
  use is linked with the expansion the lexer reads, following rules
  measured on the CLI (exact lowercase `#define`, else error 3681;
  case-sensitive names; the latest earlier definition wins; rescanned at
  the use; backslash continuation; `//` ends it; read-section uses only with
  `keep_macros`); a self-expanding macro is refused because the CLI never
  finishes. A replacement edit rewrites only its bytes. The read section is
  a program-section record (its contents are the Program dock's), so it no
  longer counts as source-only; `keptSource()` (macros, a read section,
  includes) blocks Format and unpatchable regeneration exactly as
  source-only regions do. `keep_macros`, `keep_originals` and
  `load_library` are model settings and `parameter_file` a parameter field
  (additive JSON; format_version stays 1). Startup files resolve as the
  engine opens them, or say why not; Preview/Apply refuse a `load_library`
  model unless the engine reports a `dynamic_libraries` capability (the
  bridge publishes none; builds without ENABLE_DLL stop with error 2204) and
  a `parameter_file` the engine would not find (error 1356). Protocol v1 and
  the C engine are unchanged. Evidence:
  `planning/gui/validation/21e-macros/checks.txt`,
  `planning/gui/validation/21e-native/summary.txt`.
- D-084 (card 21f: internal variables, constants and named colors): the
  expression catalog carries the whole `src/datafile.lex`
  `internal_variables` table (104 names) and `colornames` table (22), and
  the gate checks both against the lexer (names, order, alias tokens) and
  `src/extern.h` (color integers) mechanically. Mutability is what the
  engine does, measured on the CLI for every name, not what the manual
  says: 58 read-only (SYNTAX ERROR 1414; this includes autochop_length and
  check_count, which `evalmore.c` could set but `yexparse.c` refuses), 43
  read-write, gap_constant/spring_constant set-only (they lex as the
  GAP_CONSTANT setting token, so `gap_constant := v` works and a read is
  ERROR 2385), and corona_state guarded by the MPI_EVOLVER build (ERROR
  1208 here). An alias is its canonical variable with the spelling kept;
  a color name is a Constant node of its canonical color (gray/grey are
  lightgray 7, not darkgray) with the spelling kept. A program assignment
  to an internal variable is an Assignment with `internal` set instead of a
  bound program variable (additive JSON field; format_version unchanged);
  one the action registry names stays that action. Read-only and guarded
  targets are refused before any engine with the engine's error text.
  Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/21f-internals/checks.txt`,
  `planning/gui/validation/21f-native/summary.txt`.
- D-085 (card 21g: matrix and special expression functions): the eight
  value forms of `expr.matrix` and `expr.misc` (matrix_inverse,
  matrix_determinant, the infix dot_product, sizeof, is_defined,
  valid_element, valid_constraint, valid_boundary) are one new expression
  node kind, `Special`, with a catalog checked mechanically against the
  lexer rows and the `src/command.yac` token declarations; a whole array as
  an operand (the grammar's `arraylvalue`) is a second new kind,
  `ArrayName`, which is valid only there. Semantics are measured on the CLI,
  not taken from the manual: matrix_inverse returns 1, or 0 for a singular
  matrix (the manual says it returns nothing); dot_product accepts only an
  array on each side, so it binds like a primary (`-a dot_product b` is
  -(a.b), `a dot_product b^2` is (a.b)^2) and is emitted with the
  precedence of `*`. `matrix_multiply(A, B, C)` is a command, not a value,
  so it is a Program Call block to a built-in target (`verb` "builtin",
  additive JSON value; format_version unchanged) whose three arguments are
  whole arrays; C equal to A or B is refused before any engine (3866,
  3867) and in an expression it is refused with ERROR 2385. The
  build-provided user functions are exactly this build's `src/userfunc.c`
  table (usr1, usr2), lexed case-sensitively; usr0 is refused (1448), usr3
  and above are refused as past the table although the engine's parser
  accepts them, and usr1/usr2 are allowed only in constraint formulas and
  method integrands, because the CLI crashes with an access violation
  evaluating them in a command, a parameter value or an aggregate (the
  engine passes no coordinates there). An element array attribute operand
  (`vertex[1].vat`) stays labelled for `expr.attributes` (card 21i).
  Protocol v1 and the C engine are unchanged. Evidence:
  `planning/gui/validation/21g-special/checks.txt`,
  `planning/gui/validation/21g-native/summary.txt`.
- D-086 (card 21h: string expressions): every `stringexpr` form of
  `src/command.yac` is a typed expression node. A quoted literal stays a
  String leaf; a new kind, `StringExpr`, covers adjacent literals
  (`concat`, which the lexer joins), `sprintf` (children: the format, then
  the values) and the keywords date_and_time, datafilename,
  warning_messages and transform_expr (spelling kept); a second new kind,
  `StringVariable`, is a variable that holds a text. The catalog is checked
  mechanically against the lexer rows, the grammar rules and the list of
  forms `src/evalmore.c` accepts for `%s`. Which globals hold a text is
  derived in parse order from the program's own assignments (`:=` of a text
  makes one, `:=` of a number undoes it, as measured) plus the engine's
  published string symbols; there is no separate declaration. The GUI
  never formats a text: sprintf conversions are only checked, as
  `src/evalmore.c` reads a fixed format, with the measured engine errors
  (2044, 3111), and a numeric or unrecognized conversion of a text is
  refused although the engine prints a wrong value without an error.
  Semantics are measured on the CLI, not taken from the manual: Evolver has
  no string operator or comparison (2333), a text is never parenthesized
  (2401) or a conditional branch (3824), `sprintf(...)` is 3894, sprintf's
  value list takes every value after it, and a text assigned to a variable
  that holds a number crashes the CLI (access violation), so the program
  check refuses it; `+=` of a text is 3988. print/printf blocks stay
  `program.io` (card 21z); a printf whose sprintf value is followed by other
  values stays one labelled block rather than being split wrongly. The
  expression tokenizer now ends a literal where the lexer does (at the
  first quote not preceded by a backslash), and "Set as text" writes a
  quote as `\q` and refuses a text ending in a backslash. Measured on the
  way: a variable named `g21` lexes as the command `g 21` (a program.variables
  observation for card 21x). Protocol v1 and the C engine are unchanged.
  Evidence: `planning/gui/validation/21h-strings/checks.txt`,
  `planning/gui/validation/21h-native/summary.txt`.
- D-087 (card 21i: quantity values and attribute references): named
  quantity, method instance and variable values and element attribute
  references are typed expression nodes. `QuantityValue` is `name.attribute`
  (value, modulus, pressure, target, tolerance, volconst, fixed, energy,
  info_only, conserved; an instance's value and modulus; a variable's pdelta,
  pscale (also spelled scale) and fixed) or `total name`; `ElementRef` is one
  element as the grammar's `single` names it (an element name, `type[index]`
  or `parent.type[index]`), the element of an attribute reached through
  subelements; `IndexedAttribute` is an attribute with its indexes. The
  earlier forms `ff.x` and `vertex[1].x` keep their nodes; the grammar's
  dotless paths (`edge[1] vertex[2] id`, `ff area`) import as the same nodes.
  The attribute catalog was rebuilt from the grammar: every `getattrib` rule
  with its lexer spellings plus the predefined array extra attributes, with
  the element types the CLI accepts, measured for all five element types
  (the V06 table had tag on four types, sq_mean_curvature, which is not an
  attribute, and no flags, phase, wrap, midv or the arrays). Semantics are
  measured, not taken from the manual: the INDEXED_SUBTYPE_ rules
  (1418-1423), `.value` in a datafile value ends the CLI and in a constraint
  formula never finishes (refused), `total` is not a datafile word, an
  indexed extra attribute with no element silently reads element 1
  (refused), a facetedge's valence is an engine internal error (refused),
  midv needs the quadratic model (a warning). Names come from the Author
  model (quantities, named instances, `define ... attribute` lines), the
  program text and the engine's published quantities; unknown names stay
  warnings and the engine decides. The builder's element names are the
  Program dock's at the insertion point, including the form's own foreach
  element for its where condition. The acceptance tally now parses each
  expression field in its element scopes (`ProgramDocument::
  expressionFields()`): the 183 `expr.quantity_values` nodes V14 and 21h
  counted were almost all `ff.attr` of an enclosing foreach parsed out of
  scope. Assignments to a quantity attribute (`hooke.modulus := 0`) stay
  whole blocks, noted on card 21x. Protocol v1 and the C engine are
  unchanged. Evidence: `planning/gui/validation/21i-references/checks.txt`,
  `planning/gui/validation/21i-native/summary.txt`.
- D-088 (phase-21 regression overhead): from card 21j on, a card's
  regression of earlier routes runs through the shared runner
  `planning/gui/validation/regressions.ps1`, not a per-card copy. The route
  list is `planning/gui/validation/regression-routes.txt`; a card that adds
  a gate route appends it there once. Routes run four at a time (38 routes
  in about 90 s against about 300 s serially), except bridge, workflow and
  shell, which assert keyboard focus or the startup prompt and run alone.
  Raw regression evidence stays untracked under `build-21-gui/regressions/`;
  a card commits only a one-line-per-route summary
  (`<card>-native/regressions.txt`) plus its own gate directory. Before
  this, each card committed every route's full evidence (about 500 files,
  6-7 MB per card, one route more per card) that duplicated the previous
  card's. Known failures are compared by the runner: roundtrip's 11
  CRLF-checkout FAIL lines are `KNOWN`, any other FAIL line fails the run. A
  failed route is rerun once alone and the summary records the retry and
  the first result; this covers the pre-existing keyboard-focus flake of the
  first bridge or shell window. Completed phase history moved from
  `STATUS.md` (106 KB) to `STATUS-history.md`, so a session reads only the
  current state; `STATUS.md` keeps the current card, a table of closed
  phase-21 cards and the exact next task. The GUI, the engine and protocol
  v1 are unchanged.
- D-089 (card 21j: constraint and boundary integrands): a constraint's or
  boundary's energy (`e1..eK`) and content (`c1..cK`) integrands and its
  `content_rank` are typed fields of the declaration
  (`DeclarationIntegrands`), and a boundary's `partner_hitting` is a flag.
  Each component is a V06 tree checked in the `MethodIntegrand` context
  (exparse(SDIM): coordinates x1..xN, parameters, no p1..pk, no equation),
  built in the Expression builder and set from the Constraints and
  boundaries dock. The rules are measured on the CLI, not taken from the
  manual: `energy`/`content` in any case, with or without the colon, and a
  first component on the keyword line read the same; content may come
  before energy; a second energy block replaces the first (refused: the
  model keeps one); flags and `content_rank` may continue on the lines
  before the formula or first coordinate function, and a boundary's must
  follow the parameter count (1672 before it); `content_rank` is a constant
  expression truncated to an integer. The engine integrates an integrand
  only with exactly `integrandComponents()` components (a soap film N, a
  string 1, a k-simplex C(N,k-1), src/cnstrnt.c); every other count is
  refused, citing the engine's error (1696/1449, 3228/5932, 1106) or what it
  does silently (1139: the integrand is ignored; 1695/1381: missing content
  components are evaluated as null expressions, 1253). `e1: p1` and
  `e1: y = 0` load without an error but read as P1 and y, so both are
  refused. The V05 body rule: a rim edge on a constraint or boundary with a
  content integrand is closed by it (src/calcforc.c adds it, fixed edges
  included; doc/constrnt.htm's "not evaluated over FIXED edges" does not
  hold for content), and only rims without content are named in the
  `open_body` warning; Make body accepts rims that lie on a constraint or
  boundary. Kept text takes a component as a field patch and whole
  energy/content blocks (added after the declaration, removed with their
  lines, replaced in place when their count changes) and `content_rank` as
  preserving patches. Author JSON fields are additive (`energy`,
  `content`, `content_rank`, `partner_hitting`); format_version stays 1.
  Rows `data.constraints` and `data.boundaries` are `implemented_21j`.
  `src/` and protocol v1 are unchanged.
- D-090 (card 21k: element values and orientation preview): an element
  line's valued properties are typed fields of the Author model, stored as
  written: `color`, `frontcolor`, `backcolor`, `density` (spelled `tension`
  too), `tag` and `original` on `ElementProperties`, and `pressure`,
  `volconst` and `original` on `Body` beside its volume and density. The
  rules are measured on the CLI, not taken from the manual: a color is one
  integer token or a color name (`color 1+2` warns 2115, `color 2.5` makes
  the datafile invalid); a facet's `color` sets both sides and overrides an
  earlier `frontcolor`/`backcolor`, so the importer clears them and the
  emission writes color first; density, pressure and volconst are constant
  expressions the reader takes across words, written without parentheses;
  a value on an element type the reader ignores (vertex 2105, edge 2110,
  body 2119), `opacity` (not an element word) and `colour` are refused;
  `original` must be a positive integer (a negative one is stored as a
  meaningless id); pressure with a target volume is refused as the engine
  refuses it (1203). The Author dock's value form sets one keyword on the
  selection (one Author entry) from a color swatch list or the Expression
  builder (From builder). The Apply binding follows an explicit `original`.
  Orientation preview: `ModelDocument::advisoryValue()` evaluates constant
  expression text with the declared parameters' values (numbers, pi, e,
  parameters, arithmetic, the math functions; anything else has no value),
  and the report's facet normals and a closed soap-film body's enclosed
  volume in R^3 use it; nothing evaluated there is sent to an engine. Make
  body orients a closed shell outward when its volume is known; an inward
  body is warning `inward_body`. The engine stays the authority: Preview
  reads each body's volume from the disposable engine's state and names a
  sign opposite to its target, and Apply is refused in that case. A word
  that names a user extra attribute on an element line is labelled
  `data.attributes` (21m); flags stay `data.element_qualifiers` (21l).
  Author JSON fields are additive; format_version stays 1. Rows
  `data.vertices`, `data.edges`, `data.facets` and `data.bodies` are
  `implemented_21k`. `src/` and protocol v1 are unchanged.
- D-091 (card 21l: element flags and qualifiers): an element line's flags
  are typed booleans of `ElementProperties` beside `fixed` and `no_refine`:
  `bare`, `hit_partner`, `noncontent` and `no_display`, and `efixed`, the
  edge spelling of fixed. Which reader takes which flag is measured on the
  CLI (29 probes), not taken from the manual: a vertex takes fixed, bare and
  hit_partner; an edge fixed, efixed, no_refine, bare and noncontent; a
  facet fixed, no_refine, noncontent and no_display; every other flag is
  ignored with the reader's warning (vertex 2105, edge 2110, facet 2115) and
  a body line takes none (2119). The author document refuses exactly those,
  which also removes the importer's silent acceptance of `no_refine` on a
  vertex. `efixed` is its own lexer token (EFIXED_), so the model keeps the
  spelling and the emission writes it; `nodisplay` is the same token as
  `no_display`, so it stays a 21d alias: the model is canonical and only
  kept text keeps the spelling (storing it in the model broke the 21d rule
  that a respelled file imports as the same model; measured by the aliases
  route). `symmetric_content` is a model setting (its own header line,
  Model settings check box), read back from the engine's dump in the gate;
  `area_fixed`/`fixed_area` is refused as the engine refuses it (DATAFILE
  ERROR 2101, invalid datafile). The row's other spellings stay where
  earlier cards typed them: partner_hitting on a boundary (21j) and
  ignore_fixed/ignore_constraints on a method instance (V08-01). `self` is
  not an element-line word; it is the element in a `define ... attribute
  ... function` body and belongs to data.attributes (21m). axial_point is
  labelled data.symmetry (21t). The Author dock's Element flag row sets or
  clears one flag on the selection (one Author entry) with a manual button
  for that flag's section of doc/elements.htm. Author JSON fields are
  additive; format_version stays 1. Row `data.element_qualifiers` is
  `implemented_21l`. `src/` and protocol v1 are unchanged.
- D-092 (card 21m: extra attribute declarations): `define <element>
  attribute NAME TYPE[n]...` is a typed `ExtraAttribute` of the Author
  model (element vertex, edge, facet, body or facetedge; name; one of the
  nine numeric datatypes of src/skeleton.c datatype_name[]; one integer
  literal per dimension), and an element line's initial value is a typed
  `AttributeValue`: the attribute's AuthorId and the initializer text as the
  reader takes it (a scalar's constant expression, nested braces, or a
  one-dimensional array's values without braces). The text is kept as
  written so kept text is untouched; `parseAttributeInitializer()` reads it
  with the reader's rules (src/lexinit.c read_attribute_value(): a sign
  after a space starts a value, `1 - 2` is one value, missing entries are
  zero) and the value grid writes nested braces. The rules are measured on
  the CLI (56 probes), not taken from the manual: the manual's "dim is an
  expression" is wrong (the reader takes digits only, error 1069; a
  parameter name ends the CLI); uint and long_int are accepted by `define`
  but their datafile values are never read (read_single_value() has no case
  for them; warning 2105), so a value of those types is refused; string and
  procedure are error 1068 and element_id and the pointer types are not
  offered (the engine cannot print them, error 3667); a name must be new
  across every element type (1067 for datafile keywords, lexer tables,
  parameters, other declarations and the predefined extras such as
  vertexnormal), a command keyword only warns 2328 but the attribute
  cannot be read back, a one-letter name warns 2329, and a name longer than
  31 characters is cut; a value on another element type's line is misread
  (2110 or 2511); a value named twice keeps the last. The datafile
  `function` form is refused: this engine rejects every braced function
  body in a datafile (DATAFILE ERROR 2099, or a crash without braces), so
  function attributes stay runtime commands (the read section). The
  datafile keyword table is generated from src/datafile.lex into
  gui/authoring/datafilekeywords.inc by generate_keyword_catalog.py (the
  command-side keywordcatalog.inc is unchanged). Declarations come first in
  the emission, and a first declaration patched into kept text goes above
  every other declaration, so formulas and quantities that read it follow
  it (fe/mylarcube.fe's relaxed_elastic_A reads form_factors). In a kept
  line, consecutive constraint units are one list, so `constraint 1,2`
  matches the emission's `constraint 1  constraint 2` (fe/relaxed.fe could
  not take any word patch before). The Declarations dock's Extra attributes
  form declares, changes and removes (refused while an element holds a
  value); the Author dock's value row sets or clears a value on the
  selection from an entry grid (one cell per entry, index headers, Cell
  from builder) and shows the selected element's value. Author JSON fields
  are additive; format_version stays 1. Row `data.attributes` is
  `implemented_21m`. `src/` and protocol v1 are unchanged.
- D-093 (card 21n: parameters, tolerances and warning controls): a
  parameter's optimization is typed: `optimizing` (optimizing_parameter or
  optimising_parameter), `delta` (pdelta) and `scale` (pscale) as constant
  expressions, empty for the engine defaults 0.0001 and 1
  (src/lexinit2.c read_parameter). This decides the question 21d left
  open (D-082): an optimizing parameter without pdelta takes the engine's
  default and imports, instead of the old `missing_delta` refusal. The
  rules are measured on the CLI (33 probes): pdelta/PDELTA/delta and
  pscale/PSCALE/scale in either order, with or without spaces around `=`,
  the last of a repeated keyword, and any parameter may carry them; a
  pdelta of 0 or less and a pscale of 0 load, so the author only warns.
  `constraint_tolerance` and `scale_limit` are model settings (constant
  expressions, empty for the defaults 1e-12 and 1). The emission writes them
  after the parameters, and kept text inserts a new one after the last
  parameter line, because the header is read in order and the value may
  read a parameter (the first gate run found `constraint_tolerance pp*1e-9`
  emitted before `pp`). A tolerance of 0 or less is refused (the engine
  replaces it with 1e-12, warning 2102), as is a missing value (warnings
  1099/1089, after which the reader misreads the next line); a negative
  scale limit loads and only warns. The colon spellings `dump` writes
  (`SCALE_LIMIT:`) are read. The card's "target tolerance" is a fixed
  quantity's own `tolerance`, already typed by V08-01 and set with the
  Quantities dock; the global `target_tolerance` is no datafile header
  keyword (SYNTAX ERROR 1106, measured) but a runtime internal variable,
  set by an assignment in the read section (`target_tolerance := x`, as
  dump writes it; program.variables, card 21x). Each `suppress_warning N` /
  `unsuppress_warning N` line is a `WarningControl` of the Author model in
  file order (a patch kind with its own AuthorId, written above every
  declaration so the warning is silent for the whole file). The engine keeps
  a list, measured by its dump and by WARNING 1639 (`m 0.1`, `U`): suppress
  appends (duplicates are listed), unsuppress removes one entry and does
  nothing when the number is absent, one integer literal per line (a sign
  is read, 1.5 or a second number is SYNTAX ERROR 1106, none warns 4531),
  at most 100 (4532). `ModelDocument::suppressedWarnings()` replays that
  list, and the Model settings dock shows each line's effect. Warning lines
  keep their identity by word, number and occurrence. Author JSON fields
  are additive; format_version stays 1. Rows `data.parameters`,
  `data.tolerances` and `data.warning_control` are `implemented_21n`.
  `src/` and protocol v1 are unchanged.
- D-094 (card 21o: evolution settings in datafiles): the header's evolution
  settings are typed fields of the Author model, `ModelSettings::evolution`:
  the toggles autopop, autopop_quartic, area_normalization, effective_area,
  jiggle and runge_kutta; autochop and diffusion with one constant
  expression each (empty = the line is absent, the toggle off); scale with
  one constant expression (empty = the engine's 0.1) and `fixed`. The
  Model settings dock's Evolution settings group sets them with one Author
  entry (Apply evolution settings). A row whose runtime control is in the
  phase-13 action registry (evolve.normalize_force, evolve.jiggle,
  evolve.runge_kutta, evolve.diffusion, evolve.scale, evolve.fix_scale)
  takes its title, meaning and manual section from the registry; autopop,
  autopop_quartic, autochop and effective_area have no registry entry
  (their runtime rows are cards 21ak and 21av) and name their toggle.htm
  sections. The rules are measured on the CLI (38 probes): the colon
  spellings dump writes (`DIFFUSION:`, `SCALE: x FIXED`) and any case load;
  a missing value warns 1080/1079/1103 and the reader then misreads the next
  line, `=` after the keyword is SYNTAX ERROR 1106, and `scale fixed` is
  1103 then 1106, so all are refused; a repeated line keeps the last value
  (a fixed scale stays fixed) and a second setting on the same line is read
  too, but the author refuses both and asks for one line each; `fixed` on
  the line after scale is read as that scale's fixed and is refused.
  autochop 0 or less, diffusion 0 and a fixed scale of 0 or less load:
  the author only warns (a negative diffusion or starting scale loads as
  written). It also warns about autopop with an optimizing
  scale (the manual says to use a fixed scale), runge_kutta with an
  optimizing scale (the manual: fixed scale only), autopop_quartic without
  autopop, and autochop on a soap film: in the measurement the native engine
  crashed (exit 139) at the first `g` of a soap-film cube with autochop,
  from the header and from the runtime toggle alike. That is an engine
  defect this card does not investigate; `src/` is unchanged. The reader
  takes a `scale` line directly after a parameter declaration as that
  parameter's pscale (src/lexinit2.c read_parameter reads tokens, so a
  comment or blank line does not separate): `scale 0.05` is then SYNTAX
  ERROR 1106 and `scale = 0.05` silently sets the parameter's pscale. The
  importer refuses such a line. The emission writes the evolution settings
  after the parameters and tolerances (their values may read a parameter),
  scale last. When scale would be the only line there, it goes above the
  parameters if it reads none, and the author refuses it if it reads one.
  Kept text inserts a new setting before the first later setting line, or
  after the last parameter or setting line, or at the end of the header
  (not after a period matrix keyword). A scale that reads no parameter goes
  above the first parameter; an evolution value that reads a parameter
  declared below it is refused. conj_grad is no datafile header keyword
  (SYNTAX ERROR 1106, measured): the importer refuses it and names the
  read-section toggle `conj_grad on` (as dump writes it), and the dock
  says so. Author JSON adds an optional `evolution` object; format_version
  stays 1. Row `data.evolution_settings` is `implemented_21o`. `src/` and
  protocol v1 are unchanged.
- D-095 (card 21p: named quantity and method closure): a compound quantity,
  a quantity's starting Lagrange multiplier, a method instance's element
  modulus, the default method names and the special normal vector are typed
  fields of the Author model: `Quantity::function` (either spelling,
  `function` or `formula`, which excludes a method list),
  `Quantity::lagrangeMultiplier`, `MethodInstance::elementModulus`,
  `ModelSettings::lengthMethodName`, `areaMethodName`, `volumeMethodName`
  and `hessianNormal` (c1..cN). The Quantities dock sets the first three
  (Kind "function of values", Function from builder, Lagrange multiplier,
  and an element_modulus choice of the real scalar extra attributes of the
  method's element); the Model settings dock's "Default methods and special
  normal" group sets the rest (each default lists the model's method
  instances and the compiled methods of the element it sums over; the
  components come from the Expression builder). A function is checked in a
  new expression context, QuantityFunction: no coordinates, the values of
  method instances and of quantities declared above. The rules are measured
  on the CLI (47 probes): a method list with a function is 1737/1740, a
  name declared below is 2381/1741, a coordinate 1447/1741, an empty
  function 1741; lagrange_multiplier is read for every role but used and
  dumped only for fixed and conserved quantities, so other roles warn, and
  a missing value is 2126; element_modulus must name a real scalar
  attribute of the method's element declared above (2123 undeclared, below
  or an array, 2124 another element, 2125 not real); a default method name
  is an instance name first, then a compiled method (any case), unknown is
  1559/2446 and unquoted 2485/2590/2096; an edge method as a soap film's
  area method loads with area 0 and is refused; a repeated name line or
  normal block keeps the last and is refused; a missing normal component
  loads and warns 1253 at each use and is refused; an out-of-order or extra
  component is 1106 and an empty one 2095. The engine ends a scalar
  integrand at the next keyword, so the importer now does too. The method
  catalog adds two generated columns from basic_gen_methods[]: whether the
  gradient and the Hessian are real functions (null_q_grad / null_q_hess
  mean none; 14 rows have no gradient). A method without a gradient is
  refused in an energy, fixed or conserved quantity (engine error 1578 at
  the first iteration). The knot, curvature and elastic families (74
  methods) carry a measured table (`methodNotes()`): the error in a string
  model (the init needs 2-D facets), the error outside the linear model
  (reported by `M 2` once the value is computed), the facet extra
  attributes the elastic inits look up with their sizes, and ackerman's
  largest space dimension. Every family method in a soap-film cube, a string
  loop, the cube without the attributes it needs and after `M 2` is refused
  by the author exactly where the CLI refuses it (233 probes). Three knot
  normalizers compute for minutes after `M 2`; the probe stops them after
  20 s and counts them as taken, as the author does. Because a text with a
  model error cannot be opened, fe/mylarcube.fe without its define lines is
  now refused on open (its relaxed_elastic_A quantities need poisson_ratio,
  2165); the 21m route checks that refusal and declares the attributes on a
  copy without those quantities, then the quantities again. A first
  declaration of its kind in kept text now goes after the last line of any
  earlier kind (it went after the nearest earlier kind, which could put a
  quantity above an attribute it reads). Author JSON adds optional fields;
  format_version stays 1. Rows `data.quantities`, `data.methods` and
  `data.method_defaults` are `implemented_21p`. Measured and not in this
  card: `parameter pp=2` (no spaces) loads in the engine but the parameters
  importer does not read it. `src/` and protocol v1 are unchanged.
- D-096 (card 21z: output and flow control): errprintf and binary_printf are
  printf blocks with a verb, and a print or printf block carries an optional
  output redirection (`>>` append, `>>>` overwrite, `|` pipe) with its target
  kept as an exact string expression. The Program dock names the file or
  command as plain text (written as a quoted literal) or takes a string
  expression from the builder. eprint is a typed unary Expression node with
  the tightest binding (src/command.yac `%nonassoc EPRINT_`). abort and quit
  (spelled quit, exit or bye) are flow blocks. Semantics are measured on the
  CLI (69 probes, `21z-output/engine-rules.txt`) and in the real engine, not
  taken from the manual. eprint prints to standard output, not standard error.
  Its value has no datatype: as an operand it is engine error 3711, a
  comparison of it is unreliable (a where predicate stopped filtering), in a
  while test it corrupts the evaluation stack (1298 or 5243), in a repeat count
  it is 1387, and `print eprint x >> file` crashes the CLI. The author refuses
  all of these and accepts eprint in the 15 positions where the CLI runs it.
  errprintf writes to standard error and ignores a redirection, which only
  creates or empties the file (warned). binary_printf writes little-endian
  bytes with its own conversion loop (`%d` two bytes, `%ld` four, `%f` four,
  `%lf` eight, `%s` a text; `%%` is read as a conversion; an unrecognized
  letter takes no value; 3212, 4023); unredirected, its bytes enter the
  transcript (warned). printf and errprintf conversions reuse the 21h sprintf
  checks (one src/evalmore.c routine), so `%i`, `%c` and `%ld` are refused as
  unrecognized; a printf whose sprintf value takes the rest of the list is now
  one typed value, refused as 3111. A numeric redirection target is 2331,
  2332 or 2330. A redirection of any other command, or a second redirection,
  stays kept text on `program.files` (card 21aa). abort ends the whole run:
  the procedure, loop or command it is in, the rest of the file and every file
  that read it; ERROR 3234 names its line and the dock maps it to the abort
  block; output already written stays, later definitions are not read, and the
  model is kept. quit ends the model: the real engine drops the surface and
  waits for a datafile at NO_MODEL, and the CLI exits with code 0; the check
  warns. Rows `program.io` and `program.flow` are `implemented_21z` (visual 74
  of 80). Author JSON adds optional fields; format_version stays 1. `src/`
  and protocol v1 are unchanged.
- D-097 (card 21aa: files, dynamic commands and action blocks): the program
  IR adds five statement kinds. File blocks hold read, load, permload,
  addload, dump, logfile and keylogfile (a file, or off/on), system, chdir,
  postscript, ooglfile, binary_off_file and shell, with the argument kept as
  an exact string expression; exec holds its command text the same way. A
  Report block is a whole-model `list` report (topinfo, bottominfo,
  attributes, procedures, constraint, boundary, quantity, method_instance).
  A GraphicsMenu block is the P output menu with its choice and the answers
  its prompts read from the program's next lines; the answer lines are
  written without indentation or AuthorId comment, because the prompt reads
  the whole line. A Subcommand block is a compound whose commands are read
  one line each until `q`. Menu and subcommand are typed only at the top
  level (or inside a subcommand): inside braces they read the lines after
  the whole command (measured), so that text stays kept and a block built
  there is refused. The 21z redirection (`>>`, `>>>`, `|`) now follows any
  simple command and a braced block; a second redirection stays kept text.
  Backquoted commands before an assignment's value are the assignment's
  `init` slot (labels `N.init.K`, AuthorIds as `init <uuid>` on its
  comment); the dock inserts them with a new slot choice. `show element_gen`
  is typed as the element operation 21w already refuses. Semantics are
  measured on the CLI (143 probes, `21aa-files/engine-rules.txt`) and in the
  real engine: load ends the program and runs the new datafile's read
  section; permload is ERROR 3364 in every measured position, including a
  permanent command typed at the prompt, so it is refused; exec sees only
  globals (2381) and its errors end the program; backquoted commands work
  only as the whole value of `:=` to a variable as the last command of its
  block (elsewhere a wrong value, 2045, 1298, 3805, a crash, or the rest of
  the command running twice). The checker refuses the measured failures with
  the engine's error (2346, 2373, 2374, 2338, 2350, 2352, 2351, 2206, 3364,
  2334, 2381, 2045, 3805) and warns about load, system, chdir, keylogfile and
  the menu's plan. A Run whose load block ran changes the model generation;
  the Program dock then records the model origin as an Apply does (D-076):
  the datafile resolved as `path_open` does, the Run's History record and the
  file's bytes. A load it cannot resolve (a string expression, exec text, a
  relative name after chdir) is the new origin `Program`, which Save for CLI
  refuses. The manual gains `doc/syntax.htm#backquote`. Rows
  `program.files`, `program.exec` and `program.action_blocks` are
  `implemented_21aa` (visual 77 of 80). Author JSON adds optional fields;
  format_version stays 1. `src/` and protocol v1 are unchanged.
- D-098 (card 21ab: authoring performance): the V14 misses were quadratic
  bookkeeping, not re-reading. `sameProgram` and the hinted program import
  found every block's label (a walk of the whole program) before comparing
  it; the label is now found only for the difference message. The model
  emitter counted every newline of the source so far for each line; it now
  counts from the last span. `tokenAtOrAfter` scanned the token list for
  every source link; it is now a binary search. No check was weakened: a
  program patch still imports the current text in full, compares it block by
  block with the current program, re-imports the patched text in full and
  requires block-by-block equality with the edited program; a model patch
  still re-imports and compares the whole document. Emitted bytes, the
  engine and protocol v1 are unchanged. `--verify-acceptance` now times the
  program patch three times (the median is the result), checks that it
  re-reads as the edited program and rewrote only the edited block, requires
  generated-text gestures under 100 ms at 600 and at 5000 vertices, and
  records one kept-text gesture at 5000 vertices. That kept-text gesture
  (an opened `.fe`, a preserving model patch per commit) takes about 1.7 s
  and is split to card 21ab1, which owns the redundant imports and the
  whole-document JSON comparisons of `patchModel`.
- D-102 (card 21ad: startup options): the engine's command-line options are
  composed by a Startup options dialog (gui/startup.cpp) and applied only by
  starting a new isolated engine, because `src/tmain.c` reads them once. No
  engine change was needed: each of -f, -x, -w, -e, -q, -a, -a-, -i, -p, -d,
  -m, -E, -l and -Z was measured under `--bridge` and behaves as in the plain
  CLI, so all are composable and none is shown unavailable. -Z in particular
  works: its pause arrives as a console prompt (input context `other`) and
  the Files dock shows the engine process id to attach a debugger to. -l sets
  a flag nothing reads; the dialog says so rather than hiding it. -w is
  composed alone (the engine sets exit_after_error with it) and locks the -x
  box. Options with no control (for example -Q, -y) are kept as recorded.
  Restart engine now reuses the running engine's option list, and an engine
  that -x or -w ended is reported as ENDED with the error number, not as a
  crash. The gate compares GUI and CLI stdout and stderr line for line with
  prompt text removed (the CLI prints prompts, the bridge publishes them) and,
  for -m only, heap addresses masked. The card's `list quantities` is a
  syntax error in both front ends; `show_all_quantities on` then `Q` is the
  listing compared.
- D-103 (card 21ae: session close, exit, help and working directory): the
  card assumed `whereami` prints the working directory. It does not: it prints
  the stack trace at a debugging breakpoint (src/evaltree.c
  WHEREAMI_COMMAND_, doc/debugging.htm#whereami) and nothing at the main
  prompt, and no engine command prints the directory. The engine therefore
  publishes its own current directory as the optional additive v1 state field
  `working_directory` (src/bridge.c `add_working_directory`, `_wgetcwd` as
  UTF-8 on Windows), present with or without a model; and under
  `EVOLVER_BRIDGE` on Windows `chdir` takes a UTF-8 name (`bridge_chdir`,
  like `bridge_fopen`), so the dialog can choose a non-ASCII directory. The
  CLI build is unchanged. File > Working directory shows that field and
  changes it with the registry's `chdir`; a relative name is taken from the
  engine's directory, not the window's. `whereami` moves from
  `session.chdir` to `debug.interpreter` (card 21ax), where breakpoints are.
  File > Close model sends the word `quit` (a datafile can redefine the
  letter q, not the keyword); the engine releases the model and waits at its
  file-name prompt. File > Exit, which closing the window now is, asks
  before unsaved Author, program or source text is lost (V13), then sends
  `quit` at the main prompt and `quit` again at the file-name prompt, where
  `src/tmain.c` exits with code 0; at any other prompt, while a command the
  user started runs, or after 15 s it falls back to the protocol shutdown as
  before. Close model needs no guard: it changes no document. Help > Command
  help sends `help <topic>` (or bare `help`, the same as h, H and ?) and shows
  the engine's standard output for that request only (a new `Engine::printed`
  callback, without the client's console notes) next to the first
  `doc/*.htm` anchor named after the topic, or the help entry when none is.
  `session.chdir` now needs a model: at the file-name prompt a typed line is
  a datafile name.

- D-104 (card 21af: file scopes and session logs): the Files dock offers read,
  load, permload and addload by name, with registry previews and their own local
  manual links. Source Run and whole-program Run retain the D-057/D-076 read
  route. permload is a named unavailable choice: the prompt and a permanent
  command both refuse with 3364 and load nothing, as 21aa already measured.
  The engine publishes capabilities.permload=false and permload_reason;
  the form shows that reason next to its exact preview and manual link.
  addload keeps the surface, renumbers new elements and skips the incoming read
  section. A combined model has no single saved generator and uses the existing
  command-origin guard. The optional additive v1 `session_logs` field reads
  the engine's own active flags and remembered names at safe boundaries,
  including NO_MODEL. A successful command outcome cannot prove logging:
  start_logfile/start_keylogfile may fail fopen with only stderr, and
  evalmore.c's KEYLOGFILE_ query returns logfile_flag. The bridge reads both
  globals directly; the CLI and parser are unchanged. The Files dock displays
  this state after controls or typed commands, and sends nothing to poll it.
  Start appends to a file; Stop closes it. Logging commands require the main
  prompt, so the registry and dock disable them at NO_MODEL. Unknown or ended
  engines show State unavailable. F uses a separate logfd and records parsed commands without output;
  it is not a logfile alias. A named F control publishes logfd != NULL,
  answers only the engine's exact filename prompt (138-byte limit) and states
  that starting replaces the file (command.c uses fopen w). The control
  refuses existing filenames; doc/single.htm now describes replacement. Transcript and keystroke controls
  use explicit commands.

- **D-105 (2026-10-02): External process consent and unavailable transports
  (21ag).** The named system form uses the existing interpreter CRT call;
  every registry dispatch requires a plain-text modal confirmation showing
  the exact OS line and Evolver source, default No. Empty, multiline and NUL
  lines are refused. No production confirmation bypass is added. The gate
  clicks the actual dialog buttons. `bridge_system` records and prints the
  CRT return value in bridge builds only; optional `last_system_status` is
  the Windows exit code or POSIX raw wait status, -1 on invocation failure.
  A nonzero external result leaves legacy command outcome unchanged.
  Interactive shell requires child-terminal input the bridge cannot forward,
  and is unavailable with a published reason. Native Geomview starts are
  refused with 2076 because OOGL is absent; all five P choices and gv_binary
  show the published backend/reader reason and existing manual sections.
  No scope exclusion is taken and OOGL file export stays available. Each
  added registry subaction identifies its existing grouped coverage row via
  coverageRow; the inventory denominator remains 196. Off-desktop gate forms
  and confirmation dialogs retain the parent's off-desktop position.


- **D-106 (2026-10-02): Resolve 21ag's kept-text acceptance regression.**
  Keep the exact 5000-vertex vertex+edge gesture and under-100 ms target.
  Optimize only importer allocations, repeated field/identity lookups and
  source-token indexing; plain numeric-looking vertex rows may avoid general
  qualifier parsing, while every commit still fully imports, expression/model
  validates and compares the changed text. Distant/reordered source links
  retain binary-search fallback and the same token-end convention. Acceptance
  verifies every large-model source link and refuses malformed numeric-looking
  expressions. No engine, emitted byte or threshold changes. Separate final
  real-engine acceptance passes 48/48 at 94.5 ms and the exposed external-I/O
  gate passes 50/50. The batch's timing and long-path source failures remain
  recorded beside the final separate passing checks; no exclusion is taken.

- **D-107 (2026-10-03): Bound 21ah to display entry and predicates.**
  Close `display.open` through five registry-backed Display dock controls:
  bare show (built-in s behavior), show/show_expr edge or facet predicates,
  and restoring each command's engine defaults. Predicates use the existing
  expression validator with the selected element in scope. Engine defaults
  differ from a predicate of 1 for edges. Preserve the all-edges wireframe
  setting and the engine's UNSHOWN rules. Bare show captures at the graphics
  prompt and publishes after q returns to the main owner boundary; no extra
  publication boundary or renderer is introduced. With autodisplay off,
  show_expr sets its predicate without opening graphics or publishing geometry.
  The real-window gate compares bytes/SHA-256, shown IDs, GPU buffers and pixels,
  and independent CLI reports. Split annotations/colorfile to 21ah1 and closing
  display/backend arrays to 21ah2; these remain inventory rows and the parent
  remains open. V01 explicitly includes both bounded cards with the same scope,
  gate and prompt checks as coordinator cards. No scope exclusion is taken.

- **D-108 (2026-10-03): Engine-owned positioned text and measured colorfile
  capability (21ah1).** Optional additive v1 display fields publish complete
  text entries with engine IDs, exact REAL x/y, strings, count, ID limit and
  explicit whole-entry budget omissions. Read owner state before other detail
  lists spend the shared 40 KB/1500-token budget, accounting for worst-case
  JSON escaping. Reload clears text and IDs belong to model_generation;
  an open delete form refuses a reused ID after generation or session change.
  Registry-backed dock forms preview display_text and delete_text; the add
  form names the variable receiving the returned ID and keeps multiline
  caption bytes. The viewport draws only published entries at lower-left
  window coordinates, using black 18-pixel text and newline spacing;
  Qt font rasterization is a rendering approximation. No client annotation
  store or palette is added. The engine retains colorfile's backend filename.
  Two real RGB map files yield identical indexed snapshots; the file palette
  is not published. A named colorfile control is disabled by the published
  display_colormap capability and its reason. Typed commands retain legacy
  behavior. No parser, primitive encoding, required v1 field or limit changes;
  no exclusion. The exposed real-window gate passes 82/82. 21ah2 is next;
  the parent stays open.

- **D-109 (2026-10-03): Close display and measured backend array semantics
  (21ah2).** close_show/show_off invoke the isolated engine's null native-window
  callback; named controls publish that unavailable reason and leave the
  integrated viewport open. view_transform_parity's lexer keyword is disabled
  without a registered replacement (reads 2381, indexed writes 2380). The
  disabled view_transform_swap_colors keyword is replaced by a registered
  integer array: its READONLY flag does not prevent indexed writes. Publish
  exact storage values and allocation, not a derived parity or boolean array.
  A registry form writes 0/1 and requests an ordinary display; it checks bounds
  and session/generation. Existing transform_colors_flag semantics are retained.
  Publish complete torus/inverse period matrices together or explicit budget
  omissions, and show them read-only. geomview reuses 21ag. No parser change,
  second renderer, exclusion or new required v1 field.

- **D-110 (2026-10-03): Discoverable camera spellings and separate surface
  isolation (21ai).** Six named rotations and one navigation form use ordinary
  show_trans, reaching the existing graphics-key processor with its 6-degree,
  1.2-scale and 0.25-translation rules. R and m use engine bounds rather than
  substituting a client fit. Current view_dimension/view_matrix are optional
  owner-state fields; geometry still carries its immutable captured view.
  Reconcile the viewport from current state while preserving a local preview.
  Arrow previews display the exact native control byte in hex. Main zoom/Z is a model-deletion operation,
  so expose it in a separately labeled surface isolation form with accurate
  effects and the body limitation. It sends noninteractive zoom, preserving
  the registry's existing protection against redefined single letters. No
  camera ownership, parser, primitive encoding or protocol-limit change.

- **D-111 (2026-10-03): Prompted jiggle controls and bounded evolution split
  (21aj).** Close jiggle alone; split gravity to 21aj1 and optimization/motion
  to 21aj2. Registry reply fields identify their expected engine prompt,
  and the existing shell prompt plan sends them through the single dispatcher.
  Never concatenate prompt answers as command arguments or reproduce the
  perturbation in the client. Expose longj's repeated random-wave seed prompt,
  blank defaults and numeric vectors with measured space-dimension checks.
  Preserve its stale energy until evolution/recalc. Reject prompt actions as
  single-command Program blocks. Abandon an unfinished plan after recovery
  returns to the main boundary, preventing replies from leaking into later work.

- **D-112 (2026-10-03): Measured gravity controls and setter repair (21aj1).**
  Close gravity alone. Four registry-backed Evolution controls expose the
  constant with recalculation, explicit on/off, prompted built-in G and direct
  gravity_constant assignment. The existing `set gravity value` fails 2532;
  replace it with `{ gravity_constant := value; recalc }`, proven equal to typed
  G value in two engines and CLI. Quoted `'G' value` silently ignores the value;
  use quoted G only with its prompt plan. Quoted G and variable commands bypass
  bare-letter redefinitions. Preserve direct assignment's stale energy and
  on/off's stored constant, including zero; explain these in the forms.
  Blank prompt replies preserve flag/constant. Disable using the existing
  published simplex gravity capability; never compute gravity in the client.
  No numerical engine, parser, protocol change or exclusion. 272/272 real-window
  gate passes; parent 21aj stays open for optimization/motion on 21aj2.

- **D-113 (2026-10-03): Optimization and explicit motion closure (21aj2).**
  Expose optimize, move, recalc, pause, notch and burchard as named Evolution
  dock/registry forms; expose existing analysis.ritz as the demonstrated Ritz
  action rather than duplicate its registry definition. Optimise is measured
  equivalent to optimize. Keep recalc user-driven; panel refresh is inert.
  Bridge PAUSE_ through existing bridge_input, context other, until an explicit
  empty or b reply. CLI stdin behavior is retained with safe EOF initialization.
  No parser, numerical solver or protocol-version change. Notch respects the
  published simplex refusal. Limit Burchard to 46340 steps to avoid its legacy
  integer-square overflow; document lack of early Stop and restoration only
  after normal completion. Gate 230/230 in a real off-desktop NVIDIA window:
  exact two-engine and CLI parity on cube/mound. No exclusion. Parent 21aj closes.

- **D-114 (2026-10-03): Automatic topology settings and bounded split (21ak).**
  Close `evolve.autopop_chop` alone; remaining `toggle.topology` moves to 21ak1.
  Four registry forms and Evolution dock controls expose explicit flags and
  cutoff, with exact previews and local manuals. Read optional owner-state
  `topology_settings` directly from globals; no recalc/poll/client default.
  Autopop on immediately examines vertices for popping, preserves scale mode;
  quartic modifies the threshold only. Assignment uses `autochop := value`,
  proven to preserve the flag. The manual's `autochop_length := value` fails
  1414 in this parser; correct the manual, preserve engine syntax. Whole-model
  refinement halves the published cutoff. No numerical or parser rewrite,
  protocol-version change or exclusion. Gate evidence and all failures are
  recorded under 21ak-native and 21ak-topology-settings. Parent remains open.

- **D-115 (2026-10-03): Remaining topology modifiers (21ak1).**
  Close `toggle.topology` and parent 21ak with nine named Evolution dock and
  Evolve registry forms, explicit on/off, exact previews and local manuals.
  Extend optional owner-state topology_settings with nine direct boolean reads.
  Publish the engine's coupled disjoin/enjoin and to-edge/to-face behavior;
  no client-invented defaults or setting mutations on refresh. Document force
  deletion's topology effect and the Kraynik edge attribute prerequisite.
  Preserve parser and topology algorithms; no protocol-version change or
  exclusion. Real off-desktop GPU gate passes 770/770, including actual octa
  vertex popping, zero engine consistency counts and exact two-engine/CLI parity.
  Next 21al; stop before implementing it.

- **D-116 (2026-10-03): Torus period prompt and bounded 21al split.**
  Close mesh.torus_duplicate using the existing registry form and prompt plan.
  Preview quoted y and its numeric reply; validate the index against published
  space_dimension in the form and dispatcher, and match the actual prompt before
  replying. Preserve engine capability and letter-redefinition behavior. Refuse
  emitting a prompted operation as a single program block without its reply.
  No engine/parser/topology/protocol change or exclusion. Real off-desktop GPU
  gate 137/137: exact independent-engine/CLI energy and complete-list parity on
  all three twointor periods and a 2D 100grain duplication, zero connectivity
  counts and viewport updates. Remaining families move to 21al1 (merge/rebody)
  and 21al2 (guided predicates); parent stays open. Next 21al1; stop here.

- **D-117 (2026-10-03): Confirmed merge operands and rebody (21al1).**
  Close mesh.merge_rebody with five named registry controls and local manuals.
  Capture operands separately from the engine-confirmed typed oriented
  selection; read-only signed edge/facet IDs preserve orientation and the
  first capture stays unchanged while choosing the second. The dispatcher
  requires the capture's session, generation and revision and exact ordinal;
  any main-command revision change requires recapture. Refuse repeated source
  elements, wrong types, modified/unconfirmed operands and runtime selection
  program blocks. Rebody remains whole-model legacy behavior, with explicit
  display entry when the result needs showing. No engine/topology/parser/
  protocol change or exclusion. Gate 185/185 on the real off-desktop NVIDIA
  Qt window, exact independent p1 engine and fresh CLI parity, zero consistency
  counts, actual merges/orientation changes and disconnected body splitting.
  Operational 169/196; visual 80/80. Parent 21al stays open for 21al2.

- **D-118 (2026-10-03): Guided delete/dissolve predicates (21al2).**
  Close mesh.delete_dissolve and parent 21al with two named Mesh registry
  forms, mesh.delete_where and mesh.dissolve_where, opened from the menu and
  the Mesh panel. Scope is explicit: every element of one type, or one
  element captured with the 21al1 confirmed-selection identity store. The
  where clause comes from named choices: an attribute comparison limited to
  measured per-type pairs, or constraint/boundary membership. Keep the typed
  generator forms. Delete offers only edges and facets (engine ERROR 1392).
  Refuse pairs that are engine errors or end the CLI before sending. A
  SelectedElement parameter that does not apply is not required. No engine,
  topology, parser or protocol change; no exclusion. Real off-desktop GPU gate
  156/156 with exact independent-engine/fresh-CLI parity and zero consistency
  counts. Operational 170/196; visual 80/80. Next 21am; stop here.
- **D-119 (2026-10-03): Model order spellings and the M prompt (21am).**
  Close model.order alone under the one-family bound; move model.attributes
  to 21am1 and model.create_elements to 21am2. Parent 21am stays open. Add
  four Model registry forms on the model.order row, each with its own local
  manual anchor: model.linear (`linear`), model.quadratic (`quadratic`),
  model.lagrange (`lagrange n`, n 1..MAXLAGRANGE 20) and model.order_prompt
  (built-in `'M'` plus its one-digit prompt reply 1..9, because change_model
  reads only the first character). Keep the existing model.order enum form.
  `lagrange n` carries no model_order_change capability: it is the one
  conversion the simplex model accepts. linear, quadratic and M keep that
  capability, which refuses simplex (command.c M refusal, ERROR 1454). M on
  a linear model above three dimensions returns before its prompt, so form
  and dispatcher refuse it. The prompt plan bypasses a redefined M letter.
  The legacy `check` reports one "bad facet list" per facet for Lagrange
  order >= 3 (facet-interior control points; plain CLI does too), so the gate
  requires that exact count there and zero otherwise. No engine, parser or
  protocol change; no exclusion. Real off-desktop GPU gate 329/329 with exact
  independent-engine and fresh-CLI parity. Operational 171/196; visual 80/80.
  Next 21am1; stop here.
- **D-120 (2026-10-03): General attribute set/unset and run-time declaration (21am1).**
  Close model.attributes with three Model registry forms, each with its own
  local manual anchor: model.set_attribute (`set`), model.unset_attribute
  (`unset`) and model.define_attribute (`define <type> attribute`). Set and
  unset reuse the 21al2 scope (whole model by type, or a confirmed selection
  capture checked by the shared dispatcher) and where choices, now shared
  helpers. Per-type tables refuse attributes the engine does not set or
  unset; fixed takes no value; constraint and boundary take a number or a
  declared name; a declared extra attribute takes an optional array index.
  An indexed attribute followed by a where clause is an engine segmentation
  fault (measured), so the form sends the manual's other order,
  `set gen where cond name[i] value`. Built-in words are refused as
  attribute names (engine ERROR 2379/2532). Define sends no dimension for 0,
  since `real[0]` is an empty array. ParamSpec dependsValue gains `a|b`
  alternatives and a leading `!`. The phase-12 Inspector edits stay. No
  engine, parser or protocol change; no exclusion. Real off-desktop GPU gate
  231/231 with exact independent-engine and fresh-CLI parity of complete
  lists, energy and read-back values. Operational 172/196; visual 80/80.
  Parent 21am stays open; next 21am2; stop here.
- **D-121 (2026-10-03): Run-time element creation (21am2).**
  Close model.create_elements and parent 21am with four Model registry
  forms, each with its own local manual anchor: model.new_vertex,
  model.new_edge, model.new_facet and model.new_body. Each sends
  `print new_...(...)` so the engine itself reports the new ID. Vertex
  coordinates are split at top-level commas and must match the published
  space dimension (engine parse ERROR 2217 otherwise). Edge endpoints and
  facet loops are typed IDs or confirmed captures from the 21al1 identity
  store (two vertices; 3-6 oriented edges in loop order). The shared operand
  check now refuses any repeated capture. Repeated loop elements and soapfilm
  loops under three edges are refused; missing IDs and broken loops are left
  to the engine (ERROR 2009-2013), which checks before mutating. Simplex
  facets take exactly surface dimension + 1 typed positive vertex IDs in the
  linear model only, because CREATE_FACET_ writes the given IDs into the
  corner array unchecked. Typed forms can be program blocks; captures cannot.
  No engine, topology, parser or protocol change; no exclusion. Real
  off-desktop GPU gate 219/219 with identical printed IDs, exact
  independent-engine and fresh-CLI list/energy parity and zero consistency
  counts. Operational 173/196; visual 80/80. Next 21an; stop here.

- **D-122 (2026-10-03): Element orientation, wrap and flags (21an).**
  Close model.orientation_and_wrap with nine Model registry forms, each with
  its own local manual anchor: model.reverse_orientation, model.wrap_vertex,
  model.frontbody, model.backbody and set/clear forms for the bare,
  hit_partner, no_refine, noncontent and nodisplay flags. Scope and where
  choices are the 21am1 helpers; a single-type capture is sent as
  `type[n]`. Each form shows the captured element's current value from the
  published state. To make that possible, element page entries gain
  optional additive fields: the flags, `orientation` for edges and facets
  (NEGBOUNDARY) and an edge's `wrap` in a symmetry model; per-entry token
  estimates rise to 64/102/150. Protocol v1 is unchanged. Flags are offered
  only for the element types the engine takes. Only published bodies are
  sent, because a missing body or 0 silently changes the facet's body. The
  wrap form takes only a captured vertex, because the engine does not check
  a typed ID there. It needs the symmetry_group capability and a linear or
  quadratic model (ERROR 4323). Torus shifts are packed into the 6-bit wrap
  fields. `no_display` is classified as the lexer synonym of nodisplay, shown
  by parity. `self` is classified as an expression word inside attribute
  function bodies (ERROR 2400 elsewhere), not an operation. doc/elements.htm
  gains the first hit_partner section. Measured: reversing a facet keeps the
  body volume, as the manual states, so the gate checks the facet changing
  sides, not the volume changing sign. No parser or topology change; no
  exclusion. Real off-desktop GPU gate 306/306 with exact independent-engine
  and fresh-CLI parity and zero consistency counts. Operational 174/196;
  visual 80/80. Next 21ao; stop here.

- **D-123 (2026-10-03): Quantity tools (21ao).**
  Close analysis.quantities and model.quantity_conversion with seven registry
  actions, each with its own local manual anchor: analysis.quantity_report
  (Q), analysis.list_quantity and analysis.list_method_instance (`list
  quantity` / `list method_instance`), analysis.on_quantity and
  analysis.on_method_instance (vertices, edges or facets; facetedges not
  offered), model.convert_to_quantities and display.showq. Quantity names
  are checked against the published list; method instance names are not,
  because only attached instances are published and `define
  method_instance` can add others. Forms show the published quantity,
  instance and quantity mode. To make the mode visible, state values gain
  the optional additive boolean `everything_quantities`; protocol v1 is
  unchanged. The conversion control is disabled once converted.
  Classified: everything_quantities as the datafile keyword and the
  read-only variable; ignore_constraints and ignore_fixed as method-instance
  declaration options (ERROR 3988 alone), authored by 21p/21l and shown
  from published instance flags; quantity, method, method_instance,
  global_method and the integrand words as aliases of the authoring rows
  data.quantities, data.methods (21p) and data.integrand_aliases (21d).
  Applying an instance to elements (`set ... method_instance`) is not part
  of these rows. No parser or topology change; no exclusion. Real
  off-desktop GPU gate 161/161: control and typed reports equal in two
  engines; Q after the control's conversion equals -q and the
  everything_quantities keyword byte for byte; exact fresh-CLI parity.
  Operational 176/196; visual 80/80. Next 21ap; stop here.

- **D-124 (2026-10-03): Element reports (bounded 21ap).**
  Close analysis.element_lists with two named Analysis registry actions,
  analysis.list_attributes and analysis.list_procedures, each with its own
  local manual section and exact preview. The existing generator/selection
  listing stays the report path. show is an alias of the demonstrated 21ah
  View controls, and showq an alias of 21ao's Publish display. The gate
  passes 187/187 in the exposed off-desktop GPU window: reports equal typed
  commands in the same engine, a second p1 engine and fresh CLI byte for
  byte, including empty matches, declared attributes and procedure names.
  No engine/protocol/numerical change or exclusion. Under the card's
  one-family scope bound, energy/force inspection moves to 21ap1 and
  parent 21ap remains open. Operational 177/196, visual 80/80. Stop here.

- **D-125 (2026-10-03): Energy/force inspection (21ap1).**
  Close analysis.energy_force and parent 21ap. Analysis registry controls
  invoke built-in 'i' and 'E'; E uses the existing filename reply plan, with
  overwrite disclosure and bounded one-line replies. The missing single.htm#E
  manual section now documents the actual stored-force dump and its dimensions.
  Analysis and Selection offer mean_curvature and vertexnormal reads using
  confirmed captured vertices. They run explicit interpreter print commands,
  never in inert state queries: model expressions can fail or have effects.
  Exact previews include private temporary report paths; command_finished reads
  the closed file, avoiding any timing assumption across the stdout pipe.
  Printed digits are shown in Selection and Console and cleared on revision,
  session or identity changes. Failed reads retire their files and results.
  ActionForm now owns its immutable metadata, fixing the lifetime of a form
  built from a customized report specification. No alternate parser is added.
  Optional additive v1 capabilities explain no simplex mean_curvature routine
  and E's component output limited to space dimension 2 or 3. energy is a
  quantity-role keyword, alias of data.quantities (21p); standalone energy and
  print energy fail with ERROR 3988 and 2385. No exclusion or numerical change.
  Exposed off-desktop NVIDIA gate 167/167: exact same-engine i/E reports and
  inspector digits, independent p1/fresh CLI parity, constrained/periodic/
  simplex normal samples, four-dimensional E limitation, stale/forged capture
  refusals and recovery from zero special normal (ERROR 2212).
  Operational 178/196; visual 80/80. Next 21aq; stop here.

- **D-126 (2026-10-03): Information queries (21aq).**
  Close analysis.info_queries with an Information group in Advanced Analysis
  and matching registry forms for history, datafilename, date_and_time,
  list topinfo, list bottominfo and total name. procedures aliases the
  demonstrated List procedures action. Reports appear in Console. Explicit
  captured length, area, valence and oid reads reuse 21ap1's reviewed temporary
  reports and exact-digit inspector lifecycle; no automatic evaluation.
  Oid captures preserve a signed ordinal in their typed reference. The
  capture validator and dispatcher agree on that reference and refuse stale,
  forged or wrong-type operands. Facetedge valence remains refused because
  its evaluator reports internal error 1298. All expression-only spellings
  alias demonstrated expression-builder nodes (21h/21i and this gate).
  total name is the quantity.value alias, with a published quantity required;
  quants.htm#total documents it. No exclusion or engine/protocol/numerical change.
  Exposed off-desktop NVIDIA gate 291/291: stable reports and printed values
  equal same-engine typed commands, independent p1 engine and fresh CLI.
  History adds its current read before evaluation; a repeat retains the
  earlier bytes and adds one entry. Date/time comparisons run within one
  second, then prove clock rollover. Signed oid, capture refusals, inert
  initial energy/topology and zero consistency count are demonstrated.
  Operational 179/196; visual 80/80. Next 21ar; stop here.

- **D-127 (2026-10-04): Geometry queries (21ar).**
  Close analysis.geometry_queries with Analysis registry forms, Geometry
  queries in Advanced Analysis and explicit confirmed-element Selection reads.
  All eight spellings alias demonstrated expression attribute nodes; catalog
  dihedral includes string vertices. midv requires quadratic edges (2066);
  dihedral requires soap-film edges or string vertices (1465/1466/1467).
  Capture validation, temporary reports, exact digits and revision retirement
  reuse 21ap1. No automatic evaluation, exclusion, engine/protocol/parser or
  numerical method change. sqcurve uses the non-star engine curvature routine;
  no nonzero triple_point/tetra_point or working setters are claimed.
  Exposed off-desktop NVIDIA gate 330/330: 24 exact same-engine, independent p1
  and fresh CLI comparisons on film/string and quadratic/Lagrange control
  points, configured curvature, capture refusals and zero check_count.
  Operational 180/196; visual 80/80. Next 21as; stop here.


## D-128 - Curvature energy controls follow owner applicability (2026-10-04)

Card 21as closes toggle.curvature with eight named registry forms and an
Advanced Analysis group. Exact on/off previews and local manual anchors;
the engine publishes the eight flags and separate applicability/capability
booleans. Irrelevant controls are hidden; missing capabilities refuse dispatch.
Legacy formula settings use the linear 3D soapfilm curvature declarations,
outside quantities_only mode; boundary_curvature also applies to the named
sq_mean_curvature family that reads this flag. Named formula selection remains
with the method settings. No interpreter, force, energy or parser change.

div_normal_curvature has no implemented force (1646/1761). Its capability is
false with that published reason; the applicable control explains the refusal.
This is an accurately unavailable operation, not a scope exclusion. The native
gate demonstrates the real recoverable diagnostic and subsequent evolution.
Kusner/conf_edge clear the other flag even for off; effective_area on enables
area_normalization and off leaves it enabled. UI reports both engine effects.
The header spelling for squared Gaussian curvature is
squared_gaussian_curvature (or square_gaussian_curvature), not sqgauss; the
manual's erroneous header synonym is corrected without changing the lexer.

Real exposed off-desktop NVIDIA gate: 403/403, exact owner state and every
printed energy/coordinate versus independent p1 engine and fresh p1 CLI,
through g 5. Constrained boundary and converted named-method cases included.
Evidence: [checks](validation/21as/curvature-settings/checks.txt).
Operational 181/196; visual authoring 80/80. Stop before 21at.

## D-129 - Second-order forms answer only planned prompts; broken engine paths are unavailable (2026-10-04)

Card 21at closes analysis.hessian, toggle.solver, toggle.hessian_modes and
analysis.metric_flows. saddle, saddle expr, lanczos expr and
lanczos(expr,expr) are registry forms. Each documented hessian_menu choice
that works in this engine is a named form (Newton solve 1-2-3, E, L, R,
Z with X, P, V, B, C, D and M). The form sends the bare hessian_menu command
and answers only its planned prompts through the existing prompt plan and
input route. It may move (4), seek (S) or make a trial move (4 then 7), and
it always exits with 0. The menu reads replies with atof/atoi into 30-byte
buffers, so only numeric literals of at most 29 characters are accepted.
Y, U and G change the same owners as the explicit ysmp, bunch_kaufman and
squared_gradient forms. They are aliases and have no separate form.

Measured engine defects are published as unavailable, not as exclusions:
- hessian_menu F (conjugate-gradient lowest eigenvalue) segfaults; it has no
  form. 9 (debug printf; the manual says not to use it) and = (a nested
  subshell) are not offered. The console remains for them.
- dirichlet and dirichlet_seek: dirichlet() zeroes its assembled system before
  factoring it (1839/1837), and it is unsafe under YSMP. Capability
  dirichlet_flow is false.
- sobolev and sobolev_seek run on linear soap films without volume, pressure
  or fixed-quantity constraints (2082). The capability also reflects the
  engine's stale fixed_constraint_flag after a load, until the next iteration.
- metric_convert fails with ERROR 1329 (yexparse.c has no case for it). Its
  synonym metric_conversion works. With a metric, metric conversion makes g
  loop forever (iterate.c reuses v_id in a nested FOR_ALL_VERTICES), so only
  switching it off is offered.
- blas_flag: this build has no -DBLAS (warning 2472), and its evaluator then
  continues into the ritz case. It is never sent.
- squared_gradient with hessian_normal on segfaults at the next recalc
  (square_grad reads Hessian projections). Each switch is refused while the
  other is on, and turning the enabled one off stays available.

The new state fields are additive v1: second_order.metric_convert,
move_constraints and last_eigenvalue, plus the capabilities sobolev_flow,
dirichlet_flow, metric_conversion and blas with their reasons. There is no
change to the interpreter, the parser or any numerical routine.

## D-130 - Flow model switches publish owner flags; sobolev_mode is unavailable (2026-10-04)

Card 21au closes toggle.flow_models. Nine registry forms are in Evolution >
Flow models: sobolev_mode, dirichlet_mode, deturck, zener_drag, pinning,
self_similar, ambient_pressure, volgrads_every and homothety. Each form has
an exact on/off preview and a local manual anchor. The engine publishes each
owner flag with its coefficient in the optional additive
`values.flow_settings`. zener_coeff and self_sim_coeff are published only
when the model defines them. "deturck on" and "homothety on" ask for a
weight or target. The form answers that one prompt through the prompt plan.
A blank reply keeps the current value; load resets the target to 1.

sobolev_mode is accurately unavailable. Its evaluator flips dirichlet_flag
and then clears it, so sobolev_flag never changes; the command only converts
the model to named quantities. The capability flow_sobolev_mode is false and
publishes that reason. dirichlet_mode requires a linear soap film (2144) and
switching it on converts the model to named quantities. deturck requires a
soap film. homothety and ambient_pressure require bodies (1233).

pinning gives equal state and energy against the typed command. No shipped
sample and no two-constraint fixture showed an observable effect, because
the projection after each move re-imposes the constraints. The record keeps
this as a measured note, not as a claimed effect.

There is no change to the interpreter, the parser or any numerical routine.

## D-131 - Numeric switches and extrapolation; mobility-matrix paths are unavailable (2026-10-04)

Card 21av closes toggle.numeric and analysis.extrapolation. Evolution >
Numeric settings and extrapolation has forms for estimate, post_project,
normal_motion and old_area, with exact on/off previews. The engine publishes
their owner flags in the optional additive `values.numeric_settings`.
check_increase, effective_area and metric_conversion are aliases of the
demonstrated evolve.check_increase, curvature.effective_area and
hessian.metric_convert forms. "Extrapolate energy" sends extrapolate; the
single letter e prints the same report. utest applies to the simplex model.

approx_curv and stability_test share the mobility matrix code, and both
crash this engine. We measured these crashes:
- approx_curv on, then g: crashes with fixed vertices, volume constraints,
  constraints or strings.
- stability_test: crashes or corrupts memory with fixed or boundary vertices.
For that reason only an off form exists for approx_curv (capability
numeric_approx_curv is true only while the flag is on), and stability_test
is unavailable with its published reason. The gate shows both crashes in
throwaway CLIs. There is no change to the interpreter, the parser or any
numerical routine.

## D-132 - Console output switches and string execution (2026-10-04)

Card 21aw closes toggle.output and program.execute. Advanced Analysis >
Console output and execution has registry forms for quiet, quietgo, verbose,
quietload, break_after_warning and show_all_quantities. The engine publishes
their owner flags in the optional additive `values.output_settings`, together
with the count of new accumulated warnings. "Print warning messages" sends
print warning_messages. Execute command string sends exec with a string
literal. Execute built command string sends exec sprintf format, arguments,
which is the string builder. Start subcommand interpreter opens the nested
Subcommand: prompt. The user answers it in the console, and q returns to the
main prompt. The transcript channels stay separate.

Two engine facts shape the forms and the gate. First, load resets quiet,
quietgo and verbose (lexinit.c), so the gate sets each switch after loading
the model. Second, verbose prints a memory report of the process: heap
address, heap size and allocated blocks. These values differ between
processes, so the gate masks them, and every other byte is compared.
break_after_warning aborts only the command that warned (3109). After a
warning raised inside sobolev, the CLI exits with 127; the gate therefore
uses a Hessian warning. There is no change to the interpreter, the parser or
any numerical routine.

## D-133 - Breakpoints on Program blocks; whereami and single unset are unavailable (2026-10-04)

Card 21ax closes debug.interpreter. Program dock > Debugging sets a
breakpoint on the selected block. The block must sit inside a procedure,
function or user command. Its line is taken from the file the last Run read,
through the emission's statement spans; the gate checks that line against
the file text itself. The command is "breakpoint name line". If no Run has
happened yet, or the program changed since the Run, the control refuses.

Reading the program again redefines its procedures. This clears their
breakpoint flags, even though the engine keeps its list (measured). So a
breakpoint is hit by calling the procedure. "Call procedure" sends
exec "name". The optional additive `values.breakpoints` lists each recorded
breakpoint with `active`, which tells whether a node still carries the flag.
The dock marks a redefined breakpoint as inactive.

At the Debug ("name" line N) prompt, Step (n), Continue (q) and Abort command
are sent as replies to that prompt only. Anywhere else they are refused.
Abort ends the whole command (3234). Print procedure source sends exprint.
alice is a real command in alice.c: it integrates a test bump over soap-film
facets. It is a form that answers its three prompts. The manual's text at
misc.htm#alice describes burchard instead; that is recorded, not changed.
phase is an alias of the demonstrated expression-builder attribute. on and
off are the state choices of every demonstrated toggle form.

Two items are unavailable, each with a published reason and a real
demonstration:
- whereami crashes at every breakpoint (WHEREAMI_COMMAND_ reads a null return
  node). At the main prompt it prints nothing.
- "unset breakpoint name line" is a syntax error (2333). The grammar has only
  "unset breakpoints", which removes all of them.
There is no change to the interpreter, the parser or any numerical routine.

## D-134 - Memory and profiling diagnostics are controls with their build facts (2026-10-04)

Card 21ay closes debug.memory and analysis.profiling. It needs no scope
exclusion. Advanced Analysis > Memory and profiling diagnostics has registry
forms for:
- free_discards, dump_memlist, flush_counts, reset_counts, reorder_storage
  and renumber_all;
- Profiling times (T, single-letter alias), print profiling and
  reset_profiling.
Each summary states what the command changes. renumber_all and
reorder_storage change element ids or order. Every command completion
advances state_revision, so a capture made before either one is refused,
whether the command came from the control or was typed.

These are build facts, published as optional additive capabilities with
reasons:
- time_profiling is false: no cycle timers on 64-bit MinGW, so T prints
  "Profiling not enabled on this system."
- evaluation_profiling is false: no PROF_EVALS.
- memory_strings is false: dump_memlist names no source lines.
dump_memlist describes the memory of each process, so the gate compares its
sections, not its sizes or addresses. reorder_storage needs all five
*_order_key attributes; a missing one gives ERROR 2188. doc/single.htm gains
the missing T section. There is no change to the interpreter, the parser or
any numerical routine.

## D-135 - Platform and developer toggles; the build-only switches show their reason (2026-10-04)

Card 21az closes toggle.platform_debug without an exclusion. Advanced
Analysis > Platform and developer toggles has registry forms for
big_endian, little_endian, debug, itdebug, memdebug, assume_oriented and
autorecalc. The engine publishes their owner flags in the optional additive
`values.platform_settings`. ysmp, blas_flag and ribiere are aliases of the
demonstrated hessian.factorizer, hessian.blas_flag (unavailable without BLAS)
and evolve.ribiere forms. mpi_debug is accurately unavailable: this is not
the MPI build, and the capability mpi is false with its reason.
doc/toggle.htm gains an MPI_DEBUG section.

What we measured:
- binary_printf writes 258 as 00 00 01 02 under big_endian and as
  02 01 00 00 under little_endian.
- The debug trace goes to stderr.
- autorecalc is set on at every load (lexinit.c), although the manual said
  the default is off. With it on, a command that sets recalc_flag (for
  example set facet tension) recalculates at once; with it off, the energy
  waits for recalc. A .modulus assignment does not set the flag.
  doc/toggle.htm now states the default the engine sets.
- memdebug output describes the memory of each process, so the gate does
  not compare it.

## D-136 - METIS and MPI in a build without either; phase 21 operational coverage closes (2026-10-04)

Card 21ba closes analysis.metis and parallel.mpi. cmake/FindMetis.cmake
finds no METIS library for this build. So metis, kmetis, body_metis,
metis_readjust, ometis and metis_factor are visible and disabled with the
published `metis_partitioning_reason`. In the independent engine, each typed
command reports that this Evolver is not compiled with METIS. No METIS-build
partition parity could be run, and that is recorded rather than claimed.

The phase-16 metis_factor control sent "metis_factor on", which is a syntax
error. It now sends the grammar's bare metis_factor. repartition is disabled
with the mpi reason (warning 5005 when typed). parallel_exec and task_exec 0
are available: without MPI they run on task 0, the only task, and print what
exec prints. task_exec with any other task gives 3169. mpi_task is an alias
of the demonstrated expression attribute (0 in this build). doc/commands.htm
gains METIS_READJUST and REPARTITION sections.

With 21az and 21ba, every outstanding operational row is closed:
operational 196/196 and visual authoring 80/80, with the two reviewed
exclusions unchanged.

## D-137 - Phase 22 names its hardware, fixtures and targets (2026-10-04)

The GUI_PLAN section 6 targets had never been calibrated. Phase 22 names them
for this workstation and records each one as a target, not as a claim. The
user may revise these choices.

The hardware is Windows 11 Home, NVIDIA GeForce RTX 4080 SUPER with OpenGL
4.6.0 NVIDIA 591.86, a 32-thread processor and a 1.5 desktop scale. The
engine and CLI run at -p1.

| Fixture | Model | Size |
| --- | --- | --- |
| Small | fe/cube.fe | 24 facets |
| Typical | fe/cube.fe refined 4 times | 6144 facets |
| Large | fe/cube.fe refined 6 times | 98304 facets |

| Measure | Target |
| --- | --- |
| GUI handling of input and Stop during long solves | under 100 ms |
| Longest event-loop gap during a long solve or heavy output | under 100 ms |
| Small-model state after each completed command | within 250 ms |
| Orbit on the typical dataset | 30 frames/s or better |
| Engine cancellation latency | reported |
| CLI versus bridge g 20 timing | reported |
| Working sets, transcript bound, element page bound | reported |

Keyboard: every toolbar operation has a shortcut, every menu an Alt
mnemonic, and the action search (Ctrl+Shift+A) reaches every registry
action. The shortcuts are Step F10, Run F5, Stop Shift+F5, Refine Ctrl+R,
Refresh state Ctrl+Shift+R, Restart engine Ctrl+Shift+N and Startup options
Ctrl+Shift+O. DPI and layout are checked at QT_SCALE_FACTOR 1, 1.5 and 2.

## D-138 - Fixes for the bottlenecks phase 22 measured (2026-10-04)

The measurements found three defects, and each now has a targeted fix:
- The bridge's geometry chunks had a count bound only. 96 full chunks are
  6 MB, which is more than the 4 MB queue budget, so the next control frame
  failed the session closed. With autodisplay, refining the 6144-facet
  surface ended the engine with code 3. `emit_chunk_locked` now also waits
  for byte room, and keeps two control frames of headroom. The queue stays
  bounded; only the idle owner waits.
- A 12k-line list blocked the GUI event loop for 603 ms. The console keeps
  only 2000 blocks, so lines of one chunk beyond that are no longer laid out
  before being discarded, and painting is suspended during the insert. The
  gap is now 76 ms, and the transcript is unchanged.
- Tabbed dock titles were elided ("I...", "E...") at every scale. They now
  scroll at full width.
The protocol v1 limits are unchanged, and no numerical routine changes.

## D-139 - The Windows package: layout, toolchain and self-test (2026-10-04)

Phase 23 ships the GUI as a per-user Inno Setup installer. The toolchain is
pinned: Qt 6.8.3 with MinGW-w64 GCC 13.1.0 for the GUI (D-014), TDM-GCC
10.3.0 for the engine and CLI (`build-native`), and Inno Setup 6.7.3.
`evolver.iss` refuses any other Inno Setup version.

The install directory holds:
- `evolver-gui.exe` with the Qt and MinGW runtime that windeployqt chose.
  The TLS and network-information plugins are removed after windeployqt,
  because the loopback socket never uses them. Software OpenGL and the D3D
  compiler are left out, because the GUI requires desktop OpenGL.
- `evolver-engine.exe`, plus `evolver.exe` with `evolver-cli.cmd`, which
  sets EVOLVERPATH to the installed `fe` and `doc`.
- `fe/` and `doc/` from the repository, without `AGENTS.md`.
- `licenses/`: NOTICES.txt, the LGPL-3.0, GPL-3.0 and GCC runtime
  exception texts, the MinGW-w64 runtime and winpthreads notices, and the
  cJSON license. Surface Evolver itself has no license file. NOTICES.txt
  quotes the manual: "freely available" and "free of charge".
- `MANIFEST.sha256`, with the hash of every staged file.

The GUI treats a directory as an install when `evolver-engine.exe`,
`fe/cube.fe` and `doc/commands.htm` are beside its executable. Only then:
- The engine's EVOLVERPATH gets the installed fe and doc after the working
  directory's entries.
- The manual comes from the installed doc.
- A GUI started in its install directory, or in one it cannot write, uses
  `Documents\Surface Evolver` as the GUI and engine working directory.
- Open model starts in the samples while the working directory has no
  datafile.
A build tree is unchanged, so earlier gates are unaffected. The GUI's file
resolution (author, program loads) now reads the engine's actual
EVOLVERPATH instead of rebuilding it or reading the GUI's own environment.

Uninstall removes the install directory, the uninstall entry and the Start
menu folder. It keeps `Documents\Surface Evolver` and the user's files.
Installing for all users needs administrator rights and the installer's
privilege dialog. Only the per-user path is checked.

Known limitation: `evolver.exe` is the legacy CLI. It reads EVOLVERPATH and
file names in the ANSI code page, so an install path outside that code
page cannot work for the CLI. The GUI and engine are not affected. The
self-test records this as a note and skips the CLI in such a path.

The phase-23 gate is `selftest.ps1` on a clean Windows machine. A run that
finds a compiler, CMake, Qt, a WSL distribution or EVOLVERPATH labels itself
a developer-machine pre-check. Such a run does not count as the gate.

## D-140 - User accepts the install pre-check as phase-23 closure (2026-10-04)

After reviewing the submitted results and their developer-machine classification,
the user instructed: "lets count this as a pass". Accept phase 23 as complete
and waive the separate clean-machine run. This explicitly changes D-139's
acceptance requirement; it does not change the recorded test environment.

Evidence: `validation/23/clean-machine/evolver-package-selftest/checks.txt`
passes 14/14 and GUI 22/22 on DESKTOP with CMake, Qt and two WSL distributions.
The installer SHA-256 matches `validation/23/build.txt`. CLI is skipped for
the non-ANSI install path; the earlier ASCII-path pre-check passed 17/17
including CLI. Preserve the original evidence unchanged.

The clean-machine environment remains untested. Existing limitations and
untested all-users installation/non-ASCII profiles remain explicit. No other
phase-24 gate or coverage requirement is waived. Next: phase 24 release audit
and user guide, using this acceptance for its installation criterion.

## D-141 - Release audit defect closure (2026-10-04)

The user requested all release-checklist items fixed, authorizing 24a, 24b
and the final matrix. The normal Windows verbose memory report uses locked
native CRT-heap enumeration after a captured owner stall in `_heapwalk`.
The console replaces its document directly for a chunk that evicts every
retained block. Smaller chunks still append, and exact final-2000-block and
raw-stream behavior is preserved. No numerical, parser, protocol, queue-limit
or performance-target change; HEAPLIST debug behavior is unchanged.

Three isolated native Qt/NVIDIA runs pass output-settings 197/197 and
usability 68/68; the full rebuilt matrix passes 94/94 without retries or
expected failures. Matching installer checks pass Unicode 14/14, ASCII
17/17 and GUI 22/22 each. D-140 is still the only waived requirement; the
clean-machine and broader-platform limits remain explicit. Checklist and
audit are complete for the selected matrix, ready for the final build.
See [release checklist](release-checklist.md) and
[fix evidence](validation/24-fixed/summary.md).

## D-142 - Modeling-grade viewport and desktop polish plan (2026-10-04)

After the release audit, the user asked for 3D view and interface improvements
toward the quality of modeling programs such as Fusion and ANSYS, and approved
the [viewport design](../viewport/archive/2026-10-04-modeling-viewport-design.md).

Scope: navigation and orientation (view cube, triad, standard views, pivot
orbit, zoom to cursor, mouse presets), rendering and display modes including
mesh display, and app-wide polish (icons, toolbars, viewport HUD, theme, live
Model tree, context menus, hover). Mesh quality analytics, result contours and
multi-selection are deferred; when analytics are taken up, their values come
from optional additive read-only engine fields, not display floats.

Accepted choices: everything the engine camera can express stays
`view_matrix` (D-029 unchanged) and perspective is display-only; identity
camera is FRONT, viewed from +X with +Z up; the cube is for space dimension 3
only; default presentation is Engine style with Studio lighting, and a Legacy
preset reproduces the phase-17 picture; the section plane drives the engine's
`clip_coeff`/`clip_view`; Lucide SVG icons with Qt6::Svg join the pinned kit
and the installer. No engine, bridge or protocol change is planned.

Gate policy for this plan only (the user's choice of lighter gates): each
phase VP1-VP7 adds one real-window `--verify-*` route to
`validation/regression-routes.txt`, runs the full regression batch and writes
one summary in `planning/viewport/validation/`. No session cards or per-card
STATUS entries; STATUS.md carries a pointer. Real-engine and real-graphics
requirements are unchanged.

## D-143 - Fluid modeler for capillary engineering (2026-10-04)

The user clarified that "meshing" means creating bodies interactively, as in
Fusion or ANSYS modeling (for example a liquid cube on a plate), with tools for
fluids engineering, in addition to the D-142 scope. They approved the
[fluid modeler design](../fluid/archive/2026-10-04-fluid-modeler-design.md).

Accepted choices: solids are walls modelled as constraints, never meshed;
wetting, omitted-face volume and omitted-face gravity always use contact-line
integrals, as doc/mound.htm recommends; the generator derives those fields
exactly for plane, cylinder, sphere and cone walls and refuses other cases
(including contact lines crossing wall corners) with a diagnostic; all four
scenario families (drops, bridges, containers, multiple fluids and bubbles);
parametric primitives plus sketches with extrude and revolve, solved by an
in-house 2D solver; no booleans; design-time expressions are evaluated with
the existing advisory evaluator to build the initial mesh, while runtime
physical inputs are engine PARAMETERs; gravity is a generated
`facet_vector_integral` energy for any direction; designs are `.evfd` files;
mapbox `earcut.hpp` (ISC) is vendored; the Design camera is GUI-local.

Outputs set up automatically: geometry measures, pressure and wall forces,
units with a cited fluid library and Bond number, and an on-request stability
check through the existing eigenvalue tools. No engine, bridge or protocol
change. Gate policy is D-142's, with known-solution physics gates listed in
the design. Execution order interleaves FM1-FM7 with VP1-VP7; see
`MODELING_IMPLEMENTATION_PROMPTS.md`.

## D-144 - FM1 runtime integrands and adhesive support (2026-10-04)

FM1.9's first real-engine run demonstrated a concrete incompatibility with
FM1.8's modulus spelling: assigning theta_Water_Plate from 30 to 140 and
changing gx/gy/gz left the wetting modulus and numerical wall field frozen.
Energy differed from a freshly generated reference by 0.2779766984348479;
complete body gravity differed by 0.009728628566277776. All six static
plane self-checks passed, so the orientation and tolerance were retained.
The failure is preserved in build-21-gui/fluid-core-attempt-1/checks.txt.

A named instance modulus is a load-time scalar (doc/quants.htm#instance
modulus), not an expression reevaluated when a parameter changes. FM1 emits
unit instance moduli and puts the wetting coefficient and Bond parameter
inside the vector integrands. The plane gravity correction is derived as
a polynomial including the symbolic gx/gy/gz variables. This preserves
MD-1, MD-2, MD-8 and MD-10 and uses the existing engine without any bridge,
protocol or numerical change. The second run's edited and regenerated
energy and gravity match exactly. No tolerance was widened.

Support means a wetted contact constraint can transmit adhesion, including
the required pendant G=-2 mound case. An isolated liquid under nonzero
gravity is refused. Requiring every supporting face to lie downstream of
the centroid would incorrectly reject the plan's pendant case, whose
contact face is upstream of the initial cube under +Z gravity. No new
wall type or force calculation is introduced.

An additional CLI check (fluid-evidence/runtime-before-fix.txt) found the
same load-time caching for implicit facet density: changing tension_Water
to 1.4 and bond_Water to 2 gave 0.84541604141593529 instead of scaling the
complete free-plus-wetting surface energy. The free facets retain their
nominal implicit density 1, and a facet_scalar_integral energy with scalar
integrand tension_Water-1 supplies the runtime change. The real route now
checks the complete scaling law at the unchanged 1e-9 tolerance. The first
check differed by 7.9713916e-16; the corrected rectangle mesh differs by
4.1849805815324328e-15, both at floating-point roundoff scale.
Closed wetted facets remain the static self-check variant, not a runtime
study. Public document/generator interfaces remain unchanged.

## D-145 - Regular rectangular face meshes in FM1 (2026-10-04)

The FM1 mound gate exposed sliver triangles from earcut on densely sampled
rectangular boundaries. With one study refinement the original mesh reached
the 2000-step limit at energy 25.779453274115273 (G=5), outside the unchanged
0.5 percent comparison with mound.fe. Three refinements exceeded the route's
600-second wait twice. A rectangular triangle-quality test failed before
the correction; manifold, orientation and target-length checks still passed.

Rectangles use a regular grid whose boundary counts match the shared-loop
sampler. The diagonal length stays within the target length. Other planar
faces, including caps and holes, retain earcut and conforming longest-edge
refinement as MD-5 specifies. The corrected initial mound has 360 facets;
one study refinement gives finer resolution than the reference's final
388-facet mesh and passes both mound comparisons. Default StudySettings
still use three refinements. No public interface, solver limit, numerical
tolerance, engine or protocol is changed. Failed probes and runs are retained
in planning/fluid/validation/FM1-attempts.txt and their raw build directories.

## D-146 - Bridge constraint-edge classification for VP3 (2026-10-05)

VP3's required live constraint sample failed: mound.fe published zero
constraint-class segments. A new real-engine test independently reproduced
zero instead of four contact edges. graphgen checks HIT_WALL on the edge,
but projection and constraint status maintain that attribute on vertices.
The user explicitly authorized closing VP3 before FM3 and expanding scope
where necessary. This is a narrow exception to the post-release plans'
no-engine-change constraint; FM3 itself retains that constraint.

The bridge snapshot capture adds the existing CONSTRAINT_EDGE bit from the
source edge's constraint map only when both endpoints have active membership
in that same constraint. It reads owner state without expressions or writes.
It preserves hidden edges, synthetic edges and constraint-facet suppression;
inactive one-sided guards and vertex-only membership do not qualify. Both
standalone edges and facet corners use this rule. No record layout or
protocol field changes, numerical change, or legacy CLI change is needed.

Real-engine tests cover the four mound contact edges, removing/restoring edge
membership, removing endpoint membership, hiding edges, and inactive/active
one-sided guards. Original VP3 failures remain in the recorded evidence.

## D-147 - Viewport swap interval (2026-10-05)

On the current Intel hardware OpenGL machine, the default synchronized swap
capped the real orbit loop at 60.1083 FPS and delayed small state arrival to
36.60 ms. The existing phase-22 presentation floor is 67.779 FPS and the VP3
state-arrival limit is 25.30 ms. These failures and the old NVIDIA baseline
are preserved; no threshold or baseline is rewritten.

Request swap interval 0 in the production desktop QSurfaceFormat, before
QApplication creates any windows. QOpenGLWidget painting remains event driven;
there is no render loop, polling command, software renderer or verification-only
format. The subsequent real presentation route measures 159.655 FPS with the
same orbit loop and unchanged threshold. Other gates still require validation.

## D-148 - Windows memory_used heap enumeration (2026-10-05)

The VP3 closure batch's internal-variable CLI probe stopped at memory_used;
the full 180-second attempt left the remaining markers absent and the mutability
comparison failed. A fresh CLI reproduced the hang. D-141 fixed the verbose
memory report but left the expression's separate _heapwalk loop unchanged.
The second hung owned probe was explicitly terminated; its failure is retained.

Use the same native HeapWalk approach for the WIN32 memory_used expression:
lock the CRT heap, enumerate busy data blocks with size_t accumulation, unlock,
then report any enumeration error. No allocation, output or recoverable error
occurs while locked. Non-Windows code and solver algorithms are unchanged.
The direct CLI now returns and reaches the next command; the real-engine
harness checks a positive byte count and successful command completion. CLI
smoke output remains byte-for-byte identical to the pre-change run.

The numeric-settings verifier's cat.fe stability_test survived on this allocator
and reached the next command, so its crash assertion failed. Use the previously
documented cube with a fixed vertex instead (D-131, existing capability reason):
its independent fresh CLI exits abnormally with 3221226356 before the marker.
The command remains unavailable; no numerical method or capability is relaxed.

## D-149 - Retain persistent control identities and default tips (2026-10-05)

The VP3 state-arrival probe remained above 25.30 ms after removing blocking
swaps (29.83 ms; a diagnostic run 28.33 ms). Temporary per-section profiling
showed repeated recursive QObject-tree searches in the Solver and Analysis
refreshes, and repeated construction of unchanged registry default previews.
The raw profiling output is retained; the instrumentation is removed.

Cache the identities of uniquely named persistent Solver/Analysis controls
per Shell with QPointer, which clears on destruction and falls back to a fresh
lookup when a control is rebuilt. Refresh every published value, capability
and control state at each boundary as before. Registry QActions retain their
immutable default command-tip text; availability and letter disclosure are
recomputed from the current engine state. No runtime truth is cached or
numerical operation added. The unchanged state-arrival and full regression
gates decide whether this optimization is sufficient.

## D-150 - Validation boundaries and existing package shortcuts (2026-10-05)

The final jiggle reopen check raced NO_MODEL state publication against the
later file-name input_needed event. Wait for that actual prompt before sending
its reply; the production dispatcher and engine protocol remain unchanged.
The failed parallel attempt and the passing isolated rerun are retained.

The package installed all 184 matching payload files and passed 22/22 native
checks, but its uninstall test expected an empty Start-menu directory despite
a pre-existing September shortcut, Surface Evolver 64.lnk. Preserve that file:
the self-test snapshots existing shortcut hashes and checks that uninstall
removes only test shortcuts while retaining every prior file byte for byte.
An initially empty folder still must disappear. Installer behavior is unchanged.

## D-151 - Low-latency local control transport (2026-10-05)

Later VP3 runs measured 45.59 ms state arrival; temporary profiling accounted
for about 12 ms in GUI state refreshes. The bridge writes frame headers and
payloads separately, and neither endpoint requested TCP_NODELAY. Request
TCP_NODELAY on the bridge socket and Qt LowDelayOption on the accepted client
socket. Protocol frames, ordering, limits and numerical owner work are unchanged.
The first native measurement is 41.28 ms: a small improvement, not enough to
close the 25.30 ms gate. Do not claim transport buffering explains the full gap.
References: https://learn.microsoft.com/en-us/windows/win32/winsock/ipproto-tcp-socket-options
and https://doc.qt.io/qt-6.8/qabstractsocket.html.

## D-152 - Reuse registry syntax and batch layout (2026-10-05)

The later acceptance attempts exceeded unchanged 100 ms limits: program block
patch 112.7 ms and kept-text vertex/edge gesture 125.2 ms (another attempt
156.7 ms). Program import compiled immutable registry template regexes for each
candidate command. Compile those patterns once, preserving registry order,
per-program redefined letters, argument validation and exact lexical read-back.
Its first completed-binary measurement passes at 92.7 ms; model gestures still
fail at 133.4 ms and require further work.

Import profiling measures 26-32 ms parsing, 15-17 ms validation, approximately
4 ms tokenization and 4 ms line splitting for the 654 KB model. Reserve common
token/word storage and bypass locale conversion for a single ASCII decimal
digit, which is exactly representable as double. All other number syntax and
finite checks, full import, identity and whole-model read-back validation remain.
Batch inspector row layout and console document layout during their synchronous
updates. No published values or capabilities are reused as cached truth.

## D-153 - Bound pipe draining per GUI turn (2026-10-05)

The large-output usability probe repeatedly exceeded 100 ms event-loop gaps
(105.43 ms on one run), despite retaining only the latest 2000 console blocks.
Reading every buffered stdout byte in one callback made a single console update
large and expensive. Read at most 16 KiB of the selected QProcess pipe per turn;
schedule continuation after one millisecond when that pipe still has bytes.
Per-stream UTF-8 decoding and raw retention consume the same bytes in order.
After child exit, finalize waits for both pipe buffers to drain, so pending
output is not abandoned. The existing output, Unicode, recovery and exit routes
must pass before this change can count as validated.

## D-154 - Avoid duplicate refreshes of the same published view (2026-10-05)

Further profiling found that applyElementPage's sole caller immediately
rebuilt the Model panel a second time. Refresh Model once after the page and
selection update, and rely on updateWorkflow's existing Files/Checkpoint
refreshes instead of repeating them earlier in that same state callback.
Persistent Model/Browser/Selection control identities use D-149's QPointer
lookup. Reuse matching inspector label rows, while refreshing their text from
every published boundary and deleting rows that no longer belong to it.

Registry availability is a pure function of the immutable registry, the exact
published JSON values and the have-state flag. Suppress duplicate refreshes
only when that complete published object and flag are equal; menu rebuilds
invalidate the result. Session's independent Close-action update is reconciled
each time with the registry rule. This never holds an old result across a
changed publication, nor bypasses dispatch validation. Model validation also
reserves its identity maps and immediately returns from reference checking
when an element has no references; all other checks still run in full.

Smaller pipe reads exposed CRLF split across console insertions: the actual
last-2000-block document had an extra blank line. Four pure tests first failed
for arbitrary three-way chunk splits. Normalize console paragraphs with a
remembered trailing CR, consuming the following LF once. Raw engine bytes,
printed callbacks and UTF-8 decoding are untouched. The same exact-text
real-window assertion decides whether the correction works.

## D-155 - Avoid unchanged renderer rebuilds and empty-field allocations (2026-10-05)

The next isolated attempts still missed VP3's unchanged 25.30 ms arrival
limit (36.24 and 35.91 ms) and the 100 ms kept-text gesture (108.8 and
117.6 ms). Temporary per-stage instrumentation found 1-2 ms each in the
Browser/Selection, Mesh, Model and Display refreshes. Remove the instrumentation;
retain its raw measurements. Cache additional persistent Display/Mesh control
identities. Enumerate owned ActionForm windows instead of searching through
every child control; Program-dock forms remain included.

setDisplay's comment promised rebuilding only on a relevant change, but its
implementation always dirtied the scene. Compare every DisplayState field,
including each annotation's identity, text and coordinates, before marking it
dirty. Refresh the stored settings in all cases. New snapshots still rebuild;
changed cameras still repaint. An identical published camera needs no extra
repaint before the command's new geometry arrives. Real Legacy/style/navigation
checks must establish that the rendered behavior remains correct.

Validation keeps all checks and whole-file read-back. Construct diagnostic
owner strings only for nonempty properties; reserve import maps and source
links. Build the endpoint set only when at least one edge actually declares a
midpoint, which is its only consumer. Parse at most six ASCII decimal digits
without locale machinery: every value up to 999999 is exactly representable.
Other syntax, overflow and finite checks retain their existing path.

A rejected experiment used the documented NVIDIA/AMD application GPU hints.
It selected the real NVIDIA RTX 5070 Laptop GPU instead of Intel graphics,
but state arrival increased to 39.90 ms, the gesture remained 111.5 ms and
the long-solve responsiveness check failed. Those exports were removed;
graphics samples and tolerances were never reduced. Original evidence remains
in build-21-gui/vp3gpu. No user GPU preferences or system settings changed.

## D-156 - Start complete request frames before GUI refresh (2026-10-05)

D-155's isolated native routes pass acceptance 48/48 (kept-text gesture
97.7 ms), usability 68/68, visual styles 115/115 and navigation 142/142.
State arrival remains 34.96 ms against the unchanged 25.30 ms gate.
Write each existing header/payload as one contiguous frame and invoke Qt's
nonblocking socket flush before the submit path refreshes GUI controls.
Unsent bytes remain in the existing bounded queue. There is no blocking wait,
extra protocol message or change to framing, request IDs or dispatcher rules.
This addresses the possible extra event-loop turn before the request leaves;
its numerical effect must be measured, not assumed. Reference:
https://doc.qt.io/qt-6.8/qabstractsocket.html#flush.

## D-157 - Index immutable registry identities (2026-10-05)

Complete-frame flush passes usability 68/68, bridge 48/48, roundtrip 72/72
and programs 42/42. State arrival improves to 28.78 ms, still above VP3's
25.30 ms limit. The long-solve and output-stress maximum event-loop gaps are
30.78 and 47.47 ms, both below their unchanged 100 ms thresholds.

Actions::find linearly scanned the full immutable registry on every lookup,
including nested loops in each panel's availability refresh and program import.
Build a process-lifetime identity index into that same registry. Retain the
linear search's first-match behavior even for a duplicated ID; unknown IDs
still return null. Registry order, values, command validation, capabilities and
ownership do not change. Search Model buttons under their own persistent panel
rather than searching every control in the shell. The actions, model, capture,
program and full regression routes decide correctness.

## D-158 - FM3 field signs and exact support primitives (2026-10-05)

FM3 extends the existing symbolic fields and generator without changing the
engine or protocol. Independent facet-density tests decide signs. The content
formula in the FM3.1 task omits symmetric_content's factor 1/3; retain that
factor, as required by the design and doc/constrnt.htm. Closed-loop tests
compare tankex's cylinder field directly, and mound's plane field in the
example's +Z integrand orientation. Generated named instances follow the
omitted face's outward normal; constraint content follows the opposite
boundary rule documented in doc/constrnt.htm.

The existing primitives have no exact inward spherical face for a drop on a
sphere, or initial shifted column. Add optional spherical-cap support_radius,
cylinder inner_radius and top_shift_x/y, and a liquid target_volume (in cubed
design length units). These declare exact initial primitive geometry; there is
no intersection inference or boolean operation. A spherical support at least
hemisphere-wide is refused. The existing JSON dimension map preserves these
fields. Properties exposes them as ordinary expressions.

Study uses DisposableValidation and the same validated-source load helper as
Author Apply. Solve uses ProgramPanel::runProgram with a registered fluid_solve
operation. Ghosts are GUI-only, never pickable, and are bound to the design hash
and the generation of an explicitly observed model load. An unobserved reload
clears them conservatively. A dedicated GL buffer keeps ghosts from overwriting
the simulation's immutable draw buffer. Pinned disk gravity constants retain
their Bond parameter name for later Results rescaling.

## D-159 - Refresh parented top-level inspection forms (2026-10-05)

The full VP3 prerequisite batch and an isolated energy-force route both fail
its stale-form assertion. D-155 used QWidget::isAncestorOf on top-level dialogs;
Qt widget ancestry stops at the window boundary even though QObject ownership
still ties the dialog to Shell. Walk the short QObject parent chain for each
owned top-level ActionForm, retaining Program-dock forms. This keeps the bounded
lookup and restores refresh at every revision. Dispatch already refused the
stale identity; the fix also disables the visible control and clears its preview.

## D-160 - Resolved and supported FM3 physics fixtures (2026-10-05)

The initial column comparison at two common refinements differs by 1.6672
percent; the handwritten fixture begins with six quads, while the generator
starts from a finer conforming mesh. Increase both to three common refinements
and retain the 0.5 percent threshold. Curved patch checks use 64/128 chart cells,
with the original coarse failures preserved and the 1e-3 threshold unchanged.

Three refinements leave a 1.62548 percent difference. The example's body has
density SG=8 but its top boundary ENERGY is GR*ZH^2/2*x, omitting SG. Its
fixed top-disk contribution therefore needs (SG-1)*GR*pi*RAD^2*ZH^2/2
added to the reported energy for a complete physical-energy comparison.
Preserve fe/column.fe, log its raw energy and this analytic constant, and
retain the 0.5 percent threshold. This is a concrete example inconsistency,
not a change to the generated gravity model or the convergence tolerance.

A pinned rim cannot carry both a boundary and a constraint. Its missing disk
contributes constants once, and its edges omit the wall line instances.

## D-161 - Declared straight pinned curves before the sketch solver (2026-10-05)

FM3 needs pinned sketch lines while the typed sketch solver and editor are
scheduled for FM5. Accept a narrow declared-coordinate subset in the existing
raw sketch JSON: plane XY/XZ/YZ, offset, points {id,x,y} in design units,
and an ordered closed convex loop of line entities {kind:line,a,b}.
Construction entities are skipped. Refuse constrained sketches, missing
points, degenerate, open, concave or intersecting loops. This adds no solver.
Each segment has a one-parameter straight boundary; polygon corners are fixed
on one incident boundary and interior vertices slide. The engine's existing
modify.c boundary extrapolation projects refinement points from coordinates
when the endpoint boundary differs; a real-engine refine/solve gate checks
this case. Omitted polygon volume and quadratic gravity use exact triangle
moments, with the gravity contribution recorded by Bond parameter as for rings.

## D-162 - Keep Program waiting through checkpoint dispatch (2026-10-05)

Two full native batches reproduce the integration assertion that Program Run
with a pre-run checkpoint briefly appears neither waiting nor running. pump()
cleared awaitingCheckpoint before its zero-delay dispatch callback. Keep that
state until the callback, track the queued callback to avoid duplicates, and
skip dispatch if Stop cleared the waiting state. This closes the observed
transition gap and cancellation gap. No verifier assertion or timeout changes.

## D-163 - Verify actual convergence for gravity rotation (2026-10-05)

The original freely sliding tilted-plate runs match energies at 1.68e-14 but
the transcript's final energy change is 1.30233e-6, above the 1e-7 convergence
threshold. They exhaust the 2000-iteration limit. A uniform infinite inclined
plane has no tangential support, so it cannot provide a stationary drop.
Use the same explicit pinned support rim and spherical-cap initial drop in
both coordinate frames. Keep two common refinements, the generated solve
schedule, 1e-7 convergence tolerance and 0.1 percent energy-invariance limit.
Print the engine's convergence step count and last energy change, and require
tolerance before the iteration limit. Retain the earlier matching but
unconverged trajectories as evidence, not as proof of the converged gate.

## D-164 - Bound generated method-instance names to the datafile reader (2026-10-05)

The FM4 three-phase wall gate reproduces DATAFILE ERROR 1559 in the fresh CLI:
`wetting_Second_2_Plate_1_instance_negated` was declared but not found when the
quantity referenced it. `src/lexinit2.c::read_method_instance()` copies the name
into a 40-byte buffer, despite `method_instance.name` having 128 bytes.

Keep generated instance names at most 39 ASCII characters. Longer names use a
deterministic ten-hex-digit SHA-256 suffix while preserving `_instance` or
`_negated`. AuthorIds still connect declarations, quantities and elements.
Opposite orientations remain explicit negated twin integrands (D-143/MD-10);
no trailing minus spelling, parser, engine or protocol change. The original
CLI diagnostic and first wall gate are retained in FM4 validation evidence.

## D-165 - Container programs reset inherited conjugate gradients (2026-10-05)

The FM4 tank route passes with plain gradients. Enabling the registered
conjugate-gradient operation before the same generated solve instead gives
31.8394 percent energy error, 32.3756 percent pressure error and 6.3543 percent
contact-height error, although the published volume remains exactly its target.
Those results are preserved; no numerical acceptance bound is widened.

For a study touching a tank, prepend the registered `conj_grad off` operation
to the editable generated Program, including a tank touched by a later body.
The final route deliberately seeds inherited conjugate gradients before Solve,
and repeats that condition in an independent engine and fresh CLI. Other
studies retain their selected solver. This confines the compatibility response
to generated container studies and makes it visible through the shared
Program/dispatcher route; it changes no engine algorithm or protocol.

## D-166 - Preserve FM3 declared-line sketches when loading FM5 (2026-10-06)

FM3's accepted declared-coordinate subset (D-160) serialized format-1 sketches
without entity IDs or a constraints array. The FM5 typed loader initially
refused these existing documents with "Sketch: malformed constraints"; the
reproducer and failed test are retained in FM5-legacy-first.txt.

Migrate only this recognizable line-only subset on load. Assign local entity
IDs and one Fixed constraint per declared point. Evaluate initial coordinate
expressions with the FM1 Evaluator, keeping their original expressions in those
constraints so parameter changes still move the declared geometry. Emit normal
typed sketch JSON on the next save. Missing references and invalid expressions
still refuse loading; malformed typed sketches receive no general fallback.
The format version remains 1. This preserves the earlier supported subset while
implementing D-143's in-house sketch solver, with no engine or protocol change.

## D-167 - FM6 constrained virtual work (2026-10-06)

Plain CLI evidence `planning/fluid/validation/FM6.3-cli-offset-first.txt` shows
that parameter assignment plus `recalc` reprojects contact vertices, but does
not enforce body target volumes. On the radius-1 bridge the plan's raw energy
difference is -3.1540632940907365 in model units, twice the expected -pi r
(r = 0.5021965 in model units). That sequence cannot meet FM6's 2 percent gate.
Subtract fixed-volume pressure work from each perturbed energy:
`total_energy - sum(body where volfixed,pressure*(volume-target))`.
The CLI accepts the aggregate and gives -1.5774998423223607, with the original
offset and contact coordinates restored. No extra solve, engine or protocol
change is needed. The visible action retains the +/-1e-4, recalc and restore
sequence and reports its pressure-work correction. Offset direction for a
planar contact is the liquid outward normal into the wall; curved offsets use
the wall's geometric axis. This makes negative bridge forces pulling forces
on both plates, consistent with the required -pi r oracle. A positive offset
moves an upper bridge plate upwards. Report contact angles still use the wall
normal into the liquid.

## D-168 - FM6 wall-force convention and hydrostatic report readings (2026-10-06)

The required bridge formula `p A - sigma sum sin(theta) l` gives negative
pulling forces on both plates. Its scalar direction is liquid-outward into the
wall (also D-167's positive offset), rather than section 11's stated normal
into the liquid. Keep that formula and bridge oracle; with the report normal
`m` into liquid, the weight oracle is `-Bond V (g.m)`. The original opposite
sign fails for both pendant and inclined drops; FM6.4-third.txt preserves it.

Published body pressure is referenced to the global origin. Under gravity the
local pressure is `p + Bond (g.x)`, so the pressure-area contribution on a
translated or inclined plane additionally needs `Bond integral_wall(g.x) dA`.
Generate an info-only edge integral for that moment using the existing plane
polynomial machinery. Read it and the area/length quantities explicitly from
`fluid_report`: the CLI proves info-only quantities otherwise retain cached
values during ordinary iteration (FM6-info-refresh-cli.txt). No refresh sends
any command. The initially reversed hydrostatic correction is retained in
FM6-hydrostatic-unit-first.txt; its corrected unit check passes.

D-163 already requires tangential support for a stationary inclined drop.
The force fixture uses a circular radial constraint in the plate plane, whose
reaction has no plate-normal component, leaving the wetting methods attached.
Use gravity 100 m/s^2 for both weight fixtures: the Earth-gravity force is a
small difference between pressure and tension and the original coarse mesh
misses the 1 percent bound. The stronger finite load also reduces the physical
mesh length under capillary scaling; the acceptance bound remains 1 percent.
An attempted 1000 m/s^2 pendant load was stopped as excessive; all attempts
remain recorded. Stability fixtures use separate real sessions so this
multi-model harness respects the existing bounded session-event retention.
The gravity fixtures explicitly select the registered conjugate-gradient
action with two pendant and three inclined refinements (the sessile gate
retains three), avoiding the
long plain-gradient prototype. The inclined fixture is translated 0.2 mm
upwards to exercise the pressure-origin correction. No engine, bridge,
protocol or solver algorithm change is made.

## D-169 - Keep FM6 action temporaries local (2026-10-06)

A real-engine raw-wire reproduction (FM6-snapshot-budget-probe.txt) emits
2084 JSON tokens after the original virtual-work helper globals and the
stability loop variable. The frozen client parser permits 2048; the production
GUI correctly terminates this invalid session. Without virtual-work helpers,
the unstable fixture emits 2036 tokens and completes. This explains the
FM6.4-third/sixth stable-analysis failures; the earlier retention-limit theory
was disproved by the sixth run's 152742 retained bytes.

Declare `fluid_vw_plus`, `fluid_vw_minus` and `fluid_ritz_index` local inside
their explicit action blocks. The plain CLI accepts these declarations and
the nested for loop (FM6-cli-block-locals.txt). These are temporary readings,
not model parameters; keeping them local also avoids publishing unintended
editable globals. Preserve the frozen protocol, parser bounds and engine.

## D-170 - Refuse fluid stability in legacy threaded sessions (2026-10-06)

The same emitted 0.8 pi r bridge, identical solve and `eigenprobe -1e-6`
reports one negative mode with `-p1` or `-p2`, but zero without `-p`.
The old native CLI and the fresh TDM-GCC CLI agree on the threaded failure.
Tighter conjugate-gradient convergence, a regular initial cylinder, named
quantities before Solve and an extra iteration do not remove that mode.
FM6-stability-*-probe/compare.txt preserve these reproductions. The earlier
large CLI success used the default non-threaded interpreter configuration.

Keep the engine and protocol frozen. Fluid Check stability refuses a session
launched with `-p`, explaining that the user must select Startup options
without it and restart, Apply and Solve. No restart, solve or analysis occurs
automatically. The real-window route checks this refusal in its initial -p1
session, then explicitly attaches fresh real non-threaded sessions for the
physical fixtures. The eigenprobe shift and all acceptance bounds stay fixed.

## D-171 - Exact circle containment and short generated names (2026-10-06)

FM7 template 9 (a revolved ring in a tank turned to the +Y axis) was refused
with "contact line on Tank meets the corner". The revolved floor face samples
its circles at other angles than the tank floor's 64-point polygon, so half
of its outer-circle points lay outside the polygon by the chord sagitta and
the floor was not classified as wetted. A wall loop that is a full circle
(every segment an arc sample) is now tested against the circle itself, with
the same 1e-9 model-size tolerance; polygon loops are unchanged. FM7 template
12 then failed in the CLI with "Name too long. Truncated to
tension_Soap_film_air_A_Soap_fi": src/symtable.c truncates names at 31
characters. Generated tension, Bond and contact-angle parameter names longer
than 31 characters are shortened to 20 characters plus a 10-hex SHA-256
suffix, as method names already were for the 40-byte instance buffer.
Shorter names are unchanged, so earlier gates and fixtures keep their names.

## D-172 - Template library authored in the Design workspace (2026-10-06)

The 12 FM7 templates are authored by `--author-fluid-templates DIR`, which
drives the Design workspace's own controls (Create, Properties, Fluid, Mesh,
Study, Sketch tools and Fixed constraints, Save) and writes the `.evfd` files
that are committed under `gui/fluid/templates/`. Dimensions are design
parameters; sketch points are Fixed to parameter expressions. Three small
controls were needed to author them without editing JSON: Modify > Add
parameter, Fluid > Remove fluid (an unused, non-ambient fluid) and the Study
tab's refinements, iterations and tolerance. A template opens with a fresh
design ID and no path, so Save As names it before Apply.

Section 6's corner limit decides two templates. A uniform inclined plane gives
no tangential support (D-163), so template 3 pins its drop on a rim. Any
interface spanning a box tank meets the four vertical wall corners, which v1
refuses, so template 10 is an oil layer resting on a water layer on the box
tank's floor, clear of the side walls, with a water/oil tension that satisfies
the Neumann triangle (72.75 < 30 + 50 mN/m). Templates 4, 7, 11 and 12 are
zero-gravity references, as their known-solution gates are.

## D-173 - Tank ring comparison schedule (2026-10-06)

The FM7 gate compares template 9 with fe/tankex.fe "run to convergence with
the same schedule". The generated container schedule uses plain gradients
(D-165); on the template's mesh it stops at a stationary state 9 to 10
percent above tankex.fe's energy, while the same functional without gravity
agrees within 0.43 percent and conjugate gradients from the same start reach
tankex.fe's energy (FM7-tank-investigation.txt). The engine's Hessian is
unavailable with CONVEX gap energy.

The route runs both datafiles from their own files in fresh CLI processes with
one schedule: refine the floor and wall contact edges, `g 20; u; V; g 20; r`
per refinement, `g 40`, then conjugate gradients until the energy changes by
less than 1e-9 or 20000 steps. Engine energies are compared directly, without
the generator's constants. The gate uses one refinement for both files
(0.419 percent); the route also checks matched resolution, the unrefined
template against tankex.fe refined twice (0.085 percent). The bound stays 0.5
percent. The user guide tells template 9 users to finish with conjugate
gradients after Solve; the generated program is unchanged.

## D-174 - Design workspace redesign (2026-10-06)

The Design workspace is reworked as described in the
[redesign spec](../fluid/archive/2026-10-06-design-workspace-redesign-design.md),
in phases R1 to R7. The spec's rulings RD-1 to RD-21 are:

- RD-1 Ribbon. A ribbon replaces the tool tabs, built from `ActionSpec`
  fields `ribbonTab`, `ribbonGroup`, `ribbonOrder` and `ribbonLarge`, so the
  registry stays the one description per operation. Groups that do not fit
  collapse to a dropdown, right to left. Run count, Run and Stop sit in
  STUDY > RUN; the engine toolbars are hidden in Design and kept in
  Explore/Evolve.
- RD-2 Viewport centre and docks. The central widget holds only the viewport
  and its overlays. The Browser is a transparent overlay on the viewport's
  left edge whose mouse mask is its rows and header; other clicks reach the
  viewport. Properties (collapsible to a 24 px rail), Results, Datafile,
  Fluid setup, Mesh, Study and Program are docks; layout persists per
  workspace and Reset layout restores the defaults.
- RD-3 Command dialogs. Create and modify operations open a panel over the
  viewport's top-right corner (a sibling overlay, never a reparent of the GL
  widget) that previews while editing; OK commits one Design Undo entry,
  Cancel or Esc restores the document.
- RD-4 SketchController. Sketch interaction is a pure-logic, unit-tested
  controller; the viewport forwards events and draws its `SketchView`.
- RD-5 Snaps. Radius 10 logical px; point snaps beat on-curve snaps, which
  beat the grid; nearest point snap wins. Shift suspends snapping. The grid
  step is the 1, 2 or 5 times power of ten nearest 10 px.
- RD-6 Inference. Horizontal/vertical and perpendicular within 3 degrees,
  coincidence, point-on-curve, midpoint and tangent are inferred while
  drawing; a typed length or angle creates a driving dimension. Each
  constraint has a pickable glyph.
- RD-7 Constraints on the selection. Constraint buttons act on the selection
  and are enabled only when it fits. Dimensions are canvas objects whose
  values are expressions (MD-2); an over-constraining one can become driven.
- RD-8 Solver. The Levenberg-Marquardt/pivoted-QR core (MD-3) gains
  Midpoint, Concentric, Collinear, driven dimensions and warm-started drag
  solving with an 8 ms budget up to 300 unknowns; a failed solve leaves the
  sketch unchanged.
- RD-9 Sketch entities and edit tools: centre rectangle, three-point and
  tangent arcs, polygon, slot, point and a Hermite spline; trim, extend,
  break, offset, fillet, mirror, patterns, project/include and construction.
  Edits never leave a dangling constraint reference.
- RD-10 Wall representation per wall: Exact (MD-4), Parametric boundary or
  Level-set; Exact when possible, else Parametric boundary.
- RD-11 Spline-wall integrals: wetting, content and gravity fields on
  surfaces of revolution use piecewise Chebyshev fits (degree at most 16,
  1e-10 relative error checked by Gauss-Legendre quadrature, or refusal) over
  a profile monotone in the axial coordinate.
- RD-12 Guards on boundary walls: contact-line vertices sit on the boundary;
  other free-surface vertices use a level-set guard where the profile is
  single-valued, otherwise there is no guard and a diagnostic says so.
- RD-13 General roles: Constraint (level-set or parametric surface with
  optional integrands), Film (tension, no volume) and Boundary curve.
- RD-14 The Design document is a `.fe` file: user text, generated blocks and
  an embedded `/* evolver-design 1 ... */` JSON block. `.evfd` files and
  templates still open.
- RD-15 Generated blocks are spliced into matching datafile sections between
  `// >>> design` and `// <<< design` markers, with IDs above the user's,
  `_d` suffixes on name collisions, and nothing written if the result fails
  to import.
- RD-16 Datafile panel: the whole file in a dock; user text edits go through
  the Author importer as Design Undo entries, generated blocks are locked,
  selection syncs both ways; Compare with last, Save .fe As and Unlink design.
- RD-17 Start-up: a plain launch opens Design on `Untitled.fe` with an engine
  holding no model; `--model` and every `--verify-*` route keep the Explore
  start. Preferences > Start in chooses Design or Explore/Evolve.
- RD-18 History bar: features in order along the bottom; click edits,
  right-click suppresses or deletes, drag reorders through `applyDesignEdit`.
- RD-19 Icons: `gui/resources/icons/evolver/ev-*.svg`, 24 px grid, 1.6 px
  round strokes, `currentColor` plus fixed meaning colours; Lucide only
  where no Evolver icon exists.
- RD-20 Proportionate verification: each task runs its units and build; each
  phase runs its new or changed routes, a layout-share assertion and
  full-window captures at scales 1, 1.5 and 2 for user review; the full
  regression batch, numerical comparison and package rebuild run once, in
  R7.
- RD-21 Code shape: one statement per line, no new file over about 600
  lines, and `designpanel.cpp` split by responsibility.

R1 (Tasks 1-10) delivered RD-1, RD-2 (without the Datafile dock, which
arrives with RD-16), RD-17 and RD-19, with the `design-layout` and `design-start` routes. Evidence:
`planning/fluid/validation/R1.txt` and `R1-captures/`.

## D-175 - Threaded quantity Hessian uses the real constraint rows (2026-10-07)

Every GUI engine starts with `-p1`, and `-p N` (even N = 1) sets `threadflag`,
which sends `calc_quant_hess()` through `m_calc_quant_hess()`. That routine
puts each fixed quantity's constraint gradient at row
`m_quanrowstart + mi->quant`, but `m_quanrowstart` and `m_bodyrowstart` were
assigned only in the `SGI_MULTI` branch, never under `THREADS`. They stayed 0,
so after `hessian` converts to named quantities the fixed-volume gradient
landed in the first vertex's rows. Newton steps then ignored the volume
constraint, `eigenprobe` counted spurious negative modes and continuation
diverged. A user's square-tube Bond scan (`sqtube.fe`, THETA 60) found the
critical Bond number between 8.10 and 8.15 in the plain CLI but "unstable at
BOND 0.5" in the GUI; `evolver -p1` reproduced the GUI result exactly
(energy 2.488082722e+73).

`src/quantity.c` now sets both offsets before either parallel branch launches,
and declares them above `calc_quant_hess()`. Unthreaded results are
bit-identical before and after; threaded runs of the scan now equal the
unthreaded run at every printed digit with `-p1` and `-p2`, in the CLI and in
the engine over the bridge. Small pre-existing `-p` differences elsewhere in
the threaded quantity path (about 1e-8 relative on `fe/column.fe`, smaller on
`catbody`, `twointor`, `cube`) are unchanged by this fix and are not addressed
here. D-170's refusal of Fluid stability in threaded sessions stays until its
bridge fixture is re-run against this engine. Evidence:
`planning/gui/validation/D-175-threaded-hessian.txt`.

## D-176 - Rectangular Design Browser and visible guide feedback (2026-10-07)

The R3 user review found that the per-row backing/mask required by D-174
RD-2 and spec 5.3 fragmented the Browser and obscured the top-left camera
and display-triangle status. The user explicitly replaces that rule with
one rectangular semi-opaque panel encompassing header, mode chip and visible
tree contents. Its input mask follows that rectangle; only outside clicks
reach the viewport. Collapse reduces it to the header, and tree expansion,
resize and scrolling update the bounds. Browser remains a sibling overlay
without reparenting the GL widget. Its mode chip holds the local-camera fact
and the current triangle count on separate lines, including when folded.

Positive world-origin axes end in projected, logical-pixel arrowheads and
+X/+Y/+Z labels. The plane picker uses distinct blue XY, green XZ and orange
YZ translucent fills, readable labels and brighter hover feedback. Picking,
depth, Esc and numerical camera/coordinates retain their existing behavior.
These changes await R3 user re-review; final captures are assembled by extra31d.

## D-177 - Per-call absolute precision for driving sketch dimensions (2026-10-07)

Extra31b review reproduced a radius-eight error of 1.9975132659055816e-12,
outside the redesign section 11 absolute geometry bound. The historical
sketch solver stops at residual 1e-12 times the initial coordinate scale;
calling it again with the solved sketch stops immediately at the same rule.

An optional `SolveOptions::absoluteResidualTolerance` caps that existing
threshold for both iteration stopping and result classification. Its default
zero preserves the historical threshold. Canvas driving-dimension commits request
an absolute residual ceiling of 1e-12 through `SketchController::solveAndCommit`.
Other solve calls and dragging retain their existing precision. This changes
per-call precision only: residual equations, analytic differentiation,
Levenberg-Marquardt, pivoted QR, iteration cap and other tolerances stay intact.
The GUI does not synthesize coordinates or seed geometry to bypass the solver.
Failed dimension solves still leave document and Undo unchanged.

## D-178 - Boundary and spline walls ship as experimental (2026-10-09)

Task 62 review C1/I1: spec section 2 requires each parametric wall family to
pass a reference gate. Boundary failed every R6 gate (cylinder 3.3e-2, spline
tank 6.4e-3, spike 2.6e-4). The Task 62a Level-set spline gate (a spline that
is exactly a straight cylinder against the Exact cylinder, tolerance 1e-6
fixed before the first run, pinned TDM CLI) failed at 7.8e-3 without gravity
and 1.9e-1 with gravity (planning/fluid/validation/R7-fixes/). No cause is
asserted; the reviewer's lead (unnegated BOUNDARY energy integrands) is not
supported: the R6 start energies agree to 1.1e-16.

The criterion is deferred for these families, not met. They stay available
but are never a plain choice: the Properties combo and the Revolve dialog label
Boundary "(experimental)" everywhere, and Level-set and Auto
"(experimental)" on a spline wall; every Generate with a Boundary or spline
wall adds a Study warning that names the failed gate. Template 13 keeps
Level-set and says it is not validated. Exact and Level-set on analytic walls
(gate 2.2e-10) remain the validated representations.

## D-179 - Visible sketches, direct planar support picks and dimension handles (2026-10-11)

After R7 approval, the user requested three interaction additions and confirmed
that surface support means planar faces of solids. Create Sketch now accepts
a direct click on a design solid's planar face; solid faces take priority over
origin-plane guides. Face-only picking is available from the chooser. Curved
faces retain the existing planar-support refusal. Face feature/index references
remain the existing document representation and follow support geometry edits.

Finished, visible sketches retain their 2D curves projected on their assigned
plane in the 3D viewport. Construction curves stay dashed. The curves are a
GUI-owned annotation layer, with sketch/entity pick identities and Fit bounds;
they add no physical surfaces. Browser visibility applies to them. The active
controller draws its sketch once, and engine snapshots remain untouched.

Extrude distance, Revolve portion and primitive dimensions gain command-preview
arrowheads. A drag edits the matching dialog field from the press value in
document units, accounting for feature rotations and symmetric extrusion.
Angular drags unwrap across the circle and keep the valid sweep interval.
End-on extrusion views retain a screen arrow using the local camera scale.
These gestures share CommandSession and Shell::previewDesign: OK commits one
applyDesignEdit, Cancel restores the document. Existing Move/Rotate gestures
retain their route. No engine, solver, protocol or document-schema change.

The new real-window route is `design-interaction`; affected Design/sketch
routes and units are required again. Evidence and the updated package are
recorded under `planning/gui/validation/design-interaction/`. These additions
do not claim the pending final R7 branch/release check has passed.

## D-180 - Film-separated bodies (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-1 for the Design workspace tank workflow.

A contact angle of exactly 0 between a body and a wall means a liquid film
always separates them. That pair has no contact line, wetting instance, wall
content or gravity correction. The body is closed and fully meshed, and the
wall acts on it only through a one-sided constraint. Angles strictly between 0
and 180 keep the MD-1 contact-line method. 180 stays refused.

Consequences: The generator emits a closed, fully meshed body and one-sided
wall constraints for zero-angle pairs; existing nonzero contact-line
generation stays in place.

## D-181 - Containment constraints (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-2 for the Design workspace tank workflow.

A closed container (a Domed tank, or a closed full revolve whose profile is
single-valued in s) emits one NONNEGATIVE level set
`f = (r2(s) - rho^2)/R^2 >= 0`. Here `r2 = rho^2` is a piecewise polynomial in
the axial coordinate s, so f is exact for cylinders, cones, spheres and
ellipsoids. Flat ends add `minimum(f, 2(s - s_end)/R)`. Each body inside the
container gets the constraint, whether or not it wets the container.

Consequences: Containment applies to every body inside a closed container,
including bodies without wall wetting; the generated guard follows the finite
container geometry.

## D-182 - Domed tank primitive (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-3 for the Design workspace tank workflow.

New `FeatureKind::DomedTank` with dims `radius`, `length` (cylinder),
`low_aspect`, `high_aspect` (dome height / radius; 0 = flat, 0.5 = 2:1
ellipse, 1 = hemisphere) and `wall` (thickness, drawing only). The origin is
the centre of the cylinder and the axis is local z. Faces: cylinder side; each
end is a Plane disk (aspect 0), a Sphere (aspect 1) or a Revolved face with an
exact ellipse profile.

Consequences: The Design document and geometry builder gain a tank primitive
with exact end profiles and drawing-only wall thickness.

## D-183 - Plate obstacle role (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-4 for the Design workspace tank workflow.

New `Role::Obstacle` on a planar feature (a Plate primitive or a Sketch
profile, closed and simple). It emits a NONNEGATIVE constraint
`distance(x, region) - halfThickness >= 0`. The region is a union of convex
pieces (PT-5), and the distance is exact to each piece's half-planes, with
rounded free edges. `copies` and `copy_axis` repeat the plate about an axis.
Every vertex of every non-wall body gets every obstacle constraint. A body
never wets an obstacle.

Consequences: The generator emits finite plate obstacle constraints on all
non-wall bodies and excludes obstacles from wetting generation.

## D-184 - Convex pieces (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-5 for the Design workspace tank workflow.

A non-convex plate outline is triangulated with the vendored earcut and merged
by Hertel-Mehlhorn into convex pieces. The distance to the union is the
minimum over the pieces.

Consequences: Obstacle distance uses convex pieces from the existing earcut
dependency, with no new third-party dependency.

## D-185 - Leak-proof thin plates (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-6 for the Design workspace tank workflow.

The default `half_thickness` is 0.02 of the design's length scale. Before
every solve step the generated program refines edges near an obstacle that are
longer than 1.8 x half-thickness (`fluid_obstacle_refine`). An edge that
crosses a plate within half-thickness of a free edge is refined, so its
midpoint is projected onto the rounded edge and the surface wraps around it.
An edge that crosses deeper is never refined, because halving it cannot remove
the crossing. Gravity or Bond number is ramped in 10 steps after meshing
(`fluid_set_bond`), never applied to the coarse starting mesh: in
`fe/vanetank.fe` a bubble pushed at Bo 0.3 during the first refinements
straddled a vane at once. `fluid_obstacle_check` counts edges that cross any
plate deeper than half_thickness and prints them, and Results shows the count
as an error. A facet budget (default 40000) stops refinement with a warning.

Consequences: Generated solve procedures refine near obstacles, ramp gravity
after meshing, and report deep crossings and facet-budget limits in Results.

## D-186 - Dimensionless designs (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-7 for the Design workspace tank workflow.

`Units.system` is `si` (default, unchanged) or `dimensionless`. Dimensionless
designs take lengths, tensions and densities as pure numbers, with σ0 = 1 and
L0 = `Units.lengthScale` (default "1"). Gravity is given as a Bond number:
`bond_<fluid> = Bo * (rho_f - rho_ambient)/rho_ref`, where rho_ref is the
largest fluid density. A gas bubble in a liquid ambient gets `bond = -Bo`.
Gravity direction keeps its meaning (the direction the liquid settles), so a
tank accelerating toward +y has gravity direction -y.

Consequences: The document adds a dimensionless units system and Bond input
while preserving SI defaults and existing gravity-direction semantics.

## D-187 - Centroids and complements (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-8 for the Design workspace tank workflow.

Each body with unshared facets gets three info_only quantities
`moment_<body>_x/y/z` (`facet_vector_integral`, `x^2/2` etc.). Results shows
each body's centroid. For a body inside a closed container, Results also shows
"Liquid in <container>": volume `V_c - sum V_bodies` and centroid
`(M_c - sum M_bodies)/V_liquid`. The GUI computes `V_c` and `M_c` exactly from
the container geometry. Obstacle volume is ignored and said so.

Consequences: Results gains body centroids and exact container-complement
volume and centroid, with the ignored obstacle volume disclosed.

## D-188 - Sweeps (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
requires PT-9 for the Design workspace tank workflow.

Study › Sweep generates procedures into the Program (no engine change). It
steps a body's target volume by liquid fill fraction, or any runtime
parameter, from a start to an end value. Each step moves in 10 sub-steps with
continuation from the previous equilibrium. For each optional starting push (a
temporary Bond number along a direction) it relaxes to a tolerance, runs the
obstacle check and prints one `FLUID_SWEEP` line. The GUI parses those lines
into a table, a plot (one series per push, plus a min-max band per value) and
CSV.

Consequences: The generated Program gains a Sweep section; the GUI parses its
output for tables, plots and CSV without changing the engine or protocol.

## D-189 - Euclidean plate distances and exposed-boundary crossing depth (2026-10-11)

The [propellant-tank plan](../fluid/archive/2026-10-11-propellant-tank-plan.md)
adopts D-183/D-184's thin-plate and convex-partition intent. Its supplied
half-plane estimator is incompatible with that intent: the distance from
(1.3, 1.4) to a unit square is 0.5, while the estimator gives 0.4. At the
centre of a square partitioned along its diagonal, crossing depth is 0.5,
while the estimator gives zero at the internal seam.

Plate distance is zero inside any convex piece and otherwise uses the nearest
Euclidean point-to-segment distance. Crossing depth uses union inclusion for
its sign and distance to the exposed boundary for its magnitude. Reversed
shared edges are cancelled after splitting partial collinear overlaps, so
partition seams and T-junctions are not free edges. Pieces are a nonoverlapping
CCW convex partition from `convexPieces`; arbitrary overlapping polygons are
outside this representation's contract. Generated Evolver expressions use
the same geometry as the C++ calculations.

The hand reference `vanef` combines four vanes and remains the unsigned-distance
reference inside its tank. Its `vane_depth` is an estimator: at (0.95, -0.6)
it gives zero at the outflow/outer-strip seam, while the exposed notch corner
(0.85, -0.6) is 0.1 away. Future crossing validation must use the corrected
checker and independently audit reference crossings; this does not relax the
energy, centroid or crossing gates.

The prescribed eight-corner vane outline extends the outer strip to z=0.95;
the hand reference ends that strip at z=0.6 and starts the vent cap at z=0.95.
These are different obstacles inside the tank. The unsigned-distance reference
test therefore uses the exact three rectangles represented by `vanef`, while
retaining the prescribed outline as a separate geometry fixture. Tasks 11/15
must reconcile this geometry before claiming a reference physics PASS.

The CLI rejects `real x1` as a function parameter (ERROR 3605: "Expecting
identifier after datatype"); `x1`/`y1`/`z1` are coordinate tokens. The public
crossing expression retains its edge-end placeholders. Generated functions
must use `ax1`/`ay1`/`az1`/`ax2`/`ay2`/`az2` and token-safe substitution into
that expression, as verified by the separate CLI probes. Task 10 must preserve
this naming rule.

Consequences: D-183/D-184 remain adopted. The supplied Task 6 distance and depth
implementation is corrected with corner, internal-seam and partial-seam tests.

## D-190 - Exact free-body fields, scope and clear starts (2026-10-11)

PT2 implements D-180/D-181/D-183 with containment selected against the closed
initial body's centroid. Global declarations require both zero-angle separation
from every wall and membership of every physical body in the original design.
Two bubbles in disjoint tanks cannot share global containment: their feasible
intersection is empty. Other memberships attach to vertices, edges and facets;
composition preserves scope, deduplicates emitted declarations and retains
memberships on shared interfaces.
Both single- and multi-body studies expose one physical descriptor per exact
emitted formula, retaining first feature order; this does not attempt polygon
or algebraic equivalence canonicalization. The 20-global limit is distinct from
the engine's 23-member constraint-processing scratch-array capacity. Its maps
are dynamic, but the safe incident count includes existing contacts and guards.
Parameter-boundary elements cannot also carry these constraints,
including globals (the CLI rejects that combination with ERROR 1126), so that
combination is explicitly refused.

Exact closed-revolve containment supports a contiguous outer meridian made of
lines, circles centred on the revolution axis and Bezier pieces affine in the
axial coordinate. Their squared radii are polynomials, including degree six
for cubic Beziers. Offset radial circles introduce square roots; nonlinear
axial Beziers require inversion. Those families, hollow/multivalued profiles,
internal radial ledges, partial and open revolves are explicitly refused when
new containment is requested. Existing nonzero-angle wetting paths retain
their accepted representations. Only end disks are omitted from the meridian;
both axial ends are clipped, including poles, to exclude mirrored cone
extrapolation. Machine-roundoff-sized on-axis projection residue is handled
without admitting genuinely offset circles.

Expanded polynomials about a distant origin lose finite precision: a radius
0.7 circle centred at axial position 1e7 can give squared radius 0.484375
instead of 0.49. A long-axis norm subtraction likewise gives radial square
0.15625 instead of 0.16. `ContainPiece` therefore adds an optional polynomial
origin, default zero for existing aggregate initializers. Exact pieces expand
around their local midpoint or circle centre; domed ends expand around their
join. C++ and Evolver text compute explicit projected radial components and
use the same local polynomial. Fill checks and clipped edge-extremum checks
respect that origin. No protocol or document format changes.

Vertex clearance alone permits a thin plate to pierce an edge or a facet
whose vertices all stay clear. Initial feasibility also checks exact
triangle-to-triangle distances against convex plate fans, including coplanar
and rounded-edge proximity, and uses the closed pre-contact mesh to detect an
entirely enclosed plate. Container edge extrema cover the triangular surface
because each axial cross-section is a convex disk. Invalid or nonfinite
placements, coefficients, squared edge lengths and closed-mesh centroids are
refused. Containment supplies gravity support without adding wetting energy.

The SI default plate half-thickness is physically 0.5 mm in every active length
unit. JSON omission uses the corresponding default string in mm/cm/m, preserving
explicit nondefault thickness on reload. The dimensionless default is
`0.02*Units.lengthScale`; `L` in an explicit obstacle thickness is that local
length-scale context, with conflicting design parameters diagnosed. Missing
expressions remain errors. Exact obstacle outlines currently require closed
simple line profiles, matching the polygon representation; curved profiles
are refused instead of silently sampled.

The Task 7 radius-4 free sphere cannot wet a remote wall merely by changing its
angle to 30; its wetting regression uses a coincident cylinder. A radius-9.5
sphere fits the specified tank, so its crossing-refusal fixture retains the
vane obstacles. D-189's reference geometry and checker-naming handoffs remain
binding. Until Task 10 supplies the actual obstacle procedures, the generated
Program uses owned, validated empty procedure stubs with the required solve
calls; this foundation does not establish the later physics gates.

## D-191 - Closed signed body moments and explicit container membership (2026-10-12)

D-187's facet-vector moments describe a complete body only when its emitted
boundary is closed. Existing wetted and pinned bodies omit wall faces and use
contact-line content or fixed volume corrections; integrating only their free
facets would publish an incorrect centroid. Task 9 therefore assigns moments
after body welding and nested-interface composition. Bodies with shared,
incomplete or open boundaries retain successful generation but report their
centroids as unavailable. No contact-line moment correction is claimed.

An exclusive reversed facet uses a negative vector-integral instance under the
same quantity, preserving the final body's oriented boundary. Generated names
share a case-insensitive symbol registry, with stable shortening to the existing
31-character quantity and 39-character method limits.

Body ordinals retain stable feature provenance, joined feature aliases and
explicit container membership. Coincident container aliases share one physical
descriptor. A complement subtracts each member body once; disjoint tanks never
subtract unrelated bodies. Exact container volume and first moments integrate
the existing local polynomial containment pieces, retaining D-190's placement
and polynomial origins.

Body moments and volumes come from published engine state or the existing
explicit report. Missing, malformed, nonfinite or stale moments remain
unavailable; an unavailable member moment also makes the complement centroid
unavailable. The complement volume can still be shown when its member volumes
are known. No hidden solver command or protocol extension is needed. The
planned liquid label applies to gas bubbles; other complements name the ambient.

Obstacle volume is ignored. Results and CSV disclose a flat-plate estimate
(area times twice the half-thickness), with active units and explicit exclusion
of overlap and rounded-edge corrections. This estimate is never subtracted
from the container or treated as an engine result.

Consequences: D-187 is implemented for closed exclusive bodies and exact
container complements. Open and shared body centroids require further
mathematics before they can be offered.

## D-192 - Physical crossing groups and safe temporary gravity loads (2026-10-12)

D-183/D-185/D-188 require crossing checks for the physical obstacle region.
Separate coplanar plate copies can share an edge that is interior to their
union: two half-squares report zero crossing depth on their shared seam, while
the full square has positive depth there. Task 10 groups connected coplanar
copies in a common orthonormal frame, preserving CCW winding after reflections.
Equal-thickness nonoverlapping convex partitions use D-189's exposed boundary;
distance constraints remain per copy. Disconnected coplanar regions retain
their own thickness and crossing thresholds. True interior overlaps and
touching groups of unequal thickness are explicitly refused until their
physical boundary has a supported representation. Concatenating overlaps into
the existing nonoverlapping partition contract is incorrect.

The initial requested load and each body's signed density ratio are recorded
before obstacle models start at zero Bond. Every load change, including
temporary pushes and restoration, goes through ten ramp steps. Refinement
protection must precede splitting an edge; a hook after a refinement cannot
undo a deep crossing that was split. Global refinement retains its ordinary
topology and refuses an unsafe pass; selected refinement retains its original
predicate with crossing protection. Existing solve hooks remain attached to
their corresponding refinements.

Edge selectors bind the selected edge explicitly before reading its endpoint
vertices: bare vertex[1] in an edge predicate addresses the global vertex list
in the legacy interpreter. Adaptive refinement reserves each candidate edge's
actual facet valence against the hard facet budget. Ramp and restoration final
steps assign their saved target exactly, avoiding subtraction cancellation.
Density contrasts subtract finite nonnegative densities before normalization,
preserving small contrasts between large densities. Push labels name
acceleration, opposite the settling gravity direction of D-186. Cancellation
restores saved push control values without additional evolution; normal changes
and restorations use the full ten-step ramps.

Existing fixed-face gravity corrections are scalar values computed at the
initial gravity direction (generator.cpp), and Results displays the stored
constant separately from raw engine energy. Neither zeroing a Bond parameter
nor rotating a push updates that correction. A zero scalar does not prove the
correction vanishes for other directions. New obstacle ramp and sweep studies
therefore refuse nonempty fixed-face gravity correction metadata, including
zero-valued entries, until an exact runtime correction exists. Ordinary models
without these new procedures retain their existing behavior; contact models
without fixed-face corrections remain eligible.

Consequences: crossing checks operate on the physical coplanar region, each
copy retains its actual thickness, and temporary loads cannot silently publish
an obsolete fixed-face correction. No engine or protocol change is needed.

## D-193 - Matched cube seed, exact vane profiles and union constraints (2026-10-12)

The PT2 reference starts with an eight-vertex, twelve-triangle cube. Ordinary
Sphere and Box meshing exceeds the 40000-facet budget after the required four
global refinements. The optional Feature dimension `seed_mesh=cube` therefore
selects a production volume-matched cube for one exclusive, closed, linear
Sphere body. The Sphere remains an initial-shape proxy. Cube placement follows
the feature rotation; orientation, target volume and centre are checked after
storing coordinates. Feasibility checks the actual emitted cube, including
container edges and triangle/obstacle clearance. Unsupported composition is
refused. Absence preserves ordinary meshing and existing template emissions.

The reference vane has a gap between axial .6 and .95 that the plan's outline
omits. Optional `profile_indices` selects distinct disconnected, closed,
hole-free line profiles in one obstacle sketch; each is decomposed separately.
The exact six-corner lower strip and separate upper cap reproduce the reference
inside the tank. Original `profile_index` behavior remains when the key is
absent. The hand reference file remains unchanged.

The first generated reference run activated duplicate coplanar per-copy
constraints at their shared seam, producing repeated engine WARNING 2086
(more active constraints than space dimensions) and projection warnings.
Generation now emits one distance field per connected equal-thickness physical
coplanar union, retaining per-copy geometry and refinement metadata. All
obstacles currently apply to every physical body, so each merged field has
identical membership. A future scoped obstacle implementation must group only
identical memberships. Constraint provenance and canonical ordering use the
union formulas. This changes the reference's four obstacle declarations to
two independent physical planes and resolves the concrete incompatibility
with the plan's per-copy declaration count.

Physics comparisons use an explicit common preparation/relaxation driver,
four guarded global refinements at zero load before adaptive refinement,
identical ten-step continuation and a fixed relative convergence criterion.
An independent analytic exposed-boundary checker audits both models; the
reference wrapper corrects its internal-seam depth without editing the file.
Acceptance tolerances remain those fixed before the first run. The Bo5 first
attempt exhausted 600 relaxation steps; the same schedule and tolerance
converged at 4160 in a diagnostic with a 6000-step cap. The Bo5 gate uses that
larger cap. The paired fill-.5 run also exhausted 600 steps unconverged, so
both paired models use the same 6000-step cap. Initial settings and failed
observations remain in the evidence. These are iteration-limit changes, with
no tolerance change or claim that the initial attempts passed.

Projection WARNING 1792 during continuation is recorded separately and is
conditionally acceptable only when every final observation independently
satisfies containment >=-1e-9, physical obstacle clearance >=-1e-8 (the existing
model constraint tolerance), and relative body-target volume residual <=1e-7.
The new volume bound is fixed before the residual-audit run. All other numbered
warnings and interpreter errors remain fatal, and convergence is checked
separately. This permits transient projection difficulty without concealing an
invalid final model.

The completed V3 gate remains failed (2026-10-13): four runs time out, and
available Bo0.3 rows violate containment, reference centroid and energy bounds.
The subsequent gate-only correction retains partial-row comparisons and checks
their identities, volumes and convergence; it does not change any executed
model, command or acceptance tolerance. Short preparation probes isolate the
neutral z drift to symmetric versus default volume content. Repeated outer
equiangulation produces energy jumps during final relaxation, but bounded
pure-gradient/CG diagnostics do not converge. These are leads for a matched
settings experiment, with no physical acceptance or production solver change.
See [PT2 evidence](../fluid/validation/PT2.txt) and the
[P11 handoff](../fluid/validation/PT2-task11-handoff.md).

## D-194 - Exact obstacle fields with a defined mid-plane projection direction (2026-10-13)

P11 diagnosis reproduced a shallow crossing edge whose divider is exactly on
the obstacle mid-plane inside its planar region. The legacy engine projects a
new divider immediately. At zero distance its `sqrt` derivative is zero, so
the old field leaves the divider inside the plate and emits WARNING 1792 with
residual .02. A bounded native CLI probe retains that failed case and confirms
the corrected field projects the divider to clearance zero with positive facet
areas and no warning. No engine change is needed.

The emitted plate distance is `maximum(abs(h), sqrt(h^2 + d^2))`, where h is
the normal coordinate and d is the exact planar distance. Its value equals the
previous distance everywhere because the square root is at least abs(h).
The legacy evaluator selects the first maximum operand on a tie and retains
the positive abs derivative at zero. This supplies a deterministic normal
projection direction where the distance gradient was undefined. The generic
polygon and optimized orthogonal-union paths both use this representation.
The crossing-depth field retains the exposed-boundary distance and sign.

A second probe with both parent endpoints already at the plate half-thickness
projects the divider onto an existing endpoint, creating a zero-area child
facet. The normal direction alone therefore does not ensure safe refinement.
P11 also requires a refinement remedy and a final strictly positive facet-area
audit; a small energy change on a degenerate mesh cannot establish convergence.

For an exactly orthogonal exposed boundary, the generator partitions the
planar union into rectangular slabs at its existing boundary ordinates and
emits minimum squared interval distances. Shared partition seams cancel before
slab construction; disconnected regions, holes and concave outlines remain
distinct. Axis-aligned boundary segments use exact interval distances instead
of repeated projection expressions. Any slanted exposed segment retains the
generic path. The slab decomposition moves no coordinate; each slab interval's
centre is checked against the partition, and any disagreement keeps the
generic expression.

Midpoint initializer. Before `refine edge`, the generated refiner computes the
divider of every selected, non-crossing edge and moves it only when it lies
inside an obstacle. With normal coordinate n, rim distance d and half-thickness
h, an inside midpoint with n != 0 and d > h-|n| moves straight along the
normal to sign(n)*h, its true nearest feasible point. When d <= h-|n|, or
n == 0, it deliberately moves to the rounded exposed rim keeping n: near the
rim a normal move can fold the divider onto an endpoint already on the face.
An n == 0 midpoint deeper than h is refused, as is a deep crossing parent,
which the refiner never selects. Up to three passes run over the distinct
physical groups; the C++ reference `obstacleMidpoint` mirrors those passes
and is compared with native CLI results to 1e-14. A moved divider is then
audited: obstacle clearance at least h-min(1e-10,1e-8h); each free
constraint value at the candidate at least -1e-10 (global constraints always,
local ones when the parent edge is on them, the constraints the divider
inherits); fixed, boundary and non-free constraint edges refused; child facet
areas strictly positive and orientations preserved. A moved divider is refused
with its own message in quadratic/Lagrange models and in periodic or quotient
models; fluid designs generate neither. A non-finite divider or an already
degenerate parent facet is a hard refusal. Hard refusals abort the command
rather than silently moving a contact line.

Fold skip. A real P11 history (V7) aborted on the orientation audit: a
non-crossing chord wrapping a vane's rounded rim had a rim divider that landed
on the opposite facet vertex, already on that rim. Splitting such an edge is
unnecessary (its mid-plane crossing lies outside the region, so it is no
crossing). A divider that only fails the child area/orientation audit now
leaves its edge undivided, counted in one unnumbered `WARNING: obstacle
refinement skipped N edges ...` line per pass; later equiangulation may
replace the edge. Every other refusal still aborts, and every gate row still
audits crossings, containment, obstacle clearance, volume and positive facet
areas.

Selection cost. The refiner selects by the coordinate chord length instead of
the `length` attribute: in the engine that attribute calls `calc_edge()`,
re-integrating every constraint energy and content on the edge. With wetted
walls that cost about 0.9 ms per read and 30 s per refiner call (V6 timed out
with only one fill row). The chord is the linear edge length; selection rules
and thresholds are unchanged.

Known limitations. Budget reservation counts an edge's valence before its
midpoint is audited, so a skipped fold edge can produce a conservative "budget
limits this refinement pass" notice. A skipped rim edge could later be split
at its raw midpoint by a global `r`; the per-row clearance audit would catch
that, and the P11 gate history runs no global `r` after adaptive refinement
starts.

Fold-only scheduling correction (V11). A native CLI probe found that V10
still ran `u` three times when its selected edge was skipped on every pass:
the selected count was positive even though the facet count never changed.
The refiner now records the facet count before division and stops a pass
without mesh growth before `u`. The same probe counts zero equiangulations
for the skipped case and one after actual refinement, with positive final
facet areas in both. This implements the existing final-relaxation schedule;
it changes emitted text and requires fresh paired physics gates. Completed
V10 Bo0 results and interrupted Bo0.3 logs remain separate evidence.

Projection gradients (V12). The V10 receipt-verified parser also found fatal
WARNING1055 in Bo5 and every completed Bo0 history, despite valid final
residuals. V11 reproduces it. `project_all()` has a hard ten-projection limit;
no engine change or warning waiver is introduced. The documented
`volgrads_every on` toggle recalculates volume gradients at every projection.
A bounded Bo5 probe at unchanged target_tolerance1e-9 has no numbered warnings,
converges in3580 iterations, volume residual0, containment minimum-1.47e-14,
and positive final facet areas. V12 enables that toggle in both matched gate
histories before preparation. A target_tolerance1e-7 probe also passes its
final bounds but is not adopted; the existing stricter1e-9 setting remains.
See [VOLGRADS_EVERY](../../doc/toggle.htm#volgrads_every).

Short-edge scan (V12). The refiner computes the coordinate chord before
crossing depth. An edge below every existing1.8h threshold cannot be selected,
so its crossing calculation is skipped. A native counter probe reduces calls
from3 to0 on an already-refined triangle with unchanged vertices, facets and
selection. Long-edge and rounded-divider probes retain their results. This
changes evaluation cost only; geometry, thresholds and final acceptance bounds
are unchanged. V12 fixtures are fresh and frozen before numerical execution.

## D-195 - Calibrate the tank gate's volume projection without changing final acceptance (2026-10-13)

Context: P11 V12 at target_tolerance1e-9 and volgrads_every on removes Bo5's
WARNING1055, but both matched Bo0 histories still emit it during the fill.5
to.3 transition. The generated warning reports14.5561 times that internal
tolerance. `project_all()` has a hard ten-projection limit. The completed
fill.5 rows have zero crossings, valid final residuals and positive facet
areas; the paired final energy/centroid comparisons pass their fixed bounds.
This is a concrete incompatibility between the unnecessarily strict internal
projection setting in D-194 and the legacy projection limit, not a reason to
waive warnings or change the accepted physics bounds.

Decision: V13 keeps volgrads_every on and sets the internal target_tolerance
to minimum(current,1e-7),1000 times stricter than the original1e-4 default.
Every final row still independently requires relative physical volume error
<=1e-7, containment>=-1e-9, obstacle clearance>=-1e-8, zero deep crossings,
strictly positive facet areas and the unchanged convergence criterion.
Reference energy.005, centroid coordinate.01RD and replay1e-12 remain fixed.
No numbered warning except the existing conditionally-audited1792 is waived.

Evidence: a bounded native Bo5 probe with the combined setting has no numbered
warnings, converges2680, volume residual2.2988447204053597e-9, containment
minimum-1.1102230246251565e-14 and zero invalid final facets. E is
2.4839319651073146. This probe calibrates a solver setting; it does not accept
the tank family. Prior1e-9 and alternative probes/settings remain retained.

Consequences: the internal setting in D-194 is superseded for V13 gate
commands only. The generated production model, original fe/vanetank.fe,
engine, bridge and protocol are unchanged. All eight matched/replay fixtures
are freshly executed with settings frozen before execution; V12 failed/partial
logs remain separate evidence and cannot establish V13 acceptance.

Gate harness tolerances. The P11 gate commands, not the generated model, set
constraint_tolerance:=minimum(constraint_tolerance,1e-10) and, after
convert_to_quantities, target_tolerance:=minimum(target_tolerance,1e-9)
(V5 onward; V4 left a 1.2e-6 relative volume residual under the default 1e-4).
Both strengthen the solver's projections; no acceptance bound changes. From V9
the per-process run budget is 7200 s instead of 1800 s, after V8 reached fill
.5 with matching rows and timed out in fill .3 relaxation; the run budget is
not an acceptance bound. The
reference history reuses the production refiner and midpoint audit, built from
the generated vane study. That is label-independent only because every vane
constraint is global and free with no boundaries, which the harness asserts;
the pt11 containment, obstacle and crossing checks remain the independent
witnesses, and the reference energy, constraints and volumes stay its own.

Consequences: the emitted obstacle text and its derivative at the singular
mid-plane change, so P11 requires fresh generated/reference/replay execution.
The previous V3 failures remain preserved. These local probes and source review
do not establish tank physics acceptance; the original gate bounds still apply.

## D-196 - Budget the complete snapshot and reserve requested inspection entries (2026-10-14)

Context: opening the unchanged `fe/vanetank.fe` in the real GUI completed
loading and rendered its initial twelve-facet bubble, then failed with
"Invalid engine protocol" and engine exit 3. The automatic first vertex-page
reply had 2105 JSON tokens against v1's fixed 2048 limit. The original
1500-token list allowance no longer reserved enough fixed snapshot overhead,
and the first page entry bypassed the allowance. Plain CLI loading/evolution
and bridge clients without the automatic page still worked.

Decision: build the fixed snapshot, reserve a requested first available
element (all identities for an explicit ID query), then measure the actual
JSON token/byte overhead before allocating optional detail lists. Element
entries pay their actual serialized cost, including constraint memberships
and coordinates, and the first entry has no exception. Additional page
entries use the measured remaining space and retain `more`/`next_offset`.
Set `detail_truncated` after all lists, including the requested page.

Evidence: the preserved failing native-window frame is in
`.sdd/tank/manual-engine-diagnostic/rejected-frame.json`. The same native
reproduction with the rebuilt engine stays ready and emits a valid 2000-token
vertex page. Real-engine tests cover progressing vanetank pages, all element
types, four explicit IDs, subsequent evolution, and saturated metadata with
twenty named constraints per vertex. The `--verify-tank-reference` real-window
route exercises Open model, inspection, Run/Refine and console `gomesh`,
comparing energies against an independent plain CLI at 1e-12. Compact final
checks are recorded in `validation/bridge-snapshot-budget/`.

Consequences: no protocol limit, encoding, field or numerical command changes.
Inspection stays read-only and the CLI remains unchanged. This bridge repair
does not accept the pending P11 loaded-tank physics family or start Task12.

## D-197 - Engine-sampled constraint display surfaces (2026-10-14)

Context: implicit constraints describe the tank and vanes in `vanetank.fe`,
but ordinary mesh display shows only the bubble. The GUI must not evaluate
their formulas or create numerical wall facets to make them visible.

Decision: an explicit View > Constraint surfaces action configures ordinary
interpreter arrays and requests `showq` through the shared dispatcher. The
engine samples selected zero-level sets using marching tetrahedra inside a
finite box. This is display capture, never a state-query side effect. No
model elements, energies, volumes or memberships are altered. Preview is off
by default. One-sided constraint clipping defaults to the first available
guard; the clipping guard's own surface remains visible.

The display cache depends on configuration and scalar header parameters,
not mesh motion. Refresh explicitly rebuilds it after formula or other
dependency edits; reload clears it. Automatic bounds are an origin-centered
box at twice the largest absolute mesh coordinate, cached until refresh.
Manual bounds handle walls outside that box. Resolution is even, 16 to 64
cells per axis; at most sixteen surfaces and 32768 preview triangles are
sampled. Truncation is reported, and model triangles have snapshot priority.
The native sampler is limited to 3D without periodic/symmetry copies,
nonidentity view transforms or slice view. Engine clip planes and local
section clipping apply to the preview.

Use optional `evolver-primitives-v3` (`EVGEOMS3`) only while preview is enabled.
It retains the v2 header/edge records and adds two u64 fields to each facet:
constraint number plus one and reserved zero. A zero tag means a model facet;
every tagged facet has zero model identities. The GUI separates them before
picking. Opacity, individual visibility, fill, wireframe and sampling-box
appearance are local presentation settings; Fit includes sampled surfaces.
The existing contact-edge classification supplies contact highlighting.

Consequences: v1 protocol limits and disabled-preview v2 bytes are unchanged;
the CLI does not compile the sampler. Approximate display surfaces are not
evidence of numerical contact correctness or acceptance of the pending P11
physics gate. Evidence: `validation/constraint-surfaces/` and the real-window
`--verify-constraint-surfaces` route.

## D-198 - Axis-attached homework vanes; P11 restarts on the corrected tank (2026-10-14)

Context: the user compared the AAE518 Homework 3 handout with the GUI's
constraint display and found that the vanes in `fe/vanetank.fe` were
attached to the cylinder wall. The handout's vanes meet on the tank axis,
forming an X seen from above.

Decision: in the cylinder each vane is a strip from the axis out to
r = WV = 0.15 RD that does not touch the wall. The outflow-dome vanes fill
the whole dome sector, and the vent-dome vanes fill the whole sector in the
top 30% of the dome (z >= 0.95). The axial strip continues from the
cylinder up to that cap (`ZST = ZVT`), following the handout's side view.
The user confirmed the continuous strip on 2026-10-14: straight edges and
perpendicular joins, without connecting nubs.
`fe/vanetank.fe` is corrected. Its vane constraints use `abs` inside the
plate region, because `sqrt` has a zero derivative at 0 and traps a vertex
on a mid-plane (the hand-file counterpart of D-194). Its seed is an off-axis
box clear of both vane planes, and its `gomesh` omits vertex averaging. A
centred bubble would be a torus threaded by the vanes;
`fe/vanetank-ring.fe` retains that seed. The user requires BOTH starting
states for Part B/C; the ring remains numerically unaccepted while it stalls
and exhausts the facet budget.

Consequences: every P11 result before 2026-10-14 (V3 to V13 and all loaded
diagnostics) used the wrong geometry. It stays as history and is not
evidence. The zero-g sphere and Bo5 containment gates do not use vanes and
still stand. D-193's disconnected vane gap and `H0`/`Z0` cube seed no longer
describe the reference. The plan's outline, Task 6 values, Task 11 seed note
and Task 15 template are corrected. At this decision's recording the GUI tests, generator seed and frozen
settings still needed updating; D-199 records the implemented restart. Restart
brief and reference numbers:
[PT2-geometry-restart](../fluid/validation/PT2-geometry-restart.md).

## D-199 - Corrected-tank seeds and constraint preview junctions (2026-10-14)

The user confirmed D-198's continuous strip and requires both the off-axis
bubble and the centred ring for Part B/C. The eight-corner vane outline has
straight strip edges meeting the caps perpendicularly. Preview shoulders in
coarse marching tetrahedra are not additional vane geometry.

Explicit Sphere seed_mesh accepts cube (existing), box and ring. Box uses a
positive seed_aspect (axial/transverse length), with volume and placement from
the body. Ring uses seed_outer in design length units and seed_inner_ratio
strictly between zero and one, computing height from target volume. Feature
placement and rotation apply once. Both new seeds use the actual emitted mesh
for clearance, not their Sphere proxy. The ring retains the hand reference's
sixteen oriented quadrilateral centre fans and genus-one topology.

The engine display sampler brackets roots of the actual constraint expression
and subdivides mixed tetrahedra at abs/min/max junctions (longest edge, depth
at most nine). Smooth constraint surfaces keep their conforming base
tessellation; refinement ignores small geometric curvature errors to preserve
the existing triangle budget. The existing resolution and triangle budgets, cache and v3 encoding
remain unchanged. This changes display only; the film-clearance distance .02
and its rounded free-edge allowance remain numerical constraints. No solver,
energy, physical outline or acceptance tolerance is changed by the preview fix.

P11 V14 first-run settings and failures are retained. V15 frontloads four global
refinements of the clear seed before relaxation: coarse motion in V14 creates
deep vane crossings before refinement. Loaded relaxation is capped at 1200
steps, revisiting the reference's 600, with a 900s process budget; exhaustion
fails. Plain Bo5 retains its 6000-step override. All final physical, convergence,
comparison and replay bounds remain unchanged. Box and ring histories have
separate frozen settings, models, command hashes and observations. Passing one
family cannot accept the other. PT2/Task12 remained gated by the results
until the explicit sequencing override in D-200.

## D-200 - Start P12 while P11 remains incomplete (2026-10-14)

The user instructed: "Start implementing P12. P11 is not complete, and mark
it as such, but we will come back to it later. Don't use subagents".
Proceed with Task 12's Design controls and drawing in this session without
subagents. This overrides only the Task 11-to-12 prerequisite and stop in
the propellant-tank plan. P11 is INCOMPLETE and deferred, the PT2 checkpoint
is open, and both corrected box/ring physics families retain their failures
and fixed acceptance bounds. UI validation does not accept tank physics.

## D-201 - Continue with P13 Fluid setup controls (2026-10-15)

The user instructed continuing the plan from P13 without subagents. P11 stays
INCOMPLETE and deferred under D-200; this continuation does not accept PT2.
Fluid setup exposes the existing D-186 unit system, length scale and signed
Bond fields. Switching to Dimensionless with no stored Bond initializes it to
zero. Display unit selectors use effectiveUnits and show disabled identity
units; stored SI choices and gravity magnitude survive the switch. Changing
systems or unit choices keeps the entered numbers, with an explanatory form
hint. Empty Bond preserves D-186's existing gravity-magnitude fallback.
Contact-angle inputs explain zero as film separation with containment.
Every edit goes through applyDesignEdit and local Undo. No generator, numerical
method, document format or protocol change is required.

The Task 13 direct declaration witness uses a film-separated bubble without a
load program. D-192 obstacle/sweep models deliberately initialize runtime Bond
parameters to zero and retain the requested load for Solve's ramp. The first
P13 route attempt reused that ramped fixture and correctly saw zero; changing
the witness preserves D-192 rather than removing the ramp to obtain -0.3.

## D-202 - P14 sweep controls and engine-output views (2026-10-15)

The user instructed continuing from P14 without subagents. P11 remains
INCOMPLETE and deferred under D-200; no PT2 checkpoint acceptance is implied.
Study > Sweep edits the existing SweepSettings in one Design Undo entry and
validates with the existing generator before committing. Axis pushes use the
selected container's placed model axis. D-192 always emits the unpushed
continuation row before optional acceleration-labelled pushes; none is shown
as a fixed baseline in the list. Custom stored directions are retained.

Run requires a ready engine, the generated fluid_sweep procedure and matching
design/session generation provenance. It dispatches a visible fluid_sweep()
request through History. Unique stdout begin/end markers frame that request:
protocol completion can precede its final pipe output. Only complete stdout
lines within that run are parsed. Model/session changes and failed/cancelled
requests retire collection; completed/partial rows remain until the next run.
Results' Sweep tab shows model-unit engine values without physical-unit
conversion. Seven plot columns share a pure grouping/range model; marker
series identify starts and shaded bands show observed min/max, not uncertainty.
CSV retains all fields, units and crossing counts. Crossings mark rows red.
An iteration count or completed request does not certify convergence. There
is no generator, solver, bridge, protocol or document format change.
Attaching a replacement engine clears the applied-design match and pending
ghost candidate, since equal generation numbers in two processes are unrelated;
it also detaches the previous engine's stdout callback.

## D-203 - Finite zero-thickness constraint display patches (2026-10-15)

The zero-thickness hand reference represents the fluid openings with plane
equalities plus separate radial/axial inequalities and quadrant locks.
Sampling every declaration independently draws overlapping tank surfaces,
unbounded auxiliary planes and no finite physical vane shape. Exhausting
the shared triangle budget also chopped surfaces spatially and omitted later
selected constraints. The user requested repairing this display, including
the missing inner vanes. This is separate from the handoff's pending physics
acceptance and does not continue its generator work.

Use explicit optional datafile-owned `gui_constraint_patches real[16][7]`
boxes to delimit sampled level sets. The hand reference supplies both vane
planes as disjoint axial-strip, bottom-cap and top-cap patches, and selects
only those planes plus one tank surface. Respect authored interpreter
selection/clipping via optional manifest fields even before preview is on.
The engine remains the expression authority; memberships do not imply wall
regions, and no numerical facets, constraints or solver changes are added.
Authored box values are cached inputs, not reactive dimension expressions.

Keep D-197's triangle ceiling. Retry a whole oversized capture on a smaller
even grid down to 16; if that cannot fit, publish no partial display walls and
explain that fewer constraints are needed. Resolution reports the actual
grid. Disabled-preview v2 geometry and the CLI remain unchanged. Validate
finite vane interiors and all three regions in the real engine/window,
compare exact before/after numerical replay and retain the original thick
vane gate. This makes no P11 convergence or physics acceptance claim.

Real-window captures exposed a second tank-surface issue: tankout and the
one-sided tank guard have the same equation. Clipping the former's approximate
roots against the latter treats root-rounding noise as crossings, reducing
the displayed area to 7.6995 versus analytic 16.2117. Select the tank guard
itself, whose own surface is exempt from that clip (area 16.1775 at resolution
32, within the fixed 0.5% display-area bound). Constraint overlays write no
depth, so they also omit the model fill's slope-dependent polygon offset;
Design retains its existing default. Check interior dome pixels as well as
geometry, and check both vane
planes from an oblique view (Fit resets the legacy camera). Synchronize Show
from each complete geometry transaction during reload, rather than retaining
the preceding model's checked state until a queued ready refresh.

## D-204 - Live geometry frames while a command runs (2026-10-16)

The legacy screen display redraws after every iteration, but the GUI drew
only the frame a command left at its boundary: a long `gomesh` in
`fe/vanetank-zero-thickness.fe` showed nothing until it ended. The engine
already ran `display()` (one complete `graphgen()` capture) after every
iteration. The bridge kept each capture and published only the last one at
`READY_MAIN`. The user asked for real-time viewport updates.

Narrow the boundary rule for geometry only. While an execution runs, the
bridge may publish the newest complete capture as a provisional frame. The
frame is an ordinary `geometry_begin`/chunks/`geometry_end` transaction whose
payload carries the optional boolean `provisional: true`. State, the element
pages and `command_finished` still come only at the owner boundary.

- A capture is complete only after `graphgen()` returned at a `display()`
  call, where the surface is between operations. It is therefore as
  coherent as the capture the boundary publishes. A capture unwound by
  `kb_error` still never reaches the wire.
- Frames go out from `bridge_geometry()` (right after the capture) and from
  `bridge_cancel_point()` between iterations, when a capture was held back.
  No new hook call site was added.
- Rate: at most one frame per 200 ms, and the first frame waits 200 ms
  after the execution starts. A quick command therefore sends only its final
  frame. A frame is sent only when the writer queue is empty, so frames
  coalesce instead of queueing behind a slow reader. After a frame the owner
  waits until at most 32 frames remain queued, so the command's own events
  keep room in the bounded queue.
- A provisional frame keeps the current `state_revision`, which does not move
  until the boundary, and takes a new `geometry_revision`. The capture is not
  consumed. A successful boundary publishes it again without the mark, as the
  final frame.
- An execution that fails or is cancelled still discards its capture at the
  boundary (D-026). The client keeps the last provisional frame and its label
  until the next final frame.
- Selections are not affected: a pick on any frame is still reconfirmed by an
  element page against the engine (D-042), so the GUI draws a provisional
  frame like any other and only labels it ("Live frame").
- Capability `live_geometry: true` announces the behavior. A client that
  ignores the payload field draws provisional frames as ordinary frames,
  which is harmless because their revisions are valid. No message, required
  field, limit or encoding changed, so protocol v1 remains the version.

Validation: real-engine group "live geometry", the `--verify-live-geometry`
route (live frames in the real viewport, event-loop gap under 100 ms, Stop
mid-stream, energy equal to a fresh CLI at 1e-12), the protocol CTest, the
CLI smoke check and the full regression matrix.

## D-205 - Phase A zero-thickness hand reference accepted (2026-10-16)

Context: V16 to V24 tried to hold the centred ring alone and failed: at Bo 0
the ring is an unstable equilibrium, and at Bo 0.3 its −y half collapses to
a thread on the vane tips. V25 (user decisions of 2026-10-15, recorded in the
[V25 settings](../fluid/validation/PT2-ring-phaseA-V25-settings.md)) added the
open seeds W1–W3 beside the ring W4, the wall-contact and collapsed-crossing
checks, Euler characteristic 2 for open seeds, and "report a range where
several valid states exist"; it dropped the Bo 0 transverse symmetry gate.
V25c added the normal-motion polish.

Decision: the user wrote on 2026-10-16, "I'm now happy with the performance
of vanetank-zero-thickness.fe in respect to the homework problem and the
propellant tank plan." `fe/vanetank-zero-thickness.fe` (V25c, SHA256
`eb4019cf…043d350f`) with the W1–W4 seeds from `PT2-ring-seeds.cjs` is the
accepted Phase A hand reference. These handoff decisions of 2026-10-15 stand:
vertical is the cylinder axis, model z, and the reported result is the liquid
centroid z or its range (decision 2); Task 15 waits for this reference
(decision 4). V25 decision 1 replaces handoff decision 1 ("ring only"): the
ring stays the class start, and W1–W3 compute the states the ring falls into.

Consequences: Phase A is closed by this acceptance, not by a completed V25
schedule. Both production launches stopped before their budgets; the vertical
pushes and the mesh study did not run; Bo 0 fills 0.20 and 0.45–0.60 and
Bo 0.3 fills 0.20, 0.25 and 0.40–0.70 have no valid post-push state. Twelve
valid states (Bo 0: ring 0.25–0.40, two-window 0.65–0.80; Bo 0.3: ring
0.30–0.35, two-window 0.75–0.80) pass the frozen row
checks and the independent audit; they are the numerical reference for the
regenerated Task 11 check 3. Results and receipts:
[V25 results](../fluid/validation/PT2-ring-phaseA-V25-results.md). No
tolerance was changed. The V16–V24 records stay as failed history.
`fe/vanetank.fe` and `fe/vanetank-ring.fe` stay unchanged until Phase C,
because GUI tests and `--verify-tankreference` read them.

## D-206 - Zero-thickness axial vanes supersede thick plates for those vanes (2026-10-16)

Context: handoff decision 3 (2026-10-15): "the plates are modeled without a
thickness", as in the homework and Collicott §19.2. D-205 accepts a hand
reference built that way.

Decision: for an obstacle whose plane contains the copy axis (a radial vane),
the Design tool generates the zero-thickness method of D-205 in place of
PT-4's plate distance and PT-6's refine/check machinery:

- one-sided **sector locks** between neighbouring vanes, assigned per element
  to each sector's vertices, edges and facets;
- for each vane half-plane, a plane equality and the **window** inequalities
  (the container section minus the vane outline, one convex region) on the
  seam elements that cross that window;
- the global containment constraint (PT-2) unchanged;
- a **seam seed** whose crossing vertices lie on the vane planes, with a
  choice of crossed windows (ring and open seeds), an exact per-triangle
  orientation check, and the `relax`/`polish`/`meshmaint`/`topocheck`/
  `sectorcheck` procedures in the generated program;
- no `fluid_obstacle_refine`, `fluid_obstacle_check` or
  `fluid_obstacle_guard` for those vanes.

The thick-plate mode stays for every other obstacle (a baffle across the
axis, a plate not through the axis), and old designs round-trip unchanged.
The user-facing workflow for building this (sketch the starting liquid or
gas, sketch the constraints) is proposed separately and is not decided here.

Consequences: the following become history, not evidence for the vanes: the
off-axis box seed's gates and template (Task 11 check 3 as written, Task 15's
bubble), the V3–V15 thick-plate evidence, the 2026-10-14 reference numbers in
`PT2-geometry-restart.md`, and the D-199 ring turned off the vane planes. The
plan's PT-4/PT-6 rows, Task 11 check 3 and Tasks 15–16 carry notes pointing
here. Implementation is the handoff's Phase C; validation is Phase D (Task 11,
ring and open seeds) and then Tasks 15–17. No change under `src/`, to the
bridge or to protocol v1.

## D-207 - Sketch radial vanes and edit gas connectivity with a seed map (2026-10-16)

Context: D-205 accepts the V25c hand reference and D-206 replaces finite
thickness for axial vanes. The user selected the recommended workflow recorded
in [the complete planning handoff](../fluid/archive/zero-vanes-draft/HANDOFF.md):
Option A's vane-plane outline and Option C's seed map as the seed control.

Decision: sketch the vane outline in its plane, assign Obstacle and choose
Thickness **Zero (vane)**. The generator derives sector locks, seam planes and
the rectangular window from that outline, copy axis and container section.
Sketch an annulus and Extrude it as Gas, with Distance, Gas volume or Liquid
fill fraction as extent. Gas Properties owns the seed map, W1-W4 presets and
saved sweep variants. There is no separate Split command or Browser Seeds group.
The map controls kept sectors and open crossings; capped crossings are visible
in the preview. Derived constraints are read-only, not another source of truth.

Consequences: missing thickness remains Finite and old designs retain their
saved half-thickness. New dims keys are written only when non-default:
`thickness=zero`, `extent`, `extent_value`, `seed_state` (for example
`keep=1101;open=1100`) and `seed_variants` (lines `name|state|0/1`). The first
implementation is dimensionless, one fixed-volume Gas Extrude annulus, one
DomedTank and one radial zero obstacle with at least two copies and one
rectangular opening; unsupported combinations fail explicitly. Finite plates
retain their existing path. Document edits use `applyDesignEdit`, dialog
previews use `previewDesign`, and the engine remains numerical authority.
Implementation and exact UI acceptance:
[Tasks 1-22](../fluid/archive/2026-10-16-zero-thickness-vanes-plan.md).
This records the selected design; it does not claim implementation or a pass
of the generator's physics gates.

## D-208 - Isolate seed sweeps and attach a separate seam audit (2026-10-16)

Context: different connectivity seeds require different generated datafiles.
Reloading those into the applied engine would replace the user's model and
break the distinction between Design documents and the simulation.

Decision: run each selected seed sequentially in a fresh disposable engine,
using the temporary-file/owned-process pattern of `DisposableValidation`.
Its load-only, 60-second lifecycle is not reused as a long-running sweep.
The runner snapshots the design, records commands through its own logged
dispatcher, and submits only to its owned engine. Applied-model commands keep
using `Shell::dispatch`; a seed sweep never reloads or submits to that model.
Stop cancels the private run and prevents further seeds, retaining partial rows.
Child completion, late stdout, timeout and owner destruction have bounded
cleanup and run identities. Each generated seed retains its own provenance
alongside the original design snapshot hash.

Keep `FLUID_SWEEP` exactly 14 fields including its marker. Immediately after
each row emit a separate 19-field `FLUID_SEAM_AUDIT`; the sweep crossings field
contains `fluid_audit_failures` for zero vanes. Associate audits by run and row,
not merely seed label. A missing, malformed or mismatched audit cannot produce
a valid row. Results shows all rows and reasons; ranges use only valid
post-push states at the same fill and Bond. Zero members means unresolved.
Add `SweepSettings::pushSteps=30`, JSON `push_steps` only when non-default.
There is no new protocol message or required field. Acceptance includes proof
that the applied process/session/generation/revision/state/energy stay intact.
See [Tasks 16-21](../fluid/archive/2026-10-16-zero-thickness-vanes-plan.md#task-16-associate-seam-audits-with-rows-and-filter-valid-result-bands).

## D-209 - Keep seam procedures typed and use existing finite display arrays (2026-10-16)

Context: the existing Program importer accepts the V25c constructs except
counted `u 3`, `V 3` and variable-count `g` forms, which become opaque blocks.
The constraint display already supports optional finite patch arrays (D-203).

Decision: generate seam procedures as typed Program blocks and refuse any
opaque import. Spell repeated operations `u; u; u;` and `V; V; V;`; variable
push iterations use an explicit loop containing `g 1`. Bind header parameters,
globals, quantities and procedure calls to their existing identities with
collision checks. Do not bypass the importer with raw generated source blocks.

Use legal identifier constraint labels `zv_lock_*`, `zv_plane_*`, `zv_win_*`
and `zv_height`; tank label remains `1`. Vertex, edge and facet tags preserve
sector/window inheritance. Display uses existing `gui_constraint_view`
`real[10]`, `gui_constraint_numbers` `integer[16]` and
`gui_constraint_patches` `real[16][7]`, selecting labels through label+1.
Clip vane patches to the tank section and reject array-budget overflow.
The local Design scene uses the same layout, teal window/seam lines and amber
seed caps. These display arrays and the separate audit are datafile/program
conventions; no `src/`, bridge or protocol-v1 change is part of this plan.
The [verified drafts](../fluid/archive/zero-vanes-draft/HANDOFF.md) supply Tier A code;
unit transcription success is separate from full-generator numerical validity.

## D-210 - Type counted u/V and expression-count g; bound live-frame cost (2026-10-18)

Context: the ZV4 full inventory (120 routes) found pre-existing failures.
`fe/vanetank-zero-thickness.fe` (added before the zero-vane baseline) keeps
ten `u 3`, `V 3` and `g steps` forms source-only, the gap D-209 recorded, so
the acceptance route fails. With the tank constraint preview shown, D-204
provisional frames (about 25,600 preview triangles) made `gomesh` on
`fe/vanetank.fe` exceed the constraint-surfaces route's 90 s settle, against
27 s in the CLI.

Decision: the Program importer types `u N` and `V N` as Runtime count blocks
(like `r N`) and `g <expression>` as a Runtime repeat; bare `u`/`V` and a
literal `g N` stay registry Action blocks. Effects measured on the CLI
(`u 3` three equiangulation passes, `V 2` two averaging passes, `g steps`
with steps 3 three iterations). The zero-vane generator keeps the D-209
spelling. In `src/bridge.c` the gap before the next provisional frame is
the larger of 200 ms and four times the previous frame's send-and-drain
time, which keeps live frames to about a fifth of an execution. Timing only:
no message, field, limit or encoding changed, and the CLI build is untouched.
The corpus routes (lexical, aliases, macros) now count the `fe/` listing
with the V14 figures as floors instead of a fixed 25 files.

## D-211 - Visual audit fixes: report ownership, one task concept, responsive panels, one overlay layout (2026-10-18)

Context: the 2026-10-18 visual audit (planning/gui/reviews/2026-10-18,
VA-01..VA-21) found reports and status chips that describe a different
design, forms that need horizontal scrolling at the default dock width,
viewport overlays that cover each other, and theme and selection contrast
defects. The user chose the options below on 2026-10-18.

Decision:
- A fluid report carries its source (design id, name, hash, units, time,
  session, generation, revision). On a document switch (open, template, new,
  untitled) the report becomes a read-only historical report: an amber banner
  names its source, its values are converted with its own units, and its
  CSV export starts with `# ` provenance lines. A new revision of the same
  applied model still clears the report (FM6 behaviour). The Study and sweep
  status lines reset to the new document's state.
- The status bar names the applied model and says whether it matches the open
  design. Design shows a lifecycle chip: Empty, Not saved, Not applied,
  Changed since Apply, Applied, Running, Reported. No value is recomputed.
- Design ribbon task tabs and Design docks are one active-task concept:
  DESIGN = Properties, FLUID = Fluid setup, MESH = Mesh, STUDY = Study,
  RESULTS = Results. While a sketch is edited the SKETCH tab stays current.
- Explore's Selection dock is tabified with the right task stack.
- Responsive panels: from a dock width of 300 logical pixels, no form-level
  horizontal scroll bar. Forms stack labels above fields below 360 px. Only a
  genuine table or tree scrolls inside its own frame (gui/responsive.*).
- One placement policy for Design viewport overlays (gui/fluid/overlaylayout.*).
  Overlays never intersect; the Design Fit uses the unobscured rectangle.
- Panel and history-bar selection uses Theme::selectedFill() with
  Theme::readableOn() text; the yellow selection token is for the viewport.
- In scope from the P3 recommendations: Study stepper (VA-16), empty-design
  start card (VA-17), friendly field labels with exact keys in tooltips
  (VA-18), and a shared chrome spec (VA-20, planning/gui/chrome-spec.md).

No engine, bridge, protocol, generator or numerical change. Plan:
planning/gui/archive/2026-10-18-visual-audit-fix-plan.md.

## D-213 - Constraint-first picking and dimension placement; retain feature camera (2026-10-19)

The user reported unclickable sketch constraints, a camera jump on completing
Extrude, and insufficient dimension feedback. RD-7's selection-only enabling
made constraint-first workflows impossible. Constraint actions now stay enabled
while sketching: valid preselection applies immediately; otherwise choosing a
constraint starts additive geometry picks without Shift. Complete references
use the existing solver and one Design Undo; Escape cancels pending picks.
On Curve specifically requires a point and a curve.

Dimension references have persistent point markers or curve highlighting, with
a cursor-following dimension preview, extension lines and arrows. Two-point
horizontal/vertical measurement follows the label placement. Click or drag to
place the expression input; Enter still commits and Escape discards the preview.
Preview geometry never enters the document. Feature acceptance no longer fits
the first feature: the camera stays where the user left the preview for all
command dialogs. Explicit Fit remains available. No engine or protocol change.

## D-212 - `-p1` runs the serial engine; threading raised to 64 and its races fixed (2026-10-18)

Context: the engine capped worker threads at `MAXPROCS` 4, and `-p1` still
started one worker thread and the stage partition, about 10% slower than no
`-p`. Above four threads, energies drifted at the sixth digit and differed run
to run, and some runs hung: proc 0's big-element stage waited only for proc 1,
a symmetric wrap facet could touch a third band, quadratic and Lagrange
vertices were ignored in band choice, and the Windows worker barrier could
wake the main thread during the next task.

Decision: `MAXPROCS` is 64 and `-p1` runs the serial code, so the GUI's
default engine (`-p1`, D-003 process) now matches the CLI with no `-p` digit
for digit. The four defects are fixed in `src/extern.h` and `src/tmain.c`, and
the partition breaks x ties on y and z. The GUI default stays `-p1`: threaded
sums differ from serial ones at about 1e-14, which would break the 17-digit
GUI/CLI comparisons. The `-p1` baselines recorded from the old threaded path
are re-recorded from the serial path (`test_real_engine.py`,
`verify_bridge.cpp`, `verify_startup.cpp`). No protocol, bridge, field or GUI
behavior change. Evidence: `planning/gui/validation/engine-threads/`. The
fluid-vanes ZV3 W2 acceptance fails on the serial path as it already did for
the CLI without `-p`; that route's result depends on roundoff because
`fluid_relax` does not test the volume residual, and stays open.
## D-223 - Generated author identities follow immutable design input (2026-10-23)

Task51's actual stdio attached/headless route compared the same embedded Design
input across all15templates and three Veal spherical inputs:0/18 byte matches,
with18/18 identical source headers and successful tool calls. Random newAuthorId
allocations in the pure generator concretely contradict MR-2 (also R17-4).

Within Fluid::generate only, allocate UUIDv5 identities from a versioned namespace
of the exact serialized Design hash and closeWettedFaces option, followed by a
local deterministic sequence. The scope is thread local and restores nested
callers. Normal manual-author allocation and explicit test fixtures retain their
existing behavior. Input documents/default JSON do not change. Generated author
metadata necessarily changes; raw output equality, not UUID stripping, is the
acceptance gate. This resolves a concrete compatibility defect rather than
changing MR-2's required behavior. No numerical coefficient or tolerance changes.

A separate one-ulp tank-volume difference in template15 remains under investigation;
identity changes do not waive it. Evidence build-mcp-gui/task-51-agent-attach-dpr1/.
## D-224 - Pure generation scopes floating-point environment (2026-10-23)

Task51 found an additional concrete incompatibility after UUID diagnosis:
zero-vane fluid_tank_volume was 5.864306286700947 in the GUI versus
5.8643062867009474 headless. A focused test on the same immutable template
reproduced those exact strings by changing only x87 precision53 versus64.
The long-double containment-moment integration inherited the caller's mode.

Fluid::generate now saves the floating-point environment, selects nearest
rounding and full x87 long-double precision on GNU x86, then restores the caller
on every return. Other architectures use nearest rounding and restore the saved
environment. The algorithm, coefficients, mesh, serialized Design and output
precision remain unchanged. This makes the shared pure function independent of
GUI graphics or worker-thread arithmetic settings. The raw-byte equivalence gate
and all existing physics tolerances remain fixed. Focused checks cover both
precision modes, opposite rounding modes and caller restoration. The observed
GUI value can change by oneulp; validate actual engine/CLI behavior and retain
the initial failure rather than calling this metadata-only. Evidence:
build-mcp-gui/task-51-env-before.log and task-51-agent-attach-dpr1/.

## D-225 - Distinct polygon vane profiles extend the first seam implementation (2026-10-23)

Task46 inspected Veal sections3.3–3.5 and Figs3.9–3.14 from the supplied PDF.
Finite axial blades, curved openings and unequal X-Z/Y-Z profiles concretely
exceed D-207's first rectangular/repeated-profile implementation. A live second
zero-Plate probe was rejected. The user explicitly authorized implementing the
missing product features before continuing the campaign.

Keep the existing single rectangular route, document format and output bytes.
Otherwise combine coaxial groups into distinct uniformly spaced rays and derive
one nonnegative polygon-exterior field per seam. Sign comes from the union of
convex pieces and distance from exposed boundary segments: partition diagonals
are not passages. Exact boundary branches use an oriented linear edge rather
than differentiating sqrt(0). Keep half-plane, sector, containment, manifold and
runtime audits. Validate the complete starting seam rectangle against vane
material, not just its corners. Refuse duplicate rays, noncoaxial arrays and
profile/display budgets. No engine or bridge changes.

Curves use explicit chords with geometry sensitivity required for campaign
claims. Different profiles use existing Plate/sketch/rotation records. The
authoring preview draws actual polygons and preserves per-feature selection;
engine display uses sampled box approximations only. Physics never uses those
display approximations. MCP adds atomic add_sketch/update_sketch polygon loops
and feature attachment by sketch name, with additive compact sketch summaries.
There are no new default JSON keys or duplicate numerical authorities.

Acceptance and frozen gates: [bounded extension plan](../agent/2026-10-23-vane-extensions.md).
This entry records the design; passing implementation evidence is required
before Task46 can be called complete.

The extended runtime audit checks entire crossing segments, closed-contour
valence and a witness inside each convex material piece. Closed zero-vane Gas
boundaries carry the existing cubic gravity-gradient integral (both coefficient
variants), with no omitted wetted-wall term. Exact planar polygon Extrude cap
centroids serve advisory containment selection; the solver mesh guard remains.

### D-226: MCP viewport capture at the attached boundary (2026-10-24)

Task47 found the MR-2 capture operation missing: the full MCP catalog had no
image tool, and the screenshot ActionSpec correctly refused console preview.
Add `Workspace::captureView`, implemented by ShellWorkspace against the actual
viewport. Headless refuses; no renderer is added to the QtCore server. The
`viewport_capture` research tool captures the current camera, saves a named
view and a PNG/JSON pair, checks both output paths, overwrite and disk policy,
and returns an image only on request, with maximum edge1024. Its sidecar labels
all camera/render values display-only. Existing camera commands and controls
remain the route for changing orientation; no new numerical input path exists.
The research toolset is deliberate: attached hosts do not expose advanced
tools by default, so putting capture there would leave the campaign blocked.
No default design JSON, generated datafile, engine or protocol change.

### D-227: Separate final convergence workload from warmup (2026-10-24)

R3.1's fixed1e-10 gate failed after2000final steps with both2000and10000warmup
iterations. Warmup precedes refinement and does not configure the final loop.
Add optional study.convergence_iterations (default2000,integer1..1000000) through
the document, Study controls and MCP set_study. Both volume and film generators
use the existing evolve.converge ActionSpec with this count. Default JSON omits
the key and existing generated bytes stay unchanged. Convergence certification
checks the engine's final energy change and a positive integer step count within
the recorded design limit; exhausting the limit never implies convergence.
Budgets, cancellation, physics tolerances, engine and protocol are unchanged.
This is a separate product prerequisite, not a patch inside the research campaign.

### D-228: Run ownership, shutdown marking and explicit interrupted-run recovery (2026-10-24)

Runs record their owning host PID and executable. At normal shutdown the host
marks its own unfinished runs interrupted with measured elapsed time, retaining
any larger recorded time. Interrupted source replays keep their original solve
time; the replay work run carries the interrupted replay time. Completed records
are unchanged.

A hard kill still leaves running records, and the project stays blocked until
the user runs the explicit recovery command (Task 57). Recovery preserves the
original status bytes and charges an upper bound: the end is the recovery time,
or a user-attested end time no earlier than the last recorded activity. Unknown
time never becomes zero. Recovery never creates numerical results. Hosts must
restart after recovery because the durable total is read at startup.

### D-229: Job hours are engine-hours (2026-10-24)

The budget counts each run's own elapsed time, parallel probes separately,
plus interactive command time, including failures. Run status files and
`runs/usage.csv` retain these charges across host restarts. The in-memory
critical-fill total includes preparation, saved probes and every live probe.
Interactive commands use the remaining cumulative budget and retain their
in-memory charge when durable usage recording fails, reporting
`usage_recorded: false`. Job commands do not also charge interactive usage.
Headless budgets are host options owned by the user (Task 58); research.json
does not authorize increases. The single-host-per-project campaign rule remains.

### D-231: Stabilize the cursor-held sketch drag solve (2026-10-25)

The 150-point constrained-chain gate reproduced a deferred drag stopping at
its first move. A direct solver test reproduced the failure without a viewport:
the release hit the existing 100-iteration cap, and the endpoint stayed two
sketch units short of the cursor. Weak coordinate derivatives made per-column
damping ineffective during the temporary cursor hold.

Use a common normal-matrix diagonal scale only for that temporary Fixed-point
solve in `solveDrag`. Ordinary `solve` calls, final classification and the
fallback retain their existing damping. An initially broader candidate was
rejected after spline-tangency and perpendicular-line unit failures. The
iteration cap, stopping tolerances, constraint rows, pivoted QR, public API
and Surface Evolver engine remain unchanged. The regression checks both
constraint satisfaction and the endpoint reaching the release position.

D-230 records the separate study conjugate-gradient setting in finalization
Tasks 64-65. [Evidence](../agent/validation/finalize-83-fix4/checks.txt).

### D-230: Optional conjugate-gradient approach with plain-gradient certification (2026-10-25)

Task 62's bounded R4.5 diagnostic passed the fixed energy-change and volume
gates and fresh CLI replay. This establishes the energy-change criterion only;
D-165 and the manual's stall warning still preclude an equilibrium claim.
[Diagnostic evidence](../../research/veal-2026/reports/R3.1-cg-diagnostic-result.json).

Add `study.conjugate_gradient`, a boolean defaulting to false and omitted from
default JSON. Supported single-body and merged volume schedules enable the
registered conjugate-gradient operation first and disable it immediately before
the final 40 gradient steps. The final convergence loop, tolerance, iteration
limit and critical-fill certification remain unchanged. Nested components leave
the option's toggles to the merged schedule so their final off operation cannot
be confused with the existing D-165 container reset.

Cylinder and box tank contacts refuse the option under D-165. Film studies also
refuse it. The specialized Zero (vane) generator uses its own seam procedures
instead of the shared solve command, so it explicitly refuses the option rather
than silently ignoring it. Its existing default schedule remains unchanged.
The option itself never certifies a result. Task 65 adds MCP and GUI controls;
Task 66 must establish a qualifying schedule before a campaign uses it.

### D-232: Experimental bounded Hessian interleaving for the spherical gas case (2026-10-26)

Task66's approved conjugate-gradient attempt failed both fixed known-case
relative energy-equivalence gates at 1e-9. Preserve that failure and D-230;
neither its results nor the replacement establish equilibrium.
[Failed attempt](../../research/veal-2026/reports/R3.1-large-convergence-attempt.json).
The user approved the schedule branch and separate product prerequisites for
[the H1 proposal](../agent/2026-10-26-task66-hessian-proposal.md). Scientific
execution still requires the later exact packet approval.

Add the strict boolean `study.hessian_interleave`, default false and omitted
from default JSON. Refuse its combination with `conjugate_gradient` both on
load and direct generation. Support only one active fixed-volume Sphere Gas
feature and one DomedTank Wall with evaluated length exactly zero and both
dome aspects exactly one, no variable offset, no other active features and no
sweep. A Sphere proxy with an explicit cube, box or ring seed is also refused.
These are geometry checks, with no proximity tolerance. Reject films,
Zero vanes, merged bodies and other geometry before emitting a schedule.

The shared generated `fluid_solve` explicitly resets conjugate gradients off
before the unchanged contact/approach/refinement actions. Then append exactly
ten pairs of registered `evolve.go(count=4)` and
`analysis.hessian_seek(maxscale=1)` operations. Reset conjugate gradients off
again immediately before the existing final 40 plain-gradient steps and
unchanged plain-gradient convergence operation. No Hessian step belongs to
certification; its tolerance, limit and evaluator are unchanged. No new engine
command, raw command route, C change or protocol field is needed.

H1's cycle count is a bounded untested hypothesis, not a measured cure for
contact chattering or poor mesh quality. Prerequisite A covers the document,
generator and structural/default-byte checks only. Prerequisite B must add
shared MCP/GUI editing, native integration checks and the release refresh.
Physics qualification, replay and scientific review remain pending. Existing
default generated bytes and all multi-body/default paths must remain exact.

### D-233: Experimental fixed-scale rolling-window certification (2026-10-27)

The H1 transcript audit demonstrates a single-step convergence flag while
large periodic energy dips persist (research discrepancy D-09). The user
selected the window/fixed-scale proposal and instructed continuation after
the concrete product-prerequisite approval question. This authorizes the
product work; a later scientific attempt still needs its exact packet.
[Proposal](../agent/2026-10-27-task66-window-fixed-scale-proposal.md).

Add strict boolean `study.fixed_scale_window`, default false and omitted
when disabled. Support exactly D-232's spherical gas/DomedTank predicate;
refuse H1/CG combinations, films, other geometry and sweeps. Reserve the
`fluid_window_*` and `fluid_relax_converged` parameter names in this mode to
prevent collisions with engine-produced history. Preserve D-230/D-232 and
all existing default JSON and generated bytes.

The generated editable Program uses structured assignments/loops/conditions
and registered actions. It turns conjugate gradients off and resets all
certificate/history state before approach. Approach/refinement is unchanged.
Before final `go 40`, set scale 0.001 and turn optimizing off. Initialize
history with the resulting energy, then keep the latest eleven energies
over plain steps. Only a complete window whose max minus min is at or below
the existing design tolerance can certify. Keep the recorded final step cap;
partial, broken, invalid or cancelled histories cannot pass. A finite-value
guard rejects absolute energy >=1e300, including nonfinite values, rather
than issuing a success flag. No Hessian step belongs to certification.

Publish eleven energy scalars, count, span, steps and certificate as ordinary
engine parameters. F1 backend acceptance verifies the complete history,
recomputed span, final energy, plain solver, exact scale 0.001 and fixed mode.
Missing or contradictory evidence never inherits the old single-step test,
even if a generic flag says success. Without require_convergence, classification
can still proceed, but its convergence fields use this same validator.
No C or protocol change is required.

Keep generator and validator in one prerequisite so no intermediate F1 path
can certify via the legacy test. MR-15 requires shared MCP editing/outline,
catalog and guide in that same card; the next card supplies the visible GUI
control/Undo and real-window checks. New UI needs actual-DPR1/2 screenshot
review, then Task83 refresh. Product tests do not qualify a scientific F1
schedule. The scale and window are bounded hypotheses, not stability or
equilibrium proofs; later known-case/CLI/large-pair gates remain mandatory.

### D-234: Bounded numerical state queries for MCP consumers (2026-10-28)

The Task66 F1 failure exposed a concrete state-publication incompatibility:
both final snapshots contain all34 parameters but only2/6 quantities and0/1
constraints. Source-assistance symbols consume the shared detail budget before
the later numerical lists. Complete-state refusal is correct; no missing
value may be inferred from transcripts, geometry or the generated source.
[Diagnosis and proposal](../agent/2026-10-28-task66-state-detail-proposal.md).
The user then instructed "just finish the mcp product", authorizing this
specific bridge C and additive protocol remedy and dependent product checks.
Research execution remains paused.

Advertise optional capability `state_numerical_details`. An explicit
`query_state` with `detail_profile: "numerical"` returns the same profile
marker on its matched snapshot. It publishes fixed owner state/settings and
bodies, parameters, quantities, constraints and boundaries, omitting optional
display and source-assistance symbol metadata. Default queries retain their
existing selection. Unknown/malformed profiles and combined element/profile
queries are refused recoverably. Framing, syntax/byte limits, exact REAL
strings, generated source bytes and numerical methods remain unchanged.

The numerical profile still declares budget omissions through
`detail_truncated`; consumers retain complete-state refusal. Client adoption
must verify the response identity/profile and source generation/revision,
keep it separate from ordinary GUI state, and preserve conservative fallback
for engines without the capability. This change cannot qualify the failed
F1 runs, which also exceeded their unchanged window tolerance at the cap.
No retrospective gate change or scientific retry is authorized.

Client adoption uses a distinct Engine reply callback tied to the requested
generation/revision, without replacing the normal GUI state cache. A shared
Workspace wrapper verifies profile echo, truncation and numerical list
containers/counts before numerical consumers proceed; older engines retain
their normal query path. MCP `state_get` exposes the optional profile marker
and catalog1.28 records the additive output/provenance behavior. Dynamic action
and source-assistance reads keep the ordinary state path.

Release self-review found that adding every private numerical reply to the
desktop raw event buffer would exhaust its existing retention guard under
repeated reads. Deliver these frames through their dedicated callback without
retaining them as ordinary GUI events. Keep all framing/identity validation
and the existing ordinary-event limits. A native attached stdio regression
first reproduces the unwanted growth, then checks25 repeated reads without
growth, model/history/cache changes or a relaxed limit.

## D-235 - Capillary channels (2026-10-29)

Adopt CC-1 through CC-22 in the
[capillary channels plan](../fluid/archive/2026-10-23-capillary-channels-plan.md#3-decisions)
and its ordered [task cards](../fluid/archive/2026-10-23-capillary-channels-tasks.md).
This decision uses D-235 because D-223 is already assigned to generated author
identities; the plan's requested D-223 number must not replace that decision.

The user's choices are U-1: support stadium and true ellipse at equal aspect
ratio and perimeter, narrowed on 2026-10-29 to solve the ellipse and compare
published stadium traces; U-2: retain thesis slots, unblocked by the user's
2026-10-24 thesis copy (T-6 to T-11 deferred on 2026-10-29); U-3: product
starting shapes cover all six shapes, narrowed for the campaign on 2026-10-29
to drops, plugs and connected/split sleeves; U-4: validate physics and MCP
before user-facing UI; U-5: generic sketch profiles, shapes and studies with
containment warnings; U-6: bounded task cards with exact interfaces.

Collicott's guidance, relayed on 2026-10-29: U-7 uses wetting liquids
(10°-80°); U-8 tests migration to the ends of the major axis; U-9 includes
the split sleeve as two separately conserved end drops; U-10 uses concave-wall
gap energy at reporting constant 1; U-11 establishes and reviews existence
before comparing energy; U-12 solves the true ellipse for every Problem 5 run
and uses Jaron's stadium results only through published comparisons.

The engine remains the numerical authority; classifier and event findings are
advisory. Protocol v1 stays frozen, existing default JSON and template bytes
stay unchanged unless a card explicitly says otherwise, and physics gates
retain fixed tolerances and fresh CLI replay. PDFs and published crops remain
ignored; the research manifest records source hashes and unsettled discrepancies.
No replication result or scientific gate is established by the scaffold.

## D-236 - Visible arc branches in star-shaped prism walls (2026-10-29)

Task 6 found a concrete incompatibility in CC-3's literal sector construction.
A convex fillet's circle need not contain the profile centroid. In the rounded
equilateral triangle with circumradius 2 and fillet radius 0.2, the right
fillet has centre (1.6, 0). Its proposed `r - |x - centre|` is -1.4 at the
valid interior origin and has two zeros on the positive x ray: 1.4 (inside
the tube) and 1.8 (the actual wall). A containment guard using it would expel
valid fluid and the clip mesher would acquire an extra inner interface.

For arc sectors select the visible radial circle intersection. Relative to
the profile centroid, let C be the arc centre, d the unit ray direction and
rho the radial distance. The boundary radius is
`dot(C,d) + sign*sqrt(r^2 - cross(C,d)^2)`, with sign + for a convex/CCW arc
and - for a concave/CW arc; the level set is boundary radius minus rho.
Keep signed-distance line pieces and the same angular sector selection.
Keep geometric outward unit normals on the wall. This preserves the intended
geometry, positive liquid side, free contact movement and wall-field convention.

Roundoff guards use each arc's radial length unit, as established by Task 5's
SI rescaling regression; normalized ellipse expressions use dimensionless EPS.
The centroid/sample star test, spline/elliptical-arc refusal and sharp-corner
warnings remain. A coded `profile_not_star` diagnostic uses the existing
QStringList carrier; it adds no saved design or protocol field.

The real CLI reproducer and corrective radial values are retained with
[Task 6 evidence](../fluid/validation/cc-task-6/checks.txt). Tests must include
the interior origin and former false zero, rather than only points on the
outer wall. Text/value/native checks and the later physics gates remain
required; this decision does not certify a new equilibrium or widen a gate.

## D-237 - Explicit intent for symmetry health warnings (2026-10-31)

Task18 needs to distinguish a physical plane from a half-model symmetry
plane. `Feature.symmetric` centres an extrusion, and construction planes do
not cut the simulation; neither means a symmetry reduction. The existing
Constraint role may declare optional `dims["symmetry_plane"] = "true"` to
mark a Plane constraint as an intended symmetry boundary. The health check
reports `symmetry_hidden_modes` only when that plane meets a liquid seed.
The marker is advisory metadata: it does not create, clip or reflect any
geometry, add an engine command or change the existing constraint semantics.
The author must already provide the reduced model and its constraint.
Absent metadata leaves every existing design and its generated bytes alone.
Tests distinguish an explicitly marked cut from an ordinary constraint plane;
centred extrusions and construction planes must never imply this marker.

## D-238 - Editor workspace replaces Author (2026-11-04)

The form-based Author workspace (vertex, edge, facet and body tables, the
Expression builder, Declarations, Quantities, Model settings, the Program
dock and the Phase 18 Source dock) is replaced by an **Editor** workspace: a
source-first IDE for `.fe` datafiles and `.cmd` scripts. The design, the
interaction contract and the task cards are in
`planning/ide/2026-11-04-fe-ide-plan.md` and `-tasks.md`; this decision
adopts its IDE-1 to IDE-10 by reference.

The user approved mockup v1 (`planning/ide/mockup-v1.html`) on 2026-11-04
with no changes, and chose:

- U-1: QScintilla as the editor component, vendored from source and linked
  statically. Its GPL v3 license is acceptable because the project will be
  open source; as a combined work `evolver-gui.exe` is distributed under the
  GNU General Public License version 3. The engine and CLI are separate
  programs and keep their terms.
- U-2: the Author tables, builders and dialogs are removed completely. The
  Insert ribbon group inserts text snippets only.
- U-3: the approved mockup is the visual contract; a deviation needs the
  user's approval at the next checkpoint.

The engine stays the numerical and execution authority (D-003): the Editor
never evaluates an expression, sends commands only through
`Shell::dispatch`, validates in a disposable engine and shows session values
only while the text matches the applied model. No protocol, bridge or engine
change is made. `gui/authoring/` stays as a library (the fluid generator and
the Editor's importer use it). Design Solve moves from the Program dock to a
widget-free `ProgramRunner`. The 67 verify routes that reference the removed
docks are triaged in `planning/ide/route-triage.csv` (35 port, 19 adjust,
13 retire) and the authoring coverage rows in
`planning/ide/coverage-triage.csv`.

## D-239 - Advertise both regime-map response forms (2026-11-10)

The existence stage of `regime_map_run` returns a job record. Its engine-free
energy stage already returns a synchronous table summary. Advertising only
the strict job schema made the official MCP SDK reject a completed energy
response and terminate the campaign host. Catalog 1.32 uses an object schema
with `anyOf`: the unchanged job schema or a strict summary requiring `folder`,
`points`, `boundaries`, `ranges`, `artifacts` and `winners`. Each alternative
rejects unknown fields. Stage behavior, tables, solver commands, protocol v1
and budgets are unchanged. Validate both actual handler responses through the
official SDK; never disable output validation to resume a campaign.

## D-240 - Supplied seed for a single existence measurement (2026-11-19)

An AR 3 plug loses circumferential resolution under the generated refine and
relax schedule. The research control uses a graph initialization and radial
planes at the contact vertices, with contact height free. MCP catalog 1.33
adds `directions: "seed_only"` to `existence_find`. An optional
`seed_datafile` in this mode supplies the initial mesh for one requested
volume. The caller supplies the matching design for body, wall, scaling and
report metadata. The job checks read policy, freezes the datafile as
`model.fe` and records commands for the fresh CLI replay. It skips the
generated ramp and remeshing and uses the existing relaxation, convergence,
stability and interface events. Ordinary continuation still uses the
generated schedule. The fixed-scale rolling-window schedule requires its
own initialization and is outside this seed route.

## D-243 - Critical-point tools: what kind of point is the surface on? (2026-11-26)

Numbered D-241 on its branch (`claude/project-thread-u74ojf`, commits
3f49ff6b, 2faaaa2f, baa2b04e); renumbered on the merge into `main` because
`engine-2.70` had already taken D-241 for 2.70a display compatibility.

Relaxing until the energy stops changing doesn't say whether the surface is a
minimum, a saddle, a nearly singular point or not critical at all, and the
Hessian alone misleads off a critical point. RESULTS > STABILITY adds Classify
point, Modes, Perturb and Track λ_min; STUDY > MONITOR adds a Convergence
monitor; the regime map can be coloured by point type. The engine and protocol
stay frozen: every tool is engine commands through History, built and parsed
by the pure functions in `gui/criticalpoint.cpp`.

- Classify point takes three Newton steps (`hessian`) from a saved copy and
  measures each in mean edge lengths. A last step of at most 1e-6 certifies a
  critical point; the inertia then gives Minimum, Saddle with its index, or
  Marginal (a zero mode or |λ| within 1e-4). It runs with `linear_metric` and
  `hessian_normal` on by default, so mesh-sliding modes don't count, and puts
  both back as found. One g step on the copy, undone, gives the normal and
  tangential residual (`__velocity`); `__force` omits the volume pressure
  term and is not a residual.
- Every tool that moves the surface saves it in vertex attributes first:
  coordinates and every boundary parameter (`p[1]` to `p[sizeof(p)]`, up to 8).
  The restore sets the parameters, then the coordinates, then runs `recalc`,
  which clears one-sided hits and sets them again from the position. It never
  unsets a constraint: the first version did, and lost the membership
  (FIX-243, revised 2026-12-24). `high_constraint` is a datafile keyword only
  in this build. The restore runs only while `vertex_count` is unchanged;
  autopop and autochop are held off while a displaced copy relaxes.
- `eigenprobe(λ, n)` leaves its eigenvector in the vertex force, but `move`
  follows the velocity, so the vector is copied across. The probe sits just
  below λ: at an exact eigenvalue the shifted Hessian is singular. The step is
  sized from the largest velocity, so the surface moves once.
- Perturb moves ±amplitude along the mode and relaxes each side with plain g
  until one step's relative energy change is below the tolerance. A side that
  falls to lower energy shows a saddle along that mode.
- Evolver 2.30c misreads a `foreach` that follows another `foreach` whose body
  has three assignments, so each `foreach` goes in its own braces. The CLI
  cuts stdin lines at about 198 characters (the GUI bridge doesn't); test long
  commands with `read "file"`.
- In a matched fluid study the rigid-mode pins are fixed and the gap energy
  is off while probing (CC-9, R-5). The gap has no Hessian, so a drop the gap
  holds against a wall can read Not a critical point; the verdict says so.
- The regime map colours by point type from the counts each point already
  records (`Critical::rowType`). The existence stage writes
  `live-points.csv` after each job and removes it once `points.csv` is
  written, and the map reloads it while it runs.
- The Convergence monitor only reads output: the applied engine, seed sweep
  children and regime workers' transcripts. Existence steps print a
  `gui_point` marker and relax with `Critical::monitoredRelax`, one
  `gui_residual_step` line per g step. The generated datafile text is
  unchanged, so no golden fixture was refreshed.
- D-170 is lifted. Re-run on this engine, the bridge (gap 0 and default),
  the catenoid film and the tube give the same counts and Ritz values with
  no `-p`, `-p1` (bit-identical) and `-p2` (about 1e-9 relative); the
  spurious negative bridge mode is gone. D-170 refused any option starting
  with `-p`, the default `-p1` included. Fluid Check stability and the
  channel `stability` tool now run in threaded sessions.
- The Fluid gap probe relaxed with the gap off and then relaxed back with a
  second `g 5`, which left the tube's coordinates moved by up to 1.6e-4 and
  its energy 1.0e-3 lower. It now saves the surface first and puts it back
  (`fluid_restored 1`), falling back to `g 5` only if the vertex count
  changed. Its Ritz values are unchanged.
- Fluid Check stability sends the gap-aware probe whenever the study's gap
  constant is nonzero, with or without candidate pins. It sent the plain
  probe when there were no candidates, which on a gap study stops with
  engine error 1604; the channel tool and the existence stage were already
  gap-aware. D-170 had kept the button off on the default `-p1` engine, so
  the channel route never reached this case.
- The Stability panel decides that the surface changed from the published
  energy and element counts, not from the state revision alone: the shell's
  own element and constraint queries publish a new revision without moving
  anything, and that had marked a fresh verdict stale. It also redraws at
  every command end, the user's included, so its buttons follow the engine
  back to idle. `--verify-critical-point` drives all of it against the real
  engine.

Evidence: `planning/gui/validation/critical-point/checks.txt` and
`planning/gui/validation/critical-point/route/`.

## D-244 - One workspace bar; Evolve panel rail; Design document strip and Apply and open Evolve (2026-11-27)

The window had three workspace switches in three places (a combo in the
Evolve and Editor toolbars, a menu at the left of the Design ribbon), and a
switch could load, import or open a file as a side effect. Evolve's nine
right-hand panels shared one dock-tab bar whose tabs clipped behind scroll
arrows at ordinary widths. Design's tasks shared a row with the workspace
menu and the document name. Applying a design and seeing it in Evolve took
two actions, and nothing tied the second to the load the first started.

Accepted delta to the chrome specification (chrome-spec.md, the shared-switch
and dock-tab portions) and to D-174, D-211 and D-238:

- A fixed workspace bar in the window header, under the native menu bar:
  Evolve, Editor and Design in that order, then the live model's file name
  at the opposite end. The current workspace is text plus a fill. The bar is
  not a toolbar: saved state cannot move, hide or reorder it.
  `Shell::selectWorkspace` is the one entry point, and a switch sends no
  model command: `followWorkspaceFile` is gone. Files move between
  workspaces only through explicit actions.
- Evolve's right-hand docks are chosen from a labelled panel rail
  (Inspector, Evolution, Mesh and Selection, then Model, Display, Advanced
  Analysis, Files and Checkpoints in an independently scrolling list). One
  docked panel is open at a time; the others are parked, so Qt's dock tab
  bars no longer appear in Evolve. Console and History are two selectors on
  the window's bottom edge that stay visible when the drawer is collapsed.
  The docks, their object names and their toggle actions are unchanged; old
  layouts restore their current tab as the open panel.
- Design's ribbon rows are the document strip (name, Saved or Unsaved, Save,
  Undo, Redo, the source binding and Apply and open Evolve) and the task row
  from `Ribbon::build`. D-174's action-backed ribbon and D-211's task/dock
  coupling are kept. Finish sketch stays at the task row's right while a
  sketch is open.
- Disk state and source binding are separate: Saved/Unsaved is the file;
  Not applied/Applied/Changed since apply is the design id and hash carried
  by the live datafile. Evolving the applied model keeps it Applied.
- **Apply and open Evolve** (Design's strip and the Editor's tab row) reuses
  each workspace's Apply route unchanged and shows Evolve only once the load
  it started has produced a new engine generation holding the applied bytes.
  `gui/handoff.*` tracks the request: id, engine instance, generation and
  live load at the click, the user's workspace choice, the validated bytes
  and the History record of the load. Each completion resolves against that
  identity at most once: Applied, Applied but stay (the user chose a
  workspace while it ran), Failed, Cancelled or Superseded (another model was
  loaded). One click submits one load; a stale completion cannot navigate.
  The Study panel's Apply stays for users who stay in Design.
- The Editor's tab row names a different live model and offers Open live
  source; for the live file it reads Applied source, Changed since apply or
  Unsaved, changed since apply. The Editor's ribbon sits directly under the
  header; its groups, shortcuts and Console routing are D-238's.
- Visual pass: 16 px icons for selectors (rail rows, drawer selectors,
  Browser rows, the Editor activity bar), 20 px for the HUD, 22 px for
  ribbon actions in Design and the Editor. Every icon-only control has a
  tooltip and an accessible name, and every focusable selector shows an
  accent focus border. The task row wraps onto further lines at measured tab
  widths instead of showing scroll arrows, and the document strip moves its
  buttons to a second line before Apply would clip. The selected task, a
  changed design name and the Apply outcome are sent to assistive technology
  as announcements (`gui/announce.*`); a refusal is assertive, the rest
  polite. On a window or screen under 650 px tall the Design command row
  is compact (captions hidden) and Evolve's rail rows tighten (its
  secondary list keeps one whole row), so Evolve and Design with the
  Console still fit 911x512, a 1366x768 screen at 150%.

Rejected: making the task row a scrolling QTabBar with arrows (the clipped
Evolve tabs were the reason for this change); a modal "switching workspace
will load X" prompt (a switch should not load anything); keeping a workspace
menu inside Design's ribbon beside the bar (two selectors for one choice).

Evidence: `planning/gui/validation/workspace-redesign/README.md`, with the
control ledger (`--verify-control-ledger`), the navigation and handoff route
(`--verify-workspace-navigation`) and the visual, DPI and keyboard route
(`--verify-workspace-visual`).

## D-245 - Complete live names when detailed symbol rows are truncated (2026-11-28)

The engine publishes omitted identifiers in an optional compact string alongside
the existing detailed rows. This preserves the frame limits and lets the console
find procedures defined by a datafile or a script it reads. Each boundary
replaces the previous vocabulary, including after a reload.

## D-246 - Guided tutorials: declarative lessons, an observing player (2026-11-28)

Lessons teach the real controls. A lesson is versioned JSON
(`format_version` 1) that lists modules. A module is a step or an ordered
group of steps, from the lesson's own library or from another file named
relative to the declaring file. The loader expands every reference into
namespaced step instances. It validates the whole lesson against a fixed
target and event catalog before the lesson starts. Unknown fields, targets,
events, workspaces and placements, missing files and modules, reference cycles
and duplicate instances are errors. Each error names the file, module, step and
field. See `planning/gui/tutorial-preview/tutorial-system-plan.md` (milestone 2)
and `gui/tutorials/README.md`.

- The player observes and never acts. It sends no engine command. A step
  completes on a Continue, a workspace switch, a target activation, or the
  outcome of a command sent through `Shell::dispatch` while that step was
  current (D-031). Each step change advances a token, and pausing voids the
  token, so a late reply cannot complete another step. Console spellings of
  `go 1` and `go n` count as Step and Run.
- Start with a practice model copies the bundled fixture into the learner's
  data folder and opens it through `Shell::openModel`, the File > Open route.
  This is the learner's explicit action, and History records it. A resume keeps
  the practice copy when it is still the live model.
- Targets are catalog ids mapped to production object names. They are never
  free-form widget paths, so a renamed control fails the `--verify-tutorial`
  catalog check and does not silently break a lesson. Targets are resolved
  from what is visible now and outlined by a transparent overlay that takes no
  input. Tags avoid every target, the dock and one another, or collapse to
  their number. The dock lists the same explanations.
- Progress is stored per lesson id with a SHA-256 over every file the lesson
  read. A changed lesson does not resume.
- The Tutorial dock is `workspaceIndependent`. Design and Editor entry and the
  Evolve panel collapse skip it, and a layout restore re-shows it while a
  lesson runs.

Not yet built: the cross-workspace tube lesson (milestone 4) and author tools
(milestone 5). Editor exercises (milestone 3) are D-247.

## D-247 - Guided tutorials: Editor exercises with tracked blanks and a disposable check (2026-11-28)

A step may carry an `exercise`: a fixture template with `{{blank:ID}}` markers,
the blanks' checkers and feedback, and optional engine checks. See
`gui/tutorials/README.md` and milestone 3 of
`planning/gui/tutorial-preview/tutorial-system-plan.md`.

- The practice copy is ordinary source. Instantiation removes every marker, and
  the copy is written to the learner's data folder and opened with
  `EditorWorkspace::openFile`. Answer keys, prompts and feedback stay in the
  lesson. The bundled template is never written.
- Blanks are byte ranges (UTF-8, as Scintilla counts) owned by
  `Tutorial::ExerciseView`, not by the snippet tab walk. Snippet stops end on
  Esc or `$0` and are cleared by the next snippet, but an exercise lives as long
  as its step, so it has its own tracker and indicator (26). An insertion at a
  blank's edge or inside it widens the blank. A deletion that removes the text
  on both sides loses the blank. A lost blank is not restored silently, even by
  Undo: Restore opens a fresh copy under a new name and leaves the learner's
  document as it is. The view changes no text, so typing, paste and Undo are the
  Editor's own.
- Check answer is the learner's explicit operation. Lost, empty and invalid
  blanks are reported first, then wrong answers, earliest in the document
  first. Engine checks then load the learner's current text in
  `Authoring::DisposableValidation`, the Editor's preview process (IDE-5). They
  compare a published state value with an authored target and absolute
  tolerance, so the engine stays the numerical authority (D-003). This uses
  existing protocol v1 fields only. The session engine, its model and History are
  untouched. Outcomes are "correct", "try again" (with the authored feedback or
  the engine's first error) and "could not check" (no engine, a timeout, an
  unpublished or stale value, or an edit during the check).
- A check carries the step token and the document revision. An edit, a pause, a
  step change or Exit cancels it, which stops its engine. After a pass, the step
  completes only on Continue. An edit withdraws a pass that depends on the
  engine, and an edit to a checked blank withdraws a local pass.
- Saved progress adds the blank ranges and a SHA-256 of the document text.
  Resume reattaches them only when the open text matches exactly. Otherwise
  the dock offers a fresh copy.
- F8 and Shift+F8 select the next and previous blank. They are widget
  shortcuts on the practice editor and were unused in the GUI.

Not built in milestone 3: local manual links as a help stage (hints and Show
solution cover progressive help for now), and the Problems-guided repair
activity (milestone 5).

## D-248 - Guided tutorials: the cross-workspace tube lesson (2026-11-29)

Milestone 4 of `planning/gui/tutorial-preview/tutorial-system-plan.md`: the
bundled lesson `tube-first-step` goes Design, Detach, Editor exercise, Apply,
one Evolve Step. See `gui/tutorials/README.md`.

- A lesson may name a `practice.design`. Start copies it into the learner's
  folder and opens it with `Shell::openDesign`, so the unsaved-design prompt is
  the ordinary one. The bundled design is template 17 (elliptic tube with an end
  drop), copied beside the lesson so the folder works offline.
- Feature pins (`feature:NAME`) are answered by the Design view, not by the
  player: a projected triangle centroid of the feature counts only where
  `Fluid::pickDesign` hits the same feature and no widget covers it. So a pin is
  always on something the learner can see, follows the camera and every design
  edit, and is withdrawn (not moved to a guess) when the feature is suppressed,
  hidden or occluded. Engine-element pins (generation, revision, oriented ID)
  are not built; no lesson needs them yet.
- Clicking Detach is not the outcome. `detachDesignStudy` reports the design
  path and the bytes it opened; the step completes only for the practice
  design's path and when the Editor shows exactly those bytes. The bytes are
  saved in the practice folder so the exercise survives a restart.
- The exercise is built from the detached source by `edits` (regex that must
  match once, replacement with markers) instead of a committed copy of the
  generated datafile, which would go stale when the generator changes. A
  source the edits no longer fit is refused with the reason.
- `evolve.appliedPracticeShown` binds the Apply to the request and the
  document: the Apply must begin during the step and while active
  (`handoffBegan`), resolve as Applied, read the last passed practice copy, and
  carry the handoff's SHA-256 of the checked text. Any other outcome, another
  document, a changed copy, or a reply after Pause leaves the step open with the
  reason. `evolve.appliedDocumentShown` gains the same begun-in-this-step rule.
- A catalog target may name the `dock` that builds it only while shown (Study's
  Detach); Show target opens that panel and renders it.

Not built: milestone 5 (prediction, repair and transfer activities,
assisted/independent recap, schema, target catalog view, author guide and
Validate and preview).

## D-249 - Guided tutorials: independent practice and author tools (2026-11-30)

Milestone 5 of `planning/gui/tutorial-preview/tutorial-system-plan.md`. Lesson
files stay `format_version` 1: every new field and event is optional and
additive, and older lessons and saved progress load unchanged. See
`gui/tutorials/README.md`.

- **Predict, run, explain** (`predict`, event `prediction.explained`). The
  player still never acts (D-246): it does not disable Run. A run sent before
  the learner records a prediction simply does not count, and the dock says so.
  The before value is the state snapshot published when the counted command is
  sent, the after value the first snapshot with a newer generation or revision
  (normally before `command_finished`, otherwise the next one is awaited). Both
  are quoted as the engine's strings; the lesson sends no `print` or `recalc`
  (D-003). The direction is decided by the author's absolute `tolerance`. A
  wrong prediction shows the discussion and Predict again, and is counted as a
  retry; the step completes only on Continue after a matching run.
  A run changes the model (one Run of 10 already brings the coarse practice
  cube to equilibrium), so Predict again reopens a fresh practice copy through
  `Shell::openModel`, the learner's explicit operation like Start
  (`"retry": "fresh"`, the default; `"same"` keeps the model, for a refine).
- **Diagnose and repair** is an exercise with `repair` and no blanks. The
  practice copy is the fixture verbatim. Show the problem selects the first row
  of the Editor's own Problems list whose message matches the author's pattern
  and activates it like Enter; there is no second validator. Check repair is the
  exercise engine stage (`Authoring::DisposableValidation`, D-247), passing when
  the engine accepts the text and the optional engine checks hold.
- **Independent challenge** (`challenge`, event `challenge.completed`) lists
  operations observed in order from the learner's successful commands. A
  challenge step may not declare a target, tag or annotations, so nothing is
  outlined; guidance lives in hints. A load restarts the sequence (only a load of
  the lesson's practice copy counts as "fresh"); a listed operation out of order
  resets it with the reason; Step and Run accumulate `iterations`; unrelated
  commands are ignored. Refine is recognised as `Refine`, `'r'`, `r` or
  `refine` (new event `engine.refineSucceeded`).
- **Progressive help and recap.** `manual` names a page of the local `doc/`
  manual (or `../gui/user-guide.html`) and an anchor, resolved through
  `Actions::manualUrl` like the action forms. Its button appears after the
  first hint (at once without hints) and before Show solution, which reads
  Reveal answer on an exercise or prediction step. The session keeps per-step
  help (hints, manual, solution, retries) beside the existing `assisted` list in
  progress records; a record from before this decision restores as "with help".
  The recap classes each step by the strongest help used: independently, with a
  hint, with the manual, with the solution, with the answer revealed.
- **Author tools.** The catalog in `lesson.cpp` (targets, events, and a new
  checker list) and the loader's field lists are the single source: the Author
  catalog view, the shipped `gui/tutorials/tutorial.schema.json` (JSON Schema
  2020-12, generated by `tutorial/schema.cpp`) and the guide's catalog listing
  are generated from them, and the `tutorialSchema` unit suite fails when any
  of them drifts. Validate and preview reuses the loader's diagnostics, adds
  Validate again and a step picker, and starts at any step with the lesson's
  practice fixtures; a preview saves no progress. New catalog targets:
  `evolve.refine`, `editor.problems`.
- **Keyboard.** Ctrl+Alt+T (application shortcut, unused before) moves focus
  into the Tutorial dock, to the next thing to do (a prediction choice, the
  context action, Continue, Check, Start, ...).
- **Exit check.** `--verify-tutorial-author` writes a lesson folder only from
  the guide's marked example blocks, validates it and replays it keyboard-only;
  run it at 100% and with `QT_SCALE_FACTOR=2`. `--verify-tutorial-practice`
  covers the three activities, the recap and the author tools.

- **Milestone-4 fixes.** Show target scrolls a control below the fold of its
  panel's scroll area into view and raises closed or tabbed panels of
  annotation targets; `resolve` prefers an exposed twin. `Engine::~Engine`
  now disconnects its control socket and server and clears its callbacks first:
  valgrind showed the socket's `disconnected()` reaching `Engine::failure()`
  and `DisposableValidation::poll()` on half-destroyed objects whenever a
  running Editor preview was replaced, which corrupted the heap.

Not built: engine-element pins (generation, revision, oriented source ID); no
lesson needs them yet.

## D-250 - Shared datafile opens and Editor preview highlights (2026-11-28)

A successful explicit .fe Open in Evolve, Editor or Design, or a file loaded at
startup, is shared with the other workspaces. The engine confirms the new
generation before the open propagates. Switching pages sends no engine
command (D-244). Open Editor buffers retain their text, and a dirty Design
document requires an explicit discard before it can be replaced. Editor can
open source for repair even if the engine cannot load it.

Use the existing D-238 source binding and element pages to match the source
caret to the published geometry. Highlight every facet made from one source
row, a body's published facets, and the assigned elements of numbered
constraints and boundaries at bind time. Draw source vertex numbers in the
Editor's preview only. The preview stays on the last loaded mesh during
edits, and generation or topology changes retire stale mappings. No protocol
change.

## D-251 - Guided tutorials: the overlay coach and practice activities (2026-12-02)

Approved by the user on 2026-12-02: `planning/gui/tutorial-preview/overlay-coach-plan.md`,
its mockup `overlay-coach-mockup.html` and the cards in `overlay-coach-tasks.md`
(milestones 6-9 of the tutorial system).

- **Coach by default.** Lessons are presented in a floating card beside the
  step's target, with a ring and a dimming scrim, one coach per top-level
  window. The Tutorial dock stays as an optional Lesson panel
  (`tutorials/presentation` = `coach` or `panel`) that shows the same session.
- **The learner switches workspace.** When a step is in another workspace the
  card rings that workspace's button and offers Go to; the lesson never
  switches by itself except as the documented result of a learner action
  (Detach, Apply and open Evolve). This keeps D-246: the player never acts.
- **Activities.** Lesson format version 2 adds `kind`, tours (`stops`), quizzes
  (single, multi, numeric, hotspot), choice and card blanks, and try it
  yourself (`try`, criteria over published values, Design document values and
  outcome events, with named `checkpoints` for Retry). Version 1 lessons and
  progress records keep loading; their kind is inferred.
- **Numbers.** Try-it criteria read published protocol v1 values only.
  Derived values are display arithmetic (`+ - * / ^ sqrt`) on them; the engine
  stays the numerical authority (D-003). A value not current is "could not
  check". Retry reopens a fresh checkpoint copy through the host's open route
  on the learner's click; Show me may type into the console input but never
  sends.
- **Problem 5 lesson.** The worked lesson uses the bundled template 17 copy
  for Design and a copy of the submitted AR 1.5, 40° end-drop datafile (team
  header removed) for Editor and Evolve, because the generated source has no
  `report`, `vstar` or `Lref`. The generator and template hashes stay
  unchanged. The reference E* is 0.2935 (Problem 5 report) until the fresh CLI
  replay of Task 16 replaces it.

Built (2026-12-03, milestones 6-8; Tasks 2-15, checked in a Linux container
only, Windows gates open): `tutorial/coachplace`, `coach`, `card`,
`playercard`, `lessonmap`, `activity`, `quizview`, `tryview` and
`designvalue`, with the route `--verify-tutorial-coach`. Deviations from the
plan:

- The panel toggle is Window > Tutorial panel, beside the other panel toggles
  (the plan said View).
- `evolve.inspector:KEY` resolves by the Inspector's existing row keys rather
  than new `inspectorRow_` names, so `shell.cpp` is unchanged.
- `design.valueChanged` carries no name.
- The per-workspace recap is its own line, so the milestone 5 recap lines are
  unchanged.
- Show me counts as help ("with help").
- Criteria also take `below`/`above` bounds and a try-level `wrong` keyed by
  label.
- The scrim is the palette's Shadow hue taken to near black, because the theme
  sets Shadow to a light bevel grey.

Milestone 9 (the Problem 5 lesson, Tasks 16-18) waits for the submitted
datafile.

## D-252 - Interface motion and feedback (2026-12-04)

Implements `planning/gui/motion-preview/motion-plan.md` (written as D-251,
renumbered because D-251 is the overlay coach) and its mockup
`motion-design.html`, phases 1-5, on `feat/tutorial-coach`.

- **One vocabulary.** `gui/motion.h` owns the modes (Full, Reduced, Off), the
  tokens (Fast 120, Standard 200, Emphasis 280, Camera 250, Flash 700 ms; exits
  x0.7; 8 px slides), the cubic curves and `Motion::animate`, one retargetable
  animation per object and channel. A retarget starts from the running value;
  an animation is anchored to the wall clock from the request, so a blocked
  first frame does not push its end back. Reduced turns movement into fades of
  at most 120 ms and stops loops; Off is instant and ends in the same geometry
  (checked by `--verify-motion`).
- **Setting.** Preferences > Appearance > Interface motion: System default,
  Full, Reduced, Off (`appearance/motion`). System default is Off when Windows
  reports SPI_GETCLIENTAREAANIMATION false. `EVOLVER_MOTION_SCALE` (0-20)
  scales durations for testing.
- **Verification.** Every `--verify-*` route and `--author-fluid-templates`
  locks motion Off and disables the feedback overlays, so earlier pixel probes,
  ledgers and timing gates see the D-244 window; the camera keeps its 250 ms
  tween there because navigation checks assert it. `--verify-motion` alone
  switches to Full.
- **Marks at rest are the style sheet's.** Selection indicators (workspace
  pill, rail edge, drawer line, task underline) are separate widgets visible
  only while they travel; meanwhile property `motionTransit` hides the
  target's own mark. Crossfades grab the outgoing pixels into an overlay
  (QWidget::grab includes the GL viewport), swap at once and fade the overlay.
  No opacity effect is set on live content or on the QOpenGLWidget.
- **Numbers are never animated** (D-003). Published values switch to the exact
  text and then flash; the SolverPlot head pulses once per new sample. Stop
  shows "Stop (k/n)" only from published solver counts; protocol v1 publishes
  none, so it stays "Stop" until an optional additive field exists.
- **Feedback.** Busy line (300 ms delay, 400 ms minimum), notices replacing
  every `statusBar()->showMessage` call outside verify routes (status text is
  kept; Announce::say; history of 20), the command error banner, the console
  new-lines pill and Ctrl+End, skeleton rows for explicit reads after 150 ms,
  state-chip crossfades, History tile entry and error pulse, and Evolve's
  remembered panel and drawer pane.
- **Polish.** MotionStyle, a QProxyStyle over Fusion, fades the bar, rail and
  drawer hover fills; only those three `:hover` backgrounds left the style
  sheet. Dialogs fade in and return focus; a field a form problem names gets
  an error ring and accessible description; tooltips wake after 500 ms with a
  1 s hover-intent window; double-clicking a splitter handle or the Evolve
  panel or drawer separator restores the default size; views scroll per pixel
  except in Off.
- **Locked controls (2026-12-30).** A control enabled or disabled while the
  engine runs changes state at once; MotionStyle paints its previous look for
  300 ms (the busy line's delay), then fades (Fast). `isEnabled`, input and
  accessibility are never delayed. Other enabled changes show at once.
- **Unchanged.** Protocol v1, ActionSpec, the History record, action IDs and
  `Shell::dispatch`, which is never delayed by a transition. No new dependency.

## D-253 - Button roles (2026-12-04)

Approved by the user on 2026-12-04: every button outside the Design ribbon
takes the ribbon's visual language. Buttons are flat until touched, led by an
icon, and tinted with the selected fill when on, never bevelled. They are
grouped under small uppercase captions. A surface has one filled action, and a
1.5 px accent ring shows after keyboard use.

- **Reference surfaces stay as they were.** These are the Design ribbon tool
  buttons and task tabs (`ribbon.cpp`), the workspace bar, the Evolve panel rail
  and the Console/History drawer, the viewport HUD, and the Editor's activity
  bar and ribbon. The one exception is the strip's Apply and open Evolve
  button, the `primaryAction` alias. Its white-on-accent ink was 2.9:1 in Dark;
  it now uses the primary ink (`readableOn(accent)`) at the same size.
- **Six roles, set only through a dynamic property.** `Theme::setRole(button,
  role, icon)` sets `role` = `primary`, `command`, `apply`, `segment`,
  `caution` or `help`, and the app style sheet built in `Theme::apply` draws
  them. No widget class or objectName changes, because the verify routes find
  buttons by class. Inline button style sheets that fought the roles were
  removed; chips use a `tone` property. `primaryAction` stays as an alias of
  `primary`. `styleButtonBox` maps Accept, Yes and Apply to primary,
  Destructive to caution and Help to help, and anything else to command, and
  keeps only the first primary. It drops the platform's stock icons, which are
  not Lucide and are not spaced.
- **Apply is a suffix.** `bindApply`/`fusedRow` fuse an apply button to its
  field. It shows a check icon when idle and reads "Apply" while the field
  differs from the engine's published value (`setPublished`).
- **Contrast.** `cautionText` (#ff7b72 Dark, #b3261e Light) is new, because
  `error` is only 4.3:1 as text on the Dark panel. The Light warning tone is
  drawn 25% toward the text colour (Light `warning` is 3.9:1 on the window).
  The pressed caution tint is 16%, not 20%. `Theme::roleTextPairs` lists every
  enabled text state; a unit suite and the visual-styles route hold each to
  4.5:1 with `Theme::contrast`. Disabled states are exempt.
- **Spacing is carried by the icon pixmap.** Qt's style-sheet buttons have no
  icon-spacing property. They reserve 4 px after the icon but draw the label
  about 2 px after it, or flush when the icon trails, and right-to-left buttons
  mirror QSS padding. Role icons are therefore padded on the label side: 4 px
  for a leading icon, 5 px for a trailing push button, 2 px for a left-aligned
  list row. The QSS padding takes out the measured offsets, so the result shows
  10 px on the icon side, 6 px to the label and 12 px on the label side.
  Trailing icons (Continue, Next) use `setLayoutDirection(Qt::RightToLeft)`. A
  tool button showing its default action gets the padded icon back after each
  change of the action.
- **Panels keep their widths.** Icon-led buttons are about 26 px wider than
  Fusion's bare ones, which made Evolve panels scroll sideways at 300 px
  (VF-24). `Responsive::fitCaption` now wraps role-button captions using the
  real overhead (size hint less text) instead of Fusion's button margin.
  Evolution's commands keep their published value as a form row, so `tame` can
  stack the value under the command, and the Manual button sits on its own line
  as the old link did. Mesh thresholds use the apply suffix. The Analysis
  operations grid has two columns. The Files and Editor Inspector button rows
  wrap, and so do the Editor's Problems filter groups and Search scope
  segments, so they do not set the Editor's minimum width (QA-008).
  Tool-button segments use 6 px padding, because QToolButton adds its own 3 px
  a side, and role tool buttons are capped at the 28 px row height. Role
  buttons in the status bar (camera Commit, Design checks) drop the minimum
  height and vertical padding. QStatusBar sizes itself from hidden permanent
  widgets too, so a full-height button there grew the bar in every workspace.
- **The focus ring is painted, not QSS.** QSS border widths are integers, and
  `:focus` cannot tell keyboard focus from mouse focus. `FocusRing` paints the
  1.5 px ring for role buttons after keyboard navigation: accent, or the text
  colour on primary.
- **Check.** `--verify-visual-styles` asserts in both schemes, in Evolve (each
  rail panel and every Stability tab), the show_expr dialog, the tutorial
  player, Editor (with the find bar) and each Design dock:
  - (a) every visible QPushButton outside the reference surfaces has a role;
  - (b) contrast;
  - (c) at most one primary per dock or window;
  - (d) icon and label 3-8 px apart (icon box to label ink) and centred within
    2 px;
  - (e) the Design ribbon pixel-identical to a capture from the pre-change
    build, outside the alias button's ink. Baselines are per platform and scale
    in `validation/button-roles/baseline/<platform>/`; a platform without one
    fails. Since 2026-12-24 the Windows captures show the ribbon after D-259, at
    100, 150 and 200 % (FIX-097). The user allows replacing a capture that an
    accepted change made stale.

## D-254 - Evolve toolbar row in button roles (2026-12-05)

Approved by the user on 2026-12-05 from a before/after mockup. The Workflow
and Workspace toolbars were the last Evolve buttons outside D-253: bare Fusion
glyphs, no grouping, housekeeping ahead of the model's work, and icons shared
with other controls (Reset layout's `layout-dashboard` is the Editor's Format;
Refine's `grid-2x2` is a HUD toggle and Design's mesh preview).

- **One row, work first.** Workflow is inserted before Workspace in the top
  area; Workspace starts with an expanding spacer, so its actions sit at the
  right edge. Both toolbars keep their object names, actions, shortcuts and
  Window-menu entries; an unknown Workspace action is kept at the end.
- **Roles.** `Theme::setToolbarRole` styles a toolbar's own QToolButton in a
  D-253 role, labelled or icon-only, and puts the role icon back after each
  change of the default action. Run is primary; Step and Refine are labelled
  commands; Stop is an icon command; Force terminate and Restart engine are
  caution; Open, Save and the Window and Engine groups are quiet help icons.
  Toolbar separators are the ribbon's 1 px group rule. `refreshRoleIcon` no
  longer pads the icon of an icon-only tool button whose action has text.
- **Search actions is a field.** A `help` QPushButton (`actionSearchField`,
  `listRow` for left alignment) triggers `actionSearchAction` and shows its
  shortcut in a chip.
- **Distinct icons.** Reset layout `panels-right-bottom` (the Evolve rail and
  drawer), Startup options `server-cog`, Refine `ev-mesh`. Both Lucide icons
  come from the pinned 0.468.0 tarball.
- **Check.** Not yet run: no Qt kit in the authoring container. Needs
  `--verify-visual-styles`, `--verify-workspace-visual`, `--verify-layout`
  and `--verify-design-layout` on the Windows kit.

## D-255 - Tutorial checks follow values and visible targets (2026-12-05)

- A click anywhere inside a dashed Editor text slot places the caret at the
  slot's insertion point. Check answer remains available while the practice
  copy is in front and the step's highlighted blank is out of view (D-247).
- A numeric Design criterion may read `design:parameterValues.NAME` through
  the same evaluator as the Design workspace. `design:parameters.NAME` still
  reads the expression as typed for text criteria. The Problem 5 setup uses
  numeric criteria because the Design workspace accepts equivalent expressions.
- The Problem 5 Editor exercise checks the contact angle, length scale and
  target V* in the disposable engine. The document and its tracked slots stay
  compatible with saved progress from the previous bundled version.
- Show target scrolls the Inspector row into view (D-251). A viewport hotspot
  uses the nearest edge with a defined region within six logical pixels, so a
  closer interior mesh edge cannot hide a contact line.

## D-256 - Design Apply uses the startup file prompt (2026-12-05)

- Design Apply and Apply and open Evolve accept the file-name prompt as
  well as an idle live engine. Both load through `openModel` and record the
  submission in History (D-244).
- Check engine availability before validation and again before writing the
  datafile. A busy engine or a prompt requiring another kind of answer
  requires a new click after the current operation finishes.
- A failed Apply reports the failing step. Study uses generator repair
  hints and the disposable engine's source diagnostics. Save and Apply show
  the destination and the reason when a file write fails.

## D-257 - Engine preconditions for the Hessian family are published (2026-12-06)

- The UI sweep found 24 actions enabled on a freshly loaded `fe/cube.fe`
  that the engine then refused: the Hessian family (ERROR 1606, pressures
  not set before the first iteration), hessian_special_normal on (3835),
  hessian_diff (3902) and reorder_storage (2188).
- The engine publishes its own tests as optional additive fields:
  `second_order.pressures_valid`, `.finite_difference_allowed`,
  `.special_normal_vector_set`, and the capability `reorder_storage` with a
  reason. Each field copies the condition from the engine source; the GUI
  does not reimplement it.
- `Actions::availability` disables the affected actions with a reason that
  names the next step. A field that an older engine does not publish leaves
  the action enabled, as before.
- The user approved this protocol addition on 2026-12-06. No physics,
  tolerance or required protocol field changes.

## D-258 - Live agent assist: chat, highlights, interface control and control help (2026-12-06)

Approved by the user on 2026-12-06: `planning/gui/archive/agent-assist/plan.md`, its
mockup `mockup.html`, the cards in `tasks.md` and the prompts in
`prompts.md`.

- **Chat.** A Chat tab in the Agent dock. The attached agent receives
  messages through the `chat_wait` long-poll tool (plus a push notification
  where the client supports one) and answers with `chat_reply`. The GUI
  never calls a model API itself.
- **Pointing.** An agent overlay reuses the tutorial coach's rings, numbered
  tags and placement with its own colour and no scrim. Targets are catalog
  ids, never widget paths or screen coordinates. The Editor gets agent
  range marks.
- **Driving.** Consent levels Explain, Ask each change (default) and Edit
  this session, set in Preferences > Automation and the Agent dock and
  persisted with the automation preferences. Changes run through
  `QAction`s, Design commands in one undo macro, or `Shell::dispatch`, with
  an in-window ghost pointer. No OS input is synthesized. The agent may
  switch workspace while driving an approved plan.
- **Tutorials.** The agent can read lesson state and hint, and its help
  marks a step "with help". It cannot complete a step, press Continue or
  Check answer (D-246 holds).
- **Control help.** `gui/help/controls.json` gives every control a long
  entry (what, how, when, inputs, command, related, sources). Hover shows the
  control's name. Holding the right mouse button for 0.8 s fills a blue ring
  and opens the entry. F1 and Help on this control also open it, and the agent
  reads it with `ui_describe`. Text comes
  from Brakke's manual, the source code and the Collicott notes, and each
  entry lists its sources.
- **Fix ledger.** A tool, control or feature found non-functional or
  unusable is recorded in `planning/gui/fix-ledger.md` (or the data folder
  outside a checkout) with `issue_record` or Report broken, for a later
  session. The chat's session summary lists the session's entries under
  "Recorded for fixing".
- **MCP.** Server instructions are rewritten for 2.70a and the assist
  tools; the existing research sentence stays verbatim. Server 0.2.0,
  catalog 1.44.0, additive tools only. A drift test ties instructions,
  `tools.csv` and guides together. Protocol v1 is unchanged.

Built (Tasks 1-25, 2026-12-10). Open gaps: FIX-026 and FIX-027 (consent).

## D-259 - CAD import into Design: reference bodies, face conversion and design booleans (2026-12-06)

Number note: two branches each took D-259. This entry (CAD import, branch
`claude/wizardly-edison-7uvaz8`) and the next one (running pill progress
ring) both keep it, because source comments, validation folders and commits
already cite it. Name the topic with the number when citing either one.

Approved by the user on 2026-12-06 with the recommended option for each
open question: `planning/gui/archive/cad-import/plan.md`, its mockup `mockup.html`,
the cards in `tasks.md` and the prompts in `prompts.md`.

- **Reference bodies.** Insert > Import CAD reads STL, OBJ, PLY and DXF
  with built-in readers and STEP and IGES through the optional
  `evolver-cadimport` helper (OCCT 7.8.1, own process, never linked into
  the GUI). The part is a display-only `references` record: never
  evaluated, checked, generated or applied. The source is linked by path
  and SHA-256; tessellation and recognised faces are cached in a CBOR
  `.evref` file beside the design.
- **Exact walls only.** Faces are fitted to plane, cylinder, cone, sphere
  or torus and converted to a new `Patch` feature that uses the existing
  `Surface` types, so converted walls write the same constraints as
  hand-made ones. Freeform faces are ignored, fitted by hand or converted
  through a section; a level-set fit is a later research item.
- **Design tools added.** Section to sketch with curve fitting, Project
  imported edges, plane and axis from a face, Extrude and Revolve
  Operation (New, Join, Cut, Intersect) with Up to face, Up to next and
  Two sides extents, hole rim roles (Seal, Pinned edge, Bore as wall),
  Convert body (Revolve or Extrude Tube wall from an extracted profile),
  Deviation check, Combine, Split, Pattern and Mirror, Shell and offset,
  Re-import with per-value review.
- **Format and protocol.** Design format version 1 with additive keys
  written only when non-default. Protocol v1 and the engine are unchanged.
- **Gates.** G-CAD1 (converted walls match template walls), G-CAD2
  (pinned meniscus over a circular hole matches the spherical-cap volume),
  G-CAD3 (vessel converted to one Revolve wall within 0.1 % volume).

Built 2026-12-08 (Tasks 1-30, Phase W); merged into main 2026-12-09.

## D-259 - Running pill progress ring and run details (2026-12-07)

Approved by the user on 2026-12-07 from the mockup at
https://claude.ai/artifact/6xbGRxEaYFwbXF8rpAA86y ("build and implement it").

- **Engine.** `evaltree.c` reports each counted repeat (`g 500`,
  `{ g 10; r } 5`) to `bridge_repeat` as it begins, completes a pass and ends,
  keyed by the address of the loop's done counter on the evaluation stack.
  The nest is bookkeeping only; CLI builds compile the hook away. A loop left
  by an error or a break drops out when a later loop begins at or below its
  key, and `command_started` resets the nest.
- **Protocol.** Provisional `geometry_begin` payloads (D-204) carry an optional
  `progress` object: `energy` and `scale` (the globals iterate() last stored,
  the numbers its console line prints) and, inside a counted repeat, `loop`
  (ordinal of the execution's outermost counted repeat), `done`, `count`
  (outermost loop), `depth` and `fraction` (completed share of the whole
  nest). All decimal strings. No message family, required field or encoding
  changed, so protocol v1 stands. A new family was not an option: v1 rejects
  unknown families. Progress therefore needs autodisplay; with it off the
  engine sends no live frames and the pill says so.
- **GUI.** `Engine::liveProgress` keeps the newest object of the running
  execution and clears at `command_started` and `command_finished`.
  `tutorial/runprogress.cpp` (unit-tested) times the published fraction on
  the GUI clock: rate over the last 10 s once it spans 1 s, time left in the
  current counted repeat. The running pill draws a green stroke clockwise
  from the top centre of its border in proportion to `fraction`, shows the
  percent, and expands upward (arrow or click on its text) into the estimate,
  clock time, done/count and rate, the command, live energy and scale with
  their trend, and a note that final numbers come at the boundary.
- **Outside lessons** (same day, user request): the shell shows the same
  pill (`runPill`, shellfeedback.cpp) for any command still running after
  600 ms, with Stop as the ordinary stopAction, unless a lesson shows its own
  (`Player::showsOwnPill`). Like the other feedback overlays it is off in
  verify routes; `--verify-live-geometry` turns overlays on to check it.
- **Not built from the mockup.** Named script stages: the engine does not
  know a procedure's later commands in advance, so a script with several
  counted repeats shows the current loop's number and estimate only.
- **Unchanged.** The state route remains the authority; Stop is the ordinary
  Stop; the D-252 "Stop (k/n)" label still waits for solver count keys in the
  state snapshot.

## D-260 - Workflow transitions run on notifications; presentation is keyed (2026-12-09)

Latency audit section 2. Counts in `ide-binding-latency` showed the 100 ms
`workflowRefresh` timer doing all of `updateWorkflow` 45-46 times per five idle
seconds (79-89 ms of GUI time), with Files rendered twice per tick, the
checkpoint store listed every tick, and, in the Editor, 900 Editor ribbon
tool-tip writes per five idle seconds. Each `setToolTip` sends ToolTipChange
and restyles the button even when the text is unchanged. During a shared
Project 5 Open, four refresh passes rewrote the same 19 ribbon tool tips
(`openChosenFile` directly twice, and through `dispatch` and the engine status
callback once each), about 500 writes and 120 ms of `refreshStatus`.

- **Transitions.** `Shell::updateWorkflow` runs only the ordered transitions:
  the Editor's pending Apply and queued commands, held Stop, prompt plans,
  workspace load, recovery scan, checkpoint, restore, autosave, crash
  detection and program runs. Every engine notification that can change
  them calls it (submit, status, command finished, state, prompts, Stop).
  `Engine::executionStarted` is a new client hook on `command_started`, which
  publishes no status text; protocol v1 and the engine are unchanged.
- **Wakeups.** The 100 ms poll is gone. A single-shot `workflowRefresh` timer
  is armed only while something waits on time: a held Stop, a prompt plan, a
  workspace load, a checkpoint or restore (deadline), a program run, engine
  startup and the first recovery scan (100 ms); the next autosave (its due
  time); the exposed Checkpoints panel (500 ms, to notice external store
  changes). An idle window does nothing.
- **Presentation.** `presentWorkflow` renders the status label, dot, progress,
  model actions, Stop/Force, placeholder, design status and feedback only when
  `workflowInputs` changed. Files renders once per changed `filesInputs`; a
  hidden Files dock is marked stale and renders when exposed. Checkpoints
  renders when `checkpointInputs` change or while exposed. Direct calls to
  `renderFiles`/`renderCheckpoints` from transitions still render at once.
  Dock tab restyling runs on dock layout signals, not on every refresh.
- **Editor.** `EditorWorkspace::sessionChanged` always runs the transitions
  and presents (live relation, breakpoints, hints, Inspector, status, ribbon)
  once per changed `sessionInputs`, and only while shown; a hidden Editor
  presents on `showEvent`. Ribbon, Apply-and-open, agent dock, checkpoint and
  design status tool tips are written only when their text changes. One
  status pass computes the caret's run state once.
- **Unchanged.** D-149 control identities and D-154 availability reuse stand.
  History, diagnostics, solver samples, tutorial outcomes and the Editor's
  pending Apply still receive every notification while their panels are
  hidden. Draft text, selection, focus and scroll are not touched by the
  keying, because nothing is rebuilt when the inputs are equal.
- **Audit section 3, first row.** `beginEditorBinding` reuses the Editor
  worker's `FeIndex` (`EditorWorkspace::indexOfBytes`) when the document at
  the loaded path is a datafile whose current text hashes to the loaded
  bytes' SHA-256. Otherwise it decodes and indexes as before.

`refreshprobe.h` keeps call counts and inclusive time for these functions.
The probes count only; `ide-binding-latency` reports them for the Open, two
idle and one typed-command window. Evidence:
`planning/gui/validation/latency-section2/checks.txt`.

## D-261 - Styler line-state checkpoints and a two-part index delivery (2026-12-09)

Latency audit section 3, rows 2 and 4, for the synchronous Open and the index
arrival. Counts first: during a shared Project 5 Open, `FeStyler::stateBefore`
lexed from line 0 ten times (73,820 lines, 66 ms) because unstyled lines had
no stored state. The first paint styled to EOF, because an unstyled line never
matched its stored state, so styling never stopped. On arrival, `showIndex`
restyled the whole document and rebuilt the outline on the GUI thread (34 ms).

- **Lexer state.** `FeStyler` keeps each line's packed end state (and whether
  the line starts a section) in a table correct for a leading run of lines.
  `FeEditor` connects `SCN_MODIFIED` first and truncates the run at the first
  changed line on every insert or delete; a view given another document
  (split view) starts again. `stateBefore`, `lexedLine` and `styleText` lex
  forward from the end of the run, so a text is lexed from line 0 at most once
  and an edit relexes from its first changed line. `styleText` styles only the
  requested lines. It no longer stores `SCI_SETLINESTATE` or continues until a
  stored state matches: Scintilla restyles lines past its end-styled mark when
  they are needed. Between an edit and the next paint, `stateBefore` now
  returns states of the new text (before, lines past the edit could be stale).
- **Large files (IDE-9).** `foldElementSections` reads the element section
  starts from the table its `SCI_COLOURISE` pass filled, with no second lex.
  The initial folded view is unchanged.
- **Equivalence.** Styles, fold levels and states per line are byte-identical
  before and after on mound.fe, the Project 5 plug and the 50k fixture, fresh
  and after edits, undo, redo and a second view (114,936 rows).
- **Index delivery.** One build runs per document; a request during a build is
  queued once and starts with the text as it is when the build ends. The
  worker posts the `FeIndex` and lint first, then an `IndexView` (semantic
  spans, fold summaries, outline tree) of the same revision. A view is applied
  only to the index of its revision. Until it arrives, the previous spans,
  summaries and outline stay. `FeStyler::applySemantic` restyles only the
  styled lines whose spans changed. The outline keeps its rows when tree and
  scheme are unchanged. Run lines stay on the GUI thread (0.1 ms with the
  checkpoints). Superseded results are dropped as before. Closing a document
  during a build is safe, because the result is addressed by a `QPointer` to
  its editor. Workspace destruction still waits for running builds.
- **Binding.** `Shell::syncEditorDatafile` does not start the binding while
  `EditorWorkspace::indexPending` reports that the worker is indexing the open
  datafile whose text hashes to the loaded bytes. `indexSettled`, called when
  an index is accepted or a build ends, retries. `indexOfBytes` is unchanged.
  Without this, the faster Open let the engine finish first and the binding
  indexed the file again on the GUI thread (71-76 ms).
- **Unchanged.** D-260 transitions and keyed presentation; protocol v1; `src/`;
  IDE-8 bytes (the text path is untouched).

Results: Open return 103-121 to 53-55 ms, first paint 120-136 to 69-74 ms,
no interval over 100 ms (was one per run), heartbeat max 56-62 ms. Idle
windows unchanged. Large-file open 176 to 151 ms. Still open: completion
builds a full index on the GUI thread when a large file has none (240 ms per
letter), the minimap lexes the whole document on tab activation, and the
outline rows cost 14-17 ms on arrival. Evidence:
`planning/gui/validation/latency-section3/checks.txt`.

## D-262 - Publish Where am I support from the 2.70a bridge (2026-12-09)

The 2.70a evaluator checks for missing stack entries and return nodes
when it prints a breakpoint stack. The bridge now publishes the existing
`whereami` capability as true. The Editor sends the command through the
ordinary Debug prompt reply and waits at that prompt for the next user
action. Earlier engines can continue to publish false with their own reason.
The regression route compares the Editor button, a second real engine and
a fresh CLI. The protocol uses the existing optional capability and the
existing prompt contract.

## D-262 - One-row menu header, dock-title drawer selectors and the Inspector energy trace (2026-12-10)

Number note: two branches each took D-262. The previous entry (Where am I,
published from the bridge) and this one (visual overhaul) both keep it,
because source comments, validation folders and commits already cite it.
Name the topic with the number when citing either one.

The approved visual overhaul
([plan](archive/ui-polish-preview/implementation-plan.md), reference
`ui-polish-preview/evolver-approval.html`) with the final review's two
corrections: native icons stay visible, and the Console has no permanent
help row. Presentation only; `src/`, the engine, protocol v1, the dispatcher
and the project format are unchanged.

- **Header.** The workspace bar moves into the `QMenuBar`'s left corner after
  the application icon; Agent and Search actions take the right corner. The
  menus are the same `QMenu` objects in the same order (File, Model, Evolve,
  Mesh, View, Analysis, Scripts, Window, Help, Design, Preferences, then Edit
  once Design has opened). `MenuBarFit` measures the row from font metrics and
  shrinks Search to its icon first; past that, QMenuBar's own extension
  button holds the trailing menus. The live model's name moves to Evolve's
  action row, and the engine and lesson chips to the status bar. The chip's
  own dot is hidden there, because `engineStateDot` already marks the state.
  This replaces D-244's separate workspace row; D-244's rule that no saved
  dock or toolbar state can move the selector still holds, since the corner
  widget belongs to the menu bar.
- **Type and numbers.** Segoe UI with tabular digits on Windows, set once in
  `main.cpp`. Numeric labels and table cells are right-aligned;
  `Responsive::alignNumericInput` right-aligns a field only while it holds a
  literal, because the same fields accept expressions. The Editor's
  monospace font is unchanged.
- **Drawer and panels.** The Console and History selectors and the drawer
  collapse control move from the `evolveDrawer` strip into the title of the
  open drawer dock (`DockTitle::setLeadingWidget`). The widgets are moved,
  not rebuilt, so drafts, transcript, scroll and selection survive a switch.
  The open panel's title gets a collapse control; the Model tree gets a local
  collapse and reopen control (also Window > Collapse model tree). Float,
  Dock back and Close keep their own meaning. The Model tree's Value column
  prefers 122 px (or a width the user drags), capped at one third of the
  tree viewport to leave room for the names.
- **Console hint.** The idle shortcut sentence is gone. The hint label shows
  only contextual text (completion, lint, description) and is hidden when
  empty. The same guidance is the input's tooltip and accessible description,
  and Help > Console tips and `help console` are unchanged.
- **Console Run result.** A successful toolbar Run at READY_MAIN shows its
  command, exact published area, energy and scale, and completion boundary.
  Full command output reveals the same transcript widget. A reader with a
  selection or scrolled back stays in the transcript. New output brings it
  forward. The summary does not infer an iteration count from the command.
- **Energy trace** (`gui/energytrace.*`). Samples come only from published
  `READY_MAIN` states: exact `total_energy` strings, keyed by state revision;
  duplicate or older revisions are dropped; a new state generation clears the
  trace; a change in `counts` marks a segment break. The axis is "Published
  boundary samples", not iterations: `liveProgress` frames are not plotted,
  because the plan forbids assuming a frame per iteration and provisional
  points would need their own identity. 128 samples are kept (the baseline
  and the newest 127). Plotting uses a scaled double; labels keep the exact
  string.

Discrepancies from the mockup, accepted: the trace is per published sample
(one point per completed command), not a per-iteration curve; captures use
the live default camera instead of an isometric override. Gate: `--verify-visual-overhaul` (route
`visual-overhaul`), plus the extended `--verify-console`. Evidence:
`planning/gui/validation/visual-overhaul/checks.txt`.

## D-263 - Isolated MCP test profiles (2026-12-11)

`--test-mode DIR` starts a marked desktop test profile. A new profile
starts in an empty directory. The profile contains automation settings in
`settings.ini`, Qt component preferences, a writable MCP workspace, a ledger,
checkpoints and a private automation discovery directory. The application
continues to use the shared dispatcher and engine. The title and status bar
identify the session as test mode.

Test clients use the existing authenticated, local automation socket.
The test profile grants attachment without a dialog, sets Agent may to Edit
and records `test-mode` as the gate's decision reason. Test-mode admission
checks `design_edit`, `action_run` and `engine_command` through the same
gate used by `ui_act`. FIX-027 remains open for normal sessions.

The tester runs one workflow card per session and records defects for a
separate fixer. Qt input targets Evolver widgets. Verification uses native
windows and leaves desktop input ownership with the user.

## D-264 - Unattended input in isolated test profiles (2026-12-11)

`--test-unattended` is a launch-only option for D-263 test profiles.
The existing real widget-event path uses Qt hit testing inside the target
window. It checks the application's modal window and popup before dispatch
and when the queued input runs. An unrelated popup, such as a file
picker's filename completer, closes first, as a desktop click outside it
would. Qt file pickers expose real widgets to
inventory and capture. The queued operation releases the relay's read
callback before a click can enter a modal loop. Ordinary test and production
sessions keep the Windows foreground check.

## D-265 - Checkpoint ownership and recovery across windows (2026-12-11)

D-060's single marker lets one clean close erase another window's crash.
Each window now holds a process lock and atomically publishes a separate
record. Closing retires its own marker. A recovery offer reserves its marker
until dismissed, recovered or released on exit. The optional engine UUID
distinguishes reused generation numbers. Legacy manifests remain readable
for explicit restore. Legacy markers cannot identify the engine reliably.

A valid restore alone cannot authorize removal. Require a local same-base
pair with unique physical identities and no other manifest reference.
Allow explicit removal of a rejected manifest alone. Rotation considers
verified autosaves only, keeps each live owner's quota separate, and
bounds inactive autosaves and inactive recovery markers separately at the
greater of ten and the configured count. This allows more than one interrupted session to retain a recent
dump without keeping a separate quota forever for each past window.

## D-266 - Test-driver contract: error shape, opened windows, dialog reads, write policy (2026-12-11)

These changes let a scripted driver (scripts/control-sweep) and MCP clients
that validate results run a whole control sweep without a proxy or human help.

- Error results. A tool error carries `isError: true`, a summary text item
  and the error object as a second text item, with no `structuredContent`.
  Clients validate `structuredContent` against the output schema, which an
  error object never matches. `Mcp::callResultData()` reads either shape.
- Opened windows. A real `ui_act` press that opens a menu, popup or modal
  dialog replies at once with `effect.opened` (`kind`, `object_path`,
  `class`); a 25 ms watch inside the press sees windows whose `exec()` would
  hold the call. The new `dismiss` action (no target) sends Escape to the
  active popup or modal, as a user would.
- Real-input targeting. Points are computed in the target window's own
  coordinates and hit-tested with `childAt`; the window's `visibleRegion()`
  had a hole under the Design command dialog over the OpenGL viewport.
  A point outside the window returns `target_outside_window` with `point`
  and `window_rect`, never `covered` with no occluder. Check boxes and radio
  buttons are aimed at their style click rect. Enclosing scroll areas are
  scrolled to the control first and the reply says `scrolled: true`.
- Dialog reads. MCP tools no longer wait for an open dialog: `history_get`
  answers, and `state_get` answers energy, area, counts and revision from
  the published snapshot; numerical tables return `busy` with the dialog
  named in `reason` (`Workspace::busyReason`).
- Test write policy. In test mode, every document write (Editor Save,
  Save As and Save all, Design save, exports, images, scripts, snapshots,
  checkpoints, result and sweep CSV) outside the profile is refused with a
  visible reason and nothing is written (`gui/testwritepolicy.h`).
- Settings store. `appSettings()` (`gui/appsettings.h`) opens the
  application settings in `QSettings::defaultFormat()`, so test profiles and
  verification routes keep recent models, console history, theme, tutorial
  and viewport settings in their INI store instead of the user's registry.
- Layout checks. `ui_capture` skips dock tab bars that QMainWindow parks
  outside the window and measures text under a tool button's icon at the
  full button width.
- Hang capture. `--verify-hang-capture DIR` (test profile `DIR/profile`)
  blocks the GUI thread for 12 s once the first `ui_snapshot` is answered,
  a real hang rather than a kill, so the 10 s watchdog writes `hang.dmp`
  and `hang.json` and testloop records it. Route `hang-capture`, beside
  `crash-capture`; both use a real Python, not the WindowsApps alias.

## D-267 - Session diagnostics and command evidence (2026-12-11)

D-216 releases consumed headless pages. Ordinary desktop events can also
exhaust the 10,000-record or 4 MiB evidence budget during a healthy solve.
Evict the oldest retained events, report losses and preserve monotonic
positions across release. D-234 private replies remain excluded. Protocol
validation, transport queues and active requests retain their own limits.

D-009 uses independent output pipes. Slicing a saturated raw prefix loses
later errors, and a timer cannot establish which command wrote a byte.
Capture decoded tails independently, label their attribution best effort
and use only matching structured diagnostics or workspace errors as causes.
The short drain remains a latency allowance. Protocol v1 is unchanged.

## D-268 - Evolve model history (2026-12-12)

The command log records executions, including failed ones. Running a row
again cannot return to its result after the mesh has changed. Keep that log
intact and index a separate timeline by original record. Use the existing
Open and dispatch paths to reconstruct a selected prefix of supported steps.
The engine remains the authority. Check the original file bytes before
loading and compare published values at every reconstructed boundary.
Ask before repeating startup code. A new edit retires forward states.

D-010 still applies. External effects, included files and hidden solver
state cannot be rolled back or certified by comparing published values.
Never repeat an unrecognized command, a prompt exchange or partial execution.
Warn before abandoning such changes. A replay error stops at the live result.
Checkpoint restore and document Undo are unchanged. No protocol changes.

## D-269 - Saved states for model history (2026-12-12)

Under D-268, the first command History could not replay ended the timeline:
a user procedure such as `fluid_solve`, a failed or cancelled command, or a
prompt exchange. History now keeps the result as a saved state. When the
engine is next idle, History sends the registry `file.dump` command with
origin `History state` and writes the dump to a per-window folder
(`%TEMP%/evolver-history/<uuid>`, or `history-states` in a test profile).
The record stays for audit. Its History row and console echo are hidden, as
for camera commits, and script export writes it as a comment. Commands that
finish before the dump is written are folded into that state.

A restore loads the nearest saved state at or before the target, or the
source file, then replays only supported steps after it. The command itself
is never repeated, so D-268 still holds. Before loading, History checks each
dump's size and SHA-256. After a dump, published values must agree to 1e-9
relative plus 1e-12 absolute, and counts must match exactly. `src/dump.c`
writes `%17.15g`, so exact equality is impossible (phase 19 audit). A
Project 5 `fluid_solve` dump (2.2 MB, 10298 facets) reloaded with an
identical energy, and the volume differed by 6e-16 relative. The D-010
limits stay: solver history, Hessian factorizations, the random stream and
external effects are not saved. A `print`, `printf`, `list` or `help` that
leaves every published value unchanged is not a step. Saved states share a
512 MB budget, and the oldest are deleted first. A state whose dump was
deleted, or that would need a deleted dump, stays listed but disabled.
History removes the folder on reset and on exit. Folders older than two
days are removed at startup. If a dump fails, the D-268 one-way boundary
applies. No engine or protocol changes.

Clarified 2026-12-13 (review card H1, FIX-073). The two-day startup removal
is replaced. Each window's folder holds an owner marker and a live lock
beside it. At its first saved state a window collects only folders whose
lock it can claim, whose marker names the folder, whose files are older than
two days and which hold nothing History wrote. Unmarked, linked and foreign
folders stay and are logged. Test profiles and verification routes use their
own root. The 512 MB budget counts bytes still on disk: a file that cannot be
deleted keeps counting and stays usable, the newest state is kept even when
it alone exceeds the budget, and the window reports storage pressure once per
timeline.

Clarified 2026-12-13 (H2, FIX-074). Timeline reset can release only unused
dumps. The active load and Undo base retain their files within the same
window's locked store and budget. Restart verifies the saved hash before
detach and keeps the input available for retry. Checkpoints retain source
provenance. A private load cannot become a Recent model or a workspace
reload path. Save and reopen an explicit snapshot for a durable workspace.

## D-270 - Dimensionless Bond scaling and curved-wall gap energy (2026-12-12)

A desktop test pass built a Cylindrical tank with a 30 degree water fill in a
new (dimensionless) design. Two faults combined. First, D-186 took σ0 = 1, but
a new design keeps the library water tension 72.75, so facets carried tension
72.75 while the typed Bond number multiplied gravity directly: the effective
Bond number was Bo/72.75. Second, the tank wall was not CONVEX, so contact-line
vertices bunched to exploit the chord gaps (doc/energies.htm, gap energy), the
line wound around the wall and `fluid_solve` reported a 10.85 contact length
for a 3.14 circumference without any refusal. The engine reproduced both from
the saved datafile.

Amends D-186: σ0 stays 1 and material tensions stay pure numbers, but a direct
dimensionless Bond number is multiplied by the liquid's emitted tension, in the
body's bond parameter and in the load-ramp base. Results divides each bond
parameter by its tension parameter, so it reports Bo. A design whose liquid
tension is 1, or that has no gravity (the tube templates keep 72.75 with no
gravity), generates the same file. Changing σ0 instead was rejected: it would
have changed the research-validated tube templates' gap energy and pressures.

New Cylindrical and Domed tank walls start CONVEX, from the Design commands
and from `design_edit add_feature`. A CONVEX curved (revolution) contact uses
the prism contacts' gap schedule: evolve with `gap_evolve` (default 4), then
report after five iterations at `gap_constant` (default 1), both in units of
the liquid's tension. One gap constant is global, so convex contacts must agree. `GeneratedStudy::gapConstant` now also
reports the gap energy of these walls to stability and critical-point checks.
On the test tank the contact line stays uniform at length π with k = 4,
while k = 1 still bunches on the 13-edge seed mesh.

## D-271 - Command accounting and script replay (2026-12-12)

A cancelled run appeared as executable input in a History script. A private
seed could do the same, while camera commits and temporary state dumps
both had hidden rows but needed opposite replay rules. D-031, D-208 and
D-269 therefore need separate display and replay decisions.

Keep an append-only record of accepted inputs for the window lifetime.
An execution groups its opening row and prompt answers. Engine IDs are
local to a session. Stop marks the execution whose cancellation was
requested. The drawer shows up to 2,000 recent rows and can be rebuilt
during execution. Automatic display setup stays in the transcript and
workspace audit, outside the drawer, attached History and executable input.

Export the current engine segment from its known starting model. Preserve
successful command groups, explicit loads and camera assignments in order.
Comment excluded input line by line outside prompt exchanges. An error or
cancellation can leave partial changes, so warn that replay may differ.
Workspace History retains earlier sessions and private provenance.

D-269 dumps appeared in all three user logs, including keystroke files
intended for CLI replay. Defer an automatic dump while the engine reports
an active log. The existing rule for folding steps before a dump still
applies. See [D1 and D2 evidence](validation/architecture-d/checks.txt).

## D-272 - Engine lifetime, read correlation and job terminal states (2026-12-12)

Architecture review E1-E4. An engine restart replaced the Engine object,
but each owner cleared its own callbacks. The MCP workspace's numerical
reply callback stayed on the first engine, so after a restart that read
could only time out. Element pages were matched by a counter, so a late
reply or an attached agent's read could fill the window's browser.

Replace the engine through one Shell operation. It detaches every
observer at once, gives the new engine the next local session number and
settles an attached workspace's command or read once. Deferred work
checks that number. The same generation and revision in a new process
never identify old work.

Each element read keeps its request ID. A consumer takes only the page for
its own request. A read that stops waiting retires its ID, so a late reply
updates state but supplies no page. A stale or overtaken geometry
transaction is read to its end and dropped. Malformed chunks, duplicates
and truncation remain terminal, as v1 requires. The main and Editor views
are cleared together.

Checkpoint listings reuse a pair while its manifest and dump keep their
size and modification time. Removal and restore still read the files.
Jobs share one rule: a missing or failed part is partial, a Stop without
results is cancelled, and only a run with neither is done. Each start
reports its terminal state once. See
[E checks](validation/architecture-e/checks.txt).

## D-273 - Route inventory, first-attempt results and per-route user data (2026-12-12)

Architecture review R1-R2. A regression run did not prove what it
appeared to. Twelve `--verify-*` routes were outside the matrix, and
channel-authoring had stopped passing unseen. The runner retried a failed
route once by default and reported the retry's result. A route that wrote
notes but no check, or crashed after its last check while the window was
torn down, could pass. Only an explicit list of 32 routes used private
settings; the rest wrote the user's registry (Recent models), and every
route could write the user's tutorial practice, chat and study folders.

`route-inventory.ps1` reconciles main.cpp declarations, parse statements,
handlers, compiled sources, runner arguments and serial names with the
matrix and `route-exceptions.txt`, which names each alias, child process
and separate harness with its reason. It must report 0 errors.

The runner keeps the first attempt: `-Retry` defaults to 0, and a pass
after a failure is FLAKY, not PASS, with every failed attempt kept. A
route passes only with at least one PASS line, no FAIL line and a
terminal line. The GUI appends `ROUTE-EXIT <code>` to the route's
checks.txt when its event loop returns, and the runner requires it to
match the process exit code. PowerShell harness routes end with
`RESULT PASS|FAIL`. Unknown or repeated route names are refused.

Every verification route gets a fresh INI settings store, checkpoint
store, tutorial practice folder, chat transcript folder, Study output
folders and fix ledger inside its evidence folder. Routes that choose
their own folders still override them. The production defaults, including
consent, are unchanged; ordinary use is unaffected.

FIX-024 was not an application lifetime fault. QTest::keyClick on a null
`focusWidget()` fails QTEST_ASSERT, and Qt's qAbort on MinGW raises
RaiseFailFastException (exit 0xC0000602). The off-desktop route window
loses Qt activation when another window takes the foreground. Workspace
verifiers now restore the window's focus fixture before a key and count
each restore. FIX-029's cursor check counts synthesized mouse input with a
low-level hook instead of comparing desktop cursor samples.
`release-receipt.ps1` freezes the identity of a candidate run. See
[R checks](validation/architecture-r/checks.txt).

## D-276 - Viewport camera navigation stays in the GUI (2026-12-13)

Supersedes the camera routing of D-029 and D-031. Moving the Explore
camera (drag, wheel, view cube, keys, Fit, saved views, workspace and
Model History restore) no longer sends `view_matrix` assignments. The
engine state does not change, nothing reaches the console, History, `-e`
echo or the reproduction script, and the "Camera not committed" chip and
its Commit button are removed. `Viewport::commitCamera` only settles the
drawn camera.

A published engine camera replaces the drawn one only when the engine's
own view moved (a typed view command, `show_trans`, the graphics prompt)
or a new model loads. `Shell::dispatchInput` prepends the drawn camera,
unechoed and unrecorded, to a command that reads the engine view
(`show_trans`, `postscript`, `ooglfile`, `binary_off_file`, `view_matrix`,
`dump`, `P`). Exports and engine-relative rotations therefore still start
from the picture on screen. A workspace records the viewport camera.

## D-277 - History script dependencies and workspace recovery (2026-12-14)

D-271 groups retain the original input in the audit. Identify temporary
dependencies at the operation that created them. Commands typed by the user
stay opaque. A generated program run keeps its bytes and SHA256 and gets a
distinct session file. Run again checks that file against the capture.
Workspace History stores the original program as program_base64 with sha256
for recovery. Opening a workspace never submits its History.

Choosing the script path also chooses the directory for uniquely named
program companions. Write those first and publish the script last. Record
absolute paths, checksums, working directory and search path. Replacing a
script leaves previous companions intact. A private restore cannot promise
the same callback or load semantics. Redirected Results own a temporary
output and nested reads may depend on the command file directory. Stop
executable replay at those boundaries and comment the entire suffix.
## D-275 - Settings registry, store and Settings window (2026-12-14)

Settings overhaul ([plan](2026-12-13-settings-overhaul-plan.md), branch
`settings-overhaul`). Settings were spread over menus, three dialogs, two
panels, the viewport HUD and fifteen source files, each reading
`QSettings` in its own way, with no list of keys and no defaults table.

**Registry.** One table, `gui/settings/settingsregistry.cpp`, describes
every setting (`Settings::Spec` in `settingspec.h`): key, scope,
category, type, default, title, one-sentence summary, keywords, icon,
preview kind, the pages that also show it and its manual anchor. Engine
rows name the `ActionSpec` id that changes them. The table is data;
behaviour lives in the store and the engine adapter. A new setting is a
registry row first; the `settingsRegistry` unit suite checks unique keys,
known categories, valid choices and that engine actions resolve.

**Scopes.** Each row has exactly one scope. Application rows live in
`appSettings()`. Window rows live in memory, with an optional remembered
default. Engine rows are owned by the engine: the GUI shows the published
value and never stores it in `QSettings`. Engine startup rows live under
`startup/` in `appSettings()` and apply at the next engine start; the
restart queue counts them. Automation rows are read-only summaries; the
Automation dialog stays their only editor.

**Store and bindings.** `SettingsStore` (one per `Shell`) validates
writes against the spec, removes a key written at its default, migrates
legacy keys, keeps the change history (source you, page, profile, agent,
reset) and emits `changed(key)`. Page controls keep their object names and
bind through `SettingBinding`, so a page control and its Settings row
always agree without polling. Every `QSettings` access goes through
`appSettings()`.

**Engine ownership.** `EngineSettings` prepares the same command the panel
control sends and sends it through `Shell::dispatch`; nothing calls
`Engine::submit`. "Modified" for an engine row means different from the
value published at the first complete state after the model loaded.
Undo, redo and reset of an engine row send the reverse command. A new
model generation ends engine history. No protocol field was added.

**Secrets.** `console/geminiKey` is a Secret row. It is never shown
unmasked, exported, copied into a profile, written to history (both
values are masked and undo skips it) or sent to the agent; `ui_act`
refuses Secret, Automation and Action rows.

**Verification rule.** A store created for a verification or test run
serves defaults, keeps writes in memory and does not migrate, so routes
never read or write the user's store. The `settings` route checks the
interaction table, page sync, budgets (first open under 150 ms, search
under 16 ms a keystroke, no store reads on `frameSwapped`) and keyboard
access; it runs with `-Minimized` (FIX-101).

**Tools.** Profiles with a diff before apply, history with undo, hover
preview, page gear popovers, Show in Settings, settings in action search,
engine settings as a command script, a restart queue and
`evolver-settings:<key>` deep links, which never leave the application.

## D-278 - One field-level reading of published fluid values (2026-12-16)

N1 step 3 (FIX-083). Fluid::stateFields is the only reading of published
parameters, quantities and body volumes for the desktop report (toPhysical),
the centroid and complement table, CSV export and MCP results_get and
moments_get. A quantity is available when it is listed, finite, not marked
stale and values_stale is false: any mutation after the last recalculation
advances the timestamp every stored value is compared with, so the aggregate
flag refuses published quantities. A body volume is available when it is
listed, finite and volumes_current is not false. detail_truncated removes
entries; the entries still listed keep their own validity, so MCP no longer
nulls every moment of a truncated state. Explicit report values are
authoritative and replace published ones, case-insensitively. Refused values
are null or "unavailable" with a named warning (stale quantity names, outdated
body volumes). Previously the desktop wall area, contact length and body
volume ignored the stale flags. MCP catalog 1.56.0. Body pressure and target
volume are read as before.

## D-279 - Threaded Hessians equal the serial one (2026-12-22)

`evolver -p2` and up still returned wrong Hessians after D-175 and D-212. On a
square tube at BOND 8.5 the serial engine counts 2 negative modes and `-p2`
counted 0. `-p1` was right only because D-212 sends it to the serial code, so
the GUI default was not affected. Causes, all in Brakke's 2.70a source too:

- `m_calc_quant_hess()` added `sign*q->modulus*mi->modulus` to the coefficient
  before the branch that adds it again. Energy terms counted twice and a fixed
  quantity got 1 - pressure. The line is not in 2.30c or the serial loop.
- Worker threads added to the shared right hand side and `mi->newvalue`.
  `M_LOCK()` is empty except under `SGI_MULTI`. Newton steps were wrong in some
  runs. Each thread now has its own right hand side, and values go to the
  existing `procvalue` slots.
- With pthreads `mylock_element()` did nothing, so concurrent additions to a
  body volume were lost and `g` diverged. It now takes the mutex the program
  already creates. Windows used a critical section and was not affected.
- `knot_energy_hessian()` writes directly to the shared matrix and crashed in a
  worker. A Hessian that includes it now runs serially.

Serial results are unchanged on every `fe/*.fe`. `scripts/threaded-hessian.cmake`
compares `-p1`, `-p2` and `-p4` with serial and fails on the previous build.
The same fixes plus D-175, the column order and the D-212 stage wait are kept
as a patch against Brakke's unmodified 2.70a. D-170's refusal of Fluid
stability in threaded sessions stays until its bridge fixture is re-run on
Windows. Evidence: `planning/gui/validation/D-279-threaded-hessian/checks.txt`.

## D-280 - Sweeps run in parallel by default (2026-12-23)

The user asked for shorter sweeps. Threads inside the engine help little: most
sweep time is many short solves, and the engine keeps its state in globals.
Separate `-p1` engines already exist for each case, so the cases run side by side.

- `sweep_run` without `parallel` uses every free engine but one, because Apply
  checks each case in a second engine for a moment. Cold points are independent.
  A warm trace stays in order; the two traces of `both` run side by side.
- Rows and files keep case order, so a parallel and a serial record compare equal.
- Stop on failure starts no new case. Cases already running finish and are kept,
  because stopping them would discard paid engine time.
- Engine hours are charged per engine. The default engine budget is two thirds
  of the cores, at most 13. A count saved in preferences is kept.
- On Windows the engine's memory lock is a critical section instead of a kernel
  mutex. The mutex limited many engines at once more than the core count did.
- Regression routes run 8 at a time by default (4 before).
- `parallel: 1` gives the old serial sweep. Limit searches, limit families,
  existence searches and case queues are still serial.

Evidence: `planning/gui/validation/parallel-sweeps/checks.txt`.

## D-281 - Element pages declare what they leave out (2026-12-24)

FIX-226 to FIX-229 and FIX-231. Optional v1 fields only; the contract is in
`planning/gui/protocol.md`, "ID lists, long loops and units".

- An ID list that does not fit one frame is answered as a prefix with `more` and
  `next_offset`. The MCP `elements_query` tool asks for the rest at one model
  state and returns every ID in order, or fails. It never returns a short list.
- An ID wider than the engine's ID type refuses the request. Narrowing it named
  another element.
- Corner objects stay at 12, because each costs 21 of the 2048 JSON values of a
  frame. Longer loops are two strings plus a digest of the whole loop, and the
  selection fingerprint includes the digest.
- `valence` is counted from the topology. The stored field is a scratch count of
  the string force pass.
- Pages carry the representation and surface dimension, so exported units follow
  the model: a string's total area is a length and its body volume an area.

## D-282 - Probes certify with a continuation; unfollowable loads are refused (2026-12-24)

FIX-147, FIX-184 and FIX-335. Evidence and the measured limits are in
`validation/fix-ledger/solve-stop/checks.txt`.

- One plain step below the tolerance does not prove convergence: a bubble sliding
  along a dome loses 1e-7 per step while 5.9e-3 above its equilibrium. Limit-search
  probes, and critical-fill probes with `require_convergence`, therefore continue
  with conjugate gradients after `fluid_solve`, in blocks of 50 steps. A probe is
  converged when a whole block changes the energy by at most 50 times the tolerance.
  The measured state is the continued one, and the commands are in the recorded run.
- The generated `fluid_solve`, custom schedules, the fixed-scale window and designs
  with gap energy keep their own evidence. A contact line on a cylinder without gap
  energy is reported as unknown, because conjugate gradients wind it (D-165).
- The generator refuses two loads that no solve can follow on the seed mesh: a
  cylinder tank contact line without CONVEX when load * depth * chord^2 / radius
  exceeds 0.5, and a drop on one plate that would flatten below 1/20 of its seed
  height. A pressed drop with a tension above 1 also emits
  `scale_limit` = 1/tension, as the manual advises.

## D-283 - Restart engine applies the waiting startup settings (2026-12-24)

FIX-330. This replaces the 21ad rule that Restart engine reuses the running option
list. Evidence is in `validation/fix-ledger/threads/checks.txt`.

- Engine startup settings that wait for a restart (command file, named quantities,
  threads) replace their old values. All other running options stay. With nothing
  waiting, the option list is unchanged.
- The Settings button and the toolbar action share one handler, so both do this.
- A waiting command file that does not exist keeps the engine and opens Startup
  options with the reason.
- No `-p` option and `-p1` are the same thread count, so a new window has nothing
  waiting. A workspace's launch profile updates the stored values, so a later
  restart keeps it.

## D-284 - New fluid designs solve with Newton steps (2026-12-27)

Task 23 of the engine overhaul. The measurements are in
`planning/engine/validation/engine-overhaul/newton-designs.md`.

- `study.solver` is `gradient` or `newton`. A document without the field means
  `gradient` and generates the same bytes as before; `gradient` is not written. New
  documents (New design, the untitled design, `design_new` without a template) write
  `newton`. Templates and `.fe` files opened without a design block keep `gradient`.
- With `newton`, each `go` stage of `fluid_solve` becomes `solve`. The final mesh gets (until D-293)
  `solve`, 40 gradient steps, and `solve` again: `solve` moves along the normals only,
  and the steps between slide vertices along the surface, which lowers the energy
  enough to end below the gradient schedule. These steps use conjugate gradients,
  except for cylinder and box tank contacts (D-165). The volume ramp, refinement,
  weeding and gap handling do not change.
- `fluid_relax_converged` is 1 for a final `solve_status` of 0 or 1. Status 2 (step limit)
  and 3 (stationary but unstable) leave it 0. After status 5 the gradient steps and the
  convergence loop run, and the last step decides with the study tolerance. Existing
  readers of the flag need no change; its name and `fluid_solve_energy` are reserved.
- `newton` is refused with `conjugate_gradient`, `hessian_interleave` and
  `fixed_scale_window`, on load, on edit and in the generator.
- Zero (vane) studies keep their gradient program and give a notice: on the W4 ring
  `solve` used every step it had and ended at a higher energy with crushed facets.
  Sweeps keep their gradient relaxation.
- Files generated with `newton` need an Evolver that has `solve`.

## D-285 - Solve action and its published result (2026-12-27)

Task 24 of the engine overhaul. Evidence is in
`planning/engine/validation/engine-overhaul/task-24-gui-action/checks.txt`.

- `analysis.solve` sends `solve {steps}`; a blank step limit sends `solve` (50 steps).
  The Advanced Analysis panel has the same control and a line with the result of the
  last solve, which the action's form and `state_get` (field `solve`) also show.
- The engine publishes `solve_status`, `solve_steps` and `solve_decrement` in
  `second_order`, only when a `solve` ran on the model: status 0 of the engine
  variable would otherwise claim a converged surface right after loading.
- The action is not held back by the rule for unset pressures (ERROR 1606), unlike the
  other Hessian operations: `solve` takes gradient steps first.
- A user name `solve` takes the place of the command. The engine publishes
  `solve_name_taken`; then the action is disabled, and History saves a state instead
  of replaying the command. Without the field (older engines) both act the same way.

## D-286 - Sums in fixed runs of elements (2026-12-27)

Task 28 of the engine overhaul. Evidence is in
`planning/engine/validation/engine-overhaul/task-28-fixed-order/checks.txt`.

- Elements are cut into runs of 256 by the mesh alone. Each run is summed by itself and the
  runs are added in order, with one thread too, so energies, areas, volumes and quantities have
  the same digits at every thread count. `EVOLVER_LEGACY_ORDER=1` keeps the old order of one thread.
- Within a run the rounding error is kept and added at the end (`run_sum()`). Plain sums were about
  8 units of the last place off; the line search turned that into another step scale, and
  `fe/cube.fe`, `g 10; r; g 10` ended at 4.904649 instead of 4.904654.
- `sqrt()` is the processor instruction in all files (`-fno-math-errno`), since that of the MinGW
  library rounds twice.
- That cube depends on roundoff in any case: after `g 10` it is at rest, and the step scale left
  there starts the next line search. The old engine gives 4.904619 to 4.904698 when the start
  coordinates change by 1e-15. Tests that compare 17 digits of it hold for one build only.
- Edge flips run in one thread, since the result depends on their order.

## D-287 - Quantity gradients in the order of the runs (2026-12-27)

Task 29 of the engine overhaul. Evidence is in
`planning/engine/validation/engine-overhaul/task-29-quantity-gradients/checks.txt`.

- Threads save the gradients they find, by run and by band of vertices. Then each band is added by
  one thread in the order of the runs, which is the serial order. So `g` on models with quantities
  gives the same digits at every thread count. Compound quantities stay in one thread.
- A compiled formula and its tree differ in the last digits, so one thread also compiles formulas
  only at the start of a pass, and a pass is reused only if no formula missed its compiled form.
  Models with quantities take 2 to 4% longer at p1. `EVOLVER_LEGACY_ORDER=1` keeps the old order.
- Threads take the structures for constraint gradients 64 at a time, not one by one under a lock.
- The speed target (plugr 2 times as fast at p8) is not met: 1.12 times. The volume projection and
  the saving of coordinates still run in one thread (Task 31).

## D-288 - Volume projection and saving in threads (2026-12-27)

First part of the rest of Task 29. Evidence is in
`planning/engine/validation/engine-overhaul/task-29-quantity-gradients/checks-vertex-loops.txt`.

- The passes over the vertices in `fixvol.c` and saving and restoring coordinates run in the
  worker threads. A thread changes only the vertices of its runs.
- Threads save the dot products for the Lagrange multipliers, and the main thread adds them in the
  serial order (`add_products()`). Sums by run would change the digits of one thread as well.
- The memory for constraint gradients stays from one step to the next and after the command.
- plugr at p8 is now 1.35 to 1.40 times as fast as p1. The target of 2 stays with the second part.

## D-289 - Threads without shared writes (2026-12-27)

Second part of the rest of Task 29. Evidence is in
`planning/engine/validation/engine-overhaul/task-29-quantity-gradients/checks-launches.txt`.

- The launches were not the cost. At p8 the same work took 2 to 8 times the processor time of p1,
  because the threads wrote to the same lines of memory for every facet: the global `int_val`, and
  the sums of neighbouring threads. The element number for `PARAMETER_FILE` values is now
  `file_element`, one per thread and written only if a model has such values.
- Each thread first takes the same runs in every pass, then those that others have left.
- The main thread is worker 0. It used to wait and keep a processor busy.
- With threads, too, the last volume pass adds up the energy. Gap and edge energies run in threads.
- Workers get the floating point settings of the main thread. Windows starts a thread with less x87
  precision, which `pow()` of MinGW uses, so a formula with `x**1.5` had other last digits there.
- `facet_energy_q()` lost energy at p > 1, since all threads added to one variable (mound.fe with
  `M 2; g 10`: 4.466 instead of 4.400). It now goes through `add_plain_energy()`.
- plugr at p8 is 2.2 to 2.8 times as fast as p1, so the target of Task 29 is met.

## D-290 - Hessians in threads with the digits of one thread (2026-12-27)

Task 30. Evidence is in
`planning/engine/validation/engine-overhaul/task-30-threaded-hessian/checks.txt`.

- One function, `quant_hess_element()`, does an element for one thread and for many. In a worker,
  `sp_block_place()` gives a block of zeros on a shelf of the thread instead of the block of the matrix.
- `add_saved_blocks()` (`runs.c`) then finds the place of each block, and the threads add, each for its
  own bands of rows and in the order of the runs. That is the order of the serial loop.
- The pattern kept from the last Hessian (`sp_keep_blocks()`) now serves threads, too: they compare
  their blocks with the kept list. Only a changed pattern needs the main thread.
- The hash tables of the threads, `procvalue`, `procabstotal` and `proc_total_area` are gone.

## D-291 - The remaining loops of an iteration in threads (2026-12-27)

Task 31. Evidence is in
`planning/engine/validation/engine-overhaul/task-31-remaining-loops/checks.txt`.

- `vertex_loop()` and `band_loop()` (`runs.c`) take a function for one element and serve one thread and many.
  They replace the tasks of single loops. All sums keep the serial order, so every thread count gives the
  digits that one thread gave before.
- Now in threads: volume gradients of facets and edges, edge and gap forces, prescribed pressure, clearing
  of forces and gradients, forms to vectors (not with a metric), and the test for kept volumes.
- Still in one thread: strings and simplices, the built-in Hessians, conjugate gradient sums.
- cube7 at p8 is 4.0 times as fast as p1, so the target of phase H (3 times) is met.

## D-292 - Exceptions accepted for the Newton driver (2026-12-27)

Task 20. The user accepted the driver (`43487054`) with two exceptions to its "Done when":

- `p5_AR1.5_th40_sleeve.fe` need not converge. It has no equilibrium: it pinches off into two end drops.
- sessile and bridge may end above `g 2000` (1.1e-5 and 0.8e-6, relative). `solve` moves vertices along the
  normals, as the plan requires, while `g` also slides them along the film.

plug, circleplug and tankring meet both points. `scripts/solve-check.py` holds the accepted limits.

## D-293 - `solve` slides vertices along the film (2026-12-27)

Task 22 of the engine overhaul. Evidence is in `planning/engine/validation/engine-overhaul/solve.md`.
The user was asked whether to accept that `solve` ends up to 5e-4 above `g`, or to add a slide with a guard, and
answered "Which would you recommend?". The session chose the slide, and to fix the AR 3.0 plug (FIX-469) instead of
listing it as a limit, since neither needs an exception. **The user has not confirmed this choice.**

- With `hessian_normal` on, `solve` also takes Newton steps along the film: once after it has converged, and up to 3
  times after 3 slow steps in a row. A facet keeps at least 30% of its height, or its vertices are held. These steps
  do not count for the step limit.
- Before `solve` reports status 3 it tries up to 20 conjugate gradient steps, once in each run, because a facet with no
  area can hide a way down.
- `newton` designs end with `solve; solve`. The 40 gradient steps between them (D-284) are gone. Files generated
  earlier keep them and still run.
- sessile and bridge now end below `g 2000`, so their exception in D-292 is no longer used. The one for the AR 1.5
  sleeve stays.
- The price is time: the quick cases together take 5 times as long as before, circular side drops 13 times.

## D-294 - Small surfaces use one thread (2026-12-27)

Task 32 of the engine overhaul. Evidence is in
`planning/engine/validation/engine-overhaul/task-32-thread-check/checks.txt`.

- With `-p` above 1, `threads_choose()` (`src/runs.c`) decides at each iteration, `recalc` and Hessian whether the threads
  are used. Below 1250 vertices, edges and facets together (4500 without named quantities, more above 10 threads) they
  are not. The digits are the same either way. `EVOLVER_THREAD_LIMIT` sets another limit, for checks.
- D-170: its bridge fixture gives the same digits without `-p` and at p 1 to 16, with no negative mode. D-243 had already
  lifted the refusal; nothing changed.
- **Open for the user:** the default thread count of GUI and MCP engines. Recommended is `-p8`, at most the number of
  processors. Sweeps stay at `-p1`. The default is still `-p1`.

## D-295 - A lesson can bring sample files (2026-12-25)

A lesson's `practice.files` lists files inside the lesson folder. Start copies
them into the practice folder with their relative paths, beside the practice
document. The loader refuses absolute paths, paths that leave the lesson folder
and files that do not exist. The field is optional, so older lessons are
unchanged.

The SE-FIT lesson needs it for its STL samples, saved sequences and workshop
design. Evidence: `planning/gui/validation/se-fit-tutorial/checks.txt`.

## D-296 - Eight threads by default; sweeps share the processors (2026-12-27)

Settles the question D-294 left open.

- The window and interactive MCP sessions start engines with `-p8`, at most the number of processors.
- A sweep runs a case on each processor first. A case gets `processors / engines running` threads, at least 1 and
  at most 8. The digits are the same at every count, so sweep evidence does not change.
- Studies, searches, exports and replays keep `-p1`.
- The Threads setting's default is the same count, so a new window has no change waiting for a restart.

## D-297 - Learn: one window for tutorials (2026-12-27)

The [design note](archive/2026-12-27-learn-design.md) and [plan](archive/2026-12-27-learn-plan.md) hold the detail.

- A Learn window replaces the flat Help > Tutorials menu as the place to choose: by tool, problem, topic or symptom.
  The player, coach card, ring and dimmed window stay.
- Lesson format version 3 adds optional fields only. Version 1 and 2 files load and play as before.
- Tool tutorials and fix guides may run on the user's open model. Evolve saves a checkpoint first and Design remembers
  the undo position. Problem tutorials use their own model.
- A shared tutorial is one `.evtutorial` JSON file. It can hold datafiles that run programs, so import names those
  and asks first.
- An agent reads Learn content only on request and may offer a tutorial. The learner starts it and does every step.
- The SE-FIT tour is split into small tutorials and no user-facing text names SE-FIT.
- No change to protocol v1, the engine or `src/`.

As built (2026-12-30):

- 67 tutorials: 42 about tools, 16 complete problems, 8 fix guides and the Project 5 course. A lesson needs its files and
  its place in `topics.json`, no C++. A route plays each of them but the course in the real window.
- Twelve tutorials run on the user's own work: five tool tutorials and seven of the eight fix guides. `fix-load` uses a
  practice copy, because a datafile that does not load leaves no model.
- `control:ID` lets a lesson point at any control of the help catalog, and every such control has a quick guide made from
  its catalog entry.
- Skills shown are kept apart from finished lessons, so a known part can be skipped. A skipped step counts as skipped.
- The tutorial maker writes the same version 3 file as the bundled lessons. Fields without a form are kept.
- An agent has `learn_search`, `lesson_draft`, `lesson_offer` and the `evolver://learn/` resources. Answers stay hidden
  while the learner is in the lesson, and `LessonOffer::guard` refuses the agent every control that starts or saves one.
- The program start reads no tutorial. The first opening of Learn takes 145 ms and a search key at most 10 ms.
- Limits: `cad` needs the optional CAD import component, and `agent` and `research` need an agent client for some steps.
  Class tools (assign a topic, export results) stay for later.

## D-298 - GitHub updates and public bug reports (2026-12-30)

- Use Windows installers from HenryEwald/evolver releases. The desktop version includes
  the beta suffix because successive packages share the engine version and installer name.
  Stable builds skip prereleases. Beta builds can advance to stable.
- Download automatically with a Help menu opt-out. Require a matching asset URL, size
  and SHA-256 from GitHub, plus user approval before launching setup on exit. Existing
  save prompts and the installer remain responsible for shutdown and replacement.
- GitHub handles sign-in and public submission in the browser. The desktop prepares a
  reviewable draft and holds no GitHub credentials. D-258 local control reports remain
  local unless the user chooses to prepare a draft and submits it separately.
- Use the existing control help catalog for feature and input names. Include only
  diagnostics the user adds and let them edit those lines. Keep 30 recent events
  in memory and a bounded snapshot per failure type. Exclude command text, input
  values and memory dumps. Long reports use an explicit copy and paste step.

## D-299 - Constraint surfaces shown by default (2026-12-30)

- A model with drawable level-set constraints shows them when it loads. The setting
  `viewport/constraintSurfaces` (default on) reaches the engine as `EVOLVER_CONSTRAINT_PREVIEW=auto`
  at engine start. Without that variable the engine keeps the old behavior, so MCP sessions, replays
  and other clients are unchanged. Hiding the surfaces wins over the default.
- Constraints whose zero sets coincide are one surface. The engine draws it once and never cuts it
  with its own twin, because rounding alone decided which part survived.
- Clip gains the value -1, automatic: every one-sided constraint that the whole mesh satisfies cuts
  the others. It is the default. A single constraint and None remain available.
- A constraint that cannot be sampled is listed but disabled. Sampling errors never reach the prompt.
- The engine still does all sampling (D-003, D-197). Protocol v1 changes are optional and additive.

## D-300 - Dense meshes: larger snapshots and fading edges (2026-12-30)

- The desktop asks its engine for snapshots of up to 128 MiB with `EVOLVER_GEOMETRY_MIB=128` at engine
  start (about 559,000 facets instead of 69,905). Without that variable the 16 MiB ceiling of protocol v1
  holds, so MCP sessions, replays and other clients are unchanged. Chunks stay at 65,536 bytes.
- A mesh over the ceiling was drawn in part. D-301 replaces that with a simplified whole.
- Studio fades the edges of a facet when the facet covers only a few pixels, and draws them again on zoom.
  Boundary, triple, bare and class-coloured edges never fade. Wireframe, hidden line and x-ray keep a
  faint edge, because there the edges are the picture.
- Legacy lighting still draws every edge (VD-5).
- Below the ceiling, level of detail is in the drawing only. No facet is merged or left out, so picking,
  selection and engine values refer to the full mesh. D-301 covers larger meshes.

## D-301 - Meshes over the ceiling: a simplified whole, real facets on zoom (2026-12-30)

- Asked for by the user: every part of the surface must be visible at every zoom, also above 559,000 facets.
- When a snapshot would pass a ceiling the client raised, the engine merges vertices that share a grid cell
  and sends the whole surface from fewer facets. Closed surfaces stay closed. Clients on the 16 MiB default
  still get a truncated snapshot, as before.
- When the camera rests, the GUI asks for the part in view (`geometry_region`). The engine sends the same
  surface with that part in detail: every facet when they fit, otherwise a finer merge.
- The request computes nothing, changes no engine state and writes nothing to the console or History.
- The notice always says whether the picture is simplified or complete where the user looks. If merging
  cannot reach the ceiling, the snapshot is truncated and the D-300 notice appears.
- Merged facets keep the ID and normal of a real facet, so picking names a real element. A selected facet
  that was merged away has no highlight until the user zooms in.
- Merged edges are not mesh edges, so Studio never shows them. It shows mesh edges only while every facet in
  view is real. Wireframe, hidden line and x-ray keep them faint. Legacy lighting draws them all (VD-5).

## D-302 - Fast dumps and autosaves on dense meshes (2026-12-31)

- `dump` no longer flushes the file after every token. The element lists are formatted by the worker
  threads in pieces (`dumptext.c`) and written in order. The text is the same at every `-p n` and the
  same as before, and write errors are still caught before the old file is replaced.
- A save still holds the engine while the file is written. A background save from a memory copy was
  considered and left out: at 1,310,724 facets the engine is held about 0.5 s, so it would save little
  and would need a second copy of the surface.
- A checkpoint has no size limit. Its SHA-256 is computed off the window's thread, and the engine is
  free as soon as the dump is complete. A dump that is still running does not pass its deadline.
- The Autosave interval counts from the end of a save. A save of one second or more is followed by a
  wait of 20 times its length, at most an hour, and every failed autosave doubles the wait.

## D-303 - Save before closing, and hand vane fields in Design (2026-12-31)

- Exit, closing an edited tab, and replacing a design or a live model offer Save, Discard and Cancel. Cancel, a
  failed save or an unconfirmed dump leaves the work open. Workspace switches do not ask.
- The Evolve surface counts as unsaved after a command that can change it, until a user dump completes.
  Autosaves and checkpoints do not count as a save.
- The user also answers for an agent that sends `load` or `q`. Cancel returns an error to the agent. If the agent
  session ends while the question is open, nothing is sent.
- Save, Preview, Apply and New in Design first commit the field that is being edited.
- A datafile with the hand vane tank's own field (V25) is edited in place: Design writes its uniform and orbital
  loads and units into that field instead of adding a second one.

## D-304 - When a published value is current (2026-12-31)

One rule for body volumes, named quantities and method instances (FIX-485, FIX-506): a value is current only if a pass
computed it after the last change that can affect it. Otherwise it is published as stale.

- `value_current()` in `src/query.c` is the rule. It compares the `global_timestamp` of the pass with the clock.
- These changes raise the clock: the surface; a modulus or volconst; a variable, element attribute or function that a
  method instance or a constraint or boundary integrand reads; and any change that would recalculate while `autorecalc` is off.
- Redrawing raises the clock for the graphics only, so it makes no value old.
- `volumes_current` is true if no body is stale. `values_stale` is true if a body or a fixed, energy or info_only
  quantity is stale. Bodies have a new optional field `stale`. Protocol v1 is otherwise unchanged.
- A snapshot never computes anything. After a run, an info_only quantity and the volume of a body without a target are
  therefore stale until something asks for them.
- The command `recalc` also computes info_only quantities, so the Inspector's Recalculate makes everything current.
  The automatic recalculation does not, because these quantities can be slow.
- The rule may call a right value old (a new modulus makes all values old), never the reverse, except for attributes that
  a method reads by a fixed name and not through its formula.

## D-305 - Sixty seconds for the handshake of a new engine (2027-01-01)

FIX-746. The window and the engine each gave the handshake 5 seconds, so a busy PC could end a healthy start. Both limits
are now 60 seconds. They only matter for a side that stays silent: a process that ends and a socket that closes are still
reported at once. The engine accepts a handshake that is complete even when the limit has passed. Messages and fields of
protocol v1 are unchanged.

## D-306 - Initial placement on sharp corners (2027-01-01)

FIX-741. A moving contact edge can cross a sharp corner without a mesh vertex
there. Place fluid offers each sharp corner of a Tube wall for a Drop, Blob
or Bridge. The choice preserves the axial pick and uses the existing profile
fraction or blob centre. A bridge starts along the line to the profile centre
because a corner has two wall normals. Smooth profiles keep free placement.
Placement changes the initial mesh only. The solver does not insert missing
corner vertices into an existing contact line.

FIX-515 and FIX-739. A named gravity_method uses adjacent body densities if
specified, including zero. With neither density specified it retains its unit
factor. A dump must preserve explicit zero for a faithful reload. A local
uniform_knot_energy selects whole curves because the charge at each vertex
depends on the lengths of all incident edges. A partial curve gives error
5937 before evaluation. Disconnected unselected curves contribute nothing.

## D-307 - Quick access wheel on right click (2027-01-01)

A right click in the Evolve and Design viewports opens a wheel of eight shortcuts
instead of a list. The user approved the mockups and asked for separate shortcuts
in sketching and on each 3D screen.

- The centre opens the full menu with the original actions in their original order,
  so nothing that was reachable is lost. Right-drag navigation is unchanged.
- The shortcuts depend on the open Evolve panel, the picked element type, the Design
  tab, the sketch plane chooser or the active sketch. Fit view, Views and Home keep
  their places on the Design tabs and Evolve panels.
- A sector triggers an existing QAction or ribbon button. An unavailable one stays
  visible and dimmed. The wheel adds no command and no input path.
- Shortcuts were chosen from the toolbar, ribbon and workflows. There are no usage counts.
- The wheel is dark in both themes, as in the approved mockups. The full menu follows
  the theme.

## D-308 - Field switch, on-field icon and gradient editing (2027-01-01)

The user asked for the acceleration button in the Evolve toolbar, an icon on the
field that opens and hides the inspector in both views, and gradient edits in the
inspector.

- Showing the field and opening the inspector are separate. The toolbar, viewport
  control bar, View menu and Design checkbox share one switch for the field.
- The field no longer opens the inspector. Closing the inspector keeps the field.
- The icon sits beside the field badge at the top centre, clear of the Browser,
  Sketch palette and view cube. It replaces the Design text button.
- In Design each gradient change is one Undo entry through the Acceleration form's
  setters. In Evolve one Apply to model command assigns the changed parameters and
  recalculates. It changes the running model only, so the design can differ from it.
- The strength in Evolve is the published gradient Bond number. With several fluids
  the others keep their ratio, because all share one orbit.
- This replaces the earlier rule that the inspector never submits loads.

## D-309 - Loading screen, and the program starts in Evolve (2027-01-01)

The user supplied a boot-sequence mockup and asked for it at start-up, shown as soon
as possible, with the GUI prepared behind it and Evolve as the first page.

- The loading screen is its own window with its own render thread and OpenGL context,
  so building the GUI does not stop the motion. Its background is painted with GDI
  before OpenGL starts, which takes the driver about a fifth of a second.
- Picture, curves and captions follow the mockup, except that the turning hourglass may
  reach past the icon tile, as the user asked. The mockup simulates six seconds of
  loading; the program needs about one, so the shortest run is one turn of the
  hourglass (3 s), the mockup's one-second hold and its droplets, about 6.5 s in all.
  A slow start keeps the hourglass turning. Captions follow real work, never ahead.
- A click, Escape, Space or Enter skips it once the main window is ready.
- Design and the Editor are built behind it, so their first opening has no pause.
- Reduced motion shows a still picture with a short fade; motion Off shows none.
  Routes, unattended tests and test profiles skip it, except `--verify-boot-screen`
  and `--boot-screen`.
- Start in defaults to Explore / Evolve. This replaces the Design default of D-174.
  A saved choice is kept.

## D-310 - Evolve start screen and grouped run controls (2027-01-01)

The user asked for a quieter first screen, one place for the run controls and a
readable convergence plot.

- Without a model the toolbar shows Open, Save and housekeeping only. Iterations,
  Run, Step, Refine, Undo and the energy, residual and count readouts come with the
  model. This is a user-directed exception to the rule that an unavailable control
  stays visible with a reason. The actions keep their menus and shortcuts.
- The Model, side and Console panels fold to slim tabs on the start screen. The first
  model opens the panels that were open before. A panel the user opens or closes
  meanwhile stays as they left it, and a project saved on the start screen keeps the
  same promise.
- "Open a model" is the filled button and "Getting Started" (the first-run lesson) the
  second. "Try the cube" and "Browse tutorials" are links. A cube-to-sphere drawing and
  three example models replace the gradient button. Low windows fold the parts away in
  a fixed order, never the choices.
- The state reads "Ready. No model loaded" in place of "Input needed (file_name)".
- Evolve and Design are workspace tabs only. Their menus are now Model > Evolution and
  Model > Fluid design. This amends the order in critique F8 and D-244. The brand icon
  beside the tabs is gone (it stays in the title bar and taskbar).
- Order of the run group: Iterations, Run, Step, Refine. Stop shows during a run that
  lasts 200 ms or more and Force terminate while a Stop is pending, so a short command
  does not move the toolbar. The Evolution panel's Stop follows the same rule, and
  Shift+F5 works at once.
- Acceleration leaves the main toolbar. It stays on the viewport toolbar and in the View
  menu (amends D-308).
- The colour legend is a card at the top left of the view, clear of the viewport toolbar.
- The energy plot shows a prompt until a run, then energy against iteration with round
  tick values. It reads the energies the engine prints and sends nothing.

## D-311 - Local manual navigation (2027-01-01)

Use Qt Widgets and the existing manual index (D-238). The desktop manual,
guide and contextual help share a reader. A modal dialog owns a temporary
reader so the user can consult it while preserving form input. Store bookmarks
as page names and case-sensitive fragments so they survive moving the install.
The reader accepts manual HTML and local illustrations, including the desktop
guide's image directory. The old online manual masthead resolves to the bundled
copy. Unavailable links leave the current page in place with a status message.

Keep worked examples in doc/ as ordinary linked HTML, available to the editor,
Learn and the package. Example commands are text. Reading a lesson never
submits commands or changes a model. Check numerical examples with the CLI.

## D-312 - The Editor preview shows the text's own model (2027-01-01)

Requested by the user. This amends D-238 and D-242.

- The Model preview no longer draws the Evolve session. The disposable
  validation engine publishes the surface it built before any command, with its
  element pages, and `Ide::PreviewModel` joins them to the text by original
  label. Running, refining or replacing the session does not change it.
- Rejected text keeps the last valid model, with a caption that says so.
- Every declaration is a highlight target. A constraint or boundary shows its
  elements. A quantity, method, attribute, parameter or macro shows the elements
  whose rows or declarations use it, followed through other declarations. A
  global quantity shows every element its method reads.
- A click opens the element's row. Repeated clicks step through its declarations,
  and the right-click menu lists them.
- The math view covers `#define` bodies, header values, element rows and
  read-section assignments. An expression `MathTree` cannot read stays raw.

## D-313 - How a model arrives in Evolve (2027-01-01)

Requested by the user. This extends D-252 and D-310.

- Opening a model plays one timeline, `Entrance::at` (1000 ms in Full). The
  outline rises through the view, the surface follows with a thin-film glint at
  its edge, and the view cube's faces come together while it turns to the
  camera. The axes, names, notes and control bar come last.
- The old picture stays until the new model is ready. A file that does not load
  leaves it alone.
- `Curtain` covers a layout change. The window lays itself out once, behind a
  picture of its old state, and pieces of the two pictures move. Docks and the
  OpenGL view are never resized frame by frame.
- Changing models crossfades into the entrance. Loading the same file again only
  fades. A click, key or wheel step hurries the entrance; commands never wait.
- Reduced is one even fade of 120 ms or less. Off draws the model at once. All
  modes end in the same pixels.
- An exported image always shows the finished model.
- `--verify-entrance` runs in Full. With `EVOLVER_MOTION_FRAMES=1` it writes each
  composed frame, including what QPainter draws on the OpenGL view, for review.

## D-314 - The installed program updates itself (2027-01-01)

Requested by the user. This amends D-298.

- A release carries an update package (`.evup`) beside the installer: a JSON
  index and every staged file, compressed by itself. The program that reads
  packages also writes them, so no archive library is added.
- The new version's own executable, unpacked in the user's update folder,
  exchanges the files while the program is closed. Files are first copied in
  full to `.update` in the installation. The exchange is renames only, and a
  plan written before it lets any interruption be undone or finished.
- An update never starts by itself. The status bar shows it; the panel offers
  Restart and update, Update when I close, Later and Skip this version. It
  waits for the engine and names other programs that use the installation.
- Only files that differ are replaced. An edited sample or manual page is kept
  as "name (your copy)" when the release changes it. User files, settings,
  shortcuts and associations stay.
- One previous version is kept for Help > Restore Previous Version.
- The program reopens in the same workspace with its saved files. Evolved
  state returns only from a saved file.
- Settings, Updates: download, announce or off; betas as the installed version,
  never or always. `updates/automatic` is migrated.
- The package is checked against GitHub's SHA-256 and its own manifest. It is
  not signed. Signing and binary patches are left for later.
- The installer stays for first installations, repair, and updates from
  Beta 1.5 or earlier.

## D-315 - One table lays out the menu bar (2027-01-01)

The registry appended every action to the menu of its group, so File, View and Model ran past the bottom of the screen.
`gui/menulayout.cpp` now holds one table of every menu: its entries in order, its submenus with their names, and an icon
for each action. `MenuLayout::organize` arranges the finished bar at the end of window construction; an action the table
does not name lands in its group's own menu and fails the `menus` route. The bar has ten menus: File, Edit, View, Model,
Mesh, Analysis, Scripts, History, Window and Help. Every menu fits a 768 px high screen.

- Titles say what the action does. The engine command stays in the action's summary, search terms and help, so a typed
  command name still finds it. Action ids, command templates and the protocol are unchanged.
- No two actions share an icon. Lists that fill themselves (recent files, saved views, lessons) use one icon for each
  kind, and history states have none. Ribbon actions use `ev-` icons, as before.
- `MenuLayout::path` is the source of an action's menu path in search. Write paths in docs and help the same way.
- Menus stay owned by the code that made them and keep their object names, so a workspace can still enable or fill them.

## D-316 - Page changes move one picture, and Design and Editor open their files like Evolve (2027-01-01)

Requested by the user. Extends the model entrance (D-313) to the other pages.

- Evolve, Design and Editor change as a turned page. The window lays the new page out once behind a picture of the
  old one and lets it settle before its picture is taken, so nothing snaps after the move.
- A Design document arrives in Design's own order: wires draw in, the film follows, then the dimension notes appear.
  The view cube and the controls stay where they are. The view keeps the old picture until the new drawing is ready.
- A Design panel or step that changes size is moved as pictures of its parts (`Reshape`), never by resizing widgets
  frame by frame.
- A file opened in Editor unrolls below its tab. Switching tabs refreshes the live-model row in the same step.
- Commands never wait. A second page change during the first starts from what is on the screen.
- Reduced is one even fade and Off is instant (D-252). All modes end in the same pixels.
- `--verify-page-motion` fails when anything moves after its picture was taken, and compares the resting picture
  with a fresh repaint.

## D-317 - The desktop has its own version number (2027-01-01)

Requested by the user. This amends D-298 and D-314.

- Releases are numbered apart from the engine, starting with Beta 2.0. `VERSION` is `2.0`, the tag is `v2.0-beta.1`, and
  files are named `SurfaceEvolver-2.0-win64-*`. The engine and CLI still report 2.70a.
- 2.70a would sort above 2.0. The updater therefore treats every 2.70a release as the 1.x line, older than 2.0.
- Beta 1.3 to 1.5 compare the numbers without that rule and report no newer release. They need the installer once.
