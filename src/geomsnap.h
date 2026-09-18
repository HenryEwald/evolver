/* Geometry snapshot capture for the isolated GUI engine (phase 08).
   Compiled only with EVOLVER_BRIDGE; the CLI never sees it. */
#ifndef EVOLVER_GEOMSNAP_H
#define EVOLVER_GEOMSNAP_H
#ifdef EVOLVER_BRIDGE

/* Wire name of the frozen primitive encoding; see planning/gui/protocol.md. */
#define GEOM_ENCODING "evolver-primitives-v1"
#define GEOM_MAGIC "EVGEOMS1"
#define GEOM_HEADER_BYTES 64
#define GEOM_EDGE_BYTES 88
#define GEOM_FACET_BYTES 216
/* One snapshot is at most 256 chunks of 65,536 bytes (protocol v1). */
#define GEOM_MAX_BYTES (16*1024*1024)

/* Header flag bits, repeated in the JSON manifest so a reader that only has
   the control frame still knows which transformations were already applied. */
#define GEOM_F_TRUNCATED  0x1
#define GEOM_F_COPIES     0x2
#define GEOM_F_TORUS      0x4
#define GEOM_F_CLIP       0x8
#define GEOM_F_SLICE      0x10

struct geom_snapshot {
  unsigned char *bytes;   /* assembled snapshot, owned here, never engine memory */
  size_t size,capacity;
  unsigned long edges,facets,dropped;
  int flags;
  int space_dimension;    /* SDIM at capture */
  int coordinates_emitted;/* model components copied; a point always holds 3 */
  int transform_count;    /* view_transforms[] entries graphgen could expand */
  int transforms_shown;   /* whether the `transforms` toggle was on */
  const char *representation,*model_type,*torus_mode;
  int complete;           /* set only after graphgen() returned normally */
};
extern struct geom_snapshot geom_snap;

int geom_snapshot_capture ARGS((void));
void geom_snapshot_discard ARGS((void));

#endif
#endif
