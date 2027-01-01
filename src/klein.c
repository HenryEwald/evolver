/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/******************************************************************
* These functions calculate the length of an edge in the Klein
* model of the hyperbolic plane.
*/

#include "include.h"

/* Splits a number into two halves whose products are exact. */
#ifdef FLOAT128
#define SPLITTER 144115188075855873.0Q
#elif defined(LONGDOUBLE)
#define SPLITTER 4294967297.0L
#else
#define SPLITTER 134217729.0
#endif

/*****************************************************************
* Adds a*b to sum[0]+sum[1] with about twice the working precision.
*/
static void add_product(REAL a, REAL b, REAL *sum)
{ REAL t,ah,al,bh,bl,p,s,part;

  t = SPLITTER*a; ah = t - (t - a); al = a - ah;
  t = SPLITTER*b; bh = t - (t - b); bl = b - bh;
  p = a*b;
  s = sum[0] + p;
  part = s - sum[0];
  sum[1] += (sum[0] - (s - part)) + (p - part);
  sum[1] += ((ah*bh - p) + ah*bl + al*bh) + al*bl;
  sum[0] = s;
} // end add_product()

/*****************************************************************
* 1 - |x|^2, to all digits also near the unit sphere. Every point of
* the Klein model must be inside the sphere, so others are an error.
*/
static REAL klein_factor(REAL *x)
{ int i;
  REAL sum[2];

  sum[0] = 1.0; sum[1] = 0.0;
  for ( i = 0 ; i < SDIM ; i++ )
    add_product(-x[i],x[i],sum);
  sum[0] += sum[1];
  if ( !(sum[0] > 0.0) )  /* also for NaN */
     kb_error(2087,"Points outside unit disk in Klein model.\n",RECOVERABLE);
  return sum[0];
} // end klein_factor()

/*****************************************************************
* x.(y-x), to all digits
*/
static REAL klein_slope(REAL *x, REAL *y)
{ int i;
  REAL sum[2];

  sum[0] = sum[1] = 0.0;
  for ( i = 0 ; i < SDIM ; i++ )
  { add_product(x[i],y[i],sum);
    add_product(-x[i],x[i],sum);
  }
  return sum[0] + sum[1];
} // end klein_slope()

/***********************************************************************
* This function finds the length of an edge in the klein model of
* hyperbolic space, and adds its gradient if grads are given.
* With s = head-tail, a = 1-|head|^2 and b = 1-|tail|^2,
*    sinh(length)^2 = (b*|s|^2 + (tail.s)^2)/(a*b)
* has only positive terms, so short edges keep all their digits.
*/
static REAL klein_length_all(
  REAL *head,      /* coordinates of edge */
  REAL *tail,
  REAL *head_grad, /* gradients to add to, or NULL */
  REAL *tail_grad,
  REAL coeff       /* of the gradients */
)
{ int i;
  REAL side[MAXCOORD];
  REAL a = klein_factor(head);
  REAL b = klein_factor(tail);
  REAL ts = klein_slope(tail,head);
  REAL root;

  for ( i = 0 ; i < SDIM ; i++ )
    side[i] = head[i] - tail[i];
  root = sqrt(b*SDIM_dot(side,side) + ts*ts);

  if ( head_grad )
  { if ( root == 0.0 )
      kb_error(3107,"Zero length edge in Klein model.\n",WARNING);
    else
    { REAL hs = -klein_slope(head,tail);
      for ( i = 0 ; i < SDIM ; i++ )
      { head_grad[i] += coeff*(side[i] + hs*head[i]/a)/root;
        tail_grad[i] -= coeff*(side[i] + ts*tail[i]/b)/root;
      }
    }
  }
  return real_asinh(root/sqrt(a*b));
} // end klein_length_all()

REAL klein_length(
  REAL *head,      /* coordinates of edge */
  REAL *tail
)
{
  return klein_length_all(head,tail,NULL,NULL,0.0);
} // end klein_length()

/**********************************************************************
* This function finds the contribution to the gradient of the edge with
* endpoints tail and head at those endpoints.
* Actually, this adds neg grad to output.
*/
void klein_length_grad(
  REAL *head,
  REAL *tail,       /* coordinates of edge */
  REAL *head_grad, 
  REAL *tail_grad  /* gradients of head and tail */
)
{
  klein_length_all(head,tail,head_grad,tail_grad,-1.0);
} // end klein_length_grad()

/***********************************************************************
* The Klein lengths and areas are those of geodesic edges and facets
* between the vertices, so they are only for the linear model.
*/
void klein_init(int mode, struct method_instance *mi)
{
  if ( web.modeltype != LINEAR )
    kb_error(5907,"klein_length and klein_area methods only for LINEAR model.\n",
        RECOVERABLE);
} // end klein_init()

/***********************************************************************
* To be called before a change to another model, while the surface is
* still as it was, and after loading (with loaded nonzero).
*/
void klein_model_check(int loaded)
{ int k;
  int found = klein_metric_flag;

  if ( loaded && web.modeltype == LINEAR ) return;
  for ( k = LOW_INST ; k < meth_inst_count && !found ; k++ )
  { struct method_instance *mi = METH_INSTANCE(k);
    if ( !(mi->flags & Q_DELETED) && 
          (basic_gen_methods[mi->gen_method].init == klein_init) )
      found = 1;
  }
  if ( found )
    kb_error(5908,
"KLEIN_METRIC, klein_length and klein_area are only for the LINEAR model.\n",
        RECOVERABLE);
} // end klein_model_check()

/***********************************************************************
* Area of a geodesic triangle in the Klein model, and coeff times its
* gradient added to grad if that is not NULL. With a = 1-|x|^2 for each
* vertex, u = x1-x0 and w = x2-x0,
*    tan(area/2) = V/D,  D = sqrt(a0*a1*a2) + sum over the sides
*                            (1 - xj.xk)*sqrt(ai),
*    V^2 = sum of m_ij^2 - sum of t_ijk^2,
* where m = u^w and t = x0^u^w. D has only positive terms and V comes
* from the sides, so small facets keep their digits.
*/
static REAL klein_area_all(
  REAL **triangle,   /* the face */
  REAL **grad,       /* gradients to add to, or NULL */
  REAL coeff         /* of the gradients */
)
{ int i,j,k,v;
  REAL a[3],s[3],c[3];
  REAL u[MAXCOORD],w[MAXCOORD],p[MAXCOORD],gu[MAXCOORD],gw[MAXCOORD],g0[MAXCOORD];
  REAL m[MAXCOORD][MAXCOORD],q[MAXCOORD][MAXCOORD];  /* upper half */
  REAL *x0 = triangle[0];
  REAL vv,vol,d;

  for ( v = 0 ; v < 3 ; v++ )
  { a[v] = klein_factor(triangle[v]);
    s[v] = sqrt(a[v]);
  }
  for ( i = 0 ; i < SDIM ; i++ )
  { u[i] = triangle[1][i] - x0[i];
    w[i] = triangle[2][i] - x0[i];
    g0[i] = gu[i] = gw[i] = 0.0;
  }

  /* c[v] = 1 - x.y for the side opposite v */
  d = s[0]*s[1]*s[2];
  for ( v = 0 ; v < 3 ; v++ )
  { int vb = (v+1)%3, vc = (v+2)%3;
    for ( i = 0 ; i < SDIM ; i++ )
      p[i] = triangle[vb][i] - triangle[vc][i];
    c[v] = (a[vb] + a[vc] + SDIM_dot(p,p))/2;
    d += c[v]*s[v];
  }

  vv = 0.0;
  for ( i = 0 ; i < SDIM ; i++ )
    for ( j = i+1 ; j < SDIM ; j++ )
    { m[i][j] = u[i]*w[j] - u[j]*w[i];
      q[i][j] = 2*m[i][j];
      vv += m[i][j]*m[i][j];
    }
  for ( i = 0 ; i < SDIM ; i++ )
    for ( j = i+1 ; j < SDIM ; j++ )
      for ( k = j+1 ; k < SDIM ; k++ )
      { REAL t = x0[i]*m[j][k] - x0[j]*m[i][k] + x0[k]*m[i][j];
        vv -= t*t;
        q[j][k] -= 2*t*x0[i];
        q[i][k] += 2*t*x0[j];
        q[i][j] -= 2*t*x0[k];
        g0[i] -= 2*t*m[j][k];
        g0[j] += 2*t*m[i][k];
        g0[k] -= 2*t*m[i][j];
      }
  if ( !(vv > 0.0) ) return 0.0;  /* collapsed, no gradient */
  vol = sqrt(vv);

  if ( grad )
  { REAL dvol = coeff*2*d/(d*d + vv)/(2*vol);   /* of vv */
    REAL dd = -coeff*2*vol/(d*d + vv);          /* of d */

    for ( i = 0 ; i < SDIM ; i++ )
      for ( j = i+1 ; j < SDIM ; j++ )
      { gu[i] += q[i][j]*w[j];
        gu[j] -= q[i][j]*w[i];
        gw[j] += q[i][j]*u[i];
        gw[i] -= q[i][j]*u[j];
      }
    for ( i = 0 ; i < SDIM ; i++ )
    { grad[0][i] += dvol*(g0[i] - gu[i] - gw[i]);
      grad[1][i] += dvol*gu[i];
      grad[2][i] += dvol*gw[i];
    }
    for ( v = 0 ; v < 3 ; v++ )
    { int vb = (v+1)%3, vc = (v+2)%3;
      for ( i = 0 ; i < SDIM ; i++ )
        grad[v][i] -= dd*(triangle[v][i]/s[v]*(s[vb]*s[vc] + c[v])
                       + triangle[vb][i]*s[vc] + triangle[vc][i]*s[vb]);
    }
  }
  return 2*atan2(vol,d);
} // end klein_area_all()

REAL klein_area(REAL **triangle)
{
  return klein_area_all(triangle,NULL,0.0);
} // end klein_area()

/**************************************************************************
* This function adds the negative area gradient at the vertices of a triangle.
*/
void klein_area_grad(
REAL **triangle,   /* the face */
REAL **force       /* the gradients */
)
{
  klein_area_all(triangle,force,-1.0);
} // end klein_area_grad()

/**************************************************************************

              Named quantity methods for 2D and 3D

**************************************************************************/

/***********************************************************************
* The default quantity includes the density of the edge.
*/
static REAL klein_edge_factor(struct qinfo *e_info)
{
  if ( everything_quantities_flag  && 
      (METH_INSTANCE(e_info->method)->quants[0] == default_area_quant_num) )
     return get_edge_density(e_info->id);
  return 1.0;
} // end klein_edge_factor()

/***********************************************************************
* This function finds the length of an edge in the klein model of
* hyperbolic space.
*/
REAL klein_length_method(struct qinfo *e_info)
{ REAL length = klein_length(e_info->x[1],e_info->x[0]);

  publish_measure(e_info,length);
  return klein_edge_factor(e_info)*length;
} // end klein_length_method()

/**********************************************************************
* This function finds the contribution to the gradient of the edge with
* endpoints tail and head at those endpoints.
*/
REAL klein_length_method_grad(struct qinfo *e_info)
{ REAL fudge = klein_edge_factor(e_info);

  return fudge*klein_length_all(e_info->x[1],e_info->x[0],
                  e_info->grad[1],e_info->grad[0],fudge);
} // end klein_length_method_grad()

/***********************************************************************
* This function finds the area of a triangle in the klein model of the
* hyperbolic plane.
*/
REAL klein_area_method(struct qinfo *f_info)
{ REAL area = klein_area(f_info->x);

  publish_measure(f_info,area);
  if ( everything_quantities_flag  && 
      (METH_INSTANCE(f_info->method)->quants[0] == default_area_quant_num) )
     area *= get_facet_density(f_info->id);

  return(area);
} // end klein_area_method()

/**************************************************************************
* This function calculates the area gradient at the vertices of a triangle.
*/
REAL klein_area_method_grad(struct qinfo *f_info)
{ REAL fudge = 1.0;

  if ( everything_quantities_flag  && 
      (METH_INSTANCE(f_info->method)->quants[0] == default_area_quant_num) )
     fudge = get_facet_density(f_info->id);

  return fudge*klein_area_all(f_info->x,f_info->grad,fudge);
} // end klein_area_method_grad()

