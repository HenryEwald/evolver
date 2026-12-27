/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/*****************************************************************
*
*  File: perfstat.c
*
*  Purpose: Time per engine phase, for performance work.  Off unless the
*           environment variable EVOLVER_PERF names a file; then a table
*           is appended to that file at exit:
*
*             phase <name> seconds <s> calls <n> self <s>
*             counter <name> <n>
*             end
*
*           "seconds" is wall time with the phases nested inside it.
*           "self" leaves out the time of nested phases, so the self times
*           of different phases can be added.  Only the main thread is
*           timed; work done in worker threads shows as THREAD_LAUNCH.
*/

#include "include.h"

#define PERF_DEPTH 100   /* nested phases */

/* Same order as the enums in extern.h */
static char *perf_phase_names[PERF_PHASES] = {
  "ITERATE", "LINE_SEARCH", "ENERGY", "FORCE", "QUANT_VALUE", "QUANT_GRAD",
  "QUANT_HESS", "PROJECT", "VOLFIX", "SAVE_RESTORE", "CONVERT", "MOVE",
  "CONTENT", "GAP", "FORMULA", "SOLVE_STEP", "HESS_FILL", "HESS_FACTOR",
  "HESS_SOLVE", "THREAD_LAUNCH", "PARTITION" };

static char *perf_counter_names[PERF_COUNTERS] = {
  "QUANT_PASSES", "CONTENT_PASSES", "ENERGY_PASSES", "TREE_WALKS", "TAPE_RUNS",
  "ELEMENTS_VISITED", "THREAD_LAUNCHES", "MEM_MUTEX", "WEB_LOCKS",
  "WEB_UNLOCKS", "SHARED_FACETS", "HESS_BLOCKS_KEPT", "HESS_PLACES_KEPT",
  "HESS_ORDER_KEPT" };

static char perf_path[1000];
static long long perf_total[PERF_PHASES];  /* clock ticks, nested included */
static long long perf_self[PERF_PHASES];   /* clock ticks, nested left out */
static long long perf_calls[PERF_PHASES];
static long long perf_counters[PERF_COUNTERS];
static int perf_open[PERF_PHASES];         /* times now on the stack */

static struct perf_frame
{ int phase;
  int repeats;       /* calls of the phase directly inside itself */
  long long start;
  long long nested;  /* ticks spent in phases inside this one */
} perf_stack[PERF_DEPTH];
static int perf_depth;     /* phases now open */
static int perf_overflow;  /* phases opened beyond PERF_DEPTH */

#ifdef WINTHREADS
static DWORD perf_thread;
#define ON_PERF_THREAD (GetCurrentThreadId() == perf_thread)
#elif defined(PTHREADS)
static pthread_t perf_thread;
#define ON_PERF_THREAD (pthread_equal(pthread_self(),perf_thread))
#else
#define ON_PERF_THREAD 1
#endif

/* Clock, in ticks */
static long long perf_clock(void)
{
#ifdef WIN32
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  return (long long)now.QuadPart;
#else
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC,&now);
  return 1000000000LL*now.tv_sec + now.tv_nsec;
#endif
}

static double perf_tick(void)  /* seconds per tick */
{
#ifdef WIN32
  LARGE_INTEGER freq;
  QueryPerformanceFrequency(&freq);
  return 1.0/(double)freq.QuadPart;
#else
  return 1e-9;
#endif
}

/* Close the innermost phase */
static void perf_pop(long long now)
{ struct perf_frame *f = perf_stack + --perf_depth;
  long long elapsed = now - f->start;

  perf_self[f->phase] += elapsed - f->nested;
  if ( --perf_open[f->phase] == 0 ) 
    perf_total[f->phase] += elapsed;
  if ( perf_depth > 0 ) 
    perf_stack[perf_depth-1].nested += elapsed;
}

/*****************************************************************
*
*  Function: perf_report()
*
*  Purpose:  Append the table to the file.  Runs at exit.
*/

static void perf_report(void)
{ FILE *fd;
  static char buffer[8192];  /* so parallel runs do not mix their lines */
  double tick = perf_tick();
  long long now = perf_clock();
  int i;

  while ( perf_depth > 0 ) perf_pop(now);
  perf_enabled = 0;
#ifdef THREADS
  perf_counters[PERF_WEB_LOCKS] = web_locks;
  perf_counters[PERF_WEB_UNLOCKS] = web_unlocks;
#endif

  fd = fopen(perf_path,"a");
  if ( fd == NULL )
  { fprintf(stderr,"Cannot write EVOLVER_PERF file %s\n",perf_path);
    return;
  }
  setvbuf(fd,buffer,_IOFBF,sizeof(buffer));
  for ( i = 0 ; i < PERF_PHASES ; i++ )
    fprintf(fd,"phase %s seconds %.6f calls %.0f self %.6f\n",
      perf_phase_names[i],perf_total[i]*tick,(double)perf_calls[i],
      perf_self[i]*tick);
  for ( i = 0 ; i < PERF_COUNTERS ; i++ )
    fprintf(fd,"counter %s %.0f\n",perf_counter_names[i],
      (double)perf_counters[i]);
  fprintf(fd,"end\n");
  fclose(fd);
} /* end perf_report() */

/*****************************************************************
*
*  Function: perf_init()
*
*  Purpose:  Turn timing on if EVOLVER_PERF is set.  Called once, by the
*            thread that runs commands.
*/

void perf_init(void)
{ char *path = getenv("EVOLVER_PERF");

  if ( (path == NULL) || (path[0] == '\0') ) return;
  if ( strlen(path) >= sizeof(perf_path) ) 
  { fprintf(stderr,"EVOLVER_PERF path is too long; no timing.\n");
    return;
  }
  strcpy(perf_path,path);
#ifdef WINTHREADS
  perf_thread = GetCurrentThreadId();
#elif defined(PTHREADS)
  perf_thread = pthread_self();
#endif
  if ( atexit(perf_report) == 0 )
    perf_enabled = 1;
} /* end perf_init() */

/*****************************************************************
*
*  Functions: perf_begin(), perf_end()
*
*  Purpose:  Open and close a phase.  Phases may nest, also in
*            themselves.  Use the macros PERF_BEGIN and PERF_END, which
*            cost one test when timing is off.
*/

void perf_begin(int phase)
{ struct perf_frame *f;

  if ( !ON_PERF_THREAD ) return;
  if ( perf_overflow || (perf_depth >= PERF_DEPTH) )
  { perf_overflow++; return; }
  f = perf_stack + perf_depth;
  if ( (perf_depth > 0) && (f[-1].phase == phase) )
  { f[-1].repeats++; return; }
  perf_depth++;
  perf_open[phase]++;
  perf_calls[phase]++;
  f->phase = phase;
  f->repeats = 0;
  f->nested = 0;
  f->start = perf_clock();
} /* end perf_begin() */

void perf_end(int phase)
{ long long now;

  if ( !ON_PERF_THREAD ) return;
  if ( perf_overflow ) { perf_overflow--; return; }
  if ( perf_open[phase] == 0 ) return;  /* closed by an error */
  if ( (perf_stack[perf_depth-1].phase == phase) &&
       (perf_stack[perf_depth-1].repeats > 0) )
  { perf_stack[perf_depth-1].repeats--; return; }
  now = perf_clock();
  while ( perf_stack[perf_depth-1].phase != phase ) perf_pop(now);
  perf_pop(now);
} /* end perf_end() */

/*****************************************************************
*
*  Functions: perf_formula_begin(), perf_formula_end()
*
*  Purpose:  Time and count one walk of an expression tree or run of a tape.  Commands are
*            trees too, so a walk outside every phase is a command and is
*            left out.
*/

void perf_formula_begin(
  int counter  /* PERF_TREE_WALKS or PERF_TAPE_RUNS */
)
{ if ( perf_depth == 0 ) return;
  perf_count(counter,1);
  perf_begin(PERF_FORMULA);
}

void perf_formula_end(void)
{ perf_end(PERF_FORMULA);
}

/*****************************************************************
*
*  Function: perf_count()
*
*  Purpose:  Add to a counter.  Any thread may call it.
*/

void perf_count(int counter, long n)
{
#ifdef __GNUC__
  __atomic_fetch_add(&perf_counters[counter],(long long)n,__ATOMIC_RELAXED);
#else
  perf_counters[counter] += n;
#endif
}

void perf_set_counter(int counter, long n)
{ perf_counters[counter] = n;
}

/*****************************************************************
*
*  Function: perf_abort_all()
*
*  Purpose:  Close every open phase.  Called by kb_error() before it
*            jumps back to the command prompt.
*/

void perf_abort_all(void)
{ long long now;

  if ( !perf_enabled || !ON_PERF_THREAD ) return;
  now = perf_clock();
  while ( perf_depth > 0 ) perf_pop(now);
  perf_overflow = 0;
}
