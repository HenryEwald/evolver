/* Reads the three expression evaluators for scripts/power-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=eval. POWER_PROBE selects the evaluator that
   answers for expressions of coordinates: 0 eval(), 1 eval_all(), 2 eval_second(). Each call prints its value,
   gradient and every Hessian entry, both mixed ones included, before any caller can symmetrize them.
   3 and 4 are the compiled formula with first and with second derivatives; "left" where it leaves the point to the tree.
   Mode d is for scripts/attribute-check.py: for all SDIM coordinates it prints the three values, then both gradients and
   the Hessian, each beside central differences of eval(). The differences have no truncation error for quadratics. */
#include "include.h"
#include "evalfast.h"

REAL __real_eval(struct expnode *, REAL *, element_id, struct eval_frame *);

static void differences(struct expnode *ex, REAL *params, element_id id)
{ REAL h = 1.0/128, x[MAXCOORD], g1[MAXCOORD], g2[MAXCOORD], sec[MAXCOORD][MAXCOORD], *rows[MAXCOORD], v1, v2, d;
  int i, j, a, b;
  for ( i = 0 ; i < SDIM ; i++ )
  { x[i] = params[i];
    rows[i] = sec[i];
  }
  eval_all(ex, x, SDIM, &v1, g1, id);
  eval_second(ex, x, SDIM, &v2, g2, rows, id);
  printf("\n@d %.17g %.17g %.17g", (double)__real_eval(ex, x, id, NULL), (double)v1, (double)v2);
  for ( i = 0 ; i < SDIM ; i++ )
  { for ( d = 0, a = -1 ; a <= 1 ; a += 2 )
    { x[i] = params[i] + a*h;
      d += a*__real_eval(ex, x, id, NULL)/(2*h);
    }
    x[i] = params[i];
    printf(" %.17g %.17g %.17g", (double)g1[i], (double)g2[i], (double)d);
  }
  for ( i = 0 ; i < SDIM ; i++ )
    for ( j = 0 ; j < SDIM ; j++ )
    { for ( d = 0, a = -1 ; a <= 1 ; a += 2 )
        for ( b = -1 ; b <= 1 ; b += 2 )
        { x[i] += a*h;
          x[j] += b*h;
          d += a*b*__real_eval(ex, x, id, NULL)/(4*h*h);
          x[i] = params[i];
          x[j] = params[j];
        }
      printf(" %.17g %.17g", (double)sec[i][j], (double)d);
    }
  printf("\n");
}

REAL __wrap_eval(struct expnode *ex, REAL *params, element_id id, struct eval_frame *frame)
{ char *mode = getenv("POWER_PROBE");
  REAL value = 0, g[2] = {0, 0}, h[2][2] = {{0, 0}, {0, 0}}, *rows[2];
  if ( params == NULL || mode == NULL )
    return __real_eval(ex, params, id, frame);
  if ( *mode == 'd' )
  { differences(ex, params, id);
    return __real_eval(ex, params, id, frame);
  }
  rows[0] = h[0];
  rows[1] = h[1];
  if ( *mode == '0' ) value = __real_eval(ex, params, id, frame);
  if ( *mode == '1' ) eval_all(ex, params, 2, &value, g, id);
  if ( *mode == '2' ) eval_second(ex, params, 2, &value, g, rows, id);
  if ( *mode == '3' || *mode == '4' )
  { struct ef_tape *tape;
    int good = ef_compile(&ex, 1, 2, *mode - '2', &tape);
    if ( good )
    { good = ef_run(tape, params, &value, g, *mode == '4' ? h[0] : NULL);
      ef_free(tape);
    }
    if ( !good )
    { printf("\n@%s left\n", mode);
      return __real_eval(ex, params, id, frame);
    }
  }
  printf("\n@%s %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n", mode, (double)value, (double)g[0], (double)g[1],
         (double)h[0][0], (double)h[0][1], (double)h[1][0], (double)h[1][1]);
  return value;
}
