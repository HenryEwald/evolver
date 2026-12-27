/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/*****************************************************************
*
*  File: meshcache.c
*
*  Purpose: Flat arrays of the links that energy and force loops follow, so
*           they need not walk facetedges.  Each entry is indexed by the
*           ordinal of the element and holds IDs for its positive side:
*
*             facet  FACET_VERTS vertices and FACET_EDGES signed edges, in
*                    the order of get_facet_verts(); front and back body;
*                    with symmetry in soap films, the wraps of the edges
*             edge   tail and head vertex
*
*           mesh_facet_order lists the facets in the order of FOR_ALL_FACETS,
*           and mesh_edge_order the edges in that of FOR_ALL_EDGES.
*
*           In the string model only edges and bodies are kept, since a
*           facet can have any number of edges.  In the simplex model a facet
*           has web.dimension+1 vertices and no edges.  Lagrange facets keep
*           their corners; their control points are already an array, see
*           get_facet_vertices().
*
*           The cache is valid while top_timestamp and the largest ordinals
*           stay the same.  So everything that changes a link, frees an
*           element or reorders storage must raise top_timestamp.  A new
*           wrap changes no link, so set_edge_wrap() clears
*           mesh_cache_valid instead.
*
*  Use:     The thread that runs commands calls mesh_cache_ready() before a
*           pass over the elements starts, never inside one.  If it returns
*           0, take the old path.  Else the mesh_*() functions can be called
*           from every thread until a link changes.  A function that is also
*           used outside of passes asks mesh_cache_current() instead.
*
*  Switch:  EVOLVER_MESHCACHE=off    never use the cache
*           EVOLVER_MESHCACHE=on     the default
*           EVOLVER_MESHCACHE=check  also compare the whole cache with the
*                    live links at the start of each pass and after each
*                    command, and raise error 8774 at the first difference
*/

#include "include.h"

static int mesh_cache_max_ord[NUMELEMENTS];
static int mesh_cache_wraps;    /* whether mesh_facet_wlist is filled */
#define MESH_WANT_WRAPS (web.symmetry_flag && (web.representation == SOAPFILM))

/*****************************************************************
*
*  Function: mesh_cache_init()
*
*  Purpose:  Read EVOLVER_MESHCACHE.  Called once at startup.
*/

void mesh_cache_init(void)
{ char *mode = getenv("EVOLVER_MESHCACHE");

  mesh_cache_mode = MESH_CACHE_ON;
#if defined(HASH_ID) || defined(MPI_EVOLVER)
  mesh_cache_mode = MESH_CACHE_OFF;  /* ordinals are not array indices */
#else
  if ( (mode == NULL) || (mode[0] == '\0') || (strcmp(mode,"on") == 0) ) return;
  if ( strcmp(mode,"off") == 0 ) mesh_cache_mode = MESH_CACHE_OFF;
  else if ( strcmp(mode,"check") == 0 ) mesh_cache_mode = MESH_CACHE_CHECK;
  else fprintf(stderr,"EVOLVER_MESHCACHE must be off, on or check; using on.\n");
#endif
} /* end mesh_cache_init() */

/*****************************************************************
*
*  Function: live_facet_links()
*
*  Purpose:  Get the vertices and signed edges of an oriented facet from the
*            live links.  Links that are not set give NULLID.
*/

static void live_facet_links(
  facet_id f_id,
  vertex_id *v,   /* mesh_facet_verts of them */
  edge_id *e      /* mesh_facet_edges of them */
)
{ int i;
  facetedge_id fe;

  if ( web.representation == SIMPLEX )
  { /* either orientation gives the same list, as in get_facet_verts() */
    vertex_id *fv = get_facet_vertices(f_id);
    for ( i = 0 ; i < mesh_facet_verts ; i++ ) 
      v[i] = fv[web.modeltype == LAGRANGE ? web.skel[FACET].extreme[i] : i];
    return;
  }
  fe = get_facet_fe(f_id);
  for ( i = 0 ; i < mesh_facet_verts ; i++ )
  { e[i] = valid_id(fe) ? get_fe_edge(fe) : NULLID;
    v[i] = valid_id(e[i]) ? get_edge_tailv(e[i]) : NULLID;
    if ( valid_id(fe) ) fe = get_next_edge(fe);
  }
} /* end live_facet_links() */

/*****************************************************************
*
*  Function: mesh_cache_grow()
*
*  Purpose:  Get an array of at least the given number of IDs.  The old
*            contents are not kept.  Eternal, since reset_web() frees
*            ordinary blocks without telling their owners.
*/

static void mesh_cache_grow(
  element_id **list,
  int *alloc,     /* present size, updated */
  int need
)
{ if ( need <= *alloc ) return;
  if ( *list ) list_free((char*)*list,ETERNAL_BLOCK);
  *list = NULL;
  *alloc = 0;     /* in case the allocation fails */
  need += need/4;
  *list = (element_id*)my_list_calloc(need,sizeof(element_id),ETERNAL_BLOCK);
  *alloc = need;
} /* end mesh_cache_grow() */

/*****************************************************************
*
*  Function: mesh_cache_build()
*
*  Purpose:  Fill the cache from the live links.
*/

static void mesh_cache_build(void)
{ static int vlist_alloc,elist_alloc,blist_alloc,edge_alloc,order_alloc;
  static int edge_order_alloc,wlist_alloc;
  int fcount = web.skel[FACET].max_ord + 1;
  int ecount = web.skel[EDGE].max_ord + 1;
  int type;
  facet_id f_id;
  edge_id e_id;

  mesh_cache_valid = 0;  /* in case of an error on the way */

  if ( web.representation == STRING )
    mesh_facet_verts = mesh_facet_edges = 0;
  else if ( web.representation == SIMPLEX )
  { mesh_facet_verts = web.dimension + 1;
    mesh_facet_edges = 0;
  }
  else
  { mesh_facet_verts = FACET_VERTS;
    mesh_facet_edges = FACET_EDGES;
  }

  mesh_cache_grow(&mesh_facet_vlist,&vlist_alloc,fcount*mesh_facet_verts);
  mesh_cache_grow(&mesh_facet_elist,&elist_alloc,fcount*mesh_facet_edges);
  mesh_cache_grow(&mesh_facet_blist,&blist_alloc,2*fcount);
  mesh_cache_grow(&mesh_edge_vlist,&edge_alloc,2*ecount);
  mesh_cache_grow(&mesh_facet_order,&order_alloc,fcount);
  mesh_cache_grow(&mesh_edge_order,&edge_order_alloc,ecount);
  mesh_cache_wraps = MESH_WANT_WRAPS;
  if ( mesh_cache_wraps && (fcount*FACET_EDGES > wlist_alloc) )
  { int need = fcount*FACET_EDGES + fcount;
    if ( mesh_facet_wlist ) list_free((char*)mesh_facet_wlist,ETERNAL_BLOCK);
    mesh_facet_wlist = NULL;
    wlist_alloc = 0;
    mesh_facet_wlist = (WRAPTYPE*)my_list_calloc(need,sizeof(WRAPTYPE),
                                                 ETERNAL_BLOCK);
    wlist_alloc = need;
  }

  mesh_facet_count = 0;
  FOR_ALL_FACETS(f_id)
  { int ord = ordinal(f_id);
    mesh_facet_order[mesh_facet_count++] = f_id;
    live_facet_links(f_id,mesh_facet_vlist + ord*mesh_facet_verts,
                     mesh_facet_elist + ord*mesh_facet_edges);
    if ( mesh_cache_wraps )
    { int i;
      for ( i = 0 ; i < FACET_EDGES ; i++ )
      { edge_id ee_id = mesh_facet_elist[ord*FACET_EDGES+i];
        mesh_facet_wlist[ord*FACET_EDGES+i] = 
                           valid_id(ee_id) ? get_edge_wrap(ee_id) : 0;
      }
    }
    mesh_facet_blist[2*ord] = get_facet_body(f_id);
    mesh_facet_blist[2*ord+1] = get_facet_body(inverse_id(f_id));
  }

  mesh_edge_count = 0;
  FOR_ALL_EDGES(e_id) mesh_edge_order[mesh_edge_count++] = e_id;

  /* the edge of a one-dimensional simplex surface is a single vertex */
  if ( (web.representation != SIMPLEX) || (web.dimension > 1) )
    FOR_ALL_EDGES(e_id)
    { int ord = ordinal(e_id);
      mesh_edge_vlist[2*ord] = get_edge_tailv(e_id);
      mesh_edge_vlist[2*ord+1] = get_edge_headv(e_id);
    }

  for ( type = 0 ; type < NUMELEMENTS ; type++ )
    mesh_cache_max_ord[type] = web.skel[type].max_ord;
  mesh_cache_timestamp = top_timestamp;
  mesh_cache_valid = 1;
} /* end mesh_cache_build() */

/*****************************************************************
*
*  Function: mesh_cache_compare()
*
*  Purpose:  Compare every cached answer with the live links, for both
*            orientations.  Raises an error at the first difference.
*/

static void mesh_cache_compare(void)
{ facet_id f_id;
  edge_id e_id;
  vertex_id v[MAXCOORD+1],vv[MAXCOORD+1];
  edge_id e[FACET_EDGES],ee[FACET_EDGES];
  element_id bad_id = NULLID;
  char *what = NULL;
  int i,side;
  int n = 0;

  FOR_ALL_FACETS(f_id)
  { if ( (n >= mesh_facet_count) || !equal_id(mesh_facet_order[n],f_id) )
    { what = "place in the order"; bad_id = f_id; break; }
    n++;
    for ( side = 0 ; side < 2 ; side++ )
    { facet_id ff_id = side ? inverse_id(f_id) : f_id;
      live_facet_links(ff_id,v,e);
      mesh_get_facet_verts(ff_id,vv);
      mesh_get_facet_edges(ff_id,ee);
      for ( i = 0 ; i < mesh_facet_verts ; i++ )
        if ( !equal_id(v[i],vv[i]) ) what = "vertices";
      for ( i = 0 ; i < mesh_facet_edges ; i++ )
        if ( !equal_id(e[i],ee[i]) ) what = "edges";
      if ( mesh_cache_wraps )
      { WRAPTYPE w[FACET_EDGES];
        mesh_get_facet_wraps(ff_id,w);
        for ( i = 0 ; i < FACET_EDGES ; i++ )
          if ( valid_id(e[i]) && (w[i] != get_edge_wrap(e[i])) )
            what = "wraps";
      }
      if ( !equal_id(get_facet_body(ff_id),mesh_get_facet_body(ff_id)) )
        what = "body";
      if ( what ) { bad_id = ff_id; break; }
    }
    if ( what ) break;
  }

  if ( !what && (n != mesh_facet_count) )
  { what = "place in the order"; bad_id = mesh_facet_order[n]; }

  if ( !what )
  { n = 0;
    FOR_ALL_EDGES(e_id)
    { if ( (n >= mesh_edge_count) || !equal_id(mesh_edge_order[n],e_id) )
      { what = "place in the order"; bad_id = e_id; break; }
      n++;
    }
    if ( !what && (n != mesh_edge_count) )
    { what = "place in the order"; bad_id = mesh_edge_order[n]; }
  }

  if ( !what && ((web.representation != SIMPLEX) || (web.dimension > 1)) )
    FOR_ALL_EDGES(e_id)
    { for ( side = 0 ; side < 2 ; side++ )
      { edge_id ee_id = side ? inverse_id(e_id) : e_id;
        if ( !equal_id(get_edge_tailv(ee_id),mesh_get_edge_tailv(ee_id)) )
          what = "tail";
        else if ( !equal_id(get_edge_headv(ee_id),mesh_get_edge_headv(ee_id)) )
          what = "head";
        if ( what ) { bad_id = ee_id; break; }
      }
      if ( what ) break;
    }

  if ( what )
  { mesh_cache_valid = 0;  /* so the next pass starts clean */
    sprintf(errmsg,
      "Internal error: Mesh cache has the wrong %s for %s %s.\n",
         what,typenames[id_type(bad_id)],ELNAME(bad_id));
    kb_error(8774,errmsg,RECOVERABLE);
  }
} /* end mesh_cache_compare() */

/*****************************************************************
*
*  Function: mesh_cache_check_facet()
*
*  Purpose:  Compare the cached vertices and wraps of one facet with the live links.
*            For check mode, where a function uses the cache outside of a
*            pass.  Raises an error if they differ.
*/

void mesh_cache_check_facet(facet_id f_id)
{ vertex_id v[MAXCOORD+1],vv[MAXCOORD+1];
  edge_id e[FACET_EDGES];
  WRAPTYPE w[FACET_EDGES];
  int i;

  live_facet_links(f_id,v,e);
  mesh_get_facet_verts(f_id,vv);
  if ( mesh_cache_wraps ) mesh_get_facet_wraps(f_id,w);
  for ( i = 0 ; i < mesh_facet_verts ; i++ )
    if ( !equal_id(v[i],vv[i]) 
         || (mesh_cache_wraps && (w[i] != get_edge_wrap(e[i]))) )
    { sprintf(errmsg,
        "Internal error: Mesh cache is out of date for facet %s.\n",
           ELNAME(f_id));
      kb_error(8775,errmsg,RECOVERABLE);
    }
} /* end mesh_cache_check_facet() */

/*****************************************************************
*
*  Function: mesh_cache_ready()
*
*  Purpose:  Make the cache agree with the surface.  To be called by the
*            thread that runs commands, before a pass starts.
*
*  Return:   1 if the cache can be used, 0 if it is off or the model is not
*            a soap film.
*/

int mesh_cache_ready(void)
{ int type;
  int stale;

  if ( mesh_cache_mode == MESH_CACHE_OFF ) return 0;
  /* no string or simplex loop reads the cache, so do not pay for it */
  if ( (web.representation != SOAPFILM) && (mesh_cache_mode != MESH_CACHE_CHECK) )
    return 0;
  stale = !mesh_cache_valid || (mesh_cache_timestamp != top_timestamp);
  for ( type = 0 ; type < NUMELEMENTS ; type++ )
    if ( mesh_cache_max_ord[type] != web.skel[type].max_ord ) stale = 1;
  if ( mesh_cache_wraps != MESH_WANT_WRAPS ) stale = 1;
  if ( stale ) mesh_cache_build();
  if ( mesh_cache_mode == MESH_CACHE_CHECK ) mesh_cache_compare();
  return 1;
} /* end mesh_cache_ready() */

/*****************************************************************
*
*  Functions: mesh_get_facet_verts(), mesh_get_facet_edges()
*
*  Purpose:  Get the vertices or signed edges of an oriented facet.  An
*            inverted facet starts at the same facetedge and goes the other
*            way around, so its first two vertices are swapped.  In the
*            simplex model the orientation makes no difference.
*/

void mesh_get_facet_verts(
  facet_id f_id,
  vertex_id *v   /* mesh_facet_verts of them */
)
{ vertex_id *list = mesh_facet_vlist + ordinal(f_id)*mesh_facet_verts;
  int i;

  if ( inverted(f_id) && mesh_facet_edges )
  { v[0] = list[1]; v[1] = list[0]; v[2] = list[2]; }
  else
    for ( i = 0 ; i < mesh_facet_verts ; i++ ) v[i] = list[i];
} /* end mesh_get_facet_verts() */

void mesh_get_facet_edges(
  facet_id f_id,
  edge_id *e     /* mesh_facet_edges of them */
)
{ edge_id *list = mesh_facet_elist + ordinal(f_id)*mesh_facet_edges;

  if ( mesh_facet_edges == 0 ) return;
  if ( inverted(f_id) )
  { e[0] = inverse_id(list[0]);
    e[1] = inverse_id(list[2]);
    e[2] = inverse_id(list[1]);
  }
  else
  { e[0] = list[0]; e[1] = list[1]; e[2] = list[2]; }
} /* end mesh_get_facet_edges() */

/*****************************************************************
*
*  Function: mesh_get_facet_wraps()
*
*  Purpose:  Get the wraps of the signed edges of an oriented facet, as
*            get_fe_wrap() gives them.  Only with symmetry, in soap films.
*/

void mesh_get_facet_wraps(
  facet_id f_id,
  WRAPTYPE *w     /* FACET_EDGES of them */
)
{ WRAPTYPE *list = mesh_facet_wlist + ordinal(f_id)*FACET_EDGES;
  int i;

  if ( inverted(f_id) )
  { edge_id e[FACET_EDGES];
    mesh_get_facet_edges(f_id,e);
    for ( i = 0 ; i < FACET_EDGES ; i++ ) 
      w[i] = valid_id(e[i]) ? get_edge_wrap(e[i]) : 0;
  }
  else
    for ( i = 0 ; i < FACET_EDGES ; i++ ) w[i] = list[i];
} /* end mesh_get_facet_wraps() */

/*****************************************************************
*
*  Functions: mesh_get_facet_body(), mesh_get_edge_tailv(),
*             mesh_get_edge_headv()
*
*  Purpose:  Same answers as get_facet_body(), get_edge_tailv() and
*            get_edge_headv() for a valid ID.
*/

body_id mesh_get_facet_body(facet_id f_id)
{ return mesh_facet_blist[2*ordinal(f_id) + inverted(f_id)];
} /* end mesh_get_facet_body() */

vertex_id mesh_get_edge_tailv(edge_id e_id)
{ return mesh_edge_vlist[2*ordinal(e_id) + inverted(e_id)];
} /* end mesh_get_edge_tailv() */

vertex_id mesh_get_edge_headv(edge_id e_id)
{ return mesh_edge_vlist[2*ordinal(e_id) + !inverted(e_id)];
} /* end mesh_get_edge_headv() */
