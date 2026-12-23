# P11 current handoff: replay residual audit and loaded continuations

> **Superseded for next steps, 2026-10-14 (D-198).** Everything below used
> wall-attached vanes; the homework vanes meet on the tank axis. Restart
> from [PT2-geometry-restart.md](PT2-geometry-restart.md). The diagnostics
> below remain useful as method history (refinement, CG and averaging
> behaviour near thin plates), not as evidence for the corrected tank.

Resume audit, 2026-10-14 (no subagents): all diagnostics described below as
running had finished before this session. Their checkpoint, command, auditor
and transcript hashes were rechecked against receipts. No loaded family is
accepted. The completed local tails agree in energy/centroids but do not
converge; batching reaches the 40000-facet budget in both histories.

| Completed diagnostic | Energy | Gas y | Facets | Result |
| --- | ---: | ---: | ---: | --- |
| reference-cold-conditioned-cg500-rerun600 | 9.953425986219994 | .0857352137463 | 26156 | Unconverged, cumulative921 |
| generated-cold-local1000 | 9.955916318074502 | .0900660940678 | 27936 | Unconverged, cumulative2361 |
| reference-cold-local1000 | 9.955253147947712 | .0895903954358 | 28126 | Unconverged, cumulative1921 |
| generated-cold-batch-local2000 | 9.928490342447196 | .104135116651 | 40000 | Unconverged, cumulative3361 |
| reference-cold-batch-local2000 | 9.918628013687869 | .105078461014 | 40000 | Unconverged, cumulative2921 |

Local1000 pair: relative energy error6.66151e-5, maximum gas/liquid centroid
coordinate difference.000475699. Batch-local2000 pair: .000994324 and
.000943344. All completed rows above have zero deep crossings and valid final
physical/positive-area bounds, but convergence still fails. The fill.3 cold
path timed out1800.018s with no final row/dump; it is not running or accepted.

New diagnostics in `diagnostics/loaded-ramp-v13/`:

- `quality-cold-polish`: generated conditioned checkpoint has4226 edges
  below.002 and12537 below.005; minimum length2.0256961408832037e-6.
  Minimum triangle quality.00822335948; five facets below.01, none below.0001.
  Both original conditioned dumps pass the native `check` command without
  diagnostics (`check-topology-cold-generated` / `check-topology-cold-reference`).
- `generated/reference-cold-clean002-cg600`: deleting edges below.002 emits
  fatal1311 in both. Generated completes600 steps, E9.955136525106926,
  22172 facets and valid final physical bounds but unconverged. Reference
  exits with1311/1903 before its final row. Both FAIL; do not adopt deletion.
- `generated/reference-cold-clean002-area300`: same cleanup with area
  normalization also FAILS. Generated aborts on invalid geometry,1055 and
  many1792; reference exits with1311/1903. No valid final dumps.
- `clean-link-witness`: conservatively skipping low-valence neighborhoods
  avoids numbered deletion warnings but produces nonpositive facets: FAIL.
- `cold-dirichlet20`: full-motion Dirichlet approximate Hessian, checked
  rounded refiner before each step;1825 on all20 steps, unconverged: FAIL.

Runner improvement: optional `--final-checkpoint PATH` refuses an existing
dump before execution, requires a newly written nonempty dump, and records
`final_checkpoint_sha256` in the immutable receipt. It does not insert or
alter engine commands. Missing/empty dumps fail even beside passing rows;
timeouts remain failures. Fourteen Python tests pass. Fresh native
`receipt-dump-witness` reloads the passing Bo0 fill.5 checkpoint, writes a
new dump and passes all diagnostic bounds with PT2 acceptance explicitly false.

Completed paired diagnostics: `generated/reference-cold-mobility100-v4-cg600`,
600s budgets each, start at the original conditioned dumps with only a documented
scalar MOBILITY declaration/attribute added. Provenance hashes are in
`bounded-mobility-v4-provenance.json`. Before every g1, mobility is recomputed
as .001/maximum(vertex star area/3,.00001), positive and capped at100.
No deletion or equiangulation; rounded refinement and crossing checks run
before/after each step. CG resets after growth, with ten warmup steps and
the unchanged convergence bound on an unchanged ten-step mesh. New final
dumps are hash-bound by the runner. V1/V2 fail header expression parsing;
V3 omitted the attribute due to a CRLF replacement mismatch and fails
command parsing. All failed attempts remain separate and are not evidence
of a numerical outcome. No production model/schedule/tolerance changes.

Both V4 runs complete600 steps with no numbered warnings, zero deep crossings,
valid final containment/obstacle/volume bounds and strictly positive facets,
but remain unconverged. Generated: cumulative1961, E9.956262254564864,
gas y.086814903795668,26710 facets, volume residual8.935844105064176e-15.
Reference: cumulative1521, E9.955990851640367, gas y.0857781932846041,
26644 facets, volume residual1.514549848315962e-16. Neither reduces the
mesh-induced energy oscillations sufficiently; do not extend this as an
accepted schedule. Final dump hashes are respectively
`f43944b6fd91e1844d872892738254268053eb01871215b4887320e7123c4389` and
`585e062523f81d157c5be02d4ba9a3e22a9ae216dcae621ebaaf093efb6ae1f7`.
All probes in this resume are finished; no engine process remains running.
Native missing-dump and overwrite-refusal witnesses also pass their negative
checks; their passing numerical row never hides a missing expected artifact.

`delete-trace` reproduces1311 while deleting edge22376. A separate
`before-delete22376` receipt binds the dump immediately before that deletion,
but it already has nonpositive facets from preceding collapses: invalid as a
physics checkpoint. It is only a debugging witness. Do not continue the
deletion branch or suppress its warnings.

Previous resume notes are retained below; their "running" labels describe
that earlier session, not current processes.

Latest resume, 2026-10-14, without subagents. A gate-only defect was fixed:
`Run::ok` previously omitted obstacle crossings from its residual audit, so
an invalid replay could receive CLI PASS beside matching energy. All three
families now use `TankPhysicsGate::validResiduals`, including zero deep
crossings and consistent depth. The existing PT-6 half-thickness .02 remains
fixed; shallow rounded-rim crossings up to that depth are permitted. This
does not change emitted models, solver schedules or acceptance tolerances.

The diagnostic auditor now matches the C++ gate's physical volume versus
fill, positive area, iteration bounds, identity tolerance, topology order,
malformed-marker and case-insensitive diagnostic checks. Its previous
`deepest != 0` test incorrectly rejected permitted shallow rim crossings;
the corrected audit requires zero deep crossings and depth in [0,.02].
New receipts preserve `audit-source.py` and bind its hash, checked again at
completion. Fresh native complete/timeout witnesses verify the snapshots;
the timeout receipt never claims acceptance beside otherwise valid rows.
Original receipts remain intact;
reassessments are separate hash-bound `residual-audit-assessment.json` files.

Checks: pinned unit/GUI and native CLI/engine builds PASS; unchanged smoke
6 -> 4.90465376266204; five affected C++ suites209 checksPASS, Python13 testsPASS.
V13 reparse in a fresh copied directory gives83PASS/19FAIL (loaded family
incomplete). Original V13 summary was not overwritten. Compact checks:
`planning/gui/validation/pt2-task11/residual-audit/checks.txt`. Current unit
SHA256362DFFBC711B3593383F8DB961842FC787A3FD5B53742169E9413FDAC107D699.

Loaded continuations start from the preserved bounded-cg600 checkpoint or
their hash-bound descendants under `diagnostics/loaded-ramp-v13/`. Restart
energy/volume round-trip within1e-12. Completed observations at fill.5/Bo.3:

| Probe | Cumulative relaxation steps | Energy | Facets | Outcome |
| --- | ---: | ---: | ---: | --- |
| continue-adaptive500 | 1100 | 9.9538782146674496 | 26078 | Unconverged; crossings0 |
| continue-fixed800 | 990 | 9.8840104147324137 | 22610 | Converged, but335 crossings; FAIL |
| continue-step100 | 700 | 9.9606208910683236 | 22878 | Unconverged; crossings0 |
| continue-step1100 | 1700 | 9.9575851655094088 | 24514 | Unconverged; crossings0 |
| continue-reset300 | 1000 | 9.9607235556854192 | 23042 | Unconverged; crossings0 |
| continue-adaptive1500 | 2100 | 9.9530550955913402 | 30352 | Unconverged; crossings0 |
| continue-equi300 | 2400 | 9.9506123923250698 | 30520 | Unconverged; crossings0 |
| continue-equi1300 | 3400 | 9.9529364674479499 | 31068 | Unconverged; crossings0 |
| late-fixed500 | 3900 | 9.9307708011840639 | 31068 | Unconverged; crossings0; maintenance FAIL |
| continue-adaptive5400 | 6000 | 9.9536777478080261 | 37936 | Unconverged; crossings0; FAIL at full cap |
| late-average-vertices300 | 3700 | 9.9535072042476855 | 31206 | Unconverged; crossings0 |
| late-periodic-average200 | 3600 | 9.9518402068142926 | 31114 | Unconverged; crossings0 |

The fixed-mesh branch demonstrates why energy convergence alone is unsafe:
deepest crossing .025264793638095639 despite valid vertex clearances and
volume. Every completed continuation has positive final facet areas; all
non-crossing branches meet the fixed containment/volume/obstacle bounds.
The single-step branches refine before each g1 and audit crossings after it.
Reset branches follow the manual's recommendation to pause CG for10 steps
after mesh growth and only assess convergence across an unchanged mesh.
The equi branch applies u once before relaxation, not on each batch.

The completed equi1300 branch took582.123s. Late fixed500 audits every g1
and took no mesh steps:500 steps do not converge, but final physical bounds
and topology pass. A fresh disposable maintenance witness then adds3698
facets (31068 ->34766), E9.9307708011840639 ->10.317409205452449,
relative volume change3.3342639423571358e-4. This rules out adopting that
fixed-mesh tail: even absent deep edge crossings, it needs substantial
rounded-rim refinement. Do not infer refinement adequacy from energy alone.
Witness artifacts: `maintenance-late-fixed500/` with immutable receipt.

Independent read of triangle quality4sqrt(3)A/sum(edge chord squared):
bounded-cg600 has44 facets below.01/min.00080443084527448503;
equi1300 has970 below.01/min.00043959743836701252. Neither has a facet
below.0001. These are diagnostics, not new acceptance bounds. Their rows
also round-trip energy, volume and centroids within1e-12.
Late approximate-Hessian attempt requires an initializing g1 after loading
the dump (the first retained witness exits with ERROR1606). The warmed
attempt completes19.237s but emits1825x10, converged0 and relative volume
residual1.816851972632316e-6: FAIL, not adopted.

The full adaptive continuation completed2311.248s (2400s budget), final
volume residual1.478957926880537e-12, containment-9.2102436788366049e-11,
obstacle-9.8532761810821157e-11, positive facet areas,1792x10. It fails
convergence at the original total6000 cap. Final dump SHA256
93D788F979DBCA4051086AEF003FC90E33E1711CC44A3AF46055F02D83746CCF.
One-time sequential vertex averaging and periodic averaging also finish
without convergence; their valid final bounds do not establish acceptance.

The load-homotopy probe `homotopy-fill05` timed out at1800.023s during
its Bo0 volume stage. Unloading converged170 steps at E5.3840764645302359,
but no final fill.5 row or dump was produced. It is not running or accepted.

Controlled equiangulation diagnostics start at the same bounded-cg600 dump
and run500 additional CG steps with unchanged settings:

| Probe | Energy | Facets | Outcome |
| --- | ---: | ---: | --- |
| local-equi500 | 9.95278665626834 | 27196 | Unconverged; crossings0; no numbered warnings |
| global-equi500 | 9.953328543934475 | 31336 | Unconverged; crossings0; WARNING1792x7 |
| local-normal-average500 | 9.962845066450711 | 22858 | Unconverged; crossings0; no numbered warnings |

Local equiangulation scopes the command to the new divider vertex's facet
edges; the global comparator runs u after actual growth. Both pass final
physical bounds but fail convergence. The normal-motion variant also uses
periodic sequential vertex averaging and resets CG after growth/averaging;
it completes191.192s, cumulative1100 steps, relative volume residual
4.296070624893221e-9. Reduced growth does not establish physics acceptance.
These are disposable scripts, with immutable source/CLI/checkpoint receipts;
no production refiner or sweep schedule has been changed on their evidence.

The `local-normal-tail1000` continuation completes433.845s, cumulative
2100 steps, E9.96397637557454,22956 facets, no numbered warnings, crossings0,
volume residual2.579154198594522e-10 and positive final facets. It remains
unconverged and is not adopted. Normal-only motion does not solve the block.
The unrestricted-motion witness `local-normal-release100` completes49.596s:
E9.96397637557454 ->9.961520263971677 in100 steps, cumulative2200,22988
facets, no numbered warnings, crossings0, final physical bounds pass, but
unconverged. Normal-only motion had suppressed available energy descent;
it is not a convincing production solution. No loaded schedule, full matched
family, Task12 or PT2 acceptance is claimed.

Active diagnostics: `cold-bo0-ramp03` and `reference-cold-bo0-ramp03`, each
1800s budget. Each starts from its preserved V13 Bo0 datafile (not an
unloaded loaded-case descendant), uses the exact passing Bo0 preparation
and fill.5 schedule, saves that checkpoint, then uses the existing
pt11_set_bond(.3) ramp at fixed volume. Each final fill.5/.3 audit remains
diagnostic only; no loaded family is accepted. This isolates continuation
history and retains a matching reference control before considering any
schedule change. The generated preparation matches the original V13 energy
5.3805690571274951 and converges. Its Bo0 volume stage also converges1900
steps at E10.002541901183543, exactly matching the original V13 result.
The fixed-volume Bo.3 generated ramp completes1137.184s total: fill.5
converges860 final relaxation steps, E9.979137018977772, gas centroid
(.002769809462,.031180741422,.172489040105),19558 facets, crossings0,
volume residual5.300924469105862e-15, containment.075518890507,
obstacle-9.992369778832888e-11 and positive final facet areas. The auditor
passes final diagnostic bounds. WARNING1792x200 is retained under the
existing conditional audit; no warning rule or tolerance is widened.
This one generated observation does not establish reference agreement or
complete PT2 acceptance. The reference Bo0 volume stage converges at E10.003429499687202, and its
loaded ramp completes1276.614s total:420 final steps, E9.998816523911717,
gas centroid(.000605335690,.005816722061,.171667545129),18746 facets,
crossings0, valid final bounds, WARNING1792x154 conditionally audited.
The paired energy error.0019681834231964034 is below.005, but centroid y
difference.02536401936129151 exceeds.01: the cold-path comparison FAILS.
Do not adopt it or run a new fixture family on this partial proof.

A disposable `cold-bo0-ramp03-stability100` reload passes: maintenance
leaves facets19558 and E/V unchanged; another10 g steps converges with
E9.979136354152677, cumulative870, crossings0 and valid final bounds,
no numbered warnings. Restart relative energy change is1.78e-16.
`cold-top-level-load-witness` proves that a top-level LOAD from the loaded
snapshot to the Bo0 snapshot retains subsequent stdin commands and restores
Bo0/procedures; its fresh final audit passes. Its two external dump dependency
hashes are separately preserved and verified before/after execution.

The paired polish diagnostics apply u once, audit geometry, g1 to initialize,
CG on, then at most500 original pt11_relax steps with production refinement,
CG off and a final row/dump. The generated run completes397.438s at
cumulative1361: E9.954575018818838, gas y.08676151984265351,26326 facets,
crossings0, positive final facets and valid final bounds,1792x1; unconverged.
The reference times out400.010s before its final row/dump. Both receipts and
logs remain immutable. The reference rerun uses identical numerical commands
with a new dump/output filename and600s diagnostic budget; no bound changes.
Current run: `reference-cold-conditioned-cg500-rerun600`.

`generated-cold-local1000` is running from the generated500-step polish
snapshot,1200s budget. It uses the previously tested local equiangulation
refiner before each g1,10 gradient warmup steps after actual mesh growth,
then CG. Convergence requires the same1e-7 relative-energy criterion on an
unchanged10-step mesh plus at least10 consecutive CG steps, avoiding an
immediate gradient-stall acceptance before CG begins. Its cumulative cap2361
is within6000. This is a disposable continuation; no emitted production
refiner, solver schedule or fixture has been changed on partial evidence.

`cold-bo0-fill03-ramp03` is still running (1800s budget), starting from the
verified generated Bo0 fill.5 snapshot, using pt11_fill(.3) at Bo0, saving
that snapshot, then applying the same Bo.3 fixed-volume ramp. No production
schedule or gate fixture has yet been changed.

Fresh native reload `cold-bo0-fill05-restart` independently passes every
physical/convergence/topology bound:18198 facets, crossings0, volume residual
1.0601848938211735e-15, no numbered warnings. Versus the original V13 Bo0
fill.5 row, relative energy difference1.7759054217908995e-16 and maximum gas
centroid difference2.7755575615628914e-17, within the unchanged replay1e-12.
This diagnostic snapshot is not full replay acceptance. Snapshot SHA256
821E87D52A817D792F89DCCF6E13194B89B91C1694A2655688FDC3FDF3FA1E19.

The sections below preserve the previous handoff and failed attempts.

Resume update 2026-10-13: the previously pending micro5 full-relaxation
probe timed out; it is not still running. Additional preserved variants
were found in diagnostics/loaded-ramp-v13/. Their source/checkpoint hashes
verify against the saved receipts. The area-normalized variant ends in
40 iterations with converged=1 but three deep crossings (deepest .04684495),
so it FAILS. The normal-motion variant ends at6000 iterations with
converged=0, crossings0 and volume residual5.37e-11, so it also FAILS.
Hessian variants abort on crossings and emit numbered WARNING1825.
Do not adopt any of these variants or treat small energy changes as acceptance.

New reproducible diagnostic runner:
`planning/fluid/validation/tank-loaded-probe.py CHECKPOINT COMMANDS NEW_OUTPUT
--timeout 240`. It runs the exact supplied script without altering its
settings, refuses an existing output directory, retains hashes and a receipt
for timeout/error outcomes, and independently audits convergence, crossings,
containment, volume residuals, positive facets and the40000 facet budget.
It always records pt2_acceptance=false: diagnostic bounds cannot replace the
matched generated/reference/replay gates. Tests:
`py planning/fluid/validation/test_tank_loaded_probe.py` (7 tests PASS).
The actual native timeout receipt and overwrite-refusal witnesses also PASS.
The pinned unit target builds; five affected gate/projection/obstacle-text/
sweep-parser/sweep-procedure suites PASS. Existing production edits are
preserved, with no Task12 edits and no subagents.

One fresh bounded delayed-CG probe used the same checkpoint and the preserved
micro5/final-no-equi script, with100 warmup plus500 relaxation steps and a
240-second time budget. Raw artifacts: diagnostics/loaded-ramp-v13/
bounded-cg600/. It completed exit0 in220.427s: E9.9588301054742576,
crossings0, invalid facets0,22610 facets, containment-4.2124e-11,
relative volume residual4.830656741203756e-11, WARNING1792x2.
Converged=0 after600 steps: FAIL, not accepted. The initial row matches the
checkpoint at1e-12. Final dump bounded-cg600-final.dmp is preserved, SHA256
fadf00b845eb1970016ec29189b5db0a77c88a103953d2ccfc40ff6deef6e10f.
It enables bounded continuation without repeating the transition; verify its
row at fill.5 and keep settings/tolerances fixed before any further probe.
The original receipt used the runner before its CLI-prompt stripping fix;
the hash-bound assessment.json separately preserves corrected parsing and
the original receipt without overwriting it. The corrected runner also
passes a fresh native complete-row witness (fills.8 only), timeout witness
and overwrite-refusal witness. No generated/reference schedule is adopted.

Latest state: V13 was deliberately stopped on generated Bo0.3's fill.8->.5
WARNING1055 (three warnings despite target_tolerance1e-7). Its four completed
CLI cases pass receipt-verified parsing: sphere, Bo5, generated-Bo0 and
reference-Bo0. Every Bo0 comparison passes; maximum relative energy difference
8.872942061393623e-5, maximum centroid coordinate difference .003140925639 RD.
The incomplete zero-g replay exactly repeats fills.8/.5. No complete replay,
loaded-family or PT2 acceptance is claimed. STOPPED.txt preserves the reason.

Current work uses `diagnostics/loaded-ramp-v13/loaded-fill08.dmp`, captured
from a fresh charged V13 fill.8 run (142s) and hash-bound in capture.json.
Its loaded volume, energy and all three centroids round-trip within1e-12.
Controlled transition probes start from that same checkpoint and keep the
solver/final tolerances unchanged. The original ten volume jumps give three
1055 warnings; five smaller target updates across the first five evolution
steps of each nominal substep give none. The ten outer substeps and total100
evolution steps remain the same. Both have zero crossings/invalid facets and
valid containment, but their post-transition volume residuals are2.46e-6/
1.29e-6: these are unconverged transition observations, not accepted rows.
The micro5 probe including full pt11_relax timed out under
`check-loaded-ramp.py --relax`, output `micro5-relaxed.log`. Prove complete
convergence before adopting a changed schedule or exporting a new eight-run matrix.
No warning waiver or acceptance-bound change. Native/GUI binaries and V12
production routes remain unchanged; no Task12 production edits.

The remaining V13 execution instructions below are historical: its runner
is stopped. Do not restart it over preserved logs. After a proven schedule
change, freeze a new version and execute new fixtures rather than reusing
V13 commands. Compact facts also live in PT2-task11-followup.txt and STATUS.

Updated 2026-10-13. The user reviewed the implementation state and approved
continuing P11 **without subagents**. Task 12 remains unstarted and the PT2
physics/checkpoint requirements still apply. Read the older section below
as preserved V3 history; its binary hashes, runner state and default evidence
directory do not describe the current working tree.

Current code includes D-194's exact orthogonal-union fields, checked rounded
refinement dividers, folding-edge skips and final positive-facet-area audits.
The latest correction records facet count before division and stops a pass
without growth before `u`: V10 ran three equiangulations on a skipped edge
without changing any facets. A native counter probe demonstrates 3 -> 0
calls in that case, while actual refinement retains one call. Ten updated
native rim probes pass, including C++/CLI divider comparisons to 1e-14.
V12 additionally bypasses crossing calculations on edges below every existing
length threshold. A native three-short-edge probe counts3 -> 0 calls without
changing vertices, facets or selection.

V10 completed the sphere, Bo5, and all generated/reference/replay Bo0 fills.
Its archived binary reparses those receipts with 92 PASS / 17 FAIL overall:
every completed Bo0 comparison, residual, topology and replay check passes.
However, Bo5 and all three completed Bo0 CLI gates still fail on fatal
WARNING 1055 (volume/quantity projection limit); Bo0.3 is incomplete.
Worst Bo0 relative energy difference .001770941474,
worst gas centroid coordinate difference .001663217737 RD, replay exactly 0.
The remaining V10 processes were deliberately stopped after the fold-only
scheduling defect was confirmed. Partial logs and STOPPED-resume.txt remain
under `.sdd/tank/task-11/v10/`; no completed receipt was fabricated.

V11's Bo5 reproduces fatal WARNING1055 and its partial Bo0 histories were
stopped deliberately (STOPPED.txt). Two bounded Bo5 probes have no numbered
warnings and pass all final bounds: target_tolerance1e-7 gives volume residual
2.32e-9; documented volgrads_every on at unchanged target_tolerance1e-9 gives
residual0, containment-1.47e-14, convergence3580. V12 adopts only the documented
toggle, preserving1e-9 and every acceptance bound. Probe settings and logs
are under `diagnostics/volume-projection-v11/`.

V12's Bo5 and completed fill.5 rows pass their final bounds, but both Bo0
histories still emit fatal1055 during the next fill increase. V12 was stopped
intentionally; its receipts, partial logs and STOPPED.txt remain retained.
D-195 calibrates only the internal target_tolerance to minimum(current,1e-7),
keeping volgrads_every on and every final acceptance bound unchanged. The
combined bounded Bo5 probe converges2680 with no numbered warnings, volume
residual2.2988447204053597e-9, containment-1.11e-14, and positive final facet
areas. Original default1e-4 was insufficient (V4 residual1.2e-6);1e-7 still
strengthens that default1000x. See the combined probe and D-195 for the reason
this supersedes D-194's internal1e-9 setting. No warning is waived.

V13 freezes the same acceptance bounds and 7200-second process budget before
fresh execution of all eight fixtures. Artifacts are in
`.sdd/tank/task-11/v13/`, including `settings-v13.txt`, `.expected.json`,
finished `.run.json` receipts and an archived `bin/evolver-gui-unit.exe` with
SHA256 `B2C63ACD930C568DC99C63EB7910DD2D977F31B1311F21A8C6FD6A229FAE3372`.
The stopped runner was `run-parallel-v9.py v13 7200` (two CLI workers, no
subagents); do not launch it again or overwrite fixtures/logs in that directory.
Final production GUI SHA256 (unchanged by the gate-only V13 setting) is
`5792A361E6EA4059A9975E1987F591C410DF99D41647040736F5DCCEDBC181B0`.
V11 affected real-window routes at factors 1/1.5/2 pass 819/819 checks,
all exits 0 without retries, actual DPR 1.5/2.25/3 on native NVIDIA OpenGL.
Raw output is under `build-21-gui/pt2-task11-v11-scale*/`; compact checks are
under `planning/gui/validation/pt2-task11/v11/` and captures are linked from
the existing capture index. Matching V12 routes also pass819/819, exits0
without retries, same factors/DPR and native renderer. Raw output is under
`build-21-gui/pt2-task11-v12-scale*/`, compact checks under
`planning/gui/validation/pt2-task11/v12/`.

Next: finish the V13 runner, then reparse with the matching unit binary and
`EVOLVER_TANK_PHYSICS_RUN=1`, `EVOLVER_TANK_PHYSICS_REUSE_LOGS=1`, and
`EVOLVER_TANK_PHYSICS_ROOT` set to the repository. The default evidence directory
in current source is V13. Do not set EXPORT_ONLY during reparse, and do not
use the current code to attest V10's older emitted model. Retain failed
attempts and inspect every final residual, topology, warning and comparison.
Update this handoff, PT2-task11-followup.txt, PT2.txt and STATUS together.

Resume checks actually run: pinned unit/GUI builds PASS, 15 focused suites
766 checks PASS before the schedule correction, native unchanged CLI smoke
PASS (6 -> 4.90465376266204), and post-correction projection export 66 PASS.
V11 focused suites pass767 checks, zero failures. V12 projection export passes
67 checks and ten native rim probes. Native CLI and engine builds also pass.
Matching focused V12 suites pass768 checks, zero failures. Matching GUI routes
at factors1/1.5/2 pass273/273 each. No warning is waived.
Gate-only V13 unit build, parser44 checks and fixture export14 checks pass.
All work stays in GUI logic/tests/docs; no src, bridge, protocol or original
reference-datafile edits. User-supplied plan/reference and task-53 inputs
remain untracked; do not stage them. Full matrix/package belong to Task 17.

## Historical committed V3 handoff

Resume [Task 11](../archive/2026-10-11-propellant-tank-plan.md), not Task 12.
The original controller handoff is `.sdd/tank/task-11-root-handoff.md`;
the ignored ledger is `.sdd/tank/progress.md`. This document preserves the
important state outside that ignored directory.

The P11 production additions are the optional volume-matched Sphere cube
seed (`seedmesh.*`), disconnected planar obstacle profile selection
(`obstacleprofiles.*`), and one constraint per equal-thickness physical
coplanar union. D-193 records the concrete reasons. Independent production
source review found no defect. Existing SI template emission remains covered
by its frozen compatibility checks. Do not change `src/`, the engine bridge,
protocol v1, or the original `fe/vanetank.fe` to make these gates pass.

Eight V3 CLI runs have finished. The first two gates pass. The paired tank
gate fails: generated/reference/replay Bo0 and reference Bo0.3 exceeded
their 1800-second process limits; completed Bo0.3 observations fail
containment and reference centroid/energy bounds. See [PT2.txt](PT2.txt)
for compact numbers. A successful replay of completed rows cannot make an
incomplete or invalid physical model acceptable.

Keep the original acceptance bounds: sphere area relative .002, containment
minimum -1e-9, reference energy relative .005, centroid coordinate .01 RD,
replay relative 1e-12. The original and extended iteration settings and
failed attempts remain under `.sdd/tank/task-11/`. Never overwrite these
with a passing label. V3 uses four global refinements before loading,
ten-step fills/loads, a 40000-facet budget, and a 6000-step relaxation cap.

The current gate parser validates expected fill/Bond identities, convergence
and residuals, and compares every available matched row independently.
Missing later reference rows must not suppress earlier mismatches or replay
checks. Hash-verified V3 receipts are reusable after gate-only changes;
changes to the emitted model or commands require fresh CLI execution.

Diagnostic work stays under `.sdd/tank/task-11/diagnostics/`. Repeated `u`
operations in the V3 Bo0 fill-.5 tail switch hundreds of edges and raise
energy again every 20 steps. Investigate a common mesh-maintenance and final
relaxation schedule before increasing run time. Also distinguish the solver's
1e-8 constraint tolerance from the gate's stricter 1e-9 containment bound.
Generated and reference cube coordinates/oriented triangles agree, but edge
allocation/order and the volume-content formulation differ. Five short
preparation probes isolate the neutral centroid drift to `symmetric_content`:
default reference z=.1270054870, symmetric reference z=.1301367614,
generated z=.1301370430. Quadrature and edge relabelling have negligible
effects in that preparation. Four 120-second schedule probes time out;
pure-gradient/CG tails descend but do not converge. Their short preparations
are unequal, so they do not demonstrate a matched correction. Freeze changed settings before
executing both models; keep failed settings and observations.

The final production GUI SHA256 is
`AA54D1199D09C6D91B8F54CDD076821177780AF03A1C15DB87D0C0C78B34F5A8`.
The compact real-window checks in `planning/gui/validation/pt2-task11/`
belong to that binary: fluid-results 163/163 and design-interaction 110/110
at each Qt factor 1/1.5/2. [Captures](../../gui/validation/pt2-task11/captures/index.md)
have actual DPR 1.5/2.25/3. Physics and user checkpoint approval remain open.
Packaging and the full regression matrix belong to Task 17.

Build with the pinned Qt/MinGW kit in `build-21-gui`, and TDM-GCC in
`build-native`. Run the fast `fluidTankPhysicsGate` suite separately
from the opt-in real-CLI suite. To reparse the existing V3 evidence, set
`EVOLVER_TANK_PHYSICS_RUN=1`, `EVOLVER_TANK_PHYSICS_REUSE_LOGS=1`, and
`EVOLVER_TANK_PHYSICS_ROOT` to the repository, then run
`build-21-gui/gui/bin/evolver-gui-unit.exe fluidTankPhysics` from the root.
The expected result is currently a failing exit, with each failure reported.

The plan and hand reference were user-supplied untracked inputs when this
task started; do not stage them or unrelated `task-53` evidence. Keep raw CLI
transcripts and captures untracked. Update this handoff, the compact PT2
evidence and `planning/gui/STATUS.md` together when the gate state changes.
