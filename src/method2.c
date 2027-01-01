/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/*********************************************************************
*
*     file:        method2.c
*
*     contents:  quantities for facets
*/

#include "include.h"

/*********************************************************************

                                Facet area quantity

Linear simplex volume:
Let S[i][j] be side i vector.
Let U[i][j] = L[i][k]*S[k][j] be orthogonalized version.
Let diag[i] = U[i]*U[i].
Let det = det(diag).
Let D = diag^-1.
Then area = sqrt(det)/n!
      d(area)/dS[i][j] = area*(L^T D U)[i][j]
      dd(area)/dS[i][j]dS[k][l] = area*( (L^T D L)[i][k]*I[j][l]
         - (L^T D L)[i][k]*(U^T D U)[j][l] + (L^T D U)[i][j]*(L^T D U)[k][l]
         - (L^T D U)[k][j]*(L^T D U)[i][l])
*********************************************************************/
/*********************************************************************
*
*  function: q_facet_tension_init()
*
*  purpose:  initialize web.total_area to 0.
*/

void q_facet_tension_init(
int mode, /* energy or gradient */
struct method_instance *mi
)
{
  /* if ( everything_quantities_flag && (mode==METHOD_VALUE) ) web.total_area = 0.0; */
}

/*********************************************************************
*
*  function: q_facet_tension_value()
*
*  purpose:  General quantity value of facet tension.
*/

REAL q_facet_tension_value(struct qinfo *f_info)
{ REAL area;
  int i,j,k;
  REAL diag[MAXCOORD];
  REAL D[MAXCOORD]; /* diag^-1 */
  REAL U[MAXCOORD][MAXCOORD];
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  if ( web.modeltype == QUADRATIC ) return q_facet_tension_q(f_info); 
  if ( web.modeltype == LAGRANGE ) 
      return lagrange_facet_tension_value(f_info);
  /* new way, using Gram-Schmidt */
  area = 1.0;
  for ( i = 0 ; i < web.dimension ; i++ )
  { for ( j = 0 ; j < SDIM ; j++ ) U[i][j] = f_info->sides[0][i][j];
     for ( j = 0 ; j < i ; j++ )
     { REAL su = SDIM_dot(f_info->sides[0][i],U[j])*D[j];
        for ( k = 0 ; k < SDIM ; k++ ) U[i][k] -= su*U[j][k];
     }
     diag[i] = SDIM_dot(U[i],U[i]);
     if ( diag[i] > 0.0 ) D[i] = 1/diag[i];
     else D[i] = 1.0;
     area *= diag[i];
  }

  if ( area > 0.0 )
     area = sqrt(area)/web.simplex_factorial;
  else area = 0.0;
  publish_measure(f_info,area);
  if ( mi->flags & USE_DENSITY )
      area *= get_facet_density(f_info->id);
  return area;
} // end q_facet_tension_value()

/*********************************************************************
*
*  function: q_facet_tension_gradient()
*
*  purpose:  General quantity value of facet tension.
*/

REAL q_facet_tension_gradient(struct qinfo *f_info)
{ REAL area;
  int i,j;
  REAL fudge;
  REAL ss = 0.0,st = 0.0,tt = 0.0;
  int thin = 0;
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  if ( web.modeltype == QUADRATIC ) return q_facet_tension_q_grad(f_info); 
  if ( web.modeltype == LAGRANGE ) 
     return lagrange_facet_tension_grad(f_info);

#define OLDWAY
#ifdef OLDWAY
  mat_tsquare(f_info->sides[0],f_info->ss,web.dimension,SDIM);
  if ( web.dimension == 2 )
  { /* a thin facet, see facet_gram_det() */
    ss = f_info->ss[0][0];
    st = f_info->ss[0][1];
    tt = f_info->ss[1][1];
    thin = ss*tt-st*st < 1e-7*ss*tt;
  }
  area = det_adjoint(f_info->ss,web.dimension);
  if ( thin )
    area = facet_gram_det(f_info->sides[0][0],f_info->sides[0][1],ss,st,tt);
  if ( area > 0.0 )
  { area = sqrt(area);
    fudge = 1/(area*web.simplex_factorial);
    area /= web.simplex_factorial;
  }
  else fudge = area = 0.0;
  if ( mi->flags & USE_DENSITY )
  { REAL density = get_facet_density(f_info->id);
    area *= density; fudge *= density;
  }
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < web.dimension ; j++ ) 
        f_info->ss[i][j] *= fudge;
  mat_mult(f_info->ss,f_info->sides[0],f_info->grad+1,web.dimension,
         web.dimension, SDIM); /* head forces */
  if ( thin )
  { REAL u[MAXCOORD],w[MAXCOORD];
    facet_thin_slopes(f_info->sides[0][0],f_info->sides[0][1],ss,st,tt,u,w);
    for ( j = 0 ; j < SDIM ; j++ )
    { f_info->grad[1][j] = fudge*u[j];
      f_info->grad[2][j] = fudge*w[j];
    }
  }
  memset((char*)f_info->grad[0],0,SDIM*sizeof(REAL));
  for ( i = 0 ; i < web.dimension ; i++ )  /* tail forces */
     vector_sub(f_info->grad[0],f_info->grad[i+1],SDIM);
#else

  /* new way, using Gram-Schmidt */
  {
  REAL diag[MAXCOORD];
  REAL D[MAXCOORD];
  REAL U[MAXCOORD][MAXCOORD];
  REAL L[MAXCOORD][MAXCOORD];
  REAL DL[MAXCOORD][MAXCOORD];
  REAL LDU[MAXCOORD][MAXCOORD];
  REAL det;
  int k;

  det = 1.0;
  for ( i = 0 ; i < web.dimension ; i++ )
  { REAL invd;
     for ( j = 0 ; j < SDIM ; j++ ) U[i][j] = f_info->sides[0][i][j];
     for ( j = 0 ; j < i ; j++ )
     { REAL su = SDIM_dot(f_info->sides[0][i],U[j])*D[j];
        for ( k = 0 ; k < SDIM ; k++ ) U[i][k] -= su*U[j][k];
        L[i][j] = -su;
     }
     diag[i] = SDIM_dot(U[i],U[i]);
     if ( diag[i] <= 0.0 ) invd = 1.0;
     else invd = 1/diag[i];
     D[i] = invd;
     DL[i][i] = invd;
     for ( k = 0 ; k < i ; k++ )
        DL[i][k] = invd*L[i][k];
     det *= diag[i];
  }
  area = sqrt(det)/web.simplex_factorial; 
  if ( mi->flags & USE_DENSITY )
      area *= get_facet_density(f_info->id);
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
     { REAL sum = DL[i][i]*U[i][j];
        for ( k = i+1 ; k < web.dimension ; k++ ) 
            sum += DL[k][i]*U[k][j];
        LDU[i][j] = sum;
     }
  for ( j = 0 ; j < SDIM ; j++ ) f_info->grad[0][j] = 0.0;
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
     { REAL gr = area*LDU[i][j];
        f_info->grad[i+1][j] = gr;
        f_info->grad[0][j] -= gr;
     }
  }
#endif
  return area;
} // end q_facet_tension_gradient()


/*********************************************************************
*
*  function: q_facet_tension_hessian()
*
*  purpose:  General quantity value, gradient and hessian of facet area.
*/

REAL q_facet_tension_hessian(struct qinfo *f_info)
{ int i,j,k,m;
  REAL val;
  REAL area;
  REAL ssdet,fudge,energy;
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  if ( dirichlet_flag )
  { if ( web.modeltype != LINEAR )
       kb_error(2144,"Dirichlet_mode requires linear model.\n",RECOVERABLE);
    return dirichlet_area_hess(f_info);
  }
  if ( sobolev_flag )
  { if ( web.modeltype != LINEAR )
       kb_error(2145,"Sobolev_mode requires linear model.\n",RECOVERABLE);
    return sobolev_area_hess(f_info);
  }
  if ( web.modeltype == QUADRATIC ) return q_facet_tension_q_hess(f_info); 
  if ( web.modeltype == LAGRANGE ) return lagrange_facet_tension_hess(f_info);

#ifdef OLDWAY
  {
  MAT2D(AS,MAXCOORD,MAXCOORD);
  MAT2D(SAS,MAXCOORD,MAXCOORD);
#define S (f_info->sides[0])
#define A (f_info->ss)

  /* area derivatives */
  mat_tsquare(S,A,web.dimension,SDIM);
  ssdet = det_adjoint(A,web.dimension);
  if ( ssdet <= 0.0 ) {  return 0.0; }
  energy = area = sqrt(ssdet)/web.simplex_factorial;
  fudge = 1/ssdet;
  if ( mi->flags & USE_DENSITY )
  { REAL density = get_facet_density(f_info->id);
     energy *= density; area *= density;
  }
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < web.dimension ; j++ ) 
        A[i][j] *= fudge;    /* now inverse of ss, times density */
  mat_mult(A,S,AS,web.dimension,web.dimension, SDIM); 

  /* head forces */
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
        f_info->grad[i+1][j] = area*AS[i][j];
  /* tail forces */
  memset((char*)f_info->grad[0],0,SDIM*sizeof(REAL));
  for ( i = 0 ; i < web.dimension ; i++ )  
     vector_sub(f_info->grad[0],f_info->grad[i+1],SDIM);

  /* hessian */
  tr_mat_mul(S,AS,SAS,web.dimension,SDIM,SDIM);
  for ( m = 0 ; m < web.dimension ; m++ )
    for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < SDIM ; k++ )
        { val = area*(AS[m][j]*AS[i][k] + (j==k?A[i][m]:0.0)
                     - A[i][m]*SAS[j][k] - AS[i][j]*AS[m][k]);
          f_info->hess[m+1][i+1][j][k] = val;
          f_info->hess[0][0][j][k] += val;
          f_info->hess[0][i+1][j][k] -= val;
          f_info->hess[m+1][0][j][k] -= val;
        }
  return energy;
#undef S
#undef A
  }
#else

  /* new way, using Gram-Schmidt */
  {
  REAL diag[MAXCOORD];
  REAL U[MAXCOORD][MAXCOORD];
  REAL D[MAXCOORD];
  REAL L[MAXCOORD][MAXCOORD]; /* only subdiagonal explicit */
  REAL DL[MAXCOORD][MAXCOORD];
  REAL LDU[MAXCOORD][MAXCOORD];
  REAL LDL[MAXCOORD][MAXCOORD];
  REAL UDU[MAXCOORD][MAXCOORD];
  REAL det;
  det = 1.0;
  for ( i = 0 ; i < web.dimension ; i++ )
  { REAL invd;
     for ( j = 0 ; j < SDIM ; j++ ) U[i][j] = f_info->sides[0][i][j];
     for ( j = 0 ; j < i ; j++ )
     { REAL su = SDIM_dot(f_info->sides[0][i],U[j])*D[j];
        for ( k = 0 ; k < SDIM ; k++ ) U[i][k] -= su*U[j][k];
        L[i][j] = -su;
     }
     diag[i] = SDIM_dot(U[i],U[i]);
     if ( diag[i] <= 0.0 ) invd = 0.0;
     else invd = 1/diag[i];
     D[i] = invd;
     DL[i][i] = invd;
     for ( k = 0 ; k < i ; k++ )
         DL[i][k] = invd*L[i][k];
     det *= diag[i];
  }
  area = sqrt(det)/web.simplex_factorial; 
  if ( mi->flags & USE_DENSITY )
      area *= get_facet_density(f_info->id);
  /* form LDL, LDU, UDU */
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j <= i ; j++ )
     { REAL sum = DL[i][j];
        for ( k = i+1 ; k < web.dimension ; k++ ) 
            sum += L[k][i]*DL[k][j];
        LDL[i][j] = LDL[j][i] = sum;
     }
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
     { REAL sum = DL[i][i]*U[i][j];
        for ( k = i+1 ; k < web.dimension ; k++ ) 
            sum += DL[k][i]*U[k][j];
        LDU[i][j] = sum;
     }
  for ( i = 0 ; i < SDIM ; i++ )
     for ( j = 0 ; j <= i ; j++ )
     { REAL sum = 0.0;
        for ( k = 0 ; k < web.dimension ; k++ )
          sum += U[k][i]*D[k]*U[k][j];
        UDU[i][j] = UDU[j][i] = sum;
     }

  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
     { REAL gr = area*LDU[i][j];
        f_info->grad[i+1][j] = gr;
        f_info->grad[0][j] -= gr;
     }
  for ( m = 0 ; m < web.dimension ; m++ )
    for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < SDIM ; k++ )
        { val = area*(LDU[m][j]*LDU[i][k] + (j==k?LDL[i][m]:0.0)
                     - LDL[i][m]*UDU[j][k] - LDU[i][j]*LDU[m][k]) ;
          f_info->hess[m+1][i+1][j][k] = val;
          f_info->hess[0][0][j][k] += val;
          f_info->hess[0][i+1][j][k] -= val;
          f_info->hess[m+1][0][j][k] -= val;
        }
  return area;
  }
#endif
        
} // end q_facet_tension_hessian()


/*********************************************************************

                    facet_scalar_integral method
            2D facets only, in any space dimension

*********************************************************************/

/*********************************************************************
*
* function: facet_scalar_integral_init()
*
* purpose:  check illegalities
*
*/

void facet_scalar_integral_init(
  int mode,
  struct method_instance *mi
)
{ if ( web.dimension != 2 )
    kb_error(1768,"facet_scalar_integral method only for SOAPFILM model.\n",
       RECOVERABLE);
} // end facet_scalar_integral_init()

/*********************************************************************
*
* function: facet_scalar_integral()
*
* purpose:  method value
*
*/

REAL facet_scalar_integral(struct qinfo *f_info)
{ int m;
  REAL value = 0.0;
  REAL area;
  REAL ss,st,tt;
  struct gauss_block g;

  if ( web.modeltype == QUADRATIC ) return facet_scalar_integral_q(f_info);
  if ( web.modeltype == LAGRANGE ) return facet_scalar_integral_lagr(f_info);

  ss = SDIM_dot(f_info->sides[0][0],f_info->sides[0][0]);
  st = SDIM_dot(f_info->sides[0][0],f_info->sides[0][1]);
  tt = SDIM_dot(f_info->sides[0][1],f_info->sides[0][1]);
  area = ss*tt-st*st;
  if ( area <= 0.0 ) return 0.0;
  area = sqrt(area)/2;
  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { gauss_formulas(f_info,&g,1,0,m,gauss2D_num);
     value += gauss2Dwt[m]*g.val[0];
  }
  value *= area;
  return value;
} // end facet_scalar_integral()

/*********************************************************************
*
* function: facet_scalar_integral_grad()
*
* purpose:  method gradient
*
*/

REAL facet_scalar_integral_grad(struct qinfo *f_info)
{ int m,i,j;
  REAL value = 0.0;
  REAL val;
  REAL *derivs;
  REAL area;
  REAL ss,st,tt;
  struct gauss_block g;

  if ( web.modeltype == QUADRATIC ) return facet_scalar_integral_q_grad(f_info);
  if ( web.modeltype == LAGRANGE )  return facet_scalar_integral_lagr_grad(f_info);

  for ( m = 0 ; m < FACET_VERTS ; m++ )
     for ( j = 0 ; j < SDIM ; j++ ) 
        f_info->grad[m][j] = 0.0;

  ss = SDIM_dot(f_info->sides[0][0],f_info->sides[0][0]);
  st = SDIM_dot(f_info->sides[0][0],f_info->sides[0][1]);
  tt = SDIM_dot(f_info->sides[0][1],f_info->sides[0][1]);
  area = ss*tt-st*st;
  if ( area <= 0.0 ) return 0.0;
  area = sqrt(area)/2;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { 
    gauss_formulas(f_info,&g,1,1,m,gauss2D_num);
    val = g.val[0];
    derivs = g.deriv;
    value += gauss2Dwt[m]*val;
    for ( i = 0 ; i < FACET_VERTS ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        f_info->grad[i][j] += gauss2Dwt[m]*gauss2Dpt[m][i]*derivs[j]*area;
  }
  for ( j = 0 ; j < SDIM ; j++ )
  { REAL tmp1,tmp2;
    tmp1 = tt*f_info->sides[0][0][j] - st*f_info->sides[0][1][j];
    tmp2 = ss*f_info->sides[0][1][j] - st*f_info->sides[0][0][j];
    f_info->grad[0][j] -= value*(tmp1+tmp2)/4/area;
    f_info->grad[1][j] += value*tmp1/4/area;
    f_info->grad[2][j] += value*tmp2/4/area;
  }

  return area*value;
} // end facet_scalar_integral_grad()


/*********************************************************************
*
* function: facet_scalar_integral_hess()
*
* purpose:  method gradient and hessian 
*
*/

REAL facet_scalar_integral_hess(struct qinfo *f_info)
{ int n,m,j,k,i;
  REAL value = 0.0;
  REAL sum,val;
  REAL *derivs;
  REAL areagrad[MAXCOORD][MAXCOORD],sumgrad[MAXCOORD][MAXCOORD];
  REAL areahess[MAXCOORD][MAXCOORD][MAXCOORD][MAXCOORD],
            sumhess[MAXCOORD][MAXCOORD][MAXCOORD][MAXCOORD];
  REAL area;
  REAL ssdet;
  MAT2D(AS,MAXCOORD,MAXCOORD);
  MAT2D(SAS,MAXCOORD,MAXCOORD);
  struct gauss_block g;

#define S (f_info->sides[0])
#define A (f_info->ss)

  if ( web.modeltype == QUADRATIC ) return facet_scalar_integral_q_hess(f_info);
  if ( web.modeltype == LAGRANGE ) return facet_scalar_integral_lagr_hess(f_info);

  /* first, area derivatives */
  mat_tsquare(S,A,web.dimension,SDIM);
  ssdet = det_adjoint(A,web.dimension);
  if ( ssdet <= 0.0 ) {  return 0.0; }
  area = sqrt(ssdet)/web.simplex_factorial;
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < web.dimension ; j++ ) 
        A[i][j] /= ssdet;    /* now inverse of ss */
  mat_mult(A,S,AS,web.dimension,web.dimension, SDIM); 

  /* head forces */
  for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
        areagrad[i+1][j] = area*AS[i][j];
  /* tail forces */
  memset((char*)areagrad[0],0,SDIM*sizeof(REAL));
  for ( i = 0 ; i < web.dimension ; i++ )  
     vector_sub(areagrad[0],areagrad[i+1],SDIM);

  /* hessian */
  tr_mat_mul(S,AS,SAS,web.dimension,SDIM,SDIM);
  for ( j = 0 ; j < SDIM ; j++ )
    for ( k = 0 ; k < SDIM ; k++ )
     for ( m = 0 ; m <= web.dimension ; m++ )
        { areahess[m][0][j][k] = 0.0;
          areahess[0][m][j][k] = 0.0;
        }
  for ( m = 0 ; m < web.dimension ; m++ )
    for ( i = 0 ; i < web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < SDIM ; k++ )
        { val = area*(AS[m][j]*AS[i][k] + (j==k?A[i][m]:0.0)
                     - A[i][m]*SAS[j][k] - AS[i][j]*AS[m][k]);
          areahess[m+1][i+1][j][k] = val;
          areahess[0][0][j][k] += val;
          areahess[0][i+1][j][k] -= val;
          areahess[m+1][0][j][k] -= val;
        }

  /* gaussian sum derivatives */
  memset((char*)sumgrad,0,sizeof(sumgrad));
  memset((char*)sumhess,0,sizeof(sumhess));
  g.block = -1;
  for ( m = 0, sum = 0.0 ; m < gauss2D_num ; m++ )
  { 
    gauss_formulas(f_info,&g,1,2,m,gauss2D_num);
    val = g.val[0];
    derivs = g.deriv;
    sum += gauss2Dwt[m]*val;
    for ( i = 0 ; i <= web.dimension ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
        sumgrad[i][j] += gauss2Dwt[m]*gauss2Dpt[m][i]*derivs[j];
    for ( i = 0 ; i <= web.dimension ; i++ )
     for ( n = 0 ; n <= web.dimension ; n++ )
      for ( j = 0 ; j < SDIM ; j++ )
       for ( k = 0 ; k < SDIM ; k++ )
         sumhess[i][n][j][k] += gauss2Dwt[m]*gauss2Dpt[m][i]*gauss2Dpt[m][n]
                                  *g.second[j*SDIM+k];
  }

  /* final values */
  value = area*sum;
  for ( m = 0 ; m <= web.dimension ; m++ )
    for ( j = 0 ; j < SDIM ; j++ )
      f_info->grad[m][j] = areagrad[m][j]*sum + area*sumgrad[m][j];
  for ( m = 0 ; m <= web.dimension ; m++ )
   for ( i = 0 ; i <= web.dimension ; i++ )
    for ( j = 0 ; j < SDIM ; j++ ) 
     for ( k = 0 ; k < SDIM ; k++ ) 
       f_info->hess[m][i][j][k] = areahess[m][i][j][k]*sum
            + areagrad[m][j]*sumgrad[i][k] + sumgrad[m][j]*areagrad[i][k]
            + area*sumhess[m][i][j][k];
  return value;
} // end facet_scalar_integral_hess()


/*********************************************************************

                  quadratic facet_scalar_integral method
                  2D facets only, in any space dimension

*********************************************************************/

/*********************************************************************
*
* function: facet_scalar_integral_q()
*
* purpose:  method value
*
*/

REAL facet_scalar_integral_q(struct qinfo *f_info)
{ int m;
  REAL value = 0.0;
  REAL area;
  REAL ss,st,tt;
  struct gauss_block g;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    area = ss*tt-st*st;
    if ( area <= 0.0 ) continue;
    gauss_formulas(f_info,&g,1,0,m,gauss2D_num);
    value += gauss2Dwt[m]*sqrt(area)*g.val[0];
  } 
  return value/2; /* triangle factor */
} // end facet_scalar_integral_q()

/*********************************************************************
*
* function: facet_scalar_integral_q_grad()
*
* purpose:  method gradient
*
*/

REAL facet_scalar_integral_q_grad(struct qinfo *f_info)
{ int m,j,k;
  REAL value = 0.0;
  REAL val;
  REAL *derivs;
  REAL detgrad[FACET_CTRL][MAXCOORD];
  REAL area,det;
  REAL ss,st,tt;
  struct gauss_block g;

  for ( m = 0 ; m < FACET_CTRL ; m++ )
     for ( j = 0 ; j < SDIM ; j++ ) 
        f_info->grad[m][j] = 0.0;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    det = ss*tt-st*st;
    if ( det <= 0.0 ) continue;
    area = sqrt(det)/2; 
    gauss_formulas(f_info,&g,1,1,m,gauss2D_num);
    val = g.val[0];
    derivs = g.deriv;
    value += gauss2Dwt[m]*area*val;

    for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
        detgrad[k][j] = 2*gpolypartial[m][0][k]*tang[0][j]*tt
                + ss*2*gpolypartial[m][1][k]*tang[1][j]
                - 2*st*(gpolypartial[m][0][k]*tang[1][j]
               + gpolypartial[m][1][k]*tang[0][j]);

    for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
        f_info->grad[k][j] += gauss2Dwt[m]*
          (val/sqrt(det)/4*detgrad[k][j] + area*derivs[j]*gpoly[m][k]);
  }

  return value;
} // end facet_scalar_integral_q_grad()


/*********************************************************************
*
* function: facet_scalar_integral_q_hess()
*
* purpose:  method gradient and hessian 
*
*/

REAL facet_scalar_integral_q_hess(struct qinfo *f_info)
{ int m,j,k,kk,jj;
  REAL value = 0.0;
  REAL val;
  REAL *derivs;
  REAL detgrad[FACET_CTRL][MAXCOORD];
  REAL dethess[FACET_CTRL][FACET_CTRL][MAXCOORD][MAXCOORD];
  REAL area,det,ss,st,tt;
  struct gauss_block g;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL **gpp = gpolypartial[m];
    REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    det = ss*tt-st*st;
    if ( det <= 0.0 ) continue;
    area = sqrt(det)/2; 
    gauss_formulas(f_info,&g,1,2,m,gauss2D_num);
    val = g.val[0];
    derivs = g.deriv;
    value += gauss2Dwt[m]*area*val;

    /* gradients */
    for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
        detgrad[k][j] = 2*gpp[0][k]*tang[0][j]*tt + ss*2*gpp[1][k]*tang[1][j]
                        - 2*st*(gpp[0][k]*tang[1][j] + gpp[1][k]*tang[0][j]);

    for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
        f_info->grad[k][j] += gauss2Dwt[m]*
           (val/sqrt(det)/4*detgrad[k][j] + area*derivs[j]*gpoly[m][k]);

    /* hessian */
    for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( kk = 0 ; kk < FACET_CTRL ; kk++ )
        for ( j = 0 ; j < SDIM ; j++ )
          for ( jj = 0 ; jj < SDIM ; jj++ )
          { dethess[k][kk][j][jj] = 
                     2*gpp[0][k]*tang[0][j]*2*gpp[1][kk]*tang[1][jj]
                  + 2*gpp[0][kk]*tang[0][jj]*2*gpp[1][k]*tang[1][j]
                  - 2*(gpp[0][kk]*tang[1][jj] + gpp[1][kk]*tang[0][jj])
                    *(gpp[0][k]*tang[1][j] + gpp[1][k]*tang[0][j]);
            if (j==jj) 
              dethess[k][kk][j][jj] += 2*gpp[0][k]*gpp[0][kk]*tt
                + ss*2*gpp[1][k]*gpp[1][kk]
                - 2*st*(gpp[0][k]*gpp[1][kk] + gpp[1][k]*gpp[0][kk]);
          }

     for ( k = 0 ; k < FACET_CTRL ; k++ )
      for ( kk = 0 ; kk < FACET_CTRL ; kk++ )
        for ( j = 0 ; j < SDIM ; j++ )
         for ( jj = 0 ; jj < SDIM ; jj++ )
            f_info->hess[k][kk][j][jj] += gauss2Dwt[m]*
              (derivs[jj]*gpoly[m][kk]/sqrt(det)/4*detgrad[k][j] 
                -0.5*val/sqrt(det)/det/4*detgrad[kk][jj]*detgrad[k][j]
                + val/sqrt(det)/4*dethess[k][kk][j][jj]
                + 1/sqrt(det)/4*detgrad[kk][jj]*derivs[j]*gpoly[m][k]
                + area*g.second[j*SDIM+jj]*gpoly[m][k]*gpoly[m][kk]);
  }
  return value;
} // end facet_scalar_integral_q_hess()


/*********************************************************************

                  Lagrange facet_scalar_integral method
                  2 D facets only, in any space dimension

*********************************************************************/

/*********************************************************************
*
* function: facet_scalar_integral_lagr()
*
* purpose:  method value
*
*/

REAL facet_scalar_integral_lagr(struct qinfo *f_info)
{ int m;
  REAL value = 0.0;
  REAL area;
  REAL ss,st,tt;
  struct gauss_lag *gl = &gauss_lagrange[web.dimension][web.gauss2D_order];
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  for ( m = 0 ; m < gl->gnumpts ; m++ )
  { REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    area = ss*tt-st*st;
    if ( area <= 0.0 ) continue;
    f_info->gauss_pt[m][POINT_NUMBER] = m; /* kludge for attr interpolation. */
    value += gl->gausswt[m]*sqrt(area)*
       eval(mi->expr[0],f_info->gauss_pt[m],f_info->id,NULL);
  } 
  return value/2; /* triangle factor */
} // end facet_scalar_integral_lagr()

/*********************************************************************
*
* function: facet_scalar_integral_lagr_grad()
*
* purpose:  method gradient
*
*/

REAL facet_scalar_integral_lagr_grad(struct qinfo *f_info)
{ int m,j,k;
  REAL value = 0.0;
  REAL val;
  REAL derivs[MAXCOORD];
  REAL detgrad;
  REAL area,det;
  REAL ss,st,tt;
  struct gauss_lag *gl = &gauss_lagrange[web.dimension][web.gauss2D_order];
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  for ( m = 0 ; m < gl->gnumpts ; m++ )
  { REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    det = ss*tt-st*st;
    if ( det <= 0.0 ) continue;
    area = sqrt(det)/2; 
    f_info->gauss_pt[m][POINT_NUMBER] = m; /* kludge for attr interpolation. */
    eval_all(mi->expr[0],f_info->gauss_pt[m],SDIM,&val,derivs,f_info->id);
    value += gl->gausswt[m]*area*val;

    for ( k = 0 ; k < gl->lagpts ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
      { detgrad = 2*gl->gpolypart[m][0][k]*tang[0][j]*tt
                + ss*2*gl->gpolypart[m][1][k]*tang[1][j]
                - 2*st*(gl->gpolypart[m][0][k]*tang[1][j]
                            + gl->gpolypart[m][1][k]*tang[0][j]);

        f_info->grad[k][j] += gl->gausswt[m]*
           (val/sqrt(det)/4*detgrad + area*derivs[j]*gl->gpoly[m][k]);
      }
  }

  return value;
} // end facet_scalar_integral_lagr_grad()


/*********************************************************************
*
* function: facet_scalar_integral_lagr_hess()
*
* purpose:  method gradient and hessian 
*
*/

REAL facet_scalar_integral_lagr_hess(struct qinfo *f_info)
{ int m,j,k,kk,jj;
  REAL value = 0.0;
  REAL val;
  REAL derivs[MAXCOORD];
  REAL detgrad[MAXVCOUNT][MAXCOORD];
  REAL dethess;
  REAL area,det,ss,st,tt;
  MAT2D(second,MAXCOORD,MAXCOORD);
  struct gauss_lag *gl = &gauss_lagrange[web.dimension][web.gauss2D_order];
  struct method_instance *mi = METH_INSTANCE(f_info->method);

  for ( m = 0 ; m < gl->gnumpts ; m++ )
  { REAL **gpp = gl->gpolypart[m];
    REAL **tang = f_info->sides[m];
    ss = SDIM_dot(tang[0],tang[0]);
    st = SDIM_dot(tang[0],tang[1]);
    tt = SDIM_dot(tang[1],tang[1]);
    det = ss*tt-st*st;
    if ( det <= 0.0 ) continue;
    area = sqrt(det)/2; 
    f_info->gauss_pt[m][POINT_NUMBER] = m; /* kludge for attr interpolation. */
    eval_second(mi->expr[0],f_info->gauss_pt[m],SDIM,&val,
                                                   derivs,second,f_info->id);
    value += gl->gausswt[m]*area*val;

    /* gradients */
    for ( k = 0 ; k < gl->lagpts ; k++ )
      for ( j = 0 ; j < SDIM ; j++ )
      { detgrad[k][j] = 2*gpp[0][k]*tang[0][j]*tt + ss*2*gpp[1][k]*tang[1][j]
                         - 2*st*(gpp[0][k]*tang[1][j] + gpp[1][k]*tang[0][j]);

        f_info->grad[k][j] += gl->gausswt[m]*
            (val/sqrt(det)/4*detgrad[k][j] + area*derivs[j]*gl->gpoly[m][k]);
      }

    /* hessian */
    for ( k = 0 ; k < gl->lagpts ; k++ )
      for ( kk = 0 ; kk < gl->lagpts ; kk++ )
        for ( j = 0 ; j < SDIM ; j++ )
          for ( jj = 0 ; jj < SDIM ; jj++ )
          { dethess = 
                     2*gpp[0][k]*tang[0][j]*2*gpp[1][kk]*tang[1][jj]
                  + 2*gpp[0][kk]*tang[0][jj]*2*gpp[1][k]*tang[1][j]
                  - 2*(gpp[0][kk]*tang[1][jj] + gpp[1][kk]*tang[0][jj])
                    *(gpp[0][k]*tang[1][j] + gpp[1][k]*tang[0][j]);
            if (j==jj) 
              dethess += 2*gpp[0][k]*gpp[0][kk]*tt
                + ss*2*gpp[1][k]*gpp[1][kk]
                - 2*st*(gpp[0][k]*gpp[1][kk] + gpp[1][k]*gpp[0][kk]);

            f_info->hess[k][kk][j][jj] += gl->gausswt[m]*
              (derivs[jj]*gl->gpoly[m][kk]/sqrt(det)/4*detgrad[k][j] 
                -0.5*val/sqrt(det)/det/4*detgrad[kk][jj]*detgrad[k][j]
                + val/sqrt(det)/4*dethess
                + 1/sqrt(det)/4*detgrad[kk][jj]*derivs[j]*gl->gpoly[m][k]
                + area*second[j][jj]*gl->gpoly[m][k]*gl->gpoly[m][kk]);
          }
  }
  return value;
} // end facet_scalar_integral_lagr_hess()


/*********************************************************************

                    facet_vector_integral method

Integral of vectorfield over facet.  2D facet in 3D only.

*********************************************************************/
/*********************************************************************
*
* function: facet_method_sign()
*
* purpose:  Sign of a facet integral that depends on the orientation.  A
*           reversed facet (NEGBOUNDARY) keeps the value of a quantity.  A
*           body applies its volume method to the side of the facet that it
*           is on, which already follows a reversal.
*/

REAL facet_method_sign(struct qinfo *f_info)
{
  if ( METH_INSTANCE(f_info->method)->flags & BODY_INSTANCE ) return 1.0;
  return (get_fattr(f_info->id) & NEGBOUNDARY) ? -1.0 : 1.0;
} // end facet_method_sign()

/*********************************************************************
*
* function: facet_vector_integral_init()
*
* purpose:  Check illegalities
*
*/

void facet_vector_integral_init(
  int mode,
  struct method_instance *mi
)
{
  if ( web.dimension != 2 )
     kb_error(1772,"facet_vector_integral method only for 2D facets.\n",RECOVERABLE);

  if ( SDIM != 3 )
     kb_error(1773,"facet_vector_integral method only for 3D space.\n",RECOVERABLE);

} // end facet_vector_integral_init()

/*********************************************************************
*
* function: facet_vector_integral()
*
* purpose:  method value
*
*/

REAL facet_vector_integral(struct qinfo *f_info)
{ int m,i,j;
  REAL value=0.0;
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;
   
  if ( web.modeltype == QUADRATIC ) return facet_vector_integral_q(f_info);
  if ( web.modeltype == LAGRANGE ) return lagrange_vector_integral(f_info);
  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { gauss_formulas(f_info,&g,SDIM,0,m,gauss2D_num);
    for ( i = 0 ; i < g.nused ; i++ )
    { j = g.used[i];
      value += f_info->normal[j]*(gauss2Dwt[m]*g.val[j]);
    }
  }
  return sign*value/2;  /* 2 is triangle factor for normal */
} // end facet_vector_integral()

/*********************************************************************
*
* function: facet_vector_integral_grad()
*
* purpose:  method gradient
*
*/

REAL facet_vector_integral_grad(struct qinfo *f_info)
{ int m,n,j,k;
  REAL value = 0.0;
  REAL sum[3];
  REAL cross0[3],cross1[3];
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;

  if ( web.modeltype == QUADRATIC ) return facet_vector_integral_q_grad(f_info);
  if ( web.modeltype == LAGRANGE ) return lagrange_vector_integral_grad(f_info);
  for ( j = 0 ; j < SDIM ; j++ ) 
    for ( m = 0 ; m < FACET_VERTS ; m++ )
       f_info->grad[m][j] = 0.0;
  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL weight = sign*gauss2Dwt[m];
    gauss_formulas(f_info,&g,SDIM,1,m,gauss2D_num);
    for ( k = 0 ; k < 3 ; k++ ) sum[k] = cross0[k] = cross1[k] = 0.0;
    value += weight*SDIM_dot(g.val,f_info->normal);
    for ( n = 0 ; n < g.nused ; n++ )
    { REAL *s1 = f_info->sides[0][0], *s2 = f_info->sides[0][1];
      REAL val;
      int jj,jjj;
      j = g.used[n];
      jj = (j+1)%3;
      jjj = (j+2)%3;
      val = g.val[j];
      for ( k = 0 ; k < 3 ; k++ )
        sum[k] += g.deriv[j*SDIM+k]*f_info->normal[j];
      /* the part of this component in the cross products with the sides */
      cross0[jj] -= val*s1[jjj];
      cross0[jjj] += val*s1[jj];
      cross1[jj] -= val*s2[jjj];
      cross1[jjj] += val*s2[jj];
    }
    for ( k = 0 ; k < 3 ; k++ )
    { f_info->grad[0][k] += weight*(gauss2Dpt[m][0]*sum[k]
                  + cross1[k] - cross0[k])/2;
      f_info->grad[1][k] += weight*(gauss2Dpt[m][1]*sum[k]
                  - cross1[k])/2;
      f_info->grad[2][k] += weight*(gauss2Dpt[m][2]*sum[k]
                  + cross0[k])/2;
    }
  }

  return value/2;
} // end facet_vector_integral_grad()

/*********************************************************************
*
* functions: facet_vector_integral_block(), facet_vector_integral_block_grad()
*
* purpose:  facet_vector_integral() and its gradient on many facets, with the
*           same order of operations.  Linear model.
*/

static void facet_block_points(
  struct quant_block *q,
  int m,       /* Gauss point */
  int n
)
{ int i,j,k;

  for ( j = 0 ; j < SDIM ; j++ )
  { REAL *to = q->pt[j];
    for ( k = 0 ; k < n ; k++ ) to[k] = 0.0;
    for ( i = 0 ; i < FACET_VERTS ; i++ )
    { REAL a = gpoly[m][i], *x = q->geom->x[i][j];
      if ( a != 0.0 )
        for ( k = 0 ; k < n ; k++ ) to[k] += a*x[k];
    }
  }
} // end facet_block_points()

int facet_vector_integral_block(
  struct quant_block *q,
  struct quant_batch *b
)
{ struct block_geom *g = q->geom;
  struct method_instance *mi = METH_INSTANCE(b->method);
  int n = b->count;
  int m,i,k,nused;
  const int *used;
  int body = mi->flags & BODY_INSTANCE;  /* see facet_method_sign() */

  for ( k = 0 ; k < n ; k++ ) b->value[k] = 0.0;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL w = gauss2Dwt[m];
    facet_block_points(q,m,n);
    if ( !ef_eval_block(mi->expr,SDIM,n,SDIM,0,q,&nused,&used) ) return 0;
    for ( i = 0 ; i < nused ; i++ )
    { REAL *normal = g->normal[used[i]], *val = q->f[used[i]];
      for ( k = 0 ; k < n ; k++ ) b->value[k] += normal[k]*(w*val[k]);
    }
  }
  for ( k = 0 ; k < n ; k++ ) b->value[k] = (body ? 1.0 : g->sign[k])*b->value[k]/2;
  return 1;
} // end facet_vector_integral_block()

int facet_vector_integral_block_grad(
  struct quant_block *q,
  struct quant_batch *b
)
{ struct block_geom *g = q->geom;
  struct method_instance *mi = METH_INSTANCE(b->method);
  int n = b->count;
  int m,i,j,k,c,nused;
  const int *used;
  REAL total[QBLOCK];
  REAL sum[3][QBLOCK],cross0[3][QBLOCK],cross1[3][QBLOCK];
  REAL sign[QBLOCK];

  for ( k = 0 ; k < n ; k++ ) b->value[k] = 0.0;
  for ( k = 0 ; k < n ; k++ )  /* see facet_method_sign() */
    sign[k] = (mi->flags & BODY_INSTANCE) ? 1.0 : g->sign[k];
  for ( i = 0 ; i < FACET_VERTS ; i++ )
    for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < n ; k++ ) b->grad[i][j][k] = 0.0;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL w = gauss2Dwt[m];
    REAL a0 = gauss2Dpt[m][0], a1 = gauss2Dpt[m][1], a2 = gauss2Dpt[m][2];
    facet_block_points(q,m,n);
    if ( !ef_eval_block(mi->expr,SDIM,n,SDIM,1,q,&nused,&used) ) return 0;
    for ( c = 0 ; c < 3 ; c++ )
      for ( k = 0 ; k < n ; k++ ) sum[c][k] = cross0[c][k] = cross1[c][k] = 0.0;
    for ( k = 0 ; k < n ; k++ ) total[k] = 0.0;
    for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < n ; k++ ) total[k] += q->f[j][k]*g->normal[j][k];
    for ( k = 0 ; k < n ; k++ ) b->value[k] += sign[k]*w*total[k];
    for ( i = 0 ; i < nused ; i++ )
    { int jj,jjj;
      REAL *val;
      j = used[i];
      jj = (j+1)%3;
      jjj = (j+2)%3;
      val = q->f[j];
      for ( c = 0 ; c < 3 ; c++ )
      { REAL *d = q->df[j*SDIM+c];
        for ( k = 0 ; k < n ; k++ ) sum[c][k] += d[k]*g->normal[j][k];
      }
      for ( k = 0 ; k < n ; k++ )
      { cross0[jj][k] -= val[k]*g->side[0][jjj][k];
        cross0[jjj][k] += val[k]*g->side[0][jj][k];
        cross1[jj][k] -= val[k]*g->side[1][jjj][k];
        cross1[jjj][k] += val[k]*g->side[1][jj][k];
      }
    }
    for ( c = 0 ; c < 3 ; c++ )
      for ( k = 0 ; k < n ; k++ )
      { REAL weight = sign[k]*w;
        b->grad[0][c][k] += weight*(a0*sum[c][k] + cross1[c][k] - cross0[c][k])/2;
        b->grad[1][c][k] += weight*(a1*sum[c][k] - cross1[c][k])/2;
        b->grad[2][c][k] += weight*(a2*sum[c][k] + cross0[c][k])/2;
      }
  }
  for ( k = 0 ; k < n ; k++ ) b->value[k] = b->value[k]/2;
  return 1;
} // end facet_vector_integral_block_grad()


/*********************************************************************
*
* function: facet_vector_integral_hess()
*
* purpose:  method gradient and hessian
*
*           With sides s1, s2 and normal s1 x s2, the energy is the integral
*           of F.normal over the unit triangle.  A vertex moves the integrand
*           by its barycentric coordinate, and the normal through the sides:
*           vertex 1 by the skew matrix [s2], vertex 2 by -[s1], vertex 0 by
*           [s1]-[s2], as the derivative of s1 x s2 along u is u x s2, and
*           F.(u x s2) = u.(s2 x F).  So the second derivatives are
*             between vertices r and s, from the integrand twice:
*                 the sum of the second derivatives times the normal
*             from the normal once:  [side of r] dF and its mirror image
*             from the normal twice: the skew matrix of F, with a sign
*           scripts/formula-check.py compares this with the sum over all
*           products of components that was here before.
*/

REAL facet_vector_integral_hess(struct qinfo *f_info)
{ int m,n,i,j,k,p,q,r,s;
  REAL value;
  REAL total[3];           /* integral of the integrand */
  REAL slope[3][3][3];     /* of its derivatives, for the part of a vertex */
  REAL part[3][3];         /* that times the normal */
  REAL curve[3][3][3][3];  /* second derivatives times the normal, for */
                           /* two vertices */
  REAL turn[3][3][3][3];   /* first vertex moves the normal, second one F */
  REAL skew[3][3];
  REAL cross0[3],cross1[3];
  REAL *s1 = f_info->sides[0][0];
  REAL *s2 = f_info->sides[0][1];
  /* sign of the skew matrix of F for two vertices */
  static const int side[3][3] = { {0,1,-1}, {-1,0,1}, {1,-1,0} };
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;

  if ( web.modeltype == QUADRATIC ) return facet_vector_integral_q_hess(f_info);
  if ( web.modeltype == LAGRANGE ) return lagrange_vector_integral_hess(f_info);
  memset((char*)total,0,sizeof(total));
  memset((char*)slope,0,sizeof(slope));
  memset((char*)part,0,sizeof(part));
  memset((char*)curve,0,sizeof(curve));
  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { REAL weight = sign*gauss2Dwt[m];
    REAL second[3][3];
    gauss_formulas(f_info,&g,SDIM,2,m,gauss2D_num);
    memset((char*)second,0,sizeof(second));
    for ( n = 0 ; n < g.nused ; n++ )
    { REAL *d,*dd;
      j = g.used[n];
      d = g.deriv + j*SDIM;
      dd = g.second + j*SDIM*SDIM;
      total[j] += weight*g.val[j];
      for ( r = 0 ; r < FACET_VERTS ; r++ )
        for ( k = 0 ; k < 3 ; k++ )
          slope[r][j][k] += weight*gauss2Dpt[m][r]*d[k];
      for ( p = 0 ; p < 3 ; p++ )
        for ( q = 0 ; q < 3 ; q++ )
          second[p][q] += dd[p*SDIM+q]*f_info->normal[j];
    }
    for ( p = 0 ; p < 3 ; p++ )
      for ( q = 0 ; q < 3 ; q++ )
      { if ( second[p][q] == 0.0 ) continue;  /* most of them */
        for ( r = 0 ; r < FACET_VERTS ; r++ )
          for ( s = r ; s < FACET_VERTS ; s++ )
            curve[r][s][p][q] +=
              weight*gauss2Dpt[m][r]*gauss2Dpt[m][s]*second[p][q];
      }
  }

  value = SDIM_dot(total,f_info->normal);
  cross_prod(total,s1,cross0);
  cross_prod(total,s2,cross1);
  for ( r = 0 ; r < FACET_VERTS ; r++ )
    for ( j = 0 ; j < 3 ; j++ )
      for ( k = 0 ; k < 3 ; k++ )
        part[r][k] += slope[r][j][k]*f_info->normal[j];
  for ( k = 0 ; k < 3 ; k++ )
  { f_info->grad[0][k] += (part[0][k] + cross1[k] - cross0[k])/2;
    f_info->grad[1][k] += (part[1][k] - cross1[k])/2;
    f_info->grad[2][k] += (part[2][k] + cross0[k])/2;
  }

  for ( s = 0 ; s < FACET_VERTS ; s++ )
    for ( p = 0 ; p < 3 ; p++ )
    { i = (p+1)%3;
      k = (p+2)%3;
      for ( q = 0 ; q < 3 ; q++ )
      { turn[1][s][p][q] = s2[i]*slope[s][k][q] - s2[k]*slope[s][i][q];
        turn[2][s][p][q] = s1[k]*slope[s][i][q] - s1[i]*slope[s][k][q];
        turn[0][s][p][q] = -turn[1][s][p][q] - turn[2][s][p][q];
      }
    }
  skew[0][0] = skew[1][1] = skew[2][2] = 0.0;
  skew[0][1] = total[2];  skew[1][0] = -total[2];
  skew[1][2] = total[0];  skew[2][1] = -total[0];
  skew[2][0] = total[1];  skew[0][2] = -total[1];
  for ( r = 0 ; r < FACET_VERTS ; r++ )
    for ( s = 0 ; s < FACET_VERTS ; s++ )
      for ( p = 0 ; p < 3 ; p++ )
        for ( q = 0 ; q < 3 ; q++ )
          f_info->hess[r][s][p][q] += (turn[r][s][p][q] + turn[s][r][q][p]
                + side[r][s]*skew[p][q]
                + (r <= s ? curve[r][s][p][q] : curve[s][r][q][p]))/2;

  return value/2;
} // end facet_vector_integral_hess()

/*********************************************************************

                  quadratic  facet_vector_integral method

Integral of vectorfield over facet.  2D facet in 3D only.

*********************************************************************/

/*********************************************************************
*
* function: facet_vector_integral_q()
*
* purpose:  method value
*
*/

REAL facet_vector_integral_q(struct qinfo *f_info)
{ int m,i;
  REAL value=0.0;
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  {
    REAL **tang = f_info->sides[m];
    gauss_formulas(f_info,&g,SDIM,0,m,gauss2D_num);
    for ( i = 0 ; i < g.nused ; i++ )
    { int j = g.used[i];
      int jj = (j+1)%SDIM; 
      int jjj = (j+2)%SDIM; 
      value += gauss2Dwt[m]*g.val[j]*
        (tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);
    }
  }
  return sign*value/2;  /* 2 is triangle factor */
} // end facet_vector_integral_q()


/*********************************************************************
*
* function: facet_vector_integral_q_grad()
*
* purpose:  method gradient
*
*/

REAL facet_vector_integral_q_grad(struct qinfo *f_info)
{ int m,n,i,j,k;
  REAL value = 0.0;
  REAL val;
  REAL *derivs;
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;

  for ( k = 0 ; k < FACET_CTRL ; k++ )
     for ( j = 0 ; j < SDIM ; j++ ) 
        f_info->grad[k][j] = 0.0;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
  { 
     REAL **gpp = gpolypartial[m];
     REAL wt = sign*0.5*gauss2Dwt[m]; /* include triangle factor */
     REAL **tang = f_info->sides[m];
     gauss_formulas(f_info,&g,SDIM,1,m,gauss2D_num);
     for ( n = 0 ; n < g.nused ; n++ )
     { int jj,jjj;
       j = g.used[n];
       jj = (j+1)%SDIM;
       jjj = (j+2)%SDIM;
       val = g.val[j];
       derivs = g.deriv + j*SDIM;
       value += wt*val*(tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);

       for ( k = 0 ; k < FACET_CTRL ; k++ )
        { 
          f_info->grad[k][jj] += wt*val
                *(gpp[0][k]*tang[1][jjj] - tang[0][jjj]*gpp[1][k]);
          f_info->grad[k][jjj] += wt*val
                *(tang[0][jj]*gpp[1][k] - gpp[0][k]*tang[1][jj]);
          for ( i = 0 ; i < SDIM ; i++ )
             f_info->grad[k][i] += wt*derivs[i]*gpoly[m][k]
                     *(tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);
        }
     }
  }

  return value;
} // end facet_vector_integral_q_grad()

/*********************************************************************
*
* function: facet_vector_integral_q_hess()
*
* purpose:  method gradient and hessian
*
*/

REAL facet_vector_integral_q_hess(struct qinfo *f_info)
{ int m,n,i,j,k,ii,kk;
  REAL value = 0.0;
  REAL val;
  REAL *derivs;
  REAL sign = facet_method_sign(f_info);
  struct gauss_block g;

  g.block = -1;
  for ( m = 0 ; m < gauss2D_num ; m++ )
   { REAL **gpp = gpolypartial[m];
     REAL wt = sign*0.5*gauss2Dwt[m]; /* include triangle factor */
     REAL **tang = f_info->sides[m];
     gauss_formulas(f_info,&g,SDIM,2,m,gauss2D_num);
     for ( n = 0 ; n < g.nused ; n++ )
     { int jj,jjj;
       j = g.used[n];
       jj = (j+1)%SDIM;
       jjj = (j+2)%SDIM;
       val = g.val[j];
       derivs = g.deriv + j*SDIM;
       value += wt*val*(tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);

       for ( k = 0 ; k < FACET_CTRL ; k++ )
       { f_info->grad[k][jj] += wt*val
                *(gpp[0][k]*tang[1][jjj] - tang[0][jjj]*gpp[1][k]);
         f_info->grad[k][jjj] += wt*val
                *(tang[0][jj]*gpp[1][k] - gpp[0][k]*tang[1][jj]);
         for ( i = 0 ; i < SDIM ; i++ )
             f_info->grad[k][i] += wt*derivs[i]*gpoly[m][k]
                     *(tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);
       }

        /* hessian */
        for ( k = 0 ; k < FACET_CTRL ; k++ )
          for ( kk = 0 ; kk < FACET_CTRL ; kk++ )
          { f_info->hess[k][kk][jj][jjj] += wt*val
                 *(gpp[0][k]*gpp[1][kk] - gpp[0][kk]*gpp[1][k]);
             f_info->hess[k][kk][jjj][jj] += wt*val
                 *(gpp[0][kk]*gpp[1][k] - gpp[0][k]*gpp[1][kk]);
             for ( ii = 0 ; ii < SDIM ; ii++ )
             { f_info->hess[k][kk][jj][ii] += wt*derivs[ii]*gpoly[m][kk]
                  *(gpp[0][k]*tang[1][jjj] - tang[0][jjj]*gpp[1][k]);
                f_info->hess[k][kk][jjj][ii] += wt*derivs[ii]*gpoly[m][kk]
                  *(tang[0][jj]*gpp[1][k] - gpp[0][k]*tang[1][jj]);
             }
             for ( i = 0 ; i < SDIM ; i++ )
             {
                for ( ii = 0 ; ii < SDIM ; ii++ )
                  f_info->hess[k][kk][i][ii] += 
                      wt*g.second[(j*SDIM+i)*SDIM+ii]*gpoly[m][k]*gpoly[m][kk]
                     *(tang[0][jj]*tang[1][jjj] - tang[0][jjj]*tang[1][jj]);
                f_info->hess[k][kk][i][jj] += wt*derivs[i]*gpoly[m][k]
                     *(gpp[0][kk]*tang[1][jjj] - tang[0][jjj]*gpp[1][kk]);
                f_info->hess[k][kk][i][jjj] += wt*derivs[i]*gpoly[m][k]
                     *(tang[0][jj]*gpp[1][kk] - gpp[0][kk]*tang[1][jj]);
             }
          }
     }
  }

  return value;
} // end facet_vector_integral_q_hess()


/***********************************************************************
    Named Method spherical_area
    Assumes vertices of a facet are on a unit sphere (in any dimension).
    Value is the area E of the spherical triangle, from
      tan(E/2) = S/D,  S = |det(a,b,c)|,  D = 1 + a.b + b.c + c.a
    which stays accurate for small, thin and degenerate triangles.
    S and D are written in terms of the sides. grad may be NULL.
***********************************************************************/

static REAL spherical_area_all(struct qinfo *f_info,REAL **grad)
{ REAL *u = f_info->sides[0][0], *w = f_info->sides[0][1];
  REAL uu = SDIM_dot(u,u), ww = SDIM_dot(w,w), uw = SDIM_dot(u,w);
  REAL vv = uu + ww - 2*uw;  /* square of third side */
  REAL sine2 = uu*ww - uw*uw - uu*vv*ww/4;
  REAL cosine = 4 - (uu+vv+ww)/2;
  REAL sine,denom;
  int j;

  if ( sine2 <= 0.0 ) /* degenerate, where the area has its minimum */
    return (cosine < 0.0) ? 2*M_PI : 0.0;
  sine = sqrt(sine2);
  if ( grad )
  { denom = sine2 + cosine*cosine;
    for ( j = 0 ; j < SDIM ; j++ )
    { REAL v = u[j] - w[j];
      REAL dSu = (ww*u[j] - uw*w[j] - (vv*ww*u[j] + uu*ww*v)/4)/sine;
      REAL dSw = (uu*w[j] - uw*u[j] - (uu*vv*w[j] - uu*ww*v)/4)/sine;
      REAL gu = 2*(cosine*dSu + sine*(2*u[j]-w[j]))/denom;
      REAL gw = 2*(cosine*dSw + sine*(2*w[j]-u[j]))/denom;
      grad[0][j] -= gu + gw;
      grad[1][j] += gu;
      grad[2][j] += gw;
    }
  }
  return 2*atan2(sine,cosine);
} // end spherical_area_all()

REAL spherical_area_value(struct qinfo *f_info)
{ return spherical_area_all(f_info,NULL);
} // end spherical_area_value()

REAL spherical_area_grad(struct qinfo *f_info)
{ return spherical_area_all(f_info,f_info->grad);
} // end spherical_area_grad()

