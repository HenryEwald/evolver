# PT2 ring Phase A — V24 feasible transverse perturbations

Frozen before execution. V23 saddle took no downhill step (reported step0);
the refined Ritz iteration reached its 1000-iteration limit. Neither proves
physical instability. Inspect an explicit admissible deformation instead.

Independently reload V22's Bo0/fill0.8 snapshot for each delta in
{-0.02,-0.01,0.01,0.02}. Replace y by y+delta*y^2 on nonfixed fluid vertices.
This field vanishes on yzero and keeps xzero unchanged. Let normal Evolver
projection enforce the carried window and containment constraints; audit
afterward. No gradient steps or remeshing, so a relaxation step cannot hide
the deformation's energy change. Recalc and record both area and energy.

The original physical volume residual bound 1e-7, constraint bound1e-8 and
mesh bounds10/100 still apply. A lower area counts as a feasible downhill
example only if every bound and the independent topology audit pass.
No lower area implies no conclusion about other modes. Fixed 900-second
budget per process. No production model change or Phase B/C approval.
