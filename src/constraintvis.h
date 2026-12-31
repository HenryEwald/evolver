/* D-197: engine-owned, display-only sampling of level-set constraints. */
#ifndef EVOLVER_CONSTRAINTVIS_H
#define EVOLVER_CONSTRAINTVIS_H
#ifdef EVOLVER_BRIDGE
#define CONVIS_MAX_SURFACES 16
/* D-222: display patch rows; independent of the 16 selected surfaces. */
#define CONVIS_MAX_PATCHES 1024
#define CONVIS_MAX_TRIANGLES 32768
struct convis_triangle { double point[3][3],normal[3]; int number; };
struct convis_snapshot {
  struct convis_triangle *triangles;
  unsigned long count,dropped;
  int enabled,complete,truncated,resolution;
  int requested;        /* resolution asked for, before a fallback */
  int clip_constraint;  /* a constraint, -1 for none, -2 for automatic */
  int automatic;        /* shown by default, not by a request */
  int selected[CONVIS_MAX_SURFACES];            /* numbers plus one */
  int guards[CONVIS_MAX_SURFACES],guard_count;  /* constraints that clip */
  /* D-299: pairs (constraint, the drawn constraint with the same surface) */
  int coincident[CONVIS_MAX_SURFACES][2],coincident_count;
  unsigned long builds;
  double low[3],high[3];
};
extern struct convis_snapshot convis;
int convis_supported (void);
const char *convis_reason (void);
int convis_prepare (void);
int convis_config (int *,int *,int *);
void convis_reset (void);
void convis_error_cleanup (void);
/* Called first by kb_error: a formula error while sampling is not an error. */
int convis_trap (int mode);
/* False if the formula needs an element, so that it cannot be sampled. */
int convis_drawable (int number);
#endif
#endif
