printf "21ac2 start %d %d %d %.15g\n", vertex_count, edge_count, facet_count, total_energy
vertex_merge(edge[8].vertex[1].id,12)
foreach edge ee where ee.id == 2 do edge_merge(ee.oid,-edge[9].oid)
facet_merge(1,-5)
printf "21ac2 merged %d %d %d %.15g\n", vertex_count, edge_count, facet_count, total_energy
foreach edge ee do printf "21ac2 edge %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id
foreach facet ff do printf "21ac2 facet %d %d %d %d\n", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid
g 3
printf "21ac2 evolved %.15g\n", total_energy
printf "21ac2 done\n"
