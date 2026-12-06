# Plan 2026-12-05 design mesh: Windows finalization

The pinned-kit close-out of the
[design mesh implementation plan](../../../fluid/2026-12-05-design-mesh-implementation-plan.md),
steps 1-6. It was run on 5 December 2026 on the Windows machine with the
pinned kit (TDM-GCC 10.3 for the engine and CLI; Qt 6.8.3 with MinGW-w64
13.1.0 for the GUI, GUI unit and MCP), on `claude/loving-goldberg-42vj92`.
The exact commands, counts, energies and hashes are in
[checks.txt](checks.txt). The R10 gates were written down before the
measurement in [r10-gates.txt](r10-gates.txt). The full-matrix summary is
[regressions.txt](regressions.txt).

## Summary

* **Merge.** `origin/main` is merged (no rebase). Main had already used
  D-255 and D-256 for other work, so this branch's fixed-field decision is
  renumbered **D-257** everywhere.
* **Windows reproduces step 6.** The spec/general pairs are bit-identical
  for 01, 04, 05x and 10 at every stage. In the tilted 09t case the seed is
  identical, and fixed-scale steps give identical energies. After optimizing
  steps the difference (9.35e-7) has the same size as the general form's own
  one-ulp sensitivity (3.0e-7 to 8.1e-7).
* **R10 (template 15).** A D-205 hand reference at fill 0.8, Bo 0.3 shows
  that the ring seed (W4) has no valid state there, on the hand model or the
  template. Its window crossings collapse, and with more relaxation it falls
  toward the two-window state. The valid state is W2 at E 5.4202, which
  reproduces the accepted D-205 row (5.42001). So neither 5.639 nor 5.574
  is an equilibrium of the ring. The cause is the seed choice for that fill,
  not the relax schedule. The waist sliver ring forms in gomesh's
  `fluid_relax(600)`, not in the seed or in `fluid_setfill`. The schedule,
  zerovanegen.cpp and template 15 are unchanged. The fixes (a W2 seed at
  high fill, effective averaging) are deferred, with the reason recorded in
  the plan.
* **R4** is deferred, with the reason recorded in the plan.
* **Pinned bytes.** Templates 01-13 are refreshed from the real generator.
  The only changes are D-257's quantity blocks and method lists, and the
  step-4 lens seed in 10. Mesh bytes, design JSON, target volumes and author
  ids are kept. On the same mesh, the old general files and the refreshed
  files give bit-identical `fluid_solve` results. The generatorGradient pins
  and SI fixtures are updated. The SI change is D-257 blocks only, checked
  against a pre-step-6 build. Unit: 333 suites, 11374 passed, 0 failed.
* **Routes, regression matrix, bin/ and installer.** See checks.txt.
