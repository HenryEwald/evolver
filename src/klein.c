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

/****************************************************************
* This function finds the hyperbolic cosine of an edge in the Klein
* model of the hyperbolic plane. It is used to calculate angles
* in the model.
*/
REAL coshKleinLength(
  REAL *head,     /* coordinates of edge */
  REAL *tail
)
{
  REAL retval = (1 - SDIM_dot(head,tail))
                  /sqrt(klein_factor(head)*klein_factor(tail));

  return retval < 1.0 ? 1.0 : retval;  /* less only by rounding */
} // end coshKleinLength()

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
* This function finds the area of a triangle in the klein model of the
* hyperbolic plane by using the formula:
*     AREA = PI - angle1 - angle2 - angle3
* 
*  Angles found via hyperbolic law of cosines
*    
*      cosh(C) = cosh(A)cosh(B) + sinh(A)sinh(B)cos(c)
*/
REAL klein_area(REAL **triangle)
{
  REAL area;         /* returned area */
  int i;             /* loop iterator */
  int     v;          /* loop iterator */
  int     s;         /* side opposite vertex */

  REAL coshs[MAXCOORD],          /* the coshs of the sides */
        sinhs[MAXCOORD],          /* the sinhs of the sides */
        coss[MAXCOORD];        /* cosines of vertices */

  for ( s = 0 ; s < 3 ; s++ )
  { coshs[s] = coshKleinLength(triangle[(s+1)%3], triangle[(s+2)%3]);
    sinhs[s] = sqrt(coshs[s]*coshs[s] - 1);
    if ( sinhs[s] == 0.0  ) return 0.0;
  }
  for(v=0;v<3;v++) 
      coss[v] = (coshs[(v+1)%3]*coshs[(v+2)%3] - coshs[v]) /
             sinhs[(v+1)%3]/sinhs[(v+2)%3];

  area = M_PI;
  for(i=0;i<3;i++)
     area -= acos(coss[i]);

  return(area);
} // end klein_area()

/**************************************************************************
* This function calculates the area gradient at the vertices of a triangle.
*/
void klein_area_grad(
REAL **triangle,   /* the face */
REAL **force       /* the gradients */
)
{
  int     v;          /* loop iterator */
  int     s;         /* side opposite vertex */
  int      k,j;      /* indices */

  REAL coshs[MAXCOORD],          /* the coshs of the sides */
       sinhs[MAXCOORD],          /* the sinhs of the sides */
       coss[MAXCOORD],        /* cosines of vertices */
       sins[MAXCOORD],        /* sines of vertices */
       ngrad[3][3][MAXCOORD];      /* neg grad of side wrt vertex */

  for ( s = 0 ; s < 3 ; s++ )
  { coshs[s] = coshKleinLength(triangle[(s+1)%3], triangle[(s+2)%3]);
    sinhs[s] = sqrt(coshs[s]*coshs[s] - 1);
    if ( sinhs[s] == 0.0  ) return ;
  }
  for(v=0;v<3;v++) 
  {
    coss[v] = (coshs[(v+1)%3]*coshs[(v+2)%3] - coshs[v]);
    coss[v] /=     sinhs[(v+1)%3]*sinhs[(v+2)%3];
    sins[v] = sqrt(1 - coss[v]*coss[v]);
  }
  memset((char*)ngrad,0,sizeof(ngrad));
  for ( s = 0 ; s < 3 ; s++ )
     klein_length_grad(triangle[(s+1)%3],triangle[(s+2)%3],
      ngrad[s][(s+1)%3],ngrad[s][(s+2)%3]);

  for ( v = 0 ; v < 3 ; v++ ) /* vertex angle */
  { int vb = (v+1)%3;
    int vc = (v+2)%3;
    REAL denom = sinhs[vb]*sinhs[vc]*sins[v];
    REAL coeffa=sinhs[v]/denom; 
    REAL coeffb=(coshs[vc]-coshs[v]*coshs[vb])/sinhs[vb]/denom;
    REAL coeffc=(coshs[vb]-coshs[v]*coshs[vc])/sinhs[vc]/denom;
    for ( k = 0 ; k < 3 ; k++ ) /* variable vertex */
    for ( j = 0 ; j < SDIM ; j++ ) /* coordinate */
    { 
      force[k][j] -= coeffb*ngrad[vb][k][j] + coeffc*ngrad[vc][k][j]
         + coeffa*ngrad[v][k][j];
    }
  }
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
{
  return klein_edge_factor(e_info)*klein_length(e_info->x[1],e_info->x[0]);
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
* hyperbolic plane by using the formula:
*     AREA = PI - angle1 - angle2 - angle3
*/
REAL klein_area_method(struct qinfo *f_info)
{
  REAL area;         /* returned area */
  int i;             /* loop iterator */
  int     v;          /* loop iterator */
  int     s;         /* side opposite vertex */
  REAL **triangle = f_info->x;

  REAL coshs[MAXCOORD],          /* the coshs of the sides */
       sinhs[MAXCOORD],          /* the sinhs of the sides */
       coss[MAXCOORD];        /* cosines of vertices */

  for ( s = 0 ; s < 3 ; s++ )
  { coshs[s] = coshKleinLength(triangle[(s+1)%3], triangle[(s+2)%3]);
    sinhs[s] = sqrt(coshs[s]*coshs[s] - 1);
    if ( sinhs[s] == 0.0  ) return 0.0;
  }
  for(v=0;v<3;v++) 
      coss[v] = (coshs[(v+1)%3]*coshs[(v+2)%3] - coshs[v]) /
             sinhs[(v+1)%3]/sinhs[(v+2)%3];

  area = M_PI;
  for(i=0;i<3;i++)
     area -= acos(coss[i]);

  if ( everything_quantities_flag  && 
      (METH_INSTANCE(f_info->method)->quants[0] == default_area_quant_num) )
     area *= get_facet_density(f_info->id);

  return(area);
} // end klein_area_method()

/**************************************************************************
* This function calculates the area gradient at the vertices of a triangle.
*/
REAL klein_area_method_grad(struct qinfo *f_info)
{ REAL area;
  int     v;          /* loop iterator */
  int     s;         /* side opposite vertex */
  int     i, k,j;      /* indices */
  REAL **triangle = f_info->x;

  REAL coshs[MAXCOORD],          /* the coshs of the sides */
       sinhs[MAXCOORD],          /* the sinhs of the sides */
       coss[MAXCOORD],        /* cosines of vertices */
       sins[MAXCOORD],        /* sines of vertices */
       ngrad[3][3][MAXCOORD];      /* neg grad of side wrt vertex */
  REAL fudge;
  if ( everything_quantities_flag  && 
      (METH_INSTANCE(f_info->method)->quants[0] == default_area_quant_num) )
     fudge = get_facet_density(f_info->id);
  else fudge = 1.0;

  for ( s = 0 ; s < 3 ; s++ )
  { coshs[s] = coshKleinLength(triangle[(s+1)%3], triangle[(s+2)%3]);
    sinhs[s] = sqrt(coshs[s]*coshs[s] - 1);
    if ( sinhs[s] == 0.0  ) return 0.0 ;
  }
  for(v=0;v<3;v++) 
  {
    coss[v] = (coshs[(v+1)%3]*coshs[(v+2)%3] - coshs[v]);
    coss[v] /=     sinhs[(v+1)%3]*sinhs[(v+2)%3];
    sins[v] = sqrt(1 - coss[v]*coss[v]);
  }
  memset((char*)ngrad,0,sizeof(ngrad));
  for ( s = 0 ; s < 3 ; s++ )
     klein_length_grad(triangle[(s+1)%3],triangle[(s+2)%3],
      ngrad[s][(s+1)%3],ngrad[s][(s+2)%3]);

  for ( v = 0 ; v < 3 ; v++ ) /* vertex angle */
  { int vb = (v+1)%3;
    int vc = (v+2)%3;
    REAL denom = sinhs[vb]*sinhs[vc]*sins[v];
    REAL coeffa=sinhs[v]/denom; 
    REAL coeffb=(coshs[vc]-coshs[v]*coshs[vb])/sinhs[vb]/denom;
    REAL coeffc=(coshs[vb]-coshs[v]*coshs[vc])/sinhs[vc]/denom;
    for ( k = 0 ; k < 3 ; k++ ) /* variable vertex */
    for ( j = 0 ; j < SDIM ; j++ ) /* coordinate */
    { 
      f_info->grad[k][j] += fudge*(coeffb*ngrad[vb][k][j]
         + coeffc*ngrad[vc][k][j]
         + coeffa*ngrad[v][k][j]);
    }
  }

  area = M_PI;
  for(i=0;i<3;i++)
     area -= acos(coss[i]);

  return(fudge*area);
} // end klein_area_method_grad()

