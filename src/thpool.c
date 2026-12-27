/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: thpool.c
*
*  Purpose: The worker threads.  th_pool_start() makes them once, and
*           th_pool_run() lets each of them do one task, run_task() in
*           tmain.c, and returns when all are finished.  The main thread
*           is worker 0: it would otherwise keep a processor busy with
*           waiting.
*
*  Waiting: The workers and the main thread meet at a barrier before and
*           after each task.  A thread that waits there first looks for a
*           short time, since the next task often comes within microseconds,
*           and then sleeps.
*/

/* for the condition variables of Windows */
#if defined(WIN32) && (!defined(_WIN32_WINNT) || (_WIN32_WINNT < 0x0601))
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include "include.h"

#ifdef THREADS
#include <fenv.h>

#ifdef WINTHREADS
typedef SRWLOCK th_mutex_t;
typedef CONDITION_VARIABLE th_cond_t;
#define TH_MUTEX_INIT(m)   InitializeSRWLock(m)
#define TH_COND_INIT(c)    InitializeConditionVariable(c)
#define TH_LOCK(m)         AcquireSRWLockExclusive(m)
#define TH_UNLOCK(m)       ReleaseSRWLockExclusive(m)
#define TH_SLEEP(c,m)      SleepConditionVariableSRW(c,m,INFINITE,0)
#define TH_WAKE_ALL(c)     WakeAllConditionVariable(c)
#else
#include <unistd.h>
typedef pthread_mutex_t th_mutex_t;
typedef pthread_cond_t th_cond_t;
#define TH_MUTEX_INIT(m)   pthread_mutex_init(m,NULL)
#define TH_COND_INIT(c)    pthread_cond_init(c,NULL)
#define TH_LOCK(m)         pthread_mutex_lock(m)
#define TH_UNLOCK(m)       pthread_mutex_unlock(m)
#define TH_SLEEP(c,m)      pthread_cond_wait(c,m)
#define TH_WAKE_ALL(c)     pthread_cond_broadcast(c)
#endif

#ifdef _MSC_VER
#define TH_GET(p)      InterlockedCompareExchange(p,0,0)
#define TH_SET(p,n)    InterlockedExchange(p,n)
#define TH_DROP(p)     InterlockedDecrement(p)
#define TH_PAUSE       YieldProcessor()
#else
#define TH_GET(p)      __atomic_load_n(p,__ATOMIC_ACQUIRE)
#define TH_SET(p,n)    __atomic_store_n(p,n,__ATOMIC_RELEASE)
#define TH_DROP(p)     __atomic_sub_fetch(p,1,__ATOMIC_ACQ_REL)
#if defined(__x86_64__) || defined(__i386__)
#define TH_PAUSE       __builtin_ia32_pause()
#else
#define TH_PAUSE
#endif
#endif

#define TH_SPINS 20000    /* looks before a thread goes to sleep */
static int th_spin_limit;

struct th_barrier
{ volatile long missing;  /* threads that have not come yet */
  volatile long round;    /* goes up when all have come */
  long parties;
  th_mutex_t lock;        /* for sleeping only */
  th_cond_t cond;
};
static struct th_barrier th_begin;  /* before a task */
static struct th_barrier th_end;    /* after a task */

/* The floating point settings of the main thread.  Windows starts a thread
   with less precision in the x87 unit, which pow() of MinGW uses, so a
   formula like x**1.5 would have other last digits in a worker thread. */
static fenv_t th_float_settings;

static void th_barrier_init(struct th_barrier *b, int parties)
{ b->parties = b->missing = parties;
  b->round = 0;
  TH_MUTEX_INIT(&b->lock);
  TH_COND_INIT(&b->cond);
}

/*****************************************************************************
*
* function: th_barrier_wait()
*
* purpose: Return when all parties have called it.  The last one sets up the
*          next round before it opens this one.  It does so with the lock
*          held, so a thread on its way to sleep cannot miss it.
*/

static void th_barrier_wait(struct th_barrier *b)
{ long round = TH_GET(&b->round);
  int i;

  if ( TH_DROP(&b->missing) == 0 )
  { TH_SET(&b->missing,b->parties);
    TH_LOCK(&b->lock);
    TH_SET(&b->round,round+1);
    TH_WAKE_ALL(&b->cond);
    TH_UNLOCK(&b->lock);
    return;
  }
  for ( i = 0 ; i < th_spin_limit ; i++ )
  { if ( TH_GET(&b->round) != round ) return;
    TH_PAUSE;
  }
  TH_LOCK(&b->lock);
  while ( TH_GET(&b->round) == round )
    TH_SLEEP(&b->cond,&b->lock);
  TH_UNLOCK(&b->lock);
} // end th_barrier_wait()

/*****************************************************************************
*
* function: th_worker()
*
* purpose: Main function of a worker thread.  run_task() always comes back,
*          also after an error.
*/

#ifdef WINTHREADS
static DWORD WINAPI th_worker(void *arg)
#else
static void *th_worker(void *arg)
#endif
{ struct thread_data *data = (struct thread_data *)arg;

  /* set per-thread data */
#ifdef WINTHREADS
  TlsSetValue(thread_data_key,(void*)data);
#else
  pthread_setspecific(thread_data_key,(void*)data);
#endif

  fesetenv(&th_float_settings);

  for (;;)
  { th_barrier_wait(&th_begin);
    run_task(data);
    th_barrier_wait(&th_end);
  }
  return 0;
} // end th_worker()

/*****************************************************************************
*
* function: th_pool_start()
*
* purpose: Make the worker threads, one for each entry of thread_data_ptrs[]
*          but the first, which the main thread uses.
*          Returns 0, or the error number of the system.
*/

int th_pool_start(int workers)
{ int i;
  long processors;

#ifdef WINTHREADS
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  processors = (long)si.dwNumberOfProcessors;
#else
  processors = sysconf(_SC_NPROCESSORS_ONLN);
#endif
  /* Looking only delays the others if they need the same processor. */
  th_spin_limit = (workers > processors) ? 0 : TH_SPINS;

  fegetenv(&th_float_settings);
  th_barrier_init(&th_begin,workers);
  th_barrier_init(&th_end,workers);
  for ( i = 1 ; i < workers ; i++ )
  {
#ifdef WINTHREADS
    HANDLE thread = CreateThread(NULL,0,th_worker,thread_data_ptrs[i],0,NULL);
    if ( thread == NULL ) return (int)GetLastError();
    if ( cpu_affinity_flag )
    { DWORD_PTR process_mask,system_mask;
      GetProcessAffinityMask(GetCurrentProcess(),&process_mask,&system_mask);
      if ( (i < (int)(8*sizeof(DWORD_PTR)))
              && (process_mask & ((DWORD_PTR)1<<i)) )
      { SetThreadAffinityMask(thread,(DWORD_PTR)1<<i);
        sprintf(msg,"Set affinity of worker thread %d to cpu %d.\n",i,i);
        outstring(msg);
      }
      else
      { sprintf(errmsg,"Cannot set affinity of worker thread %d to cpu %d; \n  process affinity mask is 0x%llX.\n",
                i,i,(unsigned long long)process_mask);
        kb_error(1932,errmsg,WARNING);
      }
    }
    CloseHandle(thread);  /* the thread goes on */
#else
    pthread_t thread;
    int err = pthread_create(&thread,NULL,th_worker,thread_data_ptrs[i]);
    if ( err ) return err;
    pthread_detach(thread);
#endif
  }
  return 0;
} // end th_pool_start()

/*****************************************************************************
*
* function: th_pool_run()
*
* purpose: Let every worker do thread_task once, the main thread as worker 0,
*          and wait for all of them.
*          Called in the main thread only.
*/

void th_pool_run(void)
{ th_barrier_wait(&th_begin);
  run_main_task();
  th_barrier_wait(&th_end);
} // end th_pool_run()

#endif
