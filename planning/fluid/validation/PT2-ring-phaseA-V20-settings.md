# PT2 ring Phase A — V20 early-maintenance diagnostic (frozen before execution)

V19 retains Euler0 during maintenance so far, but its post-ramp mesh still
collapses. Test whether intervening during the ramp prevents this damage.

- Independently reload the same V18 settled Bo0/fill0.8 snapshot.
- Use V19's link-filtered deletion, Euler trace and V18 relaxation/thresholds.
- Only change the ten Bond substeps: replace g20/u/V by g10, meshmaint,
  g10/u/V. Check Euler after each substep and stop the ramp on failure.
- Preserve every numerical tolerance, 600 final-step cap, 40000-facet
  refinement cutoff and 900-second process budget.
- Diagnostic only: no fresh preparation, full sweep, topology acceptance,
  stable equilibrium range or Phase B/C approval is implied.
