# Task 54 results

The wall families are **not accepted**. The fixed physics harness completes
with exit 1: 18 checks PASS, 10 FAIL. Required tolerances were not widened.
See `settings.json`, `results.json`, `final-gates.txt` and the complete raw
first/replay transcripts. Auto spline fallback remains Level-set.

| Reference / representation | Final energy | Absolute volume residual | Max applicable constraint residual | Fresh energy replay |
| --- | ---: | ---: | ---: | --- |
| Cylinder Exact | -0.09582506301901339 | 0 | 9.970357872646218e-13 | PASS, relative 0 |
| Cylinder Level-set | -0.095825063039763014 | 1.1102230246251565e-16 | 9.925393840148900e-13 | PASS, relative 0 |
| Cylinder Boundary | -0.092672875775005159 | 1.1102230246251565e-16 | 2.220446049250313e-16 | PASS, relative 0 |
| Spline Level-set | ERROR 1258 during generated solve | No final state | No final state | Not accepted |
| Spline Boundary | ERROR 9000 during generated solve | No final state | No final state | Not accepted |
| Windows Task 50 Constraint | 1.4969997611756651 | 1.1102230246251565e-16 | 9.783285292996880e-13 | PASS, relative 0 |
| Windows Task 50 Boundary | 1.4966168624430147 | 0 | 2.220446049250313e-16 | PASS, relative 0 |

Unused cylinder plane constraints have an empty vertex set and are explicitly
N/A, not measured negative residuals. Each final cylinder mesh has 17,409
vertices / 34,304 facets, and target volume 0.99999999999999967. Each spike mesh
has 288 vertices / 512 facets, and target volume 0.59999999999999998.

| Required gate | Actual relative difference | Fixed tolerance | Outcome |
| --- | ---: | ---: | --- |
| Cylinder Exact / Level-set | 2.165365049895577e-10 | 1e-6 | PASS |
| Cylinder Exact / Boundary | 0.03289522745612785 | 1e-6 | FAIL |
| Cylinder Level-set / Boundary | 0.03289522766554134 | 1e-6 | FAIL |
| Revolved spline Boundary / Level-set | Both generated solves error | 0.005 | ERROR / FAIL |
| Task 50 Windows spike | 0.0002557774173255022 | 1e-6 | FAIL |

Exact and Level-set final settling drift is zero. Boundary drift is
2.6766358765539443e-6, failing the fixed diagnostic limit 1e-8; its common
schedule reaches the generated 2000-step convergence limit. The energy gap
is an observed mismatch on that schedule, not proof of different converged
continuum equilibria. The final Boundary contact-angle report is also broad:
mean 61.764314 degrees, min 0.022513 degrees, max 153.932851 degrees;
Exact mean is 60.154783 degrees. No additional angle gate was introduced.

Spline failures are potential Important product correctness findings,
distinct from permitted honest comparison FAILs. Level-set first/replay:
division by zero in constraint 1 content component 1, edge 1082, generated
`spline-levelset.fe:20`; radial division candidate is
`gui/fluid/paramwall.cpp:456`. Boundary first/replay: extrapolation fails to
converge in 10 steps, following extreme energy and projection warnings.
No precise cause or product fix is asserted. Full source documents and both
failed runs are retained, so the fixture triggers are reproducible.

Pinned engine/CLI build, pinned GUI build, fixture export (26 checks), smoke,
and full gui-unit (1/1, 23.22 seconds) PASS. Seven observational probes passed
before corrected full reruns; seven passed after guard validation was added.
Two diagnostic-only corrections and all initial attempts are retained and
disclosed in README.md. There were 24 full gate CLI executions and 15 cheap
diagnostic processes. Every numerical schedule/settings/tolerance remained
fixed. No real-window route was required by the task.

Standard diff-check and the exact-path-scoped check are recorded separately
in `diff-check.json`; authentic raw whitespace is preserved and no repository
policy was altered. The full standard diagnostic is retained as
`diff-check-raw.txt.gz`. Standard check: FAIL (exit 2, raw artifacts). Generated
FE check: FAIL (exit 2, existing emitter terminal blank lines only).
Code/harness/docs/design JSON check: PASS. Immutable original-byte archive
and hash manifest verify original validated bytes versus Git newline
normalization; archive validation PASS.
