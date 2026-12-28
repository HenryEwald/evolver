# Research with Evolver

Read this guide before running a research target. The project folder is the
record shared by Evolver, MATLAB and the person reviewing the work. Published
values are references; a scaffold is not a replication result.

## Project and access

Start with `project_open` and `target_get`. Supply `project` explicitly when
using a project other than the fixed startup `--project`: opening a project
does not change later calls or grant filesystem access. Allowed roots and
private-engine, job-hour, disk and sweep-point budgets are enforced by the host.
Job hours are engine-hours: each run's elapsed time counts, with parallel probes
charged separately, plus interactive `engine_command`, `action_run` and report
command time (including failed commands). Usage persists in run status files and
`runs/usage.csv`; an invalid ledger blocks compute conservatively. A reply with
`usage_recorded: false` means the host retained the charge in memory but could
not persist it; preserve the evidence before restarting the host.
The host configuration is the user's budget: headless launch options
`--engines`, `--job-hours`, `--disk-gb` and `--sweep-points` (for example,
the user's `.mcp.json` `args`). The `research.json` `budget` is informational,
not an authorization to compute. Agents must never edit client configuration
to raise a budget. Attached hosts use the user's Automation preferences.
A refusal with `needs_confirmation` needs a user decision; repeating a call
cannot raise the limit. A headless host can be restarted with an authorized
`--project`. Existing-file writes require an explicitly authorized
`overwrite: true`; do not use it to resolve concurrent manifest edits.

The usual project layout is:

| Path relative to project | Contents |
| --- | --- |
| `research.json` | Targets, published references, budgets, assumptions, discrepancies |
| `designs/` | Generated `.fe` documents with embedded Design input |
| `runs/ledger.csv` | Committed index of recorded runs |
| `runs/<run-id>/` | Local model, commands, transcript, results and status |
| `data/inputs/`, `data/results/` | MATLAB inputs and producer-stamped result JSON |
| `data/tables/` | Full-precision CSV and provenance sidecars |
| `matlab/` | Reproducible target scripts |
| `figures/<target>/` | Traces, calibration, overlays and replication images |
| `reports/` | Reports built from current evidence |
| `source/` | Local source PDF; never committed |

The read-only `evolver://project/{path}` resource uses a percent-encoded relative
startup-project path. Never commit source PDFs, published crops or page renders.
Commit citations, scripts, assumptions, calibration, traces and approvals.

## Interrupted runs

An unfinished run with unknown elapsed time locks the project's compute budget.
Normal host shutdown records measured time; a hard kill can leave a queued or
running status, including a running replay. Recovery is a user action (D-228).
First verify that the owning host has exited. The command refuses a live owner
and preserves the exact original status in `status.original.json`.

Run `evolver-mcp --project <directory> --recover-run <id> --reason <text>`,
with the host's `--disk-gb` when the project is larger than the 2 GB default.
No engine or server starts. Without `--ended-before`, recovery charges the time
from the run's start to recovery. An optional ISO UTC upper bound must be no
earlier than any recorded activity. Paths for repeatable `--activity` and
`--evidence` options resolve inside the project; evidence hashes are recorded.
For example, after verifying the host has exited:

```powershell
evolver-mcp --project C:/research/example --recover-run 20261024-120000-1 --reason "Host exited; end observed in reports/absence.json" --ended-before 2026-10-24T12:10:00.000Z --activity runs/worker/transcript.txt --evidence reports/absence.json
```

For an old run without an owner record, the user must also pass
`--legacy-owner-exited` after verifying that no host owns it. A replay-only
recovery preserves the source solve time; the work run carries replay time.
Recovery records an interruption, never a numerical result. It prints compact
status JSON and exits 0, or a refusal on stderr and exits 3. A second recovery
is refused. Restart every MCP host for the project afterwards so each host
reloads the durable budget total. Recovery does not raise the budget.

## Run and verify

Use an explicit session and preserve the Design, units, mesh, schedule, engine
build and coefficient variant. Apply validates the generated source in a
disposable engine. Put independent cases in one `sweep_run`, which runs them at
the same time, instead of one solve after another. Use a warm sweep only when a
case needs the state before it. `design_solve`, sweeps and critical-fill searches are jobs;
wait with `job_wait` (at most twenty seconds per wait), or request cancellation
with `job_cancel`. Do not confuse completion or a cached result with convergence.
Keep failed and cancelled evidence. Record actual checks and mark absent ones
NOT RUN. Large tables and full-precision evidence belong in linked files.

Every Evolver result needs its run ID and a passing `replay_cli` in a fresh CLI
at relative energy tolerance `1e-12`. Replay reads the final energy after the
recorded commands, including older command files without an energy marker;
the original evidence files and their hashes remain unchanged.
Read numerical values from authoritative
engine results and element pages. Viewport images and advisory topology are not
numerical measurements. Fix each physics tolerance with its rationale at the
first run; record a discrepancy rather than widening a failed gate. Include
volume residuals, mesh convergence and all coefficient variants the target
requires. See `evolver://guide/fluid-statics` for model intake and D-01.

Hessian commands (`hessian`, `hessian_seek`, `solve`, `eigenprobe`, `ritz`, `saddle`)
include gap energy, the energy that a `CONVEX` constraint or a nonzero
`gap_constant` adds, in the linear model. They still fail with ERROR 1604 for
an edge on a `CONVEX` parametric boundary and in the quadratic and Lagrange
models, and older engine builds fail for all gap energy (ERROR 1604 or 1571).
To probe the surface without gap energy, run `convert_to_quantities`, then
`set gap_quant info_only`, relax with `g`, and run the Hessian commands.
Restore with `set gap_quant energy` afterwards. Record which of the two was
probed, and save and reload the surface if the original shape must be kept.
`stability_check` probes without gap energy.

The engine command `solve` takes Newton steps to an equilibrium (`solve 100` limits the steps). Read the result,
do not assume it: `solve_status` 0 is converged and stable, 1 converged with gradient steps only (stability not
tested), 2 step limit, 3 unstable, 4 stopped, 5 failed; also `solve_steps` and `solve_decrement`. A stable result is
a local minimum of this mesh, not proof of the lowest state. It does not replace mesh convergence or replay.
Interactive sessions use 8 threads (`--engine-threads`, set by the user), and a sweep shares the processors among
its cases; the digits are the same at every count.

## Gates and discrepancies

`target_evaluate` computes status from recorded evidence, including every
additional gate and required variant. Numeric metrics use
`{value, reference, unit, reference_unit}`; machine-readable published references
take precedence. Missing evidence or a null numeric tolerance cannot establish a
match. A reported pass flag is not proof. A review gate needs a person, and trace
approval needs review of calibration and the displayed overlay. Figure
registration does not approve a trace. Record approver, time and file hashes.

Append guesses with `assumption_add` and mismatches with `discrepancy_add`, naming
affected targets, source citation, evidence and the consequence if the assumption
is wrong. For the Veal project, retain both `published` and `hydrostatic`
coefficient results and D-01; never silently replace one variant. Re-evaluate
after evidence changes. `report_build` reads current files and links results,
gates, assumptions, discrepancies and ledger provenance; absent results stay
NOT RUN. Report construction is not scientific or checkpoint approval.

## MATLAB handoff

Read [the MATLAB contract](matlab-contract.md). Add `research/lib/matlab` from
the checkout to MATLAB's path. A project script reads `data/inputs/<target>.json`
and calls `ev_write_result` to create `data/results/<target>.result.json`, recording
the actual script hash and MATLAB release. Tables use unit headings and JSON
sidecars. Keep equations in MATLAB; do not substitute a Python implementation.
Coordinate scripts with MathWorks' MATLAB MCP Core Server `run_matlab_file` and
tests with `run_matlab_test_file`. If that server or required source pages are
unavailable, record the exact missing context; do not invent formulas or results.
Finish with `target_evaluate`, then review the evidence with the user as required.

## Command output

In catalog 1.52, `engine_command` and `action_run` return a `capture` object
when execution was attempted. Check `ok`, `outcome` and `revision` first.
Use `state_get` for numerical results. An execution-matched engine error or
a workspace failure can explain a failed command.

`capture.execution` is a decimal ID (zero if unknown). `completed` indicates
a matching engine completion, including cancelled executions. Pipe
`attribution` is `best_effort` or `unavailable`. During the brief drain,
text may be missing or belong to adjacent work, especially on cancellation
or exit. `stdout_bytes` and `stderr_bytes` count observed bytes as decimal
strings. Each tail retains at most 65,536 UTF-16 units and returns the last
40 lines. `stdout_truncated` and `stderr_truncated` indicate clipping.
The headless transcript file continues recording after raw retention fills.
