/* Checks the derivatives of the gap energy for scripts/gap-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap=do_dump. The command
   dump "@@gap" then compares, for every edge on a convex constraint, the gradient of gap_edge() with differences of its
   value and its Hessian with differences of its gradient, and prints one line. For edges along the wall, where the energy
   has a kink in space but not on the wall, it compares the Hessian on the wall with differences of the energy there. */
#include "include.h"

void __real_do_dump(char *);

static edge_id edge;
static vertex_id ends[2];
static struct constraint *wall;

static REAL energy(REAL x[2][MAXCOORD], REAL grad[2][MAXCOORD], REAL ****hess)
{ REAL s[MAXCOORD], *px[2], *pg[2];
  int i;
  for ( i = 0 ; i < 2 ; i++ ) { px[i] = x[i]; pg[i] = grad ? grad[i] : NULL; }
  for ( i = 0 ; i < SDIM ; i++ ) s[i] = x[1][i] - x[0][i];
  if ( grad ) memset(grad, 0, 2*MAXCOORD*sizeof(REAL));
  return gap_edge(edge, ends, px, s, 0, 1.0, grad ? pg : NULL, hess);
}

/* fourth-order difference of a gradient component or, for b < 0, of the energy */
static REAL slope(REAL x0[2][MAXCOORD], int a, int i, int b, int j, REAL h)
{ static const REAL at[4] = {-2, -1, 1, 2}, w[4] = {1, -8, 8, -1};
  REAL sum = 0;
  int n;
  for ( n = 0 ; n < 4 ; n++ )
  { REAL x[2][MAXCOORD], g[2][MAXCOORD], e;
    memcpy(x, x0, sizeof(x));
    x[a][i] += at[n]*h;
    e = energy(x, b < 0 ? NULL : g, NULL);
    sum += w[n]*(b < 0 ? e : g[b][j]);
  }
  return sum/(12*h);
}

/* energy after moving both ends along two tangents each, and back to the wall along the first gradients */
static REAL on_wall(REAL x0[2][MAXCOORD], REAL tan[2][2][MAXCOORD], REAL n[2][MAXCOORD], REAL *u)
{ REAL x[2][MAXCOORD], f, g[MAXCOORD], d;
  int a, i, k;
  for ( a = 0 ; a < 2 ; a++ )
  { for ( i = 0 ; i < SDIM ; i++ ) x[a][i] = x0[a][i] + u[2*a]*tan[a][0][i] + u[2*a+1]*tan[a][1][i];
    for ( k = 0 ; k < 8 ; k++ )
    { eval_all(wall->formula, x[a], SDIM, &f, g, edge);
      d = SDIM_dot(g, n[a]);
      for ( i = 0 ; i < SDIM ; i++ ) x[a][i] -= f/d*n[a][i];
    }
  }
  return energy(x, NULL, NULL);
}

static REAL compare_on_wall(REAL x[2][MAXCOORD], REAL grad[2][MAXCOORD], REAL ****hess, REAL size, REAL *low)
{ REAL n[2][MAXCOORD], tan[2][2][MAXCOORD], f, worst = 0, big = 0, h = 2e-3*size, exact[4][4], ff[2];
  MAT2D(second, MAXCOORD, MAXCOORD);
  int a, b, i, j, p, q;
  for ( a = 0 ; a < 2 ; a++ )
  { REAL len;
    eval_second(wall->formula, x[a], SDIM, &f, n[a], second, edge);
    ff[a] = SDIM_dot(n[a], n[a]);
    for ( i = 0, j = 0 ; i < SDIM ; i++ ) if ( fabs(n[a][i]) < fabs(n[a][j]) ) j = i;
    for ( i = 0 ; i < SDIM ; i++ ) tan[a][0][i] = (i == j) - n[a][j]*n[a][i]/ff[a];
    len = sqrt(SDIM_dot(tan[a][0], tan[a][0]));
    for ( i = 0 ; i < SDIM ; i++ ) tan[a][0][i] /= len;
    cross_prod(n[a], tan[a][0], tan[a][1]);
    for ( i = 0 ; i < SDIM ; i++ ) tan[a][1][i] /= sqrt(ff[a]);
  }
  for ( a = 0 ; a < 2 ; a++ )
  { eval_second(wall->formula, x[a], SDIM, &f, n[a], second, edge);
    for ( b = 0 ; b < 2 ; b++ )
      for ( p = 0 ; p < 2 ; p++ )
        for ( q = 0 ; q < 2 ; q++ )
        { REAL sum = 0, bend = 0;
          for ( i = 0 ; i < SDIM ; i++ )
            for ( j = 0 ; j < SDIM ; j++ )
            { sum += tan[a][p][i]*hess[a][b][i][j]*tan[b][q][j];
              bend += tan[a][p][i]*second[i][j]*tan[a][q][j];
            }
          if ( a == b ) sum -= SDIM_dot(grad[a], n[a])/ff[a]*bend;  /* as fill_grad() does */
          exact[2*a+p][2*b+q] = sum;
        }
  }
  *low = 0;
  for ( i = 0 ; i < 4 ; i++ )
    for ( j = 0 ; j < 4 ; j++ )
    { static const REAL at[4] = {-2, -1, 1, 2}, w[4] = {1, -8, 8, -1};
      REAL sum = 0;
      for ( p = 0 ; p < 4 ; p++ )
        for ( q = 0 ; q < 4 ; q++ )
        { REAL u[4] = {0, 0, 0, 0};
          u[i] += at[p]*h;
          u[j] += at[q]*h;
          sum += w[p]*w[q]*on_wall(x, tan, n, u);
        }
      sum /= 144*h*h;
      if ( fabs(sum) > big ) big = fabs(sum);
      if ( fabs(sum - exact[i][j]) > worst ) worst = fabs(sum - exact[i][j]);
      if ( (i == j) && (exact[i][i] < *low) ) *low = exact[i][i];
    }
  *low /= big;
  return worst/big;
}

void __wrap_do_dump(char *name)
{ REAL worst_g = 0, worst_h = 0, worst_t = 0, worst_w = 0, worst_low = 0, worst_same = 0, biggest = 0;
  int plain = 0, along = 0, seams = 0;
  if ( name == NULL || strcmp(name, "@@gap") ) { __real_do_dump(name); return; }
  FOR_ALL_EDGES(edge)
  { REAL x[2][MAXCOORD], grad[2][MAXCOORD], s[MAXCOORD], g[MAXCOORD], f, size, big = 0, bigg = 0, big_h = 0, h, low;
    REAL off_g = 0, off_h = 0, off_t = 0;
    REAL kept[2][MAXCOORD], *force[2], near_zero = 1, value;
    conmap_t *map = get_e_constraint_map(edge);
    int a, b, i, j;
    MAT4D(hess, 2, 2, MAXCOORD, MAXCOORD);
    if ( !gap_applies(edge) ) continue;
    wall = get_constraint(map[1]);
    ends[0] = get_edge_tailv(edge);
    ends[1] = get_edge_headv(edge);
    for ( a = 0 ; a < 2 ; a++ )
      for ( i = 0 ; i < SDIM ; i++ ) x[a][i] = get_coord(ends[a])[i];
    memset(hess[0][0][0], 0, 4*MAXCOORD*MAXCOORD*sizeof(REAL));
    value = energy(x, grad, hess);
    for ( i = 0 ; i < SDIM ; i++ ) s[i] = x[1][i] - x[0][i];
    size = sqrt(SDIM_dot(s, s));
    for ( a = 0 ; a < 2 ; a++ )
    { eval_all(wall->formula, x[a], SDIM, &f, g, edge);
      f = fabs(SDIM_dot(s, g))/size/sqrt(SDIM_dot(g, g));
      if ( f < near_zero ) near_zero = f;
    }

    /* the built-in energy and force of the same edge */
    for ( a = 0 ; a < 2 ; a++ )
    { force[a] = get_force(ends[a]);
      for ( i = 0 ; i < SDIM ; i++ ) { kept[a][i] = force[a][i]; force[a][i] = 0; }
    }
    constr_springs(edge);
    { REAL plain_grad[2][MAXCOORD], before = web.spring_energy;
      REAL e = energy(x, plain_grad, NULL);
      web.spring_energy = 0;
      constr_spring_energy(edge);
      if ( fabs(web.spring_energy - e) > worst_same ) worst_same = fabs(web.spring_energy - e);
      web.spring_energy = before;
      if ( fabs(value - e) > worst_same ) worst_same = fabs(value - e);
      for ( a = 0 ; a < 2 ; a++ )
        for ( i = 0 ; i < SDIM ; i++ )
        { if ( !(fabs(force[a][i] + plain_grad[a][i]) <= worst_same) ) worst_same = fabs(force[a][i] + plain_grad[a][i]);
          force[a][i] = kept[a][i];
        }
    }
    for ( a = 0 ; a < 2 ; a++ )
      for ( b = 0 ; b < 2 ; b++ )
        for ( i = 0 ; i < SDIM ; i++ )
          for ( j = 0 ; j < SDIM ; j++ )
          { if ( fabs(hess[a][b][i][j]) > big ) big = fabs(hess[a][b][i][j]);
            if ( !(fabs(hess[a][b][i][j] - hess[b][a][j][i]) <= off_t) ) off_t = fabs(hess[a][b][i][j] - hess[b][a][j][i]);
          }
    if ( !(big <= biggest) ) biggest = big;
    if ( size == 0 || web.spring_constant == 0 ) continue;

    if ( near_zero < 1e-8 )
    { REAL off = compare_on_wall(x, grad, hess, size, &low);
      along++;
      if ( !(off <= worst_w) ) worst_w = off;
      if ( low < worst_low ) worst_low = low;
      continue;
    }
    if ( near_zero < 0.01 ) continue;   /* the differences would reach the kink */
    h = 1e-3*size;
    for ( a = 0 ; a < 2 ; a++ )
      for ( i = 0 ; i < SDIM ; i++ )
      { REAL d = slope(x, a, i, -1, 0, h);
        if ( fabs(grad[a][i]) > bigg ) bigg = fabs(grad[a][i]);
        if ( !(fabs(d - grad[a][i]) <= off_g) ) off_g = fabs(d - grad[a][i]);
        for ( b = 0 ; b < 2 ; b++ )
          for ( j = 0 ; j < SDIM ; j++ )
          { d = slope(x, a, i, b, j, h);
            if ( fabs(d) > big_h ) big_h = fabs(d);
            if ( !(fabs(d - hess[a][b][i][j]) <= off_h) ) off_h = fabs(d - hess[a][b][i][j]);
          }
      }
    if ( strstr(wall->name ? wall->name : "", "seam") )
    { /* no difference across the seam; the Hessian must stay moderate */
      if ( big*size*size > 50*value ) seams++;
      plain++;
      continue;
    }
    plain++;
    if ( !(off_g/bigg <= worst_g) ) worst_g = off_g/bigg;
    if ( !(off_h/big_h <= worst_h) ) worst_h = off_h/big_h;
    if ( !(off_t/big <= worst_t) ) worst_t = off_t/big;
  }
  printf("\n@gap %d %d %.3g %.3g %.3g %.3g %.3g %.3g %.3g %d\n", plain, along, (double)worst_g, (double)worst_h, (double)worst_t,
         (double)worst_w, (double)worst_low, (double)worst_same, (double)biggest, seams);
}
