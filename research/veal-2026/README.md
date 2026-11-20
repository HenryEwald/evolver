# Veal 2026 replication

D.-T. Veal Jr., *Gravity Gradient Effects on Propellant Control in Large
Orbiting Tanks*, MS thesis, Purdue University, May 2026.

The supplied PDF is stored locally at `source/REV-Don-Terry_Veal_Thesis.pdf`.
It is ignored and must never be committed. Its verified SHA-256 is
`358685ee5f87ab82e598fe98bef4cdb18732d7cbe34177bfe09226406947486c`, also recorded
in the manifest. Published values are references, not measured results.

Task 46 now has the three preliminary spheres, `capsule-R4.5.fe`, and simple,
full and asymmetric horizontal vane drafts. The new models pass MCP generation,
disposable validation, live Apply and fresh CLI loading. Undimensioned geometry
and seed choices are explicit hypotheses in A-06–A-14; A-15 clarifies that the
earlier capsule seed does not establish a 0.5 liquid fill. See
[VANES.md](designs/VANES.md) and the committed authoring recipes. Loading does
not establish convergence, critical fill or replication. The earlier capability
limitation D-05 is resolved by the separate D-225 product work. Checkpoint C
was approved on 2026-10-23; checkpoint D is not approved. MATLAB MCP was
verified in an earlier session; check its availability again before a MATLAB
card. Task 76 has evaluated Chapter 2 and Appendix A.5 results: R2.1 and
RA.5 match their existing gates; R2.2 retains a discrepancy for the rounded
Earth orbital rates. See [the MATLAB evidence](reports/task76-matlab.json).
The eight orbital-rate cross-checks agree at the MCP tool's ten-digit output
precision; full-precision agreement and digitized figure agreement are not claimed.

Convergence qualification update (2026-10-27, D-09): H1 fill 0.451 passed the
implemented single-step test while its energy still chattered; do not use
that run as a qualified scientific reference. The [transcript audit](reports/R3.1-convergence-diagnosis-20261027.md)
covers all 20 stored primary probes and all 8 earlier certified small-sphere
observations. The latter show no large dip chatter in the audited tails;
their original single-step meaning is preserved, without equilibrium or
window certification. The F1 product prerequisites and release checks are
complete. The approved scientific attempt stopped at the known-case pair:
MCP refused truncated terminal states, and the recorded windows also exceeded
the energy limit at the step cap;
see [the F1 attempt](reports/R3.1-fixed-scale-window-attempt-20261028.json).
No additional recipe, retry or target match is authorized by that attempt.

Task 47 is incomplete. The original two published-variant probes exhausted their
convergence budget and remain ineligible for CLI replay. Later 0.1 m endpoint
pairs with both published and hydrostatic coefficients at one and two refinements
pass the unchanged convergence and volume checks and fresh CLI replay; see the
[verified partial observations](reports/R3.1-certified-probes.json). The remaining
matrix and required captures are still pending; no target match is claimed.
The 4.5 m published case failed at the original 10,000-step final cap and at a
bounded 30,000-step retry. The retry also failed its volume gate at one endpoint;
see the [first large-case failure](reports/R3.1-large-first-failure.json) and
[retry diagnostics](reports/R3.1-large-cap30000-failure.json). Neither failed
pair is eligible for replay or scientific comparison. The next step is to inspect
the solver transcript and constraint/mesh diagnostics before choosing a bounded
corrective schedule, with all numerical gates retained.
The MCP viewport capture interface is now implemented and natively validated
in commit `9de9f406`; actual campaign captures still require a consented GUI.
See the
[gate record](reports/R3.1-start-blocker.md). The partial result contains no
qualified numerical metrics or figures, and its evaluated status is
`needs_review`. Remaining Chapter 3 cases have not run; tolerances are unchanged.

The [warmup amendment](data/inputs/R3.1-warmup-20261024.json) increased only
pre-refinement iterations to 10,000. Both endpoints again exhausted the final
2,000-step certification loop at the unchanged `1e-10` limit. Their
[failure diagnostics](reports/R3.1-warmup-diagnostics.json) preserve full engine
values and hashes; neither run qualifies for CLI replay or scientific comparison.
The separate D-227 product prerequisite (`8a60b4ed`) supplies an optional final
convergence-loop limit. The [certification amendment](data/inputs/R3.1-certification-20261024.json)
uses that limit with the original warmup and unchanged numerical tolerances.

- Chapter 2 and Appendix A.5: MATLAB orbital rates, gravity-gradient
  acceleration, pressure, Bond number and barbell tension; cross-check
  orbital rates with Evolver's `acceleration_compute`.
- Chapter 3: Evolver sphere and capsule gas-body models, gravity-gradient
  energy, critical fill and topology, moments, perturbations, CM offsets
  and vane reconstructions. Run every Chapter 3 target with both
  `published` and `hydrostatic` coefficients; use radial tidal terms for
  replication. Report both variants and resolve discrepancy D-01 with G-GG2.
- Chapter 4: MATLAB Jaekle static vane models, both area conventions,
  table metrics, temperature sensitivity and choking limits. Trace the
  published curves and obtain user approval of every trace overlay.
- Chapter 5: MATLAB steady ODE and Lax-Wendroff transient models, corrected
  gravity-gradient sign, LOX/CH4 and Earth/Moon/Mars comparisons.
- Appendices A.6-A.8: MATLAB surface-tension sensitivity and 9 m tank
  choking profiles (targets RA.6 and RA.7).

Campaign order, after the implementation prerequisites:

1. Task 46: vane reconstruction spike and approved designs.
2. Task 47: Chapter 3 Evolver runs, both coefficients, physics gates and
   fresh CLI replay for every reported engine run.
3. Task 48: MATLAB Chapters 2 and 4 and Appendix A.5.
4. Task 49: MATLAB Chapter 5.
5. Task 50: MATLAB Appendices A.6-A.8, evaluate targets, assemble the
   replication report and stop for user checkpoint approval.

Use the [execution task cards](../../planning/agent/2026-10-20-mcp-research-tasks.md)
for the exact campaign scope. Fix unspecified gate tolerances at the first
run and record the reason. Never widen them silently. Keep assumptions and
discrepancies explicit; no reference target constitutes a measured result.

The manifest keeps a primary `gate.kind` and, for matrix rows requiring
more than one gate, an `additional` list of gate objects. Every listed gate
is required. `gate.criteria` preserves the complete published gate wording,
including strict inequalities and normalization. R4.1 has two tolerances,
stored by metric in `gate.tolerance`; all other stated numeric tolerances
are scalars. Gate evaluation must handle these forms before campaign use.
