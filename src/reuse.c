/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: reuse.c
*
*  Purpose: Lets calc_content() leave out a pass whose results are still
*           there.  The last pass of each g is one: the volumes of the final
*           surface are known from the projection to the constraints.  No
*           energy or gradient pass of g repeats the one before it.
*
*  Use:     iterate() calls reuse_begin(), which gives the coordinates a
*           stamp.  Everything that moves vertices inside iterate() calls
*           coords_moved() afterwards, which gives them a new one.  Outside
*           iterate() there is no stamp and nothing is left out, because
*           commands write coordinates directly.
*
*           A pass is left out if the last one had the same stamp, mode and
*           mesh, and if all it reads and writes apart from the surface
*           still has the same bits: volumes, quantities, methods, and the
*           global variables in the formulas of the model.  Every formula
*           has to be one that evalfast.c can compile, since others may have
*           side effects or read anything.
*
*  Repeat:  In g 10 nothing happens between two steps, so the volumes of the
*           final surface are also those at the start of the next step.  The
*           trial at scale 0 needs them again.  reuse_finish() keeps them,
*           eval() calls reuse_repeat() where a g follows at once, and
*           content_home() compares all coordinates with the saved ones.
*
*  Ahead:   After the last correction of the volumes, calc_energy() follows
*           at the same coordinates.  Where project_all() expects that,
*           calc_content() adds up the energy of the facets, edges
*           and quantities in its own loops, and calc_energy() uses those sums.
*           If one more correction is needed they are not used.  The numbers
*           have the same bits as those of two passes.
*
*  Digits:  If the pass were done, it might use a tape made since, whose last
*           digits differ from those of the tree.  So only results found with
*           tapes alone are used again; see ef_misses().
*
*  Switch:  EVOLVER_REUSE=off    never leave out a pass
*           EVOLVER_REUSE=on     the default
*           EVOLVER_REUSE=check  do each pass, and raise error 8778 where it
*                    has other results
*           EVOLVER_FORMULAS=tree also turns this off.
*/

#include "include.h"

#define REUSE_OFF   0
#define REUSE_ON    1
#define REUSE_CHECK 2
static int reuse_mode = REUSE_ON;

static long coord_stamp;       /* of the present coordinates, or 0 */
static long last_stamp;        /* last one given out */

static struct
{ long stamp;                  /* of the last pass, or 0 if it cannot be used */
  int mode;
  long top;                    /* top_timestamp */
  int count;                   /* numbers in kept */
  int room;                    /* in kept and in now */
  REAL *block;                 /* holds kept and now, which change places */
  REAL *kept;                  /* state after the last pass; during a pass,
                                  the state before it */
  REAL *now;                   /* present state */
  REAL area;                   /* web.total_area before the pass */
  REAL addends[MAXADDENDS];    /* web.total_area_addends before the pass */
  long missed;                 /* ef_misses() before the pass */
  int check;                   /* whether this pass has to repeat the last */
  int adds_area;               /* whether passes for volumes add to the area */
} content;

static struct
{ int final;                   /* content.kept is of the end of a step */
  int repeat;                  /* and the next step follows at once */
  int valid;                   /* whether state is of the saved coordinates */
  int wanted;                  /* whether the next pass is likely at them */
  int mode;
  long top;
  long stamp;                  /* of the coordinates at the start */
  int count;
  int room;
  REAL *state;                 /* as content.kept */
} home;

static struct
{ int wanted;                  /* whether project_all() asks for the energy */
  long stamp;                  /* of the coordinates, or 0 if there is none */
  long top;
  long missed;                 /* ef_misses() when last wanted */
  REAL quants;                 /* energy of the quantities */
  REAL old_area,old_energy;    /* totals and addends, to put back */
  REAL old_area_addends[MAXADDENDS];
  REAL old_energy_addends[MAXADDENDS];
  REAL area,energy;            /* some edge energies go to the totals */
  REAL area_addends[MAXADDENDS];
  REAL energy_addends[MAXADDENDS];
  int checking;
  REAL check_energy,check_area;
} ahead;

/*****************************************************************
*
*  function: reuse_init()
*
*  purpose:  Reads EVOLVER_REUSE.  Called once at startup.
*/

void reuse_init(void)
{ char *mode = getenv("EVOLVER_REUSE");

  reuse_mode = REUSE_ON;
#ifdef MPI_EVOLVER
  reuse_mode = REUSE_OFF;
#else
  if ( (mode == NULL) || (mode[0] == '\0') || (strcmp(mode,"on") == 0) ) return;
  if ( strcmp(mode,"off") == 0 ) reuse_mode = REUSE_OFF;
  else if ( strcmp(mode,"check") == 0 ) reuse_mode = REUSE_CHECK;
  else fprintf(stderr,"EVOLVER_REUSE must be off, on or check; using on.\n");
#endif
} /* end reuse_init() */

/*****************************************************************
*
*  functions: reuse_begin(), reuse_end(), coords_moved()
*
*  purpose:  Start and end of the time in which every mover calls
*            coords_moved().  reuse_end() is also called after an error,
*            before temporary memory is freed.
*/

void reuse_begin(void)
{ int repeat = home.repeat;
  int count = content.count;

  reuse_end();
  if ( reuse_mode == REUSE_OFF ) return;
  coord_stamp = ++last_stamp;
  if ( !repeat || count <= 0 ) return;
  if ( count > home.room )
  { if ( home.state ) list_free((char *)home.state,ETERNAL_BLOCK);
    home.room = 0;
    home.state = (REAL *)my_list_calloc(count,sizeof(REAL),ETERNAL_BLOCK);
    home.room = count;
  }
  memcpy((char *)home.state,(char *)content.kept,count*sizeof(REAL));
  home.count = count;
  home.mode = content.mode;
  home.top = content.top;
  home.stamp = coord_stamp;
  home.valid = 1;
} /* end reuse_begin() */

void reuse_end(void)
{ coord_stamp = 0;
  content.stamp = 0;
  content.check = 0;
  content.count = -1;
  content.adds_area = 1;  /* until a pass has shown that they do not */
  home.final = home.repeat = home.valid = home.wanted = 0;
  ahead.stamp = 0;
  ahead.wanted = ahead.checking = 0;
} /* end reuse_end() */

/*****************************************************************
*
*  functions: reuse_finish(), reuse_repeat()
*
*  purpose:  reuse_finish() ends a step that was accepted, and keeps the
*            volumes of its surface.  reuse_repeat() says that the next step
*            follows with no command in between, so that they can be used.
*/

void reuse_finish(void)
{ int final = coord_stamp && (content.stamp == coord_stamp);
  int count = content.count;

  reuse_end();
  content.count = count;
  home.final = final;
} /* end reuse_finish() */

void reuse_repeat(void)
{ home.repeat = home.final;
} /* end reuse_repeat() */

void coords_moved(void)
{ if ( coord_stamp ) coord_stamp = ++last_stamp;
} /* end coords_moved() */

/*****************************************************************
*
*  function: content_state()
*
*  purpose:  Writes to content.now all that a content pass reads or writes,
*            except the surface.  Three numbers for each body come first.
*            Returns how many numbers there are, or -1
*            if the results of a pass may depend on something else.
*/

static int content_state(
  int mode  /* of calc_content() */
)
{ body_id b_id;
  int count = 0;
  int j,k;
  int variables = ef_state(NULL);
  REAL *x;

  if ( variables < 0 ) return -1;
  /* These passes add to the areas of the facets, which can go on growing. */
  if ( web.representation == STRING && web.skel[FACET].count > 0 ) return -1;

  FOR_ALL_BODIES(b_id) count += 3;
  count += 2*gen_quant_count + 2*meth_inst_count + variables;
  if ( count > content.room )
  { REAL *block = (REAL *)my_list_calloc(count,2*sizeof(REAL),ETERNAL_BLOCK);
    if ( content.block )
    { if ( content.count > 0 )
        memcpy((char *)block,(char *)content.kept,content.count*sizeof(REAL));
      list_free((char *)content.block,ETERNAL_BLOCK);
    }
    content.block = content.kept = block;
    content.now = block + count;
    content.room = count;
  }

  x = content.now;
  FOR_ALL_BODIES(b_id)
  { *(x++) = get_body_volconst(b_id);
    *(x++) = get_body_volume(b_id);
    *(x++) = get_body_abstotal(b_id);
  }
  for ( k = 0 ; k < gen_quant_count ; k++ )
  { struct gen_quant *q = GEN_QUANT(k);
    if ( (q->flags & Q_COMPOUND) && !(q->flags & Q_DELETED) ) return -1;
    if ( q->flags & mode )
    { x[0] = q->value;
      x[1] = q->abstotal;
    }
    else x[0] = x[1] = 0.0;  /* energies, which change between the passes */
    x += 2;
  }
  for ( k = 0 ; k < meth_inst_count ; k++ )
  { struct method_instance *mi = METH_INSTANCE(k);
    x[0] = x[1] = 0.0;
    for ( j = 0 ; j < MMAXQUANTS ; j++ )
      if ( (mi->quants[j] != -1) && (GEN_QUANT(mi->quants[j])->flags & mode) )
      { x[0] = mi->value;
        x[1] = mi->abstotal;
      }
    x += 2;
  }
  ef_state(x);
  return count;
} /* end content_state() */

/*****************************************************************
*
*  functions: content_home_saved(), content_home_try()
*
*  purpose:  Called after iterate() has saved the coordinates, and around the
*            trial at scale 0.
*/

void content_home_saved(void)
{ if ( home.stamp != coord_stamp ) home.valid = 0;
} /* end content_home_saved() */

void content_home_try(int wanted)
{ home.wanted = wanted;
} /* end content_home_try() */

/* Whether a vertex is where it was saved; for content_home() */
static volatile int home_differs;

static void home_vertex(vertex_id v_id)
{ REAL *x = get_coord(v_id);
  REAL *old = get_oldcoord(v_id);
  int j;

  if ( home_differs ) return;
  if ( get_vattr(v_id) & BOUNDARY ) home_differs = 1;  /* that has parameters */
  for ( j = 0 ; j < SDIM ; j++ )
    if ( x[j] != old[j] ) home_differs = 1;
} /* end home_vertex() */

/*****************************************************************
*
*  function: content_home()
*
*  purpose:  Whether the volumes kept from the end of the last step are those
*            of the present coordinates.  If so, it puts the whole state in
*            content.now.  Quantities and methods do not have to have the
*            values kept: those of the gradient pass, which came after it,
*            differ in the last digits, and the pass would replace them.
*/

static int content_home(
  int mode,  /* of calc_content() */
  int count  /* numbers in content.now */
)
{ body_id b_id;
  int j,k,n;

  if ( !home.valid || home.mode != mode || home.top != top_timestamp ||
       home.count != count ) return 0;

  k = 0;
  FOR_ALL_BODIES(b_id) k += 3;
  n = k + 2*gen_quant_count + 2*meth_inst_count;
  for ( j = 0 ; j < k ; j++ )
    if ( (j%3 != 2) && (content.now[j] != home.state[j]) ) return 0;
  if ( memcmp((char *)(content.now+n),(char *)(home.state+n),
              (count-n)*sizeof(REAL)) ) return 0;

  home_differs = 0;
  vertex_loop(home_vertex);
  if ( home_differs ) return 0;
  memcpy((char *)content.now,(char *)home.state,count*sizeof(REAL));
  return 1;
} /* end content_home() */

/*****************************************************************
*
*  function: content_put_back()
*
*  purpose:  Sets the results of a pass from content.now.
*/

static void content_put_back(
  int mode  /* of calc_content() */
)
{ REAL *x = content.now;
  body_id b_id;
  int j,k;

  FOR_ALL_BODIES(b_id)
  { /* the volume is the same; see content_home() */
    bptr(b_id)->abstotal = x[2];
    x += 3;
  }
  for ( k = 0 ; k < gen_quant_count ; k++, x += 2 )
    if ( GEN_QUANT(k)->flags & mode )
    { GEN_QUANT(k)->value = x[0];
      GEN_QUANT(k)->abstotal = x[1];
    }
  for ( k = 0 ; k < meth_inst_count ; k++, x += 2 )
  { struct method_instance *mi = METH_INSTANCE(k);
    for ( j = 0 ; j < MMAXQUANTS ; j++ )
      if ( (mi->quants[j] != -1) && (GEN_QUANT(mi->quants[j])->flags & mode) )
      { mi->value = x[0];
        mi->abstotal = x[1];
      }
  }
} /* end content_put_back() */

/*****************************************************************
*
*  function: content_known()
*
*  purpose:  Whether calc_content() can leave out its pass.  If not, it
*            keeps the state before the pass for content_done().
*/

int content_known(
  int mode  /* of calc_content() */
)
{ REAL *x;
  body_id b_id;
  int count,k;
  int same;

  if ( coord_stamp == 0 ) return 0;
  same = content.stamp == coord_stamp && content.mode == mode &&
         content.top == top_timestamp;
  content.stamp = 0;  /* in case an error ends the pass */
  content.check = 0;
  count = content_state(mode);
  if ( count < 0 ) { content.count = -1; return 0; }
  if ( count != content.count ) same = 0;
  if ( same )
  { /* calc_periods() writes other sums of absolute values in every energy
       pass, but this pass would not look at them. */
    k = 2;
    FOR_ALL_BODIES(b_id)
    { content.now[k] = content.kept[k];
      k += 3;
    }
  }
  if ( same && memcmp((char *)content.now,(char *)content.kept,
                 count*sizeof(REAL)) ) same = 0;
  if ( !same && home.wanted ) same = content_home(mode,count);
  home.wanted = 0;  /* only for the first pass */
  if ( same )
  { if ( reuse_mode == REUSE_ON ) content_put_back(mode);
    else content.check = 1;
  }
  x = content.kept; content.kept = content.now; content.now = x;
  content.count = count;
  content.mode = mode;
  if ( same && reuse_mode == REUSE_ON )
  { content.top = top_timestamp;
    content.stamp = coord_stamp;
    return 1;
  }
  content.missed = ef_misses();
  content.area = web.total_area;
  memcpy((char *)content.addends,(char *)web.total_area_addends,
    sizeof(content.addends));
  return 0;
} /* end content_known() */

/*****************************************************************
*
*  function: content_done()
*
*  purpose:  Remembers the results of a pass, if doing it again would change
*            nothing.
*/

void content_done(
  int mode  /* of calc_content() */
)
{ REAL *x;
  body_id b_id;
  int count,k;

  if ( coord_stamp == 0 || content.count < 0 ) return;
  if ( content.missed != ef_misses() ) return;
  count = content_state(mode);
  if ( count != content.count ) return;
  if ( content.check )
  { content.check = 0;
    for ( k = 0 ; k < count ; k++ )
      if ( memcmp((char *)(content.now+k),(char *)(content.kept+k),sizeof(REAL)) )
      { sprintf(errmsg,
"Internal error: A repeated volume calculation gives %.17g instead of %.17g (number %d).\n",
          (DOUBLE)content.now[k],(DOUBLE)content.kept[k],k);
        kb_error(8778,errmsg,RECOVERABLE);
      }
  }

  /* The pass may have moved a volume by the volume of the torus. */
  k = 0;
  FOR_ALL_BODIES(b_id)
  { if ( memcmp((char *)(content.now+k),(char *)(content.kept+k),sizeof(REAL)) )
      return;
    k += 3;
  }
  /* The areas are for calc_energy(), and here they are added once more. */
  if ( memcmp((char *)&content.area,(char *)&web.total_area,sizeof(REAL)) ||
       memcmp((char *)content.addends,(char *)web.total_area_addends,
         sizeof(content.addends)) )
    return;
  if ( mode == Q_FIXED ) content.adds_area = 0;

  x = content.kept; content.kept = content.now; content.now = x;
  content.top = top_timestamp;
  content.stamp = coord_stamp;
} /* end content_done() */

/*****************************************************************
*
*  function: energy_ahead_want()
*
*  purpose:  Tells calc_content() whether calc_energy() is likely to follow
*            at the same coordinates.
*/

void energy_ahead_want(int wanted)
{ ahead.wanted = wanted;
} /* end energy_ahead_want() */

/*****************************************************************
*
*  functions: energy_ahead_begin(), energy_ahead_middle(), energy_ahead_end()
*
*  purpose:  Surround the loops of local_calc_content().  The first one tells
*            whether they shall also add up the energy, and clears the sums.
*            The second one follows the quantities, with their energy, and
*            the last one the facets and edges, unless there are only quantities.
*/

int energy_ahead_begin(
  int mode  /* of calc_content() */
)
{ int wanted = ahead.wanted;

  ahead.wanted = 0;
  ahead.stamp = 0;
  /* content.count is negative if a formula might have side effects */
  if ( !wanted || coord_stamp == 0 || content.count < 0 || content.adds_area )
    return 0;
  if ( mode != Q_FIXED ) return 0;
  if ( ahead.missed != ef_misses() )
  { ahead.missed = ef_misses();
    return 0;
  }
  if ( web.representation != SOAPFILM || web.modeltype != LINEAR ||
       !mesh_cache_current() ) return 0;
  if ( web.torus_flag || web.torus_period || web.metric_flag ) return 0;
  if ( web.pressure_flag || web.area_norm_flag || min_square_grad_flag )
    return 0;
  if ( !quantities_only_flag && (square_curvature_flag ||
       mean_curv_int_flag || sqgauss_flag || web.bodycount == 0) ) return 0;

  ahead.old_area = web.total_area;
  ahead.old_energy = web.total_energy;
  web.total_area = web.total_energy = 0.0;
  memcpy((char *)ahead.old_area_addends,(char *)web.total_area_addends,
    sizeof(ahead.old_area_addends));
  memcpy((char *)ahead.old_energy_addends,(char *)web.total_energy_addends,
    sizeof(ahead.old_energy_addends));
  memset((char *)web.total_area_addends,0,sizeof(ahead.old_area_addends));
  memset((char *)web.total_energy_addends,0,sizeof(ahead.old_energy_addends));
  return 1;
} /* end energy_ahead_begin() */

int energy_ahead_middle(
  REAL energy  /* of the quantities */
)
{ int i;

  ahead.quants = energy;
  if ( quantities_only_flag )
  { energy_ahead_end();
    return 0;
  }
  /* calc_energy() adds the areas of quantities after those of the film */
  for ( i = 0 ; i < MAXADDENDS ; i++ )
    if ( web.total_area_addends[i] != 0.0 || web.total_energy_addends[i] != 0.0 )
    { energy_ahead_end();
      ahead.stamp = 0;
      return 0;
    }
  return 1;
} /* end energy_ahead_middle() */

void energy_ahead_end(void)
{ ahead.area = web.total_area;
  ahead.energy = web.total_energy;
  memcpy((char *)ahead.area_addends,(char *)web.total_area_addends,
    sizeof(ahead.area_addends));
  memcpy((char *)ahead.energy_addends,(char *)web.total_energy_addends,
    sizeof(ahead.energy_addends));
  web.total_area = ahead.old_area;
  web.total_energy = ahead.old_energy;
  memcpy((char *)web.total_area_addends,(char *)ahead.old_area_addends,
    sizeof(ahead.old_area_addends));
  memcpy((char *)web.total_energy_addends,(char *)ahead.old_energy_addends,
    sizeof(ahead.old_energy_addends));
  ahead.top = top_timestamp;
  ahead.stamp = coord_stamp;
} /* end energy_ahead_end() */

/*****************************************************************
*
*  functions: energy_known(), energy_ahead_film(), energy_ahead_quants()
*
*  purpose:  For calc_energy(): whether there are sums for the present
*            coordinates, those of the film, and that of the quantities.
*/

int energy_known(void)
{ return coord_stamp && (ahead.stamp == coord_stamp) &&
         (ahead.top == top_timestamp) &&
         (ahead.missed == ef_misses());
} /* end energy_known() */

void energy_ahead_film(void)
{ web.total_area = ahead.area;
  web.total_energy = ahead.energy;
  memcpy((char *)web.total_area_addends,(char *)ahead.area_addends,
    sizeof(ahead.area_addends));
  memcpy((char *)web.total_energy_addends,(char *)ahead.energy_addends,
    sizeof(ahead.energy_addends));
} /* end energy_ahead_film() */

REAL energy_ahead_quants(void)
{ if ( quantities_only_flag ) energy_ahead_film();  /* set by quantities */
  if ( gen_quant_count ) quant_stamp(Q_ENERGY);
  return ahead.quants;
} /* end energy_ahead_quants() */

/*****************************************************************
*
*  functions: energy_ahead_check(), energy_ahead_compare()
*
*  purpose:  In check mode, calc_energy() is done again without the sums, and
*            has to give the same.
*/

int energy_ahead_check(void)
{ if ( (reuse_mode != REUSE_CHECK) || !energy_known() ) return 0;
  ahead.check_energy = web.total_energy;
  ahead.check_area = web.total_area;
  ahead.checking = 1;
  ahead.stamp = 0;
  return 1;
} /* end energy_ahead_check() */

void energy_ahead_compare(void)
{ if ( !ahead.checking ) return;
  ahead.checking = 0;
  if ( memcmp((char *)&ahead.check_energy,(char *)&web.total_energy,
              sizeof(REAL)) == 0 &&
       memcmp((char *)&ahead.check_area,(char *)&web.total_area,
              sizeof(REAL)) == 0 ) return;
  sprintf(errmsg,
"Internal error: The energy found with the volumes is %.17g, but %.17g by itself (areas %.17g, %.17g).\n",
    (DOUBLE)ahead.check_energy,(DOUBLE)web.total_energy,
    (DOUBLE)ahead.check_area,(DOUBLE)web.total_area);
  kb_error(8778,errmsg,RECOVERABLE);
} /* end energy_ahead_compare() */
