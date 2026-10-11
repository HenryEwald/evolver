autodisplay off
r
u
g 3
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z; foreach edge ee do printf "e %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id; foreach facet ff do printf "f %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/memory-diagnostics/start-cli.txt"
flush_counts
reset_counts
flush_counts
delete edge where length < 0.2
print edge_count
free_discards
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z; foreach edge ee do printf "e %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id; foreach facet ff do printf "f %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/memory-diagnostics/after-free-cli.txt"
dump_memlist
'T'
print profiling
reset_profiling
T
define vertex attribute vertex_order_key real
define edge attribute edge_order_key real
define facet attribute facet_order_key real
define body attribute body_order_key real
define facetedge attribute facetedge_order_key real
set vertex vertex_order_key -z-0.01*x
set edge edge_order_key -length
set facet facet_order_key -area
reorder_storage
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z; foreach edge ee do printf "e %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id; foreach facet ff do printf "f %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/memory-diagnostics/after-reorder-cli.txt"
renumber_all
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z; foreach edge ee do printf "e %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id; foreach facet ff do printf "f %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/memory-diagnostics/after-renumber-cli.txt"
renumber_all
{ printf "energy %.17g\n", total_energy; foreach vertex vv do printf "%d %.17g %.17g %.17g\n", vv.id, vv.x, vv.y, vv.z; foreach edge ee do printf "e %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id; foreach facet ff do printf "f %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid } >>> "C:/Users/Henry/Documents/evolver/build-21-gui/r7-final-other-post63b/memory-diagnostics/after-typed-renumber-cli.txt"
showq
q
q
