# Veal 2026 replication

D.-T. Veal Jr., *Gravity Gradient Effects on Propellant Control in Large
Orbiting Tanks*, MS thesis, Purdue University, May 2026.

Place the PDF locally at `source/REV-Don-Terry_Veal_Thesis.pdf`. It is ignored
and must never be committed. The manifest's source SHA-256 stays null until
the actual PDF is supplied and hashed. Published values in `research.json`
are reference targets; all target results are initially absent.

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
