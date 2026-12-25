/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/**********************************************************************
*
*  File: sqcurve.c
*
*  Purpose: Does calculations needed for including square curvature
*              in energy. Linear model only.
*/

#include "include.h"
REAL total_sqcurve;  /* total square curvature integral */
REAL total_length;

int h0_flag; /* set to use (H - H_0)^2 */
REAL h0_value;  /* value of H_0 */

REAL selfsim_coeff; /* self similarity */

/***********************************************************************
*
*  Function: find_h_zero()
*
*  Purpose: Find the prescribed mean curvature h_zero for all square
*           curvature energies: a real scalar vertex attribute, or else a
*           global variable. Sets h0_attr, or *value for a global.
*
*  Return:  H0_IN_ATTR, H0_IN_GLOBAL, or 0 if there is no h_zero.
*/

int find_h_zero(REAL *value)
{ int k,eltype;

  h0_attr = find_attribute(VERTEX,"h_zero");
  if ( h0_attr >= 0 )
  { struct extra *ex = EXTRAS(VERTEX) + h0_attr;
    if ( (ex->type != REAL_TYPE) || (ex->array_spec.datacount != 1) )
    { h0_attr = -1;
      kb_error(8760,
       "The vertex attribute h_zero must be a single real for curvature energies.\n",
          RECOVERABLE);
      return 0;
    }
    return H0_IN_ATTR;
  }
  if ( find_extra("h_zero",&eltype) >= 0 )
  { sprintf(errmsg,
      "Curvature energies need h_zero on vertices or as a global, not on type %s.\n",
         typenames[eltype]);
    kb_error(8761,errmsg,RECOVERABLE);
    return 0;
  }
  k = lookup_global("h_zero");
  if ( k < 0 ) return 0;
  *value = globals(k)->value.real;
  return H0_IN_GLOBAL;
} // end find_h_zero()

/***********************************************************************
*
*  Function: sqcurve_settings()
*
*  Purpose: Read h_zero and the self similarity coefficient.
*/

static void sqcurve_settings()
{
  h0_flag = find_h_zero(&h0_value);
  if ( self_similar_flag )
  { int param = lookup_global(SELFSIM_NAME);
    if ( param < 0 ) /* missing, so add */
    { param = add_global(SELFSIM_NAME);
      globals(param)->value.real = 1.0;  /* default */
      globals(param)->flags |=  ORDINARY_PARAM | RECALC_PARAMETER | ALWAYS_RECALC;
    }
    selfsim_coeff = globals(param)->value.real/6; /* area and volume factor */
    if ( h0_flag == 0 ) { h0_flag = H0_IN_GLOBAL; h0_value = 0.0; }
  }
} // end sqcurve_settings()

/***********************************************************************
*
*  Function: sqcurve_energy_init()
*
*  Purpose: Initializes data structures for square curvature.
*           Call before doing facet loop in calc_energy or calc_force.
*/

void sqcurve_energy_init()
{
  total_sqcurve = 0.0;
  total_length  = 0.0;
  if ( web.representation != SOAPFILM ) return; /* not needed for string */

  sqcurve_settings();
  v_curve = (struct v_curve_t *)temp_calloc(web.skel[VERTEX].max_ord+1,
                         sizeof(struct v_curve_t));
} // end sqcurve_energy_init()

/********************************************************************
*
*  Function: sqcurve_energy()
*
*  Purpose:  Adds the area, area gradient and normal of a facet to its
*            vertices. Call in the facet loop of calc_energy or calc_force.
*
*/

void sqcurve_energy(
  vertex_id *v_id,  /* vertex list for facet */
  REAL (*side)[MAXCOORD]  /* side vectors */
)
{ 
  REAL t1t1,t1t2,t2t2;
  REAL det;
  struct v_curve_t *vc[FACET_VERTS];
  int i,j;
  REAL area;

  t1t1 = SDIM_dot(side[0],side[0]);
  t1t2 = SDIM_dot(side[0],side[1]);
  t2t2 = SDIM_dot(side[1],side[1]);

  det = t1t1*t2t2 - t1t2*t1t2;

  area = sqrt(det)/2;
  for ( i = 0 ; i < FACET_VERTS ; i++ )
  { vc[i] = v_curve + loc_ordinal(v_id[i]);
    vc[i]->area += area;
  }
  if ( boundary_curvature_flag ) /* apportion area differently */
  { int fixcount = 0;
    for ( i = 0 ; i < FACET_VERTS ; i++ )
      if ( get_vattr(v_id[i]) & (BOUNDARY|FIXED) ) fixcount++;
    for ( i = 0 ; i < FACET_VERTS ; i++ )
    { vc[i] = v_curve+loc_ordinal(v_id[i]);
      if ( !(get_vattr(v_id[i]) & (BOUNDARY|FIXED)) )
        vc[i]->a += 3*area/(3-fixcount);
    }
  }

  if ( area > 0.0 )
    for ( i = 0 ; i < SDIM ; i++ )
    { vc[0]->force[i] -= (t2t2*side[0][i]-t1t2*side[1][i])/4/area;
      vc[1]->force[i] += (t2t2*side[0][i]-t1t2*side[1][i])/4/area;
      vc[2]->force[i] += (t1t1*side[1][i]-t1t2*side[0][i])/4/area;
      vc[1]->force[i] -= (t1t1*side[1][i]-t1t2*side[0][i])/4/area;
    }

  if ( effective_area_flag || normal_curvature_flag || div_normal_curvature_flag 
            || self_similar_flag || h0_flag ) 
  /* accumulate normal vector at each vertex */
  { REAL normal[MAXCOORD];
    cross_prod(side[0],side[1],normal);
    for ( i = 0 ; i < 3 ; i ++ )
      for ( j = 0 ; j < SDIM ; j++ )
        vc[i]->normal[j] += normal[j];
  }
} // end sqcurve_energy()


/*************************************************************************
*
*  function: vertex_curvature()
*
*  purpose: Curvature energy density of one vertex, for modulus 1, from the
*           sums made by sqcurve_energy(). The energy is density*vc->a/3.
*           If p is not NULL, also finds the partial derivatives of the
*           density, so energy and force come from the same formula.
*
*           For squared curvature the kinds are normal_curvature, h_zero or
*           self_similar, effective_area, and plain. The mean curvature
*           integral uses normal_curvature or plain.
*/

#define CURV_SQUARE 0
#define CURV_MEAN   1

struct curve_partials { REAL force[MAXCOORD];  /* by area gradient */
                        REAL normal[MAXCOORD]; /* by normal sum */
                        REAL x[MAXCOORD];      /* by explicit position */
                        REAL area;             /* by star area */
                      };

/* Adds the derivative by position of P force . vec to grad, where P is the
   projection to the tangent space of the constraints, which turns with the
   position. With Q = 1-P = G M^-1 G^T for the constraint gradients G, the
   change is -(P vec).dG M^-1 G^T force - (P force).dG M^-1 G^T vec. */
static void turning_partials(
  vertex_id v_id,
  int concount,
  struct constraint **con,
  REAL *force,  /* before projection */
  REAL *vec,    /* before projection */
  REAL *grad
)
{ REAL *x = get_coord(v_id);
  REAL g[MAXCONHIT][MAXCOORD];
  REAL fc[MAXCONHIT],vc[MAXCONHIT];        /* M^-1 G^T force, M^-1 G^T vec */
  REAL fperp[MAXCOORD],vperp[MAXCOORD];
  REAL value;
  MAT2D(m,MAXCONHIT,MAXCONHIT);
  MAT2D(hess,MAXCOORD,MAXCOORD);
  int i,j,k;

  constr_proj(TANGPROJ,concount,con,x,force,fperp,NULL,NO_DETECT,v_id);
  constr_proj(TANGPROJ,concount,con,x,vec,vperp,NULL,NO_DETECT,v_id);
  for ( k = 0 ; k < 2 ; k++ )
  { REAL *c = k ? vc : fc;
    for ( i = 0 ; i < concount ; i++ )
      eval_all(con[i]->formula,x,SDIM,&value,g[i],v_id);
    for ( i = 0 ; i < concount ; i++ )
    { c[i] = SDIM_dot(g[i],(k ? vec : force));
      for ( j = 0 ; j < concount ; j++ )
        m[i][j] = SDIM_dot(g[i],g[j]);
    }
    mat_approx_solve(m,concount,c);
  }
  for ( i = 0 ; i < concount ; i++ )
  { eval_second(con[i]->formula,x,SDIM,&value,g[i],hess,v_id);
    for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < SDIM ; k++ )
        grad[j] -= hess[j][k]*(fc[i]*(vec[k]-vperp[k])
                                + vc[i]*(force[k]-fperp[k]));
  }
} // end turning_partials()

static REAL vertex_curvature(
  vertex_id v_id,
  int kind,  /* CURV_SQUARE or CURV_MEAN */
  struct curve_partials *p
)
{ ATTR attr = get_vattr(v_id);
  struct v_curve_t *vc = v_curve + loc_ordinal(v_id);
  REAL force[MAXCOORD],normal[MAXCOORD]; /* projected to constraints */
  REAL cf=0.0,cn=0.0,df=0.0,dn=0.0; /* density derivatives are
             cf*force + cn*normal by force, df*force + dn*normal by normal */
  REAL ff,fn,nn,h,area,density,scale;
  struct constraint *con[MAXCONHIT];
  REAL perp[MAXCOORD];
  int project_normal = effective_area_flag || normal_curvature_flag;
  int oncount = 0;
  int i,j;

  if ( p ) memset((char*)p,0,sizeof(*p));
  if ( attr & (FIXED|BOUNDARY) ) return 0.0;
  if ( vc->area == 0.0 ) return 0.0;
  if ( !boundary_curvature_flag ) vc->a = vc->area;
  area = vc->area/3; /* curvature normalization area */

  for ( j = 0 ; j < SDIM ; j++ )
  { force[j] = vc->force[j];
    normal[j] = vc->normal[j];
  }
  if ( attr & CONSTRAINT )
  { conmap_t *conmap = get_v_constraint_map(v_id);

    for ( j = 1 ; j <= (int)conmap[0] ; j++ )
      if ( (conmap[j] & CON_HIT_BIT) && (oncount < web.sdim) )
         con[oncount++] = get_constraint(conmap[j]);
    constr_proj(TANGPROJ,oncount,con,get_coord(v_id),
                            force,perp,NULL,NO_DETECT,v_id);
    for ( j = 0 ; j < SDIM ; j++ )
      force[j] -= perp[j];
    if ( project_normal )
    { constr_proj(TANGPROJ,oncount,con,get_coord(v_id),
                            normal,perp,NULL,NO_DETECT,v_id);
      for ( j = 0 ; j < SDIM ; j++ )
        normal[j] -= perp[j];
    }
  }

  ff = SDIM_dot(force,force);
  fn = SDIM_dot(force,normal);
  nn = SDIM_dot(normal,normal);

  if ( normal_curvature_flag )
  { REAL h0 = 0.0;
    switch ( h0_flag )
    { case H0_IN_GLOBAL: h0 = h0_value; break;
      case H0_IN_ATTR:   h0 = *VREAL(v_id,h0_attr); break;
    }
    h = -h0;
    if ( fn != 0.0 )
    { h += 3*ff/fn; /* mean, and normal was twice area */
      cf = 6/fn;
      cn = df = -3*ff/fn/fn;
    }
    density = (kind == CURV_MEAN) ? h : h*h;
    scale = (kind == CURV_MEAN) ? 1.0 : 2*h;
    cf *= scale; cn *= scale; df *= scale;
  }
  else if ( kind == CURV_MEAN ) /* unsquared and unsigned */
  { density = sqrt(ff)/2/area;
    if ( ff > 0.0 ) cf = 1/(2*area*sqrt(ff));
    if ( p ) p->area = -density/vc->area;
  }
  else if ( h0_flag )
  { REAL sim = 0.0;
    h = (nn > 0.0) ? 3*fn/nn : 0.0; /* since normal = 6*volgrad */
    vc->h = h;
    h -= (h0_flag == H0_IN_ATTR) ? *VREAL(v_id,h0_attr) : h0_value;
    if ( self_similar_flag )
    { /* coefficient times position dot unit normal */
      vc->vol = SDIM_dot(get_coord(v_id),normal);
      sim = selfsim_coeff*vc->vol/area;
      h -= sim;
    }
    density = h*h;
    if ( nn > 0.0 )
    { cn = df = 2*h*3/nn;
      dn = -2*h*6*fn/nn/nn;
    }
    if ( p && self_similar_flag )
    { REAL *x = get_coord(v_id);
      for ( j = 0 ; j < SDIM ; j++ )
      { p->normal[j] = -2*h*selfsim_coeff*x[j]/area;
        p->x[j] = -2*h*selfsim_coeff*normal[j]/area;
      }
      p->area = 2*h*sim/vc->area;
    }
  }
  else if ( effective_area_flag )
  { density = 0.0;
    if ( nn > 0.0 )
    { density = 9*ff/nn; /* 9 = 36/4 */
      cf = 18/nn;
      dn = -18*ff/nn/nn;
    }
  }
  else /* plain squared curvature */
  { density = ff/area/area/4;
    cf = 1/(2*area*area);
    if ( p ) p->area = -2*density/vc->area;
  }

  if ( p )
  { for ( i = 0 ; i < SDIM ; i++ )
    { p->force[i] += cf*force[i] + cn*normal[i];
      p->normal[i] += df*force[i] + dn*normal[i];
    }
    if ( oncount )
    { turning_partials(v_id,oncount,con,vc->force,p->force,p->x);
      if ( project_normal )
        turning_partials(v_id,oncount,con,vc->normal,p->normal,p->x);
      /* the projection is symmetric, so apply it to the partials */
      constr_proj(TANGPROJ,oncount,con,get_coord(v_id),
                            p->force,perp,NULL,NO_DETECT,v_id);
      for ( j = 0 ; j < SDIM ; j++ )
        p->force[j] -= perp[j];
      if ( project_normal )
      { constr_proj(TANGPROJ,oncount,con,get_coord(v_id),
                            p->normal,perp,NULL,NO_DETECT,v_id);
        for ( j = 0 ; j < SDIM ; j++ )
          p->normal[j] -= perp[j];
      }
    }
  }
  return density;
} // end vertex_curvature()

/*************************************************************************
*
*  function: vertex_sq_mean_curvature()
*
*  purpose: Squared mean curvature of a vertex, for the sqcurve attribute.
*
*/

REAL vertex_sq_mean_curvature(vertex_id v_id)
{
  sqcurve_method_init(METHOD_VALUE,NULL); /* does nothing if up to date */
  sqcurve_settings();
  return vertex_curvature(v_id,CURV_SQUARE,NULL);
} // end vertex_sq_mean_curvature()

/*************************************************************************
*
*  function: div_normal_curvature_energy()
*
*  purpose: Squared curvature from the divergence of the vertex normals,
*           for modulus 1.
*/

static REAL div_normal_curvature_energy()
{ facet_id f_id;
  REAL energy = 0.0;

  FOR_ALL_FACETS(f_id)
  { REAL *norm[3];  /* vertex normals */
    REAL side[3][3]; /* facet sides */
    REAL normal[3];  /* facet normal */
    int i;
    REAL h,denom;
    facetedge_id fe;

    for ( i = 0, fe = get_facet_fe(f_id) ; i < 3 ; i++ )
    { get_fe_side(fe,side[i]);
      norm[i] = v_curve[loc_ordinal(get_fe_tailv(fe))].normal;
      fe = get_next_edge(fe);
    }
    cross_prod(side[0],side[1],normal);
    denom = dot(normal,normal,3);
    for ( i = 0, h = 0.0 ; i < 3 ; i++ )
      h += triple_prod(normal,side[(i+1)%3],norm[i])/
                  sqrt(dot(norm[i],norm[i],3))/denom;
    energy += h*h*sqrt(denom)/2;
  }
  return energy/4; /* mean factor */
} // end div_normal_curvature_energy()

/*************************************************************************
*
*  function: sqcurve_energy_end()
*
*  purpose:  Convert square curvature data into energy.
*                Call at end of facet loop in calc_energy.
*
*/

void sqcurve_energy_end()
{
  vertex_id v_id;
  int kind;

  if ( web.representation == STRING )
  { binary_tree_add(web.total_energy_addends,total_sqcurve);
    return; /* rest not needed for string */
  }
  if ( web.representation != SOAPFILM ) return;

  for ( kind = CURV_SQUARE ; kind <= CURV_MEAN ; kind++ )
  { REAL energy = 0.0;

    if ( kind == CURV_SQUARE ? !VERTEX_SQ_CURV
                             : !(mean_curv_int_flag & EVALUATE) ) continue;
    if ( (kind == CURV_SQUARE) && div_normal_curvature_flag )
      energy = div_normal_curvature_energy();
    else
      FOR_ALL_VERTICES(v_id)
      { REAL density = vertex_curvature(v_id,kind,NULL);
        energy += density*v_curve[loc_ordinal(v_id)].a/3;
      }
    binary_tree_add(web.total_energy_addends,energy*
       globals(kind == CURV_MEAN ? mean_curvature_param
                                 : square_curvature_param)->value.real);
  }

  temp_free((char*)v_curve);
  v_curve = NULL;
} // end sqcurve_energy_end()

/*************************************************************************
*
*  function: sqcurve_force_end()
*
*  purpose:  Convert square curvature data into forces. The energy depends
*            on the area, area gradient and normal sums of each vertex
*            star, so its gradient is a sum over facets of the derivatives
*            of these sums, weighted by the partials of the energy.
*
*/

void sqcurve_force_end()
{
  vertex_id v_id;
  facet_id f_id;
  struct curve_partials *sums; /* partials of total energy */
  REAL *alloc;                 /* partials by allocated area */
  MAT2D(x,MAXCOORD,MAXCOORD);
  int i,j,kind;

  if ( web.representation != SOAPFILM )
  { sqcurve_force_string_end();
    return;
  }

  if ( VERTEX_SQ_CURV && div_normal_curvature_flag )
      kb_error(1646,"Force not implemented yet for div_normal_curvature.\n",
         RECOVERABLE );

  sums = (struct curve_partials *)temp_calloc(web.skel[VERTEX].max_ord+1,
                         sizeof(struct curve_partials));
  alloc = (REAL *)temp_calloc(web.skel[VERTEX].max_ord+1,sizeof(REAL));

  for ( kind = CURV_SQUARE ; kind <= CURV_MEAN ; kind++ )
  { REAL modulus;

    if ( kind == CURV_SQUARE ? !VERTEX_SQ_CURV
                             : !(mean_curv_int_flag & EVALUATE) ) continue;
    modulus = globals(kind == CURV_MEAN ? mean_curvature_param
                                 : square_curvature_param)->value.real;
    FOR_ALL_VERTICES(v_id)
    { int ordv = loc_ordinal(v_id);
      struct curve_partials p;
      REAL density = vertex_curvature(v_id,kind,&p);
      REAL weight = modulus*v_curve[ordv].a/3;
      REAL *force = get_force(v_id);

      alloc[ordv] += modulus*density/3;
      sums[ordv].area += weight*p.area;
      for ( i = 0 ; i < SDIM ; i++ )
      { sums[ordv].force[i] += weight*p.force[i];
        sums[ordv].normal[i] += weight*p.normal[i];
        force[i] -= weight*p.x[i];
      }
    }
  }

  FOR_ALL_FACETS(f_id)
  { vertex_id v[FACET_VERTS];
    struct curve_partials *pv[FACET_VERTS];
    REAL side[2][MAXCOORD];
    REAL g[2][MAXCOORD];  /* area gradients by the sides */
    REAL d[2][MAXCOORD];  /* changes of sides along sums[].force */
    REAL r[2][MAXCOORD];  /* energy gradients by the sides */
    REAL p,q,t,dp,dq,dt,area,darea,wa;
    facetedge_id fe = get_facet_fe(f_id);
    int fixcount = 0;

    for ( i = 0 ; i < FACET_VERTS ; i++, fe = get_next_edge(fe) )
    { v[i] = get_fe_tailv(fe);
      pv[i] = sums + loc_ordinal(v[i]);
      if ( get_vattr(v[i]) & (BOUNDARY|FIXED) ) fixcount++;
    }
    get_facet_verts(f_id,x,NULL);  /* in tail order */
    for ( i = 0 ; i < 2 ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
      { side[i][j] = x[i+1][j] - x[i][j];
        d[i][j] = pv[i+1]->force[j] - pv[i]->force[j];
      }
    p = SDIM_dot(side[0],side[0]);
    q = SDIM_dot(side[0],side[1]);
    t = SDIM_dot(side[1],side[1]);
    area = p*t - q*q;
    if ( area <= 0.0 ) continue;
    area = sqrt(area)/2;

    /* total weight of the area of this facet */
    for ( i = 0, wa = 0.0 ; i < FACET_VERTS ; i++ )
    { REAL w = alloc[loc_ordinal(v[i])];
      wa += pv[i]->area;
      if ( !boundary_curvature_flag ) wa += w;
      else if ( !(get_vattr(v[i]) & (BOUNDARY|FIXED)) )
        wa += 3*w/(3-fixcount);
    }

    /* the area Hessian is symmetric, so its product with sums[].force is
       the change of the area gradient along sums[].force */
    dp = 2*SDIM_dot(side[0],d[0]);
    dq = SDIM_dot(side[0],d[1]) + SDIM_dot(side[1],d[0]);
    dt = 2*SDIM_dot(side[1],d[1]);
    for ( j = 0 ; j < SDIM ; j++ )
    { g[0][j] = (t*side[0][j] - q*side[1][j])/4/area;
      g[1][j] = (p*side[1][j] - q*side[0][j])/4/area;
    }
    darea = SDIM_dot(g[0],d[0]) + SDIM_dot(g[1],d[1]);
    for ( j = 0 ; j < SDIM ; j++ )
    { r[0][j] = (dt*side[0][j] + t*d[0][j] - dq*side[1][j] - q*d[1][j])/4/area
                  + (wa - darea/area)*g[0][j];
      r[1][j] = (dp*side[1][j] + p*d[1][j] - dq*side[0][j] - q*d[0][j])/4/area
                  + (wa - darea/area)*g[1][j];
    }
    if ( SDIM == 3 ) /* normal sums exist only here */
    { REAL w[MAXCOORD],c[MAXCOORD];
      for ( j = 0 ; j < SDIM ; j++ )
        w[j] = pv[0]->normal[j] + pv[1]->normal[j] + pv[2]->normal[j];
      cross_prod(side[1],w,c);
      for ( j = 0 ; j < SDIM ; j++ ) r[0][j] += c[j];
      cross_prod(w,side[0],c);
      for ( j = 0 ; j < SDIM ; j++ ) r[1][j] += c[j];
    }
    for ( j = 0 ; j < SDIM ; j++ )
    { get_force(v[0])[j] += r[0][j];
      get_force(v[1])[j] -= r[0][j] - r[1][j];
      get_force(v[2])[j] -= r[1][j];
    }
  }

  temp_free((char*)alloc);
  temp_free((char*)sums);
  temp_free((char*)v_curve);  v_curve = NULL;
} // end sqcurve_force_end()

/************************************************************************
      sqcurve_string method
************************************************************************/
REAL curve_power;
int curve_power_param;

/************************************************************************
*
*  function: sqcurve_energy_string_init()
*
*  purpose: Initialization for evaluation of sqcurve_string method.
*/

void sqcurve_energy_string_init()
{
  curve_power_param = lookup_global(CURVE_POWER_NAME);
  if ( curve_power_param < 0 ) /* missing, so add */
  { curve_power_param = add_global(CURVE_POWER_NAME);
    globals(curve_power_param)->value.real = 2.0;  /* default */
    globals(curve_power_param)->flags |=  ORDINARY_PARAM;
  }
  curve_power = globals(curve_power_param)->value.real;
} // end sqcurve_energy_string_init()

/************************************************************************
*
*  function: sqcurve_energy_string()
*
*  purpose:  Calculate square curvature energy for string model
*                Works locally vertex by vertex. Requires edges to be
*                on a facet, assumes two edges per vertex.
*
*/

void sqcurve_energy_string(vertex_id v_id)
{
  REAL s1,s2,s1s2;  /* edge lengths */
  REAL side1[MAXCOORD],side2[MAXCOORD];
  edge_id e1;
  edge_id e2;
  REAL energy;
  REAL a1,a2;

  e2 = get_vertex_edge(v_id);
  e1 = get_next_tail_edge(e2);;
  e1 = inverse_id(e1);

  get_edge_side(e1,side1);
  get_edge_side(e2,side2);
  s1 = sqrt(SDIM_dot(side1,side1));
  s2 = sqrt(SDIM_dot(side2,side2));
  s1s2 = SDIM_dot(side1,side2);

  a1 = 1 - s1s2/s1/s2;
  a2 = (s1 + s2)/2;
  total_length += a2;
  if ( a1 <= 0.0 ) return;

  energy = pow(a1,curve_power/2)/pow(a2,curve_power-1);
  energy *= globals(square_curvature_param)->value.real;

  /* fudge factor to agree with def */
  total_sqcurve += 2*energy;

} // end sqcurve_energy_string()

/************************************************************************
*
*  function: sqcurve_force_string()
*
*  purpose:  Calculate square curvature force for string model
*                Works locally vertex by vertex. Requires edges to be
*                on a facet, assumes two edges per vertex.
*
*/

void sqcurve_force_string(vertex_id v_id)
{
  REAL s1,s2,s1s2;  /* edge lengths */
  REAL side1[MAXCOORD],side2[MAXCOORD];
  edge_id e1;
  edge_id e2;
  REAL *tforce,*vforce,*hforce;
  int  i;
  REAL c1,c2;
  REAL modulus = globals(square_curvature_param)->value.real;
  REAL a1,a2,energy;

  e2 = get_vertex_edge(v_id);
  e1 = get_next_tail_edge(e2);
  e1 = inverse_id(e1);
 
  vforce = get_force(v_id);
  tforce = get_force(get_edge_tailv(e1));
  hforce = get_force(get_edge_headv(e2));

  get_edge_side(e1,side1);
  get_edge_side(e2,side2);
  s1 = sqrt(SDIM_dot(side1,side1));
  s2 = sqrt(SDIM_dot(side2,side2));
  s1s2 = SDIM_dot(side1,side2);

  a1 = 1 - s1s2/s1/s2;
  if ( a1 <= 0.0 ) return;

  a2 = (s1 + s2)/2;
  energy = pow(a1,curve_power/2)/pow(a2,curve_power-1);

  c1 = -modulus*2*( curve_power/2*energy/a1*(s1s2/s1/s1/s1/s2)
            - (curve_power - 1)*energy/a2/s1/2);
  c2 = -modulus*2*( curve_power/2*energy/a1*(-1/s1/s2));
  for ( i = 0 ; i < SDIM ; i++ )
     { tforce[i] -= c1*side1[i] + c2*side2[i];
        vforce[i] += c1*side1[i] + c2*side2[i];
     }

  c1 = -modulus*2*( curve_power/2*energy/a1*(s1s2/s1/s2/s2/s2)
            - (curve_power - 1)*energy/a2/s2/2);
  c2 = -modulus*2*( curve_power/2*energy/a1*(-1/s1/s2));
  for ( i = 0 ; i < SDIM ; i++ )
     { hforce[i] += c2*side1[i] + c1*side2[i];
        vforce[i] -= c2*side1[i] + c1*side2[i];
     }
} // end sqcurve_force_string()

/*************************************************************
*
*  function: sqcurve_force_string_end()
*
*  purpose: nothing needed
*
*/

void sqcurve_force_string_end()
{ return;
}


/***************************************************************************/
/***************************************************************************/
/*   Stokes2D - method for calculating flat Willmore energy, which is 
 *              minimized for solutions of the 2D Stokes equation for
 *              steady state slow viscous flow. 
 *     Flat willmore energy for the graph of a function is the area integral 
 *     of the square of the trace of the Hessian of the function.
 *
 *     Also has the value-only method stokes2d_laplacian.
 *
 *  Boundary treatment: for use without boundary plateaus.  Multiplies
 *     Laplacian by two at fixed boundary points to simulate mirrored
 *     stream function.
 */
#define STOKES_TYPE_NAME "stokes_type"
#define STOKES_NONWALL 0
#define STOKES_SLIPWALL 1
#define STOKES_NONSLIPWALL 2
#define STOKES_VELOCITY_NAME "stokes_velocity"
REAL stokes2d_all ( struct qinfo *, int);
int stokes_type_attr;
int stokes_velocity_attr;

/* special mode value for Laplacian only */
#define STOKES_LAPLACIAN   0x4757737

/**************************************************************************
*
* function: stokes2d_init()
*
* purpose: Initialization for evaluation of stokes2d method.
*/
void stokes2d_init(
  int mode, /* energy or gradient */
  struct method_instance *mi
)
{
 /* find parameters */ 
 stokes_type_attr = find_attribute(VERTEX,STOKES_TYPE_NAME);
 stokes_velocity_attr = find_attribute(VERTEX,STOKES_VELOCITY_NAME);
 if ( stokes_velocity_attr >= 0 )
 { if ( EXTRAS(VERTEX)[stokes_velocity_attr].array_spec.sizes[0] < 2 )
     kb_error(3674,"Dimension of stokes_velocity must be 2.\n",RECOVERABLE);
 } 
 else /* create */
 { int two = SDIM;
   stokes_velocity_attr = add_attribute(VERTEX,STOKES_VELOCITY_NAME,
       REAL_TYPE,1,&two,0,NULL,MPI_NO_PROPAGATE);
 }

} // stokes2d_init()

/**************************************************************************
*
* function: stokes2d_all()
*
* purpose: Single-element evaluation of stokes2d method value,grad,hess.
*/
REAL stokes2d_all(
  struct qinfo *v_info,
  int mode /* METHOD_VALUE, METHOD_GRADIENT, or METHOD_HESSIAN */
)
{ int n,nn,maxn;
  REAL h,H,x1,y1,x2,y2,u1,u2,det,sumarea,value;
  REAL wedge; /* angle around vertex, to detect boundary or corner point for kludge */
  int stokes_type = (stokes_type_attr >= 0) ? *VINT(v_info->id,stokes_type_attr)
                        : STOKES_NONWALL ;
  REAL * stokes_velocity = (stokes_velocity_attr >= 0) ?
      VREAL(v_info->id,stokes_velocity_attr) : NULL ;
  REAL vgx,vgy,hinc;

  if ( stokes_type == STOKES_SLIPWALL )
	  return 0;

  /* Calculate H as gradient of integral of square of gradient */
  maxn = v_info->flags & INCOMPLETE_STAR ? v_info->vcount-2 : v_info->vcount-1;
  h = 0;
  sumarea = 0;
  wedge = 0;
  for ( n = 0 ; n < maxn ; n++ )  /* nth facet contribution */
  { int nn = (n == maxn-1) ? (v_info->flags & INCOMPLETE_STAR ? n+1 : 0) : n+1;
    x1 = v_info->sides[0][n][0];
    y1 = v_info->sides[0][n][1];
    u1 = v_info->sides[0][n][2];
    x2 = v_info->sides[0][nn][0];
    y2 = v_info->sides[0][nn][1];
    u2 = v_info->sides[0][nn][2];
    det = x1*y2 - x2*y1;  
    sumarea += fabs(det)/2;
    wedge += acos((x1*x2+y1*y2)/sqrt((x1*x1+y1*y1)*(x2*x2+y2*y2)));
/*  Not going to use the value, but the formula is here for easy reference.
    sqgradint = 
      1./2./fabs(det)*((y2*u1-y1*u2)*(y2*u1-y1*u2)+(x1*u2-x2*u1)*(x1*u2-x2*u1));
*/
    /* h is derivative wrt u0 only, with extra half factor since Laplacian
       is half of gradient of Dirichlet energy */
    hinc =  
      1./4./fabs(det)*(2*(y2*u1-y1*u2)*(-y2+y1)+2*(x1*u2-x2*u1)*(-x1+x2));
	h += hinc;
    if ( stokes_type == STOKES_NONSLIPWALL )
    { if ( stokes_velocity == NULL )
        kb_error(3833,"stokes_nonslipwall needs stokes_velocity attribute.\n",
           RECOVERABLE);
      /* contribution of virtual continuation across boundary, assuming
         boundary is a streamline.  Extended slope taken to be
         2*speed - slope */
      vgx = -2*stokes_velocity[1]*det - (y2*u1-y1*u2);
      vgy =  2*stokes_velocity[0]*det - (x1*u2-x2*u1);
      /* sqgradint just for reference here 
      sqgradint = 1./2./fabs(det)*(vgx*vgx + vgy*vgy);
      */
      hinc = 1./4./fabs(det)*(2*vgx*(y2-y1) + 2*vgy*(x1-x2));
	  h += hinc;
    }
    if ( (mode == METHOD_GRADIENT) || (mode == METHOD_HESSIAN) )
    { /* using grads to store grads of h */
      v_info->grad[0][2] +=
        1./4./fabs(det)*(2*(-y2+y1)*(-y2+y1)+2*(-x1+x2)*(-x1+x2));
      v_info->grad[n+1][2] += 
        1./4./fabs(det)*(2*(y2)*(-y2+y1)+2*(-x2)*(-x1+x2));
      v_info->grad[nn+1][2] += 
        1./4./fabs(det)*(2*(-y1)*(-y2+y1)+2*(x1)*(-x1+x2));
   
      if ( stokes_type == STOKES_NONSLIPWALL )
      { v_info->grad[0][2] +=
          1./4./fabs(det)*(2*(-y2+y1)*(-y2+y1)+2*(-x1+x2)*(-x1+x2));
        v_info->grad[n+1][2] += 
          1./4./fabs(det)*(2*(y2)*(-y2+y1)+2*(-x2)*(-x1+x2));
        v_info->grad[nn+1][2] += 
          1./4./fabs(det)*(2*(-y1)*(-y2+y1)+2*(x1)*(-x1+x2));
      }
	}
	
    /* note that hessian of h is identically 0 */

    /* NOTE: for slipping boundary, h = 0 (not implemented yet) */
   }
  if ( sumarea == 0.0 ) 
     return 0.0;  /* nothing there */

  if ( stokes_type == STOKES_NONSLIPWALL )
  { h /= 2;
	if ( (mode == METHOD_GRADIENT) || (mode == METHOD_HESSIAN) )
	  for ( n = 0 ; n < v_info->vcount ; n++ )
	    v_info->grad[n][2] /=2;
  }

  /* Kludge to try to get the Laplacian to come out more even on the bdry */
  if ( get_vattr(v_info->id) & FIXED )
  { 
    if ( wedge < 3.3 ) /* boundary point */
    {  sumarea *= 3./maxn*wedge/M_PI;
    }
  }

  /* normalize over area */
  H = h/(sumarea/3);
  if ( mode == STOKES_LAPLACIAN )
    return H;

  /* integral of H^2 */
  value = H*H*sumarea/3;  /* or value = h*h*3/sumarea */
  if ( mode == METHOD_VALUE ) 
    return value;

  if ( mode == METHOD_HESSIAN )
  { /* use h gradients while we still have them */
    for ( n = 0 ; n < v_info->vcount ; n++ )
      for ( nn = 0 ; nn < v_info->vcount ; nn++ )
        v_info->hess[n][nn][2][2] = 
             6/sumarea*v_info->grad[n][2]*v_info->grad[nn][2];
  }

  for ( n = 0 ; n < v_info->vcount ; n++ )
    v_info->grad[n][2] *= 6*h/sumarea;
  if ( mode == METHOD_GRADIENT ) 
    return value;

  /* nothing more to do for hessian, so ... */
  return value;
 
} // end stokes2d_all()

/**************************************************************************
*
* function: stokes2d_value(), stokes2d_grad(),stokes2d_hess()
*
* purpose: wrappers for stokes2d method and stokes2d_laplacian.
*/
REAL stokes2d_value(v_info)
struct qinfo *v_info;
{ return stokes2d_all(v_info,METHOD_VALUE);
}

REAL stokes2d_grad(v_info)
struct qinfo *v_info;
{ return stokes2d_all(v_info,METHOD_GRADIENT);
}

REAL stokes2d_hess(v_info)
struct qinfo *v_info;
{ return stokes2d_all(v_info,METHOD_HESSIAN);
}

REAL stokes2d_laplacian(v_info)
struct qinfo *v_info;
{ return stokes2d_all(v_info,STOKES_LAPLACIAN);
}

