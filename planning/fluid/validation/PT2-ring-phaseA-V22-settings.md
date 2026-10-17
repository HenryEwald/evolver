# PT2 ring Phase A — V22 pressure initialization (frozen before execution)

V21 exited ERROR1606 on its first eigenprobe: reloading the dump leaves
pressures invalid. No eigenvalue or stability result was produced.

Repeat V21 from the same V18 settled snapshot, with one explicit g step
before the probes, as required by that engine diagnostic. Report before
the step, after it, and after the probes so its effect is reviewable.
This is a changed diagnostic schedule, hence V22 rather than a silent retry.
All probe shifts, hessian_normal, tolerances and the 900-second budget remain
unchanged. Retain V21's failure; do not infer physical stability from inertia
alone. No Phase B/C approval or production model change.
