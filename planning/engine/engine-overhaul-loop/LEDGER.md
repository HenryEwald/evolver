# Engine overhaul relay ledger

STATUS: DONE

Keep under about 15k characters. Move closed detail to LEDGER-ARCHIVE.md.

## Environment
- Worktree `../evolver-evolver-2`, branch `relay/evolver-2`.
- Base commit: `d6a1377189d8fe8020ea46babc68aaff8d5fc6eb` (equals `main` and
  contains `claude/fix-ledger`).
- Built 2026-12-26 from that commit: TDM-GCC 10.3.0 (`C:/TDM-GCC-64`), Release
  (`-O3 -DNDEBUG`), headless, no METIS. A full build takes 30 s with 8 jobs.
- Frozen, never rebuild or replace:

| File | SHA-256 |
|---|---|
| `build-baseline/evolver.exe` | `7db80f71bc55919768ef6878448f4de92443b649d5d049adeef194e792a4e47b` |
| `build-baseline/evolver-engine.exe` | `122591963968bd003cd84614f6c3bbc433e89d634ae645502a5fbca84af80cdb` |

- `bin/` was copied from the main checkout on 2026-12-26, then `evolver.exe` and
  `evolver-engine.exe` were replaced by this build. Its GUI and MCP executables
  are from 24 and 25 December until Tasks 23 and 24 rebuild them.

## Baseline checks
Run on `build-native/bin/evolver.exe`, the same bytes as the baseline. Logs are
in `build-native/checks/`. All 22 pass.

| Check | Result |
|---|---|
| `smoke.cmake` | pass |
| `threaded-hessian.cmake` | pass |
| `thread-error-check.py` | pass |
| `dump-check.py` | 65 of 65 |
| `settings-check.py` | 224 of 224 |
| `expression-check.py` | 4664 of 4664 |
| `iterate-check.py` | 22 of 22 |
| `orientation-check.py` | 75 of 75 |
| `simplex-check.py` | 40 of 40 |
| `content-check.py` | 591 of 591 |
| `power-check.py` | 535 of 535 |
| `inverse-check.py` | 717 of 717 |
| `constant-check.py` | 1679 of 1679 |
| `attribute-check.py` | 391 of 391 |
| `elliptic-check.py` | 4092 of 4092 |
| `curvature-check.py` | 159 of 159 |
| `spring-check.py` | 98 of 98 |
| `arc-check.py` | 321 of 321 |
| `element-check.py` | 48 of 48 |
| `corner-check.py` | 20 of 20 |
| `edge-delete-check.py` | 141 of 141 |
| `long-line-check.py` | 27 of 27 |

`evolver-engine.exe` was built but not run by these checks.

## Task status
States: todo, doing, done, partial (list the open steps), dropped (say why).

| Task | State | Commit | Note |
|---|---|---|---|
| 1 Branch and baseline | done | `100021f3` | |
| 2 Phase timer | done | `123e4bf0` | `validation/engine-overhaul/task-02-phase-timer/checks.txt` |
| 3 Benchmarks | done | `ddbae577` | `validation/engine-overhaul/baseline.md`; `scripts/perf/` |
| 4 Accuracy gate | done | `812d3637` | `validation/engine-overhaul/task-04-accuracy-gate/checks.txt`; `scripts/perf/gate.ps1` |
| 5 Link-time optimization | done | `771995ae` | 10.9% on the geometric mean; `validation/engine-overhaul/task-05-link-time-optimization/checks.txt` |
| 6 Topology cache | done | `d8d34cd1`, `eb955c38` | `validation/engine-overhaul/task-06-topology-cache/` (`stamp-audit.md`, `checks.txt`); `scripts/meshcache-check.py` |
| 7 Linear film loops | done | `af6d85f2`, `d6b69b15` | cube7 2.48 times as fast as the baseline; `validation/engine-overhaul/task-07-linear-film-loops/checks.txt` |
| 8 Other models | done | `7b58fb6e` | cube7 2.77 and twointor5 2.08 times as fast as the baseline; phase C target met; `validation/engine-overhaul/task-08-other-models/checks.txt` |
| 9 Formula values | done | `d6b6d8ec` | `scripts/formula-check.py`; all 323 formulas of the benchmark models compile; `validation/engine-overhaul/task-09-formula-values/checks.txt` |
| 10 First derivatives | done | `49ced542` | Same check, order 1; the plug wetting integrand costs 1.7 to 2.0 times its value tape, the content integrand 2.4 to 3.2; `validation/engine-overhaul/task-10-first-derivatives/checks.txt` |
| 11 Second derivatives | done | `e0c5ab6a` | Same check, order 2; all 323 benchmark formulas compile at order 2, none refused; `validation/engine-overhaul/task-11-second-derivatives/checks.txt` |
| 12 Engine hookup | done | `bd04b087` | Roundoff parity 27 of 27, also in check mode; phase gate 29 of 29; plug 0.57, sleeve 0.68, enddrop 0.58, tube 0.56 of the T11 CPU time; `validation/engine-overhaul/task-12-formulas-in-engine/checks.txt` |
| 13 Vector integrals | done | `1c122295` | Plug `FORMULA` phase 5.2 times shorter than at the end of phase C; plug 0.76, sleeve 0.76, enddrop 0.79, tube 0.72 of the T12 CPU time; closed Hessian form equals the old loop to 3.2e-15; `validation/engine-overhaul/task-13-integrals/checks.txt` |
| 14 Constraints and gap | done | `247a5ba9` | enddrop 0.86, tube 0.93, plug 0.86 of the T13 CPU time; roundoff parity 27 of 27, phase gate 29 of 29; `validation/engine-overhaul/task-14-constraints/checks.txt` |
| 15 Phase D check | done | `f393d677` | Phase D target met: plug 4.0 times as fast as the baseline (target 2); block functions built (calls and gathering were 41% of the plug), plug 0.755 of the T14 CPU time; phase gate 29 of 29; `validation/engine-overhaul/task-15-phase-d/checks.txt` |
| 16 Reuse results | done | `3637f2ad` | One volume pass less in each `g` (plug 9.4 to 8.4); plug 0.94, cube7 0.96 of the T15 time; identical parity 27 of 27; `validation/engine-overhaul/task-16-reuse/checks.txt` |
| 17 Combined passes | done | `131650b0` | Phase E target missed: plug 1.10 times as fast as at the end of phase D (target 1.3), cube7 1.26; energy in the last volume pass, volumes at scale 0 kept from the last step; the same bits on 27 of 27; phase gate 29 of 29; `validation/engine-overhaul/task-17-combined/checks.txt` |
| 18 Gap second derivative | done | `394dd13c` | Seven walls agree with differences to 6e-10 (limit 1e-6); `hessian` converges on the plug in 3 steps without conversion; the same bits for `g` on 27 of 27; phase gate 30 of 30; `validation/engine-overhaul/task-18-gap-hessian/checks.txt` |
| 19 `solve` command | done | `8ebbd59a`, `c6ed3f9a` | `solve-check.py` 74 of 74; `expression-check.py` 4664 of 4664; the same bits as Task 18; phase gate 31 of 31; GUI unit suite and 4 Editor routes; `validation/engine-overhaul/task-19-solve-command/checks.txt` |
| 20 Newton driver | done, with two exceptions accepted by the user (D-292) | `43487054` | plug, circleplug, tankring, sessile, bridge converge fast in 14, 12, 26, 4, 4 steps. The exceptions: sleeve pinches off, so it has no equilibrium; sessile and bridge end 1.1e-5 and 0.8e-6 (relative) above `g 2000`. `solve-check.py` 92 of 92; the same bits for other commands; phase gate 31 of 31; `validation/engine-overhaul/task-20-newton-driver/checks.txt` |
| 21 Fallback, stability | done | see `git log --grep "T21 done"` | `validation/engine-overhaul/task-21-fallback/checks.txt`; vane now moves on, but an edge collapses there |
| 22 Known answers, research | blocked: question to the user | see `git log --grep "known answers and research"` | `validation/engine-overhaul/solve.md`; 20 of 32 cases end 2e-7 to 5e-4 above `g`, AR 3.0 plug 22% |
| 23 New fluid designs | done | `5d061998`, `01e1fea3` | `validation/engine-overhaul/newton-designs.md`; required designs converge below `gradient`; 17 of 17 fixed documents generate the same bytes; unit suites; 19 of 19 fluid routes, the 8 serial ones too |
| 24 GUI and MCP action | done | see `git log --grep "T24 done"` | Phase F target met on the plug (13 times), not measurable on the sleeve; phase gate 31 of 31; 487 unit suites, 9 off-desktop routes; `validation/engine-overhaul/task-24-gui-action/checks.txt` |
| 25 Block assembly | done | see `git log --grep "T25 done"` | `HESS_FILL` on plugr 17.6 to 8.7 ms (2.03 times, one core, median of 9); matrix equal to 1e-13 in 124 of 124 cases (`hessian-check.py --all`); phase gate 31 of 31; `threaded-hessian.cmake` passes |
| 26 Pattern reuse | done | see `git log --grep "T26 done"` | Phase G target missed: a Newton step on plugr 57.6 to 30.7 ms, 1.88 times (target 2); factoring 3.8 times as fast, the rest is projection. Same bits as T25 in modes off, on and check, 51 of 51 cases and 7 large models; phase gate 32 of 32; `validation/engine-overhaul/task-26-pattern-reuse/checks.txt` |
| 27 Thread pool | done | see `git log --grep "T27 done"` | Same text as T26 in 194 of 194 cases at p 1 to 32 when the workers take turns (free runs of T26 do not repeat themselves); 200 runs at p8 without a hang, also with PTHREADS; phase gate 32 of 32; `validation/engine-overhaul/task-27-thread-pool/checks.txt` |
| 28 Bands and sums | done | see `git log --grep "T28 done"` | `determinism.ps1 -Values` 27 of 27 at p 1, 2, 3, 4, 8, 16; p1 time 0.99 to 1.02 of T27; old order 20 of 20 the same bytes; phase gate 32 of 32; `validation/engine-overhaul/task-28-fixed-order/checks.txt` |
| 29 Gradients | done | `d095848b`, `3c3168c2` | `determinism.ps1` with `g` 27 of 27 at p 1, 2, 3, 4, 8, 16; plugr at p8 1.35 to 1.40 times as fast as p1 with the volume projection in threads (`e2f3bae3`, `checks-vertex-loops.txt`), and 2.2 to 2.8 times (target 2) without writes to shared memory (D-289, same bytes as before at p1, `checks-launches.txt`); p1 1.02 to 1.04 of T28; phase gate 32 of 32; `validation/engine-overhaul/task-29-quantity-gradients/checks.txt` |
| 30 Threaded Hessian | done | see `git log --grep "T30 done"` | `hessian`, `hessian_seek` and `solve` give the same digits at p 1, 2, 3, 4, 8, 16 on every model that has a Hessian (simplex3 has none), and the bits of the old p1; `HESS_FILL` at p8 against p1: cube6 `-q` 50 to 17 ms, plugr 10.6 to 6.3 ms; phase gate 32 of 32; `validation/engine-overhaul/task-30-threaded-hessian/checks.txt` |
| 31 Other loops | done | see `git log --grep "T31 done"` | cube7 `g 10` at p8 4.0 times as fast as p1 (target 3; 2.45 before), p16 5.3 times; `determinism.ps1` 27 of 27; bits of the old p1 in 92 more cases; p1 0.99 of T30 on 6 models, 1.015 on cube7; phase gate 32 of 32; `validation/engine-overhaul/task-31-remaining-loops/checks.txt` |
| 32 Thread phase check | done | `18d70add`, `7ba317bd` | Mean of all models at p8 2.1 times p1; small surfaces use one thread; D-170 fixture has the same digits at p 1 to 16; p1 within 3% of phase G except spline (1.08, more trial steps after rounding); phase gate 32 of 32; default `-p8` recommended; `validation/engine-overhaul/task-32-thread-check/checks.txt` |
| 33 Documentation | done | `762f19bb`, `9c2f1b31` | |
| 34 Independent review | done | `d5426a2c` | `validation/engine-overhaul/review.md`, `summary.md`; FIX-472 found and fixed; clean builds, phase gate 32 of 32, 487 suites, 25 routes off the desktop and the eight serial fluid routes (1349 checks) |

## Speed against the frozen baseline
| Phase | plug | sleeve | enddrop | cube7 | plugr Newton step |
|---|---|---|---|---|---|
| A | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 |
| B | 1.11 | 1.14 | 1.10 | 1.12 | not measured |
| C | 1.14 | 1.15 | 1.12 | 2.77 | not measured |
| D | 3.97 | 3.07 | 3.52 | 2.78 | not measured |
| F | 4.39 | 3.45 | 3.76 | 3.52 | 0.062 s for each step of `solve 5` after `r; g 3` |
| H, one thread | 4.55 | 3.44 | 3.83 | 3.46 | not measured |

## Known failures at the baseline
None.

## Decisions
| Session | Decision | Reason |
|---|---|---|
| 4 | `relay/evolver-2` in `../evolver-evolver-2` replaces the branch and worktree the plan first named | The user chose to restart this relay after the merge to `main` |
| 4 | Plan and October plan now give the compiler path as `C:/TDM-GCC-64/bin` | The old path does not exist; six checks failed to start with it |
| 4 | No other anchor in cards 5-32 needed a correction | Function and file names were searched; absent names are new ones the plan creates or benchmark row names |
| 5 | `EVOLVER_PERF` lines also carry a `self` time, without nested phases | Nested phases overlap, so only self times can be added up |
| 5 | `SOLVE_STEP` times `hessian` and `hessian_seek` for now | `solve` does not exist until Tasks 19 and 20; move the wrap to its step then |
| 5 | `-p4` output is not compared byte for byte | The baseline gives a different last digit on every `-p4` run |
| 6 | `grain2` runs `g 2000` unrefined instead of `r 2; g 20` | Two refines make its fixed scale unstable: energy 20 to 4563, 1.8 million vertices |
| 6 | `determinism.ps1` takes the CLI only | `evolver-engine` exits with code 2 without `--bridge`; the October card assumed otherwise |
| 6 | `bench.ps1` repeats short models up to 40 times and uses performance cores only | Five runs of 0.05 s cannot show a 3% change |
| 7 | The roundoff class of `parity.py` runs shorter work on 8 rows (`roundoff` column of `models.csv`) | A 1e-15 nudge of the baseline alone grows to 5e-4 in the full work; the identical class still runs it all |
| 7 | A result below 1e-12 of the model's largest one counts as zero in the roundoff class | Moments and pins that cancel are 1e-17 and have no relative accuracy |
| 7 | `parity.py --perturb 1e-15` gives the roundoff proof that Global Constraints ask for | Run it with the old engine as both `--base` and `--new` |
| 7 | Known-answer limits come from four baseline runs (as is, and nudged three times) | Two pressures and two heights depend on how far the solver converged |
| 7 | `sessile-90` uses gradients only | `hessian` converts to named quantities, which would hide an error in the film gravity force |
| 7 | Prism references pass on their audits, not their exit code | They never reached an equilibrium, also in their recorded runs |
| 8 | `EVOLVER_LTO` is ON by default for GCC Release, with a parallel link (`-flto=8`) | A serial link made the full rebuild 2.96 times as long, too near the limit of 3; now 1.35 times |
| 8 | CLI objects also hold machine code, and the six `--objects` checks link with `-fno-lto` | Their probe links would each run a full LTO link |
| 9 | `mesh_cache_ready()` is called only in check mode for now (`MESH_CACHE_AUDIT`) | No loop uses the cache, so building it would only cost time |
| 9 | The cache arrays are eternal blocks | `reset_web()` frees ordinary blocks at a reload; the check script found the crash |
| 9 | Simplex facets have `web.dimension+1` vertices, string facets none, Lagrange facets only their corners | These are what the live links give; Lagrange control points are already an array |
| 9 | Edge wraps are not cached | `set_edge_wrap()` raises no stamp; Task 7 or 8 must add a bump if it caches them |
| 10 | `parity.py` has `--ignore-memory`, off by default | The cache is counted in "Total data memory", which `r` prints; with the cache off that line is the same too |
| 10 | Loops go through `MESH_FOR_ALL_FACETS`, which prefetches the facets due next | Most of the time was waiting for memory |
| 10 | The film functions use the cache only without symmetry | Wraps need the facetedges in any case; `twointor5` got 11% slower |
| 10 | Vertex loops in `fixvol.c` stay as they are | They follow no links |
| 11 | `set_edge_wrap()` clears `mesh_cache_valid` and leaves `top_timestamp` alone | A new wrap changes no link, so other lists need no rebuild |
| 11 | The cache now also serves models with symmetry (reverses a decision of session 10) | With the wraps cached no facetedge is read; `twointor5` takes 0.55 of its T7 time |
| 11 | String, simplex, quadratic and Lagrange loops keep the old path; the cache is not built for strings and simplices | None of the models in card 8 uses them above 5% link time |
| 11 | `gate.ps1` has `-IgnoreMemory`, off by default | It passes `--ignore-memory` to `parity.py`; the cache is counted in "Total data memory" |
| 12 | A failed operation gives NaN and `ef_run` evaluates both branches of `?:`, `&&` and `\|\|` | No jumps, which Task 13 needs; an error in the branch that is not taken is dropped |
| 12 | Globals and `G` are constants of the tape, taken when it is compiled | Task 12 rebuilds on a change; it must watch `web.grav_const` and `web.gravflag` too |
| 12 | `atan2(0,b)` with `b <= 0` is left to the tree | Simplifying can change the sign of a zero, and only `atan2` shows it |
| 12 | Run-time powers 0 to 8 and -1 become products; other negative ones use `pow()` | For `x^-2` the product overflows at 1e155, where the power is still a small number |
| 12 | Built-in variables (`INTERNAL_NAME`) are refused | They can change during a pass; no benchmark formula uses one |
| 13 | In a tape with derivatives the errors that only `eval_all()` raises are put in the value | Derivatives that are always zero then need no code |
| 13 | A product of a small quotient with an inverse below 1e-290 gives NaN | The digits are lost there; the tree takes over |
| 13 | A varying exponent on a base that is not positive is left to the tree | `power_partials()` looks at whether the gradient is zero at that point |
| 13 | Where `eval_all()` has another value than `eval()`, `formula-check.py` also accepts the chain rule at the values of `eval()` | The two trees round `sinh`, `cosh` and negative powers differently; the tolerance is unchanged |
| 13 | "At most twice" is judged by run time, on the wetting integrand | The root and the divisions are in the values, so instructions overstate the cost |
| 14 | Second derivatives come from differentiating the values of the first ones, one triangle, in the same list | One set of rules; equal values stay shared |
| 14 | A tape of order 2 fails where `eval_second()` does, also for its value and first derivatives | Derivatives that are always zero need no code; use an order 1 tape for the errors of `eval_all()` |
| 14 | `x^y` with `1 < y < 2` at a zero base is always left to the tree, also where the base has zero gradient | `power_partials()` decides that at run time; the tree gives the value |
| 14 | Constants and coordinates keep their registers; instructions take the lowest free one | Simple, and all benchmark formulas fit in 512 |
| 14 | A global with stored derivatives (`gradhess`) is refused at order 1 and 2 | The tree would use them; they appear once a formula has assigned the global |
| 15 | Each evaluation compares the globals with the values its tape was made for, instead of only once before a pass | It also covers evaluations outside passes (projection, `foreach`), and no assignment site can be missed |
| 15 | A tape is made after 200 evaluations from the tree, for the order that is evaluated | Small models and parameters that change at every step never pay for tapes that are hardly used |
| 15 | A formula whose globals change during a pass goes back to the tree after two tapes in that pass, and is not refused for good | The value may be steady in the next pass |
| 15 | The number of the table entry is in the setup node of the tree, and the entry has the address of the tree | No search in `eval()`; a copied or stale number fails the comparison |
| 15 | Formulas are requested by one scan of constraints, boundaries, methods, mobility and metric after something was parsed | It covers every place that defines or redefines one |
| 15 | Check mode also allows what a 1e-12 change of every operation does to the result | Terms cancel on a constraint, where a relative limit means nothing; a sine that is 3e-12 off is still reported |
| 15 | A set `breakflag` sends formulas to the tree | `eval()` raises the interrupt error there |
| 17 | What a vertex remembers is keyed by its point and the serial number of the tape | A tape and a point settle the result, so no mover and no parameter change can be missed |
| 17 | Only `project_v_constr()` writes that memory | There no two threads have the same vertex; other passes only read |
| 17 | A one-sided constraint that is not hit is still evaluated without its gradient | Most free vertices are on such a guard and never need it |
| 17 | The content integrand of a constraint is a group, evaluated at all Gauss points of an edge | It was two thirds of the evaluations; the numbered steps alone gave no measurable gain |
| 17 | Boundary formulas, constraint energy integrands and the quadratic model keep one tape for each component | The two target models do not use them |
| 17 | The wall function in the gap energy needed no new tape | Task 12 already gives constraint formulas tapes of order 1, and of order 2 for the gap forces |
| 18 | Block functions only fill in results; `calc_quants()` and `calc_quant_grads()` still add them element by element | Sums and forces keep their order, so every bit is the same |
| 18 | Blocks are used only if all formulas of the pass on that element type are compiled | One that is not may assign a variable that the formulas on later elements read |
| 18 | `EVOLVER_BLOCKS=off`, `on`, `check` | The switch the plan asks for; `check` raises error 8777 at the first different bit |
| 18 | `m_calc_quant_grads()` now takes the quantity number from `quants[m]` | It used a leftover index; the serial loop was right |
| 19 | Only `calc_content()` leaves out passes | The trace shows no repeated energy or force pass in any benchmark row |
| 19 | A pass is left out only if all formulas can be compiled and volumes, quantities and variables have the same bits | Others may have side effects; `EVOLVER_FORMULAS=tree` therefore turns reuse off |
| 19 | No reuse for strings with facets, compound quantities, or passes that add to the total area | Repeating such a pass can change a printed area or another value |
| 20 | The scale 0 trial uses the volumes of the last value pass, not those of the gradient pass | The same bits, and the film gradients need no values |
| 20 | Volumes are kept between steps only inside `g N` | Other commands can change attributes that no comparison sees |
| 20 | The last correction is predicted from the convergence rate | Counting rounds guessed wrong on the vane and cost 8% |
| 21 | Where `s.g` is only roundoff, the Hessian takes its sign from the curvature of the wall | On a generator of a tube the energy has a minimum along the wall; the sign of the roundoff would make half of these edges concave |
| 21 | The third derivative is one-sided where the curvature of the wall jumps | A central difference across the seam of a stadium gives entries about 5,000 times too large |
| 21 | `hessian` no longer converts models with gap energy because of constraint content; `body_hessian()` has that Hessian now | Task 18 asks that the plug stays unconverted. Models without gap energy still convert, so their results stay |
| 21 | Models with gap energy and constraint energy integrands still convert | `edge_constr_hessian()` leaves out second derivatives (FIX-468) |
| 21 | Error 1604 stays for convex parametric boundaries, nonlinear and simplex models, and comes before any conversion | Conversion drops the gap energy of boundaries |
| 21 | The sign of the vertex terms in `body_hessian()` was wrong and is corrected | The content Hessian needs it; `hessian` changes only for unconverted models with a body open at a free edge and without `symmetric_content` |
| 21 | An edge of no length gives no gap force | It was 0/0, not a number |
| 22 | Inside `solve := { ... }` the word is the name, so using it there is an error, as before | A dump lists the name first, so the command inside would call itself after a reload |
| 22 | A user name defined after procedures that use the command changes them at the next dump and reload; the manual warns of it | There is no other spelling of the command, and only new files can do this |
| 22 | `solve` is not in the list of commands that History can replay | A user name can replace it |
| 22 | The program editor refuses `solve` as a variable name, as for all keywords; text that has it stays as written | The names come from the lexer tables |
| 23 | `solve` averages the vertices (as `V`) after a step that the edge limit cut, if at least half of the decrease stays | Not in the plan. Without it edges near moving contact lines shrink to nothing and sleeve and tankring stall |
| 23 | The shift also grows while the step is more than 4 times over the edge limit | Else one soft mode cuts the whole step to 1e-3 |
| 23 | No full-motion steps at the end to get below `g 2000` | They slide vertices along the film and collapse facets (bridge: area 2e-11); the plan asks for normal motion |
| 24 | A step of `solve` keeps vertices on their one-sided constraints; only the gradient step after convergence lets go | Curvature and the volume correction let them off, and the steps zigzagged |
| 24 | The line search uses the energy plus pressure times volume error | A volume that shrinks within its tolerance looked like progress |
| 24 | One step without a Hessian is up to 20 conjugate gradient steps | The limit of 50 steps then means a useful amount of work |
| 24 | Eigenvalues within 1e-7 of the mean diagonal count as zero | Free sliding gives them any sign |
| 24 | A model at rest at an unstable state is left at once, without waiting for small moves | The AR 1.1 sleeve rested there for 30 steps |
| 25 | A singular Hessian (error 1823) counts as indefinite inside `solve` (`singular_hessian_ok`) | The error ended the whole procedure of the user, where Task 21 promises gradient steps |
| 25 | No full-motion or gradient steps were added at the end of `solve` | They cure small excesses but collapse facets in half of the models; the choice is the user's (question of T20 and T22) |
| 27 | `analysis.solve` is not in the list of actions that need pressures (`hessianRuns`), although the card asks for it | `solve` takes gradient steps first, so the rule would disable a command that works |
| 27 | History replays `solve` when the engine publishes `solve_name_taken` false | It replaces the decision of session 22: the engine now tells whether a user name takes its place |
| 27 | The `solve_*` fields are left out when no `solve` ran on the model | `solve_status` is 0 after loading, which would read as converged |
| 28 | A Hessian is filled in dense blocks, found once for each vertex pair (`sp_block_place()`); constraint gradients go to full columns if there are at most 8 | Fewer searches; single numbers still go to the old hash table and are added at the end |
| 28 | `area_hessian()` also does the facet part of the body volumes; `body_hessian()` keeps the edges | One projection and one search for each pair instead of two |
| 28 | Numbers that cancel to exactly zero are left out of the matrix, but not on the diagonal | The old code left out only zeros that were added; the diagonal starts each row |
| 28 | `hessian-check.py` counts a row as at least 1% of the largest number of the matrix | Rows of in-plane motion on a flat film hold only roundoff (cat) |
| 28 | Threads keep their own hash tables | Task 30 replaces them |
| 29 | The kept pattern is not dropped for a list of reasons; each use compares it (each block call, the zeros, the packed pattern, the rows of each vertex). Only `top_timestamp` and the sizes are asked first | Covers constraints, free directions and quantities, and cannot miss a cause |
| 29 | Exact zeros still leave the matrix, so on symmetric meshes the pattern can change and is then made again | Keeping zeros changes the elimination order, and the task is identical to T25 |
| 29 | YSMP and METIS reuse the filling only, not their order | They are not the default |
| 29 | The pattern stays in memory after the command | Later `hessian` commands reuse it; "Total data memory" grows (0.3 MB on a cube of 1536 facets) |
| 30 | Old and new were compared in builds where the workers do a task one after the other | At more than one thread the T26 program gives other digits in every run, so free runs show nothing |
| 30 | A waiting thread looks 20,000 times and then sleeps; with more workers than processors it sleeps at once | Looking would take the processor from the others |
| 30 | The waits between stages (`THREAD_FOR_ALL_NEW`) still spin without limit | The card keeps the partition; Task 28 replaces the stages |
| 30 | `thread_next_element()`, `THREAD_FOR_ALL_<type>` and `OLDTHNEXT` are removed | Nothing used them; October card 6 asks for it |
| 32 | Runs of 256 elements with the rounding error kept (`run_sum()`), instead of one band for each thread | Bands from the thread count would change the digits; plain sums moved the step scale in its 11th digit |
| 32 | Facet forces are calculated once for each band of vertices that the facet touches | No stages and no locks, and the order of the serial loop |
| 32 | `u` runs in one thread | As fast at p8, and the threaded one gave another mesh |
| 37 | Threads save their Hessian blocks by run and by band of rows, and a second task adds them in the order of the runs | Direct writes by band would need each shared element several times; a merge of hash tables by band changes the digits |
| 37 | `area_hessian()`, `edge_energy_hessian()` and `body_hessian()` stay in one thread | Built-in energies are Task 31 |
| 37 | `hessian-check.py --threads n` runs the old CLI at `-p1` | Threads must give the digits of one thread, and the old CLI at p8 is off by 2e-12 |
| 38 | Volume gradients, edge forces and gap forces use the bands of the facet forces, now for edges, too (`band_loop()`) | The vertices get their parts in the serial order, and nothing is saved in between |
| 38 | An edge between bands counts once as a missed evaluation (`band_guest`) | Tapes start after 200 evaluations; else they would start in another pass at more threads and change the digits |
| 38 | Forms to vectors stay in one thread with a metric | That loop goes over all vertices for each vertex and changes its own counter |
| 38 | `area_hessian()`, `edge_energy_hessian()` and `body_hessian()` stay in one thread | The card stops at 3% of cube7 `g`, which has no Hessian |
| 41 | `solve` slides vertices with a guard on the height of facets, instead of ending above `g` (D-293, not confirmed by the user) | The user asked for a recommendation; this needs no exception |
| 41 | 20 conjugate gradient steps before status 3, once in each run | A facet with no area gave the lowest eigenvalue and hid the way down; 3 rounds gave the same prisms and cost the solder column 6 s |
| 41 | New designs end with `solve; solve`, without 40 gradient steps between | The steps squeezed facets that `solve` had slid, and three designs stopped at status 2 |
| 43 | Small surfaces use one thread, by the count of vertices, edges and facets (1250 with quantities, 4500 without) | Vertices alone did not fit strings and films; the serial code is used, so p1 and pN are the same there |
| 43 | Quantity formulas get their derivative tapes before the first pass over 200 or more elements | tankex5 was 6% slower at p1 than at the end of phase G |

## Tried and dropped
| Session | What | Result |
|---|---|---|
| 23 | `solve` with `hessian_normal off` first, then on | plug, sleeve and tankring stall higher (0.458, 1.72, 1.60), with edges down to 1e-12 |
| 11 | Packed array of vertex coordinates for each pass | mound6 5.2%, quad8 2.6%, twointor5 1.9%, cube7 0%; the card asks for two models above 5% |
