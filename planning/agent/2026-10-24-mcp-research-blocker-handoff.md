# MCP/research blocker handoff, 2026-10-24

Task 47 is incomplete. The immediate restart blocker is interrupted-run budget
accounting. Behind it is an unresolved large-tank numerical failure. These are
different problems; neither establishes a defect in the thesis physics.

Branch: `mcp-research`. Baseline for this diagnostic continuation:
`425f9d6b842b6a85de77e82e1ba155556da18c6b`. Read the controller prompts in
`planning/agent/mcp-research-prompts.md`, plan sections 0, 3 and 10 only, and
`.sdd/mcp-research/progress.md`. No subagents, installs, push or merge.
Check the working tree before edits. The raw run folders and `.sdd` are local,
ignored evidence; the compact records linked below are committed.

## Fix order

1. Recover accounting for interrupted run `20261024-195911-1`, preserving its
   original status and artifacts and verifying that its owned children exited.
   Do not delete the folder, reset elapsed time to zero, increase the budget,
   or start a different project to evade accounting.
2. Finish the prespecified conjugate-gradient diagnostic. It currently has no
   final numerical result. Use its final full engine state to decide whether
   this solver change helps; do not infer success from the partial transcript.
3. If it helps, provide a supported, provenance-preserving way to carry that
   solver setting into `critical_fill_find`. If it does not, inspect mesh and
   constraint diagnostics before choosing another bounded schedule. Keep the
   physics and tolerances fixed.
4. Complete the remaining radius/coefficient/mesh cases, standalone live
   moments/topology, R3.2 sensitivity studies and the other Chapter 3 targets.
   Obtain GUI attachment consent for the required front/isometric captures.
5. Connect the specified MATLAB MCP server for Tasks 48–50. Complete the
   campaign/report before asking for checkpoint D approval.

## 1. Immediate blocker: interrupted-run accounting

The diagnostic used the real Evolver MCP server, `design_apply`, then
`design_solve` as a job. The frozen source initializes `conj_grad on` and sets
the intended body target. It retains published coefficient, R4.5, fill0.45,
refinement1, 2000 warmup iterations, final cap10000, energy1e-10 and volume1e-8.
The input and amendment are:

- `research/veal-2026/data/inputs/R3.1-R4.5-published-cg-20261024.fe`
- `research/veal-2026/data/inputs/R3.1-cg-diagnostic-20261024.json`

The owned diagnostic processes disappeared before terminal publication. The
tool wait was aborted when a new instruction arrived; the termination mechanism
has not been established. Do not turn this timing correlation into a claimed
root cause. The raw `status.json` still says `running`, has no `elapsed_s`, and
the run folder has `model.fe` and `run.cmd` but no `results.json`. A partial
transcript survives in `runs/mcp-eacc6e49cd984a6cb4eae408176497df/transcript.txt`.
No convergence verdict or CLI replay exists for this run.

A fresh MCP preflight reproduced the refusal after a successful Apply:

```text
design_solve {session: h1, schedule: fluid_solve, target: R3.1, wait_s: 0}
needs_confirmation: true
kind: over_budget
error: Interrupted run has unknown elapsed time: 20261024-195911-1
```

Evidence: `research/veal-2026/reports/R3.1-cg-interruption.json` preserves the
original status, artifact hashes and exact refusal. Raw calls are under
`build-mcp-gui/task47-cg-diagnostic-20261024/` and
`build-mcp-gui/task47-budget-diagnostic-20261024/`.

Code anchors: `RunStore::recordedSeconds`, `gui/mcp/runstore.cpp:184`, returns
infinity for a running/queued run or unknown elapsed time.
`gui/mcp/tools_study.cpp:171` seeds previous job time from that scan;
`:206` refuses further solves. This is the intended conservative safeguard,
but the curated catalog has no interrupted-run recovery operation. An approval
dialog alone is not evidence that the stale status was repaired.

Smallest product follow-up: an explicit recovery path that preserves the old
record, verifies child exit, records an explicitly justified conservative
charge, and transitions the interrupted record without fabricating numerical
results. Test genuine live jobs cannot be recovered, unknown time cannot become
zero, budgets remain cumulative, and restart permits only the remaining budget.
Determine the actual lifecycle/termination mechanism separately. The existing
auto-mode MCP host observed as PID8412 belongs to another connection and was
left alone; do not kill it as part of cleanup.

After recovery, `.sdd/mcp-research/task47-cg-diagnostic.py` can repeat the
prespecified cold experiment. It bounds each job to900s, uses `job_wait`, and
requests CLI replay only after the observed energy and volume gates pass.
The prior attempt remains interrupted, not failed-convergence or successful.

## 2. Scientific blocker: large-tank solves do not meet fixed gates

There are eight qualified endpoint observations for the 0.1m sphere: both
coefficients at refinements1/2. Their full engine values, hashes and passing
fresh CLI replay are in `research/veal-2026/reports/R3.1-certified-probes.json`.
They cover four of eight planned R3.1 cases; they do not establish a complete
critical-fill comparison, mesh convergence or stability.

For R4.5/published/refinement1, both final-cap10000 endpoints failed energy1e-10.
Increasing the final cap to30000 did not fix it:

| Run | Absolute last energy change | Relative volume residual | Required gates |
| --- | --- | --- | --- |
| `20261024-171138-1` | `0.0005345613705057` | `1.6127324485960448e-07` | energy<=1e-10, volume<=1e-8 |
| `20261024-171138-2` | `0.0000012757404831` | `2.9525056756880309e-14` | same |

These are failed-run diagnostics, not scientific measurements eligible for
comparison; neither run was replayed. See
`reports/R3.1-large-first-failure.json` and
`reports/R3.1-large-cap30000-failure.json` under the research project.

Established: ordinary gradient descent was active, optimizing scale was used,
and the retained tail repeatedly rises and falls. The final states list818
vertices/1632 facets. Not established: the cause of the cycles, final element
quality, physical instability, or whether conjugate gradient solves the problem.
No final element-page mesh diagnosis was obtained. Do not call the mesh
degenerate or claim a stable equilibrium from these data.

The CG diagnostic is motivated by `doc/iterate.htm:144` and
`doc/toggle.htm:395`, which document `conj_grad` and optimizing scale. It is a
method hypothesis, not a proven fix. The Collicott mesh notes at
`reference/collicott-guide/ch08-09-grid-and-drawing.md` give the relevant
edge/face quality checks. More iterations alone are not supported as a remedy
by the30000-step outcome.

## 3. Solver-setting transport is narrower than the diagnostic needs

`design_solve` preserves the applied datafile's user text and freezes its actual
source/commands in the run folder. The diagnostic therefore carries its load-time
solver initialization and explicit target without changing product code.

`critical_fill_find` accepts a full Design JSON object and a generated schedule
name. `FluidDesign::userText` is explicitly absent from `toJson()`;
`gui/fluid/fluiddesign.h:81` documents that contract. `StudySettings` currently
offers refinements, warmup iterations, tolerance and final convergence limit,
not a conjugate-gradient flag. The operation allowlist is in
`gui/mcp/designops.cpp:42`; critical-fill's schema and generation are in
`gui/mcp/tools_criticalfill.cpp:277` onward.

Consequently, appending `conj_grad on` to a local `.fe` does not automatically
change critical-fill workers. Do not count a separate `design_solve` diagnostic
as a completed matrix probe. If the diagnostic succeeds, choose and document a
narrow optional solver setting carried through the shared Design/generator,
or another explicitly supported frozen-source input. This is a separate product
prerequisite, not a campaign-side code patch or command-string injection.
Preserve existing default JSON/generated bytes, exact source provenance,
budget/cancellation behavior, native routes and CLI parity.

## 4. Capture, MATLAB and remaining scientific evidence

The viewport interface is implemented: D226/commit9de9f406, native validation
in `planning/gui/validation/mcp-capture-2026-10-24/checks.txt`. The current
headless catalog contains `viewport_capture`; the old44-tool missing-interface
report is historical. Actual campaign front/isometric captures require a
consented real GUI. There has been no attachment attempt or capture approval.
Fixing code cannot replace that consent. Images remain display evidence.

MATLAB R2025b exists locally, but the MathWorks MATLAB MCP Core Server is not
connected. Earlier plugin/path discovery found no usable server command.
Tasks48/49 and the MATLAB portions of50 need that service, not an Evolver
numerical fix. Use the specified `run_matlab_file`/`run_matlab_test_file` path;
do not install software or substitute direct batch MATLAB/Python models.

R3.1 currently evaluates to `needs_review`; R3.2–R3.9 return missing-result
errors. All nine calls were actually rerun after the interruption. R3.2 still
needs sigma±20% and rho±10% sensitivity. D01 must retain both coefficients;
D03 needs distinct zero-g and gradient input cases, as explained in
`research/veal-2026/reports/chapter3-source-clarifications.md`. Density, tension
and undimensioned vane geometry remain recorded assumptions. Required trace
overlays/review approvals need a person. No gate or approval was advanced.

## 5. Historical blockers that are already resolved

- Task43 isolation: the revision2->3 change was traced to Autosave request3/dump.
  Scoped verifier autosave suspension fixed the false isolation failure, while
  production autosave stayed enabled. Current checkpointC evidence passes the
  exact gate at DPR1/1.5/2. See `planning/gui/STATUS.md:69` and
  `planning/agent/validation/checkpoint-C/checks.txt:2`. Checkpoint C was later
  explicitly approved, as the newer STATUS entry records. Older task43 and P9
  failure text is historical; the initial chat summary calling it unresolved
  was stale.
- Stop responsiveness: resolved by repaint batching/private sweep progress and
  moving verifier PNG encoding off the event loop, with fixed100ms gates
  retained. See `planning/agent/validation/stop-gate-continue-2026-10-23/checks.txt`.
- The fixed2000 final-loop limitation: resolved by D227/commit8a60b4ed.
  `convergence_iterations` is bounded and optional. It does not relax tolerance.
- Generated UUID/arithmetic parity: D223/D224 resolved the earlier Task17/51
  mismatch; Task51 records18/18 exact generated outputs and38/38 attached checks.
  New campaign inputs still need their own required coverage.
- The source PDF is now present, hash verified and ignored. Older checkpointD
  text saying the PDF is absent is historical. Never commit it or published crops.

Tasks51–53 already have implementation/staging evidence in
`planning/agent/validation/mcp-task-51/`, `mcp-task-52/` and `P9/`. They are not
permission to declare a complete release/campaign. Refresh affected coverage
after any product prerequisite. Optional54 remains contingent on client support
for the newer protocol; it is not the cause of the numerical failure.

All reviews remain SELF-REVIEW with independent review pending. Checkpoint D
has not been reached or approved. Stop after this handoff as requested; no
additional solver experiment or product change was started.
