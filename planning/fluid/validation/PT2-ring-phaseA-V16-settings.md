# PT2 ring Phase A -- V16 settings (frozen before first relaxation)

Source geometry: Adobe Scan Oct 11, 2026.pdf p.1 states topmost 30% of
vent dome. UVH=0.7*BB=0.35; HC+UVH=0.95. PDF remains outside the repo.

- Model: `fe/vanetank-zero-thickness.fe`; old hand models unchanged.
- Constraint projection: default 1e-12; volume target_tolerance=1e-7,
  volgrads_every on (prior projection evidence D-195).
- Relaxation: 10-step blocks, u every 20 steps, stop when
  abs(Enew-Eold)/(1+abs(Enew)) < 1e-7; cap 600 (gomesh final cap 400).
- Preparation: g20;r;g20;u;r;g20;u;r;g30;u;relax(400), 4096 facets.
- No averaging in the solve schedule. Separate V3/u3 audit only.
- Fill/Bond ramps: ten substeps, g10/u for fill, g20/u for Bond.
- Sweeps: 0.80 to 0.20 in 0.05 steps, Bo0 and Bo0.3 (+y), fresh sessions.
- KICK=1, axial directions only. Pushed explorations start independently
  from each saved continuation equilibrium at fills 0.8 and 0.5.
- Per-process time budget 900s, enforced externally; cap/timeout fails.
- Proposed acceptance: all rows converged before cap; relative volume error
  <=1e-7; violations below -1e-8 zero; unassigned vertices zero; facet area
  <=1e-12 zero; edge spread <=10; facet-area spread <=100; Bo0 liquid |x|,|y|
  <1e-3 RD; Bo0.3 gas y>0, liquid y<0; area >= analytic free-sphere area
  (allow 0.2% discretization as the existing sphere gate); mesh energy change
  <=0.5%, centroid coordinate change <=0.01 RD.
- Centroid convergence is an absolute change in RD (relative change near z=0
  is undefined and will be recorded that way). Also report relative change
  wherever the denominator is nonzero.
- Every result remains unaccepted pending user review. No Phase B/C.
- GUI orientation capture NOT RUN: user explicitly restricted this phase to CLI.

Frozen V16 model SHA256: ca6b3cf6a3b7606502ba572f4cae63be4760867372b195e42efe1c13c020ad8f
