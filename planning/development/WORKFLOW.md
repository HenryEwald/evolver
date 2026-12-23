# Development sessions

Use this procedure for implementation and defect investigations in this checkout.
For read-only questions, inspect the relevant evidence directly. Use the directory
instructions for builds, numerical checks, real windows and documentation. The
PowerShell tools run at the repository root on Windows. On other platforms use
Git and the ledger directly and report any Windows-only checks left outstanding.

## Start

1. Run `tools/development/session-start.ps1`. Pass `-Issue FIX-099` or
   `-Subsystem History` when known. Use `-Base <commit>` for a committed series.
   Read the relevant ledger entries, decisions and current handoff. The helper
   shows the latest local closeout, which may belong to a different branch.
2. Identify existing edits and active owners before choosing a scope. Check the
   [remaining plan](REMAINING-ISSUES.md) and [GUI status](../gui/STATUS.md).
   The [architecture review](../gui/2026-12-13-architecture-review.md) owns its
   existing cards, including release receipts, test isolation and candidate
   certification. Route overlapping work to that owner. Preserve local edits.
3. Establish the actual base and build directory. Use a separate worktree and
   build cache for overlapping changes. Never relink a running test binary.
   Select the matching build via `-Build` or session variable
   `$env:EVOLVER_GUI_BUILD`. Rebuild affected targets before testing. An
   executable hash alone cannot prove the source was compiled.

## Fix one cause at a time

Capture the smallest failing input, expected behavior and source of that
expectation. Keep the original output. Add a permanent check that fails on
the old implementation where practical. For a manual reproduction record the
exact sequence and why automation is missing. Include at least one neighboring
behavior. Repeated unsuccessful changes trigger a fresh trace of the state
owner and a smaller reproduction before more edits. Keep unrelated cleanup
separate. Never relax tolerances or remove assertions just to pass.

## Choose and run checks

```powershell
tools/regression/check.ps1 -Plan
tools/regression/check.ps1 -Build build-h1 -Profile Auto
tools/regression/check.ps1 -Build build-h1 -Subsystem History -Profile Subsystem
tools/regression/check.ps1 -Build build-h1 -Issue FIX-099 -Baseline $reviewedRunId
```

Replace the example build with the current tree. See the
[runner reference](../../tools/regression/README.md) for scopes and evidence.
Inspect the selection, add routes and run any missing unit, CLI, protocol,
numerical, hardware or packaging gates separately. When other changes are
present, scope `-Files` to the actual task and record the exclusion. Use a
fresh run after changing test inputs. Investigate each new failure against a
matching base. A failure on both builds remains outstanding. Never auto-accept
a baseline or count an interrupted run as a pass.

## Issues

[fix-ledger.md](../gui/fix-ledger.md) remains authoritative for GUI defects.
Keep existing identifiers, date, reproduction and history. For new entries
use the ledger format plus these lines as applicable.

```text
- Class: application | numerical | data-integrity | performance | harness | stale-expectation | environment | intermittent | documentation | risk
- Origin: existing | feature | correction | recurrence | changed-requirement | unknown
- Status: Reproduced
- Evidence: base and candidate commits, relative compact evidence link, route and assertion
```

Choose one value per field. Use Reported, Reproduced, In progress, Implemented,
Verified and Closed in sequence when evidence permits. Blocked needs a dependency,
Duplicate needs its canonical ID, Invalid needs the expected behavior reference.
Record Reopened on recurrence using the original ID and preserve earlier evidence.
Verified needs a passing reproduction and neighboring checks. Closed also requires
integration on the target branch. Legacy fixed or implemented text is projected
conservatively as Implemented, never proof of integration. Keep partially fixed
issues open. Add the owner and closest routes to
[ownership.json](../../tools/development/ownership.json) for pending work.
Keep old QA and sweep records as evidence, link duplicate findings by ID.

## Close

Update the ledger entries actually affected, the relevant status or plan and
compact validation evidence. Keep raw results under the ignored build tree.
Run `tools/development/session-close.ps1 -Work '...' -Checks '...' -Next '...'`
with optional `-Issue FIX-099 -Run $runId`. It records a local handoff and checks
consistency. It never edits shared status or closes an issue automatically.
Move finished plans to their area's `archive/` as described in the
[planning rules](../README.md); `layout.ps1` checks names and locations at close.
For small documentation changes use `git diff --check` and verify paths instead.
Report changed behavior, validation scope, first failures, blockers and remaining
work. Keep the next step specific enough for a new session to reproduce.
