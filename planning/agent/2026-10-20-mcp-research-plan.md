# Evolver MCP server and research coordination: plan

Status: proposed 2026-10-20, from `main` at `e7d14256`. Not started.
On approval, record one decision (D-214, or the next free number) that adopts
the in-plan decisions MR-1 to MR-17, the way D-143 adopted MD-n.

This plan replaces Part B of
[the 2026-10-07 agent/MCP/cleanup plan](2026-10-07-agent-mcp-cleanup-plan.md).
It keeps that plan's AG decisions where they still fit; section 3 notes each
change. Parts A (agent docs) and C (repository cleanup) of that plan are
unchanged and are not part of this work.

Companion files:

- [Task cards](2026-10-20-mcp-research-tasks.md): Global Constraints and
  Tasks 1-54. Each card is sized for one small-context agent session.
- [Execution prompts](archive/mcp-research-prompts.md): the controller, implementer
  and reviewer prompts. They use the existing `scripts/sdd/task-brief.ps1`.
- [UI mockups](https://claude.ai/artifact/SQWWCbbtPSVGom5SZGzqyi), approved
  by the user on 2026-10-20. The link is private to the owner.

## 0. Summary

**Goal.** AI agents use Surface Evolver as a research instrument, together
with MATLAB and other tools. They build tank and PMD models, solve them, run
studies, check the numbers and write up the results. Every number they report
comes from the engine (or from MATLAB for the 1D models) and carries its
provenance.

**First target.** Replicate D.-T. Veal Jr., *Gravity Gradient Effects on
Propellant Control in Large Orbiting Tanks* (MS thesis, Purdue, May 2026).
Chapter 3 is Surface Evolver work. Chapters 2, 4 and 5 and the appendix are
MATLAB work (Jaekle's 1991 vane models). Section 8 lists the replication
targets.

**The user's choices (2026-10-20):**

| ID | Choice |
| --- | --- |
| U-1 | One MCP server library, hosted by the GUI (attached sessions) and by a stdio `evolver-mcp.exe` (relay or headless). Headless worker engines run the studies. Reuse the 2026-10-07 plan where it fits, updated. |
| U-2 | MATLAB through MathWorks' MATLAB MCP Core Server. The agent coordinates both servers. Data moves through a research project folder. Evolver never links MATLAB. |
| U-3 | Gravity-gradient coefficient: implement both the published and the hydrostatic coefficient, and keep a discrepancy log (section 2.3). |
| U-4 | Inputs: PDF only. Missing parameters become recorded assumptions. |
| U-5 | Jaekle 1D models stay in MATLAB. The GUI shows their results. |
| U-6 | Published curves are traced automatically, and the user approves each trace overlay. |
| U-7 | Agents work autonomously inside a project folder and a compute budget. |
| U-8 | Upkeep is by documented rules only: no CI and no enforced parity test. |
| U-9 | The research UI is a RESEARCH task tab in the Design workspace. |
| U-10 | The implementers are small-context agents (for example GPT-6.1 Sol at medium effort). Work is cut into task cards. |

**Shape of the work.** Two independent tracks meet at the replication
campaign:

```
 MCP track:     P1 core ─ P2 design tools ─ P3 jobs ─────────────┐
 Physics track: P4 gravity gradient ─ P5 topology and moments ───┼─ P8 campaign ─ P9 release
 Research:      P6 project format, MATLAB contract, figures ─────┤
 GUI:           P7 attach, Agent dock, RESEARCH, Acceleration ───┘
```

## 1. Starting point (surveyed 2026-10-20)

**Engine and GUI.**

- Protocol v1 is frozen. `Engine` (`gui/engine.h`) uses only QtCore and
  QtNetwork: `launch`, `submit`, `cancel`, `queryState`, `queryElements`.
- Element pages (`planning/gui/protocol.md`, "Element pages", D-042) return
  at most 200 entries per page with stored values as decimal strings.
- Every model command goes through `Shell::dispatch(command, origin)`. Every
  Design change goes through `Shell::applyDesignEdit(after, what, mergeId)`.
- `ActionSpec` and `ParamSpec` (`gui/actions.h`) describe every operation;
  `gui/actions.cpp` holds about 3,500 lines of them.
- D-212: `-p1` runs the serial engine. Worker engines use it.

**Fluid modeler.**

- `Fluid::generate(const FluidDesign &, const GenerateOptions &)`
  (`gui/fluid/generator.h`) compiles a design into a datafile and a
  `fluid_solve` program. `GenerateOptions::closeWettedFaces` builds the closed
  variant used for self-checks.
- Uniform gravity is a facet vector integral per fluid, `gravity_<fluid>`,
  with integrand `-((g·x)^2/2) g` and a runtime Bond parameter as modulus
  (`generator.cpp`, search `"gravity_"`). Wetted wall faces are never meshed
  (MD-1); their gravity is a contact-line field from `wallfields.h`
  (`Density::Gravity`, `planeField`, `revolutionField`).
- `FeatureKind::DomedTank` has `radius`, `length`, `low_aspect`,
  `high_aspect` and `wall`. A sphere is length 0 with both aspects 1. The
  thesis capsule is length `2R` with both aspects 1.
- Gas bodies (`gasModel` `fixed_volume`) sit inside liquid-filled containers.
  Zero-thickness vanes, the Gas seed map, seed presets and disposable-engine
  seed sweeps exist (D-206 to D-210, `seedsweeprunner.cpp`). Fill sweeps
  exist (`SweepSettings`, `sweep.cpp`).
- Body moment quantities exist (D-191, `bodymoments.cpp`,
  `GeneratedStudy::bodyMomentQuantities`), and centroids are reported
  (`centroidresults.cpp`).
- There is no gravity gradient. `reference/collicott-guide/gates-and-gaps.md`
  lists it as "Not present".

**Agent tooling.**

- No MCP code, `.mcp.json` or `.claude/` directory exists. The 2026-10-07
  plan was never started.
- The MCP Python SDK 1.27.1 is installed (protocol revision 2025-11-25). The
  2026-07-28 MCP specification removes the session and the `initialize`
  handshake and adds `server/discover`.
- MATLAB R2025b is installed. MathWorks' MATLAB MCP Core Server needs R2020b
  or later and provides `evaluate_matlab_code`, `run_matlab_file`,
  `run_matlab_test_file`, `check_matlab_code` and `detect_matlab_toolboxes`.
- Python 3.14 has NumPy, SciPy and PyMuPDF (development use only).
- `scripts/sdd/task-brief.ps1` and `review-package.ps1` already drive
  small-agent task execution (see `planning/fluid/archive/zero-vanes-prompts.md`).

## 2. What the thesis needs

### 2.1 Thesis content mapped to capabilities

| Thesis | Work | Needs |
| --- | --- | --- |
| Ch. 2, Fig. 2.2, App. A.5 | Orbital ω, a_gg = 3ω²z, ΔP_gg = (3/2)ρω²L², Bo_gg = 3ρω²R³/(4σ), barbell tension | MATLAB scripts; `acceleration_compute` to cross-check |
| Ch. 3.2 | Gravity-gradient energy as a facet vector integral; vertical (gz) and horizontal (gy) axis flags; CM offset (z − 0.85) | **F1** acceleration field |
| Ch. 3.3.1-3.3.2, Figs. 3.1-3.2 | Sphere tanks R = 0.1, 4.5 and 9 m at 45 % fill, contact angle 0, gas bubble | F1, DomedTank, gas body |
| Ch. 3.3.3, Fig. 3.3 | Critical fill: 9 m sphere severed at 69 %, not at 70 %; gas-volume check 946.7 m³ to about 1e-13 % | **F2** critical-fill finder, **F3** topology |
| Ch. 3.3.4-3.3.5, Figs. 3.4-3.5 | Capsule R = 4.5 m, H = 2R, vertical and horizontal; zero-g severs at 59 % | F1-F3 |
| Ch. 3.4, Table 3.1, Figs. 3.6-3.8 | Volume moments of the gas (about 1e-14 m⁴ at zero g); perturbation returns under gg, stays at zero g; CM offset 0.85 m moves the bubble up | **F4** moments, **F5** perturbation |
| Ch. 3.5, Figs. 3.9-3.14 | Capsule critical fill 78 %; four vanes at 70 % of length give 45 %; full vane offset 0.9R leaves 2.5 %; asymmetric vanes contact at 90 % and 55 % | **F6** vane reconstruction, F2, F3 |
| Ch. 4 | Jaekle Fig. 2: Eq. 4.1 with `fzero`, areas Eqs. 4.2-4.3, Table 4.1; error metrics MAPE 12.35 %, RMSE 0.8292, R_up(1 in) = 4.971 in; temperature sensitivity; gg choking limits 43 in, 64 in, 545.9 in at 47.22 in | MATLAB; **F9** figure tracing |
| Ch. 5 | Steady ODE Eq. 5.1 (`ode45`); Lax-Wendroff transient (Listing A.2, F_mult 2.5); gg sign fix Eq. 5.19; LOX/CH4 at Earth 80 km, Moon 50 km, Mars 125 km | MATLAB; F9 |
| App. A.6-A.8 | Sensitivity, 9 m tank profiles (choking about 16 in) | MATLAB |

### 2.2 Features to build

| ID | Feature | Phase |
| --- | --- | --- |
| F1 | Orbital gravity-gradient acceleration field: generator, wall fields, UI, results provenance | P4, P7 |
| F2 | Critical-fill finder: parallel k-section on fill with an event predicate | P3 |
| F3 | Topology metrics: gas-wall contact, ring coverage, liquid regions, trapped and reachable liquid | P5 |
| F4 | Volume moments of every body in results and tools | P5 |
| F5 | Perturbation workflow: move the gas seed, solve, compare centroids | P2 (design ops) |
| F6 | Vane geometry for Figs. 3.10-3.14 from existing zero-vane features; a spike decides what is missing | P8 (Task 46) |
| F7 | Research project: manifest, targets, gates, ledger, assumptions, discrepancies, report | P6 |
| F8 | MATLAB file contract and helper library | P6 |
| F9 | Figure crop, automatic curve trace, overlay approval | P6, P7 |
| F10 | Data export for MATLAB: CSV with unit headers plus a JSON sidecar | P3 |
| F11 | The MCP server: tools, resources, prompts, jobs, budget, sandbox, attach | P1-P3, P7 |

### 2.3 Discrepancies found while reading

These go into the project's discrepancy log in Task 1. They are checks, not
conclusions; the campaign settles each one with a run.

| ID | Finding | How it is settled |
| --- | --- | --- |
| D-01 | **Gravity-gradient energy coefficient.** Eqs. 3.5-3.10 (and Collicott Ch. 18) use energy density 3ρω²z² (q3 = ρω²z³). The potential of a = 3ω²z is ∫a dz = (3/2)ω²z², which matches the thesis's own Eq. 2.12 (ΔP_gg = (3/2)ρω²L²). If that holds, the Chapter 3 runs used twice the gravity gradient. | Gate G-GG2 (section 7.1) shows which pressure law each coefficient produces. Chapter 3 targets are run with both coefficients and both results are reported. |
| D-02 | Listing A.1 uses the quarter-circle area (π/4)R², but Eqs. 4.2-4.3 use the spandrel area R²(1 − π/4). | Run both. Record which one reproduces Table 4.2. |
| D-03 | Table 3.1: V_gas = 206.12 m³ in a 4.5 m sphere (381.70 m³) is 54.0 % gas, so 46.0 % liquid, not 45 %. | Check the tank discretization and the fill definition. |
| D-04 | Chapter 3 does not state ρ, σ, mesh size or tolerances. | Assumptions A-01 to A-03 (section 6.3), plus a σ and ρ sensitivity sweep. |

The thesis model is also "radial only". In the vehicle frame of a circular
orbit, the static tidal potential is U = −(3/2)ω²r² + (1/2)ω²n², where r is
the radial offset and n the orbit-normal offset (Hill's equations with zero
relative velocity). The orbit-normal term is compressive and the thesis
omits it. F1 offers it as the `full` tidal option for original research. The
replication uses `radial`.

## 3. Decisions

| ID | Decision |
| --- | --- |
| MR-1 | **One server implementation, hosted two ways (AG-1 kept, simplified).** The server code in `gui/mcp/` uses QtCore and QtNetwork only (no widgets). It is one CMake source list, `EVOLVER_MCP_SOURCES`, compiled into `evolver-gui`, `evolver-gui-unit` and `evolver-mcp`; a second list adds the existing GUI sources that only `evolver-mcp` lacks. This follows the repository's existing per-target listing and avoids duplicate symbols that a shared static library would cause while `evolver-gui` still lists those sources itself. `evolver-gui` hosts the server behind a per-user local pipe (`AutomationHost`). `evolver-mcp.exe` hosts it on stdio. With `--mode attach` it relays to a running GUI; with `--mode headless` it runs its own engines; `--mode auto` (default) attaches when a window allows it and otherwise runs headless. No TCP listener for MCP. |
| MR-2 | **A narrow `Workspace` interface instead of lifting `Shell` first (AG-3 changed).** `Workspace` covers: submit a command with an origin, read published state, query element pages, get and replace the design document, generate, and capture an image. `ShellWorkspace` implements it with `Shell::dispatch` and `Shell::applyDesignEdit`. `HeadlessWorkspace` implements it with its own `Engine`, `FluidDesign` and `Fluid::generate`. Both call the same pure functions, so the generated datafile bytes are identical (gate in Task 51). The 2026-10-07 M1 lift of the design flow out of `Shell` is dropped: it was the riskiest step for small agents and is not needed. |
| MR-3 | **Protocol.** Implement MCP revision 2025-11-25 (what the installed SDK and current clients speak): `initialize`, `ping`, tools, resources, prompts, logging, progress, cancellation, and `structuredContent` with `outputSchema`. Design for the 2026-07-28 stateless model now: every tool names its `session` explicitly, and no result depends on MCP session state. Task 52 adds `server/discover` and 2026-07-28 negotiation when the user's clients support it. The JSON-RPC layer is our own, thin, and has no third-party dependency. |
| MR-4 | **Efficiency rules.** (a) At most about 40 curated tools in the default toolsets; `action_run` exposes the rest of the registry. `--toolsets` trims the catalog. Descriptions are at most two sentences. (b) Results are `structuredContent` plus a text summary of at most three lines. (c) Tables carry a `units` dictionary per column, not a unit per value. Values default to 10 significant digits; `precision: "full"` returns the engine's decimal strings. Files always hold full precision. (d) Meshes, transcripts and large tables go to files; the result returns a `resource_link` and a summary (rows, ranges). (e) Images only on request, at most 1024 px. (f) Loops run on the server as jobs: sweeps, critical fill, convergence, CLI replay. (g) An engine pool reuses warm engines for runtime-parameter changes (`name := value`). (h) A run cache keyed by design SHA-256, parameter values, engine build and schedule returns earlier results without re-running. (i) Job tools return within 20 s with progress; the agent waits with `job_wait` rather than polling in a loop. |
| MR-5 | **Engine authority and sandbox (AG-5, AG-6 kept).** Values come from published state and element pages, never from snapshot floats. Agent engines start with a new bridge-only `--sandbox` option that refuses `system`, `shell` and `P` piped output with a recoverable error. It adds the optional capability key `external_processes`. This is the plan's only engine change; the CLI output stays identical. |
| MR-6 | **Files (AG-7 kept, AG-10 changed).** Tools read and write only inside allowed roots: the research project folder, plus read-only `fe/`, `doc/` and the templates. Nothing is overwritten without `overwrite: true` or user approval. Exchange formats are CSV (UTF-8, `name [unit]` headers) with a JSON sidecar. There is no in-house MAT writer: MATLAB reads both formats with `readtable` and `jsondecode`. |
| MR-7 | **Budget autonomy (U-7).** A budget has engines, job hours, disk per project and sweep points without asking. Defaults: min(4, cores − 1) engines, 6 h, 2 GB, 200 points. Inside the budget and the project folder the agent acts freely. It must ask before an overwrite, before going over budget, and before attaching to a window. It asks through MCP elicitation when the client supports it, and otherwise returns `needs_confirmation`, which also appears in the Agent dock. |
| MR-8 | **Attached control is the user's (AG-13 kept).** Attaching is opt-in. A consent dialog names the client. The token sits in a user-only discovery file. The Agent dock has Stop, Pause and Revoke. History records the origin `Agent (<client>)`. Each design edit is one Undo entry. An agent call waits while the user runs a command or has a dialog open, and then returns `busy`. Agents cannot change Preferences, the sandbox or the allowed roots. |
| MR-9 | **Acceleration field (F1).** `FluidDesign` gains an optional `acceleration` block, written only when it differs from the default: `model` (`uniform`, `gradient`, `both`, `off`; the default follows `gravity.enabled`), `body` (`Earth`, `Moon`, `Mars`, `custom`), `mu`, `body_radius`, `altitude`, an optional explicit `omega`, `axis` (radial direction), `normal` (orbit normal), `cm` (vehicle mass centre in model coordinates), `coefficient` (`hydrostatic` by default, or `published`) and `tidal` (`radial` by default, or `full`). The generator emits one facet vector integral per fluid, `ggrad_<fluid>`. With s = a·(x − c) and m = n·(x − c), the integrand is B_gg·(−k·s³·a + t·(1/6)·m³·n). k is 1/2 (hydrostatic) or 1 (published). t is 1 for `full`, otherwise 0. B_gg = Δρ·ω²·L0³/σ0 is a runtime parameter per fluid, like the uniform Bond parameter. Wetted walls get a matching contact-line field, `Density::GravityGradient`. While the field is on, integral orders rise to at least 3 for facets and 4 for edges. Results record the coefficient and the tidal model. |
| MR-10 | **Topology (F3).** `gui/fluid/topology.cpp` is pure code. It classifies a converged state from engine element pages and the design's analytic walls: gas vertices within a tolerance of a wall, ring coverage around the tank axis (72 azimuth bins), and liquid regions by a voxel flood fill of the tank minus the gas interior, with vanes as barriers. It reports region volumes and whether each region contains the drain point. The output is a labelled advisory classification with its voxel size, like MD-2 design values. Engine values (energy, volumes, moments) stay authoritative. |
| MR-11 | **Critical fill (F2).** A job brackets the liquid fill fraction. Each round runs N probes in parallel cold engines (default 4) and keeps the sub-interval where the event changes. Events: `severed` (two or more liquid regions), `touches_wall`, `touches_feature`, `centroid_shift`. If one round shows the event changing more than once, the job stops with `non_monotone` and returns every probe; it never guesses. |
| MR-12 | **Research project format v1 (F7).** A research project is a folder with `research.json` (manifest, targets, gates, assumptions, discrepancies), `runs/` (one folder per run plus `ledger.csv`), `data/`, `matlab/`, `figures/` and `reports/`. The files are the truth. The RESEARCH tab views and edits them through a file watcher. A target's status is computed from its result file by `target_evaluate`. Only `review` gates and trace approvals are set by a person in the UI. |
| MR-13 | **MATLAB contract (F8, U-2, U-5).** Each MATLAB script `matlab/<target>.m` reads `data/inputs/<target>.json` and writes `data/results/<target>.result.json` (schema in section 6.4) plus its figures. The agent runs scripts with the MATLAB MCP server's `run_matlab_file`. A small library under `research/lib/matlab/` reads and writes the contract files. No Python mirror is built (U-2). |
| MR-14 | **Figure tracing (F9, U-6).** `research/tools/pdf_figure.py` (PyMuPDF, a development dependency) crops a page region at 300 dpi. `research/lib/matlab/digitize_curve.m` traces a curve by colour mask from a calibration file and writes the trace and an overlay. The user approves the overlay in RESEARCH › Figures, which writes `approved_by` and the time into the target. Each trace records its error against a value stated in the text. |
| MR-15 | **Upkeep by rules (U-8; AG-2's parity test dropped).** The tool catalog is generated: `actions_list` and `action_run` read the live `ActionSpec` registry, so a new action is available to agents with no MCP change. Curated tools are listed in `gui/mcp/tools.csv`. Rules live in `gui/mcp/AGENTS.md`, a pointer in the root `AGENTS.md`, the skill `.claude/skills/evolver-mcp-upkeep/`, and one step in `planning/gui/release-checklist.md`. No CI job and no enforced test. The route and the conformance script exist because every GUI feature has a route (`gui/AGENTS.md`), not as a new enforcement mechanism. |
| MR-16 | **Small-agent execution (U-10).** Each task card touches at most about five files and adds at most about 400 lines. It lists exactly what to read (with search anchors for large files), the interfaces, the commands and the acceptance checks, and it ends with one commit. Files over 600 lines are never read whole. |
| MR-17 | **Third-party material stays out of git.** The thesis PDF and cropped published figures live in `research/veal-2026/source/` and `figures/*/published.png`, which are ignored. Targets cite page and figure numbers and the published values only. |

AG decisions from 2026-10-07 that are kept unchanged: AG-4 (curated tools plus
`action_run`), AG-8 (jobs with progress and cancel), AG-9 (units, changed by
MR-4c), AG-14 (keep core code to Qt 6.4 APIs), AG-15 (catalog versioning).
AG-11 and AG-12 (CAD import) are out of scope here.

## 4. Architecture

```
 MCP client (Claude Code, Claude Desktop, Codex, ...)         MATLAB MCP Core Server
        | stdio JSON-RPC                                              | stdio
 +------v------------------------------+                              v
 | evolver-mcp.exe                     |                         MATLAB R2025b
 |  --mode auto|attach|headless        |                              |
 |  headless: McpServer (core library) |                              |
 |  attach:   line relay ---------+    |                              |
 +--------------------------------|----+                              |
         |                        | per-user pipe + token             |
         | protocol v1            v                                   |
         |              +---------------- evolver-gui ---------------+|
         |              | AutomationHost -> McpServer (same library) ||
         |              |   ShellWorkspace -> Shell::dispatch        ||
         |              |   Agent dock, consent, RESEARCH tab        ||
         |              +--------------------------------------------+|
         v                        |                                   |
 evolver-engine --sandbox -p1  (pool of 1..N, both hosts)             |
                                                                      |
 research project folder  <-------------------------------------------+
   research.json  runs/  data/inputs  data/results  matlab/  figures/  reports/
```

`gui/mcp/` units (all QtCore and QtNetwork; no widgets):

| Unit | Responsibility |
| --- | --- |
| `jsonrpc.*` | Line framing over `QIODevice`, request, response, notification, error codes |
| `mcpserver.*` | Lifecycle, capability negotiation, tools, resources, prompts, logging, progress, cancellation |
| `toolregistry.*`, `tools.csv` | Tool table: name, toolset, schemas, annotations, handler |
| `schema.*` | JSON Schema from `ParamSpec`; output schemas; compact number and table helpers |
| `policy.*` | Roots, budget, path checks, confirmation rules |
| `workspace.h` | The `Workspace` interface (MR-2) |
| `headlessworkspace.*`, `enginepool.*` | Engines with `--sandbox -p1`, warm reuse, budget |
| `jobs.*` | Job records, progress, cancel, wait, persistence |
| `runstore.*` | Run folders, `ledger.csv`, cache key |
| `tools_*.cpp` | Tool handlers grouped by toolset |
| `relay.*`, `discovery.*` | `--mode attach` relay and the discovery file |
| `main.cpp` (`gui/mcp/app/`) | `evolver-mcp.exe` options |

Elsewhere: `gui/research/` (project format, pure), `gui/fluid/orbit.*`,
`gui/fluid/topology.*`, `gui/fluid/criticalfill.*` (pure planner),
`gui/automationhost.*`, `gui/shellworkspace.*`, `gui/agentdock.*`,
`gui/researchpanel.*`, `gui/figurespanel.*`, `gui/connectdialog.*`, and
`research/` at the repository root (tools, MATLAB library, the Veal project).

## 5. Tool catalog

Toolsets: `core`, `design`, `jobs`, `research`, `physics` (default on);
`advanced` and `gui` (on request, or automatically when attached).

| Tool | Toolset | Does | UI location |
| --- | --- | --- | --- |
| `session_open` / `session_close` / `session_list` | core | Open a headless session or name the attached window (`gui`); returns capabilities and budget | Agent dock |
| `engine_command` | core | Run console text; returns outcome, a stdout tail, a transcript link and the revision | Console |
| `engine_cancel` | core | Cancel the running command | Stop |
| `state_get` | core | Energy, area, bodies, quantities and variables, compact | Inspector, Model tree |
| `elements_query` | core | One element page (at most 200), compact or to a file | Inspector element pages |
| `history_get` | core | Recent commands with origins and outcomes | History |
| `design_new` | design | From a template, or an empty design with units | File › New from template |
| `design_get` | design | Outline: features, roles, fluids, acceleration, study, diagnostics (no geometry) | Browser, Properties |
| `design_edit` | design | Typed ops, one Undo entry per call (section 5.1) | Ribbon commands, Properties |
| `design_generate` | design | Generated `.fe` (link), diagnostics, scales | Generate |
| `design_solve` | design | Load and run `fluid_solve` as a job | Solve |
| `results_get` | design | Physical results: bodies, walls, energy, Bond numbers, coefficient used | Results |
| `moments_get` | design | V, M_x, M_y, M_z and centroid per body | Results › Volume moments |
| `topology_get` | design | Section 7.2 classification | Results › Topology |
| `acceleration_compute` | physics | ω, a_gg at a distance, Bo and Bo_gg from orbit inputs | FLUID › Acceleration readouts |
| `scales_compute` | physics | Capillary length, Bond number, σ0 and L0 | FLUID readout |
| `oracle_solve` | physics | Spherical cap, tube meniscus, the gg slot meniscus (G-GG2) | Results › Compare with analytic |
| `sweep_run` | jobs | Grid or zip over runtime or design parameters, cold or warm | STUDY › Sweep › Parameter grid |
| `critical_fill_find` | jobs | MR-11 | STUDY › Sweep › Critical fill |
| `replay_cli` | jobs | Replay a run in a fresh CLI; compare energy at 1e-12 | Results › Replay in CLI |
| `job_status` / `job_wait` / `job_result` / `job_cancel` | jobs | Job control | Agent dock |
| `export_data` | jobs | Tables to CSV and a JSON sidecar | File › Export data |
| `project_open` / `project_create` | research | Open or create a research project | RESEARCH › PROJECT |
| `target_list` / `target_get` | research | Targets with status, gates and evidence | Scoreboard |
| `target_evaluate` | research | Apply a target's gate to its result file | Scoreboard |
| `assumption_add` / `discrepancy_add` | research | Append to the logs | RESEARCH side panel |
| `ledger_query` | research | Filter runs | Open ledger |
| `figure_register` | research | Record crop, trace and replication files for a target | RESEARCH › Figures |
| `report_build` | research | Markdown and HTML report with tables, figures, discrepancies and provenance | REPORT › Build report |
| `actions_list` / `action_run` | advanced | The whole registry with availability and generated schemas | Action search, ActionForm |
| `view_set` / `view_capture` | gui | Standard view or `view_matrix`; framebuffer capture | View cube, View menu |
| `ui_notify` / `ui_ask` | gui | Message in the Agent dock; ask the user | Agent dock |

**Resources:** `evolver://catalog`, `evolver://guide/research`,
`evolver://guide/fluid-statics`, `evolver://guide/matlab-contract`,
`evolver://manual/{page}`, `evolver://project/{path}`,
`evolver://run/{id}/{file}`.

**Prompts:** `replicate-target`, `critical-fill-study`, `gg-tank-setup`,
`matlab-handoff`.

### 5.1 `design_edit` operations

`set_units`, `set_parameter`, `add_fluid`, `set_tension`,
`set_contact_angle`, `set_gravity`, `set_acceleration` (MR-9 block),
`add_feature` (kind, dims, origin, rotation, role, fluid), `update_feature`,
`delete_feature`, `suppress_feature`, `set_role`, `set_mesh`, `set_study`,
`set_fill` (liquid fill fraction of a tank), `move_seed` (gas feature
origin, F5). A call applies all of its ops or none, as one Undo entry. Each
op validates with the same functions the dialogs use; a failed op returns its
index and the message.

## 6. Research project format v1

### 6.1 Layout

```
research/veal-2026/
  research.json            manifest (6.2)
  README.md                what this project is, how to run it
  designs/                 .fe Design documents (embedded design JSON)
  runs/ledger.csv          one row per run
  runs/<run-id>/           model.fe, run.cmd, transcript.txt, results.json, status.json
  data/inputs/<T>.json     inputs for MATLAB target T
  data/results/<T>.result.json
  data/tables/*.csv|*.json Evolver exports for MATLAB (CSV plus sidecar)
  matlab/<T>.m             one script per MATLAB target
  figures/<T>/             published.png (ignored), trace.csv, calibration.json,
                           overlay.png, replication.png, capture-*.png
  reports/replication.md|.html
  source/                  thesis PDF (ignored, MR-17)
```

Shared code lives in `research/lib/matlab/` and `research/tools/`.
`runs/` is ignored except `ledger.csv`.

### 6.2 `research.json`

```json
{
  "kind": "evolver-research-project", "format_version": 1,
  "id": "veal-2026", "title": "Replication: Veal 2026 gravity-gradient thesis",
  "source": {"file": "source/REV-Don-Terry_Veal_Thesis.pdf", "sha256": "<hash>"},
  "budget": {"engines": 4, "job_hours": 6, "disk_gb": 2, "sweep_points": 200},
  "assumptions": [{"id": "A-01", "text": "...", "affects": ["R3.1"]}],
  "discrepancies": [{"id": "D-01", "title": "...", "finding": "...", "plan": "...", "status": "open", "evidence": []}],
  "targets": [{
    "id": "R3.2", "chapter": "3.3.3", "figures": ["3.2", "3.3"], "tool": "evolver",
    "what": "Critical liquid fill of a 9 m sphere under gg",
    "published": {"kind": "interval", "low": 0.69, "high": 0.70},
    "gate": {"kind": "interval_overlap", "tolerance": null, "fixed_at": null},
    "variants": ["published", "hydrostatic"],
    "result": "data/results/R3.2.result.json",
    "status": "not_started", "review": null, "trace": null
  }]
}
```

Gate kinds: `abs`, `rel`, `interval_overlap`, `topology_class`,
`overlay_approved`, `review`. A tolerance is null until the first run and is
then fixed, with the reason recorded in `fixed_at` (repository physics-gate
rule). Statuses: `not_started`, `running`, `matched`, `discrepancy`,
`needs_review`, `blocked`.

### 6.3 Assumptions for Chapter 3 (PDF only)

- A-01: the fluid is LOX at 320 km: ρ = 1141 kg/m³ (thesis §2.3.2),
  σ = 0.0132 N/m (Table 5.3); gas density 0.
- A-02: contact angle 0 on the tank wall; the gas is the evolved body; the
  tank wall is a one-sided constraint (the zero-vane conventions).
- A-03: mesh refined until the critical fill moves less than its tolerance
  between two refinement levels.

### 6.4 MATLAB result file

```json
{
  "kind": "evolver-research-result", "format_version": 1, "target": "R4.1",
  "producer": {"tool": "matlab", "version": "R2025b", "script": "matlab/R4_1.m", "script_sha256": "<hash>"},
  "variant": "eq4_3_area",
  "metrics": {"mape_pct": {"value": 12.0, "unit": "%"}, "rmse": {"value": 0.8, "unit": "in"}},
  "curves": [{"name": "Rup_vs_Rdown", "file": "data/tables/R4_1_curve.csv"}],
  "figures": ["figures/R4.1/replication.png"],
  "notes": "free text"
}
```

The values above show the shape only. Evolver result files use the same
schema with `producer.tool` `evolver`, the run ids, and the engine build.

## 7. Physics

### 7.1 Gravity gradient (F1)

Orbit: ω² = μ/r³ with r = R_body + h. Presets: Earth μ = 3.986004418e14 m³/s²,
R = 6371.0 km; Moon μ = 4.9048695e12, R = 1737.4 km; Mars μ = 4.282837e13,
R = 3389.5 km (the thesis uses 3390 km; a preset field can be edited).
Checks against the thesis: 320 km gives 1.15354e-3 rad/s; Earth 80 km gives
1.21851e-3; Moon 50 km gives 9.2679e-4; Mars 125 km with R = 3390 km gives
9.9307e-4.

Energy (dimensionless, per fluid, MR-9):
Q = B_gg·(−k·s³·a + t·(1/6)·m³·n), so ∇·Q = B_gg·(−3k·s² + (t/2)·m²).
Hydrostatic k = 1/2 gives the potential −(3/2)ω²s², matching Eq. 2.12.
Published k = 1 gives −3ω²s². For the liquid the sign convention is that of
the existing `gravity_<fluid>` instance; follow every place that handles
`gravity_` (search `"gravity_"`, `gravityConstants`, `bodyGravity`,
`Density::Gravity`).

Gates (real engine; tolerance fixed at the first run; fresh CLI replay to
1e-12 relative energy):

- **G-GG0 quadrature.** A gas sphere of radius r_b centred at offset z0 on the
  axis. The `ggrad` quantity must equal ±3k·B·V·(z0² + r_b²/5) within the
  discretization error, which falls at second order over three refinements.
  The sign is fixed by the body's facet orientation and must agree with the
  `gravity_` instance on the same body.
- **G-GG1 wall field.** The same partly filled tank (box, cylinder, sphere and
  capsule) generated with `closeWettedFaces` false and true gives the same
  `ggrad` value at a fixed shape to 1e-10 relative.
- **G-GG2 slot meniscus (decides D-01).** A box thin in y, contact angle 90°
  on all walls, field axis x, walls at x = ±L. The free surface z = f(x) has
  the closed form sin ψ(x) = (B/2)(L²x − x³), so
  Δh = f(L) − f(0) = ∫₀ᴸ tan ψ dx. With B such that max sin ψ is about 0.3,
  the hydrostatic coefficient must reproduce B and the published coefficient
  must reproduce 2B. Δh is measured from vertex heights in element pages.

### 7.2 Topology (F3)

Inputs: the converged state's gas facets and vertices (element pages), the
design's analytic walls (tank SDF, vane polygons) and a drain point (default
the tank bottom along −axis). Outputs:

- `contact`: count of gas vertices with wall distance ≤ 1e-6·R (relative
  tolerance, configurable), per wall.
- `ring`: azimuthal coverage of contact vertices around the tank axis in 72
  bins; `ring_closed` when every bin is filled within one band.
- `regions`: voxel flood fill (default 96³ over the tank bounding box) of
  tank-interior voxels outside the gas, with moves across vane polygons
  blocked; each region's volume (voxel estimate with its voxel size) and
  `has_drain`.
- `severed`: regions with volume above 0.1 % of the tank number two or more.

### 7.3 Critical fill (F2)

Inputs: design, gas body, event, bracket [lo, hi], tolerance, N probes per
round, start (`cold` seed or `warm` from the nearest converged probe),
convergence settings. Each probe sets the gas target volume to
(1 − fill)·V_tank, solves, then evaluates topology. The planner
(`criticalfill.cpp`, pure) picks the next probes. Output: final bracket, all
probes (fill, event, regions, gap, energy, converged, run id) and the volume
check (target against actual gas volume).

## 8. Replication matrix

Tolerances marked "fix at first run" follow the physics-gate rule. Values
come from the thesis text.

| Target | Thesis | Tool | Published | Gate |
| --- | --- | --- | --- | --- |
| R2.1 | Fig. 2.2 | MATLAB | Bo_gg(L) for LOX at 320 km; L* where Bo_gg = 1 | `rel` 1e-9 against the closed form |
| R2.2 | Eqs. 3.11, 5.22-5.24 | MATLAB + `acceleration_compute` | ω = 0.00115, 0.0012, 9.26e-4, 9.93e-4 rad/s | `rel` 1e-3 (thesis rounding) |
| RA.5 | App. A.5 | MATLAB | T ≈ 0.019 N | `rel` 1e-2 |
| R3.1 | Fig. 3.1 | Evolver | 0.1 m: centred bubble, one liquid region; 4.5 m: gas disk, severed | `topology_class` |
| R3.2 | Figs. 3.2-3.3, §3.3.2 | Evolver | 9 m: severed at 0.69, clear at 0.70 | `interval_overlap` |
| R3.3 | §3.3.3 | Evolver | target gas volume 946.7 m³, difference about 1e-13 % | `rel` < 1e-10 |
| R3.4 | Fig. 3.4 | Evolver | capsule 4.5 m vertical at 45 %: disk reaches about sphere height | `review` |
| R3.5 | Fig. 3.5 | Evolver | horizontal capsule at 45 % stays connected; zero-g severs at 0.59 | `topology_class`, `interval_overlap` |
| R3.6 | Table 3.1 | Evolver | zero-g moments about 1e-14 m⁴, V_gas 206.12 m³, centroid 0 | `abs` |M|/(V·R) < 1e-10; D-03 for V |
| R3.7 | Figs. 3.6-3.8 | Evolver | gg: bubble returns to centre; zero-g: stays; CM +0.85 m: bubble moves up | sign of centroid shift + `review` |
| R3.8 | Figs. 3.9-3.11 | Evolver | capsule critical 0.78 (39 % trapped); four vanes give 0.45; full vane 0.025 residual | `interval_overlap` + `review` |
| R3.9 | Figs. 3.12-3.14 | Evolver | horizontal, asymmetric vanes: contact at 0.90 and 0.55 | `review` |
| R4.1 | Figs. 4.3-4.4, Table 4.2 | MATLAB | MAPE 12.35 %, RMSE 0.8292, R_up(1 in) = 4.971 in, digitization error 0.79 % | `abs`: 0.5 MAPE points, 0.01 in |
| R4.2 | Fig. 4.5 | MATLAB | 20-point jagged curve | `overlay_approved` |
| R4.3 | Fig. 4.6, Table 4.3 | MATLAB | Min R_up 2.135, 2.563, 2.479 in for the three property sets | `abs` 0.005 in |
| R4.4 | Figs. 4.7-4.10 | MATLAB | uniform/gg ratio about 6,450; gg choking R_down ≈ 43 in | `rel` 2e-2 |
| R4.5 | Fig. 4.11, Table 4.4 | MATLAB | scaled 4.5 m: choking R_down ≈ 64 in | `rel` 2e-2 |
| R4.6 | Figs. 4.12-4.13, Eq. 4.8 | MATLAB | max R_down 545.9 in at 47.22 in | `rel` 1e-3 |
| R5.1 | Figs. 5.5-5.6 | MATLAB | steady profiles; R0 = 0.57 in stops near x = 105 in | `overlay_approved` |
| R5.2 | Figs. 5.7-5.9 | MATLAB | gg 15 in: shallow negative dR/dx | `review` |
| R5.3 | Figs. 5.10-5.12 | MATLAB | 4.5 m choking: before post end below 0.84 in, partial at 0.95 in, full above 1 in | `abs` 0.02 in |
| R5.4 | Figs. 5.14-5.15 | MATLAB | Lax-Wendroff transient, F_mult 2.5 | `overlay_approved` |
| R5.5 | Figs. 5.16-5.17, §5.8.1 | MATLAB | gg transient; uniform case loses about 20 % volume | `abs` 2 points |
| R5.6 | Fig. 5.18 | MATLAB | 4.5 m, R0 = 23.6 in, 2000 s | `review` |
| R5.7 | Figs. 5.19-5.21 | MATLAB | LLO a_gg about 42 % weaker than LEO; LMO 15 % stronger than LLO; fillet +6.5 % | `abs` 1 point |
| RA.6 | Fig. A.7 | MATLAB | 0.8σ raises R_up(1 in) by about 5,000 % | `review` |
| RA.7 | Figs. A.8-A.9 | MATLAB | 9 m choking R_down ≈ 16 in | `rel` 5e-2 |

Chapter 3 targets run twice, once with `coefficient: published` (to match
the figures) and once with `hydrostatic` (the corrected physics), and the
report shows both.

**After replication (original research enabled by this system):** the full
tidal potential (orbit-normal term); Evolver-computed corner-meniscus tables
A(R), s(R) and dA/dR for real vane-wall angles and contact angles, passed to
the MATLAB 1D models in place of the quarter-circle assumption; Hessian
stability of the disk and toroidal gas topologies (Collicott 2007, App. A.2);
attitude and CM-offset sweeps; exported equilibria as CFD initial conditions.

## 9. UI

Each screen matches an approved mockup. Every control is an `ActionSpec` with
a `commands/coverage.csv` row and a manual anchor.

| Screen (mockup) | Units | Actions and rows |
| --- | --- | --- |
| 1 Agent dock and chip | `agentdock.*`, `agentlog.*` (pure model) | `agent.dock`, `agent.stop`, `agent.pause`, `agent.revoke`; row `automation.agent` |
| 2 FLUID › Acceleration field | Fluid setup section in `fluid/designpanels.cpp` (search `Gravity`), `fluid/accelerationpanel.*`, viewport field-arrow overlay (display only) | `design.gravity` relabelled "Acceleration"; row `design.acceleration` |
| 3 STUDY › Sweep › Critical fill; Results Topology and Volume moments | `fluid/sweeppanel.cpp` mode switch, `fluid/criticalfillpanel.*`, `fluid/resultspanel.cpp` cards | `design.study_critical_fill`; rows `design.critical_fill`, `design.topology` |
| 4 RESEARCH tab and dock | `researchpanel.*`, task entry in `fluid/designworkspace.cpp` (`designTasks`) | `research.open`, `research.new`, `research.report`; row `research.workspace` |
| 5 RESEARCH › Figures | `figurespanel.*` | `research.figures`, `research.approve_trace`; row `research.figures` |
| 6 Consent, Preferences › Automation, Help › Connect an AI agent | `consentdialog.*`, preferences page, `connectdialog.*` | `automation.preferences`, `help.connect_agent`; row `automation.connect` |

## 10. Phases

| Phase | Tasks | Deliverable | Depends on |
| --- | --- | --- | --- |
| P0 | 1-2 | Research project scaffold, upkeep rules | none |
| P1 | 3-13 | MCP core headless: build targets, framing, registries, server, policy, sandbox, pool, stdio host, engine and registry tools, conformance | P0 |
| P2 | 14-17 | Design operations and tools, generate, apply, results | P1 |
| P3 | 18-24 | Jobs, run store and cache, sweeps, export, CLI replay, critical-fill planner and tool (Task 24 after Task 32) | P2 |
| P4 | 25-30 | Acceleration block, orbit presets, generator, wall fields, gates G-GG0-2, physics tools | Tasks 25-29 none (parallel to P1); Task 30 needs P1 |
| P5 | 31-33 | Topology classifier, element-page acquisition and `topology_get`, `moments_get` | Task 31 none; Tasks 32-33 need P2 |
| P6 | 34-37 | Research library and tools, MATLAB contract, figure tools | Task 35 needs P1 and Task 19 |
| P7 | 38-45 | Attach, ShellWorkspace, consent and preferences, Agent dock, Acceleration UI, Critical fill and results UI, RESEARCH tab, Figures, Connect dialog | P2-P6 |
| P8 | 46-50 | Campaign: vane spike and designs, Chapter 3 runs, MATLAB Chapters 2, 4 and 5 and the appendix, report | P3-P7 |
| P9 | 51-54 | Same-output and attach routes, docs and skills, package, optional 2026-07-28 support | all |

Checkpoints for user approval: after Task 13 (headless server works end to
end), after Task 29 (gravity-gradient gates, including D-01), after Task 45
(UI captures at scale 1, 1.5 and 2), and after Task 50 (replication report).

## 11. Verification

- Unit tests (`evolver-gui-unit`) for every pure unit: framing, server,
  registry, schema, policy, planner, orbit, topology, research format.
- `gui/mcp/python/test_mcp.py` with the official Python SDK client (1.27.1)
  over stdio: list, call each tool on fixtures, progress, cancellation,
  errors, and `fe/cube.fe` `g 10; r; g 10` matching a fresh CLI at 17 digits.
- Engine `--sandbox`: each refused path returns a recoverable error, the
  capability reads `disabled`, and the CLI smoke output is unchanged.
  Protocol CTest, the mock harness and `test_real_engine.py` pass.
- Physics routes: `--verify-fluid-gg` (G-GG0-2, CLI replay), and a topology
  case set (centred bubble, spanning disk, vane barrier).
- Real-window routes: `--verify-agent-attach`, `--verify-acceleration-ui`,
  `--verify-critical-fill`, `--verify-research-ui`. Each is appended once to
  `regression-routes.txt`.
- Same output (Task 51): for templates 01-15 and the replication designs,
  `HeadlessWorkspace` and `ShellWorkspace` generate identical bytes.
- The campaign itself (Tasks 46-50) is the system test: each target's gate
  result is evidence.

## 12. Upkeep rules (U-8)

These rules go into `gui/mcp/AGENTS.md` (Task 2) and are repeated in the
upkeep skill:

1. A new or renamed `ActionSpec` needs no MCP change; check that
   `actions_list` shows it. A removed action is a major catalog change
   (AG-15).
2. A new `FluidDesign` field: add a `design_edit` op or extend an existing
   one, and add it to `design_get`'s outline.
3. A change to results, report parsing or units: update `results_get`'s
   output schema and bump the catalog minor version.
4. A new protocol state field: decide whether `state_get` shows it compactly.
5. A new generator energy or body-force method: add it to the provenance in
   results and to `evolver://guide/fluid-statics`.
6. Before a release, run `test_mcp.py` and the MCP routes (one line in
   `planning/gui/release-checklist.md`).
7. A change to `research.json` is a format change: bump `format_version`
   and keep reading version 1.

## 13. Risks

| Risk | Mitigation |
| --- | --- |
| D-01 is a real factor of 2 | Gate G-GG2 settles it with a closed form; both variants are reported; the user tells the author |
| Vane geometry cannot be read precisely from the figures | Task 46 spike; record assumptions; `review` gates for vane targets |
| PDF-only inputs make Chapter 3 numbers approximate | Assumptions, a σ and ρ sensitivity sweep, interval gates |
| Topology from voxels misclassifies thin liquid films (Fig. 3.3a) | Voxel size reported; refine the voxel grid near the gas; contact count as a second signal; `review` gate where films are thinner than two voxels |
| MCP revisions change | Thin JSON-RPC, explicit sessions (MR-3), Task 52 |
| Small agents lose context on long tasks | Cards cap files and lines; anchors instead of whole files; checkpoint packets |
| Engine pool contention with the user's engine | Pool engines are separate processes; the GUI engine is used only for `session: gui` |
| MATLAB licence or startup time | The MATLAB server keeps one session; scripts are independent of the agent |
| Copyrighted figures in git | MR-17 ignores them |

## 14. Open items

1. Record D-214 when this plan is approved.
2. Implementation branch: `mcp-research` from `main`.
3. Tell the thesis author about D-01 after Task 30 confirms or rejects it.
