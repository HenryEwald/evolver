# Audit of `top_timestamp`, 2026-12-26

A cache of links is right only if everything that changes a link, frees an
element or reorders storage raises `top_timestamp`. Every write of a link field
in `src/*.c` and `src/*.h` was searched for (setters, `v[]` lists from
`get_edge_vertices()` and `get_facet_vertices()`, `F_ELID`, `memcpy` of whole
elements, `self_id`, `ibase`, `headvnum`, `modeltype`, `representation`).

## Bumps that were missing

| Place | Changes | Without the bump |
|---|---|---|
| `set_next_edge()`, `set_next_facet()` in `inline.h` | next links of a facetedge | Hidden, because callers also set the previous link |
| `set_fe_facet()` in `skeleton.c` | facet of a facetedge | Hidden the same way |
| `new_element()`, `unfree_element()` in `storage.c` | clears a slot that can have a used ordinal; first body turns on `get_facet_body()` | Hidden unless the caller sets a link |
| `free_element()` in `storage.c` | vertices, edges and facetedges; only facets did it, through `set_facet_body()` | Lists of vertices and edges by thread kept freed elements until another bump |
| `free_element_lists()`, `reset_skeleton()` in `storage.c` | frees everything | Hidden, `initialize()` bumps later |
| `reverse_orientation_facet()`, simplex model, in `modify.c` | raw write of the vertex list | **Stale** if both sides have the same body, as `set_facet_body()` then does nothing |
| `reverse_orientation_edge()`, Lagrange model | raw write of interior points | Hidden, the end points use setters |
| `refine_all_simplices()`, `simplex_long_edges()` in `simplex.c` | raw writes of vertex lists | Hidden or stale, only `dup_facet()` with bodies bumped |
| `detorus_handle_facet()` in `tordup.c` | raw write of Lagrange facet points | Hidden |
| `lagrange_to_linear()`, `lagrange_to_quad()`, `linear_to_lagrange()`, `quad_to_lagrange()` in `model.c` | raw swap of edge vertices, `headvnum`, model type | **Stale** if the order stays the same, as `lagrange_to_lagrange()` then returns at once |
| `simplex_to_fe()` in `model.c` | representation | Hidden |

"Hidden" means another bump in the same operation covered it.

## Files without a bump of their own that need none

| Place | Why |
|---|---|
| `popfilm.c`, `verpopst.c`, `evalmore.c`, `check.c`, `calcforc.c`, `trirevis.c` | Links are written with setters or in new elements |
| `local_refine()`, `dup_*()`, `simplex_delete_edge()`, `create_facet` in `evalmore.c`, `lexinit.c` | Raw writes in the same operation as a new or freed element; no pass starts in between |
| `simequi2.c` | Raw writes, already bumped if anything flipped |
| `reorder_storage()`, `renumber_all()` | Already bumped |
| `free_discards()`, `extend()`, `move_to_free_front()` | Move only free elements |

## Links that do not bump, on purpose

The circular lists around a vertex and a body (`next_vedge`, `next_vfacet`,
`next_bfacet`, the edge or facet of a vertex, the facet of a body) are built
from the other links. `make_vedge_lists()`, `make_vfacet_lists()` and
`make_bfacet_lists()` stamp them with `top_timestamp`. The cache does not hold
them, nor edge wraps, which `set_edge_wrap()` changes without a bump. A later
cache of wraps needs a bump there.

The MPI build and `HASH_ID` were not audited. The cache turns itself off there.
