# PT2 ring Phase A — V23 saddle/refinement diagnostics (frozen before execution)

V22 found four negative normal-mode Hessian eigenvalues at Bo0/fill0.8,
including -0.0400331 and -0.0240917 (not just eigenvalues near 1e-6).
Follow up independently from its saved snapshot; these are not accepted rows.

- Saddle probe: g1 to initialize pressures, report/audit, saddle0.05 (a bounded
  step along the lowest negative mode), report/audit and dump. No relaxation
  or remeshing after the saddle step, so its effect can be isolated.
- Refinement probe: r, g10 to initialize pressures and partially settle the
  refined surface, report/audit, eigenprobe0 and ritz(-0.0025,6), report/audit
  and dump. The refined state is not claimed converged. Without a Hessian
  metric eigenvalue magnitudes depend on mesh density; compare signs only.
- Both retain the same geometry, constraints, volume target, numerical
  tolerances and 900-second process budget. No centroid pinning, symmetry
  conditions or per-sector volume constraints may be added to suppress a mode.
- A downhill admissible perturbation strengthens the finite-mesh saddle
  diagnosis. It still does not establish the physically correct final topology
  or an accepted 20–80% equilibrium range. Phase B/C remain gated.
