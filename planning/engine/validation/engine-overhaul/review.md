# Review of the engine overhaul (Task 34, step 1)

Date: 2026-12-27. Base `d6a13771`, head `9c2f1b31`. The change to `src/` was read by
one agent over two sessions, neither of which wrote it. The review looked for stale
caches, missed invalidation, errors that `longjmp` past cleanup, and thread races.

## Found and fixed

- **FIX-472, a hang with `-p` above 1.** A constraint, boundary, metric, mobility or
  method formula may read the value of a quantity or method, or a body volume. If that
  value is out of date, its evaluation starts a pass over the elements. In a worker
  thread that pass waits for ever. The frozen baseline hangs too, so the overhaul did
  not cause it, but more loops use threads now. `threads_choose()` now uses one thread
  for such a model. It also follows calls of functions and the functions of attributes.
  `scripts/thread-error-check.py` has four new cases: all of them hang on the build
  before (p2 and p4), and give the digits of `-p1` on the new one.

## Found and recorded

- FIX-473 (open, also in the baseline): a function of an attribute in the top of a
  datafile is refused, though the manual gives an example of it.

## Read without a finding

- New files: `evalfast.c`, `meshcache.c`, `quantblk.c`, `reuse.c`, `runs.c`,
  `solve.c`, `thpool.c`, `perfstat.c`.
- Changed: `storage.c`, `inline.h`, `extern.h`, `model.c`, `simplex.c`, `trirevis.c`,
  `tordup.c`, `torvol.c`, `iterate.c`, `calcforc.c`, `cnstrnt.c`, `fixvol.c`,
  `matrix.c`, `mindeg.c`, `hessian.c`, `hessian3.c`, `quantity.c`, `filml.c`, `filmq.c`,
  `method1.c`, `method2.c`, `method4.c` (`gap_edge()`), `tmain.c`, `userio.c`,
  `lexyy.c`, `ytab.c`.

## Not read line by line

The small changes (at most a few dozen lines each) in `bk.c`, `boundary.c`, `bridge.c`,
`eval_all.c`, `eval_sec.c`, `evalmore.c`, `evaltree.c`, `exprint.c`, `gauss.c`,
`glutgraph.c`, `kusner.c`, `lagrange.c`, `lexinit.c`, `metric.c`, `sqcurve.c`,
`stringl.c`, `stringq.c`, `utility.c`, `variable.c`, `yexparse.c`; and the headers
other than `extern.h` and `inline.h`.
