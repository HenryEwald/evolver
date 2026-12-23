# Zero-vane planning probe and document checks (2026-10-16)

This is a planning receipt, not ZV1 generator acceptance. The requested
`probe-W2.fe` was rerun in the background with the existing native CLI and
`EVOLVERPATH=<repo>/fe;<repo>/doc`. No product source or build configuration
was changed; the optional Tasks 5-7 generator spike was not attempted.

## Original command file

```powershell
$env:EVOLVERPATH="$PWD/fe;$PWD/doc"
$p=Start-Process -FilePath "$PWD/build-native/bin/evolver.exe" -ArgumentList '-x','planning/fluid/zero-vanes-draft/probe-W2.fe' -WorkingDirectory $PWD -RedirectStandardInput "$PWD/planning/fluid/zero-vanes-draft/row.cmd" -RedirectStandardOutput "$PWD/planning/fluid/zero-vanes-draft/row-W2-rerun.log" -RedirectStandardError "$PWD/planning/fluid/zero-vanes-draft/row-W2-rerun.err" -WindowStyle Hidden -PassThru
$p.Id
```

PID 33928 exited after the schedule. Its exit code was not retained by the
initial PowerShell launch; it is not represented as an exit-0 pass. The last
audit precedes a syntax error in the final 285-character reporting line, with
no `ROW` output. `src/tmain.c:615-637` uses a 200-byte command response buffer;
the oversized line is consistent with the observed split reporting command.
Edge-delete/refine summaries also appear after the audit in the successful
short-line rerun, so they are not evidence of reporting-induced mesh edits.
Do not infer the missing centroid from the failed report. The input/model
files remain unchanged.

Last complete audit before that error:

```text
FLUID_SEAM_AUDIT,W2,0,0,0,4689.10136117,6369.975185,2.3064331831e-09,1500,0,3.55800285184e-10,2,0,0,2,0.812107,0,4620,5.58058801891
```

Energy 5.58058801890563 differs from the requested 5.58068 by approximately
0.001648%, inside 0.5%. Liquid z was not printed. **Validity FAIL:** edge
ratio 4689.10 > 10, area ratio 6369.98 > 100, converged flag 0. Constraint
violations/missing tags/degenerate facets are 0, chi is 2 with topology flag
0, wall/collapse counts are 0, facets 4620, and relative volume error
2.3064331831e-9 is inside 1e-7. Small energy change is not convergence under
the full mesh-quality stop rule.

## Reporting-only rerun

A fresh background run uses the same model and numerical schedule, with
shorter independent `printf` lines in `row-report-short.cmd`. The original
`row.cmd` is preserved. Node `child_process.spawn` supplies arguments without
a shell, drains both outputs directly to files and records the actual exit.
The wrapper PID is 31428, child PID 39056. Raw output and the machine receipt
are local under `planning/fluid/zero-vanes-draft/row-W2-short.*` and
`row-W2-short-receipt.json`. The only changed commands are the endpoint prints:

```text
fluid_prepare(0.8);
fluid_relax(2000); fluid_polish(1500); fluid_sectorcheck(); fluid_audit_print();
printf "ROW_E %.17g V %.17g target %.17g facets %d\n", total_energy, body[1].volume, body[1].target, facet_count;
printf "ROW_Z %.17g\n", -moment_Gas_z.value/(fluid_tank_volume-body[1].volume);
printf "ROW_Y %.17g\n", -moment_Gas_y.value/(fluid_tank_volume-body[1].volume);
printf "ROW_X %.17g\n", -moment_Gas_x.value/(fluid_tank_volume-body[1].volume);
q
q
```

The rerun completed **exit 0**, signal null, empty stderr, in 362.776 seconds
(2026-10-16 20:40:51.345 to 20:46:54.121 America/New_York; machine receipt
uses UTC). Its audit is identical to the complete audit above. Endpoint:

| Quantity | Rerun | Requested reference/tolerance | Result |
| --- | --- | --- | --- |
| Energy | 5.5805880189056305 | 5.58068, relative 0.5% | PASS; 0.00164820585% difference |
| Liquid z [RD] | -0.0020125008065253855 | -0.0020, absolute 0.01 RD | PASS; 0.0000125008065 RD difference |
| Gas volume | 1.172861254635063 | target 1.1728612573401891 | residual -2.7051261231e-9 |
| Relative volume error | 2.3064331831e-9 | <=1e-7 | PASS |
| Constraint bad / missing | 0 / 0 | 0 / 0 | PASS |
| Degenerate facets | 0 | 0 | PASS |
| Euler / topology failed | 2 / 0 | 2 / 0 for W2 | PASS |
| Wall / collapsed crossings | 0 / 0 | 0 / 0 | PASS |
| Facets | 4620 | >=3000 (homework) | PASS |
| Edge ratio | 4689.10136117 | <=10 | FAIL |
| Area ratio | 6369.975185 | <=100 | FAIL |
| Converged / iterations | 0 / 1500 (polish) | converged = 1 | FAIL |

Liquid x = -0.091887694893937513, liquid y = -0.09189418427069862.
Both requested numerical comparisons pass; **the row is invalid** because
mesh and convergence gates fail. This is a reproducible blocker for ZV1's
future full-generator physics acceptance, not a reason to widen tolerances.
The two executions reach exactly the same printed energy/audit endpoint;
only the original reporting line fails. No extra relaxation or mesh cleanup
was added to obtain the comparison.

Raw stdout SHA-256:
`f74ddb7c89ea6bcce9ddba5372ba4d2b26a6d0024dbe515eb7dd71ecbb69c438`.
Empty stderr SHA-256:
`e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`.
Original-run stdout SHA-256:
`4552c54d7f5e0fb90471615907c7a02c2c131d5833222f62dee97abaffeacfac`.

## Frozen inputs and additional reference row

| Input | SHA-256 |
| --- | --- |
| `build-native/bin/evolver.exe` | `d3bf83c3de7bbae20b6cc3e5ce936c965c06c9a3543c000d49c84fb62a71d969` |
| `zero-vanes-draft/probe-W2.fe` | `e70f7581d5ebb7ef253bc36b879557828b321bed22fb708947afe3247dba0491` |
| `zero-vanes-draft/row.cmd` | `f639a82da161ca9b33781edc27801bcedae998f16ce71ce8ce4e5e88672ac8ea` |
| `zero-vanes-draft/row-report-short.cmd` | `d80a41831fe7b687c847999c7964fad8613130be8d0f9faec9a8343e7feee34e` |
| `.sdd/tank/phaseA-v25c/rows.csv` | `3c597ec3c3533705d379b6883b1ae1be9db09fec20e48d79c9e13efde0b5025b` |

The local CSV matches the hash frozen in
[V25 results](PT2-ring-phaseA-V25-results.md). Line 10 is the requested
pre-push W2/Bo0/fill 0.80 baseline: E 5.5806833825, liquid z
-0.00202564744942. The user's rounded 5.58068/-0.0020 remains the requested
comparison. Line 36 supplies Task 9's previously omitted fresh low-fill ring
baseline: W4/Bo0/fill 0.20, E 15.5895651197, liquid z -0.59341036073,
3986 facets, chi 0, valid. Its post-push line 37 fails volume/convergence;
this baseline is not evidence of a valid post-push range.

## Planning checks and scope

The [implementation plan](../archive/2026-10-16-zero-thickness-vanes-plan.md) contains
Tasks 1-22, with complete draft headers/implementations and all three original
unit suites copied into Tier A tasks. Source/suite fidelity was compared
against the draft files; no claim of recompilation is made. All 22 task briefs
were extracted using `scripts/sdd/task-brief.ps1` with explicit plan/workspace
arguments. Tier A briefs include full code plus appended constraints, and are
read in bounded source/test batches. Other briefs contain their required
interfaces, UI behavior, tests, commands and commit instructions.

D-207-D-209 are unique, and active STATUS/ring-handoff pointers reference the
new plan/prompts. All 24 planning checker assertions pass, including 20 new
local links, task/code-fence structure, source/suite-copy fidelity, whitespace
and isolated task-brief extraction. `git diff --check` also passes on the
existing tracked diff. Raw logs, captures and
scratch scripts are not committed. No subagents, source rebuild, native GUI
route, generator verification, package build or commit was performed in this
documentation pass. Those implementation gates remain in Tasks 1-22.

The `python` command resolved to the Windows Store stub in this environment;
Node was used for the planning checker. This did not block the requested
documentation checks. A future coverage-regeneration task must discover a
working Python interpreter rather than treating that stub as an installation.
