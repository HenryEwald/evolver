/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: runs.c
*
*  Purpose: Passes over the elements that give the same digits at every
*           thread count.
*
*           Sums.  The elements of a type, in the order of FOR_ALL_ELEMENTS,
*           are cut into runs of RUN_LENGTH.  A thread takes a run, adds up
*           what its elements give in its own struct run_sums, and leaves
*           the sums of the run in a list.  When all runs are done,
*           runs_finish() adds the lists in the order of the runs.  So the
*           digits depend on the mesh only, not on which thread did what.
*           One thread does the same, going through memory as always.
*
*           Forces and volume gradients.  force_bands_ready() gives each
*           vertex to a band, and each band the lists of facets and edges
*           that touch its vertices, in the order of FOR_ALL_ELEMENTS.
*           band_loop() lets a thread take a band and calculate all of these
*           elements, but add only to the vertices of the band; see
*           owned_force() and owned_vertex().  So no two threads write to the
*           same vertex, and each vertex gets its parts in the order of the
*           serial loop.  Elements between bands are calculated once for each.
*
*           Gradients.  A method can reach any vertex, so there are no lists
*           by band.  The threads save the gradients that they find, by run
*           and by band of the vertex; see save_gradient().  Then a thread
*           takes a band and adds what was saved for it in the order of the
*           runs, which is the order of the serial loop.
*           Hessians of quantities are saved in the same way, by band of rows;
*           see add_saved_blocks().
*           Products.  For sums that have to keep the digits of the serial
*           loop, the threads save each number with save_product(), and the
*           main thread adds them in the order of the runs, which is again
*           that of the serial loop; see add_products().
*
*  Use:     In the thread that runs commands:
*
*             runs_begin(type);
*             FOR_ALL_RUNS(action)   in this thread, or thread_launch() of a
*                                    task with such a loop, which also does
*                                    the two other calls
*             runs_finish();
*
*           Within the loop, add_total_area(), add_total_energy(),
*           add_body_volume() and run_add_method() add to the run.  Outside
*           of it, the first three add to the totals as they always did.  A
*           formula may start another pass from within a run.
*
*  Memory:  From malloc(), since these buffers outlive a surface, and worker
*           threads extend theirs.
*
*  Switches: EVOLVER_LEGACY_ORDER=1  one thread adds in the order used before
*                    there were runs.  No effect on more threads.
*           EVOLVER_THREAD_LIMIT=n  surfaces with fewer than n elements
*                    (vertices, edges, facets) use one thread; see
*                    threads_choose().  0 for checks of the threads on
*                    small surfaces.
*/

#include "include.h"

#define RUN_DEPTH 4      /* passes within passes */

/* Slots: 0 energy, 1 area, then method instances, then bodies */
#define SLOT_ENERGY  0
#define SLOT_AREA    1
#define SLOT_METHODS 2

struct run_place { struct run_sums *sums; int first; int count; };

static int thread_limit = -1;  /* EVOLVER_THREAD_LIMIT, or -1 */

static struct run_pass passes[RUN_DEPTH];
static struct run_place *places[RUN_DEPTH]; /* where the parts of a run are */
static int places_alloc[RUN_DEPTH];
static int body_slot[RUN_DEPTH];
static struct run_sums main_sums[RUN_DEPTH];
#ifdef THREADS
static struct run_sums worker_sums[MAXPROCS];
#endif

struct run_list { element_id *id; int alloc; int count; int max_ord; long stamp; };
static struct run_list lists[NUMELEMENTS];

#ifdef _MSC_VER
#define TAKE_NEXT(p) (InterlockedIncrement(p)-1)
#else
#define TAKE_NEXT(p) __atomic_fetch_add(p,1,__ATOMIC_RELAXED)
#endif

static void grow(void **block, size_t bytes)
{ void *p = realloc(*block,bytes ? bytes : 1);
  if ( p == NULL )
    kb_error(8783,"Out of memory for the lists of a pass over the elements.\n",
      UNRECOVERABLE);
  *block = p;
}

/*****************************************************************
*
*  functions: runs_init(), runs_forget(), runs_abort()
*
*  purpose:  Read EVOLVER_LEGACY_ORDER, once at startup.  Make all lists
*            anew at their next use.  End all passes, after an error.
*/

void runs_init(void)
{ char *mode = getenv("EVOLVER_LEGACY_ORDER");
  canonical_order = !( mode && (strcmp(mode,"1") == 0) );
#ifdef MPI_EVOLVER
  canonical_order = 0;
#endif
  mode = getenv("EVOLVER_THREAD_LIMIT");
  thread_limit = ( mode && *mode ) ? atoi(mode) : -1;
} /* end runs_init() */

/*****************************************************************
*
*  functions: starts_pass(), formulas_start_pass()
*
*  purpose:  Whether a formula of the model reads the value of a quantity or
*            method, or the volume of a body.  If that is out of date, its
*            evaluation starts a pass over the elements, which a worker thread
*            cannot do: passes begin and end in the main thread.  Compound
*            quantities are left out, as the main thread evaluates them.
*/

#ifdef THREADS
#define CALL_DEPTH 10  /* of functions; deeper ones count as reading */

static int starts_pass(struct expnode *ex, int depth)
{ struct treenode *node;

  if ( (ex == NULL) || (ex->start == NULL) || (ex->root == NULL) ) return 0;
  if ( depth > CALL_DEPTH ) return 1;
  for ( node = ex->start+1 ; node <= ex->root ; node++ )
    switch ( node->type )
    { case PUSHQVALUE_NODE:
      case PUSHMVALUE_NODE:
      case VOLUME_NODE:
      case GET_VOLUME_NODE:
        return 1;
      case FUNCTION_CALL_NODE:
      case PROCEDURE_CALL_NODE:
        if ( starts_pass(&globals(node->op1.name_id)->value.proc,depth+1) )
          return 1;
        break;
    }
  return 0;
} /* end starts_pass() */

static int formulas_start_pass(void)
{ int i,j;

  for ( i = 0 ; i < web.maxcon ; i++ )
  { struct constraint *con = GETCONSTR(i);
    if ( !(con->attr & IN_USE) ) continue;
    if ( starts_pass(con->formula,0) ) return 1;
    for ( j = 0 ; j < MAXCONCOMP ; j++ )
      if ( starts_pass(con->envect[j],0) || starts_pass(con->convect[j],0) )
        return 1;
  }
  for ( i = 0 ; i < web.bdrymax ; i++ )
  { struct boundary *bdry = web.boundaries + i;
    if ( !(bdry->attr & IN_USE) ) continue;
    for ( j = 0 ; j < MAXCOORD ; j++ )
      if ( starts_pass(bdry->coordf[j],0) || starts_pass(bdry->envect[j],0) ||
           starts_pass(bdry->convect[j],0) ) return 1;
  }
  for ( i = LOW_INST ; i < meth_inst_count ; i++ )
  { struct method_instance *mi = METH_INSTANCE(i);
    if ( mi->flags & Q_DELETED ) continue;
    for ( j = 0 ; j < MAXMEXPR ; j++ )
      if ( starts_pass(mi->expr[j],0) ) return 1;
  }
  /* functions of attributes, which any of the formulas may read */
  for ( i = 0 ; i < NUMELEMENTS ; i++ )
    for ( j = 0 ; j < web.skel[i].extra_count ; j++ )
      if ( starts_pass(&EXTRAS(i)[j].code,0) ) return 1;
  if ( web.metric_flag )
    for ( i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        if ( starts_pass(&web.metric[i][j],0) ) return 1;
  if ( mobility_flag && starts_pass(&mobility_formula,0) ) return 1;
  if ( mobility_tensor_flag )
    for ( i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        if ( starts_pass(&mobility_tensor[i][j],0) ) return 1;
  return 0;
} /* end formulas_start_pass() */
#endif

/*****************************************************************
*
*  function: threads_choose()
*
*  purpose:  Decide whether the next passes use the worker threads.  On a
*            small surface, waking and awaiting them takes longer than the
*            work.  The results are the same either way.  Called where
*            passes begin: iterate(), recalc(), hessian_fill().
*
*            The limits on vertices, edges and facets together are from
*            scripts/perf/threads.py --small.  There, 8 threads are about as
*            fast as one, and 16 need a larger surface.  Quantities take
*            longer for each element than the usual area and volume.
*
*            Models with formulas that can start a pass use one thread.
*/

void threads_choose(void)
{
#ifdef THREADS
  int limit = thread_limit;

  if ( !worker_threads || run_now || (GET_THREAD_DATA != &default_thread_data) )
    return;
  if ( limit < 0 )
    limit = (meth_inst_count > LOW_INST) ?
              ((worker_threads > 10) ? 125*worker_threads : 1250) :
              ((worker_threads > 12) ? 375*worker_threads : 4500);
  threadflag = (web.skel[VERTEX].count + web.skel[EDGE].count +
                  web.skel[FACET].count >= limit);
  if ( threadflag && formulas_start_pass() ) threadflag = 0;
#endif
} /* end threads_choose() */

#ifdef THREADS
/*****************************************************************
*
*  function: threads_for_text()
*
*  purpose:  How many threads shall write the text of so many elements.
*/

int threads_for_text(int elements)
{ int limit = (thread_limit < 0) ? 4500 : thread_limit;

  if ( !worker_threads || run_now || (GET_THREAD_DATA != &default_thread_data)
         || (elements < limit) )
    return 1;
  return nprocs;
} /* end threads_for_text() */
#endif

static struct {
  int *owner;         /* band of each vertex, by ordinal, from 1 */
  int owner_alloc;
  int bands;
  int max_ord;
  long stamp;
  volatile long next; /* band to be taken */
  struct band_list
  { element_id *list;   /* the elements of band 1, of band 2, ... */
    int list_alloc;
    int *start;         /* in list, by band */
    int count;          /* of elements of the surface */
    long stamp;
  } of[FACET+1];        /* only EDGE and FACET are used */
  int type;             /* of the present loop */
  void (*action)(element_id);
} force;
static void (*vertex_action)(vertex_id);  /* of the present vertex_loop() */

void runs_forget(void)
{ int type;
  for ( type = 0 ; type < NUMELEMENTS ; type++ ) lists[type].stamp = -1;
  force.stamp = -1;
  force.of[EDGE].stamp = force.of[FACET].stamp = -1;
} /* end runs_forget() */

void runs_abort(void)
{ int i;
  for ( i = 0 ; i < RUN_DEPTH ; i++ ) main_sums[i].open = 0;
  run_now = NULL;
  default_thread_data.sums = NULL;
} /* end runs_abort() */

/*****************************************************************
*
*  function: run_list_ready()
*
*  purpose:  The elements of a type in the order of FOR_ALL_ELEMENTS.
*/

static element_id *run_list_ready(int type, int *count)
{ struct run_list *ls = lists + type;
  element_id id;

  if ( mesh_cache_current() && ((type == FACET) || (type == EDGE)) )
  { *count = (type == FACET) ? mesh_facet_count : mesh_edge_count;
    return (type == FACET) ? mesh_facet_order : mesh_edge_order;
  }
  if ( (ls->stamp != top_timestamp) || (ls->max_ord != web.skel[type].max_ord)
       || (ls->count != web.skel[type].count) )
  { PERF_BEGIN(PERF_PARTITION);
    ls->stamp = -1;
    if ( web.skel[type].max_ord + 1 > ls->alloc )
    { ls->alloc = web.skel[type].max_ord + 1 + web.skel[type].max_ord/4;
      grow((void**)&ls->id,ls->alloc*sizeof(element_id));
    }
    ls->count = 0;
    FOR_ALL_ELEMENTS(type,id) ls->id[ls->count++] = id;
    ls->max_ord = web.skel[type].max_ord;
    ls->stamp = top_timestamp;
    PERF_END(PERF_PARTITION);
  }
  *count = ls->count;
  return ls->id;
} /* end run_list_ready() */

#ifdef THREADS
/* Gradients that the threads have saved */
struct saved_gradient { vertex_id v_id; int quant; REAL f[MAXCOORD]; };
#define GRADIENT_SIZE ((int)(sizeof(struct saved_gradient)/sizeof(REAL)))
/* Head of a block that a thread has saved; its numbers follow */
struct saved_block { int row; int col; short rows; short cols; int place; };
#define SAVED_HEAD \
  ((int)((sizeof(struct saved_block)+sizeof(REAL)-1)/sizeof(REAL)))
struct shelf { REAL *part; int count; int alloc; /* in REALs */
               int calls; /* number of saved blocks that need a place */ };
static struct {
  struct shelf *shelf[MAXPROCS];   /* of each thread, by band */
  int shelf_alloc[MAXPROCS];
  int bands;
  int span;           /* number of vertices in a band, by ordinal, or of
                         rows of the Hessian */
  int runs;
  int *worker;        /* which thread did a run, or -1 */
  int *before;        /* the run that this thread did before it, or -1 */
  int last[MAXPROCS]; /* run of each thread, or -1 */
  int *end;           /* of a run in the shelves of its thread, by run and band */
  int runs_alloc;
  size_t end_alloc;
  volatile long next; /* band to be taken */
  struct linsys *S;   /* where the saved blocks go */
  REAL *rhs;
  volatile int differ; /* whether blocks are not those of the last Hessian */
} shelves;

/* Numbers that the threads have saved */
struct product { int row; int col; REAL value; };
static struct { struct product *part; int count; int alloc; int done;
                char apart[THREADS_APART]; } products[MAXPROCS];
static struct product_run { int worker; int first; int end; } *product_runs;
static int product_runs_count;
static int product_runs_alloc;

/* The runs that each thread takes first.  They are the same ones in every
   pass, so most of what it needs is still in the memory of its processor. */
static struct { volatile long next; long end; char apart[THREADS_APART]; }
  turns[MAXPROCS];

static void shelve_run(struct thread_data *data, int n)
{ int b;
  for ( b = 0 ; b < shelves.bands ; b++ )
    shelves.end[(size_t)n*shelves.bands+b] = shelves.shelf[data->worker_id][b].count;
  shelves.worker[n] = data->worker_id;
  shelves.before[n] = shelves.last[data->worker_id];
  shelves.last[data->worker_id] = n;
} /* end shelve_run() */
#endif

static void sums_ready(struct run_sums *s, int slots)
{ if ( slots > s->slots )
  { slots += slots/4;
    grow((void**)&s->now,slots*sizeof(struct run_part));
    grow((void**)&s->touched,slots*sizeof(int));
    grow((void**)&s->mark,slots*sizeof(long));
    memset((char*)s->mark,0,slots*sizeof(long));
    s->serial = 0;
    s->slots = slots;
  }
  s->open = 0;
  s->part_count = 0;
} /* end sums_ready() */

/*****************************************************************
*
*  function: runs_begin()
*
*  purpose:  Prepare a pass over the elements of a type.
*/

void runs_begin(int type)
{ int depth = run_now ? (int)(run_now - passes) + 1 : 0;
  struct run_pass *p;
  int k,slots;

  if ( depth >= RUN_DEPTH )
    kb_error(8784,"Formulas start too many passes over the elements within each other.\n",
      RECOVERABLE);
  p = passes + depth;
  p->list = run_list_ready(type,&p->count);
  p->runs = (p->count + RUN_LENGTH - 1)/RUN_LENGTH;
  p->next = 0;
  p->shelves = 0;
  p->products = 0;
  p->prefetch = (web.representation == SOAPFILM) && mesh_cache_current();
  if ( p->runs > places_alloc[depth] )
  { places_alloc[depth] = p->runs + p->runs/4;
    grow((void**)&places[depth],places_alloc[depth]*sizeof(struct run_place));
  }
  for ( k = 0 ; k < p->runs ; k++ ) places[depth][k].count = 0;

  body_slot[depth] = SLOT_METHODS + meth_inst_count;
  slots = body_slot[depth] + web.skel[BODY].max_ord + 1;
  sums_ready(main_sums+depth,slots);
  main_sums[depth].body_slot = body_slot[depth];
  default_thread_data.sums = main_sums + depth;
#ifdef THREADS
  if ( threadflag )
    for ( k = 0 ; k < nprocs ; k++ )
    { sums_ready(worker_sums+k,slots);
      worker_sums[k].body_slot = body_slot[depth];
      thread_data_ptrs[k]->sums = worker_sums + k;
      turns[k].next = (long)((long long)p->runs*k/nprocs);
      turns[k].end = (long)((long long)p->runs*(k+1)/nprocs);
    }
#endif
  run_now = p;
} /* end runs_begin() */

/*****************************************************************
*
*  functions: run_open(), run_close()
*
*  purpose:  Take the next run, and return its number or -1.  Keep the sums
*            of a run.
*/

int run_open(struct thread_data *data)
{ long n;

#ifdef THREADS
  if ( data->task_running )
  { int k,w = data->worker_id;
    for ( k = 0 ; ; k++ )  /* its own runs, then those left by others */
    { if ( k == nprocs ) return -1;
      if ( turns[w].next < turns[w].end )
      { n = TAKE_NEXT(&turns[w].next);
        if ( n < turns[w].end ) break;
      }
      if ( ++w == nprocs ) w = 0;
    }
  }
  else
#endif
  { n = TAKE_NEXT(&run_now->next);
    if ( n >= run_now->runs ) return -1;
  }
  data->sums->serial++;
  data->sums->touch_count = 0;
  data->sums->energy = data->sums->energy_rest = 0.0;
  data->sums->area = data->sums->area_rest = 0.0;
  data->sums->open = 1;
  return (int)n;
} /* end run_open() */

/* The sum with what rounding lost, which is not a number if the sum is infinite. */
static REAL run_total(REAL sum, REAL rest)
{ return (rest - rest == 0.0) ? sum + rest : sum;
}

void run_close(struct thread_data *data, int n)
{ struct run_sums *s = data->sums;
  struct run_place *place = places[run_now-passes] + n;
  int k;

  s->open = 0;
#ifdef THREADS
  if ( run_now->shelves ) shelve_run(data,n);
  if ( run_now->products )
  { int w = data->worker_id;
    product_runs[n].first = products[w].done;
    product_runs[n].end = products[w].done = products[w].count;
    product_runs[n].worker = w;
  }
#endif
  if ( s->part_count + s->touch_count + 2 > s->part_alloc )
  { s->part_alloc = 2*(s->part_count + s->touch_count) + 100;
    grow((void**)&s->part,s->part_alloc*sizeof(struct run_part));
  }
  place->sums = s;
  place->first = s->part_count;
  for ( k = 0 ; k < s->touch_count ; k++ )
  { s->part[s->part_count] = s->now[s->touched[k]];
    s->part[s->part_count].sum = run_total(s->part[s->part_count].sum,
                                           s->part[s->part_count].rest);
    s->part_count++;
  }
  if ( s->energy != 0.0 )
  { s->part[s->part_count].slot = SLOT_ENERGY;
    s->part[s->part_count++].sum = run_total(s->energy,s->energy_rest);
  }
  if ( s->area != 0.0 )
  { s->part[s->part_count].slot = SLOT_AREA;
    s->part[s->part_count++].sum = run_total(s->area,s->area_rest);
  }
  place->count = s->part_count - place->first;  /* last, since an error leaves it 0 */
} /* end run_close() */

/*****************************************************************
*
*  function: runs_finish()
*
*  purpose:  Add the sums of the runs to the totals, in the order of the
*            runs, and end the pass.
*/

void runs_finish(void)
{ int depth = (int)(run_now - passes);
  int n,k;

  for ( n = 0 ; n < run_now->runs ; n++ )
  { struct run_place *place = places[depth] + n;
    struct run_part *part;
    if ( place->count == 0 ) continue;
    part = place->sums->part + place->first;
    for ( k = 0 ; k < place->count ; k++,part++ )
    { if ( part->slot >= body_slot[depth] )
      { struct body *b = (struct body *)
                       web.skel[BODY].ibase[part->slot - body_slot[depth]];
        binary_tree_add(b->volume_addends,part->sum);
        b->abstotal += part->abstotal;
      }
      else if ( part->slot >= SLOT_METHODS )
      { struct method_instance *mi = METH_INSTANCE(part->slot - SLOT_METHODS);
        binary_tree_add(mi->value_addends,part->sum);
        mi->abstotal += part->abstotal;
      }
      else binary_tree_add(part->slot == SLOT_ENERGY ?
               web.total_energy_addends : web.total_area_addends,part->sum);
    }
  }
  run_now = depth ? run_now - 1 : NULL;
  default_thread_data.sums = depth ? main_sums + depth - 1 : NULL;
} /* end runs_finish() */

/*****************************************************************
*
*  function: run_add_method()
*
*  purpose:  Add to a method instance in a run.  For the energy, the area and
*            bodies see proto.h.
*/

void run_add_method(struct thread_data *data, int method, REAL value)
{ run_add(data->sums,SLOT_METHODS + method,value);
} /* end run_add_method() */

#ifdef THREADS
/*****************************************************************
*
*  function: force_bands_ready()
*
*  purpose:  Give each vertex to a band and make the lists of facets.  Which
*            band has a vertex does not matter for the forces, only for the
*            number of facets on the lists of several bands.  So the bands
*            are slices of the surface, with equal numbers of vertices, by a
*            coordinate that is not along any likely symmetry plane.
*/

/* The bands that a facet or edge touches; returns their number. */
static int touched_bands(int type, element_id id, int *band)
{ vertex_id v[FACET_CTRL];
  int quadratic = (web.modeltype == QUADRATIC);
  int i,k,places = 0,count = 0;

  if ( type == EDGE )
  { v[places++] = get_edge_tailv(id);
    v[places++] = get_edge_headv(id);
    if ( quadratic ) v[places++] = get_edge_midv(id);
  }
  else if ( !quadratic && mesh_cache_current() )
  { mesh_get_facet_verts(id,v);
    places = FACET_VERTS;
  }
  else
  { facetedge_id fe = get_facet_fe(id);
    for ( i = 0 ; i < FACET_EDGES ; i++, fe = get_next_edge(fe) )
    { v[places++] = get_fe_tailv(fe);
      if ( quadratic ) v[places++] = get_fe_midv(fe);
    }
  }
  for ( i = 0 ; i < places ; i++ )
  { int b = force.owner[loc_ordinal(v[i])];
    for ( k = 0 ; k < count && band[k] != b ; k++ ) ;
    if ( k == count ) band[count++] = b;
  }
  return count;
} /* end touched_bands() */

/* Give each vertex to a band.  The vertices are sorted into many thin slices,
   and stay in the order of FOR_ALL_VERTICES within a slice. */
#define SLICES 8192

static void vertex_bands_ready(void)
{ static REAL slant[4] = { 0.123458010988482,1.087072702850924,
                           0.827769070277524,0.462988927027 };
  static int slice_rank[SLICES];
  REAL *place = NULL;
  REAL low = 0.0, high = 0.0;
  double scale;
  vertex_id v_id;
  int i,n,rank,count = 0;

  if ( (force.stamp == top_timestamp) &&
       (force.max_ord == web.skel[VERTEX].max_ord) ) return;
  force.stamp = force.of[EDGE].stamp = force.of[FACET].stamp = -1;
  force.bands = 2*nprocs;  /* so that a slow processor can do fewer */
  force.max_ord = web.skel[VERTEX].max_ord;
  if ( force.max_ord + 1 > force.owner_alloc )
  { force.owner_alloc = force.max_ord + 1 + force.max_ord/4;
    grow((void**)&force.owner,force.owner_alloc*sizeof(int));
  }
  grow((void**)&place,(force.max_ord+1)*sizeof(REAL));
  FOR_ALL_VERTICES(v_id)
  { REAL *x = get_coord(v_id);
    REAL sum = 0.0;
    for ( i = 0 ; i < SDIM ; i++ ) sum += slant[i%4]*x[i];
    if ( !count || (sum < low) ) low = sum;
    if ( !count || (sum > high) ) high = sum;
    place[count++] = sum;
  }
  scale = (SLICES-1)/(double)(high-low);
  if ( !((scale > 0.0) && (scale < 1e300)) ) scale = 0.0;

  /* the slice of each, how many are in each, and the rank of its first */
  memset((char*)slice_rank,0,sizeof(slice_rank));
  n = 0;
  FOR_ALL_VERTICES(v_id)
  { double t = (double)(place[n++]-low)*scale;
    i = ((t > 0.0) && (t < SLICES)) ? (int)t : 0;
    force.owner[loc_ordinal(v_id)] = i;
    slice_rank[i]++;
  }
  for ( i = rank = 0 ; i < SLICES ; i++ )
  { n = slice_rank[i];
    slice_rank[i] = rank;
    rank += n;
  }
  FOR_ALL_VERTICES(v_id)
  { int *owner = force.owner + loc_ordinal(v_id);
    *owner = 1 + (int)((long long)(slice_rank[*owner]++)*force.bands/count);
  }
  free(place);
  force.stamp = top_timestamp;
} /* end vertex_bands_ready() */

void force_bands_ready(void)
{ struct band_list *ls = force.of + force.type;
  int *fill = NULL;
  int *only = NULL;    /* the band of each element, or 0 if several */
  int band[FACET_CTRL];
  element_id *elements;
  int count,total = 0;
  int i,k,n;

  force.next = 0;
  elements = run_list_ready(force.type,&count);
  if ( (force.stamp == top_timestamp) && (ls->stamp == top_timestamp) &&
       (ls->count == count) &&
       (force.max_ord == web.skel[VERTEX].max_ord) ) return;

  PERF_BEGIN(PERF_PARTITION);
  vertex_bands_ready();
  ls->stamp = -1;
  ls->count = count;
  grow((void**)&ls->start,(force.bands+2)*sizeof(int));
  for ( i = 0 ; i <= force.bands+1 ; i++ ) ls->start[i] = 0;
  grow((void**)&only,count*sizeof(int));
  for ( n = 0 ; n < count ; n++ )
  { k = touched_bands(force.type,elements[n],band);
    only[n] = (k == 1) ? band[0] : 0;
    total += k;
    while ( k > 0 ) ls->start[band[--k]+1]++;
  }
  for ( i = 1 ; i <= force.bands+1 ; i++ ) ls->start[i] += ls->start[i-1];
  if ( total > ls->list_alloc )
  { ls->list_alloc = total + total/4;
    grow((void**)&ls->list,ls->list_alloc*sizeof(element_id));
  }
  grow((void**)&fill,(force.bands+2)*sizeof(int));
  memcpy((char*)fill,(char*)ls->start,(force.bands+2)*sizeof(int));
  for ( n = 0 ; n < count ; n++ )
  { if ( only[n] )
    { ls->list[fill[only[n]]++] = elements[n];
      continue;
    }
    k = touched_bands(force.type,elements[n],band);
    while ( k > 0 ) ls->list[fill[band[--k]]++] = elements[n];
  }
  free(fill);
  free(only);
  ls->stamp = top_timestamp;
  if ( perf_enabled && (force.type == FACET) )
    perf_set_counter(PERF_SHARED_FACETS,total-count);
  PERF_END(PERF_PARTITION);
} /* end force_bands_ready() */

/*****************************************************************
*
*  function: thread_band_loop()
*
*  purpose:  One thread's part of band_loop().
*/

void thread_band_loop(void)
{ struct thread_data *data = GET_THREAD_DATA;
  struct band_list *ls = force.of + force.type;
  void (*action)(element_id) = force.action;
  int n,i;

  while ( (n = (int)TAKE_NEXT(&force.next) + 1) <= force.bands )
  { data->force_band = n;
    for ( i = 0 ; i < MAXCOORD ; i++ ) data->spare_force[i] = 0.0;
    for ( i = ls->start[n] ; i < ls->start[n+1] ; i++ )
    { if ( force.type == EDGE )
        data->band_guest = force.owner[loc_ordinal(get_edge_tailv(ls->list[i]))] != n;
      (*action)(ls->list[i]);
    }
  }
  data->force_band = data->band_guest = 0;
} /* end thread_band_loop() */

void thread_vertex_loop(void)
{ void (*action)(vertex_id) = vertex_action;
  FOR_ALL_RUNS((*action)(*idptr))
} /* end thread_vertex_loop() */
#endif

/*****************************************************************
*
*  function: band_loop()
*
*  purpose:  Do something for all facets or edges, with several threads if
*            there are any.  It may add to vertices, but only to owned_force()
*            or if owned_vertex(), and may set numbers of the element itself.
*            The vertices get their parts in the order of the serial loop.
*/

void band_loop(int type, void (*action)(element_id))
{ element_id id;

#ifdef THREADS
  if ( threadflag )
  { force.type = type;
    force.action = action;
    thread_launch(TH_BAND_LOOP,type);
    return;
  }
#endif
  if ( mesh_cache_current() && (type == FACET) )
    MESH_FOR_ALL_FACETS(id,(*action)(id))
  else if ( mesh_cache_current() && (type == EDGE) )
    MESH_FOR_ALL_EDGES(id,(*action)(id))
  else
    FOR_ALL_ELEMENTS(type,id) (*action)(id);
} /* end band_loop() */

/*****************************************************************
*
*  function: vertex_loop()
*
*  purpose:  Do something for all vertices, with several threads if there are
*            any.  It must write to this vertex only.
*/

void vertex_loop(void (*action)(vertex_id))
{ vertex_id v_id;

#ifdef THREADS
  if ( threadflag )
  { vertex_action = action;
    thread_launch(TH_VERTEX_LOOP,VERTEX);
    return;
  }
#endif
  FOR_ALL_VERTICES(v_id) (*action)(v_id);
} /* end vertex_loop() */

#ifdef THREADS
/*****************************************************************
*
*  function: owned_force()
*
*  purpose:  Where to add to the force of a vertex: get_force(), or a place
*            to throw it away, if another band does it.
*/

REAL *owned_force(vertex_id v_id)
{ struct thread_data *data = GET_THREAD_DATA;
  if ( data->force_band && (force.owner[loc_ordinal(v_id)] != data->force_band) )
    return data->spare_force;
  return get_force(v_id);
} /* end owned_force() */

/* Whether this thread is to add to a vertex */
int owned_vertex(vertex_id v_id)
{ struct thread_data *data = GET_THREAD_DATA;
  return !data->force_band || (force.owner[loc_ordinal(v_id)] == data->force_band);
} /* end owned_vertex() */

/*****************************************************************
*
*  function: shelves_ready()
*
*  purpose:  Prepare a pass that saves gradients or blocks, after
*            runs_begin().
*/

static void shelves_ready(int places /* vertices or rows */)
{ int i,n;

  shelves.next = 0;
  shelves.runs = run_now->runs;
  shelves.bands = 2*nprocs;  /* so that a slow processor can do fewer */
  shelves.span = places/shelves.bands + 1;
  if ( shelves.runs > shelves.runs_alloc )
  { shelves.runs_alloc = shelves.runs + shelves.runs/4;
    grow((void**)&shelves.worker,shelves.runs_alloc*sizeof(int));
    grow((void**)&shelves.before,shelves.runs_alloc*sizeof(int));
  }
  if ( (size_t)shelves.runs*shelves.bands > shelves.end_alloc )
  { shelves.end_alloc = (size_t)shelves.runs_alloc*shelves.bands;
    grow((void**)&shelves.end,shelves.end_alloc*sizeof(int));
  }
  for ( n = 0 ; n < shelves.runs ; n++ ) shelves.worker[n] = -1;
  for ( i = 0 ; i < nprocs ; i++ )
  { shelves.last[i] = -1;
    if ( shelves.bands > shelves.shelf_alloc[i] )
    { grow((void**)&shelves.shelf[i],shelves.bands*sizeof(struct shelf));
      memset((char*)(shelves.shelf[i]+shelves.shelf_alloc[i]),0,
        (shelves.bands-shelves.shelf_alloc[i])*sizeof(struct shelf));
      shelves.shelf_alloc[i] = shelves.bands;
    }
    for ( n = 0 ; n < shelves.bands ; n++ )
      shelves.shelf[i][n].count = shelves.shelf[i][n].calls = 0;
  }
  run_now->shelves = 1;
} /* end shelves_ready() */

void gradient_shelves_ready(void)
{ shelves_ready(web.skel[VERTEX].max_ord);
} /* end gradient_shelves_ready() */

static void shelf_grow(struct shelf *s, int more)
{ s->alloc = 2*s->alloc + 1000 + more;
  grow((void**)&s->part,s->alloc*sizeof(REAL));
} /* end shelf_grow() */

/*****************************************************************
*
*  function: save_gradient()
*
*  purpose:  Keep c times a gradient for a vertex, to be added to
*            gradient_place(v_id,quant).
*/

void save_gradient(struct thread_data *data, vertex_id v_id, int quant,
  REAL *grad, REAL c)
{ struct shelf *s = shelves.shelf[data->worker_id] + loc_ordinal(v_id)/shelves.span;
  struct saved_gradient *p;
  int i;

  if ( s->count + GRADIENT_SIZE > s->alloc ) shelf_grow(s,GRADIENT_SIZE);
  p = (struct saved_gradient *)(s->part + s->count);
  s->count += GRADIENT_SIZE;
  p->v_id = v_id;
  p->quant = quant;
  for ( i = 0 ; i < SDIM ; i++ ) p->f[i] = c*grad[i];
} /* end save_gradient() */

/*****************************************************************
*
*  function: thread_add_gradients()
*
*  purpose:  One thread's part of adding the saved gradients.
*/

/* What run n has saved for band b.  Returns 0 if nothing. */
static int shelf_part(int n, int b, REAL **start, REAL **end)
{ int w = shelves.worker[n];
  int before = shelves.before[n];
  REAL *part;

  if ( w < 0 ) return 0;
  part = shelves.shelf[w][b].part;
  *end = part + shelves.end[(size_t)n*shelves.bands+b];
  *start = (before < 0) ? part
                : part + shelves.end[(size_t)before*shelves.bands+b];
  return *start < *end;
} /* end shelf_part() */

void thread_add_gradients(void)
{ int b,n,i;
  REAL *at,*end;

  while ( (b = (int)TAKE_NEXT(&shelves.next)) < shelves.bands )
    for ( n = 0 ; n < shelves.runs ; n++ )
    { if ( !shelf_part(n,b,&at,&end) ) continue;
      for ( ; at < end ; at += GRADIENT_SIZE )
      { struct saved_gradient *p = (struct saved_gradient *)at;
        REAL *f = gradient_place(p->v_id,p->quant);
        for ( i = 0 ; i < SDIM ; i++ ) f[i] += p->f[i];
      }
    }
} /* end thread_add_gradients() */

/*****************************************************************
*
*  functions: block_shelves_ready(), save_block()
*
*  purpose:  Say where the blocks of the next TH_MULTI_QUANT_HESS go, before
*            its launch.  Give a worker a block of zeros instead of the one
*            of sp_block_place(), or with col = -1 instead of a part of the
*            right hand side.  Valid until the next call.
*/

void block_shelves_ready(struct linsys *S, REAL *rhs)
{ shelves.S = S;
  shelves.rhs = rhs;
} /* end block_shelves_ready() */

void row_shelves_ready(void)
{ shelves_ready(shelves.S->A_rows);
} /* end row_shelves_ready() */

#define NEEDS_PLACE(row,col) (((col) >= 0) && \
         (((col) < shelves.S->A_rows) || !shelves.S->con_columns))

REAL *save_block(struct thread_data *data, int row, int col, int rows, int cols)
{ struct shelf *s = shelves.shelf[data->worker_id] + row/shelves.span;
  struct saved_block *p;
  REAL *values;
  int i,count = rows*cols;

  if ( s->count + SAVED_HEAD + count > s->alloc )
    shelf_grow(s,SAVED_HEAD + count);
  p = (struct saved_block *)(s->part + s->count);
  s->count += SAVED_HEAD + count;
  p->row = row;  p->col = col;
  p->rows = (short)rows;  p->cols = (short)cols;
  if ( NEEDS_PLACE(row,col) ) s->calls++;
  values = (REAL*)p + SAVED_HEAD;
  for ( i = 0 ; i < count ; i++ ) values[i] = 0.0;
  return values;
} /* end save_block() */

/*****************************************************************
*
*  functions: add_saved_blocks(), thread_match_blocks(), thread_add_blocks()
*
*  purpose:  Add the saved blocks to the Hessian and its right hand side.
*            First each block gets its place.  The blocks go band by band
*            and in the order of the runs, so on an unchanged mesh they
*            repeat the list of the last Hessian (see sp_keep_blocks()), and
*            the threads only compare.  Else the main thread makes or finds
*            them.  Then the threads add, each to the rows of its bands.
*            Since a block has only rows of one band, each number gets its
*            parts in the order of the serial loop.
*/

#define FOR_SAVED_BLOCKS(b,p) \
  for ( n = 0 ; n < shelves.runs ; n++ ) \
    if ( shelf_part(n,b,&at,&end) ) \
      for ( ; (at < end) && ((p = (struct saved_block *)at) != NULL) ; \
              at += SAVED_HEAD + p->rows*p->cols )

/* The number of blocks before those of band b that need a place */
static int calls_before(int b)
{ int i,k,count = 0;
  for ( i = 0 ; i < nprocs ; i++ )
    for ( k = 0 ; k < b ; k++ ) count += shelves.shelf[i][k].calls;
  return count;
} /* end calls_before() */

void add_saved_blocks(void)
{ struct linsys *S = shelves.S;
  struct saved_block *p;
  REAL *at,*end;
  int b,n;
  int calls = calls_before(shelves.bands);

  if ( calls )
  { shelves.next = 0;
    shelves.differ = !S->place_count || (hess_reuse_mode == HESS_REUSE_CHECK);
    if ( !shelves.differ ) thread_launch(TH_MATCH_BLOCKS,0);
    if ( !shelves.differ ) S->place_at += calls;
    else
      for ( b = 0 ; b < shelves.bands ; b++ )
        FOR_SAVED_BLOCKS(b,p)
          if ( NEEDS_PLACE(p->row,p->col) )
          { REAL *spot = sp_block_place(S,p->row,p->col,p->rows,p->cols);
            p->place = (int)(spot - S->block_values);
          }
  }
  shelves.next = 0;
  thread_launch(TH_ADD_BLOCKS,0);
} /* end add_saved_blocks() */

void thread_match_blocks(void)
{ struct saved_block *p;
  REAL *at,*end;
  int b,n;

  while ( (b = (int)TAKE_NEXT(&shelves.next)) < shelves.bands )
  { int call = calls_before(b);
    FOR_SAVED_BLOCKS(b,p)
    { if ( shelves.differ ) return;
      if ( !NEEDS_PLACE(p->row,p->col) ) continue;
      p->place = sp_block_again(shelves.S,call++,p->row,p->col,p->rows,p->cols);
      if ( p->place < 0 ) shelves.differ = 1;
    }
  }
} /* end thread_match_blocks() */

void thread_add_blocks(void)
{ struct linsys *S = shelves.S;
  struct saved_block *p;
  REAL *at,*end;
  int b,n,i;

  while ( (b = (int)TAKE_NEXT(&shelves.next)) < shelves.bands )
    FOR_SAVED_BLOCKS(b,p)
    { REAL *values = at + SAVED_HEAD;
      if ( p->col < 0 )
        for ( i = 0 ; i < p->rows ; i++ ) shelves.rhs[p->row+i] += values[i];
      else if ( NEEDS_PLACE(p->row,p->col) )
      { REAL *spot = S->block_values + p->place;
        int count = p->rows*p->cols;
        for ( i = 0 ; i < count ; i++ ) spot[i] += values[i];
      }
      else
      { REAL *spot = S->con_columns + p->row*S->con_count + p->col - S->A_rows;
        for ( i = 0 ; i < p->rows ; i++, spot += S->con_count )
          *spot += values[i];
      }
    }
} /* end thread_add_blocks() */

/*****************************************************************
*
*  functions: products_ready(), save_product(), add_products()
*
*  purpose:  Prepare a pass that saves numbers, after runs_begin().  Keep a
*            number in a worker thread.  Give all of them to a function, in
*            the main thread and in the order of the serial loop.
*/

void products_ready(void)
{ int i;

  product_runs_count = run_now->runs;
  if ( product_runs_count > product_runs_alloc )
  { product_runs_alloc = product_runs_count + product_runs_count/4;
    grow((void**)&product_runs,product_runs_alloc*sizeof(struct product_run));
  }
  for ( i = 0 ; i < product_runs_count ; i++ )
    product_runs[i].first = product_runs[i].end = product_runs[i].worker = 0;
  for ( i = 0 ; i < nprocs ; i++ ) products[i].count = products[i].done = 0;
  run_now->products = 1;
} /* end products_ready() */

void save_product(struct thread_data *data, int row, int col, REAL value)
{ int w = data->worker_id;
  struct product *p;

  if ( products[w].count >= products[w].alloc )
  { products[w].alloc = 2*products[w].alloc + 1000;
    grow((void**)&products[w].part,products[w].alloc*sizeof(struct product));
  }
  p = products[w].part + products[w].count++;
  p->row = row;
  p->col = col;
  p->value = value;
} /* end save_product() */

#define PRODUCTS_AHEAD 128

void add_products(void (*add)(int,int,REAL))
{ int n,k;

  for ( n = 0 ; n < product_runs_count ; n++ )
  { struct product *part = products[product_runs[n].worker].part;
    for ( k = product_runs[n].first ; k < product_runs[n].end ; k++ )
    { /* they are in the memory of another processor */
      if ( (k & 3) == 0 ) MESH_PREFETCH(part+k+PRODUCTS_AHEAD);
      (*add)(part[k].row,part[k].col,part[k].value);
    }
  }
} /* end add_products() */

/*****************************************************************
*
*  function: sum_products()
*
*  purpose:  Like add_products(), for products that are just added to the
*            number at place(row,col).  Quicker where most go to the same
*            place, as the sum does not go through memory each time.
*            Returns how many have the same row and column.
*/

int sum_products(REAL *(*place)(int,int))
{ REAL *spot = NULL;
  REAL sum = 0.0;
  int row = -1, col = -1;
  int n,k,diagonal = 0;

  for ( n = 0 ; n < product_runs_count ; n++ )
  { struct product *part = products[product_runs[n].worker].part;
    for ( k = product_runs[n].first ; k < product_runs[n].end ; k++ )
    { struct product *p = part + k;
      if ( (k & 3) == 0 ) MESH_PREFETCH(p+PRODUCTS_AHEAD);
      if ( (p->row != row) || (p->col != col) )
      { if ( spot ) *spot = sum;
        row = p->row;
        col = p->col;
        spot = (*place)(row,col);
        sum = *spot;
      }
      sum += p->value;
      diagonal += (row == col);
    }
  }
  if ( spot ) *spot = sum;
  return diagonal;
} /* end sum_products() */
#endif
