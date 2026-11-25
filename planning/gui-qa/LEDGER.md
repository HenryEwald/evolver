# GUI quality campaign: ledger

The durable record of the campaign. Sessions append to it and correct it;
they never delete history. Keep rows short and link evidence by path.

## Environment

Exact commands, toolchain paths and durations that a cold session needs.

| Item | Value |
|---|---|
| Engine build | (not yet recorded) |
| GUI build | (not yet recorded) |
| Unit tests | (not yet recorded) |
| Full regression batch | (not yet recorded) |
| Exploration harness | (not yet written) |

## Decisions

Choices a session made that the charter leaves open, with the reason.

| Session | Decision | Reason |
|---|---|---|

## Scenario matrix

One row per scenario or pairwise combination. Result is PASS, FAIL (defect
id), BLOCKED (reason) or TODO. "Sweep" is the sweep or session of the last
result.

| ID | Area | Scenario | Dimensions | Check (route or test) | Result | Sweep |
|---|---|---|---|---|---|---|

## Defects

| ID | Sev | Title | Found (session) | Status | Check | Fix commit |
|---|---|---|---|---|---|---|

## Sweeps

| Sweep | Session | Date | Unit tests | Regressions | Harness | Visual review | New S1-S3 |
|---|---|---|---|---|---|---|---|

## Session log

One line per session: what it did, in a sentence or two.

| Session | Date | Summary |
|---|---|---|
| 0 | (setup) | Campaign seeded. |
