/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/


/*************************************************************
*
*    file:        calcforc.c
*
*    Contents:  Functions calculating energy, volume, and 
*                  their gradients at vertices.
*/

#include "include.h"

/******************************************************************
*
* functions: thread_calc_facet_energy(), thread_calc_edge_energy()
*
* purpose: One thread's part of the classic energy of the soap film, in
*          runs; see runs.c.
*/

void thread_calc_facet_energy()
{ FOR_ALL_FACET_RUNS((*calc_facet_energy)(*idptr,ALL_ENERGIES))
} // end thread_calc_facet_energy()

static void film_edge_energy(edge_id);
static int content_ahead;  /* whether the content loops add up the energy too */

void thread_calc_edge_energy()
{ FOR_ALL_EDGE_RUNS(film_edge_energy(*idptr))
} // end thread_calc_edge_energy()

/* Total length or area, if no quantity gives it; see publish_measure() */
void thread_measure()
{ FOR_ALL_RUNS(add_total_area(element_measure(*idptr,0)))
} // end thread_measure()

#ifdef THREADS
/* What add_plain_energy() saved in the threads */
static void plain_energy(int row, int col, REAL energy)
{ web.total_energy = web.total_energy + energy;
}
#endif

/*******************************************************************
*
*  Functions: gap_energies(), thread_gap_energy()
*
*  Purpose:  The built-in gap energy of all edges on convex constraints.
*            Threads save the energies, so that the sums stay those of the
*            loop in one thread.
*/

static void add_gap_energy(int row, int col, REAL energy)
{ add_total_energy(energy);
  web.spring_energy += energy;
}

#ifdef THREADS
void thread_gap_energy(void)
{ REAL energy;
  FOR_ALL_EDGE_RUNS(
    if ( constr_spring_energy(*idptr,&energy) )
      save_product(run_data,0,0,energy))
} // end thread_gap_energy()
#endif

static void gap_energies(void)
{ edge_id e_id;
  REAL energy;

  if ( threadflag )
  { thread_launch(TH_GAP_ENERGY,EDGE);
    add_products(add_gap_energy);
  }
  else
    FOR_ALL_EDGES(e_id)
      if ( constr_spring_energy(e_id,&energy) ) add_gap_energy(0,0,energy);
} // end gap_energies()

/* Whether the facet functions also add to variables that the threads share,
   the curvature of the vertices or the area without the metric. */
#define FACETS_SHARE (VERTEX_CURV || web.metric_flag)

/*******************************************************************
*
*  Functions: film_edge_energy(), film_edge_force(), film_edge_content()
*
*  Purpose:  What one edge adds in the soap film model.  Most edges add
*            nothing and are left after a look at their attributes.
*/

static void film_edge_energy(edge_id e_id)
{ ATTR attr = get_eattr(e_id);
  if ( (attr & BDRY_ENERGY) && (attr & CONSTRAINT) )
    calc_constr_energy_e(e_id);
  if ( attr & DENSITY )
    (*calc_edge_energy)(e_id);  /* for triple line energies */
}

static void film_edge_force(edge_id e_id)
{ ATTR attr = get_eattr(e_id);
  if ( attr & DENSITY )
    (*calc_edge_forces)(e_id);  /* for triple line energies */
  if ( (attr & BDRY_ENERGY) && (attr & CONSTRAINT) )
    calc_constr_force_e(e_id);
}

static void film_edge_content(edge_id e_id)
{ ATTR attr = get_eattr(e_id);
  if ( (attr & BDRY_CONTENT) && (attr & CONSTRAINT) )
    calc_constr_content_e(e_id);
}

/*******************************************************************
*
*  Function: calc_energy()
*
*  Purpose:  Wrapper for total energy calculation.    
*/

void calc_energy() 
{
#ifdef MPI_EVOLVER
  mpi_calc_energy();
#else
  mesh_cache_ready();
  ef_ready();
  PERF_BEGIN(PERF_ENERGY);
  if ( !energy_known() ) PERF_COUNT(PERF_ENERGY_PASSES,1);
  local_calc_energy();
  if ( energy_ahead_check() )
  { PERF_COUNT(PERF_ENERGY_PASSES,1);
    local_calc_energy();
  }
  energy_ahead_compare();
  PERF_END(PERF_ENERGY);
#endif
} // end calc_energy()

/*******************************************************************
*
*  Function: local_calc_energy()
*
*  Purpose: Finds total energy of configuration.
*           Requires volumes set to calculate pressure energy.
*
*/

void local_calc_energy() 
{
  int i;
  body_id    b_id;
  edge_id e_id;
  int ahead = energy_known();  /* have the sums over the film and quantities */

  if ( web.torus_flag ) calc_periods(ADJUST_VOLUMES);
  else if ( web.torus_period ) calc_periods(NO_ADJUST_VOLUMES);

  web.total_energy = 0.0;
  web.total_area    = 0.0;
  for ( i = 0 ; i < MAXADDENDS ; i++ ) 
  { web.total_area_addends[i] = 0.0;
    web.total_energy_addends[i] = 0.0;
  }
  web.spring_energy = 0.0;

  if ( web.modeltype == LAGRANGE && !quantities_only_flag )
  { if ( auto_convert_flag ) convert_to_quantities();
    else
     kb_error(1774,"LAGRANGE model needs convert_to_quantities.\n",RECOVERABLE);
  }

  if ( min_square_grad_flag ) { web.total_energy = square_grad(); return; }
  if ( quantities_only_flag ) goto quantities_only;

  if ( square_curvature_flag )
  { if ( globals(square_curvature_param)->value.real == 0.0 )
      square_curvature_flag &= ~EVALUATE;
    else square_curvature_flag |= EVALUATE;
  }

  if ( mean_curv_int_flag )
  { if ( globals(mean_curvature_param)->value.real == 0.0 )
      mean_curv_int_flag &= ~EVALUATE;
    else mean_curv_int_flag |= EVALUATE;
  }

  if ( sqgauss_flag )
  { if ( globals(sqgauss_param)->value.real == 0.0 )
      sqgauss_flag &= ~EVALUATE;
    else sqgauss_flag |= EVALUATE;
  }

  if ( VERTEX_CURV ) 
     sqcurve_energy_init();

  if ( web.representation == SIMPLEX )
  { facet_id f_id;
    PERF_VISIT(FACET); PERF_VISIT(EDGE);
    FOR_ALL_FACETS(f_id)
      calc_simplex_energy(f_id,ALL_ENERGIES);
    FOR_ALL_EDGES(e_id)
      calc_simplex_edge_energy(e_id,ALL_ENERGIES);
  }
  else if ( web.representation == STRING )
  { vertex_id v_id;
            
    PERF_VISIT(EDGE); PERF_VISIT(VERTEX);
    FOR_ALL_EDGES(e_id)
    { ATTR attr = get_eattr(e_id);
         
      (*calc_edge_energy)(e_id);
      if ( attr & BDRY_ENERGY )
            calc_constr_energy_e(e_id);  /* substitute surface energy */
    }

    /* boundary energy  and square curvature */
    if ( VERTEX_SQ_CURV ) 
          sqcurve_energy_string_init();
    FOR_ALL_VERTICES(v_id)
    { ATTR attr = get_vattr(v_id);
      if ( VERTEX_SQ_CURV ) 
           sqcurve_energy_string(v_id);
      if ( attr & BDRY_ENERGY )
      { if ( attr & CONSTRAINT )
            calc_constr_energy_v(v_id);
      }
    }
  } /* end STRING */

  else /* web.representation == SOAPFILM */
  {  facet_id  f_id;

    if ( !ahead ) { PERF_VISIT(FACET); PERF_VISIT(EDGE); }
    if ( ahead )
      energy_ahead_film();
    else if ( threadflag && !FACETS_SHARE )
    { thread_launch(TH_CALC_FACET_ENERGY,FACET);
      add_products(plain_energy);
    }
    else if ( USE_RUNS )
    { runs_begin(FACET);
      thread_calc_facet_energy();
      runs_finish();
    }
    else if ( mesh_cache_current() )
      MESH_FOR_ALL_FACETS(f_id,(*calc_facet_energy)(f_id,ALL_ENERGIES))
    else
    { FOR_ALL_FACETS(f_id)
       (*calc_facet_energy)(f_id,ALL_ENERGIES);
    }

    if ( ahead ) ;
    else if ( threadflag && !FACETS_SHARE )
    { thread_launch(TH_CALC_EDGE_ENERGY,EDGE);
      add_products(plain_energy);
    }
    else if ( USE_RUNS )
    { runs_begin(EDGE);
      thread_calc_edge_energy();
      runs_finish();
    }
    else if ( mesh_cache_current() )
      MESH_FOR_ALL_EDGES(e_id,film_edge_energy(e_id))
    else
      FOR_ALL_EDGES(e_id)
        film_edge_energy(e_id);
  } /* end SOAPFILM */

  if ( VERTEX_CURV ) 
     sqcurve_energy_end();

  if ( (square_curvature_flag & EVALUATE) && kusner_flag ) 
      kusner_energy();
  if ( (square_curvature_flag & EVALUATE) && conf_edge_curv_flag ) 
      conf_edge_curv_energy();

  if ( sqgauss_flag & EVALUATE ) sqgauss_energy();

  /* Add kludge forces on boundary edges to prevent pulling away */
  /* Could use more exact test to see if worth calling these  */
  if ( (web.modeltype == LINEAR) && (web.convex_flag) )
  {  
    PERF_BEGIN(PERF_GAP);
    if ( web.bdrymax > 0 )
    { PERF_VISIT(EDGE);
      FOR_ALL_EDGES(e_id)
        bdry_spring_energy(e_id);
    }
    if ( web.maxcon > 0 )
    { PERF_VISIT(EDGE);
      gap_energies();
    }
    PERF_END(PERF_GAP);
  }

quantities_only:
  FOR_ALL_BODIES(b_id)
  { REAL fix,vol;

    fix = get_body_fixvol(b_id);
    vol = get_body_volume(b_id);
    if ( web.pressure_flag && (get_battr(b_id) & FIXEDVOL) 
      && !quantities_only_flag )
    {
      if ( !equal_id(b_id,web.outside_body) )
      { add_total_energy(
           -web.pressure*(fix*log(vol/fix)-(vol-fix)));
        if ( valid_id(web.outside_body) )
          add_total_energy(web.pressure*vol);
        set_body_pressure(b_id,web.pressure*fix/vol);     
      }
    }
    else if ( (get_battr(b_id) & PRESSURE) && !quantities_only_flag )
       add_total_energy(-get_body_pressure(b_id)*vol);
  }

  if ( ahead )
  { REAL quants = energy_ahead_quants();  /* may set the total */
    web.total_energy += quants;
  }
  else if ( gen_quant_count )
     web.total_energy += calc_quants(Q_ENERGY);

  if ( quantities_only_flag && !pass_publishes_measure() )
  { int type = (web.representation == STRING) ? EDGE : FACET;
    if ( threadflag ) thread_launch(TH_MEASURE,type);
    else
    { runs_begin(type);
      thread_measure();
      runs_finish();
    }
  }

  /* finalize web.total_area */
  for ( i = 0 ; i < MAXADDENDS ; i++ )
  { web.total_area += web.total_area_addends[i];
    web.total_energy += web.total_energy_addends[i];
  }

  extrap_val[reflevel] = web.total_energy;

} /* end local_calc_energy() */


/****************************************************************
*
*  Function: calc_force()
*
*  Purpose: Calls proper energy gradient calculator.
*
*/

void calc_force()  
{
  #ifdef MPI_EVOLVER
  mpi_calc_force();
  #else
  mesh_cache_ready();
  ef_ready();
  PERF_BEGIN(PERF_FORCE);
  local_calc_force();
  PERF_END(PERF_FORCE);
  #endif
} // end calc_force()

/* Helpers of local_calc_force() */
static void zero_force(vertex_id v_id)
{ REAL *f = get_force(v_id);
  int i;
  for ( i = 0 ; i < SDIM ; i ++ ) f[i] = 0.0;           
  set_vertex_valence(v_id,0);
} /* end zero_force() */

static void gap_force(edge_id e_id)
{ bdry_force(e_id);
  constr_springs(e_id);
} /* end gap_force() */

/****************************************************************
*
*  Function: calc_force()
*
*  Purpose: calculates net force at triangulation vertices due
*           to surface tension and constraints
*
*/

void local_calc_force()  
{
  vertex_id v_id;
  facet_id f_id;
  edge_id e_id;
  int i;

  /* zero out vertex cumulative quantities */
#ifdef MPI_EVOLVER
  MFOR_ALL_VERTICES(v_id) zero_force(v_id);
#else
  vertex_loop(zero_force);
#endif

  if ( min_square_grad_flag ) { square_grad_forces(); return; }
  if ( quantities_only_flag ) goto grad_quantities_only;
 
  if ( square_curvature_flag )
  { if ( globals(square_curvature_param)->value.real == 0.0 )
      square_curvature_flag &= ~EVALUATE;
    else square_curvature_flag |= EVALUATE;
  }

  if ( mean_curv_int_flag )
  { if ( globals(mean_curvature_param)->value.real == 0.0 )
      mean_curv_int_flag &= ~EVALUATE;
    else mean_curv_int_flag |= EVALUATE;
  }

  if ( sqgauss_flag )
  { if ( globals(sqgauss_param)->value.real == 0.0 )
      sqgauss_flag &= ~EVALUATE;
    else sqgauss_flag |= EVALUATE;
  }

  if ( VERTEX_CURV ) 
     sqcurve_energy_init();

  if ( unit_normal_flag )  /* for Dennis DeTurck */
  {  
     FOR_ALL_VERTICES(v_id)
     { REAL *f = get_force(v_id);
       facetedge_id fe = get_vertex_fe(v_id);
       if ( inverted(get_fe_facet(fe)) ) fe = get_next_facet(fe);
       calc_vertex_normal(v_id,fe,f);
       for ( i = 0 ; i < SDIM ; i++ )
          f[i] *= deturck_factor;
     }
     /* continue with other forces */
  }

  /* boundary and constraint forces */
  if ( web.representation == SIMPLEX )
  { PERF_VISIT(EDGE);
    FOR_ALL_EDGES(e_id)
       calc_simplex_edge_force(e_id);
  }
  else if ( web.representation == STRING )
  { if ( VERTEX_SQ_CURV ) 
        sqcurve_energy_string_init();
    PERF_VISIT(VERTEX);
    FOR_ALL_VERTICES(v_id)
    { ATTR attr = get_vattr(v_id);
      if ( attr &  FIXED ) continue;
      if ( VERTEX_SQ_CURV ) 
          sqcurve_force_string(v_id);
      if ( !(attr & BDRY_ENERGY) ) continue;
      if ( attr & CONSTRAINT )
         calc_constr_force_v(v_id);
    }
  }
  else /* SOAPFILM */
  { PERF_VISIT(EDGE);
    if ( FACETS_SHARE )
      FOR_ALL_EDGES(e_id) film_edge_force(e_id);
    else band_loop(EDGE,film_edge_force);
  }

  if ( web.representation == SIMPLEX )
  { PERF_VISIT(FACET);
    FOR_ALL_FACETS(f_id)
      calc_simplex_forces(f_id);
  }
  else if ( web.representation == STRING )
  { /* tension forces */
    /* add each edge's contribution to its endpoints */
    PERF_VISIT(EDGE);
    FOR_ALL_EDGES(e_id)
    { ATTR attr = get_eattr(e_id);
      (*calc_edge_forces)(e_id);
      if ( attr & BDRY_ENERGY )
         calc_constr_force_e(e_id);  /* substitute surface energy */
    }
  }
  else /* get here only for SOAPFILM */
  { /* tension forces */
    /* find each triangle's contribution to forces on its vertices */
    PERF_VISIT(FACET);
    if ( FACETS_SHARE )
      FOR_ALL_FACETS(f_id) (*calc_facet_forces)(f_id);
    else band_loop(FACET,calc_facet_forces);
  }

  if ( VERTEX_CURV ) 
     sqcurve_force_end();

  if ( (square_curvature_flag & EVALUATE) && kusner_flag ) 
     kusner_force();
  if ( (square_curvature_flag & EVALUATE) && conf_edge_curv_flag) 
     conf_edge_curv_force();
  if ( sqgauss_flag & EVALUATE )
     sqgauss_force();

  /* Add kludge forces on boundary edges to prevent pulling away */
  if ( (web.modeltype == LINEAR) & web.convex_flag )
  { PERF_BEGIN(PERF_GAP);
    PERF_VISIT(EDGE);
    band_loop(EDGE,gap_force);
    PERF_END(PERF_GAP);
  }

grad_quantities_only:
  
  /* general quantity forces */
  calc_quant_grads(Q_ENERGY);

  /* derivatives with respect to optimizing parameters */
  if ( optparamcount > 0 )
  {  struct oldcoord csaved;
     csaved.coord = NULL;
     save_coords(&csaved,SAVE_SEPARATE);
     for ( i = 0 ; i < optparamcount ; i++ )
     {  REAL dp;
        REAL emid = web.total_energy;
        REAL eleft,eright;
        struct global *g = globals(optparam[i].pnum);

        dp = g->attr.varstuff.delta;

        /* right difference */
        g->value.real += dp;
        if ( g->attr.varstuff.on_assign_call )
        { struct  global *gg = globals(g->attr.varstuff.on_assign_call);
          eval(&gg->value.proc,NULL,NULLID,NULL);
        }
 
        project_all(0, TEST_MOVE);
        if ( fixed_constraint_flag || web.pressure_flag || web.pressflag )
        { calc_content(Q_FIXED);
           /*volume_restore();*/
           /*calc_pressure();*/
        }
        calc_energy();  /* energy after motion */
        eright = web.total_energy;
        restore_coords(&csaved,SAVE_SEPARATE);  /* also restores opt params */

        /* left difference */
        g->value.real -= dp;
        if ( g->attr.varstuff.on_assign_call )
        { struct  global *gg = globals(g->attr.varstuff.on_assign_call);
          eval(&gg->value.proc,NULL,NULLID,NULL);
        }
        project_all(0, TEST_MOVE);
        if ( fixed_constraint_flag || web.pressure_flag || web.pressflag )
        { calc_content(Q_FIXED);
           /*volume_restore(); */
           /*calc_pressure(); */
        }
        calc_energy();  /* energy after motion */
        eleft = web.total_energy;

        restore_coords(&csaved,SAVE_SEPARATE);  /* also restores opt params */
        web.total_energy = emid; /* restore */

        optparam[i].grad = (eright - eleft)/2/dp;
     }
     unsave_coords(&csaved,SAVE_SEPARATE);
  }

} /* end local_calc_force() */

/*********************************************************************
*  
*  function force_normalization()
*
*  purpose: now have total energy gradient (which is a covector) and
*      need to convert to a velocity vector, which requires
*      multiplication by the inverse of a metric matrix.
*      Default is Euclidean (identity matrix).
*/

void force_normalization()
{
  vertex_id v_id;
  int i,j;
  MAT2D(a,MAXPARAM,MAXCOORD); 

  if ( web.metric_flag && metric_convert_flag )
  { FOR_ALL_VERTICES(v_id)
    { if ( !(get_attr(v_id) & FIXED) )
      metric_form_to_vector(get_coord(v_id),get_force(v_id));
    }
  }

  /* do area normalization */
  if ( web.area_norm_flag && !approx_curve_flag) 
  { FOR_ALL_VERTICES(v_id)
    { REAL area = ((web.representation==STRING)?get_vertex_length_star(v_id):
                                 get_vertex_area_star(v_id))/star_fraction;
      REAL *force = get_force(v_id);
      REAL ff;

      if ( get_vattr(v_id) & FIXED ) continue;
      if ( effective_area_flag && (web.representation == STRING) )
      { /* calculate effective area */
        REAL d;
        int valence = get_vertex_valence(v_id);
        ff = SDIM_dot(force,force);
        if ( ff == 0.0 ) continue;
        d = get_edge_density(get_vertex_edge(v_id));
        ff /= d*d;
        if ( valence == 2 )
        { REAL f2;
          f2 = sqrt(ff)/2;
          area *= sqrt(1 - ff/4)*f2/asin(f2);
        }
        else if ( valence == 1 )
        { if ( !(get_vattr(v_id) & (FIXED|CONSTRAINT|BOUNDARY) ) )
          { edge_id e_id = get_vertex_edge(v_id);
            vertex_id other_v = get_edge_headv(e_id);
            delete_edge(e_id);
            free_element(e_id);
            add_vertex_valence(other_v,-1);
            continue;
          }
          area *= sqrt(1 - ff/4);
        }
        else if ( valence == 0 )
          area = 1.0;  /* disconnected pt; no force anyway */
        else if ( (valence == 3) && !old_area_flag )
        { /* for density 1 edges only */
          edge_id e_id;
          REAL ss[3],f[MAXCOORD],side[3][MAXCOORD];
          REAL ang12,ang13,det,leg[2][MAXCOORD];
          area = 0.0;
          e_id = get_vertex_edge(v_id);
          for ( i = 0 ; i < 3 ; i++ )
          { get_edge_side(e_id,side[i]);
            ss[i] = sqrt(SDIM_dot(side[i],side[i]));
            e_id = get_next_tail_edge(e_id);
          }
          ang12 = acos(SDIM_dot(side[0],side[1])/ss[0]/ss[1]) - 2*M_PI/3;
          ang13 = acos(SDIM_dot(side[0],side[2])/ss[0]/ss[2]) - 2*M_PI/3;
          for ( j = 0 ; j < SDIM ; j++ )
          { leg[0][j] = side[1][j] - side[0][j];
            leg[1][j] = side[0][j] - side[2][j];
          } 
          det = fabs(leg[0][0]*leg[1][1] - leg[0][1]*leg[1][0]);
          if ( det != 0.0 )
          { f[0] = (leg[1][0]*ang12 - leg[0][0]*ang13)/det;
            f[1] = (leg[1][1]*ang12 - leg[0][1]*ang13)/det;
            area = -0.5*(f[0]*force[0]+f[1]*force[1])/ (f[0]*f[0]+f[1]*f[1]);
          } 
          else area = f[0] = f[1] = 0.0;
          for ( i = 0 ; i < 2 ; i++ )
            force[i] = -2*f[i];
          continue;
        }
        else /* triple point at least */
        { edge_id e_id,start_e;
          REAL ss,fs,side[MAXCOORD];
          area = 0.0;
          e_id = start_e = get_vertex_edge(v_id);
          do
          { get_edge_side(e_id,side);
            ss = SDIM_dot(side,side);
            fs = SDIM_dot(force,side);
            ff = SDIM_dot(force,force);
            area += 0.5*sqrt(ff*ss - fs*fs);
            e_id = get_next_tail_edge(e_id);
          }
          while ( !equal_id(e_id,start_e) );
        }
      }
      else if ( effective_area_flag && (web.representation == SOAPFILM) )
      { /* crude correction for triple edges and tetra points */
        if ( get_vattr(v_id) & TRIPLE_PT )
           area /= sqrt(3.);
        else if ( get_vattr(v_id) & TETRA_PT )
           area /= sqrt(6.);
      }
      if ( area == 0.0 )  
      { sprintf(errmsg,"Zero area around vertex %s.\n",ELNAME(v_id));
        kb_error(1453,errmsg,RECOVERABLE);
      }
      for ( i = 0 ; i < SDIM ; i++ )
        force[i] /= area;
    }
  } /* end web.area_norm_flag && !approx_curve_flag */ 

  /* project to parameter space for boundary points */
  FOR_ALL_VERTICES(v_id)
  { int pcount;
    REAL *f = get_force(v_id);
    REAL tmp[MAXCOORD];
    struct boundary *bdry;
    int m;

    if ( get_vattr(v_id) & FIXED ) continue;
    if ( !(get_vattr(v_id) & BOUNDARY) ) continue;
    bdry = get_boundary(v_id);
    pcount = bdry->pcount;
    b_proj(bdry,get_param(v_id),a,PARAMPROJ,v_id);
    matvec_mul(a,f,tmp,pcount,SDIM);
    for ( m = 0 ; m < pcount ; m++ ) f[m] = tmp[m];
    for ( m = pcount ; m < SDIM ; m++ ) f[m] = 0.0;
  }

  return;
} /* end force_normalization() */

/*************************************************************************
*
* function: constraint_excess()
*
* purpose: Total error of the fixed volumes and quantities in units of their
*          tolerances, from the values of the last pass.
*/
REAL constraint_excess(void)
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

/*************************************************************
*
*  Function: calc_content()
*
*  Purpose: wrapper for local_calc_content,  and
*       calculates body volumes diffs
*
*  Return value: total difference from fixed value constraints
*/
REAL calc_content (
   int mode  // Q_FIXED, Q_ENERGY, Q_INFO, etc.
)
{ body_id b_id;
  REAL diff;
  facet_id f_id;

  mesh_cache_ready();
  ef_ready();
  PERF_BEGIN(PERF_CONTENT);
  if ( content_known(mode) )
  { quant_stamp(mode);
    goto have_content;
  }
  PERF_COUNT(PERF_CONTENT_PASSES,1);

  /* starting body volumes */
  FOR_ALL_BODIES(b_id)
  { ATTR attr = get_battr(b_id);
    if ( !everything_quantities_flag || ((attr & FIXEDVOL) && (mode & Q_FIXED))
       || ((attr & PRESSURE) && (mode & (Q_ENERGY|Q_INFO)) )
       || (!(attr & (FIXEDVOL|PRESSURE)) && (mode & Q_INFO)) )
     { set_body_volume(b_id,get_body_volconst(b_id),NOSETSTAMP);
       if ( web.representation == STRING )
       { /* kludge for calculating separate facet areas */
         facet_id start_f = get_body_facet(b_id);
         f_id = start_f;
         if ( valid_id(f_id) )
         { do
           { set_facet_area(f_id,0.0);
             f_id = get_next_body_facet(f_id);
           } while ( !equal_id(f_id,start_f));
         } 
       }
     }
  }

  #ifdef MPI_EVOLVER
  if ( this_task == MASTER_TASK )
	  mpi_calc_content(mode);
  else
  #endif
  local_calc_content(mode);

  if ( web.torus_flag )
  { /* do volume adjust to get continuity with old volume, or fixed volume */
     FOR_ALL_BODIES(b_id)
     { REAL vol = get_body_volume(b_id);
       REAL dvol = 0.0;
       REAL new_vc;
       if ( (get_battr(b_id) & FIXEDVOL) && !web.pressure_flag )
       { REAL ovol = get_body_fixvol(b_id);
         dvol = web.torusv*floor((ovol-vol)/web.torusv+0.5);
         add_body_volume_plain(b_id,dvol);   
         save_body_volume(b_id);
       }
       else if (mode & Q_RENORMALIZE) /* set between 0 and 1 */
       { dvol = -web.torusv*floor(vol/web.torusv);
         add_body_volume_plain(b_id,dvol);
         save_body_volume(b_id);  
       }
       else  /* enforce continuity */
       { REAL ovol = get_body_oldvolume(b_id);
         dvol = web.torusv*floor((ovol-vol)/web.torusv+0.5);
         add_body_volume_plain(b_id,dvol); 
       }
       new_vc = get_body_volconst(b_id)+dvol;
       set_body_volconst(b_id,new_vc);
  
       if ( (web.representation == STRING) && (new_vc != 0.0) )
       { /* apply volconst to most worthy facet */
         facet_id f_id = get_body_facet(b_id);
         facet_id start_f = f_id;
         REAL worst_a = new_vc > 0.0 ? 1e30 : -1e30;
         facet_id best_f = NULLID;
         if ( valid_id(f_id) )
         do
         { REAL a = get_facet_area(f_id);
           if ( inverted(f_id) ) 
             a = -a;
           if ( ((new_vc > 0.0) && (a < worst_a))
              || ((new_vc < 0.0) && (a > worst_a)) )
           { best_f = f_id;
             worst_a = a;
           }
           f_id = get_next_body_facet(f_id);
         } while ( !equal_id(f_id,start_f) );
         if ( valid_id(best_f) )
           add_facet_area(best_f,new_vc);
       }
     }
  }

  if ( mode & Q_RENORMALIZE )
  { /* take care of bodies with declared actual volume */
    FOR_ALL_BODIES(b_id)
      if ( get_battr(b_id) & ACTUALVOL )
      { REAL calcvol = get_body_volume(b_id);
        REAL actual  = get_body_actualvolume(b_id);
        set_body_volume(b_id,actual,SETSTAMP);
        set_body_volconst(b_id,get_body_volconst(b_id)+actual-calcvol); 
        save_body_volume(b_id);
      }
  }

  web.vol_flag = 1;
  content_done(mode);

have_content:
  diff = constraint_excess();

  if ( mode & Q_FIXED )
    fixed_volume_timestamp = global_timestamp;
  if ( mode & Q_INFO )
    info_volume_timestamp = global_timestamp;
  PERF_END(PERF_CONTENT);
  return diff;

} // end calc_content()

/*************************************************************
*
*  Function: local_calc_content()
*
*  Purpose: calculates body volumes  on local piece of surface.
*
*/

void  local_calc_content (
  int mode /* Q_FIXED | Q_INFO | Q_RENORMALIZE */
)
{
  facet_id  f_id;
  facetedge_id fe_id;
  body_id b_id;
  int ahead;  /* whether to add up the energy in the same loops */

  FOR_ALL_BODIES(b_id)
  { /* initialize binary tree add */
    struct body *ptr;
	int k;

	ptr = bptr(b_id);
    for ( k = 0 ; k < MAXADDENDS ; k++ )
       ptr->volume_addends[k] = 0;
  }

  ahead = energy_ahead_begin(mode);
  if ( ahead )
    ahead = energy_ahead_middle(
              gen_quant_count ? calc_quants(mode|Q_ENERGY) : 0.0);
  else if ( gen_quant_count )
     calc_quants(mode);

  if ( quantities_only_flag ) return;
  if ( web.bodycount == 0 ) return;

  if ( web.representation == SIMPLEX )
  { PERF_VISIT(FACET);
    FOR_ALL_FACETS(f_id)
      calc_simplex_volume(f_id);
  }
  else if ( web.representation == STRING ) 
  { vertex_id v_id;

    PERF_VISIT(FACETEDGE); PERF_VISIT(VERTEX);
    FOR_ALL_FACETEDGES(fe_id)
      (*calc_edge_area)(fe_id);

    FOR_ALL_VERTICES(v_id)
    { ATTR attr = get_vattr(v_id);
      if ( !(attr & BDRY_CONTENT) ) continue;
      if ( attr & CONSTRAINT )
         calc_constr_content_v(v_id);
    }
  }

  else if ( web.representation == SOAPFILM ) 
  { if ( web.torus_flag ) torvol();
    else
    { edge_id e_id;

      PERF_VISIT(FACET); PERF_VISIT(EDGE);
      content_ahead = ahead;
      if ( threadflag )
        thread_launch(TH_CALC_FACET_VOLUME,FACET);
      else if ( USE_RUNS )
      { runs_begin(FACET);
        thread_calc_facet_volume();
        runs_finish();
      }
      else if ( ahead )
      { if ( (calc_facet_volume == facet_volume_l) && !web.wulff_flag &&
             (calc_facet_energy == facet_energy_l) && !web.symmetry_flag )
          MESH_FOR_ALL_FACETS(f_id,facet_volume_energy_l(f_id,NULL))
        else
          MESH_FOR_ALL_FACETS(f_id,
        { (*calc_facet_volume)(f_id);
          (*calc_facet_energy)(f_id,ALL_ENERGIES);
        })
      }
      else if ( mesh_cache_current() )
        MESH_FOR_ALL_FACETS(f_id,(*calc_facet_volume)(f_id))
      else
      FOR_ALL_FACETS(f_id)
        (*calc_facet_volume)(f_id);

      if ( threadflag )
      { thread_launch(TH_CALC_EDGE_CON_VOLUME,EDGE);
        if ( ahead )
        { add_products(plain_energy);
          energy_ahead_end();
        }
      }
      else if ( USE_RUNS )
      { runs_begin(EDGE);
        thread_calc_edge_con_volume();
        runs_finish();
        if ( ahead ) energy_ahead_end();
      }
      else if ( ahead )
      { MESH_FOR_ALL_EDGES(e_id,
        { film_edge_content(e_id);
          film_edge_energy(e_id);
        })
        energy_ahead_end();
      }
      else if ( mesh_cache_current() )
        MESH_FOR_ALL_EDGES(e_id,film_edge_content(e_id))
      else
        FOR_ALL_EDGES(e_id)
          film_edge_content(e_id);
    }
  }

  /* finish binary tree accumulation */
  FOR_ALL_BODIES(b_id)
  { REAL sum = 0.0; 
    struct body *ptr = bptr(b_id);
	int k;
    for ( k = 0 ; k < MAXADDENDS ; k++ )
      sum += ptr->volume_addends[k];
    add_body_volume_plain(b_id,sum);
  }

} /* end local_calc_content() */

/******************************************************************
*
* function: thread_calc_facet_volume()
*
* purpose: thread-friendly calculation of classic facet volume, and of the
*          energy if content_ahead is set.
*/

void thread_calc_facet_volume()
{ if ( !content_ahead )
    FOR_ALL_FACET_RUNS((*calc_facet_volume)(*idptr))
  else if ( (calc_facet_volume == facet_volume_l) && !web.wulff_flag &&
            (calc_facet_energy == facet_energy_l) && !web.symmetry_flag )
    FOR_ALL_FACET_RUNS(facet_volume_energy_l(*idptr,run_data->sums))
  else
    FOR_ALL_FACET_RUNS(
    { (*calc_facet_volume)(*idptr);
      (*calc_facet_energy)(*idptr,ALL_ENERGIES);
    })
} // end thread_calc_facet_volume()


/**********************************************************************
*
* function: thread_calc_edge_con_volume()
*
* purpose: thread-friendly calculation of classic edge volume integral, and of
*          the energy if content_ahead is set.
*/

void thread_calc_edge_con_volume()
{ if ( !content_ahead )
    FOR_ALL_EDGE_RUNS(film_edge_content(*idptr))
  else
    FOR_ALL_EDGE_RUNS(
    { film_edge_content(*idptr);
      film_edge_energy(*idptr);
    })
} // end thread_calc_edge_con_volume()

/*************************************************************
*
*  Function: calc_pressure()
*
*  Purpose: calculates body volumes and pressures on faces 
*/

void calc_pressure()  
{
  body_id    b_id;

  if ( !web.pressure_flag ) return;
  calc_content(Q_FIXED);

  /* now compute pressure in each body */
  FOR_ALL_BODIES(b_id)
  { 
    REAL p;
  
    if ( equal_id(b_id,web.outside_body) )
      p = web.pressure;
    else if ( get_battr(b_id) & FIXEDVOL )
    { if ( get_body_volume(b_id) > 0.0 )
        p = web.pressure*get_body_fixvol(b_id)/get_body_volume(b_id);
      else 
      { sprintf(errmsg,"Body %s has volume %f\n",ELNAME(b_id),
                               (DOUBLE)get_body_volume(b_id));
        kb_error(1776,errmsg,WARNING);
        p = 0.0;
      }
    }
    else
    { p = 0.0;
    }

    set_body_pressure(b_id,p);
  }

} /* end calc_pressure() */
