/* Compares compiled formulas with eval() for scripts/formula-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=do_dump --wrap=kb_error. The command
   dump "@@formulas" then runs every formula of the constraints, boundaries and method instances through ef_run() and
   eval(), at vertices of the surface, at points near them and at a grid of difficult arguments. Several formulas of one
   owner are compiled together too. One line for each formula, "@f" and:
     name  compiled  refused-node  points  same-bits  largest-relative-difference  tree-errors  declined  hidden  overflow
     missed
   declined: ef_run() returned 0 where the tree has a finite value. hidden: a value where the tree has inf or NaN. overflow: the same, with an argument above 1e100.
   missed: a value where the tree raises an error.
   One line for each formula, "@d", does the same for the first derivatives against eval_all():
     name  compiled  refused-node  points  largest-relative-difference  tree-errors  declined  hidden  extreme  steep  missed
   extreme: a difference with an argument above 1e100 or below 1e-100, or with a negative power below 1e-290 in the tree:
   there squares lose digits or overflow. Also with a value or a term of the chain rule above 1e300, where the tree
   overflows. eval_all() can also raise or miss an error where a rounded value is on the other side of a limit.
   eval_all() does not round sinh, cosh and negative powers as eval() does, and a steep formula magnifies that. ef_run() has
   the values of eval(). Where the two trees differ in a value, the derivative may agree instead with the chain rule at the
   values of eval(), with the partials of each operation from eval_all().
   One line for each set of formulas, "@n": name  instructions-for-values  instructions-with-derivatives, and with
   EVOLVER_FORMULA_TIME set the ns for one run of each tape and of eval() and eval_all(). */
#include "include.h"
#include "ytab.h"
#include "evalfast.h"
#include <time.h>

void __real_do_dump(char *);
void __real_kb_error(int, char *, int);

#define NPAR (2*MAXCOORD)
#define MAXPOINTS 1500
static REAL points[MAXPOINTS][NPAR];
static int npoints;
static int catching;
static void *landing[5];

void __wrap_kb_error(int number, char *text, int mode)
{ if ( !catching ) __real_kb_error(number, text, mode);
  else if ( mode != WARNING ) __builtin_longjmp(landing, 1);
}

/* 1 and the value, or 0 if the tree raises an error. With slope not NULL also the derivatives, from eval_all(). */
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
  if ( slope ) eval_all(ex, x, count, value, slope, NULLID);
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
  { REAL d[NPAR], other;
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

/* The chain rule at the values of eval(), and with the absolute value of every product: the largest terms behind the
   derivatives. The partials of one operation are found by eval_all() on a tree with only this operation. */
static void chain(struct expnode *ex, struct treenode *node, REAL *x, REAL *slope, REAL *size)
{ struct treenode one[7], *a = node->left ? node+node->left : NULL, *b = node->right ? node+node->right : NULL;
  struct expnode part = *ex;
  REAL da[NPAR], db[NPAR], sa[NPAR], sb[NPAR], arg[2] = {0, 0}, d[2] = {0, 0}, value, more = 1;
  int k, n = 2, vary = 0;
  for ( k = 0 ; k < NPAR ; k++ ) slope[k] = size[k] = da[k] = db[k] = sa[k] = sb[k] = 0;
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
  for ( k = 0 ; k < NPAR ; k++ ) vary |= sb[k] != 0;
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
  for ( k = 0 ; k < NPAR ; k++ ) if ( !(sa[k] < 1e300) || !(sb[k] < 1e300) ) above = 1;
  if ( !tree_all(&part, arg, &value, d, 2) ) { failed = 1; return; }
  if ( node->type == DIVIDE_NODE || node->type == INV_NODE )
  { /* the square of the divisor can overflow where the derivative does not */
    REAL q = node->type == INV_NODE ? 1/arg[0] : arg[0]/arg[1], v = node->type == INV_NODE ? arg[0] : arg[1];
    REAL *dv = node->type == INV_NODE ? da : db, *sv = node->type == INV_NODE ? sa : sb;
    for ( k = 0 ; k < NPAR ; k++ )
    { slope[k] = (node->type == INV_NODE ? 0 : da[k]/v) - q*dv[k]/v;
      size[k] = (node->type == INV_NODE ? 0 : sa[k]/fabs(v)) + fabs(q)*sv[k]/fabs(v);
    }
    return;
  }
  for ( k = 0 ; k < NPAR ; k++ ) slope[k] = (sa[k] && d[0] ? d[0]*da[k] : 0) + (sb[k] && d[1] ? d[1]*db[k] : 0);
  if ( node->type == SINH_NODE || node->type == COSH_NODE ) d[0] = cosh(arg[0]);  /* differences of exponentials */
  if ( node->type == INTPOW_NODE )
  { if ( node->op1.intpow < 0 && fabs(d[0]) < 1e-290 ) tiny = 1;
    if ( abs(node->op1.intpow) > 100 ) more = abs(node->op1.intpow)/100.;  /* the tree rounds once for each factor */
  }
  for ( k = 0 ; k < NPAR ; k++ ) size[k] = more*((sa[k] && d[0] ? fabs(d[0])*sa[k] : 0) + (sb[k] && d[1] ? fabs(d[1])*sb[k] : 0));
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
  for ( k = 0 ; k < NPAR ; k++ ) if ( !(size[k] < 1e300) ) above = 1;
}

static double clock_ns(void)
{ struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return 1e9*t.tv_sec + t.tv_nsec;
}

/* ns for one evaluation of all formulas at the vertices: tape, tape with derivatives, eval(), eval_all() */
static void timing(struct expnode **ex, int n, struct ef_tape **tape)
{ REAL f[MAXMEXPR+MAXCOORD*MAXCOORD], df[(MAXMEXPR+MAXCOORD*MAXCOORD)*NPAR];
  int first = npoints > 600 ? 600 : 0, kind, rep, i, m;
  for ( kind = 0 ; kind < 4 ; kind++ )
  { double best = 1e30;
    for ( rep = 0 ; rep < 400 ; rep++ )
    { double t = clock_ns();
      for ( m = first ; m < npoints ; m += 2 )
        if ( kind < 2 ) ef_run(tape[kind], points[m], f, kind ? df : NULL, NULL);
        else for ( i = 0 ; i < n ; i++ ) tree_all(ex[i], points[m], f+i, kind == 2 ? NULL : df, 2*SDIM);
      t = (clock_ns() - t)/((npoints-first+1)/2);
      if ( t < best ) best = t;
    }
    printf(" %.0f", best);
  }
}

static void compare_slopes(char *name, struct expnode **ex, int n)
{ struct ef_tape *tape, *plain;
  int count = 2*SDIM, good = ef_compile(ex, n, count, 1, &tape), node = ef_refused_node, i, k, m;
  REAL f[MAXMEXPR+MAXCOORD*MAXCOORD], df[(MAXMEXPR+MAXCOORD*MAXCOORD)*NPAR], d[NPAR], size[NPAR], value;
  for ( i = 0 ; i < n ; i++ )
  { int errors = 0, declined = 0, hidden = 0, extreme = 0, steep = 0, missed = 0;
    REAL worst = 0, slope[NPAR];
    if ( good )
      for ( m = 0 ; m < npoints ; m++ )
      { REAL *x = points[m], bad = 0;
        int wide = 0, finite, has = tree_all(ex[i], x, &value, d, count), ran = ef_run(tape, x, f, df, NULL);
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
        for ( k = 0 ; k < count ; k++ )
        { finite &= d[k] - d[k] == 0;
          wide |= fabs(x[k]) > 1e100 || (x[k] != 0 && fabs(x[k]) < 1e-100);
        }
        if ( !ran ) { declined += finite && !wide; continue; }
        if ( !finite )
        { whole_chain(ex[i], x, slope, size);
          if ( wide || above ) extreme++;
          else if ( !failed && moved && gap(df+i*count, slope, size, count) <= 1e-13 ) steep++;
          else if ( hidden++ < 2 )
            printf("@! %s derivative at %.17g %.17g %.17g: tape value %.17g, tree %.17g, first derivatives %g %g %g\n", name,
                   (double)x[0], (double)x[1], (double)x[2], (double)f[i], (double)value, (double)d[0], (double)d[1], (double)d[2]);
          continue;
        }
        bad = gap(df+i*count, d, NULL, count);
        if ( bad > 1e-13 )
        { whole_chain(ex[i], x, slope, size);
          bad = gap(df+i*count, d, size, count);
          if ( bad > 1e-13 && moved )
          { REAL other = gap(df+i*count, slope, size, count);
            if ( other < bad ) { bad = other; if ( bad <= 1e-13 ) steep++; }
          }
          wide |= tiny | above;
        }
        if ( wide && bad > 1e-13 ) { extreme++; continue; }
        if ( bad > 1e-13 && worst <= 1e-13 )
          for ( k = 0 ; k < count ; k++ )
            if ( df[i*count+k] != d[k] ) printf("@! %s derivative %d at %.17g %.17g %.17g: tape %.17g, tree %.17g, size %.3g\n", name, k,
                   (double)x[0], (double)x[1], (double)x[2], (double)df[i*count+k], (double)d[k], (double)size[k]);
        if ( bad > worst ) worst = bad;
      }
    printf("@d %s%s%d %d %s %d %.3g %d %d %d %d %d %d\n", name, n > 1 ? "+" : ".", i, good,
           good ? "-" : node ? tokname(node) : "size", npoints, (double)worst, errors, declined, hidden, extreme, steep, missed);
  }
  if ( good && ef_compile(ex, n, count, 0, &plain) )
  { struct ef_tape *both[2];
    both[0] = plain; both[1] = tape;
    printf("@n %s %d %d", name, ef_length(plain), ef_length(tape));
    if ( getenv("EVOLVER_FORMULA_TIME") ) timing(ex, n, both);
    printf("\n");
    ef_free(plain);
  }
  ef_free(tape);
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
    compare(name, all+i, 1);
    compare_slopes(name, all+i, 1);
  }
  sprintf(name, "%s%d", kind, number);
  if ( n > 1 )
  { compare(name, all, n);
    compare_slopes(name, all, n);
  }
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
  }
  printf("@done\n");
}
