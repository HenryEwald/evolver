/*************************************************************
*  This file is part of the Surface Evolver source code      *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/******************************************************
*
*  File: fixvol.c
*
*  Contents: Routines for projecting force on vertices
*        to perpendicular of all body volume gradients.
*        Does constrained quantities also.
*
*/

#include "include.h"

static  int maxquants;  /* total number of constraints */
REAL *vpressures = NULL; /* so global pressures not messed */
static  int fixcount = 0;  /* number of constrained quantities */
/* for numbering various types of constraints */
static  int gen_quant_start;
static  struct linsys LS;  /* for sparse constraints */

struct fixcount_list { vertex_id v_id; int connum; };
static struct fixcount_list *one_sided_fixcount_list;

/* What a pass over the vertices does with one of them.  One thread goes
   through FOR_ALL_VERTICES; more threads take runs, see thread_fixvol(). */
static void bdry_volgrads(vertex_id);
static void leftside_vertex(vertex_id,struct thread_data *);
static void rightside_vertex(vertex_id,struct thread_data *);
static void lagrange_adjust_vertex(vertex_id);
static void volume_restore_vertex(vertex_id,REAL,int);
static REAL restore_stepsize;  /* for the threads */
static int restore_mode;


/*************************************************************************
*
* Function: calc_volgrads()
*
* purpose: wrapper for local_calc_volgrads()
*
*/
void calc_volgrads(int mode)
{
   if ( itdebug)
    outstring("Calculating volgrads.\n");
 
   
  #ifdef MPI_EVOLVER
   mpi_calc_volgrads(mode);
  #else
   PERF_BEGIN(PERF_VOLFIX);
   local_calc_volgrads(mode);
   PERF_END(PERF_VOLFIX);
  #endif

#ifdef _DEBUGXXX
  if ( itdebug ) /* dump vgrads */
  { vertex_id v_id;
    FOR_ALL_VERTICES(v_id)
    { volgrad  *vgptr;

      vgptr = get_vertex_vgrad(v_id);
      while ( vgptr )
      { printf("v %3s   b %3s  grad %f %f %f\n",ELNAME(v_id),
         ELNAME1(vgptr->bb_id),vgptr->grad[0],vgptr->grad[1],vgptr->grad[2]);
        vgptr = vgptr->chain;
      }
    }
  }
#endif

} // end calc_volgrads()

/*************************************************************************
*
*  Function:  local_calc_volgrads()
*
*  purpose: calculate gradients of constrained volumes and quantities.
*          Leaves them in vgptr... array.
*        
*          Also does variable_parameter constraint gradients.
*/

void local_calc_volgrads(
   int mode /* DO_OPTS or NO_OPTS */
)
{
  body_id bi_id;  /* identifier for body i */
  vertex_id v_id;
  int i,k,n;
  int qfixed = 0;
  struct gen_quant *gq;

  /* for numbering various types of constraints */
  gen_quant_start = web.skel[BODY].max_ord + 1;
 
  /* see if anything needs to be done */
  fixed_constraint_flag = 0;
  if ( !web.pressure_flag && !everything_quantities_flag )
  { FOR_ALL_BODIES(bi_id)
     if ( get_battr(bi_id) & (FIXEDVOL|PRESSURE) ) fixed_constraint_flag = 1;
  }
  for ( k = n = 0 ; n < gen_quant_count ; n++ )
  { gq = GEN_QUANT(n);
    if ( gq->flags & Q_DELETED ) continue;
    if ( gq->flags & (Q_FIXED|Q_CONSERVED) )
    { if ( !valid_id(gq->b_id) || !web.pressure_flag ) 
      { fixed_constraint_flag = 1; qfixed++;
        gq->vol_number = gen_quant_start + k++;
      }
      else 
        if ( web.pressure_flag )
          gq->vol_number = gen_quant_start + k++;
    }
  }
  maxquants = gen_quant_start + k;
  if ( !web.pressure_flag && !fixed_constraint_flag && !one_sided_present )
    return;

  /* allocate space to hold vertex body volume gradients */
  vgrad_init();

  /* calculate body volume gradients at all control points 
      due to free surfaces */
  if ( !quantities_only_flag )
  { if ( web.representation == SIMPLEX ) 
      simplex_grad_l();
    else if ( web.representation == STRING )
      (*string_grad)();
    else /* web.representation == SOAPFILM */
      (*film_grad)();
  }
  calc_quant_grads(Q_FIXED|Q_CONSERVED);

  // calc_one_sided_grads();  /* no, doing one-sided lagranges after others */

  /* calculate optimizing_parameter gradients by finite differences */
  if ( (mode == DO_OPTS) && (optparamcount > 0) )
  {  REAL **convalues; 
     struct oldcoord osaved;

     if ( optparam_congrads ) free_matrix(optparam_congrads);
     optparam_congrads = dmatrix(0,optparamcount,0,maxquants);
     convalues = dmatrix(0,maxquants,0,2);
     osaved.coord = NULL;
     save_coords(&osaved,SAVE_SEPARATE);
     /* save values */
     if ( !web.pressure_flag && !everything_quantities_flag )
     { FOR_ALL_BODIES(bi_id)
        if ( get_battr(bi_id) & FIXEDVOL ) 
          convalues[loc_ordinal(bi_id)][0] = get_body_volume(bi_id);
     }
     for ( k = n = 0 ; n < gen_quant_count ; n++ )
     { gq = GEN_QUANT(n);
       if ( gq->flags & Q_DELETED ) continue;
       if ( gq->flags & Q_FIXED )
         if ( !valid_id(gq->b_id) || !web.pressure_flag ) 
           convalues[gq->vol_number][0] = gq->value;
     }
     for ( i = 0 ; i < optparamcount ; i++ )
     { REAL dp;
       struct global *g = globals(optparam[i].pnum);

       dp = g->attr.varstuff.delta;

       /* right difference */
       g->value.real += dp;
       if ( g->attr.varstuff.on_assign_call )
       { struct  global *gg = globals(g->attr.varstuff.on_assign_call);
         eval(&gg->value.proc,NULL,NULLID,NULL);
       }
       project_all(0, TEST_MOVE);
       calc_content(Q_FIXED);
       /* save values */
       if (!web.pressure_flag &&  !everything_quantities_flag )
       { FOR_ALL_BODIES(bi_id)
           if ( get_battr(bi_id) & FIXEDVOL ) 
             convalues[loc_ordinal(bi_id)][1] = get_body_volume(bi_id);
       }
       for ( k = n = 0 ; n < gen_quant_count ; n++ )
       { gq = GEN_QUANT(n);
         if ( gq->flags & Q_DELETED ) continue;
         if ( gq->flags & Q_FIXED )
           if ( !valid_id(gq->b_id) || !web.pressure_flag )
             convalues[gq->vol_number][1] = gq->value;
       }
       restore_coords(&osaved,SAVE_SEPARATE);  /* also fixes opt params */

      /* left difference */
       g->value.real -= dp;
       if ( g->attr.varstuff.on_assign_call )
       { struct  global *gg = globals(g->attr.varstuff.on_assign_call);
         eval(&gg->value.proc,NULL,NULLID,NULL);
       }
       project_all(0, TEST_MOVE);
       if ( fixed_constraint_flag || web.pressure_flag || web.pressflag )
         calc_content(Q_FIXED);
       /* save values */
       if (!web.pressure_flag &&  !everything_quantities_flag )
       { FOR_ALL_BODIES(bi_id)
           if ( get_battr(bi_id) & FIXEDVOL ) 
             convalues[loc_ordinal(bi_id)][2] = get_body_volume(bi_id);
       }
       for ( k = n = 0 ; n < gen_quant_count ; n++ )
       { gq = GEN_QUANT(n);
         if ( gq->flags & Q_DELETED ) continue;
         if ( gq->flags & Q_FIXED )
          if ( !valid_id(gq->b_id) || !web.pressure_flag )
            convalues[gq->vol_number][2] = gq->value;
       }
       restore_coords(&osaved,SAVE_SEPARATE);  /* also fixes opt params */
   
       /* calculate gradients */
       if (!web.pressure_flag &&  !everything_quantities_flag )
       { FOR_ALL_BODIES(bi_id)
           if ( get_battr(bi_id) & FIXEDVOL ) 
             optparam_congrads[i][loc_ordinal(bi_id)] =
               (convalues[loc_ordinal(bi_id)][1] -
                  convalues[loc_ordinal(bi_id)][2])/2/dp;
       }
       for ( k = n = 0 ; n < gen_quant_count ; n++ )
       { gq = GEN_QUANT(n);
         if ( gq->flags & Q_DELETED ) continue;
         if ( gq->flags & Q_FIXED )
          if ( !valid_id(gq->b_id) || !web.pressure_flag )
          { optparam_congrads[i][gq->vol_number] =
             (convalues[gq->vol_number][1]-convalues[gq->vol_number][2])/2/dp;
          }
       }
      }
      /* restore values */
      if (!web.pressure_flag &&  !everything_quantities_flag )
      { FOR_ALL_BODIES(bi_id)
          if ( get_battr(bi_id) & FIXEDVOL ) 
           set_body_volume(bi_id, convalues[loc_ordinal(bi_id)][0],SETSTAMP);
      }
      for ( k = n = 0 ; n < gen_quant_count ; n++ )
      { gq = GEN_QUANT(n);
        if ( gq->flags & Q_DELETED ) continue;
        if ( gq->flags & Q_FIXED )
          if ( !valid_id(gq->b_id) || !web.pressure_flag )
            gq->value = convalues[gq->vol_number][2];
      }
      free_matrix(convalues);
      unsave_coords(&osaved,SAVE_SEPARATE);
  } /* end optimizing parameters */

  /* add on gradients due to constraint integrals */
  if ( !quantities_only_flag )
  { if ( web.representation == STRING )
     { 
       string_constr_grad();
       film_constr_grad();  /* for quantities */
     }
     else /* web.representation == SOAPFILM */
     { 
       film_constr_grad();
     }
  } 
  /* project to parameter space for boundary points */
  if ( web.bdrymax > 0 ) vertex_loop(bdry_volgrads);

} /* end local_calc_volgrads() */

/*************************************************************************
*
*  Function:  bdry_volgrads()
*
*  purpose: project the constraint gradients of a vertex to the parameter
*           space of its boundary.
*/

static void bdry_volgrads(vertex_id v_id)
{ struct boundary *bdry;
  volgrad *vgptri;
  int pcount;
  MAT2D(a,MAXCOORD,MAXCOORD);

  if ( get_vattr(v_id) & FIXED ) return;
  if ( !(get_vattr(v_id) & BOUNDARY) ) return;
  bdry = get_boundary(v_id);
  pcount = bdry->pcount;
  b_proj(bdry,get_param(v_id),a,PARAMPROJ,v_id);

  for ( vgptri = get_vertex_vgrad(v_id) ; vgptri ; vgptri = vgptri->chain )
  { REAL tmp[MAXCOORD];
    int m;
    matvec_mul(a,vgptri->grad,tmp,pcount,SDIM);
    for ( m = 0 ; m < pcount ; m++ ) vgptri->grad[m] = tmp[m];
    for ( m = pcount ; m < SDIM ; m++ )
      vgptri->grad[m] = 0.0;
  }
} /* end bdry_volgrads() */


/*************************************************************************
*
* function: calc_one_sided_grads()
*
* purpose: calculate one-sided constraint gradients for vertices
*          hitting constraints, so can calculate Lagrange multipliers
*          so can see if they want to leave constraint.
*/

void calc_one_sided_grads()
{ vertex_id v_id;
  int list_alloc = 2*web.skel[VERTEX].count;
  int list_spot = 0;

  if ( itdebug ) 
    outstring("calc_one_sided_grads() - adding onesided constraints to constraint matrix\n");

  one_sided_fixcount_list = (struct fixcount_list *)
     temp_calloc(list_alloc,sizeof(struct fixcount_list));

  FOR_ALL_VERTICES(v_id)
  { conmap_t *conmap;
    int j;
    if ( get_vattr(v_id) & FIXED )
       continue;
    conmap = get_v_constraint_map(v_id);
    for ( j = 1 ; j <= (int)conmap[0] ; j++ )
    { struct constraint *thiscon;
      thiscon = get_constraint(conmap[j]);
      if ( (thiscon->attr & (NONNEGATIVE|NONPOSITIVE)) && 
         (conmap[j] & CON_HIT_BIT) )
      { /* need this one */
        REAL fval;
        REAL *x = get_coord(v_id);
        volgrad *vgptr;

        if ( list_spot >= list_alloc )
        { list_alloc *= 2;
          one_sided_fixcount_list = (struct fixcount_list *)
             realloc((char*)one_sided_fixcount_list,
                list_alloc*sizeof(struct fixcount_list));
        }

        one_sided_fixcount_list[list_spot].v_id = v_id;
        one_sided_fixcount_list[list_spot].connum = conmap[j] & CONMASK;
        list_spot++; 
        
        vgptr = get_bv_new_vgrad(fixcount,v_id); 
        vgptr->qnum = conmap[j] & CONMASK;
        vgptr->bb_id = v_id;
        vgptr->fixnum = fixcount;
        eval_constr(thiscon,x,v_id,v_id,&fval,vgptr->grad);
        
        fixcount++;
      }
    } /* end j loop */
  } /* end all vertices */

  /* free extra space */
  one_sided_fixcount_list = (struct fixcount_list *)
     temp_realloc((char*)one_sided_fixcount_list,
        list_spot*sizeof(struct fixcount_list));


  maxquants = fixcount;

} /* end calc_one_sided_grads() */

/* Add forces due to dynamic pressure */
static void dynamic_pressure_force(vertex_id v_id)
{ REAL *f;
  volgrad *vgptr;
  int k;

  if ( get_vattr(v_id) & FIXED ) return;
  f = get_force(v_id);
  for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    if ( valid_id(vgptr->bb_id) && (get_battr(vgptr->bb_id) & FIXEDVOL) ) 
    { REAL p = get_body_pressure(vgptr->bb_id);
      for ( k = 0 ; k < SDIM ; k++ )
        f[k] += (p - web.pressure)*vgptr->grad[k];
    }
} /* end dynamic_pressure_force() */

/* Add forces due to prescribed pressure */
static void prescribed_pressure_force(vertex_id v_id)
{ REAL *f;
  volgrad *vgptr;
  int k;

  if ( get_vattr(v_id) & FIXED ) return;
  f = get_force(v_id);
  for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    if ( valid_id(vgptr->bb_id) && (get_battr(vgptr->bb_id) & PRESSURE) )
      for ( k = 0 ; k < SDIM ; k++ )
        f[k] += get_body_pressure(vgptr->bb_id)*vgptr->grad[k];
} /* end prescribed_pressure_force() */

/**********************************************************************
*
* function: pressure_forces()
*
* purpose: add forces due to dynamic pressure
*/

void pressure_forces()
{ body_id b_id;
  int to_do = 0;

  if ( everything_quantities_flag ) return; 

  if ( itdebug ) 
      outstring("pressure_forces(): adding forces due to prescribed pressure.\n");

  if ( web.pressure_flag )
  {
    vertex_loop(dynamic_pressure_force);
    return;
  }

  /* add prescribed pressure forces */
  /* first, see if there are any */
  FOR_ALL_BODIES(b_id)
     if ( get_battr(b_id) & PRESSURE ) to_do = 1;
  
  if ( to_do == 0 ) return;

  vertex_loop(prescribed_pressure_force);
} /* end pressure_forces() */

/************************************************************************
*
* function: one_sided_adjust()
*
* purpose: see which vertices need to have velocity and vgrads
*         restricted by one-sided constraints. Uses old
*         Lagrange multipliers to calculate force, then sees
*         which constraints violated, and projects tangent
*         to violated constraints and regular constraints.
*/

void one_sided_adjust(
  int mode /* CALC_FORCE and/or CALC_VOLGRADS */
)
{ vertex_id v_id;
  int i,j,k;
  REAL vel[MAXCOORD];
  int flag;

  /* see if we need to do anything */
  if ( !fixed_constraint_flag ) return;
  for ( i = 0, flag = 0 ; i < web.maxcon ; i++ )
    { struct constraint *con = get_constraint(i);
      if ( con->attr & (NONNEGATIVE|NONPOSITIVE) )
        { flag = 1;  break; }
    }
  if ( flag == 0 ) return;
  
  if ( itdebug ) 
      outstring("one_sided_adjust(): see which grads violate 1-sided constraints \n");

  if ( !pressure_set_flag ) calc_lagrange(); /* for first time only */

  FOR_ALL_VERTICES(v_id)
  {
    volgrad *vgptr;
    int ord = loc_ordinal(v_id);
    REAL *f;
    conmap_t * conmap = get_v_constraint_map(v_id);
    int oncount = 0;
    struct constraint *con[MAXCONHIT];
    REAL *x;
    REAL perp[MAXCOORD];
    REAL fval;
    REAL grad[MAXCOORD];
    REAL fp;

    if ( get_vattr(v_id) & FIXED ) continue;
    if ( !(get_vattr(v_id) & CONSTRAINT) ) continue;
    x = get_coord(v_id);

    f = get_velocity(v_id);
    for ( i = 0 ; i < SDIM ; i++ ) vel[i] = f[i];
    for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    { REAL p; /* Lagrange multiplier */
      if ( valid_id(vgptr->bb_id) )
      p = get_body_pressure(vgptr->bb_id);
      else  /* for quantities */
      p = GEN_QUANT(vgptr->qnum)->pressure;
      for ( k = 0 ; k < SDIM ; k++ )
        vel[k] += p*vgptr->velocity[k];
      /* Note: positive signs since pressure is negative of Lagrange multiplier */
    }

    for ( j = 1,oncount = 0 ; j <= (int)conmap[0] ; j++ )
    {
      if ( conmap[j] & CON_HIT_BIT )
      { struct constraint *cc = get_constraint(conmap[j]);
        if ( cc->attr & (NONNEGATIVE | NONPOSITIVE) )
        { /* check for violation */
          eval_constr(cc,x,v_id,v_id,&fval,grad);
          fp = SDIM_dot(vel,grad);
          if ( (cc->attr & NONNEGATIVE) && (fp < 0.0) )
            con[oncount++] = cc;
          else if ( (cc->attr & NONPOSITIVE) && (fp > 0.0) )
            con[oncount++] = cc;
          if ( oncount > web.sdim )
          { sprintf(errmsg,"Vertex %s hits more constraints than dimension of space.\n",
              ELNAME(v_id));
            kb_error(5888,errmsg,RECOVERABLE);
          }
        }
      }
    }
    if ( mode & CALC_VOLGRADS )
    for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    { constr_proj(TANGPROJ,oncount,con,x,vgptr->velocity,perp,NULL,NO_DETECT,v_id);
      for ( j = 0 ; j < SDIM ; j++ )
          vgptr->velocity[j] -= perp[j]; 
    }
    if ( mode & CALC_FORCE )
    { constr_proj(TANGPROJ,oncount,con,x,f,perp,NULL,NO_DETECT,v_id);
      for ( j = 0 ; j < SDIM ; j++ )
          f[j] -= perp[j]; 
    }
  }
}  /* one_sided_adjust() */

/***************************************************************************
*
*  function: find_fixed()
*
*  purpose: find which bodies and quantities are fixed and assign them
*           their fixnum.  Sets file static variable fixcount, and returns
*           fixcount.
*/

int find_fixed()
{ int i,k;
  struct gen_quant *q;
  int redundant_bi = -1; /* for torus_filled */
  body_id b_id;

  if ( itdebug ) 
      outstring("find_fixed(): count fixed bodies and constraints\n");

  /* figure out which quantities are fixed */
  fixcount = 0;
  if ( !everything_quantities_flag )
  { MFOR_ALL_BODIES(b_id)
      { if ( get_battr(b_id) & (FIXEDVOL/*|PRESSURE*/) ) 
        { if ( web.full_flag && (redundant_bi < 0) )
          { set_body_fixnum(b_id,-1);
            redundant_bi = 1;
          }
          else
          { set_body_fixnum(b_id,fixcount);
            fixcount++;
          }
        } 
        else set_body_fixnum(b_id,-1);
      }
  }

   for ( i = 0,k=0 ; i < gen_quant_count ; i++ )
   { q = GEN_QUANT(i);
     if ( q->flags & Q_DELETED ) continue;
     if ( q->flags & (Q_FIXED|Q_CONSERVED) )
      { if ( web.full_flag && valid_id(q->b_id) && redundant_bi < 0 )
        { q->fixnum = -1; 
          redundant_bi = 1;
        }
        else
        { q->fixnum = fixcount++;
          k++;
        }
      }
      else q->fixnum = -1;
   }
  gen_quant_start = web.skel[BODY].max_ord + 1;
  maxquants = gen_quant_start + k;
  fixed_constraint_flag = fixcount;
  return fixcount;

} // find_fixed()

/**************************************************************************
*
* function: calc_leftside()
*
* purpose: set up DV^T DV
*/
static int degfree; /* for check there is sufficient degrees of freedom */
static int calc_leftside_hash_count; /* for estimating need */

void calc_leftside()
{ int i,j,k;
  int bi,bj;

  PERF_BEGIN(PERF_VOLFIX);
  if ( itdebug ) 
      outstring("calc_leftside(): for finding Lagrange multipliers\n");

  degfree = 0;

  /* set up matrices for DV^T DV */
  if ( sparse_constraints_flag )
  { memset(&LS,0,sizeof(LS));
    sp_hash_init(&LS,calc_leftside_hash_count);
  }
  else
  {
    rleftside = dmatrix(0,fixcount,0,fixcount);
  }

  #ifdef MPI_EVOLVER
  if ( sparse_constraints_flag ) 
    kb_error(3381,"Cannot do sparse constraints yet in MPI.\n",RECOVERABLE);
  mpi_calc_leftside(fixcount);
  #else
  local_calc_leftside();
  #endif

  /* variable_parameter contributions */
  if ( optparamcount )
  for ( i = 0 ; i < gen_quant_count ; i++ )
  { struct gen_quant *q = GEN_QUANT(i);
    int fixi = q->fixnum;
    int voli = q->vol_number;
    if ( q->flags & Q_DELETED ) continue;
    if ( fixi < 0 ) continue;
    for ( j = 0 ; j < gen_quant_count ; j++ )
    { struct gen_quant *qj = GEN_QUANT(j);
      int fixj = qj->fixnum;
      int volj = qj->vol_number;
      if ( qj->flags & Q_DELETED ) continue;
      if ( fixj < 0 ) continue;
      for ( k = 0 ; k < optparamcount ; k++ )
      { REAL tmp = optparam_congrads[k][voli]
            *globals(optparam[k].pnum)->attr.varstuff.pscale*optparam_congrads[k][volj];
        if ( sparse_constraints_flag )
        {  if ( fixi < fixj ) 
             sp_hash_search(&LS,fixi,fixj,tmp);
           else if ( fixi == fixj )
           { sp_hash_search(&LS,fixi,fixi,tmp); }
        }
        else rleftside[fixi][fixj] += tmp;
      }
    }
  }
  degfree += optparamcount;
  
  #ifndef MPI_EVOLVER
  if ( degfree < fixcount ) 
  { sprintf(errmsg,
       "Degrees of freedom, %d, is less than number of constraints, %d\n",
       degfree,fixcount);
    if ( degfree == 0 )
      strcat(errmsg,"Perhaps constraint is not applied to any elements?\n");
    kb_error(3004,errmsg,RECOVERABLE);
  }
  #endif
  
  /* solve for coefficients */
  if ( sparse_constraints_flag )
  { REAL old_hessian_epsilon = hessian_epsilon;
    calc_leftside_hash_count = sp_hash_end(&LS,fixcount,fixcount,A_OFF);
    LS.N = fixcount; 
    hessian_epsilon = 0.0;
    if ( ysmp_flag == MKL_FACTORING )
      mkl_factor(&LS,MKL_POS_DEF);
    else
      ysmp_factor(&LS,MKL_POS_DEF);  /* since mindeg uses vertex info at the moment */
    hessian_epsilon = old_hessian_epsilon;
  }
  else
  { for ( k = 0 ; k < fixcount ; k++ )
      if ( rleftside[k][k] == 0.0 ) 
        rleftside[k][k] = 1.0; /* for invertibility */
    LD_factor(rleftside,fixcount);   
  }
  PERF_END(PERF_VOLFIX);

} /* end calc_leftside() */

/*************************************************************************
*
* function: local_calc_leftside()
*
* purpose: Do local dot products of constraint gradients
*/

/* With few constraints the sums are kept here first, since each number in the
   sparse matrix takes a search. */
#define LEFT_SUMS 32
static REAL left_sums[LEFT_SUMS][LEFT_SUMS];   /* column not below row */
static char left_used[LEFT_SUMS][LEFT_SUMS];

static REAL *left_place(int bi, int bj)
{ int row = (bi < bj) ? bi : bj;
  int col = (bi < bj) ? bj : bi;
  left_used[row][col] = 1;
  return &left_sums[row][col];
}

static void add_leftside(int bi, int bj, REAL value)
{ if ( bi == bj ) degfree++;
  if ( sparse_constraints_flag && (fixcount <= LEFT_SUMS) )
    *left_place(bi,bj) += value;
  else if ( sparse_constraints_flag )
  { if ( bi < bj ) sp_hash_search(&LS,bi,bj,value);
    else sp_hash_search(&LS,bj,bi,value);
  }
  else
  { rleftside[bi][bj] += value;
    if ( bi != bj ) rleftside[bj][bi] += value;
  }
} // end add_leftside()

void local_calc_leftside()
{ vertex_id v_id;
  int i,j;

  /* generate  DV^T DV */
  memset((char*)left_sums,0,sizeof(left_sums));
  memset(left_used,0,sizeof(left_used));
  if ( threadflag )
  { thread_launch(TH_LEFTSIDE,VERTEX);
    if ( sparse_constraints_flag && (fixcount <= LEFT_SUMS) )
      degfree += sum_products(left_place);
    else add_products(add_leftside);
  }
  else
    FOR_ALL_VERTICES(v_id) leftside_vertex(v_id,NULL);

  if ( sparse_constraints_flag && (fixcount <= LEFT_SUMS) )
    for ( i = 0 ; i < fixcount ; i++ )
      for ( j = i ; j < fixcount ; j++ )
        if ( left_used[i][j] ) sp_hash_search(&LS,i,j,left_sums[i][j]);
} // end local_calc_leftside()

/*************************************************************************
*
* function: leftside_vertex()
*
* purpose: Dot products of the constraint gradients at a vertex.  A worker
*          thread keeps them for add_products().
*/

static void leftside_vertex(vertex_id v_id, struct thread_data *data)
{ volgrad *vgptri,*vgptrj;
  int bi,bj;
  REAL tmp;

  if ( get_vattr(v_id) & FIXED ) return;

  for ( vgptri = get_vertex_vgrad(v_id); vgptri ; vgptri = vgptri->chain )
  { bi = vgptri->fixnum;
    if ( (bi < 0) || (bi >= fixcount) ) continue;
    tmp = SDIM_dot(vgptri->velocity,vgptri->grad);
    if ( data ) save_product(data,bi,bi,tmp);
    else add_leftside(bi,bi,tmp);
    for ( vgptrj = vgptri->chain ; vgptrj ; vgptrj = vgptrj->chain )
    { bj = vgptrj->fixnum;
      if ( (bj < 0) || (bj >= fixcount) ) continue;
      tmp = SDIM_dot(vgptri->grad,vgptrj->velocity);
      if ( data ) save_product(data,bi,bj,tmp);
      else add_leftside(bi,bj,tmp);
    }
  }
} // end leftside_vertex()

/************************************************************************
*
* function: calc_lagrange()
*
* purpose: calculate Lagrange multipliers
*
*/

void calc_lagrange()
{ int i,k;
  body_id b_id;
  struct gen_quant *gq;

  if ( fixcount == 0 ) return;
  PERF_BEGIN(PERF_VOLFIX);

  if ( itdebug ) 
    outstring("calc_lagrange(): find Lagrange multipliers\n");

  calc_leftside();  /* set up rleftside in factored form */

  rightside = (REAL*)temp_calloc(maxquants,sizeof(REAL));
  vpressures = (REAL*)temp_calloc(maxquants,sizeof(REAL));

  #ifdef MPI_EVOLVER
  mpi_calc_rightside(maxquants);
  #else
  local_calc_rightside();
  #endif

  /* optimizing_parameter contributions */
  if ( optparamcount )
  for ( i = 0 ; i < gen_quant_count ; i++ )
  { struct gen_quant *q = GEN_QUANT(i);
    int fixi = q->fixnum;
    int voli = q->vol_number;
    if ( q->flags & Q_DELETED ) continue;
    if ( fixi < 0 ) continue;
    for ( k = 0 ; k < optparamcount ; k++ )
      rightside[fixi] -= optparam_congrads[k][voli]*optparam[k].velocity;
      /* negative since using grad, not force */ 
  }

  /* solve for coefficients */
  if ( sparse_constraints_flag )
  { if ( ysmp_flag == MKL_FACTORING )
      mkl_solve(&LS,rightside,vpressures,MKL_POS_DEF);
    else
      ysmp_solve(&LS,rightside,vpressures,MKL_POS_DEF);
    free_system(&LS);
  }
  else  
    LD_solve(rleftside,rightside,vpressures,fixcount);

  /* check for singular matrix */
  for ( i = 0 ; i < fixcount ; i++ )
  { if ( !is_finite(vpressures[i]) )
    {
      sprintf(errmsg,"Constraint adjustment matrix singular. \nMore constraints than degrees of freedom?\nConstraints with no elements?");
      kb_error(3005,errmsg,RECOVERABLE);
    }
  } 

  

  /* install pressures into body structures */
  if ( !web.pressure_flag )
  { MFOR_ALL_BODIES(b_id)
    { if ( get_battr(b_id) & FIXEDVOL )
      { 
        if ( everything_quantities_flag )
        { int fixi;
          gq = GEN_QUANT(get_body_volquant(b_id));
          fixi = gq->fixnum;
          set_body_pressure(b_id,(fixi<0)?0.0 : -vpressures[fixi]);
        }
        else
        { int fixi = get_body_fixnum(b_id);
          set_body_pressure(b_id,(fixi<0)?0.0:-vpressures[fixi]);
        }
      }
    }
  }
    for ( k = 0 ; k < gen_quant_count ; k++ )
    { gq = GEN_QUANT(k);
      if ( gq->flags & Q_DELETED ) continue;
      if ( gq->flags & (Q_FIXED|Q_CONSERVED) )
        if ( !valid_id(gq->b_id) || !web.pressure_flag )
          gq->pressure = -vpressures[gq->fixnum];
    }

  PERF_END(PERF_VOLFIX);

} /* end calc_lagrange() */

/**************************************************************************
*
* function: local_calc_rightside()
*
* purpose: local part of calculation of Lagrange multiplier right side.
*/
static REAL *right_place(int bi, int unused)
{ return rightside + bi;
}

static void add_rightside(int bi, int unused, REAL value)
{ rightside[bi] += value;
}

void local_calc_rightside()
{ vertex_id v_id;

  if ( itdebug ) 
    outstring("calc_rightside(): for finding Lagrange multipliers\n");
  /* generate right side of matrix equation */
  if ( threadflag )
  { thread_launch(TH_RIGHTSIDE,VERTEX);
    sum_products(right_place);
  }
  else
    FOR_ALL_VERTICES(v_id) rightside_vertex(v_id,NULL);
} // local_calc_rightside()

/*************************************************************************
*
* function: rightside_vertex()
*
* purpose: Dot products of the constraint gradients and the velocity of a
*          vertex.  A worker thread keeps them for add_products().
*/

static void rightside_vertex(vertex_id v_id, struct thread_data *data)
{ volgrad *vgptri;
  REAL *f;

  if ( get_vattr(v_id) & FIXED ) return;
  f = get_velocity(v_id);

  for ( vgptri = get_vertex_vgrad(v_id); vgptri ; vgptri = vgptri->chain )
  { int bi = vgptri->fixnum;
    REAL tmp;
    if ( (bi < 0) || (bi >= fixcount) ) continue;
    if ( valid_id(vgptri->bb_id) && !web.pressure_flag && !everything_quantities_flag )
    { if ( (id_type(vgptri->bb_id) == BODY)
             && !(get_battr(vgptri->bb_id)&FIXEDVOL) )
        continue;
    }
    tmp = SDIM_dot(f,vgptri->grad);
    if ( data ) save_product(data,bi,0,tmp);
    else add_rightside(bi,0,tmp);
  }
} // end rightside_vertex()

/*************************************************************************
*
* function: lagrange_adjust()
*
* purpose: wrapper for local_lagrange_adjust()
*/
void lagrange_adjust()
{ int i,k;

  if ( !fixed_constraint_flag ) return;
  PERF_BEGIN(PERF_VOLFIX);

  if ( itdebug ) 
    outstring("lagrange_adjust(): subtract multiples of volume gradients from force\n");

  #ifdef MPI_EVOLVER
  mpi_lagrange_adjust(maxquants);
  #else
  local_lagrange_adjust();
  #endif

  /* optimizing parameter adjust */
  if ( optparamcount )
    for ( i = 0 ; i < optparamcount ; i++ )
      for ( k = 0 ; k < gen_quant_count ; k++ )
      { struct gen_quant *q = GEN_QUANT(k);
        int fixi = q->fixnum;
        int volk = q->vol_number;
        if ( q->flags & Q_DELETED ) continue;
        if ( fixi >= 0 )
          optparam[i].velocity += vpressures[fixi]*
              globals(optparam[i].pnum)->attr.varstuff.pscale*
                 optparam_congrads[i][volk];
      }
  PERF_END(PERF_VOLFIX);

} /* end lagrange_adjust() */

/*********************************************************************
*
* function: local_lagrange_adjust()
*
* purpose: adjust forces by Lagrange multipliers of constraint grads.
*
*/

void local_lagrange_adjust()
{
  one_sided_lagrange_attr = find_attribute(VERTEX,ONE_SIDED_LAGRANGE_ATTR_NAME);
  vertex_loop(lagrange_adjust_vertex);
} /* end local_lagrange_adjust() */

static void lagrange_adjust_vertex(vertex_id v_id)
{ volgrad *vgptr;
  REAL *f;
  int bi; /* row number for constraint */
  int k;

  /* clear one_sided_lagrange */
  if ( one_sided_lagrange_attr >= 0 )
  { int osl_size = EXTRAS(VERTEX)[one_sided_lagrange_attr].array_spec.datacount;
    REAL *v = (REAL*)get_extra(v_id,one_sided_lagrange_attr);
    for ( k = 0 ; k < osl_size ; k++ )
      v[k] = 0.0;
  }

  /* subtract multiples of volume gradients from force */
  if ( get_vattr(v_id) & FIXED ) return;
  f = get_velocity(v_id);
  for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
  { bi = vgptr->fixnum;
    if ( (bi < 0) || (bi >= fixcount) ) 
      continue;  /* bi = -1 for killed one-sided constraints */

    for ( k = 0 ; k < SDIM ; k++ )
      f[k] -= vpressures[bi]*vgptr->velocity[k];
  }

  if ( one_sided_present )
    one_sided_lagrange_adjust(v_id);
} /* end lagrange_adjust_vertex() */
        
/******************************************************************
* 
* function: one_sided_lagrange_adjust()
*
* purpose; Find Lagrange multipliers for one-sided constraints
*          for a vertex.  Called from lagrange_adjust_vertex().
*
* return value; 1 if vertex loosened from a one-sided constraint.
*/
int one_sided_lagrange_adjust(vertex_id v_id)
{
    REAL *raw_velocity = VREAL(v_id,raw_velocity_attr);
    volgrad *vgptr;
    int bi; /* row number for constraint */

     conmap_t * conmap = get_v_constraint_map(v_id);
     int oncount = 0;
     int one_sided_count = 0;
     struct constraint *con[MAXCONHIT];
     int conlist[MAXCONHIT];
     MAT2D(grads,MAXCOORD,MAXCOORD);
     MAT2D(ss,MAXCOORD,MAXCOORD);
     REAL lagmul[MAXCOORD];
     REAL *coord;
     int i,j,k,n;
     REAL value;
     int loosened = 0;

     for ( j = 1 ; j <= (int)conmap[0] ; j++ )
     {
       if ( conmap[j] & CON_HIT_BIT )
       { 
         if ( oncount >= web.sdim )
         { sprintf(errmsg,"Vertex %s hits more constraints than dimension of space.\n",
             ELNAME(v_id));
           kb_error(5889,errmsg,RECOVERABLE);
         }
         conlist[oncount] = conmap[j] & CONMASK;
         con[oncount] = get_constraint(conmap[j]);
         if ( con[oncount]->attr & (NONNEGATIVE|NONPOSITIVE) )
           one_sided_count++;
         oncount++;
       }
     }
    
     if ( one_sided_count == 0 ) 
       return 0; /* nothing to do here */

    /* adjust raw velocity for global constraints */
    for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    { bi = vgptr->fixnum;
      if ( (bi < 0) || (bi >= fixcount) ) 
          continue;  /* bi = -1 for killed one-sided constraints */

       for ( k = 0 ; k < SDIM ; k++ )
         raw_velocity[k] -= vpressures[bi]*vgptr->raw_velocity[k];
    }

    /* get local constraint gradients */
    coord = get_coord(v_id);
    for ( i = 0 ; i < oncount ; i++ )
      eval_constr(con[i],coord,v_id,v_id,&value,grads[i]);
    matvec_mul(grads,raw_velocity,lagmul,oncount,SDIM);
    mat_mul_tr(grads,grads,ss,oncount,SDIM,oncount);
    mat_approx_solve(ss,oncount,lagmul);

    /* now inspect lagrange multipliers */
     for ( n = 0 ; n < oncount ;  )
     {
         if ( one_sided_lagrange_attr >= 0 )
         { REAL *v = (REAL*)get_extra(v_id,one_sided_lagrange_attr);
           struct extra *ex = EXTRAS(VERTEX)+one_sided_lagrange_attr;
           int osl_size = ex->array_spec.datacount;
           for ( i = 0 ; i < osl_size ; i++ )
             if ( v[i] == 0.0 )  
             { v[i] = lagmul[n];    /* sign so acts like pressure */  
               break;
             }
         }

         if ( ((con[n]->attr & NONPOSITIVE) && ( lagmul[n] < 0.0 )) ||
              ((con[n]->attr & NONNEGATIVE) && ( lagmul[n] > 0.0 )) )         
           { /* loosen */
             unset_v_constraint_status(v_id,conlist[n]);
             oncount--; /* replace with last in list */
             conlist[n] = conlist[oncount];
             con[n] = con[oncount];
             lagmul[n] = lagmul[oncount];
             loosened++;
             continue; /* don't increment n */
           }
 
         n++;
     }

     if ( loosened )
     { /* recalculate projected velocity */
       REAL perp[MAXCOORD];
       REAL *velocity = get_velocity(v_id);
       constr_proj(TANGPROJ,oncount,con,coord,raw_velocity,perp,NULL,NO_DETECT,v_id);
       for ( j = 0 ; j < SDIM ; j++ )
          velocity[j] = raw_velocity[j] - perp[j]; 
     }

  return loosened;

} // end one_sided_lagrange_adjust()
 
/*******************************************************************
*
* function: volume_restore()
*
* purpose: adjust surface to global constraints.
*         Assumes quantities and gradients already calculated.
*
*/

void volume_restore (
  REAL stepsize, /* multiplier for motion; usually 1 */
  int mode       /* TEST_MOVE or ACTUAL_MOVE */
)
{ body_id bi_id;
  struct gen_quant *gq;
  int i,k;
  int fixi;

  if ( itdebug ) 
    outstring("volume_restore()\n");

  if ( !fixed_constraint_flag ) return;
  PERF_BEGIN(PERF_VOLFIX);

  vol_deficit = (REAL*)temp_calloc(maxquants,sizeof(REAL));
  vol_restore = (REAL*)temp_calloc(maxquants,sizeof(REAL));

  /* gather differences from targets */
  if ( !web.pressure_flag && !everything_quantities_flag )
  { FOR_ALL_BODIES(bi_id)
     {
       if ( !(get_battr(bi_id) & FIXEDVOL) ) continue;
       fixi = get_body_fixnum(bi_id);
       if ( fixi < 0 ) continue;
       vol_deficit[fixi] = get_body_fixvol(bi_id) - get_body_volume(bi_id);
     }
  }
  for ( k = 0 ; k < gen_quant_count ; k++ )
  { gq = GEN_QUANT(k);
    if ( gq->flags & Q_DELETED ) continue;
    if ( !(gq->flags & Q_FIXED) ) continue;
    if ( valid_id(gq->b_id) && web.pressure_flag ) continue;
    fixi = gq->fixnum;
    if ( fixi < 0 ) continue;
    vol_deficit[fixi] = gq->target - gq->value;
  }

  /* solve for volume restoration coefficients */
  if ( sparse_constraints_flag )
  { if ( LS.A == NULL ) calc_leftside(); 
    if ( ysmp_flag == MKL_FACTORING )
      mkl_solve(&LS,vol_deficit,vol_restore,MKL_POS_DEF);
    else
      ysmp_solve(&LS,vol_deficit,vol_restore,MKL_POS_DEF);
    free_system(&LS);
  }
  else
  { if ( rleftside == NULL ) calc_leftside();
    LD_solve(rleftside,vol_deficit,vol_restore,fixcount);
  }
  
  /* subtract multiples of volume gradients from force */
  /* and combine multiples of gradients for restoring motion */

  /* set restoring motion */

  /* optimizing parameter adjust */
  if ( optparamcount )
    for ( i = 0 ; i < optparamcount ; i++ )
     for ( k = 0 ; k < gen_quant_count ; k++ )
     { struct gen_quant *q = GEN_QUANT(k);
       int fixk = q->fixnum;
       int volk = q->vol_number;
       if ( q->flags & Q_DELETED ) continue;
       if ( fixk >= 0 )
       { struct global *g = globals(optparam[i].pnum);
         g->value.real += vol_restore[fixk]
            *g->attr.varstuff.pscale*optparam_congrads[i][volk];
         if ( g->attr.varstuff.on_assign_call )
         { struct  global *gg = globals(g->attr.varstuff.on_assign_call);
           eval(&gg->value.proc,NULL,NULLID,NULL);
         }
       }
     }

  #ifdef MPI_EVOLVER
  mpi_volume_restore(maxquants,stepsize,mode);
  #else
  local_volume_restore(stepsize,mode);
  #endif

  partner_move();  /* in case doing partners */
  coords_moved();
  
  if ( vol_deficit ) temp_free((char *)vol_deficit);  vol_deficit = NULL;
  if ( vol_restore ) temp_free((char *)vol_restore);  vol_restore = NULL;
  PERF_END(PERF_VOLFIX);

} /* end volume_restore() */

  
/***************************************************************************
*
* function: local_volume_restore()
*
* purpose: apply volume restoration to local part of surface
*/
void local_volume_restore(
  REAL stepsize,
  int mode
)
{ vertex_id v_id;

  if ( threadflag )
  { restore_stepsize = stepsize;
    restore_mode = mode;
    thread_launch(TH_VOLUME_RESTORE,VERTEX);
  }
  else
    FOR_ALL_VERTICES(v_id) volume_restore_vertex(v_id,stepsize,mode);
} // end local_volume_restore()

static void volume_restore_vertex(
  vertex_id v_id,
  REAL stepsize,
  int mode
)
{ int bi,i,k;
  REAL *x;
  volgrad *vgptr;
  ATTR attr = get_vattr(v_id);

  if ( (attr & CONSTRAINT) && one_sided_present && !keep_contacts_flag )
    one_sided_volume_adjust(v_id);

  x = get_coord(v_id);
  if ( attr & BOUNDARY )
  { REAL *p = get_param(v_id);
    struct boundary *boundary = get_boundary(v_id);
    if ( !(attr & FIXED) ) 
      for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
      { bi = vgptr->fixnum;
        if ( ( bi < 0 ) || (bi >= fixcount) ) continue;
        for ( k = 0 ; k < boundary->pcount ; k++ )
          p[k] += stepsize*vol_restore[bi]*vgptr->velocity[k];
      }
    for ( i = 0 ; i < SDIM ; i++ )
      x[i] = eval(boundary->coordf[i],p,v_id,NULL);

  }
  else
  { 
    if ( !(attr & FIXED) ) 
    for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    { bi = vgptr->fixnum;
      if ( ( bi < 0 ) || (bi >= fixcount) ) continue;
      for ( k = 0 ; k < SDIM ; k++ )
        x[k] += stepsize*vol_restore[bi]*vgptr->velocity[k];
    }
    if ( attr & CONSTRAINT ) project_v_constr(v_id,mode,KEEP_ONESIDEDNESS);
  }
} // end volume_restore_vertex()

#ifdef THREADS
/***************************************************************************
*
* function: thread_fixvol()
*
* purpose: One thread's part of a pass over the vertices in this file.  Each
*          pass changes only the vertex itself.
*/
void thread_fixvol(int task)
{ struct thread_data *data = GET_THREAD_DATA;

  switch ( task )
  { case TH_LEFTSIDE: FOR_ALL_RUNS(leftside_vertex(*idptr,data)) break;
    case TH_RIGHTSIDE: FOR_ALL_RUNS(rightside_vertex(*idptr,data)) break;
    case TH_VOLUME_RESTORE:
      FOR_ALL_RUNS(volume_restore_vertex(*idptr,restore_stepsize,restore_mode))
      break;
  }
} // end thread_fixvol()
#endif

/*******************************************************************
* function: one_sided_volume_adjust()
*
* purpose: to see if volume correction velocity at a vertex
*          will detach it from one-sided constraints.  If so,
*          raw volume adjust velocities are re-projected.
*/

void one_sided_volume_adjust(vertex_id v_id)
{
    REAL raw_velocity[MAXCOORD];
    volgrad *vgptr;
    int bi; /* row number for constraint */

     conmap_t * conmap = get_v_constraint_map(v_id);
     int oncount = 0;
     int one_sided_count = 0;
     struct constraint *con[MAXCONHIT];
     int conlist[MAXCONHIT];
     MAT2D(grads,MAXCOORD,MAXCOORD);
     MAT2D(ss,MAXCOORD,MAXCOORD);
     REAL lagmul[MAXCOORD];
     REAL *coord;
     int i,j,k,n;
     REAL value;
     int loosened = 0;

     for ( j = 1 ; j <= (int)conmap[0] ; j++ )
     {
       if ( conmap[j] & CON_HIT_BIT )
       { 
         if ( oncount >= web.sdim )
         { sprintf(errmsg,"Vertex %s hits more constraints than dimension of space.\n",
             ELNAME(v_id));
           kb_error(5890,errmsg,RECOVERABLE);
         }
         conlist[oncount] = conmap[j] & CONMASK;
         con[oncount] = get_constraint(conmap[j]);
         if ( con[oncount]->attr & (NONNEGATIVE|NONPOSITIVE) )
           one_sided_count++;
         oncount++;
       }
     }
    
     if ( one_sided_count == 0 ) 
       return; /* nothing to do here */

    /* form volume adjust net velocity */
    for ( i = 0 ; i < SDIM ; i++ )
      raw_velocity[i] = 0.0;
    for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
    { bi = vgptr->fixnum;
      if ( (bi < 0) || (bi >= fixcount) ) 
          continue;  /* bi = -1 for killed one-sided constraints */

       for ( k = 0 ; k < SDIM ; k++ )
         raw_velocity[k] += vol_restore[bi]*vgptr->raw_velocity[k];
    }

    /* get local constraint gradients */
    coord = get_coord(v_id);
    for ( i = 0 ; i < oncount ; i++ )
      eval_constr(con[i],coord,v_id,v_id,&value,grads[i]);
    matvec_mul(grads,raw_velocity,lagmul,oncount,SDIM);
    mat_mul_tr(grads,grads,ss,oncount,SDIM,oncount);
    mat_approx_solve(ss,oncount,lagmul);

    /* now inspect lagrange multipliers */
     for ( n = 0 ; n < oncount ;  )
     {
         if ( ((con[n]->attr & NONPOSITIVE) && ( lagmul[n] < 0.0 )) ||
              ((con[n]->attr & NONNEGATIVE) && ( lagmul[n] > 0.0 )) )         
           { /* loosen */
             unset_v_constraint_status(v_id,conlist[n]);
             oncount--; /* replace with last in list */
             conlist[n] = conlist[oncount];
             con[n] = con[oncount];
             lagmul[n] = lagmul[oncount];
             loosened++;
             continue; /* don't increment n */
           }
 
         n++;
     }


     if ( loosened )
     { /* recalculate projected velocity */
       REAL perp[MAXCOORD];
       for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
       { constr_proj(TANGPROJ,oncount,con,coord,vgptr->raw_velocity,perp,NULL,NO_DETECT,v_id);
         for ( j = 0 ; j < SDIM ; j++ )
          vgptr->velocity[j] = vgptr->raw_velocity[j] - perp[j]; 
       }
     }

} // end one_sided_volume_adjust()

/*******************************************************************
*
*  function: vgrad_init()
*
*  purpose:  allocates storage for vertex volume gradients
*
*/

char *vgrad_attr_name = "__vgrad_head";
int vgrad_attr;
static long vgrad_round; /* goes up when the structures are allocated anew */
/* The first block stays for the next time, since new memory is slow at first
   use.  From malloc(), as temporary memory does not outlive a command. */
static struct vgradblock vgrad_kept;
static int vgrad_kept_structs;    /* room in it */
static size_t vgrad_kept_reals;
#define VGRAD_WIDTH ((one_sided_present ? 3 : 2)*SDIM)  /* REALs of a structure */

static void clear_vgrad_chain(vertex_id v_id)
{ VPTR(v_id,vgrad_attr)[0] = NULL;
}

void vgrad_init(void)
{ int one = 1;
  vertex_id v_id;
  int wanted;

  vgrad_end();  /* take care of any leftovers */

  /* allocate chain start for each vertex */
  vgrad_attr = find_attribute(VERTEX,vgrad_attr_name);

  if ( vgrad_attr < 0 )
    vgrad_attr = add_attribute(VERTEX,vgrad_attr_name,PTR_TYPE,0,&one,0,NULL,MPI_PROPAGATE);

#ifdef MPI_EVOLVER
  MFOR_ALL_VERTICES(v_id) clear_vgrad_chain(v_id);
#else
  vertex_loop(clear_vgrad_chain);
#endif

  /* initial block of structures, using info from last time
     around, plus a little margin for growth.  new_vgrad() clears them.
  */
  wanted = vgradlastused ? (vgradlastused + vgradlastused/10) :
                     web.skel[VERTEX].count;
  if ( (wanted > vgrad_kept_structs) ||
       ((size_t)wanted*VGRAD_WIDTH > vgrad_kept_reals) )
  { free((char*)vgrad_kept.base);
    free((char*)vgrad_kept.values);
    vgrad_kept_structs = wanted;
    vgrad_kept_reals = (size_t)wanted*VGRAD_WIDTH;
    vgrad_kept.base = (volgrad*)malloc(wanted*sizeof(volgrad));
    vgrad_kept.values = (REAL*)malloc(vgrad_kept_reals*sizeof(REAL));
    if ( !vgrad_kept.base || !vgrad_kept.values )
    { vgrad_kept_structs = 0;
      kb_error(8785,"Out of memory for constraint gradients.\n",RECOVERABLE);
    }
  }
  vgradbase = &vgrad_kept;
  vgradbase->max = vgrad_kept_structs;
  if ( (size_t)vgradbase->max*VGRAD_WIDTH > vgrad_kept_reals )
    vgradbase->max = (int)(vgrad_kept_reals/VGRAD_WIDTH);
  vgradbase->top = 0;
  vgradbase->next = NULL;
  vgradtop = 0;
  vgrad_round++;
  vgradmax = 0;
  
} /* end vgrad_init() */

/*********************************************************************
*
* function: vgrad_end()
*
* purpose: Deallocate constraint gradients structures.
*
*/
void vgrad_end()
{ struct vgradblock *block,*next;

  vgradlastused = vgradtop;
  for ( block = vgradbase ; block ; block = next )
  { next = block->next;
    if ( block == &vgrad_kept ) continue;
    temp_free((char *)block->base);
    temp_free((char *)block->values);
    temp_free((char *)block);
  }
  vgradbase = NULL; 
  
  vgradmax = 0;
  if ( sparse_constraints_flag )
  { free_system(&LS);
    memset(&LS,0,sizeof(LS));
  }
  else
    if ( rleftside ) free_matrix(rleftside);  rleftside = NULL;
  if ( rightside ) temp_free((char *)rightside);  rightside = NULL;
  if ( vpressures ) temp_free((char *)vpressures); vpressures = NULL;
  if ( optparam_congrads ) free_matrix(optparam_congrads);
  optparam_congrads = NULL;

  #ifdef MPI_EVOLVER
  if ( this_task == 0 )
    mpi_vgrad_end(); 
  #endif

} /* end vgrad_end() */

/********************************************************************
*
* function: get_vertex_vgrad()
*
* purpose: return pointer to first vgrad structure in vertex's chain
*/

volgrad *get_vertex_vgrad(v_id)
vertex_id v_id;
{ if ( !vgradbase ) return NULL;
  return (volgrad*)VPTR(v_id,vgrad_attr)[0];
} // end get_vertex_vgrad()

/********************************************************************
*
* function: set_vertex_vgrad()
*
* purpose: set pointer to first vgrad structure in vertex's chain
*/

void set_vertex_vgrad(
  vertex_id v_id,
  volgrad *vgptr
)
{
  VPTR(v_id,vgrad_attr)[0] = (char*)vgptr;
} // end set_vertex_vgrad()

/**********************************************************************
*
* function: new_vgrad()
*
* purpose: Allocate a new vgrad structure from pool. Returns index.
*          Allocates more space if necessary; possibility of reallocation
*          is the reason for using an index instead of a pointer.
*          A worker thread takes several at once, so that it seldom has to
*          wait for the lock.
*
*/

#define VGRAD_CHUNK 64   /* structures that a worker thread takes at once */

/* A block with room for one more structure. */
static struct vgradblock *vgrad_room(void)
{ struct vgradblock *newblock;

  if ( vgradbase->top < vgradbase->max ) return vgradbase;
  newblock = (struct vgradblock *)temp_calloc(1,sizeof(struct vgradblock));
  newblock->max = vgradtop/3+100;
  newblock->base = (volgrad*)temp_calloc(newblock->max,sizeof(volgrad));
  newblock->values = (REAL*)temp_calloc(newblock->max,VGRAD_WIDTH*sizeof(REAL));
  newblock->top = 0;
  newblock->next = vgradbase;
  vgradbase = newblock;
  return newblock;
} // end vgrad_room()

/* Structure n of a block, with all numbers zero. */
static struct volgrad *vgrad_clear(struct vgradblock *block, int n)
{ struct volgrad *vg = block->base + n;
  int width = VGRAD_WIDTH;

  memset((char*)vg,0,sizeof(struct volgrad));
  vg->grad = block->values + (size_t)n*width;
  vg->velocity = vg->grad + SDIM;
  if ( one_sided_present ) vg->raw_velocity = vg->velocity + SDIM;
  memset((char*)vg->grad,0,width*sizeof(REAL));
  return vg;
} // end vgrad_clear()

struct volgrad * new_vgrad()
{ struct vgradblock *block;

#ifdef THREADS
  struct thread_data *data = threadflag ? GET_THREAD_DATA : NULL;
  if ( data && data->task_running )
  { if ( (data->vgrad_left == 0) || (data->vgrad_round != vgrad_round) )
    { int n,i,first;
      LOCK_WEB;
      block = vgrad_room();
      n = block->max - block->top;
      if ( n > VGRAD_CHUNK ) n = VGRAD_CHUNK;
      first = block->top;
      data->vgrad_next = block->base + first;
      data->vgrad_left = n;
      data->vgrad_round = vgrad_round;
      block->top += n;
      vgradtop += n;
      UNLOCK_WEB;
      for ( i = 0 ; i < n ; i++ ) vgrad_clear(block,first+i);
    }
    data->vgrad_left--;
    return data->vgrad_next++;
  }
#endif

  block = vgrad_room();
  vgradtop++;
  return vgrad_clear(block,block->top++);

}  // end new_vgrad()

/******************************************************************
*
* function: get_bv_vgrad()
*
* purpose: return pointer to vgrad structure of given body at
*         given vertex. NULL if none.
*/
    
volgrad *get_bv_vgrad(
  int fixnum,  /* which constrained quantity */
  vertex_id v_id
)
{
  volgrad  *vgptr;

  vgptr = get_vertex_vgrad(v_id);
  while ( vgptr )
    if ( vgptr->fixnum == fixnum ) break;
    else vgptr = vgptr->chain;

  return vgptr;    /* null if not found */

} // end get_bv_vgrad()
    
/******************************************************************
*
* function: get_bv_new_vgrad()
*
* purpose: return pointer to vgrad structure of given body at
*         given vertex. Allocates if none.
*/

volgrad *get_bv_new_vgrad(
  int fixnum,
  vertex_id v_id
)
{
  volgrad  **ptrptr;  /* pointer to pointer so can update if need be */

  ptrptr = (volgrad**)VPTR(v_id,vgrad_attr);

  while ( *ptrptr )
    if ( (*ptrptr)->fixnum == fixnum ) return *ptrptr;
    else ptrptr = &(*ptrptr)->chain;

  /* need to get new structure */
  *ptrptr = new_vgrad();
  (*ptrptr)->fixnum = fixnum;

  return *ptrptr;

} // end get_bv_new_vgrad()


/**********************************************************************
*
*  function: approx_curv_raw()
*
*  purpose: velocity of a vertex on one-sided constraints before the projection
*           to them, which decides whether it leaves them.  The mobility
*           matrix gives only motions along the constraints, so the normal
*           part comes from the form, over the area of the vertex.
*/
static void approx_curv_raw(
  vertex_id v_id,
  REAL area,
  REAL *form,
  REAL *velocity,
  REAL *raw    /* returned */
)
{ conmap_t *conmap = get_v_constraint_map(v_id);
  struct constraint *con[MAXCONHIT];
  REAL perp[MAXCOORD];
  int oncount = 0;
  int j;

  for ( j = 0 ; j < SDIM ; j++ ) raw[j] = velocity[j];
  for ( j = 1 ; (j <= (int)conmap[0]) && (oncount < SDIM) ; j++ )
    if ( conmap[j] & CON_HIT_BIT ) con[oncount++] = get_constraint(conmap[j]);
  if ( (oncount == 0) || (area <= 0.0) ) return;
  constr_proj(TANGPROJ,oncount,con,get_coord(v_id),form,perp,NULL,NO_DETECT,v_id);
  for ( j = 0 ; j < SDIM ; j++ ) raw[j] += perp[j]/area;
} /* end approx_curv_raw() */

/**********************************************************************
*
*  function: approx_curv_calc()
*
*  purpose: converts energy and constraint gradients to vectors with the
*           mobility matrix of mobility_setup().  The matrix joins all
*           vertices, so each constraint moves every vertex, also those where
*           its gradient is zero; these get a volgrad structure here.
*/

void approx_curv_calc(
  int mode /* bits for CALC_FORCE and CALC_VOLGRADS */
)
{ int NV = SDIM*(web.skel[VERTEX].max_ord+1);
  REAL *B = (REAL *)temp_calloc(NV,sizeof(REAL));
  REAL *area = NULL;  /* of vertices, for one-sided constraints */
  vertex_id v_id;
  int j;

  if ( one_sided_present )
  { area = (REAL *)temp_calloc(web.skel[VERTEX].max_ord+1,sizeof(REAL));
    if ( web.representation == STRING )
    { edge_id e_id;
      FOR_ALL_EDGES(e_id)
      { REAL part = get_edge_length(e_id)/2;
        area[loc_ordinal(get_edge_tailv(e_id))] += part;
        area[loc_ordinal(get_edge_headv(e_id))] += part;
      }
    }
    else
    { facet_id f_id;
      FOR_ALL_FACETS(f_id)
      { facetedge_id fe = get_facet_fe(f_id);
        for ( j = 0 ; j < FACET_EDGES ; j++, fe = get_next_edge(fe) )
          area[loc_ordinal(get_fe_tailv(fe))] += get_facet_area(f_id)/3;
      }
    }
  }

  if ( mode & CALC_FORCE )
  { FOR_ALL_VERTICES(v_id)
      for ( j = 0 ; j < SDIM ; j++ )
        B[SDIM*loc_ordinal(v_id)+j] = get_force(v_id)[j];
    mobility_mult(B);
    FOR_ALL_VERTICES(v_id)
    { REAL *vel = get_velocity(v_id);
      for ( j = 0 ; j < SDIM ; j++ )
        vel[j] = B[SDIM*loc_ordinal(v_id)+j];
      if ( area && (get_vattr(v_id) & CONSTRAINT) && !(get_vattr(v_id) & FIXED) )
        approx_curv_raw(v_id,area[loc_ordinal(v_id)],get_force(v_id),vel,
                            VREAL(v_id,raw_velocity_attr));
    }
  }

  if ( mode & CALC_VOLGRADS )
  { int bi;
    volgrad *vgptr;
    volgrad **sample = (volgrad **)temp_calloc(fixcount+1,sizeof(volgrad *));

    /* which constraint each row is */
    FOR_ALL_VERTICES(v_id)
      for ( vgptr = get_vertex_vgrad(v_id) ; vgptr ; vgptr = vgptr->chain )
      { bi = vgptr->fixnum;
        if ( (bi < 0) || (bi >= fixcount) || sample[bi] ) continue;
        if ( valid_id(vgptr->bb_id) && !web.pressure_flag && !everything_quantities_flag
                && !(get_battr(vgptr->bb_id) & FIXEDVOL) ) continue;
        sample[bi] = vgptr;
      }

    for ( bi = 0 ; bi < fixcount ; bi++ )
    { if ( !sample[bi] ) continue;
      memset((char*)B,0,NV*sizeof(REAL));
      FOR_ALL_VERTICES(v_id)
      { REAL *b = B + SDIM*loc_ordinal(v_id);
        if ( get_vattr(v_id) & FIXED ) continue;
        if ( (vgptr = get_bv_vgrad(bi,v_id)) == NULL ) continue;
        if ( get_vattr(v_id) & BOUNDARY )
        { /* bdry_volgrads() left the parameters of the tangential part */
          struct boundary *bdry = get_boundary(v_id);
          MAT2D(basis,MAXCOORD,MAXCOORD);
          bdry_basis(v_id,basis);
          vec_mat_mul(vgptr->grad,basis,b,bdry->pcount,SDIM);
          /* and now the derivatives by the parameters */
          for ( j = 0 ; j < bdry->pcount ; j++ )
            vgptr->grad[j] = SDIM_dot(basis[j],b);
        }
        else for ( j = 0 ; j < SDIM ; j++ ) b[j] = vgptr->grad[j];
      }
      mobility_mult(B);
      FOR_ALL_VERTICES(v_id)
      { REAL *b = B + SDIM*loc_ordinal(v_id);
        if ( get_vattr(v_id) & FIXED ) continue;
        vgptr = get_bv_new_vgrad(bi,v_id);
        vgptr->bb_id = sample[bi]->bb_id;
        vgptr->qnum = sample[bi]->qnum;
        if ( get_vattr(v_id) & BOUNDARY )
        { struct boundary *bdry = get_boundary(v_id);
          MAT2D(a,MAXCOORD,MAXCOORD);
          b_proj(bdry,get_param(v_id),a,PARAMPROJ,v_id);
          matvec_mul(a,b,vgptr->velocity,bdry->pcount,SDIM);
        }
        else for ( j = 0 ; j < SDIM ; j++ ) vgptr->velocity[j] = b[j];
        if ( area )
          approx_curv_raw(v_id,area[loc_ordinal(v_id)],vgptr->grad,
                              vgptr->velocity,vgptr->raw_velocity);
      }
    }
    temp_free((char *)sample);
  }

  if ( area ) temp_free((char *)area);
  temp_free((char *)B);
} /* end approx_curv_calc() */
