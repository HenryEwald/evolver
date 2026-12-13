# Follow-up proposals

Review these against the [architecture cards](2026-12-11-architecture-review.md)
and [accepted decisions](DECISIONS.md) before starting. Assign a new decision
number only after checking the merged branch for the highest ID and collisions.

- Expand the route table to another batch of standard delayed callbacks after
  checking their startup, model, focus, timer and engine replacement needs.
  Keep pre-application options, aliases and external harnesses explicit.
- Compare effective compiler options before sharing compiled objects. Review
  Qt resources, AUTOMOC and cJSON limits for each consuming target.
- Reconcile the [local December sweep](validation/control-sweep/checks.txt)
  with the merged ledger. The original stub visited 89, skipped 32 and
  flagged 38. Unsupported, reproduced and fixed counts for that exact run
  are unknown. Later local checks reported FIX-040 through FIX-043 reproduced
  and fixed. Do not subtract these from the original flags without matching
  the controls. For each candidate record the control, fixture and repeatable
  steps, then record the failing test separately from the fix and rerun.
  Keep raw captures under the build directory. Deterministic gates use the
  stub and local fixtures without an external model.

## Next ten cards

Append one row per completed card to [cards.csv](validation/architecture-g/cards.csv).
Count distinct files changed solely or partly for registration, including
build, CLI, runner and matrix. Time from the first edit through the first
completed run of the owner unit and nearest real route, including build time.
Record pass only if both passed on that first attempt. Preserve failures
even when a retry succeeds. Run
`planning/gui/validation/architecture-g/metrics.ps1` to report medians and
first-attempt reliability. Compare only runs retaining the same coverage.
