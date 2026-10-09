# R4-R7 handoff after Task 52

Written 2026-10-09 by the stopping controller. Branch
`claude/modeling-fusion-visual-editing-286m6z`. Companion files:
[R4-R7-ledger.md](R4-R7-ledger.md) (the full ledger) and
[R4-R7-handoff-prompts.md](R4-R7-handoff-prompts.md) (implementer and reviewer
prompts). Before resuming, copy the ledger back to
`.sdd/redesign/progress.md` (drop the header and the code fence lines).
`.sdd/` is git-excluded and was lost with the container.

## Where the work stands

- Tasks 32-52 are complete and reviewed (spec PASS, quality APPROVED, fix
  loops recorded in the ledger).
- Checkpoint R4 was approved 2026-10-08 with one change, the pattern-label fix
  (Task 41a, f338e9c). Checkpoint R5 was approved 2026-10-09 with no changes.
- The user asked to stop after Task 52. The next task is **Task 53**
  (Feature::wallSurface, SurfaceType::Revolved, boundary emission). The R6
  checkpoint is at **Task 58**. R7 is Tasks 59-63: Task 62 fixes the final
  branch review, and the controller's final review runs after Task 63.
- All route runs so far are Linux development checks, never gate evidence.

## Tasks 50-52

| Task | Commits | Outcome |
| --- | --- | --- |
| 50 R6 boundary spike | 465d0b1 (R5 approval), d7b148c (first spike), 0b44a48 (fix round) | Gate FAILED: relative energy difference 2.56e-4 against the 1e-6 tolerance (constraint E 1.4969997611756651, boundary E 1.496616862422383). The first run differed by 1.40 because the boundary datafile copied the content integrands with the wrong sign: BOUNDARY edges are applied with inverse orientation in src/lexinit2.c, so c1 and c3 must be negated. The remaining gap is engine-side: refining a BOUNDARY edge extrapolates the new vertex's parameters from one endpoint instead of projecting onto the wall, so the unconverged schedule ends on a different mesh (one more refinement shrinks the gap to 6.1e-5). Fallback per spec 12: Level-set is the default wall representation for spline walls; Boundary stays available when forced. Tolerance not widened. Evidence in planning/fluid/validation/R6-spike/. |
| 51 Revolved profile and Chebyshev fits | c4bf28d, 41c1c51, df15936 | Two fix rounds. Round 1 (41c1c51) fixed the substitution() text ("--" for negative endpoints) and made monotonicity exact, but breakpoints missed spline knots. Round 2 (df15936) split monotonicity at knots. The 1e-10 fit error is normalised by max abs f over 64 Gauss-Legendre points. |
| 52 Spline-wall fields and self-check | 328ef7a | splineRevolutionField in gui/fluid/paramwall.cpp. Self-check 34 and refusals 6 pass; unit 75 suites, 2498 passed. A piece whose coefficient misses 1e-10 at degree 16 or less is halved in s up to 5 times, each part still meeting 1e-10 (accuracy not lowered). Gravity text can reach about 52k characters per component. |

Deferred minors for these tasks are in the ledger.

## Open rulings that bind upcoming tasks

Quoted verbatim from the ledger. First, the lines for Tasks 53, 54, 55, 56,
57, 59, 61 and 62, then the general Ruling lines (the line starting
"Ruling:"). The Task 42 ruling also binds Tasks 55 and 56: "Role has no
Film/Constraint yet, so openProfileRole() (profiles.cpp) accepts Wall only
while the refusal text names all three; Tasks 55 and 56 must add Film and
Constraint to openProfileRole()". Task 45's ruling that the Revolve "Auto"
wall row is disabled until Task 53 is in the ledger as well.

- Task 53: interface: produces Feature::wallSurface and SurfaceType::Revolved; consumed by 54, 56 (Constraint role uses the same exact/levelset/boundary choice), 57 (Properties), 59 (spline tank template).
- Task 55: interface: produces Role::Film, Role::BoundaryCurve, filmgen; consumed by 56, 57, 59 (catenoid template).
- Task 57: interface: design.role_constraint ActionSpec already exists (ASSIGN index 4); 57 wires role_film/role_boundary_curve and rewires role_constraint to Role::Constraint; coverage row design.roles is added by Task 60 - until then 57's actions use the existing design.workspace row - cost if wrong: one coverageRow string change in 60.
- Task 62: Ruling: Task 62 (final branch review fixes) and the controller's post-63 final review overlap: at Task 62 the controller runs the prompt-9 reviewer on d929fab..HEAD and an implementer fixes Critical/Important findings as Task 62; after Task 63 is approved the controller-mandated final review still runs on the whole range and is expected to find only what 62-63 introduced - cost if wrong: one extra review pass.
- Task 59: Ruling: Tasks 59-63 have no Tier/Files lines; treat as tier B; the brief is the task text plus Global Constraints - cost if wrong: thin briefs produce NEEDS_CONTEXT round-trips.
- Task 61: Ruling: pinned-kit items (regression batch, package rebuild, selftest, Windows routes, 24-numerical against the Windows engine) cannot run in this Linux container and are recorded as not run - spec section 11 and Global Constraints forbid substitutes - cost if wrong: none; they stay on the checkpoint's to-run list.
- Ruling: user authorised pushes at any time without asking (2026-10-08); merges still need the user.
- Ruling: the Linux "real engine ready" failures were an invocation error (routes run without --model fe/cube.fe --directory . as regressions.ps1:71 does), not an engine/platform issue. Dev route runs from now on use the regressions.ps1 invocation; build-native/bin/evolver.exe and evolver-engine.exe are local (ignored) symlinks to the Linux binaries for routes that hardcode them. Earlier R4 dev notes blaming the engine ("production Apply validates and reloads", "CG through shared dispatcher") must be re-run with --model before Checkpoint R5 - cost if wrong: none.
- Task 53: Ruling (from Task 50): boundary emission must negate the content integrands relative to the constraint form (BOUNDARY edges are added with inverse orientation), and must solve the angle wrap so new vertices land on the profile (Review Focus 5 "parameters wrap correctly"): either split the closed contact loop so no edge crosses the parameter seam with INTERP_BDRY_PARAM, or document why not - cost if wrong: Boundary walls give wrong volumes or drift under refinement.
- Task 54: Ruling (from Task 50): the Exact/Level-set/Boundary 1e-6 row may fail by the Task 50 mechanism; Task 54 records the true numbers, may use a converged schedule (stated before the first run, same for all three forms), and never widens the 1e-6 tolerance without a recorded reason - cost if wrong: an honest FAIL row at Checkpoint R6.
- Task 53: Ruling (from Task 52): gravity field text can reach ~52k characters per component; Task 53 must check the emitted datafile loads in the CLI and record the sizes; if a limit bites, emit the fitted coefficients as named parameters or functions instead - cost if wrong: generated datafiles that the engine refuses.
- Task 53: Ruling (from Task 52 review): pass only the wetted face's profile to splineRevolutionField; flat end disks and hemispherical (vertical-tangent) ends are modelled as plane/sphere walls, not spline fields; clamp or guard s outside the profile range in emitted text - cost if wrong: refused or extrapolated fields on common tank shapes.

## How this environment was set up (Linux)

1. Qt 6.8.3 from conda-forge via micromamba into `/root/qtenv`. micro.mamba.pm
   is blocked, so fetch micromamba from
   `conda.anaconda.org/conda-forge/linux-64/micromamba-2.9.0-0.tar.bz2`.
   Packages: `qt6-main=6.8.3` and `xcb-util-cursor`.
2. GUI build:
   `cmake -S . -B build-21-gui -DCMAKE_BUILD_TYPE=Release -DEVOLVER_BUILD_CLI=OFF -DEVOLVER_BUILD_GUI=ON -DCMAKE_PREFIX_PATH=/root/qtenv`,
   then `cmake --build build-21-gui --parallel 4`. Outputs are
   build-21-gui/gui/bin/evolver-gui and evolver-gui-unit.
3. Engine and CLI:
   `cmake -S . -B build-native -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_GUI=OFF`
   (outputs bin/evolver and bin/evolver-engine). Set
   `EVOLVERPATH=$PWD/fe:$PWD/doc`.
4. Display: run `Xvfb :99`, then use `DISPLAY=:99` for the GUI and for
   `ctest --test-dir build-21-gui -R gui-unit`.
5. Local ignored symlinks build-native/bin/evolver.exe and
   build-native/bin/evolver-engine.exe point at the Linux binaries, for routes
   that hardcode those paths.
6. Launch routes like regressions.ps1:
   `build-21-gui/gui/bin/evolver-gui --engine bin/evolver-engine --model fe/cube.fe --directory . --verify-<route> DIR`.
   The `workflow` and `design-start` routes run without --model. Without
   --model the engine waits at the file-name prompt and "real engine ready"
   fails. That mistake affected the first R4 dev runs, and R4.txt has a
   correction note.
7. Known Linux-only failures (not findings): "real window exposed off
   desktop", "real hardware OpenGL", the malloc_consolidate abort at route
   exit, and the pre-existing --verify-sketch set ("fresh CLI replay
   completes", "CLI energy equals GUI engine", the two QT_SCALE_FACTOR 2
   children and "real drag moves free point 20 pixels"). The last set also
   fails on 4a10fd9.
8. There is no PowerShell, so the Git Bash twins scripts/sdd/task-brief.sh and
   scripts/sdd/review-package.sh were used (same outputs).

## How the loop was run here

- The controller followed DESIGN_REDESIGN_PROMPTS.md section 3, one task at a
  time, with a brief per task (task-brief.sh), a review package
  (review-package.sh) and a ledger line per event.
- Implementers and reviewers were Claude subagents. Tiers A and B used
  Sonnet; tier C and the difficult fix rounds used Opus (Tasks 40, 44, 48 and
  52 and the Task 50 fix round). Reviewers were Sonnet, tier C reviewers Opus.
- The prompts are adapted to this Linux container and are in
  [R4-R7-handoff-prompts.md](R4-R7-handoff-prompts.md).
- Extra tasks 40a (well-constrained slots) and 41a (pattern alignment) have
  controller-written briefs, because they are not in the plan. A new
  controller writes such briefs by hand in .sdd/redesign/task-<n>-brief.md.
- Tasks 36-39 were implemented by an earlier session on the pinned Windows
  kit. They were reviewed here as one package (see the ledger).

## Still to run on the pinned Windows kit

Collected from R4.txt, R5.txt and the ledger (Qt 6.8.3 win64_mingw, GCC
13.1.0):

- Real-window routes: `--verify-sketch-tools` (captures at scale 1) and
  `--verify-design-commands` (scales 1, 1.5 and 2).
- A recheck of the Linux-only sketch failures: "fresh CLI replay completes",
  "CLI energy equals GUI engine", the two scale-2 children and "real drag
  moves free point 20 pixels" in `--verify-sketch`, plus design-start and the
  sketch routes. Also whether the exit abort occurs on Windows.
- The Task 50 spike on the Windows engine (TDM-GCC 10.3 build), to confirm the
  2.56e-4 result and the BOUNDARY orientation finding.
- The regression batch (planning/gui/validation/regressions.ps1) and the
  package rebuild (R7, RD-20).
- planning/gui/validation/24-numerical.py against the Windows engine.
- Later R6 and R7 gates will add their own items (ledger Task 61 ruling).

## Housekeeping

- `.sdd/redesign/task-37-report.md` is tracked in git by mistake (committed in
  ba64b23 and 606c016). It is a deferred minor: remove it from the index in the
  final fix session.
- Commit c3b3d04 (stuffToAdd.txt, navigation change) is outside the plan and
  was not reviewed. The Task 48 observation "viewport.top looks along X in the
  Design scene" may come from it or from the Z-up Design frame; the user was
  told at R5.
- The user authorised pushes at any time (2026-10-08); merges still need the
  user.
