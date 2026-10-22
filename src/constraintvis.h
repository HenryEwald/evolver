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
  int enabled,complete,truncated,resolution,clip_constraint;
  unsigned long builds;
  double low[3],high[3];
};
extern struct convis_snapshot convis;
int convis_supported ARGS((void));
const char *convis_reason ARGS((void));
int convis_prepare ARGS((void));
int convis_config ARGS((int *,int *,int *));
void convis_reset ARGS((void));
void convis_error_cleanup ARGS((void));
#endif
#endif
