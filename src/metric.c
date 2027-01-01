/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/************************************************************************
*
*  File:  metric.c
*
*  Contents: Functions to calculate area, energy and their gradients
*                according to the LINEAR STRING model.
*                With background metric.
*/

#include "include.h"

/************************************************************************
*
*  function: metric_at()
*
*  purpose:  Values of the metric at a point, and its first and second
*            derivatives if there is room given for them.  A conformal metric
*            has only the component [0][0].  The room belongs to the caller,
*            since several threads may do this at the same time.
*/

static void metric_at(
  REAL *x,
  element_id id,
  REAL **g,
  REAL ***dg,   /* or NULL */
  REAL ****ddg  /* or NULL */
)
{ int i,j,mu,nu;
  int comps = web.conformal_flag ? 1 : SDIM;

  for ( i = 0 ; i < comps ; i++ )
    for ( j = 0 ; j <= i ; j++ )  /* symmetric */
    { if ( ddg )
        eval_second(&web.metric[i][j],x,SDIM,&g[i][j],dg[i][j],ddg[i][j],id);
      else if ( dg ) eval_all(&web.metric[i][j],x,SDIM,&g[i][j],dg[i][j],id);
      else g[i][j] = eval(&web.metric[i][j],x,id,NULL);
      if ( i == j ) continue;
      g[j][i] = g[i][j];
      if ( dg )
        for ( mu = 0 ; mu < SDIM ; mu++ ) dg[j][i][mu] = dg[i][j][mu];
      if ( ddg )
        for ( mu = 0 ; mu < SDIM ; mu++ )
          for ( nu = 0 ; nu < SDIM ; nu++ )
            ddg[j][i][mu][nu] = ddg[i][j][mu][nu];
    }
} // end metric_at()

/************************************************************************
*
*  function: metric_products()
*
*  purpose:  Products of tangent vectors in the metric.  Every calculation
*            with CONFORMAL_METRIC or METRIC has to take them from here, so
*            that all refuse the same metrics: a length, an area of two
*            tangents or a determinant that is negative by more than rounding
*            is an error.
*
*  return:   Their determinant, or 0 for a degenerate element.  A has the
*            adjoint of the matrix of products.
*/

static REAL metric_products(
  REAL **tang,
  REAL **g,     /* from metric_at() */
  int dim,      /* number of tangents */
  REAL **A
)
{ int i,j,mu,nu;
  REAL size[MAXCOORD];   /* of the terms, for rounding */
  REAL all = 1.0,det;
  int bad = 0;

  for ( i = 0 ; i < dim ; i++ )
  { for ( j = 0 ; j <= i ; j++ )
      A[i][j] = A[j][i] = web.conformal_flag ?
          g[0][0]*SDIM_dot(tang[i],tang[j]) :
          quadratic_form(tang[i],g,tang[j],SDIM);
    if ( web.conformal_flag ) size[i] = fabs(A[i][i]);
    else
      for ( mu = 0, size[i] = 0.0 ; mu < SDIM ; mu++ )
        for ( nu = 0 ; nu < SDIM ; nu++ )
          size[i] += fabs(tang[i][mu]*g[mu][nu]*tang[i][nu]);
    all *= size[i];
    if ( A[i][i] < -1e-12*size[i] ) bad = 1;
    for ( j = 0 ; j < i ; j++ )
      if ( A[i][i]*A[j][j] - A[i][j]*A[i][j] < -1e-10*size[i]*size[j] )
        bad = 1;
  }
  det = det_adjoint(A,dim);
  if ( bad || (det < -1e-10*all) )
    kb_error(2170,"Metric not positive definite.\n",RECOVERABLE);
  return (det < 0.0) ? 0.0 : det;
} // end metric_products()

/************************************************************************
*
*  Calculates all forces on control points due to edge and
*  accumulates them at each control point.
*/

void edge_force_l_metric(edge_id e_id)
{
  REAL v[MAXCOORD],len,f,fp,*tforce,*hforce;
  int i,j,k;
  vertex_id tv = get_edge_tailv(e_id);
  vertex_id hv = get_edge_headv(e_id);
  REAL density = get_edge_density(e_id);
  REAL g[MAXCOORD][MAXCOORD];
  REAL g_partial[MAXCOORD][MAXCOORD][MAXCOORD];
  REAL *xt=get_coord(tv);
  REAL *xh=get_coord(hv);
  REAL midx[MAXCOORD];
  REAL gg=0.0,gg_partial[MAXCOORD];

  /* force due to linear tension, metric evaluated at midpoint */
  for ( i = 0 ; i < SDIM ; i++ )
  { midx[i] = (xt[i] + xh[i])/2;
    v[i] = xh[i] - xt[i];
  }
  if ( web.conformal_flag )
  { eval_all(&web.metric[0][0],midx,SDIM,&gg,gg_partial,e_id);
    len = gg*SDIM_dot(v,v);
  }
  else
  { for ( i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        eval_all(&web.metric[i][j],midx,SDIM,&g[i][j],g_partial[i][j],e_id);
    for ( len = 0.0, i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        len += v[i]*g[i][j]*v[j];
  }
  len = sqrt(len);
  tforce = get_force(tv);
  hforce = get_force(hv);
  for ( k = 0 ; k < SDIM ; k++ )
  { if ( web.conformal_flag )
    { fp = gg_partial[k]*SDIM_dot(v,v);
      f  = gg*v[k];
    }
    else
      for ( f = fp = 0.0, i = 0 ; i < SDIM ; i++ )
      { for ( j = 0 ; j < SDIM ; j++ )
          fp += g_partial[i][j][k]*v[i]*v[j]/4;
        f += g[k][i]*v[i];
      }
    tforce[k] += density*(f-fp)/len;
    hforce[k] -= density*(f+fp)/len;
  }
  set_edge_length(e_id,len);

} // end edge_force_l_metric()


/************************************************************************
*
*  Returns energy due to one edge.
*
*/

void edge_energy_l_metric(edge_id e_id)
{
  REAL energy;
  REAL midx[MAXCOORD];
  int i,j;
  vertex_id tv = get_edge_tailv(e_id);
  vertex_id hv = get_edge_headv(e_id);
  REAL *xt=get_coord(tv);
  REAL *xh=get_coord(hv);
  REAL v[MAXCOORD];
  REAL euclidean;

  /* energy due to linear tension, metric evaluated at midpoint */
  for ( i = 0 ; i < SDIM ; i++ )
  { midx[i] = (xt[i] + xh[i])/2;
    v[i] = xh[i] - xt[i];
  }
  if ( web.conformal_flag )
  { REAL gg = eval(&web.metric[0][0],midx,e_id,NULL);
    euclidean = SDIM_dot(v,v);
    energy = gg*euclidean;
  }
  else
    for ( energy = 0.0, i = 0 ; i < SDIM ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
        energy += v[i]*v[j]*eval(&web.metric[i][j],midx,e_id,NULL);
  energy = sqrt(energy);

  if ( web.representation == STRING )
      /* don't count triple junction as area */
      add_total_area(energy);

  energy *= get_edge_density(e_id);
  add_total_energy(energy);

} // end edge_energy_l_metric()

/************************************************************************
*
*  Function: edge_energy_q_metric()
*
    Purpose:  Finds energy due to one edge in metric model.
*
*  Quadratic version.
*/

void edge_energy_q_metric(edge_id e_id)
{
  REAL *pt[EDGE_CTRL];
  REAL tang[MAXCOORD];
  vertex_id v[EDGE_CTRL];
  int i,j,k;
  REAL gpt[MAXCOORD];
  REAL len;
  REAL euclidean;

  v[0] = get_edge_tailv(e_id);
  v[1] = get_edge_midv(e_id);
  v[2] = get_edge_headv(e_id);
  for ( i = 0 ; i < EDGE_CTRL ; i++ )
    pt[i] = get_coord(v[i]);
     
  /* calculate tangents at integration points and accumulate */
  for ( i = 0 ; i < EDGE_INTERP ; i++ )
  { for ( j = 0 ; j < SDIM ; j ++ )
    { tang[j] = 0.0;
      gpt[j] = 0.0;
      for ( k = 0 ; k < EDGE_CTRL ; k++ )
      { tang[j] += sdip[k][i]*pt[k][j];
        gpt[j] += gcombo[k][i]*pt[k][j];
      }
    }
    if ( web.conformal_flag )
    { euclidean = eval(&web.metric[0][0],gpt,e_id,NULL);
      len = euclidean*SDIM_dot(tang,tang);
    }
    else
      for ( len = 0.0, k = 0 ; k < SDIM ; k++ )
        for ( j = 0 ; j < SDIM ; j++ )
          len += tang[k]*tang[j]*eval(&web.metric[k][j],gpt,e_id,NULL);
    len = gauss2wt[i]*sqrt(len);
    if ( web.representation == STRING )
    { /* don't count triple junction as area */
      add_total_area(len);
    }

    len *= get_edge_density(e_id);
    add_total_energy(len);
  }
     
  return;
} // end edge_energy_q_metric()

/************************************************************************
*
*  Function: edge_force_q_metric()
*
*  Purpose:  Finds force due to one edge in metric model.
*
*  Quadratic version.
*/

void edge_force_q_metric(edge_id e_id)
{
  REAL *pt[EDGE_CTRL];
  REAL tang[MAXCOORD];
  vertex_id v[EDGE_CTRL];
  int i,j,k,m,n;
  REAL gpt[MAXCOORD];
  REAL g[MAXCOORD][MAXCOORD];
  REAL g_partial[MAXCOORD][MAXCOORD][MAXCOORD];
  REAL *force[EDGE_CTRL];
  REAL f,fp,fudge;
  REAL density = get_edge_density(e_id);
  REAL len;
  REAL vv = 1.0;
          
  v[0] = get_edge_tailv(e_id);
  v[1] = get_edge_midv(e_id);
  v[2] = get_edge_headv(e_id);
  for ( i = 0 ; i < EDGE_CTRL ; i++ )
  { pt[i] = get_coord(v[i]);
    force[i] = get_force(v[i]);
  }
     
  /* calculate tangents at integration points and accumulate */
  for ( i = 0 ; i < EDGE_INTERP ; i++ )
  { for ( j = 0 ; j < SDIM ; j ++ )
    { tang[j] = 0.0;
      gpt[j] = 0.0;
      for ( k = 0 ; k < EDGE_CTRL ; k++ )
      { tang[j] += sdip[k][i]*pt[k][j];
        gpt[j] += gcombo[k][i]*pt[k][j];
      }
    }
    if ( web.conformal_flag )
    { eval_all(&web.metric[0][0],gpt,SDIM,&g[0][0],g_partial[0][0],e_id);
      vv = SDIM_dot(tang,tang);
      len = vv*g[0][0];
    }
    else
    { for ( k = 0 ; k < SDIM ; k++ )
        for ( j = 0 ; j < SDIM ; j++ )
          eval_all(&web.metric[k][j],gpt,SDIM,&g[k][j],g_partial[k][j],e_id);
        for ( len = 0.0, k = 0 ; k < SDIM ; k++ )
          for ( j = 0 ; j < SDIM ; j++ )
            len += tang[k]*g[k][j]*tang[j];
    }
    if ( len <= 0.0 ) continue;
    len = sqrt(len);
    fudge = density*gauss2wt[i]/len/2;
    for ( m = 0 ; m < EDGE_CTRL ; m++ )
      for ( n = 0 ; n < SDIM ; n++ )
      { if ( web.conformal_flag )
        { fp = g_partial[0][0][n]*vv;
          f  = g[0][0]*v[n];
        }
        else
          for ( f = fp = 0.0, k = 0 ; k < SDIM ; k++ )
          { for ( j = 0 ; j < SDIM ; j++ )
              fp += g_partial[k][j][n]*v[k]*v[j];
            f += g[n][k]*v[k];
          }
          force[m][n] -= fudge*(2*sdip[m][i]*f + gcombo[m][i]*fp);
     }
  }

  return;
} // end edge_energy_q_metric()

/**********************************************************************
*
*  function: simplex_energy_metric()
*
*  purpose:  universal simplex area calculator.  Does both linear
*                and quadratic models.
*
*  return value: area of simplex. caller must multiply by facet density.
*
*  globals used: web.dimension
*                     SDIM
*                     gauss_wt
*                     gauss_pt
*                     gpoly
*                     gpolypartial
*                     ctrl_num
*                     gauss2D_num
*
**********************************************************************/

REAL simplex_energy_metric(
  element_id id, /* for vertex attributes in the metric, or NULLID */
  REAL **pt  /* pointer to list of vertex coords for simplex */
                    /* order must agree with that used to set up gauss arrays */
)
{ int k;
  REAL gpt[MAXPARTIALS+1];
  REAL area = 0.0;  /* total */
  MAT2D(tang,MAXCOORD,MAXCOORD);
  MAT2D(g,MAXCOORD,MAXCOORD);
  MAT2D(prods,MAXCOORD,MAXCOORD);

  /* calculate integrands at integration points and accumulate */
  for ( k = 0 ; k < gauss2D_num ; k++ )
  { /* get gauss pt */
    vec_mat_mul(gpoly[k],pt,gpt,ctrl_num,SDIM);

    /* get tangents */
    mat_mult(gpolypartial[k],pt,tang,web.dimension,ctrl_num, SDIM);

    gpt[POINT_NUMBER] = k;
    metric_at(gpt,id,g,NULL,NULL);
    area += gauss2Dwt[k]*sqrt(metric_products(tang,g,web.dimension,prods));
  }

  return area/web.simplex_factorial;
} // end simplex_energy_metric()


/**********************************************************************
*
*  function: simplex_force_metric()
*
*  purpose:  Universal simplex force calculator.  Does both linear
*                and quadratic models.  Adds forces to vertices.
*
*  globals used: web.dimension
*                     SDIM
*                     gauss_wt
*                     gauss_pt
*                     gpoly
*                     gpolypartial
*                     ctrl_num
*                     gauss2D_num
*
**********************************************************************/

void simplex_force_metric(
  element_id id,  /* for vertex attributes in the metric, or NULLID */
  REAL **pt,      /* coords to used (unwrapped ) */
                  /* order must agree with that used to set up gauss arrays */
  REAL density,   /* surface tension of facet */
  REAL **forces
)
{ int i,j,k,mu,nu,m,n;
  REAL gpt[MAXPARTIALS+1];
  REAL area = 0.0;  /* total */
  REAL tempvec1[MAXCOORD],tempvec2[MAXCOORD];
  REAL qsum[MAXCOORD];
  REAL vv[MAXCOORD][MAXCOORD];
  MAT2D(tang,MAXCOORD,MAXCOORD);
  MAT2D(g,MAXCOORD,MAXCOORD);
  MAT3D(dg,MAXCOORD,MAXCOORD,MAXCOORD);
  MAT2D(prods,MAXCOORD,MAXCOORD);  /* adjoint of the products */

  /* calculate integrands at integration points and accumulate */
  for ( k = 0 ; k < gauss2D_num ; k++ )
  { /* get gauss pt */
    vec_mat_mul(gpoly[k],pt,gpt,ctrl_num,SDIM);

    /* get tangents */
    mat_mult(gpolypartial[k],pt,tang,web.dimension,ctrl_num,SDIM);

    gpt[POINT_NUMBER] = k;
    metric_at(gpt,id,g,dg,NULL);
    if ( web.conformal_flag )
      for (  i = 0 ; i < web.dimension ; i++ )
        for ( j = 0 ; j <= i ; j++ )
          vv[i][j] = vv[j][i] = SDIM_dot(tang[i],tang[j]);
    area = metric_products(tang,g,web.dimension,prods);
    if ( area <= 0.0 )
    { kb_error(1581,"Zero area facet.\n",WARNING);
      for ( m = 0 ; m < ctrl_num ; m++ )
        for ( mu = 0 ; mu < SDIM ; mu++ )
          forces[m][mu] = 0.0;
      return;
    }
    area = sqrt(area);

    for (  i = 0 ; i < web.dimension ; i++ )
      for ( j = 0 ; j < web.dimension ; j++ )
      { REAL factor = 
          gauss2Dwt[k]*density*prods[j][i]/2/area/web.simplex_factorial;

        if ( web.conformal_flag )
        { for ( m = 0 ; m < SDIM ; m++ )
          { tempvec1[m] = g[0][0]*tang[i][m];
            tempvec2[m] = g[0][0]*tang[j][m];
          }
          for ( n = 0 ; n < SDIM ; n++ )
            qsum[n] = dg[0][0][n]*vv[i][j];
        }
        else
        { matvec_mul(g,tang[i],tempvec1,SDIM,SDIM);
          matvec_mul(g,tang[j],tempvec2,SDIM,SDIM);
          for ( n = 0 ; n < SDIM ; n++ )
            for ( qsum[n] = 0.0,mu = 0 ; mu < SDIM ; mu++ )
              for ( nu = 0 ; nu < SDIM ; nu++ )
                 qsum[n] += tang[i][mu]*dg[mu][nu][n]*tang[j][nu];
        }

        for ( m = 0 ; m < ctrl_num ; m++ )
          for ( mu = 0 ; mu < SDIM ; mu++ )
          { forces[m][mu] -= factor* 
                              (gpolypartial[k][j][m]*tempvec1[mu]
                                  + gpolypartial[k][i][m]*tempvec2[mu]
                                  + gpoly[k][m]*qsum[mu]);
          }
      } 
    }

  return;
} // end simplex_force_metric()

/*********************************************************************
*
*  function: metric_form_to_vector()
*
*  purpose: convert form to vector using metric tensor.
*              Does conversion in place.
*/

void  metric_form_to_vector(
  REAL *x,  /* coordinates */
  REAL *f   /* form incoming, vector outgoing */
)
{ int i,j;
  REAL temp[MAXCOORD];
  REAL rr,rf;
  MAT2D(g,MAXCOORD,MAXCOORD);

  if ( klein_metric_flag )
  { /* M^-1 = (I - rxr)*(1-r^2) */
    rr = SDIM_dot(x,x);
    rf = SDIM_dot(x,f);
    for ( j = 0 ; j < SDIM ; j++ )
      f[j] = (f[j] - x[j]*rf)*(1-rr);
    return;
  }

  if ( web.conformal_flag )
  { REAL gg = eval(&web.metric[0][0],x,NULLID,NULL);
    if ( gg == 0.0 )
      kb_error(1343,"Metric evaluates to zero.\n",WARNING);
    else for ( j = 0 ; j < SDIM ; j++ )
      f[j] /= gg;
    return;
  }

  /* if here, have general metric */
  for (  i = 0 ; i < SDIM ; i++ )
     for ( j = 0 ; j < SDIM ; j++ )
         g[i][j] = eval(&web.metric[i][j],x,NULLID,NULL);
  mat_inv(g,SDIM);
  matvec_mul(g,f,temp,SDIM,SDIM);
  memcpy((char*)f,(char*)temp,SDIM*sizeof(REAL));

} // end metric_form_to_vector()


/***********************************************************************
                             Metric_facet_area Method
                             General metric
                             Works for edges, facets, and simplices
***********************************************************************/

REAL metric_area_all (struct qinfo*,int);

/* Integration over an edge or facet, for every model. */
struct measure_rule {
  int dim;              /* of the element */
  int ctrl;             /* number of control points */
  int points;           /* number of integration points */
  REAL factorial;       /* the weights add to 1, not to the simplex */
  struct gauss_lag *gl; /* of the Lagrange model */
  int edge;
  /* at the present point, from measure_rule_point(): */
  REAL *poly;           /* basis functions */
  REAL **part;          /* their derivatives, by parameter */
  REAL edge_poly[EDGE_CTRL];
  REAL edge_part[EDGE_CTRL];
  REAL *edge_row[1];
};

static void measure_rule_start(struct measure_rule *r, int type)
{ r->edge = (type == EDGE);
  r->dim = r->edge ? 1 : web.dimension;
  r->factorial = r->edge ? 1.0 : web.simplex_factorial;
  r->gl = NULL;
  if ( web.modeltype == LAGRANGE )
  { r->gl = &gauss_lagrange[r->dim]
                   [r->edge ? web.gauss1D_order : web.gauss2D_order];
    r->ctrl = r->gl->lagpts;
    r->points = r->gl->gnumpts;
  }
  else
  { r->ctrl = r->edge ? edge_ctrl : ctrl_num;
    r->points = r->edge ? gauss1D_num : gauss2D_num;
  }
} // end measure_rule_start()

/* Returns the weight of the point. */
static REAL measure_rule_point(struct measure_rule *r, int k)
{ int m;

  if ( r->gl )
  { r->poly = r->gl->gpoly[k];
    r->part = r->gl->gpolypart[k];
    return r->gl->gausswt[k];
  }
  if ( r->edge )
  { for ( m = 0 ; m < r->ctrl ; m++ )
    { r->edge_poly[m] = gauss1poly[m][k];
      r->edge_part[m] = gauss1polyd[m][k];
    }
    r->poly = r->edge_poly;
    r->edge_row[0] = r->edge_part;
    r->part = r->edge_row;
    return gauss1Dwt[k];
  }
  r->poly = gpoly[k];
  r->part = gpolypartial[k];
  return gauss2Dwt[k];
} // end measure_rule_point()

/**********************************************************************
*
*  function: element_measure()
*
*  purpose:  Length of an edge or area of a facet in the metric of the
*            model, without its density.  With euclid nonzero, or without a
*            metric, the Euclidean one.  Does not depend on any quantity, and
*            does not change the stored length or area.
*/

REAL element_measure(element_id id, int euclid)
{ struct measure_rule rule;
  int type = id_type(id);
  int metric_here = web.metric_flag && !klein_metric_flag && !euclid;
  int i,j,k;
  REAL gpt[MAXPARTIALS+1];
  REAL sum = 0.0;
  MAT2D(x,MAXVCOUNT,MAXCOORD);
  MAT2D(tang,MAXCOORD,MAXCOORD);
  MAT2D(g,MAXCOORD,MAXCOORD);
  MAT2D(prods,MAXCOORD,MAXCOORD);

  if ( type == EDGE )
  { if ( web.modeltype == LINEAR )
    { REAL *tail = get_coord(get_edge_tailv(id));
      get_edge_side(id,x[1]);  /* works in the simplex model, too */
      for ( j = 0 ; j < SDIM ; j++ )
      { x[0][j] = tail[j];
        x[1][j] += tail[j];
      }
    }
    else get_edge_verts(id,x,NULL);
  }
  else if ( web.representation == SIMPLEX )
  { vertex_id *v = get_facet_vertices(id);
    for ( i = 0 ; i <= web.dimension ; i++ )
      for ( j = 0 ; j < SDIM ; j++ ) x[i][j] = get_coord(v[i])[j];
  }
  else get_facet_verts(id,x,NULL);

  if ( klein_metric_flag && !euclid )
    return (type == EDGE) ? klein_length(x[1],x[0]) : klein_area(x);

  measure_rule_start(&rule,type);
  for ( k = 0 ; k < rule.points ; k++ )
  { REAL wt = measure_rule_point(&rule,k);
    REAL det;
    mat_mult(rule.part,x,tang,rule.dim,rule.ctrl,SDIM);
    if ( metric_here )
    { vec_mat_mul(rule.poly,x,gpt,rule.ctrl,SDIM);
      gpt[POINT_NUMBER] = k;  /* for vertex attributes */
      metric_at(gpt,id,g,NULL,NULL);
      det = metric_products(tang,g,rule.dim,prods);
    }
    else
    { for ( i = 0 ; i < rule.dim ; i++ )
        for ( j = 0 ; j <= i ; j++ )
          prods[i][j] = prods[j][i] = SDIM_dot(tang[i],tang[j]);
      det = det_adjoint(prods,rule.dim);
      if ( det < 0.0 ) det = 0.0;
      if ( web.modeltype == LINEAR )  /* the same at all points */
        return sqrt(det)/rule.factorial;
    }
    sum += wt*sqrt(det);
  }
  return sum/rule.factorial;
} // end element_measure()

/* Sum over the elements of the dimension of the model. */
REAL euclidean_measure(void)
{ element_id id;
  REAL sum = 0.0;

  FOR_ALL_ELEMENTS((web.representation == STRING) ? EDGE : FACET,id)
    sum += element_measure(id,1);
  return sum;
} // end euclidean_measure()

/**********************************************************************
*
*  function: metric_area_init()
*
*  purpose: make sure general metric is in effect.
*/
void metric_area_init(
  int mode,
  struct method_instance *mi
)
{ if ( web.conformal_flag || !web.metric_flag )
     kb_error(1583,"Cannot use metric_facet_area or metric_edge_length method without a general metric.\n",
      RECOVERABLE);
  if ( (basic_gen_methods[mi->gen_method].type == EDGE) &&
       (web.representation == SIMPLEX) && (web.dimension != 2) )
     kb_error(5909,"metric_edge_length needs edges of dimension 1, but those of this simplex model have another one.\n",
      RECOVERABLE);
} // end metric_area_init()

/**********************************************************************
*
*  function: metric_area_hess()
*
*  purpose:  Universal simplex metric area hess.  Does both linear
*                and quadratic models.  
*
*  globals used: web.dimension
*                     SDIM
*                     gauss_wt
*                     gauss_pt
*                     gpoly
*                     gpolypartial
*                     ctrl_num
*                     gauss2D_num
*
**********************************************************************/

REAL metric_area_all(
  struct qinfo *q_info,
  int mode /* gradient or hessian */
)
{
  REAL density=0.0;  /* surface tension of facet */
  REAL **grad = q_info->grad;
  int i,j,k,mu,nu,m,n;
  REAL *gpt;
  REAL area = 0.0;  /* total */
  REAL value = 0.0;
  struct measure_rule rule;  /* of this type of element */
  int dim,cpts;

  MAT2D(metric,MAXCOORD,MAXCOORD);
  MAT3D(metric_partial,MAXCOORD,MAXCOORD,MAXCOORD);
  MAT4D(metric_second,MAXCOORD,MAXCOORD,MAXCOORD,MAXCOORD);
  REAL det;
  MAT2D(adjA,MAXCOORD,MAXCOORD); /* adjoint of TGT */
  REAL ****adjAdA = NULL;
  MAT2D(dA,MAXCOORD,MAXCOORD); /* derivative of TGT */
  REAL **DdetA = NULL; /* derivs of det */
  MAT2D(GT,MAXCOORD,MAXCOORD); /* GT */
  MAT3D(DGT,MAXCOORD,MAXCOORD,MAXCOORD); /* derivative of GT */
  MAT4D(TDDGT,MAXCOORD,MAXCOORD,MAXCOORD,MAXCOORD); /* 2nd derivative of TGT */
  REAL sum,tr1,tr2,dda,factor;
  int a,b;

  switch(id_type(q_info->id))
  { case EDGE: 
       if ( METH_INSTANCE(q_info->method)->flags & USE_DENSITY )
          density = get_edge_density(q_info->id);
       else density = 1.0;
       break;
    case FACET: 
       if ( METH_INSTANCE(q_info->method)->flags & USE_DENSITY )
          density = get_facet_density(q_info->id); 
       else density = 1.0;
       break;
    default: kb_error(1584,"Metric_area method only for edge and facet.\n",
       RECOVERABLE);
  }

  measure_rule_start(&rule,id_type(q_info->id));
  dim = rule.dim;
  cpts = rule.ctrl;

  DdetA = dmatrix(0,cpts-1,0,MAXCOORD-1); /* derivs of det */
  adjAdA = dmatrix4(cpts,MAXCOORD,MAXCOORD,MAXCOORD); /* adjoint of TGT times dA */

  /* calculate integrands at integration points and accumulate */
  for ( k = 0 ; k < rule.points ; k++ )
  { REAL **tang = q_info->sides[k];
    REAL wt = measure_rule_point(&rule,k);
    REAL *gp = rule.poly;    /* basis functions here */
    REAL **gpp = rule.part;  /* and their derivatives */
    gpt = q_info->gauss_pt[k];

    metric_at(gpt,q_info->id,metric,
       (mode == METHOD_VALUE) ? NULL : metric_partial,
       (mode == METHOD_HESSIAN) ? metric_second : NULL);
    det = metric_products(tang,metric,dim,adjA);
    if ( det == 0.0 ) continue;  /* degenerate element */
      area = sqrt(det);
      value += wt*area;
      if ( mode == METHOD_VALUE ) continue;

      /* adjA now has adjoint transpose (but assuming symmetry) */

      /* get some useful products */
      for ( i = 0 ; i < SDIM ; i++ )
        for ( a = 0 ; a < dim ; a++ )
           GT[i][a] = SDIM_dot(metric[i],tang[a]);
      for ( i = 0 ; i < SDIM ; i++ )
        for ( j = 0 ; j < SDIM ; j++ )
          for ( a = 0 ; a < dim ; a++ )
          { for ( n = 0, sum = 0.0 ; n < SDIM ; n++ )
                sum += metric_partial[i][n][j]*tang[a][n];
             DGT[i][j][a] = sum;
          }

      factor = wt*density/2/area/rule.factorial;
      /* get determinant gradients with respect to control pt coords */
      for ( m = 0 ; m < cpts ; m++ )
        for ( i = 0 ; i < SDIM ; i++ )
        {  for ( a = 0 ; a < dim ; a++ )
             for ( b = 0 ; b <= a ; b++ )
             { sum = 0.0;
               for ( mu = 0 ; mu < SDIM ; mu++ )
                  sum += tang[a][mu]*DGT[mu][i][b];
               dA[a][b] = dA[b][a] = sum*gp[m]
                     + gpp[a][m]*GT[i][b]
                     + gpp[b][m]*GT[i][a];
             }
             mat_mult(adjA,dA,adjAdA[m][i],dim,dim,
                 dim);
             /* gradient is trace */
             for ( a = 0, sum = 0.0 ; a < dim ; a++ )
                sum += adjAdA[m][i][a][a];
             DdetA[m][i] = sum;
             grad[m][i] += factor*sum;
          }

      if ( mode == METHOD_GRADIENT ) continue;

      /* now, second derivatives and Hessians */    
        for ( i = 0 ; i < SDIM ; i++ )
         for ( j = 0 ; j < SDIM ; j++ )
          for ( a = 0 ; a < dim ; a++ )
            for ( b = 0 ; b < dim ; b++ )
             { sum = 0.0;
               for ( mu = 0 ; mu < SDIM ; mu++ )
                 for ( nu = 0 ; nu < SDIM ; nu++ )
                    sum += tang[a][mu]*metric_second[mu][nu][i][j]*tang[b][nu];
               TDDGT[a][i][j][b] = sum;
             }
        factor = wt*density/4/area/det/rule.factorial;
        for ( m = 0 ; m < cpts ; m++ )
         for ( i = 0 ; i < SDIM ; i++ )
          for ( n = 0 ; n <= m ; n++ )
            for ( j = 0 ; j < SDIM ; j++ )
            { tr1 = 0.0;
              tr2 = 0.0;
              for ( a = 0 ; a < dim ; a++ )
                for ( b = 0 ; b < dim ; b++ )
                { dda  = gpp[a][m]*gp[n]*DGT[i][j][b];
                  dda += gpp[a][n]*gp[m]*DGT[j][i][b];
                  dda += gpp[b][n]*gp[m]*DGT[j][i][a];
                  dda += gpp[b][m]*gp[n]*DGT[i][j][a];
                  dda += gpp[a][m]*gpp[b][n]*metric[i][j];
                  dda += gpp[a][n]*gpp[b][m]*metric[j][i];
                  dda += gp[m]*gp[n]*TDDGT[a][i][j][b];
                  tr2 += adjA[a][b]*dda;
                  tr1 += adjAdA[m][i][a][b]*adjAdA[n][j][b][a];
                }
              q_info->hess[m][n][i][j] += factor*(DdetA[m][i]*DdetA[n][j]
                      - 2*tr1 + 2*det*tr2);
            }     
     } /* end gauss loop */

  /* fill in symmetric part */
  if ( mode == METHOD_HESSIAN )
    for ( m = 0 ; m < cpts ; m++ )
      for ( i = 0 ; i < SDIM ; i++ )
        for ( n = m+1 ; n < cpts ; n++ )
          for ( j = 0 ; j < SDIM ; j++ )
            q_info->hess[m][n][i][j] = q_info->hess[n][m][j][i];

  area = value/rule.factorial;
  if ( mode == METHOD_VALUE ) publish_measure(q_info,area);

  free_matrix4(adjAdA);
  free_matrix(DdetA);

  return density*area;
} /* end metric_area_all() */

REAL metric_area_value(struct qinfo *q_info)
{ return metric_area_all(q_info,METHOD_VALUE);
}

REAL metric_area_grad(struct qinfo *q_info)
{ return metric_area_all(q_info,METHOD_GRADIENT);
}

REAL metric_area_hess(struct qinfo *q_info)
{ return metric_area_all(q_info,METHOD_HESSIAN);
}
