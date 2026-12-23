# Capillary channels: task cards

Prepared 2026-10-23 for [the plan](2026-10-23-capillary-channels-plan.md).
Each `### Task N:` block is one session for one small-context agent (Codex GPT
sol 6.1 at medium effort, or Claude). Extract a block with:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/fluid/archive/2026-10-23-capillary-channels-tasks.md -Workspace .sdd/capillary-channels
```

The script appends the Global Constraints below to every brief. The
controller, implementer, campaign and reviewer prompts are in
[capillary-channels-prompts.md](capillary-channels-prompts.md).

Tiers: **A** transcribe (exact interface, code and tests given), **B**
integrate (bounded wiring with anchors), **C** judgment (needs high effort or
Opus; split at its numbered steps if it grows past about 400 lines).

## Global Constraints

**Scope and branch.**

- Work on branch `capillary-channels` (the controller creates it from
  `mcp-research` after the user has committed their Task 43 work). One card
  per session, one commit per card with the card's message. Never push,
  merge, publish, install or uninstall.
- Do only what the card says. Do not refactor, reformat or rename outside it.
  If the card is wrong about an interface, stop and report NEEDS_CONTEXT with
  the path, symbol and diagnostic. Do not redesign an accepted decision
  (D-nnn, MR-n or CC-n).

**Reading limits (small context).**

- Read the card's listed files only, in batches of at most 600 lines. Never
  read these whole: `gui/actions.cpp`, `gui/shell.cpp`,
  `gui/fluid/generator.cpp`, `gui/fluid/designpanels.cpp`,
  `gui/fluid/designworkspace.cpp`, `gui/fluid/designpanel.cpp`,
  `gui/main.cpp`, `gui/CMakeLists.txt`, `gui/authoring/modeldocument.cpp`,
  `src/*.c`. Find the place with `rg -n '<anchor>' <file>` and read about 80
  lines around it.
- Line numbers in cards refer to `mcp-research` at `f7226210` and may have
  moved. Search for the quoted anchor text instead.
- Keep tool output small: build logs to a file, then show errors and the last
  40 lines. Keep exit codes.

**Rules from the repository (do not break).**

- The engine is the only numerical authority (D-003). Numbers come from the
  state route, element pages or engine transcripts, never from snapshot
  floats. Classifier and event results are advisory (CC-8).
- Every model command goes through `Shell::dispatch` in the GUI or
  `Workspace::submit` in MCP code. Every Design change goes through
  `Shell::applyDesignEdit` in the GUI or `Workspace::replaceDesign`.
- Protocol v1 is frozen. This plan adds no protocol field.
- No new third-party dependency in shipped code.
- C++17, Qt 6.8.3 APIs that also exist in Qt 6.4. Match the style of the
  surrounding file (the fluid sources are dense; keep that density).
- Source lists. New pure files under `gui/fluid/` that the generator, the
  MCP server or tests need go in `EVOLVER_MCP_SOURCES` with
  `list(APPEND EVOLVER_MCP_SOURCES fluid/<name>.cpp)` (compiled into
  `evolver-gui`, `evolver-gui-unit` and `evolver-mcp`), next to the line
  `list(APPEND EVOLVER_MCP_SOURCES fluid/topology.cpp)`. A new unit suite is
  `target_sources(evolver-gui-unit PRIVATE tests/test_<name>.cpp)`. GUI-only
  files (panels, dialogs, verify routes) go in `evolver-gui`'s list, like
  `target_sources(evolver-gui PRIVATE fluid/criticalfillpanel.cpp verify_criticalfill.cpp)`.
  Never put an existing source into `EVOLVER_MCP_SOURCES`.
- New `FluidDesign` JSON keys are written only when they differ from their
  default. Generated datafile bytes for existing designs and templates 01-15
  must not change unless the card says so. Every card that touches the
  generator runs the existing `generator` and `templates` unit suites.
- Physics changes need a real-engine known-solution gate with its tolerance
  fixed at the first run (written into the card's `checks.txt` with the
  reason) and a fresh CLI replay at 1e-12 relative energy.
- Real-window routes run off the desktop:
  `-qwindowgeometry 1600x960+-4000+-4000`. Never use the offscreen or minimal
  Qt platform or the mock engine for a real-graphics or real-engine check.
- PDFs and cropped published figures are never committed (MR-17).

**Evolver language traps (from `fe/vanetank.fe` work).**

- `#define` works in the datafile header but not after `read`; use
  `parameter`s for anything procedures use.
- Identifiers are case-insensitive; a function `vdepth` collides with a
  parameter `VDEPTH`. Single letters (f, k, n, …) are commands: never use
  them as names.
- Inside a procedure, a `}` block followed by another statement needs `;`.
- Piped scripts must end with `q` twice, and every CLI run uses a timeout.
- One-sided (`NONNEGATIVE`) constraints act on vertices only: an edge can
  cross a thin wall between two guarded vertices.

**Builds (PowerShell, repository root).**

Engine and CLI (TDM-GCC 10.3 on PATH, separate cache):

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2 *> build-native/build.log; $LASTEXITCODE
```

GUI, unit tests and `evolver-mcp` (Qt kit, separate cache):

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-mcp-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DEVOLVER_BUILD_MCP=ON" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-mcp-gui --parallel 4 *> build-mcp-gui/build.log; $LASTEXITCODE
```

One suite while iterating: `build-mcp-gui/gui/bin/evolver-gui-unit.exe <suite>`.
All suites before the commit: `ctest --test-dir build-mcp-gui -R gui-unit --output-on-failure`.
Tests use `UNIT_SUITE(name)` and `u.check(condition, "message")` from
`gui/tests/unit.h`.

A route: `build-mcp-gui/gui/bin/evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine build-native/bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-<route> <DIR>`.
Register a new route by copying the `--verify-critical-fill` pattern at its
four anchors in `gui/main.cpp` (`verifyCriticalFillDir` declaration, option
parse, the `argv` list near `"--verify-critical-fill"`, and the
`QTimer::singleShot` call) and add the route name to
`planning/gui/validation/regression-routes.txt`.

A CLI run: `$env:EVOLVERPATH="$PWD/fe;$PWD/doc"; build-native/bin/evolver.exe -x -f <cmd> <fe>`
with input ending `q` twice, inside `Start-Process … -Wait` or a job with a
timeout.

**Status words.** DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT, BLOCKED. Report to
`.sdd/capillary-channels/task-N-report.md`: files changed, checks run with
results, anything not run and why. A check not run is NOT RUN, never PASS.

**Evidence.** Compact text only, in
`planning/fluid/validation/cc-task-N/checks.txt`. Raw logs, transcripts and
captures stay in the build tree, except where a card names a committed
reference datafile.

**Phase gates (memory rule for this repository).** Per card: its unit suite,
all suites and the builds. Per phase: only the new or changed routes, plus
for UI phases a visual route with full-window captures, then stop for the
user's screenshot approval. The full regression batch, numerics and the
package run once, in Task 52.

## Phase CC0: scaffold

### Task 1: Decision D-223 and the Jaron 2008 research scaffold

Tier B. Size: about 6 files, no code.

Read: plan sections 0 (with 0.1), 2.3 to 2.6, 3 and 7; `research/README.md`;
`research/veal-2026/research.json` lines 1-160 (format only);
`planning/gui/DECISIONS.md` (the last 40 lines);
`planning/gui/STATUS.md` (the first 20 lines).

The three source PDFs are already in `research/jaron-2008/source/` (ignored
by `research/.gitignore`). Check their SHA-256 against plan section 0.1 with
`Get-FileHash`. Never stage them.

Create:

- `research/jaron-2008/README.md`: the three citations (the paper: J. M.
  Jaron and S. H. Collicott, "Two-phase Static Capillary Phenomena in
  Flattened Tubes", 46th AIAA Aerospace Sciences Meeting, AIAA 2008-826, DOI
  10.2514/6.2008-826; the thesis: J. M. Jaron, "Static Two-Phase Solutions
  in a Laterally-Compressed Circular Cylinder in Zero Gravity", M.S. thesis,
  Purdue University, August 2007; the circular-tube paper: S. H. Collicott,
  W. G. Lindsley and D. G. Frazer, "Zero-gravity liquid-vapor interfaces in
  circular cylinders", Phys. Fluids 18, 087109 (2006), DOI
  10.1063/1.2345026); the course problem text (Problem 5 verbatim from plan
  section 0); Collicott's guidance U-7 to U-12 (plan section 0) in one line
  each; the local file names and hashes from plan section 0.1, with the note
  that `source/` is never committed; the thesis page offsets (PDF page =
  thesis page + 12 for pages 1-70, + 13 for 71-72, + 14 for Appendix A,
  73-121); the paper-to-thesis figure map (plan 2.4); the target scopes
  (plan section 7) with the deferred IDs listed and not created; the run
  order (Tasks 47-51, with the existence review after Task 49).
- `research/jaron-2008/research.json`: `kind` `evolver-research-project`,
  `format_version` 1, `id` `jaron-2008`, `title`, `source`
  (`{"file": "source/jaron-collicott-2008.pdf", "sha256": "<paper hash>"}`),
  an added `sources` array with one object per PDF (`role` `paper`,
  `thesis` or `circular`, `file`, `sha256`, `citation`; the thesis also has
  `page_offsets` `[[1, 70, 12], [71, 72, 13], [73, 121, 14]]`), `budget`
  (engines 6, job_hours 24, disk_gb 8, sweep_points 20000; one elliptic
  existence stage is about 32 jobs per AR, 4 families × 8 angles, of 40-60
  points), assumptions A-01 to A-11 (plan section 7, with `affects` lists),
  discrepancies D-01 to D-13 (plan 2.3; `status` `resolved` for D-04 and
  D-05 with the thesis evidence as text, `open` for the rest), and one
  target per row of plan section 7 whose scope is not `deferred` (31: J-01
  to J-06, J-08 to J-12, J-14, J-16, C-01 to C-07, P5-1 to P5-6, T-1 to
  T-5) with `id`, `scope` (`validate`, `compare` or `review`; an added key
  the library preserves), `section`, `figures` (thesis figures written
  "thesis Fig. 5.18", 2006 paper figures "PoF Fig. 16"), `tool`
  (`evolver`), `what`, `published`
  (`{"kind": "text", "text": "..."}`; for J-01 and J-02 the wetting
  formulas as text: "V_min = 2πR³(1−sinθ)/cosθ − (2π/3)R³(2−3sinθ+sin³θ)/cos³θ
  for 0° < θ ≤ 90°" and "E = A_FS − A_WS cosθ, A_FS = 4πR²/(1+sinθ),
  A_WS = 4πR²(1−sinθ)/cosθ for 0° < θ ≤ 90°"; for C-07 also "θ = 20°, R = 1:
  V_min = 1.840259, E_min = 1.095353, E(5) = −4.843018, E(2.5) = −0.144555
  (computed; the 2006 paper prints −5 and −0.2, D-12)"; for the other
  targets the plan section 7 reference text), `gate` (`kind` `trace` for
  J-03, J-04, J-05 and C-01 to C-05; `numeric` for J-01, J-02, C-07 and
  P5-1; `claim` for J-14 and C-06; `review` for every `compare` and
  `review` target; `tolerance` null; `fixed_at` null), `variants` `[]`,
  `result` `data/results/<id>.result.json`, `status` `not_started`,
  `review` null, `trace` null.
- Empty folders with `.gitkeep`: `designs/`, `data/inputs/`,
  `data/results/`, `data/tables/`, `figures/`, `reports/`; and
  `runs/ledger.csv` with the header line of `research/veal-2026/runs/ledger.csv`.

Modify:

- `planning/gui/DECISIONS.md`: append D-223 "Capillary channels" adopting
  CC-1 to CC-22 by reference to the plan, with the user's choices U-1 to U-6
  (U-2 with its 2026-10-24 update, U-1 and U-3 with their 2026-10-29
  notes) and Collicott's guidance U-7 to U-12.
- `planning/gui/STATUS.md`: one short paragraph at the top: plan approved,
  Task 1 done, Task 2 next.

Check: `py -3 -I -c "import json;d=json.load(open('research/jaron-2008/research.json',encoding='utf-8'));print(len(d['targets']),len(d['assumptions']),len(d['discrepancies']),len(d['sources']))"`
prints `31 11 13 3`. Open the project once with the MCP `project_open` tool
(or the RESEARCH tab) to show that format 1 loads with the added `sources`
key. `git diff --check`. `git status` shows no ignored file staged.

Commit: `docs(research): scaffold the Jaron 2008 replication and adopt D-223`

## Phase CC1: engine spike and geometry core

### Task 2: Engine spike: prism level-set walls in hand-written datafiles

Tier C. Size: 3 datafiles, 1 command script, evidence. No product code.

Purpose: prove on the real engine, before any product code, that the plan
section 4.2 level sets and section 4.3 edge fields work: energy and volume
at load, convergence with contact lines crossing segment joins, `hessian`,
`eigenprobe` and `ritz`, and the one-sided guard. `src/eval_all.c` and
`src/eval_sec.c` have `MAXIMUM_`, `MINIMUM_`, `COND_*` and `ATAN2_` cases, so
this is expected to pass; the spike records the evidence and the edge
orientation rule that Task 9 needs.

Read: plan 4.1-4.4; `reference/collicott-guide/ch10-11-curved-walls-nonnegative.md`
and `ch04-wetting-energy.md` (constraint `energy`/`content` and
`nonnegative` syntax); `fe/mound.fe` (whole; small).

Create (tube axis along z, so U = x, V = y, w = z, a = (0, 0, 1)):

1. `fe/channel-stadium.fe`. Parameters: `ar := 1.5`, `re := pi/(2*(ar-1)+pi)`,
   `lf := (pi - pi*re)/2`, `th := 60` (degrees), `eps2 := 1e-24`.
   `symmetric_content`. Constraint 1 (contact), formula
   `re - sqrt((x-maximum(minimum(x,lf),-lf))^2 + y^2 + eps2) = 0`, with
   `energy` e1..e3 equal to −cos(th·π/180)·G·t̂ with G = z and
   t̂ = n̂ × a = (n_y, −n_x, 0), n̂ = (Pc/ρ, y/ρ, 0),
   Pc = x−maximum(minimum(x,lf),−lf), ρ = sqrt(Pc²+y²+eps2); and `content`
   c1..c3 equal to G·t̂ with G = z·(x·Pc/ρ + y·y/ρ)/3. Constraint 2:
   `nonnegative`, same formula. A plug seed: two rings of 96 vertices on the
   profile at z = ±ℓ/2 (`constraint 1`), one centre vertex per ring, fan
   facets oriented outward, one body with `volume` A_poly·ℓ where ℓ = 1.
   Compute every vertex coordinate in the datafile with expressions of the
   parameters (no typed decimals beyond the parameters).
2. `fe/channel-ellipse.fe`: same with the ellipse closed form of plan 4.2,
   `a_e := pi/(2*ellipticE(1-1/ar^2))`, `b_e := a_e/ar`, and
   `print ellipticE(0.5)` in the command script to record the argument
   convention (1.3506438810476755 means m).
3. `fe/channel-stadium-sector.fe`: the stadium written in the general sector
   form of plan 4.2 (four `?:` pieces selected on `atan2(y,x)`).
4. `planning/fluid/validation/cc-task-2/spike.cmd`: for each file, print
   `total_energy` and `body[1].volume` at load, the expected values computed
   in the script from the polygon (2·A_poly − cos θ·P_poly·ℓ and A_poly·ℓ),
   then `r; g 50; r; g 100; hessian; hessian`, the energy, the count of ring
   vertices with |x| > lf (proves seam crossing at th := 30), `eigenprobe 0`,
   `ritz(-1e-3,6)` and `print eigenvalues[1]` to `[6]`.
5. Guard check: in `fe/channel-stadium.fe` add a second body option (a
   comment-switched block) of a free closed sphere near the bottom flat with
   all vertices on constraint 2 only; grow its volume with
   `body[2].target := …` in steps; record the minimum f over its vertices
   (must stay ≥ −1e-8).
6. Gap energy (plan CC-21, U-10; `reference/collicott-guide/ch10-11-curved-walls-nonnegative.md`
   §10.1). In `fe/channel-ellipse.fe`, declare constraint 1 `convex` (never
   constraint 2, the guard) and add `GAP_CONSTANT 1` to the header. In
   `spike.cmd`: print the energy at load and after `g 100` with the gap on;
   show that `hessian` then fails with engine error 1604 ("Cannot do gap
   energy Hessian"); run `gap_constant := 0`, `g 5`, `hessian`,
   `eigenprobe 0` and `ritz(-1e-3,6)`; then `gap_constant := 1`, `g 5`.
   Record the energy and λ₁ to λ₆ at each stage. Also try `print
   gap_energy.value` and, if that fails, the value after
   `convert_to_quantities` (record which way, if any, gives the gap term
   alone). Repeat the plug at th := 30 with ring sizes 24, 48 and 96, gap 0
   and gap 1, against the smooth value 2πab − cos θ·P·ℓ (P = 4a·E(m)).

Steps: run each file with the CLI (`-x`, timeout 300 s). If an energy or
volume differs at load by the sign of the wall term, flip that integrand and
record the rule. Do the same for `th := 80` (wetting only, U-7).

Write `planning/fluid/validation/cc-task-2/checks.txt`: per file, energy and
volume at load vs expected (relative error), converged energy, seam
crossings, eigenprobe counts, the six eigenvalues, guard minimum f, the
orientation rule ("energy e = −cos θ·G·t̂ and content c = +G·t̂ give the
expected values", or the flipped version), the ellipticE convention,
whether `maximum`, `minimum`, `?:` and `atan2` worked with `hessian`, and
the step 6 table: energy error against the smooth value for gap 0 and gap 1
at each ring size, the error 1604 text, and the energy and eigenvalue shift
from gap 1 to gap 0.

Done when: all three forms load within 1e-3 relative of the polygon
expectations at 96 vertices per ring, converge, and run `hessian`,
`eigenprobe` and `ritz` without errors (with the gap off, step 6); or the
report is BLOCKED with the
failing construct and its error text (the controller then records a ruling
per plan section 9).

Commit: `test(fluid): spike prism level-set walls on the engine`

### Task 3: Ellipse sketch entity

Tier B. Size: about 5 files, 250 lines.

Read: `gui/fluid/sketch.h` (whole); `rg -n "Circle" gui/fluid/sketch.cpp`
and 40 lines around the JSON read and write of an entity;
`gui/fluid/profiles.h` (whole); `rg -n "EntityKind::Circle" gui/fluid/profiles.cpp gui/fluid/sketchsolver.cpp gui/fluid/sketchgeom.cpp`
and 30 lines around each hit; plan CC-19.

Implement:

- `sketch.h`: `enum class EntityKind { Line, Arc, Circle, Spline, Ellipse };`.
  An ellipse uses `centre` (point id), `a` (point id at the end of the major
  semi-axis) and `radius` (minor semi-axis b > 0). JSON kind `"ellipse"`;
  read refuses b ≤ 0, a missing centre or axis point, or b greater than the
  major radius ("the minor radius must not exceed the major radius").
- `profiles.h`: `ProfileSegment` gains `double minor = 0; QPointF axis{1, 0};`
  (unit major-axis direction). A closed ellipse is one segment of kind
  Ellipse with `centre`, `radius` = major radius A, `minor` = B, `axis`;
  `a == b` = the point at parameter 0. `profilePoint(p, t)` for t in [0, 1]
  is `centre + axis·A·cos(2πt) + axisPerp·B·sin(2πt)` (axisPerp = axis rotated
  +90°, `ccw` flips the sign of the sine term); `profileDerivative` is its
  derivative; `profileSweep` returns 2π; `segmentLength` is
  4A·E(1 − B²/A²) evaluated with the AGM in a local helper (no dependency
  on Task 4).
- `profiles()` treats an Ellipse entity like a Circle (a closed loop by
  itself).
- `sketchsolver.cpp`: unknowns are the centre and axis points (existing
  point unknowns) and `radius` (b), like a circle's radius. `Radius` on an
  ellipse constrains b; `Distance` between centre and axis point is the major
  radius (existing). `PointOnEntity` on an ellipse: (P/A)² + (Q/B)² − 1 = 0.
  `Tangent`, `Equal` and `Concentric` with an ellipse are refused with
  "not supported for ellipses yet".
- Extruding a closed ellipse as a capped solid makes one lateral
  `SurfaceType::Freeform` patch face (copy the Spline branch in
  `sketchSolid`, using `profilePoint`), so solids, display and volume work.
  Wetting it stays refused as for splines; Tube walls (Task 7) use the prism.

Tests: new suite `ellipse` in `gui/tests/test_ellipse.cpp`: JSON round trip
keeps `"ellipse"` and b; a malformed b is refused; `profilePoint` at t = 0
and 0.25 for A = 2, B = 1, axis rotated 30°; `segmentLength` for A = 2,
B = 1 is 9.688448220547675 to 1e-12 relative; solving a Radius 0.5 and a
Distance 1.5 sets b and A; an extruded ellipse solid has volume π·A·B·L to
1e-9 relative.

Check: the `ellipse`, `sketch`, `profiles` and `fluiddesign` suites; all
suites; `git diff --check`.

Commit: `feat(fluid): add the ellipse sketch entity`

### Task 4: Advisory elliptic integrals and sketch measures

Tier A. Size: 3 files, about 120 lines.

Read: `gui/fluid/evaluator.h` and `evaluator.cpp` (whole; small);
`rg -n "if(args.size()==1)" gui/authoring/modeldocument.cpp` and 50 lines
around it; `rg -n "ellipticE" gui/authoring/expression.cpp` (3 lines).

Implement:

- In the advisory evaluation of `gui/authoring/modeldocument.cpp` (the
  unary table), add `elliptick` and `ellipticE` with the engine's convention
  (parameter m = k², `src/userfunc.c`), computed by the AGM:

```cpp
static double ellipticKValue(double m) { if(!(m<1)) return NAN; double a=1,b=std::sqrt(1-m); for(int i=0;i<40&&std::fabs(a-b)>1e-16*a;++i){const double t=(a+b)/2;b=std::sqrt(a*b);a=t;} return M_PI/(2*a); }
static double ellipticEValue(double m) { if(m==1) return 1; if(!(m<1)) return NAN; double a=1,b=std::sqrt(1-m),c=std::sqrt(m),sum=c*c/2,p=0.5; for(int i=0;i<40&&std::fabs(c)>1e-16;++i){const double t=(a+b)/2;c=(a-b)/2;b=std::sqrt(a*b);a=t;p*=2;sum+=p*c*c;} return ellipticKValue(m)*(1-sum); }
```

  (keys are lower case because `f` is lower-cased there: `"elliptick"`,
  `"elliptice"`).
- `gui/fluid/evaluator.cpp`: add `elliptick` and `elliptice` to `allowed`.
- New `Evaluator::withMeasures(const FluidDesign &)` is not added; instead a
  free function in a new pair `gui/fluid/reportscales.h/.cpp`:

```cpp
// CC-13: area_<sketch> and perimeter_<sketch> for every closed sketch profile
// (outer loop minus holes for area; outer loop for perimeter), SI converted
// to design length units. Names are identifier(sketch.name), lower case.
QMap<QString,double> sketchMeasures(const FluidDesign &, QStringList *errors);
// The design with those measures appended as parameters, for evaluating
// report-scale expressions only.
FluidDesign withMeasureParameters(const FluidDesign &, const QMap<QString,double> &);
```

  Identifier rule: lower case, every run of characters outside
  `[a-z0-9_]` becomes `_`, a leading digit gets `s_` in front.

Tests: suite `reportscales` in `gui/tests/test_reportscales.cpp`:
`ellipticE(0.5)` = 1.3506438810476755, `ellipticK(0.5)` = 1.8540746773013719,
`ellipticE(0)` = `ellipticK(0)` = π/2, all to 1e-14 relative through
`Evaluator::value`; a stadium sketch (Slot, centres ±0.5, radius 0.5) gives
`area_<name>` = 1 + π/4 and `perimeter_<name>` = 2 + π to 1e-9 relative;
an ellipse A = 2, B = 1 gives area 2π and perimeter 9.688448220547675;
`sqrt(area_tube/pi)` evaluates through `withMeasureParameters`; a sketch
dimension that names `area_tube` is still refused as an undefined name.

Check: `reportscales`, `evaluator` suites; all suites.

Commit: `feat(fluid): add elliptic integrals and sketch measures to the evaluator`

### Task 5: Prism profile with closed-form level sets

Tier A. Size: 3 files, about 350 lines.

Read: plan 4.1, 4.2 and CC-3; `gui/fluid/profiles.h`; `gui/fluid/wallfields.h`;
`gui/fluid/geometry.h`.

Create `gui/fluid/prismwall.h`:

```cpp
#pragma once
#include "profiles.h"
#include <array>
#include <memory>
namespace Fluid {
// CC-2/CC-3: the lateral wall of an extruded closed profile, liquid inside.
// SI lengths; (u, v) are sketch-plane coordinates about c.
struct PrismProfile {
    enum class Shape { Circle, Slot, Ellipse, RoundedRect, Sectors };
    Shape shape = Shape::Circle;
    Vec3 c, eu{1,0,0}, ev{0,1,0}, a{0,0,1};
    QPointF m;                 // shape centre in (u, v)
    QPointF delta{1, 0};       // unit shape axis in (u, v)
    double r = 0;              // circle, slot and corner radius
    double halfLength = 0;     // slot: half the distance between cap centres
    double A = 0, B = 0;       // ellipse semi-axes; rounded-rectangle half sizes
    QVector<ProfileSegment> segments;   // CCW, SI
    QVector<double> sectorAngles;       // Sectors (Task 6)
    QStringList patchNames;             // see patchNames table
    QVector<int> patchKinds;            // 0 flat, 1 cap, 2 end, 3 side
    QVector<int> sharpCorners;          // segment starts with a tangent jump > 1 degree
    bool infinite = true; double w0 = 0, w1 = 0;
    double inradius = 0;
};
enum PatchKind { PatchFlat = 0, PatchCap = 1, PatchEnd = 2, PatchSide = 3 };
// Recognises Circle, Slot, Ellipse and RoundedRect; anything else is an
// error until Task 6 adds Sectors. Holes are refused.
std::optional<PrismProfile> prismProfile(const Profile &, const PlaneFrame &, double unitLength, QStringList *errors);
double prismValue(const PrismProfile &, const Vec3 &x);                 // SI, positive inside
Vec3 prismNormal(const PrismProfile &, const Vec3 &x);                  // liquid outward unit normal
QString prismFormula(const PrismProfile &, double scale);               // f in model units; text of the left side only
std::array<QString,3> prismNormalText(const PrismProfile &, double scale);
QString prismAxialText(const PrismProfile &, double scale);             // w in model units
int prismPatch(const PrismProfile &, const Vec3 &x);
bool prismOppositePatches(const PrismProfile &, int i, int j);         // both flat or side, normals dot < -0.99
Vec3 prismPoint(const PrismProfile &, double sFraction, double w);       // on the wall; sFraction of the perimeter, CCW from patch 0's start
double prismArea(const PrismProfile &);
double prismPerimeter(const PrismProfile &);
}
```

Patch order (fixed): Circle `wall`(cap); Slot `flat -v`, `cap +u`,
`flat +v`, `cap -u`; Ellipse `end +u`, `side +v`, `end -u`, `side -v`
(an ellipse point with parametric angle t is an end when |cos t| ≥ cos 45°);
RoundedRect `flat -v`, `corner +u-v`, `flat +u`, `corner +u+v`, `flat +v`,
`corner -u+v`, `flat -u`, `corner -u-v`. "+u" means along +δ, "+v" along δ⊥.

Recognition rules (relative tolerance 1e-9 of the profile size): one Circle
segment; one Ellipse segment; four segments alternating line, arc with equal
radii, tangent joins and parallel lines → Slot (m = midpoint of the arc
centres, δ = unit(c2 − c1), halfLength = |c2 − c1|/2); eight segments
alternating line, arc with equal radii, tangent joins and lines pairwise
perpendicular → RoundedRect (δ along the first line; A = max |P| of the arc
centres + r, B = max |Q| + r). Holes: error "a Tube wall profile cannot have
holes". Other shapes: error "profile shape not supported yet" (Task 6
replaces this with Sectors).

Value and normal (plan 4.2), with (P, Q) from (U, V) and eps2 = 1e-24 times
the square of the length unit in use:

```cpp
static QPointF pq(const PrismProfile &p, double U, double V) { const double du=U-p.m.x(),dv=V-p.m.y(); return {p.delta.x()*du+p.delta.y()*dv,-p.delta.y()*du+p.delta.x()*dv}; }
static double clampTo(double x,double h) { return x-std::max(std::min(x,h),-h); }
double prismValue(const PrismProfile &p,const Vec3 &x) {
    const Vec3 d=x-p.c; const auto q=pq(p,dot(p.eu,d),dot(p.ev,d)); const double P=q.x(),Q=q.y(); const double e2=1e-24*std::max(1.0,p.r*p.r+p.A*p.A);
    switch(p.shape) {
    case PrismProfile::Shape::Circle: return p.r-std::sqrt(P*P+Q*Q+e2);
    case PrismProfile::Shape::Slot: { const double pc=clampTo(P,p.halfLength); return p.r-std::sqrt(pc*pc+Q*Q+e2); }
    case PrismProfile::Shape::Ellipse: return std::min(p.A,p.B)*(1-std::sqrt(P*P/(p.A*p.A)+Q*Q/(p.B*p.B)+e2));
    case PrismProfile::Shape::RoundedRect: { const double pc=clampTo(P,p.A-p.r),qc=clampTo(Q,p.B-p.r); return p.r-std::sqrt(pc*pc+qc*qc+e2); }
    case PrismProfile::Shape::Sectors: return sectorValue(p,P,Q);   // Task 6; until then return NAN
    }
    return NAN;
}
```

`prismNormal` follows the plan 4.2 table and maps (nP, nQ) back to 3D as
`(nP·δ_u − nQ·δ_v)·eu + (nP·δ_v + nQ·δ_u)·ev`. `prismFormula` and
`prismNormalText` write the same expressions as Evolver text in model units:
every length constant multiplied by `scale`, numbers with
`QString::number(v, 'g', 17)`, `max`/`min` as `maximum(a,b)`/`minimum(a,b)`,
U and V as `(eux*(x-cx)+euy*(y-cy)+euz*(z-cz))` with the numbers substituted
and zero terms omitted. `prismAxialText` is the same for w with a.

Tests: suite `prismwall` in `gui/tests/test_prismwall.cpp`:

- recognition of a slot sketch (centres (±0.6, 0), radius 0.4), an ellipse,
  a circle and a rounded rectangle; a triangle reports the "not supported
  yet" error; a profile with a hole is refused.
- f = 0 to 1e-12 at 200 points of `prismPoint` per shape, positive at m,
  negative 0.01 outside.
- `prismNormal` matches the finite-difference −∇f/|∇f| to 1e-6 at 50 wall
  points per shape and is unit length.
- text equals value: replace the words x, y, z in the text with px, py, pz,
  add parameters px, py, pz to an `Authoring::ModelDocument::linearSoapFilm()`
  and compare `advisoryValue` with `prismValue`/`prismNormal` (scale 1) to
  1e-12 at 20 points per shape.
- `prismPatch` names: slot points at the middle of each segment return
  patches 0-3; ellipse points at t = 0, 90°, 180°, 270°.
- `prismArea`/`prismPerimeter`: slot 0.4²π + 2·1.2·0.8 and 2π·0.4 + 4·0.6;
  ellipse πAB and 4A·E(m).
- `prismOppositePatches(slot, 0, 2)` true, `(0, 1)` false.

Add `fluid/prismwall.cpp` to `EVOLVER_MCP_SOURCES` and the suite to the unit
target.

Check: `prismwall` suite; all suites.

Commit: `feat(fluid): add prism profiles with closed-form level sets`

### Task 6: General star-shaped profiles (sectors) and sharp corners

Tier C. Size: 2 files, about 250 lines.

Read: plan 4.2 (general profiles) and CC-3; `gui/fluid/prismwall.h/.cpp`
(Task 5); `gui/fluid/profiles.h`.

Implement in `prismwall.cpp`:

1. Profiles of lines, arcs and ellipses that are not one of the closed
   forms become `Shape::Sectors`. m = area centroid of the profile (polygon
   of 64 samples per curved segment). Star-shaped test: the polar angle about
   m of consecutive CCW samples increases strictly and the total is 2π;
   otherwise error "profile is not star-shaped about its centre; simplify
   the profile" (code `profile_not_star`). Splines: error "spline profiles
   are not supported for Tube walls yet; replace the spline with arcs".
2. `sectorAngles[k]` = polar angle of segment k's start, unwrapped to
   increase from `sectorAngles[0]`. Piece k: line = signed distance to the
   infinite line (positive on the inner side); convex arc (centre on the
   inner side) `r − |p − centre|`; concave arc `|p − centre| − r`; ellipse
   segment (a full ellipse is a closed form, so here only as part of a
   profile it is refused for v1 with "elliptical arcs are not supported
   yet").
3. Value: φ = atan2(Q', P') about m in the (u, v) frame (not δ), shifted
   into [sectorAngles[0], sectorAngles[0] + 2π); select the piece by the
   first k with φ < sectorAngles[k+1]. Text: a right-nested chain
   `(phi<a1 ? f0 : (phi<a2 ? f1 : … fN-1))` where `phi` is
   `(atan2(V,U)<a0 ? atan2(V,U)+2*pi : atan2(V,U))` with U, V relative to
   m; normals likewise. The text of each piece is written once.
4. `sharpCorners`: segment starts whose incoming and outgoing tangents
   differ by more than 1°. They are not errors (CC-3); Task 17 warns.
5. Patches: one per segment, named `segment k` (k from 1), kind flat for
   lines and cap for arcs. `inradius` = the minimum distance from m to the
   segments.

Tests (extend `prismwall`): a D-shape (half disc plus a line) and a rounded
triangle (three lines, three tangent arcs) are Sectors; f = 0 to 1e-12 at
200 wall points; normal unit and continuous across joins (difference below
1e-9 at a tangent join); text equals value at 20 points; a C-shape is
refused as not star-shaped; a square with sharp corners is accepted with
four `sharpCorners`; a spline profile is refused with the message above.

Check: `prismwall` suite; all suites.

Commit: `feat(fluid): support star-shaped prism profiles`

### Task 7: Tube wall extrusion

Tier B. Size: about 5 files, 250 lines.

Read: plan CC-2, CC-5; `gui/fluid/geometry.h` (whole);
`rg -n "if(f.kind==FeatureKind::Extrude)" gui/fluid/profiles.cpp` and lines
505-560 of `profiles.cpp`; `rg -n "SurfaceType::Revolved" gui/fluid/*.cpp`
(16 hits; read 10 lines around each).

Implement:

- `geometry.h`: `enum class SurfaceType` gains `Prism` (last). `Surface`
  gains `std::shared_ptr<const PrismProfile> prism;` (forward-declare
  `struct PrismProfile;`).
- `profiles.cpp` `sketchSolid`, Extrude branch: when
  `f.dims.value("tube") == "inside"` and the role is Wall: require exactly
  one closed profile with no holes (else fail "a Tube wall needs one closed
  profile"); build `prismProfile(profile, frame, unitLength, &errors)`;
  extent: `dims["extent"] == "infinite"` sets `infinite = true` and the
  drawn range from `dims["display_length"]` (default 4 × the profile's
  largest dimension; centred when `symmetric`, else [0, L]); otherwise the
  existing distance gives w0, w1 and `infinite = false`. The solid has one
  face: `surface.type = Prism`, `surface.prism` the profile, `outward` =
  −prismNormal at the patch centre (pointing into the tube), `outwardAway =
  false`, `patch(u, v) = prismPoint(profile, u, w0 + v (w1 − w0))`,
  `patchCols`/`patchRows` from the mesh length like the cylinder branch,
  `loops` = the two end profiles for a finite wall (sampled at w0 and w1;
  none for an infinite wall). `solid.volume = 0`.
- `dims["tube"] == "outside"` fails with "Tube walls with the liquid
  outside are not supported yet".
- Every `SurfaceType::Revolved` switch or test site that draws, meshes,
  measures or sections a face handles `Prism` by its `patch` (the same way as
  `Freeform` where that exists). Wetting is handled in Task 9; until then the
  generator skips Prism faces in the contact search (add
  `if(face.surface.type==SurfaceType::Prism)continue;` next to the Freeform
  skip, anchor `if(face.surface.type==SurfaceType::Freeform)continue;`).
- A Tube wall forces the wall representation `levelset`; `exact` or
  `boundary` on a Tube wall fails with "Tube walls use the profile level
  set".

Tests: extend `profiles` (or a new suite `tubewall`): a Slot sketch extruded
with `tube=inside`, `extent=infinite` gives one Prism face with no loops and
a patch whose points satisfy `prismValue = 0`; finite extent gives two loops
at w0 and w1; JSON of a design without these keys is byte-identical to
before (serialize a template design and compare); `tube=outside` fails.

Check: `tubewall` (or `profiles`), `generator`, `templates`, `geometry`
suites; all suites.

Commit: `feat(fluid): extrude a closed profile as a tube wall`

## Phase CC2: wall physics

### Task 8: Prism wall fields

Tier A. Size: 4 files, about 300 lines.

Read: plan 4.3 and CC-4; `gui/fluid/wallfields.h` (whole);
`rg -n "densityAt" gui/fluid/wallfields.cpp` and 15 lines after it;
`gui/fluid/prismwall.h`; the orientation rule recorded in
`planning/fluid/validation/cc-task-2/checks.txt`.

Implement:

- `wallfields.h`: `enum class Density { Wetting, Content, Gravity, GravityGradient, Pin };`
  (Pin last). `densityAt` for Pin returns `dot(g,x)*dot(g,x)*dot(g,n)/2`
  (g is the unit pin direction d). Fix any `switch` over `Density` that the
  compiler flags.
- `prismwall.h/.cpp`: `PrismProfile scaledPrism(const PrismProfile &, double scale);`
  (all lengths and c multiplied by scale; directions unchanged).
- New `gui/fluid/prismfield.h/.cpp`:

```cpp
#pragma once
#include "prismwall.h"
#include "wallfields.h"
namespace Fluid {
// CC-4: w = G t, t = n x a, G = integral_0^w rho dw' on a prism wall, so
// curl w . n = rho with n the liquid outward normal (the planeField and
// revolutionField convention). `scale` converts SI to model units. For Pin,
// gravityUnit is the unit pin direction d.
FieldText prismField(Density, const PrismProfile &, double scale, const Vec3 &gravityUnit,
                     bool runtimeGravity = false, const GradientField & = {});
}
```

  `evaluate` (model units; q = scaledPrism(p, scale), g the unit vector):

```cpp
f.evaluate=[=](const Vec3 &x) {
    const Vec3 n=prismNormal(q,x); const double w=dot(q.a,x-q.c); double G=0;
    auto cubic=[&](const Vec3 &d) { const double gam=dot(d,q.a),s=dot(d,x)-gam*w; return -dot(d,n)/2*(s*s*w+s*gam*w*w+gam*gam*w*w*w/3); };
    auto quartic=[&](double s0,double k) { return s0*s0*s0*w+1.5*s0*s0*k*w*w+s0*k*k*w*w*w+k*k*k*w*w*w*w/4; };
    switch(density) {
    case Density::Wetting: G=w; break;
    case Density::Content: G=w*dot(x,n)/3; break;
    case Density::Gravity: G=cubic(g); break;
    case Density::Pin: G=-cubic(g); break;
    case Density::GravityGradient: { const Vec3 y=x-gg.centre; const double al=dot(gg.axis,q.a),be=dot(gg.normal,q.a);
        G=-gg.coefficient*dot(gg.axis,n)*quartic(dot(gg.axis,y)-al*w,al)+gg.tidal*dot(gg.normal,n)*quartic(dot(gg.normal,y)-be*w,be)/6; break; }
    }
    return cross(n,q.a)*G;
};
```

  The text components write the same expressions with `prismNormalText(p,
  scale)` for n, `prismAxialText(p, scale)` for w, numbers for a and (unless
  `runtimeGravity`) for g; with `runtimeGravity` the gravity unit is the
  symbols `gx`, `gy`, `gz`. Omit terms whose numeric factor is exactly 0
  (for example t_z when a = (0, 0, 1)). Leave `p[3]` (Poly) empty.

Tests: suite `prismfield` in `gui/tests/test_prismfield.cpp`. For a slot
(centres ±0.6, radius 0.4), an ellipse (A = 1.2, B = 0.7, axis rotated 20°)
and a circle (r = 1), all in a tilted sketch frame (a = unit(0.2, −0.1, 1)),
and for each Density (gravity unit unit(0.3, −0.2, −0.93); GradientField
axis unit(1, 0.2, 0.1), normal unit(0, 1, −0.2), centre (0.1, 0, 0.3),
coefficient 0.5, tidal 1; Pin d = unit(1, 1, 0)):

- Boundary of the wall patch sFraction ∈ [0.10, 0.35], w ∈ [−0.3, 0.7],
  traversed (0.10, −0.3) → (0.35, −0.3) along the profile in 400 chords →
  (0.35, 0.7) straight → (0.10, 0.7) back in 400 chords → start. The sum of
  `lineIntegral` over the chords equals ∫∫ρ dA = perimeter·∫∫ ρ(X) dsF dw
  (64 × 16 Gauss-Legendre with `densityAt` and `prismNormal`) to 1e-5
  relative (scale 1).
- Text equals evaluate (the px/py/pz substitution of Task 5) at 10 wall
  points per density and shape, to 1e-12.
- For d = a, the Pin field is zero to 1e-15 at wall points.

Add `fluid/prismfield.cpp` to `EVOLVER_MCP_SOURCES`.

Check: `prismfield`, `prismwall`, `wallfields` (if present) suites; all
suites.

Commit: `feat(fluid): add exact wall fields for prism walls`

### Task 9: Fluid shape feature and the plug starting shape

Tier B. Size: about 5 files, 350 lines.

Read: plan CC-6, CC-20 and 4.5; `gui/fluid/fluiddesign.h` (whole);
`rg -n "kinds{" gui/fluid/fluiddesign.cpp` and 30 lines around it;
`gui/fluid/mesher.h`; `rg -n "case FeatureKind::Extrude:case FeatureKind::Revolve" gui/fluid/geometry.cpp`
and 20 lines around it; `gui/fluid/prismwall.h`.

Implement:

- `fluiddesign.h`: `FeatureKind` gains `FluidShape` (last); JSON kind
  `"fluid_shape"` appended to the `kinds` list in `fluiddesign.cpp`.
- `prismwall.h`: `PrismProfile` gains `Id host;` (the Tube wall feature id;
  Task 7's evaluation sets it).
- New `gui/fluid/fluidshape.h/.cpp`:

```cpp
#pragma once
#include "prismwall.h"
#include "mesher.h"
#include "evaluator.h"
namespace Fluid {
struct ShapeMesh {
    SurfaceMesh mesh;                 // triangles on face 0; loop vertices also list their contact face
    QVector<QVector<int>> loops;      // contact loops, vertex indices
    double seedVolume = 0;            // SI, from the mesh with the engine's fields
    QStringList errors, warnings;
};
// The host Tube wall's profile (SI) for a FluidShape, or nothing with the reason.
std::optional<PrismProfile> fluidShapeHost(const FluidDesign &, const Feature &shape, QString *why);
// Face 0: the free surface (SurfaceType::Freeform, no patch). Face 1: one Prism
// contact face carrying the host profile and every contact loop (absent when
// there is no loop). One face keeps one theta parameter per wall. volume = requested (SI).
std::optional<Solid> fluidShapeSolid(const FluidDesign &, const Feature &, const Evaluator &, QStringList *errors);
ShapeMesh fluidShapeMesh(const FluidDesign &, const Feature &, const Evaluator &, double h);
// Volume enclosed by free triangles plus the wetted wall, with the Content
// fields the engine uses (symmetric content): sum over free triangles of
// (x.n)A/3 plus the prism Content line integral around each loop.
double shapeVolume(const ShapeMesh &, const PrismProfile &);
}
```

  dims (CC-6): `shape`, `host`, `anchor_s` (default 0), `anchor_w` (0),
  `volume` (expression in design volume units), `volume_mode` (`physical`;
  `normalized` fails with "normalized volumes need report scales" until Task
  24). This task implements `shape = plug` only; other shapes fail with
  "<shape> starting shape is not available yet".
- Plug: A = `prismArea(host)`, ℓ = V/A, w± = anchor_w ± ℓ/2. Loops: start
  with N = max(24, ceil(perimeter/h)) intervals, apportioned by segment
  arclength with rounding up; include every segment join. Sample with
  `prismPoint` at w− and w+. If the seed's field-based volume differs from
  V by more than 1e-3 relative, halve the sampling interval and remesh,
  within the existing 200000-facet budget; otherwise report the actual
  diagnostic. Never change ℓ or the requested volume to hide an error.
  Build a temporary `Solid` of two Plane faces (the two
  loops, outward −a at w−, +a at w+) and mesh it with `meshFaces(solid,
  {0, 1}, h, &diagnostics)`; renumber both face meshes into face 0 of the
  shape; loop vertices get faces {0, 1}. The contact face 1 is one Prism face
  with both loops, `outward` = +n̂ (into the wall), `outwardAway = true`.
  `seedVolume = shapeVolume(...)`.
- `geometry.cpp` `evaluate`: `case FeatureKind::FluidShape:` calls
  `fluidShapeSolid`.
- `shapeVolume`: loops are traversed in the direction that the free
  triangles' boundary implies (an edge (i, j) of a triangle appears as (j, i)
  in the loop); use `prismField(Density::Content, host, 1, {})` and
  `lineIntegral`, with the sign rule from the Task 2 evidence.

Tests: suite `fluidshape` in `gui/tests/test_fluidshape.cpp`: a slot Tube
wall (AR 1.5, perimeter 2π) and a plug of V = 2: solid has 2 faces, face 1
is Prism with 2 loops; every loop vertex has f = 0 to 1e-12; the mesh is
closed together with the wall band (each free edge belongs to one loop);
`seedVolume` equals an independent closed-form CC-4 chord-content reference
to 1e-9 relative and V to 1e-3 relative at h = 0.1; retain a centred-circle
control where `seedVolume` also equals A_poly·ℓ to 1e-9 relative. On a slot,
the normal-dependent CC-4 field evaluated along a chord does not give exact
polygon volume: record that difference, never call it zero or add an
unrequested gap-volume correction. Check the actual seed mesh in two fresh
native CLI processes against the same closed-form reference at 1e-9, and
replay energy at 1e-12 relative. See the setup correction and derivation in
`validation/cc-task-9/setup.md`; the original failed gate remains recorded
in `validation/cc-task-9/checks.txt`. A missing host fails with
"Choose the wall this fluid sits in"; a
JSON round trip keeps `"fluid_shape"` and the dims.

Add `fluid/fluidshape.cpp` to `EVOLVER_MCP_SOURCES`.

Check: `fluidshape`, `fluiddesign`, `geometry` suites; all suites.

Commit: `feat(fluid): add the fluid shape feature with a plug start`

### Task 10: Generator: prism contacts and fluid-shape meshes

Tier C. Size: 2-3 files, about 250 lines. Never read `generator.cpp` whole.

Read: plan CC-2, CC-4, CC-6, 4.4; Task 2 evidence (orientation rule);
generator.cpp around these anchors (80 lines each):
`if(face.surface.type==SurfaceType::Freeform)continue;`,
`c.wet = wallField(Density::Wetting);` (and the `wallField` lambda above
it), `contact.formula=num(wf.outward.x)`,
`if (representation == "levelset" || representation == "boundary")`,
`Authoring::Constraint guard = contact;`, `bool corner=false;`,
`const bool explicitSeed=!feature->dims.value("seed_mesh").isEmpty();`,
`out.model.settings.integralOrder1D="3"`, and `struct Contact {`.

Implement in `generator.cpp`:

1. `struct Contact` gains `std::shared_ptr<const PrismProfile> prism;`.
2. Contact search: replace Task 7's Prism skip with: a liquid face of type
   Prism matches a wall face of type Prism when both carry a profile, the
   profiles' `host` equals the wall feature id, and `face.outwardAway !=
   wf.outwardAway`. Set `curved = true` and `c.prism`. No other matching
   test applies to Prism faces.
3. Fields: in the `wallField` lambda, when `c.prism` is set return
   `prismField(density, *c.prism, 1/out.scales.L0, g, runtime, ggField)`.
4. Constraint formula: `contact.formula = prismFormula(*c.prism,
   1/out.scales.L0) + "=0"` and skip the revolution and profile formula
   branches for prism contacts. The representation is `levelset`.
5. Guard: same formula, `nonnegative = true`, `nonpositive = false`.
6. Corner check: skip pairs where both faces belong to the prism host (the
   host has only one face, so this means: never refuse a prism contact
   against its own host). Other walls keep the check.
7. Explicit mesh: when `feature->kind == FeatureKind::FluidShape`, the mesh
   is `fluidShapeMesh(d, *feature, evaluator, h).mesh` (append its errors
   and warnings), as the `seed_mesh` path does.
8. Integral orders: when any contact has `prism`, set `integralOrder1D` to
   at least `"8"` (keep `"20"` where the gradient branch sets it).
9. Wetted-area report: prism contacts produce the same `reportWalls` entry
   as other curved walls (`planar = false`), so Results show wetted area and
   contact length.
10. No energy constant is added for prism contacts (G is exact; skip the
   reference-disk and constant branches for them).
11. Gap energy (CC-21): read the host's `dims["gap_constant"]` (default
   `"1"`) and `dims["gap_evolve"]` (default: the gap constant). When the gap
   constant is not 0, set `contact.convex = true` (`Authoring::Constraint`
   in `gui/authoring/modeldocument.h`), set
   `out.model.settings.physicalSettings["gap_constant"]` to the evaluated
   `gap_evolve` (the 21r header setting; the emitter writes it), and end
   `fluid_solve` with `gap_constant := <gap_constant>; g 5`. The engine
   cannot read `gap_constant` back (error 2385), so every later reset uses
   the value the generator wrote. The guard of step 5 is never convex.
   Templates 01-15 never get the setting.

Tests (extend suite `generator`): a slot Tube wall with a plug FluidShape
generates without errors; the datafile has a constraint whose formula
contains `maximum(` and `=0`, a nonnegative guard with the same left side,
edge energy integrands containing `cos(theta_` and content integrands, one
body, and a wetted-area report entry for the wall; the contact constraint is
`CONVEX`, the guard is not, and the header has `GAP_CONSTANT 1`; with
`gap_constant = 0` neither appears; the existing `generator`,
`generatorgradient` and `templates` suites pass unchanged (generated bytes of
templates 01-15 identical).

Check: those suites; all suites.

Commit: `feat(fluid): generate prism-wall contacts for fluid shapes`

### Task 11: Runtime contact angle

Tier B. Size: 2 files, about 60 lines.

Read: plan CC-14; generator.cpp around `c.theta=identifier("theta_"` and
`for(const auto &a:d.angles)if(a.fluid==fluid->id&&a.wall==wall.feature)thetaExpr=a.degrees;`
(40 lines each); `rg -n "runtimeParameters" gui/fluid/generator.cpp` (first
5 hits).

Implement: when `thetaExpr.trimmed()` equals (case-insensitive) the name of a
design parameter with `runtime = true`, set `c.theta` to that parameter's
emitted name and do not emit a separate `theta_<fluid>_<wall>` parameter; the
numeric value used for checks is the parameter's value. Two contacts may then
share one θ parameter (skip the duplicate-name suffix logic for that case).
Every other case keeps the existing bytes.

Tests (suite `generator`): a design with runtime parameter `th = 60` and
contact angle `th` emits integrands containing `cos(th*pi/180)` and no
`theta_` parameter; the same design with angle `60` is byte-identical to
before; templates unchanged.

Check: `generator`, `templates` suites; all suites.

Commit: `feat(fluid): bind contact angles to runtime parameters`

### Task 12: Plug oracles

Tier A. Size: 3 files, about 110 lines.

Read: plan CC-15 and D-09; `gui/fluid/oracles.h` (whole) and the
`sphericalCap` definition in `oracles.cpp`.

Implement in `oracles.h/.cpp`:

```cpp
struct PlugSolution { double volume = NAN, freeArea = NAN, wettedArea = NAN, energy = NAN; };
// Jaron and Collicott 2008 Eqs. 1-4 (inequalities read as in D-02), circular
// tube radius R, sigma = 1, zero gravity, theta inside the liquid in degrees.
PlugSolution plugMinimum(double thetaDegrees, double R);
// A plug of volume V >= Vmin in a circular tube: the caps are unchanged and the
// wetted band grows, so E = Emin - 2 cos(theta) (V - Vmin) / R. NaN below Vmin.
double plugEnergy(double volume, double thetaDegrees, double R);
// The prism plug law (Jaron 2007 thesis Eqs. 4.17-4.18, read as in D-09): in
// any prism tube with cross-section area A and perimeter P, a plug above its
// minimum keeps its menisci and the wetted band grows, so
// E = Emin - cos(theta) P (V - Vmin) / A. NaN below Vmin or for A <= 0.
double plugEnergyPrism(double volume, double thetaDegrees, double perimeter, double area, double vMin, double eMin);
```

  With s = sin θ, c = cos θ: for θ < 90°, V_min = 2πR³(1 − s)/c −
  (2π/3)R³(2 − 3s + s³)/c³ and A_WS = 4πR²(1 − s)/c; for θ ≥ 90°, V_min =
  −(2π/3)R³(2 − 3s + s³)/c³ and A_WS = 0 (θ = 90° gives V_min = 0, A_WS = 0).
  A_FS = 4πR²/(1 + s). E = A_FS − A_WS·c.

Tests (suite `oracles` or new `plugoracle`): θ = 180° gives V = 4π/3·R³ and
A_FS = 4πR²; θ = 90° gives V = 0, E = 2πR²; θ = 60°, R = 1 against values
computed independently from caps: h = (1 − s)/c, Rc = 1/c, V = π·2h −
2·πh²(3Rc − h)/3, to 1e-12; `plugEnergy` at V_min equals E_min and is linear
in V with slope −2c/R; continuity of V_min across 90° (89.999° vs 90.001°
within 1e-6); `plugEnergyPrism` with P = 2πR, A = πR² and `plugMinimum`'s
V_min and E_min equals `plugEnergy` to 1e-12 (θ = 30°, 80°); its slope is
−c·P/A for a slot (P = 2π, A = 4L_F R_E + πR_E² at AR 1.5); it is flat at
θ = 90°. The 2006 paper's worked example (D-12): θ = 20°, R = 1 gives
V_min = 1.840259, E_min = 1.095353, `plugEnergy(5)` = −4.843018 and
`plugEnergy(2.5)` = −0.144555, each to 1e-6 absolute. The θ ≥ 90° branch
stays (pure formula) although no engine gate uses it (U-7).

Check: the suite; all suites.

Commit: `feat(fluid): add plug oracles`

### Task 13: Physics route part 1: prism walls and plugs

Tier B. Size: 3 files, about 300 lines.

Read: `gui/verify_fluidwalls.cpp` lines 1-120 and the fresh CLI replay near
`compare(energy, match.hasMatch()`; plan section 6 (G-CC1, G-CC2, G-CC7);
`gui/main.cpp` anchors for `--verify-critical-fill` (Global Constraints).

Create `gui/verify_channelphysics.cpp` with
`int verifyChannelPhysics(Shell &, Engine &, const QString &directory)` and
register `--verify-channel-physics` (route name `channel-physics`). The
route builds designs in code (dimensionless units, σ = 1, gravity off),
applies them with `Shell::applyDesignEdit`, generates and applies through the
production Study actions, and reads energies from published state.

Cases:

- G-CC1: plug V = 2 at θ = 30° and 60° in a circle tube (r = 1) and an
  AR 1.5 ellipse (perimeter 2π). Energy at load, before any iteration, with
  gap constant 0, against 2·A_disk − cos θ·P·ℓ computed from the generated
  loop polygons. Record the relative error at mesh length 0.1 and 0.05 (h²
  falloff). Record the gap-1 energy at load beside the smooth value (no
  tolerance).
- G-CC2: circular tube, θ = 20°, 40°, 60°, 80°, V = V_min + 1 and + 2
  (`plugMinimum`); run `fluid_solve` (gap on, the default); energy against
  `plugEnergy`. AR 1.5 ellipse (perimeter 2π), θ = 30° and 60°, V = 4 and 5:
  E(5) − E(4) against `plugEnergyPrism`'s slope −cos θ · P/A, with P and A
  from the profile.
- G-CC7: each case's applied datafile replays in a fresh CLI to 1e-12
  relative total energy (copy the replay helper pattern from
  `verify_fluidwalls.cpp`).

Fix each tolerance at this first run (plan section 6 proposals) and write it
with the reason into `planning/fluid/validation/cc-task-13/checks.txt`
(compact). Add `channel-physics` to `regression-routes.txt`.

Check: build; run the route off the desktop; all suites.

Commit: `test(fluid): gate prism walls and plugs on the engine`

## Phase CC3: fluid shapes

### Task 14: Clip mesher

Tier C. Size: 3 files, about 350 lines.

Read: plan 4.5; `gui/fluid/mesher.h`; `gui/fluid/prismwall.h`;
`gui/fluid/fluidshape.h`.

Create `gui/fluid/clipmesh.h/.cpp`:

```cpp
#pragma once
#include "mesher.h"
#include <functional>
namespace Fluid {
struct ClipInput {
    SurfaceMesh primitive;                          // closed, outward-oriented triangles (face indices ignored)
    std::function<double(const Vec3 &)> f;          // > 0 inside
    std::function<Vec3(const Vec3 &)> gradient;     // of f
    double h = 0;                                   // target edge length
};
struct ClipResult { SurfaceMesh mesh; QVector<QVector<int>> loops; double minAngleDegrees = 0; QStringList errors; };
ClipResult clipToLevelSet(const ClipInput &);
SurfaceMesh icosphere(Vec3 centre, double radius, double h);         // edge length <= h
SurfaceMesh openCylinder(Vec3 a, Vec3 b, double radius, double h);   // lateral surface only, outward
}
```

Algorithm (each step its own function; write the tests first):

1. Snap: vertices with |f| < 0.05 h move onto f = 0 by Newton steps
   x ← x − f ∇f/|∇f|² (at most 5; stop below 1e-13 h).
2. Classify vertices inside (f > 1e-12 h), on (|f| ≤ 1e-12 h) or outside.
3. Triangles with no outside vertex are kept; with no inside vertex dropped;
   mixed triangles are cut: each crossing edge gets one shared vertex (map
   keyed by the sorted vertex pair) found by bisection of f along the edge
   (60 steps or |f| < 1e-13 h); the inside polygon (triangle or quad) is
   triangulated by its shorter diagonal. Orientation is preserved.
4. Boundary edges (one kept triangle) whose ends are both on f = 0 are
   contact edges; chain them into loops oriented opposite to the triangle
   boundary (so the free surface plus wall band is consistently oriented).
   A vertex of degree other than 2 is an error "clipped surface is not
   manifold; move the shape".
5. Remove triangles with area below 1e-6 h² by collapsing their shortest
   edge (never collapse a loop vertex into an interior vertex).
6. `minAngleDegrees`; below 5° is an error "the shape meets the wall at a
   grazing angle; move the anchor or change the volume".

Tests: suite `clipmesh`: a sphere of radius 1 clipped by the plane z > 0
gives one loop of radius 1 (vertices at z = 0 to 1e-12) and a hemisphere
area within 1% of 2π at h = 0.1; a sphere centred on the flat of a slot
wall gives one loop with f = 0 to 1e-12 on all loop vertices; a sphere
entirely inside is unchanged with no loops; a sphere crossing both flats of
a thin slot gives two loops; triangle orientation is outward (signed volume
of free part plus wall-cap estimate is positive); a tangent sphere reports
the grazing error.

Add `fluid/clipmesh.cpp` to `EVOLVER_MCP_SOURCES`.

Check: `clipmesh` suite; all suites.

Commit: `feat(fluid): clip primitive meshes by a wall level set`

### Task 15: Drop and blob starting shapes

Tier B. Size: 2 files, about 200 lines.

Read: plan 4.5; `gui/fluid/fluidshape.h/.cpp` (Task 9); `gui/fluid/clipmesh.h`.

Implement in `fluidshape.cpp`:

- Drop: P = `prismPoint(host, anchor_s, anchor_w)`; r₀ = (3V/2π)^(1/3);
  mesh `icosphere(P, r, h)` clipped by `prismValue(host, ·)`; adjust r by two
  secant steps on `shapeVolume` toward V (stop within 2%). If r exceeds
  `host.inradius`, fail with "too big for a drop here: use Plug or Blob".
  Face 1 is one Prism contact face holding every loop (normally one).
- Blob: dims `centre` (Vec3 expression `x,y,z` in design units) and
  `radius`; refuse a centre with f < 0 ("Starting shape is outside the
  wall"); any number of loops (zero is a free drop).
- Both: `ShapeMesh.loops` from the clip result; loop vertices list face 0 and
  their contact face; `seedVolume` from `shapeVolume`.

- Drop: `anchor_s` defaults to 0, the profile's first point; on an ellipse
  that is the end of the major axis (U-8, plan 4.5).

Tests (suite `fluidshape`): on an AR 2 ellipse, a drop of V = 0.2 with the
default anchor has every loop vertex in patch `end +u`; a drop of V = 0.2 on the bottom flat of an AR 3
slot (perimeter 2π) has one loop on the flat (all loop vertices in patch
`flat -v`), `seedVolume` within 2% of V; a drop of V = 0.5 on a cap has loop
patches within the caps or reaching the flats; a drop bigger than the
inradius fails with the message; a blob centred at the axis with radius
smaller than the inradius has no loops; a blob outside fails; a blob
centred on the cap centre (L_F, 0) of an AR 3 slot with radius 1.2·R_E has
one loop whose patches include `flat +v`, `flat -v` and `cap +u` (the
thesis side-drop seed, plan 2.4).

Check: `fluidshape`, `clipmesh` suites; all suites.

Commit: `feat(fluid): add drop and blob starting shapes`

### Task 16: Bridge and sleeve starting shapes

Tier B. Size: 2 files, about 250 lines.

Read: plan 4.5; `fluidshape.h/.cpp`; `clipmesh.h`; `mesher.h`.

Implement in `fluidshape.cpp`:

- Bridge: P on the wall at the anchor; ray x(t) = P − t n̂(P); P′ = the first
  t > 4h with f(x(t)) = 0 (bisection after a coarse march of h/2 steps); if
  none, fail "no opposite wall for a bridge here". Radius ρ from V ≈
  πρ²|PP′| (two secant steps on `shapeVolume`); mesh `openCylinder(P + 0.5h
  n̂, P′ − 0.5h n̂, ρ, h)` extended by 2ρ beyond each wall along the axis, then
  clipped. Expect two loops; otherwise fail "the bridge does not touch both
  walls".
- Sleeve: dims `thickness` (default 0.15 × inradius). Inner curve = the
  profile offset inward: points `prismPoint(s, w) − t·prismNormal(...)` at the
  same s samples; refuse if the offset self-intersects (signed area changes
  sign or any segment crosses another): "the sleeve is too thick for this
  profile". ℓ = V/(A − A_inner) (A_inner by shoelace of the offset polygon).
  Faces: two Plane annuli (outer loop = profile samples, inner loop = offset
  samples) at w− (outward −a) and w+ (outward +a); the inner
  lateral surface as a Freeform patch face between the offset loops with
  `patch(u, v)` interpolating the offset samples and outward toward the
  axis. Mesh with `meshFaces(solid, {0, 1, 2}, h, …)`; contact face = Prism
  band with the two profile loops.

Tests (suite `fluidshape`): a bridge between the flats of an AR 5 slot has
two loops, one in `flat -v` and one in `flat +v`; `seedVolume` within 2% of
V; a bridge anchored on a cap of an AR 1.1 slot still finds the opposite
wall; a sleeve of V = 3 in a circle tube r = 1 with thickness 0.15 has two
loops winding the axis and `seedVolume` = π(1 − 0.85²)ℓ to 1e-3 relative; an
over-thick sleeve in an AR 3 slot is refused.

Check: suites; all suites.

Commit: `feat(fluid): add bridge and sleeve starting shapes`

### Task 17: Generator: volume ramp and active shapes

Tier C. Size: 3 files, about 200 lines.

Read: plan CC-6, CC-20; generator.cpp around `solve.name="fluid_solve"`
(80 lines) and around `if(!liquid)out.errors.append("no liquid to generate");`
(40 lines); `gui/fluid/freebody.h` (`bodySolids`, `joinLiquids`);
`rg -n "suppressed" gui/fluid/geometry.cpp gui/fluid/freebody.cpp` (first
10 hits).

Implement:

1. The generated body volume of a FluidShape is its `seedVolume` (so the
   start is consistent), and `fluid_solve` begins with a ramp to the
   requested volume when they differ by more than 1e-9 relative:
   `body[<label>].target := <seed> + (<requested> - <seed>)*kk/10` for kk =
   1..10, each followed by `g 5`, written as a `for` loop in the program
   text. The requested volume is a generated parameter
   `volume_<fluid>` so studies can change it with `name := value`.
2. FluidShapes on the same host: Generate uses the unsuppressed ones (CC-20).
   Two unsuppressed FluidShapes whose seed meshes overlap (any vertex of one
   with positive signed distance inside the other's closed surface, or
   shared host and overlapping w-intervals for plug and sleeve) fail with
   "Only one starting shape can solve at a time" (the Checks text of
   `shapes_overlap`).
3. `bodySolids`/`joinLiquids`: FluidShapes are never joined with other
   liquids.

Tests (suite `generator`): a drop whose seed volume differs from V emits the
ramp loop and `volume_<fluid>`; a plug whose seed equals V (exact polygon
case, h small) emits no ramp; two unsuppressed overlapping shapes fail; one
suppressed passes; templates unchanged.

Check: `generator`, `templates`, `fluidshape` suites; all suites.

Commit: `feat(fluid): ramp fluid-shape volumes and solve one active shape`

### Task 18: Design health checks

Tier B. Size: 3 files, about 300 lines.

Read: plan CC-7 and 4.8; `gui/fluid/fluidshape.h`; `gui/fluid/prismwall.h`;
generator.cpp around `out.warnings.append("contact angle near 0 or 180 degrees on "`
and `has no support under gravity` (20 lines each).

Create `gui/fluid/designchecks.h/.cpp`:

```cpp
#pragma once
#include "fluiddesign.h"
namespace Fluid {
struct DesignCheck {
    enum Severity { Info, Warning, Error } severity = Info;
    QString code;          // plan 4.8 codes
    QString message;       // one sentence, plain words
    Id feature;            // the feature to select, may be empty
    QString fix;           // fix id or empty: "move_anchor", "shape_plug", "tube_infinite", "fillet_corners", "mesh_length", "make_tube", "suppress_older", "pick_host", "gap_on", "move_anchor_end"
    QString fixLabel;      // button text, for example "Make the wall infinite"
};
QVector<DesignCheck> designChecks(const FluidDesign &);
// Applies one fix; nothing when the fix no longer applies.
std::optional<FluidDesign> applyCheckFix(const FluidDesign &, const DesignCheck &);
}
```

Implement every row of plan 4.8 (including `gap_off`, `theta_unvalidated`
and `seed_drifts`; profile curvature from `prismwall.h`, which may need a
`prismCurvature(const PrismProfile &, double sFraction)` helper: add it in
`prismwall.cpp` with a test) except `contact_seam` and `guard_missing`
for capped solids, which need the generator's contact search: implement
those two by evaluating solids and testing whether a FluidShape or liquid
face lies on an exact-faced wall with loop points on two different wall faces
(contact_seam), or whether a liquid seed is within 2h of an exact-faced wall
it does not contact (guard_missing). Messages are the plan's short texts made
into full sentences. Fixes edit dims only (for example `fillet_corners`
returns nothing and the UI opens the sketch fillet tool instead; document
that in a comment).

The generator calls `designChecks` once at the start of `generate`: errors
are appended to `errors` (blocking), warnings to `warnings`, infos dropped.
Do not duplicate the existing `theta_extreme` and `no_support` texts: those
rows reuse the generator's existing strings.

Tests: suite `designchecks`: one design per code that triggers exactly that
code (and none of the others except `axial_drift` where an infinite wall is
present); `seed_drifts` fires for a drop at `anchor_s` 0.25 on an AR 2
ellipse and not at 0, nor anywhere on a circle; `applyCheckFix` for
`tube_infinite`, `shape_plug`, `suppress_older`, `mesh_length`, `gap_on`
and `move_anchor_end` produces a design without that check;
performance: 50 features under 20 ms (QElapsedTimer, warn only).

Check: `designchecks`, `generator`, `templates` suites; all suites.

Commit: `feat(fluid): add design health checks`

### Task 19: Physics route part 2: shapes solve

Tier B. Size: 2 files, about 200 lines.

Read: `gui/verify_channelphysics.cpp` (Task 13); plan section 6 (G-CC3).

Extend `--verify-channel-physics`:

- G-CC3: drop V = 0.05 at θ = 30° and 60° on the middle of the bottom flat
  of an AR 5 slot (perimeter 2π); solve; energy against `sphericalCap(V, θ)`
  energy and the mean contact radius (from contact vertices in an element
  page) against the cap's base radius.
- Every shape (drop at the end of an AR 2 ellipse, plug in an AR 2 ellipse,
  sleeve in a circle, bridge in an AR 5 slot, blob) generates, solves with `fluid_solve`, ends converged, keeps all
  contact vertices on f = 0 (element page coordinates, |f| < 1e-8) and
  replays in a fresh CLI to 1e-12.

Fix tolerances at this first run; evidence in
`planning/fluid/validation/cc-task-19/checks.txt`.

Check: build; route; all suites.

Commit: `test(fluid): gate starting shapes on the engine`

## Phase CC4: analysis

### Task 20: Interface classifier

Tier A. Size: 3 files, about 250 lines.

Read: plan CC-8 and 4.6; `gui/fluid/prismwall.h`.

Create `gui/fluid/interface.h/.cpp`:

```cpp
#pragma once
#include "prismwall.h"
#include <array>
#include <memory>
namespace Fluid {
struct InterfaceInput {
    QVector<Vec3> vertices;                       // same units as the profile
    QVector<std::array<int,3>> facets;            // free facets of one body
    std::shared_ptr<const PrismProfile> profile;  // host
};
struct InterfaceLoop { QVector<int> vertices; int component = -1; int winding = 0; QVector<int> patches; };   // patches sorted, unique
struct InterfaceResult {
    int components = 0;
    QVector<InterfaceLoop> loops;
    bool occludes = false;
    QString cls;          // "Free drop", "Plug", "Sleeve", "Bridge", "Side drop", "End-cap drop", "Flat drop", "Drop", "Unclassified"
    QString signature;    // interfaceSignature()
    QStringList errors;   // "nonmanifold contact loop", ...
};
InterfaceResult classifyInterface(const InterfaceInput &);
// "c<components> " then per loop "l<component>:<winding>{<patch names joined by ,>}", loops sorted.
QString interfaceSignature(const InterfaceResult &, const PrismProfile &);
}
```

Algorithm (pure; full code expected, about 150 lines):

1. Directed edge counts: for each facet (i, j, k) the edges (i,j), (j,k),
   (k,i). An undirected edge used once is a boundary edge, kept with its
   facet's direction.
2. Components: union-find over facets sharing an undirected edge.
3. Loops: map tail → head over boundary edges; a tail with two outgoing
   edges is the error "nonmanifold contact loop". Walk until back at the
   start. The loop's component is its first edge's facet's component.
4. Winding: (P, Q) of each loop vertex about the profile centre m (the
   Task 5 `pq` frame); sum the wrapped differences of atan2(Q, P) (each in
   (−π, π]) around the loop; winding = lround(sum / 2π).
5. Patches: `prismPatch(profile, x)` of each loop vertex; sorted, unique.
6. Rules in the plan 4.6 order. "Opposite flats" uses
   `prismOppositePatches`. Rule 6 (End-cap drop) applies only when the
   profile has at least one flat or side patch; a circular tube drop is
   "Drop". Patch kinds: flat and side count as flats; cap and end as caps.
7. occludes = (rule 2 matched).

Tests: suite `interface`, using meshes built in the test from Task 9/15/16
shape builders on an AR 1.5 slot and an ellipse (no engine): plug → "Plug",
occludes, two loops with |winding| 1 in two components; sleeve → "Sleeve";
bridge (AR 5) → "Bridge"; drop on the bottom flat → "Flat drop"; drop on a cap
with small volume → "End-cap drop"; a drop mesh whose loop spans flat -v,
cap +u and flat +v → "Side drop"; blob with no loop → "Free drop"; on an
ellipse, a drop at the end → "End-cap drop", at a side → "Flat drop"; a
drop in a circle tube → "Drop"; a broken mesh with a vertex of boundary
degree 4 reports the error; signatures are stable under vertex renumbering.

Add `fluid/interface.cpp` to `EVOLVER_MCP_SOURCES`.

Check: `interface` suite; all suites.

Commit: `feat(fluid): classify interfaces in channels`

### Task 21: Event detectors

Tier B. Size: 3 files, about 200 lines.

Read: plan CC-10; `gui/fluid/interface.h`; `gui/fluid/prismwall.h`.

Create `gui/fluid/interfaceevents.h/.cpp`:

```cpp
#pragma once
#include "interface.h"
namespace Fluid {
struct EventInput {
    QVector<Vec3> vertices; QVector<std::array<int,3>> facets;
    QVector<QVector<int>> loops;                     // from classifyInterface
    std::shared_ptr<const PrismProfile> profile;
    double proximityFactor = 0.5, wallFactor = 0.25; // CC-10 defaults
    int wrapEdges = 8;                               // same-loop separation, CC-10
    std::optional<Vec3> mirrorNormal;                // unit; plane through the profile centre (CC-22)
};
struct EventResult {
    double meanEdge = 0;
    double minWallRatio = INFINITY;   // min f / h over non-loop vertices
    double minSelfRatio = INFINITY;   // min distance / h between non-neighbouring facets
    double minLoopRatio = INFINITY;   // min distance / h between vertices of different loops, or of one loop at least wrapEdges apart both ways
    double minMirrorRatio = INFINITY; // min |signed distance| / h of any vertex to the mirror plane
    QStringList events;               // subset of: wall_touch, self_proximity, loop_proximity, mirror_touch
};
EventResult detectEvents(const EventInput &);
}
```

- h = mean edge length over facets.
- wall_touch: some non-loop vertex has `prismValue < wallFactor·h`.
- self_proximity: facets A and B are neighbours when some vertex of A and
  some vertex of B are within two edges in the mesh graph; for non-neighbour
  pairs found through a uniform spatial hash (cell 2h), distance = the
  minimum of the six vertex-to-triangle distances; event when below
  proximityFactor·h.
- loop_proximity: minimum distance between vertices of two different loops,
  or between two vertices of one loop that are at least `wrapEdges` loop
  edges apart in both directions round the loop, below proximityFactor·h.
  The second case is a drop's contact line wrapping round the tube (plan
  2.2, the 2006 paper's θ < 20° limit).
- mirror_touch (only when `mirrorNormal` is set): some vertex lies within
  proximityFactor·h of the plane through the profile centre with that
  normal, or on its far side.

Tests: suite `interfaceevents`: a plug mesh at moderate volume has no event;
the same plug with its two disks moved to 0.3h apart reports
self_proximity; a sleeve band shrunk to 0.3h reports loop_proximity; a drop
whose top vertex is moved within 0.1h of the opposite flat reports
wall_touch; a drop mesh on a circle tube whose one loop is bent round
until its two far ends are 0.3h apart reports loop_proximity, and the same
loop with the ends 2h apart does not; an end drop on an AR 2 ellipse with
`mirrorNormal` = e_u reports mirror_touch only after its vertices are moved
across x = 0.3h; a 20k-facet sphere completes in under 300 ms (warn only).

Add `fluid/interfaceevents.cpp` to `EVOLVER_MCP_SOURCES`.

Check: suite; all suites.

Commit: `feat(fluid): detect existence-limit events`

### Task 22: Interface acquisition from the engine

Tier C. Size: 3 files, about 250 lines.

Read: `gui/mcp/tools_topology.cpp` lines 1-120 (`struct Acquisition` and how
it pages facets and vertices and parses coordinates); `gui/mcp/workspace.h`;
`gui/fluid/generator.h` (`GeneratedStudy::bodyFeatures`); plan CC-8.
Do not edit `tools_topology.cpp` (the user may have work in progress there).

Create `gui/mcp/interfaceacquire.h/.cpp` (in `EVOLVER_MCP_SOURCES`):

```cpp
#pragma once
#include "workspace.h"
#include "../fluid/interface.h"
#include "../fluid/generator.h"
namespace Mcp {
using InterfaceReply = std::function<void(Fluid::InterfaceInput, QString why)>;
// Pages the facets of the body that `feature` generated, then its vertices,
// at the current generation and revision; coordinates are model units, and
// the profile is the host prism scaled by 1/L0. Fails (why) when the state
// moves, the body is missing, cancellation is requested, or timeoutMs passes.
void acquireInterface(Workspace &, const Fluid::FluidDesign &, const Fluid::GeneratedStudy &,
                      const Fluid::Id &feature, std::function<bool()> cancelled,
                      InterfaceReply, int timeoutMs = 8000);
}
```

Copy the paging, staleness and timeout pattern of `Acquisition`
(generation, revision and design identity checks; 200 per page; vertex ids
in requests of at most 64). Facets whose `bodies` include the body ordinal
are free facets of that body.

Tests: suite `interfaceacquire` with the existing fake workspace used by
`test_mcptopology.cpp` (find it with `rg -n "class .*Workspace" gui/tests/test_mcptopology.cpp`):
a two-page facet answer and a vertex answer assemble the expected input;
a revision change mid-way fails as stale; cancellation fails with
"Cancelled".

Check: suite; `mcptopology` suite still passes; all suites.

Commit: `feat(mcp): acquire channel interfaces from element pages`

### Task 23: Rigid-mode pins and stability v2

Tier C. Size: 4 files, about 300 lines.

Read: plan CC-9, 4.3 (Pin); `rg -n "stabilityCommand\|parseStability" gui/fluid/results.cpp`
and 30 lines around each; generator.cpp around `const Id grav=instance("gravity_"`
(60 lines) and the `instance` lambda above it; `doc/commands.htm` sections
`fix` and `unfix` (search `name="unfix"`).

Implement:

1. Generator, for a FluidShape whose host is infinite: a fixed quantity
   `pin_<fluid>_axis` with method `facet_vector_integral` and integrand
   `((ax*x+ay*y+az*z)^2/2)*a` (a numeric, no wall term), target = the seed's
   first moment along a (computed with a new `shapeMoment(ShapeMesh,
   PrismProfile, Vec3 d)` in `fluidshape.cpp` using free triangles and the
   Pin prism field). `fluid_solve` resets it after the volume ramp with
   `pin_<fluid>_axis.target := pin_<fluid>_axis.value`.
2. Candidate pins as `info_only` quantities: `pin_<fluid>_flat` (d = the
   host's flat direction, when the host has flats, with the Pin prism field
   as an edge integral on the contact edges, built like the gravity wall
   term) and `pin_<fluid>_turn` (circle host only; d = a × unit(seed
   centroid − axis), same wall term). Record their names in
   `GeneratedStudy` (new `QMap<QString,QStringList> pinQuantities`, body
   ordinal → names).
3. `results.h/.cpp`: `QString stabilityCommand(const QStringList &pins)`
   (the existing zero-argument form stays and is unchanged). For each pin p:
   `p.target := p.value; fix p;` then the existing eigenprobe and ritz text
   with `ritz(-1e-3,6)` and six printed values, then `unfix p;` for each.
   A second overload `stabilityCommand(const QStringList &pins, double
   gapConstant)` with gapConstant ≠ 0 (CC-21) wraps that text as
   `gap_constant := 0; g 5; <pins and probe>; gap_constant := <value>; g 5`,
   because the engine refuses Hessians with gap energy (error 1604) and
   cannot read the constant back (error 2385). The generator records the
   value in `GeneratedStudy` (new `double gapConstant = 0`).
   `StabilityResult` gains `int neutral = 0; double lambdaMin = NAN;`;
   `parseStability` fills them (neutral = ritz values with |λ| ≤ 1e-6;
   lambdaMin = the smallest printed value).
4. Which pins: `rigidPins(const PrismProfile &, const QVector<int> &patches)`
   in a new `gui/fluid/rigidpins.h/.cpp`: always the axis pin (already
   fixed); `flat` when every patch lies on one straight (zero-curvature)
   profile segment; `turn` for a circle. The sides of an ellipse are curved,
   so an ellipse never gets `flat`: its drift toward an end is physics
   (U-8).

Engine check (part of this task): generate an AR 1.5 ellipse plug, an AR 3
slot flat drop and an AR 2 ellipse end drop, apply them in a real engine
(CLI script is enough), run the new command with the gap on, and record that
no error 1604 appears, the eigenprobe counts and the six eigenvalues with
and without pins, and the energy before and after the probe in
`planning/fluid/validation/cc-task-23/checks.txt`.

Tests: suite `rigidpins` (an ellipse gets no `flat` pin at any anchor; a
slot drop on a flat gets it; a slot drop touching a cap does not); `results`
suite for the new parse and the gap wrapper text; `generator` for the pin
quantities and `gapConstant`; templates unchanged (pins only for
FluidShapes).

Check: suites; all suites.

Commit: `feat(fluid): pin rigid modes for channel stability`

### Task 24: Report scales and normalized results

Tier B. Size: about 5 files, 250 lines.

Read: plan CC-13; `gui/fluid/reportscales.h` (Task 4); `gui/fluid/results.h`;
`rg -n "fluid_report\|printf" gui/fluid/report.cpp` (first 15 hits) and 40
lines around the per-body section; `rg -n "\"acceleration\"" gui/fluid/fluiddesign.cpp`
(how an optional block is written only when not default).

Implement:

- `FluidDesign` gains `ReportScales reportScales;` with
  `struct ReportScales { QString length, label; bool isDefault() const { return length.isEmpty(); } };`
  JSON key `"report_scales"` written only when not default.
- `reportscales.h`: `std::optional<double> reportScaleLength(const FluidDesign &, QString *why);`
  (SI metres; evaluates `length` with `withMeasureParameters`).
- Report procedure prints the free area of each body:
  `printf "fluid_free_area %d %.17g\n", <ordinal>, sum(body[<ordinal>].facets, area)`;
  `parseReport` reads it into a new `QMap<QString,double> freeAreas`.
- `PhysicalResults::Body` gains `freeArea`; `resultRows` shows "Free surface
  area"; when a report scale exists, rows "V*", "E*", "Free area A*" and per
  wall "Wetted area A*" are added after the physical rows (E* = E/(σ₀
  L_ref²) with σ₀ the liquid tension in SI; V* = V/L_ref³; A* = A/L_ref²).
- `fluidshape.cpp`: `volume_mode = normalized` multiplies by L_ref³
  (refused with the reason when no report scale exists).

Tests: suite `reportscales` (extend): JSON round trip and default omission;
a slot design with `length = sqrt(area_tube/pi)` gives L_ref = √(A/π);
`results` suite: normalized rows for a synthetic result; a normalized plug
volume equals V*·L_ref³.

Check: suites; `templates` unchanged; all suites.

Commit: `feat(fluid): add report scales and normalized results`

## Phase CC5: studies and oracles

### Task 25: Axisymmetric meniscus oracle

Tier C. Size: 3 files, about 250 lines.

Read: plan CC-15; `reference/collicott-guide/appendices.md` (App. E
section); `gui/fluid/oracles.h`.

Create `gui/fluid/meniscus.h/.cpp`:

```cpp
#pragma once
#include <QVector>
namespace Fluid {
struct MeniscusSolution { double rho0 = 0, curvature = 0, volume = 0, freeArea = 0, wettedArea = 0, energy = 0, contactZ = 0; };
// Liquid bridge between parallel plates z = +-H/2, liquid at rho < rho(z), contact angle theta on both.
QVector<MeniscusSolution> plateBridge(double H, double volume, double thetaDegrees);
// Sleeve (annulus) in a circular tube of radius R, liquid between rho(z) and R, contact angle theta at both ends.
QVector<MeniscusSolution> tubeSleeve(double R, double volume, double thetaDegrees);
}
```

Equations (σ = 1, symmetric about z = 0): meridian (ρ(s), z(s)), tangent
angle φ from +z toward +ρ, dρ/ds = sin φ, dz/ds = cos φ, dφ/ds = K − cos φ/ρ,
start at (ρ0, 0) with φ = 0. RK4 with ds = 1e-4·(H or R), events by linear
interpolation.

- Bridge: stop at z = H/2; contact condition φ = 90° − θ. V = 2∫πρ² dz,
  A_FS = 2∫2πρ ds, A_WS = 2πρ_c², E = A_FS − cos θ·A_WS.
- Sleeve: stop at ρ = R; contact condition φ = θ. V = 2∫π(R² − ρ²) dz,
  A_FS = 2∫2πρ ds, A_WS = 2πR·2z_c, E = A_FS − cos θ·A_WS.
- Inner root: for given ρ0, K by scanning [−4/ρ0, 4/ρ0] in 200 steps for a
  sign change of (φ at the stop − condition), then 80 bisections; paths that
  never reach the stop within s = 50(H or R) count as no root.
- Outer root: scan ρ0 over (0.02, 0.999)·R (sleeve) or (0.02, 5)·H (bridge)
  in 400 steps for sign changes of V(ρ0) − V; refine each by 60 bisections;
  return every root (the gate picks the one closest to the engine's measured
  ρ0).

Tests: suite `meniscus`: a bridge at θ = 90° is a cylinder (K = 1/ρ0, V =
πρ0²H, E = 2πρ0H) to 1e-8; dE/dV = −K for a bridge at θ = 60° and a sleeve
at θ = 10° by central differences (δV = 1e-4·V) to 1e-5 relative;
`tubeSleeve(1, 3, 10)` returns at least one root with 0 < ρ0 < 1.

Add `fluid/meniscus.cpp` to `EVOLVER_MCP_SOURCES`.

Check: suite; all suites.

Commit: `feat(fluid): add axisymmetric meniscus oracles`

### Task 26: Continuation branch

Tier A. Size: 3 files, about 250 lines.

Read: plan CC-10, CC-11 and 4.7.

Create `gui/fluid/continuation.h/.cpp`:

```cpp
#pragma once
#include <QStringList>
#include <QVector>
#include <optional>
namespace Fluid {
struct ContinuationSettings { double v0 = 1, vMin = 0, vMax = 10, step = 0.1, minStep = 0.01; bool locateClassChanges = true; };
struct StepOutcome { bool converged = false; QString cls; int negative = 0; double lambdaMin = 0; QStringList events; double energy = 0; QString dump; };
struct ContinuationPoint { double v = 0; StepOutcome outcome; };
struct ContinuationBoundary { double vOk = 0, vFail = 0; QString cause; bool terminal = true; QString from, to; };
// "" when the outcome may be accepted; else the first of: solve_failed,
// unstable, wall_touch, self_proximity, loop_proximity.
QString terminalCause(const StepOutcome &);
class ContinuationBranch {
public:
    ContinuationBranch(const ContinuationSettings &, int direction);   // +1 up, -1 down
    void start(const StepOutcome &seed);       // the accepted seed at v0
    std::optional<double> next() const;        // the next volume to try; nothing when finished
    QString restoreFrom() const;               // dump to load before trying next(); empty: continue in place
    void record(double v, const StepOutcome &);
    bool finished() const { return done; }
    QVector<ContinuationPoint> points() const { return accepted; }
    QVector<ContinuationBoundary> boundaries() const { return found; }
private:
    enum Mode { Advancing, BisectTerminal, BisectClass };
    ContinuationSettings s; int dir; Mode mode = Advancing; bool done = false, retried = false;
    double good = 0, fail = 0, step = 0; QString goodDump, goodCls, failDump, failCls, cause, restore;
    QVector<ContinuationPoint> accepted; QVector<ContinuationBoundary> found;
    void accept(double v, const StepOutcome &);
    void boundary(double vOk, double vFail, const QString &cause, bool terminal, const QString &to = {});
};
}
```

Behaviour (write it exactly):

- `start`: good = v0, goodDump/goodCls from the seed, step = s.step,
  Advancing.
- `next`: Advancing: v = good + dir·step clamped to [vMin, vMax]; if good is
  already at that bound, the branch is finished with a non-terminal
  `range_end` boundary. Bisect modes: v = (good + fail)/2, except the
  solve_failed retry (below) which returns `fail`.
- `record` with c = terminalCause(o) and changed = (c empty and o.cls !=
  goodCls):
  - Advancing: c non-empty → fail = v, cause = c, restore = goodDump,
    BisectTerminal. changed and locateClassChanges → fail = v, failDump =
    o.dump, failCls = o.cls, restore = goodDump, BisectClass. changed and
    not locating → record a non-terminal `class_change` boundary (good, v)
    and accept. Otherwise accept; step = min(2·step, s.step).
  - BisectTerminal: c non-empty → fail = v (cause = c), restore = goodDump;
    otherwise accept v (a class change here records a non-terminal boundary
    without locating).
  - BisectClass: c non-empty → switch to BisectTerminal with fail = v;
    o.cls == goodCls → accept; else fail = v, failDump = o.dump, failCls =
    o.cls, restore = goodDump.
  - After any record in a Bisect mode, when |fail − good| ≤ minStep:
    BisectClass → record the `class_change` boundary (from goodCls to
    failCls), accept the fail point (good = fail, goodDump = failDump,
    goodCls = failCls), restore = failDump, Advancing. BisectTerminal with
    cause `solve_failed` and not yet retried → retried = true and next()
    returns fail once (restore = goodDump); success accepts it and returns to
    Advancing with step = minStep; failure records the boundary. Any other
    BisectTerminal → record the terminal boundary (good, fail, cause),
    finished.
- `accept`: push the point, good = v, goodDump = o.dump, goodCls = o.cls,
  restore = "" (continue in place), retried = false.

Tests: suite `continuation` with a synthetic model (exists for 0.5 ≤ v ≤ 3.7,
class "A" below 2.2 and "B" above, unstable outside, and a spurious
solve_failed the first time v ∈ (1.40, 1.45) is tried):

- up from 1.0 with step 0.25, minStep 0.01: one class boundary with vOk and
  vFail within 0.01 of 2.2 (from A to B), a terminal `unstable` boundary
  within 0.01 of 3.7, no boundary near 1.4, every accepted point inside
  [0.5, 3.7];
- down from 1.0: terminal boundary within 0.01 of 0.5;
- `restoreFrom` is the last accepted dump after every failure and empty
  after every acceptance;
- the number of `record` calls up the branch is at most 40;
- vMax = 3.0 ends with a `range_end` boundary.

Add `fluid/continuation.cpp` to `EVOLVER_MCP_SOURCES`.

Check: suite; all suites.

Commit: `feat(fluid): add the continuation branch for existence limits`

### Task 27: Existence runner

Tier C. Size: 3 files, about 400 lines (split at the numbered steps if
larger).

Read: `gui/mcp/tools_criticalfill.h` (whole) and `tools_criticalfill.cpp`
around `void findCriticalFill` (120 lines) and `driveCriticalFill` (80
lines); `gui/mcp/enginepool.h`; `gui/mcp/runstore.h`; `gui/checkpoints.cpp`
lines 1-40 (dump and restore rules); Tasks 17, 21, 22, 23, 26 headers.

Create `gui/mcp/existence.h/.cpp` (in `EVOLVER_MCP_SOURCES`):

```cpp
#pragma once
#include "jobs.h"
#include "sessions.h"
#include "enginepool.h"
#include "toolregistry.h"
namespace Mcp {
// args: design (JSON), family (FluidShape id), theta (degrees), geometry ({name: value}),
// v0 ([V*...] tried in order), v_min, v_max, step, min_step, directions ("both"|"up"|"down"),
// thresholds ({proximity, wall}), schedule ("fluid_solve"), normalized (bool: V* when report scales exist)
QJsonObject existenceSchema();
void findExistence(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                   const QJsonObject &args, ToolContext, std::function<void(ToolResult)>);
}
```

Steps:

1. Prepare a design copy: only the family unsuppressed among FluidShapes;
   geometry overrides set the named parameters' expressions; a runtime
   parameter `cc_theta` is added and the contact angle of the family's fluid
   on its host set to `cc_theta` (CC-14). Generate on a worker thread (as
   `findCriticalFill` does) and refuse with the generator's errors.
2. Acquire one engine from the pool (`-p1`, D-212), apply the datafile, set
   `cc_theta := θ`, set `volume_<fluid> := V0` (model units; V* times
   L_ref³/L0³ when normalized), run the schedule, then the evaluation step
   (3). If it is not acceptable, try the next V0; none → the job ends with
   `no_seed`.
3. Evaluation step at volume v: ramp `body[n].target` from the current
   target to v in 5 substeps, each followed by `g 5`; then the schedule; then
   `stabilityCommand(pins)` with the pins from `rigidPins`; then
   `acquireInterface` → `classifyInterface` and `detectEvents`; then `dump`
   to `<run folder>/v<index>.dmp`. Build a `StepOutcome` (converged from the
   schedule result as `criticalFillConvergence` decides; negative and
   λ_min; class; events; energy from published state; dump path).
4. Drive one `ContinuationBranch` per direction: before each attempt, when
   `restoreFrom()` is not empty, reload that dump through the engine model
   route and re-submit the generated program text if the dump lacks the
   procedures (check once and record which is true in the task report).
5. Every attempt is a RunStore row (kind `existence_point`) with
   results.json: v, V*, θ, class, signature, energy, E*, free and wetted
   areas (from `fluid_report`), pressure, λ_min, negative, neutral, events,
   dump. The job result holds the accepted points and boundaries of both
   branches, compact (MR-4), and a resource link to a CSV.
6. Cancellation stops the engine and ends with the points so far; the job
   returns within 20 s with progress (MR-4i).

Tests: suite `existence` with a fake runner hook (copy the testing seam of
`driveCriticalFill`, which takes a probe runner function): the job drives
two branches, honours restore requests, stops on cancel and writes
compact results. The real-engine gate is Task 30.

Check: suite; `mcpcriticalfill` still passes; all suites.

Commit: `feat(mcp): find existence limits by continuation`

### Task 28: Regime map model

Tier A. Size: 4 files, about 350 lines.

Read: plan CC-12 and 4.7; `gui/fluid/fluiddesign.h`; Task 26 header.

Create `gui/fluid/regime.h/.cpp`:

```cpp
#pragma once
#include "fluiddesign.h"
namespace Fluid {
struct RegimeSettings {
    QStringList families;                  // FluidShape feature ids
    QString angles = "10:10:80";               // wetting only (U-7)
    QString stage = "existence";              // "existence" | "energy" (CC-12, U-11)
    QMap<QString,QString> derived;            // name -> "split:<family id>" (CC-22)
    QString vFrom = "0.2", vTo = "7", vStep = "0.1", vMinStep = "0.01";
    QString geometryParameter, geometryValues;
    QMap<QString,QString> seedVolumes;     // family id -> "1, 2, 3"
    QMap<QString,bool> events;             // absent = on
    QString tie = "1e-6";
    bool isDefault() const;
    QJsonObject toJson() const;
    static std::optional<RegimeSettings> fromJson(const QJsonObject &, QString *error);
};
// "a:b:c" (from a, step b, to c inclusive within 1e-9) or "a, b, c".
std::optional<QVector<double>> parseNumberList(const QString &, QString *why);
struct RegimePoint { QString geometry, family, cls, signature, runId, dump; double theta = 0, v = 0, energy = 0, freeArea = 0, wettedArea = 0, pressure = 0, lambdaMin = 0; int negative = 0, neutral = 0; QStringList events; };
struct RegimeBoundary { QString geometry, family, cause, from, to; double theta = 0, vOk = 0, vFail = 0; bool terminal = true; };
struct RegimeWinner { QString geometry, cls, family, runnerUp; double theta = 0, v = 0, margin = 0; bool tie = false; int candidates = 0; };
// Branch = points with the same geometry, family and theta, sorted by v.
// At each grid v inside a branch's accepted range, its energy is the linear
// interpolation of its neighbours (exact at a point) and its class the
// nearest point's. Least energy wins; tie when E2 - E1 <= rel*max(1,|E1|) + abs.
QVector<RegimeWinner> regimeWinners(const QVector<RegimePoint> &, const QVector<double> &grid,
                                    double tieRelative, double tieAbsolute = 1e-9);
// CC-22: split sleeve from one family's points. For each accepted point p of
// `family` (per geometry and theta) without the event "mirror_touch": a point
// with family = name, cls "Split sleeve", v = 2 p.v, energy, freeArea and
// wettedArea doubled, other fields copied. Boundaries: the family's upper
// boundary at v (or its first mirror_touch point) becomes one at 2v with the
// same cause, or "mirror_touch".
QVector<RegimePoint> splitBranch(const QVector<RegimePoint> &, const QString &family, const QString &name);
QVector<RegimeBoundary> splitBoundaries(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &,
                                        const QString &family, const QString &name);
QByteArray regimePointsCsv(const QVector<RegimePoint> &);       // "name [unit]" headers, 17 digits
QByteArray regimeBoundariesCsv(const QVector<RegimeBoundary> &);
QByteArray regimeWinnersCsv(const QVector<RegimeWinner> &);
QJsonObject regimeSidecar(const QString &table, const FluidDesign &, const RegimeSettings &);  // provenance (design sha256, settings, units)
}
```

`FluidDesign` gains `RegimeSettings regime;` with JSON key `"regime"`
written only when not default.

Tests: suite `regime`: settings JSON round trip and default omission
(including `stage` and `derived`); `parseNumberList("10:10:80")` has 8
values, `"1, 1.5, 3"` has 3, `"1:0:2"` is refused; `splitBranch` on a drop
branch E = v^0.8 for v in [0.1, 2] (concave) gives E = 2(v/2)^0.8 for v in
[0.2, 4], skips points with `mirror_touch`, and loses to the single drop at
every v where both exist; winners on synthetic branches (a plug branch E = 3 − 0.5v for v
in [2, 6], a drop branch E = 1 + 0.2v for v in [0.5, 4]) on the grid
0.5:0.1:6: at v = 1 only the drop (1 candidate), at v = 2 the drop wins
(1.4 < 2.0), at v = 3 the plug wins (1.5 < 1.6), the winner changes between
v = 2.8 and 2.9 (the crossing is v = 20/7), at v = 5 only the plug; two
branches equal within 1e-6 relative give a tie; CSV headers and row counts;
the sidecar holds the design hash.

Add `fluid/regime.cpp` to `EVOLVER_MCP_SOURCES`.

Check: suite; `fluiddesign` and `templates` unchanged; all suites.

Commit: `feat(fluid): add the regime map model`

### Task 29: Regime map runner

Tier C. Size: 3 files, about 300 lines.

Read: `gui/mcp/existence.h/.cpp` (Task 27); `gui/fluid/regime.h`;
`gui/mcp/policy.h` (budget); `gui/mcp/jobs.h`.

Create `gui/mcp/regimerun.h/.cpp` (in `EVOLVER_MCP_SOURCES`):

```cpp
namespace Mcp {
QJsonObject regimeMapSchema();
// args: design (JSON); settings (RegimeSettings JSON, default the design's regime block);
// engines (default the budget's); output (project-relative folder, default runs/regime-<time>)
void runRegimeMap(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                  const QJsonObject &args, ToolContext, std::function<void(ToolResult)>);
}
```

- Stage `existence` (CC-12): jobs are every (geometry value, family, θ);
  each runs `findExistence` logic (share the step code; do not duplicate)
  with both directions and the family's seed volumes. For a family named in
  a `split:` derived entry, the step sets `EventInput::mirrorNormal` to the
  unit direction from the profile centre to the family's anchor point.
  Outputs `points.csv` and `boundaries.csv`; no winners.
- Stage `energy`: args gain `existence` (the folder of a finished existence
  output). No engine runs. Refuse an output whose sidecars say
  `"complete": false` or name a different design sha256. Add the derived
  branches with `splitBranch`/`splitBoundaries`, then `regimeWinners`, and
  write `winners.csv` (and the derived points and boundaries as
  `derived-points.csv`, `derived-boundaries.csv`) beside the inputs.
- Estimate points = jobs × ((vTo − vFrom)/vStep + 4·log2(vStep/vMinStep));
  above the budget's sweep points → `needs_confirmation` (MR-7).
- Run at most `engines` jobs at once; progress names the job and its
  current V*.
- On finish of either stage: write its tables with sidecars under the
  output folder (policy-checked writes; the energy stage's winners use the
  grid vFrom:vStep:vTo per geometry value and θ); return counts, per-family
  existence ranges per θ (compact) and resource links.
- Cancel stops all jobs; partial tables are written with
  `"complete": false` in the sidecars.

Tests: suite `regimerun` with the fake step runner: job expansion count,
budget confirmation, partial output on cancel, no `winners.csv` after the
existence stage, the energy stage refusing a partial or foreign existence
output, and winners file content for a synthetic case with a plug, a drop
and its split sleeve.

Check: suite; all suites.

Commit: `feat(mcp): run regime maps over families, angles and geometry`

### Task 30: Physics route part 3: limits, sleeves, bridges, stability, gap, split, migration

Tier B. Size: 2 files, about 250 lines.

Read: `gui/verify_channelphysics.cpp`; plan section 6 (G-CC4, G-CC5, G-CC6,
G-CC8).

Extend `--verify-channel-physics`:

- G-CC4: circular tube r = 1, plug at θ = 20°, 40°, 60°, 80° started at
  V_min + 1, `findExistence` downward with step 0.1 and minStep 0.01; the
  lower boundary's cause is `self_proximity` and its vFail is within the
  tolerance of `plugMinimum`.
- G-CC5: sleeve, circle r = 1, θ = 10°, V = 3: energy against the
  `tubeSleeve` root closest to the engine's minimum free-surface radius.
- G-CC6: bridge between the flats of an AR 5 slot (perimeter 2π), θ = 60°,
  V = 0.05: energy against `plateBridge` with H = 2R_E.
- G-CC8: stability counts: circular plug (0 negative), sleeve θ = 50°,
  V* = 5 (0 negative), sleeve θ = 50°, V* = 2 (negative ≥ 1, or the
  existence runner reports no stable seed).
- G-CC9 (gap energy, plan section 6): the circular plug θ = 30°,
  V = V_min + 1 at mesh lengths 0.2, 0.1, 0.05 with gap constant 1 and 0,
  error against `plugEnergy`; G-CC5's sleeve the same way; the gap-1 error
  is the smaller at every length. The stability command on each gap-1 state
  runs without error 1604 and gives G-CC8's counts.
- G-CC10 (split sleeve): AR 2 ellipse (perimeter 2π), θ = 30°. Single end
  drop at V* = 0.2 and 0.4; a design with two Drops of V/2 at `anchor_s` 0
  and 0.5 (two liquids, two bodies) at V* = 0.4 and 0.8; total energy of the
  two-body run against `splitBranch` of the single runs.
- G-CC11 (migration): same tube and θ, V* = 0.3, a Drop at `anchor_s` 0.25
  and one at 0, solved and probed without in-plane pins. Pass: the side seed
  ends with its centroid moved toward an end by more than 0.5 b, or with at
  least 1 negative eigenvalue; the end seed has 0 negative and the lower
  energy.
- G-CC7 replay for each generated model.

Fix tolerances at this first run; evidence in
`planning/fluid/validation/cc-task-30/checks.txt` and a phase summary
`planning/fluid/validation/CC5.txt` (gates G-CC1 to G-CC11 with values).

Check: build; route; all suites.

Commit: `test(fluid): gate existence limits, sleeves and bridges`

## Phase CC6: MCP

Start this phase only after `mcp-research` Task 45 is committed (the RESEARCH
tab, Figures view and the committed `tools_topology.cpp`).

### Task 31: Design edit operations for channels

Tier B. Size: 4 files, about 250 lines.

Read: `gui/mcp/AGENTS.md`; `gui/mcp/designops.h` and `designops.cpp` (the
operation table and one existing operation end to end, for example the one
that edits `acceleration`); `rg -n "outline" gui/mcp/tools_design.cpp` and 60
lines around it; plan CC-16.

Implement `design_edit` operations (schema, validation, one Undo entry each):

| Operation | Arguments | Effect |
| --- | --- | --- |
| `tube_wall` | `sketch` (name or id), `name`, `extent` (`infinite` or a distance expression), `display_length`, `contact_angle` (expression), `symmetric` | Adds an Extrude Wall with `tube=inside`, the extent keys and a contact angle for the design's liquid |
| `place_fluid` | `shape`, `host`, `anchor_s`, `anchor_w`, `volume`, `volume_mode`, `thickness`, `centre`, `radius`, `name`, `suppress_others` (default true) | Adds a FluidShape (CC-6, CC-20) |
| `report_scales` | `length`, `label` (empty `length` removes the block) | Sets `report_scales` |
| `regime_settings` | the `RegimeSettings` JSON | Sets `regime` |

`design_get`'s outline lists Tube walls (profile shape, extent, patches),
FluidShapes (shape, host, volume, suppressed), report scales and the regime
block.

Tests: extend `mcpdesignops`: each operation's happy path and one refusal
(unknown host, non-closed sketch, bad list syntax); the outline contains the
new entries; catalog minor version bumped (AG-15) with the existing version
test updated.

Check: `mcpdesignops`, `mcpdesigntools`, `mcpversion` suites; all suites.

Commit: `feat(mcp): edit tube walls, fluid shapes, report scales and regime settings`

### Task 32: checks_get and stability_check tools

Tier B. Size: 4 files, about 250 lines.

Read: `gui/mcp/AGENTS.md` ("Add a curated tool"); `gui/mcp/tools.csv`;
`gui/mcp/tools_physics.cpp` (one tool end to end); `rg -n "registerCriticalFillTools" gui -g "*.cpp"`
(registration sites); Tasks 18 and 23 headers.

Create `gui/mcp/tools_channel.h/.cpp` (in `EVOLVER_MCP_SOURCES`) with
`registerChannelTools(...)` called wherever `registerCriticalFillTools` is:

- `checks_get` {session | design}: `designChecks` as an array of {severity,
  code, message, feature, fix}; summary "N errors, M warnings".
- `stability_check` {session, body (feature id)}: requires a converged
  current state; acquires the interface, picks pins with `rigidPins`, runs
  `stabilityCommand(pins)` through `Workspace::submit`, and returns
  {negative, neutral, lambda_min, eigenvalues[6], pins, class}. Refuses on a
  threaded engine with the D-170 text.

Rows in `tools.csv` (toolset `design` for `checks_get`, `jobs` for
`stability_check`; UI "Checks panel" and "Results Check stability").

Tests: suite `mcpchannel`: schemas validate; `checks_get` on a design with a
seed outside the wall returns `seed_outside`; `stability_check` against the
fake workspace sends the expected command text and parses a canned
transcript.

Check: suites; all suites.

Commit: `feat(mcp): add checks and stability tools`

### Task 33: existence_find, regime_map_run and the interface mode

Tier B. Size: 4 files, about 200 lines.

Read: `gui/mcp/tools_channel.cpp` (Task 32); `gui/mcp/existence.h`;
`gui/mcp/regimerun.h`; `gui/mcp/tools_topology.cpp` (`topology_get`
handler only; 80 lines); `gui/mcp/app/main.cpp` (where guide resources are
registered).

Implement:

- Job tools `existence_find` and `regime_map_run` wrapping Tasks 27 and 29
  (schemas from `existenceSchema()` and `regimeMapSchema()`); rows in
  `tools.csv` (toolset `jobs`).
- `topology_get` gains `mode` (`"tank"` default, `"interface"`); interface
  mode needs `body` (feature id) and returns the classifier result and
  events (advisory label in the summary).
- The `evolver://guide/fluid-statics` resource text gains a "Channels" part:
  prism walls, the exact wetting field (wetted area exact up to the contact
  edge chords), the guard, pins and the event list. Result provenance for
  prism contacts names "prism wall fields (CC-4)".

Tests: `mcpchannel` (job start returns within 20 s with an id; cancel), and
`mcptopology` interface-mode schema.

Check: suites; all suites.

Commit: `feat(mcp): add existence, regime map and interface tools`

### Task 34: Checkpoint A: agent reproduction over MCP

Tier B (campaign card: tools only, no product code). Use the campaign
prompt.

Steps, all through the Evolver MCP server in headless mode:

1. `design_new` (dimensionless), sketch a circle r = 1 (through
   `design_edit`), `tube_wall` infinite, `report_scales` length 1.
2. Plug at θ = 20°, 40°, 60°, 80°: `existence_find` downward from
   V_min + 1; compare each lower limit with Eq. 1 (`oracle_solve` if it
   exposes `plugMinimum`, else the formula in J-01's published text).
3. Plug energy at V_min + 1 vs Eqs. 2-4 and the linear law.
4. AR 1.01 ellipse, sleeve at θ = 30°, V* = 4: converged, class "Sleeve",
   `stability_check` 0 negative (inside Fig. 12's region).
5. AR 2 ellipse, θ = 30°: an end drop at V* = 0.3 is stable, and its
   energy is below a side-seeded drop's (G-CC11 through MCP).
6. `replay_cli` for each run.

Write `planning/fluid/validation/checkpoint-A/packet.md`: the table of
values with run ids, the replay results, and anything that failed. Stop for
the user's approval.

Commit: `docs(fluid): checkpoint A packet for capillary channels`

## Phase CC7: authoring UI

UI rules for every card in CC7 and CC8: follow plan section 5 exactly
(object names, interaction tables, budgets); one `applyDesignEdit` per user
action; dark and light themes through `theme.cpp`; new icons are 24 px
stroke SVGs in `gui/resources/icons/evolver/` (copy `ev-circle.svg`'s
attributes; the resource list is a glob, so re-run CMake configure);
every new ActionSpec gets a placement (copy the `design.critical_fill`
entries: `rg -n "design.critical_fill" gui/actions.cpp gui/shell.cpp gui/fluid/*.cpp`)
and, if the `actions` suite requires it, its `gui/commands/coverage.csv` row.

### Task 35: Ellipse sketch tool

Tier B. Size: 4 files, about 200 lines.

Read: `gui/fluid/sketchcontroller.h`; `gui/fluid/sketchshapes3.cpp` (slot
tool: `commitSlot` and its preview); `rg -n "Slot" gui/fluid/sketchpalette.cpp gui/fluid/sketchshapes2.cpp gui/fluid/designsketchscene.cpp`
and 20 lines around each hit; plan 5.2 (Ellipse tool).

Implement `SketchTool::Ellipse` (action `design.sketch_tool_ellipse`, SKETCH ›
CREATE after Slot, icon `ev-ellipse`, object name `sketchToolEllipse`)
with the three-click interaction of plan 5.2, live preview, snapping like
Circle, Shift snapping the major axis to 15°, Esc behaviour, and drawing of
committed ellipses in the sketch scene and in the Design viewport. Dimension
tool: clicking an ellipse proposes Radius (b); centre-to-axis-point Distance
proposes a.

Tests: extend `sketch` or `designcommands` suites: three synthetic clicks
create one ellipse with the expected centre, axis point and b; Esc after
two clicks creates nothing; undo removes it in one step.

Check: suites; all suites.

Commit: `feat(gui): add the ellipse sketch tool`

### Task 36: Extrude as Tube wall

Tier B. Size: 4 files, about 250 lines.

Read: `gui/fluid/designcommandmodel.h`; `designcommandmodel.cpp` around
`const QStringList extentKeys` and `if (kind == CommandKind::Extrude)` (60
lines each); `rg -n "wallSurface" gui/fluid/roleproperties.cpp` (Properties
rows for walls); plan 5.2 (Extrude dialog).

Implement:

- Extrude dialog rows `extrudeResult` (Solid, Tube wall (fluid inside),
  Surface), `extrudeExtent` gains "Through all (infinite)" when the result is
  Tube wall, `extrudeContactAngle` row for Tube walls (default 90). Choosing
  Tube wall sets the role to Wall and locks the role row; Surface keeps the
  existing open-profile behaviour; Solid is today's behaviour.
  `extrudeGapEnergy` (check, on) and `extrudeGapConstant` (default 1) show
  for Tube walls only and write `dims["gap_constant"]` (unchecked writes
  `0`; the default is not written, per the Global Constraints).
- Properties for a Tube wall: profile shape (read-only: Circle, Slot,
  Ellipse, Rounded rectangle, Sectors), patch list with editable names
  (`dims["patch_names"]`, comma separated; Task 5 reads it when present),
  extent and display length, contact angle per liquid, and the
  representation shown as "Profile level set (contact lines cross segment
  joins)" without a chooser.
- Generated text for capped solids is unchanged.

Tests: `designcommandmodel` suite: the rows for each result; choosing Tube
wall writes `tube=inside` and role Wall; infinite writes `extent=infinite`;
unchecking the gap energy writes `gap_constant=0`; cancel writes nothing.

Check: suites; all suites.

Commit: `feat(gui): extrude a profile as a tube wall`

### Task 37: Place fluid

Tier C. Size: about 5 files, 450 lines (split at steps if larger).

Read: plan 5.2 (Place fluid) and CC-6, CC-20; `gui/fluid/commanddialog.h`;
`gui/fluid/fluidshape.h`; `gui/fluid/designchecks.h`;
`rg -n "design.place\"" gui/fluid/*.cpp gui/shell.cpp` (the existing Place
on face picking) and 60 lines around the picking code; `gui/viewport.h`
(pick API only).

Create `gui/fluid/placefluidpanel.h/.cpp` (evolver-gui list):

1. Action `design.place_fluid` (FLUID › PLACE, large, icon
   `ev-place-fluid`, shortcut P when a Tube wall is selected) opens
   `fluidPlaceDialog` docked right.
2. Shape cards (`placeShapeDrop`, …, `placeShapeBlob`) as checkable tool
   buttons with icons and one-line descriptions; host chooser `placeHost`;
   `placeVolume` with `placeVolumeMode` (V* only when report scales exist);
   `placeThickness` (Sleeve); Blob `placeRadius`.
3. Viewport picking on the host face: hover draws a ghost marker; click sets
   anchor_s and anchor_w (closest wall point by `prismPoint` search: 256
   samples in s, then golden-section refinement).
4. Preview: build the `ShapeMesh` on a worker thread (QtConcurrent or a
   QThread) after a 250 ms debounce unless the estimated triangle count is
   below 20,000 and the build takes under 150 ms; draw it translucent in the
   liquid colour with contact loops highlighted; show the seed volume and
   requested volume; never block the UI.
5. Checks strip `placeChecks`: `designChecks` of the candidate design;
   `placeOk` disabled while an error shows; Fix buttons apply to the
   candidate.
6. OK: one `applyDesignEdit` ("Place <shape>"); suppress other shapes on the
   host and show a toast naming them (CC-20). Cancel and Esc change nothing.

Tests: a unit suite for the pure parts (anchor search, candidate design
construction, OK/cancel behaviour through a fake commit function); the
visual check is Task 40.

Check: suites; all suites.

Commit: `feat(gui): place fluids with starting shapes`

### Task 38: Checks panel and status chip

Tier B. Size: 4 files, about 250 lines.

Read: plan 5.2 (Checks) and 4.8; `gui/fluid/designchecks.h`; how an
existing dock or panel registers in the Design workspace
(`rg -n "criticalFillPanel" gui/shell.cpp gui/fluid/*.cpp`, 30 lines each);
the status bar code (`rg -n "statusBar()" gui/shell.cpp`, first 5 hits).

Create `gui/fluid/checkspanel.h/.cpp`: `designChecksPanel` (DESIGN ›
INSPECT › Checks, icon `ev-checks`) with rows (severity icon, message,
feature, Fix button `checkFix_<code>`), recomputed after every design edit
(pure call; under 20 ms for 50 features); clicking a row selects the
feature; `designChecksChip` in the status bar with counts (error red,
warning amber, info grey; colours from the theme with 4.5:1 text contrast)
that opens the panel. Generate (`design.study_generate`) is disabled while
errors exist, with the first error as tooltip. `fillet_corners` opens the
sketch fillet tool on the host's sketch instead of editing.

Tests: unit suite for the row model (severity order, fix enablement);
Generate enablement with and without errors.

Check: suites; all suites.

Commit: `feat(gui): show design checks with fixes`

### Task 39: Browser, Properties and Results for shapes

Tier B. Size: about 5 files, 250 lines.

Read: `rg -n "designTree" gui/fluid/designworkspace.cpp` (Browser build, 60
lines); `gui/fluid/roleproperties.cpp` around the Liquid rows;
`gui/fluid/resultspanel.cpp` (whole; 229 lines); Tasks 22-24 headers.

Implement:

- Browser: a "Starting shapes" group under each Tube wall listing its
  FluidShapes with a radio indicator for the active (unsuppressed) one;
  clicking the radio activates it and suppresses the others (one Undo entry).
- Properties for a FluidShape: shape, host, anchor, volume with mode, shape
  keys, and the seed volume (read-only).
- Contact angle row inline in Wall Properties for each liquid (writes
  `angles`).
- Results: after Update report, rows "Interface shape" (classifier class,
  advisory label), "Free surface area", the normalized rows (Task 24), and
  Check stability uses `stabilityCommand(pins)` when the study has pins,
  showing negative, neutral and λ_min.

Tests: unit tests for the Browser grouping model and the activation edit;
`results` suite for the new rows.

Check: suites; all suites.

Commit: `feat(gui): manage starting shapes and show interface results`

### Task 40: Authoring route and checkpoint B

Tier B. Size: 3 files, about 300 lines.

Read: `gui/verify_fluidwalls.cpp` lines 1-120 (helpers and capture);
`gui/main.cpp` route anchors.

Create `gui/verify_channelui.cpp` with `--verify-channel-authoring`
(route `channel-authoring`): through production controls only: new
dimensionless design; sketch a Slot; add parameter `AR = 1.5` and set the
slot dimensions to the constant-perimeter expressions; Extrude › Tube wall ›
Through all; contact angle 30; Place fluid › Drop on a cap (click on the
wall), then Plug, Sleeve, Bridge (AR 3 variant), Blob; move a drop anchor
outside and see `seed_outside` in Checks, apply its Fix; Generate, Apply,
Solve; Update report shows "Interface shape"; Check stability shows the
counts. Also a sketch with the Ellipse tool extruded as a Tube wall with a
side drop.

Captures (whole window, DPR 1 and 2): sketch with dimensions, Extrude
dialog, Tube wall Properties, Place fluid for each shape, Checks with an
error and after Fix, Results. Evidence:
`planning/fluid/validation/cc-task-40/checks.txt` and the captures under the
build tree; copy the eight key PNGs to
`planning/fluid/validation/checkpoint-B/` for the user.

Stop for the user's screenshot approval (checkpoint B).

Commit: `test(gui): verify channel authoring in the real window`

## Phase CC8: study and results UI

### Task 41: Regime map setup and run

Tier B. Size: 4 files, about 300 lines.

Read: `gui/fluid/criticalfillpanel.cpp` lines 40-90 (its private MCP stack
`Search` and how it starts and polls a job); plan 5.2 (Regime map setup);
`gui/fluid/regime.h`; `gui/mcp/regimerun.h`.

Create `gui/fluid/regimepanel.h/.cpp`: `regimePanel` (STUDY › MAP ›
Regime map, icon `ev-regime`; Run map `design.study_run_regime`) with every
field of plan 5.2 bound to the design's `regime` block (edits merge into one
Undo entry per field while typing); Run computes the estimate and asks to
confirm when it exceeds the budget; runs `runRegimeMap` through a private MCP
stack copied from the critical-fill panel; `regimeProgress` lists jobs with
family, θ, current V*, accepted points and boundaries found; Stop cancels
and keeps partial results; finished runs open the Map results.

Tests: unit suite for field binding and the estimate; a fake run through the
job stack shows progress rows.

Check: suites; all suites.

Commit: `feat(gui): set up and run regime maps`

### Task 42: Regime map plot

Tier C. Size: 3 files, about 350 lines.

Read: plan 5.2 (Map results); `gui/fluid/regime.h`; `gui/fluid/sweepplot.h`
and `sweepplotmodel.cpp` (how an existing plot separates a pure model from
painting); `gui/theme.h`.

Create `gui/fluid/regimeplot.h/.cpp`:

- `RegimePlotModel` (pure): from points, boundaries and winners for one
  geometry value, cells (θ rows × V* grid columns, each spanning to the
  midpoints of its neighbours) coloured by winning class, tie cells hatched;
  boundary polylines per family and cause (x = (vOk + vFail)/2, y = θ),
  sorted by θ; axis ranges; legend entries; `hit(QPointF)` returns the cell
  or the nearest boundary within 6 px.
- `RegimePlot` widget (`regimeMapPlot`): x = V*, y = θ (like the paper's
  figures), class colours with distinct lightness (Plug, Sleeve, Bridge,
  Side drop, End-cap drop, Flat drop, Drop, Free drop; tie hatched), dashed
  boundaries with a short cause label at the line's end, hover tooltip with
  the classes and energies at that cell, click selects a point.

Tests: suite `regimeplot` for the model: cell layout for a 3 × 4 grid,
tie hatching flag, boundary ordering, hit testing; paint is covered by the
route.

Check: suite; all suites.

Commit: `feat(gui): draw regime maps`

### Task 43: Map results view

Tier B. Size: 4 files, about 350 lines.

Read: plan 5.2; `gui/fluid/regimeplot.h`; `gui/fluid/sweepplot.h`;
`gui/research/` public headers (how approved traces are read; `rg -n "approved_by" gui/research`);
`gui/checkpoints.cpp` lines 1-40 (loading a dump safely).

Create `gui/fluid/regimeview.h/.cpp`: `regimeMapView` in RESULTS › REPORT ›
Map (`design.show_regime`, icon `ev-map`) with `regimeGeometryValue`,
`regimeMapPlot`, `regimeEvPlot` (branches for the selected θ, one colour per
class, unstable continuation dotted), `regimeExistenceTable` (family × θ:
V*_low, V*_high and causes), `regimePointInspector` (class, signature,
energies, λ_min, events, run id) with `regimeLoadState` (asks "Replace the
current model with this state?", then loads the dump through the checkpoint
restore route), `regimeExport` (CSV, sidecars, PNG of the map) and
`regimeCompareTrace` (list of approved traces in the open research project;
overlays the chosen trace's polylines in map coordinates).

Tests: unit tests for the existence-table model and the trace coordinate
mapping.

Check: suites; all suites.

Commit: `feat(gui): show regime map results`

### Task 44: Regime route and checkpoint C

Tier B. Size: 2 files, about 250 lines.

Read: `gui/verify_channelui.cpp` (Task 40).

Add `--verify-regime-map` (route `regime-map`) to `verify_channelui.cpp`:
open the AR 1.5 stadium template design (or build it as in Task 40 if Task
45 has not run), set a small regime (families drop, plug, sleeve; angles
30:30:150; V* 1:0.5:6; min step 0.05), run it through `regimeRun`, wait,
check that every job finished, the map has cells and at least one boundary
per family, the existence table is filled, a point loads into the engine
after confirmation, and the export files exist. Captures (DPR 1 and 2):
setup, progress, map, E-V plot, inspector, compare overlay (use a synthetic
approved trace in a temporary project). Copy the key PNGs to
`planning/fluid/validation/checkpoint-C/`.

Stop for the user's screenshot approval (checkpoint C).

Commit: `test(gui): verify regime maps in the real window`

## Phase CC9: templates and docs

### Task 45: Templates 16 and 17

Tier B. Size: about 4 files.

Read: `gui/fluid/templates.cpp` (whole if under 600 lines, else around the
template list); `rg -n "author-fluid-templates" gui/main.cpp gui/*.cpp`;
`gui/verify_fluidtemplates.cpp` around its template count.

Author through `--author-fluid-templates`:

- `16-flattened-tube.fe`: dimensionless, parameters `AR = 1.5`,
  `RE = pi/(2*(AR-1)+pi)`, `LF = (pi - pi*RE)/2`, a Slot sketch "Tube
  profile" with centres (±LF, 0) and radius RE, an infinite Tube wall, a
  runtime parameter `th = 30` as the contact angle, report scale
  `sqrt(area_tube_profile/pi)` labelled "√(A/π)", FluidShapes End-cap drop
  (drop on `cap +u`), Side drop (blob centred at `(LF, 0, 0)` with radius
  `1.2*RE`, plan 2.4; a drop this large is refused), Flat drop
  (drop on `flat -v`), Plug, Sleeve, Bridge (the last four suppressed). No
  regime block: the stadium is a product example, not a campaign geometry
  (U-12).
- `17-elliptic-tube.fe` (the Problem 5 template): an Ellipse sketch, `AR =
  2`, `a = pi/(2*ellipticE(1-1/AR^2))`, `b = a/AR`, an infinite Tube wall
  with gap energy on (constant 1), runtime `th = 30`, the same report scale,
  FluidShapes End drop (drop at the default anchor, the `end +u` end), Side
  drop (drop at `anchor_s` 0.25, suppressed; it shows `seed_drifts`), Plug
  and Sleeve (suppressed), and a regime block: families End drop, Side drop,
  Plug, Sleeve; derived `split_sleeve = split:<End drop id>`; angles
  `10:10:80`; V* 0.1:0.1:7; stage `existence`.

Update the template list, the template route's expected count and the
user-guide template table.

Check: `templates` suite; `--verify-fluid-templates` route; all suites.

Commit: `feat(fluid): add flattened and elliptic tube templates`

### Task 46: Docs, coverage and status

Tier B. Docs only.

Update: `gui/user-guide.html` (sections "Channels and tubes", "Place fluid",
"Checks", "Regime maps", with the Problem 5 workflow as the worked example);
`gui/commands/coverage.csv` rows for the new actions, then run
`py -3 planning/gui/validation/V14-coverage.py`;
`reference/collicott-guide/gates-and-gaps.md` (channel gates G-CC1 to
G-CC8 now exist); a short "Capillary channels" paragraph in `CLAUDE.md`
under the fluid modeler bullet (prism walls, FluidShape, checks, classifier,
regime maps, D-223); `planning/gui/STATUS.md`.

Check: coverage script output unchanged except the new rows; `git diff --check`.

Commit: `docs(fluid): document capillary channels`

## Phase CC10: campaign (tools only; campaign prompt)

Every number comes from an Evolver run with a passing `replay_cli`, or from
the oracles. Fix each target's tolerance at its first evaluation and write
why. Traces of published figures need the user's approval in RESEARCH ›
Figures before a `trace` gate can pass. Crop a figure that is in both
sources from the paper (`source/jaron-collicott-2008.pdf`); crop thesis-only
figures from `source/jaron-2007-ms-thesis.pdf` (PDF page = thesis page + 12 in the main text;
see plan 0.1). Crop circular-tube figures from
`source/collicott-lindsley-frazer-2006.pdf` ("PoF Fig. n").
Trace tolerances follow A-09 and A-10. Wetting angles only, 10°-80°
(U-7). Every Problem 5 run uses the ellipse (U-12); no stadium regime map
is run. Deferred targets (plan section 7) are not evaluated.

### Task 47: Figures and the circular baseline

1. Register and trace (`figure_register`, `research/tools/pdf_figure.py`,
   `digitize_curve.m`; one trace per boundary line or curve, named after
   the letters where given, wetting half only): PoF Figs. 6, 7, 8, 10, 12,
   13, 14, 15, 16 (for example `pof-fig16-OK`, `pof-fig6-CEFMO`); paper
   Figs. 4, 6, 10, 11, 12, 13, 15, 16, 17 (`fig16-DEF`); thesis Figs. 5.8, 5.9,
   5.10, 5.18, 5.19 (`thesis-fig5.18-DEF`). Ask the user to approve the
   overlays.
2. J-01, J-02 and C-07 (plug limits, energies, lines and pressure,
   θ = 10°-80°; the worked example of D-12).
3. C-01 and C-02 (`existence_find` for the drop's and the annulus's
   maximum volume in the circle, θ = 10°-80°, with causes).
4. C-03 to C-05 (annulus and drop E-V and pressure; Fig. 15 at 10° and 60°).
5. J-03 (AR 1.0 regime map with drop, plug and sleeve families: existence
   stage, then energy stage) against both traces; settle D-13. C-06 and
   J-14 from the same output. Mesh check (A-06) at two mesh lengths.

Commit: `docs(research): circular baseline and figure traces`

### Task 48: Sleeves in near-circular ellipses

Trimmed by U-15 (about 40 job-hours). J-05: sleeve E-V at AR 1.1 and 1.5 for
θ = 10° and 60° (compare with Fig. 13). J-06: `existence_find` for the
connected sleeve at θ = 10° over AR 1.5, 2.0 and 3.0: the largest AR with a
stable connected sleeve, and where it splits (U-9). J-04 (AR 1.01) is
deferred with AR 1.01 (U-14). Settle D-07 from the AR 1.1 run. Apply D-11
before calling a sleeve boundary a mismatch. Sleeves use the R-60/R-64
settings (CG 3000, certificate 1e-7). Replays follow U-13. Run through
`research/tools/campaign.py`.

Commit: `docs(research): sleeves in near-circular elliptic tubes`

### Task 49: Elliptic existence (stage 1, then stop for review)

P5-1 (ellipse geometry table from the evaluator). From template 17: the
regime map's existence stage at AR 1.1, 1.5 and 3.0 (U-14) with the End drop,
Side drop and Plug families at θ = 10°, 20°, 40°, 60° and 80°, and the Sleeve
family at θ = 10° and 20° only (U-15). Drops use refinements 2 where
refinement 1 gives a false high-angle limit (R-78). P5-2 (existence ranges per
shape per θ per AR, with the cause at each end; the split sleeve's range from
its derivation, CC-22), P5-5 (where each side-seeded drop went, or its negative
eigenvalue count at the side). Write `reports/existence.html` with
`report_build`: one table per AR and the existence bands plot per AR. Replays
follow U-13. Stop and ask the user to review the existence ranges (U-11)
before Task 50.

Commit: `docs(research): elliptic existence ranges`

### Task 50: Elliptic energy maps and the Jaron comparisons

Only after the user has accepted Task 49's ranges.

1. The energy stage on each Task 49 output (no engine runs): winners and
   the derived split sleeve per AR. P5-3 (minimum-energy maps per AR), P5-6
   (split sleeve vs plug above the end drop's maximum volume; where the
   connected sleeve gives way to the split one).
2. Compare with Jaron's traces (review gates): J-08 (end drop E-V vs Figs.
   10 and 11), J-09 to J-11 (AR 1.1, 1.5, 3.0 maps vs Figs. 15-17). J-12,
   J-16, T-1 and T-2 (AR 2.0 and 5.0) are deferred (U-14).
3. T-3 and T-4: plug `existence_find` downward at AR 1.0, 1.1, 1.5, 3.0
   (ellipse), θ = 10°-80°: minimum volume and minimum energy vs thesis
   Figs. 5.8 and 5.9. The AR 1.0 curves validate; settle D-08.
4. T-5: plug energies at two volumes per θ and AR; the slope against
   −cos θ·P/A (validates in any prism) and the lines against thesis Fig.
   5.10. Settle D-09.
5. P5-4: the boundary shift table, ellipse vs Jaron's stadium traces, per
   AR and boundary, with the sign and size of each shift.

Commit: `docs(research): elliptic energy maps and comparison with Jaron`

### Task 51: Problem 5 and the report (checkpoint D)

`report_build` writes `reports/replication.html` with: the circular-tube
validation by target (J and C targets); the Problem 5 answer for the
elliptic tube, wetting liquids: (a) a table of existence ranges [V*_low,
V*_high] per shape (end drop, side-seeded drop result, plug, connected
sleeve, split sleeve) per θ per AR with the cause at each end, and (b) the
minimum-energy maps with a short statement per AR of which shape wins where
several exist; the physics found for U-8 and U-9 (migration to the ends,
the split sleeve); the comparison with Jaron's paper and thesis (P5-4 and
the compare targets); and the deferred targets listed with the reason. Stop
for the user (checkpoint D).

Pictures (U-16): a render script in `research/tools/` draws a saved dump
(free surface coloured by mean curvature or plain, wall cut away, fixed camera
along the tube and across it) to PNG under `figures/states/`, registered with
`figure_register`. The report has one picture per family (end drop, side drop,
plug, connected sleeve, split sleeve) at a representative AR, θ and V*, and
the interesting cases: the last accepted and first failed state at each
existence limit, the end-drop class change, a side drop migrating to an end
(U-8), the AR 1.5 sleeve draining off the flats (U-9), and the AR 3.0
contact-line fold. Each picture's caption names its run, dump, AR, θ, V* and
E*.

Commit: `docs(research): Problem 5 answer and replication report`

## Phase CC11: release

### Task 52: Regression, numerics and package

Tier B. Run once, after `mcp-research` Task 53.

- `planning/gui/validation/regressions.ps1 -Build build-mcp-gui -Engine build-native/bin/evolver-engine.exe`
  (all routes, including `channel-physics`, `channel-authoring`,
  `regime-map`).
- `py -3 planning/gui/validation/24-numerical.py`.
- `gui/mcp/python/test_mcp.py` and the MCP routes listed in
  `gui/mcp/AGENTS.md`.
- `packaging/windows/stage.ps1` and `selftest.ps1`; record the new hashes.
- `planning/gui/STATUS.md` and `planning/fluid/validation/CC11.txt`.

Commit: `chore(release): validate capillary channels and rebuild the package`

### Task 52a: Type `set QUANTITY role` in the program author

Added 2026-11-16 from the Task 52 regression. Tier B.

`fe/ellipse-tube-sweep.cmd` (capillary branch) uses `set gap_quant
info_only` and `set gap_quant energy` (src/command.yac: SET QUANTITY_NAME_
with ENERGY, FIXED, CONSERVED or INFO_ONLY; doc/quants.htm). The program
author does not type that form, so the corpus holds source-only text for
`program.element_ops`, an implemented row, and the `element-ops` and
`acceptance` routes fail. Type it as a SetAttribute statement with no element
selector (or a new kind), with import, emission, checking (the name must be a
declared quantity; engine error 1736 roles), JSON, the Program editor form and
round-trip tests; then rerun `element-ops`, `acceptance` and the program
routes. Do not edit the sample file to avoid the form.

Commit: `feat(authoring): type set quantity role commands`

## Phase CC12: engine provenance (documentation)

Added 2026-11-02. Every gate so far compares the engine with an analytic
oracle (G-CC1 to G-CC6, G-CC9, G-CC10) or with a fresh CLI built from this
branch's `src/` (G-CC7). Nothing compares with unmodified Surface Evolver
2.30c, and existence points are never replayed (`replay: not_run` in every
existence row). This phase measures both gaps and documents them. It
changes no shipped executable, so it may run after Task 52 without new
package hashes. `src/` differs from the stock import (`eb23492c`) by the
bridge hooks (compiled out of the CLI), Win64 pointer casts, Windows heap
walking, a MinGW `setjmp` fix, `MAXPROCS` 4 to 64 and the threaded quantity
Hessian row offsets (`72aa15a1`, active only with more than one thread).
Every channel run uses `-p1`, so identical results are expected; the
phase turns that expectation into a measurement.

### Task 53: Stock 2.30c reference build

Tier B.

1. `git worktree add ../evolver-stock eb23492c`. Build it unmodified in WSL
   Ubuntu with its own CMake (`-DLINUX -DOOGL -DPTHREADS`; install
   `build-essential cmake freeglut3-dev` first, and ask the user before any
   `sudo`). Do not patch stock source. If it does not build, record the
   first error and stop with NEEDS_CONTEXT; do not port it.
2. Build this branch's CLI in WSL the same way (same compiler and flags)
   from a second worktree at the Task 52 commit. The pair separates source
   effects from platform effects.
3. Smoke both with `printf 'g 10\nr\ng 10\nq\nq\n' | evolver -x fe/cube.fe`
   and record the two energies.
4. Write `planning/fluid/validation/cc-task-53/builds.txt`: commit, compiler
   and version, flags, `sha256sum` of both binaries, glibc version, and the
   native Windows CLI hash from Task 52.

Commit: `docs(fluid): record the stock 2.30c reference build`

### Task 54: Replay matrix against stock and the native CLI

Tier B. Read: Task 53's `builds.txt`; `gui/verify_channelphysics.cpp`
(anchor `G-CC7`) for how the route replays a gate model.

1. Cases (G-CC12 and G-CC13): for each G-CC4 angle the seed, a mid-branch
   point, the last accepted point and the first failed point from the
   passing G-CC4 run; one passing model per gate G-CC1 to G-CC11; and
   `fe/cube.fe`, `fe/mound.fe`, `fe/column.fe`, `fe/tankex.fe` with
   `g 10; r; g 10` (`tankex` with its own schedule from its header).
   Each channel case is its frozen `model.fe` plus `run.cmd`, with the
   output paths in `run.cmd` rewritten to a scratch folder.
2. Script `research/tools/engine_equivalence.py` (`py -3 -I`): runs every
   case `-p1 -x` with stdin from the script (end with `q`, `q`; never pipe
   an open stdin) in the native CLI, the WSL branch CLI and the WSL stock
   CLI, with a per-case timeout. It extracts total energy, each body's
   volume and pressure, total area, the inertia counts and the six
   `fluid_ritz` values, and writes `equivalence.csv` (case, quantity, the
   three values, two relative differences) with a JSON sidecar of hashes.
3. G-CC12: native CLI against the GUI engine's recorded values, 1e-12
   relative. A failure is a finding: report it, do not widen.
4. G-CC13: classify each quantity as identical, within 1e-12, or larger.
   Explain each larger difference by bisecting the cause: stock against
   WSL branch is the source effect; WSL branch against native is the
   platform effect (libm, x87 against SSE, compiler).

Commit: `docs(fluid): replay channel cases against stock 2.30c`

### Task 55: Engine equivalence report

Tier A.

Write `planning/fluid/validation/CC12-engine-equivalence.md`: the source
delta from `eb23492c` by file with one line each on whether it can change a
number; the G-CC12 result; the G-CC13 table (case groups by row: identical,
within 1e-12, larger with cause); the largest relative difference per
quantity; and one paragraph that states for a reader of the Problem 5
report what "Surface Evolver" means in it (this branch's engine, its
difference from stock 2.30c measured here). Link it from
`reference/collicott-guide/gates-and-gaps.md` and from Task 51's report
methods section, and add G-CC12 and G-CC13 to `planning/fluid/validation/CC5.txt`
references.

Check: links resolve; `git diff --check`.

Commit: `docs(fluid): report engine equivalence with stock 2.30c`
