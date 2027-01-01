
/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

int crit_count; /* debugging */

/**********************************************************
*
*  File: tmain.c
*
*  Contents:  main() for Surface Evolver
*/

#if defined(WIN32) && !defined(WINVER)
#define _WIN32_WINNT 0x0500
#define _WIN32_WINDOWS 0x0410
#define WINVER 0x0400
#endif
#include "include.h"

#if defined(__MINGW32__) && defined(_WIN64) && !defined(__cplusplus)
/* TDM-GCC 10.3's SEH setjmp context crashes in RtlVirtualUnwind when
   LOAD returns to main (also reproduced in the unbridged CLI). These
   owner recovery targets cross C frames only; use the CRT's null-context
   register restore, as provided by the kit's non-SEH setjmp variant. */
#undef setjmp
#define setjmp(buf) _setjmp((buf),NULL)
#endif

#ifdef WIN32
#include <psapi.h>
#endif

int just_lex_flag = 0;  /* for -l option */

int cpu_affinity_flag = 0 ;  /* for -A option, fix thread affinities */

/***********************************************************************/
/* Locks and thread data.  The worker threads are in thpool.c.         */

#ifdef WINTHREADS
/* MS Windows multithreading */
CRITICAL_SECTION element_cs;  /* per element critical section */
CRITICAL_SECTION web_cs;  /* web structure critical section */
LPCRITICAL_SECTION element_mutex_ptr = &element_cs; /* for use in other files */
LPCRITICAL_SECTION web_mutex_ptr = &web_cs; /* for use in other files */
DWORD thread_data_key;
#endif
#ifdef PTHREADS
/* portable Unix multithreading */
pthread_mutex_t element_mutex;  /* element modify critical section */
pthread_mutex_t web_mutex;  /* web modify critical section */
void *element_mutex_ptr = (void*)&element_mutex; /* for use in other files */
void *web_mutex_ptr = (void*)&web_mutex; /* for use in other files */
pthread_key_t thread_data_key;
#endif

/* End of thread stuff.                                                */
/***********************************************************************/

char cmdstring[10000]; // for -r option
int cmdstring_flag; // for -r option

/* Separate thread for periodically printing state; useful when deadlocked */
int web_locks;
int thread_locks;
int element_locks;
int web_unlocks;
int thread_unlocks;
int element_unlocks;

int tty_flag;  /* to do tty interface instead of menus */

#if  defined(MOTIF) || defined(MAC_APP) || defined(WIN32S) || defined(MAC_CW)
#define main old_main
#endif

#ifdef SHARED_MEMORY
void m_set_idlist()
{ proc_ids[GET_THREAD_ID] = getpid(); }
#endif

#if defined(MPI_EVOLVER)
#define main old_main 
#endif

/********************************************************************
*
* function: main()
*
* purpose: program entry point
*/
int main(int argc,char *argv[]) 
{ int pause_flag=0;  /* whether to pause after banner message */

  /* Use a THREAD_LOCAL variable before there are other threads. The first
     use sets up the emulated thread storage of TDM-GCC, and that crashes
     now and then if several worker threads do it at the same time. */
  eval_stack_trace_spot = 0;

  bridge_open(&argc,&argv);

  msgmax = 2000; 
  if ( !msg ) msg = my_list_calloc(1,msgmax,ETERNAL_BLOCK); 
  set_ctypes();

  outfd = stdout;
  erroutfd = stderr;
  sprintf(msg,"Surface Evolver %s, %d-bit\n",VERSION,8*(int)sizeof(int*));
  outstring(msg);
#ifdef LONG_ID
  if ( sizeof(int*) == 8 )
  { sprintf(msg,"Compiled with LONG_ID, for extraordinarily large models.\n",
      OFFSETMASK);
    outstring(msg);
  }
#endif

  // Calculate REAL precision
  /* find machine resolution */
  { REAL eps,one = 1.0;
    for ( eps = 1.0 ; one + eps != one ; eps /= 2.0 ) ;
    machine_eps = 2.0*eps;
    root8machine_eps = sqrt(sqrt(sqrt(machine_eps)));
    DPREC = floor(-log(machine_eps)/log(10.0));
    DWIDTH = DPREC + 3;
  }

#ifdef FLOAT128
  sprintf(msg,"Compiled for float128, %d digits precision.\n",DPREC);
  outstring(msg);
#elif defined(LONGDOUBLE)
  sprintf(msg,"Compiled for %d-byte long double, %d digits precision.\n",(int)sizeof(REAL),DPREC);
  outstring(msg);
#endif
  outstring("\n");

#ifdef MPI_EVOLVER
  MPI_Barrier(MPI_COMM_WORLD); /* wait for everybody to print */
#endif


 if ( sizeof(element_id) > sizeof(REAL) )
    kb_error(3102,"Bad datatype sizes: element_id is %d bytes, but REAL is %d.\n",
      UNRECOVERABLE);
      
#ifdef _HISTORY_H_
 /* readline history initialization */
 using_history(); 
#endif

#ifdef SGI_MULTI
  procs_requested = 1;  /* default at John's request.  m_get_numprocs(); */
#endif

#ifdef WIN32
/* Mutex for use between graph thread and main thread. */
/* Nameless to prevent interference between separate processes. */
  graphmutex = CreateMutex(NULL,0,NULL);
  /* mem_mutex is initialized at load time, in variable.c */
  transforms_mutex = CreateMutex(NULL,0,NULL);


#ifdef MPI_EVOLVER
  mpi_mutex = CreateMutex(NULL,0,NULL);
#endif
#elif defined(PTHREADS)
  pthread_mutex_init(&graphmutex,NULL);
  pthread_mutex_init(&transforms_mutex,NULL);
  pthread_mutex_init(&mem_mutex,NULL);
#ifdef MPI_EVOLVER
  pthread_mutex_init(&mpi_mutex,NULL);
#endif
#endif



  print_express(NULL,0); /* just to initialize string allocation */

  find_cpu_speed();
  
  /* parse command line options */
  if ( argc > 0 )
  {
     argv++; argc--;
     while (  argc && (argv[0] != NULL) && (argv[0][0] == '-') )
     { switch ( argv[0][1] )
     {    case 'U': 
#ifdef WIN32
          FreeConsole();
#endif
            break;
          case 'E': err_tok_gen_flag = 1;
                    break;
          case 'a': auto_convert_flag = (argv[0][2]=='-') ? 0 : 1; break;
          case 'q': option_q = (argv[0][2]=='-') ? 0 : 1; break; 
          case 'Q': quiet_load_flag = 1; break;
          case 'e': echo_flag = 1; break;
		  case 'Z': pause_flag = 1; break;  /* chance to attach debugger */
#ifdef MPI_EVOLVER
          case 'z': mpi_debug = 1; break;
#endif
          case 't': tty_flag = 1;
                break; 
          case 'u': tty_flag = 1; 
                break; 
          case 'f' : /* commands from file */
                 cmdfilename = argv[0]+2;
                 if ( cmdfilename[0] == 0 ) /* probably a space inserted */
                    { cmdfilename = *++argv; argc--; }
                 break;

          case 'r' : // -r command line option
                 if ( argv[0][2] )
                   strncpy(cmdstring,argv[0]+2,sizeof(cmdstring));
                 else /* probably a space inserted */
                 { strncpy(cmdstring,argv[1],sizeof(cmdstring));
                   ++argv; argc--; 
                 }
                 // convert escapes
                 { char *c;
                   for ( c = cmdstring ; *c ; c++ )
                   { if ( *c == '\\' )
                     { *c = ' ';
                       switch ( c[1] )
                       { case 't': c[1] = '\t'; break;
                         case 'n': c[1] = '\n'; break;
                       }
                     }
                   }
                 }
                 cmdstring_flag = 1;
                 break;

          case 'd' :  /* parser debug */
                 yydebug = 1;
                 break;
          case 'i' : match_id_flag = 1; sparse_ibase_flag = 1; break;
          case 'I' : sparse_ibase_flag = 1; break;
          case 's' : default_random_seed = atoi(argv[0]+2); 
                     break;
          case 'p' : 
                if ( argv[0][2] )
                  procs_requested = atoi(argv[0]+2);
                else 
                { procs_requested = atoi(argv[1]);
                  argv++; argc--;
                }
#if defined(SGI_MULTI) || defined (THREADS)
                if ( procs_requested < 1 )
                  { kb_error(1321, 
                      "-p with nonpositive number. Threads set to 1.\n",
                                    WARNING);
                     procs_requested = 1;
                  }
                if ( procs_requested > MAXPROCS )
                { sprintf(errmsg,
    "This Evolver only compiled for a maximum of %d threads.\n",MAXPROCS);
                   kb_error(2551,errmsg,WARNING);
                  sprintf(errmsg,
     "Threads set to %d. Recompile with -DMAXPROCS=%d if you want more.\n",
                    MAXPROCS,procs_requested);
                  erroutstring(errmsg);
                  procs_requested = MAXPROCS;
               }
                  
#ifdef THREADS
                /* One thread runs the serial code: worker setup and
                   stage partitioning only add overhead. */
                threadflag = ( procs_requested > 1 );
                worker_threads = threadflag ? procs_requested : 0;
#endif
#else
                kb_error(1322,"-p option not effective.  This Evolver not compiled for multithreading.\n", WARNING);
#endif
                break; 
          case 'A' : cpu_affinity_flag = 1; break;
          case 'x' : exit_after_error = 1; break;
          case 'w' : exit_after_warning = exit_after_error = 1; break;
          case 'y' : break_after_warning = 1; break;
          case 'm' : memdebug = 1; break;
          case 'l' : just_lex_flag = 1; break;
          default:
                 sprintf(msg,"Illegal option: %s\n",argv[0]); outstring(msg);
          case 'h' :
                 outstring("Legal options: \n"); 
                 outstring("  -ffilename          take commands from file\n"); 
                 outstring("  -i                     use id numbers as in datafile\n"); 
                 outstring("  -q                     convert to named quantities\n"); 
                 outstring("  -a                     auto convert to named quantities when needed\n"); 
                 outstring("  -x                     exit after error\n"); 
                 outstring("  -w                     exit after warning\n"); 
                 outstring("  -y                     break after warning\n"); 
                 outstring("  -d                     parser debugging on\n"); 
                 outstring("  -m                     memory debugging on\n"); 
#ifdef SGI_MULTI
                 outstring("  -pn                    use n processes \n"); 
#endif
#if defined(THREADS)
                 outstring("  -pn                    use n worker threads \n"); 
#endif
                 outstring("  -h                     print this help\n"); 
                 break;
            }
        argv++; argc--;
     }
  }

  perf_init();
  mesh_cache_init();
  ef_init();
  quant_block_init();
  reuse_init();
  hess_reuse_init();
  runs_init();

  if ( pause_flag )
  { 
    #ifdef MPI_EVOLVER
      MPI_Barrier(MPI_COMM_WORLD);   // to get all banners printed first
      if ( this_task == MASTER_TASK )  // only master gets input, but all tasks wait on master anyway.
         prompt("\nPausing due to -Z option. Hit ENTER to continue.\n",msg,sizeof(msg));
      MPI_Barrier(MPI_COMM_WORLD);
    #else
         prompt("Pausing due to -Z option. Hit ENTER to continue.\n",msg,sizeof(msg));
    #endif
  }

 
#ifdef SGI_MULTI
  sprintf(msg,"Using %d processes on %d processors.\n\n",
      procs_requested,m_get_numprocs()); 
  outstring(msg);
  m_set_procs(procs_requested);
  if ( m_get_numprocs() > 1 )
  { int n;
     /* set up list of locks available for critical sections */
     usconfig(CONF_INITSIZE,200*_MAXLOCKS);
     usconfig(CONF_ARENATYPE,US_SHAREDONLY);
     usconfig(CONF_INITUSERS,4+m_get_numprocs());
     lock_arena = usinit(lock_arena_name);
     if ( lock_arena == NULL ) { perror(lock_arena_name); exit(2); }
     for ( n = 0 ; n < _MAXLOCKS ; n++ )
     { locklist[n] = usnewlock(lock_arena);
        if ( locklist[n] == NULL )
        { fprintf(stderr,"lock allocation failure on lock %d.\n",n);
          perror("usnewlock");
          exit(2);
        }
     }
     m_fork(m_set_idlist);
     m_park_procs();
     mpflag = M_INACTIVE;
  }
#endif
  nprocs = procs_requested;

#ifdef WINTHREADS
  main_thread_id = GetCurrentThreadId();
  if ( cpu_affinity_flag )
  { SetThreadAffinityMask(GetCurrentThread(),1);
    outstring("Set affinity of main thread to cpu 0.\n");
  }
  else if ( procs_requested <= 1 )
    affinity_mongering();

  /* Set up worker threads for MS-Windows multiprocessor machines */
  thread_data_key = TlsAlloc();
  TlsSetValue(thread_data_key,(void*)&default_thread_data);  // for main thread
  if ( threadflag )
  { int i;
    int err;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    InitializeCriticalSection(&element_cs);
    InitializeCriticalSection(&web_cs);
    if ( cpu_affinity_flag )
      SetThreadAffinityMask(GetCurrentThread(),1);

    thread_data_ptrs = (struct thread_data**)my_list_calloc(procs_requested,
                      sizeof(struct thread_data*),ETERNAL_BLOCK);
    for ( i = 0 ; i < procs_requested ; i++ )
    { thread_data_ptrs[i] =
           (struct thread_data *)my_list_calloc(1,sizeof(struct thread_data),
                 ETERNAL_BLOCK);
      thread_data_ptrs[i]->worker_id = i;
    }
    err = th_pool_start(procs_requested);
    if ( err )
    { FormatMessage(
         FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
         NULL, err,
         MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), /* Default language */
         (LPTSTR) errmsg, ERRMSGSIZE, NULL );
      erroutstring("Cannot create worker threads.\n");
      kb_error(2190,errmsg,UNRECOVERABLE);
    }
    sprintf(msg,"Created %d worker threads on %d processor machine.\n",
        procs_requested,si.dwNumberOfProcessors);
    outstring(msg);
  }
#endif

#ifdef PTHREADS
  main_thread_id = pthread_self();
  /* Set up worker threads for Unix multiprocessor machines with pthreads */
  pthread_key_create(&thread_data_key,NULL);
  pthread_setspecific(thread_data_key,(void*)&default_thread_data); // for main thread
  if ( threadflag )
  { int i;
    pthread_mutex_init(&element_mutex, NULL);
    thread_data_ptrs = (struct thread_data**)my_list_calloc(procs_requested,
                      sizeof(struct thread_data *),ETERNAL_BLOCK);
    for ( i = 0 ; i < procs_requested ; i++ )
    { thread_data_ptrs[i] = (struct thread_data *)my_list_calloc(1,
                sizeof(struct thread_data),ETERNAL_BLOCK);
      thread_data_ptrs[i]->worker_id = i;
    }
    if ( th_pool_start(procs_requested) )
      kb_error(2191,"Cannot create worker threads.\n",UNRECOVERABLE);

    sprintf(msg,"Created %d worker threads.\n", procs_requested);
    outstring(msg);
  }
#endif

  /* If not doing multiple processes then have a thread data
     structure so we don't have to write different code
     for threading and nonthreading various places */
  if ( thread_data_ptrs == NULL )
  { thread_data_ptrs = &default_thread_data_ptr;
    thread_data_ptrs[0] = &default_thread_data;
    #ifdef WINTHREADS
    /* set per-thread data */
    TlsSetValue(thread_data_key,(void*)&default_thread_data);
    #endif
    #ifdef PTHREADS
    /* set per-thread data */
    pthread_setspecific(thread_data_key,(void*)&default_thread_data);
    #endif
  }


  signal(SIGINT,catcher);    /* to catch user interrupt */     
#ifdef SIGUSR1
  signal(SIGUSR1,catcher);    /* to catch user interrupt */     
#endif
#ifdef SIGALRM
  signal(SIGALRM,catcher);    /* to catch alarm clock */     
#endif
#ifdef SIGTERM
  signal(SIGTERM,catcher);    /* to catch user interrupt, dump and kill  */     
#endif
#ifdef SIGHUP
  signal(SIGHUP,catcher);    /* to catch user interrupt, dump and kill  */     
#endif
#ifdef SIGPIPE
  signal(SIGPIPE,catcher);    /* to catch broken pipe */     
#endif

  ENTER_GRAPH_MUTEX;
  scoeff_init();
  vcoeff_init();  
//  reset_web();  /* in case no datafile on command line */
//  init_view();
  /* 2.70 dropped the empty reset_web() above, which the bridge counted as
     the no-model state.  Record it here so the first datafile is still
     model generation 1. */
  bridge_model_reset();
  LEAVE_GRAPH_MUTEX;

  if ( argc && argv &&  argv[0] && argv[1] )
     kb_error(1323,"Extra command line arguments ignored.\n",WARNING);

  /* command sources stack */
  push_commandfd(stdin,"stdin");

  subshell_depth = 0;
  if ( cmdfilename )    /* trap back to here if error and skip cmdfilename */
  { if ( !setjmp(jumpbuf[subshell_depth]) )    
      push_commandfd(NULL,cmdfilename);
  }

#ifdef __cplusplus
  char *to_load = (argc > 0) ? argv[0] : NULL; 
  for ( ;; )
  {
    try
    {
      startup(to_load);
      datafile_flag = 0;
      /* use C++ exception mechanism instead of setjmp/longjmp */
      for (;;)
      {
        try
        { 
          exec_commands(NULL,"Enter command: "); /* command read/execute loop */
        }
        catch ( int k )
        { 
        }
      }
    }
    catch ( loadexcep k )  /* corresponds to loadjumpbuf */
    { /* LOAD command returns here */
      if ( list && (list != permlist)) 
      { myfree((char*)list); list = NULL; }/* plug memory leak */
      to_load = loadfilename[0] ? loadfilename : NULL;
    }
    catch ( int j )   /* corresponds to jumpbuf */
    { to_load = NULL;
    }
  }

#else
  if ( setjmp(loadjumpbuf) )
  { /* LOAD command returns here */
    if ( list && (list != permlist)) 
    { myfree((char*)list); list = NULL; }/* plug memory leak */
#ifdef MPI_EVOLVER
    if ( this_task == MASTER_TASK )
       mpi_loadfile();
#endif
    mpi_initialization_flag = 1;
    startup(loadfilename);
    mpi_initialization_flag = 0;
  }
  else
  { if ( setjmp(jumpbuf[subshell_depth]) )    /* return here after datafile errors */
    { 
        startup(NULL);
    }
    else
    { if ( argc > 0 ) 
	    startup(argv[0]);
      else
	  {
#ifdef MPI_EVOLVER
		  if ( this_task != MASTER_TASK )
		    return 0; /* let master task ask for datafile */  
#endif
		  startup(NULL);
       }

    }
  }
  datafile_flag = 0;
#endif

#ifdef MPI_EVOLVER
//  MPI_Barrier(MPI_COMM_WORLD);
  if ( this_task > 0 )
    return 0;   /* return to mpi main() */
  calc_energy();  /* initial energy */
#endif

  subshell_depth = 0;
#ifdef __cplusplus
#else
  /* return here after commandfile  errors */
  while ( setjmp(jumpbuf[subshell_depth]) != 0 );   
  exec_commands(NULL,"Enter command: ");  /* command read and execute loop */
#endif

  my_exit(0);

  return 0; /* success return code */
} // end main()

#ifdef __cplusplus
void loadstub()
{ struct loadexcep something;
  throw something;
}
#endif

#ifdef WINTHREADS
/********************************************************************
* Function: affinity_mongering()
*
* Purpose: Since Windows wants to run all programs of the same name
*          on the same CPU, this function looks for other processes
*          whose name starts with "ev" and tries to set affinity
*          to an unused CPU.
*/
void affinity_mongering()
{   char szProcessName[MAX_PATH];
    DWORD aProcesses[1024];
	DWORD this_process = GetCurrentProcessId();
	unsigned int cbNeeded, cProcesses;
    unsigned int i;
	DWORD_PTR procmask = 0,sysmask = 0,cummask = 0, maskcopy = 0, mainmask = 0, graphmask = 0;
	unsigned int cpu_top;
	unsigned int prime;

	// Get the list of process identifiers.
    if ( !EnumProcesses( aProcesses, sizeof(aProcesses), &cbNeeded ) )
        return ;

    // Calculate how many process identifiers were returned.
    cProcesses = cbNeeded / sizeof(DWORD);

	for ( i = 0; i < cProcesses; i++ )
    { if( (aProcesses[i] != 0) && (aProcesses[i] != this_process) )
      { HANDLE hProcess = OpenProcess( PROCESS_QUERY_INFORMATION |
                                   PROCESS_VM_READ, FALSE, aProcesses[i] );
	    if (NULL != hProcess )
        { HMODULE hMod;
          DWORD cbNeeded;

          if ( EnumProcessModules( hProcess, &hMod, sizeof(hMod), &cbNeeded) )
          { GetModuleBaseName( hProcess, hMod, szProcessName, sizeof(szProcessName)/sizeof(TCHAR) );
		    if ( strncmp(szProcessName,"ev",2) == 0 )
			{ GetProcessAffinityMask(hProcess,&procmask,&sysmask);
			  cummask |= procmask;
			}
		  }
		}
   	  }
	}
	// Be sure to get sysmask, in case this first Evolver
	GetProcessAffinityMask(GetCurrentProcess(),&procmask,&sysmask);

	// get highest cpu number
	for ( cpu_top = 0, maskcopy = sysmask ; maskcopy ; maskcopy >>= 1 )
		cpu_top++;

	// Now pick an unused CPU, if there are any.  Complicated by the fact
	// there might be hyperthreading, and we would rather not assign two
	// processes to the same physical core.  Also, want to give affinity
	// to two CPUs so graphics thread can have one.  To take care of
	// both kinds of hyperthread numbering, we increment by a prime
	// not dividing cpu_top.
	prime = 3;
	if ( (cpu_top % prime) == 0 ) prime = 5;
	if ( (cpu_top % prime) == 0 ) prime = 7;

	for ( i = 0 ; i < cpu_top ; i++ )
	{ unsigned int spot = (i*prime) % cpu_top;
	  unsigned int mask = 1 << spot;
	  if ( !(cummask & mask) )
	  { if ( mainmask )
	       graphmask = mask;
	    else
		   mainmask = mask;
	  }
	  if ( graphmask )
		 break;
	}

    if ( !graphmask )
		// nothing free, so don't do anything
		return;

//	SetProcessAffinityMask(GetCurrentProcess(),mainmask+graphmask);
	SetThreadAffinityMask(GetCurrentThread(),mainmask);
	graphics_affinity_mask = graphmask; // for graphics thread to use when launched

}
#endif

/********************************************************************
*
*  function: my_exit()
* 
*  purpose: graceful exit from program
*/

void my_exit(int code)
{
  dump_unwind();
  bridge_close(code);
  if ( OOGL_flag ) End_OOGL();

#ifdef SIGTERM
  signal(SIGTERM,SIG_DFL);
#endif

#ifdef SGI_MULTI
  if ( nprocs > 1)
     { m_rele_procs();
       m_kill_procs();  /* kill any parallel threads */
     }
#endif

#if defined(MPI_EVOLVER)
  mpi_my_exit();
#endif

#ifdef USE_READLINE /* CSL */
  save_readline_history();
#endif
  

  exit(code);
} // end my_exit()

/********************************************************************
*
*  function: exec_commands()
*
*  purpose: reads and executes commands from input.
*              pops command file stack whenever end of file.
*/

int exec_commands(
  FILE *basefd,  /* stop when get back to this input source */
  char *promptstring  /* prompt to use */
)
{ /* main event loop of program */
  while ( commandfd && (commandfd != basefd))
  {
    char *response;

    datafile_flag = 0;  /* in case of error bailout sometimes */
    if ( !subshell_depth )
    {
      temp_free_all(); /* stray memory blocks */
      free_discards(DISCARDS_ALL); /* from previous cycle */
    }
    MESH_CACHE_AUDIT
    if ( !basefd && !subshell_depth && commandfd == stdin )
      bridge_boundary("READY_MAIN");
    if ( (response = prompt_line(promptstring)) == NULL )
      pop_commandfd();
    else 
      if ( old_menu(response) == END_COMMANDS )
         return END_COMMANDS;
  }
  return 0;
} // end exec_commands()

#ifdef MAC_OS_X
/********************************************************************
*
* function: mac_exec_commands()
*
* purpose: wrapper for exec_commands so Mac main thread (which is
*          the draw thread) can call with one argument.
*/
struct thread_data mac_exec_thread_data;
void *mac_exec_commands(FILE *arg)
{

#ifdef __cplusplus
  char *to_load = NULL;
  int flag; /* so doesn't prompt user for input file first time, if have */
  pthread_setspecific(thread_data_key,(void*)&mac_exec_thread_data);
  flag = !datafilename[0];
  for ( ;; )
  {
    if ( flag )
       startup(to_load);
    flag = 1;
    try
    {
      /* use C++ exception mechanism instead of setjmp/longjmp */
      for (;;)
      {
        try
        { 
          chdir(curdir);
          exec_commands(NULL,"Enter command: "); /* command read/execute loop */
        }
        catch ( int k )
        { 
        }
      }
    }
    catch ( loadexcep k )  /* corresponds to loadjmpbuf */
    { /* LOAD command returns here */
      if ( list && (list != permlist)) 
      { myfree((char*)list); list = NULL; }/* plug memory leak */
      to_load = loadfilename[0] ? loadfilename : NULL;
    }
    catch ( int j )   /* corresponds to jumpbuf */
    { to_load = NULL;
    }
  }

#else
  pthread_setspecific(thread_data_key,(void*)&mac_exec_thread_data);
  if ( setjmp(loadjumpbuf) )
  { /* LOAD command returns here */
    if ( list && (list != permlist)) 
    { myfree((char*)list); list = NULL; }/* plug memory leak */
    startup(loadfilename);

  }
  else
  { if ( setjmp(jumpbuf[subshell_depth]) )    /* return here after datafile errors */
    { 
       exec_commands(NULL,"Enter command: "); /* command read/execute loop */
       // startup(NULL);
    }
    else
    { if ( do_show_flag == 1 )
         do_show(); 
      chdir(curdir);   /* so command thread gets proper directory */
      exec_commands(NULL,"Enter command: "); /* command read/execute loop */
     //  startup(NULL);
    }
  }
  datafile_flag = 0;
#endif

#ifdef MPI_EVOLVER
  MPI_Barrier(MPI_COMM_WORLD);
  if ( this_task > 0 )
    return 0;   /* return to mpi main() */
  calc_energy();  /* initial energy */
#endif

#ifdef __cplusplus
#else
  while ( setjmp(jumpbuf[subshell_depth]) != 0 );    /* return here after commandfile  errors */
  exec_commands(NULL,"Enter command: ");  /* command read and execute loop */
#endif

  return NULL;
} // end mac_exec_commands()
#endif

/********************************************************************
*
*  function: exec_file()
*
*  purpose: reads and executes commands from a file.
*              to be used by read "filename" command.
*              can be used in the middle of executing a command.
*/

void exec_file(
  FILE *fd,  /* file, if already opened, like stdin */
  char *name /* file name, if not already opened */
)
{ int old_read_depth = read_depth;
  push_commandfd(fd,name);
  do  /* main event loop of program */
  {
    char *response;

    temp_free_all(); /* stray memory blocks */
    free_discards(DISCARDS_SOME); /* from previous cycle */
    if ( (response = prompt_line("Enter command: ")) == NULL )
      pop_commandfd();
    else 
      old_menu(response);
  }
  while ( read_depth > old_read_depth ); 
} // end exec_file()

/****************************************************************
*
* Function: startup()
*
* Purpose:  Start new datafile.
*
*****************************************************************/

void startup(char *file_name)  /* NULL if need to ask for name */
{
  char *name = file_name;
#ifdef EVOLVER_BRIDGE
  char response[PATHSIZE];
#else
  char response[100];
#endif
  FILE *newfd = NULL;

  /* be sure graphics thread is ok before loading new file */
  ENTER_GRAPH_MUTEX;
  LEAVE_GRAPH_MUTEX;

  datafile_flag = 0;
  /* close leftover input files */
  for ( ; read_depth > (cmdfilename ? 2 : 1) ; read_depth-- ) 
      fclose(cmdfile_stack[read_depth-1].fd);

file_retry:
  if ( name == NULL )
  { char *c;
#ifdef MPI_EVOLVER
    if ( this_task != MASTER_TASK )
       return; /* wait for master to get new name */
#endif
    bridge_boundary("NO_MODEL");
#ifdef EVOLVER_BRIDGE
    if ( bridge_input(response,sizeof(response),"file_name",
        "Enter new datafile name (none to continue, q to quit): ") == EOF ) my_exit(0);
#else
    prompt("Enter new datafile name (none to continue, q to quit): ",
       response,sizeof(response));
#endif
    c = strchr(response,'\n');
    if ( c ) *c = 0;
    // strip quotes
    if ( response[0] == '"' )
    { for ( c = response+1 ; *c ; c++ )
      { if ( *c == '"' && c[-1] != '\\' )
        { c[-1] = 0;
          break;
        }
        c[-1] = *c;
      }
    }
    if ( (strcmp(response,"q") == 0) || (strcmp(response,"quit")==0)
           || (strcmp(response,"bye")==0) || (strcmp(response,"exit")==0))
             my_exit(0);
    else if ( !response[0] ) 
    { if ( datafilename[0] ) 
        return; /* continue same */
      else
        goto emptybailout;
    }
    name = response;
#ifdef MPI_EVOLVER
	strcpy(loadfilename,name);
	mpi_loadfile();
#endif
  }
  newfd = path_open(name,SETDATAFILENAME);
  if (newfd == NULL)
  { if ( name[0] )
    { 
	  sprintf(msg,"Cannot open datafile %s.\n",name);
      erroutstring(msg);
      if ( exit_after_error ) my_exit(1);
      name = NULL;
      while ( read_depth > (cmdfilename ? 2 : 1)  ) pop_commandfd(); 
      goto file_retry;
    }
    return; /* continue with old */
  }

#ifdef WIN32
#ifdef MPI_EVOLVER
  sprintf(console_title,"Surface Evolver MPI - %s",name);
#else
  sprintf(console_title,"Surface Evolver - %s",name);
#endif
  SetConsoleTitleA(console_title);
#endif

emptybailout:

  ENTER_GRAPH_MUTEX;

  reset_web(); 

  init_view();

if (memdebug) memory_report();

  push_commandfd(newfd,name); /* start #include stack */

#if defined(__WIN32__) && defined(__BORLANDC__)
if ( heapcheck() < 0 )
  kb_error(1324,"Internal error: Corrupt heap.\n",UNRECOVERABLE);

#endif

  datafile_flag = 1;  /* so parser knows */
  datafile_input_flag = 1;  /* so lex input knows */
  cmdfile_stack[read_depth-1].top_datafile = 1;
  cmdptr = 0;

  if ( newfd ) 
    initialize();
  LEAVE_GRAPH_MUTEX;

  datafile_flag = 0;
  if ( read_depth > 0 )
        cmdfile_stack[read_depth-1].line = line_no;

  /* leave the read section unread: nothing after the element data runs */
  if ( bridge_data_only() && !parse_errors )
    while ( read_depth > (cmdfilename ? 2 : 1) ) pop_commandfd();

  if ( datafile_view_flag )
  { int i,j;
    REAL sum; 

    for ( sum = 0.0, i = 0 ; i < 3 ; i++ )
      for ( j = 0 ; j < 3 ; j++ ) sum += fabs(view[i][j]);
    overall_size = 3/sum;
    dont_resize_flag = 1;
  }
  else
  { 
    resize(); 
  }
  graph_new_surface(); /* tell graphics we have new one */

  if ( parse_errors ) 
  { while ( (read_depth > 1) ) pop_commandfd();
     kb_error(1325,"Invalid datafile.  Surface may not be in a consistent state.\n",RECOVERABLE);
  }

  run_checks();
  update_display();
  
  #ifndef MPI_EVOLVER
  calc_content(Q_ENERGY|Q_FIXED|Q_INFO|Q_RENORMALIZE);
  if ( web.torus_flag ) fix_volconst();
  calc_pressure();
  calc_energy();  /* just to get initial total area */
  target_length = web.total_area; /* for square curvature string model */
  if ( OOGL_flag ) ask_wrap_display();
  #endif 
} // end startup()

#ifdef THREADS
/****************************************************************************
*****************************************************************************
    Multi-threading for multi-processing with shared memory.
****************************************************************************/

/*****************************************************************************
*
* function: task_caller()
*
* purpose: provide common place for various type worker threads to
*          call the desired task.
*/
void task_caller(int thread_tasknum)
{ 
  struct thread_data *data = GET_THREAD_DATA;
  long long int task_caller_elapsed_time;
  long long int now;
  data->task_state = 1;

PROF_NOW(now);

PROF_START(task_caller)
  switch ( thread_tasknum )
    {
      case TH_PROJECT_ALL_TEST: thread_project_all(TEST_MOVE); break;
      case TH_PROJECT_ALL_ACTUAL: thread_project_all(ACTUAL_MOVE); break;
      case TH_CALC_FACET_ENERGY:
             thread_calc_facet_energy(); break;
      case TH_BAND_LOOP: thread_band_loop(); break;
      case TH_VERTEX_LOOP: thread_vertex_loop(); break;
      case TH_DUMP_TEXT: thread_dump_text(); break;
      case TH_MEASURE: thread_measure(); break;
      case TH_MULTI_CALC_QUANT: multi_calc_quants(m_type); break;
      case TH_MULTI_QUANT_GRADS: m_calc_quant_grads(m_type); break;
      case TH_FIX_GRADS: thread_add_gradients(); break;
      case TH_MULTI_QUANT_HESS: m_calc_quant_hess(m_type); break;
      case TH_MATCH_BLOCKS: thread_match_blocks(); break;
      case TH_ADD_BLOCKS: thread_add_blocks(); break;
      case TH_MOVE_VERTICES: thread_move_vertices(); break;
      case TH_CALC_FACET_VOLUME: thread_calc_facet_volume(); break;
      case TH_CALC_EDGE_CON_VOLUME: thread_calc_edge_con_volume(); break;
      case TH_CALC_EDGE_ENERGY: thread_calc_edge_energy(); break;
      case TH_GAP_ENERGY: thread_gap_energy(); break;
      case TH_CALC_EDGES: thread_calc_edges(); break;
      case TH_LEFTSIDE: case TH_RIGHTSIDE: case TH_VOLUME_RESTORE:
             thread_fixvol(thread_tasknum); break;
      case TH_SAVE_COORDS: thread_save_coords(); break;
      case TH_RESTORE_COORDS: thread_restore_coords(); break;
      default: sprintf(errmsg,"Invalid thread task: %d\n",thread_tasknum);
               kb_error(2192,errmsg,UNRECOVERABLE);
    }
PROF_FINISH(task_caller)

#ifdef  ZZZZZ
if(verbose_flag)
{ char *taskname;
  switch ( thread_tasknum )
    {
      case TH_PROJECT_ALL_TEST: taskname="thread_project_all"; break;
      case TH_PROJECT_ALL_ACTUAL: taskname="thread_project_all"; break;
      case TH_CALC_FACET_ENERGY:
             taskname="thread_calc_facet_energy"; break;
      case TH_BAND_LOOP: taskname="thread_band_loop"; break;
      case TH_VERTEX_LOOP: taskname="thread_vertex_loop"; break;
      case TH_MEASURE: taskname="thread_measure"; break;
      case TH_MULTI_CALC_QUANT: taskname="multi_calc_quants"; break;
      case TH_MULTI_QUANT_GRADS: taskname="m_calc_quant_grads"; break;
      case TH_FIX_GRADS: taskname="thread_add_gradients"; break;
      case TH_MULTI_QUANT_HESS: taskname="m_calc_quant_hess"; break;
      case TH_MATCH_BLOCKS: taskname="thread_match_blocks"; break;
      case TH_ADD_BLOCKS: taskname="thread_add_blocks"; break;
      case TH_CALC_FACET_VOLUME: taskname="thread_calc_facet_volume"; break;
      case TH_CALC_EDGE_CON_VOLUME: taskname="thread_calc_edge_con_volume"; break;
      default: taskname="default";
    }
printf("%30s",taskname);
PROF_PRINT(task_caller)
}
#endif

  data->task_state = 2;

} // end task_caller()

/*****************************************************************************
*
* function: worker_error()
*
* purpose: Error handling in a worker thread, called by kb_error().  Records
*          the error and jumps back to run_task(), so the thread still reaches
*          the barrier that thread_launch() waits at.  Returns if the caller
*          is not a worker thread, or if the error is a plain warning.
*/

static jmp_buf worker_jumpbuf[MAXPROCS];  /* back to run_task() */

void worker_error(
  int errnum,
  char *emsg,
  int mode
)
{ struct thread_data *data = GET_THREAD_DATA;
  int i;

  if ( (data == NULL) || !data->task_running ) return;
  if ( mode == WARNING )
  { if ( !exit_after_warning && !break_on_warning ) return;
    for ( i = 0 ; i < warnings_suppressed_count ; i++ )
      if ( errnum == warnings_suppressed[i] ) return;
  }

  data->error_number = errnum;
  data->error_mode = mode;
  /* leave room for what kb_error() adds */
  strncpy(data->error_text,emsg,ERRMSGSIZE-200);
  data->error_text[ERRMSGSIZE-200] = 0;
  data->error_trace_count = eval_stack_trace_spot;
  for ( i = 0 ; i < eval_stack_trace_spot ; i++ )
    data->error_trace[i] = eval_stack_trace[i];
  data->error_flag = 1;
  longjmp(worker_jumpbuf[data->worker_id],1);
} // end worker_error()

/*****************************************************************************
*
* function: run_task()
*
* purpose: Run one task in a worker thread and come back even if it fails.
*          Called by th_worker() in thpool.c and by run_main_task().
*/

void run_task(struct thread_data *data)
{
#ifdef PTHREAD_LOG
{ /* log thread event */
   rdtsc(data->events[data->eventcount].time_low,
         data->events[data->eventcount].time_high);
  data->events[data->eventcount].type = thread_task;
  data->eventcount++;
}
#endif
  data->error_flag = 0;
  data->force_band = data->band_guest = 0;
  eval_stack_trace_spot = 0;
  data->stack_top = data->eval_stack;
  data->frame_spot = 0;
  if ( setjmp(worker_jumpbuf[data->worker_id]) == 0 )
  { data->task_running = 1;
    task_caller(thread_task);
  }
  else
  { /* stopped by worker_error() */
    if ( data->web_locked ) myunlock_web();
    if ( data->element_locked ) myunlock_element(NULLID);
    FPRESET;
  }
  data->task_running = 0;
#ifdef PTHREAD_LOG
{ /* log thread event */
   rdtsc(data->events[data->eventcount].time_low,
         data->events[data->eventcount].time_high);
  data->events[data->eventcount].type = -thread_task;
  data->eventcount++;
}
#endif
} // end run_task()

/*****************************************************************************
*
* function: run_main_task()
*
* purpose: Do the part of worker 0 in the main thread, with the data of that
*          worker.  The call trace of the main thread stays as it was.
*/

void run_main_task(void)
{ struct treenode *trace[TRACEMAX+2];
  int spot = eval_stack_trace_spot;

  memcpy((char*)trace,(char*)eval_stack_trace,spot*sizeof(struct treenode *));
#ifdef WINTHREADS
  TlsSetValue(thread_data_key,(void*)thread_data_ptrs[0]);
#else
  pthread_setspecific(thread_data_key,(void*)thread_data_ptrs[0]);
#endif
  run_task(thread_data_ptrs[0]);
#ifdef WINTHREADS
  TlsSetValue(thread_data_key,(void*)&default_thread_data);
#else
  pthread_setspecific(thread_data_key,(void*)&default_thread_data);
#endif
  memcpy((char*)eval_stack_trace,(char*)trace,spot*sizeof(struct treenode *));
  eval_stack_trace_spot = spot;
} // end run_main_task()

/*****************************************************************************
*
* function: report_worker_error()
*
* purpose: Called in the main thread when all workers have finished a task.
*          Raises the error of the first worker that failed, if any.  The
*          choice does not depend on timing.
*/

static void report_worker_error(void)
{ int i,k;

  for ( i = 0 ; i < nprocs ; i++ )
  { struct thread_data *data = thread_data_ptrs[i];
    if ( !data->error_flag ) continue;
    for ( k = 0 ; k < nprocs ; k++ )
      thread_data_ptrs[k]->error_flag = 0;
    /* calls in the worker continue the main thread's call trace */
    for ( k = 0 ; k < data->error_trace_count
                      && eval_stack_trace_spot < TRACEMAX ; k++ )
      eval_stack_trace[eval_stack_trace_spot++] = data->error_trace[k];
    strcpy(errmsg,data->error_text);
    kb_error(data->error_number,errmsg,data->error_mode);
    return;
  }
} // end report_worker_error()
#endif

#ifdef THREADS
/**************************************************************************
*
* function: thread_launch()
*
* purpose: Let all worker threads do a task, and wait until they are done.
*          Tasks with runs also have their sums added; see runs.c.
*/

void thread_launch(int task, int element_type)
{ int runs = (task != TH_BAND_LOOP) && (task != TH_FIX_GRADS) &&
             (task != TH_MATCH_BLOCKS) && (task != TH_ADD_BLOCKS) &&
             (task != TH_DUMP_TEXT);

  PERF_BEGIN(PERF_THREAD_LAUNCH);
  PERF_COUNT(PERF_THREAD_LAUNCHES,1);
  if ( runs )
  { runs_begin(element_type);
    if ( task == TH_MULTI_QUANT_GRADS ) gradient_shelves_ready();
    if ( task == TH_MULTI_QUANT_HESS ) row_shelves_ready();
    if ( (task == TH_LEFTSIDE) || (task == TH_MULTI_QUANT_HESS) ||
         (task == TH_RIGHTSIDE) ||
         (task == TH_CALC_FACET_ENERGY) || (task == TH_CALC_EDGE_CON_VOLUME) ||
         (task == TH_CALC_EDGE_ENERGY) ||
         (task == TH_GAP_ENERGY) ) products_ready();
  }
  else if ( task == TH_BAND_LOOP ) force_bands_ready();

  thread_task = task; 
  th_pool_run();
  report_worker_error();
  if ( runs ) runs_finish();
  PERF_END(PERF_THREAD_LAUNCH);

#ifdef PTHREAD_LOG
{ /* log thread event */
   rdtsc(main_events[main_eventcount].time_low,
         main_events[main_eventcount].time_high);
  main_events[main_eventcount].type = 0;
  main_eventcount++;
}
#endif
} // end thread_launch()
#endif

#ifndef THREADS
void thread_launch(int task, int element_type)
{ sprintf(errmsg,"Internal error. Function thread_launch called in non-threaded Evolver. Task %d, type %d.\n",task,element_type);
  kb_error(2193,errmsg,RECOVERABLE);
}
#endif



/***************************************************************************
*
*/

#ifdef WINTHREADS
/* Indirection to lock functions to avoid including windows.h everywhere */
int mylock_element(element_id id)
{  if ( TryEnterCriticalSection(element_mutex_ptr)==0 )
    {EnterCriticalSection(element_mutex_ptr);
     element_locks++;
    }
   else element_unlocks++; 
   GET_THREAD_DATA->element_locked = 1;
   return 0;  /* so can be used in conditionals */
}
int myunlock_element(element_id id)
{  GET_THREAD_DATA->element_locked = 0;
   LeaveCriticalSection(element_mutex_ptr); 
   return 0;
}
int mylock_web(void)
{  if ( TryEnterCriticalSection(web_mutex_ptr)==0 )
    {EnterCriticalSection(web_mutex_ptr);
     web_locks++;
    }
   else web_unlocks++; 
   GET_THREAD_DATA->web_locked = 1;
   return 0;
}
int myunlock_web(void)
{  GET_THREAD_DATA->web_locked = 0;
   LeaveCriticalSection(web_mutex_ptr); 
   return 0;
}
struct thread_data *win_get_thread_data(DWORD key)
{ return (struct thread_data *)TlsGetValue(key);
}
#endif

#ifdef PTHREADS
/* One mutex for all elements, as in the Windows build. */
int mylock_element(element_id id)
{ pthread_mutex_lock(&element_mutex);
  GET_THREAD_DATA->element_locked = 1;
  return 0;  /* so can be used in conditionals */
}
int myunlock_element(element_id id)
{ GET_THREAD_DATA->element_locked = 0;
  pthread_mutex_unlock(&element_mutex);
  return 0;
}
int mylock_web(void)
{ if ( pthread_mutex_trylock(&web_mutex) == EBUSY )
  { pthread_mutex_lock(&web_mutex);
    web_locks++;
  }
  else web_unlocks++;
  GET_THREAD_DATA->web_locked = 1;
  return 0;
}
int myunlock_web(void)
{ GET_THREAD_DATA->web_locked = 0;
  pthread_mutex_unlock(&web_mutex);
  return 0;
}
#endif

/**************************************************************************
*
* function: find_cpu_speed()
* 
* purpose: tries to find out current CPU speed for profiling reports.
*/
void find_cpu_speed()
{
#if defined(_MSC_VER) && defined(PROFILING)
  { /* use high-performance counter to estimate frequency */
    LARGE_INTEGER freq,start,finish;
    long long int profstart,profnow;
    QueryPerformanceFrequency(&freq);
    PROF_NOW(profstart);
    PROF_NOW(profnow);
    QueryPerformanceCounter(&start);
    do {
      if ( profnow - profstart <= 0 )
      { /* something wrong; maybe hibernated in middle of loop! */
        return;
      }
      PROF_NOW(profnow);
    }
    while ( profnow - profstart < 100000000 );
    QueryPerformanceCounter(&finish);
    cpu_speed = (profnow-profstart)/
             ((finish.QuadPart-start.QuadPart)/(double)freq.QuadPart);
  }
#else
   cpu_speed = 3e9;  /* rough guess */
#endif
} // end find_cpu_speed()


