// 21w handwritten reference: the same program written by hand.
set vertex vx 2 where id <= 4
set vertex vn[2] 3
foreach vertex vv where vv.id <= 2 do { vv.vn[3] := vv.id*10; set vv vn[1] vv.x+1 }
facet[1].fx[1][2] := 7
foreach facet ff where ff.id == 2 do { set ff color red; ff.vertex[1].vx := 5; fix ff }
set facet tension 2 where id == 3
set edge ee ex ee.id*2 where ee.id < 4
set edge quantity qq where id <= 3
unset edge quantity qq where id == 1
set facet method_instance mm where id == 1
set vertex constraint 1 where id <= 2
unset vertex constraint 1 where id == 2
set facet frontcolor blue where id == 4
fix pp
printf "21w pfixed %d\n", pp.fixed
unfix pp
raw_vertex_average vertex where id == 8
show_expr facet where id > 0
nv := new_vertex(0.5, 0.5, 2)
ne := new_edge(5, nv)
printf "21w new %d %d %.6g\n", nv, ne, edge[ne].length
printf "21w values %g %g %g %g %g %g %g %g %g\n", vertex[1].vx, vertex[1].vn[2], vertex[2].vn[3],
  vertex[1].vn[1], facet[1].fx[1][2], facet[2].color, facet[2].vertex[1].vx, facet[3].density, edge[2].ex
printf "21w quantities %.17g %d %d %.17g\n", qq.value, count(vertex where on_constraint 1, 1),
  count(facet where fixed, 1), total_energy
g 3
printf "21w evolved %.17g %.17g\n", total_energy, vertex[8].z
