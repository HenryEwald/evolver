# PT2 ring Phase A — V21 stability diagnostic (frozen before execution)

V19/V20 preserve Euler0 but fail Bond0.3 mesh quality and convergence.
Before more remeshing experiments, inspect the separately settled V18
Bo0/fill0.8 torus using the book's chapter14 stability procedure.

- Reload V18 settle.dmp; no coordinate, energy, volume, target or constraint
  changes. Retain all tolerances. Print the ordinary report/audit first/last.
- Enable hessian_normal to remove tangential mesh-motion modes; do not
  enable hessian_normal_one (there are no triple junctions).
- eigenprobe at -1e-6, 0 and +1e-6, then ritz(-0.01,6). Report eigenvalues
  and inertia counts as a finite-mesh diagnostic, not a stability proof.
- Negative eigenvalues on a partly converged constrained mesh are not by
  themselves evidence of a physical instability. Inspect their magnitude,
  sensitivity and a downhill deformation before drawing that conclusion.
- Fixed 900-second external budget; no full sweeps or Phase B/C approval.
