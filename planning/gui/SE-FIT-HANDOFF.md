# Next session · Start implementing SE-FIT

Select [HenryEwald/evolver · plan/se-fit](https://github.com/HenryEwald/evolver/tree/plan/se-fit) as the starting branch in Codex. Use the prompt below in a cloud or local session.

---

Start from `plan/se-fit` in `HenryEwald/evolver`. Read `planning/gui/SE-FIT-HANDOFF.md` on that branch. If the cloud session already created a work branch from this base, stay on it. Otherwise create a separate implementation branch from the published plan, for example `git switch -c implement/se-fit-1a origin/plan/se-fit` in a fresh clone after fetching the branch. Preserve the published plan branch as a shared baseline. Record the starting SHA. The repository includes the complete Markdown plan and approved assets. No Downloads folder, original Word file, local validation folders or prebuilt Windows binaries are needed for the cloud work.

Implement the first working increment of the approved SE-FIT follow-up in Surface Evolver Desktop. Begin coding after the normal repository preflight. The user approved all 13 screens on 17 December 2026. Read [the plan](SE-FIT-PLAN.md) and [visual comparison gates](se-fit-mockups/GATES.md) in `planning/gui/`. The HTML and PDF are design references for native Qt Widgets. Preserve them and the approved PNGs. No web UI or new service.

**First deliverable** is step 1a, one cold signed Bond number search for a geometric crossing using a model-frame gas-body extreme. Deliver measured bounds, both linked runs and explicit unresolved outcomes. Then continue with step 1b, private-worker timeout and one verified retry, as capacity allows. The first milestone requires A1, the signed-load path of A2, B1 and B2. Keep the volume and general runtime adapters as separately tracked A2 follow-ups. Do not mark the full card complete early. Preserve safe independent progress if a scientific or platform gate is blocked.

### Cloud session on Linux

Read the repository instructions and workflow first. Use Git and the ledger directly where PowerShell helpers are unavailable. Check the branch contents from the repository root.

```sh
git status --short --branch
git rev-parse HEAD
test -s planning/gui/SE-FIT-PLAN.md && test -s planning/gui/se-fit-mockups/GATES.md
(cd planning/gui/se-fit-mockups && sha256sum -c SHA256SUMS.txt)
```

Start with the deterministic search core and regression tests in step 1 below. Work through A1 data ownership and implement the portable shared logic as far as the environment permits. Preserve the legacy fill adapter. If Qt 6.8.3 and dependencies are available, try the following in a separate Linux build tree.

```sh
cmake -S . -B build-cloud-sefit -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DEVOLVER_BUILD_CLI=OFF -DEVOLVER_BUILD_GUI=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-cloud-sefit --target evolver-gui-unit --parallel 2
ctest --test-dir build-cloud-sefit -R gui-unit --output-on-failure --no-tests=error
```

Capture the first actual failure if Qt, a display or a platform dependency is missing. Keep the pinned versions. Run feasible portable tests, including an isolated C++ harness for any Qt-independent search logic, and leave integrated tests in the repository. Continue independent work. Document exact tests run and remaining Windows checks in the implementation handoff. Use the native Windows steps below for real-window, pinned build, engine replay and visual acceptance. A cloud-only pass does not close those gates.

### Windows preflight and shared code inspection

1. Run `tools/development/session-start.ps1` first. Follow AGENTS.md, planning/development/WORKFLOW.md, gui/AGENTS.md and gui/mcp/AGENTS.md. Read relevant decisions D-188, D-202 and D-228, GUI status and protocol, the Collicott guide and applicable directory instructions. Recheck HEAD, issue owners, FIX-028 and the existing worktree. Planning was at `0d1ed1ef` with unrelated untracked validation folders. Preserve all local work, including the plan and mockups if untracked.
2. Select the matching Qt 6.8.3 / MinGW 13.1.0 build using [GUI build instructions](../../gui/README.md), with a separate native TDM-GCC engine. Do not assume an existing binary matches HEAD. Inspect `tools/regression/check.ps1 -Plan` with the candidate files before editing, and repeat for the actual changes. Capture the current Critical fill baseline and the nearest existing real-window route. Use an approved isolated scratch project, never write runs beside repository examples.
3. Inspect `gui/fluid/criticalfill.{h,cpp}`, `criticalfillpanel.cpp`, `gui/mcp/tools_criticalfill.cpp`, `existence.cpp`, `gui/verify_criticalfill.cpp`, `gui/tests/test_criticalfill.cpp` and `test_mcpcriticalfill.cpp`. The existing planner enforces fill in [0,1] and the job handles endpoint inversion. Preserve those semantics for old requests. Find the authoritative body-coordinate or extent path before considering any protocol change.

### Implement and prove the smallest complete path

1. Add failing tests for fixture T in the plan, a negative threshold across zero and unchanged legacy fill behavior. Isolate the domain and polarity rules, keep deterministic probe order, and test equal endpoints, conflicting samples, unknown observations and termination. T must yield [0.3740234375, 0.375] under the specified one-midpoint schedule. T is a Boolean oracle, separate from the physical plane tolerance.
2. Implement A1 from authoritative engine data. Verify translation, camera invariance, body identity, missing geometry, units and stale revisions. Use a capability-gated additive protocol change only if existing engine evidence cannot provide the measurement. Read src/AGENTS.md before any C change.
3. Run the G pilot in a smooth closed tank. Verify the physical assumptions, load mapping, signed direction and interior bubble behavior before freezing a real fixture. Retain the pilot and independent replay. If the bubble drifts or reaches a wall, report the unresolved case accurately and finish independent search and recovery checks. Never hard-code the mockup numbers.
4. Wire shared validated spec, cold isolated job, retained evidence and result reload through existing GUI/MCP policy and dispatcher paths. Add Study → Limit search and Results with distinct geometric event, convergence and Hessian evidence. Compare [01 setup](se-fit-mockups/approved/01-dark.png) and [03 bracket](se-fit-mockups/approved/03-dark.png) in both themes. Record outstanding 1b controls explicitly.
5. For 1b inspect `gui/mcp/tools_sweep.cpp` at `savePoint`, `jobs.cpp`, `runstore.h`, `gui/tests/test_mcpjobs.cpp` and `test_mcprunstore.cpp`. Implement B1 before B2. Preserve D-228 user-directed project recovery. Run fixture R, fault injections and [02 retry](se-fit-mockups/approved/02-dark.png). Recheck 01 and 03. Live sessions never auto-restart. A cancelled, over-budget or unverified attempt cannot retry.

### Windows validation and shared handoff

Use PowerShell at the repository root. These are starting commands after configuring the matching build, engine and PATH. Set `$env:EVOLVER_GUI_BUILD` to the selected tree. Change the engine path if the matching build uses another location. Include all affected routes, including newly registered routes.

```powershell
$build = $env:EVOLVER_GUI_BUILD
if (-not $build) { throw 'Select the matching GUI build first.' }
$engine = 'bin/evolver-engine.exe'
$files = @('gui/fluid/criticalfill.cpp','gui/fluid/criticalfillpanel.cpp','gui/mcp/tools_criticalfill.cpp')
.\tools\regression\check.ps1 -Plan -Build $build -Files $files
cmake --build $build --target evolver-gui evolver-gui-unit --parallel 2
ctest --test-dir $build -R gui-unit --output-on-failure
$routes = @('critical-fill','fluid-sweep','ui-sweep','fluid-results','fluid-core','design-workspace')
.\planning\gui\validation\regressions.ps1 -Build $build -Engine $engine -Routes $routes
git diff --check
```

Run the relevant SDK, protocol, CLI smoke, known-solution, replay and real-window checks from the plan. No offscreen Qt substitute. Use [the comparison page](se-fit-mockups/compare.html) with actual client captures and record a per-screen verdict. Keep raw output untracked and compact evidence under `planning/gui/validation/se-fit-<card>/`. Update the guide, coverage and STATUS as required. Record the handoff with `tools/development/session-close.ps1 -Work ... -Checks ... -Next ...`. Report changed files, measured bracket and run IDs, numerical tolerances and residuals, comparison outcomes, checks actually run, failures or blockers, and the next unfinished increment. Do not mark any deferred gate as passing.
