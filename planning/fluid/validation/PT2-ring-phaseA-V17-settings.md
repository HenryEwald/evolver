# PT2 ring Phase A -- V17 settings (frozen before execution)

V16 settings and tolerances remain the baseline, except these schedule changes:
- Carry containment constraint 1 on all fluid edges and facets, preserving
  equal edge/facet memberships. V16 V3/u3 did nothing because global containment
  was carried only by vertices. Audited addition enables V safely: zero bad,
  missing, degenerate, orientation/sector violations; edge spread 8.329 ->4.964,
  area spread 31.706 ->8.297. V alone moves volume by 2.218e-5; subsequent g
  restores it, and final volume acceptance remains 1e-7.
- V after each fill/Bond ramp substep; V3/u3 after fill and setbond; V3 after
  each preparation refinement; no averaging during final relax.
- Conjugate gradients on in gomesh, to address V16 fill .8 reaching cap600
  with normalized change7.048e-7. Preparation relax cap600 (was400).
- Same 4096 facets, final cap600, energy threshold1e-7, all physical/audit,
  reference/mesh and time bounds unchanged. Preserve V16 failures separately.
- Remaining procedures and source geometry unchanged. No GUI/src/bridge changes.

Frozen V17 model SHA256: 7d4ef54e30f8114db8e7660420c7e93120c32a1e9e3f6dd29be7c081e1fb27d2

Reporting revision V17a (solver schedule/tolerances unchanged): exact zero
area reached in Bo0.3 fill.8 outflow, causing ERROR1258 in the original audit.
Guard division by zero in both mesh ratios, using 1e300 as the infinity
sentinel. Keep degenerate counts and all original failed histories. Move COUNTS
from report to sectorcheck to preserve the report CSV columns. Fresh probes
and retries override only these reporting procedures in saved snapshots.
