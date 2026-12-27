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
*  Between: Gradient steps (as g) find the first pressures, help out when
*           Newton steps fail, and do it all if there is no Hessian.  A
*           converged surface has to pass two tests: one gradient step, which
*           lets go of one-sided constraints that pull, must not change what
*           touches them, and the Hessian must not have negative eigenvalues.
*
*  Slide:   Newton steps along the normals leave the vertices where the mesh
*           happens to have them on the film.  slide_vertices() lets them
*           move along it, for lower energy, without squeezing facets to
*           nothing.  Newton steps along the normals then finish the run.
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
#define ZERO_EIGEN    1e-7   /* eigenvalues taken as 0, relative to the diagonal */
#define MAXSADDLES    3      /* unstable states to leave */
#define MAXCONTACTS   10     /* rounds with a new set of touching vertices */
#define MAXROUNDS     3      /* rounds of gradient steps after failures */
#define MAXKINKS      1      /* rounds of gradient steps at unstable states */
#define HELP_STEPS    5      /* gradient steps in such a round, and at the start */
#define BLOCK_STEPS   20     /* gradient steps that count as one step */
#define SLIDE_STEPS   40     /* most steps along the film at a time */
#define SMALL_SLIDE   0.003  /* share of the gain so far that ends them */
#define SLIDE_GAIN    5e-9   /* gain that also ends them, relative to the energy */
#define LEAST_HEIGHT  0.3    /* of a facet, relative to that before them */
#define LEAST_SHAPE   0.03   /* the same, relative to its longest edge */
#define KEEP_SHIFT    4      /* steps with a shift that a lower one failed */
#define MAXMASKS      20     /* how often one step may leave out vertices */
#define MASKED_SLOPE  0.2    /* share of the slope that has to remain then */
#define PIN_STIFFNESS 1e6    /* relative to the diagonal of H */
#define SLOW_GAIN     1e-6   /* decrement of a slow step, relative to the energy */
#define SLOW_RATIO    0.1    /* to the decrement before, of a slow step */
#define SLOW_STEPS    3      /* slow steps in a row that ask for a slide */
#define MAXSLIDES     3      /* slides because of slow steps */

/* a surface to go back to */
struct held
{ int holding;
  struct oldcoord coords;
  conmap_t *hits;             /* constraint maps, with their hit bits */
  ATTR *attrs;
};

/* the running command, for solve_unwind() */
static struct
{ int active;
  int in_iterate;
  int in_hessian;             /* between hessian_init() and hessian_exit() */
  int hmode,hess_flag,rhs_flag,iterate_flag;
  REAL scale,hessian_scale;
  int motion_flag,jiggle_flag,diffusion_flag,autopop,autochop;
  int check_increase,estimate,conj_grad,quiet_go;
  int normal_flag;
  REAL total_time;
  struct held step;           /* before the current move */
  struct held best;           /* lowest that met all tolerances */
  REAL best_error,best_merit;
  REAL error,merit;           /* of the last accepted surface */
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
  int unstable;      /* those that are not 0 but for roundoff */
  int free_modes;    /* eigenvalues that are 0, as for a drop free to slide */
  int saddles;       /* unstable states left so far */
  int slid;          /* steps along the film so far */
  /* only while vertices slide along the film: */
  REAL *floors;      /* least height of each facet, or length of each edge */
  char *pins;        /* vertices of elements that would get below it */
  int keep_shift;    /* steps before a lower shift is tried */
  int pinned;        /* the last step only found new vertices to pin */
};

enum step_result { STEP_TAKEN, STEP_FAILED, STEP_STATIONARY, STEP_LAST,
                   STEP_NOISE, STEP_SADDLE, STEP_CONTACT };

/*************************************************************************
*
* functions: hold_surface(), restore_surface(), drop_surface()
*
* purpose: Keep the surface before a move.  save_coords() leaves out which
*          one-sided constraints are hit, and trial moves change that.
*/
static int hit_count(void)
{ return EXTRAS(VERTEX)[V_CONSTR_LIST_ATTR].array_spec.datacount; }

static void drop_surface(struct held *h)
{ if ( !h->holding ) return;
  h->holding = 0;
  unsave_coords(&h->coords,SAVE_SEPARATE);
  temp_free((char*)h->hits); h->hits = NULL;
  temp_free((char*)h->attrs); h->attrs = NULL;
} // end drop_surface()

static void hold_surface(struct held *h)
{ vertex_id v_id;
  int count = hit_count();
  int n = web.skel[VERTEX].max_ord+1;

  drop_surface(h);
  memset(&h->coords,0,sizeof(h->coords));
  save_coords(&h->coords,SAVE_SEPARATE);
  h->hits = (conmap_t*)temp_calloc(n*count+1,sizeof(conmap_t));
  h->attrs = (ATTR*)temp_calloc(n+1,sizeof(ATTR));
  FOR_ALL_VERTICES(v_id)
  { int k = loc_ordinal(v_id);
    if ( count )
      memcpy((char*)(h->hits+k*count),(char*)get_v_constraint_map(v_id),
         count*sizeof(conmap_t));
    h->attrs[k] = get_vattr(v_id) & (HIT_WALL|HIT_ONE_SIDED);
  }
  h->holding = 1;
} // end hold_surface()

static void restore_surface(struct held *h)
{ vertex_id v_id;
  int count = hit_count();

  FOR_ALL_VERTICES(v_id)
  { int k = loc_ordinal(v_id);
    if ( count )
      memcpy((char*)get_v_constraint_map(v_id),(char*)(h->hits+k*count),
         count*sizeof(conmap_t));
    unset_attr(v_id,HIT_WALL|HIT_ONE_SIDED);
    if ( h->attrs[k] ) set_attr(v_id,h->attrs[k]);
  }
  restore_coords(&h->coords,SAVE_SEPARATE);
} // end restore_surface()

/*************************************************************************
*
* function: contacts_changed()
*
* purpose: Tell whether other vertices touch one-sided constraints than on
*          the held surface.
*/
static int contacts_changed(struct held *h)
{ vertex_id v_id;
  int count = hit_count();

  if ( count == 0 ) return 0;
  FOR_ALL_VERTICES(v_id)
  { conmap_t *now = get_v_constraint_map(v_id);
    conmap_t *old = h->hits + count*loc_ordinal(v_id);
    int j;
    for ( j = 1 ; j <= (int)now[0] ; j++ )
      if ( ((now[j] ^ old[j]) & CON_HIT_BIT) &&
             (get_constraint(now[j])->attr & (NONNEGATIVE|NONPOSITIVE)) )
        return 1;
  }
  return 0;
} // end contacts_changed()

/*************************************************************************
*
* function: move_along()
*
* purpose: Move by t*X.  A vertex that touches a one-sided constraint stays
*          on it.  A usual move would let it off wherever the constraint
*          curves away from the step, though the film presses it on.
*/
static void move_along(REAL t,REAL *X)
{ keep_contacts_flag = 1;
  hessian_move(t,ACTUAL_MOVE,X);
  keep_contacts_flag = 0;
} // end move_along()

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
  run.motion_flag = web.motion_flag;
  run.jiggle_flag = web.jiggle_flag;
  run.diffusion_flag = web.diffusion_flag;
  run.autopop = autopop_flag;
  run.autochop = autochop_flag;
  run.check_increase = check_increase_flag;
  run.estimate = estimate_flag;
  run.conj_grad = conj_grad_flag;
  run.quiet_go = quiet_go_flag;
  run.normal_flag = hessian_normal_flag;
  run.total_time = total_time;
  run.active = 1;
  /* gradient steps only go downhill, on the same elements */
  web.motion_flag = web.jiggle_flag = web.diffusion_flag = 0;
  autopop_flag = autochop_flag = check_increase_flag = estimate_flag = 0;
  conj_grad_flag = 0;
  quiet_go_flag = 1;
} // end begin_run()

static void end_run(void)
{ run.active = 0;
  keep_contacts_flag = singular_hessian_ok = 0;
  drop_surface(&run.step);
  drop_surface(&run.best);
  hmode = run.hmode;
  hess_flag = run.hess_flag;
  rhs_flag = run.rhs_flag;
  hessian_iterate_flag = run.iterate_flag;
  web.scale = run.scale;
  web.motion_flag = run.motion_flag;
  web.jiggle_flag = run.jiggle_flag;
  web.diffusion_flag = run.diffusion_flag;
  autopop_flag = run.autopop;
  autochop_flag = run.autochop;
  check_increase_flag = run.check_increase;
  estimate_flag = run.estimate;
  conj_grad_flag = run.conj_grad;
  quiet_go_flag = run.quiet_go;
  hessian_normal_flag = run.normal_flag;
  total_time = run.total_time;
} // end end_run()

/* called by the error handler before it frees temporary memory */
void solve_unwind()
{ if ( !run.active ) return;
  run.active = 0;  /* in case of an error in here */
  if ( run.step.holding ) restore_surface(&run.step);
  if ( run.best.holding && ((run.best_error < run.error) ||
         ((run.best_error == run.error) && (run.best_merit < run.merit))) )
    restore_surface(&run.best);
  if ( run.in_hessian ) hessian_cleanup();
  run.in_hessian = 0;
  if ( run.in_iterate && saved.coord ) unsave_coords(&saved,SAVE_IN_ATTR);
  run.in_iterate = 0;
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
* function: tolerances_met()
*
* purpose: Tell whether volumes, quantities and all constraints of the
*          vertices are within their tolerances.
*/
static int tolerances_met(void)
{ vertex_id v_id;

  if ( !(constraint_excess() <= 1.0) || !is_finite(web.total_energy) ) return 0;
  FOR_ALL_VERTICES(v_id)
  { conmap_t *conmap;
    int j;
    if ( !(get_vattr(v_id) & CONSTRAINT) || (get_vattr(v_id) & FIXED) ) continue;
    conmap = get_v_constraint_map(v_id);
    for ( j = 1 ; j <= (int)conmap[0] ; j++ )
    { struct constraint *con = get_constraint(conmap[j]);
      REAL value = eval(con->formula,get_coord(v_id),v_id,NULL);
      if ( !(conmap[j] & CON_HIT_BIT) )
      { if ( (con->attr & NONNEGATIVE) && (value > 0.0) ) continue;
        if ( (con->attr & NONPOSITIVE) && (value < 0.0) ) continue;
      }
      if ( !(fabs(value) <= web.tolerance) ) return 0;
    }
  }
  return 1;
} // end tolerances_met()

/*************************************************************************
*
* function: energy_at_targets()
*
* purpose: Energy without what the remaining errors of the fixed volumes and
*          quantities change, so surfaces within tolerance can be compared.
*/
static REAL energy_at_targets(void)
{ REAL energy = web.total_energy;
  int k;

  if ( !everything_quantities_flag && !web.pressure_flag )
  { body_id b_id;
    FOR_ALL_BODIES(b_id)
      if ( get_battr(b_id) & FIXEDVOL )
        energy += get_body_pressure(b_id)
                    *(get_body_fixvol(b_id) - get_body_volume(b_id));
  }
  for ( k = 0 ; k < gen_quant_count ; k++ )
  { struct gen_quant *q = GEN_QUANT(k);
    if ( (q->flags & Q_DELETED) || !(q->flags & Q_FIXED) ) continue;
    energy += q->pressure*(q->target - q->value);
  }
  return energy;
} // end energy_at_targets()

/* Keep the surface if it is the lowest so far.  While none has met the
   tolerances, the one with the smallest error counts. */
static void rate_surface(void)
{ REAL excess = constraint_excess();
  run.error = tolerances_met() ? 0.0 : (excess > 1.0) ? excess : 1.0;
  if ( !is_finite(excess) || !is_finite(web.total_energy) ) run.error = 1e300;
  run.merit = energy_at_targets();
} // end rate_surface()

static void note_surface(void)
{ rate_surface();
  if ( run.best.holding && ((run.error > run.best_error) ||
         ((run.error == run.best_error) && !(run.merit < run.best_merit))) )
    return;
  hold_surface(&run.best);
  run.best_error = run.error;
  run.best_merit = run.merit;
} // end note_surface()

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

/* how far X moves a vertex */
static void vertex_move(vertex_id v_id,REAL *X,REAL *move)
{ struct hess_verlist *vc = get_vertex_vhead(v_id);
  int i;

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
} // end vertex_move()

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

    if ( vc->freedom <= 0 ) continue;
    vertex_move(v_id,X,move);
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
* functions: element_height(), keep_floors(), pin_flat()
*
* purpose: Keep elements sound while vertices slide along the film, which
*          can squeeze them to nothing.  A facet may lose only part of the
*          height over its longest edge, an edge only part of its length.
*          pin_flat() marks the vertices of those that lost too much.
*/
static int sliding_type(void)
{ return (web.representation == STRING) ? EDGE : FACET;
} // end sliding_type()

static REAL element_height(
  element_id id,
  REAL *longest   /* returned, 0 for an edge */
)
{ REAL side[MAXCOORD],normal[MAXCOORD],square = 0.0;
  facetedge_id fe;
  int i;

  *longest = 0.0;
  if ( id_type(id) == EDGE )
  { get_edge_side(id,side);
    return sqrt(SDIM_dot(side,side));
  }
  fe = get_facet_fe(id);
  for ( i = 0 ; i < FACET_EDGES ; i++, fe = get_next_edge(fe) )
  { REAL length;
    get_edge_side(get_fe_edge(fe),side);
    length = SDIM_dot(side,side);
    if ( !(length <= square) ) square = length;
  }
  if ( !(square > 0.0) ) return 0.0;
  *longest = sqrt(square);
  get_facet_normal(id,normal);  /* as long as twice the area */
  return sqrt(dot(normal,normal,3)/square);
} // end element_height()

static REAL *keep_floors(void)
{ element_id id;
  int type = sliding_type();
  REAL *floors = (REAL*)temp_calloc(web.skel[type].max_ord+1,sizeof(REAL));

  FOR_ALL_ELEMENTS(type,id)
  { REAL longest;
    REAL height = element_height(id,&longest);
    REAL least = LEAST_HEIGHT*height;
    if ( least < LEAST_SHAPE*longest ) least = LEAST_SHAPE*longest;
    /* one that is flat already may stay so, but for roundoff */
    if ( least > 0.999*height ) least = 0.999*height;
    floors[loc_ordinal(id)] = least;
  }
  return floors;
} // end keep_floors()

static int pin_flat(
  struct progress *p,
  int *fresh      /* returned, number of newly marked vertices */
)
{ element_id id;
  int type = sliding_type();
  int count = 0;

  *fresh = 0;
  FOR_ALL_ELEMENTS(type,id)
  { REAL longest;
    vertex_id v[FACET_EDGES];
    int i,n = 0;

    if ( element_height(id,&longest) >= p->floors[loc_ordinal(id)] ) continue;
    count++;
    if ( type == EDGE )
    { v[n++] = get_edge_tailv(id);
      v[n++] = get_edge_headv(id);
    }
    else
    { facetedge_id fe = get_facet_fe(id);
      for ( ; n < FACET_EDGES ; fe = get_next_edge(fe) )
        v[n++] = get_fe_tailv(fe);
    }
    for ( i = 0 ; i < n ; i++ )
      if ( !p->pins[loc_ordinal(v[i])] )
      { p->pins[loc_ordinal(v[i])] = 1;
        (*fresh)++;
      }
  }
  return count;
} // end pin_flat()

/*************************************************************************
*
* functions: stiffen_pins(), mask_pins()
*
* purpose: Hold the marked vertices in place: in H before it is factored,
*          and in a step X that is known already.
*/
static void stiffen_pins(struct linsys *S,char *pins)
{ vertex_id v_id;
  REAL diag = 0.0;
  int i;

  for ( i = 0 ; i < S->A_rows ; i++ )
    diag += fabs(S->A[S->IA[i]-A_OFF]);
  if ( S->A_rows > 0 ) diag /= S->A_rows;
  FOR_ALL_VERTICES(v_id)
    if ( pins[loc_ordinal(v_id)] )
    { struct hess_verlist *vc = get_vertex_vhead(v_id);
      for ( i = 0 ; i < vc->freedom ; i++ )
        S->A[S->IA[vc->rownum+i]-A_OFF] += PIN_STIFFNESS*diag;
    }
} // end stiffen_pins()

static void mask_pins(REAL *X,char *pins)
{ vertex_id v_id;
  int i;

  FOR_ALL_VERTICES(v_id)
    if ( pins[loc_ordinal(v_id)] )
    { struct hess_verlist *vc = get_vertex_vhead(v_id);
      for ( i = 0 ; i < vc->freedom ; i++ ) X[vc->rownum+i] = 0.0;
    }
} // end mask_pins()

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
*          While vertices slide, H nearly always needs one, so the first try
*          is with that of the last step.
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
  int sliding = (p->floors != NULL);

  if ( sliding ) shift = p->shift;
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
    else if ( sliding ) p->shift *= SHIFT_FACTOR;
    shift = p->shift;
  }
  if ( sliding )
  { /* trying a lower one costs a factoring */
    if ( k > 0 ) p->keep_shift = KEEP_SHIFT;
    else if ( p->keep_shift > 0 ) p->keep_shift--;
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
* function: touch_constraints()
*
* purpose: Put on its one-sided constraints each vertex that the step t*X
*          pushes through them.  After a failed step, t is small, so these
*          vertices were next to the constraint and held up all others.
*
* return:  number of new contacts
*/
static int touch_constraints(REAL t,REAL *X)
{ vertex_id v_id;
  int count = 0;

  if ( !one_sided_present ) return 0;
  FOR_ALL_VERTICES(v_id)
  { conmap_t *conmap;
    REAL move[MAXCOORD],there[MAXCOORD];
    int i,j,hits = 0;

    if ( !(get_vattr(v_id) & CONSTRAINT) ) continue;
    if ( get_vertex_vhead(v_id)->freedom <= 0 ) continue;
    vertex_move(v_id,X,move);
    for ( i = 0 ; i < SDIM ; i++ ) there[i] = get_coord(v_id)[i] + t*move[i];
    conmap = get_v_constraint_map(v_id);
    for ( j = 1 ; j <= (int)conmap[0] ; j++ )
    { struct constraint *con = get_constraint(conmap[j]);
      REAL value;
      if ( !(con->attr & (NONNEGATIVE|NONPOSITIVE)) ) continue;
      if ( conmap[j] & CON_HIT_BIT ) continue;
      value = eval(con->formula,there,v_id,NULL);
      if ( (con->attr & NONNEGATIVE) ? (value >= 0.0) : (value <= 0.0) ) continue;
      set_v_constraint_status(v_id,conmap[j]);
      hits++;
    }
    if ( hits )
    { project_v_constr(v_id,ACTUAL_MOVE,ADD_ONESIDEDNESS);
      count += hits;
    }
  }
  if ( count ) coords_moved();
  if ( itdebug && count )
  { sprintf(msg,"new contacts with one-sided constraints: %d\n",count);
    outstring(msg);
  }
  return count;
} // end touch_constraints()

/*************************************************************************
*
* function: count_eigenvalues()
*
* purpose: Count the negative and the zero eigenvalues of the unshifted H.
*          A drop that is free to slide has some that are 0, and roundoff
*          gives them any sign.
*/
static void count_eigenvalues(struct linsys *S,struct progress *p)
{ REAL nil = first_shift(S)*(ZERO_EIGEN/SHIFT_START);

  p->unstable = p->negatives > 0 ? factor_shifted(S,nil) : 0;
  p->free_modes = factor_shifted(S,-nil) - p->unstable;
  if ( p->free_modes < 0 ) p->free_modes = 0;
} // end count_eigenvalues()

/*************************************************************************
*
* function: leave_saddle()
*
* purpose: Move downhill along the eigenvector of the lowest eigenvalue, at
*          most half of the shortest edges.
*
* return:  step along the eigenvector, 0 if none lowers the energy
*/
static REAL leave_saddle(
  struct linsys *S,
  REAL *spacing,
  REAL mean_edge,
  struct progress *p
)
{ REAL *X = (REAL*)temp_calloc(S->N+S->concount+1,sizeof(REAL));
  REAL *normals = keep_normals();
  REAL excess0 = constraint_excess();
  REAL energy0,lowest,ratio,t,best = 0.0;
  int k,sign;

  lowest_eigenpair(S,X);
  move_size(X,spacing,&ratio);
  t = ratio > 0.0 ? 1/ratio : 1.0;
  hold_surface(&run.step);
  ENTER_GRAPH_MUTEX;
  move_along(0.0,X);
  energy0 = energy_at_targets();
  restore_surface(&run.step);
  lowest = energy0 - SMALL_ENERGY*p->energy_scale;
  for ( k = 0 ; is_finite(t) && (k <= 2*MAXSHRINK) ; k++, t /= 2 )
  { int lower = 0;
    for ( sign = 1 ; sign >= -1 ; sign -= 2 )
    { REAL excess,energy;
      int sound;
      move_along(sign*t,X);
      excess = constraint_excess();
      energy = energy_at_targets();
      sound = is_finite(energy) && ((excess <= 1.0) || (excess <= excess0))
                 && !turned_over(normals,mean_edge);
      if ( itdebug )
      { sprintf(msg,"scale %g  energy change %g%s\n",(DOUBLE)(sign*t),
           (DOUBLE)(energy-energy0),sound ? "" : "  unsound");
        outstring(msg);
      }
      if ( sound && (energy < lowest) )
      { lowest = energy; best = sign*t; lower = 1; }
      restore_surface(&run.step);
    }
    if ( (best != 0.0) && !lower ) break;
  }
  if ( best != 0.0 )
    move_along(best,X);
  LEAVE_GRAPH_MUTEX;
  if ( itdebug )
  { sprintf(msg,"unstable state  eigenvalue %g  scale %g  energy change %g\n",
       (DOUBLE)last_eigenvalue,(DOUBLE)best,(DOUBLE)(best != 0.0 ? lowest-energy0 : 0.0));
    outstring(msg);
  }
  if ( normals ) temp_free((char*)normals);
  temp_free((char*)X);
  return best;
} // end leave_saddle()

/*************************************************************************
*
* function: newton_step()
*
* purpose: One step of the solve command.  Sets solve_decrement.
*/
static enum step_result newton_step(struct progress *p)
{ struct linsys S;
  REAL *rhs=NULL,*X=NULL,*spacing,*normals;
  REAL shortest,slope,energy0,energy,excess0,residual,mean_edge,largest,ratio,t;
  REAL sense;
  int k,small,last,masks = 0;
  int metric_flag = hessian_linear_metric_flag || web.area_norm_flag;
  enum step_result result = STEP_FAILED;

  PERF_BEGIN(PERF_SOLVE_STEP);
  p->scale = 0.0;
  p->limited = 0;
  hmode = hessian_normal_flag;
  hessian_init(&S,&rhs);
  run.in_hessian = 1;
  singular_hessian_ok = 1;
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
  if ( p->floors )
  { p->pinned = 0;
    if ( p->shift <= 0.0 ) p->shift = first_shift(&S);
    stiffen_pins(&S,p->pins);
  }

  spacing = (REAL*)temp_calloc(web.skel[VERTEX].max_ord+1,sizeof(REAL));
  normals = NULL;
  X = (REAL*)temp_calloc(S.N+1,sizeof(REAL));
  mean_edge = vertex_spacing(spacing);
  if ( !find_direction(&S,rhs,X,spacing,p,&largest,&ratio) ) goto step_exit;

  slope = dot(rhs,X,S.A_rows);
  sense = slope < 0.0 ? -1.0 : 1.0;
  slope = fabs(slope);
  residual = projected_gradient(&S,X);
  excess0 = constraint_excess();
  small = (slope/2 <= SMALL_ENERGY*p->energy_scale) && (excess0 <= 1.0);
  last = small && (largest <= SMALL_MOVE*mean_edge);
  p->unstable = p->free_modes = 0;
  if ( small && p->floors )
  { /* that there are lower states with worse facets is nothing new */
    result = STEP_LAST;
    goto step_exit;
  }
  if ( last || (small && (p->negatives > 0)) )
  { count_eigenvalues(&S,p);
    if ( p->unstable > 0 )
    { /* Newton steps cannot lower the energy, but there is a way down */
      p->unproven = 0;
      solve_decrement = slope/2;
      drop_surface(&run.step);
      result = STEP_STATIONARY;
      if ( p->saddles < MAXSADDLES )
      { p->saddles++;
        p->scale = leave_saddle(&S,spacing,mean_edge,p);
        if ( p->scale != 0.0 ) result = STEP_SADDLE;
      }
      goto step_exit;
    }
  }
  if ( p->unproven && !(residual < p->residual) )
  { /* the last step did not help, and the energy cannot tell */
    if ( !last && (solve_decrement <= SMALL_ENERGY*p->energy_scale) )
      count_eigenvalues(&S,p);
    restore_surface(&run.step);
    result = STEP_NOISE;
    goto step_exit;
  }
  p->unproven = 0;
  p->residual = residual;
  solve_decrement = slope/2;
  hold_surface(&run.step);
  add_pressures();

  if ( !is_finite(slope) || !is_finite(largest) || !is_finite(ratio) )
  { restore_surface(&run.step);
    goto step_exit;
  }

  normals = keep_normals();
  ENTER_GRAPH_MUTEX;
  /* the energy to compare with, after the same projection */
  move_along(0.0,X);
  energy0 = energy_at_targets();
  restore_surface(&run.step);
  add_pressures();

  p->limited = (ratio > 1.0);
  t = p->limited ? 1/ratio : 1.0;
  shortest = t;
  for ( k = 0 ; k <= MAXSHRINK ; k++ )
  { REAL excess;
    int sound;

    shortest = t;
    move_along(t,X);
    energy = energy_at_targets();
    excess = constraint_excess();
    sound = is_finite(energy) && ((excess <= 1.0) || (excess <= excess0))
               && !turned_over(normals,mean_edge);
    if ( sound && p->floors )
    { int fresh;
      if ( pin_flat(p,&fresh) ) sound = 0;
      if ( fresh )
      { /* leave these vertices out, if the others still get somewhere */
        restore_surface(&run.step);
        add_pressures();
        mask_pins(X,p->pins);
        if ( (++masks > MAXMASKS) ||
               (sense*dot(rhs,X,S.A_rows) < MASKED_SLOPE*slope) )
        { p->pinned = 1; break; }
        k--;
        continue;
      }
    }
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
    restore_surface(&run.step);
    add_pressures();
    if ( sound )
    { /* minimum of the parabola through both energies with this slope */
      REAL best = slope*t*t/2/(energy - energy0 + slope*t);
      t = (best < t/10) ? t/10 : (best > t/2) ? t/2 : best;
    }
    else t /= 2;
  }
  if ( result == STEP_FAILED )
  { restore_surface(&run.step);
    if ( !p->floors && touch_constraints(shortest,X) ) result = STEP_CONTACT;
  }
  else p->scale = t;
  LEAVE_GRAPH_MUTEX;

step_exit:
  singular_hessian_ok = 0;
  hessian_exit(X);
  run.in_hessian = 0;
  free_system(&S);
  if ( metric_flag ) free_system(&Met);
  temp_free((char*)rhs);
  temp_free((char*)X);
  temp_free((char*)spacing);
  if ( normals ) temp_free((char*)normals);
  last_hessian_scale = p->scale;
  if ( !p->unproven ) drop_surface(&run.step);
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
  hold_surface(&run.step);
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
  if ( !sound ) restore_surface(&run.step);
  drop_surface(&run.step);
  recalc();
} // end even_mesh()

/*************************************************************************
*
* function: user_stop()
*
* purpose: Tell whether the user asked to stop.
*/
static int user_stop(void)
{
#ifdef EVOLVER_BRIDGE
  if ( !breakflag )
  { int level = bridge_cancel_point();
    if ( level ) breakflag = level;
  }
#endif
  return breakflag != 0;
} // end user_stop()

/*************************************************************************
*
* function: gradient_steps()
*
* purpose: Do steps of the g command, until one meets the conditions that
*          also end the Newton steps.  Sets solve_decrement.
*
* return:  STEP_LAST if so, STEP_FAILED if one had to be undone
*/
static enum step_result gradient_steps(int count,struct progress *p)
{ int n = web.skel[VERTEX].max_ord+1;
  REAL *spacing = (REAL*)temp_calloc(n,sizeof(REAL));
  REAL *before = (REAL*)temp_calloc(n*SDIM,sizeof(REAL));
  REAL mean_edge = vertex_spacing(spacing);
  REAL top_scale = web.scale;
  enum step_result result = STEP_TAKEN;
  vertex_id v_id;
  int k,stuck = 0;

  if ( !(web.scale > 0.0) ) top_scale = web.scale = web.maxscale < 0.1 ? web.maxscale : 0.1;
  for ( k = 0 ; (k < count) && !user_stop() ; k++ )
  { REAL largest = 0.0,predicted;

    FOR_ALL_VERTICES(v_id)
      memcpy((char*)(before+SDIM*loc_ordinal(v_id)),(char*)get_coord(v_id),
        SDIM*sizeof(REAL));
    hold_surface(&run.step);
    run.in_iterate = 1;
    iterate();
    run.in_iterate = 0;
    if ( (breakflag == BREAKREPEAT)
#ifdef EVOLVER_BRIDGE
          && !bridge_cancelled()
#endif
       )
    { /* iterate() put the surface back and wants to end a repetition */
      breakflag = 0;
      result = STEP_FAILED;
      break;
    }
    if ( breakflag == BREAKREPEAT ) break;  /* it did not move */
    p->scale = web.scale;
    if ( web.scale > top_scale ) top_scale = web.scale;

    /* A line search in the roundoff can end anywhere, also near 0, so take
       the largest scale of these steps to judge what is left. */
    if ( web.scale > 0.0 )
    { stuck = 0;
      predicted = fabs(estimate_decrease())/2*(top_scale/web.scale);
      FOR_ALL_VERTICES(v_id)
      { REAL *x = get_coord(v_id), *y = before+SDIM*loc_ordinal(v_id);
        REAL sum = 0.0;
        int i;
        for ( i = 0 ; i < SDIM ; i++ ) sum += (x[i]-y[i])*(x[i]-y[i]);
        if ( !(sum <= largest) ) largest = sum;
      }
      largest = sqrt(largest)*(top_scale/web.scale);
    }
    else
    { web.scale = top_scale;
      predicted = fabs(estimate_decrease())/2;
      FOR_ALL_VERTICES(v_id)
      { REAL *v = get_velocity(v_id);
        REAL sum = SDIM_dot(v,v);
        if ( !(get_vattr(v_id) & FIXED) && !(sum <= largest) ) largest = sum;
      }
      largest = sqrt(largest)*top_scale;
      if ( ++stuck > 1 ) result = STEP_FAILED;  /* also straight downhill */
      reset_conj_grad();
    }
    solve_decrement = predicted;
    if ( (predicted <= SMALL_ENERGY*p->energy_scale) &&
         (largest <= SMALL_MOVE*mean_edge) && (constraint_excess() <= 1.0) )
    { result = STEP_LAST; break; }
    if ( result == STEP_FAILED ) break;
  }
  drop_surface(&run.step);
  temp_free((char*)before);
  temp_free((char*)spacing);
  recalc();
  if ( fabs(web.total_energy) > p->energy_scale )
    p->energy_scale = fabs(web.total_energy);
  return result;
} // end gradient_steps()

/*************************************************************************
*
* function: release_contacts()
*
* purpose: Do one gradient step from the converged surface.  It lets go of
*          one-sided constraints that pull and can reach others.  Undone if
*          the same vertices touch the same constraints afterwards.
*
* return:  1 if something changed
*/
static int release_contacts(struct progress *p)
{ struct held converged;
  REAL energy = web.total_energy, decrement = solve_decrement;
  int changed;

  if ( !one_sided_present ) return 0;
  /* run.best has it too, except where the tolerances are not met */
  note_surface();
  memset(&converged,0,sizeof(converged));
  hold_surface(&converged);
  changed = (gradient_steps(1,p) != STEP_FAILED) && !breakflag
      && contacts_changed(&converged)
      && (web.total_energy < energy - SMALL_ENERGY*p->energy_scale);
  solve_decrement = decrement;
  if ( !changed )
  { restore_surface(&converged);
    drop_surface(&converged);
    recalc();
  }
  else drop_surface(&converged);
  if ( itdebug && changed ) outstring("other vertices touch one-sided constraints\n");
  return changed;
} // end release_contacts()

/*************************************************************************
*
* function: leave_kink()
*
* purpose: Try gradient steps where no step lowers the energy, though there
*          are negative eigenvalues.  Facets that shrank to nothing can give
*          the lowest of them, and then the others are not tried.
*          Undone if they gain nothing either.
*
* return:  1 if the energy fell
*/
static int leave_kink(struct progress *p)
{ struct held start;
  REAL energy = web.total_energy, decrement = solve_decrement;
  int unstable = p->unstable, free_modes = p->free_modes;
  int conj_grad = conj_grad_flag;
  int lower;

  note_surface();
  memset(&start,0,sizeof(start));
  hold_surface(&start);
  conj_grad_flag = 1;
  reset_conj_grad();  /* makes room for the last forces */
  gradient_steps(BLOCK_STEPS,p);
  conj_grad_flag = conj_grad;
  lower = is_finite(web.total_energy) && (constraint_excess() <= 1.0)
            && (web.total_energy < energy - NOISY_ENERGY*p->energy_scale);
  if ( !lower )
  { restore_surface(&start);
    recalc();
    solve_decrement = decrement;
    p->unstable = unstable;
    p->free_modes = free_modes;
  }
  drop_surface(&start);
  return lower;
} // end leave_kink()

/* the line for each step */
static void print_step(struct progress *p)
{
#ifdef FLOAT128
  sprintf(msg,"%3d.  energy: %#*.*Qg  scale: %#g  decrement: %#.3g\n",solve_steps,
      DWIDTH,DPREC,web.total_energy,(DOUBLE)p->scale,(DOUBLE)solve_decrement);
#elif defined(LONGDOUBLE)
  sprintf(msg,"%3d.  energy: %#*.*Lg  scale: %#g  decrement: %#.3g\n",solve_steps,
      DWIDTH,DPREC,web.total_energy,(DOUBLE)p->scale,(DOUBLE)solve_decrement);
#else
  sprintf(msg,"%3d. %s: %#17.15g energy: %#17.15g  scale: %#g  decrement: %#.3g\n",
      solve_steps,areaname,web.total_area,web.total_energy,p->scale,solve_decrement);
#endif
  outstring(msg);
} // end print_step()

/*************************************************************************
*
* function: slide_vertices()
*
* purpose: Newton steps in which vertices also move along the film.  They
*          lower the energy that the mesh gives to nearly the same surface.
*          The surface is not at rest afterwards.  Undone if nothing is gained.
*
* return:  1 if the energy fell
*/
static int slide_vertices(
  struct progress *normal,  /* of the steps along the normals */
  REAL steplimit
)
{ struct progress p;
  struct held start;
  REAL energy = web.total_energy, decrement = solve_decrement;
  REAL scale = last_hessian_scale;
  int most = steplimit < SLIDE_STEPS ? (int)steplimit : SLIDE_STEPS;
  int k,lower;

  if ( !hessian_normal_flag || (web.modeltype == LAGRANGE) ) return 0;
  if ( (web.representation != STRING) &&
         ((web.representation != SOAPFILM) || (SDIM != 3)) ) return 0;

  memset(&start,0,sizeof(start));
  hold_surface(&start);
  memset(&p,0,sizeof(p));
  p.energy_scale = normal->energy_scale;
  p.floors = keep_floors();
  p.pins = (char*)temp_calloc(web.skel[VERTEX].max_ord+1,sizeof(char));
  hessian_normal_flag = 0;
  for ( k = 0 ; (k < most) && !user_stop() ; k++ )
  { REAL before = web.total_energy,gain;
    enum step_result result;

    result = newton_step(&p);
    recalc();
    if ( p.pinned ) continue;  /* once more without these vertices */
    if ( result != STEP_TAKEN ) break;
    solve_steps++;
    normal->slid++;  /* they do not count for the step limit */
    print_step(&p);
    if ( p.unproven ) break;
    note_surface();
    gain = before - web.total_energy;
    if ( !(gain > SMALL_SLIDE*(energy - web.total_energy)) ) break;
    if ( gain <= SLIDE_GAIN*p.energy_scale ) break;
    if ( p.keep_shift == 0 ) p.shift /= SHIFT_FACTOR;
  }
  hessian_normal_flag = run.normal_flag;
  drop_surface(&run.step);
  temp_free((char*)p.floors);
  temp_free(p.pins);
  lower = web.total_energy < energy - SMALL_ENERGY*p.energy_scale;
  if ( !lower )
  { restore_surface(&start);
    recalc();
    solve_decrement = decrement;
    last_hessian_scale = scale;
  }
  drop_surface(&start);
  return lower;
} // end slide_vertices()

/*************************************************************************
*
* function: solve_refusal()
*
* purpose: Find out why there can be no Newton steps on this surface.
*          Converts it to named quantities if that is needed.
*
* return:  the reason, or NULL
*/
static char *solve_refusal(void)
{ int errnum;
  char *reason = hessian_refusal(&errnum);

  if ( reason ) return reason;
  if ( hessian_by_diff_flag ) return NULL;
  if ( web.symmetry_flag && !web.torus_flag && !quantities_only_flag )
  { if ( !auto_convert_flag )
      return "Must do convert_to_quantities to do Hessian with symmetry group.\n";
    convert_to_quantities();
  }
  return quant_hessian_refusal();
} // end solve_refusal()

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
  int failures = 0, rounds = 0, contacts = 0;
  int slow = 0, slides = 0, slid = 0, kinks = 0;
  int gradient;   /* whether there are only gradient steps */
  REAL last_decrement = 0.0;
  char *reason;

  if ( !(steplimit >= 0.0) || (steplimit > MAXINT) || (steplimit != floor(steplimit)) )
    kb_error(8780,"SOLVE: The step limit must be a whole number, 0 or more.\n",
       RECOVERABLE);

  solve_status = SOLVE_FAILED;  /* if an error ends the command */
  solve_steps = 0;
  solve_decrement = 0.0;
  memset(&p,0,sizeof(p));
  /* this may add quantities, and held surfaces have room for those of now */
  reason = solve_refusal();
  gradient = (reason != NULL);
  if ( gradient )
  { sprintf(msg,"Solve uses gradient steps: %.900s",reason);
    outstring(msg);
  }
  p.energy_scale = fabs(web.total_energy);
  begin_run();
  hessian_iterate_flag = 1;  /* the user's break waits for the end of a step */
  note_surface();

  if ( !gradient && (steplimit > 0.0) && pressures_missing() )
  { gradient_steps(HELP_STEPS,&p);
    note_surface();
  }

  for (;;)
  { enum step_result result;
    REAL energy = web.total_energy;

    if ( user_stop() ) { solve_status = SOLVE_STOPPED; break; }
    if ( solve_steps - p.slid >= steplimit ) { solve_status = SOLVE_LIMIT; break; }

    if ( gradient )
    { conj_grad_flag = 1;
      reset_conj_grad();  /* makes room for the last forces */
      result = gradient_steps(BLOCK_STEPS,&p);
      solve_steps++;
      print_step(&p);
      note_surface();
      if ( result == STEP_LAST ) { solve_status = SOLVE_GRADIENT; break; }
      if ( result == STEP_FAILED ) break;
      continue;
    }

    result = newton_step(&p);
    solve_steps++;
    recalc();
    if ( (result == STEP_TAKEN) && p.limited )
      even_mesh(web.total_energy + EVEN_SHARE*(energy - web.total_energy));
    if ( fabs(web.total_energy) > p.energy_scale )
      p.energy_scale = fabs(web.total_energy);
    print_step(&p);
    if ( !p.unproven ) note_surface();

    /* Steps that gain little, though not less each time, wait for vertices
       that hold others up on the film. */
    if ( (result == STEP_TAKEN) && !p.unproven
           && (solve_decrement <= SLOW_GAIN*p.energy_scale)
           && (solve_decrement > SLOW_RATIO*last_decrement) ) slow++;
    else slow = 0;
    last_decrement = solve_decrement;
    if ( (slow >= SLOW_STEPS) && (slides < MAXSLIDES) )
    { slow = 0;
      slides++;
      if ( slide_vertices(&p,steplimit) ) p.shift = 0.0;
      continue;
    }

    if ( result == STEP_STATIONARY )
    { if ( !breakflag && (kinks < MAXKINKS) && leave_kink(&p) )
      { kinks++;
        note_surface();
        failures = 0;
        p.shift = 0.0;
        p.force_shift = 0;
        continue;
      }
      solve_status = breakflag ? SOLVE_STOPPED : SOLVE_UNSTABLE;
      break;
    }
    if ( (result == STEP_NOISE) && (solve_decrement <= SMALL_ENERGY*p.energy_scale) )
    { /* roundoff ends the progress here */
      if ( p.unstable > 0 ) { solve_status = SOLVE_UNSTABLE; break; }
      result = STEP_LAST;
    }
    if ( result == STEP_LAST )
    { p.unproven = 0;  /* what follows needs the place of the held surface */
      drop_surface(&run.step);
      if ( (contacts < MAXCONTACTS) && release_contacts(&p) )
      { contacts++;
        note_surface();
        failures = 0;
        p.shift = 0.0;
        p.force_shift = 0;
        continue;
      }
      if ( !slid && !breakflag )
      { slid = 1;
        if ( slide_vertices(&p,steplimit) )
        { failures = 0;
          p.shift = 0.0;
          p.force_shift = 0;
          continue;
        }
      }
      solve_status = breakflag ? SOLVE_STOPPED : SOLVE_CONVERGED;
      break;
    }
    if ( (result == STEP_FAILED) || (result == STEP_NOISE) )
    { if ( ++failures >= MAXFAIL )
      { failures = 0;
        p.shift = 0.0;
        p.force_shift = p.unproven = 0;
        drop_surface(&run.step);
        if ( ++rounds > MAXROUNDS )
        { gradient = 1;
          outstring("Solve uses gradient steps: Newton steps do not lower the energy.\n");
        }
        else
        { gradient_steps(HELP_STEPS,&p);
          note_surface();
        }
        continue;
      }
      p.unproven = 0;
      p.force_shift = 1;
      p.shift *= SHIFT_FACTOR;  /* if 0, find_direction() finds one */
    }
    else
    { failures = 0;
      p.force_shift = 0;
      p.shift = (result == STEP_SADDLE) ? 0.0 : p.shift/SHIFT_FACTOR;
    }
  }

  /* never end above an earlier surface that met the tolerances */
  if ( run.best.holding )
  { REAL slack = (solve_status == SOLVE_CONVERGED) || (solve_status == SOLVE_GRADIENT)
         || (solve_status == SOLVE_UNSTABLE) ? NOISY_ENERGY*p.energy_scale : 0.0;
    rate_surface();
    if ( (run.error > run.best_error) || ((run.error == run.best_error)
            && !(run.merit <= run.best_merit + slack)) )
    { restore_surface(&run.best);
      recalc();
      if ( (slack > 0.0) && (contacts < MAXCONTACTS) ) solve_status = SOLVE_FAILED;
    }
  }
  end_run();

  switch ( solve_status )
  { case SOLVE_CONVERGED: 
      sprintf(msg,"Solve converged.  Steps: %d\n",solve_steps); break;
    case SOLVE_GRADIENT:
      sprintf(msg,"Solve converged with gradient steps.  Steps: %d\n",solve_steps); break;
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
  if ( (solve_status == SOLVE_CONVERGED) && (p.free_modes > 0) )
  { sprintf(msg,"Eigenvalues that are zero, as for a surface free to slide: %d\n",
      p.free_modes);
    outstring(msg);
  }

} // end solve_command()
