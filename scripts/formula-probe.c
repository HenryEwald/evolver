/* Compares compiled formulas with eval() for scripts/formula-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=do_dump --wrap=kb_error. The command
   dump "@@formulas" then runs every formula of the constraints, boundaries and method instances through ef_run() and
   eval(), at vertices of the surface, at points near them and at a grid of difficult arguments. Several formulas of one
   owner are compiled together too. One line for each formula, "@f" and:
     name  compiled  refused-node  points  same-bits  largest-relative-difference  tree-errors  declined  hidden  overflow
     missed
   declined: ef_run() returned 0 where the tree has a finite value. hidden: a value where the tree has inf or NaN. overflow: the same, with an argument above 1e100.
   missed: a value where the tree raises an error.
   One line "@m" for each tape: ef_run_many() against ef_run(). One line "@h" for each facet_vector_integral: its Hessian against
   the sum over products of components.
   One line for each formula, "@d", does the same for the first derivatives against eval_all():
     name  compiled  refused-node  points  largest-relative-difference  tree-errors  declined  hidden  extreme  steep  missed
   extreme: a difference with an argument above 1e100 or below 1e-100, or with a negative power below 1e-290 in the tree:
   there squares lose digits or overflow. Also with a value or a term of the chain rule above 1e300, where the tree
   overflows. eval_all() can also raise or miss an error where a rounded value is on the other side of a limit.
   eval_all() does not round sinh, cosh and negative powers as eval() does, and a steep formula magnifies that. ef_run() has
   the values of eval(). Where the two trees differ in a value, the derivative may agree instead with the chain rule at the
   values of eval(), with the partials of each operation from eval_all().
   One line for each formula, "@s", does the same for the value, first and second derivatives of a tape of order 2 against
   eval_second(), with the second-order chain rule. There extreme also covers a term or product below 1e-290 and a product above 1e300, which the tree loses.
   One line for each set of formulas, "@n": name  instructions-for-values  with-first-derivatives  with-second-derivatives
   (0: not compiled), and with EVOLVER_FORMULA_TIME set the ns for one run of each tape and of eval(), eval_all() and
   eval_second(). */
#include "include.h"
#include "ytab.h"
#include "evalfast.h"
#include <time.h>

void __real_do_dump(char *);
void __real_kb_error(int, char *, int);

#define NPAR (2*MAXCOORD)
#define NSEC (NPAR*NPAR)
#define NALL (NPAR + NSEC)  /* first derivatives, then the rows of the second ones */
#define SEC(i,j) (NPAR + (i)*NPAR + (j))
#define MAXPOINTS 1500
static REAL points[MAXPOINTS][NPAR];
static int npoints;
static int catching;
static void *landing[5];
static int order = 1;  /* of the derivatives being compared */

void __wrap_kb_error(int number, char *text, int mode)
{ if ( !catching ) __real_kb_error(number, text, mode);
  else if ( mode != WARNING ) __builtin_longjmp(landing, 1);
}

/* 1 and the value, or 0 if the tree raises an error. With slope not NULL also the derivatives: from eval_all(), or at order 2 the
   first and second ones from eval_second(). */
static __attribute__((noinline)) int tree_all(struct expnode *ex, REAL *x, REAL *value, REAL *slope, int count)
{ struct thread_data *td = GET_THREAD_DATA;
  REAL * volatile top = td->stack_top;
  volatile int spot = td->frame_spot, flag = iterate_flag;
  catching = 1;
  if ( __builtin_setjmp(landing) )
  { catching = 0;
    td = GET_THREAD_DATA;
    td->stack_top = top;
    td->frame_spot = spot;
    iterate_flag = flag;
    return 0;
  }
  if ( slope && order == 2 )
  { REAL *rows[NPAR];
    int i;
    for ( i = 0 ; i < NALL ; i++ ) slope[i] = 0;
    for ( i = 0 ; i < NPAR ; i++ ) rows[i] = slope + SEC(i, 0);
    eval_second(ex, x, count, value, slope, rows, NULLID);
  }
  else if ( slope ) eval_all(ex, x, count, value, slope, NULLID);
  else *value = eval(ex, x, NULLID, NULL);
  catching = 0;
  return 1;
}

static int tree(struct expnode *ex, REAL *x, REAL *value)
{ return tree_all(ex, x, value, NULL, 0);
}

/* The largest term behind the value of a node: the sum of the sizes of the terms of a sum, through factors too.
   A value that cancels, as in b*(1 - sqrt(...)) on a wall, is only accurate relative to this. */
/* Set by chain(): eval_all() has another value than eval(); a negative power is too small; a value or term is above 1e300;
   eval_all() raises an error in an operation at the values of eval(). */
static int moved, tiny, above, failed;

static REAL part_value(struct expnode *ex, struct treenode *node, REAL *x)
{ struct treenode *first = node, *last = ex->start;
  struct expnode part = *ex;
  REAL value = 0;
  while ( first->left ) first += first->left;
  while ( last->type != FINISHED_NODE ) last++;
  part.start = (struct treenode *)calloc(node-first+4, sizeof(struct treenode));
  part.start[1] = ex->start[1];
  memcpy(part.start+2, first, (node-first+1)*sizeof(struct treenode));
  part.start[node-first+3] = *last;
  part.root = part.start + (node-first+2);
  tree(&part, x, &value);
  { REAL d[NALL], other;
    if ( tree_all(&part, x, &other, d, 2*SDIM) && other != value ) moved = 1;
  }
  free(part.start);
  return value;
}

static REAL size_of(struct expnode *ex, struct treenode *node, REAL *x)
{ if ( node->type == PLUS_NODE || node->type == MINUS_NODE || node->type == EQUATE_NODE )
    return size_of(ex, node+node->left, x) + size_of(ex, node+node->right, x);
  if ( node->type == TIMES_NODE ) return size_of(ex, node+node->left, x)*size_of(ex, node+node->right, x);
  if ( node->type == CHS_NODE ) return size_of(ex, node+node->left, x);
  return fabs(part_value(ex, node, x));
}

/* Notes a term that has lost digits by its size. */
static void small(REAL *size)
{ int k;
  for ( k = 0 ; k < NALL ; k++ ) if ( size[k] != 0 && size[k] < 1e-290 ) tiny = 1;
}

/* Notes a product that eval_second() forms on the way and that overflows or loses digits. */
static void product(REAL a, REAL b)
{ REAL value = fabs(a*b);
  if ( !(value < 1e300) ) above = 1;
  else if ( a != 0 && b != 0 && value < 1e-290 ) tiny = 1;
}

/* The chain rule at the values of eval(), and with the absolute value of every product: the largest terms behind the
   derivatives. The partials of one operation are found by eval_all() on a tree with only this operation. */
static void chain(struct expnode *ex, struct treenode *node, REAL *x, REAL *slope, REAL *size)
{ struct treenode one[7], *a = node->left ? node+node->left : NULL, *b = node->right ? node+node->right : NULL;
  struct expnode part = *ex;
  REAL da[NALL], db[NALL], sa[NALL], sb[NALL], arg[2] = {0, 0}, d[NALL], value, more = 1, width;
  int k, n = 2, vary = 0;
  for ( k = 0 ; k < NALL ; k++ ) d[k] = 0;
  for ( k = 0 ; k < NALL ; k++ ) slope[k] = size[k] = da[k] = db[k] = sa[k] = sb[k] = 0;
  switch ( node->type )
  { case PUSHPARAM_NODE: slope[node->op1.coordnum] = size[node->op1.coordnum] = 1; return;
    /* constant, but their operands can fail */
    case GT_NODE: case GE_NODE: case LT_NODE: case LE_NODE: case EQ_NODE: case NE_NODE: case NOT_NODE:
      chain(ex, a, x, da, sa);
      if ( b ) chain(ex, b, x, db, sb);
      return;
    case CONJUNCTION_END_NODE:
      chain(ex, a+a->left, x, da, sa);
      if ( (part_value(ex, a+a->left, x) != 0) == (a->type == AND_NODE) ) chain(ex, a+a->right, x, db, sb);
      return;
    case COND_ELSE_NODE:
    { /* the left side is the end of the first branch, whose left side is the condition */
      struct treenode *yes = a;
      struct treenode *test = yes+yes->left;
      if ( yes->type == COND_EXPR_NODE )
      { test += test->left;
        chain(ex, test, x, da, sa);
        chain(ex, part_value(ex, test, x) != 0 ? yes+yes->right : b, x, slope, size);
        return;
      }
      break;
    }
  }
  if ( a == NULL ) return;
  chain(ex, a, x, da, sa);
  arg[0] = part_value(ex, a, x);
  if ( b ) { chain(ex, b, x, db, sb); arg[1] = part_value(ex, b, x); }
  for ( k = 0 ; k < NALL ; k++ ) vary |= sb[k] != 0;
  memset(one, 0, sizeof(one));
  one[1] = ex->start[1];
  one[n].type = PUSHPARAM_NODE; one[n++].op1.coordnum = 0;
  if ( b )
  { one[n].type = vary ? PUSHPARAM_NODE : PUSHCONST_NODE;
    if ( vary ) one[n].op1.coordnum = 1; else one[n].op1.real = arg[1];
    n++;
  }
  one[n] = *node; one[n].left = b ? -2 : -1; if ( b ) one[n].right = -1;
  one[n+1].type = FINISHED_NODE;
  part.start = one; part.root = one+n; part.locals = NULL;
  if ( !(fabs(arg[0]) < 1e300) || !(fabs(arg[1]) < 1e300) ) above = 1;
  for ( k = 0 ; k < NALL ; k++ ) if ( !(sa[k] < 1e300) || !(sb[k] < 1e300) ) above = 1;
  if ( !tree_all(&part, arg, &value, d, 2) ) { failed = 1; return; }
  if ( node->type == DIVIDE_NODE || node->type == INV_NODE )
  { /* the square of the divisor can overflow where the derivative does not */
    REAL q = node->type == INV_NODE ? 1/arg[0] : arg[0]/arg[1], v = node->type == INV_NODE ? arg[0] : arg[1];
    REAL *dv = node->type == INV_NODE ? da : db, *sv = node->type == INV_NODE ? sa : sb;
    for ( k = 0 ; k < NPAR ; k++ )
    { slope[k] = (node->type == INV_NODE ? 0 : da[k]/v) - q*dv[k]/v;
      size[k] = (node->type == INV_NODE ? 0 : sa[k]/fabs(v)) + fabs(q)*sv[k]/fabs(v);
    }
    if ( order == 2 )
    { int i, j;
      for ( i = 0 ; i < NPAR ; i++ )
        for ( j = 0 ; j < NPAR ; j++ )
        { REAL cross = 0, wide = 0, own = 0, wown = 0;
          k = SEC(i, j);
          if ( node->type != INV_NODE )
          { cross = da[i]/v*(dv[j]/v) + da[j]/v*(dv[i]/v);
            wide = sa[i]/fabs(v)*(sv[j]/fabs(v)) + sa[j]/fabs(v)*(sv[i]/fabs(v));
            own = da[k]/v; wown = sa[k]/fabs(v);
          }
          product(sv[i], sv[j]); product(arg[0]*sv[i], sv[j]); product(v, v);
          product(sa[i], sv[j]); product(sa[k], v); product(arg[0], sv[k]);
          slope[k] = own - cross - q*dv[k]/v + 2*(q*dv[i]/v)*(dv[j]/v);
          size[k] = wown + wide + fabs(q)*sv[k]/fabs(v) + 2*(fabs(q)*sv[i]/fabs(v))*(sv[j]/fabs(v));
        }
      small(size);
    }
    return;
  }
  for ( k = 0 ; k < NPAR ; k++ ) slope[k] = (sa[k] && d[0] ? d[0]*da[k] : 0) + (sb[k] && d[1] ? d[1]*db[k] : 0);
  width = fabs(d[0]);
  if ( node->type == SINH_NODE || node->type == COSH_NODE ) width = cosh(arg[0]);  /* differences of exponentials */
  if ( node->type == INTPOW_NODE )
  { if ( node->op1.intpow < 0 && fabs(d[0]) < 1e-290 ) tiny = 1;
    if ( abs(node->op1.intpow) > 100 ) more = abs(node->op1.intpow)/100.;  /* the tree rounds once for each factor */
  }
  for ( k = 0 ; k < NPAR ; k++ ) size[k] = more*((sa[k] && width ? width*sa[k] : 0) + (sb[k] && d[1] ? fabs(d[1])*sb[k] : 0));
  if ( order == 2 )
  { REAL xx = d[SEC(0,0)], xy = d[SEC(0,1)], yy = d[SEC(1,1)], wxx, wxy, wyy;
    int i, j;
    wxx = fabs(xx); wxy = fabs(xy); wyy = fabs(yy);
    if ( node->type == SINH_NODE || node->type == COSH_NODE ) wxx = cosh(arg[0]);
    if ( node->type == ATAN2_NODE )  /* partials that are differences */
    { REAL both = arg[0]*arg[0] + arg[1]*arg[1];
      product(both, both);
      wxx = wxy = wyy = 2/both;
    }
    if ( node->type == POW_NODE && vary && arg[0] != 0 ) wxy = fabs(d[0]/arg[1])*(1 + fabs(arg[1]*log(arg[0])));
    switch ( node->type )
    { case INTPOW_NODE: if ( node->op1.intpow >= 0 ) break;  /* else as the others */
      case ATAN_NODE: case ASINH_NODE: case LOG_NODE: case EXP_NODE: case TANH_NODE:
        if ( wxx < 1e-290 && arg[0] != 0 ) tiny = 1;
    }
#define TERM(p,a,b) ((p) && (a) && (b) ? (p)*(a)*(b) : 0)
    for ( i = 0 ; i < NPAR ; i++ )
      for ( j = 0 ; j < NPAR ; j++ )
      { k = SEC(i, j);
        product(sa[i], sa[j]); product(sa[i], sb[j]); product(sb[i], sb[j]);
        slope[k] = (sa[k] && d[0] ? d[0]*da[k] : 0) + (sb[k] && d[1] ? d[1]*db[k] : 0)
            + TERM(xx, da[i], da[j]) + TERM(yy, db[i], db[j]) + TERM(xy, da[i], db[j]) + TERM(xy, da[j], db[i]);
        size[k] = more*((sa[k] && width ? width*sa[k] : 0) + (sb[k] && d[1] ? fabs(d[1])*sb[k] : 0)
            + TERM(wxx, sa[i], sa[j]) + TERM(wyy, sb[i], sb[j]) + TERM(wxy, sa[i], sb[j]) + TERM(wxy, sa[j], sb[i]));
      }
    small(size);
  }
}

static void make_points(void)
{ static const REAL grid[] = {0.0, -0.0, 1, -1, 0.5, -0.5, 2, -2, 3.7, -1e-17, 1e-300, 1e-160, 1e-9, 1e5, 1e155, -1e300,
                              710, -46};
  int n = sizeof(grid)/sizeof(grid[0]), i, j, k, stride = web.skel[VERTEX].count/200 + 1, at = 0;
  vertex_id v_id;
  npoints = 0;
  for ( i = 0 ; i < n ; i++ )
    for ( j = 0 ; j < n ; j++, npoints++ )
      for ( k = 0 ; k < NPAR ; k++ )
        points[npoints][k] = k == 0 ? grid[i] : k == 1 ? grid[j] : grid[(i + 5*j + 7*k) % n];
  for ( i = 0 ; i < 200 ; i++, npoints++ )
    for ( k = 0 ; k < NPAR ; k++ )
      points[npoints][k] = 2.5*sin(12.9898*(i+1) + 78.233*(k+1));
  FOR_ALL_VERTICES(v_id)
  { REAL *x = get_coord(v_id);
    if ( at++ % stride || npoints + 2 > MAXPOINTS ) continue;
    for ( k = 0 ; k < NPAR ; k++ )
    { points[npoints][k] = k < SDIM ? x[k] : 0.3*k - 1;
      points[npoints+1][k] = k < SDIM ? 1.3*x[k] + 0.01*(k+1) : 0.2*k - 0.7;
    }
    npoints += 2;
  }
}

/* ef_run_many() must have the bits of ef_run() for blocks of every length, and refuse a block with a point that ef_run()
   refuses. One line "@m": name  order  blocks  refused  wrong. */
static void compare_many(char *name, struct ef_tape *tape, int n, int count, int degree)
{ enum { MOST = MAXMEXPR+MAXCOORD*MAXCOORD };
  static REAL f[EF_POINTS*MOST], df[EF_POINTS*MOST*NPAR], d2f[EF_POINTS*MOST*NSEC], one[MOST], done[MOST*NPAR], d2one[MOST*NSEC];
  REAL *x[EF_POINTS];
  int length = 1, blocks = 0, refused = 0, wrong = 0, pass, m = 0, i, k;
  /* first whatever comes, then only points with values */
  for ( pass = 0 ; pass < 2 ; pass++ )
    for ( m = 0 ; m < npoints ; )
    { int all = 1, ran, slopes = degree > 0 ? n*count : 0, curves = degree > 1 ? slopes*count : 0;
      for ( k = 0 ; k < length && m < npoints ; m++ )
      { int good = ef_run(tape, points[m], one, degree > 0 ? done : NULL, degree > 1 ? d2one : NULL);
        if ( !good && pass ) continue;
        if ( !good ) all = 0;
        x[k++] = points[m];
      }
      if ( k == 0 ) break;
      ran = ef_run_many(tape, x, k, f, degree > 0 ? df : NULL, degree > 1 ? d2f : NULL);
      blocks++;
      if ( !ran ) refused++;
      if ( ran != all ) wrong++;
      else if ( ran ) while ( k-- > 0 )
      { ef_run(tape, x[k], one, degree > 0 ? done : NULL, degree > 1 ? d2one : NULL);
        for ( i = 0 ; i < n ; i++ ) if ( f[k*n+i] != one[i] ) break;
        if ( i == n ) for ( i = 0 ; i < slopes ; i++ ) if ( df[k*slopes+i] != done[i] ) { i = -1; break; }
        if ( i == slopes ) for ( i = 0 ; i < curves ; i++ ) if ( d2f[k*curves+i] != d2one[i] ) { i = -1; break; }
        if ( i != curves ) { wrong++; break; }
      }
      length = length%EF_POINTS + 1;
    }
  printf("@m %s %d %d %d %d\n", name, degree, blocks, refused, wrong);
}

static void compare(char *name, struct expnode **ex, int n)
{ struct ef_tape *tape;
  int good = ef_compile(ex, n, 2*SDIM, 0, &tape), i, m;
  REAL f[MAXMEXPR+MAXCOORD*MAXCOORD], value;
  for ( i = 0 ; i < n ; i++ )
  { int same = 0, errors = 0, declined = 0, hidden = 0, overflow = 0, missed = 0;
    REAL worst = 0;
    if ( good )
      for ( m = 0 ; m < npoints ; m++ )
      { REAL *x = points[m];
        int ran, has = tree(ex[i], x, &value), finite = has && value - value == 0;
        /* one formula failing stops all of a joint tape, so judge refusals only for a single formula */
        ran = ef_run(tape, x, f, NULL, NULL);
        if ( n > 1 && !ran ) continue;
        if ( !has ) { errors++; if ( ran ) missed++; }
        else if ( !ran ) declined += finite;
        else if ( !finite )
        { int k, big = 0;  /* big: an argument whose powers can overflow */
          for ( k = 0 ; k < 2*SDIM ; k++ ) big |= fabs(x[k]) > 1e100;
          if ( big ) overflow++;
          else hidden++;
        }
        else if ( f[i] == value ) same++;
        else
        { REAL size = size_of(ex[i], ex[i]->root, x), d;
          if ( !(size > fabs(value)) ) size = fabs(value);
          d = fabs(f[i]-value)/(size > 1e-290 ? size : 1e-290);
          if ( d > worst ) worst = d;
        }
        if ( ran && (!has || !finite) && missed + hidden + overflow <= 2 )
          printf("@! %s at %.17g %.17g %.17g: tape %.17g, tree %s\n", name, (double)x[0], (double)x[1], (double)x[2],
                 (double)f[i], has ? "not finite" : "error");
      }
    printf("@f %s%s%d %d %s %d %d %.3g %d %d %d %d %d\n", name, n > 1 ? "+" : ".", i, good,
           good ? "-" : ef_refused_node ? tokname(ef_refused_node) : "size", npoints, same, (double)worst, errors,
           declined, hidden, overflow, missed);
  }
  if ( good ) compare_many(name, tape, n, 2*SDIM, 0);
  ef_free(tape);
}

/* Largest difference of two gradients, relative to size or the second one. */
static REAL gap(REAL *a, REAL *b, REAL *size, int count)
{ REAL most = 0;
  int k;
  for ( k = 0 ; k < count ; k++ )
  { REAL diff = fabs(a[k]-b[k]), top = fabs(b[k]);
    if ( size && size[k] > top ) top = size[k];
    if ( top < 1e-290 ) top = 1e-290;
    if ( diff > 0 && !(diff/top <= most) ) most = diff/top;
  }
  return most;
}

static void whole_chain(struct expnode *ex, REAL *x, REAL *slope, REAL *size)
{ int k;
  moved = tiny = above = failed = 0;
  chain(ex, ex->root, x, slope, size);
  for ( k = 0 ; k < NALL ; k++ ) if ( !(size[k] < 1e300) ) above = 1;
}

static double clock_ns(void)
{ struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return 1e9*t.tv_sec + t.tv_nsec;
}

/* ns for one evaluation of all formulas at the vertices: tape, tape with derivatives, eval(), eval_all() */
static void timing(struct expnode **ex, int n, struct ef_tape **tape)
{ REAL f[MAXMEXPR+MAXCOORD*MAXCOORD], df[(MAXMEXPR+MAXCOORD*MAXCOORD)*NPAR],
      d2f[(MAXMEXPR+MAXCOORD*MAXCOORD)*NSEC], d[NALL];
  int first = npoints > 600 ? 600 : 0, kind, rep, i, m;
  for ( kind = 0 ; kind < 6 ; kind++ )
  { double best = 1e30;
    if ( kind == 2 && !tape[2] ) { printf(" 0"); continue; }
    order = kind == 5 ? 2 : 1;
    for ( rep = 0 ; rep < 400 ; rep++ )
    { double t = clock_ns();
      for ( m = first ; m < npoints ; m += 2 )
        if ( kind < 3 ) ef_run(tape[kind], points[m], f, kind ? df : NULL, kind == 2 ? d2f : NULL);
        else for ( i = 0 ; i < n ; i++ ) tree_all(ex[i], points[m], f+i, kind == 3 ? NULL : d, 2*SDIM);
      t = (clock_ns() - t)/((npoints-first+1)/2);
      if ( t < best ) best = t;
    }
    printf(" %.0f", best);
  }
  order = 1;
}

/* Runs a tape of the current order. all gets the derivatives of formula i as tree_all() gives them. The values must have
   the bits of the tape without derivatives, where that has them; otherwise the result is -1. */
static int run_all(struct ef_tape *tape, struct ef_tape *plain, int n, int i, int count, REAL *x, REAL *f, REAL *all)
{ static REAL df[(MAXMEXPR+MAXCOORD*MAXCOORD)*NPAR], d2f[(MAXMEXPR+MAXCOORD*MAXCOORD)*NSEC];
  REAL other[MAXMEXPR+MAXCOORD*MAXCOORD];
  int j, k;
  if ( !ef_run(tape, x, f, df, order == 2 ? d2f : NULL) ) return 0;
  for ( k = 0 ; k < NALL ; k++ ) all[k] = 0;
  for ( k = 0 ; k < count ; k++ )
  { all[k] = df[i*count+k];
    if ( order == 2 ) for ( j = 0 ; j < count ; j++ ) all[SEC(k, j)] = d2f[(i*count+k)*count+j];
  }
  if ( !ef_run(plain, x, other, NULL, NULL) ) return -1;
  return other[i] == f[i] ? 1 : -1;
}

static void compare_slopes(char *name, struct expnode **ex, int n)
{ struct ef_tape *tape, *plain;
  int count = 2*SDIM, good = ef_compile(ex, n, count, order, &tape), node = ef_refused_node, i, k, m;
  int entries = order == 2 ? NALL : count;
  REAL f[MAXMEXPR+MAXCOORD*MAXCOORD], df[NALL], d[NALL], size[NALL], value;
  if ( good && !ef_compile(ex, n, count, 0, &plain) ) printf("@! %s compiles only with derivatives\n", name);
  for ( i = 0 ; i < n ; i++ )
  { int errors = 0, declined = 0, hidden = 0, extreme = 0, steep = 0, missed = 0;
    REAL worst = 0, slope[NALL];
    if ( good )
      for ( m = 0 ; m < npoints ; m++ )
      { REAL *x = points[m], bad = 0;
        int wide = 0, finite, has = tree_all(ex[i], x, &value, d, count), ran = run_all(tape, plain, n, i, count, x, f, df);
        if ( ran < 0 && missed++ < 2 ) printf("@! %s derivative tape has another value at %.17g %.17g %.17g\n", name,
               (double)x[0], (double)x[1], (double)x[2]);
        if ( n > 1 && !ran ) continue;
        if ( !has )
        { errors++;
          if ( !ran ) continue;
          whole_chain(ex[i], x, slope, size);
          if ( !failed && moved ) { steep++; continue; }
          if ( missed++ < 2 )
            printf("@! %s derivative at %.17g %.17g %.17g: tape %.17g, tree error\n", name, (double)x[0], (double)x[1],
                   (double)x[2], (double)f[i]);
          continue;
        }
        finite = value - value == 0;
        for ( k = 0 ; k < entries ; k++ ) finite &= d[k] - d[k] == 0;
        for ( k = 0 ; k < count ; k++ )
        { wide |= fabs(x[k]) > 1e100 || (x[k] != 0 && fabs(x[k]) < 1e-100);
        }
        if ( !ran ) { declined += finite && !wide; continue; }
        if ( !finite )
        { whole_chain(ex[i], x, slope, size);
          if ( wide || above ) extreme++;
          else if ( !failed && moved && gap(df, slope, size, entries) <= 1e-13 ) steep++;
          else if ( hidden++ < 2 )
            printf("@! %s derivative at %.17g %.17g %.17g: tape value %.17g, tree %.17g, first derivatives %g %g %g\n", name,
                   (double)x[0], (double)x[1], (double)x[2], (double)f[i], (double)value, (double)d[0], (double)d[1], (double)d[2]);
          continue;
        }
        bad = gap(df, d, NULL, entries);
        if ( bad > 1e-13 )
        { whole_chain(ex[i], x, slope, size);
          bad = gap(df, d, size, entries);
          if ( bad > 1e-13 && moved )
          { REAL other = gap(df, slope, size, entries);
            if ( other < bad ) { bad = other; if ( bad <= 1e-13 ) steep++; }
          }
          wide |= tiny | above;
        }
        if ( wide && bad > 1e-13 ) { extreme++; continue; }
        if ( bad > 1e-13 && worst <= 1e-13 )
          for ( k = 0 ; k < entries ; k++ )
            if ( df[k] != d[k] ) printf("@! %s derivative %d at %.17g %.17g %.17g: tape %.17g, tree %.17g, chain %.17g, size %.3g, moved %d\n", name, k,
                   (double)x[0], (double)x[1], (double)x[2], (double)df[k], (double)d[k], (double)slope[k], (double)size[k], moved);
        if ( bad > worst ) worst = bad;
      }
    printf("@%c %s%s%d %d %s %d %.3g %d %d %d %d %d %d\n", order == 2 ? 's' : 'd', name, n > 1 ? "+" : ".", i, good,
           good ? "-" : node ? tokname(node) : "size", npoints, (double)worst, errors, declined, hidden, extreme, steep, missed);
  }
  if ( good ) compare_many(name, tape, n, count, order);
  if ( good && order == 1 )
  { struct ef_tape *all[3];
    all[0] = plain; all[1] = tape;
    ef_compile(ex, n, count, 2, &all[2]);
    printf("@n %s %d %d %d", name, ef_length(plain), ef_length(tape), all[2] ? ef_length(all[2]) : 0);
    if ( getenv("EVOLVER_FORMULA_TIME") ) timing(ex, n, all);
    printf("\n");
    ef_free(all[2]);
  }
  if ( good ) ef_free(plain);
  ef_free(tape);
}

static void compare_orders(char *name, struct expnode **ex, int n)
{ compare(name, ex, n);
  compare_slopes(name, ex, n);
  order = 2;
  compare_slopes(name, ex, n);
  order = 1;
}

/* The formulas of one owner, one by one and together. */
static void owner(char *kind, int number, struct expnode **ex, int max)
{ struct expnode *all[MAXMEXPR+MAXCOORD*MAXCOORD];
  char name[100];
  int i, n = 0;
  for ( i = 0 ; i < max ; i++ )
    if ( ex[i] && ex[i]->start ) all[n++] = ex[i];
  for ( i = 0 ; i < n ; i++ )
  { sprintf(name, "%s%d/%d", kind, number, i);
    compare_orders(name, all+i, 1);
  }
  sprintf(name, "%s%d", kind, number);
  if ( n > 1 ) compare_orders(name, all, n);
}

/* facet_vector_integral_hess() as it was before the closed form: the sum over the products of components */
static REAL product_hess(struct qinfo *f_info)
{ int m,i,j,k;
  REAL value = 0.0;
  REAL val[MAXCOORD];
  REAL derivs[MAXCOORD][MAXCOORD];
  REAL sum;
  REAL cross0[MAXCOORD],cross1[MAXCOORD];
  MAT3D(second,MAXCOORD,MAXCOORD,MAXCOORD);
  REAL *s1 = f_info->sides[0][0];
  REAL *s2 = f_info->sides[0][1];
  int p,q,r,s;
  REAL sign = (get_fattr(f_info->id) & NEGBOUNDARY) ? -1.0 : 1.0;
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL weight = sign*gauss2Dwt[m];
    f_info->gauss_pt[m][2*SDIM] = m; /* kludge for attr interpolation. */
    for ( j = 0 ; j < SDIM ; j++ )
      eval_second(mi->expr[j],f_info->gauss_pt[m],SDIM,val+j,
                                              derivs[j],second[j],f_info->id);
    value += weight*SDIM_dot(val,f_info->normal);
    cross_prod(val,f_info->sides[0][0],cross0);
    cross_prod(val,f_info->sides[0][1],cross1);
    for ( k = 0 ; k < SDIM ; k++ )
    { for ( sum = 0.0, j = 0 ; j < SDIM ; j++ )
          sum += derivs[j][k]*f_info->normal[j];
      f_info->grad[0][k] += weight*(gauss2Dpt[m][0]*sum
                    + cross1[k] - cross0[k])/2;
      f_info->grad[1][k] += weight*(gauss2Dpt[m][1]*sum
                    - cross1[k])/2;
      f_info->grad[2][k] += weight*(gauss2Dpt[m][2]*sum
                    + cross0[k])/2;
    }
    for ( r = 0 ; r < FACET_VERTS ; r++ )
      for ( s = 0 ; s < FACET_VERTS ; s++ )
        for ( p = 0 ; p < SDIM ; p++ )
          for ( q = 0 ; q < SDIM ; q++ )
            { sum = 0.0;
              for ( i = 0 ; i < 3 ; i++ )
               { REAL tmp;
                 j = (i+1)%3;
                 k = (j+1)%3;

                 if ( (r==1) && (p==i) )
                  { sum += s2[j]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==2) && (q==j) ) sum += val[k];
                    if ( (s==0) && (q==j) ) sum -= val[k];
                  }
                 if ( (r==0) && (p==i) )
                  { sum -= s2[j]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==2) && (q==j) ) sum -= val[k];
                    if ( (s==0) && (q==j) ) sum += val[k];
                  }

                 if ( (r==2) && (p==j) )
                  { sum += s1[i]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==1) && (q==i) ) sum += val[k];
                    if ( (s==0) && (q==i) ) sum -= val[k];
                  }
                 if ( (r==0) && (p==j) )
                  { sum -= s1[i]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==1) && (q==i) ) sum -= val[k];
                    if ( (s==0) && (q==i) ) sum += val[k];
                  }

                 if ( (s==1) && (q==i) ) sum += s2[j]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==0) && (q==i) ) sum -= s2[j]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==2) && (q==j) ) sum += s1[i]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==0) && (q==j) ) sum -= s1[i]*gauss2Dpt[m][r]*derivs[k][p];
                 tmp = s1[i]*s2[j]*gauss2Dpt[m][r]*gauss2Dpt[m][s];
                 sum += tmp*second[k][p][q];
              }
              f_info->hess[r][s][p][q] += weight * sum/2;
              sum = 0.0;
              for ( i = 0 ; i < 3 ; i++ )
               { REAL tmp;
                 j = (i+2)%3;
                 k = (j+2)%3;
                 if ( (r==1) && (p==i) )
                  { sum += s2[j]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==2) && (q==j) ) sum += val[k];
                    if ( (s==0) && (q==j) ) sum -= val[k];
                  }
                 if ( (r==0) && (p==i) )
                  { sum -= s2[j]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==2) && (q==j) ) sum -= val[k];
                    if ( (s==0) && (q==j) ) sum += val[k];
                  }
                 if ( (r==2) && (p==j) )
                  { sum += s1[i]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==1) && (q==i) ) sum += val[k];
                    if ( (s==0) && (q==i) ) sum -= val[k];
                  }
                 if ( (r==0) && (p==j) )
                  { sum -= s1[i]*gauss2Dpt[m][s]*derivs[k][q];
                    if ( (s==1) && (q==i) ) sum -= val[k];
                    if ( (s==0) && (q==i) ) sum += val[k];
                  }
                 if ( (s==1) && (q==i) ) sum += s2[j]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==0) && (q==i) ) sum -= s2[j]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==2) && (q==j) ) sum += s1[i]*gauss2Dpt[m][r]*derivs[k][p];
                 if ( (s==0) && (q==j) ) sum -= s1[i]*gauss2Dpt[m][r]*derivs[k][p];
                 tmp = s1[i]*s2[j]*gauss2Dpt[m][r]*gauss2Dpt[m][s];
                 sum += tmp*second[k][p][q];
              }
              f_info->hess[r][s][p][q] -= weight * sum/2;
            }
     }

  return value/2;
}

static REAL uniform(REAL size)
{ static unsigned int state = 12345;
  state = state*1103515245u + 12345u;
  return size*((state >> 8)/8388608.0 - 1);
}

static __attribute__((noinline)) int guarded_hess(struct qinfo *info, int way, REAL *value)
{ struct thread_data *td = GET_THREAD_DATA;
  REAL * volatile top = td->stack_top;
  volatile int spot = td->frame_spot, flag = iterate_flag;
  catching = 1;
  if ( __builtin_setjmp(landing) )
  { catching = 0;
    td = GET_THREAD_DATA;
    td->stack_top = top;
    td->frame_spot = spot;
    iterate_flag = flag;
    return 0;
  }
  *value = way == 0 ? facet_vector_integral_hess(info) : way == 1 ? product_hess(info) :
           way == 2 ? facet_vector_integral_grad(info) : facet_vector_integral(info);
  catching = 0;
  return 1;
}

/* The closed form against that sum, on random facets, and the value and gradient of the other two functions. One line "@h": name, facets, those with an error, largest difference in
   the value, gradient and Hessian, relative to the largest element of each. */
static void compare_hess(int number)
{ static struct qinfo info;
  REAL ****made[2], gradient[4][3][3], value[4], worst[3] = {0, 0, 0};
  int facets = 0, errors = 0, turn, i, j, m, p, q, way;
  facet_id f_id;
  f_id = web.skel[FACET].used;
  if ( !valid_id(f_id) ) return;
  q_info_init(&info, METHOD_HESSIAN);
  info.id = f_id;
  info.method = number;
  made[0] = dmatrix4(3, 3, 3, 3);
  made[1] = dmatrix4(3, 3, 3, 3);
  for ( turn = 0 ; turn < 600 ; turn++ )
  { REAL size = turn%3 == 0 ? 0.1 : turn%3 == 1 ? 1 : 3, middle[3];
    volatile int good = 1;
    REAL top[3] = {0, 0, 0}, off[3] = {0, 0, 0};
    for ( j = 0 ; j < 3 ; j++ ) middle[j] = uniform(2);
    for ( i = 0 ; i < 3 ; i++ )
    { info.x[i] = info.xx[i];
      for ( j = 0 ; j < 3 ; j++ ) info.x[i][j] = middle[j] + uniform(size);
    }
    for ( j = 0 ; j < 3 ; j++ )
    { info.sides[0][0][j] = info.x[1][j] - info.x[0][j];
      info.sides[0][1][j] = info.x[2][j] - info.x[0][j];
      for ( m = 0 ; m < gauss2D_num ; m++ )
        for ( info.gauss_pt[m][j] = 0, i = 0 ; i < 3 ; i++ ) info.gauss_pt[m][j] += gauss2Dpt[m][i]*info.x[i][j];
    }
    cross_prod(info.sides[0][0], info.sides[0][1], info.normal);
    for ( way = 0 ; way < 4 && good ; way++ )
    { info.hess = made[way&1];
      for ( i = 0 ; i < 3 ; i++ )
        for ( p = 0 ; p < 3 ; p++ )
        { info.grad[i][p] = 0;
          if ( way < 2 ) for ( j = 0 ; j < 3 ; j++ ) for ( q = 0 ; q < 3 ; q++ ) info.hess[i][j][p][q] = 0;
        }
      good = guarded_hess(&info, way, value+way);
      for ( i = 0 ; i < 3 ; i++ ) for ( p = 0 ; p < 3 ; p++ ) gradient[way][i][p] = info.grad[i][p];
    }
    facets++;
    if ( !good ) { errors++; continue; }
#define SEEN(k,a,b) { REAL u = fabs(a), w = fabs((a)-(b)); if ( u > top[k] ) top[k] = u; if ( !(w <= off[k]) ) off[k] = w; }
    for ( way = 0 ; way < 4 ; way++ ) SEEN(0, value[1], value[way])
    for ( i = 0 ; i < 3 ; i++ )
      for ( p = 0 ; p < 3 ; p++ )
      { SEEN(1, gradient[1][i][p], gradient[0][i][p])
        SEEN(1, gradient[1][i][p], gradient[2][i][p])
        for ( j = 0 ; j < 3 ; j++ ) for ( q = 0 ; q < 3 ; q++ ) SEEN(2, made[1][i][j][p][q], made[0][i][j][p][q])
      }
    /* the terms of the value can cancel */
    if ( top[1]*size > top[0] ) top[0] = top[1]*size;
    for ( i = 0 ; i < 3 ; i++ ) if ( !(off[i] <= worst[i]*top[i]) && off[i] > 0 ) worst[i] = off[i]/top[i];
  }
  info.hess = NULL;
  printf("@h %s %d %d %.3g %.3g %.3g\n", METH_INSTANCE(number)->name, facets, errors, (double)worst[0], (double)worst[1], (double)worst[2]);
}

void __wrap_do_dump(char *name)
{ int i;
  if ( name == NULL || strcmp(name, "@@formulas") ) { __real_do_dump(name); return; }
  make_points();
  for ( i = 0 ; i < web.maxcon ; i++ )
  { struct constraint *c = GETCONSTR(i);
    if ( !(c->attr & IN_USE) ) continue;
    owner("constraint", i, &c->formula, 1);
    owner("constraint-energy", i, c->envect, MAXCONCOMP);
    owner("constraint-content", i, c->convect, MAXCONCOMP);
  }
  for ( i = 0 ; i < web.bdrymax ; i++ )
  { struct boundary *b = web.boundaries + i;
    if ( !(b->attr & IN_USE) ) continue;
    owner("boundary", i, b->coordf, MAXCOORD);
    owner("boundary-energy", i, b->envect, MAXCOORD);
    owner("boundary-content", i, b->convect, MAXCOORD);
  }
  for ( i = LOW_INST ; i < meth_inst_count ; i++ )
  { char kind[200];
    if ( METH_INSTANCE(i)->flags & Q_DELETED ) continue;
    sprintf(kind, "%.60s:", METH_INSTANCE(i)->name);
    owner(kind, i, METH_INSTANCE(i)->expr, MAXMEXPR);
    if ( web.modeltype == LINEAR && basic_gen_methods[METH_INSTANCE(i)->gen_method].hessian == facet_vector_integral_hess )
      compare_hess(i);
  }
  printf("@done\n");
}
