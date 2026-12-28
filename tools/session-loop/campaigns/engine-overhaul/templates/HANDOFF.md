<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 120 lines: it is loaded into the next
session's context. Put history in LEDGER.md, the validation folder and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
None yet. The relay was seeded by `tools/session-loop/setup-engine-overhaul.ps1`.

## Where things stand
- New branch `claude/engine-overhaul`; no engine change made yet.
- Last finished task: none. Step in progress: none. Uncommitted work: none.

## Next
1. Task 1: confirm the branch, build and freeze the baseline engine, run all
   engine checks, check the plan's anchors.
2. Task 2: phase timer.
3. Task 3: benchmark set.

## Needs the user
- Nothing yet.

## Facts the next session needs
- TDM-GCC 10.3 is in `C:/Users/Henry/TDM-GCC-64/bin`. Neither flex nor bison is
  installed on Windows or in WSL.
- Python is `py -3`. A bare `python -` with a heredoc hangs.
- `gprof` hangs at exit on MinGW. Profile with `EVOLVER_PERF` (Task 2) or in
  WSL.
- `gap_constant := 0` alone leaves the gap energy on. `k 0` turns it off (see
  the header of the p5 plug file).

## Warnings
- The user may be at the desktop: no visible windows, no cursor movement.
- Another relay or the user may be using the CPU. Check before timing runs.
