/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*                                                            *
*  Code for SVK and Neo_hookean submitted by                 *
*  Dr. Rabah Bouzidi                                         *
*  Institut de Recherche en Gnie Civil et Mcanique           *
*  (Civil Engineering and Mechanical Research Institut)      *
*  Nantes University                                         *
*  France                                                    *
*  Tl : +33 2 51 12 55 23                                    *
*  rabah.bouzidi@physique.univ-nantes.fr                     *
*************************************************************/

#include "include.h"

/************************************************************************
     Common part of SVK_elastic and neo_hookean, whose energy densities
     depend on the strain only through
        p = Tr(FQ) - 2   and   d = det(F)/det(S)
     where S is the Gram matrix of the sides of the unstrained facet,
     Q its inverse, and F the Gram matrix of the strained facet.
     All is kept as differences from the unstrained state, G = F - S, so
     that a small strain keeps its digits.
************************************************************************/
struct facet_strain {
  REAL q[2][2];  /* Q */
  REAL a[2][2];  /* adj(G)/det(S) */
  REAL k[2][2];  /* adj(F)/det(S) = Q + a */
  REAL p;        /* Tr(GQ) */
  REAL dm;       /* d - 1 */
  REAL gdet;     /* det(GQ) = dm - p */
  REAL gsq;      /* Tr(GQGQ) */
  REAL dets;     /* det(S) */
};

/* Derivatives of the energy density W(p,d) */
struct strain_partials {
  REAL p;        /* dW/dp */
  REAL sum;      /* dW/dp + dW/dd, 0 for zero stress */
  REAL d;        /* dW/dd */
  REAL pp,dd;    /* second derivatives; both methods have no mixed one */
};

static void get_facet_strain (REAL **, REAL *, struct facet_strain *);
static void strain_derivatives (struct qinfo *, struct facet_strain *,
   struct strain_partials *, REAL, int);
static REAL log_excess (REAL, REAL);
static int plane_stress (REAL, REAL, REAL *, REAL *, REAL *);

/***************************************************************
*
*  function: get_facet_strain()
*
*  purpose: strain of a facet with sides side[0], side[1] against
*           the Gram matrix s = {s11,s12,s22}, which has det > 0.
*/
static void get_facet_strain(
  REAL **side,
  REAL *s,
  struct facet_strain *st
)
{
  REAL f11 = SDIM_dot(side[0],side[0]);
  REAL f12 = SDIM_dot(side[0],side[1]);
  REAL f22 = SDIM_dot(side[1],side[1]);
  REAL g11 = f11 - s[0];
  REAL g12 = f12 - s[1];
  REAL g22 = f22 - s[2];
  REAL det = s[0]*s[2] - s[1]*s[1];
  REAL e11,e12,e21,e22;

  st->dets = det;
  st->q[0][0] = s[2]/det;
  st->q[0][1] = st->q[1][0] = -s[1]/det;
  st->q[1][1] = s[0]/det;
  st->a[0][0] = g22/det;
  st->a[0][1] = st->a[1][0] = -g12/det;
  st->a[1][1] = g11/det;
  st->k[0][0] = f22/det;
  st->k[0][1] = st->k[1][0] = -f12/det;
  st->k[1][1] = f11/det;

  e11 = g11*st->q[0][0] + g12*st->q[0][1];
  e12 = g11*st->q[0][1] + g12*st->q[1][1];
  e21 = g12*st->q[0][0] + g22*st->q[0][1];
  e22 = g12*st->q[0][1] + g22*st->q[1][1];
  st->p = e11 + e22;
  st->gdet = (g11*g22 - g12*g12)/det;
  st->dm = st->p + st->gdet;
  st->gsq = e11*e11 + 2*e12*e21 + e22*e22;
} // end get_facet_strain()

/***************************************************************
*
*  function: strain_derivatives()
*
*  purpose: gradient, and with METHOD_HESSIAN also the hessian, of
*           area*W(p,d) for the vertices of a facet.
*/
static void strain_derivatives(
  struct qinfo *f_info,
  struct facet_strain *st,
  struct strain_partials *w,
  REAL area,
  int mode
)
{
  static const int sign[FACET_VERTS][2] = {{-1,-1},{1,0},{0,1}};
  REAL **side = f_info->sides[0];
  REAL stress[2][2];  /* dW/dF */
  REAL ds[2][MAXCOORD],dp[2][MAXCOORD],dd[2][MAXCOORD]; /* by sides */
  int a,b,i,ii,j,jj;

  for ( a = 0 ; a < 2 ; a++ )
    for ( b = 0 ; b < 2 ; b++ )
      /* the same number, without cancellation near rest or collapse */
      if ( fabs(st->dm) < 0.5 )
        stress[a][b] = w->sum*st->q[a][b] + w->d*st->a[a][b];
      else
        stress[a][b] = w->p*st->q[a][b] + w->d*st->k[a][b];

  for ( a = 0 ; a < 2 ; a++ )
    for ( i = 0 ; i < SDIM ; i++ )
    { ds[a][i] = 2*(stress[a][0]*side[0][i] + stress[a][1]*side[1][i]);
      dp[a][i] = 2*(st->q[a][0]*side[0][i] + st->q[a][1]*side[1][i]);
      dd[a][i] = 2*(st->k[a][0]*side[0][i] + st->k[a][1]*side[1][i]);
    }

  for ( i = 0 ; i < SDIM ; i++ )
  { f_info->grad[1][i] = area*ds[0][i];
    f_info->grad[2][i] = area*ds[1][i];
    f_info->grad[0][i] = -(f_info->grad[1][i] + f_info->grad[2][i]);
  }

  if ( mode != METHOD_HESSIAN ) return;

  for ( i = 0 ; i < SDIM ; i++ )
    for ( ii = 0 ; ii < SDIM ; ii++ )
    { REAL h[2][2];  /* second derivatives by side[a][i] and side[b][ii] */
      REAL c = 2*w->d/st->dets;

      for ( a = 0 ; a < 2 ; a++ )
        for ( b = 0 ; b < 2 ; b++ )
          h[a][b] = w->pp*dp[a][i]*dp[b][ii] + w->dd*dd[a][i]*dd[b][ii]
                     + (i == ii ? 2*stress[a][b] : 0.0);
      /* the rest of the second derivatives of d */
      h[0][0] -= c*side[1][i]*side[1][ii];
      h[1][1] -= c*side[0][i]*side[0][ii];
      h[0][1] += c*(2*side[0][i]*side[1][ii] - side[1][i]*side[0][ii]);
      h[1][0] += c*(2*side[1][i]*side[0][ii] - side[0][i]*side[1][ii]);

      for ( j = 0 ; j < FACET_VERTS ; j++ )
        for ( jj = 0 ; jj < FACET_VERTS ; jj++ )
          for ( a = 0 ; a < 2 ; a++ )
            for ( b = 0 ; b < 2 ; b++ )
              f_info->hess[j][jj][i][ii] += area*sign[j][a]*sign[jj][b]*h[a][b];
    }
} // end strain_derivatives()

/************************************************************************
     Named method: SVK (Saint-Venant - Kirchhoff) potential
	 Psi = lambda/2*(tr(E))^2+mu*(E:E) - (3 lambda + 2 mu) * alpha*(theta)*tr(E)
	 with E=(C-I)/2 the Green-Lagrange Strain tensor
	 theta = T-T0 : temperture variation
	 alpha : thermal dilation coefficient 
     Written by  Dr. Rabah Bouzidi  
************************************************************************/
#define LAMBDA_NAME "SVK_lambda"
#define MU_NAME "SVK_mu"
#define ALPHA_NAME "SVK_alpha"
#define THETA_NAME "SVK_theta"
#define FORM_FACTORS_NAME "form_factors"
static int lambda_attr; /* number of lambda extra attribute */
static int mu_attr; /* number of mu extra attribute */
static int alpha_attr ; /* number of alpha extra attribute */
static int theta_attr ; /* number of theta extra attribute */
extern int form_factors_attr; /* number of form_factors extra attribute */
/***************************************************************
*
*  function: SVK_init()
*
*  purpose: Make sure needed extra attributes are present.
*              
*/
void SVK_init(
  int mode, /* energy or gradient */
  struct method_instance *mi
)
{ 
  if ( web.modeltype != LINEAR )
     kb_error(2811,"Saint-Veant - Kirchhoff method only for LINEAR model.\n",RECOVERABLE);

  if ( web.dimension != 2 )
     kb_error(2812,"Saint-Veant - Kirchhoff method only for SOAPFILM model.\n",
        RECOVERABLE);

  /* extra edge atribute */
  lambda_attr = find_attribute(FACET,LAMBDA_NAME);
  if ( lambda_attr < 0 ) /* not found */
     kb_error(2813,"Facet extra attribute SVK_lambda missing. Needed by SVK_elastic method.\n",RECOVERABLE);
  mu_attr = find_attribute(FACET,MU_NAME);
  if ( mu_attr < 0 ) /* not found */
     kb_error(2814,"Facet extra attribute SVK_mu missing. Needed by SVK_elastic method.\n",RECOVERABLE);

  alpha_attr = find_attribute(FACET,ALPHA_NAME);
  if ( alpha_attr < 0 ) /* not found */
     kb_error(2815,"Facet extra attribute alpha missing. Needed by Saint-Veant - Kirchhoff.\n",RECOVERABLE);

  theta_attr = find_attribute(FACET,THETA_NAME);
  if ( theta_attr < 0 ) /* not found */
     kb_error(2816,"Facet extra attribute theta missing. Needed by Saint-Veant - Kirchhoff.\n",RECOVERABLE);

  form_factors_attr = find_attribute(FACET,FORM_FACTORS_NAME);
  if ( form_factors_attr < 0 ) /* not found */
     kb_error(2817,"Facet extra attribute form_factors real[3] missing. Needed by Saint-Veant - Kirchhoff.\n",RECOVERABLE);

  if ( EXTRAS(FACET)[form_factors_attr].array_spec.datacount != 3 )
     kb_error(2818,"Facet extra attribute form_factors must have size 3.\n",
        RECOVERABLE);
} // end SVK_init()

/************************************************************************
*
* function: SVK_all()
*
* purpose: energy, gradient, and hessian for linear_elastic method.
*/
REAL SVK_all (struct qinfo *,int);

REAL SVK_all(
  struct qinfo *f_info,
  int mode /* METHOD_VALUE, METHOD_GRADIENT, or METHOD_HESSIAN */
)
{
  REAL *s;  /* pointer to extra attributes */
  REAL det;    /* det S */
  REAL lambda;  /* lambda coefficient  */
  REAL area;  /* reference area of facet (area of facet in initial configuration - undeformed facet)*/
  REAL mu; /* mu coefficient  */
  REAL alpha; /* Thermic dilatation coefficient */
  REAL theta ; /* Relative variation of temperture to the the reference state's temperature*/
  REAL beta;  /* thermal stress */
  REAL plane; /* lambda + 2*mu */
  REAL energy;
  struct facet_strain st;
  struct strain_partials w;

  lambda = *(REAL*)get_extra(f_info->id,lambda_attr);
  mu = *(REAL*)get_extra(f_info->id,mu_attr);
  alpha = *(REAL*)get_extra(f_info->id,alpha_attr);
  theta = *(REAL*)get_extra(f_info->id,theta_attr);

  s = (REAL*)get_extra(f_info->id,form_factors_attr);
  det = s[0]*s[2] - s[1]*s[1];
  if ( det <= 0.0 )
     { 
        if ( mode == METHOD_VALUE ) return 0.0;
        sprintf(errmsg," SVK_elastic: Facet %d has unstrained area 0.\n",
          ordinal(f_info->id)+1);
        kb_error(2895,errmsg,RECOVERABLE);
     }

  area = sqrt(det)/2.0;
  get_facet_strain(f_info->sides[0],s,&st);

 /*
 This expression of the potential takes into account the plane stress condition : Sig33 = 0.
 With E = GQ/2 the strain in the facet, that gives
 E33 = (beta - lambda*Tr(E))/(lambda+2*mu).
 */
  beta = (2.0*mu+3.0*lambda)*alpha*theta;
  plane = lambda + 2.0*mu;
  energy = area*(mu*st.gsq/4 + mu*(lambda*st.p*st.p/4 - beta*st.p)/plane
                  - beta*beta/2/plane);

  if ( mode == METHOD_VALUE ) return energy;

  /* Tr(GQGQ) = p*p + 2*p - 2*(d-1) */
  w.d = -mu/2;
  w.sum = mu*(st.p/2 + (lambda*st.p/2 - beta)/plane);
  w.p = w.sum - w.d;
  w.pp = mu*(lambda + mu)/plane;
  w.dd = 0.0;
  strain_derivatives(f_info,&st,&w,area,mode);

  return energy;
} // end SVK_all()

/**************************************************************
*
*  function: SVK_energy()  (Saint-Veant - Kirchhoff potential)
*
*  purpose: calculates energy of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL SVK_energy(struct qinfo *f_info)
{
 return SVK_all(f_info,METHOD_VALUE);
}
/**************************************************************
*
*  function: SVK_gradient()
*
*  purpose: calculates gradient of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL SVK_gradient(struct qinfo *f_info)
{
 return SVK_all(f_info,METHOD_GRADIENT);
}
/**************************************************************
*
*  function: SVK_hessian()
*
*  purpose: calculates hessian of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL SVK_hessian(struct qinfo *f_info)
{
 return SVK_all(f_info,METHOD_HESSIAN);
}

/***********************************************************************/
/************************************************************************
     Named method: Neo_Hookean
     Psi = mu/2*(Tr(C) - 3) - mu*ln(J) + lambda/2*ln(J)^2
     with C the 3D Cauchy-Green tensor and J = sqrt(det C).  The thickness
     strain C33 follows from the plane stress condition.
     Written by  Dr. Rabah Bouzidi  
************************************************************************/
#define NEO_LAMBDA_NAME "neo_lambda"
#define NEO_MU_NAME "neo_mu"
#define FORM_FACTORS_NAME "form_factors"
static int neo_lambda_attr; /* number of neo_lambda extra attribute */
static int neo_mu_attr; /* number of neo_mu extra attribute */
/***************************************************************
*
*  function: Neo_Hookean_init()
*
*  purpose: Make sure needed extra attributes are present.
*              
*/
void Neo_Hookean_init(
  int mode, /* energy or gradient */
  struct method_instance *mi
)
{ 

  if ( web.modeltype != LINEAR )
     kb_error(2819,"Neo_Hookean method only for LINEAR model.\n",RECOVERABLE);

  if ( web.dimension != 2 )
     kb_error(2829,"Neo_Hookean method only for SOAPFILM model.\n",
        RECOVERABLE);

  /* extra edge atribute */
  neo_lambda_attr = find_attribute(FACET,NEO_LAMBDA_NAME);
  if ( neo_lambda_attr < 0 ) /* not found */
     kb_error(2837,"Facet extra attribute neo_lambda missing. Needed by Neo_Hookean.\n",RECOVERABLE);
  neo_mu_attr = find_attribute(FACET,NEO_MU_NAME);
  if ( neo_mu_attr < 0 ) /* not found */
     kb_error(2838,"Facet extra attribute neo_mu missing. Needed by Neo_Hookean.\n",RECOVERABLE);

  form_factors_attr = find_attribute(FACET,FORM_FACTORS_NAME);
  if ( form_factors_attr < 0 ) /* not found */
     kb_error(2839,"Facet extra attribute form_factors real[3] missing. Needed by Neo_Hookean.\n",RECOVERABLE);

  if ( EXTRAS(FACET)[form_factors_attr].array_spec.datacount != 3 )
     kb_error(2850,"Facet extra attribute form_factors must have size 3.\n",
        RECOVERABLE);
} // end Neo_Hookean_init()

/************************************************************************
*
* function: neo_Hookean_all()
*
* purpose: energy, gradient, and hessian for neo_Hookean method.
*/
REAL Neo_Hookean_all (struct qinfo *,int);

REAL Neo_Hookean_all(
  struct qinfo *f_info,
  int mode /* METHOD_VALUE, METHOD_GRADIENT, or METHOD_HESSIAN */
)
{
  REAL *s;  /* pointer to extra attributes */
  REAL det;    /* det S */
  REAL lambda;  /* coefficient lambda */
  REAL area;  /* reference area of facet */
  REAL mu; /* coefficient mu */
  REAL energy;
  REAL r;     /* lambda/(2*mu) */
  REAL d;     /* det(F)/det(S) */
  REAL logd;
  REAL x,v,c; /* C33 - 1, ln(C33), C33 */
  REAL u;     /* 2*ln(J) = ln(d*C33) */
  struct facet_strain st;
  struct strain_partials w;
  int i,j;

  lambda = *(REAL*)get_extra(f_info->id,neo_lambda_attr);
  mu = *(REAL*)get_extra(f_info->id,neo_mu_attr);

  s = (REAL*)get_extra(f_info->id,form_factors_attr);
  det = s[0]*s[2] - s[1]*s[1];
  if ( det <= 0.0 )
     { 
        if ( mode == METHOD_VALUE ) return 0.0;
        sprintf(errmsg," Neo_Hookean: Facet %d has unstrained area 0.\n",
          ordinal(f_info->id)+1);
        kb_error(2852,errmsg,RECOVERABLE);
     }

  if ( mu == 0.0 ) /* then the thickness takes up any strain */
  { if ( mode != METHOD_VALUE )
      for ( j = 0 ; j < FACET_VERTS ; j++ )
        for ( i = 0 ; i < SDIM ; i++ )
          f_info->grad[j][i] = 0.0;
    return 0.0;
  }

  area = sqrt(det)/2.0;
  get_facet_strain(f_info->sides[0],s,&st);

  if ( fabs(st.dm) < 0.5 )
  { d = 1 + st.dm;
    logd = log1p(st.dm);
  }
  else /* sum of squares, for a nearly collapsed facet */
  { REAL **side = f_info->sides[0];
    for ( i = 0, d = 0.0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < i ; j++ )
      { REAL m = side[0][i]*side[1][j] - side[0][j]*side[1][i];
        d += m*m;
      }
    d /= det;
    if ( !(d > 0.0) || !is_finite(d) )
    { sprintf(errmsg,"neo_hookean: Facet %d has collapsed or has bad coordinates; its energy is not finite.\n",
          ordinal(f_info->id)+1);
      kb_error(5905,errmsg,RECOVERABLE);
    }
    logd = log(d);
  }

  r = lambda/mu/2;
  if ( !plane_stress(r,logd,&x,&v,&c) )
  { sprintf(errmsg,"neo_hookean: Facet %d has no plane stress state with neo_lambda %g and neo_mu %g.\n",
        ordinal(f_info->id)+1,(DOUBLE)lambda,(DOUBLE)mu);
    kb_error(5906,errmsg,RECOVERABLE);
  }
  u = fabs(r) > 1 ? -x/r : v + logd;

  /* Psi*2/mu = p + x - u + r*u*u/2, where u = logd + v; the terms
     of first order cancel. */
  energy = area*mu/2*((fabs(st.dm) < 0.1 ? log_excess(st.dm,logd) - st.gdet : st.p - logd)
              + log_excess(x,v) + r*u*u/2);

  if ( mode == METHOD_VALUE ) return energy;

  /* C33 is stationary, so it does not add to the first derivatives */
  w.d = -mu/2*c/d;
  w.sum = mu/2*(st.dm - x)/d;
  w.p = mu/2;
  w.pp = 0.0;
  w.dd = mu/2*c*(1 + r/(c + r))/d/d;
  strain_derivatives(f_info,&st,&w,area,mode);

  return energy;
} // end Neo_Hookean_all()

/**************************************************************
*
*  function: log_excess()
*
*  purpose: x - ln(1+x) without cancellation for small x.
*
*  input: x, and logx = ln(1+x)
*/
static REAL log_excess(REAL x, REAL logx)
{
  REAL sum = 0.0,power = 1.0,old;
  int n;

  if ( fabs(x) >= 0.1 ) return x - logx;
  for ( n = 2 ; n < 100 ; n++ )
  { old = sum;
    sum += power/n;
    if ( sum == old ) break;
    power *= -x;
  }
  return x*x*sum;
} // end log_excess()

/**************************************************************
*
*  function: plane_stress()
*
*  purpose: Find the thickness strain c = C33 of a neo_hookean facet
*           without stress across it,
*              (c - 1) + r*(ln(c) + logd) = 0,   r = lambda/(2*mu).
*           The solution can be written with the Lambert W function of
*           exp(1/r)/(r*d), but that overflows for small r.
*           The equation is convex or concave, so Newton steps
*           come to the solution from one side.
*
*  output: x = c - 1, v = ln(c), and c
*  return: 0 if there is no stable solution
*/
static int plane_stress(
  REAL r,
  REAL logd,
  REAL *x,
  REAL *v,
  REAL *c
)
{
  REAL step,last = 0.0;
  int n;

  *x = *v = 0.0; *c = 1.0;
  if ( !(r > -1.0) || !is_finite(r) ) return 0;

  for ( n = 0 ; n < 200 ; n++ )
  { if ( r > 0.0 && logd > 0.0 )  /* c < 1: solve for v */
    { step = -(*x + r*(*v + logd))/(*c + r);
      *v += step;
      *x = expm1(*v);
      *c = exp(*v);
    }
    else  /* solve for x */
    { step = -(*x + r*(*v + logd))*(*c)/(*c + r);
      *x += step;
      *c = 1 + *x;
      if ( !(*c > 0.0) || !(*c + r > 0.0) ) return 0;
      *v = log1p(*x);
    }
    /* The steps get shorter until rounding stops that. */
    if ( step == 0.0 ) return 1;
    if ( n > 1 && fabs(step) >= fabs(last)
          && fabs(step) <= 1e-6*(r > 0.0 && logd > 0.0 ? fabs(*v) : fabs(*x)) )
      return 1;
    last = step;
  }
  return 0;
} // end plane_stress()

/**************************************************************
*
*  function: Neo_Hookean_energy()
*
*  purpose: calculates energy of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL Neo_Hookean_energy(struct qinfo *f_info)
{
 return Neo_Hookean_all(f_info,METHOD_VALUE);
}

/**************************************************************
*
*  function: Neo_Hookean_gradient()
*
*  purpose: calculates gradient of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL Neo_Hookean_gradient(struct qinfo *f_info)
{
 return Neo_Hookean_all(f_info,METHOD_GRADIENT);
}

/**************************************************************
*
*  function: Neo_Hookean_hessian()
*
*  purpose: calculates hessian of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/
REAL Neo_Hookean_hessian(struct qinfo *f_info)
{
 return Neo_Hookean_all(f_info,METHOD_HESSIAN);
}


/***********************************************************************/
/************************************************************************
     Named method: general_linear_elastic

     Linear elastic strain energy on facets, fully general model.

     Let S be Gram matrix of unstrained facet (dots of sides).
     Let Q be the inverse of S.
     Let F be Gram matrix of strained facet.
     Let C = (FQ-I)/2, the Cauchy-Green strain tensor.
     Let v be Poisson ratio.
     Then energy density is 
        C_ij K_ijkl C_kl / 2
     Each facet has extra attribute array elastic_coeff[6] in order
     { xx*xx, yy*yy, xx*yy, xx*xy, yy*xy, xy*xy }
     for its K_ijkl (should not include factors of 2 and 4 due to symmetry)
     and extra attribute array form_factors[3] = {s11,s12,s22}
     where sij = dot(si,sj) and s1 = (v1-v0), s2 = (v2-v0).

************************************************************************/

#define ELASTIC_COEFF_NAME "elastic_coeff"
#define ELASTIC_BASE_NAME "elastic_basis"
static int coeff_attr; /* number of elastic_coeff extra attribute */
static int elastic_base_attr; /* number of form_factors extra attribute */

/***************************************************************
*
*  function: general_linear_elastic_init()
*
*  purpose: Make sure needed extra attributes are present.
*              
*
*/

void general_linear_elastic_init(
  int mode, /* energy or gradient */
  struct method_instance *mi
)
{ struct extra *ex;

  if ( web.modeltype != LINEAR )
     kb_error(4015,"general_linear_elastic method only for LINEAR model.\n",
       RECOVERABLE);

  if ( web.dimension != 2 ) 
     kb_error(4022,"general_linear_elastic method only for SOAPFILM model.\n",
        RECOVERABLE);

  /* extra edge atribute */
  coeff_attr = find_attribute(FACET,ELASTIC_COEFF_NAME);
  if ( coeff_attr < 0 ) /* not found */
     kb_error(3201,"Facet extra attribute elastic_coeff missing. Needed by general_linear_elastic.\n",RECOVERABLE);

  elastic_base_attr = find_attribute(FACET,ELASTIC_BASE_NAME);
  if ( elastic_base_attr < 0 ) /* not found */
     kb_error(3203,"Facet extra attribute elastic_basis real[2][2] missing. Needed by general_linear_elastic.\n",RECOVERABLE);

  ex = &EXTRAS(FACET)[elastic_base_attr];
  if ( ex->array_spec.dim != 2 || ex->array_spec.sizes[0] != 2  || ex->array_spec.sizes[1] != 2 )
     kb_error(3204,
      "Facet extra attribute elastic_basis must have dimension [2][2].\n",
        RECOVERABLE);

  ex = &EXTRAS(FACET)[coeff_attr];
  if ( ex->array_spec.dim != 1 || ex->array_spec.sizes[0] != 6 )
    kb_error(3205,
      "Facet extra attribute elastic_coeff must have 1 dimension and size 6.\n",
        RECOVERABLE);
} // end general_linear_elastic_init()

/************************************************************************
*
* function: general_linear_elastic_all()
*
* purpose: energy, gradient, and hessian for linear_elastic method.
*/

REAL general_linear_elastic_all(
  struct qinfo *f_info,
  int mode /* METHOD_VALUE, METHOD_GRADIENT, or METHOD_HESSIAN */
)
{
  REAL s[2][2],*sptr;  /* pointer to extra attributes */
  REAL **side; 
  REAL q11,q12,q21,q22;  /* Q entries */
  REAL det;    /* det S */
  REAL area;  /* reference area of facet */
  REAL * coeff;  /* elastic coeff extra attribute */
  REAL elastic_coeff[2][2][2][2];
  REAL f11,f12,f21,f22;
  REAL c11,c12,c21,c22;
  REAL energy;
  REAL dc11dv[FACET_VERTS][MAXCOORD];
  REAL dc12dv[FACET_VERTS][MAXCOORD];
  REAL dc21dv[FACET_VERTS][MAXCOORD];
  REAL dc22dv[FACET_VERTS][MAXCOORD];
  REAL ddc11dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  REAL ddc12dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  REAL ddc21dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  REAL ddc22dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  int i,j,ii,jj;

  coeff = (REAL*)get_extra(f_info->id,coeff_attr);
  elastic_coeff[0][0][0][0] = coeff[0];
  elastic_coeff[1][1][1][1] = coeff[1];
  elastic_coeff[0][0][1][1] = coeff[2];
  elastic_coeff[1][1][0][0] = coeff[2];
  elastic_coeff[0][0][0][1] = coeff[3]/2;
  elastic_coeff[0][0][1][0] = coeff[3]/2;
  elastic_coeff[0][1][0][0] = coeff[3]/2;
  elastic_coeff[1][0][0][0] = coeff[3]/2;
  elastic_coeff[1][1][1][0] = coeff[4]/2;
  elastic_coeff[0][1][1][1] = coeff[4]/2;
  elastic_coeff[1][0][1][1] = coeff[4]/2;
  elastic_coeff[1][1][0][1] = coeff[4]/2;
  elastic_coeff[1][0][1][0] = coeff[5]/4;
  elastic_coeff[1][0][0][1] = coeff[5]/4;
  elastic_coeff[0][1][0][1] = coeff[5]/4;
  elastic_coeff[0][1][1][0] = coeff[5]/4;

  /* get unstrained sides in columns of S and get inverse */
  sptr = (REAL*)get_extra(f_info->id,elastic_base_attr);
  s[0][0] = sptr[0]; s[1][0] = sptr[1]; s[0][1] = sptr[2]; s[1][1] = sptr[3];
  det = s[0][0]*s[1][1] - s[0][1]*s[1][0];
  if ( det == 0.0 )
  { if ( mode == METHOD_VALUE ) return 0.0;
    sprintf(errmsg,
      "general_linear_elastic: Facet %s has unstrained area 0.\n",
        ELNAME(f_info->id));
    kb_error(3206,errmsg,RECOVERABLE);
  }
  area = fabs(det)/2;
  q11 = s[1][1]/det; q12 = -s[0][1]/det; q21 = -s[1][0]/det; q22 = s[0][0]/det;

  /* Gram matrix of strained sides */
  side = f_info->sides[0];
  f11 = SDIM_dot(side[0],side[0]);
  f21 = f12 = SDIM_dot(side[0],side[1]);
  f22 = SDIM_dot(side[1],side[1]);

  /* Strain matrix */
  c11 = (q11*f11*q11 + q11*f12*q21 + q21*f21*q11 + q21*f22*q21 - 1)/2;
  c12 = (q11*f11*q12 + q11*f12*q22 + q21*f21*q12 + q21*f22*q22)/2;
  c21 = c12;
  c22 = (q12*f11*q12 + q12*f12*q22 + q22*f21*q12 + q22*f22*q22 - 1)/2;

  energy = c11*c11*elastic_coeff[0][0][0][0] 
         + c11*c12*elastic_coeff[0][0][0][1] 
         + c11*c22*elastic_coeff[0][0][1][1] 
         + c11*c21*elastic_coeff[0][0][1][0] 
         + c12*c11*elastic_coeff[0][1][0][0] 
         + c12*c12*elastic_coeff[0][1][0][1] 
         + c12*c22*elastic_coeff[0][1][1][1] 
         + c12*c21*elastic_coeff[0][1][1][0] 
         + c21*c11*elastic_coeff[1][0][0][0] 
         + c21*c12*elastic_coeff[1][0][0][1] 
         + c21*c22*elastic_coeff[1][0][1][1] 
         + c21*c21*elastic_coeff[1][0][1][0] 
         + c22*c11*elastic_coeff[1][1][0][0] 
         + c22*c12*elastic_coeff[1][1][0][1] 
         + c22*c22*elastic_coeff[1][1][1][1] 
         + c22*c21*elastic_coeff[1][1][1][0] ;
  energy *= area/2;
   

  if ( mode == METHOD_VALUE ) return energy;

  /* gradient */

  for ( i = 0 ; i < SDIM  ; i++ )
  {

  dc11dv[1][i] = (q11*2*side[0][i]*q11 + q11*side[1][i]*q21 + q21*side[1][i]*q11                  )/2;
  dc11dv[2][i] = (q11*side[0][i]*q21 + q21*side[0][i]*q11 + q21*2*side[1][i]*q21                 )/2;
  dc12dv[1][i] = (q11*2*side[0][i]*q12 + q11*side[1][i]*q22 + q21*side[1][i]*q12                 )/2;
  dc12dv[2][i] = (q11*side[0][i]*q22 + q21*side[0][i]*q12 + q21*2*side[1][i]*q22                 )/2;
  dc21dv[1][i] = dc12dv[1][i];
  dc21dv[2][i] = dc12dv[2][i];
  dc22dv[1][i] = (q12*2*side[0][i]*q12 + q12*side[1][i]*q22 + q22*side[1][i]*q12                 )/2;
  dc22dv[2][i] = (q12*side[0][i]*q22 + q22*side[0][i]*q12 + q22*2*side[1][i]*q22                 )/2;
     dc11dv[0][i] = -(dc11dv[1][i] + dc11dv[2][i]);
     dc12dv[0][i] = -(dc12dv[1][i] + dc12dv[2][i]);
     dc21dv[0][i] = -(dc21dv[1][i] + dc21dv[2][i]);
     dc22dv[0][i] = -(dc22dv[1][i] + dc22dv[2][i]);
  }


  for ( j = 0 ; j < FACET_VERTS  ; j++ )
     for ( i = 0 ; i < SDIM  ; i++ )
     { f_info->grad[j][i] = area*(
           c11*dc11dv[j][i]*elastic_coeff[0][0][0][0] 
         + c11*dc12dv[j][i]*elastic_coeff[0][0][0][1] 
         + c11*dc22dv[j][i]*elastic_coeff[0][0][1][1] 
         + c11*dc21dv[j][i]*elastic_coeff[0][0][1][0] 
         + c12*dc11dv[j][i]*elastic_coeff[0][1][0][0] 
         + c12*dc12dv[j][i]*elastic_coeff[0][1][0][1] 
         + c12*dc22dv[j][i]*elastic_coeff[0][1][1][1] 
         + c12*dc21dv[j][i]*elastic_coeff[0][1][1][0] 
         + c21*dc11dv[j][i]*elastic_coeff[1][0][0][0] 
         + c21*dc12dv[j][i]*elastic_coeff[1][0][0][1] 
         + c21*dc22dv[j][i]*elastic_coeff[1][0][1][1] 
         + c21*dc21dv[j][i]*elastic_coeff[1][0][1][0] 
         + c22*dc11dv[j][i]*elastic_coeff[1][1][0][0] 
         + c22*dc12dv[j][i]*elastic_coeff[1][1][0][1] 
         + c22*dc22dv[j][i]*elastic_coeff[1][1][1][1] 
         + c22*dc21dv[j][i]*elastic_coeff[1][1][1][0]);
      /* don't need to divide by 2 here, since only doing 
         derivative of second term and using symmetry */
     }

  if ( mode == METHOD_GRADIENT ) return energy;

  /* hessian */

  for ( i = 0 ; i < SDIM  ; i++ )
  {
     ddc11dv[1][i][1] = (q11*2*q11)/2;
     ddc11dv[1][i][2] = ( q11*q21 + q21*q11 )/2;

     ddc11dv[2][i][1] = (q11*q21 + q21*q11 )/2;
     ddc11dv[2][i][2] = (q21*2*q21)/2;
   
     ddc12dv[1][i][1] = (q11*2*q12 )/2;
     ddc12dv[1][i][2] = ( q11*q22 + q21*q12 )/2;

  ddc12dv[2][i][1] = (q11*q22 + q21*q12)/2;
  ddc12dv[2][i][2] = (q21*2*q22 )/2;

  ddc21dv[1][i][1] = ddc12dv[1][i][1];
  ddc21dv[1][i][2] = ddc12dv[1][i][2];

     ddc21dv[2][i][1] = ddc12dv[2][i][1];
     ddc21dv[2][i][2] = ddc12dv[2][i][2];

     ddc22dv[1][i][1] = (q12*2*q12)/2;
     ddc22dv[1][i][2] = (q12*q22 + q22*q12)/2;

     ddc22dv[2][i][1] = (q12*q22 + q22*q12)/2;
     ddc22dv[2][i][2] = (q22*2*q22)/2;

     for ( j = 1 ; j < FACET_VERTS;  j++ )
     { 
        ddc11dv[0][i][j] = -(ddc11dv[1][i][j] + ddc11dv[2][i][j]);
        ddc12dv[0][i][j] = -(ddc12dv[1][i][j] + ddc12dv[2][i][j]);
        ddc21dv[0][i][j] = -(ddc21dv[1][i][j] + ddc21dv[2][i][j]);
        ddc22dv[0][i][j] = -(ddc22dv[1][i][j] + ddc22dv[2][i][j]);
        ddc11dv[j][i][0] = -(ddc11dv[j][i][1] + ddc11dv[j][i][2]);
        ddc12dv[j][i][0] = -(ddc12dv[j][i][1] + ddc12dv[j][i][2]);
        ddc21dv[j][i][0] = -(ddc21dv[j][i][1] + ddc21dv[j][i][2]);
        ddc22dv[j][i][0] = -(ddc22dv[j][i][1] + ddc22dv[j][i][2]);
     }
     ddc11dv[0][i][0] = -(ddc11dv[1][i][0] + ddc11dv[2][i][0]);
     ddc12dv[0][i][0] = -(ddc12dv[1][i][0] + ddc12dv[2][i][0]);
     ddc21dv[0][i][0] = -(ddc21dv[1][i][0] + ddc21dv[2][i][0]);
     ddc22dv[0][i][0] = -(ddc22dv[1][i][0] + ddc22dv[2][i][0]);
  }

  for ( j = 0 ; j < FACET_VERTS  ; j++ )
     for ( i = 0 ; i < SDIM  ; i++ )
        for ( jj = 0 ; jj < FACET_VERTS  ; jj++ )
        {
          f_info->hess[j][jj][i][i] += area*(
           c11*ddc11dv[j][i][jj]*elastic_coeff[0][0][0][0] 
         + c11*ddc12dv[j][i][jj]*elastic_coeff[0][0][0][1] 
         + c11*ddc22dv[j][i][jj]*elastic_coeff[0][0][1][1] 
         + c11*ddc21dv[j][i][jj]*elastic_coeff[0][0][1][0] 
         + c12*ddc11dv[j][i][jj]*elastic_coeff[0][1][0][0] 
         + c12*ddc12dv[j][i][jj]*elastic_coeff[0][1][0][1] 
         + c12*ddc22dv[j][i][jj]*elastic_coeff[0][1][1][1] 
         + c12*ddc21dv[j][i][jj]*elastic_coeff[0][1][1][0] 
         + c21*ddc11dv[j][i][jj]*elastic_coeff[1][0][0][0] 
         + c21*ddc12dv[j][i][jj]*elastic_coeff[1][0][0][1] 
         + c21*ddc22dv[j][i][jj]*elastic_coeff[1][0][1][1] 
         + c21*ddc21dv[j][i][jj]*elastic_coeff[1][0][1][0] 
         + c22*ddc11dv[j][i][jj]*elastic_coeff[1][1][0][0] 
         + c22*ddc12dv[j][i][jj]*elastic_coeff[1][1][0][1] 
         + c22*ddc22dv[j][i][jj]*elastic_coeff[1][1][1][1] 
         + c22*ddc21dv[j][i][jj]*elastic_coeff[1][1][1][0]);


          for ( ii = 0 ; ii < SDIM  ; ii++ )
             f_info->hess[j][jj][i][ii] += area*(
                 dc11dv[jj][ii]*dc11dv[j][i]*elastic_coeff[0][0][0][0] 
               + dc11dv[jj][ii]*dc12dv[j][i]*elastic_coeff[0][0][0][1] 
               + dc11dv[jj][ii]*dc22dv[j][i]*elastic_coeff[0][0][1][1] 
               + dc11dv[jj][ii]*dc21dv[j][i]*elastic_coeff[0][0][1][0] 
               + dc12dv[jj][ii]*dc11dv[j][i]*elastic_coeff[0][1][0][0] 
               + dc12dv[jj][ii]*dc12dv[j][i]*elastic_coeff[0][1][0][1] 
               + dc12dv[jj][ii]*dc22dv[j][i]*elastic_coeff[0][1][1][1] 
               + dc12dv[jj][ii]*dc21dv[j][i]*elastic_coeff[0][1][1][0] 
               + dc21dv[jj][ii]*dc11dv[j][i]*elastic_coeff[1][0][0][0] 
               + dc21dv[jj][ii]*dc12dv[j][i]*elastic_coeff[1][0][0][1] 
               + dc21dv[jj][ii]*dc22dv[j][i]*elastic_coeff[1][0][1][1] 
               + dc21dv[jj][ii]*dc21dv[j][i]*elastic_coeff[1][0][1][0] 
               + dc22dv[jj][ii]*dc11dv[j][i]*elastic_coeff[1][1][0][0] 
               + dc22dv[jj][ii]*dc12dv[j][i]*elastic_coeff[1][1][0][1] 
               + dc22dv[jj][ii]*dc22dv[j][i]*elastic_coeff[1][1][1][1] 
               + dc22dv[jj][ii]*dc21dv[j][i]*elastic_coeff[1][1][1][0]);

         }

  return energy;
}  /* end general_linear_elastic_all() */

/**************************************************************
*
*  function: general_linear_elastic_energy()
*
*  purpose: calculates energy of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL general_linear_elastic_energy(struct qinfo *f_info)
{
 return general_linear_elastic_all(f_info,METHOD_VALUE);
}



/**************************************************************
*
*  function: general_linear_elastic_gradient()
*
*  purpose: calculates gradient of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL general_linear_elastic_gradient(struct qinfo *f_info)
{
 return general_linear_elastic_all(f_info,METHOD_GRADIENT);
}


/**************************************************************
*
*  function: general_linear_elastic_hessian()
*
*  purpose: calculates hessian of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL general_linear_elastic_hessian(struct qinfo *f_info)
{
 return general_linear_elastic_all(f_info,METHOD_HESSIAN);
}


/***********************************************************************/
/************************************************************************
     Named method: dirichlet_elastic

     Dirichlet elastic strain energy on facets.
     For conformal mappings.

     Let S be Gram matrix of unstrained facet (dots of sides).
     Let Q be the inverse of S.
     Let F be Gram matrix of strained facet.
     Let C = FQ, the linear deformation matrix
     Then energy density is 
       Tr(CC^T)

     Each facet extra attribute array form_factors[3] = {s11,s12,s22}
     where sij = dot(si,sj) and s1 = (v1-v0), s2 = (v2-v0).

************************************************************************/

#define FORM_FACTORS_NAME "form_factors"
extern int form_factors_attr; /* number of form_factors extra attribute */

/***************************************************************
*
*  function: dirichlet_elastic_init()
*
*  purpose: Make sure needed extra attributes are present.
*              
*
*/

void dirichlet_elastic_init(
  int mode, /* energy or gradient or hessian */
  struct method_instance *mi
)
{ 

  if ( web.modeltype != LINEAR )
     kb_error(4529,"dirichlet_elastic method only for LINEAR model.\n",RECOVERABLE);

  if ( web.dimension != 2 )
     kb_error(4150,"dirichlet_elastic method only for SOAPFILM model.\n",
        RECOVERABLE);

  form_factors_attr = find_attribute(FACET,FORM_FACTORS_NAME);
  if ( form_factors_attr < 0 ) /* not found */
     kb_error(4152,"Facet extra attribute form_factors real[3] missing. Needed by dirichlet_elastic.\n",RECOVERABLE);

  if ( EXTRAS(FACET)[form_factors_attr].array_spec.datacount < 3 )
     kb_error(4153,"Facet extra attribute form_factors must have size 3.\n",
        RECOVERABLE);
} // end dirichlet_elastic_init()

/************************************************************************
*
* function: dirichlet_elastic_all()
*
* purpose: energy, gradient, and hessian for dirichlet_elastic method.
*/
REAL dirichlet_elastic_all (struct qinfo *,int);

REAL dirichlet_elastic_all(
  struct qinfo *f_info,
  int mode /* METHOD_VALUE, METHOD_GRADIENT, or METHOD_HESSIAN */
)
{
  REAL *s;  /* pointer to extra attributes */
  REAL **side; 
  REAL q11,q12,q22;  /* Q entries */
  REAL det;    /* det S */
  REAL area;  /* reference area of facet */
  REAL f11,f12,f22;
  REAL c11,c22;
  REAL energy;
  REAL dc11dv[FACET_VERTS][MAXCOORD];
  REAL dc22dv[FACET_VERTS][MAXCOORD];
  REAL ddc11dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  REAL ddc22dv[FACET_VERTS][MAXCOORD][FACET_VERTS];
  int i,j,jj;

  s = (REAL*)get_extra(f_info->id,form_factors_attr);
  det = s[0]*s[2] - s[1]*s[1];
  if ( det <= 0.0 )
  { if ( mode == METHOD_VALUE ) return 0.0;
    sprintf(errmsg,"dirichlet_elastic: Facet %s has unstrained area <= 0.\n",
      ELNAME(f_info->id));
    kb_error(4154,errmsg,RECOVERABLE);
  }
  area = sqrt(det)/2;
  q11 = s[2]/det; q12 = -s[1]/det; q22 = s[0]/det;

  side = f_info->sides[0];
  f11 = SDIM_dot(side[0],side[0]);
  f12 = SDIM_dot(side[0],side[1]);
  f22 = SDIM_dot(side[1],side[1]);

  c11 = f11*q11 + f12*q12;
  c22 = f12*q12 + f22*q22;

  energy = (c11 + c22)*area; 

  if ( mode == METHOD_VALUE ) return energy;

  /* gradient */

  for ( i = 0 ; i < SDIM  ; i++ )
  {
     dc11dv[1][i] = 2*side[0][i]*q11 + side[1][i]*q12;
     dc11dv[2][i] =                          side[0][i]*q12;
     dc22dv[1][i] = side[1][i]*q12;
     dc22dv[2][i] = side[0][i]*q12 + 2*side[1][i]*q22;
     dc11dv[0][i] = -(dc11dv[1][i] + dc11dv[2][i]);
     dc22dv[0][i] = -(dc22dv[1][i] + dc22dv[2][i]);
  }


  for ( j = 0 ; j < FACET_VERTS  ; j++ )
     for ( i = 0 ; i < SDIM  ; i++ )
     { f_info->grad[j][i] = (dc11dv[j][i] + dc22dv[j][i]) * area;
     }

  if ( mode == METHOD_GRADIENT ) return energy;

  /* hessian */

  for ( i = 0 ; i < SDIM  ; i++ )
  {
     ddc11dv[1][i][1] = 2*q11;
     ddc11dv[1][i][2] = q12;

     ddc11dv[2][i][1] = q12;
     ddc11dv[2][i][2] = 0.0;

     ddc22dv[1][i][1] = 0.0;
     ddc22dv[1][i][2] = q12;

     ddc22dv[2][i][1] = q12;
     ddc22dv[2][i][2] = 2*q22;

     for ( j = 1 ; j < FACET_VERTS;  j++ )
     { 
        ddc11dv[0][i][j] = -(ddc11dv[1][i][j] + ddc11dv[2][i][j]);
        ddc22dv[0][i][j] = -(ddc22dv[1][i][j] + ddc22dv[2][i][j]);
        ddc11dv[j][i][0] = -(ddc11dv[j][i][1] + ddc11dv[j][i][2]);
        ddc22dv[j][i][0] = -(ddc22dv[j][i][1] + ddc22dv[j][i][2]);
     }
     ddc11dv[0][i][0] = -(ddc11dv[1][i][0] + ddc11dv[2][i][0]);
     ddc22dv[0][i][0] = -(ddc22dv[1][i][0] + ddc22dv[2][i][0]);
  }

  for ( j = 0 ; j < FACET_VERTS  ; j++ )
     for ( i = 0 ; i < SDIM  ; i++ )
        for ( jj = 0 ; jj < FACET_VERTS  ; jj++ )
        {
          f_info->hess[j][jj][i][i] += 
                (ddc11dv[j][i][jj] + ddc22dv[j][i][jj]) * area;

         }

  return energy;
} // end dirichlet_elastic_all()

/**************************************************************
*
*  function: dirichlet_elastic_energy()
*
*  purpose: calculates energy of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL dirichlet_elastic_energy(struct qinfo *f_info)
{
 return dirichlet_elastic_all(f_info,METHOD_VALUE);
}



/**************************************************************
*
*  function: dirichlet_elastic_gradient()
*
*  purpose: calculates gradient of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL dirichlet_elastic_gradient(struct qinfo *f_info)
{
 return dirichlet_elastic_all(f_info,METHOD_GRADIENT);
}


/**************************************************************
*
*  function: dirichlet_elastic_hessian()
*
*  purpose: calculates hessian of one facet due to potential
*
*  input: info about vertex is in qinfo structure.
*
*/

REAL dirichlet_elastic_hessian(struct qinfo *f_info)
{
 return dirichlet_elastic_all(f_info,METHOD_HESSIAN);
}

/***********************************************************************
*
* function: bouzidi_init()
*
* purpose: initial checks for bouzidi method
*/

void bouzidi_init(
  int mode,
  struct method_instance *mi
)
{ 
  if ( web.representation != SOAPFILM )
     kb_error(4580,"bouzidi method: model is not SOAPFILM.\n",RECOVERABLE);
  if ( web.modeltype != LINEAR )
     kb_error(4581,"bouzidi method: model is not LINEAR.\n",RECOVERABLE);


} // end bouzidi_init()

/***********************************************************************
*
* function: bouzidi_value()
*
* purpose: dummy energy
*
* Note: v_info->x[] has 6 sets of vertex coordinates, the three facet
*       vertices followed by the three outlying neighbors.
*/

REAL bouzidi_value(struct qinfo *f_info)
{ return 1.0;
}

/***********************************************************************
*
* function: bouzidi_gradient()
*
* purpose: dummy gradient
*/

REAL bouzidi_gradient(struct qinfo *f_info)
{ return 0.0;
}

/***********************************************************************
*
* function: bouzidi_hessian()
*
* purpose: dummy hessian
*/

REAL bouzidi_hessian(struct qinfo *f_info)
{ return 0.0;
}
