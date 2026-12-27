/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: solve.c
*
*  Purpose: The solve command: Newton steps to an equilibrium.
*
*  Step:    Factor the Hessian H.  If it has negative eigenvalues, factor
*           H + shift*M instead, with a shift large enough that it has none,
*           so the direction always goes downhill.  Shorten the step until
*           the energy falls enough, measured after the projection to the
*           constraints and volumes.
*
*  Errors:  kb_error() jumps out of this file.  It calls solve_unwind(),
*           which puts back the last accepted surface and all settings.
*/

#include "include.h"

#define ARMIJO        1e-4   /* share of the predicted decrease to reach */
#define MAXSHRINK     8      /* how often one step may be shortened */
#define MAXFAIL       3      /* steps without progress that end the run */
#define SHIFT_FACTOR  4.0
#define SHIFT_START   1e-3   /* first shift, relative to the diagonal of H */
#define MAXSHIFTS     40     /* factorings of one step */
#define MAXRATIO      4.0    /* longest step in units of the step limit */
#define EVEN_SHARE    0.5    /* of the decrease that averaging may use up */
#define SMALL_ENERGY  1e-12  /* negligible, relative to the energy */
#define SMALL_MOVE    1e-7   /* negligible, relative to the mean edge */
#define NOISY_ENERGY  1e-9   /* predicted decrease that roundoff may hide */

/* the running command, for solve_unwind() */
static struct
{ int active;
  int in_hessian;             /* between hessian_init() and hessian_exit() */
  int hmode,hess_flag,rhs_flag,iterate_flag;
  REAL scale,hessian_scale;
  int holding;                /* whether the surface below is held */
  struct oldcoord coords;
  conmap_t *hits;             /* constraint maps, with their hit bits */
  ATTR *attrs;
} run;

/* what one step leaves for the next */
struct progress
{ REAL shift;        /* last one that worked, 0 if none was needed yet */
  int force_shift;   /* the last step failed, so use a larger shift */
  int unproven;      /* last step was accepted for its gradient only */
  REAL residual;     /* length of the projected gradient */
  REAL energy_scale; /* largest energy seen */
  REAL scale;        /* of the last step */
  int limited;       /* whether short edges cut the last step */
  int negatives;     /* negative eigenvalues of H */
};

enum step_result { STEP_TAKEN, STEP_FAILED, STEP_STATIONARY, STEP_LAST, STEP_NOISE };

/*************************************************************************
*
* functions: hold_surface(), restore_surface(), drop_surface()
*
* purpose: Keep the surface before a move.  save_coords() leaves out which
*          one-sided constraints are hit, and trial moves change that.
*/
static int hit_count(void)
{ return EXTRAS(VERTEX)[V_CONSTR_LIST_ATTR].array_spec.datacount; }

static void drop_surface(void)
{ if ( !run.holding ) return;
  run.holding = 0;
  unsave_coords(&run.coords,SAVE_SEPARATE);
  temp_free((char*)run.hits); run.hits = NULL;
  temp_free((char*)run.attrs); run.attrs = NULL;
} // end drop_surface()

static void hold_surface(void)
{ vertex_id v_id;
  int count = hit_count();
  int n = web.skel[VERTEX].max_ord+1;

  drop_surface();
  memset(&run.coords,0,sizeof(run.coords));
  save_coords(&run.coords,SAVE_SEPARATE);
  run.hits = (conmap_t*)temp_calloc(n*count+1,sizeof(conmap_t));
  run.attrs = (ATTR*)temp_calloc(n+1,sizeof(ATTR));
  FOR_ALL_VERTICES(v_id)
  { int k = loc_ordinal(v_id);
    if ( count )
      memcpy((char*)(run.hits+k*count),(char*)get_v_constraint_map(v_id),
         count*sizeof(conmap_t));
    run.attrs[k] = get_vattr(v_id) & (HIT_WALL|HIT_ONE_SIDED);
  }
  run.holding = 1;
} // end hold_surface()

static void restore_surface(void)
{ vertex_id v_id;
  int count = hit_count();

  FOR_ALL_VERTICES(v_id)
  { int k = loc_ordinal(v_id);
    if ( count )
      memcpy((char*)get_v_constraint_map(v_id),(char*)(run.hits+k*count),
         count*sizeof(conmap_t));
    unset_attr(v_id,HIT_WALL|HIT_ONE_SIDED);
    if ( run.attrs[k] ) set_attr(v_id,run.attrs[k]);
  }
  restore_coords(&run.coords,SAVE_SEPARATE);
} // end restore_surface()

/*************************************************************************
*
* functions: begin_run(), end_run(), solve_unwind()
*
* purpose: Keep and put back the settings that the steps change.
*/
static void begin_run(void)
{ memset(&run,0,sizeof(run));
  run.hmode = hmode;
  run.hess_flag = hess_flag;
  run.rhs_flag = rhs_flag;
  run.iterate_flag = hessian_iterate_flag;
  run.scale = web.scale;
  run.hessian_scale = last_hessian_scale;
  run.active = 1;
} // end begin_run()

static void end_run(void)
{ run.active = 0;
  drop_surface();
  hmode = run.hmode;
  hess_flag = run.hess_flag;
  rhs_flag = run.rhs_flag;
  hessian_iterate_flag = run.iterate_flag;
  web.scale = run.scale;
} // end end_run()

/* called by the error handler before it frees temporary memory */
void solve_unwind()
{ if ( !run.active ) return;
  run.active = 0;  /* in case of an error in here */
  if ( run.holding )
  { restore_surface();
    drop_surface();
  }
  if ( run.in_hessian ) hessian_cleanup();
  run.in_hessian = 0;
  last_hessian_scale = run.hessian_scale;
  if ( solve_steps > 0 ) reset_conj_grad();  /* it belongs to the old surface */
  end_run();
} // end solve_unwind()

/*************************************************************************
*
* function: constraint_excess()
*
* purpose: Total error of the fixed volumes and quantities in units of their
*          tolerances, from the values of the last pass.
*/
static REAL constraint_excess(void)
{ REAL sum = 0.0;
  int k;

  if ( !everything_quantities_flag && !web.pressure_flag )
  { body_id b_id;
    FOR_ALL_BODIES(b_id)
    { REAL size = get_body_abstotal(b_id);
      if ( !(get_battr(b_id) & FIXEDVOL) ) continue;
      sum += fabs(get_body_fixvol(b_id) - get_body_volume(b_id))
               /(web.target_tolerance*(size ? size : 1.0));
    }
  }
  for ( k = 0 ; k < gen_quant_count ; k++ )
  { struct gen_quant *q = GEN_QUANT(k);
    if ( (q->flags & Q_DELETED) || !(q->flags & Q_FIXED) ) continue;
    sum += fabs(q->target - q->value)
             /((q->tolerance > 0.0 ? q->tolerance : web.target_tolerance)
                 *(q->abstotal ? q->abstotal : 1.0));
  }
  return sum;
} // end constraint_excess()

/*************************************************************************
*
* function: vertex_spacing()
*
* purpose: For each vertex find the length of its shortest edge, 0 if it has
*          none.  For curved edges, the length for each interval.
*
* return:  mean over the edges
*/
static REAL pair_spacing(
  REAL *spacing,
  vertex_id *v,   /* the vertices */
  int count,
  REAL length
)
{ int i;
  if ( !(length > 0.0) ) return 0.0;
  for ( i = 0 ; i < count ; i++ )
  { REAL *s = spacing + loc_ordinal(v[i]);
    if ( (*s == 0.0) || (length < *s) ) *s = length;
  }
  return length;
} // end pair_spacing()

static REAL vertex_spacing(REAL *spacing)
{ REAL total = 0.0;
  int count = 0;

  if ( web.representation == SIMPLEX )
  { facet_id f_id;
    FOR_ALL_FACETS(f_id)
    { vertex_id *v = get_facet_vertices(f_id);
      int i,j,k;
      for ( i = 1 ; i <= web.dimension ; i++ )
        for ( j = 0 ; j < i ; j++ )
        { REAL side[MAXCOORD];
          vertex_id ends[2];
          ends[0] = v[i]; ends[1] = v[j];
          for ( k = 0 ; k < SDIM ; k++ )
            side[k] = get_coord(v[i])[k] - get_coord(v[j])[k];
          total += pair_spacing(spacing,ends,2,sqrt(SDIM_dot(side,side)));
          count++;
        }
    }
  }
  else
  { edge_id e_id;
    int parts = (web.modeltype == QUADRATIC) ? 2 :
                (web.modeltype == LAGRANGE) ? web.lagrange_order : 1;
    FOR_ALL_EDGES(e_id)
    { REAL side[MAXCOORD];
      get_edge_side(e_id,side);
      total += pair_spacing(spacing,get_edge_vertices(e_id),parts+1,
                  sqrt(SDIM_dot(side,side))/parts);
      count++;
    }
  }
  return count ? total/count : 0.0;
} // end vertex_spacing()

/*************************************************************************
*
* function: move_size()
*
* purpose: Find how far the direction X moves the vertices.
*
* return:  largest move of a vertex; *ratio is the largest relative to half
*          the shortest edge of the vertex.
*/
static REAL move_size(REAL *X,REAL *spacing,REAL *ratio)
{ vertex_id v_id;
  REAL largest = 0.0;

  *ratio = 0.0;
  FOR_ALL_VERTICES(v_id)
  { struct hess_verlist *vc = get_vertex_vhead(v_id);
    REAL move[MAXCOORD],size;
    int i;

    if ( vc->freedom <= 0 ) continue;
    if ( get_vattr(v_id) & BOUNDARY )
    { struct boundary *bdry = get_boundary(v_id);
      REAL param[MAXPARAM];
      for ( i = 0 ; i < bdry->pcount ; i++ )
        param[i] = get_param(v_id)[i] + X[vc->rownum+i];
      for ( i = 0 ; i < SDIM ; i++ )
        move[i] = eval(bdry->coordf[i],param,v_id,NULL) - get_coord(v_id)[i];
    }
    else
      for ( i = 0 ; i < SDIM ; i++ )
        move[i] = vc->proj ? dot(vc->proj[i],X+vc->rownum,vc->freedom)
                           : X[vc->rownum+i];
    size = sqrt(SDIM_dot(move,move));
    if ( !(size <= largest) ) largest = size;  /* also if not a number */
    if ( spacing[loc_ordinal(v_id)] > 0.0 )
    { size /= spacing[loc_ordinal(v_id)]/2;
      if ( !(size <= *ratio) ) *ratio = size;
    }
  }
  return largest;
} // end move_size()

/*************************************************************************
*
* functions: keep_normals(), turned_over()
*
* purpose: Tell whether a move turned a facet over.  Edges cannot reverse,
*          since each end moves at most half their length.
*/
static REAL *keep_normals(void)
{ facet_id f_id;
  REAL *normals;

  if ( (web.representation != SOAPFILM) || (SDIM != 3) ) return NULL;
  normals = (REAL*)temp_calloc(web.skel[FACET].max_ord+1,3*sizeof(REAL));
  FOR_ALL_FACETS(f_id)
    get_facet_normal(f_id,normals+3*loc_ordinal(f_id));
  return normals;
} // end keep_normals()

static int turned_over(REAL *normals,REAL mean_edge)
{ facet_id f_id;
  REAL nil = 1e-12*mean_edge*mean_edge;  /* facets with no direction */

  if ( normals == NULL ) return 0;
  FOR_ALL_FACETS(f_id)
  { REAL now[MAXCOORD];
    REAL *old = normals+3*loc_ordinal(f_id);
    if ( dot(old,old,3) <= nil*nil ) continue;
    get_facet_normal(f_id,now);
    if ( dot(old,now,3) < 0.0 ) return 1;
  }
  return 0;
} // end turned_over()

/*************************************************************************
*
* function: factor_shifted()
*
* purpose: Factor H + shift*M.
*
* return:  number of negative eigenvalues on the constraints
*/
static int factor_shifted(struct linsys *S,REAL shift)
{ S->lambda = -shift;  /* as eigenprobe does it */
  sp_factor(S,MKL_INDEF);
  (*sp_hess_project_setup_func)(S);
  return S->neg;
} // end factor_shifted()

/*************************************************************************
*
* function: first_shift()
*
* purpose: Find a shift to begin with, from the mean diagonal elements.
*/
static REAL first_shift(struct linsys *S)
{ REAL diag = 0.0, metric = 0.0;
  int metric_flag = hessian_linear_metric_flag || web.area_norm_flag;
  int i;

  for ( i = 0 ; i < S->A_rows ; i++ )
  { diag += fabs(S->A[S->IA[i]-A_OFF]);
    metric += metric_flag ? fabs(Met.A[Met.IA[i]-A_OFF]) : 1.0;
  }
  return ((diag > 0.0) && (metric > 0.0)) ? SHIFT_START*diag/metric : 1.0;
} // end first_shift()

/*************************************************************************
*
* function: find_direction()
*
* purpose: Find the step X.  The shift is 0 if possible.  It grows until
*          there is no negative eigenvalue and the step limit leaves enough
*          of the step; else one soft mode would hold up all others.
*
* return:  1 if there is one
*/
static int find_direction(
  struct linsys *S,
  REAL *rhs,
  REAL *X,
  REAL *spacing,
  struct progress *p,
  REAL *largest,  /* returned, as by move_size() */
  REAL *ratio
)
{ REAL *b = (REAL*)temp_calloc(S->total_rows+1,sizeof(REAL));
  REAL shift = 0.0;
  int k,found = 0;

  for ( k = 0 ; k < MAXSHIFTS ; k++ )
  { int negatives = factor_shifted(S,shift);
    if ( k == 0 ) p->negatives = negatives;
    if ( (negatives <= 0) && !((k == 0) && p->force_shift) )
    { /* the solver changes its right side */
      memcpy((char*)b,(char*)rhs,S->total_rows*sizeof(REAL));
      sp_hessian_solve(S,b,X,NO_SET_PRESSURE);
      *largest = move_size(X,spacing,ratio);
      found = 1;
      if ( *ratio <= MAXRATIO ) break;
    }
    if ( k > 0 ) p->shift = shift*SHIFT_FACTOR;
    else if ( p->shift <= 0.0 ) p->shift = first_shift(S);
    shift = p->shift;
  }
  temp_free((char*)b);
  return found;
} // end find_direction()

/*************************************************************************
*
* function: projected_gradient()
*
* purpose: Find the length of the gradient without its components along the
*          constraint gradients.  That is the factored matrix times X.
*/
static REAL projected_gradient(struct linsys *S,REAL *X)
{ REAL *Y = (REAL*)temp_calloc(S->N+1,sizeof(REAL));
  REAL *Z = (REAL*)temp_calloc(S->N+1,sizeof(REAL));
  REAL length;

  memcpy((char*)Y,(char*)X,S->A_rows*sizeof(REAL)); /* no multipliers */
  sp_hessian_mult(S,Y,Z);
  length = sqrt(dot(Z,Z,S->A_rows));
  temp_free((char*)Y);
  temp_free((char*)Z);
  return length;
} // end projected_gradient()

/*************************************************************************
*
* function: newton_step()
*
* purpose: One step of the solve command.  Sets solve_decrement.
*/
static enum step_result newton_step(struct progress *p)
{ struct linsys S;
  REAL *rhs=NULL,*X=NULL,*spacing,*normals;
  REAL slope,energy0,energy,excess0,residual,mean_edge,largest,ratio,t;
  int k,last;
  int metric_flag = hessian_linear_metric_flag || web.area_norm_flag;
  enum step_result result = STEP_FAILED;

  PERF_BEGIN(PERF_SOLVE_STEP);
  p->scale = 0.0;
  p->limited = 0;
  hmode = hessian_normal_flag;
  hessian_init(&S,&rhs);
  run.in_hessian = 1;
  hess_flag = 1; rhs_flag = 1;
  hessian_fill(&S,&rhs);
  if ( hessian_linear_metric_flag )
    linear_metric_setup(&S,&Met);
  else if ( web.area_norm_flag )
    star_metric_setup(&S,&Met);
  (*sp_AIJ_setup_func)(S.A_rows,&S);
  (*sp_constraint_setup_func)
     (web.skel[BODY].max_ord+1 + gen_quant_count,&S);
  if ( sp_ordering_func ) (*sp_ordering_func)(&S);

  spacing = (REAL*)temp_calloc(web.skel[VERTEX].max_ord+1,sizeof(REAL));
  normals = NULL;
  X = (REAL*)temp_calloc(S.N+1,sizeof(REAL));
  mean_edge = vertex_spacing(spacing);
  if ( !find_direction(&S,rhs,X,spacing,p,&largest,&ratio) ) goto step_exit;

  slope = fabs(dot(rhs,X,S.A_rows));
  residual = projected_gradient(&S,X);
  if ( p->unproven && !(residual < p->residual) )
  { /* the last step did not help, and the energy cannot tell */
    restore_surface();
    result = STEP_NOISE;
    goto step_exit;
  }
  p->unproven = 0;
  p->residual = residual;
  solve_decrement = slope/2;
  hold_surface();
  add_pressures();

  if ( !is_finite(slope) || !is_finite(largest) || !is_finite(ratio) )
  { restore_surface();
    goto step_exit;
  }
  excess0 = constraint_excess();
  last = (solve_decrement <= SMALL_ENERGY*p->energy_scale)
            && (largest <= SMALL_MOVE*mean_edge) && (excess0 <= 1.0);
  if ( last && (p->negatives > 0) )
  { restore_surface();
    result = STEP_STATIONARY;
    goto step_exit;
  }

  normals = keep_normals();
  ENTER_GRAPH_MUTEX;
  /* the energy to compare with, after the same projection */
  hessian_move(0.0,ACTUAL_MOVE,X);
  energy0 = web.total_energy;
  restore_surface();
  add_pressures();

  p->limited = (ratio > 1.0);
  t = p->limited ? 1/ratio : 1.0;
  for ( k = 0 ; k <= MAXSHRINK ; k++ )
  { REAL excess;
    int sound;

    hessian_move(t,ACTUAL_MOVE,X);
    energy = web.total_energy;
    excess = constraint_excess();
    sound = is_finite(energy) && ((excess <= 1.0) || (excess <= excess0))
               && !turned_over(normals,mean_edge);
    if ( itdebug )
    { sprintf(msg,"scale %g  energy change %g  predicted %g%s\n",(DOUBLE)t,
         (DOUBLE)(energy-energy0),(DOUBLE)(-t*slope),sound ? "" : "  unsound");
      outstring(msg);
    }
    if ( sound && (energy0 - energy >= ARMIJO*t*slope) )
    { result = last ? STEP_LAST : STEP_TAKEN; break; }
    if ( sound && (t == 1.0) && (slope <= NOISY_ENERGY*p->energy_scale)
           && (fabs(energy-energy0) <= SMALL_ENERGY*p->energy_scale) )
    { result = last ? STEP_LAST : STEP_TAKEN;
      p->unproven = !last;
      break;
    }
    restore_surface();
    add_pressures();
    if ( sound )
    { /* minimum of the parabola through both energies with this slope */
      REAL best = slope*t*t/2/(energy - energy0 + slope*t);
      t = (best < t/10) ? t/10 : (best > t/2) ? t/2 : best;
    }
    else t /= 2;
  }
  if ( result == STEP_FAILED ) restore_surface();
  else p->scale = t;
  LEAVE_GRAPH_MUTEX;

step_exit:
  hessian_exit(X);
  run.in_hessian = 0;
  free_system(&S);
  if ( metric_flag ) free_system(&Met);
  temp_free((char*)rhs);
  temp_free((char*)X);
  temp_free((char*)spacing);
  if ( normals ) temp_free((char*)normals);
  last_hessian_scale = p->scale;
  if ( !p->unproven ) drop_surface();
  PERF_END(PERF_SOLVE_STEP);
  return result;
} // end newton_step()

/*************************************************************************
*
* function: even_mesh()
*
* purpose: Vertex averaging after a step that the shortest edges cut short.
*          Steps along the normals sweep contact lines into the vertices
*          behind them, and edges with no length left would end the run.
*          Undone if the energy does not stay below the limit.
*/
static void even_mesh(REAL limit)
{ int sound;
  REAL excess0 = constraint_excess(), energy0 = web.total_energy;

  if ( (web.representation != SOAPFILM) || (web.modeltype == LAGRANGE) ) return;
  hold_surface();
  vertex_average(VOLKEEP);
  coords_moved();
  calc_all_grads(CALC_VOLGRADS);
  project_all(1,ACTUAL_MOVE);
  vgrad_end();
  global_timestamp++;
  calc_energy();
  sound = is_finite(web.total_energy) && (web.total_energy <= limit)
            && ((constraint_excess() <= 1.0) || (constraint_excess() <= excess0));
  if ( itdebug )
  { sprintf(msg,"averaging  energy change %g  allowed %g%s\n",
       (DOUBLE)(web.total_energy-energy0),(DOUBLE)(limit-energy0),sound ? "" : "  undone");
    outstring(msg);
  }
  if ( !sound ) restore_surface();
  drop_surface();
  recalc();
} // end even_mesh()

/**************************************************************
*
*  Function: solve_command()
*
*  Purpose: The solve command. Takes Newton steps until the surface is in
*           equilibrium, and sets solve_status, solve_steps and
*           solve_decrement.
*/

void solve_command(REAL steplimit)
{ struct progress p;
  int failures = 0;

  if ( !(steplimit >= 0.0) || (steplimit > MAXINT) || (steplimit != floor(steplimit)) )
    kb_error(8780,"SOLVE: The step limit must be a whole number, 0 or more.\n",
       RECOVERABLE);

  solve_status = SOLVE_FAILED;  /* if an error ends the command */
  solve_steps = 0;
  solve_decrement = 0.0;
  memset(&p,0,sizeof(p));
  p.energy_scale = fabs(web.total_energy);
  begin_run();
  hessian_iterate_flag = 1;  /* the user's break waits for the end of a step */

  for (;;)
  { enum step_result result;
    REAL energy = web.total_energy;

    if ( breakflag ) { solve_status = SOLVE_STOPPED; break; }
    if ( solve_steps >= steplimit ) { solve_status = SOLVE_LIMIT; break; }

    result = newton_step(&p);
    solve_steps++;
    recalc();
    if ( (result == STEP_TAKEN) && p.limited )
      even_mesh(web.total_energy + EVEN_SHARE*(energy - web.total_energy));
    if ( fabs(web.total_energy) > p.energy_scale )
      p.energy_scale = fabs(web.total_energy);
#ifdef FLOAT128
    sprintf(msg,"%3d.  energy: %#*.*Qg  scale: %#g  decrement: %#.3g\n",solve_steps,
        DWIDTH,DPREC,web.total_energy,(DOUBLE)p.scale,(DOUBLE)solve_decrement);
#elif defined(LONGDOUBLE)
    sprintf(msg,"%3d.  energy: %#*.*Lg  scale: %#g  decrement: %#.3g\n",solve_steps,
        DWIDTH,DPREC,web.total_energy,(DOUBLE)p.scale,(DOUBLE)solve_decrement);
#else
    sprintf(msg,"%3d. %s: %#17.15g energy: %#17.15g  scale: %#g  decrement: %#.3g\n",
        solve_steps,areaname,web.total_area,web.total_energy,p.scale,solve_decrement);
#endif
    outstring(msg);

    if ( result == STEP_LAST ) { solve_status = SOLVE_CONVERGED; break; }
    if ( result == STEP_STATIONARY ) { solve_status = SOLVE_UNSTABLE; break; }
    if ( result == STEP_NOISE )
    { /* roundoff ends the progress here */
      if ( solve_decrement <= SMALL_ENERGY*p.energy_scale )
        solve_status = p.negatives > 0 ? SOLVE_UNSTABLE : SOLVE_CONVERGED;
      break;
    }
    if ( result == STEP_FAILED )
    { if ( ++failures >= MAXFAIL ) break;
      p.force_shift = 1;
      p.shift *= SHIFT_FACTOR;  /* if 0, find_direction() finds one */
    }
    else
    { failures = 0;
      p.force_shift = 0;
      p.shift /= SHIFT_FACTOR;
    }
  }
  end_run();

  switch ( solve_status )
  { case SOLVE_CONVERGED: 
      sprintf(msg,"Solve converged.  Steps: %d\n",solve_steps); break;
    case SOLVE_UNSTABLE:
      sprintf(msg,"Solve stopped at a state that is not a minimum.  Steps: %d\n",
         solve_steps); break;
    case SOLVE_LIMIT:
      sprintf(msg,"Solve reached the step limit.  Steps: %d\n",solve_steps); break;
    case SOLVE_STOPPED:
      sprintf(msg,"Solve stopped by the user.  Steps: %d\n",solve_steps); break;
    default:
      sprintf(msg,"Solve failed: no step lowers the energy.  Steps: %d\n",
         solve_steps); break;
  }
  outstring(msg);

} // end solve_command()
