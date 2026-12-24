/* Real engine hooks; CLI builds compile them away. */
#ifndef EVOLVER_BRIDGE_H
#define EVOLVER_BRIDGE_H
#ifdef EVOLVER_BRIDGE
int bridge_open(int *,char ***);
void bridge_boundary(const char *);
void bridge_model_reset(void);
void bridge_error(int,const char *,int);
int bridge_input(char *,int,const char *,const char *);
int bridge_cancel_point(void);
int bridge_cancelled(void);
void bridge_geometry(void);
void bridge_repeat(int,const void *,long);
void bridge_close(int);
void bridge_system(const char *);
int bridge_sandboxed(void);
int bridge_data_only(void);
#ifdef WIN32
FILE *bridge_fopen(const char *,const char *);
#define fopen bridge_fopen
struct bridge_finddata { char name[1040]; };
intptr_t bridge_findfirst(const char *,struct bridge_finddata *);
#undef _finddata_t
#define _finddata_t bridge_finddata
#undef _findfirst
#define _findfirst bridge_findfirst
int bridge_chdir(const char *);
#define chdir bridge_chdir
#endif
#else
#define bridge_open(a,b) ((void)0)
#define bridge_boundary(a) ((void)0)
#define bridge_model_reset() ((void)0)
#define bridge_error(a,b,c) ((void)0)
#define bridge_close(a) ((void)0)
#define bridge_geometry() ((void)0)
#define bridge_repeat(a,b,c) ((void)0)
#define bridge_system(a) system(a)
#define bridge_sandboxed() 0
#define bridge_data_only() 0
#endif
#endif
