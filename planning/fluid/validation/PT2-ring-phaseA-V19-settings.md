# PT2 ring Phase A — V19 deletion safeguard probe (frozen before execution)

V18's Bond0.3 result has Euler characteristic 2 instead of 0, plus an
unused fluid vertex. Its zero degenerate facets do not establish validity.
Neither force_deletion nor star_finagling was enabled. V18 is not accepted.

This is a diagnostic comparison from the same saved, separately settled
V18 Bo0/fill0.8 snapshot, not a fresh reference or a full sweep.

- Retain V18's h, trim/refine thresholds, averaging, relax procedure, ramps,
  step caps, 900-second process budget and every physical tolerance.
- Explicitly disable force_deletion and star_finagling.
- Before each short-edge deletion, require two incident facets and exactly
  two common endpoint neighbours, the vertex part of the mesh link condition.
  Let Evolver still refuse incompatible constraints. This additional filter
  is experimental; the full independent manifold audit remains mandatory.
- Immediately after each attempted deletion, assert Euler characteristic 0
  using fluid vertices with nonzero edge valence, fluid edges and facets.
  Flag mesh_budget on failure so the inherited relax cannot report acceptance.
  Do not repair or hide a topology failure.
- Record Euler characteristic before/after each maintenance phase and after
  each Bond ramp substep. This distinguishes collapse during evolution from
  topology changes during mesh operations.
- Begin with setbond(0.3) from V18 settle.dmp, independently of V18 bond.dmp.
  Do not infer a stable physical torus, accepted ranges, or Phase B/C approval.
