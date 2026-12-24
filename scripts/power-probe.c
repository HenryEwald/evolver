/* Reads the three expression evaluators for scripts/power-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=eval. POWER_PROBE selects the evaluator that
   answers for expressions of coordinates: 0 eval(), 1 eval_all(), 2 eval_second(). Each call prints its value,
   gradient and every Hessian entry, both mixed ones included, before any caller can symmetrize them. */
#include "include.h"

REAL __real_eval(struct expnode *, REAL *, element_id, struct eval_frame *);

REAL __wrap_eval(struct expnode *ex, REAL *params, element_id id, struct eval_frame *frame)
{ char *mode = getenv("POWER_PROBE");
  REAL value = 0, g[2] = {0, 0}, h[2][2] = {{0, 0}, {0, 0}}, *rows[2];
  if ( params == NULL || mode == NULL )
    return __real_eval(ex, params, id, frame);
  rows[0] = h[0];
  rows[1] = h[1];
  if ( *mode == '0' ) value = __real_eval(ex, params, id, frame);
  if ( *mode == '1' ) eval_all(ex, params, 2, &value, g, id);
  if ( *mode == '2' ) eval_second(ex, params, 2, &value, g, rows, id);
  printf("\n@%s %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n", mode, (double)value, (double)g[0], (double)g[1],
         (double)h[0][0], (double)h[0][1], (double)h[1][0], (double)h[1][1]);
  return value;
}
