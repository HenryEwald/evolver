# PT2 ring Phase A — V18 settings (frozen before execution)

V17 remains a failed, unaccepted reference. This CLI-only experiment addresses
its collapsing edges and skinny facets using the manual's constraint-aware
edge deletion, long-edge refinement, equiangulation and vertex averaging.
The existing hand files and all physical tolerances remain unchanged.

- Start from the current `fe/vanetank-zero-thickness.fe`, including its
  display-only patch declarations. Override procedures in the command file.
- Set target_tolerance=1e-7 and volgrads_every on. Keep constraint_tolerance
  at its default 1e-12 and all V16 acceptance bounds unchanged.
- Reference equilateral edge length h=sqrt(4*total_area/(sqrt(3)*4096)).
  Each maintenance pass deletes nonfixed edges shorter than 0.35h, runs u3,
  refines nonfixed edges longer than 1.8h, runs u3, then V once. No forced
  deletion, constraint removal, topology change or numerical tolerance change.
  Refuse further refinement at 40000 facets (a failed budget).
- Maintain before each 20-step relaxation interval only when edge spread>8,
  area spread>80, or a degenerate facet exists. These are intervention
  thresholds, not relaxed acceptance bounds (10/100/zero).
- Measure the energy change over each following g10 block. Stop only below
  1e-7 with no maintenance in the last two blocks, and with the original
  mesh-quality bounds satisfied. Cap remains 600 counted gradient steps.
- Preparation retains the V17 global refinements and conjugate gradients;
  replace only relax. Bond/fill ramps retain their V17 definitions.
- First probes: fresh Bo0 fill0.8 preparation, then Bo0.3 fill0.8 from its
  saved preparation. Do not run the full sweeps until these pass.
- Fixed external time budget: 900 seconds per process. Raw logs and dumps
  in `.sdd/tank/phaseA-v18/`; compact evidence here. No Phase B/C approval.

Independent snapshot checks must establish orientation, closed genus-one
topology, inherited sector/seam memberships, and no vane crossings after
deletion/refinement. A successful energy stop alone is insufficient.
