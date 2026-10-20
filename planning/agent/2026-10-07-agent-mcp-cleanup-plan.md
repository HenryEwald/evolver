# Agent instructions, MCP server and repository cleanup: plan

Status: proposed, 2026-10-07. Not started. On approval, record one decision
(the next free D-nnn after the redesign's) that adopts the in-plan decisions
DX-n (agent docs), AG-n (automation and MCP) and CL-n (cleanup), the way
D-143 adopted MD-n and D-174 adopted RD-n.

**Part B is superseded (2026-10-20)** by
[the MCP and research coordination plan](2026-10-20-mcp-research-plan.md),
which keeps the AG decisions it lists in its section 3 and replaces the rest.
Parts A and C below are unchanged and still proposed.

Three workstreams:

- **A. Agent instruction files.** Make `CLAUDE.md` and the `AGENTS.md` files
  current, remove duplicated text, and make Claude Code load directory rules
  by itself.
- **B. `evolver-mcp` and the automation features it needs.** An agent can
  solve fluid statics problems and drive the GUI. Every feature is also a
  normal GUI feature: data export, parameter sweeps for MATLAB, CAD and mesh
  import, convergence studies, analytic checks and non-dimensionalization.
- **C. Repository cleanup.** `planning/` is 613 MB in 12,164 tracked files.
  The repository root holds files that were committed by accident, and two
  manual files have diverged from their duplicates.

The Design workspace redesign (D-174, R1-R7) is in progress on this branch.
Part B reuses its command dialogs (R5), History bar (R5), general roles and
spline walls (R6). Section 5 orders the two plans.

## 0. Summary

| Workstream | Result | First step |
| --- | --- | --- |
| A | `AGENTS.md` holds every working rule once. `CLAUDE.md` imports it and keeps the architecture map, with the current redesign and automation layers. Directory `CLAUDE.md` shims make Claude Code load `src/`, `gui/`, `fe/` and `doc/` rules automatically. `.claude/` gets settings, a development skill and the fluid-statics skill. `.mcp.json` registers the server. Docs hold rules and pointers. Counts stay in `STATUS.md`. | A0, docs only, can start now |
| B | `evolver-mcp` is a stdio MCP server built on the same C++ core the GUI uses. Headless sessions drive their own `evolver-engine` processes over frozen protocol v1. Attached sessions drive a running GUI through `Shell::dispatch`, visible in History and undoable. Every tool is a registry action with a UI location (AG-2), and a test enforces this. The only engine change is a bridge-only `--sandbox` option. | M1 after R5 |
| C | Remove the accidental files. Move the completed prompt files into `planning/`. Adopt an evidence retention policy (about 580 MB down to an estimated 30-50 MB, no history rewrite). Fix the doc duplicates. Remove the CMake double-listing. Add a size check so the problem does not return. | C1 now, C2 after R3 approval |

## 1. Starting point (surveyed 2026-10-07, `design-redesign` at 72aa15a)

**Agent docs**

- `CLAUDE.md` is 27 KB. `AGENTS.md` is 5 KB, and four directory `AGENTS.md`
  files sit under it. Claude Code reads `CLAUDE.md` files by itself, including
  nested ones when it reads files in that subtree, but it never reads
  `AGENTS.md`. Today `CLAUDE.md` only asks the agent to go and read them.
- `CLAUDE.md` is stale. It says the regression list has 107 routes, but
  `regression-routes.txt` now lists 110 (`gui/AGENTS.md` repeats the 107). It
  still names the removed `sketchpanel.cpp`. It calls `.evfd` the design
  format, but RD-14 made `.fe` the Design document. It never mentions the
  redesign, the ribbon, the Browser overlay, the Datafile dock,
  `DESIGN_REDESIGN_PROMPTS.md`, `scripts/sdd/` or `.sdd/`.
- `CLAUDE.md` and `AGENTS.md` duplicate the build and validation blocks.
- The repository has no `.claude/` directory, no `.mcp.json` and no skills.
- `stuffToAdd.txt` lists STL to mesh, an AI MCP server with full design
  access, a built-in tutorial, tool icons, the navigation direction, and tools
  for non-dimensionalization. This plan takes the STL, MCP, tutorial and
  non-dimensionalization items; RD-19 covers icons.

**Code seams Part B builds on**

- `Engine` (`gui/engine.cpp`) uses only QtCore and QtNetwork. The fluid
  document, generator, report, results, units, oracles and the Author
  documents are QtCore code (`SetDesignCommand` needs QtGui's
  `QUndoCommand`). A headless server can reuse all of them without widgets.
- `Shell` owns the design session flow (`applyDesignEdit`, `openDesign`,
  `saveDesign`, `newDesignFromTemplate`, `generateDesignStudy`,
  `previewDesignStudy`, `solveDesignStudy`), and that flow is mixed with
  widget code.
- `gui/CMakeLists.txt` lists every pure-logic file twice, once for
  `evolver-gui` and once for `evolver-gui-unit`.
- `ActionSpec`/`ParamSpec` (`gui/actions.h`) already describe every
  operation's parameters with kinds that map directly onto JSON Schema.
- Bridge builds already route `system` through `bridge_system`
  (`src/bridge.c`). The other external-process paths are `shell`, `P` output
  piped to a command (`popen`) in `evalmore.c`, and the geomview launch in
  `geomgraph.c`.
- Export today is limited to `Fluid::toCsv`, which writes one study's
  physical results. Engine-format exports (OFF, PostScript, geomview) exist as
  actions. Nothing exports element data, runs a sweep, or imports a CAD or
  mesh file.
- `oracles.cpp` (spherical cap, tube meniscus) and `units.cpp` (scales, Bond
  number, warnings) already exist. The generator already non-dimensionalizes
  with `sigma0` and `L0`.

**Repository weight**

- `planning/` is 613 MB on disk (580 MB tracked) in 12,164 files, which is 93
  percent of the repository's files. `planning/gui/validation/` is 583 MB.
  `planning/gui/validation/redesign-task7/` alone is 415 MB, mostly generated
  `.fe` files of up to 73 MB. Across `planning/`, 35 files that are over 1 MB
  or binary hold 399 MB.
- 4,666 tracked files have the same content as another tracked file (58 MB).
- `planning/gui/baseline/bin/` contains a 4 MB Linux `evolver` binary.
- The `.git` pack is 184 MB.
- The root holds `1{print` (output from a shell typo) and six empty `*_H.dat`
  files. These are Hessian dumps written to the working directory, committed
  in e42e560.
- `doc/default.html` is byte-identical to `doc/default.htm`.
  `doc/evolver.1` and `man/man1/evolver.1` have diverged: the man/ copy has
  `-Q` and more options, and the doc/ copy has `.Os Darwin`. `doc/AGENTS.md`
  says to keep them consistent.
- `gui/bridge-coverage.csv` and `gui/shell-coverage.csv` are inventories from
  phases 03 and 05. Only `gui/README.md` and old session cards cite them.

**Rules this plan keeps:** D-003 (the GUI never links the engine), D-031 (one
dispatcher), protocol v1 frozen (additions only), the engine as the only
numerical authority, MD-1 (wetted wall faces are never meshed), MD-3 (no
GPL/LGPL solver vendored), MD-4 (wettable surfaces are plane, cylinder,
sphere and cone), RD-14 (the `.fe` file is the Design document), RD-20
(proportionate verification), and real graphics only for real-graphics
gates.

## 2. Part A: agent instruction files

### 2.1 Decisions

| ID | Decision |
| --- | --- |
| DX-1 | **One source per rule.** `AGENTS.md` files hold the tool-neutral working rules for Codex, Claude and people. `CLAUDE.md` starts with `@AGENTS.md` (Claude Code's import syntax) and adds only the architecture reference and Claude-specific notes. The build, validation and review text appears once. |
| DX-2 | **Directory rules load themselves.** `src/`, `gui/`, `fe/`, `doc/`, `planning/` and the new `gui/automation/` each get a one-line `CLAUDE.md` containing `@AGENTS.md`. Claude Code loads a nested `CLAUDE.md` when it reads a file in that subtree, so the directory rules arrive without being asked for. |
| DX-3 | **Rules and pointers, not counts.** Route counts, check counts, energies and phase status live only in `planning/gui/STATUS.md` and the evidence. Other docs point to them. That removes the most common way these files go stale. |
| DX-4 | **Two audiences.** `AGENTS.md`/`CLAUDE.md` serve agents developing this repository. Agents using Evolver get the fluid-statics guide, shipped as an MCP resource, a skill and a user-guide chapter. The guide has one source, `doc/agent/fluid-statics.md`. A unit test fails if the skill body and the source differ. |
| DX-5 | **Docs move with code.** Each M-phase updates `CLAUDE.md` and the affected `AGENTS.md` in the same commit as the code. A path-check script (2.4) keeps every repository path in these files real. |

### 2.2 Target layout

| File | Role | Change |
| --- | --- | --- |
| `AGENTS.md` | Start here, build, validate, review | Keep as the only home of build and validation commands. Add DX-3. Add the evidence rule (CL-3). Add a pointer to the automation rules. Rewrite the "Preserve `CLAUDE.md`" paragraph to describe DX-1. |
| `CLAUDE.md` | `@AGENTS.md`, then the architecture | Drop "Build" and "Running and verifying", which the import replaces. Keep "Code conventions" and "Architecture". Rewrite the GUI section for the redesign: the ribbon from `ActionSpec` (RD-1), the viewport-only centre and Browser overlay (RD-2), command dialogs (RD-3), `SketchController` (RD-4), `.fe` Design documents with generated blocks and the embedded design (RD-14/15), and the Datafile dock (RD-16). Add "Automation and MCP" once M2 lands. Replace counts with pointers. Target size: at most 18 KB. |
| `src/CLAUDE.md`, `gui/CLAUDE.md`, `fe/CLAUDE.md`, `doc/CLAUDE.md`, `planning/CLAUDE.md` | Shims (DX-2) | New, one line each. |
| `gui/AGENTS.md` | GUI rules | Replace "107 after FM7" with a pointer. Add the redesign rules: ribbon placement only through `ActionSpec`, command dialogs commit one Design Undo entry, RD-21 code shape. Add an "Automation" section: the AG-2 parity rule, the agent origin, and no second input path. |
| `gui/automation/AGENTS.md` (+ shim) | Service layer and MCP rules | New in M1/M2. Content: AG-1 to AG-15, tool schema conventions (units on every number, structured output), the catalog versioning rule, and how to add a tool (`ActionSpec` row, `tools.csv` row, UI entry, unit test, route). |
| `planning/AGENTS.md` (+ shim) | Plans, decisions, evidence retention | New in C2: how to number in-plan decisions, where evidence goes, CL-1 to CL-4. |
| `doc/AGENTS.md` | Manual rules | `man/man1/evolver.1` is the only man page after C1. Add `doc/agent/` (the fluid-statics guide). |
| `.claude/settings.json` | Project permissions and hooks | Allow the read-only and build commands this repository uses every day: `cmake`, `ctest`, the smoke check, the Python harnesses, `git status/diff/log`. Deny `git push --force` and `git filter-repo`. Hooks are listed in 2.3. |
| `.claude/skills/evolver-dev-validation/SKILL.md` | Picking and recording gates | New. A checklist that points into `AGENTS.md`: which gate fits which change (smoke check, energy comparison, route, protocol tests), how to record evidence, and what never counts as validation. |
| `.claude/skills/evolver-fluid-statics/SKILL.md` | For agents using Evolver through MCP | New in M3 (DX-4). Outline in 3.9. |
| `.mcp.json` | Registers `evolver` for Claude Code in this repository | New in M2. It points at a local build of `evolver-mcp` with `EVOLVERPATH` set. Claude Code asks the user to approve project-scoped servers once. |
| `planning/BACKLOG.md` | Wishlist | Replaces `stuffToAdd.txt`. Each item is linked to the plan that covers it. |

### 2.3 Claude Code hooks

| Hook | What it does |
| --- | --- |
| `SessionStart` (cloud sessions only, detected through the remote-session environment variable that the session-start-hook skill documents) | Installs the Linux build dependencies, builds `bin/evolver`, `evolver-engine` and, from M2 on, `evolver-mcp` into `build/`, and exports `EVOLVERPATH`. Cloud sessions can then run the smoke check and use the MCP server. It is idempotent and skips work when the build is current. |
| `PreToolUse` on `Bash` commands containing `git commit` | Runs `scripts/hooks/check-staged.sh`, which refuses staged files over 1 MB under `planning/` and staged root junk (`*_H.dat`, files with shell metacharacters in their names). The same script is offered as an opt-in git `pre-commit` hook for people and Codex. |

### 2.4 Verification for Part A

- `planning/tools/check_doc_paths.py` (new) extracts every repository path in
  backticks from all `CLAUDE.md`, `AGENTS.md` and `SKILL.md` files and fails
  on missing ones. Run it with `git diff --check`. It is documentation-only,
  so there is no rebuild (AGENTS.md rule).
- In a fresh Claude Code session, open `src/iterate.c`. `/memory` must list
  `src/CLAUDE.md`, and the session must answer a question that only
  `src/AGENTS.md` answers.
- Codex behavior is unchanged because it still reads the same `AGENTS.md`
  files.

### 2.5 New `CLAUDE.md` outline

```
@AGENTS.md
# CLAUDE.md: architecture reference
## Repository map            (directories and what they own; points to planning/*/STATUS)
## Code conventions          (unchanged from today)
## Architecture
### Element model · Two input languages · Expressions and commands
### Energies and named quantities · Iteration · Torus and symmetry · Graphics
### Desktop GUI and the engine bridge   (transport, engine side, geometry, ownership, Windows encoding, additive state)
### GUI structure                       (Shell, dispatch, registry, ribbon, viewport units, panels)
### Design workspace                    (RD-1..RD-21 summary; .fe Design documents; fluid generator; physics gates)
### Automation and MCP                  (added in M2: evolver-core, Workspace, McpServer, parity rule, sandbox)
## Where the current state lives        (STATUS.md, DECISIONS.md, regression-routes.txt; no counts here)
```

## 3. Part B: MCP server and automation

### 3.1 Goal and success criteria

A person or an agent can take a fluid statics problem from a description to
numbers. That means: build a design (from a template, primitives, scripted
sketches or an imported CAD file), assign fluids, walls, contact angles and
gravity, generate and solve, check convergence, compare with an analytic
solution where one exists, run a parameter sweep, and export the data for
MATLAB. This works headless or alongside a user in the GUI.

Done when:

1. **Parity.** Every row of `gui/automation/tools.csv` names an `ActionSpec`
   with a UI location and a verify route. A unit test enforces this. The only
   exceptions are the session plumbing tools in a reviewed list.
2. **Same output.** A GUI dialog and the matching tool, given the same spec,
   write byte-identical files (apart from timestamps declared in the
   manifest).
3. **Physics.** Sweeps reproduce the oracles (spherical cap against contact
   angle, tube meniscus) within tolerances fixed at the first run. Every sweep
   point replays in the plain CLI to 1e-12 relative energy.
4. **CAD.** A box STL and the equivalent `BoxTank` primitive generate
   byte-identical datafiles and identical energies. STEP fixtures match their
   primitives the same way.
5. **Safety.** Under `--sandbox`, every external-process path refuses with an
   engine error. File tools refuse paths outside the allowed roots. The CLI
   smoke check output is unchanged.
6. **Agent scenarios.** The scripted scenarios in 3.12 pass headless and
   attached.

### 3.2 Non-goals

- Changes to protocol v1 framing or existing fields, or a new channel from
  the engine to the GUI.
- A language model inside the GUI. The agent is always an external MCP
  client.
- A CAD kernel, booleans, or wetting on freeform B-spline walls (MD-1 and MD-4
  stand). Freeform imported faces get mesh-only roles.
- Network MCP transports beyond a local pipe, and multi-user sessions.
- A macOS or Linux GUI. `evolver-mcp` headless is cross-platform.

### 3.3 Decisions

| ID | Decision |
| --- | --- |
| AG-1 | **One MCP implementation, hosted two ways.** `McpServer` lives in `gui/automation/`. `evolver-mcp` hosts it over stdio with a headless backend (the default). `evolver-gui` hosts it behind a per-user local pipe for attached sessions, and `evolver-mcp --attach` relays stdio to that pipe. The GUI never opens a TCP listener for MCP, which keeps browsers and DNS rebinding out of the picture. The pipe is opt-in and token-authenticated (AG-13). |
| AG-2 | **Parity.** Each MCP tool is one `ActionSpec` (new categories `automation`, `export`, `import`, `sweep`, `design`) with a UI location and a `commands/coverage.csv` row, or it is in the reviewed list of session plumbing. Tools and UI call the same service function with the same JSON spec object. Every dialog for these features has **Copy as JSON**, and **File › Run automation…** accepts the same JSON, so a user can do anything an agent can. |
| AG-3 | **Service layer.** A new static library, `evolver-core`, uses QtCore, QtGui without widgets, and QtNetwork. It holds `fluid/`, `authoring/`, `engine`, `snapshot`, results, and the new `automation/` and `cad/` services. A `Workspace` interface covers "submit a command, read published state, own the design document and its Undo". `Shell` implements it through `dispatch`, with the panel's origin or `Agent (<client>)`. `HeadlessWorkspace` implements it over its own `Engine` and `QUndoStack`. |
| AG-4 | **Tool granularity.** About 45 curated tools cover design, sweeps, export, import and results (3.6). `action_run` exposes the whole registry generically, with the JSON Schema generated from `ParamSpec`. `engine_command` is the console. `--toolsets` limits which groups a client sees. |
| AG-5 | **Engine authority.** Tools return engine values exactly as published: the decimal string, plus a parsed number for convenience. Design-time values are advisory (MD-2) and labelled that way. Headless preview images are labelled as approximations. |
| AG-6 | **Sandbox.** A bridge-only engine option, `--sandbox`, makes `system`, `shell`, `P` output piped to a command, and the geomview launch refuse with a recoverable error. It adds the optional capability key `external_processes` (`available`, or `disabled` with a reason), documented in `protocol.md` and `schema.json`. `evolver-mcp` launches engines with `--sandbox` unless the server is started with `--allow-external`. A tool call can never lift it. The GUI's default is unchanged. This is the plan's only engine change: the CLI is untouched and the smoke check output is identical. |
| AG-7 | **Files.** Tools read and write only under the allowed roots: the MCP client's roots when it supplies them, otherwise the `--workspace` directories, plus read-only access to the bundled `fe/`, `doc/` and templates. Nothing is overwritten without `overwrite: true`. Destructive tools carry `destructiveHint`. |
| AG-8 | **Long jobs.** Solve, sweep, convergence and import run as jobs. They report MCP progress notifications, and MCP cancellation calls `Engine::cancel` (the bridge cancel point). With `wait: false` a job id comes back at once, followed by `job_status`/`job_result`. If the negotiated MCP revision supports task-style execution, jobs map onto it. |
| AG-9 | **Units everywhere.** Every number in tool input and output carries its unit, for example `{"value": 1.23, "unit": "mm", "text": "1.23"}`. Design units come from the document's `Units`, and physical results from `results.cpp`. Non-dimensional values say so. |
| AG-10 | **Sweep output is tidy and replayable.** A sweep writes one CSV row per point, a JSON manifest, a replay folder per point (generated `.fe`, exact commands, transcript), `load_sweep.m`, and optionally MAT v5 written in-house. No HDF5. |
| AG-11 | **CAD scope.** In-house readers handle STL (ASCII and binary), OBJ, OFF, PLY (ASCII and binary little-endian), and a STEP AP203/AP214/AP242 subset. The STEP subset is solids or shells whose faces are PLANE, CYLINDRICAL_, CONICAL_, SPHERICAL_ or TOROIDAL_SURFACE bounded by LINE, CIRCLE or ELLIPSE edges. B-spline faces are refused with the entity id; the mesh formats cover arbitrary shapes for mesh-only roles. OpenCASCADE is not used: it is LGPL and large, the Windows kit is pinned, and MD-3 keeps LGPL solvers out. IGES import is out of scope; `fe/iges*.cmd` are exporters. |
| AG-12 | **Recognition before meshing.** Mesh faces are segmented by dihedral angle and fitted to plane, cylinder, sphere, cone or torus, with tolerances relative to the bounding box. A whole solid that matches a primitive becomes that `FeatureKind`, so the generator output is exactly the primitive's. Otherwise it becomes `FeatureKind::Imported`, which holds analytic face patches with boundary loops in the generator's existing face model. Freeform patches can only be Ghost, or the initial mesh of a liquid. |
| AG-13 | **Attached control is the user's.** It is off by default. Enabling it shows a consent dialog that names the client. An Agent dock lists every call and offers Stop (cancel the current job), Pause (queue calls) and Revoke (disconnect). Agent commands appear in History with origin `Agent (<client>)`. Design edits are single, labelled Design Undo entries. Agent calls never preempt the user: a call waits, up to a limit, while a user command runs or a command dialog is open, and then returns `busy`. The agent cannot change Preferences, the sandbox or the allowed roots. |
| AG-14 | **Cross-platform core.** `evolver-core` and `evolver-mcp` build on Linux and macOS with Qt 6.4 or newer (distribution Qt) and the Linux `evolver-engine`. The pinned Windows kit (Qt 6.8.3, GCC 13.1.0) still governs `evolver-gui` and the package. M1 verifies the minimum. |
| AG-15 | **Catalog versioning.** The tool catalog has a version reported in `serverInfo`. Adding a tool or an optional field is a minor change. Removing or renaming a tool or field is a major change, the same rule as protocol v1. |

### 3.4 Architecture

```
 MCP client (Claude Code, Claude Desktop, any MCP client)
        | stdio, JSON-RPC 2.0
 +------v-------------------------------------+
 | evolver-mcp                                |
 |  McpServer -- ToolCatalog -- Policy        |
 |     |                                      |      per-user pipe + token
 |  HeadlessWorkspace(s)    or  --attach relay ----------------------+
 |     | Engine (protocol v1, loopback TCP)   |                      |
 +-----|--------------------------------------+                      v
       v                                         +---------------- evolver-gui ----------------+
 evolver-engine --sandbox -p1  (1..N)            | AutomationHost -> McpServer -> services     |
                                                 |   -> Shell (Workspace) -> Shell::dispatch   |
                                                 |      origin "Agent (<client>)", History     |
                                                 | Agent dock: consent, call log, Stop/Revoke  |
                                                 | Engine (protocol v1) -> evolver-engine      |
                                                 +---------------------------------------------+

 evolver-core services: DesignSession, ExportService, SweepRunner, CadImport,
 Convergence, Oracles, Scales, PreviewRenderer
 Called by the GUI's panels and dialogs (people) and by MCP tools (agents).
```

The GUI hosts its own `McpServer`, so in attached mode everything runs
inside the GUI process. That includes sweeps, whose worker engines the GUI
starts. A sweep an agent starts therefore appears in the user's Sweep dock.

### 3.5 Code layout

| Unit | Responsibility |
| --- | --- |
| `gui/automation/workspace.h` | The `Workspace` interface (AG-3) |
| `gui/automation/headlessworkspace.cpp/.h` | `Engine` + document + `QUndoStack` + History, no widgets |
| `gui/automation/designsession.cpp/.h` | Open, save, new from template, edit, generate, preview, apply, solve and results. Lifted out of `Shell`, which then calls it. |
| `gui/automation/specs.cpp/.h` | Parsing and validation of `ExportSpec`, `SweepSpec`, `ImportSpec` and recipes, shared by dialogs and tools |
| `gui/automation/exportservice.cpp/.h`, `matwriter.cpp/.h`, `vtuwriter.cpp/.h` | Data and geometry export (3.7.1) |
| `gui/automation/sweep.cpp/.h` | Sweep planner, engine pool, runner and writers (3.7.2) |
| `gui/automation/convergence.cpp/.h` | Refinement study and Richardson estimate (3.7.4) |
| `gui/automation/previewrenderer.cpp/.h` | `QPainter` rendering of a primitives-v2 snapshot for headless previews |
| `gui/automation/mcpserver.cpp/.h` | JSON-RPC, lifecycle, tools, resources, prompts, progress, cancellation, logging |
| `gui/automation/tools.cpp`, `tools.csv` | Tool table (name → `ActionSpec` id, schema, handler) and the parity inventory |
| `gui/automation/resources.cpp`, `prompts.cpp` | Manual, sample, template and guide resources, and prompts |
| `gui/automation/policy.cpp/.h` | Roots, sandbox, toolsets, limits |
| `gui/automation/automationhost.cpp/.h` | Pipe server on the GUI side, discovery file, consent |
| `gui/cad/meshio.cpp/.h` | STL, OBJ, OFF and PLY readers and writers (the writers are reused by export) |
| `gui/cad/meshheal.cpp/.h`, `recognize.cpp/.h`, `step.cpp/.h`, `importmap.cpp/.h` | Healing, segmentation and fitting, STEP subset, and mapping to features (3.7.3) |
| `gui/mcp/main.cpp` | `evolver-mcp`: options, stdio, `--attach`, `--run recipe.json` |
| `gui/agentdock.cpp`, `gui/exportdialog.cpp`, `gui/fluid/sweepdock.cpp`, `gui/fluid/importdialog.cpp`, `gui/fluid/convergencedialog.cpp`, `gui/fluid/scalesdialog.cpp` | UI (RD-21 shape: one statement per line, no file over about 600 lines) |
| `gui/verify_agent*.cpp`, `verify_dataexport.cpp`, `verify_sweep.cpp`, `verify_cadimport.cpp` | Real-window routes |
| `gui/tests/test_*.cpp`, `gui/automation/python/test_mcp.py` | Unit tests. The MCP conformance test uses the official MCP Python SDK client as a development-only dependency, like the existing protocol harnesses. |

`gui/CMakeLists.txt` defines `evolver-core` once.
`evolver-gui`, `evolver-gui-unit` and `evolver-mcp` link it, which also
removes the double listing.

### 3.6 Tool catalog

Each tool's UI location is its parity entry (AG-2). Rows marked *plumbing*
are in the reviewed exception list.

**S: session and engine** (toolset `engine`)

| Tool | Does | UI location |
| --- | --- | --- |
| `session_open` / `session_close` / `session_list` | Start or attach a session (`backend: headless | gui`, model or design, engine options); returns capabilities | *plumbing* (the GUI window is the session) |
| `engine_command` | Run console text; returns stdout, stderr, outcome, diagnostics, revision | Console |
| `engine_cancel` | Stop the running execution | Stop |
| `state_get` | Published values (energy, area, bodies, quantities, variables) with units | Inspector, Model tree, status |
| `elements_query` | Bounded element pages (type, selector, attributes, page) | Inspector element pages, element reports |
| `actions_list` / `action_run` | Registry entries with availability and generated JSON Schema; run one like a form | Action search (Ctrl+Shift+A), `ActionForm` |
| `history_get` | Commands, origins, outcomes | History |
| `checkpoint_save` / `checkpoint_restore` | Checkpoints | Checkpoints panel |
| `manual_search` | Search the manual and return sections | Help › Search manual (added if missing) |

**D: design** (toolset `design`)

| Tool | Does | UI location |
| --- | --- | --- |
| `design_new` | Empty design, or from one of the 12 templates | File › New, New from template |
| `design_open` / `design_save` | `.fe` with embedded design (default) or `.evfd` | File |
| `design_get` | `FluidDesign` JSON + outline + scales, Bond number, diagnostics | Browser + Properties |
| `design_edit` | A list of typed ops (`set_units`, `set_parameter`, `add_fluid`, `set_tension`, `add_feature`, `update_feature`, `delete_feature`, `suppress_feature`, `set_contact_angle`, `set_gravity`, `set_mesh`, `set_study`, `assign_role`). One call is one Design Undo entry through `applyDesignEdit`. | Ribbon commands, command dialogs, Properties |
| `sketch_edit` | Create or change a sketch on a plane: entities, constraints, dimensions (expressions, RD-7). Returns the solved sketch, free DOF and conflicts. | SKETCH mode |
| `design_validate` | Diagnostics, scales, warnings | STUDY › CHECK |
| `design_generate` | Generated `.fe` (resource link), source map, diagnostics | Generate .fe, Datafile dock |
| `design_preview` / `design_apply` / `design_solve` | Disposable preview engine, explicit reload, solve schedule (job) | STUDY › RUN |
| `results_get` | Physical results with units (bodies, walls, Bond, energy, warnings) | Results dock |
| `results_stability` / `results_virtual_work` | Hessian stability (D-170 restart rule), virtual-work force | Results dock |
| `datafile_read` / `datafile_edit` | User text with diagnostics. Locked generated blocks stay locked (RD-16). | Datafile dock |

**P: physics helpers** (toolset `physics`)

| Tool | Does | UI location |
| --- | --- | --- |
| `fluids_library` | `fluids.json` with sources | Fluid setup library |
| `scales_compute` | Capillary length, Bond number, chosen `sigma0`/`L0`, warnings, plus advice for a plain loaded datafile (suggested rescaling when tensions or lengths are far from 1) | FLUID tab readout → Scales dialog (new) |
| `oracle_solve` | Known solutions: spherical cap, tube meniscus, Jurin rise, Young-Laplace pressure | Results › Compare with analytic (new) |
| `convergence_study` | Solve at several refinement levels (job); observed order, Richardson estimate, recommended level | STUDY › CHECK › Convergence (new) |

**X: export** (toolset `export`)

| Tool | Does | UI location |
| --- | --- | --- |
| `export_data` | `ExportSpec` → CSV, JSON, MAT or VTU files (resource links + preview rows) | File › Export › Data…, Results › Export |
| `export_geometry` | STL, OBJ, OFF, PLY or VTU from element pages at full precision, in model or physical units | File › Export › Geometry… |
| `export_image` | PNG of the view: the real viewport when attached, `PreviewRenderer` when headless (labelled) | File › Export › Image… |
| `export_report` | Markdown or HTML report with tables, images and provenance | Results › Report |

**W: sweeps** (toolset `sweep`)

| Tool | Does | UI location |
| --- | --- | --- |
| `sweep_plan` | Dry run: points, runtime vs regenerating parameters, estimated engine runs, warnings | STUDY › SWEEP › New sweep (preview) |
| `sweep_run` | Run (job) → sweep id | Sweep dock › Run |
| `sweep_status` / `sweep_cancel` / `sweep_results` | Progress, stop, table or file links | Sweep dock |

**I: import** (toolset `import`)

| Tool | Does | UI location |
| --- | --- | --- |
| `cad_inspect` | Format, units, bounding box, counts, watertightness, recognized faces (type, parameters, residual), suggested mapping | Import dialog preview |
| `cad_import` | `ImportSpec` (units, transform, tolerance, mapping and per-face roles) → features; one Undo entry | DESIGN › CREATE › Import, File › Import › CAD or mesh… |

**G: GUI-attached only** (toolset `gui`)

| Tool | Does | UI location |
| --- | --- | --- |
| `view_set` / `view_capture` | Standard views or `view_matrix`; real framebuffer capture | View cube, View menu |
| `selection_get` / `selection_set` | Read or highlight elements and design faces for the user | Viewport selection, Browser |
| `ui_open_panel` | Bring a dock forward | View menu |
| `ui_notify` / `ui_confirm` | Message in the Agent dock; ask the user a yes/no question (MCP elicitation when the client supports it) | Agent dock |

**Resources:** `evolver://manual/{page}` (doc pages as text, with anchors),
`evolver://samples/{file}` (with each file's header comment),
`evolver://templates/{name}`, `evolver://fluids`,
`evolver://guide/fluid-statics`, `evolver://guide/units`,
`evolver://session/{id}/{datafile|transcript|state|history}`,
`evolver://sweep/{id}/sweep.csv`.

**Prompts:** `sessile-drop`, `pendant-drop`, `capillary-rise`,
`liquid-bridge`, `tank-meniscus`, `contact-angle-sweep`, `import-container`,
`explain-model`. Each names a template and a checklist. The same steps,
saved as recipes, drive **Help › Walkthroughs** in the GUI, which covers
the backlog's built-in tutorial item.

### 3.7 Feature designs

#### 3.7.1 Data export

```json
{
  "kind": "evolver-export", "version": 1,
  "scalars": ["total_energy", "body:*:volume", "body:*:pressure", "quantity:*", "variable:theta", "fluid:results"],
  "elements": [
    {"type": "vertex", "where": "on_constraint 1", "fields": ["id", "x", "y", "z"]},
    {"type": "facet", "fields": ["id", "vertices", "area", "body"]}
  ],
  "derived": [{"kind": "contact_line", "wall": "plate"}, {"kind": "profile", "plane": {"normal": [0, 1, 0], "offset": 0}}],
  "units": "physical",
  "format": "csv",
  "path": "out/run1", "overwrite": false
}
```

- Scalars come from published state. Element data comes from bounded element
  pages (`Engine::queryElements`), never from snapshot floats. Both are
  read-only, so there is no polling with side effects.
- Derived data is computed by the engine. Contact lines come from the
  generated `fluid_report`, which is already parsed into `ContactVertex`.
  Profiles come from a section procedure emitted into the generated program
  in the style of `fe/slice.cmd`. The GUI never derives coordinates.
- CSV writes one file per table, with `name [unit]` headers. JSON writes one
  document. MAT v5 writes one struct per table. VTU writes the surface with
  point and cell data for ParaView.
- Presets are saved as spec JSON and shared between dialogs, tools and
  sweeps.

#### 3.7.2 Parameter sweeps

```json
{
  "kind": "evolver-sweep", "version": 1,
  "design": "designs/drop.fe",
  "parameters": [
    {"name": "theta", "values": [30, 45, 60, 90, 120, 150]},
    {"name": "Bo", "logspace": [-3, 1, 5], "sets": {"g": "Bo*sigma/(drho*L^2)"}}
  ],
  "combine": "grid",
  "schedule": "fluid_solve",
  "continuation": "cold",
  "convergence": {"energy_rel": 1e-9, "max_rounds": 10},
  "outputs": {"results": true, "export": {"scalars": ["fluid:results"], "derived": [{"kind": "profile"}]}},
  "parallel": 4, "point_timeout_s": 600,
  "out": "sweeps/theta-bond", "overwrite": false
}
```

- **Parameters.** Any design parameter can be swept, given as `values`,
  `linspace` or `logspace`. `sets` maps a dimensionless axis such as a Bond
  number, or a contact angle tied to several walls, onto design parameters
  with MD-2 expressions. A contact angle or Bond number sweep (the example
  requested) is therefore an ordinary sweep. `combine` is `grid` or `zip`.
- **Classification.** Runtime parameters (`DesignParameter.runtime`, emitted
  as Evolver `PARAMETER`s) change in a running engine with `name := value`.
  Design-time (geometric) parameters regenerate the datafile for each point.
- **Cold** runs give every point its own engine and datafile. Points are
  independent and spread over N engines (`--sandbox -p1`).
- **Warm** runs (runtime parameters only) walk each chain from the previous
  converged shape. This is faster and follows a solution branch; the manifest
  records the chain order. Stability per point is optional and restarts
  without `-p` (D-170).
- **Point folder** `points/0007/`: `model.fe` (provenance header + parameter
  values), `run.cmd` (exact commands), `transcript.txt`, `results.csv`,
  exports, and `status.json` (converged, rounds, energy history, wall time,
  warnings). `evolver -f run.cmd model.fe` reproduces the energy, which is a
  gate.
- **Top level:**
  - `sweep.csv`: one row per point with the parameters and their units,
    status, energy, volume, pressure and height for each body, contact angle
    mean/min/max, wetted area, contact length and force for each wall, the
    Bond number, rounds, and a converged flag.
  - `sweep.json`: the spec, the design SHA-256, the engine build and options,
    the `evolver-mcp` version, times, and a column dictionary with units and
    meanings.
  - `sweep.mat` (optional).
  - `load_sweep.m`: `readtable` with `VariableUnits`, plus per-point exports
    loaded into a struct array.
  - `README.txt`.
- **Failures and cancellation.** A point that fails or does not converge is
  recorded with its diagnostics and the sweep continues. Cancel stops new
  points, cancels the running engines and writes consistent partial outputs.
  The manifest then says `partial`.
- **UI.** The Sweep dock (STUDY › SWEEP) has a parameter table picked from
  the design's parameters, combine, schedule, parallelism, an export preset,
  a point preview, Run and Stop, per-point progress, a results table, and a
  one-column-against-one-parameter plot drawn with `QPainter`, so there is no
  QtCharts dependency. It also has **Open folder** and **Copy as JSON**.

#### 3.7.3 CAD and mesh import

1. **Read.** Sniff the format (binary STL by its size rule, PLY header, OBJ
   `v`/`f` with groups as face groups, OFF). STEP is read with a Part 21
   tokenizer, then an entity graph, then the subset resolver (AG-11).
2. **Units.** STEP gives its own units. Mesh formats ask, defaulting to the
   design units and showing a guess from the bounding box (for example "0.05
   across: metres?").
3. **Heal.** Weld vertices within 1e-6 of the bounding-box diagonal, drop
   degenerate triangles and orient consistently. Report non-manifold edges,
   holes and self-intersections. Wall, Liquid and Gas roles need a watertight
   result; Ghost does not.
4. **Segment and fit (AG-12).** Region-grow across dihedral angles under 10
   degrees (configurable), then fit planes (PCA), spheres, cylinders, cones
   and tori (algebraic start, then Levenberg-Marquardt). Accept a fit when its
   RMS residual is under tol × diagonal (default 1e-4) and its maximum is
   under 10 × that. Merge regions that share a surface.
5. **Map.**
   - A whole-solid match (three parallel pairs of orthogonal planes, a
     cylinder with caps, a sphere, a spherical cap, a ring, or an open-top
     box or cylinder) becomes `Box`, `BoxTank`, `Cylinder`, `CylinderTank`,
     `Rod`, `Plate`, `Sphere`, `SphericalCap` or `Ring`.
   - Fitted dimensions within 1e-6 relative of a value with at most six
     significant digits are snapped, and a diagnostic says so. STL stores
     float32, so this is what lets an imported 40 x 20 x 10 mm box generate
     the primitive's exact datafile.
   - Anything else becomes `FeatureKind::Imported` with planar polygon faces
     (exact planes with their loops and holes), analytic patches, and
     freeform patches.
   - Per-face roles: Wall (only on MD-4 surfaces), Pinned edge (boundary
     loops), Constraint, Film or Boundary curve (R6 general roles), and Ghost.
     **Symmetry plane** is a preset for a planar Wall at 90 degrees. It needs
     no new physics.
   - **Liquid from mesh.** An imported closed mesh can be the initial free
     surface of a Liquid or Gas body, remeshed to the target length, with its
     volume as the default target. This is new generator input and gets its
     own physics gate.
   - **Axisymmetric parts** (M8, after R6). Faces that share a revolution
     axis become a profile, then a revolved spline wall (RD-10/RD-11).
6. **Document.** Imported geometry is stored in the design (faces, loops,
   remeshed liquid meshes as base64 float64) together with the source file
   name and its SHA-256. A `.fe` with an embedded design therefore stays
   self-contained. This raises the `FluidDesign` format version to 2; the
   reader still accepts version 1. Size is capped (200k triangles by
   default), with a diagnostic.
7. **UI.** The Import dialog has the file, units, transform (or "place on
   origin plane"), tolerance, a viewport preview coloured by recognized
   surface type, a face table (type, parameters, residual) and the mapping.
   OK makes one Undo entry. Imported faces are then pickable in the Browser
   and the viewport, and Properties shows each face's role and contact angle.

#### 3.7.4 Convergence, oracles and scales

- **`convergence_study`** solves each level to the schedule's tolerance and
  records energy, volumes, contact angle and mean edge length. It computes
  the observed order and a Richardson estimate, and recommends the coarsest
  level that meets the requested relative error. Output is CSV plus a table
  in the Convergence dialog.
- **`oracle_solve`** wraps `oracles.cpp` and adds the Jurin height,
  Young-Laplace pressure and capillary length. When a design matches an
  oracle's template, Results › Compare with analytic shows the percent
  error.
- **`scales_compute`** wraps `units.cpp`. The Scales dialog explains the
  non-dimensionalization the generator already applies, and for a plain
  `.fe` it suggests rescaling. This covers the backlog note that runs with
  E = 10^6 are unstable and runs with E = 10^-6 are slow.

#### 3.7.5 What the agent sees

- `view_capture` grabs the real viewport when attached, which is what the
  user sees. Headless, `PreviewRenderer` draws the primitives-v2 snapshot
  with `QPainter` (painter's algorithm, flat shading, edges), labelled
  "preview, not the GUI renderer" and capped at 1024 px. Real-graphics gates
  never use it.
- `design_get`, `state_get` and `results_get` include a short plain-language
  outline next to the structured data.

#### 3.7.6 Attaching to the GUI

- **Preferences › Automation:** allow agent connections (off), allowed roots,
  permitted toolsets, and which tools need confirmation (by default: solve,
  sweep, import, save, checkpoint restore).
- **`AutomationHost`** runs a `QLocalServer` with a per-user, ACL-restricted
  pipe. It writes the discovery file
  `%LOCALAPPDATA%/SurfaceEvolver/agents/<pid>.json` (pipe, 256-bit token,
  catalog version, document name), readable only by the user.
  `evolver-mcp --attach [pid|auto]` reads it, authenticates, and relays
  requests and notifications both ways.
- **Consent.** The dialog reads "<client> wants to control this Evolver
  window" and offers Allow once, Allow for this session, or Deny.
- **Agent dock and chip.** A ribbon chip next to the engine chip shows
  Agent: connected, working or paused. The dock shows the call log (time,
  tool, argument summary, outcome), `ui_notify` messages, pending
  `ui_confirm` questions, and Stop, Pause and Revoke.
- **Help › Connect an AI agent** shows ready-to-paste configuration for
  Claude Desktop (`claude_desktop_config.json`) and Claude Code
  (`claude mcp add evolver -- "<path>\evolver-mcp.exe" --workspace "<dir>"`),
  each with Copy.

#### 3.7.7 Recipes: automation without an agent

`{"kind": "evolver-recipe", "version": 1, "steps": [{"tool": "design_new", "args": {...}}, ...]}`

- `evolver-mcp --run recipe.json` runs headless and exits nonzero on failure.
  It can be called from MATLAB (`system(...)`), Python or CI.
- **File › Run automation…** runs the same recipe in the GUI, with progress
  in the Agent dock.
- **Copy as JSON** in each dialog produces recipe steps. Recording a recipe
  from History is a later option.

### 3.8 Safety

| Threat | Mitigation |
| --- | --- |
| A datafile or command runs an OS command | `--sandbox` (AG-6), on by default for MCP |
| Writes outside the project | Roots policy (AG-7), no silent overwrite |
| Runaway compute | Per-job and per-point timeouts. Engine pool defaults to min(4, cores − 1). Confirmation above a point count. Cancellation. |
| Instructions hidden in files (datafile comments, manual text) | File content is returned as data fields. The server acts only on tool arguments. The skill tells the agent to treat file text as data. Destructive actions need confirmation when attached. |
| Another local process takes over the pipe | Opt-in. Per-user ACL. Token in a user-only discovery file. Revoke. |
| An agent damages user work | Design edits are Undo entries. An automatic checkpoint is taken before an agent solve when attached. No overwrite without a flag. |

### 3.9 The fluid-statics guide (skill and resource)

Its source is `doc/agent/fluid-statics.md` (DX-4). It is written in M3 and
reviewed against `doc/*.htm` and the fluid modeler design. Contents:

1. **Intake checklist.** Geometry, fluids (σ, ρ), contact angles, gravity,
   volume or pressure constraints, outputs and units.
2. **Scales.** Capillary length, Bond number, when gravity matters, and what
   the generator non-dimensionalizes.
3. **Build.** Start from a template (the 12 cover the classic problems).
   Otherwise use primitives, a sketch or a CAD import. Then roles and contact
   angles. Note MD-4 (which surfaces can be wetted).
4. **Solve.** `fluid_solve` first. Manual schedules (`g`, `r`, `u`, `V`,
   `hessian_seek`) when needed. Signs of trouble: volume drift, popping,
   negative eigenvalues. Stability uses the D-170 restart.
5. **Verify.** Convergence study, oracle comparison and CLI replay. Report
   tolerances.
6. **Report.** `results_get` with units, export, and provenance.
7. **Pitfalls.** STL float32 precision, unit mix-ups, the contact-angle
   convention, `-p` threading with Hessians (D-170).
8. **Worked examples.** Sessile drop against the spherical cap, capillary
   rise, and a contact-angle sweep to MATLAB.

### 3.10 Build, platforms and packaging

- Root option `EVOLVER_BUILD_MCP` (default OFF, ON for the Windows release).
  `gui/CMakeLists.txt` splits into the core part (`Qt6 >= 6.4`: Core, Gui,
  Network) and the GUI part (Qt 6.8.3 exactly; the GCC 13.1.0 check applies
  only when the GUI is built).
- **Linux/macOS:**
  `cmake -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_MCP=ON -DEVOLVER_BUILD_GUI=OFF`
  produces `bin/evolver`, `evolver-engine` and `evolver-mcp`. `.mcp.json` and
  the cloud `SessionStart` hook use these.
- **Windows package:** `stage.ps1` adds `evolver-mcp.exe` to the manifest
  hashes. The installer adds a "Connect an AI agent" page. A Claude Desktop
  extension bundle is an optional later convenience; check the bundle format
  at that time.

### 3.11 Phases

| Phase | Deliverable | Depends on |
| --- | --- | --- |
| M1 Core | `evolver-core` target with every pure source listed once. `Workspace` interface. `DesignSession` lifted from `Shell` with no behavior change. `HeadlessWorkspace`. Linux build of the core with distribution Qt. Docs (DX-5). | R5 |
| M2 MCP skeleton | `McpServer` over stdio. Tools: `session_*`, `engine_*`, `state_get`, `elements_query`, `actions_list`/`action_run`, `history_get`, `checkpoint_*`, `manual_search`. Manual and sample resources. Policy and toolsets. `--sandbox` in the engine with an additive capability key and a decision. `tools.csv` with the parity test. `.mcp.json`. `test_mcp.py`. | M1 |
| M3 Design tools | `design_*`, `sketch_edit`, `results_*`, `datafile_*`, `fluids_library`, `scales_compute`, `oracle_solve`. Prompts. The fluid-statics guide and skill. UI: Scales dialog, Compare with analytic. | M2, R5 |
| M4 Export | `ExportSpec`, writers (CSV, JSON, MAT v5, VTU, STL, OBJ, OFF, PLY), `export_*`. UI: Export dialogs, Results › Export, presets, Copy as JSON. | M2 |
| M5 Sweeps | `SweepSpec`, planner, engine pool, warm and cold runs, outputs, `load_sweep.m`, `sweep_*`, `convergence_study`, `--run` recipes. UI: Sweep dock, Convergence dialog, File › Run automation…. | M3, M4 |
| M6 Attach | `AutomationHost`, consent, relay, Agent dock and chip, `view_*`, `selection_*`, `ui_*`, `Agent` origin, Preferences › Automation, Help › Connect an AI agent, Help › Walkthroughs. | M3 |
| M7 Mesh import | Readers, healing, recognition, mapping, liquid from mesh, `cad_*`. UI: Import dialog, per-face roles in Properties. `FluidDesign` format version 2. | M3, R6 for the Constraint and Film face roles (everything else can land first) |
| M8 STEP and axisymmetric | STEP subset reader. Axisymmetric mesh to a revolved spline wall. | M7, R6 |
| M9 Release | User guide chapters (Automation and AI agents, Sweeps, Import, Export), `gui/README.md`, coverage rows and V14 regeneration, agent scenarios, the full route batch, 24-numerical, package rebuild and selftest including `evolver-mcp`, final doc pass. Run together with R7 so there is one batch and one package. | M1-M8, R7 |

### 3.12 Verification

| Gate | Expected result |
| --- | --- |
| M1 no-change | Unit tests. The design-workspace, design-datafile, fluid-core, fluid-physics and fluid-templates routes give the same checks and energies as before the lift. CLI smoke. The core builds on Ubuntu 24.04 with distribution Qt. |
| M2 conformance | `test_mcp.py` (official Python SDK client): initialize, list, call every tool on fixtures, progress, cancellation, errors. Run `fe/cube.fe` with `g 10; r; g 10` through MCP; the energies match a fresh CLI at 17 digits. |
| M2 sandbox | Under `--sandbox`, `system`, `shell`, a `P` pipe to a command and a geomview launch each refuse with an engine error, and the capability key reads `disabled`. Without it, behavior is unchanged. CLI smoke output identical. Protocol ctest, mock and real-engine tests pass. |
| Parity (every phase) | The unit test fails if a tool lacks an `ActionSpec`, a UI location or a route. The route for each feature runs the dialog and the tool and compares the output bytes. |
| M3 design | Edits through `design_edit` produce the same document bytes as the matching command dialogs. Scenario "sessile drop from a description" headless: cap height against the oracle within the tolerance fixed at first run. |
| M4 export | Writers round-trip: MAT read by `scipy.io.loadmat`, VTU parsed, STL re-read. Exported coordinates equal the element pages at 17 digits. `--verify-dataexport` passes. |
| M5 sweep physics | Contact-angle sweep of a gravity-free sessile drop against `sphericalCap`. Tube-meniscus sweep against `tubeMeniscus`. Every point replays in the CLI to 1e-12 relative energy. Cancelling mid-sweep leaves a consistent partial output. `sweep.csv` is read by Python and, where available, GNU Octave. `--verify-sweep`: the dock and the tool give identical `sweep.csv`. |
| M6 attach | `--verify-agent-attach`: a scripted MCP client drives a real window. Checks: History origins, Undo restores the document bytes, Stop cancels, Pause queues, Revoke disconnects, Deny refuses everything, and calls wait for an open command dialog. Agent dock captures at scales 1, 1.5 and 2 for user review. |
| M7 import | Reader fixtures pass, including corrupt files that must be refused. Recognition is tested on noisy synthetic primitives. A box STL tank generates a datafile byte-identical to `BoxTank`, with equal energy, and likewise for a cylinder STL against `CylinderTank`. An STL sphere as a liquid relaxes to the `Sphere` primitive's energy within a fixed tolerance. `--verify-cadimport` passes. |
| M8 STEP | STEP box, cylinder, cone and sphere fixtures equal their primitives. Unsupported entities are refused by id. A revolved-vial STL matches its spline wall within the R6 tolerance. |
| Agent scenarios (M9) | Deterministic recipe versions are hard gates. The same scenarios run through Claude Code headless with `--mcp-config`, with transcripts and pass rates recorded per release. They are not a merge gate because model output varies. The scenarios: sessile drop with and without gravity, capillary rise, a contact-angle sweep 30-150 degrees to CSV, a box STL container filled halfway at 70 degrees, and liquid bridge stability. |
| M9 release | Full route batch with zero FAIL. 24-numerical 9/9. Protocol tests. Package selftest. |

### 3.13 Risks

- **Lifting the design flow out of `Shell` (M1)** collides with redesign
  tasks that edit the same flow. Section 5 sequences around it.
- **The MCP specification changes.** The JSON-RPC layer stays thin. The
  revision is negotiated at `initialize`. The conformance test uses the
  official SDK. The catalog follows AG-15.
- **Too many tools for the agent.** Mitigations: toolsets, prefixed names,
  `actions_list` filters, and prompts that name the tools to use.
- **Recognition false positives.** Tolerances, reported residuals, the
  preview and the user's OK. Nothing is snapped silently.
- **Variety of STEP files.** A precise subset with refusals that name the
  entity. The mesh path is the fallback.
- **Sweep cost.** The planner estimates the work, a confirmation is needed
  above a point count, and parallelism is capped.
- **Qt version skew** (6.4 on Linux, 6.8.3 on Windows). Build both in M1, and
  keep the core to APIs available in 6.4.
- **Attached mode is a remote-control surface.** It is opt-in, with consent,
  a token, an ACL, Revoke, and the sandbox as the default.

## 4. Part C: repository cleanup

### 4.1 Inventory and actions

| Item | Size | Action | Phase |
| --- | --- | --- | --- |
| `1{print`, six empty `*_H.dat` at the root | small | Delete. Make the route that wrote the Hessian dumps (introduced around e42e560; find it through the `dump` base name in `verify_secondorder.cpp` and the toggle routes) write into its `DIR`. Add `/*_H.dat` to `.gitignore`. | C1 |
| `stuffToAdd.txt` | small | Fold into `planning/BACKLOG.md` with links, then delete | C1 |
| `doc/default.html` (identical to `default.htm`) | 4 KB | Delete. Point the two links in `doc/index.htm` (lines 309 and 1346) at `default.htm`. | C1 |
| `doc/evolver.1` vs `man/man1/evolver.1` (diverged) | small | Merge the doc/-only text into `man/man1/evolver.1`, check the option list against `src/tmain.c`, delete the doc/ copy, update `doc/AGENTS.md` and `CLAUDE.md` | C1 |
| `planning/gui/baseline/bin/fefab06-wsl-x86_64/evolver` | 4 MB | Delete. Record commit fefab06, the build commands and the SHA-256 in `planning/gui/baseline/README.md` | C2 |
| `planning/` validation evidence | 580 MB | Retention policy (4.2): about 120 MB after deduplication, the 1 MB cap and binary removal, and an estimated 30-50 MB after removing superseded fix-round runs and captures nothing cites | C2 |
| `planning/gui/STATUS.md` | 92 KB | Keep the current state and next task (at most about 8 KB); move the rest to `STATUS-history.md` | C2 |
| `gui/bridge-coverage.csv`, `gui/shell-coverage.csv` | small | Move to `planning/gui/archive/` and update `gui/README.md` | C2 |
| `GUI_IMPLEMENTATION_PROMPTS.md`, `MODELING_IMPLEMENTATION_PROMPTS.md`, `GUI_PLAN.md` | 210 KB | Move to `planning/gui/prompts.md`, `planning/modeling-prompts.md` and `planning/gui/PLAN.md`. Update live references found with `git grep` (`CLAUDE.md`, `AGENTS.md`, `STATUS.md`, `DECISIONS.md`, plans, comments in `gui/checkpoints.cpp` and `gui/workflow.cpp`). Historical cards and evidence keep old paths; `planning/README.md` lists the old and new paths. | C3 |
| `DESIGN_REDESIGN_PROMPTS.md` | 14 KB | Move to `planning/fluid/redesign-prompts.md` after R7. The controller, ledger and `scripts/sdd/` cite it while the redesign runs. | C3 |
| `gui/CMakeLists.txt` double listing | n/a | Removed by `evolver-core` | M1 |
| `src/oglgraph.c`, `xgraph.c`, `gnugraph.c`, `symmetry.c`, `tokname.c` | small | **Keep.** They match upstream, and `tokname.c` is needed to regenerate `ytab.c`. Already documented. | none |
| `doc/manual230.pdf`, `doc/column.fe`, `doc/addload_example.fe` | 1.4 MB | **Keep.** The upstream manual and the manual's examples (they differ from `fe/`). | none |

### 4.2 Evidence retention policy

| ID | Rule |
| --- | --- |
| CL-1 | **Evidence in git is what a reviewer reads:** `checks.txt`, summaries, CSV results, transcripts up to 1 MB, captures cited by a summary or by a user approval (`R*-captures/`), and small fixtures. Generated `.fe` files that a committed design and generator commit can reproduce, engine stdout over 1 MB, `geometry.bin`, superseded fix-round reruns and duplicate captures are not kept in the tree. |
| CL-2 | **Nothing is lost.** Before the cleanup commit, an annotated tag `evidence-archive-2026-10` marks the current commit; it is pushed only with the user's go-ahead. Every removed file stays retrievable with `git show evidence-archive-2026-10:<path>`. `planning/evidence-index.csv` lists each removed path with its size, SHA-256 and the tag. **History is not rewritten** (4.4). |
| CL-3 | **The rule is checked.** `planning/tools/check_evidence.py` fails on a new tracked file over 1 MB under `planning/` without a recorded reason, on a new exact duplicate, and on any path cited by the coverage CSVs, `STATUS.md`, `DECISIONS.md`, `validation.md` or the phase summaries that does not exist. It runs in the doc gate, at the end of `regressions.ps1`, and in the hook from 2.3. |
| CL-4 | **Routes put bulky output where git ignores it.** Routes write large artifacts to `DIR/artifacts/`, which `.gitignore` excludes (`planning/**/artifacts/`). `checks.txt` and summaries stay at the top of `DIR`. New evidence follows CL-1 without anyone having to remember it. |

### 4.3 Steps

1. **C1 (now, small).** Root junk, the route fix, `.gitignore`, BACKLOG, the
   man page, `default.html`. Gates: the smoke check, the fixed route,
   `check_doc_paths.py`, and a manual-link check of `doc/index.htm`.
2. **C2 (after R3 approval).**
   1. Write `check_evidence.py` and run it read-only to list candidates.
   2. Review the list with the user.
   3. Tag `evidence-archive-2026-10`.
   4. Remove, and write `evidence-index.csv`.
   5. Trim `STATUS.md`, move the old inventories, remove the baseline binary.
   6. Exclude the active redesign evidence (`planning/fluid/validation/R*`
      and anything the R4 plan cites).
   7. Add CL-4 to the route helpers in `verify.cpp`, so new evidence follows
      the policy.

   Gates: `check_evidence.py` passes, `V14-coverage.py` regenerates
   identical reports, and a dry run of `regressions.ps1` (added if it does
   not exist) still resolves every route's inputs.
3. **C3 (after R7).** Move the prompt and plan files, update references, and
   add `planning/README.md`. Gates: `check_doc_paths.py`, and
   `scripts/sdd/*` and `regressions.ps1` still resolve their inputs.

### 4.4 Rewriting history (not recommended)

`git filter-repo` could shrink the 184 MB pack. It needs a force push,
everyone must re-clone, it breaks commit links in the evidence, and it
contradicts CL-2. Tip-only cleanup removes about 95 percent of the checkout
size. Revisit only if clone time becomes a real problem, and then only with
the user's explicit decision.

## 5. Sequencing with the redesign

| When | Work | Why then |
| --- | --- | --- |
| Now | A0 (docs, shims, `.claude/settings.json`, the dev skill, the hooks) and C1 | Docs and junk only. No conflict with redesign code. |
| After R3 approval | C2 | Its evidence is final. R4 has not started writing new evidence. |
| R4, R5 | Redesign continues | R5 rewrites the design command flows that M1 lifts out of `Shell` |
| After R5 | M1, M2, M3 on a branch from `design-redesign` | The core has no UI. R6 lands its generator changes in `evolver-core` (moving CMake lines only). |
| After R6 | M4, M5, M6, M7 | They use command dialogs, the History bar and the general roles |
| After M7 | M8 | Needs R6's spline walls |
| R7 + M9 | One release: one full batch, one numerical comparison, one package | RD-20 already defers these to R7. Running them once saves a package cycle. |
| After R7 | C3 | Moves the files the redesign's controller cites |

If the MCP server is wanted sooner, M2's engine-level tools (session,
console, state, elements, `action_run`, sandbox) can run directly on
`Engine` before M1. That costs one later refactor onto `Workspace`.

## 6. Decisions for the user

1. **Order.** Recommended: MCP after R5 (section 5). Alternative: pause the
   redesign after R3 and do M1-M3 first.
2. **STEP.** Recommended: an in-house analytic subset (AG-11).
   Alternative: an optional OpenCASCADE build (LGPL, about 100 MB, extra work
   on the pinned kit).
3. **MAT files.** Recommended: CSV with `load_sweep.m` plus an in-house MAT
   v5 writer. Alternative: CSV only.
4. **Linux Qt minimum for the core and the MCP server.** Recommended: 6.4
   (distribution Qt). Alternative: pin 6.8.3 everywhere.
5. **Evidence.** Recommended: tip-only cleanup with an archive tag.
   Alternative: also rewrite history.
6. **Attached mode default.** Recommended: off, with consent on each new
   client.
