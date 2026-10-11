// 21v handwritten reference: the same program written by hand.
foreach facetedge fe where fe.id <= 3 do
  printf "21v fe %d %d %d\n", fe.id, fe.edge[1].id, fe.facet[1].id;
foreach edge[1].vertex[2].edge ee do printf "21v path %d\n", ee.id;
foreach facet ff where ff.id <= 2 do
{ foreach ff.vertex[1].edge fe2 do printf "21v rel %d %d\n", ff.id, fe2.id; }
foreach vertex[3] vv do printf "21v single %g %g\n", x, vv.x;
edge[3].vertex[2].z := 1.02
set edge[1].vertex fixed
printf "21v fixed %d %.17g\n", count(vertex where fixed, 1), vertex[4].z
print sum(edge[1].vertex, x)
print max(edge[1].vertex[2].facet, area)
foreach facet ff2 where ff2.id == 1 do print sum(ff2.vertex[1].edge, length)
histogram(edge[1].vertex[2].edge ee3, ee3.length)
loghistogram(facetedge where id < 5, id)
list facetedge where id == 2
printf "21v end %.17g\n", total_energy
