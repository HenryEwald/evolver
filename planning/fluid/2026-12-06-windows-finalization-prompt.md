# Windows finalization prompt: plan 2026-12-05, all steps

Steps 1-6 of the
[design mesh implementation plan](2026-12-05-design-mesh-implementation-plan.md)
are implemented. Steps 1-3 were closed on the pinned Windows kit
([evidence](../gui/validation/2026-12-05-design-mesh-native/checks.txt)), apart
from the full regression matrix. Steps 3-6 since then were done on Linux only,
on `claude/loving-goldberg-42vj92` (head bf3fa42). Paste the block below into a
Claude Code session on the Windows machine that has the pinned kit.

```text
Finalize planning/fluid/2026-12-05-design-mesh-implementation-plan.md on the
pinned Windows kit. This closes every step (1-6) and the open R10/R4 items,
and ends with a verified bin/, a full regression verdict and an installer.
Start from origin/claude/loving-goldberg-42vj92 (bf3fa42 or later). Work and
push only on the branch this session is told to use. Do not open a PR.
Application source changes are authorized for phase 2 and for merge fixes.

Read first:
- CLAUDE.md, root and directory AGENTS.md (src/, gui/, fe/, doc/),
  gui/ARCHITECTURE.md, gui/README.md ("Pinned Windows kit", "Windows package"),
  planning/gui/STATUS.md;
- the plan, including every step's status note, and D-255 in
  planning/gui/DECISIONS.md;
- planning/fluid/validation/2026-12-05-step-{3,3-followup,4,5,6}/README.md and
  their checks.txt;
- planning/gui/validation/2026-12-05-design-mesh-native/checks.txt (the
  Windows close-out of steps 1-3: its byte-refresh method is the precedent);
- planning/fluid/2026-12-05-next-session-prompt-steps-5-6.md (the R10 work);
- .claude/skills/evolver-mcp-upkeep (generator energies changed in step 6).

Rules for the whole session:
- Validate before you change anything that is pinned. No template byte,
  SHA256 pin or SI fixture changes until the gate that justifies it has passed
  and is recorded.
- Never substitute an offscreen or headless Qt platform for a real-window
  check. Offscreen is fine only for pure-logic unit runs.
- Keep the two Windows toolchains in separate build directories: TDM-GCC 10.3
  for the engine and CLI, Qt 6.8.3 with MinGW-w64 13.1.0 for the GUI.
- Raw logs, screenshots and build trees stay out of commits. Commit compact
  evidence under planning/gui/validation/2026-12-06-design-mesh-final/
  (checks.txt plus a README): the commands, exact pass/fail counts, energy
  errors, residuals and hashes.
- Commit after each phase that changes tracked files, with its evidence.

Phase 0. Merge main.
origin/main has 9 commits this branch lacks (D-253, D-254, tutorial and GUI
polish). A trial merge conflicts in gui/fluid/resultspanel.cpp,
planning/gui/DECISIONS.md and planning/gui/STATUS.md.
- Merge origin/main without rebasing or force-pushing.
- Keep both sides in DECISIONS.md, with D-253, D-254 and D-255 in that order,
  and both sets of entries in STATUS.md.
- In resultspanel.cpp keep main's button-role work and this branch's Results
  additions: the solve outcome and stop reason, Restore check_increase, the R7
  second-order angle. Build and run the unit suite before you commit the
  merge.

Phase 1. Build and baseline (before any byte refresh).
- Engine and CLI with TDM-GCC 10.3 (build-native-270 or build-native; see
  gui/README.md): EVOLVER_HEADLESS=ON, EVOLVER_BUILD_ENGINE=ON.
  Run cmake -P scripts/smoke.cmake.
- GUI, GUI unit and MCP with Qt 6.8.3 and MinGW 13.1.0 (build-gui-*), per
  "Pinned Windows kit".
- Run the full evolver-gui-unit suite and record the counts. The expected
  failures are only the pinned generator bytes:
  - generatorGradient exact template SHA256 for 10 (step 4 lens seed) and
    01-13 (step 6, D-255);
  - fluidSiEmissionCompatibility for 01-13 (the SI cohort is 01-14; 14 is
    unchanged);
  - fluidZeroVaneEquivalence only if it also fails at bf3fa42.
  Anything else is a real failure: fix it or stop and report.
- Check that the Windows build reproduces the Linux step-6 equivalence before
  you trust it. Generate a few spec/general pairs on the pinned kit
  (planning/fluid/validation/2026-12-05-step-6/regen_pairs.py with the
  scratch regen driver from ../mesh-audit/regen_driver.cpp; no compatibility
  edits are needed on Qt 6.8.3). Use 01, 04, 05x, 10 and 09t. Compare them
  with compare.py using bin/evolver.exe -p1. Axis and zero cases must be
  bit-identical. The tilted case must sit within its one-ulp control.

Phase 2. Close R10 (template 15), then decide R4.
Follow planning/fluid/2026-12-05-next-session-prompt-steps-5-6.md:
1. Build a D-205/D-206 hand reference at fill 0.8 that decides between the
   two end states: the default solve at E 5.639, still falling, and the
   normal-motion relax at E 5.574, with vane contact flagged. State the
   tolerance and gates before measuring.
2. Find where the free-surface sliver ring at the waist (ρ ≈ 0.19, z ≈ 0)
   comes from: the seed or fluid_setfill.
3. Make averaging effective there. `V` is a no-op because the global wall
   constraint is missing from the edge constraint maps.
4. Change zerovanegen.cpp's schedule or stopping test only if the reference
   says so. Template 15 keeps the general form, because
   fluid_rampbond/fluid_pushrelax change fluid_bond and fluid_ax/ay/az at run
   time.
If the reference shows the current schedule is acceptable, record that and
change nothing. For R4 (observable-based stopping before seed volume
matching), either implement it with gates as in steps 3-6, or record an
explicit deferral in the plan with its reason. Do not leave it unstated.
Any source change here needs a rebuild and the phase 1 unit run again
before phase 3.

Phase 3. Refresh pinned bytes (01-13, 10's lens seed, and 15 if phase 2
changed it).
Follow the steps 1-3 Windows precedent:
- Regenerate each affected template through the real generator from its
  shipped design JSON.
- Diff the regenerated document against the shipped .fe:
  - 01-13: the only differences must be the gravity_, gravity_wall_,
    tension_update_ and update_tension_ quantity and method blocks, and the
    facet and edge quantity lists D-255 describes;
  - 10: additionally its lens-seed vertex coordinates and provenance (step 4);
  - 15: only what phase 2 changed.
  Mesh coordinates, presentation bytes, design JSON, target volumes and
  author identities must be otherwise preserved.
- Every refreshed template loads and publishes its seed energy with
  bin/evolver.exe -p1 -x and no -q. Its fluid_solve energy matches the
  general form on the same mesh, as in step-6 section 6d. Record both.
- Then update the generatorGradient SHA256 pins and the
  fluidSiEmissionCompatibility fixtures (bytes and SHA-256), with the reason
  per entry. The SI cohort is described as historical. Note in checks.txt
  that its change is D-255's quantity blocks only, verified by the diff
  above.
- Full unit suite: 0 failures is the target. Record the counts.

Phase 4. Real-window routes (real Windows OpenGL, windows placed off the
desktop as regressions.ps1 does).
Run each of these and record passed/total:
- --verify-fluid-core: its runtime-edit fixture now declares fm1_live, so it
  checks the general form.
- --verify-fluid-templates: all 17 production solves with fresh CLI replays.
  The step-4 material-junction rows and seed warning must show; the step-5
  Concus-Finn rows show for no template.
- --verify-fluid-results: Restore check_increase and the R7 angles.
- --verify-fluid-physics, --verify-fluid-multiphase, --verify-fluid-sweep,
  --verify-fluid-walls, --verify-fluid-gg and --verify-fluid-vanes (template 15).
- --verify-channel-physics and --verify-channel-authoring.
- --verify-mcp-equivalence, --verify-mcp-attach and gui/mcp/python/test_mcp.py
  (MCP upkeep rule 6).
Inspect the screenshots. Do not take pass counts alone as approval of the
layout.

Phase 5. Full regression matrix to a final verdict.
planning/gui/validation/regressions.ps1 -Build <gui build>
  -Engine <TDM build>/bin/evolver-engine.exe -Parallel 4
  -Summary planning/gui/validation/2026-12-06-design-mesh-final/regressions.txt
- Pass -Engine from the TDM build directory, not bin/: agent attach and
  capture derive the fixture root from the build layout.
- Let every route finish, including the serial ones (channel-physics takes a
  while). Do not start a second runner at the same time.
- For each FAIL, rerun it alone. Then classify it: fixed, reproduced on a
  pre-change control build (as the steps 1-3 close-out did for files and the
  ide-port-* routes), or new. A new failure is fixed or reported. The summary
  must give one verdict per route.

Phase 6. bin/ copies and installer (last, because any executable change
invalidates the hashes).
- Copy evolver-gui.exe, evolver-gui-unit.exe, evolver-mcp.exe (GUI kit),
  evolver-engine.exe and evolver.exe (TDM kit) into bin/. Verify each with
  cmp against its build output. Copy only changed executables; bin/ already
  holds the Qt and MinGW runtime.
- Run packaging/windows/stage.ps1 and then
  packaging/windows/selftest.ps1 -Installer <setup.exe>. Record the installer
  SHA-256, the manifest SHA-256 and the staged payload count, and refresh any
  committed package hash records. Say whether selftest ran as a clean-machine
  gate or a developer pre-check. A clean-machine install stays open if no
  clean machine was available.

Phase 7. Close the plan.
- Add a final status note under each step of the plan, then a closing status
  at the end that says what is closed and what is deliberately deferred.
- Update planning/gui/STATUS.md.
- Replace the handoff prompts (2026-12-05-next-session-prompt-steps-5-6.md
  and this file) with a short note pointing to the evidence and any deferred
  item.
- Run git diff --check. Commit and push with retries.

Final report: the bin/ files updated and their cmp results; unit counts
before and after the refresh; each route's passed/total; the regression
verdict per failing route; the template list whose bytes changed, with
hashes; the installer hashes; anything left open, with the reason.
```

## Context the prompt relies on

- **Linux step-6 baseline** (Qt 6.4.2 scratch build with the regen suite):
  332 suites, 11258 passed, 30 failed. The failures are generatorGradient 15,
  fluidSiEmissionCompatibility 14 and fluidZeroVaneEquivalence 1. These are
  Linux float format plus the step-6 byte changes. Windows numbers replace
  them.
- **Last Windows unit result** (steps 1-3 close-out): 322 suites, 10963
  passed, 0 failed.
- **Last Windows route results:**
  - fluid-templates 332/332, fluid-physics 170/170, fluid-results 309/309,
    fluid-walls 159/159, fluid-multiphase 71/71, fluid-sweep 49/49;
  - the full matrix started 119 of 144 routes and had no verdict.
- **Templates unchanged by step 6:**
  - 14 (catenoid film: no gravity or tension-update energy) and 15 (zero
    vane);
  - 16 and 17 (runtime `th`).
  Their bytes change only if phase 2 changes 15.
- **D-255 behaviour to check in the GUI.** A fixed design ignores prompt
  assignments of gx, gy, gz and tensions; a runtime parameter restores the
  general form. The user guide and doc/agent/fluid-statics.md describe this.
