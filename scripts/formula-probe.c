/* Compares compiled formulas with eval() for scripts/formula-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=do_dump --wrap=kb_error. The command
   dump "@@formulas" then runs every formula of the constraints, boundaries and method instances through ef_run() and
   eval(), at vertices of the surface, at points near them and at a grid of difficult arguments. Several formulas of one
   owner are compiled together too. One line for each formula, "@f" and:
     name  compiled  refused-node  points  same-bits  largest-relative-difference  tree-errors  declined  hidden  overflow
     missed
   declined: ef_run() returned 0 where the tree has a finite value. hidden: a value where the tree has inf or NaN. overflow: the same, with an argument above 1e100.
   missed: a value where the tree raises an error. */
#include "include.h"
#include "ytab.h"
#include "evalfast.h"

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

/* 1 and the value, or 0 if the tree raises an error. */
static __attribute__((noinline)) int tree(struct expnode *ex, REAL *x, REAL *value)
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
  *value = eval(ex, x, NULLID, NULL);
  catching = 0;
  return 1;
}

/* The largest term behind the value of a node: the sum of the sizes of the terms of a sum, through factors too.
   A value that cancels, as in b*(1 - sqrt(...)) on a wall, is only accurate relative to this. */
static REAL size_of(struct expnode *ex, struct treenode *node, REAL *x)
{ struct treenode *first = node, *last = ex->start;
  struct expnode part = *ex;
  REAL value = 0;
  if ( node->type == PLUS_NODE || node->type == MINUS_NODE || node->type == EQUATE_NODE )
    return size_of(ex, node+node->left, x) + size_of(ex, node+node->right, x);
  if ( node->type == TIMES_NODE ) return size_of(ex, node+node->left, x)*size_of(ex, node+node->right, x);
  if ( node->type == CHS_NODE ) return size_of(ex, node+node->left, x);
  while ( first->left ) first += first->left;
  while ( last->type != FINISHED_NODE ) last++;
  part.start = (struct treenode *)calloc(node-first+4, sizeof(struct treenode));
  part.start[1] = ex->start[1];
  memcpy(part.start+2, first, (node-first+1)*sizeof(struct treenode));
  part.start[node-first+3] = *last;
  part.root = part.start + (node-first+2);
  tree(&part, x, &value);
  free(part.start);
  return fabs(value);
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
  }
  sprintf(name, "%s%d", kind, number);
  if ( n > 1 ) compare(name, all, n);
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
