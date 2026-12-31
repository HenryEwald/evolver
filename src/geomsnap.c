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
#include "../gui/protocol/protocol.h"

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
* function: geom_snapshot_limit()
*
* purpose: Largest snapshot in bytes.  16 MiB holds 69,905 facets, fewer
*          than a cube refined six times, so a client that can take more
*          starts the engine with EVOLVER_GEOMETRY_MIB=17..128 (D-300).
*          Any other value keeps the protocol v1 ceiling.
*/

size_t geom_snapshot_limit()
{
  static size_t limit;
  if ( !limit )
  { char *text = getenv("EVOLVER_GEOMETRY_MIB");
    int mib = text ? atoi(text) : 0;
    limit = (size_t)GEOM_MAX_BYTES;
    if ( mib > 16 && mib <= (int)EVG_GEOMETRY_MIB_MAX )
      limit = (size_t)mib*1024*1024;
  }
  return limit;
}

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
       geom_snapshot_limit() )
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
*  Level of detail (D-301).  A mesh whose primitives do not fit under a
*  raised ceiling is drawn whole from fewer vertices.  Space is divided into
*  cells, every vertex in a cell moves to the first vertex met there, and a
*  facet left with fewer than three distinct corners is dropped.  The move
*  depends only on the vertex position, so neighbouring facets stay joined
*  and the surface has no holes.  Every corner is still a real vertex.
*
*  A client may name a region (its view).  Vertices inside keep their own
*  positions if they fit, otherwise they use smaller cells than the rest.
*/

struct geom_cell { long long at[3]; int used; unsigned long long id; double x[3]; };
#define GEOM_BINS 401
struct geom_tally { double count,count_in[GEOM_BINS],size_in[GEOM_BINS]; };

static int geom_last_stale;
int geom_region_count;
double geom_region[GEOM_REGION_PLANES][4];
static struct geom_cell *geom_cells;
static size_t geom_cell_slots,geom_cell_used;
static double geom_step[2];          /* cell size outside, inside; 0 is exact */
static int geom_merging,geom_counting;
static struct geom_tally geom_tallies[2][2]; /* edge or facet; outside, inside */
static double geom_low[3],geom_high[3];

void geom_region_set(count,plane)
int count;
double (*plane)[4];
{
  geom_region_count = count;
  geom_last_stale = 1; /* other cells are due */
  if ( count )
    memcpy((char *)geom_region,(char *)plane,count*sizeof(geom_region[0]));
}

static int geom_inside(x)
double *x;
{
  int i;
  for ( i = 0 ; i < geom_region_count ; i++ )
    if ( geom_region[i][0]*x[0] + geom_region[i][1]*x[1] +
         geom_region[i][2]*x[2] > geom_region[i][3] ) return 0;
  return 1;
}

/* Count primitives by size, so one crowded corner of a large model is not
   judged by the average facet.  A primitive is inside if any corner is. */
static void geom_tally(kind,x,corners)
int kind;
double (*x)[3];
int corners;
{
  double a[3],b[3],c[3],size;
  struct geom_tally *t;
  int i,k,bin,inside = 0;
  for ( i = 0 ; i < corners ; i++ )
  { if ( !inside ) inside = geom_inside(x[i]);
    for ( k = 0 ; k < 3 ; k++ )
    { if ( x[i][k] < geom_low[k] ) geom_low[k] = x[i][k];
      if ( x[i][k] > geom_high[k] ) geom_high[k] = x[i][k];
    }
  }
  for ( k = 0 ; k < 3 ; k++ ) a[k] = x[1][k] - x[0][k];
  if ( corners == 3 )
  { for ( k = 0 ; k < 3 ; k++ ) b[k] = x[2][k] - x[0][k];
    for ( k = 0 ; k < 3 ; k++ )
      c[k] = a[(k+1)%3]*b[(k+2)%3] - a[(k+2)%3]*b[(k+1)%3];
    size = sqrt(c[0]*c[0]+c[1]*c[1]+c[2]*c[2])/2;
  }
  else size = sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]);
  bin = 0;
  if ( size > 0 ) frexp(size,&bin);
  bin += GEOM_BINS/2;
  if ( bin < 0 ) bin = 0;
  if ( bin >= GEOM_BINS ) bin = GEOM_BINS-1;
  t = &geom_tallies[kind][inside];
  t->count++; t->count_in[bin]++; t->size_in[bin] += size;
}

/* Cell size that leaves about target primitives, or 0 to keep them all.  A
   surface of area A leaves about 3.2 A/h^2 triangles, a line of length L
   about 1.5 L/h segments, and no bin leaves more than it holds. */
static double geom_cell_size(kind,inside,target)
int kind,inside;
double target;
{
  struct geom_tally *t = &geom_tallies[kind][inside];
  double low = 0,high = 0,h,left,n;
  int i,step;
  if ( t->count <= target ) return 0;
  for ( i = 0 ; i < 3 ; i++ ) high += (geom_high[i]-geom_low[i])*(geom_high[i]-geom_low[i]);
  high = sqrt(high);
  for ( step = 0 ; step < 60 ; step++ )
  { h = (low+high)/2;
    if ( !(h > 0) ) break;
    for ( left = 0, i = 0 ; i < GEOM_BINS ; i++ )
    { n = kind ? 3.2*t->size_in[i]/h/h : 1.5*t->size_in[i]/h;
      left += n < t->count_in[i] ? n : t->count_in[i];
    }
    if ( left > target ) low = h; else high = h;
  }
  return high;
}

/* Choose both cell sizes for a budget of primitives of one kind.  The region
   takes up to four fifths; what it does not need goes to the rest. */
static void geom_plan(kind,budget)
int kind;
double budget;
{
  double in = geom_tallies[kind][1].count, share = 0.8*budget, h;
  if ( !geom_tallies[kind][0].count ) share = budget;
  h = geom_cell_size(kind,1,share);
  if ( h > geom_step[1] ) geom_step[1] = h;
  h = geom_cell_size(kind,0,budget-(in < share ? in : share));
  if ( h > geom_step[0] ) geom_step[0] = h;
}

static size_t geom_cell_slot(cells,slots,at,used)
struct geom_cell *cells;
size_t slots;
long long *at;
int used;
{
  unsigned long long key = (unsigned long long)used;
  size_t slot;
  int k;
  for ( k = 0 ; k < 3 ; k++ )
  { key = (key ^ (unsigned long long)at[k])*0x9E3779B97F4A7C15ULL;
    key ^= key >> 29;
  }
  for ( slot = (size_t)key & (slots-1) ; cells[slot].used ; slot = (slot+1)&(slots-1) )
    if ( cells[slot].used == used && cells[slot].at[0] == at[0] &&
         cells[slot].at[1] == at[1] && cells[slot].at[2] == at[2] ) break;
  return slot;
}

/* Move a vertex to the one that stands for its cell.  Returns 0 only when
   memory ran out. */
static int geom_merge(x,id)
double *x;
unsigned long long *id;
{
  struct geom_cell *cell;
  long long at[3];
  int k,inside = geom_inside(x);
  double h = geom_step[inside];
  if ( !(h > 0) ) return 1;
  for ( k = 0 ; k < 3 ; k++ ) at[k] = (long long)floor((x[k]-geom_low[k])/h);
  if ( 10*(geom_cell_used+1) > 7*geom_cell_slots )
  { size_t i,slots = geom_cell_slots ? 2*geom_cell_slots : 65536;
    struct geom_cell *grown =
      (struct geom_cell *)calloc(slots,sizeof(struct geom_cell));
    if ( !grown ) return 0;
    for ( i = 0 ; i < geom_cell_slots ; i++ )
      if ( geom_cells[i].used )
        grown[geom_cell_slot(grown,slots,geom_cells[i].at,geom_cells[i].used)] =
          geom_cells[i];
    free(geom_cells); geom_cells = grown; geom_cell_slots = slots;
  }
  cell = geom_cells + geom_cell_slot(geom_cells,geom_cell_slots,at,inside+1);
  if ( !cell->used )
  { cell->used = inside+1; cell->id = *id;
    for ( k = 0 ; k < 3 ; k++ ) { cell->at[k] = at[k]; cell->x[k] = x[k]; }
    geom_cell_used++;
  }
  for ( k = 0 ; k < 3 ; k++ ) x[k] = cell->x[k];
  *id = cell->id;
  return 1;
}

static int geom_same(a,b)
double *a,*b;
{ return a[0]==b[0] && a[1]==b[1] && a[2]==b[2]; }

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

static void geom_put_edge(a,b,tail,head,e_id,color,type,flags)
double *a,*b;
unsigned long long tail,head;
edge_id e_id;
int color;
unsigned int type;
int flags;
{
  int i;
  if ( !geom_room(&geom_edges,GEOM_EDGE_BYTES) )
  { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
  for ( i = 0 ; i < 3 ; i++ ) geom_f64(&geom_edges,a[i]);
  geom_u64(&geom_edges,tail);
  for ( i = 0 ; i < 3 ; i++ ) geom_f64(&geom_edges,b[i]);
  geom_u64(&geom_edges,head);
  geom_u64(&geom_edges,(unsigned long long)e_id);
  geom_u32(&geom_edges,(unsigned long)(unsigned int)color);
  geom_u32(&geom_edges,type);
  geom_u32(&geom_edges,(unsigned long)(unsigned int)flags);
  geom_u32(&geom_edges,(unsigned long)(unsigned int)graph_transform_index);
  geom_snap.edges++;
}

static void geom_edge(g,e_id)
struct graphdata *g;
edge_id e_id;
{
  double x[2][3];
  unsigned long long id[2];
  if ( !geom_capturing ) return;
  if ( !geom_point(g,x[0]) || !geom_point(g+1,x[1]) )
  { geom_snap.dropped++; return; }
  id[0] = (unsigned long long)g[0].v_id; id[1] = (unsigned long long)g[1].v_id;
  if ( geom_counting ) { geom_tally(0,x,2); geom_snap.source_edges++; }
  if ( geom_merging )
  { if ( !geom_merge(x[0],id) || !geom_merge(x[1],id+1) )
    { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
    if ( geom_same(x[0],x[1]) ) return;
  }
  geom_put_edge(x[0],x[1],id[0],id[1],e_id,g[0].ecolor,
      geom_edge_type((unsigned short)g[0].etype,e_id,NULLID),g[0].flags);
}

static void geom_facet(g,f_id)
struct graphdata *g;
facet_id f_id;
{
  double x[FACET_VERTS][3],n[FACET_VERTS][3];
  unsigned long long id[FACET_VERTS];
  int i,k,corner[FACET_VERTS],side[FACET_VERTS],turned = 0;
  if ( !geom_capturing ) return;
  for ( i = 0 ; i < FACET_VERTS ; i++ )
    if ( !geom_point(g+i,x[i]) )
    { geom_snap.dropped++; return; }
  if ( geom_counting ) { geom_tally(1,x,3); geom_snap.source_facets++; }
  /* The rest of a pass that already overflowed only counts. */
  if ( geom_counting && (geom_snap.flags & GEOM_F_TRUNCATED) ) return;
  for ( i = 0 ; i < FACET_VERTS ; i++ )
  { geom_normal(g+i,n[i]); corner[i] = side[i] = i;
    id[i] = (unsigned long long)g[i].v_id;
  }
  if ( geom_merging )
  { double was[3],now[3],length = 0,dot = 0;
    int published = normflag;
    for ( k = 0 ; k < 3 ; k++ )
    { int a = (k+1)%3,b = (k+2)%3;
      was[k] = (x[1][a]-x[0][a])*(x[2][b]-x[0][b])
             - (x[1][b]-x[0][b])*(x[2][a]-x[0][a]);
      length += was[k]*was[k];
    }
    length = sqrt(length);
    for ( i = 0 ; i < FACET_VERTS ; i++ )
      if ( !geom_merge(x[i],id+i) )
      { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
    if ( geom_same(x[0],x[1]) || geom_same(x[1],x[2]) || geom_same(x[2],x[0]) )
    { /* The facet is gone, but a boundary, triple or constraint line it
         carried must not lose a piece. */
      for ( i = 0 ; i < FACET_VERTS ; i++ )
      { unsigned int type;
        int j = (i+1)%FACET_VERTS;
        if ( g[i].ecolor == CLEAR || g[0].color == UNSHOWN ||
             geom_same(x[i],x[j]) ) continue;
        type = geom_edge_type((unsigned short)g[i].etype,g[i].id,f_id);
        if ( type & EBITS & ~REGULAR_EDGE )
          geom_put_edge(x[i],x[j],id[i],id[j],g[i].id,g[i].ecolor,type,0);
      }
      return;
    }
    /* Light it by the facet it stands for, and keep that facet's side out. */
    for ( i = 0 ; i < FACET_VERTS ; i++ )
      if ( n[i][0] == 0 && n[i][1] == 0 && n[i][2] == 0 ) published = 0;
    if ( !published && length > 0 )
      for ( i = 0 ; i < FACET_VERTS ; i++ )
        for ( k = 0 ; k < 3 ; k++ ) n[i][k] = was[k]/length;
    for ( k = 0 ; k < 3 ; k++ )
    { int a = (k+1)%3,b = (k+2)%3;
      now[k] = (x[1][a]-x[0][a])*(x[2][b]-x[0][b])
             - (x[1][b]-x[0][b])*(x[2][a]-x[0][a]);
      dot += now[k]*was[k];
    }
    if ( dot < 0 )
    { turned = 1; corner[1] = 2; corner[2] = 1; side[0] = 2; side[1] = 1; side[2] = 0; }
  }
  if ( !geom_room(&geom_facets,geom_snap.facet_record_bytes) )
  { geom_snap.flags |= GEOM_F_TRUNCATED; return; }
  for ( i = 0 ; i < FACET_VERTS ; i++ )
  { struct graphdata *e = g + side[i];
    element_id e_id = e->id;
    if ( turned && valid_id(e_id) ) e_id = inverse_id(e_id);
    for ( k = 0 ; k < 3 ; k++ ) geom_f64(&geom_facets,x[corner[i]][k]);
    for ( k = 0 ; k < 3 ; k++ ) geom_f64(&geom_facets,n[corner[i]][k]);
    geom_u64(&geom_facets,id[corner[i]]);
    /* Corner i carries the colour, type and packed source ID of the facet
       edge leaving it, so the wireframe a soapfilm model shows is in the
       facet record itself and each of its segments still names the engine
       edge it came from.  graphgen puts that ID in g[i].id, which is what
       the screen backend uses to pick a wireframe edge (glutgraph.c
       Oglz_facet); carrying it here is what lets a client label or select
       one without inventing an identity (phase 17). */
    geom_u32(&geom_facets,(unsigned long)(unsigned int)e->ecolor);
    geom_u32(&geom_facets,
        geom_edge_type((unsigned short)e->etype,e_id,f_id));
    geom_u64(&geom_facets,(unsigned long long)e_id);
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
  free(geom_cells); geom_cells = NULL;
  geom_cell_slots = geom_cell_used = 0;
  geom_merging = geom_counting = 0;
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

/* One graphgen() pass into empty sections. */
static void geom_pass(void)
{
  geom_edges.size = geom_facets.size = 0;
  geom_snap.edges = geom_snap.facets = geom_snap.dropped = 0;
  geom_snap.constraint_facets = 0;
  geom_snap.flags = 0;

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
}

/* What the last simplified capture used.  A running command captures the same
   mesh again and again, so the cells that fitted last time are tried first
   and the counting pass is left out. */
static struct { double step[2]; unsigned long facets,edges; int valid; } geom_last;

/* A counting pass starts from empty tallies. */
static void geom_count_start(void)
{
  int k;
  memset((char *)geom_tallies,0,sizeof(geom_tallies));
  geom_snap.source_facets = geom_snap.source_edges = 0;
  geom_counting = 1;
  if ( !geom_merging )
    for ( k = 0 ; k < 3 ; k++ ) { geom_low[k] = 1e300; geom_high[k] = -1e300; }
}

static void geom_simplified(void)
{
  geom_merging = 0;
  geom_snap.region_exact = geom_step[1] == 0;
  geom_snap.flags |= GEOM_F_SIMPLIFIED;
  free(geom_cells); geom_cells = NULL;
  geom_cell_slots = geom_cell_used = 0;
  geom_last.valid = !(geom_snap.flags & GEOM_F_TRUNCATED);
  geom_last.facets = geom_snap.source_facets;
  geom_last.edges = geom_snap.source_edges;
  memcpy((char *)geom_last.step,(char *)geom_step,sizeof(geom_step));
}

/* Returns 0 when the surface is no longer the one the cells were chosen for. */
static int geom_repeat(void)
{
  if ( geom_last_stale ) geom_last.valid = geom_last_stale = 0;
  if ( !geom_last.valid ) return 0;
  memcpy((char *)geom_step,(char *)geom_last.step,sizeof(geom_step));
  geom_merging = 1;
  geom_count_start();
  geom_pass();
  geom_counting = 0;
  if ( (geom_snap.flags & GEOM_F_TRUNCATED) ||
       geom_snap.source_facets != geom_last.facets ||
       geom_snap.source_edges != geom_last.edges )
  { geom_merging = 0; geom_last.valid = 0; return 0; }
  geom_simplified();
  return 1;
}

/* Repeat the pass with merged vertices until the whole model fits. */
static void geom_simplify(void)
{
  double room = (double)geom_snapshot_limit(),walls,edges;
  int i,attempt;
  if ( geom_snap.constraint_preview )
  { walls = 1.25*(double)convis.count*GEOM_CONSTRAINT_FACET_BYTES;
    room -= walls < room/2 ? walls : room/2;
  }
  room *= 0.86; /* the estimate is not exact, and lines need a little room */
  geom_step[0] = geom_step[1] = 0;
  edges = (geom_tallies[0][0].count+geom_tallies[0][1].count)*GEOM_EDGE_BYTES;
  if ( geom_snap.source_facets && edges > room/4 ) edges = room/4;
  if ( edges > room ) edges = room;
  geom_plan(0,edges/GEOM_EDGE_BYTES);
  geom_plan(1,(room-edges)/geom_snap.facet_record_bytes);
  geom_merging = 1;
  for ( attempt = 0 ; attempt < 6 ; attempt++ )
  { if ( geom_cells ) memset((char *)geom_cells,0,geom_cell_slots*sizeof(*geom_cells));
    geom_cell_used = 0;
    geom_pass();
    if ( !(geom_snap.flags & GEOM_F_TRUNCATED) ) break;
    for ( i = 0 ; i < 2 ; i++ ) geom_step[i] *= 1.2;
  }
  geom_simplified();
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

  /* Only a client that raised the ceiling gets a simplified picture; the
     others keep the truncated one protocol v1 describes. */
  if ( geom_snapshot_limit() <= (size_t)GEOM_MAX_BYTES ) geom_pass();
  else if ( !geom_repeat() )
  { geom_count_start();
    geom_pass();
    geom_counting = 0;
    if ( geom_snap.flags & GEOM_F_TRUNCATED ) geom_simplify();
  }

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
