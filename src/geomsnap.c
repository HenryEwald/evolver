/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*************************************************************
*
*  File: geomsnap.c
*
*  Purpose: Capture one complete, immutable display snapshot from the
*           existing graphgen() pipeline for the isolated GUI engine.
*
*  Coordinate space.  graphgen() hands a backend homogeneous coordinates that
*  have already been through every model-dependent step: torus wrapping or
*  clipping, symmetry/view_transforms copy expansion, slice and clip planes,
*  arc and curved-element tessellation, and the homogeneous normalization that
*  divides by x[SDIM].  It has *not* been through the interactive camera: the
*  screen and PostScript backends multiply by `view` themselves (painter.c).
*  So the snapshot is in model display space, after graphgen and before the
*  camera, and the GUI applies only its own camera matrix.  That keeps the
*  audited transformation boundary in exactly one place, as GUI_PLAN section 5
*  requires, and stops the GUI repeating a transformation graphgen already did.
*
*  Approximation.  These are rendering primitives, not authoritative geometry.
*  They are tessellated, clipped, duplicated and narrowed to three components,
*  and they are emitted as IEEE binary64 regardless of the build's REAL.  Every
*  numerical value the GUI displays or edits comes from the phase-07 state
*  route instead (D-025), where REALs are round-trippable decimal strings.
*  The manifest says so explicitly with "approximate".
*
*  Identity.  Each primitive carries the packed, oriented source element ID it
*  came from, the packed vertex ID of each corner, and the index of the
*  view_transforms[] copy that produced it (-1 for the untransformed original).
*  Synthetic primitives with no source element carry NULLID.  Nothing here
*  retains an engine pointer: every field is copied out of the caller's
*  graphdata before the callback returns.
*
*/

#include "include.h"
#include "geomsnap.h"
#include "constraintvis.h"

#ifdef EVOLVER_BRIDGE

struct geom_snapshot geom_snap;

/* Separate growing sections, joined once graphgen() has returned normally.
   graphgen interleaves edges and facets, but the encoding keeps each kind in
   one contiguous run so a reader can stride it without a per-record tag. */
struct geom_section { unsigned char *bytes; size_t size,capacity; };
static struct geom_section geom_edges,geom_facets;
static int geom_capturing;

/***********************************************************************
*
* function: geom_room()
*
* purpose: Make room for n more bytes in a section, staying inside the
*          protocol's one-snapshot ceiling.  Returns 0 when the snapshot
*          must be truncated rather than grown.
*/

static int geom_room(sec,n)
struct geom_section *sec;
size_t n;
{
  unsigned char *grown;
  size_t want;
  if ( geom_edges.size + geom_facets.size + GEOM_HEADER_BYTES + n >
       (size_t)GEOM_MAX_BYTES )
    return 0;
  if ( sec->size + n <= sec->capacity ) return 1;
  want = sec->capacity ? 2*sec->capacity : 65536;
  while ( want < sec->size + n ) want *= 2;
  /* Plain C allocation owned by this file.  The engine allocators are not
     used here: a recoverable error inside graphgen() longjmps past every
     cleanup, and this buffer must survive to be discarded deliberately. */
  grown = (unsigned char *)realloc(sec->bytes,want);
  if ( !grown ) return 0;
  sec->bytes = grown; sec->capacity = want;
  return 1;
}

/* Big-endian writers, matching the transport header's byte order. */

static void geom_u32(sec,v)
struct geom_section *sec;
unsigned long v;
{
  unsigned char *p = sec->bytes + sec->size;
  p[0] = (unsigned char)((v>>24)&0xFF); p[1] = (unsigned char)((v>>16)&0xFF);
  p[2] = (unsigned char)((v>>8)&0xFF);  p[3] = (unsigned char)(v&0xFF);
  sec->size += 4;
}

static void geom_u64(sec,v)
struct geom_section *sec;
unsigned long long v;
{
  unsigned char *p = sec->bytes + sec->size;
  int i;
  for ( i = 0 ; i < 8 ; i++ ) p[i] = (unsigned char)((v>>(56-8*i))&0xFF);
  sec->size += 8;
}

static void geom_f64(sec,v)
struct geom_section *sec;
double v;
{
  /* memcpy through a fixed-width integer, then write big-endian, so the
     result does not depend on this host's float or integer byte order. */
  unsigned long long bits;
  memcpy((char *)&bits,(char *)&v,8);
  geom_u64(sec,bits);
}

/***********************************************************************
*
* function: geom_finite()
*
* purpose: A primitive with a non-finite coordinate is dropped and counted
*          rather than published, so a reader never has to defend against
*          NaN or infinity.  Same tests bridge.c uses for REAL strings.
*/

static int geom_finite(v)
double v;
{
  if ( v != v ) return 0;               /* NaN */
  if ( v != 0.0 && v+v == v ) return 0; /* +/- infinity */
  return 1;
}

/* Copy min(SDIM,3) components out of one graphdata point, zero-filling the
   rest.  Components past the third are dropped; space_dimension in the
   manifest says how many the model actually had. */

static int geom_point(g,out)
struct graphdata *g;
double *out;
{
  int k;
  for ( k = 0 ; k < 3 ; k++ )
  { out[k] = (k < SDIM) ? (double)g->x[k] : 0.0;
    if ( !geom_finite(out[k]) ) return 0;
  }
  return 1;
}

static void geom_normal(g,out)
struct graphdata *g;
double *out;
{
  int k;
  for ( k = 0 ; k < 3 ; k++ )
  { out[k] = (k < SDIM) ? (double)g->norm[k] : 0.0;
    if ( !geom_finite(out[k]) ) out[k] = 0.0; /* a bad normal is only shading */
  }
}

/***********************************************************************
*
* function: geom_edge(), geom_facet()
*
* purpose: graphgen() device callbacks.  Record one primitive exactly as the
*          pipeline produced it.  Arcs never arrive because the capture
*          declares graph_capabilities 0, so graphgen tessellates them.
*/

/* D-146: graphgen's historical HIT_WALL test reads an edge attribute,
   although constraint projection maintains that bit on vertices only.
   The bridge classifies the source edge from its constraint map and both
   endpoints' active membership. No expression evaluation or solver writes;
   a shared inactive one-sided guard is not a contact edge. */
static unsigned int geom_edge_type (unsigned int,edge_id,facet_id);
static unsigned int geom_edge_type(type,e_id,f_id)
unsigned int type;
edge_id e_id;
facet_id f_id;
{
  conmap_t *map;
  unsigned int i;
  vertex_id tail,head;
  if ( (type & EBITS) == INVISIBLE_EDGE ) return type;
  if ( !valid_id(e_id) || id_type(e_id) != EDGE ) return type;
  if ( valid_id(f_id) && (get_fattr(f_id) & CONSTRAINT) ) return type;
  map = get_e_constraint_map(e_id);
  tail = get_edge_tailv(e_id);
  head = get_edge_headv(e_id);
  for ( i = 1 ; i <= map[0] ; i++ )
    if ( get_v_constraint_status(tail,map[i]&CONMASK) &&
         get_v_constraint_status(head,map[i]&CONMASK) )
      return type | CONSTRAINT_EDGE;
  return type;
}

static void geom_edge(g,e_id)
struct graphdata *g;
edge_id e_id;
{
  double a[3],b[3];
  int i;
  if ( !geom_capturing ) return;
  if ( !geom_point(g,a) || !geom_point(g+1,b) )
  { geom_snap.dropped++; return; }
  if ( !geom_room(&geom_edges,GEOM_EDGE_BYTES) )
  { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
  for ( i = 0 ; i < 3 ; i++ ) geom_f64(&geom_edges,a[i]);
  geom_u64(&geom_edges,(unsigned long long)g[0].v_id);
  for ( i = 0 ; i < 3 ; i++ ) geom_f64(&geom_edges,b[i]);
  geom_u64(&geom_edges,(unsigned long long)g[1].v_id);
  geom_u64(&geom_edges,(unsigned long long)e_id);
  geom_u32(&geom_edges,(unsigned long)(unsigned int)g[0].ecolor);
  geom_u32(&geom_edges,geom_edge_type((unsigned short)g[0].etype,e_id,NULLID));
  geom_u32(&geom_edges,(unsigned long)(unsigned int)g[0].flags);
  geom_u32(&geom_edges,(unsigned long)(unsigned int)graph_transform_index);
  geom_snap.edges++;
}

static void geom_facet(g,f_id)
struct graphdata *g;
facet_id f_id;
{
  double x[FACET_VERTS][3],n[FACET_VERTS][3];
  int i,k;
  if ( !geom_capturing ) return;
  for ( i = 0 ; i < FACET_VERTS ; i++ )
    if ( !geom_point(g+i,x[i]) )
    { geom_snap.dropped++; return; }
  for ( i = 0 ; i < FACET_VERTS ; i++ ) geom_normal(g+i,n[i]);
  if ( !geom_room(&geom_facets,geom_snap.facet_record_bytes) )
  { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
  for ( i = 0 ; i < FACET_VERTS ; i++ )
  { for ( k = 0 ; k < 3 ; k++ ) geom_f64(&geom_facets,x[i][k]);
    for ( k = 0 ; k < 3 ; k++ ) geom_f64(&geom_facets,n[i][k]);
    geom_u64(&geom_facets,(unsigned long long)g[i].v_id);
    /* Corner i carries the colour, type and packed source ID of the facet
       edge leaving it, so the wireframe a soapfilm model shows is in the
       facet record itself and each of its segments still names the engine
       edge it came from.  graphgen puts that ID in g[i].id, which is what
       the screen backend uses to pick a wireframe edge (glutgraph.c
       Oglz_facet); carrying it here is what lets a client label or select
       one without inventing an identity (phase 17). */
    geom_u32(&geom_facets,(unsigned long)(unsigned int)g[i].ecolor);
    geom_u32(&geom_facets,
        geom_edge_type((unsigned short)g[i].etype,g[i].id,f_id));
    geom_u64(&geom_facets,(unsigned long long)g[i].id);
  }
  geom_u64(&geom_facets,(unsigned long long)f_id);
  /* 2.70a changed UNSHOWN from -2 to -3. Keep the wire value frozen. */
  geom_u32(&geom_facets,(unsigned long)(unsigned int)
    (g[0].color == UNSHOWN ? -2 : g[0].color));
  geom_u32(&geom_facets,(unsigned long)(unsigned int)
    (g[0].backcolor == UNSHOWN ? -2 : g[0].backcolor));
  geom_u32(&geom_facets,(unsigned long)(unsigned int)g[0].flags);
  geom_u32(&geom_facets,(unsigned long)(unsigned int)graph_transform_index);
  if(geom_snap.constraint_preview) {
    geom_u64(&geom_facets,0);geom_u64(&geom_facets,0);
  }
  geom_snap.facets++;
}

/* Sampled constraints have no model-element identity. V3 identifies them
   separately; its reader never offers these triangles for model selection. */
static void geom_constraint_triangle(double point[3][3],double normal[3],int number)
{
  int i,k;
  if(!geom_room(&geom_facets,GEOM_CONSTRAINT_FACET_BYTES)) {
    geom_snap.flags|=GEOM_F_TRUNCATED;return;
  }
  for(i=0;i<3;i++) {
    for(k=0;k<3;k++)geom_f64(&geom_facets,point[i][k]);
    for(k=0;k<3;k++)geom_f64(&geom_facets,normal[k]);
    geom_u64(&geom_facets,0);geom_u32(&geom_facets,0);
    geom_u32(&geom_facets,0);geom_u64(&geom_facets,0);
  }
  geom_u64(&geom_facets,0);geom_u32(&geom_facets,9);geom_u32(&geom_facets,9);
  geom_u32(&geom_facets,0);geom_u32(&geom_facets,(unsigned int)-1);
  geom_u64(&geom_facets,(unsigned long long)number+1);geom_u64(&geom_facets,0);
  geom_snap.facets++;geom_snap.constraint_facets++;
}
static void geom_constraint_surfaces(void)
{
  unsigned long t;
  size_t model_bytes=geom_facets.size;
  unsigned long model_facets=geom_snap.facets;
  if(geom_snap.flags&GEOM_F_TRUNCATED)return;
  for(t=0;t<convis.count;t++) {
    struct convis_triangle *triangle=&convis.triangles[t];
    double polygon[MAXCLIPS+6][3],next[MAXCLIPS+6][3],point[3][3];
    int count=3,plane,i,j,k,out;
    for(i=0;i<3;i++)for(k=0;k<3;k++)polygon[i][k]=triangle->point[i][k];
    /* Same inside test as graphgen.c clip_facet: offset - normal.p >= 0.
       Constraint previews are sampled before clipping and cache that mesh. */
    if(clip_view_flag)for(plane=0;plane<MAXCLIPS && count;plane++) {
      out=0;
      for(i=0;i<count;i++) {
        double a=(double)clip_coeff[plane][SDIM],b=a;
        j=(i+1)%count;
        for(k=0;k<3;k++){a-=(double)clip_coeff[plane][k]*polygon[i][k];b-=(double)clip_coeff[plane][k]*polygon[j][k];}
        if(a>=0){for(k=0;k<3;k++)next[out][k]=polygon[i][k];out++;}
        if((a<0)!=(b<0)){double ratio=a/(a-b);for(k=0;k<3;k++)next[out][k]=polygon[i][k]+ratio*(polygon[j][k]-polygon[i][k]);out++;}
      }
      count=out;for(i=0;i<count;i++)for(k=0;k<3;k++)polygon[i][k]=next[i][k];
    }
    for(i=1;i+1<count;i++) {
      for(k=0;k<3;k++){point[0][k]=polygon[0][k];point[1][k]=polygon[i][k];point[2][k]=polygon[i+1][k];}
      geom_constraint_triangle(point,triangle->normal,triangle->number);
    }
    if(geom_snap.flags&GEOM_F_TRUNCATED)break;
  }
  /* The transport ceiling includes model geometry. Keep that model, but
     discard the whole wall layer if it cannot fit; never publish half a
     tank or silently lose the vanes at the end of the capture. */
  if(geom_snap.flags&GEOM_F_TRUNCATED) {
    geom_facets.size=model_bytes;geom_snap.facets=model_facets;
    geom_snap.constraint_facets=0;
  }
}

static void geom_null_start (void) {}
static void geom_null_display(t)
struct tsort *t;
{ (void)t; }

/***********************************************************************
*
* function: geom_snapshot_discard()
*
* purpose: Drop any captured or partially captured snapshot.  Safe to call
*          at any time, including after a recoverable error unwound the
*          capture, and it is what keeps a partial capture unpublishable.
*/

void geom_snapshot_discard()
{
  free(geom_edges.bytes); geom_edges.bytes = NULL;
  geom_edges.size = geom_edges.capacity = 0;
  free(geom_facets.bytes); geom_facets.bytes = NULL;
  geom_facets.size = geom_facets.capacity = 0;
  free(geom_snap.bytes);
  memset((char *)&geom_snap,0,sizeof(geom_snap));
  geom_capturing = 0;
}

/***********************************************************************
*
* function: geom_assemble()
*
* purpose: Join the header and the two sections into one immutable buffer.
*/

static int geom_assemble()
{
  struct geom_section head;
  size_t total = GEOM_HEADER_BYTES + geom_edges.size + geom_facets.size;
  head.bytes = (unsigned char *)calloc(total,1);
  if ( !head.bytes ) return 0;
  head.size = 0; head.capacity = total;
  memcpy((char *)head.bytes,geom_snap.constraint_preview?"EVGEOMS3":GEOM_MAGIC,8); head.size = 8;
  geom_u32(&head,(unsigned long)GEOM_HEADER_BYTES);
  geom_u32(&head,(unsigned long)geom_snap.space_dimension);
  geom_u32(&head,(unsigned long)geom_snap.coordinates_emitted);
  geom_u32(&head,(unsigned long)geom_snap.flags);
  geom_u32(&head,(unsigned long)GEOM_EDGE_BYTES);
  geom_u32(&head,(unsigned long)geom_snap.facet_record_bytes);
  geom_u32(&head,geom_snap.edges);
  geom_u32(&head,geom_snap.facets);
  geom_u32(&head,(unsigned long)GEOM_HEADER_BYTES);
  geom_u32(&head,(unsigned long)(GEOM_HEADER_BYTES+geom_edges.size));
  geom_u32(&head,geom_snap.dropped);
  geom_u32(&head,(unsigned long)0);          /* reserved */
  geom_u64(&head,(unsigned long long)0);     /* reserved */
  /* 8 + 12*4 + 8 = 64 == GEOM_HEADER_BYTES, so the offsets written above
     are the real section starts. */
  memcpy((char *)(head.bytes+GEOM_HEADER_BYTES),(char *)geom_edges.bytes,
      geom_edges.size);
  memcpy((char *)(head.bytes+GEOM_HEADER_BYTES+geom_edges.size),
      (char *)geom_facets.bytes,geom_facets.size);
  geom_snap.bytes = head.bytes; geom_snap.size = total;
  geom_snap.capacity = total;
  return 1;
}

/***********************************************************************
*
* function: geom_snapshot_capture()
*
* purpose: Run one graphgen() pass into this backend and assemble the
*          result.  Returns 1 only when graphgen() returned normally and
*          the buffer was assembled; a recoverable error inside graphgen()
*          never reaches the return, so geom_snap.complete stays 0 and the
*          partial capture cannot be published.
*/

int geom_snapshot_capture()
{
  geom_snapshot_discard();
  geom_snap.constraint_preview=convis_prepare();
  geom_snap.facet_record_bytes=geom_snap.constraint_preview?GEOM_CONSTRAINT_FACET_BYTES:GEOM_FACET_BYTES;
  geom_snap.space_dimension = SDIM;
  geom_snap.coordinates_emitted = SDIM < 3 ? SDIM : 3;
  geom_snap.representation =
      web.representation==STRING ? "string" :
      web.representation==SOAPFILM ? "soapfilm" :
      web.representation==SIMPLEX ? "simplex" : "unknown";
  geom_snap.model_type =
      web.modeltype==LINEAR ? "linear" :
      web.modeltype==QUADRATIC ? "quadratic" :
      web.modeltype==LAGRANGE ? "lagrange" : "unknown";
  geom_snap.torus_mode =
      torus_display_mode==TORUS_RAW_MODE ? "raw" :
      torus_display_mode==TORUS_CONNECTED_MODE ? "connected" :
      torus_display_mode==TORUS_CLIPPED_MODE ? "clipped" : "default";

  graph_callbacks_push();
  init_graphics = null_function;
  finish_graphics = null_function;
  graph_start = geom_null_start;
  graph_end = null_function;
  graph_edge = geom_edge;
  graph_facet = geom_facet;
  display_edge = geom_null_display;
  display_facet = geom_null_display;
  edgewidths = otherwidths;
  need_bounding_box = 0;
  graph_capabilities = 0;   /* no arcs: graphgen tessellates curved edges */
  lazy_transforms_flag = 0; /* graphgen expands every copy: one boundary */

  geom_capturing = 1;
  graphgen();
  geom_capturing = 0;
  graph_callbacks_pop();
  if(geom_snap.constraint_preview)geom_constraint_surfaces();

  /* The camera the device backend would apply, copied after graphgen so the
     snapshot carries the same view the surface was generated against.  view
     is only allocated once init_view() has run for a model. */
  geom_snap.view_dimension = 0;
  if ( view && HOMDIM > 0 && HOMDIM <= MAXCOORD+1 )
  { int i,j;
    geom_snap.view_dimension = HOMDIM;
    for ( i = 0 ; i < HOMDIM ; i++ )
      for ( j = 0 ; j < HOMDIM ; j++ )
        geom_snap.view_matrix[i][j] = view[i][j];
  }

  geom_snap.transform_count = transform_count;
  geom_snap.transforms_shown = transforms_flag ? 1 : 0;
  if ( transforms_flag && transform_count > 1 ) geom_snap.flags |= GEOM_F_COPIES;
  if ( web.torus_flag || web.torus_display_period ) geom_snap.flags |= GEOM_F_TORUS;
  if ( clip_view_flag ) geom_snap.flags |= GEOM_F_CLIP;
  if ( slice_view_flag ) geom_snap.flags |= GEOM_F_SLICE;

  if ( !geom_assemble() ) { geom_snapshot_discard(); return 0; }
  geom_snap.complete = 1;
  return 1;
}

#endif
