/* Geometry snapshot capture for the isolated GUI engine (phase 08).
   Compiled only with EVOLVER_BRIDGE; the CLI never sees it. */
#ifndef EVOLVER_GEOMSNAP_H
#define EVOLVER_GEOMSNAP_H
#ifdef EVOLVER_BRIDGE

/* Wire name of the frozen primitive encoding; see planning/gui/protocol.md. */
#define GEOM_ENCODING "evolver-primitives-v2"
#define GEOM_MAGIC "EVGEOMS2"
#define GEOM_HEADER_BYTES 64
#define GEOM_EDGE_BYTES 88
#define GEOM_FACET_BYTES 240
#define GEOM_CONSTRAINT_ENCODING "evolver-primitives-v3"
#define GEOM_CONSTRAINT_FACET_BYTES 256
/* One snapshot is at most 256 chunks of 65,536 bytes (protocol v1), unless
   the client that started the engine asked for more; see
   geom_snapshot_limit(). */
#define GEOM_MAX_BYTES (16*1024*1024)

/* Header flag bits, repeated in the JSON manifest so a reader that only has
   the control frame still knows which transformations were already applied. */
#define GEOM_F_TRUNCATED  0x1
#define GEOM_F_COPIES     0x2
#define GEOM_F_TORUS      0x4
#define GEOM_F_CLIP       0x8
#define GEOM_F_SLICE      0x10
#define GEOM_F_SIMPLIFIED 0x20  /* vertices merged to fit the ceiling (D-301) */

/* Half spaces a.x <= b, in model display space, that bound the part of the
   model a client wants in full detail (D-301). */
#define GEOM_REGION_PLANES 6

struct geom_snapshot {
  unsigned char *bytes;   /* assembled snapshot, owned here, never engine memory */
  size_t size,capacity;
  unsigned long edges,facets,dropped;
  int flags;
  int constraint_preview,facet_record_bytes;
  unsigned long constraint_facets;
  int space_dimension;    /* SDIM at capture */
  int coordinates_emitted;/* model components copied; a point always holds 3 */
  int transform_count;    /* view_transforms[] entries graphgen could expand */
  int transforms_shown;   /* whether the `transforms` toggle was on */
  const char *representation,*model_type,*torus_mode;
  /* The engine's interactive camera at capture time (phase 09, D-029).  It is
     deliberately *not* applied to the coordinates: graphgen leaves the camera
     to the device backend, so the GUI is that backend and applies it itself.
     Copied here so one snapshot carries one complete, immutable camera. */
  int view_dimension;                       /* HOMDIM at capture, 0 if none */
  REAL view_matrix[MAXCOORD+1][MAXCOORD+1]; /* row major, view[i][j] */
  unsigned long source_facets,source_edges; /* before merging (D-301) */
  int region_exact;       /* no vertex inside the region was merged */
  int complete;           /* set only after graphgen() returned normally */
};
extern struct geom_snapshot geom_snap;

int geom_snapshot_capture (void);
size_t geom_snapshot_limit (void);
void geom_snapshot_discard (void);
void geom_region_set (int,double (*)[4]);
extern int geom_region_count;
extern double geom_region[GEOM_REGION_PLANES][4];

#endif
#endif
