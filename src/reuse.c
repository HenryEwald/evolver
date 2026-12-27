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
*  Switch:  EVOLVER_REUSE=off    never leave out a pass
*           EVOLVER_REUSE=on     the default
*           EVOLVER_REUSE=check  do the pass, and raise error 8778 where it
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
  int check;                   /* whether this pass has to repeat the last */
} content;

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
{ reuse_end();
  if ( reuse_mode != REUSE_OFF ) coord_stamp = ++last_stamp;
} /* end reuse_begin() */

void reuse_end(void)
{ coord_stamp = 0;
  content.stamp = 0;
  content.check = 0;
  content.room = 0;
  content.count = -1;
  if ( content.block ) temp_free((char *)content.block);
  content.block = content.kept = content.now = NULL;
} /* end reuse_end() */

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
  { REAL *block = (REAL *)temp_calloc(count,2*sizeof(REAL));
    if ( content.block )
    { if ( content.count > 0 )
        memcpy((char *)block,(char *)content.kept,content.count*sizeof(REAL));
      temp_free((char *)content.block);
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
                 count*sizeof(REAL)) == 0 )
  { if ( reuse_mode == REUSE_ON )
    { k = 2;
      FOR_ALL_BODIES(b_id)
      { bptr(b_id)->abstotal = content.kept[k];
        k += 3;
      }
      content.stamp = coord_stamp;
      return 1;
    }
    content.check = !threadflag;  /* threads add in a varying order */
  }
  x = content.kept; content.kept = content.now; content.now = x;
  content.count = count;
  content.mode = mode;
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

  x = content.kept; content.kept = content.now; content.now = x;
  content.top = top_timestamp;
  content.stamp = coord_stamp;
} /* end content_done() */
