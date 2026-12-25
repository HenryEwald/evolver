# Development regression checks

Use Windows PowerShell 5.1 at the repository root with the pinned GUI kit.
Build the current sources first. The wrapper calls the real
[runner](../../planning/gui/validation/regressions.ps1) and keeps its real-window,
route-specific argument, parallelism and serial scheduling rules. It adds an
optional per-attempt observer. The existing direct invocation remains supported.

```powershell
$env:EVOLVER_GUI_BUILD = 'build-h1'  # replace with the active build
tools/regression/check.ps1 -Plan
tools/regression/check.ps1
tools/regression/check.ps1 -Base main -Profile Auto
tools/regression/check.ps1 -Profile Subsystem -Subsystem Editor
tools/regression/check.ps1 -Files gui/modelhistory.cpp -Routes workflow
tools/regression/check.ps1 -Issue FIX-099
tools/regression/check.ps1 -Profile Integration
```

`-Build` overrides the environment. `-Engine` defaults to `bin/evolver-engine.exe`.
`-Plan` lists the selection and exits without running checks. Use normal
PowerShell array syntax in the session. With `powershell -File` use a single
comma-separated argument for routes or subsystems. Use the merge base as
`-Base` when the target branch has advanced.

| Profile | Scope |
|---|---|
| Static | Ledger, assignment and route consistency, inventory and tracked diff whitespace. Check changed documentation links separately. |
| Smoke | startup-failure, state and shell. |
| Auto / Targeted | Changed paths against HEAD or Base including staged and untracked files. Direct verification source names, subsystem patterns and broader checks for shared headers or unknown files. Documentation only selects Static. |
| Subsystem | Targeted selection plus extended routes. An explicit subsystem also includes its extended checks. |
| Integration | Cross-feature selection plus Smoke. |
| Full | All current matrix names. Separate aliases, child and external harnesses stay in their owning gates. |
| Release | Fresh matrix, exits 2 after a clean matrix to indicate the independent R3 sign-off steps are pending. No resume. |

A scope supplied via `-Issue`, `-Routes` or `-Subsystem` replaces automatic
Git discovery. Combine it with `-Files` to include changed files as well.
Use [impact-map.json](impact-map.json) for ownership patterns and
[ownership.json](../development/ownership.json) for issue probes. Review
coverage warnings. An issue mapping is a starting probe, never its entire
acceptance test. Expected values and fixtures that a verifier names in a string
literal under planning/, reference/, research/ or packaging/ select the routes
that read them ([references.ps1](references.ps1)). Other files under
planning/gui/validation are generated evidence and select nothing, apart from
scripts and sources. A path that a verifier assembles from parts is not found.
The GUI wrapper does not run units, CLI smoke, numerical,
protocol, full scale partitions, packaging or installer checks. See
[workflow](../../planning/development/WORKFLOW.md) and directory guidance.

## Evidence and comparison

Each invocation reserves a new `build-regression/<run-id>/`. The ID prints
before launch. The directory holds the manifest, incremental attempts.jsonl,
raw output, runner summary and final report.json. Preserve the entire folder
when comparing. Only commit compact reviewed evidence under planning/gui/validation.
A fully reused run has no new raw output. Follow each record's Run field.

- `-Baseline <id>` uses an explicitly reviewed completed run. Never choose a
  baseline solely because it was last. Match fixture, kit, engine, environment
  and runner context. The GUI executable may change for comparison. A route
  whose reference data changed since the baseline runs without comparison. The
  wrapper rejects changed context and altered checks files. Previously timed
  routes start longest first within the existing scheduling rules. A comparison
  still executes every selected route. No automatic baseline promotion. A run
  that the runner marks MIXED is never stable and cannot be a baseline.
- `-Resume <id>` continues an interrupted original run once its processes have
  stopped. Repeat the same parameters and baseline. Only single-attempt clean
  results with matching checks digests and identical source, HEAD, selection,
  configuration, reference data and executable fingerprints are carried forward. Changed or
  absent evidence is rerun. Keep both directories. Resumed runs cannot serve
  as baselines. After a second interruption use a fresh run.
- `-Parallel 8 -Retry 0 -TimeoutMinutes 30` are the defaults. Use
  `-Parallel 4` on a PC with fewer than about 12 cores. Run a narrow
  diagnostic in isolation with `-Parallel 1`. Set a measured timeout for long
  routes. A passing retry is FLAKY. First failures remain in the journal.
  Each record names its attempt, that attempt's directory and its own digest.
  When every attempt failed, the report and a later comparison use the first.
- Each result records the raw verdict and a comparison. Matching failures use
  exact case-sensitive FAIL lines with multiplicity. A changed line, including
  a new timestamp or path, needs investigation. Delta.Added and Delta.Absent
  show differences. A smaller total check count is a coverage loss. A clean
  route after a failure is a fix candidate, subject to reviewing the assertions.
  Equal counts do not prove identical coverage. Without a comparable result,
  failures remain unclassified. A successful first run records PASS only.
- Failures, known failures, incomplete or flaky results, lost coverage and
  comparison errors exit nonzero. A green result covers only selected checks.
  Development fingerprints cannot prove the actual child runtime, display
  state, ignored external inputs or build provenance. Review those manually
  and follow architecture R1–R3 for release evidence.

## Test the tools

```powershell
powershell -NoProfile -File tools/regression/tests.ps1
powershell -NoProfile -File tools/regression/integration-tests.ps1
```

The second script compiles a stand-in using the pinned GCC and runs its two
parts side by side (about 45 s). Its failures and
partial runs are intentional fixtures. For runner edits also run both existing
fixture scripts under planning/gui/validation/tests with a new unique `-Work`
directory each time. Then validate the active GUI with real windows.
